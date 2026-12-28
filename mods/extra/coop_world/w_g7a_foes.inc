/* coop_world/classes.inc's part (G7a): the enemies no package had (COUVERTURE
   §4 group 5), their own cases. Included by classes.inc (one translation unit
   with coop_world.cpp: s_w and coop_w_put16 are in reach).

   Most of them walk, swim or fly: their lines in classes.inc are the
   walkers' (their place from their decider, the nearest player's console, as
   the Goomba's; their own code everywhere). Three need more:
    - a Pokey (SANBO): only its head is a level object (a death table id),
      and once its body has grown the head rides on top while the lowest
      segment walks (daSanbo_c::update_stacked_body): the head's snapshot is
      the lowest segment's place, and goes to the lowest segment here;
    - Mr. Blizzard (SNOWMAN): now CCM's package (w_wpl.inc, coop_lv10_wpl):
      the ones that hop along a path (type 0, CCM's two) their whole state,
      the others none, as here before (they rise where they stand, turn to
      their player and fall dizzy when it circles them faster than they
      turn, daSnowman_c::rotate_toward_player: a yaw from their decider, a
      few frames old, would make a copy lag and fall first);
    - Mr. I (EYEKUN) stands still, turns to watch its target, and the turns
      past SMALL_TURN_LIMIT a frame add up until it falls dizzy
      (daEykn_c::update_circling). That fall writes no death table bit
      (outside SUBLEVEL_EX_L_MAP): no COOP_WEV_KILL tells it. So no yaw from
      its decider either (it would add up as turns); each snapshot of its
      decider sets a copy's count back to 0 (a fall needs ~43 frames of its
      fastest turns between two), and its decider's fall goes out as a
      COOP_WEV_STATE, once: the copies fall there too.
    - the Monty Moles (CHOROPU) of a group hand the turn to come up from one
      to the next (daChoropu_c::pass_turn: a partner drawn at random), one
      with the turn comes up when the nearest player is 250 to 1500 away
      (update_hidden), and one just up draws what it does in a random group
      (TTM's; the end of update_emerge: a rock, a look round, a leap back),
      else picks it by its player's side: each console drew its own, another
      mole and another move on each, and a player near 250 away on one is
      under it on another. Here a mole's decider runs retail's code and sends
      what it drew and did (COOP_WEV_STATE: its partner, its coming up and
      facing, its move); a copy does none of it: it hands the turn to nobody
      (its decider's word gives it), comes up by its decider's word only, and
      once up looks round until its decider's move comes (its rock then
      born dead, its decider's copied: B's w_rock.inc). By hooks on the mole's own code (ov080: only while a mole is
      here, OV079 and OV081 share its place).
   The ones that stand still and only answer the nearest player (the piranha
   plants, the Flame Chomp, the coffins, the book generator) have no line:
   their own code does the same on every console, a hit comes with its
   COOP_WEV_HIT (lots/g7a.md). */
#include "game/actors/enemy/mr_i.h"
#include "game/actors/enemy/mr_blizzard.h"
#include "game/actors/enemy/pokey.h"
#include "game/actors/enemy/monty_mole.h"
#include "game/actors/enemy/fly_guy.h"
#include "game/actors/enemy/unagi.h"
#include "game/actors/enemy/lakitu.h"
#include "game/actors/enemy/spiny.h"
#include "audio/sound_ids.h" /* (NCS_SE_SCT_ENEMYDOWN) */
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v); /* (as w_b2.inc, included after us) */
#include "game/stage/area_ids.h" /* (SUBLEVEL_*, g_current_sublevel) */
#include "engine/math/course_random.h"
#include "engine/math/calc.h"
#include "engine/math/vector3.h" /* (vec3_vert_angle) */
#include "engine/animation/frame_control.h"
#include "engine/file/shared_file_ref.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"

#define COOP_G7A_EYK_FALL 1        /* COOP_WEV_STATE key: its decider's Mr. I falls dizzy */
#define COOP_G7A_EYK_STATE_DIE 2   /* mr_i.cpp's STATE_DIE (g_eykn_states[2]) */
#define COOP_G7A_EYK_SENT 4        /* the falls sent last (a fall lasts ~100 frames: one look a frame finds it) */
#define COOP_G7A_POKEY_SEGS 8      /* a Pokey's segments (head and 4 bodies: SANBO_SPROUT_BELOW_INDEX) */

static struct {
    u16 sent[COOP_G7A_EYK_SENT]; /* the falls sent (wids) */
    u8 sentN;
    s8 level;
} s_g7a_foe = {{0}, 0, -2};

/* a COOP_WEV_STATE about w: its key, three bytes */
static void coop_g7a_foe_send(CoopWid w, u8 key, u32 v) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_STATE;
    e.wid = w;
    e.arg[0] = key;
    e.arg[1] = (u8)v;
    e.arg[2] = (u8)(v >> 8);
    e.arg[3] = (u8)(v >> 16);
    coop_world_send(&e);
}

/* (the Pokey: SSL's package, w_g7a_lv.inc) */

