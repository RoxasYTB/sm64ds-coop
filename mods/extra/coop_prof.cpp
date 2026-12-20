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
     one (Coop_VbWatch reads the same word).
   - Timers around Coop_LoadFile (each file load: id and time) and around
     MI_SendGXCommand (the CPU held while a display list goes to the geometry
     FIFO), by trampoline hooks put in at the first frame.
   - The launcher thread's stack (DTCM, where the game loop runs) and the
     IRQ stack: painted once, the untouched depth logged with each dump.
   Lines (Coop_Log; addresses as A = (addr - 0x01ff8000) / 16, so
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
     EEPROM) and NNS_SndArcReadFile timed by one-word hooks (Coop_PfHook1).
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
void *Coop_LoadFile(SharedFileRef *f);
void MI_SendGXCommand(u32 dmaNo, const void *src, u32 command_length);
int NNS_SndArcReadFile(u32 sound_file_id, void *buffer, u32 size, u32 offset);
struct OverlaySlot { /* FileLoader.cpp */
    int id, start, size;
};
extern struct OverlaySlot g_loaded_overlays[12];
}

#define COOP_TM3_L (*(volatile u16 *)0x0400010c)
#define COOP_TM3_H (*(volatile u16 *)0x0400010e)
#define COOP_PC_PERIOD 127 /* timer ticks at F/64 (523,656 Hz): ~4.1 kHz */
#define COOP_PC_SPAN 0x180000u /* main RAM sampled by address: 0x02000000.. (code and overlays) */
#define COOP_PC_NM (COOP_PC_SPAN >> 9)
#define COOP_PC_NI (0x8000 >> 6)
#define COOP_PC_W 8
#define COOP_STK_PAT 0xc0dec0deu
#define COOP_IRQ_STK_LO 0x023c39c0u /* the launcher thread's stack_bottom: below, the SYS stack's check word */

static u16 sPcM[COOP_PC_NM], sPcI[COOP_PC_NI];
static u16 sPcWatch[COOP_PC_W];      /* main-RAM buckets seen 32 bytes at a time (0xffff: none) */
static u16 sPcFine[COOP_PC_W][16];
static u32 sPcN, sPcOut, sPcBios, sPcPh[6];
static u8 sPcOn, sHooks, sInit;
static u16 sPcFr;
static u32 sOvSum;
static u32 sStkPainted, sStkLo;
static u32 sLdTramp[4], sGxTramp[4];
static u32 sLdFr, sGxFr, sGxWin, sLdWinN, sLdWinT;
static u16 sWin, sLdLogN;

static inline void Coop_PcInc(u16 *c) {
    if (*c != 0xffff)
        (*c)++;
}
/* timer 3 (IRQ mode; OSi_IrqCallback clears a timer's entry before it calls it) */
static void Coop_PcSample(void *) {
    u32 pc = *(volatile u32 *)(HW_DTCM_IRQ_STACK_END - 4) - 4;
    u32 ph = (u32)FManagerC::m_now_loop_proc;
    OSi_IrqCallbackInfo[OSi_IRQCALLBACK_NO_TIMER3].irq_handler = Coop_PcSample;
    sPcN++;
    if (ph < 6)
        sPcPh[ph]++;
    if (pc - 0x01ff8000u < 0x8000u) {
        Coop_PcInc(&sPcI[(pc - 0x01ff8000u) >> 6]);
    } else if (pc - 0x02000000u < COOP_PC_SPAN) {
        u32 k = (pc - 0x02000000u) >> 9;
        int w;
        Coop_PcInc(&sPcM[k]);
        for (w = 0; w < COOP_PC_W; w++)
            if (sPcWatch[w] == k)
                Coop_PcInc(&sPcFine[w][(pc >> 5) & 15]);
    } else if (pc >= 0xffff0000u) {
        sPcBios++;
    } else {
        sPcOut++;
    }
}

/* An arm9 function sent to `to` (ldr pc, [pc, #-4]), its first two words
   moved to `tramp` with a jump back past them: the original stays callable.
   Refused (0) when it is Thumb, already hooked, or one of the two words reads
   the pc or branches (they would not run the same from the trampoline). */
