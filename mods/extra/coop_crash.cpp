/* sm64ds-coop: the crash screen (v1.3.5). A console that crashes (an ARM
   exception: data abort, prefetch abort, undefined instruction) or freezes
   (the game's frame does not move for COOP_CR_FREEZE_MS) shows the error
   screen of coop_error.cpp: "THE GAME CRASHED" or "THE GAME FROZE" in the
   game's language on the top screen, with what to do; on the bottom screen
   what a bug report needs, in the game's debug font: the PC and LR with their
   function names, the address a load or store faulted at, the calls under
   (return addresses on the stack), the level, the actor running, the coop
   frame and a code that tools/crash_decode.py reads back.

   The names: a table written into the ROM's blank padding after its files by
   tools/crash_syms.py at build time (the link map's functions), read with the
   card's CPU reads. Without it (a trimmed ROM) or with the card busy, the
   screen shows the addresses alone.

   How it gets there:
   - an exception: the SDK calls our handler (OS_SetUserExceptionHandler) in
     SYS mode, interrupts off, on a stack at the top of the ITCM with a few
     hundred bytes free: coop_crash_entry moves to its own first. It keeps the
     registers and wakes the crash thread (priority 0, its own stack), which
     the scheduler runs at once.
   - a freeze: an alarm every COOP_CR_TICK_MS checks that the frame counter
     (g_global_timer) moved or that the main thread waits for a frame or a
     vblank (the game's link error loop, an error screen, the lid). Neither for
     COOP_CR_FREEZE_MS: it wakes the crash thread, which reads the main
     thread's registers from its saved context.
   The crash thread holds the game's threads (their saved context resumes in
   a sleep for good), then runs the error screen (the wave, the chime and the
   alarm), as the version or host-lost screens do.
   When that cannot run (a crash in an interrupt, in the crash thread, in the
   scheduler; or the screen not up COOP_CR_SHOW_MS after: a load stuck), the
   same text is drawn in the debug font on both screens with interrupts off,
   no sound, no wait (coop_crash_static).

   Armed at boot (coop_crash_boot, NitroMain): the plain screen until the
   game's first frame, the full one from then (coop_crash_arm, coop_tick).
   Its buffers (the text, the crash thread's stack, the exception's, the held
   threads') take no room in play: they are the actor index's block, lent at
   the crash (coop_alist.cpp coop_actor_index_room), and the crash thread is
   made then. The freeze watchdog only in a session. */
#include "base_types.h"
#include "coop.h"
#include "coop_rt.h"
#include "nitro/os/os_threads.h"
#include "nitro/os/os_alarms.h"
#include "nitro/os/os_exceptions.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/card/card_core.h"
#include "nitro/card/card_rom_read.h"
#include "nitro/hw/cpu_arch.h"
#include "nitro/hw/memory_map.h"
#include "nitro/gx/gx_display.h"
#include "nitro/gx/gx_background_control.h"
#include "nitro/gx/gx_vram_banks.h"
#include "nitro/gx/gx_2d.h"
#include "nitro/mi/mi_memory_ops.h"
#include "engine/heap/heap_core.h"
#include "engine/heap/memory_api.h"
#include "game/framework/process_root.h"
#include "game/framework/process_tree_node.h"
#include "game/framework/process_manager.h"
#include "game/framework/process_queue.h"
#include "game/actor/profile_ids.h"

extern "C" {
void coop_error_crash(int freeze, const u16 *sub);
int coop_error_on(void);
int vsnprintf(char *s, size_t n, const char *format, char *arg);
char *get_stage_debug_name(void);
int get_actor_debug_name(unsigned int i);
extern u32 g_fs_card_lock_id;
extern u16 g_frame_thread_queue, g_v_blank_thread_queue;
extern s32 g_global_timer;
extern u8 g_debug_font_chars[];
extern void *g_executing_process_node;
extern u16 g_current_spawn_id;
extern OSThread **OSi_CurrentThreadPtr;
extern OSThread OSi_IdleThread;
extern void *g_mb_segment_buffer; /* the link runtime (coop_rt.h) */
void OS_SetUserExceptionHandler(OSExceptionHandler handler, void *arg);
/* the link's code bounds (the linker command file's) */
extern char ARM9_TEXT_START[], ARM9_TEXT_END[], ITCM_TEXT_START[], ITCM_TEXT_END[];
}
#define COOP_RT ((const CoopRuntime *)g_mb_segment_buffer) /* (coop_native.cpp's) */
extern signed char g_current_sublevel;
extern signed char g_current_area_id;
extern u8 g_current_star_id;
extern fBase_c *g_current_scene;

/* ---- the kinds */
#define COOP_CR_DATA     1 /* data abort: a load or store */
#define COOP_CR_PREFETCH 2 /* prefetch abort: a jump to no code */
#define COOP_CR_UNDEF    3 /* undefined instruction */
#define COOP_CR_FREEZE   4
#define COOP_CR_TERMINATE 5 /* OS_Terminate: a heap's fail-fast (an allocation it cannot make), the SDK's stops */
/* s_crash.state */
#define COOP_CR_IDLE     0
#define COOP_CR_WOKEN    1 /* the crash thread called */
#define COOP_CR_SHOWING  2 /* the crash thread on it */
#define COOP_CR_STATIC   3 /* the debug font screen drawn: nothing more */

#define COOP_CR_BT       4  /* calls shown */
#define COOP_CR_BT_SCAN  256 /* stack words looked at for them */
#define COOP_CR_NO_ADDR  0xffffffffu
#define COOP_CR_OVS      16 /* overlays kept track of (the game has a few loaded at once) */
#define COOP_CR_NO_OV    0xff

/* the SDK's exception context (os_exceptions.c OSiExContext: what the user handler gets) */
struct CoopExceptionContext {
    u32 cpsr;     /* the crashed code's */
    u32 r[13];
    u32 sp, lr;   /* the crashed mode's */
    u32 pc;       /* the exception's return: the instruction + 8 (data abort) or + 4 */
    u32 rest[12];
    u32 mode;     /* 0x74: the handler's mode (abort, undefined) */
    u32 pad, spsr;
};
/* what the screen shows */
struct CoopCrash {
    u8 type, state, thread, thumb;
    u32 pc, lr, sp, cpsr, addr;
    u32 bt[COOP_CR_BT];
    u32 frame;
    u16 actor;
    s8 level, area;
    u8 star, proc, ovPc, ovLr;
    u8 where; /* the scene (COOP_CR_SCENE_*), the session (COOP_CR_IN_*) */
};
static CoopCrash s_crash;
/* the loaded overlays (_ISDbgLib_RegistOverlayInfo: RAM address, the file's ROM offset, size) */
struct CoopCrashOverlay {
    u32 ram, rom, size;
};
static CoopCrashOverlay s_crash_overlay[COOP_CR_OVS];