/* ---- Mr. I: a copy falls by its decider's word ---- */
static void coop_g7a_eyk_put(const dActor_c *a, u8 *d) {
    d[0] = (u8)((const daEykn_c *)a)->mStateID;
}
static void coop_g7a_eyk_take(dActor_c *a, const u8 *d, s32 age) {
    daEykn_c *e = (daEykn_c *)a;
    (void)d;
    (void)age;
    if (e->mStateID != COOP_G7A_EYK_STATE_DIE)
        e->m_circle_angle = 0; /* (its own turns since the last one: not a fall) */
}
static void coop_g7a_eyk_event(dActor_c *a, const CoopWorldEv *ev) {
    daEykn_c *e = (daEykn_c *)a;
    if (ev->type == COOP_WEV_STATE && ev->arg[0] == COOP_G7A_EYK_FALL && e->mStateID != COOP_G7A_EYK_STATE_DIE)
        e->set_state(COOP_G7A_EYK_STATE_DIE);
}
/* ---- RR's Lakitu (JUGEM): a walker (classes.inc), and its way round by RR's own package. Within 400 of
   its player it circles it (daJgm_c::update_flight: its heading m_angle.y plus or minus
   turn_offset_from_dist, by m_turn_dir), and each wall it meets turns it the other way
   (update_wall_and_water: m_turn_dir ^= 1). RR's east turntable carries a block round with it: a copy
   that meets a wall the other does not goes round the other way till another wall (lab p3k, l10lean,
   26/12 23:09: gap p95 160, max 256, jumps of 110-120 in 0.2 s). The console deciding a Lakitu streams
   its m_turn_dir (its wid, then it) in each record with room for it; a copy takes it on from its
   decider's word only. In RR's overlay, nothing resident but its line in lv_pkgs.inc (27/12, for l13's
   heap: its first take, d6a9e6f, put it in the Lakitu's snapshot, 68 resident bytes).
   Its Spinies (27/12, the coordinator 00:10, for l14): each console threw its own, when its own timer ran out
   with fewer than 4 Spinies about (update_hover_state), and each walked its own way (st_walk_init's
   course_random); after a minute their numbers parted and a throw came 2.5-5 s later on one console (lab p3o,
   26/12 23:54). Now only the deciding console's Lakitu picks its throws: its byte carries its throws' count too
   (bits 1-7), and a copy throws once when its decider's count goes on (lakitu.cpp's set_state(STATE_THROW): its
   state handlers, then enter_throw_state), its own timer held off zero meanwhile. Each console names each new
   Spiny by its Lakitu's wid and that throw's number (the nearest Lakitu throwing, its Spiny still to come); the
   deciding console streams its Spinies' places in turn (coop_world_put_pos), and a copy takes them while it
   spins or walks, and walks its decider's way only; a Spiny dead anywhere (a fall, a Yoshi, a mega hit) is dead
   everywhere (its wid and number told eight times; one told dead before it came dies as it comes). A newcomer's
   Spinies take their names from their decider's word, by the nearest place (G7b's review, 00:55); none is told
   dead once its Lakitu is gone (the level left: all its actors going); all in one walk of the actor list, each
   other frame. A Spiny of no throw's on its deciding console (thrown while it was alone in RR: no session, none of
   this ran) takes a late name there, 0x80 on, by the nearest Lakitu it decides; a copy with no Spiny of a name its
   decider streams makes one at that place (lab p3v, 27/12 01:28: the newcomer had none of the 3 its decider threw
   alone, 14 s of numbers apart, till they fell), unless that one died here, or its throw is still to come here.
   A late name waits for a second of the world on (a newcomer takes itself for the authority for a few frames), and a
   Spiny dead by a word keeps its name 2 s: a word sent before that death makes none (G7b's review, 01:52).
   Its throws and its Spinies are the level authority's (27/12 03:35), its way round its walk's decider's: the walker's
   decider is the nearest player's console, and with three players under it that changed every few throws; a throw
   came on one console only, 2.7 s after its last, its Spiny on the others 7 s later (lab p3z, 3J, 1 throw in 46).
   The authority stays the same while its player is in RR. Each console streams a Lakitu it walks or throws for, and
   a member takes its way round from its walk's decider's record, its count from the authority's. A count never
   goes back 1-3 (an older word come late: no throw played twice), a Spiny gets no name another one has here (that
   one of no throw's). The authority throws once the world has been on a second (a newcomer takes itself for it
   till its member's first block is taken: G7b's review of 3fcafd3), its first throw 1 s on at least ---- */
#pragma section coop_lv28 begin
#define COOP_G7A_JGM_N 4     /* RR's Lakitus followed at once */
#define COOP_G7A_JGM_HOVER 0 /* lakitu.cpp's STATE_HOVER and STATE_THROW (s_jgm_states' order) */
#define COOP_G7A_JGM_THROW 1
#define COOP_G7A_TGZ_N 8     /* RR's Spinies followed at once (4 thrown at most, and a newcomer's) */
#define COOP_G7A_TGZ_SPIN 0  /* spiny.cpp's STATE_SPIN and STATE_WALK */
#define COOP_G7A_TGZ_WALK 1
#define COOP_G7A_NOSEQ 0xff  /* (a Spiny of no throw seen to start here: a late name on its deciding console) */
#define COOP_G7A_LATE 0x80   /* late names: 0x80 + 0..126 (never a throw's: 7 bits) */
#define COOP_G7A_RR_L 0      /* our records: our Lakitus (wids, then way round and throws' count) */
#define COOP_G7A_RR_S 1      /* one of our Spinies (its Lakitu's wid, its throw, coop_world_put_pos's 11) */
#define COOP_G7A_RR_D 2      /* Spinies dead here (wid, throw), from any console */
#define COOP_G7A_LIVE(a) ((a)->alive_state == 1 && !(a)->should_be_killed) /* (FBASE_STATE_ALIVE) */
#define COOP_G7A_DEAD_REPS 8 /* a death told at once, then every fourth turn of ours (~1 s: a burst of losses) */
#define COOP_G7A_ON_WAIT 60  /* frames of the world on before a late name: a newcomer takes itself for the authority
                                till its member's first block is taken (coop_w_pick_auth), and named its transfer's */
#define COOP_G7A_GRAVE 30    /* our walks (~2 s) a Spiny dead by a member's word keeps its name: a word on it the
                                authority sent before that death makes none here (coop_lv28_tgz_make) */
