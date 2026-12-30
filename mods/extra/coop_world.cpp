/* coop_world.cpp: the shared world's core with no lockstep (include/coop_world.h:
   what each part does, who decides what). Its parts: coop_world/cc.inc (the
   collision pass: who may mark whom, our player's meetings out, the others'
   played here), coop_world/classes.inc (what each kind of object shares).
   nols.inc (coop_native.cpp) feeds it: the session each frame, each record's
   world block in and out, the puppets' truths. */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX /* (word for word as coop_native.cpp: w_dyn.inc's cold code) */
/* the player's overlay (OV002, tools/fast_mod_build.py OV_SECTIONS): code only mods/player_states.cpp calls (w_g7b.inc) */
#pragma define_section coop_ov002 ".coop_ov002" ".coop_ov002_bss" RWX
#include "base_types.h"
#include "coop.h"
#include "coop_world.h"
#include "coop_rt.h" /* (w_dyn.inc: its rings behind CoopRuntime) */
#if COOP_NOLS
#include "game/actor/game_actor.h"
#include "game/player/player_actor.h"
#include "game/actor/profile_ids.h"
#include "engine/collision/hitbox.h"
#include "nitro/fx/fx_types.h"
#include "engine/math/calc.h"
#include "engine/math/course_random.h"
#include "game/actors/object/butterfly.h" /* (w_btfly.inc) */
#include "game/actors/object/sliding_ice.h" /* (w_b4_lv.inc: SL's ice block shots) */
#include "nitro/fx/fx_coprocessor.h"
#include "nitro/mi/mi_memory_ops.h"

extern "C" {
extern daPly_c *g_players[];
}
#pragma thumb on /* (the core in Thumb: half the bytes; the collision pass, cc.inc, stays ARM: it is hot) */
dActor_c *coop_find_object(int id); /* (wbt_state.cpp) the live level object of death id id */

u32 g_coop_world_st[16];
#define ST(i) (g_coop_world_st[i]++)

#define COOP_WQ 16           /* events kept until every member has them */
#define COOP_WMAGIC 0x57     /* 'W' */
#define COOP_WMID 0x40       /* (x205) blk[12]: its events are not our queue's first */
#define COOP_WHDR 17         /* the block's header (coop_world_out) */
#define COOP_WSCAN 40        /* actors looked at a frame (owners, snapshots) */
#define COOP_WNEAR 3000      /* units: an object this near another player is sent */
#define COOP_WFAR 6000       /* (G7a 27/12) units: one this near, 8 frames in 32 (the clock's), with half the picks free (a
                                walker 3000-5000 from the others drifted 7-42 s, then jumped: the Fly Guy, the Skeeters) */
#define COOP_WARRIVE 128     /* (B 28/12) frames (4 s): a session's first (a member came, F from 0 again), from its frame 2
                                on (the newcomer's pick of its authority made, as w_clock.inc's burst): every object we
                                decide sent, the far ones too (coop_w_scan) */
#define COOP_WNEW 512        /* (WP-K 29/12, x136's point 3) our frames in the level under this: a newcomer here, a
                                retold item made (coop_wdyn_item_born) */
#define COOP_WESNAP (400 << 12)
#define COOP_WHYST_MIN 300   /* units: another player's console takes an object nearer by this... */
#define COOP_WSNAPS 4        /* snapshots picked a frame (as many as fit go out) */
#define COOP_WROT_LEFT 0x80  /* snapRot: one of the scan's picks left out by coop_world_snap_now (its turn one on after the block) */
#define COOP_WSTARVE 4       /* (WP-K 29/12, x35) blocks in a row with snapshots picked and none out, the events'
                                room: the next one keeps its first one's room from them (coop_world_out) */
#define COOP_WHOLD 8         /* frames (a power of 2): a meeting that lasts goes out again this often (cc.inc) */
#define COOP_WREP 8          /* hits to play after the next collision pass */
#define COOP_WHITS 8         /* our player's meetings a frame (each one sent once) */
#define COOP_WCLAIMS 8       /* the authority's last claims (two at once: a ruling) */
#define COOP_WCLAIM_WIN 15   /* frames */
#define COOP_WAUTH_TIE 64    /* frames in the level closer than this: the lowest aid */

struct CoopWHit { u16 wid, off; u32 flags; };
struct CoopWRep { u16 wid, off; u32 flags; u8 by, ply, pad[2]; };
struct CoopWClaim { u16 wid; u8 aid, pad; s32 F; };
static struct {
    CoopWorldSes s;
    u8 on, auth, sesOk, authMask; /* (authMask: the other members when the authority was picked, 0xff: not all known) */
    s32 clock;          /* our count of the level clock */
    s16 clockAdj;       /* frames to make up toward the authority's (1 a frame) */
    u16 inLvl;          /* our frames in this level (saturating) */
    /* events out: q[qh] is seq q0 */
    CoopWorldEv q[COOP_WQ];
    u8 q0, qh, qn, ackOk;
    u8 ack[4];          /* each member's ack of ours: the next seq it wants */
    /* events in */
    u8 want[4];         /* the next seq we want of each aid */
    u8 wantOk, chOk, lastFOk;
    u8 snapNow;         /* this frame's snapshots of the packages' own, first (coop_world_snap_now): snap[0..snapNow-1] */
    s16 lastF[4];       /* each aid's newest record taken (its snapshots: the newest only) */
    u16 inL[4];         /* each member's frames in the level */
    u8 ch[4];
    CoopPuppet pup[4];
    u8 own[COOP_WID_DIDS]; /* by death table id: its decider (COOP_AID_NONE: the authority), its turn in bits 3-7 */
    CoopWClaim claim[COOP_WCLAIMS];
    u8 claimN;
    /* our player's meetings: this pass's and the last's */
    u8 hitN, hitOldN, repN;
    CoopWHit hit[COOP_WHITS], hitOld[COOP_WHITS];
    CoopWRep rep[COOP_WREP];
    /* this frame's snapshots, put in the records as they fit */
    u8 snapN, snapLen[COOP_WSNAPS];
    u8 snap[COOP_WSNAPS][3 + COOP_WSNAP_MAX];
    u16 scan;           /* the next actor looked at (its place in the list) */
    u16 annW;           /* (a newcomer) the next death id whose owner we tell again, if ours */
    u8 ann;             /* 1: telling them (coop_w_announce) */
    u8 snapRot;         /* the scan's picks' turn in the block, 0..11 (one on after a block that left one out) | COOP_WROT_LEFT */
    u16 eaten;          /* 1 + the wid a puppet's tongue took last (its HIT taken), 0: none */
} s_w;

static void coop_w_put16(u8 *d, u32 v) { d[0] = (u8)v; d[1] = (u8)(v >> 8); }
static u32 coop_w_get16(const u8 *d) { return (u32)(d[0] | d[1] << 8); }
static s32 coop_w_abs(s32 v) { return v < 0 ? -v : v; }
static int coop_w_has(int aid) { return (s_w.s.mask >> (aid & 3)) & 1; }
#define COOP_W_SHARED(w) ((w) < COOP_WID_DIDS || COOP_WID_IS_DYN(w)) /* (a level object's wid, a born one's) */

#include "coop_world/classes.inc"

/* ---- the session ---- */
extern "C" int coop_world_on(void) { return s_w.on; }
extern "C" int coop_world_me(void) { return s_w.s.me & 3; }
extern "C" u32 coop_world_members(void) { return s_w.on ? (u32)s_w.s.mask : 1u << (s_w.s.me & 3); }
extern "C" daPly_c *coop_world_player(int aid) {
    u8 sl;
    if ((u32)aid >= 4 || !coop_w_has(aid))
        return aid == (s_w.s.me & 3) ? g_players[0] : 0;
    sl = s_w.s.slot[aid];
    return sl < 4 ? g_players[sl] : 0;
}
extern "C" int coop_world_aid_of(const dActor_c *a) {
    int k;
    if (a == 0 || a->actor_id_value != PROFILE_PLAYER)
        return -1;
    if (a == g_players[0])
        return s_w.s.me & 3;
    for (k = 0; k < 4; k++)
        if (k != (s_w.s.me & 3) && coop_w_has(k) && s_w.s.slot[k] < 4 && g_players[s_w.s.slot[k]] == a)
            return k;
    return -1;
}
extern "C" const CoopPuppet *coop_world_puppet(const dActor_c *a) {
    int k = s_w.on ? coop_world_aid_of(a) : -1;
    return k < 0 || k == (s_w.s.me & 3) ? 0 : &s_w.pup[k];
}
extern "C" int coop_world_is_puppet(const dActor_c *a) { return coop_world_puppet(a) != 0; }
extern "C" int coop_world_char_of(int aid) {
    return (u32)aid < 4 && ((s_w.chOk >> aid) & 1) ? s_w.ch[aid] : -1;
}
extern "C" void coop_world_truth(int aid, const s32 *step, u8 age) {
    CoopPuppet *p = &s_w.pup[aid & 3];
    p->aid = (u8)(aid & 3);
    p->on = 1;
    p->age = age;
    p->vx = step[0]; p->vy = step[1]; p->vz = step[2];
}

