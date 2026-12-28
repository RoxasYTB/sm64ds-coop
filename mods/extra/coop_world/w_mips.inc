/* coop_world.cpp's part (classes.inc includes it): WP-M, the rabbits (MIP),
   their keys and the playroom's closet, with no lockstep.

   Each character has its lot of rabbits (its create_param), out on every
   console for the characters the session plays (coop_native/actor_fixes.inc);
   each one flees and talks to the nearest player of its character only, and
   only that character catches it (coop_mips_refuse, the collision pass).
    - a free rabbit is decided by the console of the nearest player of its
      character (the key rabbit 7: of any), with the core's hysteresis
      (coop_wmips_check: the core's NEAREST would take any character's). The
      others run it too and take that console's snapshot: place, heading,
      phase, path node and direction (its flight is retail's path following:
      the same node, the same run). Its snapshots go out at any distance
      (COOP_WCF_ALWAYS: a handful of rabbits; a far copy left alone diverged).
      A released one is never handed over: it only stands and talks, so its
      decider stays one that saw its release, and a new copy (a console back
      in the level) is released by its first snapshot.
    - a catch (a grab, a Yoshi's mouth) is its catcher's: retail there, the
      rabbit claimed and COOP_WMIPS_EV_CAUGHT out. Elsewhere the rabbit is in the
      catcher's puppet's hands (G5's grab token, or after COOP_WMIPS_GRACE frames
      its snapshots alone) and passive: its catch's own code (start_talk, the
      jingle, the message, the key) never runs with a puppet, only its
      animation and its place. Its end (released, or a glowing one's save
      question) goes out (COOP_WMIPS_EV_FREE): released everywhere.
    - the key is born on the catcher's console (caught_main, dyn.inc), flies
      to it and gives it the reward (the save bit and the minigame); a held
      copy elsewhere. Its decider's reward goes out on the key's own id
      (COOP_WMIPS_EV_KEY), whoever took it (a puppet too, its catcher's
      console gone in the flight): every console with a copy takes it into
      its file and its minigames and marks its copy, which goes if it is ever
      decided here (no second flight, no second key). A console with no copy
      has the bits from the save's words (coop_flags).
    - a released rabbit talks to whoever touches it, on that one's console:
      a puppet's touch (a COOP_WEV_HIT taken) is never played here. The same
      for the closet (coop_lv50_wmips, the playroom's overlay): its menu, the
      minigames and their scene are the talker's console's only.
   Each rabbit's own state between frames sits in its pad_450 (CoopWmips:
   retail never touches it, and an actor's memory is cleared at its new). */
#include "game/actors/npc/mips.h"
#include "game/actors/item/rabbit_key.h"
#include "game/actors/object/rec_room_cupboard.h"
#include "engine/save/save_section.h"
#include "game/stage/area_ids.h" /* (SUBLEVEL_PLAYROOM: the closet's package) */

void collect_minigame_key(int rabbit, int character);  /* (save_file.cpp: the save's bit and the minigame) */
extern "C" char s_mip_idle_state[], s_startle_state[], s_flee_state[], s_rest_state[];  /* (their MipStatePair, mips.cpp) */
extern "C" char s_caught_state[], s_released_state[], s_mip_talk_state[], s_save_talk_state[];
extern RabbitKeyState s_mip_key_carried_state;          /* the key in its taker's hands (state_carried) */

#if COOP_DEBUG /* (the lab's: no resident bytes in a release) */
u32 g_coop_wmips_st[20];
s32 g_coop_wmips_f[4]; /* (lab) the session frame of our last catch out, catch in, end out, end in */
#define WMIPS_ST(i) (g_coop_wmips_st[i]++)
#define WMIPS_F(i) (g_coop_wmips_f[i] = s_w.s.F)
#else
#define WMIPS_ST(i) ((void)0)
#define WMIPS_F(i) ((void)0)
#endif
/* lab counters: 0 catches out 1 frees out 2 rewards out 3 catches in 4 frees in 5 rewards taken
   6 handovers 7 phases taken 8 snapshots taken 9 put at once 10 catches played here (no hands)
   11 a puppet's touch dropped (a rabbit) 12 passive frames 13 freed here (its catcher gone, or none)
   14 snapshots out 15 a puppet's touch dropped (the closet) 16 the closet's frames (its hook: the playroom only)
   17 claimed on a stale catch of ours 18 claimed again in our catch (both: a merge, coop_world_restart)
   19 a release told again (a member new to the session) */