#define COOP_G7A_JGM_TAKE 30 /* frames (1 s): a Lakitu's throws ours from now (the authority's), its first one not at
                                once (a copy's timer was held at 3) */
static struct {
    CoopWid wid;
    u8 used, mine, seen; /* (in use; its throws ours last frame: the authority's; a word of the authority's came) */
    u8 walk;             /* (its walk ours last frame: its way round streamed) */
    u8 last;             /* its m_state last frame */
    u8 count;            /* its throws (7 bits): ours counted, or the authority's last word */
    u8 pend;             /* (a copy) a throw of the authority's to play once it hovers */
    u8 tagq;             /* a throw of its started, its Spiny still to come */
    u8 doa;              /* (1 + a throw's number) told dead before its Spiny came */
    u8 here;             /* (seen this frame) */
    u8 byte, sent;       /* (ours) its byte this frame (coop_lv28_jgm_byte), and last streamed */
    u8 late;             /* its next late name (ours), or past the last one the authority streamed (0..126) */
} s_g7a_jgm[COOP_G7A_JGM_N];
static struct {
    u32 uid;                  /* its unique_id */
    CoopWid wid;              /* its Lakitu's */
    u8 used, seq, seen, told; /* (in use; its throw's number; here this frame; dead by a member's word) */
    u8 mine;                  /* (ours, the authority's: its place streamed) */
    u8 pos[11];               /* (ours) its place this frame (coop_world_put_pos), for the stream: no list walk there */
    u8 fresh;                 /* (made here: our walks left till it is, its create deferred) */
    u8 grave;                 /* (dead by a word: our walks left till its slot is free) */
} s_g7a_tgz[COOP_G7A_TGZ_N];
static struct {
    CoopWid wid;
    u8 seq, reps; /* (told reps times more) */
} s_g7a_dead[4];  /* our Spinies dead here */
static u8 s_g7a_tick, s_g7a_next, s_g7a_news, s_g7a_fr, s_g7a_on; /* (our stream's turns; the next Spiny it tells; a
                                                   throw or a wall of ours not streamed yet; our frames; the world's on) */
static int coop_lv28_jgm_of(CoopWid w) {
    int k;
    for (k = 0; k < COOP_G7A_JGM_N; k++)
        if (s_g7a_jgm[k].used && s_g7a_jgm[k].wid == w)
            return k;
    return -1;
}
static int coop_lv28_jgm_slot(CoopWid w) {
    int k = coop_lv28_jgm_of(w);
    if (k >= 0)
        return k;
    for (k = 0; k < COOP_G7A_JGM_N; k++)
        if (!s_g7a_jgm[k].used) {
            MI_CpuClear8(&s_g7a_jgm[k], sizeof(s_g7a_jgm[k]));
            s_g7a_jgm[k].used = 1;
            s_g7a_jgm[k].wid = w;
            return k;
        }
    return -1;
}
static u8 coop_lv28_jgm_byte(const dActor_c *a, int k) {
    return (u8)((((const daJgm_c *)a)->m_turn_dir & 1) | s_g7a_jgm[k].count << 1);
}
static int coop_lv28_tgz_of(CoopWid w, int seq) {
    int i;
    for (i = 0; i < COOP_G7A_TGZ_N; i++)
        if (s_g7a_tgz[i].used && s_g7a_tgz[i].wid == w && s_g7a_tgz[i].seq == seq)
            return i;
    return -1;
}
static daTgz_c *coop_lv28_tgz_actor(int i) { /* (its Spiny, alive, or 0) */
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_TOGEZO, a)) != 0)
        if (a->unique_id == s_g7a_tgz[i].uid)
            return COOP_G7A_LIVE(a) ? (daTgz_c *)a : 0;
    return 0;
}
static int coop_lv28_tgz_room(void) { /* (a free slot, else the oldest grave's; none: -1) */
    int i, b = -1;
    for (i = 0; i < COOP_G7A_TGZ_N; i++) {
        if (!s_g7a_tgz[i].used)
            return i;
        if (s_g7a_tgz[i].grave != 0 && (b < 0 || s_g7a_tgz[i].grave < s_g7a_tgz[b].grave))
            b = i;
    }
    return b;
}
void coop_sync_kill(dActor_c *a); /* (coop_native's sync_state.inc) */
static void coop_lv28_tgz_kill(int i, daTgz_c *t) {
    s_g7a_tgz[i].told = 1; /* (not told again: dead by a member's word) */
    s_g7a_tgz[i].mine = 0; /* (its place not streamed any more) */
    s_g7a_tgz[i].grave = COOP_G7A_GRAVE;
    t->poof_dust();
    play_bank3_sound_at_position(NCS_SE_SCT_ENEMYDOWN, &t->m_cam_space_pos); /* (spiny.cpp's, with its poof) */
    coop_sync_kill(t); /* (in a Yoshi's mouth: once let go, else that Yoshi's pointer dangles) */
}
/* a Spiny new here: the throw of the nearest Lakitu throwing, its Spiny still to come (none: no throw's) */
static void coop_lv28_tgz_new(daTgz_c *t) {
    dActor_c *a = 0;
    s32 d, bd = 0x7fffffff;
    int i = coop_lv28_tgz_room(), k, kb = -1;
    if (i < 0)
        return;
    while ((a = dActor_c::find_with_actor_id(PROFILE_JUGEM, a)) != 0) {
        const daJgm_c *j = (const daJgm_c *)a;
        CoopWid w = coop_world_wid(a);
        if (w == COOP_WID_NONE || j->m_state != COOP_G7A_JGM_THROW || (k = coop_lv28_jgm_of(w)) < 0 || !s_g7a_jgm[k].tagq)
            continue;
        d = coop_w_abs((t->m_pos.x - j->m_throw_pos.x) >> 12) + coop_w_abs((t->m_pos.z - j->m_throw_pos.z) >> 12);
        if (d < bd) {
            bd = d;
            kb = k;
        }
    }
    MI_CpuClear8(&s_g7a_tgz[i], sizeof(s_g7a_tgz[i]));
    s_g7a_tgz[i].used = s_g7a_tgz[i].seen = 1;
    s_g7a_tgz[i].uid = t->unique_id;
    s_g7a_tgz[i].seq = COOP_G7A_NOSEQ;
    if (kb < 0)
        return;
    s_g7a_jgm[kb].tagq = 0;
    if (coop_lv28_tgz_of(s_g7a_jgm[kb].wid, s_g7a_jgm[kb].count) >= 0)
        return; /* (that throw's Spiny already here: this one of no throw's, its name to come) */
    s_g7a_tgz[i].wid = s_g7a_jgm[kb].wid;
    s_g7a_tgz[i].seq = s_g7a_jgm[kb].count;
    if (s_g7a_jgm[kb].doa == s_g7a_jgm[kb].count + 1) {
        s_g7a_jgm[kb].doa = 0;
        coop_lv28_tgz_kill(i, t); /* (told dead before it came) */
    }
}
/* (a word of the authority's on its Spiny of throw seq, none of that name here) the Spiny of no throw's nearest
   its place takes that name: one a newcomer got with the level (late_arrival.inc's transfer, born at its
   member's places); never while that Lakitu's throw of seq is still to come here (-2); none: -1 */
static int coop_lv28_tgz_adopt(CoopWid w, int seq, const u8 *pos) {
    dActor_c *a = 0;
    s32 x = (s16)coop_w_get16(pos), z = (s16)coop_w_get16(pos + 4), d, bd = 0x7fffffff;
    int i, k = coop_lv28_jgm_of(w), bi = -1;
    if (k >= 0 && s_g7a_jgm[k].count == seq && (s_g7a_jgm[k].tagq || s_g7a_jgm[k].pend))
        return -2;
    while ((a = dActor_c::find_with_actor_id(PROFILE_TOGEZO, a)) != 0) {
        if (!COOP_G7A_LIVE(a))
            continue;
        for (i = 0; i < COOP_G7A_TGZ_N && !(s_g7a_tgz[i].used && s_g7a_tgz[i].uid == a->unique_id); i++)
            ;
        if (i == COOP_G7A_TGZ_N || s_g7a_tgz[i].seq != COOP_G7A_NOSEQ)
            continue;
        d = coop_w_abs((a->m_pos.x >> 12) - x) + coop_w_abs((a->m_pos.z >> 12) - z);
        if (d < bd) {
            bd = d;
            bi = i;
        }
    }
    if (bi >= 0) {
        s_g7a_tgz[bi].wid = w;
        s_g7a_tgz[bi].seq = (u8)seq;
    }
    return bi;
}
/* (none to adopt) one made here at its place, as its Lakitu throws one (lakitu.cpp's update_throw_state), unless
   it died here (its death still told: the authority's word on it from before ours) or a death of that throw's came
   first; a throw's ahead of our count (its count's words lost): that throw done here, not played again */
static int coop_lv28_tgz_make(const dActor_c *j, CoopWid w, int seq, const u8 *pos) {
    FxVec3 p;
    Vector316 r;
    dActor_c *t;
    int i, k = coop_lv28_jgm_of(w), g;
    for (i = 0; i < 4; i++)
        if (s_g7a_dead[i].reps != 0 && s_g7a_dead[i].wid == w && s_g7a_dead[i].seq == seq)
            return -1;
    if ((k >= 0 && seq < COOP_G7A_LATE && s_g7a_jgm[k].doa == seq + 1) || (i = coop_lv28_tgz_room()) < 0)
        return -1;
    p.x = (fx32)(s16)coop_w_get16(pos) << 12;
    p.y = (fx32)(s16)coop_w_get16(pos + 2) << 12;
    p.z = (fx32)(s16)coop_w_get16(pos + 4) << 12;
    r.x = r.z = 0;
    r.y = (s16)coop_w_get16(pos + 6);
    if ((t = dActor_c::spawn(PROFILE_TOGEZO, 0, p, &r, j->m_area_id, -1)) == 0)
        return -1;
    if (k >= 0 && seq < COOP_G7A_LATE && (g = (seq - s_g7a_jgm[k].count) & 0x7f) >= 1 && g <= 3) {
        s_g7a_jgm[k].count = (u8)seq;
        s_g7a_jgm[k].pend = 0;
    }
    MI_CpuClear8(&s_g7a_tgz[i], sizeof(s_g7a_tgz[i]));
    s_g7a_tgz[i].used = s_g7a_tgz[i].seen = 1;
    s_g7a_tgz[i].fresh = 4; /* (not alive till its create: not gone, nor dead, before it is) */
    s_g7a_tgz[i].uid = t->unique_id;
    s_g7a_tgz[i].wid = w;
    s_g7a_tgz[i].seq = (u8)seq;
    return i;
}
/* (ours, a Spiny of no throw's: thrown while we were alone in RR) the next late name of the nearest Lakitu we throw
   for (the authority) */