/* ---- the overlays as they load (coop_isd.cpp) */
extern "C" void coop_crash_overlay_in(u32 ram, u32 rom, u32 size) {
    int i, free = -1;
    for (i = 0; i < COOP_CR_OVS; i++) {
        if (s_crash_overlay[i].size != 0 && s_crash_overlay[i].ram == ram)
            break;
        if (s_crash_overlay[i].size == 0 && free < 0)
            free = i;
    }
    if (i == COOP_CR_OVS)
        i = free;
    if (i < 0)
        return;
    s_crash_overlay[i].ram = ram;
    s_crash_overlay[i].rom = rom;
    s_crash_overlay[i].size = size;
}
extern "C" void coop_crash_overlay_out(u32 ram) {
    int i;
    for (i = 0; i < COOP_CR_OVS; i++)
        if (s_crash_overlay[i].size != 0 && s_crash_overlay[i].ram == ram)
            s_crash_overlay[i].size = 0;
}
/* the overlay slot a code address is in, -1 for none */
static int coop_crash_overlay_at(u32 a) {
    int i;
    for (i = 0; i < COOP_CR_OVS; i++)
        if (s_crash_overlay[i].size != 0 && a - s_crash_overlay[i].ram < s_crash_overlay[i].size)
            return i;
    return -1;
}
static int coop_crash_is_code(u32 a) {
    return (a >= (u32)ARM9_TEXT_START && a < (u32)ARM9_TEXT_END) || (a >= (u32)ITCM_TEXT_START && a < (u32)ITCM_TEXT_END) ||
           coop_crash_overlay_at(a) >= 0;
}
static int coop_crash_is_ram(u32 a) { return a >= HW_MAIN_MEM && a < HW_MAIN_MEM_END; }

/* ---- a data abort's address: the load or store's (ARM9: no fault address
   register), from its instruction and the registers. The ARM9 restores the
   base register of an aborted transfer. */
#define COOP_CR_REG_SP 13
#define COOP_CR_REG_LR 14
#define COOP_CR_REG_PC 15
#define COOP_CR_ARM_PC_AHEAD   8
#define COOP_CR_THUMB_PC_AHEAD 4
static u32 coop_crash_register_value(const u32 *r, u32 sp, u32 lr, u32 pc, int n) {
    return n < COOP_CR_REG_SP ? r[n] : n == COOP_CR_REG_SP ? sp : n == COOP_CR_REG_LR ? lr : pc;
}
#define COOP_CR_BITS(v, hi, lo) (((v) >> (lo)) & ((1u << ((hi) - (lo) + 1)) - 1))
#define COOP_CR_SHIFT_LSL 0
#define COOP_CR_SHIFT_LSR 1
#define COOP_CR_SHIFT_ASR 2
#define COOP_CR_WORD_BITS 32
static u32 coop_crash_shifted(u32 v, int type, int n) {
    if (type == COOP_CR_SHIFT_LSL)
        return v << n;
    if (n == 0)
        n = COOP_CR_WORD_BITS; /* (LSR/ASR #0: #32) */
    if (type == COOP_CR_SHIFT_LSR)
        return n >= COOP_CR_WORD_BITS ? 0 : v >> n;
    if (type == COOP_CR_SHIFT_ASR)
        return n >= COOP_CR_WORD_BITS ? (u32)((s32)v >> (COOP_CR_WORD_BITS - 1)) : (u32)((s32)v >> n);
    return n >= COOP_CR_WORD_BITS ? v : (v >> n) | (v << (COOP_CR_WORD_BITS - n)); /* ROR */
}
/* ARM: LDR/STR (immediate or shifted register), LDRH/STRH/LDRSB/LDRSH/LDRD/STRD, LDM/STM */
#define COOP_CR_ARM_SDT_MASK  0x0c000000
#define COOP_CR_ARM_SDT       0x04000000
#define COOP_CR_ARM_HDT_MASK  0x0e000090
#define COOP_CR_ARM_HDT       0x00000090
#define COOP_CR_ARM_SWP_BITS  0x00000060 /* (none: SWP, a multiply) */
#define COOP_CR_ARM_BDT_MASK  0x0e000000
#define COOP_CR_ARM_BDT       0x08000000
#define COOP_CR_ARM_P         (1u << 24)
#define COOP_CR_ARM_U         (1u << 23)
#define COOP_CR_ARM_I_SDT     (1u << 25)
#define COOP_CR_ARM_I_HDT     (1u << 22)
#define COOP_CR_WORD          4
static u32 coop_crash_arm_address(u32 op, const u32 *r, u32 sp, u32 lr, u32 at) {
    u32 pc = at + COOP_CR_ARM_PC_AHEAD, base = coop_crash_register_value(r, sp, lr, pc, COOP_CR_BITS(op, 19, 16)), off;
    if ((op & COOP_CR_ARM_SDT_MASK) == COOP_CR_ARM_SDT) {
        if (op & COOP_CR_ARM_I_SDT)
            off = coop_crash_shifted(coop_crash_register_value(r, sp, lr, pc, COOP_CR_BITS(op, 3, 0)), COOP_CR_BITS(op, 6, 5), COOP_CR_BITS(op, 11, 7));
        else
            off = COOP_CR_BITS(op, 11, 0);
    } else if ((op & COOP_CR_ARM_HDT_MASK) == COOP_CR_ARM_HDT && (op & COOP_CR_ARM_SWP_BITS) != 0) {
        off = (op & COOP_CR_ARM_I_HDT) ? (COOP_CR_BITS(op, 11, 8) << 4 | COOP_CR_BITS(op, 3, 0))
                                       : coop_crash_register_value(r, sp, lr, pc, COOP_CR_BITS(op, 3, 0));
    } else if ((op & COOP_CR_ARM_BDT_MASK) == COOP_CR_ARM_BDT) {
        u32 n = 0, m = COOP_CR_BITS(op, 15, 0);
        for (; m; m &= m - 1)
            n++;
        if (op & COOP_CR_ARM_U)
            return base + ((op & COOP_CR_ARM_P) ? COOP_CR_WORD : 0);
        return base - n * COOP_CR_WORD + ((op & COOP_CR_ARM_P) ? 0 : COOP_CR_WORD);
    } else {
        return COOP_CR_NO_ADDR;
    }
    if (!(op & COOP_CR_ARM_P))
        return base; /* (post-indexed: the base itself) */
    return (op & COOP_CR_ARM_U) ? base + off : base - off;
}
/* Thumb: the load and store forms */
static u32 coop_crash_thumb_address(u32 op, const u32 *r, u32 sp, u32 at) {
    u32 rn = r[COOP_CR_BITS(op, 5, 3)], imm5 = COOP_CR_BITS(op, 10, 6);
    switch (op >> 12) {
    case 4: /* 01001: LDR Rd, [PC, #imm8 * 4] */
        if (COOP_CR_BITS(op, 11, 11))
            return ((at + COOP_CR_THUMB_PC_AHEAD) & ~3u) + COOP_CR_BITS(op, 7, 0) * COOP_CR_WORD;
        return COOP_CR_NO_ADDR;
    case 5: /* 0101: [Rn, Rm] */
        return rn + r[COOP_CR_BITS(op, 8, 6)];
    case 6: /* 0110: word [Rn, #imm5 * 4] */
        return rn + imm5 * COOP_CR_WORD;
    case 7: /* 0111: byte [Rn, #imm5] */
        return rn + imm5;
    case 8: /* 1000: halfword [Rn, #imm5 * 2] */
        return rn + imm5 * 2;
    case 9: /* 1001: [SP, #imm8 * 4] */
        return sp + COOP_CR_BITS(op, 7, 0) * COOP_CR_WORD;
    case 11: /* 1011: PUSH/POP */
        return sp;
    case 12: /* 1100: LDMIA/STMIA Rn! */
        return r[COOP_CR_BITS(op, 10, 8)];
    }
    return COOP_CR_NO_ADDR;
}

/* ---- the calls under: return addresses on the stack (a word in the code
   whose instruction before is a BL or BLX) */