#define COOP_WMIPS_SNAP 10          /* its snapshot's bytes */
#define COOP_WMIPS_CHECK 8          /* frames between two looks at who should decide it */
#define COOP_WMIPS_SLOW 16          /* frames between two snapshots of a rabbit at rest (idle, released) */
#define COOP_WMIPS_KEY_RABBIT 7     /* mips.cpp's MIP_KEY_RABBIT_ID */
#define COOP_WMIPS_KEY_SPECIAL 0x4d /* rabbit_key.cpp's OBJ_MIP_KEY_KIND_SPECIAL (the glowing rabbits') */
#define COOP_WMIPS_SPECIAL_TAKEN 0x80 /* its file flag (OBJ_MIP_KEY_FLAGS1_SPECIAL_TAKEN) */
#define COOP_WMIPS_GLOWING 5        /* mips.cpp's MIP_COLOR_VARIANT_GLOWING */
#define COOP_WMIPS_YOSHI 3          /* PLAYER_CHAR_YOSHI: its lot's colour is 0 */
#define COOP_WMIPS_CLOSET_CYLS 5    /* the closet's colliders (rec_room_cupboard.cpp) */
#ifdef COOP_WH_GRAB
#define COOP_WMIPS_GRACE 20         /* frames a catch heard waits for G5's hands (its 12 tries) before it is played alone */
#else
#define COOP_WMIPS_GRACE 0          /* (no grab token: nobody's hands, played at once) */
#endif

/* its phase: its state pair's place in this table */
enum { COOP_WMIPS_IDLE, COOP_WMIPS_STARTLE, COOP_WMIPS_FLEE, COOP_WMIPS_REST, COOP_WMIPS_CAUGHT, COOP_WMIPS_FREED, COOP_WMIPS_TALK, COOP_WMIPS_SAVE };
static void *const s_wmips_pair[8] = {s_mip_idle_state, s_startle_state, s_flee_state, s_rest_state,
                                   s_caught_state, s_released_state, s_mip_talk_state, s_save_talk_state};
/* the snapshot's byte 7 */
#define COOP_WMIPS_S_DIR    0x08 /* its path's way is back (m_path_dir -1) */
#define COOP_WMIPS_S_GLOW   0x40 /* glowing (its colour by its decider's draw) */
#define COOP_WMIPS_S_MOUTH  0x80 /* in a Yoshi's mouth */
enum { /* its class events (COOP_WEV_CLASS arg[0]; 0xf0..0xff: G5's grab token) */
    COOP_WMIPS_EV_CAUGHT = 1, /* caught by the sender's player: arg[1] 1 in its mouth (a Yoshi) */
    COOP_WMIPS_EV_FREE,       /* its catch over, released: arg[1..6] where (x, y, z units), arg[7] its heading >> 8 */
    COOP_WMIPS_EV_KEY         /* (on the key's own id) taken by a player of its decider's: arg[1] the key's kind, arg[2] that player's character */
};

struct CoopWmips {
    u8 phase;   /* its phase after our last run of it */
    u8 sent;    /* 1: our player's catch of it is out (COOP_WMIPS_EV_CAUGHT) */
    u8 catcher; /* the catcher's aid + 1 its COOP_WMIPS_EV_CAUGHT named (0: none) */
    u8 mouth;   /* 1: its decider says it is in a Yoshi's mouth (not shown) */
    s32 seenF;  /* our frame when that catch was heard */
    u16 snapF;  /* our frame of its last snapshot out (coop_wmips_want) */
    u8 mask;    /* COOP_WMIPS_M_SEEN | COOP_WMIPS_M_TELL | the session's members at our last run of it (0: never run) */
    u8 pad;
};
#define COOP_WMIPS_M_SEEN 0x80
#define COOP_WMIPS_M_TELL 0x40 /* a member new to the session since: our release of it to tell again */
typedef char CoopWmipsFits[sizeof(CoopWmips) <= sizeof(((daMip_c *)0)->pad_450) ? 1 : -1];
static CoopWmips *coop_wmips_st(daMip_c *m) { return (CoopWmips *)(void *)m->pad_450; }