static void coop_lv28_tgz_late(int i, const daTgz_c *t) {
    dActor_c *l;
    s32 d, bd = 0x7fffffff;
    int k, kb = -1;
    for (k = 0; k < COOP_G7A_JGM_N; k++) {
        if (!s_g7a_jgm[k].used || !s_g7a_jgm[k].mine || (l = coop_world_find(s_g7a_jgm[k].wid)) == 0 || !COOP_G7A_LIVE(l) ||
            !coop_world_am_authority())
            continue;
        d = coop_w_abs((t->m_pos.x - l->m_pos.x) >> 12) + coop_w_abs((t->m_pos.z - l->m_pos.z) >> 12);
        if (d < bd) {
            bd = d;
            kb = k;
        }
    }
    if (kb < 0)
        return;
    s_g7a_tgz[i].wid = s_g7a_jgm[kb].wid;
    s_g7a_tgz[i].seq = (u8)(COOP_G7A_LATE + s_g7a_jgm[kb].late);
    s_g7a_jgm[kb].late = (u8)(s_g7a_jgm[kb].late >= 126 ? 0 : s_g7a_jgm[kb].late + 1);
}
/* a Lakitu (each other frame, before the stage): the authority counts its throws as they start (the first ones
   a second on at least); a copy plays the authority's, and never picks one of its own. Its byte goes out from the
   console that walks it (its way round) and from the authority (its count) */
static void coop_lv28_jgm_frame(daJgm_c *j) {
    CoopWid w = coop_world_wid(j);
    int k, th;
    if (w == COOP_WID_NONE || (k = coop_lv28_jgm_slot(w)) < 0)
        return;
    s_g7a_jgm[k].here = 1;
    s_g7a_jgm[k].walk = (u8)(coop_world_decides(j) != 0);
    th = coop_world_am_authority() && s_g7a_on >= COOP_G7A_ON_WAIT; /* (a second of the world on first: a newcomer
                                                takes itself for the authority till its member's first block is taken) */
    if (th && s_g7a_jgm[k].mine) {
        if (j->m_state == COOP_G7A_JGM_THROW && s_g7a_jgm[k].last != COOP_G7A_JGM_THROW) {
            s_g7a_jgm[k].count = (u8)((s_g7a_jgm[k].count + 1) & 0x7f);
            s_g7a_jgm[k].tagq = 1;
        }
        s_g7a_jgm[k].last = (u8)j->m_state;
    } else {
        s_g7a_jgm[k].mine = (u8)th; /* (ours from now: the count goes on from its last word, a throw of it still to
                                       play played) */
        s_g7a_jgm[k].last = (u8)j->m_state;
        if (j->m_state == COOP_G7A_JGM_HOVER) {
            if (s_g7a_jgm[k].pend) {
                s_g7a_jgm[k].pend = 0;
                s_g7a_jgm[k].tagq = 1;
                j->m_state_handlers += COOP_G7A_JGM_THROW - COOP_G7A_JGM_HOVER; /* (set_state(STATE_THROW)'s) */
                j->enter_throw_state();
                s_g7a_jgm[k].last = COOP_G7A_JGM_THROW;
            } else if (j->m_timer < (s_g7a_jgm[k].mine ? COOP_G7A_JGM_TAKE : 3))
                j->m_timer = s_g7a_jgm[k].mine ? COOP_G7A_JGM_TAKE : 3; /* (a copy: two of its hover's countdowns till
                                                                          our next look, never its own throw) */
        } else if (s_g7a_jgm[k].mine)
            s_g7a_jgm[k].pend = 0; /* (ours from now, mid-throw: no word of the authority's to play any more) */
    }
    if (s_g7a_jgm[k].walk || s_g7a_jgm[k].mine) {
        s_g7a_jgm[k].byte = coop_lv28_jgm_byte(j, k);
        if (s_g7a_jgm[k].byte != s_g7a_jgm[k].sent)
            s_g7a_news = 1;
    }
}
/* a Spiny, alive (each other frame): a new one named; ours (the authority's) its place kept for the stream, a copy
   kept to the authority's way */
static void coop_lv28_tgz_frame(daTgz_c *t) {
    dActor_c *l;
    int i;
    for (i = 0; i < COOP_G7A_TGZ_N && !(s_g7a_tgz[i].used && s_g7a_tgz[i].uid == t->unique_id); i++)
        ;
    if (i == COOP_G7A_TGZ_N) {
        coop_lv28_tgz_new(t);
        return;
    }
    s_g7a_tgz[i].seen = 1;
    s_g7a_tgz[i].mine = 0;
    s_g7a_tgz[i].fresh = 0;
    if (s_g7a_tgz[i].told) {
        if (s_g7a_tgz[i].grave == 0)
            coop_lv28_tgz_kill(i, t); /* (made here, told dead before it was alive; killed already: in a mouth till let go) */
        return;
    }
    if (s_g7a_tgz[i].seq == COOP_G7A_NOSEQ && s_g7a_on >= COOP_G7A_ON_WAIT)
        coop_lv28_tgz_late(i, t);
    if (s_g7a_tgz[i].seq == COOP_G7A_NOSEQ || (l = coop_world_find(s_g7a_tgz[i].wid)) == 0)
        return;
    if (coop_world_am_authority()) {
        s_g7a_tgz[i].mine = 1;
        coop_world_put_pos(t, s_g7a_tgz[i].pos);
    } else if (t->m_state == COOP_G7A_TGZ_WALK) {
        t->m_turn_target = t->m_angle.y; /* (a copy's: the authority's way only, coop_lv28_jugem_in) */
        if (t->m_action_timer < 3)
            t->m_action_timer = 3;
    }
}
/* each other frame, before the stage: RR's Lakitus and Spinies in one walk of the actor list (~800 nodes), then
   each Spiny gone since told (dead here), unless its Lakitu is gone too (the level left: all its actors going) */
