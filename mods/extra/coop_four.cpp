/* sm64ds-coop: the 4-player mode's link (host + up to 3 children). A
   mods/extra file (no retail slot).
   Every host makes this link (2 to 4 players): its own game id
   (COOP_GGID4_LO: a v1.1 host or build never pairs with it), maxEntry 3
   and compact packets.
   Children hear only the host, so the host relays: every packet of its
   carries every console's lockstep record (CoopLinkStep4, by aid), each with the
   newest input frame its console holds of every other (ack). A player
   state (CoopPlayerState, 200 bytes) travels in 48-byte slices, one per
   packet: a child sends its own in turn, the host relays everyone's (its
   own too) in turn, so rt->peers[aid] fills on every console (level, area,
   character, position for the minimap; a few frames late). The host's
   plan (CoopPlan, coop_native.cpp) says which consoles form a session.
     child  (COOP_C4 180): magic, aid, seq | CoopLinkStep4 | slice
     parent (COOP_P4 512): magic, mask, seq | CoopLinkStep4[4] | plan | slice
   While a world transfer runs, the frame's second packet carries its
   parts instead (CoopTransfer's 24-byte head and up to COOP_WX4_DATA bytes):
     child  WXC: magic, aid, seq | its part
     parent WXP: magic, n, seq | n x (aid, length, part): its own and the
                 newest of each child's (a chunk relayed once, heads always)
   Sizes: MP 330 + 4 (512 + 38) + 3 (112 + 4 (180 + 32)) = 5410 us of the
   5600; the parent's receive buffer 2 x ((8 + 3 (12 + 180) + 31) & ~31) =
   0x4c0, the runtime's. */
#include "base_types.h"
#include "coop.h"
#include "coop_rt.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/wm/wm_internal_views.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/wm/wm_types.h"
#include "nitro/wm/wm_functions.h"
#include "nitro/pad/pad_input.h"
#include "engine/save/save_section.h"
#include "nitro/os/os_ticks.h"
/* MI_CpuCopy8 copies a byte a time; when both ends and the size are word
   aligned MIi_CpuCopy32 writes the same bytes (no copy here overlaps) */
static inline void coop_copy(const void *s, void *d, u32 n) {
    if ((((u32)s | (u32)d | n) & 3) == 0)
        MIi_CpuCopy32(s, d, n);
    else
        MI_CpuCopy8(s, d, n);
}
extern "C" {
extern void *g_mb_segment_buffer; /* the link runtime */
void coop_sync_recv_touch(void); /* (coop_native.cpp) */
void coop_on_send_done_x(void *arg); /* coop_pace.cpp: every link send's end */
void DC_FlushRange(const void *startAddr, u32 nBytes);
u8 coop_sync_ack_of(int aid); /* coop_native.cpp: the newest input frame of aid's we hold (low byte) */
void coop_sync_link_step_4_x(CoopLinkStep4X *x);       /* ...what rides along our record */
void coop_sync_plan_make(CoopPlan *pl);  /* ...the host's plan, this frame */
void coop_transfer_in_4(int aid, const u8 *w, int len); /* ...a console's transfer part (wireless interrupt) */
}
#define COOP_SL 16 /* a slice's bytes */
#define COOP_SLN ((sizeof(CoopPlayerState) + COOP_SL - 1) / COOP_SL)
typedef struct CoopSlice {
    u8 ai;        /* whose state << 4 | which slice (bytes idx * COOP_SL..); 0xff: none */
    u8 fl;        /* a save word's half, whole here (coop_flags.cpp): whose << 6 | half + 1 (1..24; 0 none) */
    u16 fv;       /* ...its 16 bits (half h: word h / 2 + 1, the high bits if h is odd) */
    u8 d[COOP_SL];
} CoopSlice;      /* 20 bytes */
typedef char CoopSlotFits[COOP_SLN <= 15 ? 1 : -1];
#define COOP_SL_AID(sl) ((sl)->ai >> 4)
#define COOP_SL_IDX(sl) ((sl)->ai & 15)
typedef struct CoopPacket4Child {
    u8 magic;     /* COOP_PKT4_CHILD */
    u8 aid;
    u16 seq;
    CoopLinkStep4 ls;
    CoopSlice sl;
    u8 spare[COOP_C4 - 4 - sizeof(CoopLinkStep4) - sizeof(CoopSlice)];
} CoopPacket4Child;
typedef struct CoopPacket4Parent {
    u8 magic;     /* COOP_PKT4_PARENT */
    u8 mask;      /* connected aids, bit 6 the start prompt open, bit 7 started (the 2-player broadcast's) */
    u16 seq;
    CoopLinkStep4 ls[COOP_MAX_PLAYERS];
    CoopPlan plan;
    CoopSlice sl;
} CoopPacket4Parent;
#define COOP_WX4_HEAD 24
#define COOP_WX4_PART (COOP_C4 - 4) /* a part: head + data */
typedef struct CoopPacket4TransferC {
    u8 magic;     /* COOP_PKT4_WXC */
    u8 aid;
    u16 seq;
    u8 w[COOP_WX4_PART];
} CoopPacket4TransferC;
typedef char CoopPacket4TransferCOk[sizeof(CoopPacket4TransferC) == COOP_C4 ? 1 : -1];
typedef char CoopTransfer4DataOk[COOP_WX4_PART - COOP_WX4_HEAD == COOP_WX4_DATA ? 1 : -1];
typedef char CoopPacket4ChildOk[sizeof(CoopPacket4Child) == COOP_C4 ? 1 : -1];
typedef char CoopPacket4ParentOk[sizeof(CoopPacket4Parent) == COOP_P4 ? 1 : -1];
typedef char CoopPacket4SendOk[COOP_P4 <= sizeof(((CoopRuntime *)0)->txBuf) ? 1 : -1];

#define COOP_RT ((CoopRuntime *)g_mb_segment_buffer)

/* every console's newest record, by aid (the wireless IRQ writes them) */
static CoopLinkStep4 s_recv_4[COOP_MAX_PLAYERS];
static u8 s_slot_out, s_slot_aid; /* the next slice we send: its index, whose (host: rotates over aids) */

/* ---- the mode ----
   One link for 2 to 4 players (the user's choice, 2026-12-07: one code to
   keep, not a 2-player one besides): every host makes this one. The
   2-player link's code is still there, unused, until it goes. */
/* (dead, l39) coop_four_menu and coop_four_reset: in the title's overlay (OV007, tools/fast_mod_build.py
   OV_SECTIONS), the title's alone (coop_menu_hook, coop_title_quit: coop_native/title.inc); their data resident */
#pragma define_section coop_ov007 ".coop_ov007" ".coop_ov007_bss" RWX
#pragma section coop_ov007 begin
extern "C" void coop_four_menu(void) {
}
#pragma section coop_ov007 end
extern "C" int coop_want_four(void) {
    return 1;
}
/* A host's beacon (coop_on_scan): its protocol version (game id bytes 6-7) is
   ours, or the guest does not join it (and says so: rooms.inc, coop_error_version,
   the error screen). The solo game never scans. */
static u8 s_ver_bad;
extern "C" u16 g_coop_proto_want;
u16 g_coop_proto_want = COOP_PROTO; /* (a variable: the lab's guest of another version pokes it) */
#define COOP_SSID_TAG0   'S'
#define COOP_SSID_TAG1   'M'
#define COOP_SSID_TAG2   'C'
#define COOP_SSID_TAG3   'P'
#define COOP_SSID_VER_LO 4
#define COOP_SSID_VER_HI 5
#define COOP_SSID_LEN    24 /* WM_SIZE_CHILD_SSID */
extern "C" u8 g_coop_child_ssid[];
extern "C" int coop_host_ver_ok(const u8 *gi) {
    if ((u16)(gi[6] | gi[7] << 8) == g_coop_proto_want) {
        g_coop_child_ssid[COOP_SSID_VER_LO] = (u8)(g_coop_proto_want & U8_MAX); /* (coop_host_child_in) */
        g_coop_child_ssid[COOP_SSID_VER_HI] = (u8)(g_coop_proto_want >> 8);
        s_ver_bad = 0;
        return 1;
    }
    if (!s_ver_bad)
        coop_log(280, gi[6] | gi[7] << 8, g_coop_proto_want, 0);
    s_ver_bad = 1;
    return 0;
}
/* The other way: a guest of another version that joins anyway (v1.3.2 and
   older check no version in the beacon; v1.3.3 joins a 0 only, so no
   v1.3.4 host). A guest of this build says its version as it connects (the
   connection's child SSID: our tag, then the version); the host lets in
   only a guest that says its own, and disconnects any other (old builds
   send 24 zero bytes) before it takes a seat: no seat in the lobby, none of
   its packets taken (coop_aid_in). Log 284: the aid, the version it sent. */
