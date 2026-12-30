/* coop_native.cpp's part: no lockstep (COOP_NOLS, agent B's prototype, branch
   stab/no-lockstep). Included by coop_native.cpp in its place (one
   translation unit: not built alone).

   Each console runs its own player only, from its own pad with no delay, and
   never waits for another console: a session's frame F goes on every frame
   (coop_sync_step has no hold). The other players are puppets: their body
   is held (coop_puppet_behavior's held path, for good: none of its own code
   runs here), put where its owner's newest truth says (the record's own,
   every frame), carried on by its last step while no newer one comes, and
   eased out of the gap when one does. They touch nothing here (no collider:
   coins, enemies and boxes meet our own player only, as in the solo game);
   what their owner's player did to the level comes as its owner's gone ids
   (the death table bits it set), in the first input slots of its record,
   killed here as soon as they are read. The world transfer does not run. */
#if COOP_NOLS
#include "coop_world.h"
#include "game/actor/enemy.h" /* (dEnemyBase_c::m_death_state: coop_world_gone_in) */
#include "game/actors/item/star_marker.h" /* (daStarBase_c::collect: coop_world_gone_in) */
#include "audio/sound_player.h" /* (Audio::play_char_voice: a copy's voice, x137) */
#include "audio/sound_ids.h"    /* (NCS_SE_PL_SLIP_NOCODE: a copy's loops) */
static void coop_gone_apply(int w, u32 bits); /* (boss_arena.inc) */
static u32 *coop_gone_row(void);              /* (title.inc) */
static void coop_sync_spawn(CoopSyncMember *pm); /* (players.inc) */
/* lab counters (read through /api/mem at its xMAP address): 0 gone ids out,
   1 gone ids taken in, 2 truths taken, 3 snaps (a gap past COOP_NOLS_SNAP),
   4 frames a puppet ran out of truths (carried past COOP_NOLS_XMAX), 5 late
   spawns, 6 members dropped for good (lost), 7 the longest age seen, 8 enemy
   snapshots sent, 9 enemies put on the truth at once, 10 enemies eased */
extern "C" u32 g_coop_nols_st[12];
u32 g_coop_nols_st[12];

#define COOP_NOLS_LEAD 2  /* frames a truth is carried on at once, x and z: its way here (its owner's
                             sample of the frame before, a frame on the radio: 2 in the lab) */
#define COOP_NOLS_XMAX 6  /* ...at most (200 ms): then it stands */
#define COOP_NOLS_SNAP (500 << 12) /* a gap past this (fx32) is not eased: a warp, a door */
#define COOP_NOLS_STEP (128 << 12) /* a step past this between two truths: a warp, not a step */
static s32 coop_nols_abs(s32 v) { return v < 0 ? -v : v; }
/* ---- the world (coop_world.cpp): our level's new death table bits out, as
   COOP_WEV_KILL; theirs in, later (their objects' deaths played here first:
   a COOP_WEV_HIT came with them) ---- */
