/* coop_world.cpp's part (classes.inc): WP-Y, what Yoshi eats, lays and throws
   (lots/wpy.md; its keys: COOP_WEV_LEVEL 0x40-0x43, 0x44-0x47 free; HOOKS.md coord-bits).

   The Yoshi's console decides. Nothing is hooked: each frame, before the
   stage runs, it looks at what its Yoshi did in the last one and sends it.

   - MOUTH: an object past the tongue (MFLAG_YOSHI_MOUTH_B) goes into its
     puppet's mouth here (its own code follows its eater, hidden; the ones
     that go in only from the tongue's hit, take_into_mouth's MOUTH_A on the
     eater's console alone, in their eaten state at once), then how
     it left: spat out (its own code launches it from the puppet), else
     swallowed: gone (it died there), or alive (a crate broken till it is
     back home, a Bob-omb gone home: its own on_turn_into_egg here too).
     What a Yoshi carries in its mouth (YOSHI_EAT_CARRY: the baby penguin,
     Mips, Ukiki) is its own package's. Two Yoshis on one object within the latency: each
     console keeps it in the mouth it was in first (no mouth emptied under
     a Yoshi's own state code), and both swallow it.
   - Its eggs have no id (B's package leaves PROFILE_YOSHI_EGG to us): they
     go by their thrower and a number. LAY makes the egg behind the puppet
     (coop_eggs_lay: the meeting's own, eggs.inc); THROW sends it off at the
     puppet's hand height with its owner's target and heading, the base game's
     own flight from then on (seek_homing, seek_straight) on every console, each
     death going out as its KILL; BURST ends a copy a few frames later at most.
   - A copy pays nothing (its kind only): its coins, blue coin and silver
     star are born at its thrower's (CORE-API §2.6, §11.8), who claims its
     target and what it meets, so a kill's loot is born there too.
   - A copy that meets our player: we decide (the victim), as G7b: knocked
     back, no damage (the 1.4 rule). Our tongue on a copy drops it here only
     (its own code). */
#include "game/actors/item/yoshi_egg.h"
#include "game/stage/area_ids.h" /* (g_current_sublevel) */
#include "engine/heap/heap_core.h"

#define COOP_WPY_MOUTH 0x40 /* wid: the object, arg[1] COOP_WPY_IN, _SPIT, _GONE or _EGG */
#define COOP_WPY_LAY   0x41 /* arg[1] the egg's number, arg[2] its kind (1 round, 2 cube) */
#define COOP_WPY_THROW 0x42 /* wid: its target (COOP_WID_NONE: none), arg[1..2] as LAY's, arg[3..4] its heading */
#define COOP_WPY_BURST 0x43 /* arg[1] its number */
enum { COOP_WPY_IN, COOP_WPY_SPIT, COOP_WPY_GONE, COOP_WPY_EGG };

#define COOP_WPY_TONGUE    0x20000u /* m_flags: on the tongue (MFLAG_YOSHI_MOUTH_A) */
#define COOP_WPY_IN_MOUTH  0x40000u /* m_flags: in the mouth (MFLAG_YOSHI_MOUTH_B) */
#define COOP_WPY_FLAGS     (COOP_WPY_TONGUE | COOP_WPY_IN_MOUTH | ACTOR_FLAG_SPAT_OUT)
#define COOP_WPY_NO_DAMAGE 0x248    /* g_debug_settings: take_damage takes nothing (as G7b) */
#define COOP_WPY_SEEK      1        /* da_yegg_state_seek */
#define COOP_WPY_ROOM      0x2400   /* the actors' heap's largest block kept above this by a copy (BoB, WF, SSL, RR in 4P) */
#define COOP_WPY_DOOM      6        /* frames a copy in flight has left once its egg burst */
#define COOP_WPY_EGGS      8        /* ours (one behind, the rest in flight) and the others' copies */
#define COOP_WPY_HAND      FX32_CONST(70) /* an egg let go over its Yoshi's feet (its hand, the throw's frame 6) */
#ifndef COOP_FAR_BELOW
#define COOP_FAR_BELOW (-0x20000000) /* (coop_native/actor_fixes.inc's: y of a puppet parked below every level) */
#endif