extern "C" u8 g_coop_child_ssid[COOP_SSID_LEN];
u8 g_coop_child_ssid[COOP_SSID_LEN] = {COOP_SSID_TAG0, COOP_SSID_TAG1, COOP_SSID_TAG2, COOP_SSID_TAG3,
                                       COOP_PROTO & U8_MAX, COOP_PROTO >> 8};
typedef struct CoopParentCallback { /* WMStartParentCallback (NitroSDK): its CONNECTED event */
    u16 apiid, errcode, wlCmdID, wlResult, state;
    u8 macAddress[6];
    u16 aid, reason;
    u8 ssid[COOP_SSID_LEN];
    u16 parentSize, childSize;
} CoopParentCallback;
static u8 s_ver_refused; /* the aids a guest of another version came in on (until one of ours does) */
extern "C" void coop_wm_event(int state, int aid);
extern "C" int coop_aid_in(int aid) {
    return aid >= 1 && aid < COOP_MAX_PLAYERS && !(s_ver_refused & (1 << aid));
}
static void coop_chars_console_in(int aid, const u8 *mac);
extern "C" void coop_host_child_in(void *arg) { /* (WM callback) */
    const CoopParentCallback *cb = (const CoopParentCallback *)arg;
    CoopRuntime *rt = COOP_RT; /* (its caller checked it) */
    const u8 *v = cb->ssid;
    u16 ver = (u16)(v[COOP_SSID_VER_LO] | v[COOP_SSID_VER_HI] << 8);
    coop_wm_event(cb->state, cb->aid);
    if (rt == 0 || cb->aid < 1 || cb->aid >= COOP_MAX_PLAYERS) {
        WM_Disconnect(0, cb->aid);
        return;
    }
    if (v[0] != COOP_SSID_TAG0 || v[1] != COOP_SSID_TAG1 || v[2] != COOP_SSID_TAG2 || v[3] != COOP_SSID_TAG3 ||
        ver != g_coop_proto_want) {
        s_ver_refused |= (u8)(1 << cb->aid);
        rt->connectedMask &= (u8)~(1 << cb->aid);
        coop_log(284, cb->aid, ver, 0);
        WM_Disconnect(0, cb->aid);
        return;
    }
    s_ver_refused &= (u8)~(1 << cb->aid);
    coop_chars_console_in(cb->aid, cb->macAddress); /* (1.3.9: which console it is) */
    rt->connectedMask |= (u8)(1u << cb->aid);
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" int coop_four(void) {
    const CoopRuntime *rt = COOP_RT;
    return rt != 0 && rt->active && rt->four;
}
#pragma section ITCM end

/* ---- the lockstep records ---- */
/* aid's newest record, its ack ours (a member's: coop_sync_recv_of) */
extern "C" const CoopLinkStep *coop_recv_4_link_step(int aid) {
    return &s_recv_4[aid & (COOP_MAX_PLAYERS - 1)].ls;
}
static void coop_link_step_4_out(CoopLinkStep4 *o) {
    int a;
    /* our record where the link step writes it (coop_send_enemies: the host's
       is in its broadcast, a child's in txEnemies) */
    coop_copy(coop_send_enemies(), &o->ls, sizeof(CoopLinkStep));
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        o->ack[a] = coop_sync_ack_of(a);
    coop_sync_link_step_4_x(&o->x);
}
/* what rides along aid's newest record (the transfer's apply counts, its age) */
extern "C" const CoopLinkStep4X *coop_recv_4_x(int aid) {
    return &s_recv_4[aid & (COOP_MAX_PLAYERS - 1)].x;
}
/* ---- the host's plan (the host: made each send; a child: the host's newest) ---- */
static CoopPlan s_plan_4;
extern "C" const CoopPlan *coop_plan_4(void) {
    return &s_plan_4;
}
#if COOP_STATS
/* when each console's ack of our inputs last moved on (the PING: its
   round trip ends there, not at a later copy of the same packet) */
static volatile u32 s_ack_tick[COOP_MAX_PLAYERS];
extern "C" u32 coop_ack_tick(int aid) {
    return s_ack_tick[aid & (COOP_MAX_PLAYERS - 1)];
}
#endif
/* ---- a console gone silent in a session (off, out of range) ----
   It sends a record every frame, waiting or not: none from it for
   COOP_GONE_TX of the host's sends while it ran our session, and the host
   lets it go as if it had left there. Its newest record, the frame it
   stopped at, goes on to everyone as its last one (sess 0, the same
   session's number): every console runs its player up to that frame and
   drops it after (coop_sync_drop), the others play on. Children hear its
   records only through the host: none holds a frame of it past the
   host's. If it comes back still in that session, its records are not
   taken (the others have dropped it); it sees its own relayed record say
   it left and ends its session (coop_dropped_4). Before: everyone waited
   10 s for its frame (log 34), then the session ended for all (3P L32). */
#if COOP_NOLS
#define COOP_GONE_TX 75 /* (no lockstep: nobody waits for it meanwhile; 2.5 s at 30 sends a second, past a radio cut,
   before the link's own drop (about 4 s): a console off leaves the others in under 3 s) */
#else
#define COOP_GONE_TX 20
#endif
static u8 s_age_4[COOP_MAX_PLAYERS];  /* host: its sends since aid's last packet */
static u8 s_dead_4[COOP_MAX_PLAYERS], s_dead_session[COOP_MAX_PLAYERS], s_dead_ep[COOP_MAX_PLAYERS];
static u8 s_self_mag, s_self_session, s_self_ep; /* child: our own record as the host relays it */
#if COOP_DEBUG
static u8 s_age_max_4;
static u16 s_age_tick_4;
#endif
static void coop_gone_4_tick(void) { /* (host, each send: interrupts on) */
    const CoopRuntime *rt = COOP_RT;
    int a;
#if COOP_DEBUG
    if (++s_age_tick_4 >= 600) { /* (probe, log 248: the longest silence of a live console, host sends) */
        coop_log(248, s_age_max_4, rt->connectedMask, 0);
        s_age_tick_4 = 0;
        s_age_max_4 = 0;
    }
#endif
    for (a = 1; a < COOP_MAX_PLAYERS; a++) {
        CoopLinkStep *r = &s_recv_4[a].ls;
        OSIntrMode e;
        if ((!COOP_NOLS && !(rt->connectedMask & (1u << a))) || s_dead_4[a] || r->magic != 'L' || COOP_SESS(r->sess) != 1) {
            s_age_4[a] = 0;
            continue;
        }
        e = OS_DisableInterrupts();
#if COOP_NOLS
        /* (no lockstep: off the link (off, out of range, its room left), it is let go now. Kept
           waiting for, it never was: nobody waits, its age began again there, and every member
           counted it for good; its newest record is its last, relayed to all: coop_send_4) */
        if (!(rt->connectedMask & (1u << a)))
            s_age_4[a] = COOP_GONE_TX; /* (over it below) */
#endif
        if (s_age_4[a] < 255)
            s_age_4[a]++;
#if COOP_DEBUG
        if (s_age_4[a] > s_age_max_4) /* (probe) the longest silence of a live console */
            s_age_max_4 = s_age_4[a];
#endif
        if (s_age_4[a] > COOP_GONE_TX) {
            s_dead_4[a] = 1;
            s_dead_session[a] = r->sess;
            s_dead_ep[a] = r->epoch;
            r->sess = (u8)(r->sess & 0xf8); /* (left, its session's number kept) */
            OS_RestoreInterrupts(e);
            coop_sync_recv_touch(); /* (a receive record written here: coop_sync_merge takes it) */
            coop_log(245, a, r->last, r->epoch);
            continue;
        }
        OS_RestoreInterrupts(e);
    }
}
/* we were let go (the host heard nothing of ours): our session ends here */
extern "C" int coop_dropped_4(u8 sess, u8 epoch) {
    return !COOP_RT->isHost && s_self_mag == 'L' && s_self_ep == epoch && s_self_session == (u8)(sess & 0xf8);
}
static void coop_link_step_4_in(int aid, const CoopLinkStep4 *in) {
    CoopLinkStep4 *r = &s_recv_4[aid & (COOP_MAX_PLAYERS - 1)];
    u8 nack = in->ack[COOP_RT->localAid & (COOP_MAX_PLAYERS - 1)];
    if (COOP_RT->isHost && s_dead_4[aid & (COOP_MAX_PLAYERS - 1)]) {
        if (in->ls.magic == 'L' && in->ls.sess == s_dead_session[aid & (COOP_MAX_PLAYERS - 1)] && in->ls.epoch == s_dead_ep[aid & (COOP_MAX_PLAYERS - 1)])
            return; /* (back, still in the session it was let go from: its last record stays) */
        s_dead_4[aid & (COOP_MAX_PLAYERS - 1)] = 0;
    }
#if COOP_STATS
    if ((u8)(nack - r->ls.ack) - 1u < 127u)
        s_ack_tick[aid & (COOP_MAX_PLAYERS - 1)] = (u32)OS_GetTick();
#endif
    coop_copy(in, r, sizeof(CoopLinkStep4));
    r->ls.ack = nack;
}

