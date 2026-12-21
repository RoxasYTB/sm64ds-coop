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
     hundred bytes free: Coop_CrashEntry moves to its own first. It keeps the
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
   no sound, no wait (Coop_CrStatic).

   Armed on the first frame (Coop_CrashArm, coop_native.cpp). Its buffers
   (the text, the crash thread's stack, the exception's, the held threads')
   take no room in play: they are the actor index's pool, lent at the crash
   (coop_alist.cpp Coop_AiRoom), and the crash thread is made then. The
   freeze watchdog only in a session. */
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

extern "C" {
void Coop_ErrorCrash(int freeze, const u16 *sub);
int Coop_ErOn(void);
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

/* ---- the kinds */
#define COOP_CR_DATA     1 /* data abort: a load or store */
#define COOP_CR_PREFETCH 2 /* prefetch abort: a jump to no code */
#define COOP_CR_UNDEF    3 /* undefined instruction */
#define COOP_CR_FREEZE   4
/* sCr.state */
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
struct CoopExCtx {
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
};
static CoopCrash sCr;
/* the loaded overlays (_ISDbgLib_RegistOverlayInfo: RAM address, the file's ROM offset, size) */
struct CoopCrOv {
    u32 ram, rom, size;
};
static CoopCrOv sCrOv[COOP_CR_OVS];

/* ---- the overlays as they load (coop_isd.cpp) */
extern "C" void Coop_CrashOvIn(u32 ram, u32 rom, u32 size) {
    int i, free = -1;
    for (i = 0; i < COOP_CR_OVS; i++) {
        if (sCrOv[i].size != 0 && sCrOv[i].ram == ram)
            break;
        if (sCrOv[i].size == 0 && free < 0)
            free = i;
    }
    if (i == COOP_CR_OVS)
        i = free;
    if (i < 0)
        return;
    sCrOv[i].ram = ram;
    sCrOv[i].rom = rom;
    sCrOv[i].size = size;
}
extern "C" void Coop_CrashOvOut(u32 ram) {
    int i;
    for (i = 0; i < COOP_CR_OVS; i++)
        if (sCrOv[i].size != 0 && sCrOv[i].ram == ram)
            sCrOv[i].size = 0;
}
/* the overlay slot a code address is in, -1 for none */
static int Coop_CrOvAt(u32 a) {
    int i;
    for (i = 0; i < COOP_CR_OVS; i++)
        if (sCrOv[i].size != 0 && a - sCrOv[i].ram < sCrOv[i].size)
            return i;
    return -1;
}
static int Coop_CrIsCode(u32 a) {
    return (a >= (u32)ARM9_TEXT_START && a < (u32)ARM9_TEXT_END) || (a >= (u32)ITCM_TEXT_START && a < (u32)ITCM_TEXT_END) ||
           Coop_CrOvAt(a) >= 0;
}
static int Coop_CrIsRam(u32 a) { return a >= HW_MAIN_MEM && a < HW_MAIN_MEM_END; }

/* ---- a data abort's address: the load or store's (ARM9: no fault address
   register), from its instruction and the registers. The ARM9 restores the
   base register of an aborted transfer. */
#define COOP_CR_REG_SP 13
#define COOP_CR_REG_LR 14
#define COOP_CR_REG_PC 15
#define COOP_CR_ARM_PC_AHEAD   8
#define COOP_CR_THUMB_PC_AHEAD 4
static u32 Coop_CrReg(const u32 *r, u32 sp, u32 lr, u32 pc, int n) {
    return n < COOP_CR_REG_SP ? r[n] : n == COOP_CR_REG_SP ? sp : n == COOP_CR_REG_LR ? lr : pc;
}
#define COOP_CR_BITS(v, hi, lo) (((v) >> (lo)) & ((1u << ((hi) - (lo) + 1)) - 1))
#define COOP_CR_SHIFT_LSL 0
#define COOP_CR_SHIFT_LSR 1
#define COOP_CR_SHIFT_ASR 2
#define COOP_CR_WORD_BITS 32
static u32 Coop_CrShifted(u32 v, int type, int n) {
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
static u32 Coop_CrArmAddr(u32 op, const u32 *r, u32 sp, u32 lr, u32 at) {
    u32 pc = at + COOP_CR_ARM_PC_AHEAD, base = Coop_CrReg(r, sp, lr, pc, COOP_CR_BITS(op, 19, 16)), off;
    if ((op & COOP_CR_ARM_SDT_MASK) == COOP_CR_ARM_SDT) {
        if (op & COOP_CR_ARM_I_SDT)
            off = Coop_CrShifted(Coop_CrReg(r, sp, lr, pc, COOP_CR_BITS(op, 3, 0)), COOP_CR_BITS(op, 6, 5), COOP_CR_BITS(op, 11, 7));
        else
            off = COOP_CR_BITS(op, 11, 0);
    } else if ((op & COOP_CR_ARM_HDT_MASK) == COOP_CR_ARM_HDT && (op & COOP_CR_ARM_SWP_BITS) != 0) {
        off = (op & COOP_CR_ARM_I_HDT) ? (COOP_CR_BITS(op, 11, 8) << 4 | COOP_CR_BITS(op, 3, 0))
                                       : Coop_CrReg(r, sp, lr, pc, COOP_CR_BITS(op, 3, 0));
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
static u32 Coop_CrThumbAddr(u32 op, const u32 *r, u32 sp, u32 at) {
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
static int Coop_CrIsReturn(u32 w) {
    if (!Coop_CrIsCode(w & ~1u))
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
static void Coop_CrBacktrace(u32 sp) {
    int i, n = 0;
    for (i = 0; i < COOP_CR_BT; i++)
        sCr.bt[i] = 0;
    if ((sp & 3) || !Coop_CrIsRam(sp))
        return;
    for (i = 0; i < COOP_CR_BT_SCAN && n < COOP_CR_BT; i++) {
        u32 at = sp + (u32)i * COOP_CR_WORD, w;
        if (!Coop_CrIsRam(at))
            break;
        w = *(const u32 *)at;
        if (w != sCr.lr && Coop_CrIsReturn(w) && (n == 0 || w != sCr.bt[n - 1]))
            sCr.bt[n++] = w;
    }
}

/* melonDS (its BLX by register): a BLX to no code takes the prefetch abort
   inside the jump, then writes its return address in the abort mode's lr:
   the abort's return is past the BLX (odd: a Thumb one, the state already
   ARM), the target lost but in its register. That case found again: the
   instruction before is a BLX by register to no code, the one before it no
   access to memory. */
static int Coop_CrBlxFix(const CoopExCtx *x) {
    u32 ret = x->pc, at, to;
    if (ret & 1) {
        u16 h;
        at = (ret & ~1u) - 2;
        if (!Coop_CrIsCode(at))
            return 0;
        h = *(const u16 *)at;
        if ((h & COOP_CR_THUMB_BLXR_MASK) != COOP_CR_THUMB_BLXR)
            return 0;
        to = Coop_CrReg(x->r, x->sp, x->lr, at + COOP_CR_THUMB_PC_AHEAD, COOP_CR_BITS(h, 6, 3));
    } else {
        u32 op;
        at = ret - COOP_CR_WORD;
        if (!Coop_CrIsCode(at) || !Coop_CrIsCode(at - COOP_CR_WORD))
            return 0;
        op = *(const u32 *)at;
        if ((op & COOP_CR_ARM_BLXR_MASK) != COOP_CR_ARM_BLXR ||
            Coop_CrArmAddr(*(const u32 *)(at - COOP_CR_WORD), x->r, x->sp, x->lr, at - COOP_CR_WORD) != COOP_CR_NO_ADDR)
            return 0;
        to = Coop_CrReg(x->r, x->sp, x->lr, at + COOP_CR_ARM_PC_AHEAD, COOP_CR_BITS(op, 3, 0));
    }
    if (Coop_CrIsCode(to & ~1u))
        return 0;
    sCr.type = COOP_CR_PREFETCH;
    sCr.pc = to;
    sCr.lr = ret;
    return 1;
}

/* ---- the game's state at the crash */
#define COOP_CR_NO_ACTOR U16_MAX /* none running, none spawning */
static void Coop_CrGame(void) {
    sCr.frame = (u32)g_global_timer;
    sCr.actor = g_executing_process_node != 0 ? ((FLiNdBaPrC *)g_executing_process_node)->owner->actor_id_value : g_current_spawn_id;
    sCr.level = g_current_sublevel;
    sCr.area = g_current_area_id;
    sCr.star = g_current_star_id;
    sCr.proc = (u8)FManagerC::m_now_loop_proc;
}

/* ---- text helpers */
static void Coop_CrFmt(char *d, int n, const char *fmt, ...) {
    char *args = (char *)(((u32)&fmt & ~3u) + 4); /* (fatal_error_screen.cpp screen_printf's) */
    vsnprintf(d, (size_t)n, fmt, args);
}
static void Coop_CrCat(char *d, int max, const char *s) {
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
struct CoopSymHdr {
    char magic[4];
    u16 version, regions;
    u32 tokens, tokensLen;
    u16 proto, pad; /* the build's COOP_PROTO */
};
struct CoopSymRegion {
    u16 ov, pad;
    u32 start, end, rom, syms, n;
};
struct CoopSym {
    u32 addr, pre, leaf;
};
static u32 sCrSym;   /* the table's ROM offset, 0: none */
static CoopSymHdr sCrSymHdr;
static CoopSymRegion sCrReg; /* (read one at a time: no 3 KB table in RAM) */
static CoopSym sCrOne;
static char sCrTok[COOP_CR_NAME];
/* a read of the ROM (the card's CPU reads, the file system's lock), 0 if the card is taken */
static int Coop_CrRead(u32 rom, void *dst, u32 len) {
    CARDiCommon *c = &g_card_common;
    if ((c->flag & CARD_STAT_BUSY) || (c->lock_owner != COOP_CR_LOCK_FREE && c->lock_owner != (int)g_fs_card_lock_id))
        return 0;
    CARD_LockRom((u16)g_fs_card_lock_id);
    CARDi_ReadRom(COOP_CR_NO_DMA, (const void *)rom, dst, len, 0, 0, 0);
    CARD_UnlockRom((u16)g_fs_card_lock_id);
    return 1;
}
static void Coop_CrSymOpen(void) {
    u32 used = *(const u32 *)(HW_ROM_HEADER_BUF + COOP_CR_HDR_USED);
    u32 at = (used + COOP_CR_SIGNATURE + COOP_CR_PAGE - 1) & ~(COOP_CR_PAGE - 1);
    sCrSym = 0;
    if (!Coop_CrRead(at, &sCrSymHdr, sizeof(sCrSymHdr)))
        return;
    if (sCrSymHdr.magic[0] != COOP_CR_MAGIC0 || sCrSymHdr.magic[1] != COOP_CR_MAGIC1 || sCrSymHdr.magic[2] != COOP_CR_MAGIC2 ||
        sCrSymHdr.magic[3] != COOP_CR_MAGIC3 || sCrSymHdr.regions > COOP_CR_REGIONS ||
        sCrSymHdr.version != COOP_CR_SYM_VERSION || sCrSymHdr.proto != COOP_PROTO)
        return; /* (another build's table: no names rather than wrong ones) */
    sCrSym = at;
}
static int Coop_CrRegionRead(int i) {
    return Coop_CrRead(sCrSym + sizeof(sCrSymHdr) + (u32)i * sizeof(CoopSymRegion), &sCrReg, sizeof(sCrReg));
}
/* the region of a code address into sCrReg (the ARM9, the ITCM, or the overlay loaded there), 0: none */
static int Coop_CrRegion(u32 a) {
    int i, o = Coop_CrOvAt(a);
    for (i = 0; i < sCrSymHdr.regions; i++) {
        if (!Coop_CrRegionRead(i))
            return 0;
        if (a < sCrReg.start || a >= sCrReg.end)
            continue;
        if (sCrReg.ov == COOP_CR_OV_MAIN || sCrReg.ov == COOP_CR_OV_ITCM)
            return 1;
        if (o >= 0 && sCrReg.rom == sCrOv[o].rom)
            return 1;
    }
    return 0;
}
static int Coop_CrToken(u32 off, char *d, int max) {
    int i;
    if (!Coop_CrRead(sCrSym + sCrSymHdr.tokens + off, sCrTok, sizeof(sCrTok)))
        return 0;
    for (i = 0; i < max - 1 && i < (int)sizeof(sCrTok) && sCrTok[i]; i++)
        d[i] = sCrTok[i];
    d[i] = 0;
    return i;
}
/* "Class::method+1C" (at most max - 1 characters, the name cut short
   before its offset), "" if unknown */
static void Coop_CrName(u32 a, char *d, int max) {
    int lo, hi, n;
    const CoopSymRegion *r = &sCrReg;
    d[0] = 0;
    if (sCrSym == 0 || !Coop_CrRegion(a & ~1u))
        return;
    lo = 0;
    hi = (int)r->n - 1;
    if (hi < 0)
        return;
    while (lo < hi) { /* the last symbol at or below a */
        int mid = (lo + hi + 1) / 2;
        if (!Coop_CrRead(sCrSym + r->syms + (u32)mid * sizeof(CoopSym), &sCrOne, sizeof(sCrOne)))
            return;
        if (sCrOne.addr <= (a & ~1u))
            lo = mid;
        else
            hi = mid - 1;
    }
    if (!Coop_CrRead(sCrSym + r->syms + (u32)lo * sizeof(CoopSym), &sCrOne, sizeof(sCrOne)) || sCrOne.addr > (a & ~1u) ||
        sCrOne.leaf == COOP_CR_TOKEN_NONE) /* (past a function's end: data) */
        return;
    {
        u32 off = (a & ~1u) - sCrOne.addr, leaf = sCrOne.leaf, pre = sCrOne.pre;
        char tail[12];
        int room = max;
        Coop_CrFmt(tail, sizeof(tail), "+%X", off);
        for (n = 0; tail[n]; n++)
            room--;
        n = 0;
        if (pre != COOP_CR_TOKEN_NONE) {
            n = Coop_CrToken(pre, d, room);
            if (n + 2 < room) {
                d[n++] = ':';
                d[n++] = ':';
                d[n] = 0;
            }
        }
        n += Coop_CrToken(leaf, d + n, room - n);
        Coop_CrCat(d, max, tail);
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
static u16 *sCrMap; /* (in sCrMem) */
#define COOP_CR_MAP_BYTES (COOP_CR_MAP * 2)
static char sCrLine[COOP_CR_COLS + 8];
static char sCrName[COOP_CR_NAME];
static void Coop_CrPut(int row, int col, const char *s) {
    for (; *s && col < COOP_CR_RIGHT; s++, col++)
        sCrMap[row * COOP_CR_COLS + col] = (u16)(u8)*s;
}
static void Coop_CrRow(int row, const char *fmt, ...) {
    char *args = (char *)(((u32)&fmt & ~3u) + 4);
    vsnprintf(sCrLine, sizeof(sCrLine), fmt, args);
    Coop_CrPut(row, COOP_CR_LEFT, sCrLine);
}
/* a code address and its name under it */
static void Coop_CrAt(int row, const char *what, u32 a, int names) {
    int o = Coop_CrOvAt(a & ~1u);
    if (o >= 0)
        Coop_CrRow(row, "%-4s %08X  ov@%X", what, a, sCrOv[o].rom);
    else
        Coop_CrRow(row, "%-4s %08X", what, a);
    sCrName[0] = 0;
    if (names)
        Coop_CrName(a, sCrName, COOP_CR_WIDTH); /* (indented by one) */
    if (sCrName[0])
        Coop_CrPut(row + 1, COOP_CR_LEFT + 1, sCrName);
}

/* ---- the code for tools/crash_decode.py: the fields below, a CRC-8, in
   base 32: the digits and the letters but G I L O (a photo of the debug
   font: G too close to 6, I and L to 1, O to 0) */
#define COOP_CR_CODE_BYTES 21
#define COOP_CR_CODE_CHARS 34 /* ceil(21 * 8 / 5) */
#define COOP_CR_CRC_POLY   0x07
#define COOP_CR_CRC_TOP    0x80 /* (its top bit) */
#define COOP_CR_B32_BITS   5
static const char sCrB32[] = "0123456789ABCDEFHJKMNPQRSTUVWXYZ";
static u8 sCrBytes[COOP_CR_CODE_BYTES];
static char sCrCode[COOP_CR_CODE_CHARS + 1];
static int Coop_CrPut8(int i, u32 v) { sCrBytes[i] = (u8)v; return i + 1; }
static int Coop_CrPut16(int i, u32 v) { return Coop_CrPut8(Coop_CrPut8(i, v), v >> 8); }
static int Coop_CrPut32(int i, u32 v) { return Coop_CrPut16(Coop_CrPut16(i, v), v >> 16); }
static void Coop_CrMakeCode(void) {
    int i = 0, k, bits = 0, n = 0;
    u32 acc = 0;
    u8 crc = 0;
    i = Coop_CrPut16(i, COOP_PROTO); /* (the build: its symbol table's) */
    i = Coop_CrPut8(i, sCr.type);
    i = Coop_CrPut32(i, sCr.pc);
    i = Coop_CrPut32(i, sCr.lr);
    i = Coop_CrPut32(i, sCr.addr);
    i = Coop_CrPut16(i, sCr.actor);
    i = Coop_CrPut8(i, (u8)sCr.level);
    i = Coop_CrPut8(i, sCr.ovPc);
    i = Coop_CrPut8(i, sCr.ovLr);
    for (k = 0; k < i; k++) {
        int b;
        crc ^= sCrBytes[k];
        for (b = 0; b < 8; b++)
            crc = (u8)((crc & COOP_CR_CRC_TOP) ? (crc << 1) ^ COOP_CR_CRC_POLY : crc << 1);
    }
    i = Coop_CrPut8(i, crc);
    for (k = 0; k < i; k++) {
        acc = acc << 8 | sCrBytes[k];
        bits += 8;
        while (bits >= COOP_CR_B32_BITS) {
            bits -= COOP_CR_B32_BITS;
            sCrCode[n++] = sCrB32[(acc >> bits) & 31];
        }
    }
    if (bits > 0)
        sCrCode[n++] = sCrB32[(acc << (COOP_CR_B32_BITS - bits)) & 31];
    sCrCode[n] = 0;
}
/* the code in groups of 4, from character k, at most g groups */
static void Coop_CrCodeRow(int row, int k, int g) {
    int c = COOP_CR_LEFT + 2, j;
    for (j = 0; j < g && sCrCode[k]; j++) {
        char grp[6];
        int m;
        for (m = 0; m < 4 && sCrCode[k]; m++)
            grp[m] = sCrCode[k++];
        grp[m] = 0;
        Coop_CrPut(row, c, grp);
        c += m;
        if (j + 1 < g && sCrCode[k])
            Coop_CrPut(row, c++, "-");
    }
}

/* the slot of the overlay a code address is in, for the code */
static u8 Coop_CrOvCode(u32 a) {
    int o = Coop_CrOvAt(a & ~1u), g;
    if (o < 0 || sCrSym == 0)
        return COOP_CR_NO_OV;
    for (g = 0; g < sCrSymHdr.regions && Coop_CrRegionRead(g); g++)
        if (sCrReg.ov < COOP_CR_OV_ITCM && sCrReg.rom == sCrOv[o].rom)
            return (u8)sCrReg.ov;
    return COOP_CR_NO_OV;
}

static const char *const sCrKind[] = {"", "DATA ABORT", "PREFETCH ABORT", "UNDEFINED", "FREEZE"};
/* the bottom screen's text (names: the card free to read the table) */
static void Coop_CrText(int names) {
    int i, r;
    const CoopRuntime *rt = COOP_RT;
    for (i = 0; i < COOP_CR_MAP; i++)
        sCrMap[i] = COOP_CR_SPACE;
    if (names)
        Coop_CrSymOpen();
    sCr.ovPc = Coop_CrOvCode(sCr.pc);
    sCr.ovLr = Coop_CrOvCode(sCr.lr);
    Coop_CrRow(0, "CO-OP v%X.%X.%X  %s", (COOP_PROTO >> 8) & 15, (COOP_PROTO >> 4) & 15, COOP_PROTO & 15,
               sCrKind[sCr.type <= COOP_CR_FREEZE ? sCr.type : 0]);
    Coop_CrAt(2, "PC", sCr.pc, names);
    Coop_CrAt(4, "LR", sCr.lr, names);
    if (sCr.addr != COOP_CR_NO_ADDR)
        Coop_CrRow(6, "ADDR %08X", sCr.addr);
    Coop_CrRow(7, "SP   %08X  CPSR %08X", sCr.sp, sCr.cpsr);
    Coop_CrRow(8, "THREAD %d  %s", sCr.thread, sCr.thumb ? "THUMB" : "ARM");
    r = 10;
    Coop_CrRow(r++, "CALLS");
    for (i = 0; i < COOP_CR_BT && sCr.bt[i] != 0 && r < 15; i++) {
        sCrName[0] = 0;
        if (names)
            Coop_CrName(sCr.bt[i], sCrName, COOP_CR_WIDTH - 9); /* (after "%08X ") */
        Coop_CrRow(r++, "%08X %s", sCr.bt[i], sCrName);
    }
    {
        const char *stage = get_stage_debug_name();
        Coop_CrRow(16, "LEVEL %d %s", sCr.level, stage != 0 ? stage : "");
        Coop_CrRow(17, "AREA %d  STAR %d  PROC %d", sCr.area, sCr.star, sCr.proc);
        if (sCr.actor == COOP_CR_NO_ACTOR) {
            Coop_CrRow(18, "ACTOR -");
        } else {
            const char *actor = (const char *)get_actor_debug_name(sCr.actor);
            Coop_CrRow(18, "ACTOR %04X %s", sCr.actor, actor != 0 ? actor : "");
        }
    }
    Coop_CrRow(19, "FRAME %u  P%d %s", sCr.frame, Coop_GetLocalAid() + 1, rt != 0 && rt->isHost ? "HOST" : "GUEST");
    Coop_CrMakeCode();
    Coop_CrRow(20, "CODE (tools/crash_decode.py)");
    Coop_CrCodeRow(21, 0, 5);
    Coop_CrCodeRow(22, 20, 4); /* (the last row left blank) */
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
static void Coop_CrFontFix(void) {
    u32 *g = (u32 *)g_debug_font_chars + '_' * COOP_CR_GLYPH_WORDS;
    if (g[COOP_CR_US_LOW] == 0 && g[COOP_CR_US_BAR] != 0) {
        g[COOP_CR_US_LOW] = g[COOP_CR_US_BAR];
        g[COOP_CR_US_LOW + 1] = g[COOP_CR_US_BAR + 1];
        g[COOP_CR_US_BAR] = g[COOP_CR_US_BAR + 1] = 0;
    }
}
static u16 sCrPal[COOP_CR_PLTT_COLORS];
static const char *const sCrStaticTop[] = {
    "THE GAME CRASHED", "", "Take a photo of both screens", "and report it on GitHub:", "RoxasYTB/sm64ds-coop",
    "", "Then turn the console off", "and on.",
};
#define COOP_CR_STATIC_TOP 8 /* (COOP_CR_WIDTH columns at most) */
#define COOP_CR_STATIC_ROW 6
static void Coop_CrStatic(void) {
    int i;
    sCr.state = COOP_CR_STATIC;
    Coop_CrFontFix();
    Coop_CrText(0);
    GX_DispOff();
    GXS_DispOff();
    GX_SetBankForBG(GX_VRAM_BG_128_A);
    GX_SetBankForSubBG(GX_VRAM_SUB_BG_128_C);
    GX_SetGraphicsMode(GX_DISPMODE_GRAPHICS, GX_BGMODE_0, GX_BG0_AS_2D);
    GXS_SetGraphicsMode(GX_BGMODE_0);
    GX_SetDispSelect(GX_DISP_SELECT_MAIN_SUB);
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
    sCrPal[0] = COOP_CR_WHITE;
    for (i = 1; i < COOP_CR_PLTT_COLORS; i++)
        sCrPal[i] = COOP_CR_INK;
    /* (CPU copies: no DMA to wait on) */
    MI_CpuCopy16(sCrPal, (void *)HW_BG_PLTT, sizeof(sCrPal));
    MI_CpuCopy16(sCrPal, (void *)HW_DB_BG_PLTT, sizeof(sCrPal));
    MI_CpuCopy32(g_debug_font_chars, G2_GetBG1CharPtr(), COOP_CR_FONT_BYTES);
    MI_CpuCopy32(g_debug_font_chars, G2S_GetBG1CharPtr(), COOP_CR_FONT_BYTES);
    MI_CpuCopy16(sCrMap, G2S_GetBG1ScrPtr(), COOP_CR_MAP_BYTES);
    for (i = 0; i < COOP_CR_MAP; i++)
        sCrMap[i] = COOP_CR_SPACE;
    for (i = 0; i < COOP_CR_STATIC_TOP; i++)
        Coop_CrPut(COOP_CR_STATIC_ROW + i, COOP_CR_LEFT, i == 0 && sCr.type == COOP_CR_FREEZE ? "THE GAME FROZE" : sCrStaticTop[i]);
    MI_CpuCopy16(sCrMap, G2_GetBG1ScrPtr(), COOP_CR_MAP_BYTES);
    GX_SetVisiblePlane(GX_PLANEMASK_BG1);
    GXS_SetVisiblePlane(GX_PLANEMASK_BG1);
    GX_DispOn();
    GXS_DispOn();
}

/* ---- the crash thread */
#define COOP_CR_STACK_BYTES 0xc00 /* 3 KB: the error screen, the font loads, the sound (~1 KB seen) */
#define COOP_CR_PRIO        0
/* All of it in the actor index's pool (coop_alist.cpp, 8 KB), lent at the
   crash: the map, the crash thread's stack, the exception's, the held ones'. */
#define COOP_CR_EX_STACK_BYTES 0x800 /* 2 KB (the plain screen in an interrupt: ~900 bytes seen) */
#define COOP_CR_MEM_BYTES (COOP_CR_MAP_BYTES + COOP_CR_STACK_BYTES + COOP_CR_EX_STACK_BYTES + COOP_CR_HOLD_BYTES)
#define COOP_CR_MEM_ALIGN 8
extern "C" void *Coop_AiRoom(u32 *bytes);
extern "C" void Coop_AiLend(void);
extern "C" u32 gCoopCrExTop; /* (for Coop_CrashEntry's asm) */
u32 gCoopCrExTop;
static u32 sCrHoldTop, sCrStackTop;
static OSThread sCrThread;
static OSThreadQueue sCrHoldQ;
static u8 sCrArmed;
/* a held thread's next run: asleep for good */
static void Coop_CrHold(void) {
    for (;;)
        OS_SleepThread(&sCrHoldQ);
}
#define COOP_CR_HOLD_CPSR HW_PSR_SYS_MODE /* ARM, interrupts on */
#define COOP_CR_HOLD_BYTES 0x100 /* one stack for all of them: none ever wakes */
static void Coop_CrHoldThread(OSThread *t) {
    if (t == 0 || t == &sCrThread || t == &OSi_IdleThread)
        return;
    t->context.pc_plus4 = (u32)Coop_CrHold + COOP_CR_WORD; /* (OS_LoadContext returns to pc_plus4 - 4) */
    t->context.cpsr = COOP_CR_HOLD_CPSR;
    t->context.sp = sCrHoldTop;
}
static OSThread *sCrCrashed;
static void Coop_CrThreadMain(void *) {
    sCr.state = COOP_CR_SHOWING;
    if (sCr.type == COOP_CR_FREEZE) {
        const OSContext *c = &OSi_LauncherThread.context;
        sCr.pc = c->pc_plus4 - COOP_CR_WORD;
        sCr.lr = c->lr;
        sCr.sp = c->sp;
        sCr.cpsr = c->cpsr;
        sCr.thumb = (c->cpsr & HW_PSR_THUMB_STATE) != 0;
        sCr.addr = COOP_CR_NO_ADDR;
        sCr.thread = (u8)OSi_LauncherThread.id;
        sCrCrashed = &OSi_LauncherThread;
        Coop_CrGame();
        Coop_CrBacktrace(sCr.sp);
    }
    Coop_CrHoldThread(sCrCrashed);
    Coop_CrHoldThread(&OSi_LauncherThread);
    Coop_Log(285, sCr.type, (int)sCr.pc, (int)sCr.lr);
    Coop_CrText(1);
    Coop_CrFontFix();
    Coop_ErrorCrash(sCr.type == COOP_CR_FREEZE, sCrMap); /* (never returns) */
}

/* the crash thread, made now on its lent stack (from the exception, or the
   alarm: an interrupt) and run first */
static void Coop_CrStart(void) {
    OS_CreateThread(&sCrThread, Coop_CrThreadMain, 0, (void *)sCrStackTop, COOP_CR_STACK_BYTES, COOP_CR_PRIO);
    OS_WakeupThreadDirect(&sCrThread);
}

/* ---- the exception */
extern "C" void GameExceptionHandler(u32 context, void *arg);
#if COOP_LOG
extern "C" void Coop_CrashLogEx(u32 context); /* (coop_native.cpp: the journal's lines) */
#endif
extern "C" void Coop_CrashException(u32 context, void *arg) {
    const CoopExCtx *x = (const CoopExCtx *)context;
    u32 at;
#if COOP_LOG
    Coop_CrashLogEx(context);
#endif
    if (!sCrArmed) {
        GameExceptionHandler(context, arg); /* (the game's: not armed yet) */
        return;
    }
    Coop_AiLend(); /* (its pool is this stack already) */
    if (sCr.state != COOP_CR_IDLE) { /* (a crash in the crash's handling) */
        if (sCr.state != COOP_CR_STATIC)
            Coop_CrStatic();
        for (;;)
            ;
    }
    sCr.state = COOP_CR_WOKEN;
    sCr.cpsr = x->cpsr;
    sCr.thumb = (x->cpsr & HW_PSR_THUMB_STATE) != 0;
    sCr.sp = x->sp;
    sCr.lr = x->lr;
    sCr.addr = COOP_CR_NO_ADDR;
    sCrCrashed = *OSi_CurrentThreadPtr;
    sCr.thread = sCrCrashed != 0 ? (u8)sCrCrashed->id : 0;
    if ((x->mode & HW_PSR_CPU_MODE_MASK) == HW_PSR_UNDEF_MODE) {
        sCr.type = COOP_CR_UNDEF;
        sCr.pc = x->pc - (sCr.thumb ? 2 : COOP_CR_WORD);
    } else if (!Coop_CrIsCode(x->pc - COOP_CR_WORD)) {
        sCr.type = COOP_CR_PREFETCH; /* (its fetch failed: no code there) */
        sCr.pc = x->pc - COOP_CR_WORD;
    } else if (Coop_CrBlxFix(x)) {
        sCr.thumb = (sCr.pc & 1) != 0;
        sCr.pc &= ~1u;
    } else {
        sCr.type = COOP_CR_DATA;
        sCr.pc = at = x->pc - COOP_CR_ARM_PC_AHEAD;
        if (Coop_CrIsCode(at))
            sCr.addr = sCr.thumb ? Coop_CrThumbAddr(*(const u16 *)at, x->r, x->sp, at)
                                 : Coop_CrArmAddr(*(const u32 *)at, x->r, x->sp, x->lr, at);
    }
    Coop_CrGame();
    Coop_CrBacktrace(x->sp);
    /* the crash thread now, unless in an interrupt (no switch there) or in it */
    if ((x->cpsr & HW_PSR_CPU_MODE_MASK) != HW_PSR_IRQ_MODE && OSi_ThreadInfo.irqDepth == 0 && sCrCrashed != &sCrThread)
        Coop_CrStart(); /* (SYS mode, not in an interrupt: the switch is at once) */
    if (sCr.state == COOP_CR_WOKEN)
        Coop_CrStatic();
    for (;;)
        ;
}

/* ---- the freeze watchdog */
#define COOP_CR_TICK_MS    250
#define COOP_CR_FREEZE_MS  6000
#define COOP_CR_SHOW_MS    3000
#define COOP_CR_OS_TICKS_MS_NUM 33514 /* OS ticks: the bus clock / 64 (coop_four.cpp's) */
#define COOP_CR_OS_TICKS_MS_DEN 64
#define COOP_CR_TICK ((s64)COOP_CR_TICK_MS * COOP_CR_OS_TICKS_MS_NUM / COOP_CR_OS_TICKS_MS_DEN)
static OSAlarm sCrAlarm;
static s32 sCrGt;
static u16 sCrStuck, sCrShow;
static void Coop_CrAlarm(void *) {
    const OSThread *m = &OSi_LauncherThread;
    if (sCr.state == COOP_CR_IDLE) {
        int waits = m->state == OS_THREAD_STATE_WAITING && (((g_frame_thread_queue | g_v_blank_thread_queue) >> m->id) & 1);
        if (!Coop_IsActive() || Coop_ErOn() || waits || g_global_timer != sCrGt) {
            sCrGt = g_global_timer;
            sCrStuck = 0;
        } else if (++sCrStuck >= COOP_CR_FREEZE_MS / COOP_CR_TICK_MS) {
            sCr.type = COOP_CR_FREEZE;
            sCr.state = COOP_CR_WOKEN;
            Coop_AiLend();
            Coop_CrStart(); /* (the switch as the interrupt returns) */
        }
    } else if (sCr.state != COOP_CR_STATIC && !Coop_ErOn() && ++sCrShow >= COOP_CR_SHOW_MS / COOP_CR_TICK_MS) {
        Coop_CrStatic(); /* (the screen not up: a load stuck) */
    }
    if (sCr.state != COOP_CR_STATIC)
        OS_SetAlarm(&sCrAlarm, COOP_CR_TICK, Coop_CrAlarm, 0);
}

/* The SDK calls the handler on the stack that ends at the ITCM's end
   (0x02000000 down): a few hundred bytes above the co-op's ITCM code
   (Coop_Native's at its top), too few for this handler or the game's. Its
   own stack first (a second exception starts it over: the first one never
   returns); the SDK's before it is armed. */
extern "C" asm void Coop_CrashEntry(u32 context, void *arg) {
    ldr     ip, =gCoopCrExTop
    ldr     ip, [ip]
    cmp     ip, #0
    moveq   ip, sp
    mov     r2, sp
    mov     sp, ip
    stmdb   sp!, {r2, lr}
    bl      Coop_CrashException
    ldmia   sp!, {r2, lr}
    mov     sp, r2
    bx      lr
}

/* every frame (Coop_FixStarSelIconX) until it is armed: all of it set up, once */
extern "C" void Coop_CrashArm(void) {
    u32 n, m = (u32)Coop_AiRoom(&n), lo = (m + COOP_CR_MEM_ALIGN - 1) & ~(COOP_CR_MEM_ALIGN - 1);
    if (sCrArmed || !OS_IsAlarmAvailable() || lo + COOP_CR_MEM_BYTES > m + n)
        return;
    sCrArmed = 1;
    sCrMap = (u16 *)lo; /* (the addresses only: nothing written there before the crash) */
    sCrStackTop = lo += COOP_CR_MAP_BYTES + COOP_CR_STACK_BYTES;
    gCoopCrExTop = lo += COOP_CR_EX_STACK_BYTES;
    sCrHoldTop = lo + COOP_CR_HOLD_BYTES;
    OS_SetUserExceptionHandler(Coop_CrashEntry, &OSi_LauncherThread); /* (the game's own argument) */
    sCrGt = g_global_timer;
    OS_CreateAlarm(&sCrAlarm);
    OS_SetAlarm(&sCrAlarm, COOP_CR_TICK, Coop_CrAlarm, 0);
}

#if COOP_DEBUG
/* the lab's (cmd 8, coop_native.cpp): a crash or a freeze on purpose */
#define COOP_CR_TEST_DATA     1
#define COOP_CR_TEST_PREFETCH 2
#define COOP_CR_TEST_UNDEF    3
#define COOP_CR_TEST_BUSY     4
#define COOP_CR_TEST_SLEEP    5
#define COOP_CR_TEST_IRQ      6 /* a data abort in an alarm (an interrupt): the plain screen */
#define COOP_CR_TEST_IRQ_TICKS 1000
#define COOP_CR_TEST_NOWHERE  0x10000000 /* no memory there (the protection unit's) */
#define COOP_CR_TEST_UNDEF_OP 0xe7f000f0 /* ARM's permanently undefined */
static OSThreadQueue sCrTestQ;
static volatile u32 sCrTestSpin;
typedef void (*CoopCrFn)(void);
static const u32 sCrTestUndef[] = {COOP_CR_TEST_UNDEF_OP, COOP_CR_TEST_UNDEF_OP};
static OSAlarm sCrTestAlarm;
static void Coop_CrTestIrq(void *) {
    sCrTestSpin = *(volatile u32 *)COOP_CR_TEST_NOWHERE;
}
extern "C" void Coop_CrashTest(u32 kind) {
    if (kind == COOP_CR_TEST_DATA)
        sCrTestSpin = *(volatile u32 *)COOP_CR_TEST_NOWHERE;
    else if (kind == COOP_CR_TEST_PREFETCH)
        ((CoopCrFn)COOP_CR_TEST_NOWHERE)();
    else if (kind == COOP_CR_TEST_UNDEF)
        ((CoopCrFn)sCrTestUndef)();
    else if (kind == COOP_CR_TEST_BUSY)
        for (;;)
            sCrTestSpin++;
    else if (kind == COOP_CR_TEST_SLEEP)
        for (;;)
            OS_SleepThread(&sCrTestQ);
    else if (kind == COOP_CR_TEST_IRQ) {
        OS_CreateAlarm(&sCrTestAlarm);
        OS_SetAlarm(&sCrTestAlarm, COOP_CR_TEST_IRQ_TICKS, Coop_CrTestIrq, 0);
    }
}
#endif