/* ---- ids ---- */
extern "C" CoopWid coop_world_wid(const dActor_c *a) {
    if (a == 0 || a->actor_id_value == PROFILE_PLAYER || !COOP_W_SHARED((CoopWid)a->m_death_table_id))
        return COOP_WID_NONE;
    return (CoopWid)a->m_death_table_id;
}
extern "C" dActor_c *coop_world_find(CoopWid w) {
    return COOP_W_SHARED(w) ? coop_find_object((int)(s16)w) : 0; /* (a born one's wid is its m_death_table_id, an s16) */
}

/* ---- events ---- */
static const u8 s_wev_len[COOP_WEV_N] = {0, 2, 6, 6, 1, 5, 8, 0, 8, 8, 4, 8, 8, 5}; /* (..., CLASS, LEVEL, PLY, ACT, PLACE, TAKE: its sender's coins in 2-3, WP-K; its red coin's number in 4, WP-S) */
extern "C" int coop_world_send(const CoopWorldEv *e) {
    if (!s_w.on || (u32)e->type - 1 >= COOP_WEV_N - 1)
        return 0;
    if (s_w.qn == COOP_WQ) { /* (full: the oldest goes, a member that far behind has lost it) */
        s_w.qh = (u8)((s_w.qh + 1) % COOP_WQ);
        s_w.q0++;
        s_w.qn--;
        ST(3);
    }
    s_w.q[(s_w.qh + s_w.qn) % COOP_WQ] = *e;
    s_w.q[(s_w.qh + s_w.qn) % COOP_WQ].from = (u8)(s_w.s.me & 3);
    s_w.qn++;
    ST(0);
    if (s_w.qn > g_coop_world_st[14])
        g_coop_world_st[14] = s_w.qn;
    return 1;
}
static void coop_w_ev(u8 type, CoopWid w, const u8 *arg) {
    CoopWorldEv e;
    int k, n = s_wev_len[type];
    e.type = type;
    e.from = 0;
    e.wid = w;
    for (k = 0; k < 8; k++)
        e.arg[k] = k < n ? arg[k] : 0;
    coop_world_send(&e);
}
/* (30/12, x224) the frame (its low byte) our queue's head last went out, or became the head: past COOP_WRTO with no
   ack, a block of ours is lost to a member (at 4 the link keeps the newest of two in a frame), so from the head again
   (coop_world_out), not once the queue's end is reached: 14 events waiting (a brick, its coins, the King), it stood
   1.3 s more at Wario's alone (BoB 4 4J, l79) */
#define COOP_WRTO 10 /* frames: an ack comes in 3 to 9 */
static u8 s_wheadF;
/* the events every member has: gone from the queue */
static void coop_w_prune(void) {
    int a, n = s_w.qn;
    for (a = 0; a < 4; a++) {
        int m;
        if (a == (s_w.s.me & 3) || !coop_w_has(a))
            continue;
        m = ((s_w.ackOk >> a) & 1) ? (u8)(s_w.ack[a] - s_w.q0) : 0;
        if (m > s_w.qn)
            m = 0; /* (an ack from before: none) */
        if (m < n)
            n = m;
    }
    s_w.qh = (u8)((s_w.qh + n) % COOP_WQ);
    s_w.q0 = (u8)(s_w.q0 + n);
    s_w.qn = (u8)(s_w.qn - n);
    if (n != 0)
        s_wheadF = (u8)s_w.s.F;
}
/* (WP-S 29/12) our blob's death row (coop_native's coop_blob_step: row, 64 bytes, a bit a did) as last sent (sent) while
   events of ours wait for a member (coop_w_prune), in a session's first frames: there the others take a new bit at once
   (boss_arena.inc's coop_share_step, its COOP_BLOB_HOLD 240; their F 2-4 frames from ours: 15 more), and a red coin's
   came before its take, waiting behind others in our block (the bot's hop mode, 8 in a second): killed with no take
   there, no number (Goomboss 1 2J, BOT-NAV on l64: the 6th's at Mario's alone, its whole 0.97 s). Held, the deaths since
   have their events (a death's KILL, coop_nols_gone_scan; its take before it), the blob the rest: ours of before the
   session (no KILL out of one, coop_world_send) in our last blob already, made at each change then. Later the others
   wait 45 to 90 frames for a new bit: no hold */
extern "C" void coop_world_row_hold(u8 *row, const u8 *sent) {
    if (s_w.qn != 0 && (u32)s_w.s.F < 255)
        MI_CpuCopy8(sent, row, 64);
}

/* ---- the walkers' landing dust (B 28/12) ----
   dActor_c::landing_dust and huge_landing_dust (mods/game_actor.cpp: their bodies here, huge 1): a walker's (its class
   classes.inc's walker, its event coop_w_walker_ev) its decider's only, the others' at its word (COOP_WEV_CLASS
   COOP_WWALK_DUST), each at its own copy. Each copy ran its own retail AI between two snapshots, its own hops (a
   Goomba's jump at its own nearest player), and made its dust at its own landings: 178 at one console alone
   (SYNC-FX's and BOT-S6's Goomboss 2J, 0.63 s; QA's EFFETS.md). Not the Chain Chomp's (its own class, w_wan.inc),
   nor the ..._at workers (Bowser's steps and bounces: his flight the same everywhere, WP-B1). At its decider's place
   (its word's, x54): a copy's own hops apart from its decider's between two snapshots, its dust at the copy was
   elsewhere on each screen (BoB 2 4J, a Goomba's, 1.2 s at Wario's) */
#define COOP_WWALK_DUST 1 /* (the walkers' class code) a landing's dust: arg[1] bit 0 its raycast, bit 1 the huge one;
                             arg[2..7] its place, units (x, y, z: coop_world_put_pos's) */
#pragma push
#pragma thumb on
static void coop_w_dust_make(dActor_c *a, int how, const u8 *d) {
    FxVec3 p;
    int k;
    for (k = 0; k < 3; k++)
        (&p.x)[k] = (s32)(s16)coop_w_get16(d + 2 * k) << 12;
    if (how & 2)
        a->landing_dust_at(p, (how & 1) != 0); /* (the huge one: their names crossed, mods/game_actor.cpp) */
    else
        a->huge_landing_dust_at(p, (how & 1) != 0);
}
extern "C" void coop_w_walker_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_CLASS && e->arg[0] == COOP_WWALK_DUST)
        coop_w_dust_make(a, e->arg[1], e->arg + 2);
}
#pragma pop
extern "C" int coop_fx_hid_swap(int v); /* (coop_native/shadows_fx.inc) */
#pragma push
#pragma thumb off /* (the B of mods/game_actor.cpp's asm lands on it: tools/arm_only.txt) */
extern "C" void coop_dust(dActor_c *a, bool ray, int huge) {
    int how = (int)ray | huge << 1; /* (a bool: 0 or 1) */
    CoopWid w = coop_world_wid(a);
    const CoopWorldClass *c;
    u8 g[2 + COOP_WSNAP_POS]; /* (coop_w_ev reads its type's 8: its code, how, its place) */
    coop_world_put_pos(a, g + 2);
    if (s_w.on && w != COOP_WID_NONE && (c = coop_world_class(a->actor_id_value)) != 0 && c->event == coop_w_walker_ev) {
        if (!coop_world_decides(a))
            return; /* (a copy: its decider's at its word) */
        g[0] = COOP_WWALK_DUST;
        g[1] = (u8)how;
        coop_w_ev(COOP_WEV_CLASS, w, g);
        coop_fx_hid_swap(0); /* (x221, 30/12) shown there wherever they look: here too, its update hidden (out of our
            view, coop_fx_hide): a Goomba's at Luigi's alone, 0.7 s, BoB 4 2J. (Off till its update's end) */
    }
    coop_w_dust_make(a, how, g + 2); /* (ours at that place too, to the unit) */
}
#pragma pop