/* ---- the save's trigger words (coop_flags.cpp) ----
   The 2-player link sent them in the player state, word and number apart:
   here the state comes a slice at a time, and the two from different
   frames (or the lobby's name) ORed wrong bits into wrong words (stars,
   doors). Now a 16-bit half and its number, whole in the slice's head:
   each console sends its own in turn (24 halves); the host keeps every
   console's halves and relays them in turn with its own, one a packet.
   Taken in the interrupt into a queue; the frame ORs them into the file. */
#define COOP_FL_H 24
#define COOP_FLQ 16
static u16 s_flag_tab[COOP_MAX_PLAYERS][COOP_FL_H]; /* host: each console's halves as it sent them */
static u32 s_flag_has[COOP_MAX_PLAYERS];             /* ...bit h: half h held */
static u8 s_flag_mine, s_flag_rel;                       /* our next half; the host's next (aid, half) relayed */
/* A half that changed goes out first, in the next packet, then the turn goes on (a lost one comes back with it):
   in turn only, a bit set on one console took up to 96 halves' packets a hop (4P: 3.2 s, WP-C 26/12, c12b0cf). */
static u16 s_flag_sent[COOP_FL_H];               /* our halves as last sent */
static u32 s_flag_new[COOP_MAX_PLAYERS];         /* host: bit h, another console's half h changed, not relayed yet */
static u8 s_flag_alt;                            /* every other packet only: the turn goes on whatever changes */
static volatile u8 s_flag_qw, s_flag_qr;
static u8 s_flag_qa[COOP_FLQ], s_flag_qh[COOP_FLQ];
static u16 s_flag_qv[COOP_FLQ];
#if COOP_LOG
static volatile u16 s_flag_recv, s_flag_drop; /* (debug: log 179) halves taken, dropped (queue full) */
#endif
static int coop_flag_mine_ok(void) { /* our file is the one played (not the lobby's name in the state) */
    return (COOP_RT->localState.flags & COOP_FLAG_IN_STAGE) != 0;
}
static u16 coop_flag_half(int h) {
    u32 v = ((const u32 *)&g_save_block.file)[h / 2 + 1];
    return (u16)((h & 1) ? v >> 16 : v);
}
static int coop_flag_changed(void) { /* our first half changed since sent, -1: none */
    int h;
    for (h = 0; h < COOP_FL_H; h++)
        if (coop_flag_half(h) != s_flag_sent[h])
            return h;
    return -1;
}
static void coop_flag_out(CoopSlice *sl) {
    const CoopRuntime *rt = COOP_RT;
    int k, a, h;
    sl->fl = 0;
    sl->fv = 0;
    if (!rt->isHost) {
        if (!coop_flag_mine_ok())
            return;
        h = (s_flag_alt ^= 1) != 0 ? coop_flag_changed() : -1;
        if (h < 0)
            h = s_flag_mine = (u8)((s_flag_mine + 1) % COOP_FL_H);
        s_flag_sent[h] = coop_flag_half(h);
        sl->fl = (u8)(rt->localAid << 6 | (h + 1));
        sl->fv = s_flag_sent[h];
        return;
    }
    if ((s_flag_alt ^= 1) != 0) {
        if (coop_flag_mine_ok() && (h = coop_flag_changed()) >= 0) {
            s_flag_sent[h] = coop_flag_half(h);
            sl->fl = (u8)(rt->localAid << 6 | (h + 1));
            sl->fv = s_flag_sent[h];
            return;
        }
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            u32 m = s_flag_new[a] & s_flag_has[a];
            if (a == rt->localAid || m == 0 || !(rt->connectedMask & (1u << a)))
                continue;
            for (h = 0; !((m >> h) & 1); h++)
                ;
            s_flag_new[a] &= ~(1u << h);
            sl->fl = (u8)(a << 6 | (h + 1));
            sl->fv = s_flag_tab[a][h];
            return;
        }
    }
    for (k = 0; k < COOP_MAX_PLAYERS * COOP_FL_H; k++) {
        s_flag_rel = (u8)((s_flag_rel + 1) % (COOP_MAX_PLAYERS * COOP_FL_H));
        a = s_flag_rel / COOP_FL_H;
        h = s_flag_rel % COOP_FL_H;
        if (a == rt->localAid) {
            if (!coop_flag_mine_ok())
                continue;
            sl->fv = coop_flag_half(h);
        } else if (!(rt->connectedMask & (1u << a))) {
            s_flag_has[a] = 0; /* (gone: a new console there sends its own) */
            continue;
        } else if (!((s_flag_has[a] >> h) & 1)) {
            continue;
        } else {
            sl->fv = s_flag_tab[a][h];
        }
        sl->fl = (u8)(a << 6 | (h + 1));
        return;
    }
}
extern "C" void coop_host_half_in(int h, u16 v);
static void coop_flag_in(const CoopSlice *sl) { /* (wireless interrupt) */
    int h = (sl->fl & 63) - 1;
    u8 w = s_flag_qw;
    if (h < 0 || h >= COOP_FL_H || (sl->fl >> 6) == COOP_RT->localAid)
        return;
    if ((sl->fl >> 6) == 0) /* the host's own: a late guest's file (coop_save.cpp) */
        coop_host_half_in(h, sl->fv);
    if ((u8)(w - s_flag_qr) >= COOP_FLQ) {
#if COOP_LOG
        s_flag_drop++;
#endif
        return;
    }
    s_flag_qa[w % COOP_FLQ] = (u8)(sl->fl >> 6);
    s_flag_qh[w % COOP_FLQ] = (u8)h;
    s_flag_qv[w % COOP_FLQ] = sl->fv;
    s_flag_qw = (u8)(w + 1);
#if COOP_LOG
    s_flag_recv++;
#endif
}
/* the next half another console gave (1), 0: none. The host keeps it to relay. */
extern "C" int coop_flag_4_take(int *aid, int *h, u16 *v) {
    OSIntrMode e = OS_DisableInterrupts();
    u8 r = s_flag_qr;
    if (r == s_flag_qw) {
        OS_RestoreInterrupts(e);
        return 0;
    }
    *aid = s_flag_qa[r % COOP_FLQ];
    *h = s_flag_qh[r % COOP_FLQ];
    *v = s_flag_qv[r % COOP_FLQ];
    s_flag_qr = (u8)(r + 1);
    OS_RestoreInterrupts(e);
    if (COOP_RT->isHost && *aid < COOP_MAX_PLAYERS) {
        if (!((s_flag_has[*aid] >> *h) & 1) || s_flag_tab[*aid][*h] != *v)
            s_flag_new[*aid] |= 1u << *h; /* (relayed first: coop_flag_out) */
        s_flag_tab[*aid][*h] = *v;
        s_flag_has[*aid] |= 1u << *h;
    }
    return 1;
}

