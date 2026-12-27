/* sm64ds-coop: where the frame's time goes (perf build, COOP_PERF 1 only;
   the play build compiles this file to nothing).
   - A PC sampler: hardware timer 3 interrupts ~4.1 kHz and the interrupted
     PC is counted by address (ITCM in 64-byte buckets, main RAM in 512-byte
     ones, the 8 hottest of those again in 32-byte ones the next window), and
     by FManagerC::m_now_loop_proc. Timer 3 is free on the ARM9: OS_Tick uses
     timer 0, OS_Alarm timer 1, nothing in src/ or mods/ touches 2 or 3.
     The interrupted PC: the BIOS IRQ entry pushes {r0-r3, r12, lr} on the
     IRQ stack, whose top is HW_DTCM_IRQ_STACK_END (0x023c3f80: _start puts
     the IRQ sp at 0x023c3fc0 - 0x40). OS_IrqHandler_ThreadSwitch
     (src/IRQHandler.c) reads that frame as the interrupted thread's r0-r3,
     r12 and its PC + 4 (OS_CONTEXT_PC_PLUS4) from the six words above its
     own {lr}, so the last word, 0x023c3f7c, is the interrupted PC + 4
     (ARM or Thumb). IRQs do not nest here, so the frame is always the first
     one (coop_vblank_watch reads the same word).
   - Timers around coop_load_file (each file load: id and time) and around
     MI_SendGXCommand (the CPU held while a display list goes to the geometry
     FIFO), by trampoline hooks put in at the first frame.
   - The launcher thread's stack (DTCM, where the game loop runs) and the
     IRQ stack: painted once, the untouched depth logged with each dump.
   Lines (coop_log; addresses as A = (addr - 0x01ff8000) / 16, so
   addr = 0x01ff8000 + 16 * A; ITCM is A < 2048):
     104 samples  outside-code  in-BIOS(halt/swi)        every 256 frames
     107 execute  draw  outside-main_loop    (samples by m_now_loop_proc)
     108 create+delete  connect  hooks(1 load_file, 2 GX, 4 sampler, 8 sleep,
                                16 backup write, 32 sound archive read)
     105 A  samples  overlay    the 16 hottest buckets (overlay: the loaded
                                overlay holding addr, -1 none = arm9/ITCM)
     106 A  samples  k          the 2 hottest 32-byte parts of last
                                window's k-th hottest main-RAM bucket
     109 overlay  A(start)  size   loaded overlays, when the set changed
     66  SYS-stack-untouched  IRQ-stack-untouched  SYS-painted   (bytes)
     60  loads  load-time  GX-held-mean   every 64 frames (load time summed
                                over the 64 frames, GX per frame: tenths
                                of % of a 30 fps frame)
     67  fileID  time  m_now_loop_proc   a load over 1 ms, at most 8 / 64 frames
   - Blocking waits: OS_SleepThread, SaveImage::save_data_to_cart (the backup
     EEPROM) and NNS_SndArcReadFile timed by one-word hooks (coop_profile_hook_1).
     Only the launcher thread's are counted. An event is queued with its
     caller chain (return addresses found on the stack just after a BL)
     and logged at the next frame's start, right after that frame's spike
     record (100-103); at most 8 a frame, 16 per 64 frames:
     110 kind  time  phase*10000+detail
           kind 1: a sleep over 2 ms inside main_loop (phase != NONE) or over
                   50 ms outside it, not inside one of the calls below
                   (detail 0)
           kind 2: a backup write (save_data_to_cart: every one; detail
                   file*1000+size; time: the whole call)
           kind 3: a sound archive read over 1 ms (detail: file id % 10000)
     111 H0 H1 H2     the caller chain, innermost first, as H =
     113 H3 H4 H5     (addr - 0x01ff8000) / 2 (0: none); the call is at
                      addr - 4 (ARM) or addr - 1 - 4 (Thumb BL)
     112 blocked  sleeps  longest   a frame whose launcher sleeps inside
                                    main_loop (any, loads included) passed 2 ms
   Addresses are this build's: symbolize them with build/final_link.o.xMAP
   (config/arm9/overlays/ovNNN/symbols.txt are retail: an overlay is shifted
   by its 109 start minus its retail .text start, the same for all). */
