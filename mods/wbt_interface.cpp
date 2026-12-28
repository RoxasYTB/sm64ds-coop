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
#include "engine/collision/terrain_query_ground.h" /* (coop_echo_step: its floor probe) */
#include "engine/collision/surface_params.h"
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
   call the retail ones, these are never called: their place is coop_fx_echo_pad's) */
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

extern "C++" u32 coop_new_bubble(const FxVec3 &v) {
    coop_particle_note(1, 1, v.x, v.y, v.z, 0, 7); /* kept: the ring stays free for the splashes */
    return ParticleFx::EffectSystem::new_bubble(v.x, v.y, v.z);
}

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
   as it brakes, turns round or slides, down a wall too (spawn_ground_dust, play_slide_sound_and_dust,
   their slip sound), its dizzy stars (update_dizzy_stars' PTCL_DIZZY_STARS, not its GRABBABLE:
   st_dizzy_stars, and st_hurt's phase 2 from its owner's COOP_WPLY_DIZZY), its ground pound's landing
   (coop_echo_pound), its tongue stopped
   at the player it meets and that hit shown (coop_echo_tongue), its run's dust (update_run_dust, from its
   run animation) and its steps' sand, snow or flowers (play_landing_effects, coop_echo_step). They draw from
   the effects' own random state (gSPLRandomState), never g_actor_rng. Not here: the
   dash's boost dust and the run dust as it lands (its owner's stick, touch screen and
   dash button), its steps' sounds. */
extern daPly_c::MachineState st_land, st_hurt, st_thrown, st_walk, st_jump, st_fall, st_long_jump, st_side_flip,
    st_wall_jump, st_spin, st_punch_kick, st_small_launch_up, st_turn_around, st_dizzy_stars, st_butt_slide,
    st_stomach_slide, st_slide_kick, st_crouch, st_wall_slide, st_ground_pound;
/* (Yoshi's copy, its eat animation going out) its tongue stopped at the player in its way, as its
   owner's was (check_tongue_hit: that player's body met, end_tongue) where the copy, its animation
   carried on by its age (coop_frame_on), would put it through: cut at that player's body (minus its
   distance: at most that long, its rewind shorter), its hit shown (a Yoshi is swallowed instead) */
#pragma thumb on
static void coop_echo_tongue(daPly_c *p, dExtAnm2Model_c *m) {
    Mat4x3 *hb = p->m_models.m_head_models[(p->m_use_alt_body_model << 2) + 3]->data.transforms;
    VecFx32 r, t, c;
    daPly_c *hit = 0;
    s32 best = 0;
    int k;
    MTX_MultVec43(&hb[0].t, &m->mat4x3, &r);
    MTX_MultVec43(&hb[3].t, &m->mat4x3, &t);
    r.x <<= 3, r.y <<= 3, r.z <<= 3, t.x <<= 3, t.y <<= 3, t.z <<= 3;
    for (k = 0; k < 4; k++) {
        daPly_c *q = g_players[k];
        s32 cx, cz, sx, sz, rad, dot, d;
        if (q == 0 || q == p || (q->m_flags & ACTOR_MFLAG_NOT_VISIBLE))
            continue;
        rad = q->md_cc_ac_pos_c.radius;
        c.x = q->m_pos.x, c.y = r.y, c.z = q->m_pos.z;
        d = VEC_Distance(&r, &c) - rad;
        if (d > VEC_Distance(&r, &t) || r.y < q->m_pos.y || r.y > q->m_pos.y + q->md_cc_ac_pos_c.height)
            continue; /* (not reached, or its tongue above or below it) */
        cx = (c.x - r.x) >> 12, cz = (c.z - r.z) >> 12, sx = (t.x - r.x) >> 12, sz = (t.z - r.z) >> 12;
        dot = cx * sx + cz * sz;
        rad >>= 12;
        if (dot <= 0 || (s64)(cx * cx + cz * cz - rad * rad) * (sx * sx + sz * sz) > (s64)dot * dot)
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
        ParticleFx::EffectSystem::New(0, PTCL_TONGUE_HIT_A, o.x, o.y, o.z, &dir, 0);
        ParticleFx::EffectSystem::New(0, PTCL_TONGUE_HIT_B, o.x, o.y, o.z, &dir, 0);
        Audio::play_char_voice(0, NCS_SE_PT_YOSSY_PACHIN, p->m_cam_space_pos);
    }
}
/* (its ground pound landing, as its owner's st_ground_pound_main has it on its first frame on the ground: its
   sound, and its burst by its form, Wario's, or the others', its dry ones out of shallow water; not the camera's
   shake, its owner's) */