/* ---- the player states ---- */
static void coop_slice_out(CoopSlice *sl, int aid) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *st = aid == rt->localAid ? (const u8 *)&rt->localState : (const u8 *)&rt->peers[aid];
    u32 o = (u32)s_slot_out * COOP_SL, n = sizeof(CoopPlayerState) - o;
    sl->ai = (u8)(aid << 4 | s_slot_out);
    coop_flag_out(sl);
    coop_copy(st + o, sl->d, n < COOP_SL ? n : COOP_SL);
}
#if COOP_LOG
static volatile u16 s_slot_n[COOP_MAX_PLAYERS]; /* (debug: log 171) slices taken, by aid */
static volatile u16 s_send_4_n, s_send_4_skip, s_send_4_fail; /* (debug: log 172) */
#endif
/* the slices of each console's state taken since the title (or this lobby:
   coop_host_file_wait): its state is whole once all are in (coop_lobby_char) */
volatile u16 g_coop_slot_got[COOP_MAX_PLAYERS];
#define COOP_SL_ALL ((1u << COOP_SLN) - 1)
static int coop_state_whole(int aid) {
    return (g_coop_slot_got[aid & (COOP_MAX_PLAYERS - 1)] & COOP_SL_ALL) == COOP_SL_ALL;
}
/* a peer's state (rt->peers) all from its console: whole in the 4-player mode, one packet in the 2-player one */
extern "C" int coop_peer_state_whole(int aid) { return !COOP_RT->four || coop_state_whole(aid); }
static void coop_slice_in(const CoopSlice *sl) {
    CoopRuntime *rt = COOP_RT;
    u32 o, n;
    int aid = COOP_SL_AID(sl), idx = COOP_SL_IDX(sl);
    coop_flag_in(sl);
    if (sl->ai == 255 || aid >= COOP_MAX_PLAYERS || aid == rt->localAid || idx >= COOP_SLN)
        return;
#if COOP_LOG
    s_slot_n[aid]++;
#endif
    g_coop_slot_got[aid] |= (u16)(1u << idx);
    o = (u32)idx * COOP_SL;
    n = sizeof(CoopPlayerState) - o;
    coop_copy(sl->d, (u8 *)&rt->peers[aid] + o, n < COOP_SL ? n : COOP_SL);
}
/* the next slice: ours in turn (child); every connected console's in turn (host) */
static int coop_slice_next(void) {
    const CoopRuntime *rt = COOP_RT;
    int aid = rt->localAid;
    if (++s_slot_out >= COOP_SLN) {
        s_slot_out = 0;
        if (rt->isHost) {
            int k;
            for (k = 1; k <= COOP_MAX_PLAYERS; k++) {
                int a = (s_slot_aid + k) & (COOP_MAX_PLAYERS - 1);
                if (rt->connectedMask & (1u << a)) {
                    s_slot_aid = (u8)a;
                    break;
                }
            }
        }
    }
    if (rt->isHost)
        aid = s_slot_aid;
    return aid;
}

/* The host's frame packet goes out a second time (coop_pace.cpp, in the
   send-done interrupt): the children's records as they are now, not as
   they were at the frame's start. A child's record that came in this
   exchange reaches the others one exchange sooner (a vblank of a relayed
   pair's margin back). (Wireless interrupt; the receive is one too.) */
extern "C" void coop_send_4_relay(void) {
    CoopRuntime *rt = COOP_RT;
    CoopPacket4Parent *o = (CoopPacket4Parent *)(void *)rt->txBuf;
    int a;
    if (!rt->four || !rt->isHost || o->magic != COOP_PKT4_PARENT)
        return;
    for (a = 1; a < COOP_MAX_PLAYERS; a++)
        if ((rt->connectedMask & (1u << a)) || (COOP_NOLS && s_dead_4[a]))
            coop_copy(&s_recv_4[a], &o->ls[a], sizeof(CoopLinkStep4));
    DC_FlushRange(rt->txBuf, COOP_P4);
}

/* ---- the frame's send (coop_tick in mods/Link.cpp, the 4-player mode) ---- */
extern "C" int coop_send_4_len(void) {
    return COOP_RT->isHost ? COOP_P4 : COOP_C4;
}
static u16 s_seq_4;
#if !COOP_NOLS /* (no lockstep: no world transfer, no parts in place of a record) */
extern "C" void coop_transfer_4_tick(void);
extern "C" int coop_transfer_4_pending(void);
extern "C" int coop_transfer_build_b(u8 *b); /* coop_native.cpp: our transfer part, as a WXC packet */
extern "C" int coop_pace_b_dry(void);  /* coop_pace.cpp */
extern "C" void coop_pace_b_fed(void);
#endif
/* ---- WM events (log 186): a child linked or gone, from the WM callbacks.
   The 4th console that took aid 1 again was a MAC clash: melonDS's instance 1
   booted firmware.bin.2, a copy with its MAC already shifted, and shifted it
   again (by 1) onto instance 3's (tools/coopplay.sh sets those copies aside). */
