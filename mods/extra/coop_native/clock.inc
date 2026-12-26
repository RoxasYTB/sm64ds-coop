/* coop_native/clock.inc (G12): the CLOCK actors' phase, the per-actor half
   (coop_world/w_clock.inc: the snapshots and the corrections due).
   dActor_c::before_behavior and after_behavior (mods/game_actor.cpp) come
   through here, in main RAM (the ITCM is full): every actor's update counts
   in its tick (COOP_ACTOR_TICK); while corrections are due, a CLOCK actor
   (a COOP_WCF_TICK profile) ahead of its decider's copy holds a frame, one
   behind runs again right after its update, as w_clock.inc says. Those
   extra updates are its own behavior() once more, each with the random
   stream its decider's copy had at that tick (its session frame then: tick
   + lag), its sounds far (its camera-space place out of reach), its
   particles hidden as an update for another player's alone. What an update
   queues once a frame stays queued once: its colliders (dCc_c::refresh_frame
   pushes each onto the frame's list: twice, a loop the collision pass never
   leaves) are taken off again before each, its shadow (init_model) is not
   queued again (s_shadow_models_rendered, as once the shadows are drawn). */
#include "engine/heap/heap_core.h"
#include "engine/heap/memory_api.h"
extern "C" mHeap::Heap_t *g_game_heap; /* (coop_anim.cpp) the actors' heap */
extern "C" void *coop_spare_alloc(u32 size); /* (coop_anim.cpp) the ARM7 arena's heap, else the sound heap's room */
static struct { /* (one place: Thumb's literals) */
    dActor_c *moreA; /* the actor to run again after its update */
    dCc_c *cc0;      /* the frame's collider list before its update (its own go on top) */
    s16 e;           /* how far behind it is (frames) */
    u8 more;         /* its extra updates */
} s_wn;
static int coop_wclk_gate(dActor_c *a, int r);
static void coop_wclk_runs(dActor_c *a);
static void coop_wclk_cc_back(void);
/* (ARM: mods/game_actor.cpp's bl and b land here) dActor_c::before_behavior's
   gate: coop_sync_cull's (3 run, 2 stop, 0 retail's), then a CLOCK actor's */
extern "C" int coop_wclk_cull(dActor_c *a) {
    int r = coop_sync_cull(a);
    if ((g_coop_wclk_n | g_coop_wclk_cp) != 0 && coop_wclk_is(a->actor_id_value))
        r = coop_wclk_gate(a, r);
    return r;
}
/* dActor_c::after_behavior: its update counted, coop_after_behavior, then
   its extra updates (behind) */
extern "C" void coop_wclk_after_behavior(dActor_c *a, u32 vf_success) {
    if (vf_success != FBASE_PROCESS_SKIPPED)
        COOP_ACTOR_TICK(a)++;
    coop_after_behavior(a, vf_success);
    if (a == s_wn.moreA && vf_success != FBASE_PROCESS_SKIPPED)
        coop_wclk_runs(a);
}
#pragma push
#pragma thumb on /* (the rest: half the bytes) */
extern "C" void coop_wclk_native_frame(void) { /* (classes.inc's coop_world_pkg_frame, after coop_world_frame) */
    s_wn.moreA = 0;
    coop_wclk_frame();
}
/* (r: coop_sync_cull's) 3: run it (n more updates after, s_wn.more), 2: hold
   it a frame (ahead). Stopped by the players' view (its decider's copy too)
   while a correction is due: its lag one more, as its decider's; behind, its
   updates due run now, unseen, and none of their colliders stays (it stands
   still this frame) */
static int coop_wclk_gate(dActor_c *a, int r) {
    int n;
    if (r != 3) {
        if (r == 2 && g_coop_wclk_n != 0 && COOP_WCLK_STOPPED(a) && (n = coop_wclk_fix(a, &s_wn.e, 1)) > 0) {
            s_wn.more = (u8)n;
            s_wn.cc0 = dCc_c::s_list_head;
            coop_wclk_runs(a);
            coop_wclk_cc_back();
        }
        return r;
    }
    if (g_coop_wclk_cp != 0 && coop_wclk_held(a)) {
        g_coop_wclk_st[4]++;
        return 2; /* (its state is coming: w_clock.inc's copy) */
    }
    if (g_coop_wclk_n == 0)
        return 3;
    n = coop_wclk_fix(a, &s_wn.e, 0);
    if (n < 0) {
        g_coop_wclk_st[4]++;
        return 2;
    }
    if (s_wn.e != 0 && s_rng_own) { /* (behind: this update's stream is its decider's at this tick, e frames ago) */
        u8 fx = s_fx_hid;
        s32 F = COOP_HOT.F;
        COOP_RNG_BACK();
        s_fx_hid = fx;
        COOP_HOT.F = F - s_wn.e;
        coop_sync_rng(a);
        COOP_HOT.F = F;
    }
    if (n > 0) {
        s_wn.moreA = a;
        s_wn.more = (u8)n;
        s_wn.cc0 = dCc_c::s_list_head;
    }
    return 3;
}
static void coop_wclk_cc_back(void) { /* (its colliders, queued by its last update, off the list again) */
    dCc_c *c = dCc_c::s_list_head;
    int k;
    for (k = 0; c != 0 && c != s_wn.cc0 && k < 32; k++) {
        dCc_c *n = c->next;
        c->prev = c->next = 0;
        c = n;
    }
    dCc_c::s_list_head = s_wn.cc0;
    if (s_wn.cc0 != 0)
        s_wn.cc0->prev = 0;
}
static void coop_wclk_runs(dActor_c *a) {
    FxVec3 cs = a->m_cam_space_pos;
    s32 F = COOP_HOT.F, k = 0;
    int n = s_wn.more;
    u8 shad = s_shadow_models_rendered;
    s_wn.moreA = 0;
    s_shadow_models_rendered = 1;
    while (n-- > 0 && !a->should_be_killed) {
        coop_wclk_cc_back();
        a->m_prev_pos = a->m_pos;
        a->m_cam_space_pos.x = a->m_cam_space_pos.y = a->m_cam_space_pos.z = S32_MAX; /* (its sounds: unheard) */
        g_closest_player_cache = 0;
        coop_fx_hide(a, 0);
        COOP_HOT.F = F - s_wn.e + ++k; /* (its decider's frame at this tick: its stream then) */
        if (a->m_death_table_id >= 0)
            coop_sync_rng(a);
        COOP_HOT.F = F;
        a->behavior();
        COOP_RNG_BACK();
        COOP_ACTOR_TICK(a)++;
        g_coop_wclk_st[5]++;
    }
    s_shadow_models_rendered = shad;
    a->m_cam_space_pos = cs;
}
#if COOP_WCLK_COPY
/* (w_clock.inc's copy out) a block while a CLOCK actor's state goes out: the
   ARM7 arena's or the sound heap's room, else the actors' heap with 8 KB
   left (0: no copy this time, asked again) */
extern "C" void *coop_wclk_buf(u32 size) {
    void *p = coop_spare_alloc(size);
    if (p == 0 && g_game_heap != 0 && g_game_heap->v_max_allocatable_size() >= size + 8192)
        p = g_game_heap->v_allocate(size, 4);
    return p;
}
extern "C" void coop_wclk_buf_free(void *p) {
    if (p != 0)
        Memory::deallocate(p, Memory::root_heap_ptr); /* (coop_anim_heap_free: back to the heap it came from) */
}
#endif
#pragma pop
