/* coop_world.cpp's part (classes.inc includes it): G7a, the puppet as a
   player, part 1 (INVENTAIRE-1.4.md G7, AUDIT-JOUEUR.md (b)).

   1. What the world reads of a player, put on each puppet from its owner's
      truth each frame (coop_g7a_expose, from coop_puppet_behavior's held
      path). Its state and step are the core's already (session.inc's
      coop_puppet_in/out: its truth's over the stage's run, its own back
      after). Here: its power-ups and its other flags (COOP_WEV_PLY: metal, vanish,
      wings, balloon, fire, mega, under water, no control, its body cylinder
      off...), its state flags the world reads (m_state_flags' HELD_BY_MESSAGE:
      the world's own writes on it put back each frame), the form its cap gives it (CoopPuppet.ch), and
      its body cylinder as its own behavior sizes it (mega, balloon, low
      states, ground pound). Its place, angle, speeds, airborne, mouth and
      invincibility come from nols.inc already.
   2. The effect functions the world calls on the player it met or picked
      (bounce_off, set_no_control_state, start_talk, init_metal_wario...):
      on a puppet they return 0 and touch nothing, its own console decides
      (its hits come as COOP_WEV_PHIT, its object's as COOP_WEV_HIT). hurt,
      shock, burn, take_player_attack, try_swallow_player and the grabs by
      objects ask is_vulnerable first (the core's: a puppet never is);
      take_damage is cap_loss.inc's hook (its guard there). The grab token's
      own (try_grab, drop_actor...: G5) are not here. Our own calls into a
      puppet's code go through coop_g7a_pass. One owner a retail function:
      start_holding (G5's, in Thumb) and be_thrown (G7b's) are their
      rewriters', who call coop_g7a_start_holding / coop_g7a_be_thrown first.
      Each is a runtime hook (its first word a b to its own 4 words:
      coop_g7a_hook): the player's code is ov002, loaded again each stage, so
      they go in again each stage frame (coop_g7a_hooks, hooks.inc). */
#include "engine/file/shared_file_ref.h"
#include "engine/model/model_animated.h"
#include "engine/model/model_dual_anim.h"
#include "nitro/os/os_cache_ops.h"
#include "game/actors/enemy/piranha_fireball.h" /* (a burning copy's ball: coop_g7a_expose) */

extern SharedFileRef *const g_player_anim_files[196];
extern daPly_c::MachineState st_swim, st_ground_pound, st_burn_fire, st_dead_pit, st_dead_hit;
extern daPly_c::MachineState st_crouch, st_crawl, st_butt_slide, st_stomach_slide, st_dive, st_sweep_kick, st_slide_kick;

#if COOP_DEBUG /* (the lab's counters) */
u32 g_coop_g7a_st[16];
#define G7A_ST(i) (g_coop_g7a_st[i]++)
#else
#define G7A_ST(i) ((void)0)
#endif

#define COOP_G7A_GAP     8   /* frames between two of our COOP_WEV_PLY (the queue is the others' too) */
#define COOP_G7A_WGAP    2   /* the same when its water flags changed (a landing in shallow water 4 frames after a
                                jump out of it: its splash, its drops; SYNC-FX 28/12, BOT-S1's JRB 2J) */
#define COOP_G7A_WET (COOP_WPLY_UNDERWATER | COOP_WPLY_SHALLOW)
#define COOP_G7A_AGAIN 120   /* frames: ours again (one lost to a full queue) */
#define COOP_G7A_QMAX    8   /* ours waits while the queue holds this many */
#define COOP_G7A_SF PLAYER_SF_HELD_BY_MESSAGE /* m_state_flags' bits the world reads (King Bob-omb, Hoot, Mips) */
typedef char coop_g7a_sf_bit[COOP_G7A_SF == 1u << 11 ? 1 : -1]; /* (one bit: bit 0 of the word's 2nd half) */
#define COOP_G7A_NO_WATER ((s32)0x80000000) /* WATER_HEIGHT_NONE (a level's load) */
extern int g_water_height;
#define COOP_G7A_STEADY  8   /* frames a member's form byte holds before its puppet takes it (its own
                                change flickers create_param every 2 or 3 frames: player_states.cpp) */