static volatile u8 s_wm_event_w, s_wm_event_r;
static u16 s_wm_event[8]; /* state << 8 | aid, from the WM callbacks */
extern "C" void coop_wm_event(int state, int aid) { /* (WM callback) */
    s_wm_event[s_wm_event_w & 7] = (u16)((state & U8_MAX) << 8 | (aid & U8_MAX));
    s_wm_event_w++;
}
static void coop_wm_event_flush(void) {
    while (s_wm_event_r != s_wm_event_w) {
        u16 e = s_wm_event[s_wm_event_r & 7];
        s_wm_event_r++;
        coop_log(186, e >> 8, e & U8_MAX, COOP_RT->connectedMask * 10 + COOP_RT->isHost);
    }
}
#if !COOP_NOLS
static u8 s_send_4_idle_b; /* the last frame's packet was the parts (a host in no session) */
#endif
extern "C" void coop_send_4(void) {
    CoopRuntime *rt = COOP_RT;
    u16 mask;
#if COOP_NOLS
    int len;
#else
    int len, idle, run;
#endif
    coop_wm_event_flush();
    if (rt->isHost) {
        CoopPacket4Parent *o = (CoopPacket4Parent *)(void *)rt->txBuf;
        int a;
        mask = (u16)(rt->connectedMask & COOP_GUEST_BITS);
        coop_gone_4_tick();
#if !COOP_NOLS
        coop_transfer_4_tick();
#endif
        if (mask == 0) {
#if COOP_LOG
            s_send_4_skip++;
#endif
#if COOP_NOLS /* (alone, the plan made still: else the numbers of the consoles gone stayed given, and
                 Bowser's intro camera held its 45 frames for nobody, w_b1_body.inc coop_b1_planned) */
            coop_sync_plan_make(&s_plan_4);
#endif
            return;
        }
#if !COOP_NOLS
        /* (issue #18) a host in no session sends no second packet (coop_pace.cpp
           coop_pace_tick is a session's), and s_second_dry stood still: the parts of two
           children's world transfer (a meeting of theirs, the host elsewhere) never
           went on, the meeting given up at F900 and made again, for good (lag, the
           coins out of step). It sends them in place of its record every other frame. */
        run = coop_native_running();
        idle = !run && coop_transfer_4_pending() && !s_send_4_idle_b;
        s_send_4_idle_b = 0;
        if ((run ? coop_pace_b_dry() >= 2 : idle) && (len = coop_transfer_build_b(rt->txBuf)) > 0) {
            /* (no second packet for 2 frames: the transfer's parts go as this one, as a
               child's do. The host's record went in the MP period after the one its send
               just missed, every frame, its end a vblank late: no room for the second.
               The records carry COOP_LS_N frames, the next one covers this.) */
            s_send_4_idle_b = (u8)idle;
            coop_pace_b_fed();
            DC_FlushRange(rt->txBuf, (u32)len);
            rt->sendBusy = 1;
#if COOP_LOG
            s_send_4_n++;
#endif
            if (WM_SetMPDataToPort(coop_on_send_done_x, (const u16 *)rt->txBuf, (u16)len, mask, COOP_PORT,
                                   WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
                rt->sendBusy = 0;
#if COOP_LOG
                s_send_4_fail++;
#endif
            }
            return;
        }
#endif
        o->magic = COOP_PKT4_PARENT;
        o->mask = (u8)(rt->connectedMask | (rt->started << 7) | (rt->hostAsking << 6));
        o->seq = ++s_seq_4;
        coop_link_step_4_out(&o->ls[0]);
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            OSIntrMode e = OS_DisableInterrupts();
            if ((rt->connectedMask & (1u << a)) || (COOP_NOLS && s_dead_4[a])) /* (one let go: its last record, "left") */
                coop_copy(&s_recv_4[a], &o->ls[a], sizeof(CoopLinkStep4));
            else
                MI_CpuClear8(&o->ls[a], sizeof(CoopLinkStep4));
            OS_RestoreInterrupts(e);
        }
        coop_sync_plan_make(&s_plan_4);
        coop_copy(&s_plan_4, &o->plan, sizeof(CoopPlan));
        coop_slice_out(&o->sl, coop_slice_next());
        len = COOP_P4;
    } else {
        CoopPacket4Child *o = (CoopPacket4Child *)(void *)rt->txBuf;
        rt->localState.magic = COOP_PKT_CHILD;
        rt->localState.flags |= COOP_FLAG_ACTIVE;
        mask = 1;
#if !COOP_NOLS
        if (coop_pace_b_dry() >= 2 && (len = coop_transfer_build_b(rt->txBuf)) > 0) {
            coop_pace_b_fed(); /* (no second packet for 2 frames: the part goes as this one, coop_pace.cpp) */
            len = COOP_C4;
        } else
#endif
        {
            o->magic = COOP_PKT4_CHILD;
            o->aid = rt->localAid;
            o->seq = ++s_seq_4;
            coop_link_step_4_out(&o->ls);
            coop_slice_out(&o->sl, coop_slice_next());
            len = COOP_C4;
        }
    }
    DC_FlushRange(rt->txBuf, (u32)len);
    rt->sendBusy = 1;
#if COOP_LOG
    s_send_4_n++;
#endif
    if (WM_SetMPDataToPort(coop_on_send_done_x, (const u16 *)rt->txBuf, (u16)len, mask, COOP_PORT,
                           WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
        rt->sendBusy = 0;
#if COOP_LOG
        s_send_4_fail++;
#endif
    }
}

#if !COOP_NOLS /* (no lockstep: no world transfer) */
/* ---- the world transfer's parts (the frame's second packet) ----
   The host keeps each child's newest part and sends them all on, with its
   own, in its second packet: a part's chunk once, its head (the acks, the
   end) every time, for a second after it came. */
#define COOP_WX4_KEEP 60
static u8 s_transfer_r[COOP_MAX_PLAYERS][COOP_WX4_PART]; /* host: by aid, the newest part */
static u8 s_transfer_r_len[COOP_MAX_PLAYERS], s_transfer_r_new[COOP_MAX_PLAYERS];
static u8 s_transfer_r_age[COOP_MAX_PLAYERS] = {255, 255, 255, 255};
static u16 s_transfer_seq;
static u16 coop_transfer_4_len(const u8 *w) { /* its data's length, from the head (CoopTransfer.len) */
    return (u16)(w[14] | w[15] << 8);
}
static void coop_transfer_relay_in(int aid, const u8 *w, int len) { /* (host, interrupt) */
    int n = COOP_WX4_HEAD + coop_transfer_4_len(w);
    if (n > len || n > COOP_WX4_PART)
        return;
    coop_copy(w, s_transfer_r[aid], (u32)n);
    s_transfer_r_len[aid] = (u8)n;
    s_transfer_r_new[aid] = 1;
    s_transfer_r_age[aid] = 0;
    coop_transfer_in_4(aid, w, n);
}
static void coop_transfer_parts_in(const void *data, int len) { /* (child, interrupt) */
    const u8 *d = (const u8 *)data;
    int at = 4, k, n = d[1];
    for (k = 0; k < n && at + 2 + COOP_WX4_HEAD <= len; k++) {
        int aid = d[at], l = d[at + 1];
        if (at + 2 + l > len || l < COOP_WX4_HEAD)
            return;
        if (aid < COOP_MAX_PLAYERS && aid != COOP_RT->localAid)
            coop_transfer_in_4(aid, d + at + 2, l);
        at += 2 + l;
    }
}
/* the frame's second packet from our part (w: head + data, len bytes):
   its length (coop_native.cpp coop_transfer_build_b) */
extern "C" int coop_transfer_4_pack(u8 *b, const u8 *w, int len) {
    CoopRuntime *rt = COOP_RT;
    if (len > COOP_WX4_PART)
        len = COOP_WX4_HEAD;
    if (!rt->isHost) {
        CoopPacket4TransferC *o = (CoopPacket4TransferC *)(void *)b;
        o->magic = COOP_PKT4_WXC;
        o->aid = rt->localAid;
        o->seq = ++s_transfer_seq;
        coop_copy(w, o->w, (u32)len);
        return 4 + len;
    }
    {
        int at = 4, a, n = 0;
        b[0] = COOP_PKT4_WXP;
        b[2] = (u8)++s_transfer_seq;
        b[3] = (u8)(s_transfer_seq >> 8);
        if (w != 0 && len >= COOP_WX4_HEAD) {
            b[at] = 0;
            b[at + 1] = (u8)len;
            coop_copy(w, b + at + 2, (u32)len);
            at += 2 + len;
            n++;
        }
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            OSIntrMode e = OS_DisableInterrupts();
            int l = s_transfer_r_len[a];
            if (s_transfer_r_age[a] < COOP_WX4_KEEP && (rt->connectedMask & (1u << a)) && l >= COOP_WX4_HEAD) {
                if (!s_transfer_r_new[a] || at + 2 + l > COOP_P4)
                    l = COOP_WX4_HEAD; /* its chunk went before (or no room): the head */
                if (at + 2 + l <= COOP_P4) {
                    b[at] = (u8)a;
                    b[at + 1] = (u8)l;
                    coop_copy(s_transfer_r[a], b + at + 2, (u32)l);
                    if (l == COOP_WX4_HEAD) { /* (no chunk in it) */
                        b[at + 2 + 6] = b[at + 2 + 7] = 255; /* seq */
                        b[at + 2 + 14] = b[at + 2 + 15] = 0;  /* len */
                    } else {
                        s_transfer_r_new[a] = 0;
                    }
                    at += 2 + l;
                    n++;
                }
            }
            OS_RestoreInterrupts(e);
        }
        b[1] = (u8)n;
        return n != 0 ? at : 0;
    }
}
/* the host's second part of its own after the packet coop_transfer_4_pack made
   (at bytes): the parent packet has room for two of its chunks (a source's
   stream twice as fast) once the children's parts are in. Its length. */
