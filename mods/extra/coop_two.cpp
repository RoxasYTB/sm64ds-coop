/* sm64ds-coop: the other player on this console (play build). A mods/extra
   file: no retail slot. Under a session both consoles run both players'
   logic bit for bit; what is here only changes what this console draws or
   shows (its own camera, screen brightness, touch-screen arrows). Called
   from mods/d_a_ply_methods.cpp through call-target swaps. */
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "engine/model/model_animated.h"
#include "engine/model/model_dual_anim.h"
#include "engine/model/model_file.h"
#include "engine/animation/bone_anim_file.h"
#include "game/camera/camera.h"
#include "engine/collision/view_culling.h"
#include "nitro/gx/gx_2d.h"
#include "audio/sound_player.h"
#if COOP_PERF
extern "C" u16 OS_GetTickLo(void);
#endif

extern daPly_c *g_players[];
extern dCamera_c *g_camera;
extern unsigned char g_show_touch_screen_arrows;
extern signed char g_current_sublevel;
extern "C++" s8 g_current_area_id;
extern "C++" Mat4x3 g_view_mtx;
extern "C++" dClipper g_clipper;
extern "C++" u8 g_in_cannon_view; /* this console's cannon view */
extern "C" {
void MTX_MultVec43(const FxVec3 *v, const Mat4x3 *m, FxVec3 *out);
void MTX_Concat43(const Mat4x3 *a, const Mat4x3 *b, Mat4x3 *out);
void MTX_Identity43_(Mat4x3 *m);
void matrix4_x3_from_scale_rotation_translation(Mat4x3 *out, int sa, int sb, int sc, u16 ax, u16 ay, u16 az, int tx, int ty, int tz);
}
/* ModelParts.cpp's (C++ names): the BCA sampler of one bone and the
   unscaled bone matrix */
struct BcaHeaderView;
struct BcaTrackView;
struct JointPose;
void bca_sample_bone(BcaHeaderView *a, BcaTrackView *b, int c, JointPose *elem);
void matrix4_x3_from_rotation_translation(Mat4x3 *out, int ax, int ay, int az, int tx, int ty, int tz);

/* coop_native.cpp's CamBits: this console's view of an actor (drawing only),
   written by coop_sync_cull before the actor's update. For the other player
   (profile 0x02, so coop_sync_cull's clip_sphere branch): 0 in view, 2 far, 3 off
   screen (before_render skips it: 0x08 with the profile's 0x02), 7 not drawn. */
static inline u8 &coop_camera_b(daPly_c *p) { return ((u8 *)p)[197]; }

/* ---- The other player's limbs when this console does not draw it ----
   One rig for all five body models (arc0 mario/luigi/wario/yoshi_model.bmd,
   checked in the files; coop_limb_rig checks it at run time too): 0 root,
   1 skl_root, 2-4 left leg, 5-7 right leg (parent 1), 8 spin (parent 1),
   9-11 left arm, 12-14 right arm, 15 face_1 (parent 8).
   What reads the body's bones (grep of src/ and mods/): the samples of 1
   (root motion), 8 and 15 (update_bone_rotations); the matrices of 14 (the
   held object: update_bone_matrices, dActor_c::update_carry, the sign), 15
   (head, Yoshi's head and tongue, the water test, dizzy stars), 8 (wings,
   Jumbo Star particles) and 11 (the wing flight's trail particle); the
   mirror Luigi copies them all, from g_players[g_local_player_id] (our own).
   Everything else is daPly_c::render, which draws with these matrices as
   Behavior left them (dExtSimpleModel_c::render: no update). So the legs,
   and the left arm unless it has wings, only feed this console's drawing.
   Every bone is sampled afresh each frame (bca_sample_bone rewrites the pose
   and `scaled`), so the next drawn frame, whose Behavior runs it all again
   (its CamBits is written before its update), is whole. */
