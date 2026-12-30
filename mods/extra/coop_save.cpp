/* sm64ds-coop: the backup EEPROM writes, off the game thread and only where
   the bytes changed. A mods/extra file (no retail slot).
   Retail SaveImage::save_data_to_cart (src/engine/save/SaveData2.cpp) writes a
   slot (file s at s * 128, the mini-game block at 384) as [sum 2][magic 8]
   [data], to the primary copy and then to the mirror at +0x1000, each as
   three synchronous program+verify requests. save_current_file is the file
   record (78 bytes) and the mini-game block (750 bytes): ~62 EEPROM pages of
   32 bytes, ~360 ms with the game thread asleep, and the other console of a
   session waits for it.
   Here save_data_to_cart and read_data_from_cart go to coop_save_write / coop_save_read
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
   clear, and the mirror save after the host's, coop_save_sync) wrote the
   host's file over the guest's own file in that slot, or into it when it
   was empty. While the current file is lent (s_lent: coop_start_file on a
   guest, coop_save_lend), a write of g_save_block.file to a file slot is not
   made and reports success, and the host is asked to save its own file
   instead (our ptPad bumped: coop_save_sync there; the pause menu's Save
   did not bump it before, only a message box or a course clear); the
   guest's mirror save is not tried (coop_save_lent_now). The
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
                                made; 258 -1 lent 0 when s_lent changes) */
#include "base_types.h"
#include "coop.h"
#include "game/framework/process_root.h"
#include "engine/save/save_file.h"
#include "engine/save/save_section.h"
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

static u8 s_image[COOP_SV_IMG]; /* the queued images, at their cart offsets */
static u8 s_work[COOP_SV_IMG - 384];
static u8 s_readback[COOP_SV_PAGE];
static u16 s_len[4];
static u32 s_t_0[4];
static u8 s_result[4]; /* the last job's result: 0 ok, 1 failed */
static volatile u8 s_pending;
static volatile s8 s_current_job = -1;
static u8 s_on, s_init;
static u16 s_lock;
static OSThreadQueue s_work_q, s_idle_q, s_callback_q;
static volatile u8 s_callback_done;
static volatile s32 s_callback_result;
static OSThread s_thread;
static u64 s_stack[COOP_SV_STK / 8];
static u32 s_write_t[4], s_read_t[4];
struct CoopSaveDone {
    s8 slot;
    s16 wr;
    u32 dt;
};
static CoopSaveDone s_done[4];
static volatile u8 s_done_n;
static u8 s_wait_why;
static u32 s_wait_t;
static u8 s_lent;   /* g_save_block.file is another console's (a guest's copy of the host's) */
static u16 s_lent_n; /* its writes refused */

static inline u32 coop_save_cap(u32 s) { return s < 3 ? 128 : COOP_SV_IMG - 384; }

/* the card thread, at the end of our request: its result, before we let the
   lock go */