static u32 coop_wmips_phase(const daMip_c *m) {
    u32 k;
    for (k = 0; k < 8; k++)
        if ((u32)m->m_state == (u32)s_wmips_pair[k])
            return k;
    return COOP_WMIPS_IDLE;
}
static int coop_wmips_free_phase(u32 ph) { return ph <= COOP_WMIPS_REST; }
static int coop_wmips_in_mouth(const daMip_c *m) { return (m->m_flags & (MFLAG_YOSHI_MOUTH_B | ACTOR_FLAG_IN_MOUTH)) != 0; }
/* our player catches it, holds it, has it in its mouth or talks to it: ours to play, as alone */
static int coop_wmips_ours(const daMip_c *m, u32 ph) {
    const daPly_c *p = g_players[0];
    if (p == 0)
        return 0;
    return m->m_talking_player == p || p->m_held_obj == (const dActor_c *)m || p->m_obj_in_mouth == (const dActor_c *)m ||
           (m->m_save_talk_player == p && (ph == COOP_WMIPS_TALK || ph == COOP_WMIPS_SAVE)) ||
           (coop_wmips_in_mouth(m) && m->m_eating_player == p);
}
static int coop_wmips_puppet_id(u32 id) {
    dActor_c *x = id != 0 ? dActor_c::find_with_id(id) : 0;
    return x != 0 && coop_world_is_puppet(x);
}
static void coop_wmips_send(CoopWid w, const u8 *arg) {
    CoopWorldEv e;
    e.type = COOP_WEV_CLASS;
    e.from = 0;
    e.wid = w;
    MI_CpuCopy8(arg, e.arg, 8);
    coop_world_send(&e);
}
static void coop_wmips_put_where(const daMip_c *m, u8 *d) {
    coop_w_put16(d, (u32)(m->m_pos.x >> 12));
    coop_w_put16(d + 2, (u32)(m->m_pos.y >> 12));
    coop_w_put16(d + 4, (u32)(m->m_pos.z >> 12));
    d[6] = (u8)((u16)m->m_prev_angle.y >> 8);
}
static s32 coop_wmips_get(const u8 *d) { return (s32)(s16)coop_w_get16(d) << 12; }

/* ---- its catch here, its end here ---- */
#ifndef COOP_WH_GRAB
/* (no grab token) out of a puppet's hands: retail's try_grab put it there
   when its catcher's grab was played here, and nothing else lets go */
static void coop_wmips_unhand(daMip_c *m) {
    int k;
    for (k = 1; k < 4; k++)
        if (g_players[k] != 0 && g_players[k]->m_held_obj == (dActor_c *)m)
            g_players[k]->m_held_obj = 0;
    if (g_players[0] == 0 || g_players[0]->m_held_obj != (dActor_c *)m)
        m->m_flags &= ~(ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED);
}
#endif
/* caught by t's player elsewhere (t: its puppet): in its hands from here, passive */
static void coop_wmips_catch_here(daMip_c *m, daPly_c *t) {
    if (t == 0 || !coop_world_is_puppet(t))
        return;
    m->m_talking_player = t;
    m->md_cc_ac_c.flags |= DCC_CHAR_MOVEMENT;
    m->m_horz_speed = 0;
    m->set_state(s_caught_state); /* (its init: the hold, still; its main never runs with a puppet) */
    WMIPS_ST(10);
}
/* its catch is over (where: its catcher's place for it, 7 bytes; 0: none): released, as caught_main ends */
static void coop_wmips_free_here(daMip_c *m, const u8 *where) {
    CoopWmips *s = coop_wmips_st(m);
#ifndef COOP_WH_GRAB
    coop_wmips_unhand(m);
#endif
    if (!(m->m_flags & ACTOR_FLAG_HELD))
        m->m_talking_player = 0; /* (still in a puppet's hands: released_main lets go when they do, G5's release) */
    m->m_talk_state = 0;
    m->md_cc_ac_c.flags &= ~DCC_CHAR_MOVEMENT;
    m->m_horz_speed = 0;
    m->set_state(s_released_state);
    s->catcher = 0;
    s->mouth = 0;
    if (where != 0 && !(m->m_flags & ACTOR_FLAG_CARRIED)) {
        m->m_pos.x = m->m_prev_pos.x = coop_wmips_get(where);
        m->m_pos.y = m->m_prev_pos.y = coop_wmips_get(where + 2);
        m->m_pos.z = m->m_prev_pos.z = coop_wmips_get(where + 4);
        m->m_angle.y = m->m_prev_angle.y = (s16)(where[6] << 8);
    }
}