#define COOP_LIMB_OTHER 0x80000000u /* the other player's body (perf timers) */
#define COOP_LIMB_LEGS 0x00fcu /* 2-7 */
#define COOP_LIMB_ARM 0x0e00u  /* 9-11 */
struct CoopBone { s16 idx, f2, f4, f6, parent, child, sibling, fe; }; /* BMDBone's head (ModelParts.cpp's Node) */
static u32 s_limb;               /* the bones the walk in progress leaves out */
static ModelParts *s_limb_mc; /* the model the sampling pass chose them for */
#if COOP_PERF
extern "C" {
u32 g_coop_limb_t[2]; /* ticks of the other player's two bone passes: whole, limbs left out */
u16 g_coop_limb_n[2]; /* frames of each */
}
static u16 s_limb_t_0;
static u8 s_limb_on; /* this pass is the other player's body */
#endif
/* every bone of a left-out subtree is left out (no kept bone below one);
   the files that passed kept (s_rig_ok: a body's bones do not change in a
   stage; emptied at each, coop_limb_rig_reset) */
static const BMDFile *s_rig_ok[4];
extern "C" void coop_limb_rig_reset(void) { s_rig_ok[0] = s_rig_ok[1] = s_rig_ok[2] = s_rig_ok[3] = 0; }
static int coop_limb_rig(const ModelParts *mc) {
    const BMDFile *f = mc->model_file;
    const u8 *p;
    u32 i, all = COOP_LIMB_LEGS | COOP_LIMB_ARM;
    if (f == 0 || f->num_bones != 16)
        return 0;
    if (f == s_rig_ok[0] || f == s_rig_ok[1] || f == s_rig_ok[2] || f == s_rig_ok[3])
        return 1;
    p = (const u8 *)f->bones;
    for (i = 0; i < 16; i++, p += sizeof(BMDBone)) {
        const CoopBone *n = (const CoopBone *)p;
        u32 par = i + n->parent;
        if (n->idx != (s16)i || par > i)
            return 0;
        if ((all >> par & 1) && !(all >> i & 1))
            return 0;
    }
    s_rig_ok[3] = s_rig_ok[2];
    s_rig_ok[2] = s_rig_ok[1];
    s_rig_ok[1] = s_rig_ok[0];
    s_rig_ok[0] = f;
    return 1;
}
/* Mirror rooms (player_render_mirror_reflection): daPly_c::render also draws the
   reflection, x mirrored. Its body off screen, its reflection may not be:
   drawn then (CamBits 0), as on its own console. */
#define COOP_MIRROR_X 0x1086000 /* the mirror room's mirror (level 5, area 3): its x */
static int coop_mirror_sees(daPly_c *q) {
    FxVec3 sp, vp;
    s32 x, thresh;
    if (g_current_sublevel == 47)
        x = -q->m_pos.x;
    else if (g_current_sublevel == 5 && g_current_area_id == 3)
        x = 2 * COOP_MIRROR_X - q->m_pos.x;
    else
        return 0;
    sp.x = x >> 3;
    sp.y = (q->m_pos.y + q->m_clip_offset_y) >> 3;
    sp.z = q->m_pos.z >> 3;
    MTX_MultVec43(&sp, &g_view_mtx, &vp);
    thresh = q->m_clip_distance; /* as coop_sync_cull */
    if (g_in_cannon_view)
        thresh <<= 1;
    return g_clipper.clip_sphere(vp, q->m_clip_radius, 0) <= thresh;
}
/* ---- COOP_OPT_PUPPET: the other player drawn far from the camera ----
   The limbs above feed only daPly_c::render. Drawn beyond COOP_PUP_LOD
   units of this console's camera (a figure of a few pixels), they are
   sampled every other update of that player and keep the pose of the one
   before in between, the kept bones (root motion, spine, right arm and the
   held object, head) still every frame. Nothing the logic reads changes,
   so the consoles may each choose for their own camera. */
