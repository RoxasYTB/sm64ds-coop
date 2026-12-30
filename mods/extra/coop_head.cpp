/* sm64ds-coop: the other player's head and pose on this console. A mods/extra
   file (no retail slot).
   Bone 15 (face_1, the head) and bone 8 (spin, the spine) are the animation's
   pose plus m_head_rot / m_spine_rot as m_head_rot_mode says (update_bone_rotations,
   in Behavior). The state that runs writes them: the walk's lean
   (tilt_body_walking), the butt slide's, the shell's, the talk's look at its
   partner, Lakitu's, Yoshi's tongue aim, and st_camera_zoom's look at the
   camera (look_at_camera). All of it follows from both consoles' inputs but
   the last one's pitch, 0x4000 - g_camera->m_angle_x for the local player only:
   that camera is its owner's, its pitch the sum of its owner's stick ny
   since the look began (dCamera_c::camera_zoom_state_main), which our records
   carry.
   The face is a texture pattern (m_tex_seq_body[create_param], one file per
   animation: set_anim restarts it, advance_anims steps it). */
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "engine/model/model_animated.h"
#include "engine/model/model_dual_anim.h"
#include "engine/file/shared_file_ref.h"
#include "engine/model/model_texture_pattern.h"
#include "engine/input/controller_state.h"
#include "game/player/player_input_log.h"

extern daPly_c *g_players[];
extern PadInputState g_controller_inputs[];
extern daPly_c::MachineState st_camera_zoom; /* st_camera_zoom */

/* ---- st_camera_zoom's head pitch, for the other player ----
   The owner's camera turns behind its player first (ny not read), then adds
   FX_MUL(ny, 0x200) a frame, clamped to +-0x1c00, after the players' update.
   Here the look starts at pitch 0 (where that turn eases it) and adds the
   other player's ny from its first frame. */
static s16 s_zoom_pitchs[4]; /* (per slot: any other player) */
static s16 s_zoom_nys[4];
static s32 s_zoom_fs[4] = {-2, -2, -2, -2}; /* the lockstep frame of the last look */
static void coop_zoom_pitch(daPly_c *p) {
    int sl = p->m_player_no & 3;
    s32 f = g_player_input_records[sl].frame;
#define s_zoom_pitch s_zoom_pitchs[sl]
#define s_zoom_ny s_zoom_nys[sl]
#define s_zoom_f s_zoom_fs[sl]
    if (f == s_zoom_f + 1) {
        s32 a = s_zoom_pitch + FX_MUL(s_zoom_ny, FX32_CONST(0.125));
        if (a < -7168)
            a = -7168;
        if (a > 7168)
            a = 7168;
        s_zoom_pitch = (s16)a;
    } else if (f != s_zoom_f) {
        s_zoom_pitch = 0; /* a new look */
    }
    s_zoom_f = f;
    s_zoom_ny = g_controller_inputs[sl].ny;
    p->m_head_rot[2] = (s16)FX_MUL(DEG(90) - s_zoom_pitch, FX32_CONST(0.75)); /* look_at_camera's */
#undef s_zoom_pitch
#undef s_zoom_ny
#undef s_zoom_f
}
/* st_camera_zoom_main's try_enter_ending_from_zoom() (the castle's look at the sun):
   it still reads the retail pitch (the other player never warps us), then
   the other player's head gets its owner's. */
extern "C" void coop_zoom_look(daPly_c *p) {
    p->try_enter_ending_from_zoom();
    if (coop_native_running() && p != g_players[0] && (p->m_player_no & 3) != 0)
        coop_zoom_pitch(p);
}

/* frame (20.12) `lag` frames on, when the animation is that long; else as is (its frame
   control by reference: no null test for the base conversion, its callers' never null) */
static fx32 coop_frame_on(dExtFrameCtrl_c &c, u32 afr, s32 lag) {
    u32 fr = afr << 8;
    if (lag > 0 && lag < 16) {
        u32 on = fr + (u32)lag * FX32_ONE;
        if ((on >> 12) < c.get_frame_count())
            fr = on;
    }
    return (fx32)fr;
}
/* The animation taken from the truth: its body and face at the owner's
   frame now (frame f's plus `lag` frames). */
static void coop_anim_at(daPly_c *p, u16 anim, u16 afr, s32 lag, int flags) {
    dExtAnm2Model_c *body;
    dExtAnmTexPat_c *face = &p->m_models.m_tex_seq_body[p->create_param & 3];
    p->set_anim(anim, flags, FX32_ONE, 0);
    body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (body)
        body->curr_frame = coop_frame_on(*body, afr, lag);
    face->curr_frame = coop_frame_on(*face, 0, lag);
}

#if !COOP_NOLS /* (no lockstep: dead, its callers are lockstep only) */
/* ---- The wait's idles (st_wait_main), met at another step ----
   Its 900 frames to the look around (0xd), then 1800 to the sleep, run from
   the wait's start: after a meeting mid-wait ours started later. Each
   animation the truth shows is the step st_wait_main sets with it; ours
   takes the step, so it plays the owner's sequence instead of putting its
   own animation back every frame. Returns set_anim's flags. */