static void coop_lv28_frame(void) {
    dActor_c *a;
    int i, k;
    if (!coop_world_on()) {
        s_g7a_on = 0;
        return;
    }
    if (s_g7a_on < COOP_G7A_ON_WAIT)
        s_g7a_on++;
    if ((++s_g7a_fr & 1) != 0)
        return;
    for (k = 0; k < COOP_G7A_JGM_N; k++)
        s_g7a_jgm[k].here = 0;
    for (i = 0; i < COOP_G7A_TGZ_N; i++)
        s_g7a_tgz[i].seen = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (a->actor_id_value == PROFILE_JUGEM)
            coop_lv28_jgm_frame((daJgm_c *)a);
        else if (a->actor_id_value == PROFILE_TOGEZO && COOP_G7A_LIVE(a))
            coop_lv28_tgz_frame((daTgz_c *)a);
    for (i = 0; i < COOP_G7A_TGZ_N; i++) {
        if (!s_g7a_tgz[i].used || s_g7a_tgz[i].seen)
            continue;
        if (s_g7a_tgz[i].grave != 0) { /* (dead by a word: its name kept a while, nothing told) */
            if (--s_g7a_tgz[i].grave == 0)
                s_g7a_tgz[i].used = 0;
            continue;
        }
        if (s_g7a_tgz[i].fresh != 0) { /* (made here, its create to come: gone unseen, no death of the authority's) */
            if (--s_g7a_tgz[i].fresh == 0)
                s_g7a_tgz[i].used = 0;
            continue;
        }
        s_g7a_tgz[i].used = 0; /* (gone) */
        if (s_g7a_tgz[i].told || s_g7a_tgz[i].seq == COOP_G7A_NOSEQ || (a = coop_world_find(s_g7a_tgz[i].wid)) == 0 ||
            !COOP_G7A_LIVE(a))
            continue;
        for (k = 0; k < 3 && s_g7a_dead[k].reps != 0; k++)
            ;
        s_g7a_dead[k].wid = s_g7a_tgz[i].wid; /* (four at once at most: else the last one's place) */
        s_g7a_dead[k].seq = s_g7a_tgz[i].seq;
        s_g7a_dead[k].reps = COOP_G7A_DEAD_REPS;
    }
}
/* our record, in turn (every other one ours, our dead and our Lakitus' news at once): our dead Spinies, our
   Lakitus, or one of our Spinies' places; from what our last frame saw (coop_lv28_frame: no list walk here) */
static int coop_lv28_jugem_out(u8 *d, int room) {
    int n = 1, k, i, news = s_g7a_news;
    if (!coop_world_on() || room < 4)
        return 0;
    s_g7a_tick++;
    for (k = 0; k < 4; k++)
        if (s_g7a_dead[k].reps != 0 && n + 3 <= room && (s_g7a_dead[k].reps == COOP_G7A_DEAD_REPS || (s_g7a_tick & 3) == 0)) {
            d[n] = (u8)s_g7a_dead[k].wid;
            d[n + 1] = (u8)(s_g7a_dead[k].wid >> 8);
            d[n + 2] = s_g7a_dead[k].seq;
            n += 3;
            s_g7a_dead[k].reps--;
        }
    if (n > 1) {
        d[0] = COOP_G7A_RR_D;
        return n;
    }
    if (!news && (s_g7a_tick & 1) != 0)
        return 0;
    if (!news && (s_g7a_tick & 6) != 0 && room >= 15)
        for (k = 0; k < COOP_G7A_TGZ_N; k++) {
            i = (s_g7a_next + k) % COOP_G7A_TGZ_N;
            if (!s_g7a_tgz[i].used || !s_g7a_tgz[i].mine)
                continue;
            s_g7a_next = (u8)(i + 1);
            d[0] = COOP_G7A_RR_S;
            d[1] = (u8)s_g7a_tgz[i].wid;
            d[2] = (u8)(s_g7a_tgz[i].wid >> 8);
            d[3] = s_g7a_tgz[i].seq;
            MI_CpuCopy8(s_g7a_tgz[i].pos, d + 4, 11);
            return 15;
        }
    for (k = 0; k < COOP_G7A_JGM_N && n + 3 <= room; k++) {
        if (!s_g7a_jgm[k].used || !s_g7a_jgm[k].here || !(s_g7a_jgm[k].mine || s_g7a_jgm[k].walk))
            continue;
        s_g7a_jgm[k].sent = s_g7a_jgm[k].byte;
        d[n] = (u8)s_g7a_jgm[k].wid;
        d[n + 1] = (u8)(s_g7a_jgm[k].wid >> 8);
        d[n + 2] = s_g7a_jgm[k].byte;
        n += 3;
    }
    s_g7a_news = 0; /* (each of ours with room told; the rest's news again next frame) */
    if (n == 1)
        return 0;
    d[0] = COOP_G7A_RR_L;
    return n;
}
/* a member's record: its dead Spinies (anyone's word), its Spinies' (the authority's only), or its Lakitus' (their
   way round from their walk's decider, their count from the authority) */
static void coop_lv28_jugem_in(int aid, const u8 *d, int len, s16 f) {
    dActor_c *a;
    daTgz_c *t;
    int k, s, g, i;
    u8 o;
    CoopWid w;
    (void)f;
    if (len < 1)
        return;
    if (d[0] == COOP_G7A_RR_D) {
        for (k = 1; k + 3 <= len; k += 3) {
            w = (CoopWid)(d[k] | d[k + 1] << 8);
            if ((i = coop_lv28_tgz_of(w, d[k + 2])) >= 0) {
                if (!s_g7a_tgz[i].told && (t = coop_lv28_tgz_actor(i)) != 0)
                    coop_lv28_tgz_kill(i, t);
                else if (s_g7a_tgz[i].fresh != 0)
                    s_g7a_tgz[i].told = 1; /* (made here, not alive yet: it dies as it comes) */
            } else if (d[k + 2] < COOP_G7A_LATE && (s = coop_lv28_jgm_of(w)) >= 0)
                s_g7a_jgm[s].doa = (u8)(d[k + 2] + 1); /* (a throw's, its Spiny not come yet) */
        }
        return;
    }
    if (d[0] == COOP_G7A_RR_S) {
        if (len < 15)
            return;
        w = (CoopWid)(d[1] | d[2] << 8);
        a = coop_world_find(w);
        if (a == 0 || a->actor_id_value != PROFILE_JUGEM || coop_world_am_authority() || coop_world_authority() != aid)
            return; /* (not the authority's word) */
        if (d[3] >= COOP_G7A_LATE && d[3] != COOP_G7A_NOSEQ && (s = coop_lv28_jgm_slot(w)) >= 0 &&
            (g = d[3] - COOP_G7A_LATE + 1 > 126 ? 126 : d[3] - COOP_G7A_LATE + 1) > s_g7a_jgm[s].late)
            s_g7a_jgm[s].late = (u8)g; /* (ours from a handover on: past the authority's; 0..126, never NOSEQ) */
        if ((i = coop_lv28_tgz_of(w, d[3])) < 0 && (i = coop_lv28_tgz_adopt(w, d[3], d + 4)) == -1)
            i = coop_lv28_tgz_make(a, w, d[3], d + 4);
        if (i < 0)
            return; /* (its throw still to come here, dead here, or no room) */
        if ((t = coop_lv28_tgz_actor(i)) == 0 || (t->m_state != COOP_G7A_TGZ_SPIN && t->m_state != COOP_G7A_TGZ_WALK))
            return; /* (knocked, or in a mouth, here: its own) */
        coop_world_take_pos(t, d + 4, 2);
        t->m_turn_target = t->m_angle.y;
        return;
    }
    if (d[0] != COOP_G7A_RR_L)
        return;
    for (k = 1; k + 3 <= len; k += 3) {
        w = (CoopWid)(d[k] | d[k + 1] << 8);
        a = coop_world_find(w);
        o = coop_world_owner(w);
        if (a == 0 || a->actor_id_value != PROFILE_JUGEM || (s = coop_lv28_jgm_slot(w)) < 0)
            continue;
        if (!coop_world_decides(a) && (o == COOP_AID_NONE ? coop_world_authority() : o) == aid)
            ((daJgm_c *)a)->m_turn_dir = (u8)(d[k + 2] & 1); /* (its walk's decider's word) */
        if (coop_world_am_authority() || coop_world_authority() != aid)
            continue; /* (its throws: the authority's word only) */
        g = ((d[k + 2] >> 1) - s_g7a_jgm[s].count) & 0x7f;
        if (s_g7a_jgm[s].seen && g >= 0x7d)
            continue; /* (1-3 behind ours: an older word come after a newer one, ours kept: no throw played twice) */
        if (s_g7a_jgm[s].seen && g >= 1 && g <= 3)
            s_g7a_jgm[s].pend = 1; /* (one throw on, or a few words missed: one throw; a jump: none) */
        s_g7a_jgm[s].count = (u8)(d[k + 2] >> 1);
        s_g7a_jgm[s].seen = 1;
    }
}
CoopLvPkg coop_lv28_g7a = {COOP_LV_MAGIC, SUBLEVEL_RAINBOW_CRUISE, {0, 0, 0}, 0, coop_lv28_frame, 0, 0, 0, coop_lv28_jugem_out, coop_lv28_jugem_in, 0};
#pragma section coop_lv28 end
/* ---- the Fly Guy: its decider's fireballs only (a copy's own st_fire_main spits none: each
   copy picked its own target, and its decider's, never fired, burnt nobody) ---- */