#if COOP_OPT_PUPPET
#if COOP_LOG
extern "C" u32 g_coop_perf_ab; /* (lab, cmd 5: 0x100000 = this one off; coop_memo.cpp) */
#define COOP_PUP_ON (!(g_coop_perf_ab & 0x100000u))
#else
#define COOP_PUP_ON 1
#endif
static u8 s_puppet_whole[4]; /* each slot's last update sampled every bone (a left-out one follows only those) */
static int coop_puppet_far(daPly_c *q) {
    FxVec3 sp, vp;
    if (!COOP_PUP_ON || g_in_cannon_view) /* (the cannon's view: its own camera) */
        return 0;
    sp.x = q->m_pos.x >> 3;
    sp.y = (q->m_pos.y + FX32_CONST(96)) >> 3;
    sp.z = q->m_pos.z >> 3;
    MTX_MultVec43(&sp, &g_view_mtx, &vp); /* (as coop_other_camera: view space, 1/8 units, looking down -z) */
    return -vp.z > ((s32)COOP_PUP_LOD << 9);
}
#endif
/* 0: whole; else the bones to leave out. 1 in bit 31: the other player's
   body (perf timers). */
static u32 coop_limb_mask(ModelParts *mc) {
    daPly_c *q = 0;
    int s;
    u8 v;
    if (!coop_native_running())
        return 0;
    for (s = 1; s < 4 && q == 0; s++) { /* (the other player whose body this is) */
        daPly_c *c = g_players[s];
        if (c != 0 && mc == &c->m_models.m_body_models[c->get_body_model_id(c->create_param & U8_MAX, 0)]->data)
            q = c;
    }
    if (q == 0)
        return 0;
    v = coop_camera_b(q); /* 3 off screen, 7 far (not drawn either: coop_other_far) */
#if COOP_OPT_PUPPET
    s = (s - 1) & 3; /* (its slot) */
    if (v == 0) {
        /* drawn: every other update when far (after a whole one only, so
           the limbs it shows are at most one update old) */
        if (s_puppet_whole[s] && coop_puppet_far(q) && coop_limb_rig(mc) && !coop_mirror_sees(q)) {
            s_puppet_whole[s] = 0;
            return COOP_LIMB_OTHER | (q->m_has_wings ? COOP_LIMB_LEGS : COOP_LIMB_LEGS | COOP_LIMB_ARM);
        }
        s_puppet_whole[s] = 1;
        return COOP_LIMB_OTHER;
    }
    s_puppet_whole[s] = 0; /* (left out below, or whole but not shown: drawn again, whole first) */
#endif
    if ((v != 3 && v != 7) || !coop_limb_rig(mc))
        return COOP_LIMB_OTHER;
    if (coop_mirror_sees(q)) {
        if (v == 3)
            coop_camera_b(q) = 0; /* (far: whole bones, still not drawn) */
        return COOP_LIMB_OTHER;
    }
    return COOP_LIMB_OTHER | (q->m_has_wings ? COOP_LIMB_LEGS : COOP_LIMB_LEGS | COOP_LIMB_ARM);
}
/* sample_bone_tree (update_bones' walk) without the left-out subtrees; an
   override met on one (bone->anim) still goes on to its siblings, as there */