static void coop_save_callback(void *arg) {
    (void)arg;
    s_callback_result = g_card_common.cmd->result;
    s_callback_done = 1;
    OS_WakeupThread(&s_callback_q);
}
static int coop_save_io(int wr, u32 at, u8 *buf, u32 n) {
    OSIntrMode m;
    s_callback_done = 0;
    if (wr)
        CARDi_WriteAndVerifyBackup(at, buf, n, coop_save_callback, 0, 1);
    else
        CARDi_ReadBackup(at, buf, n, coop_save_callback, 0, 1);
    m = OS_DisableInterrupts();
    while (!s_callback_done)
        OS_SleepThread(&s_callback_q);
    OS_RestoreInterrupts(m);
    return s_callback_result == CARD_RESULT_SUCCESS;
}
/* one slot, both copies; 0 on a failed write (the mirror is then left alone) */
static int coop_save_job(u32 s, u32 n, s16 *wr) {
    u32 c, a, b, i, base;
    for (c = 0; c < 2; c++) {
        base = (s << 7) + c * COOP_SV_HALF;
        for (a = base; a < base + n; a = b) {
            const u8 *src = s_work + (a - base);
            int same, ok;
            b = (a & ~(u32)(COOP_SV_PAGE - 1)) + COOP_SV_PAGE;
            if (b > base + n)
                b = base + n;
            CARD_LockBackup(s_lock);
            same = coop_save_io(0, a, s_readback, b - a);
            for (i = 0; same && i < b - a; i++)
                same = s_readback[i] == src[i];
            ok = same || coop_save_io(1, a, (u8 *)src, b - a);
            CARD_UnlockBackup(s_lock);
            if (!ok)
                return 0;
            if (!same)
                (*wr)++;
        }
    }
    return 1;
}
static void coop_save_main(void *arg) {
    (void)arg;
    for (;;) {
        OSIntrMode m = OS_DisableInterrupts();
        u32 s, n, t0;
        s16 wr = 0;
        int ok;
        while (s_pending == 0) {
            s_current_job = -1;
            OS_WakeupThread(&s_idle_q); /* (switches to a waiter at once: look again) */
            if (s_pending == 0)
                OS_SleepThread(&s_work_q);
        }
        for (s = 0; !((s_pending >> s) & 1); s++)
            ;
        s_pending &= ~(1 << s);
        s_current_job = (s8)s;
        n = s_len[s];
        t0 = s_t_0[s];
        MI_CpuCopy8(s_image + (s << 7), s_work, n);
        OS_RestoreInterrupts(m);
        ok = coop_save_job(s, n, &wr);
        m = OS_DisableInterrupts();
        s_result[s] = !ok;
        if (s_done_n < 4) {
            CoopSaveDone *d = &s_done[s_done_n++];
            d->slot = (s8)s;
            d->wr = ok ? wr : (s16)(-1 - wr);
            d->dt = (u32)OS_GetTick() - t0;
        }
        OS_RestoreInterrupts(m);
    }
}

/* the game thread: wait till every queued image is on the cart */
static void coop_save_flush(int why) {
    OSIntrMode m;
    u32 t;
    if (!s_on)
        return;
    m = OS_DisableInterrupts();
    if (s_pending != 0 || s_current_job >= 0) {
        t = (u32)OS_GetTick();
        while (s_pending != 0 || s_current_job >= 0)
            OS_SleepThread(&s_idle_q);
        s_wait_why = (u8)why;
        s_wait_t += (u32)OS_GetTick() - t;
    }
    OS_RestoreInterrupts(m);
}

/* A guest's own lost caps (file_flags 24..29: cap_loss.inc). Its file stays
   its own on its cart, the lent one (the host's) is never written: its own
   file and slot are kept when it takes the host's (coop_guest_file), the lent
   one gets its own bits, and a save the guest would make (refused above)
   writes its own file again with the bits it has now, when they changed and
   the file is a real one (FILE_FLAG_SAVED: an empty slot stays empty). Log
   294 slot, the bits before, after. */
#define COOP_SV_CAP_BITS 0x3f000000u /* each character's lost cap (24..26) and Toad's (27..29) */
static SaveFileData s_own_file;
static u8 s_own_slot, s_own_ok;
static void coop_save_own_caps(void) {
    u32 b = g_save_block.file.file_flags & COOP_SV_CAP_BITS;
    if (!s_own_ok || (s_own_file.file_flags & COOP_SV_CAP_BITS) == b)
        return;
    coop_log(294, s_own_slot, (int)((s_own_file.file_flags & COOP_SV_CAP_BITS) >> 24), (int)(b >> 24));
    s_own_file.file_flags = (s_own_file.file_flags & ~COOP_SV_CAP_BITS) | b;
    SaveImage::save_file(s_own_slot, &s_own_file);
}
/* (1.3.9) Each guest console's character in the host's file. A file's
   record (sum 2, magic 8, its 68 bytes) leaves the last 50 bytes of its
   128-byte cart slot unused: retail never writes or reads them. The file's
   table of who plays whom goes there, right after the record, in both
   copies (the same job: the record's last page holds it), with the
   record's sum: a record written without it (an older build, a file copied
   or erased in the menu) leaves a table whose sum is not its record's, no
   table then (every guest starts over as its Yoshi). By character (Mario,
   Luigi, Wario): the 24-bit id of the guest console that plays it in this
   file (its MAC: coop_four.cpp), 0 none; the host's own is the file's
   m_character. Read with the file (read_data_from_cart of a file slot: the
   title menu's), written with every save of the file played (the active
   slot's g_save_block.file, a guest's own file); any other write of a file
   slot clears it on the cart. [0..1] 'C' 'T', [2..3] the record's sum,
   [4..12] the three ids, [13] the check. */
