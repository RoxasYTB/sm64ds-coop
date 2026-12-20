/* sm64ds-coop: the backup EEPROM writes, off the game thread and only where
   the bytes changed. A mods/extra file (no retail slot).
   Retail SaveImage::save_data_to_cart (src/engine/save/SaveData2.cpp) writes a
   slot (file s at s * 128, the mini-game block at 384) as [sum 2][magic 8]
   [data], to the primary copy and then to the mirror at +0x1000, each as
   three synchronous program+verify requests. save_current_file is the file
   record (78 bytes) and the mini-game block (750 bytes): ~62 EEPROM pages of
   32 bytes, ~360 ms with the game thread asleep, and the other console of a
   session waits for it.
   Here save_data_to_cart and read_data_from_cart go to Coop_SvWrite / Coop_SvRead
   (ldr pc, [pc, #-4] over their first two words, put in at the first frame;
   the retail bodies stay callable from their trampolines):
     - The image (sum and magic as retail computes them, then the data) is
       queued per slot, the newest one for a slot replacing a queued one.
     - A thread one priority below the game's writes it: per 32-byte page,
       primary then mirror, ascending (retail's order: the sum's page first),
       it reads the page back and programs + verifies it only if it differs.
       The mirror is not touched until every primary page is right, as
       retail: a power-off leaves one valid copy, old or new
       (read_data_from_cart falls back to the mirror on a bad sum).
     - Each page is one CARD_LockBackup ... CARD_UnlockBackup: a file load
       (CARD_LockRom) waits one page at most. The requests are the async
       ones, their result taken in the card thread's callback while the lock
       is held, so no ROM request can overwrite it first.
     - In a stage (pause, star and course-clear saves, the co-op mirror save)
       the call returns at once (0, success); elsewhere (file select, boot,
       mini-games) it waits for its job and returns its result, as retail.
     - Every read_data_from_cart waits for the queue first, and so does a closed
       lid (the sleep comes 4 s later; in a session there is none).
     - Anything else (no EEPROM 64 Kbit, a download-play child, another
       thread, an unknown slot or size) goes to the retail body, once the
       queue is empty.
   A guest never writes the host's file (issue #10). The lobby gives a guest
   the host's file and its slot number (g_save_block.active_file), so every
   save of the current file there (the pause menu's Save, a star, a course
   clear, and the mirror save after the host's, Coop_SaveSync) wrote the
   host's file over the guest's own file in that slot, or into it when it
   was empty. While the current file is lent (sLent: Coop_StartFile on a
   guest, Coop_SvLend), a write of g_save_block.file to a file slot is not
   made and reports success, and the host is asked to save its own file
   instead (our ptPad bumped: Coop_SaveSync there; the pause menu's Save
   did not bump it before, only a message box or a course clear); the
   guest's mirror save is not tried (Coop_SvLentNow). The
   mini-game block (slot 3) is the guest's own and is still written. The
   title menu clears it when it loads one of this console's own files (a
   file picked, JOIN). The save_data_to_cart hook is put in for this even when
   the background writer cannot run (another backup type: the retail
   writes then).
   Logs (the game thread's, next frame):
     124 slot  pages-written(-1-n: failed after n)  ms(queued to done)
     125 why  ms-waited  0      (the game thread waited for the writer:
                                why 1 read, 2 save outside a stage, 3 lid,
                                4 retail call; 0 start: ms = 1 on, 0 off,
                                then the reason 1-4, + 4 when the
                                lent-file check alone was put in)
     258 slot  active_file  writes-refused  (at once: a lent file's write not
                                made; 258 -1 lent 0 when sLent changes) */
#include "base_types.h"
#include "coop.h"
#include "game/framework/process_root.h"
#include "engine/save/save_file.h"
#include "nitro/os/os_threads.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/os/os_spin_locks.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_ticks.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/card/card_core.h"
#include "nitro/card/card_save_memory_spec.h"

extern "C" {
int link_get_mode(void); /* the link mode: 2 a download-play child (no backup) */
u32 CARD_GetBackupTotalSize(void);
int CARDi_WriteAndVerifyBackup(u32 dst, const void *src, u32 len, MIDmaCallback cb, void *arg, int is_async); /* backup write */
int CARDi_ReadBackup(u32 src, void *dst, u32 len, MIDmaCallback cb, void *arg, int is_async);       /* backup read */
extern struct CardBackupDesc *gCurrentBackupSpec; /* the identified backup spec */
}
extern u8 g_save_magic[8];         /* the save-block magic (SaveData2.cpp) */
extern unsigned char g_lid_state; /* the lid state machine: 0 open */
extern "C" void *g_mb_segment_buffer;     /* the link runtime (coop_rt.h) */
#include "coop_rt.h"
extern fBase_c *g_current_scene;