/* ---- who decides it: the nearest player of its character (hysteresis) ---- */
static u32 coop_wmips_d2(const dActor_c *a, const daPly_c *p) {
    s32 dx = coop_w_abs((p->m_pos.x - a->m_pos.x) >> 12), dy = coop_w_abs((p->m_pos.y - a->m_pos.y) >> 12),
        dz = coop_w_abs((p->m_pos.z - a->m_pos.z) >> 12);
    if (dx > 20000) dx = 20000;
    if (dy > 20000) dy = 20000;
    if (dz > 20000) dz = 20000;
    return (u32)(dx * dx) + (u32)(dy * dy) + (u32)(dz * dz);
}
static void coop_wmips_check(daMip_c *m, CoopWid w) {
    int k, me = s_w.s.me & 3, b = -1, any = m->m_rabbit_id == COOP_WMIPS_KEY_RABBIT;
    u32 dm = 0xffffffffu, db = 0xffffffffu;
    for (k = 0; k < 4; k++) {
        const daPly_c *p;
        u32 d;
        if (!coop_w_has(k) || (p = coop_world_player(k)) == 0 || (!any && p->m_character != m->m_character_id))
            continue;
        d = coop_wmips_d2(m, p);
        if (k == me)
            dm = d;
        else if (d < db) {
            db = d;
            b = k;
        }
    }
    if (b < 0)
        return; /* (none of its character elsewhere: ours, or the authority's, stays) */
    if (dm == 0xffffffffu || (db < dm - (dm >> 2) && dm - db > (u32)COOP_WHYST_MIN * COOP_WHYST_MIN)) {
        coop_world_give(w, (u8)b); /* (our player is not of its character, or that one is nearer) */
        WMIPS_ST(6);
    }
}

/* ---- its class line: snapshot, its pace, its events ---- */
static void coop_wmips_put(const dActor_c *a, u8 *d) {
    const daMip_c *m = (const daMip_c *)a;
    u32 ph = coop_wmips_phase(m);
    const daPly_c *t = ph == COOP_WMIPS_CAUGHT ? m->m_talking_player : (ph == COOP_WMIPS_TALK || ph == COOP_WMIPS_SAVE) ? m->m_save_talk_player : 0;
    int ta = t != 0 ? coop_world_aid_of(t) : -1;
    coop_wmips_put_where(m, d);
    d[7] = (u8)(ph | (m->m_path_dir < 0 ? COOP_WMIPS_S_DIR : 0) | (m->m_catch_state & 3) << 4 | (m->m_is_glowing ? COOP_WMIPS_S_GLOW : 0) |
                (coop_wmips_in_mouth(m) ? COOP_WMIPS_S_MOUTH : 0));
    d[8] = (u8)m->m_path_node_index;
    d[9] = (u8)(ta < 0 ? 0xff : ta);
}
static int coop_wmips_want(const dActor_c *a) {
    daMip_c *m = (daMip_c *)a;
    CoopWmips *s = coop_wmips_st(m);
    u32 ph = coop_wmips_phase(m);
    if ((ph == COOP_WMIPS_IDLE || ph == COOP_WMIPS_FREED) && m->m_talking_player == 0 && (u16)((u16)s_w.s.F - s->snapF) < COOP_WMIPS_SLOW)
        return 0; /* (at rest: now and then) */
    s->snapF = (u16)s_w.s.F;
    WMIPS_ST(14);
    return 1;
}
/* toward its decider's (age: 0, no step: it does not run its own code here, or not as there),
   carried on by its own step here (the same retail run), eased, put at once past 400 */