/* ---- who decides ---- */
extern "C" u8 coop_world_authority(void) { return s_w.on ? s_w.auth : (u8)(s_w.s.me & 3); }
extern "C" int coop_world_am_authority(void) { return coop_world_authority() == (s_w.s.me & 3); }
extern "C" int coop_world_auth_final(void) { return s_w.on && s_w.authMask != 0xff; } /* (coop_w_pick_auth: for the packages' waits, B4's and WP-W's) */
extern "C" u8 coop_world_owner(CoopWid w) {
    u8 o;
    if (!COOP_W_SHARED(w) || !s_w.on)
        return COOP_AID_NONE;
    o = w < COOP_WID_DIDS ? s_w.own[w] & 7 : (u8)((w >> 12) & 3); /* (a born one: its maker's console; claims and
        handovers not yet for them: coop_world_claim and give pass them by) */
    return o < 4 && coop_w_has(o) ? o : COOP_AID_NONE; /* (one who left: nobody's, the authority's) */
}
extern "C" int coop_world_decides(const dActor_c *a) {
    CoopWid w;
    u8 o;
    if (!s_w.on)
        return 1;
    w = coop_world_wid(a);
    if (w == COOP_WID_NONE)
        return 1; /* (not shared: each console its own) */
    o = coop_world_owner(w);
    return o == COOP_AID_NONE ? coop_world_am_authority() : o == (s_w.s.me & 3);
}
/* (B 29/12) an owner word's byte, s_w.own's too: its decider in bits 0-2 (COOP_AID_NONE's 7: none) and its turn in
   bits 3-7, one more at each change. A word older than the last one taken counts nowhere (coop_w_own_in) */
static void coop_w_set_owner(CoopWid w, u8 b) {
    if (w < COOP_WID_DIDS && s_w.own[w] != b) {
        s_w.own[w] = b;
        ST(7);
    }
}
static void coop_w_tell(CoopWid w, u8 aid) { /* aid's from now, one turn on ours: taken here, told (w < COOP_WID_DIDS) */
    u8 b = (u8)(aid | ((s_w.own[w] + 8) & 0xf8));
    coop_w_set_owner(w, b);
    coop_w_ev(COOP_WEV_OWN, w, &b);
}
/* a claim the authority knows (its own, or one it took): another of the same object in the next frames loses */
static void coop_w_claim_note(CoopWid w, u8 aid) {
    int k = s_w.claimN < COOP_WCLAIMS ? s_w.claimN++ : (int)((u32)s_w.s.F % COOP_WCLAIMS);
    s_w.claim[k].wid = w;
    s_w.claim[k].aid = aid;
    s_w.claim[k].F = s_w.s.F;
}
extern "C" void coop_world_claim(CoopWid w) {
    u8 me = (u8)(s_w.s.me & 3);
    if (!s_w.on || w >= COOP_WID_DIDS || coop_world_owner(w) == me)
        return;
    if (coop_world_am_authority())
        coop_w_claim_note(w, me); /* (the authority's own claim holds against one on its way: HOOKS.md g5-claim) */
    coop_w_tell(w, me);
}
extern "C" void coop_world_give(CoopWid w, u8 aid) {
    if (!s_w.on || w >= COOP_WID_DIDS || aid >= 4 || !coop_w_has(aid))
        return;
    coop_w_tell(w, aid);
}
/* an owner change from aid, in the authority's order. (Before 29/12: a member took the authority's word, the word
   of the one it knew deciding (a handover: a stale one, after the authority's word on it, came from one no longer
   deciding here: dead's review of 46e20ca, the host's block played first, its ruling and its own claim in it), and
   any word of an object it knew no owner of (a newcomer's: the tells, coop_w_announce). Another member's claim or
   handover of one it knew waited for the authority's word: the authority says again each change it takes, and
   rules two claims of one object at once (the first holds).) In 3P and 4P a guest's word reaches the other guests
   through the host, its ruling played first: the losing claim was taken after it, by the winner too, and nobody
   decided the object, its copies apart till the end (HMC 4 4J's Goomba did 15, 61 s, c0 and c2 sure of c1, c1
   and c3 of c2: WP-K, BOT-S2's b32; BoB 7 4J's did 11, BOT-S1's s1za; at Yoshi's join in BoB 7 4J, the tells of
   two members each sure of deciding did 11 and 187, each sure of the other's after, 61 s: BOT-S1, l50lean).
   (B 29/12) Each word has its turn now (coop_w_tell): one older than ours (mod 32, 1-15 on: newer) counts
   nowhere. A member takes any word newer than its own, and a claim of one it knew a decider of from the authority
   only (its ruling); any word of one it knew no decider of. Two handovers in a row (the nearer player's console,
   coop_w_scan) crossed the authority's word on the first one: taken after the second, it gave the object back to
   the one that had given it away, and with the authority's queue nearly full the second was not said again: one
   console sure of one decider, the others of another, nobody deciding at some (BoB 7 4J's Bob-omb did 16, 32.4 s,
   1,528 apart, c2 sure of c3, c3 of c1: BOT-NAV on l63b; an offline model of these words, 4 consoles through the
   host: 21 of 4,000 runs of handovers alone left apart with a guest as the authority, 58 of 3,000 with claims too,
   none with the turns). The authority says its own decider again, one turn on, at a word older than its own or as
   old naming another: every console ends on its word. A handover it no longer says again: each member takes it
   from its sender (the host's relay), and with its queue nearly full it went unsaid anyway (none apart in the
   model without it either, 30,000 runs) */
static void coop_w_own_in(u8 from, CoopWid w, u8 b) {
    int k;
    u8 o, aid = b & 7, m;
    u32 newer;
    if (w >= COOP_WID_DIDS || aid >= 4)
        return;
    m = s_w.own[w];
    o = coop_world_owner(w);
    newer = o == COOP_AID_NONE || (u32)((((b >> 3) - (m >> 3)) & 31) - 1) < 15; /* (its turn 1-15 on ours) */
    if (!coop_world_am_authority()) {
        if (from == aid && from != s_w.auth && o != COOP_AID_NONE)
            return; /* (a claim: its word waits for the authority's) */
    } else if (from == aid) { /* (a claim, or a tell: judged) */
        for (k = 0; k < s_w.claimN; k++) {
            CoopWClaim *c = &s_w.claim[k];
            if (c->wid == w && c->aid != aid && (u32)(s_w.s.F - c->F) <= COOP_WCLAIM_WIN && coop_w_has(c->aid)) {
                /* (unsigned: a claim from before a member's join, the session's frame back to 0 since, is not at once) */
                aid = c->aid; /* (two claims at once: the first holds) */
                ST(12);
                goto say;
            }
        }
        coop_w_claim_note(w, aid);
        if ((m & 7) != aid)
            goto say;
    } else if (!newer) {
        if ((m & 7) == aid)
            return;
        aid = m & 7; /* (older, or as old naming another: ours again) */
        goto say;
    }
    if (newer)
        coop_w_set_owner(w, b);
    return;
say:
    if (newer)
        coop_w_set_owner(w, b); /* (one turn on the newer one) */
    coop_w_tell(w, aid);
}
/* the authority: the member longest in the level; it stays while it is here */
static void coop_w_pick_auth(void) {
    int a, best = s_w.s.me & 3;
    u32 bl = s_w.inLvl;
    u8 others = (u8)(s_w.s.mask & ~(1u << (s_w.s.me & 3)) & 15);
    if (s_w.auth < 4 && coop_w_has(s_w.auth) && s_w.authMask == others)
        return; /* (it stays: picked when every member's frames in the level were known) */
    if ((s_w.chOk & others) == others)
        s_w.authMask = others; /* (this pick knows them all: it stays until the members change) */
    else
        s_w.authMask = 0xff;
    for (a = 0; a < 4; a++) {
        u32 l;
        if (a == (s_w.s.me & 3) || !coop_w_has(a) || !((s_w.chOk >> a) & 1))
            continue;
        l = s_w.inL[a];
        if (l > bl + COOP_WAUTH_TIE || (l + COOP_WAUTH_TIE >= bl && a < best)) {
            if (l > bl)
                bl = l;
            best = a;
        }
    }
    s_w.auth = (u8)best;
}