static struct {
    u16 fl[4];          /* each aid's COOP_WPLY_* (its COOP_WEV_PLY) */
    u16 sf[4];          /* each aid's 2nd half: bit 0 its COOP_G7A_SF, 1-15 its water (g_water_height >> 17), or
                           in quicksand 0x4000 + its depth (m_sink_depth >> 15) */
    u8  flOk;           /* the aids whose came, in this level */
    u8  pass;           /* coop_g7a_pass: our own calls into a puppet's code */
    u8  sentMask;       /* the members ours last went to */
    s8  level;          /* the level flOk is of */
    u8  ch[4];          /* each aid's last form byte (CoopPuppet.ch) */
    u8  chN[4];         /* the frames it has held */
    u16 sent, sentSf;   /* ours, last sent (sentSf: the whole 2nd half) */
    s32 sentF;          /* when (0: never) */
    s32 ownF[4];        /* by slot: the frame its own code last ran (coop_g7a_free) */
} s_g7a;

/* ---- 1. what the world reads ---- */
/* COOP_WPLY_* bit k: the player's byte at s_g7a_off[k] (0: not a byte; bit 10
   is m_is_body_clsn_enabled, the other way round) */
#define G7A_OFF(m) ((u16)(u32)&((const daPly_c *)0)->m)
static const u16 s_g7a_off[13] = {
    G7A_OFF(m_is_metal), G7A_OFF(m_is_vanish), G7A_OFF(m_has_wings), G7A_OFF(m_is_balloon), G7A_OFF(m_is_fire),
    G7A_OFF(m_is_mega), G7A_OFF(m_is_underwater), G7A_OFF(m_is_in_shallow_water), G7A_OFF(m_is_no_control),
    G7A_OFF(m_is_taking_damage), G7A_OFF(m_is_body_clsn_enabled), 0, G7A_OFF(m_use_alt_body_model)
};
#define COOP_G7A_POWERS (COOP_WPLY_METAL | COOP_WPLY_BALLOON | COOP_WPLY_MEGA | COOP_WPLY_PROJ) /* (not put as bytes) */
static u16 coop_g7a_flags_of(const daPly_c *p) {
    u32 f = 0, k;
    for (k = 0; k < 13; k++)
        if (s_g7a_off[k] != 0 && ((const u8 *)p)[s_g7a_off[k]] != 0)
            f |= 1u << k;
    f |= coop_fx_flags(p); /* COOP_WPLY_PROJ, COOP_WPLY_DIZZY, COOP_WPLY_HURT(_BIG) (wbt_interface.cpp) */
    if (p->m_state == &st_dead_hit && p->m_hurt_damage != 0) /* (a blow that kills: hurt()'s stars, then st_hurt to
                    st_dead_hit in the same frame, coop_fx_flags' st_hurt never seen; its blow kept all along, 0 for
                    its other ways in: a fall, its POWER at 0 already, Bowser's landing. SYNC-FX's 201, 28/12) */
        f |= ((p->m_hurt_damage & HURT_KIND_BIG) | 1) * COOP_WPLY_HURT; /* (HURT_BIG: 2 * HURT, HURT_KIND_BIG 2) */
    return (u16)(f ^ COOP_WPLY_NO_BODY);
}
/* each frame (classes.inc's coop_world_pkg_frame, after the core's): ours
   out when it changed, to a new member, and again now and then */