extern "C" char _ZN19daPropeller_Heyho_c12st_fire_mainEv[], _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij[];
#define COOP_G7A_HEYHO_FIRE 5   /* COOP_WEV_STATE key: wid spat at arg[1]'s player (its aid; 4: none), facing arg[2..3] */
#define COOP_G7A_HEYHO_AT 0x10c /* st_fire_main's call of dActor_c::spawn_fireball, as built (fly_guy.cpp) */
#define COOP_ARM_BL_BIT 0x01000000u /* b -> bl */
#include "game/actors/enemy/piranha_fireball.h"
/* st_fire_main's spawn_fireball (the only call we take: coop_g7a_heyho_hook checks its bl), with its
   arguments, for ours and a copy: retail's ball. At a player another console runs (its puppet here; ours is
   g_players[0]) it burns nobody here and goes round that puppet till its 1 500 flown, as there round a
   player it missed; one that burnt it goes out here once its puppet burns (coop_g7a_expose: BOT-S4's TTM
   2J on l51, 3.4 s round Luigi's copy at Mario's). Cut where it met that puppet, it went out at a player it
   missed there (BOT-S4's TTM 2J on l56: 5 balls 1.0-2.4 s at Luigi's alone) */
static void coop_g7a_heyho_shot(dActor_c *a, const FxVec3 *pos, const Vector316 *rot) {
    a->spawn_fireball(*pos, rot, FX32_CONST(30), FX32_CONST(10), 1);
}
/* (st_fire_main's call, by coop_g7a_heyho_fire) ours spits and tells whom it aimed at; a copy, nothing */
static void coop_g7a_heyho_spit(dActor_c *a, const FxVec3 *pos, const Vector316 *rot) {
    CoopWid w = coop_world_wid(a);
    if (s_w.on && w != COOP_WID_NONE) {
        int aid;
        if (!coop_world_decides(a))
            return; /* (a copy: its decider's word spits here) */
        aid = coop_world_aid_of(a->closest_player()); /* (st_fire_main's aim; -1 for none) */
        coop_g7a_foe_send(w, COOP_G7A_HEYHO_FIRE, (u32)(aid < 0 ? 4 : aid) | (u32)(u16)rot->y << 8);
    }
    coop_g7a_heyho_shot(a, pos, rot);
}
/* a copy: its decider's place and heading. take_pos sets m_angle.y, but the Fly Guy flies by
   m_prev_angle.y and copies it back over m_angle.y each frame (fly_guy.cpp:217), and its wander turns it
   to its own random m_target_ang_y: both from the snapshot's, or each copy wanders its own way */
static void coop_g7a_heyho_take(dActor_c *a, const u8 *d, s32 age) {
    daPropeller_Heyho_c *h = (daPropeller_Heyho_c *)a;
    coop_world_take_pos(a, d, age);
    h->m_prev_angle.y = a->m_angle.y;
    h->m_target_ang_y = a->m_angle.y;
}
/* a copy: its decider's fireball, from here, at the same player (as st_fire_main aims: its facing, the
   pitch to the player) */
static void coop_g7a_heyho_event(dActor_c *a, const CoopWorldEv *ev) {
    Vector316 r = a->m_angle;
    daPly_c *p;
    if (ev->type != COOP_WEV_STATE || ev->arg[0] != COOP_G7A_HEYHO_FIRE)
        return;
    r.y = (s16)(ev->arg[2] | ev->arg[3] << 8);
    p = ev->arg[1] < 4 ? coop_world_player(ev->arg[1]) : 0;
    if (p != 0)
        r.x = vec3_vert_angle(&a->m_pos, &p->m_pos);
    coop_g7a_heyho_shot(a, &a->m_pos, &r);
}
#pragma thumb off /* (st_fire_main's bl lands here: ARM, tools/arm_only.txt) */
/* (its hs, ts, cp: 30, 10, 1, coop_g7a_heyho_shot's; st_fire_main drops what it returns) */
extern "C" void coop_g7a_heyho_fire(dActor_c *a, const FxVec3 *pos, const Vector316 *rot) {
    coop_g7a_heyho_spit(a, pos, rot);
}
#pragma thumb on
/* each frame: st_fire_main's call to us, once its overlay (ov070, an address ov071-074 share) is in */
static void coop_g7a_heyho_hook(void) {
    volatile u32 *p = (volatile u32 *)(void *)(_ZN19daPropeller_Heyho_c12st_fire_mainEv + COOP_G7A_HEYHO_AT);
    u32 bl = coop_g7a_b(p, (const void *)&coop_g7a_heyho_fire) | COOP_ARM_BL_BIT;
    if (*p == bl || *p != (coop_g7a_b(p, _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij) | COOP_ARM_BL_BIT))
        return; /* (in, or not ov070's code as built) */
    *p = bl;
    DC_FlushRange((const void *)p, 4);
    IC_InvalidateRange((void *)p, 4);
}
/* each frame (coop_world_pkg_frame): the moles' hooks in their levels; in Mr. I's, the falls of ours
   out, once each */