/* ---- the level clock ---- */
extern "C" s32 coop_world_clock(void) { return s_w.clock; }

/* ---- snapshots ---- */
extern "C" void coop_world_put_pos(const dActor_c *a, u8 *d) {
    s32 vx = (a->m_pos.x - a->m_prev_pos.x) >> 12, vy = (a->m_pos.y - a->m_prev_pos.y) >> 12, vz = (a->m_pos.z - a->m_prev_pos.z) >> 12;
    coop_w_put16(d + 0, (u32)(a->m_pos.x >> 12));
    coop_w_put16(d + 2, (u32)(a->m_pos.y >> 12));
    coop_w_put16(d + 4, (u32)(a->m_pos.z >> 12));
    coop_w_put16(d + 6, (u16)a->m_angle.y);
    /* its speed, units a frame: none past 127 on an axis. That is one that never ran here: its m_prev_pos still the
       constructor's 0, its place as its speed, a copy put 127 a frame of its age off for good (the far crown's
       Chain Chomp and Bob-ombs 254 off, all players 4800 away, dynp-1738) */
    if ((u32)(vx + 127) > 254u || (u32)(vy + 127) > 254u || (u32)(vz + 127) > 254u)
        vx = vy = vz = 0;
    d[8] = (u8)vx;
    d[9] = (u8)vy;
    d[10] = (u8)vz;
}
extern "C" void coop_world_take_pos(dActor_c *a, const u8 *d, s32 age) {
    s32 tx, ty, tz, ex, ey, ez;
    tx = ((s32)(s16)coop_w_get16(d + 0) + (s32)(s8)d[8] * age) << 12;
    ty = ((s32)(s16)coop_w_get16(d + 2) + (s32)(s8)d[9] * age) << 12;
    tz = ((s32)(s16)coop_w_get16(d + 4) + (s32)(s8)d[10] * age) << 12;
    ex = tx - a->m_pos.x; ey = ty - a->m_pos.y; ez = tz - a->m_pos.z;
    if (coop_w_abs(ex) + coop_w_abs(ey) + coop_w_abs(ez) > COOP_WESNAP) {
        ST(10); /* (far off: put there at once) */
    } else { /* three quarters of the gap now, the rest with the next one */
        ex -= ex >> 2; ey -= ey >> 2; ez -= ez >> 2;
    }
    a->m_pos.x += ex; a->m_pos.y += ey; a->m_pos.z += ez;
    a->m_prev_pos.x += ex; a->m_prev_pos.y += ey; a->m_prev_pos.z += ez;
    ex = (s16)coop_w_get16(d + 6);
    /* its heading too: the walkers (Goomba, Bob-omb, Skeeter, Chomp, Bully, Whomp) turn and move by m_prev_angle,
       which their behavior() copies into m_angle each frame; the heading alone undone the next frame, each copy
       walked its own way between two snapshots (G5 28/12: two Bob-omb copies circling out of phase). Only where
       the two were the same: one facing off its walk (a Goomba's back turned) keeps its own */
    if (a->m_prev_angle.y == a->m_angle.y)
        a->m_prev_angle.y = (s16)ex;
    a->m_angle.y = (s16)ex;
}
/* the squared distance (units) from a to aid's player (big when none) */
static u32 coop_w_dist2(const dActor_c *a, int aid) {
    const daPly_c *p = coop_world_player(aid);
    s32 dx, dy, dz;
    if (p == 0)
        return 0xffffffffu;
    dx = (p->m_pos.x - a->m_pos.x) >> 12; dy = (p->m_pos.y - a->m_pos.y) >> 12; dz = (p->m_pos.z - a->m_pos.z) >> 12;
    dx = coop_w_abs(dx); dy = coop_w_abs(dy); dz = coop_w_abs(dz);
    if (dx > 20000) dx = 20000;
    if (dy > 20000) dy = 20000;
    if (dz > 20000) dz = 20000;
    return (u32)(dx * dx) + (u32)(dy * dy) + (u32)(dz * dz);
}
/* each frame: a few actors looked at; ours handed to a nearer player's console, and snapshotted. A session's
   first frames (COOP_WARRIVE): every one of ours, near or far. A newcomer's level is the level's start (one back
   after a death, CCM reloaded after a star), ours went on meanwhile, and nothing else sends one far from its
   player: BoB's Goombas, Bob-ombs and Chomp at two places for 249 s (BOT-S1, l39lean), CCM's lower Goombas for
   721 s (BOT-S2). The scan held at two picks a frame, none passed over (B 28/12: the arrival's alone till l46; past
   it a near one after the fourth pick of its 40 waited a pass, and two picks of four left the block, the others'
   turn spent: LLL's small Bully at two places 1.8 s, 456-530 apart, just after Luigi's window, BOT-S3's lll.1).
   (B 29/12, x1) The nearest rule's handovers: the authority's alone, from its one view (its copies follow their
   deciders' snapshots), for every object of the rule, ours or not (o: its decider). Each decider handed its own from
   its own copy: two copies apart, each nearer the other console's player, the object went back and forth at each
   pass, and a giver sends no snapshot: none out for 29.1 s, each copy its own way (BoB 7 4J's Bob-omb did 16, 1,524
   apart, its decider c3, then c1, then each sure of the other: BOT-NAV's bob.7 on l66s2). From one view, one going
   back needs its first decider's player a quarter nearer again, and 300 */