static int Coop_PfMovable(u32 w) {
    u32 op = (w >> 25) & 7, rn = (w >> 16) & 15, rm = w & 15;
    if ((w >> 28) == 0xf || op == 5 || op >= 6)
        return 0; /* unconditional space, b/bl, coprocessor/swi */
    if (op == 4)
        return rn != 15; /* ldm/stm */
    if (op == 2 || op == 3)
        return rn != 15 && !(op == 3 && rm == 15); /* ldr/str */
    if ((w & 0x0ffffff0u) == 0x012fff10u)
        return rm != 15; /* bx */
    if (rn == 15 || (op == 0 && rm == 15) || (op == 0 && (w & 0x90) == 0x10 && ((w >> 8) & 15) == 15))
        return 0;
    return 1;
}
static int Coop_PfHook(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
    if (((u32)fn & 3) != 0 || f[0] == 0xe51ff004u || !Coop_PfMovable(f[0]) || !Coop_PfMovable(f[1]))
        return 0;
    tramp[0] = f[0];
    tramp[1] = f[1];
    tramp[2] = 0xe51ff004u;
    tramp[3] = (u32)fn + 8;
    DC_FlushRange(tramp, 16);
    IC_InvalidateRange(tramp, 16);
    f[1] = (u32)to;
    f[0] = 0xe51ff004u;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    return 1;
}
/* The same with one word: fn's first instruction becomes `b to` (to within
   32 MB) and moves to `tramp`, followed by a jump to fn + 4. A thread
   stopped on fn's second instruction is not hurt, and only the first one
   has to be movable. */
static int Coop_PfHook1(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
    s32 off = (s32)((u32)to - ((u32)fn + 8));
    if ((((u32)fn | (u32)to) & 3) != 0 || off >= 0x2000000 || off < -0x2000000 || !Coop_PfMovable(f[0]))
        return 0; /* (a b/bl or ldr pc there: already hooked, not movable) */
    tramp[0] = f[0];
    tramp[1] = 0xe51ff004u;
    tramp[2] = (u32)fn + 4;
    DC_FlushRange(tramp, 12);
    IC_InvalidateRange(tramp, 12);
    f[0] = 0xea000000u | (((u32)off >> 2) & 0xffffffu);
    DC_FlushRange((const void *)f, 4);
    IC_InvalidateRange((void *)f, 4);
    return 1;
}

/* Blocking waits (log 110-113), the launcher thread's only */
#define COOP_EV_N 8
struct CoopPfEv {
    u8 kind;
    s32 c;
    u32 t, h[6];
};
static CoopPfEv sEv[COOP_EV_N];
static u8 sEvN, sEvWin;
static u8 sIn; /* inside 1 Coop_LoadFile, 2 save_data_to_cart, 4 NNS_SndArcReadFile: their sleeps are theirs */
static u32 sSlTramp[3], sSvTramp[3], sSaTramp[3];
static u32 sBlkFr, sBlkMax, sBlkN;
static inline int Coop_PfMain(void) { return OSi_ThreadInfo.current == &OSi_LauncherThread; }
static inline int Coop_PfCodeAt(u32 a) { return a - 0x01ff8000u < 0x8000u || a - 0x02004000u < 0x1dc000u; }
/* a return address: code, just after a call (BL/BLX, or mov lr, pc before
   a jump) */
