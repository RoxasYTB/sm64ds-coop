/* coop_native.cpp's part: the camera rule (WP-S, user 26/12). Included by coop_native.cpp in its place
   (one translation unit: not built alone).
   A cinematic plays on the console of the player who set it off; the other consoles see what it does
   (a star coming out and flying to its spot, the Chain Chomp breaking free, a key, a boss going down)
   with their own camera and controls. Under a session no update mask stops an actor (coop_sync_cull
   runs or stops each one itself, retail's gate is skipped): what reached the others was the camera
   taken (a star's or a key's step_camera_cutscene, a boss's set_flag_3, set_look_at, set_pos, its
   focus), the masks' other effects (the pause refused while one is up, a star switch's clock stopped
   for its star's cutscene) and the talks and locks a nearest player gets.
   An actor's COOP_ACTOR_CINE byte names that player (coop_world.h). Its update, on another console
   than that player's ("quiet"): the camera as it found it after it (its hold bit, its look and place,
   its focus and framed actor, the cannon view and its circle), and its star cutscene hold (the one mask
   its kind sets and reads) hidden from the rest of our world: the quiet actors alone see it, as their
   trigger's world does there (a star's camera steps run to their end, a switch's clock stops as long as
   there).
   COOP_CINE_NEAR: closest_player is that player in its update: its puppet on the other consoles (a lock
   or a talk retail gives its nearest player goes to the puppet, whose own console plays it; G7a refuses
   it here), our own player on its own console (its talk there even with a puppet nearer; B3, 15:10).
   Out of a session every cinematic is ours: a mark left by a session gone is cleared at its update.
   A star or a key born while such a context runs takes it (coop_cine_born): an event from that player
   (coop_world_in), a hit of its played here (cc.inc), an update of an actor it set off. Our player's
   own meeting with an actor makes it ours again (cc.inc's coop_cc_out). */