#define COOP_SV_HALF 0x1000 /* the mirror copy's offset */
#define COOP_SV_PAGE 32
#define COOP_SV_IMG 1136   /* slots 0-2: 128 bytes each; slot 3 at 384: 10 + 0x2e4, rounded */
#define COOP_SV_STK 0x500

static u8 sImg[COOP_SV_IMG]; /* the queued images, at their cart offsets */
static u8 sWork[COOP_SV_IMG - 384];
static u8 sRb[COOP_SV_PAGE];
static u16 sLen[4];
static u32 sT0[4];
static u8 sRes[4]; /* the last job's result: 0 ok, 1 failed */
static volatile u8 sPend;
static volatile s8 sCur = -1;
static u8 sOn, sInit;
static u16 sLock;
static OSThreadQueue sWorkQ, sIdleQ, sCbQ;
static volatile u8 sCbDone;
static volatile s32 sCbRes;
static OSThread sTh;
static u64 sStk[COOP_SV_STK / 8];
static u32 sWrT[4], sRdT[4];
struct CoopSvDone {
    s8 slot;
    s16 wr;
    u32 dt;
};
static CoopSvDone sDone[4];
static volatile u8 sDoneN;
static u8 sWaitWhy;
static u32 sWaitT;
static u8 sLent;   /* g_save_block.file is another console's (a guest's copy of the host's) */
static u16 sLentN; /* its writes refused */

static inline u32 Coop_SvCap(u32 s) { return s < 3 ? 128 : COOP_SV_IMG - 384; }

/* the card thread, at the end of our request: its result, before we let the
   lock go */
static void Coop_SvCb(void *arg) {
    (void)arg;
    sCbRes = g_card_common.cmd->result;
    sCbDone = 1;
    OS_WakeupThread(&sCbQ);
}
static int Coop_SvIo(int wr, u32 at, u8 *buf, u32 n) {
    OSIntrMode m;
    sCbDone = 0;
    if (wr)
        CARDi_WriteAndVerifyBackup(at, buf, n, Coop_SvCb, 0, 1);
    else
        CARDi_ReadBackup(at, buf, n, Coop_SvCb, 0, 1);
    m = OS_DisableInterrupts();
    while (!sCbDone)
        OS_SleepThread(&sCbQ);
    OS_RestoreInterrupts(m);
    return sCbRes == CARD_RESULT_SUCCESS;
}
/* one slot, both copies; 0 on a failed write (the mirror is then left alone) */
static int Coop_SvJob(u32 s, u32 n, s16 *wr) {
    u32 c, a, b, i, base;
    for (c = 0; c < 2; c++) {
        base = (s << 7) + c * COOP_SV_HALF;
        for (a = base; a < base + n; a = b) {
            const u8 *src = sWork + (a - base);
            int same, ok;
            b = (a & ~(u32)(COOP_SV_PAGE - 1)) + COOP_SV_PAGE;
            if (b > base + n)
                b = base + n;
            CARD_LockBackup(sLock);
            same = Coop_SvIo(0, a, sRb, b - a);
            for (i = 0; same && i < b - a; i++)
                same = sRb[i] == src[i];
            ok = same || Coop_SvIo(1, a, (u8 *)src, b - a);
            CARD_UnlockBackup(sLock);
            if (!ok)
                return 0;
            if (!same)
                (*wr)++;
        }
    }
    return 1;
}
static void Coop_SvMain(void *arg) {
    (void)arg;
    for (;;) {
        OSIntrMode m = OS_DisableInterrupts();
        u32 s, n, t0;
        s16 wr = 0;
        int ok;
        while (sPend == 0) {
            sCur = -1;
            OS_WakeupThread(&sIdleQ); /* (switches to a waiter at once: look again) */
            if (sPend == 0)
                OS_SleepThread(&sWorkQ);
        }
        for (s = 0; !((sPend >> s) & 1); s++)
            ;
        sPend &= ~(1 << s);
        sCur = (s8)s;
        n = sLen[s];
        t0 = sT0[s];
        MI_CpuCopy8(sImg + (s << 7), sWork, n);
        OS_RestoreInterrupts(m);
        ok = Coop_SvJob(s, n, &wr);
        m = OS_DisableInterrupts();
        sRes[s] = !ok;
        if (sDoneN < 4) {
            CoopSvDone *d = &sDone[sDoneN++];
            d->slot = (s8)s;
            d->wr = ok ? wr : (s16)(-1 - wr);
            d->dt = (u32)OS_GetTick() - t0;
        }
        OS_RestoreInterrupts(m);
    }
}

