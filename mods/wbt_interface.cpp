/* sm64ds-coop: the retail WBT public API, never used by the co-op link
   (only the retail WFS code called it): stubbed, its space hosts the
   particle sync. */
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "coop.h"
#include "coop_world.h"
#include "engine/particle/particle_engine.h"
#include "nitro/hw/memory_map.h"
#include "engine/math/matrix_stack.h"
#include "engine/model/model_dual_anim.h"
#include "engine/particle/particle_effect_ids.h"
#include "engine/math/vector3.h"
#include "nitro/fx/fx_vector.h"
#include "nitro/fx/fx_trigonometry.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "engine/collision/terrain_query_ground.h" /* (coop_echo_probe: its floor and water probes) */
#include "engine/collision/surface_params.h"
#include "engine/math/calc.h"
extern "C" char _ZN5g_oam14g_mm_cap_iconsE[], _ZN5g_oam17g_mm_vs_cap_iconsE[];
#define coop_minimap_cap_icons _ZN5g_oam14g_mm_cap_iconsE
#define coop_minimap_vs_cap_icons _ZN5g_oam17g_mm_vs_cap_iconsE
extern "C" {
int sLastServedAid = -1;
int sOwnAid = -1;
/* The retail range's bss: +0..+0x86c was the WBT work (now only the Yoshi life icon's
   row, +0 and +0x20); +0x86c.. holds live retail labels the full build places inside this
   object (CTRDGi_Work, the C runtime's __cs / atexit / s_signal_handlers, the destructor chain):
   it keeps its 0xf60 */
u8 sWbtBssTail[3936] __attribute__((aligned(4)));
}

extern "C" daPly_c *g_players[];
extern "C" unsigned char g_game_mode;
#if COOP_NATIVE /* coop_native() whenever active: the old state streaming never runs */
static inline int coop_on(void) { return 0; }
#else
static inline int coop_on(void) { return coop_is_active() && g_game_mode != 1 && !coop_native(); }
#endif

#if COOP_NOLS /* (a session sends no CoopFx: the calls below only start the effect here) */
static inline void coop_particle_note(u32, u32, fx32, fx32, fx32, const Vector316f *, int = 0) {}
#else
/* sm64ds-coop: the particles our player's code starts go to the other
   console too (d_a_ply_methods calls these instead of Particle::EffectSystem's). */
static CoopPlayerState *coop_local_stats(void) {
    CoopFx *fx = coop_local_fx();
    return fx ? (CoopPlayerState *)((u8 *)fx - 28) : 0;
}

static void coop_particle_note(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d, int kind = 0) {
    CoopSync *sy;
    CoopPlayerState *st;
    CoopParticle *c;
    daPly_c *me = g_players[0];
    int k;
    if (!coop_on() || me == 0 || (st = coop_local_stats()) == 0)
        return;
    sy = coop_get_sync();
    if (sy->cur != (dActor_c *)me)
        return; /* not our player's own update (the puppet's, or another actor) */
    pid &= COOP_PTCL_ID_MASK;
    if (uid == U32_MAX) { /* new_simple */
        uid = 0;
        pid |= COOP_PTCL_SIMPLE;
    }
    if (d != 0)
        pid |= COOP_PTCL_DIR;
    if (uid != 0) { /* a kept emitter: state, every frame */
        for (k = 0; k < 3 && ((st->em[k].pid & COOP_PTCL_ID_MASK) != (pid & COOP_PTCL_ID_MASK) || st->em[k].kind != kind); k++)
            ;
        if (k == 3)
            for (k = 0; k < 3 && st->em[k].pid != 0; k++)
                ;
        if (k == 3)
            k = 0;
        c = &st->em[k];
        sy->emF[k] = sy->logFrame;
    } else {
        c = &st->one[st->ptSeq % 3];
        st->ptSeq++;
    }
    c->pid = (u16)pid;
    c->kind = (u16)kind;
    c->o[0] = (s16)((x - me->m_pos.x) >> 12);
    c->o[1] = (s16)((y - me->m_pos.y) >> 12);
    c->o[2] = (s16)((z - me->m_pos.z) >> 12);
    c->d[0] = d ? d->x : 0;
    c->d[1] = d ? d->y : 0;
    c->d[2] = d ? d->z : 0;
}
#endif

#if !(COOP_NATIVE && COOP_OPT_NATIVE_DIRECT) /* (COOP_OPT_NATIVE_DIRECT: player_states.cpp and game_actor.cpp
   call the retail ones, these are never called: their place went to coop_fx_echo) */
/* the running/sliding/landing dust: its own helpers, ids 0x3ffe / 0x3ffd */
extern "C++" void coop_dust_at(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, COOP_PTCL_RUN_DUST, x, y, z, 0);
    ParticleFx::running_sliding_dust_at(x, y, z);
}

extern "C++" void coop_mega_dust_at(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, COOP_PTCL_LAND_DUST, x, y, z, 0);
    ParticleFx::mega_running_sliding_dust_at(x, y, z);
}

#define COOP_WATER(N, K) \
extern "C++" u32 coop_##N(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d) { \
    coop_particle_note(uid ? uid : 0, pid, x, y, z, d, K); \
    return ParticleFx::EffectSystem::N(uid, pid, x, y, z, d); \
}
COOP_WATER(new_fit_water, 1)
COOP_WATER(new_check_water_ripple, 2)
COOP_WATER(new_fit_water_raised, 3)
COOP_WATER(new_check_water, 4)
extern "C++" u32 coop_new_splash(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, 1, x, y, z, 0, 5);
    return ParticleFx::EffectSystem::new_splash(x, y, z);
}
extern "C++" void coop_new_big_splash(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, 1, x, y, z, 0, 6);
    ParticleFx::EffectSystem::new_big_splash(x, y, z);
}
#endif