static int Coop_PfIsRet(u32 a) {
    if (a & 1) { /* Thumb */
        u32 p = a - 1;
        u16 h;
        if (!Coop_PfCodeAt(p - 4))
            return 0;
        h = *(const u16 *)(p - 2);
        if ((h & 0xff87) == 0x4780)
            return 1; /* blx rm */
        return ((h >> 11) == 0x1f || (h >> 11) == 0x1d) && (*(const u16 *)(p - 4) >> 11) == 0x1e;
    } else {
        u32 w;
        if ((a & 3) != 0 || !Coop_PfCodeAt(a - 8))
            return 0;
        w = *(const u32 *)(a - 4);
        if ((w >> 28) != 0xf && (w & 0x0f000000u) == 0x0b000000u)
            return 1; /* bl */
        if ((w & 0xfe000000u) == 0xfa000000u || (w & 0x0ffffff0u) == 0x012fff30u)
            return 1; /* blx */
        return *(const u32 *)(a - 8) == 0xe1a0e00fu; /* mov lr, pc; then bx / ldr pc */
    }
}
/* the first return addresses above sp on the launcher's stack */
static void Coop_PfChain(u32 *h, int n, u32 sp) {
    u32 top = OSi_LauncherThread.stack_bottom, end;
    const u32 *p = (const u32 *)(sp & ~3u);
    int k = 0;
    end = top - sp < 0x800u ? top : sp + 0x800u;
    for (; (u32)p < end && k < n; p++) {
        u32 w = *p;
        if (Coop_PfIsRet(w))
            h[k++] = w;
    }
    while (k < n)
        h[k++] = 0;
}
static void Coop_PfEvent(int kind, u32 t, s32 c, u32 sp) {
    CoopPfEv *e;
    if (sEvN >= COOP_EV_N || sEvWin >= 16)
        return;
    sEvWin++;
    e = &sEv[sEvN++];
    e->kind = (u8)kind;
    e->t = t;
    e->c = (s32)FManagerC::m_now_loop_proc * 10000 + c;
    Coop_PfChain(e->h, 6, sp);
}
/* OS_SleepThread: the caller's thread waits (interrupts are off here) */
extern "C" void Coop_PfSleep(OSThreadQueue *q) {
    u32 t0, t;
    int ph;
    if (!Coop_PfMain()) {
        ((void (*)(OSThreadQueue *))(void *)sSlTramp)(q);
        return;
    }
    t0 = (u32)OS_GetTick();
    ((void (*)(OSThreadQueue *))(void *)sSlTramp)(q);
    t = (u32)OS_GetTick() - t0;
    ph = (int)FManagerC::m_now_loop_proc;
    if (ph != FManagerC::NONE) {
        sBlkFr += t;
        sBlkN++;
        if (t > sBlkMax)
            sBlkMax = t;
    }
    if (sIn == 0 && t > (ph != FManagerC::NONE ? 1047u : 26182u)) /* 2 ms; 50 ms */
        Coop_PfEvent(1, t, 0, (u32)&t0);
}
extern "C" int Coop_PfSave(char *d, u32 size, u32 file) {
    u32 t0 = (u32)OS_GetTick(), t;
    u8 in = sIn, me = (u8)Coop_PfMain();
    int r;
    if (me)
        sIn = in | 2;
    r = ((int (*)(char *, u32, u32))(void *)sSvTramp)(d, size, file);
    t = (u32)OS_GetTick() - t0;
    if (me) {
        sIn = in;
        Coop_PfEvent(2, t, (s32)((file & 7) * 1000 + (size < 1000 ? size : 999)), (u32)&t0);
    }
    return r;
}
extern "C" int Coop_PfSndRead(u32 id, void *buf, u32 size, u32 off) {
    u32 t0 = (u32)OS_GetTick(), t;
    u8 in = sIn, me = (u8)Coop_PfMain();
    int r;
    if (me)
        sIn = in | 4;
    r = ((int (*)(u32, void *, u32, u32))(void *)sSaTramp)(id, buf, size, off);
    t = (u32)OS_GetTick() - t0;
    if (me) {
        sIn = in;
        if (t > 523) /* 1 ms */
            Coop_PfEvent(3, t, (s32)(id % 10000), (u32)&t0);
    }
    return r;
}

static int Coop_PfT(u32 t) { /* ticks -> tenths of % of a 30 fps frame (17,455 ticks) */
    u32 v = t < 4000000u ? t * 1000u / 17455u : t / 17455u * 1000u;
    return (int)(v > 999999u ? 999999u : v);
}
extern "C" void *Coop_PfLoadFile(SharedFileRef *f) {
    u32 t0 = (u32)OS_GetTick(), t;
    u8 in = sIn;
    void *p;
    sIn = in | 1;
    p = ((void *(*)(SharedFileRef *))(void *)sLdTramp)(f);
    sIn = in;
    t = (u32)OS_GetTick() - t0;
    sLdFr += t;
    sLdWinN++;
    sLdWinT += t;
    if (t > 523 && sLdLogN < 8) { /* over 1 ms */
        sLdLogN++;
        Coop_Log(67, f->fileID, Coop_PfT(t), (int)FManagerC::m_now_loop_proc);
    }
    return p;
}
extern "C" void Coop_PfSendGX(u32 dmaNo, const void *src, u32 len) {
    u16 t0 = OS_GetTickLo();
    ((void (*)(u32, const void *, u32))(void *)sGxTramp)(dmaNo, src, len);
    sGxFr += (u16)(OS_GetTickLo() - t0);
}