#define COOP_CR_ARM_BL_MASK   0x0f000000
#define COOP_CR_ARM_BL        0x0b000000
#define COOP_CR_ARM_BLX_MASK  0xfe000000
#define COOP_CR_ARM_BLX       0xfa000000
#define COOP_CR_ARM_BLXR_MASK 0x0ffffff0
#define COOP_CR_ARM_BLXR      0x012fff30
#define COOP_CR_THUMB_BL_MASK 0xe800 /* the second half of a Thumb BL/BLX: 111x1 */
#define COOP_CR_THUMB_BL      0xe800
#define COOP_CR_THUMB_BLXR_MASK 0xff87
#define COOP_CR_THUMB_BLXR    0x4780
static int coop_crash_is_return(u32 w) {
    if (!coop_crash_is_code(w & ~1u))
        return 0;
    if (w & 1) { /* Thumb */
        u16 h = *(const u16 *)((w & ~1u) - 2);
        return (h & COOP_CR_THUMB_BL_MASK) == COOP_CR_THUMB_BL || (h & COOP_CR_THUMB_BLXR_MASK) == COOP_CR_THUMB_BLXR;
    }
    if (w & 3)
        return 0;
    {
        u32 op = *(const u32 *)(w - COOP_CR_WORD);
        return (op & COOP_CR_ARM_BL_MASK) == COOP_CR_ARM_BL || (op & COOP_CR_ARM_BLX_MASK) == COOP_CR_ARM_BLX ||
               (op & COOP_CR_ARM_BLXR_MASK) == COOP_CR_ARM_BLXR;
    }
}
static void coop_crash_backtrace(u32 sp) {
    int i, n = 0;
    for (i = 0; i < COOP_CR_BT; i++)
        s_crash.bt[i] = 0;
    if ((sp & 3) || !coop_crash_is_ram(sp))
        return;
    for (i = 0; i < COOP_CR_BT_SCAN && n < COOP_CR_BT; i++) {
        u32 at = sp + (u32)i * COOP_CR_WORD, w;
        if (!coop_crash_is_ram(at))
            break;
        w = *(const u32 *)at;
        if (w != s_crash.lr && coop_crash_is_return(w) && (n == 0 || w != s_crash.bt[n - 1]))
            s_crash.bt[n++] = w;
    }
}

/* melonDS (its BLX by register): a BLX to no code takes the prefetch abort
   inside the jump, then writes its return address in the abort mode's lr:
   the abort's return is past the BLX (odd: a Thumb one, the state already
   ARM), the target lost but in its register. That case found again: the
   instruction before is a BLX by register to no code, the one before it no
   access to memory. */
static int coop_crash_blx_fix(const CoopExceptionContext *x) {
    u32 ret = x->pc, at, to;
    if (ret & 1) {
        u16 h;
        at = (ret & ~1u) - 2;
        if (!coop_crash_is_code(at))
            return 0;
        h = *(const u16 *)at;
        if ((h & COOP_CR_THUMB_BLXR_MASK) != COOP_CR_THUMB_BLXR)
            return 0;
        to = coop_crash_register_value(x->r, x->sp, x->lr, at + COOP_CR_THUMB_PC_AHEAD, COOP_CR_BITS(h, 6, 3));
    } else {
        u32 op;
        at = ret - COOP_CR_WORD;
        if (!coop_crash_is_code(at) || !coop_crash_is_code(at - COOP_CR_WORD))
            return 0;
        op = *(const u32 *)at;
        if ((op & COOP_CR_ARM_BLXR_MASK) != COOP_CR_ARM_BLXR ||
            coop_crash_arm_address(*(const u32 *)(at - COOP_CR_WORD), x->r, x->sp, x->lr, at - COOP_CR_WORD) != COOP_CR_NO_ADDR)
            return 0;
        to = coop_crash_register_value(x->r, x->sp, x->lr, at + COOP_CR_ARM_PC_AHEAD, COOP_CR_BITS(op, 3, 0));
    }
    if (coop_crash_is_code(to & ~1u))
        return 0;
    s_crash.type = COOP_CR_PREFETCH;
    s_crash.pc = to;
    s_crash.lr = ret;
    return 1;
}

/* ---- the game's state at the crash */
#define COOP_CR_NO_ACTOR U16_MAX /* none running, none spawning */
/* the scene, in the code's 4 bits: the scene profiles 0 (BOOT) to 8
   (GAME_OVER) as they are, then these (tools/crash_decode.py SCENES) */
#define COOP_CR_SCENE_LAST      PROFILE_GAME_OVER
#define COOP_CR_SCENE_MULTIBOOT 9  /* the guest's LOADING GAME DATA */
#define COOP_CR_SCENE_MINIGAME  10 /* a minigame's own scene (PROFILE_MULTIBOOT + 1 on) */
#define COOP_CR_SCENE_NONE      14 /* none yet (the start-up, before the boot scene) */
#define COOP_CR_SCENE_OTHER     15
#define COOP_CR_SCENE_MASK      15
#define COOP_CR_IN_SESSION 0x10 /* a co-op session, this console's aid above COOP_CR_AID_SHIFT */
#define COOP_CR_IN_HOST    0x20
#define COOP_CR_AID_SHIFT  6
#define COOP_CR_MINIGAME_LAST (PROFILE_MULTIBOOT + 30) /* (scene_overlay_hooks.cpp's MG_PROFILE_LAST) */
static const char *const s_crash_scene_names[COOP_CR_SCENE_MASK + 1] = {
    "BOOT", "TITLE AND MENUS", "TITLE", "LEVEL", "STAR SELECT", "MINIGAMES", "LOBBY", "RESULT",
    "GAME OVER", "DOWNLOAD PLAY", "MINIGAME", "", "", "", "START-UP", "OTHER",
};
static u8 coop_crash_scene(void) {
    u32 id;
    if (g_current_scene == 0)
        return COOP_CR_SCENE_NONE;
    id = g_current_scene->actor_id_value;
    if (id <= COOP_CR_SCENE_LAST)
        return (u8)id;
    if (id == PROFILE_MULTIBOOT)
        return COOP_CR_SCENE_MULTIBOOT;
    return id <= COOP_CR_MINIGAME_LAST ? COOP_CR_SCENE_MINIGAME : COOP_CR_SCENE_OTHER;
}
static void coop_crash_game(void) {
    const CoopRuntime *rt = COOP_RT;
    s_crash.frame = (u32)g_global_timer;
    s_crash.actor = g_executing_process_node != 0 ? ((FLiNdBaPrC *)g_executing_process_node)->owner->actor_id_value : g_current_spawn_id;
    s_crash.level = g_current_sublevel;
    s_crash.area = g_current_area_id;
    s_crash.star = g_current_star_id;
    s_crash.proc = (u8)FManagerC::m_now_loop_proc;
    s_crash.where = coop_crash_scene();
    if (s_crash.where == COOP_CR_SCENE_NONE)
        s_crash.actor = COOP_CR_NO_ACTOR; /* (none yet: the spawn id's 0 is no actor) */
    if (rt != 0 && rt->active)
        s_crash.where |= (u8)(COOP_CR_IN_SESSION | (rt->isHost ? COOP_CR_IN_HOST : 0) | coop_get_local_aid() << COOP_CR_AID_SHIFT);
}