/* the game thread: wait till every queued image is on the cart */
static void Coop_SvFlush(int why) {
    OSIntrMode m;
    u32 t;
    if (!sOn)
        return;
    m = OS_DisableInterrupts();
    if (sPend != 0 || sCur >= 0) {
        t = (u32)OS_GetTick();
        while (sPend != 0 || sCur >= 0)
            OS_SleepThread(&sIdleQ);
        sWaitWhy = (u8)why;
        sWaitT += (u32)OS_GetTick() - t;
    }
    OS_RestoreInterrupts(m);
}

typedef int (*CoopSvFn)(char *, u32, u32);
extern "C" int Coop_SvWrite(char *data, u32 size, u32 file) {
    u8 *p;
    u16 sum = 0;
    u32 i;
    OSIntrMode m;
    if (sLent && file < 3 && data == (char *)&g_save_block.file) {
        if (sLentN < 0xffff)
            sLentN++;
        if (g_mb_segment_buffer != 0) /* the host saves its file instead (Coop_SaveSync there) */
            ((CoopRuntime *)g_mb_segment_buffer)->localState.ptPad++;
        Coop_Log(258, (int)file, g_save_block.active_file, sLentN);
        return 0;
    }
    if (!sOn || link_get_mode() == 2 || file > 3 || size + 10 > Coop_SvCap(file) ||
        OSi_ThreadInfo.current != &OSi_LauncherThread) {
        Coop_SvFlush(4);
        return ((CoopSvFn)(void *)sWrT)(data, size, file);
    }
    for (i = 0; i < 8; i++)
        sum = (u16)(sum + g_save_magic[i]);
    for (i = 0; i < size; i++)
        sum = (u16)(((sum << 1) | (sum >> 15)) ^ (u8)data[i]);
    m = OS_DisableInterrupts(); /* (the writer copies an image out with them off) */
    p = sImg + (file << 7);
    p[0] = (u8)sum;
    p[1] = (u8)(sum >> 8);
    MI_CpuCopy8(g_save_magic, p + 2, 8);
    MI_CpuCopy8(data, p + 10, size);
    sLen[file] = (u16)(size + 10);
    sT0[file] = (u32)OS_GetTick();
    sPend |= 1 << file;
    OS_WakeupThread(&sWorkQ);
    OS_RestoreInterrupts(m);
    if (g_current_scene != 0 && g_current_scene->actor_id_value == 3)
        return 0; /* a stage: not waited for */
    Coop_SvFlush(2);
    return sRes[file];
}
extern "C" int Coop_SvRead(char *buf, u32 len, u32 slot) {
    Coop_SvFlush(1);
    return ((CoopSvFn)(void *)sRdT)(buf, len, slot);
}

/* the retail body's first two words to `tramp`, then a jump past them; fn
   goes to `to`. Only over the expected words (no pc-relative one). */