static void coop_limb_sample(ModelParts *mc, BMDBone *fb, BCAFile *anim, int frame) {
    for (;;) {
        const CoopBone *n = (const CoopBone *)fb;
        int i = n->idx;
        ModelJoint *b = &mc->bones[i];
        if (b->anim != 0) {
            anim = b->anim;
            frame = b->anim_frame;
        }
        if (!(s_limb >> i & 1)) {
            bca_sample_bone((BcaHeaderView *)anim, (BcaTrackView *)&anim->bone_tracks[i], frame, (JointPose *)b);
            b->scaled |= b[n->parent].scaled;
            if (n->child != 0)
                coop_limb_sample(mc, fb + n->child, anim, frame);
        }
        if (n->sibling == 0)
            return;
        fb += n->sibling;
    }
}
/* compose_bone_tree (update_verts_using_bones' walk), the same subtrees left out */
static void coop_limb_compose(ModelParts *mc, BMDBone *fb) {
    for (;;) {
        const CoopBone *n = (const CoopBone *)fb;
        int i = n->idx;
        if (!(s_limb >> i & 1)) {
            ModelJoint *b = &mc->bones[i];
            Mat4x3 m;
            if (b->scaled == 0)
                matrix4_x3_from_rotation_translation(&m, b->rot_x, b->rot_y, b->rot_z, b->trans_x, b->trans_y, b->trans_z);
            else
                matrix4_x3_from_scale_rotation_translation(&m, b->scale_x, b->scale_y, b->scale_z, b->rot_x, b->rot_y, b->rot_z, b->trans_x,
                              b->trans_y, b->trans_z);
            MTX_Concat43(&m, &mc->transforms[i + n->parent], &mc->transforms[i]);
            if (n->child != 0)
                coop_limb_compose(mc, fb + n->child);
        }
        if (n->sibling == 0)
            return;
        fb += n->sibling;
    }
}
/* daPly_c::update_bone_matrices's comp->update_bones_only() */
void coop_player_anim_bones(dExtAnmModel_c *m) {
    u32 k = coop_limb_mask(&m->data);
#if COOP_PERF
    s_limb_on = k != 0;
    s_limb_t_0 = OS_GetTickLo();
#endif
    s_limb = k & U16_MAX;
    s_limb_mc = &m->data;
    if (s_limb == 0)
        m->update_bones_only();
    else
        coop_limb_sample(&m->data, m->data.model_file->bones, m->file, (u32)(m->curr_frame << 4) >> 16);
}
/* ...and its comp->data.update_verts_using_bones(), with the sampling pass's choice */
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
void coop_player_bone_matrix(ModelParts *mc) {
    u32 skip = mc == s_limb_mc ? s_limb : 0;
    s_limb_mc = 0;
    s_limb = skip;
    if (skip == 0) {
        mc->update_verts_using_bones();
    } else {
        MTX_Identity43_(mc->transforms);
        coop_limb_compose(mc, mc->model_file->bones);
    }
    s_limb = 0;
#if COOP_PERF
    if (s_limb_on) { /* (root motion between the two passes included) */
        g_coop_limb_t[skip != 0] += (u16)(OS_GetTickLo() - s_limb_t_0);
        g_coop_limb_n[skip != 0]++;
    }
    s_limb_on = 0;
#endif
}
#pragma section ITCM end

/* ---- The other player's teleport (st_teleport_main) ----
   Each console runs both players' teleports; the screen's white-out, the
   camera's snap and the touch-screen arrows (with their chime) are this
   console's, for its own player only. The arrows are HUD (d_meter's
   render_bouncing_arrows; the sign's talk reads them for its chime only) and
   already differ per console (the sign and the Bob-omb Buddy set them during
   a talk, which is local). */
static int coop_warp_other(daPly_c *p) {
    return coop_native_running() && p != g_players[0];
}
void coop_warp_snap(daPly_c *p) {
    if (!coop_warp_other(p))
        g_camera->snap_to_player();
}
void coop_warp_bright(daPly_c *p) {
    if (!coop_warp_other(p))
        G2_SetBlendBrightness(63, p->m_state_work);
}
void coop_warp_end(daPly_c *p) {
    if (!coop_warp_other(p)) {
        g_show_touch_screen_arrows = 1;
        sound_play_bank2_2_d(36);
    }
}
void coop_warp_arrows_off(daPly_c *p) {
    if (!coop_warp_other(p))
        g_show_touch_screen_arrows = 0;
}