/* ---- text helpers */
static void coop_crash_format(char *d, int n, const char *fmt, ...) {
    char *args = (char *)(((u32)&fmt & ~3u) + 4); /* (fatal_error_screen.cpp screen_printf's) */
    vsnprintf(d, (size_t)n, fmt, args);
}
static void coop_crash_cat(char *d, int max, const char *s) {
    int i = 0;
    while (d[i] && i < max - 1)
        i++;
    while (*s && i < max - 1)
        d[i++] = *s++;
    d[i] = 0;
}
/* ---- the symbol table (tools/crash_syms.py) */
#define COOP_CR_HDR_USED   0x80   /* the ROM header's used size */
#define COOP_CR_SIGNATURE  0x88   /* the download play signature after it */
#define COOP_CR_PAGE       0x200
#define COOP_CR_NO_DMA     0xffffffffu /* CARDi_ReadRom: the CPU's reads */
#define COOP_CR_LOCK_FREE  (-3)        /* card_core.c OS_LOCK_ID_ERROR: no owner */
#define COOP_CR_MAGIC0 'C'
#define COOP_CR_MAGIC1 'S'
#define COOP_CR_MAGIC2 'Y'
#define COOP_CR_MAGIC3 'M'
#define COOP_CR_REGIONS    256 /* (more: a bad table) */
#define COOP_CR_OV_MAIN    0xffff
#define COOP_CR_OV_ITCM    0xfffe
#define COOP_CR_TOKEN_NONE 0xffffffffu
#define COOP_CR_NAME       40
#define COOP_CR_SYM_VERSION 2 /* (1: no co-op version in it) */
struct CoopSymbolHeader {
    char magic[4];
    u16 version, regions;
    u32 tokens, tokensLen;
    u16 proto, pad; /* the build's COOP_PROTO */
};
struct CoopSymbolRegion {
    u16 ov, pad;
    u32 start, end, rom, syms, n;
};
struct CoopSymbol {
    u32 addr, pre, leaf;
};
static u32 s_crash_symbol;   /* the table's ROM offset, 0: none */
static CoopSymbolHeader s_crash_symbol_header;
static CoopSymbolRegion s_crash_region; /* (read one at a time: no 3 KB table in RAM) */
static CoopSymbol s_crash_one;
static char s_crash_token[COOP_CR_NAME];
/* a read of the ROM (the card's CPU reads, the file system's lock), 0 if the card is taken */
static int coop_crash_read(u32 rom, void *dst, u32 len) {
    CARDiCommon *c = &g_card_common;
    if ((c->flag & CARD_STAT_BUSY) || (c->lock_owner != COOP_CR_LOCK_FREE && c->lock_owner != (int)g_fs_card_lock_id))
        return 0;
    CARD_LockRom((u16)g_fs_card_lock_id);
    CARDi_ReadRom(COOP_CR_NO_DMA, (const void *)rom, dst, len, 0, 0, 0);
    CARD_UnlockRom((u16)g_fs_card_lock_id);
    return 1;
}
static void coop_crash_symbol_open(void) {
    u32 used = *(const u32 *)(HW_ROM_HEADER_BUF + COOP_CR_HDR_USED);
    u32 at = (used + COOP_CR_SIGNATURE + COOP_CR_PAGE - 1) & ~(COOP_CR_PAGE - 1);
    s_crash_symbol = 0;
    if (!coop_crash_read(at, &s_crash_symbol_header, sizeof(s_crash_symbol_header)))
        return;
    if (s_crash_symbol_header.magic[0] != COOP_CR_MAGIC0 || s_crash_symbol_header.magic[1] != COOP_CR_MAGIC1 || s_crash_symbol_header.magic[2] != COOP_CR_MAGIC2 ||
        s_crash_symbol_header.magic[3] != COOP_CR_MAGIC3 || s_crash_symbol_header.regions > COOP_CR_REGIONS ||
        s_crash_symbol_header.version != COOP_CR_SYM_VERSION || s_crash_symbol_header.proto != COOP_PROTO)
        return; /* (another build's table: no names rather than wrong ones) */
    s_crash_symbol = at;
}
static int coop_crash_region_read(int i) {
    return coop_crash_read(s_crash_symbol + sizeof(s_crash_symbol_header) + (u32)i * sizeof(CoopSymbolRegion), &s_crash_region, sizeof(s_crash_region));
}
/* the region of a code address into s_crash_region (the ARM9, the ITCM, or the overlay loaded there), 0: none */
static int coop_crash_region(u32 a) {
    int i, o = coop_crash_overlay_at(a);
    for (i = 0; i < s_crash_symbol_header.regions; i++) {
        if (!coop_crash_region_read(i))
            return 0;
        if (a < s_crash_region.start || a >= s_crash_region.end)
            continue;
        if (s_crash_region.ov == COOP_CR_OV_MAIN || s_crash_region.ov == COOP_CR_OV_ITCM)
            return 1;
        if (o >= 0 && s_crash_region.rom == s_crash_overlay[o].rom)
            return 1;
    }
    return 0;
}
static int coop_crash_token(u32 off, char *d, int max) {
    int i;
    if (!coop_crash_read(s_crash_symbol + s_crash_symbol_header.tokens + off, s_crash_token, sizeof(s_crash_token)))
        return 0;
    for (i = 0; i < max - 1 && i < (int)sizeof(s_crash_token) && s_crash_token[i]; i++)
        d[i] = s_crash_token[i];
    d[i] = 0;
    return i;
}
/* "Class::method+1C" (at most max - 1 characters, the name cut short
   before its offset), "" if unknown */
static void coop_crash_name(u32 a, char *d, int max) {
    int lo, hi, n;
    const CoopSymbolRegion *r = &s_crash_region;
    d[0] = 0;
    if (s_crash_symbol == 0 || !coop_crash_region(a & ~1u))
        return;
    lo = 0;
    hi = (int)r->n - 1;
    if (hi < 0)
        return;
    while (lo < hi) { /* the last symbol at or below a */
        int mid = (lo + hi + 1) / 2;
        if (!coop_crash_read(s_crash_symbol + r->syms + (u32)mid * sizeof(CoopSymbol), &s_crash_one, sizeof(s_crash_one)))
            return;
        if (s_crash_one.addr <= (a & ~1u))
            lo = mid;
        else
            hi = mid - 1;
    }
    if (!coop_crash_read(s_crash_symbol + r->syms + (u32)lo * sizeof(CoopSymbol), &s_crash_one, sizeof(s_crash_one)) || s_crash_one.addr > (a & ~1u) ||
        s_crash_one.leaf == COOP_CR_TOKEN_NONE) /* (past a function's end: data) */
        return;
    {
        u32 off = (a & ~1u) - s_crash_one.addr, leaf = s_crash_one.leaf, pre = s_crash_one.pre;
        char tail[12];
        int room = max;
        coop_crash_format(tail, sizeof(tail), "+%X", off);
        for (n = 0; tail[n]; n++)
            room--;
        n = 0;
        if (pre != COOP_CR_TOKEN_NONE) {
            n = coop_crash_token(pre, d, room);
            if (n + 2 < room) {
                d[n++] = ':';
                d[n++] = ':';
                d[n] = 0;
            }
        }
        n += coop_crash_token(leaf, d + n, room - n);
        coop_crash_cat(d, max, tail);
    }
}

/* ---- the text: a 32x24 map of the debug font's codes (ASCII), a blank
   column on each side (a screen's edge cuts into its outer columns) */
#define COOP_CR_COLS 32
#define COOP_CR_ROWS 24
#define COOP_CR_LEFT  1
#define COOP_CR_RIGHT (COOP_CR_COLS - 1) /* (the first column past the text) */
#define COOP_CR_WIDTH (COOP_CR_RIGHT - COOP_CR_LEFT)
#define COOP_CR_MAP  (32 * 32)
#define COOP_CR_SPACE ' '
static u16 *s_crash_map; /* (in sCrMem) */
#define COOP_CR_MAP_BYTES (COOP_CR_MAP * 2)
static char s_crash_line[COOP_CR_COLS + 8];
static char s_crash_name[COOP_CR_NAME];
static void coop_crash_put(int row, int col, const char *s) {
    for (; *s && col < COOP_CR_RIGHT; s++, col++)
        s_crash_map[row * COOP_CR_COLS + col] = (u16)(u8)*s;
}
static void coop_crash_row(int row, const char *fmt, ...) {
    char *args = (char *)(((u32)&fmt & ~3u) + 4);
    vsnprintf(s_crash_line, sizeof(s_crash_line), fmt, args);
    coop_crash_put(row, COOP_CR_LEFT, s_crash_line);
}
/* a code address and its name under it */
static void coop_crash_at(int row, const char *what, u32 a, int names) {
    int o = coop_crash_overlay_at(a & ~1u);
    if (o >= 0)
        coop_crash_row(row, "%-4s %08X  ov@%X", what, a, s_crash_overlay[o].rom);
    else
        coop_crash_row(row, "%-4s %08X", what, a);
    s_crash_name[0] = 0;
    if (names)
        coop_crash_name(a, s_crash_name, COOP_CR_WIDTH); /* (indented by one) */
    if (s_crash_name[0])
        coop_crash_put(row + 1, COOP_CR_LEFT + 1, s_crash_name);
}