#if !(COOP_NATIVE && COOP_OPT_NATIVE_DIRECT)
#pragma thumb on
extern "C++" u32 coop_new_bubble(const FxVec3 &v) {
    coop_particle_note(1, 1, v.x, v.y, v.z, 0, 7); /* kept: the ring stays free for the splashes */
    return ParticleFx::EffectSystem::new_bubble(v.x, v.y, v.z);
}
#pragma thumb off
#else
/* sm64ds-coop (1.4): ours marked for our copies elsewhere, after the effect (coop_native's coop_fx_mark: s_fxev,
   coop_sync_take, COOP_FXEV_*), a copy's by its owner's word (coop_fx_echo, coop_echo_state_fx): hurt()'s stars (the
   first of its two, HURT_ONE_A for a damage of 1, HURT_A for more; a copy's own is never hurt, is_vulnerable),
   check_water_entry's splash, spawn_water_splash's big one (not a copy's echo's: s_echo) and try_enter_wind_carry's
   flow. In Thumb: player_states.cpp's calls by BLX, no veneer; none of them looks at what the effect gives back.
   BOT-NAV's l64, in COTMC 1, the Goomboss 2, JRB 7 2P and THI 3 4P: stars, a dive and its trail at the owner's
   console alone, a splash and a flow at a copy's alone. The echoes' ways before, each able to lose them or make one:
   G7a's word for the stars (8 frames apart at most, behind the world's queue: a st_hurt cut short, into the water,
   never told), its shallow water's (late) against its own air for the splash, its st_swim taken again for the dive
   (its way out of the water by G7a, late), its floor's type for the flow (kept in a frame with no ground step,
   behavior's update_event) */
extern "C" void coop_fx_mark(u32 bits);
#pragma thumb on
extern "C++" void coop_hurt_mine(u32 pid, fx32 x, fx32 y, fx32 z) {
    ParticleFx::EffectSystem::new_simple(pid, x, y, z);
    coop_fx_mark(pid << 30 >> 26); /* (its 2 low bits: HURT_A's 1, COOP_FXEV_HURT; HURT_ONE_A's 3, COOP_FXEV_HURT1 too) */
}
extern "C++" void coop_splash_mine(fx32 x, fx32 y, fx32 z) {
    ParticleFx::EffectSystem::new_splash(x, y, z);
    coop_fx_mark(COOP_FXEV_SPLASH);
}
extern "C++" void coop_dive_mine(fx32 x, fx32 y, fx32 z) {
    ParticleFx::EffectSystem::new_big_splash(x, y, z);
    coop_fx_mark(COOP_FXEV_DIVE);
}
extern "C" void _ZN7daPly_c27spawn_current_flow_particleE10Vector316f(daPly_c *p, u32 xy, u32 z);
extern "C" void coop_flow_mine(daPly_c *p, u32 xy, u32 z) { /* (its Vector316f by value: in r1 and r2) */
    _ZN7daPly_c27spawn_current_flow_particleE10Vector316f(p, xy, z);
    coop_fx_mark(COOP_FXEV_FLOW);
}
#pragma thumb off
#endif

#if !COOP_NOLS
static u32 coop_particle_start(int kind, u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d) {
    switch (kind) {
    case 1: return ParticleFx::EffectSystem::new_fit_water(uid, pid, x, y, z, d);
    case 2: return ParticleFx::EffectSystem::new_check_water_ripple(uid, pid, x, y, z, d);
    case 3: return ParticleFx::EffectSystem::new_fit_water_raised(uid, pid, x, y, z, d);
    case 4: return ParticleFx::EffectSystem::new_check_water(uid, pid, x, y, z, d);
    case 5: return ParticleFx::EffectSystem::new_splash(x, y, z);
    case 6: ParticleFx::EffectSystem::new_big_splash(x, y, z); return 0;
    case 7: return ParticleFx::EffectSystem::new_bubble(x, y, z);
    }
    return (u32)ParticleFx::EffectSystem::New(uid, pid, x, y, z, d, 0);
}
#endif

#if !(COOP_NATIVE && COOP_OPT_NATIVE_DIRECT)
extern "C++" void *coop_particle_simple(u32 pid, fx32 x, fx32 y, fx32 z) {
    coop_particle_note(U32_MAX, pid, x, y, z, 0);
    return ParticleFx::EffectSystem::new_simple(pid, x, y, z);
}

extern "C++" int coop_particle_new(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d,
                              dPa_c::level_c::callback_c *cb) {
    coop_particle_note(uid, pid, x, y, z, d);
    return ParticleFx::EffectSystem::New(uid, pid, x, y, z, d, cb);
}
#endif

#if COOP_NOLS /* (a session: coop_particle_note keeps none, coop_on() is 0 under COOP_NATIVE) */
void coop_particle_out(void) {}
#else
/* each frame: drop the emitters our player no longer keeps */
void coop_particle_out(void) {
    CoopSync *sy = coop_get_sync();
    CoopPlayerState *st = coop_local_stats();
    int k;
    if (st == 0)
        return;
    for (k = 0; k < 3; k++)
        if ((u16)(sy->logFrame - sy->emF[k]) > 1)
            st->em[k].pid = 0;
}
#endif