#define COOP_CT_AT  78
#define COOP_CT_LEN 14
static u8 s_ct[3][COOP_CT_LEN];
static u8 s_ct_ok; /* bit s: slot s's table known (read, or begun) */
static u8 coop_ct_check(const u8 *t) {
    u32 i;
    u8 k = 0x5a;
    for (i = 0; i < COOP_CT_LEN - 1; i++)
        k = (u8)((k << 1 | k >> 7) ^ t[i]);
    return k;
}
/* save_data_to_cart's sum: the magic's bytes, then each data byte (rotated) */
static u16 coop_save_sum(const u8 *data, u32 size) {
    u16 sum = 0;
    u32 i;
    for (i = 0; i < 8; i++)
        sum = (u16)(sum + g_save_magic[i]);
    for (i = 0; i < size; i++)
        sum = (u16)(((sum << 1) | (sum >> 15)) ^ data[i]);
    return sum;
}
/* the table of slot s, its record just read (sum; -1 none read) */
static void coop_ct_read(u32 s, int sum) {
    u8 *t = s_ct[s];
    u32 c;
    s_ct_ok &= (u8)~(1u << s);
    for (c = 0; c < 2 && sum >= 0; c++) {
        int ok;
        CARD_LockBackup(s_lock);
        ok = coop_save_io(0, (s << 7) + COOP_CT_AT + c * COOP_SV_HALF, t, COOP_CT_LEN);
        CARD_UnlockBackup(s_lock);
        if (ok && t[0] == 'C' && t[1] == 'T' && (t[2] | t[3] << 8) == sum && t[13] == coop_ct_check(t)) {
            s_ct_ok |= (u8)(1u << s);
            return;
        }
    }
}
/* the ids of the file played, its table begun empty if it had none (a new
   file, one of an older build); 0: no table there (no file slot, the host's
   file lent to us, no background writer) */
extern "C" u8 *coop_ct_own(void) {
    u32 s = g_save_block.active_file;
    if (!s_on || s >= 3 || s_lent)
        return 0;
    if (!((s_ct_ok >> s) & 1)) {
        MI_CpuClear8(s_ct[s], COOP_CT_LEN);
        s_ct_ok |= (u8)(1u << s);
    }
    return s_ct[s] + 4;
}
typedef int (*CoopSaveFn)(char *, u32, u32);
/* (Thumb: each code buffer called through a volatile pointer, a BLX register; a cast's call would be a Thumb BL into
   the data, HOOKS.md « thumb » case 4. save_data_to_cart and read_data_from_cart return by bx lr only) */