static void coop_wmips_ease(daMip_c *m, const u8 *d, s32 age) {
    s32 x = coop_wmips_get(d) + (m->m_pos.x - m->m_prev_pos.x) * age, y = coop_wmips_get(d + 2),
        z = coop_wmips_get(d + 4) + (m->m_pos.z - m->m_prev_pos.z) * age;
    s32 dx = x - m->m_pos.x, dy = y - m->m_pos.y, dz = z - m->m_pos.z;
    s16 da = (s16)((s16)(d[6] << 8) - m->m_prev_angle.y);
    if (coop_w_abs(dx) + coop_w_abs(dy) + coop_w_abs(dz) > COOP_WESNAP) {
        m->m_prev_pos.x += dx; m->m_prev_pos.y += dy; m->m_prev_pos.z += dz;
        m->m_pos.x = x; m->m_pos.y = y; m->m_pos.z = z;
        WMIPS_ST(9);
    } else {
        dx -= dx >> 2; dy -= dy >> 2; dz -= dz >> 2; /* (3/4 of it) */
        m->m_pos.x += dx; m->m_pos.y += dy; m->m_pos.z += dz;
        m->m_prev_pos.x += dx; m->m_prev_pos.y += dy; m->m_prev_pos.z += dz;
    }
    m->m_prev_angle.y = (s16)(m->m_prev_angle.y + da / 2);
}
static void coop_wmips_take(dActor_c *a, const u8 *d, s32 age) {
    daMip_c *m = (daMip_c *)a;
    CoopWmips *s = coop_wmips_st(m);
    u32 q = d[7] & 7, p = coop_wmips_phase(m);
    int ta = d[9] < 4 ? d[9] : -1;
    WMIPS_ST(8);
    if (coop_wmips_ours(m, p))
        return; /* (ours to play: our player's doing) */
    if (q == COOP_WMIPS_CAUGHT && ta == (s_w.s.me & 3)) {
        coop_world_claim(coop_world_wid(m)); /* (in our player's hands, it says, long after: its end lost with a session
                                                merged into another, coop_world_restart: ours to tell from now) */
        WMIPS_ST(17);
        return;
    }
    if (m->m_rabbit_id != COOP_WMIPS_KEY_RABBIT && !(d[7] & COOP_WMIPS_S_GLOW) != !m->m_is_glowing) {
        m->m_is_glowing = (u8)((d[7] & COOP_WMIPS_S_GLOW) != 0); /* (its glow is a draw at its init: its decider's) */
        m->m_color_variant = m->m_is_glowing ? COOP_WMIPS_GLOWING : m->m_character_id == COOP_WMIPS_YOSHI ? 0 : m->m_character_id + 1;
    }
    s->mouth = (u8)(q == COOP_WMIPS_CAUGHT && (d[7] & COOP_WMIPS_S_MOUTH));
    if (coop_wmips_free_phase(q)) { /* free there */
        if (p == COOP_WMIPS_CAUGHT && coop_world_is_puppet(m->m_talking_player)
#ifdef COOP_WH_GRAB
            && !(m->m_flags & ACTOR_FLAG_HELD) /* (in G5's hands: its token lets go) */
#endif
        ) {
#ifndef COOP_WH_GRAB
            coop_wmips_unhand(m);
#endif
            m->m_talking_player = 0; /* (a catch its decider never had: let go) */
            m->md_cc_ac_c.flags &= ~DCC_CHAR_MOVEMENT;
            s->catcher = 0;
            m->set_state(s_wmips_pair[q]);
            p = q;
            WMIPS_ST(13);
        }
        if (coop_wmips_free_phase(p)) {
            if (p != q) {
                m->set_state(s_wmips_pair[q]);
                WMIPS_ST(7);
            }
            if (q == COOP_WMIPS_FLEE) { /* (its run: the same node, the same way) */
                m->m_path_dir = (d[7] & COOP_WMIPS_S_DIR) ? -1 : 1;
                if (d[8] < m->m_num_path_nodes)
                    m->m_path_node_index = d[8];
            }
        }
    } else if (q == COOP_WMIPS_CAUGHT) { /* caught there: by ta's player */
        if (coop_wmips_free_phase(p) && ta >= 0 && s->catcher == 0) {
            s->catcher = (u8)(ta + 1); /* (its COOP_WMIPS_EV_CAUGHT not here yet: a newcomer's, or late) */
            s->seenF = s_w.s.F;
        }
    } else if ((p == COOP_WMIPS_CAUGHT && !coop_wmips_ours(m, p)) || coop_wmips_free_phase(p)) {
        coop_wmips_free_here(m, 0); /* released there (its player's talk, its save question: released here) */
        WMIPS_ST(7);
    }
    if (!(m->m_flags & ACTOR_FLAG_CARRIED) && !s->mouth) /* (carried: the hands say where) */
        coop_wmips_ease(m, d, coop_wmips_phase(m) == q && coop_wmips_free_phase(q) ? age : 0);
}
static void coop_wmips_event(dActor_c *a, const CoopWorldEv *e) {
    daMip_c *m = (daMip_c *)a;
    CoopWmips *s = coop_wmips_st(m);
    u32 p = coop_wmips_phase(m);
#ifdef COOP_WH_GRAB
    if (coop_world_held_event(a, e))
        return; /* (the grab token's: its hands) */
#endif
    if (e->type != COOP_WEV_CLASS)
        return;
    switch (e->arg[0]) {
    case COOP_WMIPS_EV_CAUGHT: {
        daPly_c *t = coop_world_player(e->from);
        WMIPS_ST(3);
        WMIPS_F(1);
        if (t == 0 || t == g_players[0] || coop_wmips_ours(m, p))
            break; /* (two catches at once: each console plays its own, the same save bit) */
        s->catcher = (u8)(e->from + 1);
        s->seenF = s_w.s.F;
        s->mouth = e->arg[1] != 0;
        if (p == COOP_WMIPS_CAUGHT && m->m_talking_player != t && coop_world_is_puppet(m->m_talking_player))
            m->m_talking_player = t; /* (another puppet's grab played here: its catcher's) */
        else if (coop_wmips_free_phase(p) && (COOP_WMIPS_GRACE == 0 || s->mouth))
            coop_wmips_catch_here(m, t); /* (no hands to wait for) */
        break;
    }
    case COOP_WMIPS_EV_FREE:
        WMIPS_ST(4);
        WMIPS_F(3);
        if (coop_wmips_ours(m, p) || p == COOP_WMIPS_FREED)
            break;
        coop_wmips_free_here(m, e->arg + 1);
        break;
    default:
        break;
    }
}