#if COOP_STATS /* (none in a lean or release build) */
extern "C" u32 g_coop_wpy_st[16];
u32 g_coop_wpy_st[16];
#define WPYST(i) (g_coop_wpy_st[i]++)
#else
#define WPYST(i) ((void)0)
#endif
/* 0-3 MOUTH LAY THROW BURST sent; 4-7 the same played; 8 a copy met our player (no damage); 9 a copy
   burst after its egg; 10 a copy gone before its BURST; 11 no room for a copy; 13 two Yoshis on one
   object; 14 a copy made at its THROW (no LAY seen) */

extern char g_debug_settings[];
#define s_wpy_nd ((int *)(g_debug_settings + COOP_WPY_NO_DAMAGE))
extern daPly_c::MachineState st_yoshi_power;
extern "C" mHeap::Heap_t *g_game_heap;
extern "C" void coop_eggs_lay(daPly_c *p, u8 egg); /* (eggs.inc) */

typedef struct CoopWpyEgg {
    daYegg_c *e;
    u32 uid;       /* its unique_id (another: the egg is gone) */
    u8 from, num;  /* its thrower, its number */
    u8 fly;        /* 1: thrown (ours: its THROW sent) */
    u8 doom;       /* a copy: frames left to its burst (0: none) */
} CoopWpyEgg;
static struct {
    s8 lv;         /* the level the table is for */
    u8 num;        /* our last egg's number */
    u8 nd;         /* 1: no damage set for a copy's hit, till the next frame */
    u8 mask;       /* the session's members at the last frame (one gone: coop_wpy_let_go) */
    dActor_c *mouth; /* the object in our mouth, announced */
    u32 muid;
    CoopWid mwid;
    struct { dActor_c *x; u32 uid; VecFx32 at; } pm[4]; /* what we put in each puppet's mouth (let go if the session ends
                                                           or its member leaves), where it was while its puppet was not
                                                           parked (VecFx32: an FxVec3 made s_wpy an object to construct,
                                                           its ctor and dtor never called) */
    CoopWpyEgg eg[COOP_WPY_EGGS];
} s_wpy;

/* ---- helpers ---- */
static int coop_wpy_alive(const dActor_c *a, u32 uid) {
    return a != 0 && a->unique_id == uid && !a->should_be_killed && a->alive_state != 2;
}
/* (its queue: allocated by its init_resources) */
#define COOP_WPY_IS_YOSHI(p) (((p)->create_param & PLAYER_PARAM_CHAR_MASK) == 3 && (p)->m_held_obj_queue != 0)
/* what another package (or nobody) sends: a cap or power-up (WP-K), a key, a star (WP-S, WP-B1),
   what B's takes give (coins, mushrooms), what a Yoshi carries in its mouth (the baby penguin: G5,
   WP-T; Mips, Ukiki); a player (G7b) has no wid. (PROFILE_ONEUPKINOKO..PROFILE_LAST_STAR: the two
   mushrooms, Bowser's tail, fire and ring, the key, the last star; none of them another's to eat) */
static int coop_wpy_skip(dActor_c *x) {
    u32 k = x->actor_id_value;
    return x->on_yoshi_try_eat() == YOSHI_EAT_CARRY || k - PROFILE_STAR < 2 || k == PROFILE_OBJ_MARIO_CAP ||
           k - PROFILE_ONEUPKINOKO <= PROFILE_LAST_STAR - PROFILE_ONEUPKINOKO || k - PROFILE_COIN < 3 ||
           k == PROFILE_POWER_UP_ITEM || k == PROFILE_FEATHER;
}
/* x into a puppet's mouth: the objects whose own code goes into its eaten state only when the
   tongue's hit finds it on the tongue (their check_interactions, after take_into_mouth's MOUTH_A,
   which runs on the eater's console alone) go there at once, as there (after their eater, hidden,
   their collider off; spat out or swallowed from it). Without it a Scuttlebug walks on here,
   hidden, its collider on. The others follow the flags on their own (dEnemyBase_c's
   update_yoshi_eat: the Goombas, the Koopas, Bob-ombs...). Their state setters by symbol (Lakitu's is
   private), in plain arrays (an array of an unnamed struct gets an ARM destructor, brcheck) */