/* ---- the code for tools/crash_decode.py: the fields below, a CRC-8, in
   base 32: the digits and the letters but G I L O (a photo of the debug
   font: G too close to 6, I and L to 1, O to 0) */
#define COOP_CR_CODE_BYTES 22
#define COOP_CR_CODE_CHARS 36 /* ceil(22 * 8 / 5) */
#define COOP_CR_CRC_POLY   0x07
#define COOP_CR_CRC_TOP    0x80 /* (its top bit) */
#define COOP_CR_B32_BITS   5
static const char s_crash_b_32[] = "0123456789ABCDEFHJKMNPQRSTUVWXYZ";
static u8 s_crash_bytes[COOP_CR_CODE_BYTES];
static char s_crash_code[COOP_CR_CODE_CHARS + 1];
static int coop_crash_put_8(int i, u32 v) { s_crash_bytes[i] = (u8)v; return i + 1; }
static int coop_crash_put_16(int i, u32 v) { return coop_crash_put_8(coop_crash_put_8(i, v), v >> 8); }
static int coop_crash_put_32(int i, u32 v) { return coop_crash_put_16(coop_crash_put_16(i, v), v >> 16); }
static void coop_crash_make_code(void) {
    int i = 0, k, bits = 0, n = 0;
    u32 acc = 0;
    u8 crc = 0;
    i = coop_crash_put_16(i, COOP_PROTO); /* (the build: its symbol table's) */
    i = coop_crash_put_8(i, s_crash.type);
    i = coop_crash_put_32(i, s_crash.pc);
    i = coop_crash_put_32(i, s_crash.lr);
    i = coop_crash_put_32(i, s_crash.addr);
    i = coop_crash_put_16(i, s_crash.actor);
    i = coop_crash_put_8(i, (u8)s_crash.level);
    i = coop_crash_put_8(i, s_crash.ovPc);
    i = coop_crash_put_8(i, s_crash.ovLr);
    i = coop_crash_put_8(i, s_crash.where); /* (from v1.3.6: 21 bytes before) */
    for (k = 0; k < i; k++) {
        int b;
        crc ^= s_crash_bytes[k];
        for (b = 0; b < 8; b++)
            crc = (u8)((crc & COOP_CR_CRC_TOP) ? (crc << 1) ^ COOP_CR_CRC_POLY : crc << 1);
    }
    i = coop_crash_put_8(i, crc);
    for (k = 0; k < i; k++) {
        acc = acc << 8 | s_crash_bytes[k];
        bits += 8;
        while (bits >= COOP_CR_B32_BITS) {
            bits -= COOP_CR_B32_BITS;
            s_crash_code[n++] = s_crash_b_32[(acc >> bits) & 31];
        }
    }
    if (bits > 0)
        s_crash_code[n++] = s_crash_b_32[(acc << (COOP_CR_B32_BITS - bits)) & 31];
    s_crash_code[n] = 0;
}
/* the code in groups of 4, from character k, at most g groups */
static void coop_crash_code_row(int row, int k, int g) {
    int c = COOP_CR_LEFT + 2, j;
    for (j = 0; j < g && s_crash_code[k]; j++) {
        char grp[6];
        int m;
        for (m = 0; m < 4 && s_crash_code[k]; m++)
            grp[m] = s_crash_code[k++];
        grp[m] = 0;
        coop_crash_put(row, c, grp);
        c += m;
        if (j + 1 < g && s_crash_code[k])
            coop_crash_put(row, c++, "-");
    }
}

/* the slot of the overlay a code address is in, for the code */
static u8 coop_crash_overlay_code(u32 a) {
    int o = coop_crash_overlay_at(a & ~1u), g;
    if (o < 0 || s_crash_symbol == 0)
        return COOP_CR_NO_OV;
    for (g = 0; g < s_crash_symbol_header.regions && coop_crash_region_read(g); g++)
        if (s_crash_region.ov < COOP_CR_OV_ITCM && s_crash_region.rom == s_crash_overlay[o].rom)
            return (u8)s_crash_region.ov;
    return COOP_CR_NO_OV;
}

static const char *const s_crash_kind[] = {"", "DATA ABORT", "PREFETCH ABORT", "UNDEFINED", "FREEZE", "TERMINATE"};
/* the bottom screen's text (names: the card free to read the table) */
static void coop_crash_text(int names) {
    int i, r;
    for (i = 0; i < COOP_CR_MAP; i++)
        s_crash_map[i] = COOP_CR_SPACE;
    if (names)
        coop_crash_symbol_open();
    s_crash.ovPc = coop_crash_overlay_code(s_crash.pc);
    s_crash.ovLr = coop_crash_overlay_code(s_crash.lr);
    coop_crash_row(0, "CO-OP v%d.%d.%d  %s", COOP_VERSION_MAJOR, COOP_VERSION_MINOR, COOP_VERSION_PATCH,
               s_crash_kind[s_crash.type <= COOP_CR_TERMINATE ? s_crash.type : 0]);
    coop_crash_at(2, "PC", s_crash.pc, names);
    coop_crash_at(4, "LR", s_crash.lr, names);
    if (s_crash.addr != COOP_CR_NO_ADDR)
        coop_crash_row(6, "ADDR %08X", s_crash.addr);
    coop_crash_row(7, "SP   %08X  CPSR %08X", s_crash.sp, s_crash.cpsr);
    coop_crash_row(8, "THREAD %d  %s", s_crash.thread, s_crash.thumb ? "THUMB" : "ARM");
    r = 10;
    coop_crash_row(r++, "CALLS");
    for (i = 0; i < COOP_CR_BT && s_crash.bt[i] != 0 && r < 15; i++) {
        s_crash_name[0] = 0;
        if (names)
            coop_crash_name(s_crash.bt[i], s_crash_name, COOP_CR_WIDTH - 9); /* (after "%08X ") */
        coop_crash_row(r++, "%08X %s", s_crash.bt[i], s_crash_name);
    }
    if ((s_crash.where & COOP_CR_SCENE_MASK) == PROFILE_STAGE) {
        const char *stage = get_stage_debug_name();
        coop_crash_row(16, "LEVEL %d %s", s_crash.level, stage != 0 ? stage : "");
        coop_crash_row(17, "AREA %d  STAR %d  PROC %d", s_crash.area, s_crash.star, s_crash.proc);
    } else {
        coop_crash_row(16, "SCENE %s", s_crash_scene_names[s_crash.where & COOP_CR_SCENE_MASK]);
        coop_crash_row(17, "PROC %d", s_crash.proc);
    }
    {
        if (s_crash.actor == COOP_CR_NO_ACTOR) {
            coop_crash_row(18, "ACTOR -");
        } else {
            const char *actor = (const char *)get_actor_debug_name(s_crash.actor);
            coop_crash_row(18, "ACTOR %04X %s", s_crash.actor, actor != 0 ? actor : "");
        }
    }
    if (s_crash.where & COOP_CR_IN_SESSION)
        coop_crash_row(19, "FRAME %u  P%d %s", s_crash.frame, (s_crash.where >> COOP_CR_AID_SHIFT) + 1,
                       s_crash.where & COOP_CR_IN_HOST ? "HOST" : "GUEST");
    else
        coop_crash_row(19, "FRAME %u  NO SESSION", s_crash.frame);
    coop_crash_make_code();
    coop_crash_row(20, "CODE (tools/crash_decode.py)");
    coop_crash_code_row(21, 0, 5);
    coop_crash_code_row(22, 20, 4); /* (the last row left blank) */
}