#include "game/camera/camera.h"
#include "engine/task/frame_counters.h"
extern dCamera_c *g_camera;
extern unsigned int g_next_actor_update_mask;
extern struct dFdBrightness_c *g_transition_fader; /* (game_decls.h's) */
extern "C" {
u8 g_coop_cine_ctx;
}
typedef struct { s32 w[6]; } CoopCineCam;      /* (dCamera_c's lookAt then pos: one block; plain words, no destructor) */
typedef struct { dActor_c *a[2]; } CoopCineFoc; /* (its m_framed_actor then m_focus_actor) */
static struct {
    dActor_c *cur; /* the quiet actor whose update runs (0: none) */
    u32 real;      /* g_next_actor_update_mask's star cutscene bit before it */
    CoopCineCam cam;
    CoopCineFoc foc;
    u32 hold;      /* the camera's script hold bit */
    struct dFdBrightness_c *fd; /* g_transition_fader: in the cannon view, its circle */
    u8 view;       /* g_in_cannon_view (set_flag_3 ends the cannon view's wipe: the view, its circle) */
    u8 vm, vmAcc;  /* a quiet actor holds the star cutscene: last frame's, this frame's */
    u8 F;          /* (g_global_timer's low byte: the frame vm is from; it runs out of a session too) */
} s_cine;
#define COOP_CINE_CUT ACTOR_UPDATE_MASK_STAR_CUTSCENE /* (a star's and a key's: daStar_c, daObjKey_c) */
#define COOP_CINE_STAR_SEQ_NONE 0xffff                 /* (power_star.cpp STAR_CAM_SEQ_NONE) */
/* (coop_sync_cull, first: an actor with a mark, or a context left set) */
#pragma push
#pragma thumb on /* (rare: an actor with a mark, a context; half the bytes) */
#pragma dont_inline on
static void coop_cine_in(dActor_c *a) {
    dCamera_c *c = g_camera;
    u8 k = COOP_ACTOR_CINE(a), t = (u8)(k & 7);
    if (k & COOP_CINE_PUP)
        s_star_puppet = a->unique_id; /* (WP-S 29/12, x134: a star in another player's hands here, its update its
                                         picture's, coop_sync_cull's next test: coop_star_puppet) */
    if (t != 0 && (!coop_world_on() ||
                   (a->actor_id_value == PROFILE_STAR && ((daStar_c *)a)->m_player != 0 && ((daStar_c *)a)->m_player == g_players[0]))) {
        COOP_ACTOR_CINE(a) = k = (u8)(k & (COOP_CINE_HOLD | 0x70)); /* (our player took it: its collection's cinematic ours; no
                                                                        session: all ours. A picture's mark kept, x134) */
        t = 0;
    }
    g_coop_cine_ctx = t;
    if (k & COOP_CINE_NEAR) { /* (its nearest player: that one, our own on its own console) */
        daPly_c *p = coop_world_player(t - 1);
        if (p != 0)
            g_closest_player_cache = p;
    }
    if (t == 0 || t == (u8)(coop_world_me() + 1) || c == 0) {
        if (k & COOP_CINE_HOLD) { /* ours now (our player met it): its hidden hold ends, its camera steps with it */
            COOP_ACTOR_CINE(a) = (u8)(k & ~COOP_CINE_HOLD);
            if (a->actor_id_value == PROFILE_STAR)
                ((daStar_c *)a)->m_cam_seq = COOP_CINE_STAR_SEQ_NONE;
        }
        return;
    }
    if (s_cine.F != (u8)g_global_timer) {
        s_cine.F = (u8)g_global_timer;
        s_cine.vm = s_cine.vmAcc;
        s_cine.vmAcc = 0;
    }
    s_cine.cur = a;
    s_cine.real = g_next_actor_update_mask & COOP_CINE_CUT;
    if ((k & COOP_CINE_HOLD) || s_cine.vm)
        g_next_actor_update_mask |= COOP_CINE_CUT;
    s_cine.cam = *(CoopCineCam *)&c->lookAt;
    s_cine.foc = *(CoopCineFoc *)&c->m_framed_actor;
    s_cine.hold = c->m_flags & CAMERA_FLAG_SCRIPT_HOLD;
    s_cine.view = g_in_cannon_view;
    s_cine.fd = g_transition_fader;
}
/* (coop_after_behavior, while a context is set) */
static void coop_cine_out(fBase_c *b) {
    dActor_c *a = s_cine.cur;
    dCamera_c *c = g_camera;
    u32 m = g_next_actor_update_mask;
    u8 k;
    int added, keep;
    g_coop_cine_ctx = 0;
    if ((void *)b != (void *)a || a == 0)
        return;
    s_cine.cur = 0;
    k = COOP_ACTOR_CINE(a);
    if (c != 0) {
        *(CoopCineCam *)&c->lookAt = s_cine.cam;
        *(CoopCineFoc *)&c->m_framed_actor = s_cine.foc;
        c->m_flags = (c->m_flags & ~(u32)CAMERA_FLAG_SCRIPT_HOLD) | s_cine.hold;
        g_in_cannon_view = s_cine.view;
        if (s_cine.view) /* (a talk's hold_for_script, a held Ukiki's on its carrier's puppet: our circle back) */
            g_transition_fader = s_cine.fd;
    }
    /* its hold: what it set now, or kept of its own (shown to it, not ours: not its) */
    added = s_cine.real == 0 && ((k & COOP_CINE_HOLD) || s_cine.vm);
    keep = (m & COOP_CINE_CUT) != 0 && (added ? (k & COOP_CINE_HOLD) != 0 : s_cine.real == 0);
    COOP_ACTOR_CINE(a) = (u8)((k & ~COOP_CINE_HOLD) | (keep ? COOP_CINE_HOLD : 0));
    if (keep)
        s_cine.vmAcc = 1;
    g_next_actor_update_mask = (m & ~COOP_CINE_CUT) | s_cine.real;
}
#pragma dont_inline reset
#pragma pop
/* (coop_before_init) a star or a key born in a context: its trigger's */
static inline void coop_cine_born(dActor_c *a) {
    if (g_coop_cine_ctx != 0 && (a->actor_id_value == PROFILE_STAR || a->actor_id_value == PROFILE_OBJ_KEY))
        COOP_ACTOR_CINE(a) = g_coop_cine_ctx;
}