/* ---- each rabbit each frame (coop_mips_behavior, coop_native/actor_fixes.inc) ---- */
/* before its update: 1, its frame shown only (in a puppet's hands, or its mouth) */
extern "C" int coop_wmips_pre(daMip_c *m) {
    CoopWmips *s = coop_wmips_st(m);
    u32 p = coop_wmips_phase(m);
    daPly_c *t = m->m_talking_player;
    if (p == COOP_WMIPS_CAUGHT && t != 0 && t != g_players[0] && !(s_w.on && coop_world_is_puppet(t))) {
        coop_wmips_free_here(m, 0); /* its catcher left (the session, or the level): its catch is over */
        WMIPS_ST(13);
        p = COOP_WMIPS_FREED;
        t = 0;
    }
    if (!s_w.on)
        return 0;
    if ((m->md_cc_ac_c.hit_flags & DCC_TOUCHED) && coop_wmips_puppet_id(m->md_cc_ac_c.other_owner)) {
        m->md_cc_ac_c.hit_flags &= ~DCC_TOUCHED; /* (a puppet's touch: its talk is its own console's) */
        WMIPS_ST(11);
    }
    if (s->catcher != 0 && coop_wmips_free_phase(p) && (u32)(s_w.s.F - s->seenF) >= COOP_WMIPS_GRACE) { /* (elapsed: a member's
        arrival puts the session frame back to 0, coop_sync_reset; signed, the catch waited as long as the session before) */
        coop_wmips_catch_here(m, coop_world_player(s->catcher - 1)); /* (no hands came: its snapshots say where) */
        p = coop_wmips_phase(m);
        t = m->m_talking_player;
        if (p != COOP_WMIPS_CAUGHT)
            s->catcher = 0; /* (its catcher is not here) */
    }
    if (p != COOP_WMIPS_CAUGHT || t == 0 || t == g_players[0])
        return 0;
    /* passive: its catcher's console plays its catch, here only its look */
    WMIPS_ST(12);
    m->m_anm_model.dExtFrameCtrl_c::advance();
    m->md_cc_ac_c.clear();
    if (s->mouth) {
        m->m_flags |= ACTOR_MFLAG_NOT_VISIBLE; /* (in its eater's mouth there) */
        return 1;
    }
    if (m->m_flags & ACTOR_FLAG_CARRIED)
        m->update_carried_matrix(); /* (G5: the puppet's hands) */
    else {
        m->m_angle.y = m->m_prev_angle.y;
        m->update_matrix_and_shadow();
    }
    return 1;
}
/* after its update: our player's catch out, its end out, who decides it */
extern "C" void coop_wmips_post(daMip_c *m) {
    CoopWmips *s = coop_wmips_st(m);
    u32 ph = coop_wmips_phase(m);
    CoopWid w;
    u8 arg[8], tell;
    if (!s_w.on || (w = coop_world_wid(m)) == COOP_WID_NONE) {
        s->sent = 0;
        s->phase = (u8)ph;
        s->mask = COOP_WMIPS_M_SEEN; /* (no session: whoever we meet next is new) */
        return;
    }
    MI_CpuClear8(arg, sizeof(arg));
    if (ph == COOP_WMIPS_CAUGHT && g_players[0] != 0 && m->m_talking_player == g_players[0] && !s->sent) {
        coop_world_claim(w); /* (our player's: ours to decide while it lasts) */
        arg[0] = COOP_WMIPS_EV_CAUGHT;
        arg[1] = (u8)coop_wmips_in_mouth(m);
        coop_wmips_send(w, arg);
        s->sent = 1;
        s->catcher = 0;
        WMIPS_ST(0);
        WMIPS_F(0);
    } else if (s->sent && ph != COOP_WMIPS_CAUGHT) {
        if (!coop_wmips_free_phase(ph)) { /* (released, or a glowing one's save question: released for the others) */
            arg[0] = COOP_WMIPS_EV_FREE;
            coop_wmips_put_where(m, arg + 1);
            coop_wmips_send(w, arg);
            WMIPS_ST(1);
            WMIPS_F(2);
        }
        s->sent = 0;
    } else if (s->sent && coop_world_owner(w) == COOP_AID_NONE) {
        coop_world_claim(w); /* (our catch goes on, its owner forgotten: our session merged into another, coop_world_restart) */
        WMIPS_ST(18);
    }
    tell = (u8)(s->mask & COOP_WMIPS_M_TELL);
    if ((s->mask & COOP_WMIPS_M_SEEN) && (s_w.s.mask & ~s->mask & 15) != 0)
        tell = COOP_WMIPS_M_TELL; /* (a member new to the session: its copy of it is a new one) */
    if (tell && (u32)(s_w.s.F + w) % COOP_WMIPS_CHECK == 0 && s_w.qn + 2 < COOP_WQ) { /* (the rabbits a frame apart, the queue kept) */
        if (!coop_wmips_free_phase(ph) && ph != COOP_WMIPS_CAUGHT) {
            arg[0] = COOP_WMIPS_EV_FREE; /* (released here, in a talk or at its save question: released there too, as the
                end of its catch told the others. Its decider's snapshots alone did not always reach a new copy, 26/12 4P:
                the catcher back, the rabbit nobody's, its copy new and free there, the other three released) */
            coop_wmips_put_where(m, arg + 1);
            coop_wmips_send(w, arg);
            WMIPS_ST(19);
        }
        tell = 0;
    }
    s->mask = (u8)(COOP_WMIPS_M_SEEN | tell | (s_w.s.mask & 15));
    if (coop_world_decides(m) && coop_wmips_free_phase(ph) && m->m_talking_player == 0 && !(m->m_flags & (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED)) &&
        (u32)(s_w.s.F + w) % COOP_WMIPS_CHECK == 0)
        coop_wmips_check(m, w); /* (a free one: a released one stays with a decider that saw its release) */
    s->phase = (u8)ph;
}