#include "base_types.h"
#include "coop.h"
#include "nitro/hw/memory_map.h"
#include "nitro/hw/io_registers.h"
#if COOP_PERF
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/os/os_threads.h"
#include "nitro/os/os_ticks.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/hw/memory_map_tcm.h"
#include "nitro/mi/mi_memory_ops.h"
#include "game/framework/process_manager.h"
#include "engine/file/shared_file_ref.h"
#include "engine/save/save_file.h"

extern "C" {
u16 OS_GetTickLo(void);
void *coop_load_file(SharedFileRef *f);
void MI_SendGXCommand(u32 dmaNo, const void *src, u32 command_length);
int NNS_SndArcReadFile(u32 sound_file_id, void *buffer, u32 size, u32 offset);
struct OverlaySlot { /* FileLoader.cpp */
    int id, start, size;
};
extern struct OverlaySlot g_loaded_overlays[12];
}

#define COOP_TM_REGS 2 /* each timer's two u16 registers, from REG_TM0CNT_L */
#define COOP_TM3_L ((&REG_TM0CNT_L)[3 * COOP_TM_REGS])
#define COOP_TM3_H ((&REG_TM0CNT_L)[3 * COOP_TM_REGS + 1])
#define COOP_TM_TOP 0x10000 /* (a timer counts up to it) */
#define COOP_THUMB_BLX_REG      0x4780 /* blx rm */
#define COOP_THUMB_BLX_REG_MASK 0xff87
#define COOP_ARM_REG_SHIFT      0x10 /* a data op's shift by a register (bit 4, bit 7 clear) */
#define COOP_ARM_REG_SHIFT_MASK 0x90
#define COOP_PC_PERIOD 127 /* timer ticks at F/64 (523,656 Hz): ~4.1 kHz */
#define COOP_PC_SPAN 0x180000u /* main RAM sampled by address: 0x02000000.. (code and overlays) */
#define COOP_PC_NM (COOP_PC_SPAN >> 9)
#define COOP_PC_NI (0x8000 >> 6)
#define COOP_PC_W 8
#define COOP_STK_PAT 0xc0dec0deu
#define COOP_IRQ_STK_LO ((u32)COOP_DTCM + 0x39c0) /* the launcher thread's stack_bottom: below, the SYS stack's check word */

static u16 s_pace_m[COOP_PC_NM], s_pace_i[COOP_PC_NI];
static u16 s_pace_watch[COOP_PC_W];      /* main-RAM buckets seen 32 bytes at a time (0xffff: none) */
static u16 s_pace_fine[COOP_PC_W][16];
static u32 s_pace_n, s_pace_out, s_pace_bios, s_pace_ph[6];
static u8 s_profile_pace_on, s_hooks, s_init;
static u16 s_pace_frame;
static u32 s_overlay_sum;
static u32 s_stack_painted, s_stack_lo;
static u32 s_load_trampoline[4], s_gx_trampoline[4];
static u32 s_load_frame, s_gx_frame, s_gx_window, s_load_window_n, s_load_window_t;
static u16 s_window, s_load_log_n;

static inline void coop_pace_inc(u16 *c) {
    if (*c != 65535)
        (*c)++;
}
/* timer 3 (IRQ mode; OSi_IrqCallback clears a timer's entry before it calls it) */
static void coop_pace_sample(void *) {
    u32 pc = *(volatile u32 *)(HW_DTCM_IRQ_STACK_END - 4) - 4;
    u32 ph = (u32)FManagerC::m_now_loop_proc;
    OSi_IrqCallbackInfo[OSi_IRQCALLBACK_NO_TIMER3].irq_handler = coop_pace_sample;
    s_pace_n++;
    if (ph < 6)
        s_pace_ph[ph]++;
    if (pc - HW_ITCM < 32768u) {
        coop_pace_inc(&s_pace_i[(pc - HW_ITCM) >> 6]);
    } else if (pc - HW_MAIN_MEM < COOP_PC_SPAN) {
        u32 k = (pc - HW_MAIN_MEM) >> 9;
        int w;
        coop_pace_inc(&s_pace_m[k]);
        for (w = 0; w < COOP_PC_W; w++)
            if (s_pace_watch[w] == k)
                coop_pace_inc(&s_pace_fine[w][(pc >> 5) & 15]);
    } else if (pc >= HW_BIOS) {
        s_pace_bios++;
    } else {
        s_pace_out++;
    }
}