extern "C" char _ZN7daSpd_c9set_stateEi[], _ZN8daGmch_c9set_stateEi[], _ZN7daJgm_c9set_stateEi[],
    _ZN9daBttBk_c9set_stateEi[], _ZN9daSanbo_c12change_stateEi[];
#define COOP_WPY_EATEN 5
static const u16 s_wpy_eaten_p[COOP_WPY_EATEN] = {PROFILE_SPIDER, PROFILE_GAMAGUCHI, PROFILE_JUGEM, PROFILE_BATTA_BLOCK,
                                                  PROFILE_SANBO};
static const u8 s_wpy_eaten_s[COOP_WPY_EATEN] = {
    6, /* the Scuttlebug: STATE_EATEN */
    6, /* the Moneybag: GMCH_STATE_EATEN */
    2, /* Lakitu: STATE_YOSHI_MOUTH */
    2, /* the crazed crate: STATE_YOSHI_MOUTH */
    3  /* a Pokey's part: STATE_IN_MOUTH (let go of the rest) */
};
static void *const s_wpy_eaten_f[COOP_WPY_EATEN] = {_ZN7daSpd_c9set_stateEi, _ZN8daGmch_c9set_stateEi, _ZN7daJgm_c9set_stateEi,
                                                    _ZN9daBttBk_c9set_stateEi, _ZN9daSanbo_c12change_stateEi};
static void coop_wpy_eaten(dActor_c *x) {
    int k;
    for (k = 0; k < COOP_WPY_EATEN; k++)
        if (s_wpy_eaten_p[k] == x->actor_id_value)
            ((void (*)(dActor_c *, int))s_wpy_eaten_f[k])(x, s_wpy_eaten_s[k]);
}
/* a key's event (arg[1] b, arg[2..4] c; the core's queue takes it, its oldest out if full) */
static void coop_wpy_ev(CoopWid w, u32 key, u32 b, u32 c) {
    CoopWorldEv e;
    e.type = COOP_WEV_LEVEL;
    e.wid = w;
    e.arg[0] = (u8)key;
    e.arg[1] = (u8)b;
    e.arg[2] = (u8)c;
    coop_w_put16(e.arg + 3, c >> 8); /* (arg[5..7]: not read) */
    coop_world_send(&e);
    WPYST(key - COOP_WPY_MOUTH);
}
/* what our egg aims at or met (its uid), if shared: ours to decide from now (its loot born here) */
static CoopWid coop_wpy_claim(u32 uid) {
    CoopWid w = coop_world_wid(uid != 0 ? dActor_c::find_with_id(uid) : 0); /* (a player: none) */
    coop_world_claim(w); /* (none, or ours already: nothing) */
    return w;
}
/* egg g's line (g 0: a free one) */
static CoopWpyEgg *coop_wpy_line(const daYegg_c *g) {
    CoopWpyEgg *c;
    for (c = s_wpy.eg; c < s_wpy.eg + COOP_WPY_EGGS; c++)
        if (c->e == g && (g == 0 || c->uid == g->unique_id))
            return c;
    return 0;
}
static void coop_wpy_set(CoopWpyEgg *c, daYegg_c *g, int from, int num) {
    c->e = g;
    c->uid = g->unique_id;
    c->from = (u8)from;
    c->num = (u8)num;
    c->fly = c->doom = 0;
}
/* the puppet's queue: its owner's new egg there, as its number (its room kept in the actors' heap) */
static CoopWpyEgg *coop_wpy_lay(daPly_c *p, int from, int num, int kind) {
    CoopWpyEgg *c = coop_wpy_line(0);
    daYegg_c *g;
    if (c == 0 || g_game_heap->v_max_allocatable_size() < COOP_WPY_ROOM) {
        WPYST(11);
        return 0;
    }
    coop_eggs_lay(p, (u8)(kind != 0 ? kind : 1)); /* (spawn_egg's own: the one before it gone, unpaid) */
    if ((g = (daYegg_c *)p->m_held_obj_queue[0]) == 0)
        return 0;
    coop_wpy_set(c, g, from, num);
    return c;
}