/* the stacks: what lies below the deepest use so far stays the pattern */
static void Coop_StkPaint(void) {
    u32 here = 0, sp = (u32)&here, *p, *e;
    OSIntrMode m;
    sStkLo = OSi_LauncherThread.stackTop + 4; /* (its check word below) */
    if (sp < sStkLo + 0x200 || sp >= OSi_LauncherThread.stack_bottom)
        return; /* not on the launcher thread's stack */
    e = (u32 *)((sp - 0x100) & ~3u);
    for (p = (u32 *)sStkLo; p < e; p++)
        *p = COOP_STK_PAT;
    sStkPainted = (u32)e - sStkLo;
    m = OS_DisableInterrupts(); /* (out of an interrupt the IRQ stack is empty) */
    for (p = (u32 *)COOP_IRQ_STK_LO; p < (u32 *)HW_DTCM_IRQ_STACK_END; p++)
        *p = COOP_STK_PAT;
    OS_RestoreInterrupts(m);
}
static u32 Coop_StkFree(u32 lo, u32 n) {
    const u32 *p = (const u32 *)lo, *e = (const u32 *)(lo + n);
    while (p < e && *p == COOP_STK_PAT)
        p++;
    return (u32)p - lo;
}

static void Coop_PfInit(void) {
    int w;
    OSIntrMode m;
    sInit = 1;
    for (w = 0; w < COOP_PC_W; w++)
        sPcWatch[w] = 0xffff;
    if (Coop_PfHook((void *)&Coop_LoadFile, (void *)&Coop_PfLoadFile, sLdTramp))
        sHooks |= 1;
    if (Coop_PfHook((void *)&MI_SendGXCommand, (void *)&Coop_PfSendGX, sGxTramp))
        sHooks |= 2;
    if (Coop_PfHook1((void *)&OS_SleepThread, (void *)&Coop_PfSleep, sSlTramp))
        sHooks |= 8;
    if (Coop_PfHook1((void *)&SaveImage::save_data_to_cart, (void *)&Coop_PfSave, sSvTramp))
        sHooks |= 16;
    if (Coop_PfHook1((void *)&NNS_SndArcReadFile, (void *)&Coop_PfSndRead, sSaTramp))
        sHooks |= 32;
    Coop_StkPaint();
    m = OS_DisableInterrupts();
    COOP_TM3_H = 0;
    OSi_EnterTimerCallback(3, Coop_PcSample, 0);
    COOP_TM3_L = (u16)(0x10000 - COOP_PC_PERIOD);
    COOP_TM3_H = 0x00c1; /* start, interrupt, F/64 */
    OS_RestoreInterrupts(m);
    sHooks |= 4;
    sPcOn = 1;
}