static void coop_echo_pound(daPly_c *p) {
    fx32 x = p->m_pos.x, y = p->m_pos.y, z = p->m_pos.z;
    int dry = !p->m_is_in_shallow_water;
    if (p->m_is_mega) {
        Audio::play_bank0(NCS_SE_PT_BIG_HIPATTACK, p->m_cam_space_pos);
        ParticleFx::EffectSystem::new_simple(PTCL_MEGA_GROUND_POUND_A, x, y + FX32_CONST(20), z);
        ParticleFx::EffectSystem::new_simple(PTCL_MEGA_GROUND_POUND_B, x, y + FX32_CONST(20), z);
        if (dry) {
            ParticleFx::EffectSystem::new_simple(PTCL_MEGA_GROUND_POUND_DRY_A, x, y + FX32_CONST(20), z);
            ParticleFx::EffectSystem::new_simple(PTCL_MEGA_GROUND_POUND_DRY_B, x, y + FX32_CONST(60), z);
        }
        return;
    }
    Audio::play_bank0((u32)p->m_ground_sound_type + NCS_SE_PT_HIPATTACK_NOCODE, p->m_cam_space_pos);
    if (p->create_param != PLAYER_CHAR_WARIO) {
        ParticleFx::EffectSystem::new_simple(PTCL_GROUND_POUND, x, y + FX32_CONST(10), z);
        if (dry) {
            ParticleFx::EffectSystem::new_simple(PTCL_GROUND_POUND_DRY_A, x, y + FX32_CONST(60), z);
            ParticleFx::EffectSystem::new_simple(PTCL_GROUND_POUND_DRY_B, x, y + FX32_CONST(60), z);
        }
    } else {
        ParticleFx::EffectSystem::new_simple(PTCL_WARIO_GROUND_POUND_A, x, y + FX32_CONST(10), z);
        ParticleFx::EffectSystem::new_simple(PTCL_WARIO_GROUND_POUND_B, x, y + FX32_CONST(10), z);
        if (dry) {
            ParticleFx::EffectSystem::new_simple(PTCL_WARIO_GROUND_POUND_DRY_A, x, y + FX32_CONST(50), z);
            ParticleFx::EffectSystem::new_simple(PTCL_WARIO_GROUND_POUND_DRY_B, x, y + FX32_CONST(50), z);
        }
    }
}
#define COOP_ECHO_AIR ((u8 *)(sWbtBssTail + 0x24))  /* [aid]: its copy's m_is_airborne, last frame */
#define COOP_ECHO_ST  ((u32 *)(sWbtBssTail + 0x28)) /* [aid]: its truth's state, last frame */
#define COOP_ECHO_RT  ((u8 *)(sWbtBssTail + 0x38))  /* [aid]: its run dust's frames left, [aid + 4]: past 38 */
#define COOP_ECHO_FR  ((u8 *)(sWbtBssTail + 0x48))  /* [aid]: its copy's body frame, last frame */
extern int g_sub_sound_id;
/* (update_walk_anim's play_landing_effects at a copy's step: its floor's own dust, sand, snow or flowers. A copy
   runs no probe_surfaces: its floor probed at its step as probe_surfaces does, from 160 above it) */
static void coop_echo_step(daPly_c *p) {
    dBgCh_Gnd rg;
    VecFx32 v; /* (not an FxVec3: its inline destructor, camera_teardown.o's in the link, not this unit's) */
    u32 id;
    v.x = p->m_pos.x;
    v.y = p->m_pos.y + FX32_CONST(160);
    v.z = p->m_pos.z;
    rg.set_obj_and_pos(*(const FxVec3 *)&v, p);
    if (!rg.detect_clsn())
        return;
    id = rg.surface.clps.get_sound_type();
    if (id == 6)
        id = PTCL_MEGA_FOOTSTEP_SNOW;
    else if (id == 8)
        id = PTCL_MEGA_FOOTSTEP_SAND;
    else if (id == 9)
        id = PTCL_MEGA_FOOTSTEP_FLOWER;
    else
        return;
    ParticleFx::EffectSystem::new_simple(id, p->m_pos.x, p->m_pos.y, p->m_pos.z);
}
/* (in coop_g7a_expose's place there, the same arguments: it runs it first, its flags back. Its
   animation: its truth's, coop_head_held put it on it) */