/* ---- Every player's warp request, the same on every console ----
   A teleport (daWarpkun_c) posts its destination with warp_player(player,
   n); the player's check_warp_request takes it (is_player_warping) and
   st_teleport_main clears it (clear_player_warp). Retail keeps it in the link
   settings byte of this console's own player only: warp_player and
   clear_player_warp do nothing for another one, and is_player_warping reads the
   other's byte, which the co-op's link never fills. So the other player's
   copy here never teleported: it stood on the pad while its owner was
   already at the other end, put there two truths later (a held state). Its
   position at frame F was then not the same everywhere, nor the logic
   culling's cameras built from it (coop_view_frame): an object near either
   place ran on one console only (Bob-omb Battlefield, its 4
   pads: COOP 20 at each, part 2, a Bob-omb's position). In a session
   (COOP_FIX_TPSYNC) each slot's request is kept here, posted and cleared
   by whatever runs it, local player or copy, at the same frame on every
   console. A write is seen from the next session frame on, whatever order
   the actors run in (the pad posts it, the player reads it: their order in
   the actor list is each console's). Retail's byte is still written for
   our own player. Hooked at run time (coop_actor_hooks). */
#include "engine/link/wireless_settings.h"
#include "nitro/mi/mi_memory_ops.h"
#if COOP_FIX_TPSYNC
extern "C" s32 coop_door_frame(void); /* s_sync.F in a session, else -1 (coop_native.cpp) */
extern "C" int coop_sync_has_slot(int slot);
static struct {
    u8 cur, pend;
    s32 pendF;
} s_warp_w[COOP_MAX_PLAYERS];
static s8 s_warp_on; /* a session's requests are kept (0: none since its end) */
/* the slot's request as seen at frame F (-1: not in a session) */
static int coop_warp_slot(int player, s32 F) {
    if (F < 0) {
        if (s_warp_on) {
            MI_CpuClear8(s_warp_w, sizeof(s_warp_w));
            s_warp_on = 0;
        }
        return -1;
    }
    s_warp_on = 1;
    if ((u32)player >= COOP_MAX_PLAYERS || !coop_sync_has_slot(player))
        return -1;
    if (s_warp_w[player].pendF < F || s_warp_w[player].pendF > F + 1) /* (a write before F: seen now) */
        s_warp_w[player].cur = s_warp_w[player].pend;
    return player;
}
static void coop_warp_put(int s, s32 F, u8 v) {
    s_warp_w[s].pend = v;
    s_warp_w[s].pendF = F;
}
extern "C" u8 coop_warp_is_warping(int player) { /* is_player_warping */
    int s = coop_warp_slot(player, coop_door_frame());
    if (s >= 0)
        return s_warp_w[s].cur;
    return (get_link_byte(player, LINK_BYTE_PLAYER) & LINK_PLAYER_WARP_MASK) >> LINK_PLAYER_WARP_SHIFT;
}
extern "C" void coop_warp_warp(int player, int destination) { /* warp_player */
    s32 F = coop_door_frame();
    int s = coop_warp_slot(player, F), v;
    if (s >= 0)
        coop_warp_put(s, F, (u8)(destination & 7));
    if (player != get_local_player_id())
        return;
    v = get_link_byte(player, LINK_BYTE_PLAYER);
    set_link_byte(LINK_BYTE_PLAYER, (u8)((v & ~LINK_PLAYER_WARP_MASK) | (destination << LINK_PLAYER_WARP_SHIFT)));
}
extern "C" void coop_warp_clear(int player) { /* clear_player_warp */
    s32 F = coop_door_frame();
    int s = coop_warp_slot(player, F), v;
    if (s >= 0)
        coop_warp_put(s, F, 0);
    if (player != get_local_player_id())
        return;
    v = get_link_byte(player, LINK_BYTE_PLAYER);
    set_link_byte(LINK_BYTE_PLAYER, (u8)(v & ~LINK_PLAYER_WARP_MASK));
}
/* a session ends or a slot's player leaves: nothing of it is kept */
extern "C" void coop_warp_drop(int slot) {
    if ((u32)slot < COOP_MAX_PLAYERS) {
        s_warp_w[slot].cur = s_warp_w[slot].pend = 0;
        s_warp_w[slot].pendF = 0;
    }
}
#endif