extern "C" int coop_save_write(char *data, u32 size, u32 file) {
    u8 *p;
    u16 sum;
    u32 n;
    OSIntrMode m;
    if (s_lent && file < 3 && data == (char *)&g_save_block.file) {
        if (s_lent_n < 65535)
            s_lent_n++;
        if (g_mb_segment_buffer != 0) /* the host saves its file instead (coop_save_sync there) */
            ((CoopRuntime *)g_mb_segment_buffer)->localState.ptPad++;
        coop_log(258, (int)file, g_save_block.active_file, s_lent_n);
        coop_save_own_caps();
        return 0;
    }
    if (!s_on || link_get_mode() == 2 || file > 3 || size + 10 > coop_save_cap(file) ||
        OSi_ThreadInfo.current != &OSi_LauncherThread) {
        CoopSaveFn volatile fn = (CoopSaveFn)(void *)s_write_t;
        coop_save_flush(4);
        return fn(data, size, file);
    }
    sum = coop_save_sum((const u8 *)data, size);
    m = OS_DisableInterrupts(); /* (the writer copies an image out with them off) */
    p = s_image + (file << 7);
    p[0] = (u8)sum;
    p[1] = (u8)(sum >> 8);
    MI_CpuCopy8(g_save_magic, p + 2, 8);
    MI_CpuCopy8(data, p + 10, size);
    n = size + 10;
    if (file < 3 && size == sizeof(SaveFileData)) { /* (1.3.9) the file's table after it */
        u8 *t = s_ct[file];
        if (((s_ct_ok >> file) & 1) && (((const SaveFileData *)data)->file_flags & FILE_FLAG_SAVED) &&
            ((data == (char *)&g_save_block.file && file == g_save_block.active_file) ||
             (data == (char *)&s_own_file && file == s_own_slot))) {
            t[0] = 'C';
            t[1] = 'T';
            t[2] = (u8)sum;
            t[3] = (u8)(sum >> 8);
            t[13] = coop_ct_check(t);
            MI_CpuCopy8(t, p + COOP_CT_AT, COOP_CT_LEN);
        } else { /* (another record there: a copy, an erase) */
            s_ct_ok &= (u8)~(1u << file);
            MI_CpuClear8(p + COOP_CT_AT, COOP_CT_LEN);
        }
        n = COOP_CT_AT + COOP_CT_LEN;
    }
    s_len[file] = (u16)n;
    s_t_0[file] = (u32)OS_GetTick();
    s_pending |= 1 << file;
    OS_WakeupThread(&s_work_q);
    OS_RestoreInterrupts(m);
    if (g_current_scene != 0 && g_current_scene->actor_id_value == 3)
        return 0; /* a stage: not waited for */
    coop_save_flush(2);
    return s_result[file];
}
extern "C" int coop_save_read(char *buf, u32 len, u32 slot) {
    CoopSaveFn volatile fn = (CoopSaveFn)(void *)s_read_t;
    int r;
    coop_save_flush(1);
    r = fn(buf, len, slot);
    if (slot < 3 && len == sizeof(SaveFileData)) /* (1.3.9: its table, retail's sum check passed: 0) */
        coop_ct_read(slot, r == 0 ? (int)coop_save_sum((const u8 *)buf, len) : -1);
    return r;
}

/* the retail body's first two words to `tramp`, then a jump past them; fn
   goes to `to`. Only over the expected words (no pc-relative one). */