/* ---- each frame, before the stage runs: our Yoshi's last one out, the copies here ---- */
static void coop_wpy_eggs(daPly_c *me, int aid) {
    dActor_c *x = me->m_obj_in_mouth, *o = s_wpy.mouth;
    daYegg_c *g = COOP_WPY_IS_YOSHI(me) ? (daYegg_c *)me->m_held_obj_queue[0] : 0;
    CoopWpyEgg *c;
    CoopWid w;
    if (g != 0 && coop_wpy_line(g) != 0)
        g = 0; /* (announced: g, our new egg behind us) */
    /* the mouth: out (spat out, else swallowed: gone or alive), then in */
    if (x != 0 && (!(x->m_flags & COOP_WPY_IN_MOUTH) || coop_wpy_skip(x)))
        x = 0;
    if (o != 0 && (x != o || o->unique_id != s_wpy.muid)) {
        coop_wpy_ev(s_wpy.mwid, COOP_WPY_MOUTH, /* (alive: spat out in st_yoshi_power's SPIT step or by hurt, else swallowed) */
                    !coop_wpy_alive(o, s_wpy.muid) ? COOP_WPY_GONE :
                    (u32)me->m_state == (u32)&st_yoshi_power || me->m_is_taking_damage ? COOP_WPY_SPIT : COOP_WPY_EGG, 0);
        s_wpy.mouth = 0;
    }
    if (x != 0 && s_wpy.mouth == 0 && (w = coop_world_wid(x)) != COOP_WID_NONE) {
        coop_wpy_ev(w, COOP_WPY_MOUTH, COOP_WPY_IN, 0);
        s_wpy.mouth = x;
        s_wpy.muid = x->unique_id;
        s_wpy.mwid = w;
    }
    if (g != 0 && (c = coop_wpy_line(0)) != 0) {
        coop_wpy_ev(COOP_WID_NONE, COOP_WPY_LAY, ++s_wpy.num, g->m_param_high & 3);
        coop_wpy_set(c, g, aid, s_wpy.num);
    }
    for (c = s_wpy.eg; c < s_wpy.eg + COOP_WPY_EGGS; c++) {
        if ((g = c->e) == 0)
            continue;
        if (!coop_wpy_alive(g, c->uid)) { /* (ours: out; a copy: forgotten) */
            if (c->from == aid)
                coop_wpy_ev(COOP_WID_NONE, COOP_WPY_BURST, c->num, 0);
            else if (c->fly)
                WPYST(10);
            c->e = 0;
            continue;
        }
        if (c->from == aid) { /* ours: thrown, what it meets */
            if (!c->fly && (g->m_flags & ACTOR_FLAG_THROWN)) {
                coop_wpy_ev(coop_wpy_claim(g->mTargetId), COOP_WPY_THROW, c->num,
                            (g->m_param_high & 3) | (u32)(u16)g->m_angle.y << 8);
                c->fly = 1;
            }
            if (c->fly)
                (void)coop_wpy_claim(g->md_cc_ac_c.other_owner); /* (met on its way: its death's loot born here) */
            continue;
        }
        /* a copy: it met our player in the last collision pass, we decide: its own hurt, with no
           damage taken in this frame (coop_wpy_frame puts it back at the next) */
        if (c->fly && g->md_cc_ac_c.other_owner == me->unique_id && *s_wpy_nd == 0) {
            *s_wpy_nd = 1;
            s_wpy.nd = 1;
            WPYST(8);
        }
        if (c->doom != 0 && --c->doom == 0) {
            g->burst_and_pay_out();
            c->e = 0;
            WPYST(9);
        }
    }
}