/* An arm9 function sent to `to` (ldr pc, [pc, #-4]), its first two words
   moved to `tramp` with a jump back past them: the original stays callable.
   Refused (0) when it is Thumb, already hooked, or one of the two words reads
   the pc or branches (they would not run the same from the trampoline). */
static int coop_profile_movable(u32 w) {
    u32 op = (w >> 25) & 7, rn = (w >> 16) & 15, rm = w & 15;
    if ((w >> 28) == 15 || op == 5 || op >= 6)
        return 0; /* unconditional space, b/bl, coprocessor/swi */
    if (op == 4)
        return rn != 15; /* ldm/stm */
    if (op == 2 || op == 3)
        return rn != 15 && !(op == 3 && rm == 15); /* ldr/str */
    if ((w & COOP_ARM_BX_REG_MASK) == COOP_ARM_BX_REG)
        return rm != 15; /* bx */
    if (rn == 15 || (op == 0 && rm == 15) || (op == 0 && (w & COOP_ARM_REG_SHIFT_MASK) == COOP_ARM_REG_SHIFT && ((w >> 8) & 15) == 15))
        return 0;
    return 1;
}
static int coop_profile_hook(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
    if (((u32)fn & 3) != 0 || f[0] == COOP_ARM_LDR_PC_NEXT || !coop_profile_movable(f[0]) || !coop_profile_movable(f[1]))
        return 0;
    tramp[0] = f[0];
    tramp[1] = f[1];
    tramp[2] = COOP_ARM_LDR_PC_NEXT;
    tramp[3] = (u32)fn + 8;
    DC_FlushRange(tramp, 16);
    IC_InvalidateRange(tramp, 16);
    f[1] = (u32)to;
    f[0] = COOP_ARM_LDR_PC_NEXT;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    return 1;
}
/* The same with one word: fn's first instruction becomes `b to` (to within
   32 MB) and moves to `tramp`, followed by a jump to fn + 4. A thread
   stopped on fn's second instruction is not hurt, and only the first one
   has to be movable. */
static int coop_profile_hook_1(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
    s32 off = (s32)((u32)to - ((u32)fn + 8));
    if ((((u32)fn | (u32)to) & 3) != 0 || off >= COOP_ARM_BRANCH_REACH || off < -COOP_ARM_BRANCH_REACH || !coop_profile_movable(f[0]))
        return 0; /* (a b/bl or ldr pc there: already hooked, not movable) */
    tramp[0] = f[0];
    tramp[1] = COOP_ARM_LDR_PC_NEXT;
    tramp[2] = (u32)fn + 4;
    DC_FlushRange(tramp, 12);
    IC_InvalidateRange(tramp, 12);
    f[0] = COOP_ARM_B | (((u32)off >> 2) & COOP_ARM_BRANCH_OFFSET);
    DC_FlushRange((const void *)f, 4);
    IC_InvalidateRange((void *)f, 4);
    return 1;
}

/* Blocking waits (log 110-113), the launcher thread's only */
#define COOP_EV_N 8
struct CoopProfileEvent {
    u8 kind;
    s32 c;
    u32 t, h[6];
};
static CoopProfileEvent s_event[COOP_EV_N];
static u8 s_event_n, s_event_window;
static u8 s_inside; /* inside 1 coop_load_file, 2 save_data_to_cart, 4 NNS_SndArcReadFile: their sleeps are theirs */
static u32 s_sleep_trampoline[3], s_save_trampoline[3], s_sound_archive_trampoline[3];
static u32 s_block_frame, s_block_max, s_block_n;
static inline int coop_profile_main(void) { return OSi_ThreadInfo.current == &OSi_LauncherThread; }
#define COOP_PC_CODE_LO    (HW_MAIN_MEM + 0x4000u) /* the ARM9 code and overlays */
#define COOP_PC_CODE_BYTES 0x1dc000u
static inline int coop_profile_code_at(u32 a) { return a - HW_ITCM < 32768u || a - COOP_PC_CODE_LO < COOP_PC_CODE_BYTES; }
/* a return address: code, just after a call (BL/BLX, or mov lr, pc before
   a jump) */