static struct {
    u32 shadow[16];      /* the row as last scanned (and as applied from the others) */
    s8 level;            /* the sublevel the shadow is of (-2: none) */
    u8 n, late, pad[1]; /* (late: coop_gone_apply called for a KILL due, a death of the session its hit missed here) */
    u16 did[16];         /* KILLs taken, applied COOP_NOLS_KILL_LATER frames after at[] */
    s32 at[16];          /* the frame each was taken */
} s_nols_g = {{0}, -2};
#define COOP_NOLS_KILL_LATER 60 /* frames: a death played here (its COOP_WEV_HIT) ends first */
/* (coop_gone_apply: a bit that came from another console is not ours to send) */
static void coop_nols_gone_mark(int w, u32 bits) {
    if ((u32)w < 16)
        s_nols_g.shadow[w] |= bits;
}
/* each frame, before the record goes out: the row's bits new since the last scan */
static void coop_nols_gone_scan(void) {
    u32 *row;
    int w, k;
    if (coop_my_level() == COOP_NO_LEVEL)
        return;
    row = coop_gone_row();
    if (s_nols_g.level != g_current_sublevel) { /* a new level: its row as it is, none of it sent */
        s_nols_g.level = g_current_sublevel;
        for (w = 0; w < 16; w++)
            s_nols_g.shadow[w] = row[w];
        s_nols_g.n = 0;
        return;
    }
    for (k = 0; k < s_nols_g.n;) { /* the KILLs taken, due now */
        if ((u32)(s_sync.F - s_nols_g.at[k]) >= COOP_NOLS_KILL_LATER || s_sync.phase == 0) {
            /* (unsigned, from when it was taken: one taken before a member's join, the session's frame back to 0
               since, is due at once) */
            u32 id = s_nols_g.did[k];
            if (!(row[id >> 5] & (1u << (id & 31)))) {
                s_nols_g.late = 1;
                coop_gone_apply((int)(id >> 5), 1u << (id & 31)); /* (its death did not play here: it goes now) */
                s_nols_g.late = 0;
            }
            s_nols_g.did[k] = s_nols_g.did[s_nols_g.n - 1];
            s_nols_g.at[k] = s_nols_g.at[s_nols_g.n - 1];
            s_nols_g.n--;
            continue;
        }
        k++;
    }
    for (w = 0; w < 16; w++) {
        u32 d, i;
        s_nols_g.shadow[w] &= row[w]; /* (a bit gone back to 0: the row made again) */
        d = row[w] & ~s_nols_g.shadow[w];
        if (d == 0)
            continue;
        s_nols_g.shadow[w] |= d;
        for (i = 0; d != 0; i++, d >>= 1)
            if (d & 1) {
                CoopWorldEv e;
                MI_CpuClear8(&e, sizeof(e));
                e.type = COOP_WEV_KILL;
                e.wid = (u16)(w * 32 + i);
                e.arg[0] = COOP_WHOW_ANY;
                e.arg[1] = (u8)(coop_get_local_aid() & 3);
                coop_world_send(&e);
                g_coop_nols_st[0]++;
            }
    }
}
/* (B 28/12, G7b's word) the enemies whose death plays out in dEnemyBase_c::update_death, and whose death bit
   is set only at its end (enemy.cpp: stomped, knocked back, burnt): a KILL comes once theirs is done. Bits from
   PROFILE_KURIBO on: the Goombas (200-202), the Koopas (203, 204), Mr. Blizzard (223), the Skeeter (230) */