static int coop_wait_step(daPly_c *q, u16 anim, s32 lag) {
    u8 s = q->m_state_step;
    switch (anim) {
    case 71: /* the owner still stands: ours waits for its look around */
        q->m_state_step = 0;
        if (q->m_state_timer < 900)
            q->m_state_timer = 900;
        return 0;
    case 13:
        q->m_state_step = 1;
        q->m_state_timer = (u16)(1800 - lag);
        return PLAYER_ANIM_FLAG_ONCE;
    case 12:
        q->m_state_step = 2;
        if (s != 1 && s != 2)
            q->m_state_timer = 900; /* (its own sleep not before the owner's) */
        return 0;
    case 10:
        q->m_state_step = 3;
        q->m_sleep_stage = 1;
        return PLAYER_ANIM_FLAG_ONCE;
    case 9:
        q->m_state_step = 4;
        q->m_sleep_stage = 2;
        q->m_state_arg = 1;
        q->m_sleep_bubble_scale.x = q->m_sleep_bubble_scale.y = q->m_sleep_bubble_scale.z = 0;
        return 0;
    case 8:
    case 11:
    case 151:
        q->m_state_step = 9;
        q->m_sleep_stage = 0;
        return PLAYER_ANIM_FLAG_ONCE;
    case 149:
        q->m_state_step = 5;
        return PLAYER_ANIM_FLAG_ONCE;
    case 150:
        q->m_state_step = 6;
        return 0;
    case 14:
        q->m_state_step = 7;
        return PLAYER_ANIM_FLAG_ONCE;
    case 15:
        q->m_state_step = 8;
        return 0;
    }
    return 0;
}

/* coop_sync_fix: the owner plays `anim` (the truth for frame f, state st) where
   our run of it still played its own at f. `lag`: frames since f. */
void coop_anim_adopt(daPly_c *q, u32 st, u16 anim, u16 afr, s32 lag) {
    int flags = 0;
    if (st == (u32)&daPly_c::s_state_wait && q->m_state == &daPly_c::s_state_wait)
        flags = coop_wait_step(q, anim, lag);
    coop_anim_at(q, anim, afr, lag, flags);
}
#endif

/* Yoshi's mouth and tongue are his head's own animation (an eat file on
   m_head_models[3]), set by st_yoshi_power with the body's (its tongue's
   end, its spit, its fire) and stepped there frame for frame with the body:
   never in a copy, whose head stayed shut (SYNC-FX, the Chief Chilly clip,
   27/12). Each head file has its body file's frame count (eat 5, out 10, fail 16, success 20):
   the copy's head takes the body's frame state (copy_state_from) with the
   eat file of the body's eat animation (the rewind too: PLAYER_ANIM_Y_EAT
   backwards); any other animation, the shut mouth (reset_yoshi_mouth_anim's
   eat at 0). Only Yoshi shows m_head_models[3] and plays these animations:
   another character's copy just keeps its unseen one shut. The tongue cut
   short by a wall: the copy's own probe (tongue_wall_probe, retail's, from
   its posed head) while its tongue goes out (PLAYER_ANIM_Y_EAT, as
   st_yoshi_power's TONGUE_OUT step) till its first hit, its sparks here too; and
   the cut, coop_puppet_behavior's after its prepare_draw (daPly_c::behavior's
   place: prepare_draw poses the head's bones). Without it the copy's tongue
   stood its full length through the wall, the floor or the player it met for
   most of a second (SYNC-FX 2J lab, 27/12). The copy's head is its owner's a
   few frames late: against a slanted wall its cut can differ from the
   owner's by a few units. */
extern AnimationFileRef g_y_head_eat_animation_file, g_y_head_eat_out_animation_file,
        g_y_head_eat_fail_animation_file, g_y_head_eat_success_animation_file;
static AnimationFileRef *const s_coop_yoshi_heads[4] = {
        &g_y_head_eat_animation_file, &g_y_head_eat_out_animation_file,       /* PLAYER_ANIM_Y_EAT, _OUT */
        &g_y_head_eat_fail_animation_file, &g_y_head_eat_success_animation_file}; /* _FAIL, _SUCCESS */

/* coop_puppet_behavior, held (no logic of its own): the owner's animation at
   its frame now, the face stepped as advance_anims does, and the bones as
   that animation has them. What ours had added to the head and spine is
   its own state's (a walk's lean, frozen), not the owner's: dropped. The
   owner's look at its camera is the one added back. */
void coop_head_held(daPly_c *p, u32 st, u16 aid, u16 afr, s32 lag) {
    dExtAnm2Model_c *body;
    if ((u32)(aid << 2) != p->m_char_file_base && aid < 256)
        coop_anim_at(p, aid, afr, lag, 0);
    else
        p->advance_anims(); /* (the body's frame is put back below) */
    body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (body) {
        body->curr_frame = coop_frame_on(*body, afr, lag);
        { /* (every copy: another character's never shows this head, nor plays these) */
            dExtAnmModel_c *h = (dExtAnmModel_c *)p->m_models.m_head_models[PLAYER_CHAR_YOSHI], *from = body;
            u32 k = (u32)aid - PLAYER_ANIM_Y_EAT;
            if (k >= 4) { /* (no eat animation: the shut mouth, the head's own state at 0; its next meal probed anew) */
                k = 0;
                h->curr_frame = 0;
                from = h;
                p->m_tongue_hit_dist = 0;
            } else if (k == 0 && p->m_tongue_hit_dist == 0)
                p->tongue_wall_probe(); /* (its tongue going out, as st_yoshi_power's TONGUE_OUT step: its wall, cut by coop_puppet_behavior) */
            h->copy_state_from(*from, (char *)s_coop_yoshi_heads[k]->file_ptr);
        }
    }
    p->reset_head_and_spine_rot();
    if (st == (u32)&st_camera_zoom) {
        p->look_at_camera();
        coop_zoom_pitch(p);
    }
}