static void coop_w_scan(void) {
    dActor_c *a = dActor_c::next_after(0);
    int i, pos = 0, me = s_w.s.me & 3, arr = (u32)s_w.s.F - 2 < COOP_WARRIVE;
    s_w.snapN = s_w.snapNow = 0;
    if (a == 0)
        return;
    for (; a != 0 && pos < s_w.scan; pos++)
        a = dActor_c::next_after(a);
    if (a == 0) {
        a = dActor_c::next_after(0);
        pos = 0;
    }
    for (i = 0; i < COOP_WSCAN && a != 0; i++) {
        const CoopWorldClass *c = coop_world_class(a->actor_id_value);
        CoopWid w = c != 0 ? coop_world_wid(a) : COOP_WID_NONE;
        int o;
        if (c != 0 && (c->flags & COOP_WCF_DYN) && !COOP_WID_IS_DYN(w))
            w = COOP_WID_NONE; /* (a born-only class: not the level's own of its profile) */
        if (w != COOP_WID_NONE && !a->should_be_killed && !(c->flags & COOP_WCF_CLOCK) &&
            ((o = coop_world_owner(w)) != COOP_AID_NONE || (o = s_w.auth) >= 0) && /* (o: its decider, coop_world_decides') */
            (o == me || (s_w.auth == me && (c->flags & COOP_WCF_NEAREST)))) {
            u32 dm = coop_w_dist2(a, o), db = 0xffffffffu;
            int k, b = o, near = (c->flags & COOP_WCF_ALWAYS) != 0;
            for (k = 0; k < 4; k++) {
                u32 d;
                if (k == o || !coop_w_has(k))
                    continue;
                d = coop_w_dist2(a, k);
                if (d < (u32)COOP_WNEAR * COOP_WNEAR)
                    near = 1;
                if (d < db) {
                    db = d;
                    b = k;
                }
            }
            if (!near && ((db >> 20) < (u32)COOP_WFAR * COOP_WFAR >> 20 || !COOP_WCLK_STOPPED(a)) && !(s_w.clock & 0x18) &&
                s_w.snapN < COOP_WSNAPS / 2)
                near = 1; /* (the far crown: a quarter of the time; a pass of 320 actors or less fits in its 8 frames. (B 28/12)
                   With it, one the players' view keeps running here, the others however far: ours moved, theirs stood or
                   went its own way, two places for 3-27 s and nothing sent (BoB's Bob-omb, Goomba and Chomp, BOT-NAV; CCM's
                   Goomba by the mother penguin, BOT-S2; WDW's Skeeter, BOT-S4; l41lean). One stopped here stands: theirs
                   took its last place as it ran) */
            if (arr && b != o)
                near = 1; /* (the arrival's: far ones too, someone else here) */
            /* not given in the arrival's window: sent there instead. Its newcomer had no snapshot of it yet, its
               copy as its level made it; given at the first pass, that copy became the truth, the others' jumped
               back to it (WP-B4 28/12: LLL's small Bully at two places just after Luigi's window, BOT-S3's lll.1) */
            if ((c->flags & COOP_WCF_NEAREST) && s_w.auth == me && w < COOP_WID_DIDS && b != o && !arr && /* (a born one is not given,
                coop_world_give passes it by; taken that way, no snapshot of it went out either: the King's Bob-ombs by
                Luigi, two places 1.9 s, 1,518 apart, their blast at Mario's alone: BOT-NAV's bob.1 2J on l66s2) */
                (db < dm - (dm >> 2) /* (a quarter nearer) */ && dm - db > (u32)COOP_WHYST_MIN * COOP_WHYST_MIN) &&
                (c->want != coop_wkrb_want || coop_wkrb_want(a))) { /* (a Goomba asleep or dying stays: its coin comes at
                its bounces' end, its decider's, the killer's; given on the way, the coin was the other's and the egg's
                taker was refused it (WP-K's d13, be1 nk3lean)) */
                CoopWid hw = w;
                coop_world_give(hw, (u8)b); /* (its player is the nearer: its console decides from now) */
            } else if (o == me && near && c->len != 0 && c->put != 0 && s_w.snapN < COOP_WSNAPS && (c->want == 0 || c->want(a))) {
                u8 *d = s_w.snap[s_w.snapN];
                coop_w_put16(d, w);
                d[2] = c->len;
                c->put(a, d + 3);
                s_w.snapLen[s_w.snapN++] = (u8)(3 + c->len);
            }
        }
        a = dActor_c::next_after(a);
        pos++;
        if (a == 0) {
            a = dActor_c::next_after(0);
            pos = 0;
        }
        if (s_w.snapN >= COOP_WSNAPS / 2)
            break; /* (the rest from here next frame. Two: the world block's room after its header, 29 o, holds two
                      position snapshots; a pick left out had spent its want, the rabbit 53's (G7b)) */
    }
    s_w.scan = (u16)pos;
}
/* (HOOKS.md b4-snap) a snapshot of ours first in our record: the scan's one place on */
extern "C" int coop_world_snap_now(CoopWid w, const u8 *d, int len) {
    int k = s_w.snapN, m = s_w.snapN - s_w.snapNow, r = s_w.snapRot & 15;
    if (!s_w.on || w == COOP_WID_NONE || len <= 0 || len > COOP_WSNAP_MAX)
        return 0;
    if (k >= COOP_WSNAPS) { /* all taken: one of the scan's picks goes, the one of its turn (coop_world_out's first),
        the turn one on after the block (the last pick was the one each time, its want spent: G7b 26/12); none: the last */
        k = COOP_WSNAPS - 1;
        if (m > 0) {
            while (r >= m)
                r -= m;
            k = s_w.snapNow + r;
            s_w.snapRot |= COOP_WROT_LEFT;
        }
    }
    for (; k > 0; k--) {
        MI_CpuCopy8(s_w.snap[k - 1], s_w.snap[k], sizeof(s_w.snap[0]));
        s_w.snapLen[k] = s_w.snapLen[k - 1];
    }
    coop_w_put16(s_w.snap[0], w);
    s_w.snap[0][2] = (u8)len;
    MI_CpuCopy8(d, s_w.snap[0] + 3, (u32)len);
    s_w.snapLen[0] = (u8)(3 + len);
    if (s_w.snapN < COOP_WSNAPS)
        s_w.snapN++;
    if (s_w.snapNow < s_w.snapN)
        s_w.snapNow++;
    return 1;
}
static void coop_w_snap_in(int from, CoopWid w, const u8 *d, int len) {
    dActor_c *a = coop_world_find(w);
    const CoopWorldClass *c;
    u8 o;
    if (a == 0 || a->should_be_killed)
        return;
    c = coop_world_class(a->actor_id_value);
    if (c == 0 || c->len != len || c->take == 0 || coop_world_decides(a))
        return; /* (ours to decide: theirs is from before a handover) */
    o = coop_world_owner(w);
    if (from != (o == COOP_AID_NONE ? s_w.auth : o))
        return; /* (not its decider's) */
    c->take(a, d, 2); /* (about our frames since it was taken: the link's way) */
    ST(9);
}

#include "coop_world/w_dyn.inc" /* (B) the objects born in play */
/* (B) the butterflies' draws, alike on every console: in the overlays of WF and THI's tiny island (w_btfly.inc), and
   (WP-C, coordinator 27/12 19:19) of the castle's grounds (its 2); not TTM's 1 (its overlay has no room: it has none, coop_before_init) */
#define BTF_LV 01
#define BTF_NUM 1
#pragma section coop_lv01 begin
#include "coop_world/w_btfly.inc"
#pragma section coop_lv01 end
#undef BTF_LV
#undef BTF_NUM
#define BTF_LV 07
#define BTF_NUM 7
#define BTF_CLS coop_lv07_pkn_class          /* (B 28/12) its piranha plants and its growing ones (w_fpkn.inc) */
#define BTF_DYN_MORE COOP_PKN_LINE(07)       /* (the plants its growing ones turn into) */
#pragma section coop_lv07 begin
#include "coop_world/w_btfly.inc"
#pragma section coop_lv07 end
#undef BTF_LV
#undef BTF_NUM
#undef BTF_CLS
#undef BTF_DYN_MORE
#define BTF_LV 25
#define BTF_NUM 25
#define BTF_CLS coop_lv25_fpkn_class          /* (B 28/12) its small fire piranha (w_fpkn.inc) */
#define BTF_DYN_MORE COOP_FPKN_LINE(25)       /* (its fireballs) */
#pragma section coop_lv25 begin
#include "coop_world/w_btfly.inc"
#pragma section coop_lv25 end
#undef BTF_LV
#undef BTF_NUM
#undef BTF_CLS
#undef BTF_DYN_MORE
#include "coop_world/w_fx_lv.inc" /* (SYNC-FX, l69) the players' effects of some levels only, in their overlays */

/* ---- each frame (before the stage runs) ---- */
static void coop_w_level(void) {
    MI_CpuFill8(s_w.own, COOP_AID_NONE, sizeof(s_w.own));
    s_w.clock = 0;
    s_w.clockAdj = 0;
    s_w.inLvl = 0;
    s_w.claimN = 0;
    s_w.scan = 0;
    s_w.hitN = s_w.hitOldN = s_w.repN = 0;
    s_w.eaten = 0; /* (its wid another object here: its KILL at once would cut the death its HIT plays, G7b) */
    /* (not s_wd.n: our born ones' numbers go on, a level's start too. One who died and loaded the level again took 1
       again while the others still had its old ones alive: its new births not made there, a copy here already
       (coop_wdyn_make), and the old copy given the new one's word. WP-B3 28/12: BBH's carousel Boos, BOT-S2's b43) */
}
static void coop_w_session_end(void) {
    /* the events not every member took go with it, and their seqs are not used again: a member still
       wanting one of them (its world went on: a session we left for another, coop_world_restart) takes
       our next block's first instead, none of them played twice, none of the next ones skipped */
    s_w.qh = (u8)((s_w.qh + s_w.qn) % COOP_WQ);
    s_w.q0 = (u8)(s_w.q0 + s_w.qn);
    s_w.qn = 0;
    s_w.ackOk = s_w.wantOk = s_w.chOk = s_w.lastFOk = 0;
    s_w.auth = 255;
    s_w.authMask = 0xff;
    MI_CpuClear8(s_w.pup, sizeof(s_w.pup));
    /* who decides what was that session's (an owner gone with it, or one the next session's members
       never heard of): the authority's, till the next one's tell theirs (coop_w_members) */
    MI_CpuFill8(s_w.own, COOP_AID_NONE, sizeof(s_w.own));
    s_w.claimN = 0;
    s_w.repN = 0;
    s_w.ann = 0;
    /* our last pass's snapshots with it: out of a session no scan clears them (coop_world_frame), and coop_world_out
       put them in the next session's first records, a dead session's states given as ours (WP-B1, x53: BitS 2J,
       Luigi's new Bowser Mario's old one, his tile 8 broken there alone 45.6 s, BOT-S6's end2-t0b, l65lean) */
    s_w.snapN = s_w.snapNow = 0;
    coop_wmips_keys_end(); /* (WP-S: a rewarded rabbit key's copy goes with it, w_mips.inc) */
    coop_wdyn_end(); /* (its births' words with it) */
}
/* the members changed, the session going on: what we knew of one that left or came is from before (one
   back, its own session over meanwhile: its seqs went on, an old want of ours would drop them). A newcomer
   knows none of our objects' owners: ours told again, a few a frame (coop_w_announce) */