#if COOP_NOLS
/* (a session sends no CoopFx: coop_powers_in's caller, the old puppet path, never runs) */
void coop_particle_in(daPly_c *, const CoopFx *) {}

/* sm64ds-coop (1.4): a copy's own effects, started on each console from what its truth
   shows, each frame (coop_puppet_behavior's held path, after coop_g7a_expose has put its
   owner's shallow water and mega on it). Its own code starts none of them while it is
   held, and a session sends no effect. Its landing puff (spawn_mega_landing_puff:
   st_land_init, st_hurt's first frame on the ground, st_thrown's slide; st_walk, a butt or
   belly slide after an air state when its one st_land frame was not seen, and a jump kick's landing), its dust
   as it brakes, turns round or slides, down a wall too (spawn_ground_dust; their slip sound its owner's own,
   nols.inc's coop_nols_snd: x179), its dizzy stars (update_dizzy_stars' PTCL_DIZZY_STARS, not its GRABBABLE:
   st_dizzy_stars, and st_hurt's phase 2 from its owner's COOP_WPLY_DIZZY), its ground pound's landing
   (coop_echo_pound), its tongue stopped
   at the player it meets and that hit shown (coop_echo_tongue), its run's dust (update_run_dust itself, by its
   owner's stick and buttons), its dash charge's dust and the boost's after it (from its run animation), its
   dust on a very slippery floor as its stick lets go (update_walk_anim's: its wait animation in st_walk), its
   steps' sand, snow or flowers (play_landing_effects, coop_echo_probe), their drops in
   shallow water, its water's splash, surface and bubbles, check_water_entry's splash as it goes in or out of
   shallow water in the air, and its balloon's bursts and sound as it turns into one and back. They draw from
   the effects' own random state (gSPLRandomState), never g_actor_rng. Not here: its steps' sounds, its
   leaves down a tree (actor_fixes.inc's coop_echo_leaves). */
extern daPly_c::MachineState st_land, st_hurt, st_thrown, st_walk, st_jump, st_fall, st_long_jump, st_side_flip,
    st_wall_jump, st_spin, st_punch_kick, st_small_launch_up, st_turn_around, st_dizzy_stars, st_butt_slide,
    st_stomach_slide, st_slide_kick, st_crouch, st_wall_slide, st_ground_pound, st_swim, st_hurt_water, st_hold_light,
    st_hold_heavy;
/* (Yoshi's copy, its eat animation going out) its tongue stopped at the player in its way, as its
   owner's was (check_tongue_hit: that player's body met, end_tongue) where the copy, its animation
   carried on by its age (coop_frame_on), would put it through: cut at that player's body (minus its
   distance: at most that long, its rewind shorter), its hit shown (a Yoshi is swallowed instead) */
#pragma thumb on
static void coop_echo_tongue(daPly_c *p, dExtAnm2Model_c *m) {
    Mat4x3 *hb = p->m_models.m_head_models[(p->m_use_alt_body_model << 2) + 3]->data.transforms;
    VecFx32 r, t, c;
    daPly_c *hit = 0;
    s32 best = 0, len, way;
    int k;
    MTX_MultVec43(&hb[0].t, &m->mat4x3, &r);
    MTX_MultVec43(&hb[3].t, &m->mat4x3, &t);
    vec3_lsl_in_place((FxVec3 *)&r, 3);
    vec3_lsl_in_place((FxVec3 *)&t, 3);
    len = VEC_Distance(&r, &t);
    c.x = t.x, c.y = r.y, c.z = t.z;
    way = VEC_Distance(&r, &c) >> 12; /* (its way's length seen from above) */
    for (k = 0; k < 4; k++) {
        daPly_c *q = g_players[k];
        s32 cx, cz, sx, sz, rad, dot, d;
        if (q == 0 || q == p || (q->m_flags & ACTOR_MFLAG_NOT_VISIBLE))
            continue;
        rad = q->md_cc_ac_pos_c.radius;
        c.x = q->m_pos.x, c.y = r.y, c.z = q->m_pos.z;
        d = VEC_Distance(&r, &c) - rad;
        if (d > len || r.y < q->m_pos.y || r.y > q->m_pos.y + q->md_cc_ac_pos_c.height)
            continue; /* (not reached, or its tongue above or below it) */
        cx = (c.x - r.x) >> 12, cz = (c.z - r.z) >> 12, sx = (t.x - r.x) >> 12, sz = (t.z - r.z) >> 12;
        dot = cx * sx + cz * sz;
        rad = (rad >> 12) * way; /* (beside its way: its centre farther from it than its radius, the cross product
                                    against the radius times the way's length: within the tongue's reach, no overflow) */
        sx = cx * sz - cz * sx;
        if (dot <= 0 || sx > rad || sx < -rad)
            continue; /* (behind it, or beside its way) */
        if (hit == 0 || d < best)
            hit = q, best = d;
    }
    if (hit == 0)
        return;
    p->m_tongue_hit_dist = -(best > FX32_ONE ? best : FX32_ONE);
    if (hit->create_param != PLAYER_CHAR_YOSHI) {
        s16 ang = vec3_horz_angle(&hit->m_pos, &p->m_pos);
        u32 i = ((u16)ang >> 4) * 2;
        Vector316f dir;
        VecFx32 o, v;
        dir.x = FX_SinCosTable_[i], dir.y = 0, dir.z = FX_SinCosTable_[i + 1];
        v.x = 0, v.y = FX32_CONST(50), v.z = FX32_CONST(50);
        vec3_rotate_y_and_translate((FxVec3 *)&o, &hit->m_pos, ang, (FxVec3 *)&v);
        for (i = PTCL_TONGUE_HIT_A; i <= PTCL_TONGUE_HIT_B; i++)
            ParticleFx::EffectSystem::New(0, i, o.x, o.y, o.z, &dir, 0);
        Audio::play_char_voice(0, NCS_SE_PT_YOSSY_PACHIN, p->m_cam_space_pos);
    }
}
/* (its ground pound landing, as its owner's st_ground_pound_main has it on its first frame on the ground: its
   sound, and its burst by its form, Wario's, or the others', its dry ones out of shallow water; not the camera's
   shake, its owner's. Its bursts: by form, mega 0, the others 4, Wario 7: the ones in shallow water too first,
   then its two dry ones; each one its effect (bits 0-10) and its height above it in halves of ten (bits 11-15).
   In the unit's .text: its .data has no room) */