static int Coop_OvAt(u32 a) {
    int i;
    for (i = 0; i < 12; i++)
        if (g_loaded_overlays[i].id != -1 && a - (u32)g_loaded_overlays[i].start < (u32)g_loaded_overlays[i].size)
            return g_loaded_overlays[i].id;
    return -1;
}
static int Coop_PfA(u32 a) { return (int)((a - 0x01ff8000u) >> 4); }
static int Coop_PfH(u32 a) { return a != 0 ? (int)((a - 0x01ff8000u) >> 1) : 0; }
static void Coop_PcDump(void) {
    u16 cnt[16];
    u32 adr[16], wnew[COOP_PC_W], wcnt[COOP_PC_W];
    u32 i, k, n = 0, s;
    int w;
    Coop_Log(104, (int)sPcN, (int)sPcOut, (int)sPcBios);
    Coop_Log(107, (int)sPcPh[FManagerC::EXECUTE], (int)sPcPh[FManagerC::DRAW], (int)sPcPh[FManagerC::NONE]);
    Coop_Log(108, (int)(sPcPh[FManagerC::CREATE] + sPcPh[FManagerC::DELETE]), (int)sPcPh[FManagerC::CONNECT],
             sHooks);
    /* the 16 hottest buckets, ITCM and main RAM together (one pass, kept sorted) */
    for (i = 0; i < COOP_PC_NI + COOP_PC_NM; i++) {
        u16 c = i < COOP_PC_NI ? sPcI[i] : sPcM[i - COOP_PC_NI];
        if (c == 0 || (n == 16 && c <= cnt[15]))
            continue;
        k = n < 16 ? n++ : 15;
        while (k > 0 && cnt[k - 1] < c) {
            cnt[k] = cnt[k - 1];
            adr[k] = adr[k - 1];
            k--;
        }
        cnt[k] = c;
        adr[k] = i < COOP_PC_NI ? 0x01ff8000u + (i << 6) : 0x02000000u + ((i - COOP_PC_NI) << 9);
    }
    for (k = 0; k < n; k++)
        Coop_Log(105, Coop_PfA(adr[k]), cnt[k], Coop_OvAt(adr[k]));
    /* last window's watched buckets, 32 bytes at a time: the 2 hottest parts */
    for (w = 0; w < COOP_PC_W; w++) {
        int j, b1 = -1, b2 = -1;
        if (sPcWatch[w] == 0xffff)
            continue;
        for (j = 0; j < 16; j++) {
            if (sPcFine[w][j] == 0)
                continue;
            if (b1 < 0 || sPcFine[w][j] > sPcFine[w][b1]) {
                b2 = b1;
                b1 = j;
            } else if (b2 < 0 || sPcFine[w][j] > sPcFine[w][b2]) {
                b2 = j;
            }
        }
        if (b1 >= 0)
            Coop_Log(106, Coop_PfA(0x02000000u + ((u32)sPcWatch[w] << 9) + (b1 << 5)), sPcFine[w][b1], w);
        if (b2 >= 0)
            Coop_Log(106, Coop_PfA(0x02000000u + ((u32)sPcWatch[w] << 9) + (b2 << 5)), sPcFine[w][b2], w);
    }
    /* the next window watches this one's 8 hottest main-RAM buckets */
    for (w = 0; w < COOP_PC_W; w++) {
        wnew[w] = 0xffff;
        wcnt[w] = 0;
    }
    for (i = 0; i < COOP_PC_NM; i++) {
        u32 c = sPcM[i];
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
    if (s != sOvSum) {
        sOvSum = s;
        for (i = 0; i < 12; i++)
            if (g_loaded_overlays[i].id != -1 && g_loaded_overlays[i].size != 0)
                Coop_Log(109, g_loaded_overlays[i].id, Coop_PfA((u32)g_loaded_overlays[i].start), g_loaded_overlays[i].size);
    }
    Coop_Log(66, (int)Coop_StkFree(sStkLo, sStkPainted), (int)Coop_StkFree(COOP_IRQ_STK_LO, HW_DTCM_IRQ_STACK_END - COOP_IRQ_STK_LO),
             (int)sStkPainted);
    {   /* a new window (the interrupt only adds: a sample lost to the clear does not matter) */
        OSIntrMode m = OS_DisableInterrupts();
        MI_CpuClear8(sPcM, sizeof(sPcM));
        MI_CpuClear8(sPcI, sizeof(sPcI));
        MI_CpuClear8(sPcFine, sizeof(sPcFine));
        MI_CpuClear8(sPcPh, sizeof(sPcPh));
        sPcN = sPcOut = sPcBios = 0;
        for (w = 0; w < COOP_PC_W; w++)
            sPcWatch[w] = (u16)wnew[w];
        OS_RestoreInterrupts(m);
    }
}

/* Coop_PerfFrame (coop_native.cpp), once a frame: the frame's load and GX
   ticks, then zero */
extern "C" void Coop_ProfTake(u32 *ld, u32 *gx) {
    *ld = sLdFr;
    *gx = sGxFr;
    sGxWin += sGxFr;
    sLdFr = sGxFr = 0;
}
/* Coop_AcFrame (coop_native.cpp), once a frame */
extern "C" void Coop_ProfFrame(void) {
    if (!sInit)
        Coop_PfInit();
    {   /* the waits of the frame that ended (after its spike record, 100-103) */
        int i;
        for (i = 0; i < sEvN; i++) {
            const CoopPfEv *e = &sEv[i];
            Coop_Log(110, e->kind, Coop_PfT(e->t), (int)e->c);
            Coop_Log(111, Coop_PfH(e->h[0]), Coop_PfH(e->h[1]), Coop_PfH(e->h[2]));
            Coop_Log(113, Coop_PfH(e->h[3]), Coop_PfH(e->h[4]), Coop_PfH(e->h[5]));
        }
        sEvN = 0;
        if (sBlkFr > 1047) /* 2 ms */
            Coop_Log(112, Coop_PfT(sBlkFr), (int)sBlkN, Coop_PfT(sBlkMax));
        sBlkFr = sBlkN = sBlkMax = 0;
    }
    if (++sWin >= 64) {
        if (sLdWinN != 0 || sGxWin != 0)
            Coop_Log(60, (int)sLdWinN, Coop_PfT(sLdWinT), Coop_PfT(sGxWin / 64));
        sWin = 0;
        sLdWinN = sLdWinT = sGxWin = 0;
        sEvWin = 0;
        sLdLogN = 0;
    }
    if (++sPcFr >= 256) {
        sPcFr = 0;
        if (sPcOn)
            Coop_PcDump();
    }
}
#else
extern "C" void Coop_ProfNone(void) {} /* (the play build: an object not empty) */
#endif