static void coop_w_alone_born(void);
static void coop_w_members(u8 ch, u8 add) {
    int a;
    ch &= 15;
    s_w.wantOk &= (u8)~ch;
    s_w.ackOk &= (u8)~ch;
    s_w.chOk &= (u8)~ch;
    s_w.lastFOk &= (u8)~ch;
    for (a = 0; a < 4; a++)
        if ((ch >> a) & 1)
            MI_CpuClear8(&s_w.pup[a], sizeof(s_w.pup[a]));
    /* what one that left decided is the authority's now; one back (its world began again, its own
       owners forgotten: coop_world_restart) decides nothing of before, or nobody would */
    for (a = 0; a < COOP_WID_DIDS; a++)
        if ((s_w.own[a] & 7) < 4 && ((ch >> (s_w.own[a] & 7)) & 1))
            s_w.own[a] = COOP_AID_NONE;
    if (add & 15) {
        s_w.ann = 1;
        s_w.annW = 0;
        coop_w_alone_born(); /* (WP-K 29/12, x136's point 3: our items for it, at its coming, B 29/12) */
    }
}
static void coop_w_announce(void) {
    u8 me = (u8)(s_w.s.me & 3);
    int n = 0, k = 0;
    while (s_w.ann && n < 4 && k < 128 && s_w.qn + 2 < COOP_WQ) {
        CoopWid w = s_w.annW;
        if (w >= COOP_WID_DIDS) {
            s_w.ann = 0;
            break;
        }
        s_w.annW++;
        k++;
        if ((s_w.own[w] & 7) == me) {
            coop_w_ev(COOP_WEV_OWN, w, &s_w.own[w]); /* (its turn with it) */
            n++;
        }
    }
}
void death_table_set_bit(int id); /* (retail, stage_scene.cpp: none for id < 0, no bound above) */
/* (B 28/12, after d130e00's KILL at once) on_turn_into_egg at player_states.cpp's three sites where our Yoshi's
   mouth ends what it holds (release_held_and_mouth_objs, the egg, player_turn_mouthful_into_egg's swallow). One it
   ends with no death bit (mark_for_destruction alone: the Crazed Crate, the Pokey, the Fwoosh, a Scuttlebug, a
   Spiny, an Ukiki, a baby penguin, a Goomba with a cap) went here alone: no KILL told the others, their copy stood
   on. Its bit now, as kill_and_track_in_death_table's: the nols scan tells its KILL (at once there, the tongue's
   ~did: coop_world_gone_in), gone here and there till the level's next load. (did >> 9: past the 512 a level's
   row holds, a placed one's never, one born -1) */
extern "C" void coop_world_egg(dActor_c *a, daPly_c &p) {
    a->on_turn_into_egg(p);
    if (a->should_be_killed && ((u32)a->m_death_table_id >> 9) == 0)
        death_table_set_bit(a->m_death_table_id);
}
/* (nols.inc) our session left for another one in this level (a merge, frame.inc): what we knew of
   it goes as at its end, the world on (the next one's members: coop_w_members) */
extern "C" void coop_world_restart(void) {
    if (s_w.on)
        coop_w_session_end();
}
/* (WP-K 29/12, x136's point 3, B's guard) a retold item (its SPAWN's maker its own wid: coop_w_alone_born; its born
   code's p the copy itself, made with that wid, coop_wdyn_make) is made by a newcomer alone (our frames in the level
   under COOP_WNEW): a console there before has its copy (coop_wdyn_make: here already), or saw it end a moment ago
   (taken, its take crossing the word): made again there, it stood till its DESPAWN's wait, some 1 s, its take paid
   twice (B 29/12). Our item lines' born (dyn.inc: a coin's, a 1-up's, a Yoshi's cap). No birth's maker is itself (its
   first word's p: its maker, or 0). Its maker's own (made 0: coop_world_dyn_new's, its p the actor whose code ran
   last, ours at frame 10 out of any actor's) is never ended */
static void coop_wdyn_item_born(dActor_c *a, dActor_c *p, int made) {
    if (made && p == a && (s_w.inLvl >> 9) != 0) /* (COOP_WNEW) */
        a->mark_for_destruction();
}
/* (WP-K 29/12, x136, the coordinator: x107 in every level) the items born in play while we were alone (the world off:
   coop_world_dyn_spawn's 0, ours alone, did -1): a foe's, a box's or a block's coins, a block's 1-up, a fire's cap for
   a Yoshi. Each stood on our screen alone (a coin till its end, 7 s; a 1-up or a cap till taken). Told now as made here
   (coop_world_dyn_new: our wid, SPAWN, PLACE) at the world's return, its newcomer in our members then (each event kept
   till all of them took it), and at each member's coming while it is on (coop_w_members: one come late, its start
   records lost, a host's relay in four, B 29/12; one that has it takes nothing). Nine or more at once:
   the ring's 8 told, the rest ours alone as before. A placed one's did is its row's (>= 0); a taken cap rides its
   taker; a coin paid to a player (param 8: give_player_coins, its copy with no player to follow, B 29/12) is not told.
   Our item lines (their born: the coins, the 1-ups, the cap; not the iron balls or the ice shots, their born code is
   their maker's). No world in VS or a lone game.
   (point 3, the coordinator) One shared already, still here at the authority (its maker's or a copy): told again, its
   wid the same, for the newcomer (a player back after its death, a third or fourth come): it
   saw none of them, nor its taker's take (a take out of nothing). The others have it (here already), or take nothing
   (coop_wdyn_item_born); the one it was made by (back after its death: its console had no copy) decides it again */
static void coop_w_alone_born(void) {
    dActor_c *a = 0;
    const CoopWorldDyn *l;
    s32 d;
    while ((a = dActor_c::next_after(a)) != 0)
        if (!a->should_be_killed && (a->create_param & 15) != 8 && (l = coop_wdyn_line(a->actor_id_value, a->create_param)) != 0 &&
            l->born == coop_wdyn_item_born && (a->actor_id_value != PROFILE_OBJ_MARIO_CAP || !((daObjMarioCap_c *)a)->m_taken)) {
            if (s_wd.annN >= COOP_WDYN_ANN) /* (x181, WP-B1 29/12) more than 8 alive, the ring full: x158's drain, its
                oldest told as the queue has room (a block's 10 coins: the 9th and 10th were never told to the newcomer) */
                coop_wdyn_ann_out();
            if ((d = a->m_death_table_id) == -1) {
                if ((u32)(a->actor_id_value - PROFILE_COIN) < 3u) /* (x136, its end: a coin's copy starts its own 210
                    frames, coin.cpp's init; ours the same now, both blink and go together, its DESPAWN with its copy's
                    own end, not 1 s after ours with no blink there) */
                    ((daCoin_c *)a)->m_disappear_timer = 210;
                coop_world_dyn_new(a, a->create_param, COOP_WID_NONE);
            } else if (d < -1 && coop_world_am_authority()) /* (a born one's wid: COOP_WID_DYN, an s16
                under -1; a placed one's >= 0) its word again, its maker its own wid (coop_world_dyn_retell's maker is
                none: WP-S's born code reads its 0 as a member new here) */
                coop_wdyn_retell(a, (u32)d);
        }
}
extern "C" void coop_world_frame(const CoopWorldSes *s) {
    int on = s->F >= 0 && (s->mask & ~(1u << (s->me & 3)) & 15) != 0;
    s_wd.parent = 0; /* (coop_world_parent_set's, if a package left it) */
    if (s->level != s_w.s.level || !s_w.sesOk) {
        s_w.s.level = s->level;
        coop_w_level();
        coop_w_session_end();
        s_w.sesOk = 1;
    }
    if (!on && s_w.on)
        coop_w_session_end();
    else if (on && s_w.on && ((s->mask ^ s_w.s.mask) & 15) != 0)
        coop_w_members((u8)(s->mask ^ s_w.s.mask), (u8)(s->mask & ~s_w.s.mask));
    if (s->F < s_w.s.F) /* a member's join began the session again, its frame back to 0 (coop_sync_reset), the world
                           going on: each one's newest record taken is from before, its next one newer (coop_world_in) */
        s_w.lastFOk = 0;
    s_w.s = *s;
    if (on && !s_w.on)
        coop_w_alone_born(); /* (x136) */
    s_w.on = (u8)on;
    s_w.inLvl = s->inLvl;
    s_w.clock++;
    if (s_w.clockAdj > 0) { /* (the authority's ahead: one more) */
        s_w.clock++;
        s_w.clockAdj--;
    } else if (s_w.clockAdj < 0) { /* (behind: one frame held) */
        s_w.clock--;
        s_w.clockAdj++;
    }
    if (!on)
        return;
    coop_w_pick_auth();
    coop_w_prune();
    coop_w_announce();
    coop_w_scan();
    coop_wdyn_frame(); /* (after the scan: a birth's first snapshot first in the block) */
}