static int coop_profile_is_ret(u32 a) {
    if (a & 1) { /* Thumb */
        u32 p = a - 1;
        u16 h;
        if (!coop_profile_code_at(p - 4))
            return 0;
        h = *(const u16 *)(p - 2);
        if ((h & COOP_THUMB_BLX_REG_MASK) == COOP_THUMB_BLX_REG)
            return 1; /* blx rm */
        return ((h >> 11) == 31 || (h >> 11) == 29) && (*(const u16 *)(p - 4) >> 11) == 30;
    } else {
        u32 w;
        if ((a & 3) != 0 || !coop_profile_code_at(a - 8))
            return 0;
        w = *(const u32 *)(a - 4);
        if ((w >> COOP_ARM_COND_SHIFT) != 15 && (w & COOP_ARM_LINK_OP_MASK) == COOP_ARM_BL_ANY_COND)
            return 1; /* bl */
        if ((w & COOP_ARM_BLX_IMM_MASK) == COOP_ARM_BLX_IMM || (w & COOP_ARM_BX_REG_MASK) == COOP_ARM_BLX_REG)
            return 1; /* blx */
        return *(const u32 *)(a - 8) == COOP_ARM_MOV_LR_PC; /* mov lr, pc; then bx / ldr pc */
    }
}
/* the first return addresses above sp on the launcher's stack */
static void coop_profile_chain(u32 *h, int n, u32 sp) {
    u32 top = OSi_LauncherThread.stack_bottom, end;
    const u32 *p = (const u32 *)(sp & ~3u);
    int k = 0;
    end = top - sp < 2048u ? top : sp + 2048u;
    for (; (u32)p < end && k < n; p++) {
        u32 w = *p;
        if (coop_profile_is_ret(w))
            h[k++] = w;
    }
    while (k < n)
        h[k++] = 0;
}
static void coop_profile_event(int kind, u32 t, s32 c, u32 sp) {
    CoopProfileEvent *e;
    if (s_event_n >= COOP_EV_N || s_event_window >= 16)
        return;
    s_event_window++;
    e = &s_event[s_event_n++];
    e->kind = (u8)kind;
    e->t = t;
    e->c = (s32)FManagerC::m_now_loop_proc * 10000 + c;
    coop_profile_chain(e->h, 6, sp);
}
/* (these three stay ARM: coop_profile_hook_1 writes a B to them, tools/arm_only.txt) */
#pragma push
#pragma thumb off
/* OS_SleepThread: the caller's thread waits (interrupts are off here) */
extern "C" void coop_profile_sleep(OSThreadQueue *q) {
    u32 t0, t;
    int ph;
    if (!coop_profile_main()) {
        ((void (*)(OSThreadQueue *))(void *)s_sleep_trampoline)(q);
        return;
    }
    t0 = (u32)OS_GetTick();
    ((void (*)(OSThreadQueue *))(void *)s_sleep_trampoline)(q);
    t = (u32)OS_GetTick() - t0;
    ph = (int)FManagerC::m_now_loop_proc;
    if (ph != FManagerC::NONE) {
        s_block_frame += t;
        s_block_n++;
        if (t > s_block_max)
            s_block_max = t;
    }
    if (s_inside == 0 && t > (ph != FManagerC::NONE ? 1047u : 26182u)) /* 2 ms; 50 ms */
        coop_profile_event(1, t, 0, (u32)&t0);
}
extern "C" int coop_profile_save(char *d, u32 size, u32 file) {
    u32 t0 = (u32)OS_GetTick(), t;
    u8 in = s_inside, me = (u8)coop_profile_main();
    int r;
    if (me)
        s_inside = in | 2;
    r = ((int (*)(char *, u32, u32))(void *)s_save_trampoline)(d, size, file);
    t = (u32)OS_GetTick() - t0;
    if (me) {
        s_inside = in;
        coop_profile_event(2, t, (s32)((file & 7) * 1000 + (size < 1000 ? size : 999)), (u32)&t0);
    }
    return r;
}
extern "C" int coop_profile_sound_read(u32 id, void *buf, u32 size, u32 off) {
    u32 t0 = (u32)OS_GetTick(), t;
    u8 in = s_inside, me = (u8)coop_profile_main();
    int r;
    if (me)
        s_inside = in | 4;
    r = ((int (*)(u32, void *, u32, u32))(void *)s_sound_archive_trampoline)(id, buf, size, off);
    t = (u32)OS_GetTick() - t0;
    if (me) {
        s_inside = in;
        if (t > 523) /* 1 ms */
            coop_profile_event(3, t, (s32)(id % 10000), (u32)&t0);
    }
    return r;
}
#pragma pop