extern "C" void coop_g7a_frame(void) {
    const daPly_c *me = g_players[0];
    u8 others;
    u16 fl, sf;
    u32 w;
    if (!s_w.on || me == 0) {
        s_g7a.sentMask = 0;
        s_g7a.flOk = 0;
        return;
    }
    if (s_g7a.level != s_w.s.level) { /* (a new level: theirs come again) */
        s_g7a.level = s_w.s.level;
        s_g7a.flOk = 0;
        s_g7a.sentMask = 0;
    }
    others = (u8)(s_w.s.mask & ~(1u << (s_w.s.me & 3)));
    s_g7a.flOk &= others;
    s_g7a.sentMask &= others; /* (one gone: ours again when it is back) */
    if (others == 0) {
        s_g7a.sentMask = 0;
        return;
    }
    fl = coop_g7a_flags_of(me);
    w = (u32)g_water_height >> 17; /* (our water: the world's before the stage runs, our player's, kept deep down where
        probe_surfaces finds none above it; 32 units low at most, WATER_HEIGHT_NONE as itself. SYNC-FX's cause 3: a
        copy's under water, none found) */
    if (me->m_sink_depth != 0) /* (in quicksand, on its ground or jumping out: our water none of its business then) */
        w = ((u32)COOP_G7A_NO_WATER >> 17) + ((u32)me->m_sink_depth >> 15); /* (its depth instead, 8 units a step,
            0x4000-0x7bff never a water's (-524 288 to -32 800). update_quicksand puts it, st_dead_pit_main sinks
            it, a jump out of it lifts it, none of them run on a copy (its death's own pace there: coop_g7a_expose),
            and update_player_matrices draws the model that deep under m_pos: our copy stood on SSL's and the
            pyramid's sands, ours sunk to 60 in a medium one, to 160 in a deep one, 180 and on as it died there
            (SYNC-FX 28/12). Not only with no water: g_water_height keeps the last one probe_surfaces found) */
    sf = (u16)((u32)me->m_state_flags << 20 >> 31 | w << 1); /* (its COOP_G7A_SF, bit 11 (coop_g7a_sf_bit), not its
        own code's: they change every few frames) */
    if ((u32)(s_w.s.F - s_g7a.sentF) < ((fl ^ s_g7a.sent) & COOP_G7A_WET ? COOP_G7A_WGAP : COOP_G7A_GAP) ||
        s_w.qn >= COOP_G7A_QMAX)
        return; /* (u32: a new session's frames start again) */
    if (fl != s_g7a.sent || sf != s_g7a.sentSf || (others & ~s_g7a.sentMask) != 0 ||
        (u32)(s_w.s.F - s_g7a.sentF) >= COOP_G7A_AGAIN) { /* (again: one lost to a full queue, a zero too) */
        CoopWorldEv e;
        int k;
        e.type = COOP_WEV_PLY;
        e.from = 0;
        e.wid = COOP_WID_NONE;
        for (k = 0; k < 8; k++)
            e.arg[k] = 0;
        coop_w_put16(e.arg, fl);
        coop_w_put16(e.arg + 2, sf);
        if (coop_world_send(&e)) {
            s_g7a.sent = fl;
            s_g7a.sentSf = sf;
            s_g7a.sentF = s_w.s.F;
            s_g7a.sentMask = others;
            G7A_ST(3);
        }
    }
}
/* a member's (coop_w_play's default, HOOKS.md g7b-play) */
extern "C" void coop_g7a_play(const CoopWorldEv *e) {
    int a = e->from & 3;
    if (e->type != COOP_WEV_PLY || a == (s_w.s.me & 3))
        return;
    s_g7a.fl[a] = (u16)coop_w_get16(e->arg);
    s_g7a.sf[a] = (u16)coop_w_get16(e->arg + 2);
    s_g7a.flOk |= (u8)(1u << a);
    G7A_ST(4);
}

/* its power-ups as its owner has them (wbt_state.cpp's coop_powers_in, v1.0):
   no local end, no local blink (its owner's flags end them) */