extern "C" void coop_fx_echo(daPly_c *p, int aid, u32 st) {
    int a = aid & 3, puff = 0, dust = 0, air = COOP_ECHO_AIR[a];
    u32 was = COOP_ECHO_ST[a], anim = p->m_char_file_base >> 2;
    u32 fl = coop_g7a_expose(p, aid, st);
    dExtAnm2Model_c *m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    s32 h = p->m_horz_speed;
    if (!p->m_is_in_shallow_water) {
        /* (an air state that lands through st_land: there one frame only when st_land_main takes it at once
           into a slide, a slippery slope's hop, that frame not always seen here; on the slope it can show
           in the air already, st_land_init's puff its own) */
        int land = was == (u32)&st_jump || was == (u32)&st_fall || was == (u32)&st_long_jump ||
                   was == (u32)&st_side_flip || was == (u32)&st_wall_jump || was == (u32)&st_spin ||
                   was == (u32)&st_small_launch_up;
        if (st != was)
            puff = st == (u32)&st_land || ((st == (u32)&st_butt_slide || st == (u32)&st_stomach_slide) && land) ||
                   (!p->m_is_airborne && (st == (u32)&st_hurt ||
                                          (st == (u32)&st_walk && air && (land || was == (u32)&st_punch_kick))));
        else if (!p->m_is_airborne)
            puff = st == (u32)&st_thrown ? h != 0      /* (st_thrown_main: each frame it slides, landed) */
                                         : st == (u32)&st_hurt && air; /* (hit in the air: its phase 0 lands) */
    }
    COOP_ECHO_AIR[a] = p->m_is_airborne;
    COOP_ECHO_ST[a] = st;
    if (puff)
        p->spawn_mega_landing_puff();
    if (st == (u32)&st_thrown || st == (u32)&st_butt_slide || st == (u32)&st_stomach_slide ||
        st == (u32)&st_slide_kick || st == (u32)&st_crouch)
        p->play_slide_sound_and_dust();
    else {
        int slip = st == (u32)&st_wall_slide && p->m_is_airborne; /* (st_wall_slide_main: down its wall) */
        if (slip) {
            dust = 1;
        } else if ((st == (u32)&st_walk && (anim == PLAYER_ANIM_BRAKE || anim == PLAYER_ANIM_BREND)) ||
                   (st == (u32)&st_turn_around && anim != PLAYER_ANIM_TRNED)) {
            p->spawn_ground_dust(); /* (update_walking_speed's braking, st_turn_around_main's slip) */
            slip = anim != PLAYER_ANIM_BREND; /* (st_walk_main's NCS_SE_PL_SLIP: braking, not its end) */
        }
        if (slip)
            p->m_looping_sound_handle = sound_keep_looping_at_scaled(p->m_looping_sound_handle, NCS_SEQARC_PLAYER,
                p->m_ground_sound_type + NCS_SE_PL_SLIP_NOCODE, &p->m_cam_space_pos, p->m_horz_speed, 0);
    }
    {   /* (st_walk_main's update_run_dust: its owner's stick at full tilt, with the touch screen or the dash button,
           is what puts its run animation on it (update_walk_anim, no m_is_walk_pace): below 36 each frame, from 0, and
           the touch screen's 15 frames once past 38 (its m_state_wait_timer, counted down each frame as behavior
           does, and its m_state_arg till below 28, set anew at each entry into st_walk as st_walk_init does), taken
           for the dash button's too: not known here) */
        s32 k = p->scale_by_char_factor(FX32_ONE), k36 = 36 * k;
        u8 *rt = COOP_ECHO_RT + a;
        u32 t = rt[0], arm = rt[4];
        if (t != 0)
            t--;
        if (st == (u32)&st_walk) {
            if (was != st)
                arm = (u32)(k36 - h) >> 31; /* (st_walk_init's m_state_arg, at each entry: h > 36) */
            if ((anim == PLAYER_ANIM_RUN || anim == PLAYER_ANIM_SU_RUN) && !p->m_is_in_shallow_water &&
                g_sub_sound_id != NCS_BGM_MUGEN) {
                if (h < k36)
                    dust = 1;
                if (arm != 0) {
                    if (t != 0)
                        dust = 1;
                    if (h < 28 * k)
                        arm = 0;
                } else if (h > 38 * k) {
                    t = 16;
                    arm = 1;
                }
            }
        }
        rt[0] = (u8)t;
        rt[4] = (u8)arm;
    }
    if (dust) {
        if (p->m_is_mega)
            ParticleFx::mega_running_sliding_dust_at(p->m_pos.x, p->m_pos.y, p->m_pos.z);
        else
            ParticleFx::running_sliding_dust_at(p->m_pos.x, p->m_pos.y, p->m_pos.z);
    }
    {   /* (its steps: frames 4 and 19 of its walk, run, soft step or sunk walk, as update_walk_anim's will_hit_frame;
           st_walk, and a dash's start in st_wait. A copy's frame is its truth's carried on at speed 1: passed since
           its last frame, its loop's end too, not a few frames back) */
        u32 f = (u32)m->curr_frame >> 12, w = COOP_ECHO_FR[a];
        COOP_ECHO_FR[a] = (u8)f;
        if ((st == (u32)&st_walk || st == (u32)&daPly_c::s_state_wait) && !p->m_is_mega &&
            (anim == PLAYER_ANIM_WALK || anim == PLAYER_ANIM_RUN || anim == PLAYER_ANIM_SOFT_STEP ||
             anim == PLAYER_ANIM_SDROP_WALK) &&
            (w < f ? (w < 4 && f >= 4) || (w < 19 && f >= 19) : w > f + 8 && (w < 19 || f >= 4)))
            coop_echo_step(p);
    }
    if (st == (u32)&st_ground_pound && air && !p->m_is_airborne)
        coop_echo_pound(p);
    if (anim == PLAYER_ANIM_Y_EAT && p->m_tongue_hit_dist == 0) /* (coop_head_held's 0 again after its meal) */
        coop_echo_tongue(p, m);
    if (st == (u32)&st_dizzy_stars || (st == (u32)&st_hurt && (fl & COOP_WPLY_DIZZY))) {
        VecFx32 v;
        MTX_MultVec43(&m->data.transforms[15].t, &m->mat4x3, &v);
        p->m_particle1 = (s32)ParticleFx::EffectSystem::New(p->m_particle1, PTCL_DIZZY_STARS,
            v.x << 3, (v.y << 3) + FX32_CONST(80), v.z << 3, 0, 0);
    }
}
#pragma thumb off
/* the owner's side of two of G7a's flags (w_g7a.inc's coop_g7a_flags_of): its body cylinder
   as a projectile, and its dizzy stars (st_hurt_main's update_dizzy_stars: phase 2 while its
   timer runs, not its knockback before) */