static int Coop_SvHook(void *fn, void *to, u32 *tramp, u32 w1) {
    volatile u32 *f = (volatile u32 *)fn;
    if (f[0] != 0xe92d4ff0u || f[1] != w1) /* stmdb sp!, {r4-r11, lr}; sub sp, sp, #n */
        return 0;
    tramp[0] = f[0];
    tramp[1] = f[1];
    tramp[2] = 0xe51ff004u;
    tramp[3] = (u32)fn + 8;
    DC_FlushRange(tramp, 16);
    IC_InvalidateRange(tramp, 16);
    f[1] = (u32)to;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    return 1;
}
static int Coop_SvStart(void) {
    s32 id;
    volatile u32 *w = (volatile u32 *)(void *)&SaveImage::save_data_to_cart;
    volatile u32 *r = (volatile u32 *)(void *)&SaveImage::read_data_from_cart;
    if (w[0] != 0xe92d4ff0u || w[1] != 0xe24dd02cu || r[0] != 0xe92d4ff0u || r[1] != 0xe24dd03cu)
        return 2; /* not the retail words (hooked already) */
    if (gCurrentBackupSpec == 0 || CARD_GetCurrentBackupType() != 0xd01 || CARD_GetBackupTotalSize() != 0x2000)
        return 1 + 4 * Coop_SvHook((void *)w, (void *)&Coop_SvWrite, sWrT, 0xe24dd02cu); /* not the EEPROM 64 Kbit the game identifies: the lent-file check alone */
    if ((id = OS_GetLockID()) < 0)
        return 3 + 4 * Coop_SvHook((void *)w, (void *)&Coop_SvWrite, sWrT, 0xe24dd02cu);
    sLock = (u16)id;
    sTh.id = OS_THREAD_MAX_NUM;
    OS_CreateThread(&sTh, Coop_SvMain, 0, sStk + COOP_SV_STK / 8, COOP_SV_STK,
                    OS_GetThreadPriority(&OSi_LauncherThread) + 1);
    if (sTh.id >= OS_THREAD_MAX_NUM || OSi_ThreadInfo.entry[sTh.id] != &sTh) {
        OS_ReleaseLockID(sLock);
        return 4 + 4 * Coop_SvHook((void *)w, (void *)&Coop_SvWrite, sWrT, 0xe24dd02cu); /* no thread id left */
    }
    OS_WakeupThreadDirect(&sTh); /* (it sleeps on sWorkQ at once) */
    sOn = 1;
    Coop_SvHook((void *)r, (void *)&Coop_SvRead, sRdT, 0xe24dd03cu);
    Coop_SvHook((void *)w, (void *)&Coop_SvWrite, sWrT, 0xe24dd02cu);
    return 0;
}
extern "C" int Coop_SaveBg(void) { return sOn; }
/* g_save_block.file lent (1: a guest's copy of the host's file, Coop_StartFile)
   or this console's own (0: the host's start, a file loaded by the title menu) */
extern "C" int Coop_SvLentNow(void) { return sLent; }
extern "C" void Coop_SvLend(int on) {
    on = on != 0;
    if (on != sLent) {
        sLent = (u8)on;
        Coop_Log(258, -1, on, sLentN);
    }
}

/* every frame (Coop_NsPreScene), before coop_prof's hooks */
extern "C" void Coop_SaveFrame(void) {
    OSIntrMode m;
    CoopSvDone d[4];
    int i, n;
    if (!sInit) {
        sInit = 1;
        i = Coop_SvStart();
        Coop_Log(125, 0, sOn, i);
    }
    if (!sOn)
        return;
    if (g_lid_state != 0)
        Coop_SvFlush(3);
    m = OS_DisableInterrupts();
    n = sDoneN;
    for (i = 0; i < n; i++)
        d[i] = sDone[i];
    sDoneN = 0;
    OS_RestoreInterrupts(m);
    for (i = 0; i < n; i++)
        Coop_Log(124, d[i].slot, d[i].wr, (int)(d[i].dt * 2 / 1047));
    if (sWaitWhy != 0) {
        Coop_Log(125, sWaitWhy, (int)(sWaitT * 2 / 1047), 0);
        sWaitWhy = 0;
        sWaitT = 0;
    }
}

/* The file the lobby starts (Coop_LobbyLink, at its go): rt->savedFile and
   rt->savedActive. The host plays its own. A guest plays the host's, as its
   state slices bring it (fx and byte 0x46, its slot) while the host is in
   the lobby. A guest that joins a game already running (a fourth console
   turned on while three play) finds the host in a stage, whose fx is its
   player's collisions and events, not a file: taken as one, its random bits
   went into every console's file by the save word halves (coop_flags.cpp,
   ORed, saved by the host: 52 stars > 65, issue #18), and a blank file in
   its place started the guest at 0 stars, its doors shut. Such a guest
   plays the host's file as the host sends its save words while it plays:
   the link's halves (coop_four.cpp Coop_FlOut, the host's own: aid 0; every
   host runs the 2-4 player link). They are kept here from the lobby's first
   frame (Coop_HostHalfIn, Coop_HostFileWait),
   its go held until all 24 halves are in (10 s at most), and laid over a
   blank file with the bits the halves share (Coop_FlagsMaskOf: no lost
   caps, no "Lakitu, come", no coin records): the stars, the characters,
   the doors, keys and cannons of the host's file and nothing else (the
   words are the host's live file, what the halves give every console
   anyway). Our slot, never written (Coop_SvLend), our controller mode.
   Log 271 how (0 own, 1 the host's, 2 blank, 3 the host's words), slot,
   stars of the file taken; 272 the go held (frames), halves held. */