static void coop_g7a_mole_hooks(void);
/* the moray's star, the camera rule (WP-S's cine.inc): behavior gives its star out on every console, once
   its closest_player (a puppet there too) is within 250 of it, and the star's "a star appears" took every
   camera. Each frame before the stage, the moray names that player (aid + 1) while one is near its star:
   the star born in its update takes it, and plays on that player's console alone. No lock, no talk: no
   COOP_CINE_NEAR */
#define COOP_G7A_MORAY_NEAR FX32_CONST(400) /* (its release at 250: a puppet a few frames behind) */
static void coop_g7a_moray_cine(dActor_c *a) {
    daMoray_c *m = (daMoray_c *)a;
    int k, d, best = 0x7fffffff, t = 0;
    if (m->m_star_unique_id != 0 && m->m_variant == 1) /* (its star on its tail: behavior's test) */
        for (k = 0; k < 4; k++) {
            daPly_c *p = coop_world_player(k);
            if (p == 0 || (d = vec3_dist(&a->m_pos, &p->m_pos)) >= best)
                continue;
            best = d; /* (closest_player's: the nearest to the moray, then its distance to the star) */
            t = vec3_dist(&m->m_star_pos, &p->m_pos) < COOP_G7A_MORAY_NEAR ? k + 1 : 0;
        }
    COOP_ACTOR_CINE(a) = (u8)((COOP_ACTOR_CINE(a) & ~7) | t);
}
extern "C" void coop_g7a_foes_frame(void) {
    dActor_c *a;
    int lv = g_current_sublevel, k;
    if (lv != s_g7a_foe.level) {
        s_g7a_foe.level = (s8)lv;
        s_g7a_foe.sentN = 0;
    }
    coop_g7a_heyho_hook(); /* (any level: a Fly Guy is in several) */
    if (lv == SUBLEVEL_CAVE || lv == SUBLEVEL_HIGH_MT)
        coop_g7a_mole_hooks(); /* (in or out of a session: retail's code runs on out of one) */
    if (!s_w.on || (lv != SUBLEVEL_TERESA_HOUSE && lv != SUBLEVEL_CAVE && lv != SUBLEVEL_FIRE_LAND && lv != SUBLEVEL_EX_L_MAP &&
                    lv != SUBLEVEL_KAIZOKU_IRIE))
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        if (a->actor_id_value == PROFILE_MORAY) {
            coop_g7a_moray_cine(a);
            continue;
        }
        if (a->actor_id_value != PROFILE_EYEKUN || ((daEykn_c *)a)->mStateID != COOP_G7A_EYK_STATE_DIE)
            continue;
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE || !coop_world_decides(a))
            continue;
        for (k = 0; k < s_g7a_foe.sentN && s_g7a_foe.sent[k] != w; k++)
            ;
        if (k < s_g7a_foe.sentN)
            continue; /* (sent) */
        coop_g7a_foe_send(w, COOP_G7A_EYK_FALL, 0);
        if (s_g7a_foe.sentN < COOP_G7A_EYK_SENT)
            s_g7a_foe.sent[s_g7a_foe.sentN++] = (u16)w;
        else
            s_g7a_foe.sent[(u32)s_w.s.F % COOP_G7A_EYK_SENT] = (u16)w;
    }
}

/* ---- the Monty Moles: the turn, the coming up and the move by their decider ---- */
extern AnimationFileRef g_choropu_start_animation_file, g_choropu_throw_animation_file, g_choropu_search_animation_file,
    g_choropu_end_animation_file;
extern "C" char _ZN11daChoropu_c9pass_turnEv[], _ZN11daChoropu_c13update_emergeEv[], _ZN11daChoropu_c13update_hiddenEv[];
#define COOP_G7A_MOLE_TURN 2     /* COOP_WEV_STATE key: wid handed the turn to arg[1..2]'s mole */
#define COOP_G7A_MOLE_MOVE 3     /* COOP_WEV_STATE key: wid, just up, does arg[1] (its m_state: throw_rock, wait or leap) */
#define COOP_G7A_MOLE_UP 4       /* COOP_WEV_STATE key: wid comes up facing arg[1..2] (m_angle.y), hit arg[3] times */
#define COOP_G7A_MOLE_HOOKS 3    /* pass_turn, update_emerge, update_hidden */
#define COOP_G7A_MOLE_DRAWS 16   /* retail draws until a partner without the turn: at most this here */
/* a copy's words in the mole's own padding (0 at its spawn: fBase_c::operator new) */
#define COOP_G7A_MOLE_COME(m) ((m)->pad_185[0])  /* its decider's move, come before it was up here (0: none) */
#define COOP_G7A_MOLE_WAIT(m) ((m)->pad_185[1])  /* 1: up here, it looks round for its decider's move */
#define COOP_G7A_MOLE_GO_UP(m) ((m)->pad_185[2]) /* 1: its decider's is coming up: so does it here */
static char *const s_g7a_mole_fn[COOP_G7A_MOLE_HOOKS] = {_ZN11daChoropu_c9pass_turnEv, _ZN11daChoropu_c13update_emergeEv,
                                                         _ZN11daChoropu_c13update_hiddenEv};