#define COOP_POUND(id, up) ((id) | (up) / 2 << 11)
#pragma define_section wbt_text ".text" ".bss" RWX
#pragma section wbt_text begin
static u16 coop_pound_bursts[11] = {
    COOP_POUND(PTCL_MEGA_GROUND_POUND_A, 20), COOP_POUND(PTCL_MEGA_GROUND_POUND_B, 20),
    COOP_POUND(PTCL_MEGA_GROUND_POUND_DRY_A, 20), COOP_POUND(PTCL_MEGA_GROUND_POUND_DRY_B, 60),
    COOP_POUND(PTCL_GROUND_POUND, 10), COOP_POUND(PTCL_GROUND_POUND_DRY_A, 60), COOP_POUND(PTCL_GROUND_POUND_DRY_B, 60),
    COOP_POUND(PTCL_WARIO_GROUND_POUND_A, 10), COOP_POUND(PTCL_WARIO_GROUND_POUND_B, 10),
    COOP_POUND(PTCL_WARIO_GROUND_POUND_DRY_A, 50), COOP_POUND(PTCL_WARIO_GROUND_POUND_DRY_B, 50)};
#pragma section wbt_text end
static void coop_echo_pound(daPly_c *p) {
    const u16 *b = coop_pound_bursts, *e;
    u32 snd = (u32)p->m_ground_sound_type + NCS_SE_PT_HIPATTACK_NOCODE;
    if (p->m_is_mega)
        snd = NCS_SE_PT_BIG_HIPATTACK, e = b + 2;
    else if (p->create_param == PLAYER_CHAR_WARIO)
        b += 7, e = b + 2;
    else
        b += 4, e = b + 1;
    Audio::play_bank0(snd, p->m_cam_space_pos);
    if (!p->m_is_in_shallow_water)
        e += 2;
    for (; b < e; b++)
        ParticleFx::EffectSystem::new_simple((u32)(*b << 21) >> 21, p->m_pos.x, p->m_pos.y + (*b >> 11 << 13), p->m_pos.z);
}
#define COOP_ECHO_E   (sWbtBssTail + 0x24)         /* aid's bytes at + aid, four apart (one address for them all): */
#define COOP_E_AIR 0  /* its copy's m_is_airborne, last frame (bit 1) and the frame before (bit 0) */
/* (4, 8, 12 and 28: free) */
#define COOP_E_FR 16  /* its truth's body frame, last frame */
#define COOP_E_WET 20 /* in its copy's st_swim from its owner's dive (COOP_FXEV_DIVE): its swim trail's frames left, plus one */
#define COOP_E_DC 24  /* its dash charge standing (m_state_work, up to 30), then its boost walking (m_dash_boost_timer,
                         from 30) */
#define COOP_E_K 32   /* its truth's state's COOP_K_*, last frame */
/* (the states the effects below look at, by their number: 0 none of them, then coop_echo_states' order; the air
   states that land through st_land last. In the unit's .text, its .data has no room) */
enum { COOP_K_NONE, COOP_K_BUTT_SLIDE, COOP_K_STOMACH_SLIDE, COOP_K_THROWN, COOP_K_SLIDE_KICK, COOP_K_CROUCH, COOP_K_WALK,
       COOP_K_WAIT, COOP_K_HOLD_LIGHT, COOP_K_HOLD_HEAVY, COOP_K_LAND, COOP_K_HURT, COOP_K_PUNCH_KICK, COOP_K_WALL_SLIDE,
       COOP_K_TURN_AROUND, COOP_K_GROUND_POUND, COOP_K_SWIM, COOP_K_DIZZY, COOP_K_AIR, COOP_K_N = COOP_K_AIR + 7 };
#pragma section wbt_text begin
static daPly_c::MachineState *coop_echo_states[COOP_K_N - 1] = {&st_butt_slide, &st_stomach_slide, &st_thrown,
    &st_slide_kick, &st_crouch, &st_walk, &daPly_c::s_state_wait, &st_hold_light, &st_hold_heavy, &st_land, &st_hurt,
    &st_punch_kick, &st_wall_slide, &st_turn_around, &st_ground_pound, &st_swim, &st_dizzy_stars,
    &st_jump, &st_fall, &st_long_jump, &st_side_flip, &st_wall_jump, &st_spin, &st_small_launch_up};