static int coop_save_hook(void *fn, void *to, u32 *tramp, u32 w1) {
    volatile u32 *f = (volatile u32 *)fn;
    if (f[0] != COOP_ARM_PUSH_R4_R11_LR || f[1] != w1) /* stmdb sp!, {r4-r11, lr}; sub sp, sp, #n */
        return 0;
    tramp[0] = f[0];
    tramp[1] = f[1];
    tramp[2] = COOP_ARM_LDR_PC_NEXT;
    tramp[3] = (u32)fn + 8;
    DC_FlushRange(tramp, 16);
    IC_InvalidateRange(tramp, 16);
    f[1] = (u32)to;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    return 1;
}
/* the retail functions' second words (after COOP_ARM_PUSH_R4_R11_LR) */
#define COOP_SV_WRITE_WORD_1 0xe24dd02cu /* sub sp, sp, #0x2c: save_data_to_cart */
#define COOP_SV_READ_WORD_1  0xe24dd03cu /* sub sp, sp, #0x3c: read_data_from_cart */
static int coop_save_start(void) {
    s32 id;
    volatile u32 *w = (volatile u32 *)(void *)&SaveImage::save_data_to_cart;
    volatile u32 *r = (volatile u32 *)(void *)&SaveImage::read_data_from_cart;
    if (w[0] != COOP_ARM_PUSH_R4_R11_LR || w[1] != COOP_SV_WRITE_WORD_1 || r[0] != COOP_ARM_PUSH_R4_R11_LR || r[1] != COOP_SV_READ_WORD_1)
        return 2; /* not the retail words (hooked already) */
    if (gCurrentBackupSpec == 0 || CARD_GetCurrentBackupType() != 3329 || CARD_GetBackupTotalSize() != 8192)
        return 1 + 4 * coop_save_hook((void *)w, (void *)&coop_save_write, s_write_t, COOP_SV_WRITE_WORD_1); /* not the EEPROM 64 Kbit the game identifies: the lent-file check alone */
    if ((id = OS_GetLockID()) < 0)
        return 3 + 4 * coop_save_hook((void *)w, (void *)&coop_save_write, s_write_t, COOP_SV_WRITE_WORD_1);
    s_lock = (u16)id;
    s_thread.id = OS_THREAD_MAX_NUM;
    OS_CreateThread(&s_thread, coop_save_main, 0, s_stack + COOP_SV_STK / 8, COOP_SV_STK,
                    OS_GetThreadPriority(&OSi_LauncherThread) + 1);
    if (s_thread.id >= OS_THREAD_MAX_NUM || OSi_ThreadInfo.entry[s_thread.id] != &s_thread) {
        OS_ReleaseLockID(s_lock);
        return 4 + 4 * coop_save_hook((void *)w, (void *)&coop_save_write, s_write_t, COOP_SV_WRITE_WORD_1); /* no thread id left */
    }
    OS_WakeupThreadDirect(&s_thread); /* (it sleeps on s_work_q at once) */
    s_on = 1;
    coop_save_hook((void *)r, (void *)&coop_save_read, s_read_t, COOP_SV_READ_WORD_1);
    coop_save_hook((void *)w, (void *)&coop_save_write, s_write_t, COOP_SV_WRITE_WORD_1);
    return 0;
}
extern "C" int coop_save_bg(void) { return s_on; }
/* g_save_block.file lent (1: a guest's copy of the host's file, coop_start_file)
   or this console's own (0: the host's start, a file loaded by the title menu) */
extern "C" int coop_save_lent_now(void) { return s_lent; }
extern "C" void coop_save_lend(int on) {
    on = on != 0;
    if (on != s_lent) {
        s_lent = (u8)on;
        coop_log(258, -1, on, s_lent_n);
    }
}

/* every frame (coop_sync_pre_scene), before coop_prof's hooks */
extern "C" void coop_save_frame(void) {
    OSIntrMode m;
    CoopSaveDone d[4];
    int i, n;
    if (!s_init) {
        s_init = 1;
        i = coop_save_start();
        coop_log(125, 0, s_on, i);
    }
    if (!s_on)
        return;
    if (g_lid_state != 0)
        coop_save_flush(3);
    m = OS_DisableInterrupts();
    n = s_done_n;
    for (i = 0; i < n; i++)
        d[i] = s_done[i];
    s_done_n = 0;
    OS_RestoreInterrupts(m);
    for (i = 0; i < n; i++)
        coop_log(124, d[i].slot, d[i].wr, (int)(d[i].dt * 2 / 1047));
    if (s_wait_why != 0) {
        coop_log(125, s_wait_why, (int)(s_wait_t * 2 / 1047), 0);
        s_wait_why = 0;
        s_wait_t = 0;
    }
}