static void coop_g7a_powers(daPly_c *p, u16 w) {
    u32 v = p->create_param & PLAYER_PARAM_CHAR_MASK;
    int on = (w & COOP_WPLY_METAL) != 0;
    /* metal: the animation handed between the two models, as init_metal_wario/end_metal do */
    if (v >= 4 || p->m_models.m_body_models[4] == 0 || p->m_models.m_body_models[v] == 0)
        on = 0;
    else if (on != (p->m_is_metal != 0)) {
        u32 to = on ? 4 : v;
        p->m_models.m_body_models[to]->copy_state_from(*p->m_models.m_body_models[on ? v : 4],
            (char *)g_player_anim_files[p->m_char_file_base + v]->file_ptr, 0);
    }
    p->m_is_metal = (u8)on;
    {   /* balloon: its model, its float anim and height, as st_balloon_init */
        extern int g_b_mario_start_animation_file[];
        on = (w & COOP_WPLY_BALLOON) != 0;
        if (on && !p->m_is_balloon) {
            p->m_models.m_anm_model1.set_anim((BCAFile *)((void *)g_b_mario_start_animation_file[1]), ANIM_PLAY_ONCE, FX32_ONE, 0);
            p->m_models.m_anm_model1.curr_frame = 0;
        }
        if (on) {
            p->m_models.m_anm_model1.advance();
            p->m_model_offset_y = FX32_CONST(100);
            p->m_balloon_timer = 256;
        } else if (p->m_is_balloon)
            p->m_model_offset_y = 0;
        p->m_is_balloon = (u8)on;
    }
    on = (w & COOP_WPLY_MEGA) != 0;
    if (on != (p->m_is_mega != 0)) { /* (its growth anim is its owner's: the size at once) */
        p->m_scale.x = p->m_scale.y = p->m_scale.z = on ? FX32_CONST(3) : FX32_ONE;
        p->m_is_mega = (u8)on;
        G7A_ST(9);
    }
    p->m_powerup_timer = (w & (COOP_WPLY_METAL | COOP_WPLY_VANISH | COOP_WPLY_WINGS)) ? 256 : 0;
}
/* the low states (behavior: 90 high, not 150) */
static int coop_g7a_low(u32 st) {
    return st == (u32)&st_crouch || st == (u32)&st_crawl || st == (u32)&st_butt_slide || st == (u32)&st_stomach_slide ||
           st == (u32)&st_dive || st == (u32)&st_sweep_kick || st == (u32)&st_slide_kick;
}
/* coop_puppet_behavior's held path, each frame, after its animation and before
   its body cylinder goes in: st its truth's state. Its flags back (its owner's
   COOP_WPLY_*, none yet: what its state says): coop_fx_echo's dizzy stars */