#define COOP_NOLS_DIES 0x4080001fu
extern "C" void coop_world_gone_in(int did) {
    int k;
    s32 at = s_sync.F;
    dActor_c *a;
    u32 p;
    if (did < 0) { /* (~its did: due at our next scan, taken by a puppet's tongue, coop_w_play) */
        did = ~did;
        at -= COOP_NOLS_KILL_LATER;
    }
    if ((u32)did >= 512)
        return;
    g_coop_nols_st[1]++;
    for (k = 0; k < s_nols_g.n; k++)
        if (s_nols_g.did[k] == did)
            return;
    /* one of those not dying here: the HIT replayed here played no death (G7b's verdict missed, or it never
       came), and nothing will. Due at our next scan, not 60 frames on (WF 5 4J's Goomba did 69 stood 1.97 s at
       three consoles, BOT-S1 s1zj; TTM's did 1 and 2 1.7 s at their decider, BOT-S4, both l55lean). (B 28/12) Its
       puff with it, as its death's end over there (spawn_coin, enemy.cpp: 290 and 291, WF 5 4J's at its killer's
       alone, QA's EFFETS.md), on a KILL's first word only (not a tongue's: eaten there, no puff), Mr. Blizzard's
       none (its melt and spin end with no puff) */
    a = coop_world_find((CoopWid)did);
    if (a != 0 && a->actor_id_value == PROFILE_STARBASE) {
        /* (B 28/12) a star's base: its star taken there, its death bit set, left alive, never its end here (it
           stood at its taker's alone 14.3 s, BITFS 1, BOT-NAV). A glass box (m_state != 0, a silver set's too)
           collected there (its glass, its sparks 300-302, hidden): its collect here too (its sparks at one
           console 1.0 s, Goomboss 2 in 2J, s92: l61). A ground base (m_state 0: a coin star's, power_star.cpp's
           collect only tracks it) stays shown there: here too (hidden here alone 12.2 s, sparks 1.0 s, Goomboss 1
           in 2J, BOT-NAV on l62). One hidden already: nothing. Its bit here as there at once, ours not to send:
           the blob's pass then leaves it (coop_gone_apply, its end there: a ground base gone here alone 12.5 s,
           Goomboss 1 in 2J; its bit there alone 2.5 s, BITFS and BITS 1 in 2J; BOT-NAV on l63b) */
        if (((daStarBase_c *)a)->m_state != 0 && ((daStarBase_c *)a)->m_bits.visible)
            ((daStarBase_c *)a)->collect();
        s_nols_g.shadow[did >> 5] |= 1u << (did & 31);
        a->track_in_death_table();
        return;
    }
    if (a != 0 && (p = (u32)(a->actor_id_value - PROFILE_KURIBO)) < 32 && (COOP_NOLS_DIES >> p & 1) &&
        ((const dEnemyBase_c *)a)->m_death_state == 0) {
        if (at == s_sync.F && p != PROFILE_SNOWMAN - PROFILE_KURIBO) {
            if (p == PROFILE_KURIBO_S - PROFILE_KURIBO)
                a->small_poof_dust(); /* (a tiny Goomba that runs into a player ends there in the small puff, 295 and
                                         296, goomba.cpp: not the big one, seen 0.4 s at the other console in THI) */
            else
                a->poof_dust();
        }
        at = s_sync.F - COOP_NOLS_KILL_LATER;
    }
    if (s_nols_g.n >= 16) { /* (full: the oldest now) */
        u32 id = s_nols_g.did[0];
        coop_gone_apply((int)(id >> 5), 1u << (id & 31));
        s_nols_g.did[0] = (u16)did;
        s_nols_g.at[0] = at;
        return;
    }
    s_nols_g.did[s_nols_g.n] = (u16)did;
    s_nols_g.at[s_nols_g.n++] = at;
}
/* our record's world block: in[0..4] (in[5], the newest input, stays: its
   pause, messages and character are read) and hash, hashFrame */
static void coop_nols_gone_out(CoopLinkStep *o) {
    u8 b[COOP_WORLD_BLK];
    coop_world_out(b);
    MI_CpuCopy8(b, &o->in[0], 40);
    MI_CpuCopy8(b + 40, &o->hash, COOP_WORLD_BLK - 40);
}
static void coop_nols_gone_in(int aid, const CoopLinkStep *p) {
    u8 b[COOP_WORLD_BLK];
    if (coop_my_level() == COOP_NO_LEVEL)
        return;
    MI_CpuCopy8(&p->in[0], b, 40);
    MI_CpuCopy8(&p->hash, b + 40, COOP_WORLD_BLK - 40);
    coop_world_in(aid, b, p->own.f);
}
typedef char CoopNolsBlkFits[sizeof(CoopLinkStepIn) * 5 == 40 && sizeof(((CoopLinkStep *)0)->hash) + sizeof(((CoopLinkStep *)0)->hashFrame) == COOP_WORLD_BLK - 40 ? 1 : -1];