extern "C" int coop_transfer_4_append(u8 *b, int at, const u8 *w, int len) {
    if (at < 4 || len < COOP_WX4_HEAD || len > COOP_WX4_PART || at + 2 + len > COOP_P4)
        return at;
    b[at] = 0;
    b[at + 1] = (u8)len;
    coop_copy(w, b + at + 2, (u32)len);
    b[1]++;
    return at + 2 + len;
}
/* once a frame: the host's parts age */
extern "C" void coop_transfer_4_tick(void) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        if (s_transfer_r_age[a] < 255)
            s_transfer_r_age[a]++;
}
/* the host has a part to send on (its second packet is worth it) */
extern "C" int coop_transfer_4_pending(void) {
    int a;
    for (a = 1; a < COOP_MAX_PLAYERS; a++)
        if (s_transfer_r_age[a] < COOP_WX4_KEEP && (COOP_RT->connectedMask & (1u << a)))
            return 1;
    return 0;
}
#endif /* !COOP_NOLS */

/* ---- the receive (coop_on_port_recv_x, the wireless interrupt) ---- */
extern "C" void coop_net_recv(void);
#if COOP_LOG
static volatile u16 s_recv_4_ok, s_recv_4_bad, s_recv_4_bad_len, s_recv_4_bad_mag; /* (debug: log 167) */
#define COOP_RX4_BAD(cb, m) (s_recv_4_bad++, s_recv_4_bad_len = (u16)(cb)->length, s_recv_4_bad_mag = (u16)(m))
#else
#define COOP_RX4_BAD(cb, m) ((void)0)
#endif
/* once a frame (debug): what came, every 128 frames */
extern "C" void coop_recv_4_diag(int F) {
#if COOP_LOG
    if ((F & 127) == 0 && coop_four()) {
        coop_log(167, s_recv_4_ok, s_recv_4_bad, s_recv_4_bad_len * 1000 + (s_recv_4_bad_mag & U8_MAX));
        coop_log(168, COOP_RT->connectedMask, COOP_RT->localAid, s_plan_4.pl[0] * 1000 + s_plan_4.pl[1]);
        coop_log(170, s_plan_4.pl[2] * 1000 + s_plan_4.pl[3], s_plan_4.fr, s_plan_4.frOld);
        coop_log(171, s_slot_n[0] * 1000 + s_slot_n[1], s_slot_n[2] * 1000 + s_slot_n[3], COOP_RT->isHost);
        coop_log(172, s_send_4_n, s_send_4_skip, s_send_4_fail);
        coop_log(179, s_flag_recv, s_flag_drop, (int)(s_flag_has[1] & COOP_LOG_LOW24) ^ (int)(s_flag_has[2] & U8_MAX) << 24);
        s_flag_recv = s_flag_drop = 0;
        s_recv_4_ok = s_recv_4_bad = 0;
        s_slot_n[0] = s_slot_n[1] = s_slot_n[2] = s_slot_n[3] = 0;
        s_send_4_n = s_send_4_skip = s_send_4_fail = 0;
    }
#else
    (void)F;
#endif
}
extern "C" void coop_recv_4(const WMPortRecvCallback *cb) {
    CoopRuntime *rt = COOP_RT;
    if (rt->isHost) {
        const CoopPacket4Child *k = (const CoopPacket4Child *)(const void *)cb->data;
        if (cb->aid < 1 || cb->aid >= COOP_MAX_PLAYERS) {
            COOP_RX4_BAD(cb, 254);
            return;
        }
        s_age_4[cb->aid] = 0;
#if !COOP_NOLS
        if (k->magic == COOP_PKT4_WXC && cb->length >= 4 + COOP_WX4_HEAD) {
            coop_transfer_relay_in(cb->aid, ((const CoopPacket4TransferC *)(const void *)k)->w, cb->length - 4);
            rt->rxAge = 0;
            coop_net_recv();
            return;
        }
#endif
        if (cb->length < COOP_C4 || k->magic != COOP_PKT4_CHILD) {
            COOP_RX4_BAD(cb, k->magic);
            return;
        }
#if COOP_LOG
        s_recv_4_ok++;
#endif
        coop_link_step_4_in(cb->aid, &k->ls);
        if (COOP_SL_AID(&k->sl) == cb->aid && (k->sl.fl == 0 || (k->sl.fl >> 6) == cb->aid)) /* (its own state and words only) */
            coop_slice_in(&k->sl);
        rt->peers[cb->aid].magic = COOP_PKT_CHILD;
        rt->connectedMask |= (u8)(1u << cb->aid);
        rt->rxAge = 0;
    } else {
        const CoopPacket4Parent *b = (const CoopPacket4Parent *)(const void *)cb->data;
        int a;
        if (cb->aid != 0) {
            COOP_RX4_BAD(cb, 253);
            return;
        }
#if !COOP_NOLS
        if (b->magic == COOP_PKT4_WXP) {
            coop_transfer_parts_in(cb->data, cb->length);
            rt->rxAge = 0;
            coop_net_recv();
            return;
        }
#endif
        if (cb->length < COOP_P4 || b->magic != COOP_PKT4_PARENT) {
            COOP_RX4_BAD(cb, b->magic);
            return;
        }
#if COOP_LOG
        s_recv_4_ok++;
#endif
        rt->connectedMask = (u8)(b->mask & 0x3f);
        rt->hostAsking = (u8)((b->mask >> 6) & 1);
        rt->hostStarted = (u8)(b->mask >> 7);
        rt->rxAge = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != rt->localAid)
                coop_link_step_4_in(a, &b->ls[a]);
        {
            const CoopLinkStep *me = &b->ls[rt->localAid & (COOP_MAX_PLAYERS - 1)].ls;
            s_self_mag = me->magic;
            s_self_session = me->sess;
            s_self_ep = me->epoch;
        }
        coop_copy(&b->plan, &s_plan_4, sizeof(CoopPlan));
        coop_slice_in(&b->sl);
    }
    coop_net_recv(); /* the link icon's counts (coop_net.cpp) */
}

/* ---- each console's character in the host's save file ----
   0x41 the host's (the game's own); 0x43 the guests': aid 1 bit 7 (known)
   and bits 0-1, as in the 2-player mode; aid 2 bits 2-3 and aid 3 bits 4-5,
   stored ^ 3 so a file that never had them reads Yoshi (an unknown aid 1's
   default). The seats of the lobby go in aid order over the consoles here. */
#include "engine/save/save_section.h"
#define COOP_SAVE_AID1_KNOWN 0x80 /* the file's byte 67: aid 1's character is there */
extern "C" int coop_saved_char_of(const u8 *f, int aid) {
    if (aid <= 0)
        return f[65] & 3;
    if (aid == 1)
        return (f[67] & COOP_SAVE_AID1_KNOWN) ? (f[67] & 3) : 3;
    return ((f[67] >> (2 * aid - 2)) & 3) ^ 3;
}
/* byte 67 with aid's character c (1..3) */
static u8 coop_save_char_put(u8 v, int a, int c) {
    if (a == 1)
        return (u8)((v & ~(COOP_SAVE_AID1_KNOWN | 3)) | COOP_SAVE_AID1_KNOWN | (c & 3));
    return (u8)((v & ~(3u << (2 * a - 2))) | (((c & 3) ^ 3u) << (2 * a - 2)));
}
/* (1.3.9) Each console's own character (issue #55): the host's file keeps,
   by character, the console that plays it (its MAC's id, the file's table:
   coop_save.cpp coop_ct_own), not a character by aid, which went to whoever
   came in on that aid next. A console comes back as its own character if
   nobody plays it now (the host, or a guest in a stage, any level), it is
   unlocked, and no lower aid was given it first; any other one, a new
   console, comes in as its Yoshi, as before, till it takes a door. The
   table follows the players: a guest in a stage that plays Mario holds
   Mario (whoever held it before lets go: a guest that took Mario while its
   holder was away has it, the holder comes back a Yoshi), a guest that is
   a Yoshi again lets go of its own, and the host's own character is nobody
   else's (the host took Mario while the guest that played it was away: it
   is the host's; issue #55, the guest came back a second Mario). A joining
   console's character goes in byte 67 by aid, as before (the beacon, the
   lobby's go: coop_saved_char_of), and to it in the host's plan
   (coop_chars_pad: a late guest's file is made from the host's words,
   coop_guest_file). By aid: its console's id, 0 none yet (the WM callback
   writes it as the console connects; read only while it is connected). */