extern "C" u32 coop_g7a_expose(daPly_c *p, int aid, u32 st) {
    int a = aid & 3, ch;
    s32 *sk = &p->m_sink_depth; /* (its owner's quicksand's depth: below) */
    u16 fl;
    G7A_ST(0);
    /* the form its cap gives it: its owner's, once it holds (CoopPuppet.ch is
       its form between frames, which flickers while it changes there), at
       once here and quiet (players.inc's coop_cap_change_now: each step's
       timer zero, each step in one call) */
    ch = coop_world_char_of(a);
    if (ch >= 0 && (u8)ch != s_g7a.ch[a]) {
        s_g7a.ch[a] = (u8)ch;
        s_g7a.chN[a] = 0;
    } else if (s_g7a.chN[a] < COOP_G7A_STEADY)
        s_g7a.chN[a]++;
    if (ch >= 0 && s_g7a.chN[a] >= COOP_G7A_STEADY && (u32)(ch & 3) != (p->create_param & 3) && p->m_cap_flags == 0) {
        int k;
        s_g7a.pass++;
        p->set_new_hat_character((u32)(ch & 3), 0, 1);
        for (k = 0; k < 8 && (p->m_cap_flags & 7) != 0; k++) {
            p->m_cap_timer = 0;
            p->update_character_change();
        }
        p->m_cap_palette_blend = 0;
        s_g7a.pass--;
        G7A_ST(8);
    }
    fl = 0; /* (none yet: what its state says) */
    *sk = st == (u32)&st_dead_pit && p->m_char_file_base >> 2 == PLAYER_ANIM_FALL_SAND ? ((*sk >> 12) + 7) << 12 : 0;
        /* (none yet, its owner's word below. Its owner swallowed by the sand, die(3)'s animation: 7 deeper each frame
            there, st_dead_pit_main's step 3, from 1 in a deadly sand (update_quicksand's surface 9). Our words, 8
            frames apart and late, never caught it: its copy stood on the sand as Luigi sank to 51 in SSL (QA's sink2,
            l57 28/12). Its death's pace here, its owner's word where deeper) */
    if ((s_g7a.flOk >> a) & 1) {
        u32 w = (u32)s_g7a.sf[a] >> 1;
        fl = s_g7a.fl[a];
        p->m_state_flags = (u16)((p->m_state_flags & ~COOP_G7A_SF) | (s_g7a.sf[a] & 1) << 11);
        if ((w >> 10) - 16 < 15) { /* (0x4000-0x7bff: none, or its quicksand's depth, coop_g7a_frame's) */
            s32 z = (s32)(w << 18 >> 3); /* (its owner's, 8 units less at most: its model and shadow that deep,
                update_player_matrices) */
            if (z > *sk)
                *sk = z;
        } else if (g_water_height == COOP_G7A_NO_WATER) /* (its slot's here, coop_water_height_in's: none found, its
            probe looks 300 above it. Deep down from the start (the aquarium), a late arrival, a fast dive: its
            owner's, till coop_echo_probe finds the surface) */
            g_water_height = (s32)(w << 17);
    }
    if (st == (u32)&st_swim) /* (its owner's m_is_underwater is 1 there, st_swim_init's till st_swim_main's way out;
                                its word may come a frame after its state: in swim, not under water, never) */
        fl |= COOP_WPLY_UNDERWATER;
    else if (st == (u32)&st_burn_fire) { /* (its owner burning: a Fly Guy's ball that met it there went out, burnt
            or not, daFPknBall_c::behavior's. Its copy here burns no puppet: the nearest goes out as it comes by, at its
            own end's poof. Its variant 1 only, the Fly Guy's (w_g7a_foes.inc: coop_g7a_heyho_shot); 0 and 4 drop
            something at that end) */
        daFPknBall_c *b = (daFPknBall_c *)p->closest_with_actor_id(PROFILE_FPAKUN_BALL);
        if (b != 0 && b->m_variant == 1 && vec3_dist(&b->m_pos, &p->m_pos) < FX32_CONST(150))
            b->m_max_distance = 0;
    }
    coop_g7a_powers(p, fl);
    {
        u32 g = fl ^ COOP_WPLY_NO_BODY, k;
        for (k = 0; k < 13; k++)
            if (s_g7a_off[k] != 0 && !((COOP_G7A_POWERS >> k) & 1))
                ((u8 *)p)[s_g7a_off[k]] = (u8)((g >> k) & 1);
    }
    {   /* its body cylinder, as its behavior sizes it */
        dCc_c *c = &p->md_cc_ac_pos_c;
        s32 sc = (fl & COOP_WPLY_MEGA) ? FX32_CONST(3) : (fl & COOP_WPLY_BALLOON) ? FX32_CONST(1.25) : FX32_ONE;
        c->radius = sc * 0x28;
        c->height = (coop_g7a_low(st) ? 0x5a : 0x96) * sc;
        c->flags &= ~(DCC_MEGA_CHARACTER | DCC_GROUND_POUND | DCC_CHAR_PROJECTILE);
        if (fl & COOP_WPLY_MEGA)
            c->flags |= DCC_MEGA_CHARACTER;
        if (st == (u32)&st_ground_pound)
            c->flags |= DCC_GROUND_POUND;
        if (fl & COOP_WPLY_PROJ)
            c->flags |= DCC_CHAR_PROJECTILE;
    }
    return fl;
}
/* its own code runs (coop_puppet_behavior's return 0: a cutscene's player,
   VS, no co-op): its own calls go through this frame */