extern "C" u32 Coop_FlagsMaskOf(u32 w); /* coop_flags.cpp */
u16 gCoopHostHalf[24];   /* the host's save words (1..12), by halves, as it sends them */
volatile u32 gCoopHostHas; /* ...bit h: half h in (written in the wireless interrupt too) */
static u16 sHfWait;
static void *sHfScene;
#define COOP_HF_ALL 0xffffffu
#define COOP_HF_MAX 600 /* frames the lobby's go waits for the halves */
extern volatile u16 gCoopSlGot[4]; /* coop_four.cpp: the states' slices taken */
static void Coop_HostFileReset(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int a;
    gCoopHostHas = 0;
    for (a = 0; a < 4; a++)
        gCoopSlGot[a] = 0; /* (the lobby's figures wait for whole states) */
    OS_RestoreInterrupts(e);
    sHfWait = 0;
}
/* 4 players: a half of the host's own, from Coop_FlIn (wireless interrupt) */
extern "C" void Coop_HostHalfIn(int h, u16 v) {
    if (h < 0 || h >= 24)
        return;
    gCoopHostHalf[h] = v;
    gCoopHostHas |= 1u << h;
}
/* Each lobby frame, before Coop_LobbyLink (coop_native.cpp Coop_LobbyLinkX):
   1 while a guest's go must wait for the host's words (the caller holds it). */
extern "C" int Coop_HostFileWait(void *scene) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    if (scene != sHfScene) { /* a new lobby: the words of this one's host */
        sHfScene = scene;
        Coop_HostFileReset();
    }
    if (rt == 0 || !rt->active || rt->isHost || rt->introFrames)
        return 0;
    if (rt->peers[0].magic == 0 || !(rt->peers[0].flags & COOP_FLAG_IN_STAGE) || !Coop_LobbyGo())
        return 0;
    if (gCoopHostHas == COOP_HF_ALL || sHfWait >= COOP_HF_MAX)
        return 0;
    if (++sHfWait == 1 || sHfWait == COOP_HF_MAX)
        Coop_Log(272, sHfWait, (int)(gCoopHostHas & 0xfff), (int)(gCoopHostHas >> 12));
    return 1;
}
extern "C" void Coop_GuestFile(CoopRuntime *rt) {
    u32 blank[sizeof(SaveFileData) / 4]; /* (rt->savedFile is not word-aligned: the file is made here) */
    SaveFileData *f = (SaveFileData *)(void *)blank;
    const u8 *sf = rt->savedFile;
    int how = 0, i, n = 0;
    u8 mode = g_save_block.file.controller_mode;
    MI_CpuCopy8(&g_save_block.file, rt->savedFile, sizeof(g_save_block.file));
    rt->savedActive = g_save_block.active_file;
    if (!rt->isHost) {
        if (rt->peers[0].magic != 0 && !(rt->peers[0].flags & COOP_FLAG_IN_STAGE)) { /* the host's file and slot */
            MI_CpuCopy8(&rt->peers[0].fx, rt->savedFile, sizeof(g_save_block.file));
            rt->savedActive = ((const u8 *)&rt->peers[0].fx)[0x46];
            how = 1;
        } else {
            u32 has;
            OSIntrMode e;
            SaveImage::set_default_values(f);
            f->controller_mode = mode;
            if (rt->savedActive > 2) /* (no file chosen at its title: JOIN from there) */
                rt->savedActive = 0;
            how = 2;
            e = OS_DisableInterrupts();
            has = rt->peers[0].magic != 0 ? gCoopHostHas : 0;
            for (i = 0; i < 24; i++)
                if ((has >> i) & 1)
                    blank[i / 2 + 1] |= ((u32)gCoopHostHalf[i] << ((i & 1) * 16)) & Coop_FlagsMaskOf((u32)i / 2 + 1);
            OS_RestoreInterrupts(e);
            if (has != 0)
                how = 3;
            MI_CpuCopy8(blank, rt->savedFile, sizeof(SaveFileData));
            Coop_Log(272, sHfWait, (int)(has & 0xfff), (int)(has >> 12));
        }
    }
    for (i = 0; i < 30; i++) {
        u32 b = sf[0x14 + i];
        for (; b != 0; b &= b - 1)
            n++;
    }
    Coop_Log(271, how, rt->savedActive, n);
}