static u8 coop_echo_prints[4] = {PTCL_MEGA_FOOTSTEP_SNOW, 0, PTCL_MEGA_FOOTSTEP_SAND, PTCL_MEGA_FOOTSTEP_FLOWER}; /* (a step's
    print by its floor's sound type, from 6: snow, none, sand, flowers) */
#pragma section wbt_text end
extern int g_sub_sound_id, g_water_height;
extern "C" u8 g_active_player_slot; /* (the slot whose buttons a player's code reads) */
extern int clps_is_water(int *);
/* (probe_surfaces' probes at a copy, which runs none: its floor from 160 above it, its sound type back (none: 0),
   or its water from 300 above it, its surface put in g_water_height (none, deeper in its water too: kept), 0 back) */
static int coop_echo_probe(daPly_c *p, int water) {
    dBgCh_Gnd rg;
    VecFx32 v; /* (not an FxVec3: its inline destructor, camera_teardown.o's in the link, not this unit's) */
    int r = 0;
    v.x = p->m_pos.x;
    v.y = p->m_pos.y + (water ? FX32_CONST(300) : FX32_CONST(160));
    v.z = p->m_pos.z;
    if (water) {
        rg.start_detecting_water();
        rg.stop_detecting_ordinary();
    }
    rg.set_obj_and_pos(*(const FxVec3 *)&v, p);
    if (rg.detect_clsn()) {
        if (!water)
            r = rg.surface.clps.get_sound_type();
        else if (clps_is_water((int *)&rg.surface))
            g_water_height = rg.clsn_y;
    }
    return r;
}
extern "C" u8 g_coop_fx[4]; /* (coop_native, session.inc: [1] in a copy's echoes its owner's effects) */
extern "C" void coop_echo_bubble(const VecFx32 *v); /* (coop_native, actor_fixes.inc: a copy's bubble, under its water) */
/* (in coop_g7a_expose's place there, its arguments and its truth's frame: it runs it first, its flags back. Its
   animation: its truth's, coop_head_held put it on it) */