extern "C" int coop_g7a_free(daPly_c *p) {
    if (p != 0)
        s_g7a.ownF[p->m_player_no & 3] = s_w.s.F;
    return 0;
}
/* coop_sync_spawn: its copy set anew, the spawn's own calls go through */
extern "C" void coop_g7a_spawned(int slot) {
    daPly_c *p = (u32)slot < 4 ? g_players[slot] : 0;
    if (p != 0)
        coop_g7a_free(p);
}
extern "C" void coop_g7a_pass(int on) {
    if (on)
        s_g7a.pass++;
    else if (s_g7a.pass != 0)
        s_g7a.pass--;
}
/* 1: what the world calls on p does nothing here (a member's puppet, its own code not running) */
extern "C" int coop_g7a_guarded(const daPly_c *p) {
    int a, sl;
    if (!s_w.on || p == 0 || p == g_players[0] || s_g7a.pass != 0)
        return 0;
    a = coop_world_aid_of((const dActor_c *)p);
    if (a < 0 || a == (s_w.s.me & 3))
        return 0;
    sl = s_w.s.slot[a];
    return sl < 4 && s_g7a.ownF[sl] != s_w.s.F;
}

/* ---- 2. the guards ---- */
/* the player's (ov002) and dActor_c::give_player_coins (arm9: its player in r1) */
extern "C" char _ZN7daPly_c12change_stateERNS_12MachineStateE[], _ZN7daPly_c4healEi[], _ZN7daPly_c10bounce_offEi[],
    _ZN7daPly_c11spin_bounceEi[], _ZN7daPly_c9blow_awayEs[], _ZN7daPly_c16crush_from_aboveEj[],
    _ZN7daPly_c13enter_tornadoEP8dActor_c[], _ZN7daPly_c3dieEi[], _ZN7daPly_c18jump_into_boo_cageER6FxVec3[],
    _ZN7daPly_c8grab_owlEP8dActor_cP6FxVec3[], _ZN7daPly_c14eaten_by_yoshiEPS_[], _ZN7daPly_c20set_no_control_stateEhih[],
    _ZN7daPly_c11start_climbEP5dCc_c[], _ZN7daPly_c10start_talkER7fBase_cb[],
    _ZN7daPly_c22try_enter_cannon_stateEv[], _ZN7daPly_c19try_enter_star_doorER6FxVec3s[], _ZN7daPly_c14can_enter_doorEh[],
    _ZN7daPly_c18init_wing_feathersEb[], _ZN7daPly_c16init_metal_warioEv[], _ZN7daPly_c17init_vanish_luigiEv[],
    _ZN7daPly_c18init_balloon_marioEv[], _ZN7daPly_c15init_fire_yoshiEv[], _ZN7daPly_c9init_megaEv[],
    _ZN7daPly_c19turn_into_yoshi_eggEv[], _ZN7daPly_c20try_grabbed_by_warioEPS_i[], _ZN7daPly_c10grabbed_byEP8dActor_c[],
    _ZN7daPly_c19inc_mega_kill_countEv[], _ZN7daPly_c23register_egg_coin_countEjbb[],
    _ZN7daPly_c17bounce_off_playerEv[], _ZN7daPly_c11be_spit_outEv[], _ZN7daPly_c18try_fall_off_climbEv[],
    _ZN7daPly_c16start_shell_rideEP7daShl_c[], _ZN8dActor_c17give_player_coinsER7daPly_chj[];