/* ---- the key: its reward out (coop_mips_pre, before each key's update), and in (its class's event) ---- */
#define COOP_WMIPS_KEY_GIVEN (-1) /* a copy's m_mip_unique_id once its reward came (0 from its new: a copy knows no rabbit) */
static u32 s_wmips_key_uid; /* the key whose reward went out last */
extern "C" void coop_wmips_key(dActor_c *a) {
    daObj_Mip_Key_c *k = (daObj_Mip_Key_c *)a;
    CoopWid w;
    u8 arg[8];
    if (k->m_player == 0) { /* (not taken here) */
        if (k->m_mip_unique_id == COOP_WMIPS_KEY_GIVEN && coop_world_decides(a))
            a->mark_for_destruction(); /* (WP-S 28/12) its taker's console gone in its talk, the copy ours now: it
                goes, as that talk's end (its DESPAWN) would have taken it. Before, it ran from its birth again and
                flew to our nearest player, a second key (another character's bit) and a second talk. (Never one
                taken here: its talk's end frees its taker, finish_conversation) */
        return;
    }
    if (!s_w.on || k->m_state != &s_mip_key_carried_state || !coop_world_decides(a) || a->unique_id == s_wmips_key_uid)
        return; /* (its decider's, whoever took it: our player, or a puppet, WP-S 28/12) */
    s_wmips_key_uid = a->unique_id;
    w = coop_world_wid(a);
    if (w == COOP_WID_NONE)
        return; /* (born unannounced, no copy anywhere: the save's words carry the bits, coop_flags) */
    MI_CpuClear8(arg, sizeof(arg));
    arg[0] = COOP_WMIPS_EV_KEY;
    arg[1] = (u8)k->m_key_kind;
    arg[2] = (u8)(k->m_player->create_param & 3);
    coop_wmips_send(w, arg);
    WMIPS_ST(2);
}
/* its copy's, here: the reward into our file and our minigames (as its taker's console did), the copy marked */
static void coop_wmips_key_event(dActor_c *a, const CoopWorldEv *e) {
    int kind = e->arg[1];
    if (e->arg[0] != COOP_WMIPS_EV_KEY)
        return; /* (no other event on a key's id: no STATE, never held, G5's) */
    WMIPS_ST(5);
    ((daObj_Mip_Key_c *)a)->m_mip_unique_id = COOP_WMIPS_KEY_GIVEN;
    if (kind == COOP_WMIPS_KEY_SPECIAL)
        g_save_block.file.file_flags |= COOP_WMIPS_SPECIAL_TAKEN;
    else if (kind == COOP_WMIPS_KEY_RABBIT)
        g_save_block.file.file_flags |= FILE_FLAG_RABBIT_7_KEY_TAKEN;
    else if (kind < COOP_WMIPS_KEY_RABBIT)
        collect_minigame_key(kind, e->arg[2] & 3);
}
/* (WP-S 28/12, QA's mk2box on l57lean: in 2P, the catcher's console out of the level, its key's talk open) the
   session over (coop_w_session_end): a rewarded copy goes, its reward in our file, its talk its taker's. Our hook
   (coop_mips_pre) runs in a session only (coop_sync_cull stops at !coop_native_running()): alone here, the copy ran
   from its birth again, flew to our player and gave a second key (its character's bit: 0x3), 6 s on */