/* their first words, as built: stmdb sp!, {r4, r5, lr} twice, stmdb sp!, {r4, lr} */
static const u32 s_g7a_mole_w0[COOP_G7A_MOLE_HOOKS] = {0xe92d4030u, 0xe92d4030u, 0xe92d4010u};
static u32 s_g7a_mole_t[COOP_G7A_MOLE_HOOKS][4]; /* (as coop_g7a_hook's: mov r12, #k; b the common; its first word; b on) */
/* a mole's move: its state and its animation, as update_emerge's end sets them */
static void coop_g7a_mole_do(daChoropu_c *m, int st) {
    AnimationFileRef *f = st == da_choropu_st_throw_rock ? &g_choropu_throw_animation_file
                        : st == da_choropu_st_wait ? &g_choropu_search_animation_file : &g_choropu_end_animation_file;
    m->m_state = st;
    m->m_anm_model.set_anim((BCAFile *)f->file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
}
/* (the hooks' route) 0: done here (the caller gets 0), else retail's code on there.
   pass_turn: ours draws (retail's draw, bounded) and tells, a copy hands the turn to nobody.
   update_hidden: ours runs retail's and tells its coming up (its facing), a copy comes up by that
   word only (no distance of its own: the nearest player's, a few frames old here, is not its).
   update_emerge: ours tells its move once up; a copy undoes its own and takes its decider's (looks
   round till it comes) */
extern "C" u32 coop_g7a_mole_go(daChoropu_c *m, u32 k) {
    u32 cont = (u32)&s_g7a_mole_t[k][2];
    CoopWid w;
    int n, st;
    if (!s_w.on || (w = coop_world_wid((dActor_c *)m)) == COOP_WID_NONE || (k == 0 && m->m_group_mode == da_choropu_group_solo))
        return cont; /* (retail's) */
    if (k == 0) {
        daChoropu_c *p = 0;
        m->m_has_turn = 0;
        n = m->m_num_partners;
        if (!coop_world_decides((dActor_c *)m) || n == 0 || n > 4)
            return 0; /* (its decider's word hands it on) */
        for (k = 0; k < COOP_G7A_MOLE_DRAWS && p == 0; k++) {
            p = (daChoropu_c *)dActor_c::find_with_id(m->m_partner_i_ds[((u32)random_int_internal(&g_actor_rng.value) >> 8) % (u32)n]);
            if (p != 0 && p->m_has_turn != 0)
                p = 0;
        }
        if (p == 0 || coop_world_wid((dActor_c *)p) == COOP_WID_NONE) {
            m->m_has_turn = 1; /* (none free: it keeps it) */
            return 0;
        }
        p->m_has_turn = 1; /* (a group may hold two: TTM's starts with two) */
        coop_g7a_foe_send(w, COOP_G7A_MOLE_TURN, coop_world_wid((dActor_c *)p));
        return 0;
    }
    if (coop_world_decides((dActor_c *)m)) {
        COOP_G7A_MOLE_COME(m) = COOP_G7A_MOLE_WAIT(m) = COOP_G7A_MOLE_GO_UP(m) = 0; /* (a copy's, from before it was ours) */
        st = m->m_state;
        ((void (*)(daChoropu_c *))cont)(m); /* (retail's) */
        if (m->m_state != st && k == 2)
            coop_g7a_foe_send(w, COOP_G7A_MOLE_UP, (u16)m->m_angle.y | (u32)m->m_times_hit << 16);
        else if (m->m_state != st)
            coop_g7a_foe_send(w, COOP_G7A_MOLE_MOVE, (u32)m->m_state);
        return 0;
    }
    if (k == 2) {
        if (COOP_G7A_MOLE_GO_UP(m) != 0) { /* (update_hidden's coming up, its decider's facing) */
            COOP_G7A_MOLE_GO_UP(m) = 0;
            m->m_state = da_choropu_st_emerge;
            m->m_anm_model.set_anim((BCAFile *)g_choropu_start_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
            m->m_prev_angle.y = m->m_angle.y;
            m->md_cc_ac_c.flags &= ~da_choropu_cc_disabled;
            m->m_flags |= da_choropu_flag_emerged;
            play_bank3_sound_at(NCS_SE_SCT_CHO_APPEAR, &m->m_cam_space_pos);
        }
        return 0;
    }
    st = g_actor_rng.value;
    ((void (*)(daChoropu_c *))cont)(m); /* (its update, retail's) */
    if (m->m_state == da_choropu_st_emerge)
        return 0; /* (not up yet) */
    g_actor_rng.value = st; /* (no draw here) */
    coop_g7a_mole_do(m, COOP_G7A_MOLE_COME(m) != 0 ? COOP_G7A_MOLE_COME(m) : da_choropu_st_wait);
    COOP_G7A_MOLE_WAIT(m) = COOP_G7A_MOLE_COME(m) == 0;
    COOP_G7A_MOLE_COME(m) = 0;
    return 0;
}
static void coop_g7a_mole_event(dActor_c *a, const CoopWorldEv *ev) {
    daChoropu_c *m = (daChoropu_c *)a;
    u32 v = (u32)(ev->arg[1] | ev->arg[2] << 8);
    if (ev->type != COOP_WEV_STATE)
        return;
    if (ev->arg[0] == COOP_G7A_MOLE_TURN) {
        daChoropu_c *p = (daChoropu_c *)coop_world_find((CoopWid)v);
        m->m_has_turn = 0;
        if (p != 0 && p->actor_id_value == PROFILE_CHOROPU)
            p->m_has_turn = 1;
    } else if (ev->arg[0] == COOP_G7A_MOLE_UP) {
        m->m_times_hit = ev->arg[3]; /* (its decider's count, knock_underground's 1-up's. Not a test: a count apart
            here, a newcomer's mole from 0 or a hit played on one side only, dropped every word after it, and the mole
            came up on its decider's screen alone: TTM's 5th, BOT-S4's 2J on l55 and l56, its 41 and 42 at Mario's
            alone. What a word late after a hit here costs: one look round up here, its leap back) */
        m->m_angle.y = (s16)v;
        if (m->m_state != da_choropu_st_emerge) /* (coming up here already: the word of a decider that took it meanwhile) */
            COOP_G7A_MOLE_GO_UP(m) = 1;
    } else if (ev->arg[0] == COOP_G7A_MOLE_MOVE && v >= da_choropu_st_throw_rock && v <= da_choropu_st_leap) {
        if (COOP_G7A_MOLE_WAIT(m) && m->m_state == da_choropu_st_wait) { /* (up here, looking round for it) */
            if (v != da_choropu_st_wait)
                coop_g7a_mole_do(m, (int)v);
        } else if (m->m_state == da_choropu_st_emerge) {
            COOP_G7A_MOLE_COME(m) = (u8)v; /* (up later here: then) */
        } /* (else gone on here meanwhile: a late word) */
        COOP_G7A_MOLE_WAIT(m) = 0;
    }
}
#pragma thumb off /* (the hooks' way in: ARM, as w_g7a.inc's: a C call on to the Thumb code) */
extern "C" u32 coop_g7a_mole_route(const u32 *regs, u32 k) {
    return coop_g7a_mole_go((daChoropu_c *)regs[0], k);
}
/* the hooks': the arguments kept, coop_g7a_mole_route asked; 0: return 0, else on there */
extern "C" asm void coop_g7a_mole_common(void) {
    stmdb   sp!, {r0, r1, r2, r3, r12, lr}
    mov     r0, sp
    mov     r1, r12
    bl      coop_g7a_mole_route
    str     r0, [sp, #16]
    ldmia   sp!, {r0, r1, r2, r3, r12, lr}
    cmp     r12, #0
    moveq   r0, #0
    bxeq    lr
    bx      r12
}
#pragma thumb on
/* each frame in their levels: in again once the overlay is back (a mole here: ov080 is) */
static void coop_g7a_mole_hooks(void) {
    dActor_c *a;
    int k;
    for (k = 0; k < COOP_G7A_MOLE_HOOKS; k++) {
        volatile u32 *f = (volatile u32 *)(void *)s_g7a_mole_fn[k];
        u32 *t = s_g7a_mole_t[k], b = coop_g7a_b(f, t);
        if (f[0] == b)
            continue;
        if (f[0] != s_g7a_mole_w0[k])
            return; /* (not ov080's code as built: left alone) */
        for (a = dActor_c::next_after(0); a != 0 && a->actor_id_value != PROFILE_CHOROPU; a = dActor_c::next_after(a))
            ;
        if (a == 0)
            return; /* (no mole: ov080 may not be in) */
        t[0] = COOP_ARM_MOV_R12 | (u32)k;
        t[1] = coop_g7a_b(&t[1], (const void *)&coop_g7a_mole_common);
        t[2] = s_g7a_mole_w0[k];
        t[3] = coop_g7a_b(&t[3], (const void *)(f + 1));
        DC_FlushRange(t, sizeof(s_g7a_mole_t[0]));
        IC_InvalidateRange(t, sizeof(s_g7a_mole_t[0]));
        f[0] = b;
        DC_FlushRange((const void *)f, 4);
        IC_InvalidateRange((void *)f, 4);
    }
}