#define COOP_G7A_HOOKS 35
/* (12 and 27 are 0: their rewriters', COOP_G7A_K_HOLD and COOP_G7A_K_THROWN below; no comment in the
   table: the integrator's patch.py reads every name in it as a hooked function) */
static char *const s_g7a_fn[COOP_G7A_HOOKS] = {
    _ZN7daPly_c12change_stateERNS_12MachineStateE, _ZN7daPly_c4healEi, _ZN7daPly_c10bounce_offEi,
    _ZN7daPly_c11spin_bounceEi, _ZN7daPly_c9blow_awayEs, _ZN7daPly_c16crush_from_aboveEj,
    _ZN7daPly_c13enter_tornadoEP8dActor_c, _ZN7daPly_c3dieEi, _ZN7daPly_c18jump_into_boo_cageER6FxVec3,
    _ZN7daPly_c8grab_owlEP8dActor_cP6FxVec3, _ZN7daPly_c14eaten_by_yoshiEPS_, _ZN7daPly_c20set_no_control_stateEhih,
    0, _ZN7daPly_c11start_climbEP5dCc_c, _ZN7daPly_c10start_talkER7fBase_cb,
    _ZN7daPly_c22try_enter_cannon_stateEv, _ZN7daPly_c19try_enter_star_doorER6FxVec3s, _ZN7daPly_c14can_enter_doorEh,
    _ZN7daPly_c18init_wing_feathersEb, _ZN7daPly_c16init_metal_warioEv, _ZN7daPly_c17init_vanish_luigiEv,
    _ZN7daPly_c18init_balloon_marioEv, _ZN7daPly_c15init_fire_yoshiEv, _ZN7daPly_c9init_megaEv,
    _ZN7daPly_c19turn_into_yoshi_eggEv, _ZN7daPly_c20try_grabbed_by_warioEPS_i, _ZN7daPly_c10grabbed_byEP8dActor_c,
    0, _ZN7daPly_c19inc_mega_kill_countEv, _ZN7daPly_c23register_egg_coin_countEjbb,
    _ZN7daPly_c17bounce_off_playerEv, _ZN7daPly_c11be_spit_outEv, _ZN7daPly_c18try_fall_off_climbEv,
    _ZN7daPly_c16start_shell_rideEP7daShl_c, _ZN8dActor_c17give_player_coinsER7daPly_chj
};
#define COOP_G7A_R1 (COOP_G7A_HOOKS - 1) /* (give_player_coins: its player in r1, the others' in r0) */
/* one owner a retail function: the ones another package rewrites are not hooked here (a b over its
   first word would break its code); their owner calls the guard first (coop_g7a_start_holding: G5's
   Thumb start_holding, coop_g7a_be_thrown: G7b's be_thrown). Their places kept (the lab's counters) */
#define COOP_G7A_K_HOLD 12
#define COOP_G7A_K_THROWN 27
/* each one's code (4 words, written at its hook, whose first word becomes a b
   to it): mov r12, #k; b coop_g7a_common; its first word; b its second
   (coop_g7a_route's way on) */
#define COOP_G7A_T 4
static u32 s_g7a_t[COOP_G7A_HOOKS][COOP_G7A_T];
#if COOP_DEBUG
u8 g_coop_g7a_hk[COOP_G7A_HOOKS];   /* (lab) each one's: 1 in, 2 refused (its first word pc-relative), 3 another's hook there */
u16 g_coop_g7a_blk[COOP_G7A_HOOKS]; /* (lab) calls refused, by hook */
#define G7A_HK(k, v) (g_coop_g7a_hk[k] = (v))
#else
#define G7A_HK(k, v) ((void)0)
#endif
#define COOP_ARM_MOV_R12 0xe3a0c000u /* mov r12, #imm8 */