static int coop_perf_t(u32 t) { /* ticks -> tenths of % of a 30 fps frame (17,455 ticks) */
    u32 v = t < 4000000u ? t * 1000u / 17455u : t / 17455u * 1000u;
    return (int)(v > 999999u ? 999999u : v);
}
#pragma push
#pragma thumb off /* (ARM: these two call their trampolines, ARM code in a data buffer, through a cast:
                      a Thumb BL there cannot change state; HOOKS.md « thumb », tools/arm_only.txt) */
extern "C" void *coop_profile_load_file(SharedFileRef *f) {
    u32 t0 = (u32)OS_GetTick(), t;
    u8 in = s_inside;
    void *p;
    s_inside = in | 1;
    p = ((void *(*)(SharedFileRef *))(void *)s_load_trampoline)(f);
    s_inside = in;
    t = (u32)OS_GetTick() - t0;
    s_load_frame += t;
    s_load_window_n++;
    s_load_window_t += t;
    if (t > 523 && s_load_log_n < 8) { /* over 1 ms */
        s_load_log_n++;
        coop_log(67, f->fileID, coop_perf_t(t), (int)FManagerC::m_now_loop_proc);
    }
    return p;
}
extern "C" void coop_profile_send_gx(u32 dmaNo, const void *src, u32 len) {
    u16 t0 = OS_GetTickLo();
    ((void (*)(u32, const void *, u32))(void *)s_gx_trampoline)(dmaNo, src, len);
    s_gx_frame += (u16)(OS_GetTickLo() - t0);
}
#pragma pop

/* the stacks: what lies below the deepest use so far stays the pattern */
static void coop_stack_paint(void) {
    u32 here = 0, sp = (u32)&here, *p, *e;
    OSIntrMode m;
    s_stack_lo = OSi_LauncherThread.stackTop + 4; /* (its check word below) */
    if (s_stack_lo < COOP_DTCM_BLOCKS_END)
        s_stack_lo = COOP_DTCM_BLOCKS_END; /* (our blocks below, include/coop.h's DTCM map: never painted) */
    if (sp < s_stack_lo + 512 || sp >= OSi_LauncherThread.stack_bottom)
        return; /* not on the launcher thread's stack */
    e = (u32 *)((sp - 256) & ~3u);
    for (p = (u32 *)s_stack_lo; p < e; p++)
        *p = COOP_STK_PAT;
    s_stack_painted = (u32)e - s_stack_lo;
    m = OS_DisableInterrupts(); /* (out of an interrupt the IRQ stack is empty) */
    for (p = (u32 *)COOP_IRQ_STK_LO; p < (u32 *)HW_DTCM_IRQ_STACK_END; p++)
        *p = COOP_STK_PAT;
    OS_RestoreInterrupts(m);
}
static u32 coop_stack_free(u32 lo, u32 n) {
    const u32 *p = (const u32 *)lo, *e = (const u32 *)(lo + n);
    while (p < e && *p == COOP_STK_PAT)
        p++;
    return (u32)p - lo;
}