/* ---- the debug font screen: both screens, no wait, no interrupt (an
   exception's or an interrupt's context) */
#define COOP_CR_WHITE 0x7fff
#define COOP_CR_INK   0x14a5 /* RGB(5, 5, 5): coop_error.cpp's ink */
#define COOP_CR_PLTT_COLORS 16
#define COOP_CR_FONT_BYTES  0x2000 /* g_debug_font_chars: 256 glyphs, 4bpp */
/* its '_' is a bar at mid-height, like '-': down to the bottom rows */
#define COOP_CR_GLYPH_WORDS 8 /* 8 rows of 8 pixels, 4bpp: a word a row */
#define COOP_CR_US_BAR      4 /* the bar's two rows */
#define COOP_CR_US_LOW      6
static void coop_crash_font_fix(void) {
    u32 *g = (u32 *)g_debug_font_chars + '_' * COOP_CR_GLYPH_WORDS;
    if (g[COOP_CR_US_LOW] == 0 && g[COOP_CR_US_BAR] != 0) {
        g[COOP_CR_US_LOW] = g[COOP_CR_US_BAR];
        g[COOP_CR_US_LOW + 1] = g[COOP_CR_US_BAR + 1];
        g[COOP_CR_US_BAR] = g[COOP_CR_US_BAR + 1] = 0;
    }
}
static u16 s_crash_palette[COOP_CR_PLTT_COLORS];
static const char *const s_crash_static_top[] = {
    "THE GAME CRASHED", "", "Take a photo of both screens", "and report it on GitHub:", "RoxasYTB/sm64ds-coop",
    "", "Then turn the console off", "and on.",
};
#define COOP_CR_STATIC_TOP 8 /* (COOP_CR_WIDTH columns at most) */
#define COOP_CR_STATIC_ROW 6
static void coop_crash_static(void) {
    int i;
    s_crash.state = COOP_CR_STATIC;
    coop_crash_font_fix();
    coop_crash_text(0);
    GX_DispOff();
    GXS_DispOff();
    GX_SetBankForBG(GX_VRAM_BG_128_A);
    GX_SetBankForSubBG(GX_VRAM_SUB_BG_128_C);
    GX_SetGraphicsMode(GX_DISPMODE_GRAPHICS, GX_BGMODE_0, GX_BG0_AS_2D);
    GXS_SetGraphicsMode(GX_BGMODE_0);
    GX_SetDispSelect(GX_DISP_SELECT_MAIN_SUB);
    GX_SetPower(GX_POWER_ALL); /* (both engines on, as each scene sets them: a stop anywhere) */
    G2_BlendNone();
    G2S_BlendNone();
    GX_SetMasterBrightness(0);
    GXS_SetMasterBrightness(0);
    G2_SetBG1Control(GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_16, GX_BG_SCRBASE_0x0000, GX_BG_CHARBASE_0x04000,
                     GX_BG_EXTPLTT_01);
    G2S_SetBG1Control(GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_16, GX_BG_SCRBASE_0x0000, GX_BG_CHARBASE_0x04000,
                      GX_BG_EXTPLTT_01);
    G2_SetBG1Offset(0, 0);
    G2S_SetBG1Offset(0, 0);
    s_crash_palette[0] = COOP_CR_WHITE;
    for (i = 1; i < COOP_CR_PLTT_COLORS; i++)
        s_crash_palette[i] = COOP_CR_INK;
    /* (CPU copies: no DMA to wait on) */
    MI_CpuCopy16(s_crash_palette, (void *)HW_BG_PLTT, sizeof(s_crash_palette));
    MI_CpuCopy16(s_crash_palette, (void *)HW_DB_BG_PLTT, sizeof(s_crash_palette));
    MI_CpuCopy32(g_debug_font_chars, G2_GetBG1CharPtr(), COOP_CR_FONT_BYTES);
    MI_CpuCopy32(g_debug_font_chars, G2S_GetBG1CharPtr(), COOP_CR_FONT_BYTES);
    MI_CpuCopy16(s_crash_map, G2S_GetBG1ScrPtr(), COOP_CR_MAP_BYTES);
    for (i = 0; i < COOP_CR_MAP; i++)
        s_crash_map[i] = COOP_CR_SPACE;
    for (i = 0; i < COOP_CR_STATIC_TOP; i++)
        coop_crash_put(COOP_CR_STATIC_ROW + i, COOP_CR_LEFT, i == 0 && s_crash.type == COOP_CR_FREEZE ? "THE GAME FROZE" : s_crash_static_top[i]);
    MI_CpuCopy16(s_crash_map, G2_GetBG1ScrPtr(), COOP_CR_MAP_BYTES);
    GX_SetVisiblePlane(GX_PLANEMASK_BG1);
    GXS_SetVisiblePlane(GX_PLANEMASK_BG1);
    GX_DispOn();
    GXS_DispOn();
}

/* ---- the crash thread */
#define COOP_CR_STACK_BYTES 0xc00 /* 3 KB: the error screen, the font loads, the sound (~1 KB seen) */
#define COOP_CR_PRIO        0
/* All of it in the actor index's block (coop_alist.cpp, 7.8 KB: its pool,
   hash and chains), lent at the crash: the map, the crash thread's stack, the
   exception's, the held ones'. */
#define COOP_CR_EX_STACK_BYTES 0x800 /* 2 KB (the plain screen in an interrupt: ~900 bytes seen) */
#define COOP_CR_MEM_BYTES (COOP_CR_MAP_BYTES + COOP_CR_STACK_BYTES + COOP_CR_EX_STACK_BYTES + COOP_CR_HOLD_BYTES)
/* (7,424: coop_alist.cpp's CoopActorIndexRoomFits holds this total too, the block's least size; a bigger total
   there as well, or coop_crash_boot finds no room and arms nothing) */
#define COOP_CR_MEM_ALIGN 8
extern "C" void *coop_actor_index_room(u32 *bytes);
extern "C" void coop_actor_index_lend(void);
extern "C" u32 g_coop_crash_exception_top; /* (for coop_crash_entry's asm) */
u32 g_coop_crash_exception_top;
static u32 s_crash_hold_top, s_crash_stack_top;
static OSThread s_crash_thread;
static OSThreadQueue s_crash_hold_q;
static u8 s_crash_armed, s_crash_full;
/* a held thread's next run: asleep for good (ARM: its context's CPSR says
   ARM, a Thumb build ran it as ARM words: an undefined instruction, the
   plain screen for every crash) */