extern "C" void coop_fx_echo(daPly_c *p, int aid, u32 st, u32 afr) {
    int a = aid & 3, ball = p->m_is_balloon; /* (coop_g7a_powers put it: its owner's, last frame) */
    u8 *e = COOP_ECHO_E + a;
    int air = e[COOP_E_AIR] >> 1;
    u32 wk = e[COOP_E_K], k, anim = p->m_char_file_base >> 2;
    u32 fl = coop_g7a_expose(p, aid, st), sh = p->m_is_in_shallow_water, ab = p->m_is_airborne, mg = p->m_is_mega;
    dExtAnm2Model_c *m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    s32 h = p->m_horz_speed;
    VecFx32 v; /* (its head, body bone 15: its bubbles and its stars) */
    MTX_MultVec43(&m->data.transforms[15].t, &m->mat4x3, &v);
    vec3_lsl_in_place((FxVec3 *)&v, 3);
    for (k = COOP_K_N - 1; k != 0 && (u32)coop_echo_states[k - 1] != st; k--)
        ;
    if (!sh) {
        /* (an air state that lands through st_land: there one frame only when st_land_main takes it at once
           into a slide, a slippery slope's hop, that frame not always seen here; on the slope it can show
           in the air already, st_land_init's puff its own) */
        int land = wk >= COOP_K_AIR;
        if (k != wk) { /* (two states none of them: never a puff) */
            if (k == COOP_K_LAND || (k - COOP_K_BUTT_SLIDE < 2 && land) ||
                (!ab && (k == COOP_K_HURT || (k == COOP_K_WALK && air && (land || wk == COOP_K_PUNCH_KICK)))))
                p->spawn_mega_landing_puff();
        } else if (!ab && ((k == COOP_K_THROWN && h != 0) || /* (st_thrown_main: each frame it slides, landed) */
                           (k == COOP_K_HURT && air)))     /* (hit in the air: its phase 0 lands) */
            p->spawn_mega_landing_puff();
    }
    e[COOP_E_K] = (u8)k;
    /* (its slides, st_thrown, st_crouch. A slide makes its dust in its phase 0 only, by the m_is_airborne its last
       frame left (its main runs before its ground is looked at): none as it lands from a hop (its phase 1, back to 0
       on that frame), so here its owner on the ground at the end of both its last frames) */
    /* (x179) their dust only: the loops of its slides and slips (NCS_SE_PL_SLIP by its floor) are its owner's own,
       as its states kept them there (player_states.cpp's coop_lps), played at nols.inc's coop_nols_snd; none here, so
       never one its owner made not, nor one of no floor (3 skids of 9 here, BOT-S1's x179) */
    if (k - COOP_K_BUTT_SLIDE < 5 && (k - COOP_K_BUTT_SLIDE >= 2 || e[COOP_E_AIR] == 0)) {
        if (h != 0 && !ab)
            p->spawn_ground_dust(); /* (play_slide_sound_and_dust's, by its checks) */
    } else if ((k == COOP_K_WALL_SLIDE && ab) || /* (st_wall_slide_main: down its wall) */
               (k == COOP_K_WALK && wk == k && anim == PLAYER_ANIM_WAIT && h != 0) ||
               (k == COOP_K_WALK && (anim == PLAYER_ANIM_BRAKE || anim == PLAYER_ANIM_BREND)) ||
               (k == COOP_K_TURN_AROUND && anim != PLAYER_ANIM_TRNED))
        p->spawn_ground_dust(); /* (update_walk_anim's, a very slippery floor, its stick let go: its wait animation in
                                   st_walk while it moves, past st_walk_init's frame; stopped, st_walk_main waits for
                                   st_wait there with no dust. Then update_walking_speed's braking, st_turn_around_main's
                                   slip) */
    e[COOP_E_AIR] = (u8)(ab << 1 | air);
    if (k == COOP_K_WALK) { /* (st_walk_main's update_run_dust, run on it as on its owner's console: by its owner's
                               stick and buttons as they came (frame.inc puts its record in its slot, the stage's
                               check_input reads it through its owner's controller mode), its m_state_arg as
                               st_walk_init puts it at each entry, its m_state_wait_timer counted down below as
                               behavior does: this is the start of behavior, before its slot is put) */
        u8 s = g_active_player_slot;
        if (wk != k)
            p->m_state_arg = (u32)(p->scale_by_char_factor(FX32_CONST(36)) - h) >> 31; /* (h > 36) */
        g_active_player_slot = p->m_player_no;
        p->update_run_dust();
        g_active_player_slot = s;
    }
    dec_if_above0_short(&p->m_state_wait_timer);
    {   /* (st_wait's dash charge, update_wait_anim: the dash button held puts its run animation on it, then its
           dust each frame past 30 (its m_state_work), not mega (none there); walking out of a full one, the boost it
           gives (update_walking_speed's m_dash_boost_timer): 30 frames of spawn_ground_dust while the dash button
           keeps its run on) */
        u32 c = e[COOP_E_DC];
        if (anim != PLAYER_ANIM_RUN || k - COOP_K_WALK >= 2 || (wk != k && c < 30)) /* (st_walk and st_wait only) */
            c = 0;
        else if (k == COOP_K_WAIT) {
            if (c < 30)
                c++;
            else
                p->spawn_ground_dust();
        } else if (c != 0)
            c--, p->spawn_ground_dust();
        e[COOP_E_DC] = (u8)c;
    }
    if (k == COOP_K_GROUND_POUND && (g_coop_fx[1] & COOP_FXEV_POUND)) /* (its owner's landing, as it made it:
                                    coop_pound_shake. Not at its own: WF 7 4P, x45) */
        coop_echo_pound(p);
    if (anim == PLAYER_ANIM_Y_EAT && p->m_tongue_hit_dist == 0) /* (coop_head_held's 0 again after its meal) */
        coop_echo_tongue(p, m);
    {   /* (hurt()'s two stars as its owner is hit out of the water, by its damage: 1, or more, its owner's word in the
           frame they came (COOP_FXEV_HURT, COOP_FXEV_HURT1: coop_hurt_mine); init_balloon_mario's bursts and sound as
           its owner turns into a balloon, end_balloon's as it is back: its owner's m_is_balloon from coop_g7a_expose, 0
           or 1, a new copy's 0: none as it shows in a level. Not the power-up music, its owner's) */
        u32 i = 0, hd = (u32)g_coop_fx[1] << 26 >> 30;
        if (hd != 0)
            i = PTCL_PLAYER_HURT_A - 1 + hd; /* (1: HURT_A, 3: HURT_ONE_A, its 2 low bits) */
        if ((fl ^ ball * COOP_WPLY_BALLOON) & COOP_WPLY_BALLOON) {
            i = i << 16 | PTCL_BALLOON_POWER_A; /* (both: a balloon hit, its stars then st_hurt's end_balloon) */
            Audio::play_bank0(NCS_SE_PT_BALOON_CHG + ball, p->m_cam_space_pos); /* (NCS_SE_PT_BALOON_RET next to it) */
        }
        for (; i != 0; i >>= 16) {
            ParticleFx::EffectSystem::new_simple((u16)i, p->m_pos.x, p->m_pos.y + FX32_CONST(80), p->m_pos.z);
            ParticleFx::EffectSystem::new_simple((u16)i + 1, p->m_pos.x, p->m_pos.y + FX32_CONST(80), p->m_pos.z);
        }
    }
    if (k == COOP_K_SWIM || sh) {
        /* (its water: probe_surfaces' from 300 above it, kept deeper down, in its own slot of g_water_height
           (coop_water_height_in put it in place for its update, coop_water_height_out keeps it). Swimming
           (st_swim_main): check_water_entry's splash as it comes in from out of the water, its surface effect
           while its head is out (update_swim_water_surface), its bubbles from its head under; wading, on the
           ground: behavior's surface effect) */
        coop_echo_probe(p, 1);
        if (k != COOP_K_SWIM) {
            if ((fl & (COOP_WPLY_UNDERWATER | COOP_WPLY_MEGA)) != COOP_WPLY_UNDERWATER && !ab &&
                p->m_pos.y < g_water_height + FX32_CONST(16))
                p->spawn_water_surface_effect(h); /* (under water: behavior's none, but a mega's own,
                    update_mega_water_surface_effect. Its feet at its water at most: check_water_entry's 10 under it,
                    a run on it. Not above: its owner's flag late, its water an old one, below it or none here. WF 6
                    2P (BOT-NAV, l67): still rings at Luigi's copy by the cannon at Mario's alone, 0.87 s, x50) */
        } else {
            u32 w = e[COOP_E_WET];
            if (g_coop_fx[1] & COOP_FXEV_DIVE) { /* (its owner's dive, in the frame it came: coop_dive_mine) */
                p->spawn_water_splash();
                w = 21; /* (check_water_entry's m_jump_combo_timer, 20: st_swim_main's trail while it runs) */
            }
            if (w > 1) {
                w--;
                p->m_particle3 = ParticleFx::EffectSystem::new_check_water(p->m_particle3, PTCL_SWIM_TRAIL,
                    p->m_pos.x, p->m_pos.y + FX32_CONST(50), p->m_pos.z, 0);
            }
            e[COOP_E_WET] = (u8)w;
            if (!p->is_head_underwater())
                p->spawn_water_surface_effect(h);
            if (g_coop_fx[1] & 8) /* sm64ds-coop (1.4): its bubbles at its head as its owner made them (COOP_FXEV_BUBBLE,
                                     coop_puppet_behavior; DDD 6 4P, BOT-NAV's l63b: one at Yoshi's console and Wario's, none
                                     at Mario's, by its head's height alone, a little off its owner's at the surface), under
                                     its water (coop_echo_bubble, x2) */
                coop_echo_bubble(&v);
        }
    }
    {   /* (its steps, after its water's probe: their drops at its surface. Frames 4 and 19 of its walk, run, soft
           step or sunk walk, as update_walk_anim's will_hit_frame; st_walk, and a dash's start in st_wait; and as it
           carries something, update_carry_walk_anim's: st_hold_light and st_hold_heavy, their walk, Wario's run, the
           heavy walk. Its truth's own frame (afr), passed since its last frame, its loop's end too, not a few frames
           back: not the copy's, its truth's carried on by its age at speed 1, ahead of a slow walk's, that passed 4
           or 19 its truth left its walk before, or passed one again after an older truth: the copy of Mario at a door
           in BBH's shallow water, the castle's fountain) */
        u32 f = afr >> 4, w = e[COOP_E_FR], fw = f - w;
        e[COOP_E_FR] = (u8)f;
        if (k - COOP_K_WALK < 4 && !mg && /* (st_walk, st_wait, st_hold_light, st_hold_heavy) */
            (anim == PLAYER_ANIM_WALK || anim == PLAYER_ANIM_RUN || anim == PLAYER_ANIM_SOFT_STEP ||
             anim == PLAYER_ANIM_SDROP_WALK || anim == PLAYER_ANIM_H_CARRY_WALK) &&
            fw + 8 >= 8 && (3 - w < fw || 18 - w < fw)) {
            /* (frame 4 or 19 in (w, f], over its loop's end too: unsigned, 3 - w < f - w is w < 4 <= f, and past
               the end (f below w) 4 <= f or w < 4; not 1 to 8 frames back) */
            /* (play_landing_effects', update_carry_walk_anim's: in shallow water its drops alone, out of it its
               floor's own sand, snow or flowers) */
            if (sh)
                p->m_particle1 = ParticleFx::EffectSystem::new_check_water_ripple(p->m_particle1,
                    PTCL_SHALLOW_WATER_LAND, p->m_pos.x, g_water_height, p->m_pos.z, 0);
            else if ((f = (u32)coop_echo_probe(p, 0) - 6) < 4 && (f = coop_echo_prints[f]) != 0)
                ParticleFx::EffectSystem::new_simple(f, p->m_pos.x, p->m_pos.y, p->m_pos.z);
        }
    }
    if (g_coop_fx[1] & COOP_FXEV_SPLASH) /* (check_water_entry's splash, in or out of its water in the air: its
                                            owner's, in the frame it came, coop_splash_mine) */
        ParticleFx::EffectSystem::new_splash(p->m_pos.x, g_water_height, p->m_pos.z);
    if (k != COOP_K_SWIM)
        e[COOP_E_WET] = 0; /* (its trail's frames, out of st_swim: none left, its owner's next dive starts them again.
                              Metal or mega at its bottom, st_metal_water_ground, its st_swim when that ends: none) */
    if (k == COOP_K_DIZZY || (k == COOP_K_HURT && (fl & COOP_WPLY_DIZZY))) {
        p->m_particle1 = (s32)ParticleFx::EffectSystem::New(p->m_particle1, PTCL_DIZZY_STARS,
            v.x, v.y + FX32_CONST(80), v.z, 0, 0);
    }
}
#pragma thumb off
/* the owner's side of two of G7a's flags (w_g7a.inc's coop_g7a_flags_of): its body cylinder
   as a projectile, its dizzy stars (st_hurt_main's update_dizzy_stars: phase 2 while its
   timer runs, not its knockback before). Its hurt stars: the record's (coop_hurt_mine) */