static volatile u32 s_aid_id[COOP_MAX_PLAYERS];
static u8 s_aid_stage_t[COOP_MAX_PLAYERS]; /* ticks it has been in a stage (its state's character is its player's once settled) */
#define COOP_CT_SETTLE 60 /* (a state comes a slice a packet: its flags before its character) */
static void coop_chars_console_in(int aid, const u8 *mac) { /* (WM callback) */
    /* its MAC address's last three bytes (the console's own; the first three
       the maker's) each in a byte of its own, whichever way round the WM
       keeps the address's halfwords (melonDS: each one's bytes swapped) */
    u32 id = (u32)(mac[2] ^ mac[3]) << 16 | (u32)(mac[0] ^ mac[4]) << 8 | (u32)(mac[1] ^ mac[5]);
    s_aid_id[aid & (COOP_MAX_PLAYERS - 1)] = id != 0 ? id : 1;
}
static u32 coop_ct_get(const u8 *t, int c) {
    t += 3 * c;
    return (u32)t[0] | (u32)t[1] << 8 | (u32)t[2] << 16;
}
static void coop_ct_put(u8 *t, int c, u32 id) {
    t += 3 * c;
    t[0] = (u8)id;
    t[1] = (u8)(id >> 8);
    t[2] = (u8)(id >> 16);
}
/* the guests' real characters, the host once they play. (issue #47) Not
   the state's `character`: that is create_param, the cap worn (a Luigi with
   Mario's cap is a Mario there); a host's save then (a star, a pause Save)
   made that guest a Mario for good, from the next session on. hatCharacter
   is its player's m_character, the real one (a character door's change too).
   (1.3.9) Then the table, and the consoles joining. */
extern "C" u8 *coop_ct_own(void); /* (coop_save.cpp) */
extern "C" void coop_save_guest_chars(CoopRuntime *rt) {
    u8 *f = (u8 *)&g_save_block.file;
    u8 *t = coop_ct_own();
    u8 v = f[67];
    int a, c, k, taken = (1 << (f[65] & 3)) & 7; /* (the host's own) */
    for (a = 1; a < COOP_MAX_PLAYERS; a++) {
        u32 id;
        if (!(rt->connectedMask & (1u << a))) {
            s_aid_stage_t[a] = 0;
            continue;
        }
        if (!(rt->peers[a].flags & COOP_FLAG_IN_STAGE)) {
            s_aid_stage_t[a] = 0;
            continue;
        }
        c = rt->peers[a].hatCharacter & 3;
        v = coop_save_char_put(v, a, c);
        taken |= (1 << c) & 7;
        if (s_aid_stage_t[a] < COOP_CT_SETTLE) {
            s_aid_stage_t[a]++;
            continue;
        }
        if (t == 0 || (id = s_aid_id[a]) == 0)
            continue;
        for (k = 0; k < 3; k++)
            if (k != c && coop_ct_get(t, k) == id)
                coop_ct_put(t, k, 0); /* (not its own any more) */
        if (c < 3)
            coop_ct_put(t, c, id);
    }
    if (t != 0 && (f[65] & 3) < 3)
        coop_ct_put(t, f[65] & 3, 0);
    for (a = 1; a < COOP_MAX_PLAYERS; a++) { /* the consoles coming in, by aid */
        if (!(rt->connectedMask & (1u << a)) || (rt->peers[a].flags & COOP_FLAG_IN_STAGE))
            continue;
        c = 3;
        for (k = 0; k < 3 && t != 0 && s_aid_id[a] != 0; k++)
            if (coop_ct_get(t, k) == s_aid_id[a] && !((taken >> k) & 1) && (g_save_block.file.event_flags & (1 << k)))
                c = k;
        taken |= (1 << c) & 7;
        v = coop_save_char_put(v, a, c);
    }
    f[67] = v;
}
/* (1.3.9) the host's plan's pad (four_sessions.inc coop_sync_plan_make):
   bit 7 then each guest's character in the host's file, aid 1 bits 0-1,
   aid 2 bits 2-3, aid 3 bits 4-5 (0 from older hosts: none said) */
extern "C" u8 coop_chars_pad(void) {
    const u8 *f = (const u8 *)&g_save_block.file;
    int a;
    u8 pd = 0x80;
    for (a = 1; a < COOP_MAX_PLAYERS; a++)
        pd |= (u8)(coop_saved_char_of(f, a) << (2 * a - 2));
    return pd;
}
/* ...back as byte 67, on a guest (a late guest's file: coop_save.cpp
   coop_guest_file); 0 (every guest a Yoshi) when the host said none */
extern "C" u8 coop_chars_67(void) {
    u8 pd = s_plan_4.pad, v = 0;
    int a;
    if (!(pd & 0x80))
        return 0;
    for (a = 1; a < COOP_MAX_PLAYERS; a++)
        v = coop_save_char_put(v, a, (pd >> (2 * a - 2)) & 3);
    return v;
}
/* (coop_join_char, coop_my_lobby_char and coop_lobby_char: in the lobby scene's
   overlay, ov075, tools/fast_mod_build.py OV_SECTIONS: only the lobby's
   screen code asks them, lobby.inc, hooks.inc and coop_anim.cpp's, all there) */
#pragma define_section coop_rmui ".coop_rmui" ".coop_rmui_bss" RWX
#pragma section coop_rmui begin
/* a guest's character as the host's file keeps it for a guest's aid: the
   plan's (whole in every packet; the file comes a slice a packet, and its
   byte 67 changes as a console comes in), once our file is made ours (the
   go: coop_guest_file); -1 none said (an older host) */
static int coop_join_char(const CoopRuntime *rt, int aid) {
    u8 pd = s_plan_4.pad;
    if (aid == rt->localAid && rt->introFrames)
        return coop_saved_char_of(rt->savedFile, aid);
    return (pd & 0x80) && aid > 0 ? (pd >> (2 * aid - 2)) & 3 : -1;
}
#pragma section coop_rmui end
/* the aid seated at lobby seat `seat` (-1: none) */
extern "C" int coop_seat_aid(int seat) {
    const CoopRuntime *rt = COOP_RT;
    int a, n = 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        if (a != rt->localAid && !(rt->connectedMask & (1u << a)))
            continue;
        if (n == seat)
            return a;
        n++;
    }
    return -1;
}
#pragma section coop_rmui begin
/* this console's own saved character (the host's file: ours, or the one the
   host sent), -1 not known yet */
extern "C" int coop_my_lobby_char(void) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *f;
    int c;
    if (rt == 0)
        return -1;
    if (rt->isHost)
        f = (const u8 *)&g_save_block.file;
    else if (rt->peers[0].magic != 0 && (c = coop_join_char(rt, rt->localAid)) >= 0)
        return c; /* (1.3.9) */
    else if (rt->peers[0].magic != 0 && !(rt->peers[0].flags & COOP_FLAG_IN_STAGE))
        f = (const u8 *)&rt->peers[0].fx; /* (a host in a stage sends no file: issue #18) */
    else
        return -1;
    return coop_saved_char_of(f, rt->localAid);
}

/* The lobby's figures (slot 0 the host, 1 the guest): their characters in the
   host's file, -1 while the guest has not got it yet. A guest joining a game
   already running (issue #21): a host in a stage sends no file (its fx there
   is its player's collisions and events), and their random bits gave the
   host's figure a character it may not have (Mario on a new file). There a
   console in a stage shows the character it plays (its state's), ours the
   Yoshi it starts with (coop_guest_file: the host's words on a blank file),
   and one not in yet stays unknown (the lobby's Yoshi). A figure is made
   once: a state taken only in part (its slices come one a packet, flags
   before the character) gave the host's figure a Mario it does not play,
   so the state must be whole first (coop_state_whole). */