static void coop_wmips_keys_end(void) {
    dActor_c *k = 0;
    while ((k = dActor_c::find_with_actor_id(PROFILE_OBJ_MIP_KEY, k)) != 0)
        if (((daObj_Mip_Key_c *)k)->m_mip_unique_id == COOP_WMIPS_KEY_GIVEN)
            k->mark_for_destruction();
}

/* ---- the closet, in the playroom's overlay (CORE-API.md §10: coop_lv50, OV058, where its own
   code is): a puppet's touch is its own console's talk, menu and minigames, never played here.
   Each frame, before the stage runs (the core's frame hook, coop_world_pkg_frame): the touches
   the last collision pass left on each closet's cylinders (dCc_c::process, the stage's last
   step), before its update reads them. Nothing const here, and no section declared here: the core
   declares every level's (coop_world.h). ---- */
extern CoopLvPkg coop_lv50_wmips;
#pragma section coop_lv50 begin
static void coop_lv50_wmips_frame(void) {
    dActor_c *a = 0;
    int j;
    WMIPS_ST(16);
    if (!s_w.on)
        return;
    while ((a = dActor_c::find_with_actor_id(PROFILE_PL_CLOSET, a)) != 0) {
        daObjCloset_c *c = (daObjCloset_c *)a;
        for (j = 0; j < COOP_WMIPS_CLOSET_CYLS; j++)
            if ((c->m_colliders[j].hit_flags & DCC_TOUCHED) && coop_wmips_puppet_id(c->m_colliders[j].other_owner)) {
                c->m_colliders[j].hit_flags &= ~DCC_TOUCHED;
                WMIPS_ST(15);
            }
    }
}
CoopLvPkg coop_lv50_wmips = {COOP_LV_MAGIC, SUBLEVEL_PLAYROOM, {0, 0, 0}, 0, coop_lv50_wmips_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv50 end