extern "C" u32 coop_fx_flags(const daPly_c *p) {
    u32 f = (p->md_cc_ac_pos_c.flags & DCC_CHAR_PROJECTILE) * (COOP_WPLY_PROJ / DCC_CHAR_PROJECTILE);
    if (p->m_state == &st_hurt && p->m_state_phase == 2 && p->m_state_timer != 0)
        f |= COOP_WPLY_DIZZY;
    return f;
}

#else
/* on the puppet's console: the same effects, at the puppet */
void coop_particle_in(daPly_c *p, const CoopFx *fx) {
    const CoopPlayerState *st = (const CoopPlayerState *)((const u8 *)fx - 28);
    CoopSync *sy = coop_get_sync();
    int k, n;
    for (k = 0; k < 3; k++) {
        const CoopParticle *c = &st->em[k];
        Vector316f d;
        u32 pid = c->pid & COOP_PTCL_ID_MASK;
        if (c->pid == 0) {
            sy->emPid[k] = 0;
            continue;
        }
        if (sy->emPid[k] != (u16)(pid | c->kind << 12))
            sy->emUid[k] = 0;
        sy->emPid[k] = (u16)(pid | c->kind << 12);
        d.x = c->d[0], d.y = c->d[1], d.z = c->d[2];
        sy->emUid[k] = coop_particle_start(c->kind, sy->emUid[k], pid, p->m_pos.x + ((s32)c->o[0] << 12),
            p->m_pos.y + ((s32)c->o[1] << 12), p->m_pos.z + ((s32)c->o[2] << 12), (c->pid & COOP_PTCL_DIR) ? &d : 0);
    }
    n = (u8)(st->ptSeq - sy->ptSeen);
    if (n > 3)
        n = 3;
    sy->ptSeen = st->ptSeq;
    for (; n > 0; n--) {
        const CoopParticle *c = &st->one[(u8)(st->ptSeq - n) % 3];
        fx32 x = p->m_pos.x + ((s32)c->o[0] << 12), y = p->m_pos.y + ((s32)c->o[1] << 12), z = p->m_pos.z + ((s32)c->o[2] << 12);
        Vector316f d;
        d.x = c->d[0], d.y = c->d[1], d.z = c->d[2];
        if (c->pid == COOP_PTCL_RUN_DUST)
            ParticleFx::running_sliding_dust_at(x, y, z);
        else if (c->pid == COOP_PTCL_LAND_DUST)
            ParticleFx::mega_running_sliding_dust_at(x, y, z);
        else if (c->pid & COOP_PTCL_SIMPLE)
            ParticleFx::EffectSystem::new_simple(c->pid & COOP_PTCL_ID_MASK, x, y, z);
        else
            coop_particle_start(c->kind, 0, c->pid & COOP_PTCL_ID_MASK, x, y, z, (c->pid & COOP_PTCL_DIR) ? &d : 0);
    }
}
#endif