#pragma push
#pragma thumb off
static void coop_crash_hold(void) {
    for (;;)
        OS_SleepThread(&s_crash_hold_q);
}
#pragma pop
#define COOP_CR_HOLD_CPSR HW_PSR_SYS_MODE /* ARM, interrupts on */
#define COOP_CR_HOLD_BYTES 0x100 /* one stack for all of them: none ever wakes */
static void coop_crash_hold_thread(OSThread *t) {
    if (t == 0 || t == &s_crash_thread || t == &OSi_IdleThread)
        return;
    t->context.pc_plus4 = (u32)coop_crash_hold + COOP_CR_WORD; /* (OS_LoadContext returns to pc_plus4 - 4) */
    t->context.cpsr = COOP_CR_HOLD_CPSR;
    t->context.sp = s_crash_hold_top;
}
static OSThread *s_crash_crashed;
static void coop_crash_thread_main(void *) {
    s_crash.state = COOP_CR_SHOWING;
    if (s_crash.type == COOP_CR_FREEZE) {
        const OSContext *c = &OSi_LauncherThread.context;
        s_crash.pc = c->pc_plus4 - COOP_CR_WORD;
        s_crash.lr = c->lr;
        s_crash.sp = c->sp;
        s_crash.cpsr = c->cpsr;
        s_crash.thumb = (c->cpsr & HW_PSR_THUMB_STATE) != 0;
        s_crash.addr = COOP_CR_NO_ADDR;
        s_crash.thread = (u8)OSi_LauncherThread.id;
        s_crash_crashed = &OSi_LauncherThread;
        coop_crash_game();
        coop_crash_backtrace(s_crash.sp);
    }
    coop_crash_hold_thread(s_crash_crashed);
    coop_crash_hold_thread(&OSi_LauncherThread);
    coop_log(285, s_crash.type, (int)s_crash.pc, (int)s_crash.lr);
    coop_crash_text(1);
    coop_crash_font_fix();
    coop_error_crash(s_crash.type == COOP_CR_FREEZE, s_crash_map); /* (never returns) */
}

/* the crash thread, made now on its lent stack (from the exception, or the
   alarm: an interrupt) and run first */
static void coop_crash_start(void) {
    OS_CreateThread(&s_crash_thread, coop_crash_thread_main, 0, (void *)s_crash_stack_top, COOP_CR_STACK_BYTES, COOP_CR_PRIO);
    OS_WakeupThreadDirect(&s_crash_thread);
}

/* ---- the exception */
extern "C" void GameExceptionHandler(u32 context, void *arg);
#if COOP_LOG
extern "C" void coop_crash_log_exception(u32 context); /* (coop_native.cpp: the journal's lines) */
#endif
/* a crash's start, an exception's or a stop's: one at a time (one in its
   handling: the plain screen, at once) */
#pragma dont_inline on
static void coop_crash_begin(void) {
    coop_actor_index_lend(); /* (its pool is this stack already) */
    if (s_crash.state != COOP_CR_IDLE) { /* (a crash in the crash's handling) */
        if (s_crash.state != COOP_CR_STATIC)
            coop_crash_static();
        for (;;)
            ;
    }
    s_crash.state = COOP_CR_WOKEN;
    s_crash.addr = COOP_CR_NO_ADDR;
    s_crash_crashed = *OSi_CurrentThreadPtr;
    s_crash.thread = s_crash_crashed != 0 ? (u8)s_crash_crashed->id : 0;
}
/* and its end: the game's state, the calls under it, then the crash
   thread, unless in an interrupt (no switch there) or in it: the plain
   screen then */
static void coop_crash_end(u32 sp, u32 cpsr) {
    coop_crash_game();
    coop_crash_backtrace(sp);
    if (s_crash_full && (cpsr & HW_PSR_CPU_MODE_MASK) != HW_PSR_IRQ_MODE && OSi_ThreadInfo.irqDepth == 0 &&
        s_crash_crashed != &s_crash_thread)
        coop_crash_start(); /* (not in an interrupt: the switch is at once) */
    if (s_crash.state == COOP_CR_WOKEN)
        coop_crash_static();
    for (;;)
        ;
}
#pragma dont_inline reset
extern "C" void coop_crash_exception(u32 context, void *arg) {
    const CoopExceptionContext *x = (const CoopExceptionContext *)context;
    u32 at;
#if COOP_LOG
    coop_crash_log_exception(context);
#endif
    if (!s_crash_armed) {
        GameExceptionHandler(context, arg); /* (the game's: not armed yet) */
        return;
    }
    coop_crash_begin();
    s_crash.cpsr = x->cpsr;
    s_crash.thumb = (x->cpsr & HW_PSR_THUMB_STATE) != 0;
    s_crash.sp = x->sp;
    s_crash.lr = x->lr;
    if ((x->mode & HW_PSR_CPU_MODE_MASK) == HW_PSR_UNDEF_MODE) {
        s_crash.type = COOP_CR_UNDEF;
        s_crash.pc = x->pc - (s_crash.thumb ? 2 : COOP_CR_WORD);
    } else if (!coop_crash_is_code(x->pc - COOP_CR_WORD)) {
        s_crash.type = COOP_CR_PREFETCH; /* (its fetch failed: no code there) */
        s_crash.pc = x->pc - COOP_CR_WORD;
    } else if (coop_crash_blx_fix(x)) {
        s_crash.thumb = (s_crash.pc & 1) != 0;
        s_crash.pc &= ~1u;
    } else {
        s_crash.type = COOP_CR_DATA;
        s_crash.pc = at = x->pc - COOP_CR_ARM_PC_AHEAD;
        if (coop_crash_is_code(at))
            s_crash.addr = s_crash.thumb ? coop_crash_thumb_address(*(const u16 *)at, x->r, x->sp, at)
                                 : coop_crash_arm_address(*(const u32 *)at, x->r, x->sp, x->lr, at);
    }
    coop_crash_end(x->sp, x->cpsr);
}

/* ---- OS_Terminate: a heap's fail-fast (Heap_t::allocate, an allocation it
   cannot make, such as the title's face demo 10 KB short) and the SDK's own
   stops. Retail goes on to GameExceptionHandler, whose screen
   (run_crash_screen_frame) shows only after a key sequence: the console
   would look frozen, at the title as in a level. coop_crash_boot puts a jump to
   coop_crash_terminate over OS_Terminate's first two words: the crash screen
   then, as for an exception (the call's place, the calls under it; the crash
   thread's screen, or in an interrupt the plain one), each one set up from
   scratch whatever the display was: master brightness, the display modes,
   both screens. */
extern "C" void coop_crash_terminated(u32 lr, u32 sp) {
    (void)OS_DisableInterrupts();
    coop_crash_begin();
    s_crash.type = COOP_CR_TERMINATE;
    s_crash.cpsr = (u32)OS_GetProcMode() | HW_PSR_IRQ_DISABLE;
    s_crash.thumb = (lr & 1) != 0;
    s_crash.lr = lr & ~1u;
    s_crash.pc = s_crash.lr - COOP_CR_WORD; /* (the call: a BL, 4 bytes in ARM and in Thumb) */
    s_crash.sp = sp;
    coop_crash_end(sp, s_crash.cpsr);
}
/* OS_Terminate's jump lands here: its caller's lr and sp kept, then the
   exception's stack (a caller's may be an interrupt's, a few hundred bytes) */
#pragma push
#pragma thumb off
extern "C" asm void coop_crash_terminate(void) {
    mov     r0, lr
    mov     r1, sp
    ldr     ip, =g_coop_crash_exception_top
    ldr     ip, [ip]
    cmp     ip, #0
    movne   sp, ip
    bl      coop_crash_terminated
}
#pragma pop
/* a jump over a retail function's first two words: ldr pc, [pc, #-4] and
   where to (an ARM or a Thumb target: ldr pc keeps its T bit) */
static void coop_crash_jump(void *fn, const void *to) {
    volatile u32 *f = (volatile u32 *)fn;
    if (((u32)fn & 3) != 0)
        return; /* (a Thumb function: no ARM words there) */
    f[1] = (u32)to;
    f[0] = COOP_ARM_LDR_PC_NEXT;
    DC_FlushRange((const void *)f, 2 * COOP_CR_WORD);
    IC_InvalidateRange((void *)f, 2 * COOP_CR_WORD);
}