/* The file the lobby starts (coop_lobby_link, at its go): rt->savedFile and
   rt->savedActive. The host plays its own. A guest plays the host's, as its
   state slices bring it (fx and byte 0x46, its slot) while the host is in
   the lobby. A guest that joins a game already running (a fourth console
   turned on while three play) finds the host in a stage, whose fx is its
   player's collisions and events, not a file: taken as one, its random bits
   went into every console's file by the save word halves (coop_flags.cpp,
   ORed, saved by the host: 52 stars > 65, issue #18), and a blank file in
   its place started the guest at 0 stars, its doors shut. Such a guest
   plays the host's file as the host sends its save words while it plays:
   the link's halves (coop_four.cpp coop_flag_out, the host's own: aid 0; every
   host runs the 2-4 player link). They are kept here from the lobby's first
   frame (coop_host_half_in, coop_host_file_wait),
   its go held until all 24 halves are in (10 s at most), and laid over a
   blank file with the bits the halves share (coop_flags_mask_of: no lost
   caps, no "Lakitu, come", no coin records): the stars, the characters,
   the doors, keys and cannons of the host's file and nothing else (the
   words are the host's live file, what the halves give every console
   anyway). Our slot, never written (coop_save_lend), our controller mode.
   Log 271 how (0 own, 1 the host's, 2 blank, 3 the host's words), slot,
   stars of the file taken; 272 the go held (frames), halves held. */
extern "C" u32 coop_flags_mask_of(u32 w); /* coop_flags.cpp */
extern "C" u8 coop_chars_67(void); /* coop_four.cpp: the host's guests' characters, its file's byte 67 */
u16 g_coop_host_half[24];   /* the host's save words (1..12), by halves, as it sends them */
volatile u32 g_coop_host_has; /* ...bit h: half h in (written in the wireless interrupt too) */
static u16 s_host_half_wait;
static u32 s_host_half_scene; /* the lobby the words are of: its scene's unique_id (0: none) */
#define COOP_HF_ALL 0xffffffu
#define COOP_HF_MAX 600 /* frames the lobby's go waits for the halves */
/* Nobody joins a game in its opening: the go waits as long as the host's
   file (its event_flags' low half) has no FILE_EVENT_INTRO_DONE, so the
   guest's file has it and starts in control, beside the others (its own
   opening would go on alone, the host's flag coming in the middle of it) */
#define COOP_HF_EVENTS 2 /* (half h: save word h / 2 + 1, event_flags' low half) */
extern volatile u16 g_coop_slot_got[4]; /* coop_four.cpp: the states' slices taken */
static void coop_host_file_reset(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int a;
    g_coop_host_has = 0;
    for (a = 0; a < 4; a++)
        g_coop_slot_got[a] = 0; /* (the lobby's figures wait for whole states) */
    OS_RestoreInterrupts(e);
    s_host_half_wait = 0;
}
/* 4 players: a half of the host's own, from coop_flag_in (wireless interrupt) */
extern "C" void coop_host_half_in(int h, u16 v) {
    if (h < 0 || h >= 24)
        return;
    g_coop_host_half[h] = v;
    g_coop_host_has |= 1u << h;
}
/* Each lobby frame, before coop_lobby_link (coop_native.cpp coop_lobby_link_x):
   1 while a guest's go must wait for the host's words (the caller holds it). */