/* ---- the puppets ---- */
static struct CoopNolsPup {
    s16 f;            /* the newest truth followed (its owner's frame) */
    u8 on;            /* a truth followed since the session began */
    u8 age;           /* our frames since it came */
    u8 spawned;       /* its body spawned this session (coop_sync_spawn) */
    u8 vo;            /* (x137) its owner's voice word last seen (coop_vo) */
    u16 se;           /* (x137) ...and sound word (coop_b0, coop_b0p) */
    s32 tx, ty, tz;   /* that truth's position */
    s32 vx, vy, vz;   /* its step per frame */
    s32 ex, ey, ez;   /* shown - target: eased out */
} s_nols_pup[COOP_MAX_PLAYERS];
static void coop_nols_reset(void) { /* (coop_sync_reset: a new session) */
    MI_CpuClear8(s_nols_pup, sizeof(s_nols_pup));
}
/* frames the puppet of aid carries its truth on now (its animation's lag too) */
static s32 coop_nols_lag(int aid) {
    const struct CoopNolsPup *P = &s_nols_pup[aid & (COOP_MAX_PLAYERS - 1)];
    s32 n = (s32)P->age + COOP_NOLS_LEAD;
    return n > COOP_NOLS_XMAX ? COOP_NOLS_XMAX : n;
}
/* each frame, before the stage runs (in coop_sync_correct's place) */
static void coop_nols_world(s32 F) { /* (the core's view of the session, each frame) */
    CoopWorldSes w;
    int k;
    MI_CpuClear8(&w, sizeof(w));
    w.F = s_sync.phase != 0 ? F : -1;
    w.level = g_current_sublevel;
    w.me = (u8)(coop_get_local_aid() & 3);
    w.mask = (u8)(1u << w.me);
    for (k = 0; k < 4; k++)
        w.slot[k] = 255;
    w.slot[w.me] = 0;
    for (k = 0; k < s_sync.nm; k++) /* (B 29/12, night review) one of the session we started over from (pre: a join, the world
                                       going on) counts from our new frame 0, till its first record here, 10 frames at most
                                       (one that left as we went over: no event of ours waits for it longer). Only the
                                       started ones counted: at each join the first console over was alone a frame or four,
                                       its world's session ended (coop_w_session_end): its events not acked by all gone for
                                       good, its owners, its born ones' words, a held key or a boss's state with them */
        if (s_sync.m[k].endF < 0 && (s_sync.m[k].started || (s_sync.m[k].pre && F < COOP_NS_VF))) {
            w.mask |= (u8)(1u << (s_sync.m[k].aid & 3));
            w.slot[s_sync.m[k].aid & 3] = s_sync.m[k].slot;
        }
    if (g_players[0] != 0)
        w.ch = (u8)((g_players[0]->create_param & 3) | (g_players[0]->m_character & 3) << 2);
    w.inLvl = s_level_age;
    coop_world_frame(&w);
}
#pragma dont_inline on
/* (x137) its owner's voice and sounds as its state code played them there (voice.inc's coop_vo, coop_b0...): here at
   its copy q, in its character's voice (off the screen too, as its owner's would be). Its truths fresh (its newest less
   than half a second past the one taken: COOP_FX_AGE, as its effects': none after our pause or a hole in the link),
   not at its first truth here nor in a session's first frames: its owner's last ones, said before, taken as said. Its
   loop kept only then, and its truth 8 frames old at most: it stops by itself (snd_reg_table_sweep, a frame not kept)
   once its owner's stops, it leaves (not driven), dies, goes through a door, into a cannon or a cutscene (no slip
   there), its records stop (age 8) or our session ends (no drive). In a part of the level not shown its place is far:
   neither keep keeps one. Its own handle: two copies' slips, slides, poles and wings, and ours, each theirs */