/* ---- the record's world block ----
   0 'W' | 1 our character | 2-3 our frames in the level | 4-5 our clock |
   6-7 what our player stands on | 8-9 what it holds | 10 our first event's seq here |
   11 events | snapshots << 4 | 12 the acks we have (bit a), our authority (bit 7: picked knowing every
   member, bits 4-5: its aid) | 13-16 the next seq we want of each aid |
   17.. events (type, wid, its args), then snapshots (wid, len, bytes) */
static u8 s_wstarve; /* (coop_world_out's blocks in a row with a snapshot picked, none out) */
static u8 s_wnx, s_wev; /* (x205) the seq our next block's events start at; 1: our last block had some */
extern "C" void coop_world_out(u8 *blk) {
    int pos = COOP_WHDR, ne = 0, ns = 0, k, lim = COOP_WORLD_BLK, o = (u8)(s_wnx - s_w.q0);
    const daPly_c *p = g_players[0];
    /* (WP-K 29/12, x35) the events first, the room all theirs: a birth's SPAWN and PLACE, 11 o each, sent again till
       acked (2 blocks), left no snapshot of ours out for 3 to 15 blocks at each break of a brick (its 3 coins, its
       KILL: l65lean BoB 2J, 0.79 s), its coins' and their neighbours' picks lost there. One rolled away here, its
       copy stood at the brick there, 1 401 apart for 3.5 s, a born Bob-omb 1.73 s with it (BOT-NAV's bob.4, l64lean).
       After COOP_WSTARVE such blocks, the first pick's room kept: the events' tail a block later, their order kept */
    if (s_wstarve >= COOP_WSTARVE)
        lim -= s_w.snapLen[0];
    /* (30/12, x205; WP-K's x35 bis before it) each block goes on from where the last one's events ended, not from the
       queue's head again till every member had acked it: a block's room is one coin's (its TAKE, its RED, its KILL: 22
       o of 29), and a head waited for its ack, 3 to 9 frames, before the next one's. 8 coins in a row at 4 players
       came 2.5 s late (BoB 6), a brick's break 2.3 s (BoB 4), and all that waited behind: the King's knockback, a
       Bob-omb's blast. Once all are out: a block with none, its room the snapshots', then from the head again (a lost
       block's: what came after it was not taken there, its seq not the one wanted) */
    if (o <= s_w.qn && (u8)(s_w.s.F - s_wheadF) > COOP_WRTO)
        o = 0; /* (x224) */
    else if (o >= s_w.qn) {
        if (o == s_w.qn && s_wev)
            lim = 0;
        o = 0;
    }
    MI_CpuClear8(blk, COOP_WORLD_BLK);
    blk[0] = COOP_WMAGIC;
    blk[1] = s_w.s.ch;
    coop_w_put16(blk + 2, s_w.inLvl);
    coop_w_put16(blk + 4, (u32)s_w.clock);
    coop_w_put16(blk + 6, coop_world_pkg_floor()); /* (what our player stands on: classes.inc, G6) */
    coop_w_put16(blk + 8, p != 0 ? coop_world_wid(p->m_held_obj) : COOP_WID_NONE);
    for (k = o; k < s_w.qn && ne < 15; k++) {
        const CoopWorldEv *e = &s_w.q[(s_w.qh + k) % COOP_WQ];
        int n = s_wev_len[e->type];
        if (pos + 3 + n > lim)
            break;
        blk[pos] = e->type;
        coop_w_put16(blk + pos + 1, e->wid);
        MI_CpuCopy8(e->arg, blk + pos + 3, (u32)n);
        pos += 3 + n;
        ne++;
        ST(1);
    }
    if (ne == 0)
        o = 0; /* (none: the head's seq, as a queue that dropped its oldest tells it) */
    blk[10] = (u8)(s_w.q0 + o);
    s_wev = (u8)(ne != 0);
    if (ne != 0 && o == 0)
        s_wheadF = (u8)s_w.s.F;
    if (ne != 0 || lim == 0)
        s_wnx = (u8)(s_w.q0 + o + ne);
    k = coop_world_pkg_ride_out(blk + pos, COOP_WORLD_BLK - pos); /* (our player's place on it, the first snapshot: G6) */
    if (k > 0 && pos + k <= COOP_WORLD_BLK) {
        pos += k;
        ns++;
    }
    { /* the packages' own first, then the scan's picks from their turn on: a block too full for them all leaves
         out another one next time. (Picked in the same frames, as things at rest are once the session frame began
         again, the same last one was never out, its want spent: 26/12 4P, WP-M's rabbit 53 released on three
         consoles, its new copy on the fourth, back in the level, never told: two of its snapshots fit, three picked) */
        int n0 = s_w.snapNow, m = s_w.snapN - s_w.snapNow, t = s_w.snapRot & 15, r = t, cut = s_w.snapRot & COOP_WROT_LEFT, j;
        while (m > 0 && r >= m)
            r -= m; /* (no divide: 0..11) */
        for (j = 0; j < s_w.snapN && ns < 15; j++) {
            k = j < n0 ? j : j + r < s_w.snapN ? j + r : j + r - m;
            if (pos + s_w.snapLen[k] > COOP_WORLD_BLK) {
                cut |= j >= n0;
                continue;
            }
            MI_CpuCopy8(s_w.snap[k], blk + pos, s_w.snapLen[k]);
            pos += s_w.snapLen[k];
            ns++;
            ST(8);
        }
        if (j < s_w.snapN)
            cut = 1; /* (15 put: the rest left out too) */
        if (cut)
            s_w.snapRot = (u8)(t >= 11 ? 0 : t + 1); /* (once a block: 0..11, the same turns for 1 to 4 picks) */
    }
    s_wstarve = (u8)(ns != 0 || s_w.snapN == 0 ? 0 : s_wstarve + 1); /* (one on what it stands on: none kept) */
    k = 0; /* (a package's bulk, in the room left: G12, the resident ones' and the level's in turn) */
    if (ns < 15 && (s_w.s.F & 1) != 0)
        k = coop_world_lv_stream_out(blk + pos, COOP_WORLD_BLK - pos);
    if (ns < 15 && k == 0)
        k = coop_world_pkg_stream_out(blk + pos, COOP_WORLD_BLK - pos);
    if (ns < 15 && k == 0 && (s_w.s.F & 1) == 0)
        k = coop_world_lv_stream_out(blk + pos, COOP_WORLD_BLK - pos);
    if (k > 0 && pos + k <= COOP_WORLD_BLK) {
        pos += k;
        ns++;
    }
    blk[11] = (u8)(ne | ns << 4);
    blk[12] = (u8)(s_w.wantOk | (s_w.auth < 4 && s_w.authMask != 0xff ? 0x80 | s_w.auth << 4 : 0) |
                   (o != 0 ? COOP_WMID : 0)); /* (and our
                 pick once made knowing every member: bit 7, the aid in bits 4-5; bit 6: COOP_WMID) */
    for (k = 0; k < 4; k++)
        blk[13 + k] = s_w.want[k];
}
static void coop_w_play(const CoopWorldEv *e) {
    switch (e->type) {
    case COOP_WEV_KILL:
        coop_world_gone_in(e->wid + 1 == s_w.eaten ? ~(int)e->wid : (int)e->wid);
        break;
    case COOP_WEV_HIT:
    case COOP_WEV_PHIT:
        if (e->type == COOP_WEV_PHIT && e->wid != (s_w.s.me & 3))
            break; /* (another console's player: its own console plays it) */
        if (e->type == COOP_WEV_HIT && (e->arg[1] & (DCC_YOSHI_TONGUE >> 8)))
            s_w.eaten = (u16)(e->wid + 1); /* (a Yoshi's tongue: what it takes there, its mouth, its spit and its swallow,
                is its player's code, not the object's, and never a puppet's here. Its death there (swallowed, or spat
                at another) plays nothing here: its KILL goes at once, not 60 frames on. WF 5 4J's Goomba did 69,
                eaten by Yoshi, stood 1.77 s at Mario's, Luigi's and Wario's: BOT-S1, l50lean) */
        if (s_w.repN < COOP_WREP) {
            CoopWRep *r = &s_w.rep[s_w.repN++];
            r->wid = e->wid;
            r->flags = (u32)(e->arg[0] | e->arg[1] << 8 | e->arg[2] << 16 | (u32)e->arg[3] << 24);
            r->off = (u16)coop_w_get16(e->arg + 4);
            r->by = e->from;
            r->ply = e->type == COOP_WEV_PHIT;
        }
#if COOP_STATS
        else
            ST(5); /* (rep full this frame: the hit not played, its seq gone; the lab's count, none in a lean or
                      release build; coop_world_replay_hit's too) */
#endif
        break;
    case COOP_WEV_OWN:
        coop_w_own_in(e->from, e->wid, e->arg[0]);
        break;
    case COOP_WEV_STATE:
    case COOP_WEV_CLASS: {
        dActor_c *a = coop_world_find(e->wid);
        const CoopWorldClass *c = a != 0 ? coop_world_class(a->actor_id_value) : 0;
        if (c != 0 && c->event != 0)
            c->event(a, e);
        break;
    }
    case COOP_WEV_LEVEL:
        coop_world_level_in(e);
        break;
    case COOP_WEV_SPAWN: /* (the born objects: w_dyn.inc) its args kept till its PLACE */
        coop_w_put16(s_wdr.pend[e->from & 3], e->wid);
        MI_CpuCopy8(e->arg, s_wdr.pend[e->from & 3] + 2, 8);
        break;
    case COOP_WEV_PLACE:
        coop_wdyn_make(e);
        break;
    case COOP_WEV_DESPAWN:
        coop_wdyn_despawn_in(e->wid);
        break;
    default: /* (a package's own type: classes.inc) */
        coop_world_pkg_play(e);
        break;
    }
}
extern "C" void coop_world_in(int aid, const u8 *blk, s16 f) {
    int a = aid & 3, me = s_w.s.me & 3, pos = COOP_WHDR, k, ne, ns, newer;
    u8 seq;
    if (blk[0] != COOP_WMAGIC || a == me || !s_w.on || !coop_w_has(a))
        return;
    ST(15);
    s_w.ch[a] = blk[1];
    s_w.chOk |= (u8)(1u << a);
    s_w.pup[a].ch = blk[1];
    s_w.inL[a] = (u16)coop_w_get16(blk + 2);
    coop_w_pick_auth(); /* (its events played with a pick knowing it: a newcomer, its own authority till a record came,
                           takes the tells and the changes still queued at their senders, says none again: G7b's
                           review of d01dd62, its word a stale handover at the authority, BoB 4J, Yoshi's join) */
    newer = !((s_w.lastFOk >> a) & 1) || (s16)(f - s_w.lastF[a]) > 0;
    if (newer) { /* (a late older record: its floor and hands are from before) */
        s_w.pup[a].floorWid = (u16)coop_w_get16(blk + 6);
        s_w.pup[a].heldWid = (u16)coop_w_get16(blk + 8);
    }
    if (newer && a == s_w.auth && a != me) {
        /* the authority's clock, ours eased to it: its block's is its count at frame f + 1 (f: the
           record's truth, its frame before), ours at our frame now (HOOKS.md g12-clock) */
        s16 d = (s16)(u16)(coop_w_get16(blk + 4) + (u32)(u16)(s_w.s.F - f - 1) - (u32)s_w.clock);
        if (d > 30 || d < -30) {
            s_w.clock += d;
            s_w.clockAdj = 0;
            ST(11);
        } else {
            s_w.clockAdj = d;
        }
    }
    if ((blk[12] >> me) & 1) {
        s_w.ack[a] = blk[13 + me];
        s_w.ackOk |= (u8)(1u << a);
    }
    if ((blk[12] & 0x80) && s_w.auth < 4 && s_w.authMask != 0xff && ((blk[12] >> 4) & 3) < s_w.auth &&
        coop_w_has((blk[12] >> 4) & 3))
        s_w.auth = (u8)((blk[12] >> 4) & 3); /* (two picks made with every member known can still differ:
            members in the level about COOP_WAUTH_TIE frames apart, each comparing its own count now with
            the other's of a record before. Both held: the lowest aid named, on every console alike) */
    seq = blk[10];
    if (!(blk[12] & COOP_WMID) && ((s_w.wantOk >> a) & 1) && (u8)(seq - s_w.want[a]) - 1u < 127u) {
        /* its events from our want up to its first one here are gone for good: its queue full dropped its
           oldest (coop_world_send), or its world began again (coop_w_session_end: their seqs not used again).
           Waited for, none of its events would ever play here again: from its first here on */
        coop_log(325, a, seq, s_w.want[a]);
        s_w.want[a] = seq;
    }
    ne = blk[11] & 15;
    ns = blk[11] >> 4;
    for (k = 0; k < ne; k++) {
        u8 type = blk[pos];
        int n = type < COOP_WEV_N ? s_wev_len[type] : -1;
        if (type == 0 || n < 0 || pos + 3 + n > COOP_WORLD_BLK)
            return; /* (not a block of ours) */
        if (!((s_w.wantOk >> a) & 1) && !(blk[12] & COOP_WMID)) { /* its first: from here on */
            s_w.want[a] = seq;
            s_w.wantOk |= (u8)(1u << a);
        }
        if (((s_w.wantOk >> a) & 1) && seq == s_w.want[a]) {
            CoopWorldEv e;
            e.type = type;
            e.from = (u8)a;
            e.wid = (u16)coop_w_get16(blk + pos + 1);
            MI_CpuClear8(e.arg, sizeof(e.arg));
            MI_CpuCopy8(blk + pos + 3, e.arg, (u32)n);
            s_w.want[a]++;
            ST(2);
            g_coop_cine_ctx = (u8)(a + 1); /* (WP-S: what it sets off here is its player's cinematic, coop_native/cine.inc) */
            coop_w_play(&e);
            g_coop_cine_ctx = 0;
        }
        pos += 3 + n;
        seq++;
    }
    if (!newer)
        return;
    s_w.lastF[a] = f;
    s_w.lastFOk |= (u8)(1u << a);
    for (k = 0; k < ns; k++) {
        int n;
        if (pos + 3 > COOP_WORLD_BLK)
            return;
        n = blk[pos + 2];
        if (n == 0 || n > COOP_WSNAP_MAX || pos + 3 + n > COOP_WORLD_BLK)
            return;
        if ((CoopWid)coop_w_get16(blk + pos) == COOP_WID_RIDE)
            coop_world_pkg_ride_in(a, blk + pos + 3, n, f); /* (its player's place on what it stands on: G6) */
        else if ((CoopWid)coop_w_get16(blk + pos) == COOP_WID_STREAM)
            coop_world_pkg_stream_in(a, blk + pos + 3, n, f); /* (a package's bulk: G12) */
        else if ((CoopWid)coop_w_get16(blk + pos) == COOP_WID_LVSTREAM)
            coop_world_lv_stream_in(a, blk + pos + 3, n, f); /* (a level package's: classes.inc) */
        else
            coop_w_snap_in(a, (CoopWid)coop_w_get16(blk + pos), blk + pos + 3, n);
        pos += 3 + n;
    }
}

#pragma push
#pragma thumb off
#include "coop_world/cc.inc"
#pragma pop /* (cc.inc's pair loop and asm b targets alone in ARM, its own thumb on for the rest: what the compiler
                makes at the end of this file, its destructors, in Thumb) */
#endif