#pragma thumb on
extern "C" void *load_file(int handle);
extern "C" void deallocate(void *handle);
/* sm64ds-coop: the life icon and minimap caps in the co-op (VS) colours */
extern "C" u16 g_life_icon_yoshi[];
void coop_fix_life_icon(void) {
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_PLTT;
    int i, p;
    for (p = 10; p <= 13; p++) /* the scales: every Yoshi's red-orange, the red one's too (colours 14 and 15, a word) */
        *(volatile u32 *)&obj[p * 16 + 14] = GX_RGB(31, 9, 1) | GX_RGB(31, 17, 12) << 16;
    p = ((coop_get_local_aid() + 3) & 3) + 10; /* (aid 0: row 13, aids 1-3: rows 10-12) */
    for (i = 0; i < 2; i++)
        g_life_icon_yoshi[i * 4 + 2] = (u16)((g_life_icon_yoshi[i * 4 + 2] & OAM_ATTR2_NO_PALETTE) | (p << OAM_ATTR2_PALETTE_SHIFT));
    /* co-op loads the VS minimap sheet: its caps need the VS cap icons (palettes) */
    for (i = 0; i < 3; i++)
        ((void **)coop_minimap_cap_icons)[i] = ((void **)coop_minimap_vs_cap_icons)[i];
    /* the same row on the main engine: the icon is drawn there when the HUD is on the top screen */
    for (i = 0; i < 16; i++)
        ((volatile u16 *)HW_OBJ_PLTT)[p * 16 + i] = ((u16 *)(sWbtBssTail + 0))[i] = obj[p * 16 + i];
    sWbtBssTail[32] = (u8)p;
    {   /* Mario, Luigi and Wario's own rows (the story palette, rows 10..12):
           kept to show their icons in row 11 (a VS row two players leave free) */
        u16 *h = (u16 *)load_file(554); /* d_2d_btm_icon_ncl.bin (rows 9..15) */
        CoopSync *sy = coop_get_sync();
        if (h != 0) {
            for (i = 0; i < 48; i++)
                sy->storyPal[i] = h[16 + i];
            sy->storyPalOk = 1;
            deallocate(h);
        }
    }
}
#pragma thumb off
/* (the unit's pads: a mods/ unit keeps its retail size, and its neighbours their places. The 28 bytes the red Yoshi's
   own scale colours took in coop_fix_life_icon went to coop_fx_echo's copy effects; the 64 its slip sound took there,
   its owner's own now, to coop_lpp and coop_fx_echo_pad below)
   Our player's sound_keep_looping_at_with_pitch, a pole's or a tree's slide (play_climb_slide_sound) and the wings
   (st_fly's NCS_SE_PL_FLY_LV), as voice.inc's wrappers in coop_native.cpp: ours (its place, the 6th argument, at
   session.inc's s_snd.me) noted with its pitch (the 5th; the stack's words 1 and 0) for our record, then the same
   call (a B: its arguments, its stack and its return as they were). Its archive is 0 at both its calls: r1 a scratch
   here, given back 0 */
struct CoopSnd;
extern CoopSnd s_snd;
extern "C" asm int coop_lpp(int h, int arc, int id, int vol, int pitch, const FxVec3 *pos, short fade) {
    ldr     r12, =s_snd
    ldr     r1, [sp, #4]
    ldr     r12, [r12]
    cmp     r12, r1
    ldreq   r12, =s_snd
    streq   r2, [r12, #20]
    ldreq   r1, [sp]
    streq   r1, [r12, #28]
    mov     r1, #0
    b       sound_keep_looping_at_with_pitch
}
asm void coop_fx_echo_pad(void) { /* (never run) */
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
}