static void coop_nols_snd(daPly_c *q, struct CoopNolsPup *P, const CoopSyncMember *pm, s32 F) {
    const CoopLinkStepOwn *t = &pm->rx;
    const CoopLinkStep4X *x = coop_recv_4_x(pm->aid);
    u32 b = x->cmd[0], e = (u16)x->cmdLast;
    if (P->on && (s16)(t->f - P->f) < COOP_FX_AGE && F > COOP_LS_MEET + 6) { /* (+6: players.inc's COOP_PEER_SHOWN) */
        const FxVec3 *at = &q->m_cam_space_pos; /* (in a part of the level not shown: far, none heard, before_behavior) */
        if (b != P->vo) {
            u32 c = q->m_character, v = b & 63;
            if (v >= 56) { /* (Yoshi's sounds, as player_states.cpp: character 0) */
                c = 0;
                v += 196;
            }
            Audio::play_char_voice(c, v, *at);
        }
        if (e != P->se) {
            u32 i = e << 22 >> 23;
            if (e & 1)
                sound_play_at_with_pitch(0, i, at, q->m_horz_speed); /* (a step: by its speed) */
            else
                Audio::play_bank0(i, *at);
        }
        if (x->cmd[2] != 0 && P->age < 8) { /* (its loop: kept while its records say so and keep coming) */
            u32 l = x->cmd[2];
            if (l >= NCS_SE_PL_SLIP_NOCODE) /* (its slips, by its speed) */
                q->m_looping_sound_handle = sound_keep_looping_at_scaled(q->m_looping_sound_handle, 0, l, at,
                                                                        q->m_horz_speed, 0);
            else /* (the wings, a tree's slide, a pole's: 256 on, by their pitch) */
                q->m_looping_sound_handle = sound_keep_looping_at_with_pitch(q->m_looping_sound_handle, 0, l + 256, 3,
                                                                            (s8)x->cmd[3] * 8, at, 0);
        }
    }
    P->vo = (u8)b;
    P->se = (u16)e;
}
#pragma dont_inline reset
static void coop_nols_drive(s32 F) {
    int k;
    (void)F;
    for (k = 0; k < s_sync.nm; k++) {
        CoopSyncMember *pm = &s_sync.m[k];
        struct CoopNolsPup *P = &s_nols_pup[pm->aid & (COOP_MAX_PLAYERS - 1)];
        const CoopLinkStepOwn *t = &pm->rx;
        const CoopSyncV *tv;
        daPly_c *q;
        s32 n, gx, gy, gz;
        if (pm->endF >= 0 || !pm->started || t->st == 0 || F < COOP_LS_MEET)
            continue; /* (leaving: its last pose stays; not here yet: st 0, its rx cleared (coop_sync_member_clear).
                         Never its f: an s16, negative past 32 767 frames, 18 min of a session without an arrival,
                         its puppet then stood still 18 min: WP-B3, x97) */
        if (!P->spawned) {
            P->spawned = 1;
            if (F > COOP_LS_MEET)
                g_coop_nols_st[5]++;
            coop_sync_spawn(pm);
            P->on = 0;
            q = g_players[pm->slot];
            if (q != 0 && (pm->in[COOP_NS_IN_AT(pm->last)].touch & COOP_IN_PAUSED)) {
                /* (B 29/12, x146) born under its owner's pause menu: none of its code till CONTINUE
                   (coop_sync_own_run's pause, before before_behavior's view), it stayed its init's hidden,
                   its shadow alone on a newcomer's screen (QA: 8 s, BoB and Bowser's arena). Shown at its
                   truth's pose, as one paused in a session already formed stands */
                q->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
                coop_head_held(q, t->st, t->anim, t->afr, 0);
                q->prepare_draw(); /* (G5) its body's model (m_body_model_id: 0 in a new one, Mario's), matrices and
                                      shadow, as coop_puppet_behavior's; the pause's update_player_matrices after */
            }
        }
        q = g_players[pm->slot];
        if (q == 0)
            continue;
        pm->stDiff = 2; /* held: never its own code (coop_puppet_behavior, coop_puppet_in) */
        coop_nols_snd(q, P, pm, F); /* (x137) */
        if (!P->on || (s16)(t->f - P->f) > 0) { /* a newer truth */
            const CoopLinkStepOwn *b = &pm->rxr[COOP_NS_AT(t->f - 1)];
            s32 vx = 0, vy = 0, vz = 0, d = (s16)(t->f - P->f);
            s32 ox = P->vx, oy = P->vy, oz = P->vz; /* (the step it showed with) */
            if (b->f == (s16)(t->f - 1)) {
                vx = t->x - b->x; vy = t->y - b->y; vz = t->z - b->z;
            } else if (P->on && d > 0 && d <= COOP_NOLS_XMAX) {
                vx = (t->x - P->tx) / d; vy = (t->y - P->ty) / d; vz = (t->z - P->tz) / d;
            }
            if (coop_nols_abs(vx) + coop_nols_abs(vy) + coop_nols_abs(vz) > COOP_NOLS_STEP)
                vx = vy = vz = 0;
            if (!(t->mouth >> 15))
                vy = 0; /* on the ground: no fall carried on (its landing's step took it 16 units
                           into the floor for a frame, and further with truths lost) */
            g_coop_nols_st[2]++;
            P->tx = t->x; P->ty = t->y; P->tz = t->z;
            P->vx = vx; P->vy = vy; P->vz = vz;
            P->f = t->f;
            P->age = 0;
            n = COOP_NOLS_LEAD;
            /* (its height without the lead: carried on by its fall, a landing would show it
               in the floor) */
            gx = P->tx + P->vx * n; gy = P->ty; gz = P->tz + P->vz * n;
            if (P->on) { /* the gap: where it would show now, carried on by its step, against the
                            new aim (a puppet that moved as its truths say keeps its lead: none) */
                P->ex = q->m_pos.x + ox - gx; P->ey = q->m_pos.y + oy - gy; P->ez = q->m_pos.z + oz - gz;
            } else {
                P->ex = P->ey = P->ez = 0;
            }
            P->on = 1;
        } else { /* none newer: the last one carried on */
            if (P->age < 255)
                P->age++;
            if ((u32)P->age + COOP_NOLS_LEAD > COOP_NOLS_XMAX)
                g_coop_nols_st[4]++;
            if (P->age > g_coop_nols_st[7])
                g_coop_nols_st[7] = P->age;
            n = coop_nols_lag(pm->aid);
            gx = P->tx + P->vx * n; gy = P->ty + P->vy * (n - COOP_NOLS_LEAD); gz = P->tz + P->vz * n;
        }
        if (coop_nols_abs(P->ex) + coop_nols_abs(P->ey) + coop_nols_abs(P->ez) > COOP_NOLS_SNAP || t->area != q->m_area_id) {
            if (P->ex | P->ey | P->ez)
                g_coop_nols_st[3]++;
            P->ex = P->ey = P->ez = 0;
        }
        /* half of the gap a frame, before it shows: a newer truth every frame takes
           its gap from where the puppet shows, halved after, it never closed (the
           puppet stood still till the 500-unit snap) */
        P->ex /= 2; P->ey /= 2; P->ez /= 2;
        q->m_pos.x = gx + P->ex; q->m_pos.y = gy + P->ey; q->m_pos.z = gz + P->ez;
        q->m_prev_pos.x = q->m_pos.x - P->vx; q->m_prev_pos.y = q->m_pos.y - P->vy; q->m_prev_pos.z = q->m_pos.z - P->vz;
        q->m_angle.y = q->m_prev_angle.y = t->ry;
        q->m_is_airborne = (u8)(t->mouth >> 15);
        q->m_area_id = t->area;
        q->m_prev_area_id = (u16)(s16)t->area;
        q->m_mouth_hold_timer = (u16)(t->mouth & COOP_NS_MM);
        q->m_invincible_timer = (u16)COOP_NS_INV(t->mouth);
        tv = &pm->rxv[COOP_NS_AT(t->f)];
        if (tv->f == t->f) { /* (its speeds: what the objects here read of it) */
            q->m_horz_speed = tv->h;
            q->m_speed.x = coop_sync_vx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = coop_sync_vz(tv->xz);
        }
        {
            s32 st[3];
            st[0] = P->vx; st[1] = P->vy; st[2] = P->vz;
            coop_world_truth(pm->aid, st, P->age);
        }
    }
}
#endif