/* ---- the freeze watchdog */
#define COOP_CR_TICK_MS    250
#define COOP_CR_FREEZE_MS  6000
#define COOP_CR_SHOW_MS    3000
#define COOP_CR_OS_TICKS_MS_NUM 33514 /* OS ticks: the bus clock / 64 (coop_four.cpp's) */
#define COOP_CR_OS_TICKS_MS_DEN 64
#define COOP_CR_TICK ((s64)COOP_CR_TICK_MS * COOP_CR_OS_TICKS_MS_NUM / COOP_CR_OS_TICKS_MS_DEN)
static OSAlarm s_crash_alarm;
static s32 s_crash_gt;
static u16 s_crash_stuck, s_crash_show;
static void coop_crash_alarm(void *) {
    const OSThread *m = &OSi_LauncherThread;
    if (s_crash.state == COOP_CR_IDLE) {
        int waits = m->state == OS_THREAD_STATE_WAITING && (((g_frame_thread_queue | g_v_blank_thread_queue) >> m->id) & 1);
        if (!coop_is_active() || coop_error_on() || waits || g_global_timer != s_crash_gt) {
            s_crash_gt = g_global_timer;
            s_crash_stuck = 0;
        } else if (++s_crash_stuck >= COOP_CR_FREEZE_MS / COOP_CR_TICK_MS) {
            s_crash.type = COOP_CR_FREEZE;
            s_crash.state = COOP_CR_WOKEN;
            coop_actor_index_lend();
            coop_crash_start(); /* (the switch as the interrupt returns) */
        }
    } else if (s_crash.state != COOP_CR_STATIC && !coop_error_on() && ++s_crash_show >= COOP_CR_SHOW_MS / COOP_CR_TICK_MS) {
        coop_crash_static(); /* (the screen not up: a load stuck) */
    }
    if (s_crash.state != COOP_CR_STATIC)
        OS_SetAlarm(&s_crash_alarm, COOP_CR_TICK, coop_crash_alarm, 0);
}

/* The SDK calls the handler on the stack that ends at the ITCM's end
   (0x02000000 down): a few hundred bytes above the co-op's ITCM code
   (coop_native's at its top), too few for this handler or the game's. Its
   own stack first (a second exception starts it over: the first one never
   returns); the SDK's before it is armed. */
#pragma push
#pragma thumb off
extern "C" asm void coop_crash_entry(u32 context, void *arg) {
    ldr     ip, =g_coop_crash_exception_top
    ldr     ip, [ip]
    cmp     ip, #0
    moveq   ip, sp
    mov     r2, sp
    mov     sp, ip
    stmdb   sp!, {r2, lr}
    bl      coop_crash_exception
    ldmia   sp!, {r2, lr}
    mov     sp, r2
    bx      lr
}
#pragma pop

/* at boot (NitroMain, mods/main.cpp, in place of the game's handler): all of
   it set up, once. The pool is .bss (there from the start), the alarms are
   up (OS_InitAlarm just before). Until coop_crash_arm, the plain screen alone:
   the full one needs the game's files, font and sound (the boot job's). */
extern "C" void coop_crash_boot(void) {
    u32 n, m = (u32)coop_actor_index_room(&n), lo = (m + COOP_CR_MEM_ALIGN - 1) & ~(COOP_CR_MEM_ALIGN - 1);
    OS_SetUserExceptionHandler(coop_crash_entry, &OSi_LauncherThread); /* (the game's own argument; the game's handler while not armed) */
    if (!OS_IsAlarmAvailable() || lo + COOP_CR_MEM_BYTES > m + n)
        return;
    s_crash_armed = 1;
    coop_crash_jump((void *)OS_Terminate, (const void *)coop_crash_terminate); /* (from now: its stops on our screen) */
    s_crash_map = (u16 *)lo; /* (the addresses only: nothing written there before the crash) */
    s_crash_stack_top = lo += COOP_CR_MAP_BYTES + COOP_CR_STACK_BYTES;
    g_coop_crash_exception_top = lo += COOP_CR_EX_STACK_BYTES;
    s_crash_hold_top = lo + COOP_CR_HOLD_BYTES;
    s_crash_gt = g_global_timer;
    OS_CreateAlarm(&s_crash_alarm);
    OS_SetAlarm(&s_crash_alarm, COOP_CR_TICK, coop_crash_alarm, 0);
}

/* every frame from the boot scene on (coop_tick): the full screen from now */
extern "C" void coop_crash_arm(void) { s_crash_full = s_crash_armed; }

#if COOP_DEBUG
/* the lab's (cmd 8, coop_native.cpp): a crash or a freeze on purpose */
#define COOP_CR_TEST_DATA     1
#define COOP_CR_TEST_PREFETCH 2
#define COOP_CR_TEST_UNDEF    3
#define COOP_CR_TEST_BUSY     4
#define COOP_CR_TEST_SLEEP    5
#define COOP_CR_TEST_IRQ      6 /* a data abort in an alarm (an interrupt): the plain screen */
#define COOP_CR_TEST_TERMINATE 7 /* OS_Terminate: our screen, not retail's hidden one */
#define COOP_CR_TEST_FAIL_FAST 8 /* an allocation no heap can make: Heap_t::allocate's fail-fast */
#define COOP_CR_TEST_TOO_BIG  0x00800000 /* 8 MB: more than the whole main RAM's heaps */
#define COOP_CR_TEST_IRQ_TICKS 1000
#define COOP_CR_TEST_NOWHERE  0x10000000 /* no memory there (the protection unit's) */
#define COOP_CR_TEST_UNDEF_OP 0xe7f000f0 /* ARM's permanently undefined */
static OSThreadQueue s_crash_test_q;
static volatile u32 s_crash_test_spin;
typedef void (*CoopCrashFn)(void);
static const u32 s_crash_test_undef[] = {COOP_CR_TEST_UNDEF_OP, COOP_CR_TEST_UNDEF_OP};
static OSAlarm s_crash_test_alarm;
static void coop_crash_test_irq(void *) {
    s_crash_test_spin = *(volatile u32 *)COOP_CR_TEST_NOWHERE;
}
/* (the Thumb trial: ARM, its undefined instruction is called with a BL, an ARM word) */
#pragma push
#pragma thumb off
extern "C" void coop_crash_test(u32 kind) {
    if (kind == COOP_CR_TEST_DATA)
        s_crash_test_spin = *(volatile u32 *)COOP_CR_TEST_NOWHERE;
    else if (kind == COOP_CR_TEST_PREFETCH)
        ((CoopCrashFn)COOP_CR_TEST_NOWHERE)();
    else if (kind == COOP_CR_TEST_UNDEF)
        ((CoopCrashFn)s_crash_test_undef)();
    else if (kind == COOP_CR_TEST_BUSY)
        for (;;)
            s_crash_test_spin++;
    else if (kind == COOP_CR_TEST_SLEEP)
        for (;;)
            OS_SleepThread(&s_crash_test_q);
    else if (kind == COOP_CR_TEST_TERMINATE)
        OS_Terminate();
    else if (kind == COOP_CR_TEST_FAIL_FAST)
        (void)Memory::allocate(COOP_CR_TEST_TOO_BIG);
    else if (kind == COOP_CR_TEST_IRQ) {
        OS_CreateAlarm(&s_crash_test_alarm);
        OS_SetAlarm(&s_crash_test_alarm, COOP_CR_TEST_IRQ_TICKS, coop_crash_test_irq, 0);
    }
}
#pragma pop
#endif