static void coop_profile_init(void) {
    int w;
    OSIntrMode m;
    s_init = 1;
    for (w = 0; w < COOP_PC_W; w++)
        s_pace_watch[w] = 65535;
    if (coop_profile_hook((void *)&coop_load_file, (void *)&coop_profile_load_file, s_load_trampoline))
        s_hooks |= 1;
    if (coop_profile_hook((void *)&MI_SendGXCommand, (void *)&coop_profile_send_gx, s_gx_trampoline))
        s_hooks |= 2;
    if (coop_profile_hook_1((void *)&OS_SleepThread, (void *)&coop_profile_sleep, s_sleep_trampoline))
        s_hooks |= 8;
    if (coop_profile_hook_1((void *)&SaveImage::save_data_to_cart, (void *)&coop_profile_save, s_save_trampoline))
        s_hooks |= 16;
    if (coop_profile_hook_1((void *)&NNS_SndArcReadFile, (void *)&coop_profile_sound_read, s_sound_archive_trampoline))
        s_hooks |= 32;
    coop_stack_paint();
    m = OS_DisableInterrupts();
    COOP_TM3_H = 0;
    OSi_EnterTimerCallback(3, coop_pace_sample, 0);
    COOP_TM3_L = (u16)(COOP_TM_TOP - COOP_PC_PERIOD);
    COOP_TM3_H = 193; /* start, interrupt, F/64 */
    OS_RestoreInterrupts(m);
    s_hooks |= 4;
    s_profile_pace_on = 1;
}

static int coop_overlay_at(u32 a) {
    int i;
    for (i = 0; i < 12; i++)
        if (g_loaded_overlays[i].id != -1 && a - (u32)g_loaded_overlays[i].start < (u32)g_loaded_overlays[i].size)
            return g_loaded_overlays[i].id;
    return -1;
}
static int coop_profile_a(u32 a) { return (int)((a - HW_ITCM) >> 4); }
static int coop_profile_h(u32 a) { return a != 0 ? (int)((a - HW_ITCM) >> 1) : 0; }
static void coop_pace_dump(void) {
    u16 cnt[16];
    u32 adr[16], wnew[COOP_PC_W], wcnt[COOP_PC_W];
    u32 i, k, n = 0, s;
    int w;
    coop_log(104, (int)s_pace_n, (int)s_pace_out, (int)s_pace_bios);
    coop_log(107, (int)s_pace_ph[FManagerC::EXECUTE], (int)s_pace_ph[FManagerC::DRAW], (int)s_pace_ph[FManagerC::NONE]);
    coop_log(108, (int)(s_pace_ph[FManagerC::CREATE] + s_pace_ph[FManagerC::DELETE]), (int)s_pace_ph[FManagerC::CONNECT],
             s_hooks);
    /* the 16 hottest buckets, ITCM and main RAM together (one pass, kept sorted) */
    for (i = 0; i < COOP_PC_NI + COOP_PC_NM; i++) {
        u16 c = i < COOP_PC_NI ? s_pace_i[i] : s_pace_m[i - COOP_PC_NI];
        if (c == 0 || (n == 16 && c <= cnt[15]))
            continue;
        k = n < 16 ? n++ : 15;
        while (k > 0 && cnt[k - 1] < c) {
            cnt[k] = cnt[k - 1];
            adr[k] = adr[k - 1];
            k--;
        }
        cnt[k] = c;
        adr[k] = i < COOP_PC_NI ? HW_ITCM + (i << 6) : HW_MAIN_MEM + ((i - COOP_PC_NI) << 9);
    }
    for (k = 0; k < n; k++)
        coop_log(105, coop_profile_a(adr[k]), cnt[k], coop_overlay_at(adr[k]));
    /* last window's watched buckets, 32 bytes at a time: the 2 hottest parts */
    for (w = 0; w < COOP_PC_W; w++) {
        int j, b1 = -1, b2 = -1;
        if (s_pace_watch[w] == 65535)
            continue;
        for (j = 0; j < 16; j++) {
            if (s_pace_fine[w][j] == 0)
                continue;
            if (b1 < 0 || s_pace_fine[w][j] > s_pace_fine[w][b1]) {
                b2 = b1;
                b1 = j;
            } else if (b2 < 0 || s_pace_fine[w][j] > s_pace_fine[w][b2]) {
                b2 = j;
            }
        }
        if (b1 >= 0)
            coop_log(106, coop_profile_a(HW_MAIN_MEM + ((u32)s_pace_watch[w] << 9) + (b1 << 5)), s_pace_fine[w][b1], w);
        if (b2 >= 0)
            coop_log(106, coop_profile_a(HW_MAIN_MEM + ((u32)s_pace_watch[w] << 9) + (b2 << 5)), s_pace_fine[w][b2], w);
    }
    /* the next window watches this one's 8 hottest main-RAM buckets */
    for (w = 0; w < COOP_PC_W; w++) {
        wnew[w] = 65535;
        wcnt[w] = 0;
    }
    for (i = 0; i < COOP_PC_NM; i++) {
        u32 c = s_pace_m[i];
        if (c <= wcnt[COOP_PC_W - 1])
            continue;
        for (w = COOP_PC_W - 1; w > 0 && wcnt[w - 1] < c; w--) {
            wcnt[w] = wcnt[w - 1];
            wnew[w] = wnew[w - 1];
        }
        wcnt[w] = c;
        wnew[w] = i;
    }
    /* the loaded overlays, when they changed */
    for (s = 0, i = 0; i < 12; i++)
        if (g_loaded_overlays[i].id != -1)
            s = s * 31u + (u32)g_loaded_overlays[i].id * 7u + (u32)g_loaded_overlays[i].start;
    if (s != s_overlay_sum) {
        s_overlay_sum = s;
        for (i = 0; i < 12; i++)
            if (g_loaded_overlays[i].id != -1 && g_loaded_overlays[i].size != 0)
                coop_log(109, g_loaded_overlays[i].id, coop_profile_a((u32)g_loaded_overlays[i].start), g_loaded_overlays[i].size);
    }
    coop_log(66, (int)coop_stack_free(s_stack_lo, s_stack_painted), (int)coop_stack_free(COOP_IRQ_STK_LO, HW_DTCM_IRQ_STACK_END - COOP_IRQ_STK_LO),
             (int)s_stack_painted);
    {   /* a new window (the interrupt only adds: a sample lost to the clear does not matter) */
        OSIntrMode m = OS_DisableInterrupts();
        MI_CpuClear8(s_pace_m, sizeof(s_pace_m));
        MI_CpuClear8(s_pace_i, sizeof(s_pace_i));
        MI_CpuClear8(s_pace_fine, sizeof(s_pace_fine));
        MI_CpuClear8(s_pace_ph, sizeof(s_pace_ph));
        s_pace_n = s_pace_out = s_pace_bios = 0;
        for (w = 0; w < COOP_PC_W; w++)
            s_pace_watch[w] = (u16)wnew[w];
        OS_RestoreInterrupts(m);
    }
}