/* what aid a's puppet holds in its mouth here, let go: its swallow will not come (the session ended, or a
   left it). Where it was before its puppet was parked (COOP_FAR_BELOW): in the frame between, it followed
   its eater under the level. eggs: its copies burst too (its owner's world is its own now; its puppet's
   queue let go of the one behind it) */
static void coop_wpy_let_go(int a, int eggs) {
    dActor_c *x = s_wpy.pm[a].x;
    CoopWpyEgg *c;
    if (coop_wpy_alive(x, s_wpy.pm[a].uid) && (x->m_flags & COOP_WPY_IN_MOUTH)) {
        x->m_flags &= ~COOP_WPY_FLAGS;
        x->m_eating_player = 0;
        x->m_pos = *(const FxVec3 *)&s_wpy.pm[a].at;
        x->m_prev_pos = *(const FxVec3 *)&s_wpy.pm[a].at;
    }
    s_wpy.pm[a].x = 0;
    if (!eggs)
        return;
    for (c = s_wpy.eg; c < s_wpy.eg + COOP_WPY_EGGS; c++)
        if (c->e != 0 && c->from == a) {
            if (coop_wpy_alive(c->e, c->uid)) {
                daPly_c *p = c->e->m_player;
                if (p != 0 && COOP_WPY_IS_YOSHI(p) && p->m_held_obj_queue[0] == c->e)
                    p->m_held_obj_queue[0] = 0;
                c->e->burst_and_pay_out();
            }
            c->e = 0;
        }
}

static void coop_wpy_frame(void) {
    int a;
    u32 gone;
    if (s_wpy.nd != 0) /* (a copy's hit in the last frame took nothing) */
        *s_wpy_nd = s_wpy.nd = 0;
    if (!s_w.on || s_wpy.lv != g_current_sublevel) {
        if (s_wpy.lv == g_current_sublevel) /* (the session ended here) */
            for (a = 0; a < 4; a++)
                coop_wpy_let_go(a, 0);
        MI_CpuClear8(&s_wpy, sizeof(s_wpy)); /* (another level: its actors are gone) */
        s_wpy.lv = g_current_sublevel;
        if (!s_w.on)
            return;
    }
    for (a = 0; a < 4; a++) { /* (each puppet's mouthful: where it is, its eater not parked, nor it under the level) */
        dActor_c *x = s_wpy.pm[a].x;
        if (coop_wpy_alive(x, s_wpy.pm[a].uid) && x->m_eating_player != 0 &&
            x->m_eating_player->m_pos.y != COOP_FAR_BELOW && x->m_pos.y > COOP_FAR_BELOW / 2)
            s_wpy.pm[a].at = x->m_pos;
    }
    gone = s_wpy.mask & ~s_w.s.mask & 15; /* (members gone, the session going on: coop_w_members) */
    s_wpy.mask = s_w.s.mask;
    for (a = 0; a < 4; a++)
        if ((gone >> a) & 1)
            coop_wpy_let_go(a, 1);
    if (g_players[0] != 0)
        coop_wpy_eggs(g_players[0], s_w.s.me & 3);
}