extern "C" u32 coop_fx_flags(const daPly_c *p) {
    u32 f = (p->md_cc_ac_pos_c.flags & DCC_CHAR_PROJECTILE) ? COOP_WPLY_PROJ : 0;
    if (p->m_state == &st_hurt && p->m_state_phase == 2 && p->m_state_timer != 0)
        f |= COOP_WPLY_DIZZY;
    return f;
}

/* (never run) the rest of what the old path took (coop_particle_start, coop_particle_in, coop_particle_out,
   the notes, and the wrappers COOP_OPT_NATIVE_DIRECT never calls: 48): a mods/ unit keeps its retail size,
   and its neighbours their places (COOP_OPT_NATIVE_DIRECT 0, never built: those wrappers back, 376 over) */
asm void coop_fx_echo_pad(void) {
    mov r0, r0; mov r0, r0; mov r0, r0; mov r0, r0; mov r0, r0; mov r0, r0; mov r0, r0; mov r0, r0
    mov r0, r0; mov r0, r0; mov r0, r0; mov r0, r0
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
    for (p = 10; p <= 13; p++) {
        obj[p * 16 + 14] = GX_RGB(31, 9, 1); /* the scales: every Yoshi's red-orange, the red one's too */
        obj[p * 16 + 15] = GX_RGB(31, 17, 12);
    }
    p = coop_get_local_aid() & 3;
    p = p == 0 ? 13 : 9 + p;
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
/* (never run) the 28 bytes the red Yoshi's own scale colours took in coop_fix_life_icon: a mods/ unit keeps its
   retail size, and its neighbours their places */
asm void coop_fix_life_icon_pad(void) {
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
}