/* 1: the call k on p is refused here (it returns 0 and touches nothing) */
static int coop_g7a_refuse(const daPly_c *p, u32 k) {
    if (!coop_g7a_guarded(p))
        return 0;
#if COOP_DEBUG
    g_coop_g7a_blk[k]++;
#endif
    G7A_ST(5);
    return 1;
}
extern "C" int coop_g7a_start_holding(const daPly_c *p) {
    return coop_g7a_refuse(p, COOP_G7A_K_HOLD);
}
extern "C" int coop_g7a_be_thrown(const daPly_c *p) {
    return coop_g7a_refuse(p, COOP_G7A_K_THROWN);
}
/* (the hooks' way in, its C part in Thumb: coop_g7a_common's bl becomes a BLX) */
extern "C" u32 coop_g7a_route(const u32 *regs, u32 k) {
    if (k >= COOP_G7A_HOOKS || coop_g7a_refuse((const daPly_c *)regs[k == COOP_G7A_R1 ? 1 : 0], k))
        return 0;
    return (u32)&s_g7a_t[k][2];
}
#pragma thumb off /* (the hooks' way in: ARM) */
/* every hook's: its arguments kept, coop_g7a_route asked; 0: return 0, else on there */
extern "C" asm void coop_g7a_common(void) {
    stmdb   sp!, {r0, r1, r2, r3, r12, lr}
    mov     r0, sp
    mov     r1, r12
    bl      coop_g7a_route
    str     r0, [sp, #16]
    ldmia   sp!, {r0, r1, r2, r3, r12, lr}
    cmp     r12, #0
    moveq   r0, #0
    bxeq    lr
    bx      r12
}
#pragma thumb on

/* an ARM word that runs the same from elsewhere (not pc-relative): no b/bl/blx,
   no load, store or data op on pc */
static int coop_g7a_movable(u32 w) {
    u32 op = (w >> 25) & 7, rn = (w >> 16) & 15, rd = (w >> 12) & 15;
    if ((w >> 28) == 15 || op == 5)
        return 0; /* blx, b, bl */
    if (op >= 2 && op <= 4 && rn == 15)
        return 0; /* ldr/str/ldm/stm on pc */
    if (op <= 1 && (rn == 15 || rd == 15 || (op == 0 && (w & 15) == 15)))
        return 0; /* a data op (bx too) reading or writing pc */
    return 1;
}
static u32 coop_g7a_b(const volatile void *from, const void *to) {
    return COOP_ARM_B | ((((u32)to - ((u32)from + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
}
static void coop_g7a_hook(int k) {
    volatile u32 *f = (volatile u32 *)(void *)s_g7a_fn[k];
    u32 *t = s_g7a_t[k], b, w;
    if (f == 0) {
        G7A_HK(k, 4); /* (its owner's: it calls the guard) */
        return;
    }
    b = coop_g7a_b(f, t);
    w = f[0];
    if (w == b)
        return;
    if (w == COOP_ARM_LDR_PC_NEXT || (w & 0x0e000000u) == 0x0a000000u) {
        G7A_HK(k, 3); /* (someone else's hook, or a b: left as it is) */
        return;
    }
    if (!coop_g7a_movable(w)) {
        G7A_HK(k, 2);
        return;
    }
    t[0] = COOP_ARM_MOV_R12 | (u32)k;
    t[1] = coop_g7a_b(&t[1], (const void *)&coop_g7a_common);
    t[2] = w;
    t[3] = coop_g7a_b(&t[3], (const void *)(f + 1));
    DC_FlushRange(t, sizeof(s_g7a_t[0]));
    IC_InvalidateRange(t, sizeof(s_g7a_t[0]));
    f[0] = b;
    DC_FlushRange((const void *)f, 4);
    IC_InvalidateRange((void *)f, 4);
    G7A_HK(k, 1);
    G7A_ST(6);
}
/* each stage frame (hooks.inc, coop_cap_player_hooks): in again where the overlay came back */
extern "C" void coop_g7a_hooks(void) {
    int k;
    for (k = 0; k < COOP_G7A_HOOKS; k++)
        coop_g7a_hook(k);
}