/* coop_perf_frame (coop_native.cpp), once a frame: the frame's load and GX
   ticks, then zero */
extern "C" void coop_profile_take(u32 *ld, u32 *gx) {
    *ld = s_load_frame;
    *gx = s_gx_frame;
    s_gx_window += s_gx_frame;
    s_load_frame = s_gx_frame = 0;
}
/* coop_actors_frame (coop_native.cpp), once a frame */
extern "C" void coop_profile_frame(void) {
    if (!s_init)
        coop_profile_init();
    {   /* the waits of the frame that ended (after its spike record, 100-103) */
        int i;
        for (i = 0; i < s_event_n; i++) {
            const CoopProfileEvent *e = &s_event[i];
            coop_log(110, e->kind, coop_perf_t(e->t), (int)e->c);
            coop_log(111, coop_profile_h(e->h[0]), coop_profile_h(e->h[1]), coop_profile_h(e->h[2]));
            coop_log(113, coop_profile_h(e->h[3]), coop_profile_h(e->h[4]), coop_profile_h(e->h[5]));
        }
        s_event_n = 0;
        if (s_block_frame > 1047) /* 2 ms */
            coop_log(112, coop_perf_t(s_block_frame), (int)s_block_n, coop_perf_t(s_block_max));
        s_block_frame = s_block_n = s_block_max = 0;
    }
    if (++s_window >= 64) {
        if (s_load_window_n != 0 || s_gx_window != 0)
            coop_log(60, (int)s_load_window_n, coop_perf_t(s_load_window_t), coop_perf_t(s_gx_window / 64));
        s_window = 0;
        s_load_window_n = s_load_window_t = s_gx_window = 0;
        s_event_window = 0;
        s_load_log_n = 0;
    }
    if (++s_pace_frame >= 256) {
        s_pace_frame = 0;
        if (s_profile_pace_on)
            coop_pace_dump();
    }
}
#else
extern "C" void coop_profile_none(void) {} /* (the play build: an object not empty) */
#endif