/* ---- a member's, played here (coop_world_level_in, keys 0x40-0x47) ---- */
static void coop_wpy_level_in(const CoopWorldEv *e) {
    int from = e->from & 3, key = e->arg[0], b = e->arg[1];
    daPly_c *p = coop_world_player(from);
    dActor_c *x = coop_world_find(e->wid), *h;
    CoopWpyEgg *c;
    daYegg_c *g;
    if (key > COOP_WPY_BURST || from == (s_w.s.me & 3) || p == 0) /* (another's player: its puppet) */
        return;
    WPYST(4 + key - COOP_WPY_MOUTH);
    if (key == COOP_WPY_MOUTH) {
        if (x == 0)
            return;
        h = x->m_eating_player;
        if (h != 0 && h != p) { /* (in another Yoshi's mouth here first: it keeps it here, its own) */
            WPYST(13);
            return;
        }
        if (b == COOP_WPY_IN) {
            x->m_flags = (x->m_flags & ~COOP_WPY_FLAGS) | COOP_WPY_IN_MOUTH;
            x->m_eating_player = p;
            coop_wpy_eaten(x);
            s_wpy.pm[from].x = x;
            s_wpy.pm[from].uid = x->unique_id;
            s_wpy.pm[from].at = x->m_pos;
            return;
        }
        s_wpy.pm[from].x = 0;
        x->m_flags &= ~COOP_WPY_FLAGS;
        if (b == COOP_WPY_SPIT) {
            x->m_flags |= ACTOR_FLAG_SPAT_OUT; /* (its own code launches it from its eater, then forgets it) */
            return;
        }
        x->m_eating_player = 0;
        if (b == COOP_WPY_EGG)
            x->on_turn_into_egg(*p); /* (alive there: its own, as its eater's swallow did it) */
        else
            x->mark_for_destruction(); /* (gone there: its death bit, if any, comes as its KILL) */
        return;
    }
    if (!COOP_WPY_IS_YOSHI(p))
        return;
    for (c = s_wpy.eg; c < s_wpy.eg + COOP_WPY_EGGS; c++)
        if (c->e != 0 && c->from == from && c->num == b && coop_wpy_alive(c->e, c->uid))
            break;
    if (c == s_wpy.eg + COOP_WPY_EGGS)
        c = 0;
    if (key == COOP_WPY_BURST) {
        if (c == 0)
            return;
        if (c->fly) {
            c->doom = COOP_WPY_DOOM; /* (on its way to what its egg met: a few frames to meet it here too) */
            return;
        }
        if (p->m_held_obj_queue[0] == c->e)
            p->m_held_obj_queue[0] = 0;
        c->e->burst_and_pay_out();
        c->e = 0;
        return;
    }
    if (c == 0) { /* (LAY; a THROW with no LAY seen: made now) */
        c = coop_wpy_lay(p, from, b, e->arg[2]);
        if (key == COOP_WPY_LAY || c == 0)
            return;
        WPYST(14);
    }
    if (key != COOP_WPY_THROW || c->fly)
        return;
    g = c->e; /* (st_yoshi_power_init's, then throw_held_obj's, at once: from behind it) */
    if (p->m_held_obj_queue[0] == g)
        p->m_held_obj_queue[0] = 0;
    g->change_yegg_state(COOP_WPY_SEEK); /* (its own target here: its owner's in its place) */
    g->m_targeted_count = 0; /* (and that pick forgotten: a re-seek finding nothing would burst it at once) */
    /* off at its puppet's hand height, as its egg there: held up in the hand through the throw,
       let go at its frame 6. The puppet holds nothing (no carry matrix: update_bone_matrices), and
       from behind it, low, its sphere met the ground at its first step and burst it (G7b). Its last
       meeting with the ground there forgotten too: the held frames refresh it in the air there,
       and seek_homing bursts on it (get_result_flag1) before its first step, seek_straight on a
       wall's (is_on_wall) */
    g->m_pos.x = g->m_prev_pos.x = p->m_pos.x;
    g->m_pos.y = g->m_prev_pos.y = p->m_pos.y + COOP_WPY_HAND;
    g->m_pos.z = g->m_prev_pos.z = p->m_pos.z;
    g->m_with_mesh_clsn.m_sphere_clsn.flags = 0;
    g->mTargetId = x != 0 ? x->unique_id : 0;
    g->m_angle.y = g->m_prev_angle.y = (s16)coop_w_get16(e->arg + 3);
    g->m_flags |= ACTOR_FLAG_THROWN;
    c->fly = 1;
}