extern "C" int coop_host_file_wait(void *scene) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    u32 id = scene != 0 ? ((fBase_c *)scene)->unique_id : 0;
    /* a new lobby: the words of this one's host. Told by the scene's number, not
       its address: the lobby after a Save & Quit is made where the last one was,
       and kept the last one's words, so a late guest's go waited for none (#56) */
    if (id != s_host_half_scene) {
        s_host_half_scene = id;
        coop_host_file_reset();
    }
    if (rt == 0 || !rt->active || rt->isHost || rt->introFrames)
        return 0;
    if (rt->peers[0].magic == 0 || !(rt->peers[0].flags & COOP_FLAG_IN_STAGE) || !coop_lobby_go())
        return 0;
    if ((g_coop_host_has & (1u << COOP_HF_EVENTS)) && !(g_coop_host_half[COOP_HF_EVENTS] & FILE_EVENT_INTRO_DONE))
        return 1; /* (the host's opening: no time limit) */
    if (g_coop_host_has == COOP_HF_ALL || s_host_half_wait >= COOP_HF_MAX)
        return 0;
    if (++s_host_half_wait == 1 || s_host_half_wait == COOP_HF_MAX)
        coop_log(272, s_host_half_wait, (int)(g_coop_host_has & COOP_LOG_LOW12), (int)(g_coop_host_has >> 12));
    return 1;
}
extern "C" void coop_guest_file(CoopRuntime *rt) {
    u32 blank[sizeof(SaveFileData) / 4]; /* (rt->savedFile is not word-aligned: the file is made here) */
    SaveFileData *f = (SaveFileData *)(void *)blank;
    const u8 *sf = rt->savedFile;
    int how = 0, i, n = 0;
    u8 mode = g_save_block.file.controller_mode;
    u32 own = g_save_block.file.file_flags & COOP_SV_CAP_BITS; /* (ours, or the lent one's: ours already) */
    MI_CpuCopy8(&g_save_block.file, rt->savedFile, sizeof(g_save_block.file));
    rt->savedActive = g_save_block.active_file;
    if (!rt->isHost && !s_lent) { /* our own file and slot (coop_save_own_caps) */
        MI_CpuCopy8(&g_save_block.file, &s_own_file, sizeof(s_own_file));
        s_own_slot = g_save_block.active_file;
        s_own_ok = s_own_slot < 3 && (s_own_file.file_flags & FILE_FLAG_SAVED) != 0;
    }
    if (!rt->isHost) {
        if (rt->peers[0].magic != 0 && !(rt->peers[0].flags & COOP_FLAG_IN_STAGE)) { /* the host's file and slot */
            MI_CpuCopy8(&rt->peers[0].fx, rt->savedFile, sizeof(g_save_block.file));
            rt->savedActive = ((const u8 *)&rt->peers[0].fx)[70];
            how = 1;
            if (coop_chars_67() != 0) /* (1.3.9) its guests' characters, as its plan has them now */
                rt->savedFile[67] = coop_chars_67();
        } else {
            u32 has;
            OSIntrMode e;
            SaveImage::set_default_values(f);
            f->controller_mode = mode;
            if (rt->savedActive > 2) /* (no file chosen at its title: JOIN from there) */
                rt->savedActive = 0;
            how = 2;
            e = OS_DisableInterrupts();
            has = rt->peers[0].magic != 0 ? g_coop_host_has : 0;
            for (i = 0; i < 24; i++)
                if ((has >> i) & 1)
                    blank[i / 2 + 1] |= ((u32)g_coop_host_half[i] << ((i & 1) * 16)) & coop_flags_mask_of((u32)i / 2 + 1);
            OS_RestoreInterrupts(e);
            if (has != 0)
                how = 3;
            MI_CpuCopy8(blank, rt->savedFile, sizeof(SaveFileData));
            rt->savedFile[67] = coop_chars_67(); /* (1.3.9) the characters the host's file keeps for us (the go: f[65]) */
            coop_log(272, s_host_half_wait, (int)(has & COOP_LOG_LOW12), (int)(has >> 12));
        }
    }
    if (!rt->isHost) { /* our own lost caps in the lent file (file_flags' high byte, rt->savedFile not aligned) */
        u8 *hi = rt->savedFile + 7;
        *hi = (u8)((*hi & ~(COOP_SV_CAP_BITS >> 24)) | (own >> 24));
    }
    for (i = 0; i < 30; i++) {
        u32 b = sf[20 + i];
        for (; b != 0; b &= b - 1)
            n++;
    }
    coop_log(271, how, rt->savedActive, n);
}