extern "C" int coop_lobby_char(int slot) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *f;
    int c;
    if (rt == 0)
        return -1;
    if (rt->isHost)
        f = (const u8 *)&g_save_block.file;
    else if (rt->peers[0].magic != 0 && (!rt->four || coop_state_whole(0)))
        f = (const u8 *)&rt->peers[0].fx; /* (a state half in: its slices from two states, issue #21) */
    else
        return -1;
    slot = coop_seat_aid(slot); /* (the seats in aid order) */
    if (slot < 0)
        return -1;
    if (!rt->isHost && (rt->peers[0].flags & COOP_FLAG_IN_STAGE)) {
        if (slot == rt->localAid)
            return (c = coop_join_char(rt, slot)) < 0 ? 3 : c; /* (the Yoshi it starts with, or its own: 1.3.9) */
        if (rt->peers[slot].magic != 0 && (rt->peers[slot].flags & COOP_FLAG_IN_STAGE) &&
            (!rt->four || coop_state_whole(slot)))
            return rt->peers[slot].character & 3;
        return -1;
    }
    if (!rt->isHost && (c = coop_join_char(rt, slot)) >= 0)
        return c; /* (a guest's, 1.3.9) */
    return coop_saved_char_of(f, slot);
}
#pragma section coop_rmui end
/* Each player's lost caps, as its own file has them (file_flags 24..26:
   cap_loss.inc), in its lobby state: eventSeq and eventType are free there
   (its name fills pos..hatCharacter, eventParam its length; in a stage they
   carry the save words, coop_flags.cpp), so a mark there says the bits are
   ours. The figures (coop_lobby_mario_x) and "YOU ARE" (lobby.inc) show a
   player capless whose own file lost its character's cap, as the session
   then does (coop_guest_file: a guest's own bits in the host's file). */
#define COOP_LOBBY_CAP_SEQ 0xc0a0u /* | the bits */
#define COOP_LOBBY_CAP_TYPE 0x5c
extern "C" void coop_lobby_cap_out(void) {
    CoopRuntime *rt = COOP_RT;
    if (rt == 0 || !rt->active || (rt->localState.flags & COOP_FLAG_IN_STAGE))
        return;
    rt->localState.eventSeq = (u16)(COOP_LOBBY_CAP_SEQ | ((g_save_block.file.file_flags >> 24) & 7));
    rt->localState.eventType = COOP_LOBBY_CAP_TYPE;
}
/* figure slot's player as character c (0..2): 1 capless, 0 not, -1 not known yet */
extern "C" int coop_lobby_cap(int slot, int c) {
    const CoopRuntime *rt = COOP_RT;
    const CoopPlayerState *ps;
    int aid;
    if (c < 0 || c > 2)
        return 0;
    if (rt == 0 || (aid = coop_seat_aid(slot)) < 0)
        return -1;
    if (aid == rt->localAid)
        return (int)(g_save_block.file.file_flags >> (24 + c)) & 1;
    ps = &rt->peers[aid];
    if (ps->magic == 0 || (rt->four && !coop_state_whole(aid)))
        return -1;
    if (ps->flags & COOP_FLAG_IN_STAGE)
        return 0; /* (a game already running: its figure is the character it plays, its cap not in the state) */
    if ((ps->eventSeq & ~7u) != COOP_LOBBY_CAP_SEQ || ps->eventType != COOP_LOBBY_CAP_TYPE)
        return -1;
    return (ps->eventSeq >> c) & 1;
}

/* ---- the link taken down for good (issue #8, log 255) ----
   coop_stop (mods/Link.cpp, its body here) called WM_End, which only
   works from IDLE: from MP (parent or child) it failed and the radio stayed
   up, the library initialized. A Save & Quit to the title kept the co-op
   active too (nothing stopped it), so the next HOST or JOIN skipped its
   reset, the title faded out with no scene to go to (a white screen), or its
   WM_Initialize failed (WM_Init: ILLEGAL_STATE) and waited for good. Now:
   WM_Reset (any state to IDLE), then WM_End (IDLE to READY; on success
   wm_receive_fifo calls WM_Finish), from their callbacks (PXI interrupt). The
   others see us silent: the guests of a host that left get "Host
   disconnected", the host of a guest that left plays on. */
static volatile u8 s_wm_down; /* 1: WM_Reset sent, 2: WM_End sent, 0: done */
static void coop_down_end(void *arg) { /* (WM callback) WM_Finish follows */
    (void)arg;
    s_wm_down = 0;
}
static void coop_down_reset(void *arg) { /* (WM callback) */
    (void)arg;
    s_wm_down = 2;
    if (WM_End(coop_down_end) != WM_ERRCODE_OPERATING)
        s_wm_down = 0;
}
static void coop_wm_down(void) {
    (void)WM_SetPortCallback(COOP_PORT, 0, 0);
    s_wm_down = 1;
    if (WM_Reset(coop_down_reset) == WM_ERRCODE_OPERATING)
        return;
    s_wm_down = 2; /* (already IDLE, or not initialized at all) */
    if (WM_End(coop_down_end) != WM_ERRCODE_OPERATING)
        s_wm_down = 0;
}
extern "C" u8 g_coop_stopped; /* (coop_native.cpp: the next title clears the rest) */
/* (coop_stop) */
extern "C" void coop_hud_retail(int sheets); /* (coop_native/icons.inc: issue #28) */
extern "C" u8 g_coop_error_up; /* (coop_error.cpp: no file loads under its screen) */
extern "C" void coop_net_level_retail(void); /* (coop_net.cpp: the lobby's link icon back) */
extern "C" void coop_stop_x(void) {
    CoopRuntime *rt = COOP_RT;
    if (rt == 0 || !rt->active)
        return;
    g_coop_stopped = 1;
    rt->active = 0;
    coop_net_level_retail();
    coop_hud_retail(!g_coop_error_up);
    rt->isHost = 0;
    rt->connectedMask = 0;
    rt->saveSelectGreen = 0;
    rt->wmState = COOP_WM_IDLE;
    coop_wm_down();
}
/* 1 while the radio is still going down; waits up to `ms` for it (the WM
   callbacks come from the PXI interrupt, so they run meanwhile) */
extern "C" int coop_wm_down_wait(int ms) {
    u32 t0 = (u32)OS_GetTick();
    while (s_wm_down != 0 && (u32)OS_GetTick() - t0 < (u32)ms * 33514u / 64u)
        ;
    return s_wm_down != 0;
}
/* this file's link state as at boot (a new HOST or JOIN after a quit) */
#pragma section coop_ov007 begin
extern "C" void coop_four_reset(void) {
    int i;
    MI_CpuClear8(s_recv_4, sizeof(s_recv_4));
    s_slot_out = s_slot_aid = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        g_coop_slot_got[i] = 0;
    MI_CpuClear8(&s_plan_4, sizeof(s_plan_4));
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
#if COOP_STATS
        s_ack_tick[i] = 0;
#endif
        s_age_4[i] = s_dead_4[i] = s_dead_session[i] = s_dead_ep[i] = 0;
#if !COOP_NOLS
        s_transfer_r_len[i] = s_transfer_r_new[i] = 0;
        s_transfer_r_age[i] = 255;
#endif
    }
    s_self_mag = s_self_session = s_self_ep = 0;
#if COOP_DEBUG
    s_age_max_4 = 0;
    s_age_tick_4 = 0;
#endif
    MI_CpuClear8(s_flag_tab, sizeof(s_flag_tab));
    MI_CpuClear8(s_flag_has, sizeof(s_flag_has));
    s_flag_mine = s_flag_rel = 0;
    s_flag_qw = s_flag_qr = 0;
    s_wm_event_w = s_wm_event_r = 0;
    s_seq_4 = 0;
#if !COOP_NOLS
    s_transfer_seq = 0;
#endif
}
#pragma section coop_ov007 end
