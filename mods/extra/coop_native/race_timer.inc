/* coop_native.cpp's part: the slide's race timer (Princess's Secret Slide), one for the whole session. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* Issue #43. g_race_timer (course_timer.cpp) counts the hardware clock from
   the frame a player's floor is the race start (surface type 15) until one's
   is the goal (16): under 21 s, a star there. Each console counted its own
   from that frame, so a player who came in mid-slide (a session that began
   with the other one on its way down) had a timer of its own, started at its
   own start; the consoles' clocks also part over a session (a frame held
   here, one paused there: the pause stops it on its console only), and the
   21 s line could fall between two consoles: a star on one only.
   Under a session the timer counts frames, the same ones on every console:
   one each session frame while it runs (coop_race_frame, at the frame's
   start), nothing for a pause. The newcomer takes the timer of the console
   whose world it takes, in that world's stream (its first section, of the
   spawned actors' kind: the same bytes applied on both at the same frame):
   from then the slide has one timer, and the star its one run, whoever
   reaches the goal. Alone, the retail clock again (from where the frames
   left it). */
#include "game/stage/course_timer.h"
#include "nitro/os/os_ticks.h"
extern "C" CourseTimer g_race_timer;
extern "C" u8 g_show_race_timer;
extern "C" char _ZN11CourseTimer8get_timeEv[], _ZN11CourseTimer10stop_timerEv[], _ZN11CourseTimer11start_timerEv[], _ZN11CourseTimer11reset_timerEv[];
#define COOP_RACE_TPF 17506 /* hardware clock ticks / 64 in a game frame (two vblanks at 59.8261 Hz) */
#define COOP_RACE_LEN 12
static struct {
    u8 on;       /* frames, not the clock: a session runs */
    u8 out;      /* first one: this transfer's race section made */
    s32 F;       /* the session frame last counted */
    u32 n;       /* frames counted (the time while it runs) */
} s_race;
/* frames <-> the clock (a session's start and end, wherever the timer is) */
static void coop_race_to_frames(CourseTimer *t) {
    s64 v = t->m_is_running ? (s64)OS_GetTick() - t->m_time : t->m_time;
    s_race.n = (u32)(v / COOP_RACE_TPF);
    s_race.F = s_sync.F;
    s_race.on = 1;
    if (!t->m_is_running)
        t->m_time = (s64)s_race.n * COOP_RACE_TPF;
}
static void coop_race_to_clock(CourseTimer *t) {
    s_race.on = 0;
    t->m_time = (s64)s_race.n * COOP_RACE_TPF;
    if (t->m_is_running)
        t->m_time = (s64)OS_GetTick() - t->m_time;
}
static int coop_race_frames(CourseTimer *t) {
    if (t != &g_race_timer)
        return 0;
    if (coop_native_running()) {
        if (!s_race.on)
            coop_race_to_frames(t);
        return 1;
    }
    if (s_race.on)
        coop_race_to_clock(t);
    return 0;
}
#if COOP_NOLS
/* 1.4 (WP-R): each player's own timer (each console counts for its own
   player: no transfer). The slide's goal is our player's stop_timer (in its
   update: COOP_HOT.nsCur), its get_time just after, the star's 21 s test
   (daPly_c::check_ground_events): ours comes out and goes out, or none of
   ours while one is out here (coop_world/w_race.inc). */
#define COOP_RACE_21S 10996775 /* (retail's test, (t << 6) / 33513982 <= 20: t at most this) */
#ifndef COOP_WR_SLIDE_LIMIT
#define COOP_WR_SLIDE_LIMIT COOP_RACE_21S /* (a lab build only may raise it: the star after a slower run) */
#endif
static u8 s_race_goal;
extern "C" int coop_wr_slide_star(const FxVec3 *at); /* (coop_world/w_race.inc) 0: one is out here, none of ours */
static s64 coop_race_goal(s64 v) {
    daPly_c *me = coop_world_player(coop_world_me());
    s_race_goal = 0;
    if (me != 0 && v >= 0 && v <= COOP_WR_SLIDE_LIMIT) {
        FxVec3 at = me->m_pos;
        at.y += 130 << 12;
        if (!coop_wr_slide_star(&at))
            return (s64)COOP_RACE_21S * 2; /* (past 21 s: retail puts none) */
#if COOP_WR_SLIDE_LIMIT != COOP_RACE_21S
        return COOP_RACE_21S; /* (the lab build's slower run: retail's test passes) */
#endif
    }
    return v;
}
/* a START played late (w_race.inc): our timer, running, from the race's start */
extern "C" void coop_race_since(u32 frames) {
    if (coop_race_frames(&g_race_timer) && g_race_timer.m_is_running) {
        s_race.n = frames;
        s_race.F = s_sync.F;
    }
}
#endif
extern "C" s64 coop_race_get(CourseTimer *t) {
    s64 v;
    if (coop_race_frames(t))
        v = t->m_is_running ? (s64)s_race.n * COOP_RACE_TPF : t->m_time;
    else if (!t->m_is_running)
        v = t->m_time;
    else
        v = (s64)OS_GetTick() - t->m_time;
#if COOP_NOLS
    if (s_race_goal && t == &g_race_timer)
        v = coop_race_goal(v);
#endif
    return v;
}
extern "C" void coop_race_stop(CourseTimer *t) {
#if COOP_NOLS
    if (t == &g_race_timer && t->m_is_running && !g_game_paused && coop_world_on() &&
        COOP_HOT.nsCur == (dActor_c *)coop_world_player(coop_world_me()))
        s_race_goal = 1; /* (our player's goal, in its update: its 21 s test next) */
#endif
    if (coop_race_frames(t)) {
        /* the pause menu's stop (g_game_paused just set): the world goes
           on under a session, the timer with it */
        if (!t->m_is_running || g_game_paused)
            return;
        t->m_is_running = 0;
        t->m_time = (s64)s_race.n * COOP_RACE_TPF;
        coop_log(311, s_sync.F, (int)s_race.n, 0);
        return;
    }
    if (!t->m_is_running)
        return;
    t->m_is_running = 0;
    t->m_time = (s64)OS_GetTick() - t->m_time;
}
extern "C" void coop_race_start(CourseTimer *t) {
    if (coop_race_frames(t)) {
        if (t->m_is_running)
            return; /* (the pause menu's start: it never stopped) */
        s_race.n = (u32)(t->m_time / COOP_RACE_TPF);
        s_race.F = s_sync.F;
        t->m_is_running = 1;
        coop_log(312, s_sync.F, (int)s_race.n, 0);
        return;
    }
    t->m_is_running = 1;
    t->m_time = (s64)OS_GetTick() - t->m_time;
}
extern "C" void coop_race_reset(CourseTimer *t) {
    t->m_is_running = 0;
    t->m_time = 0;
    if (t == &g_race_timer)
        s_race.n = 0;
}
#if !COOP_NOLS /* (no lockstep: no world transfer, its race section with it) */
static void coop_race_out_clear(void) { s_race.out = 0; }
#endif
static void coop_hook(void *fn, void *to, u32 *tramp); /* (caps.inc) */
static void coop_race_hooks(void) {
    coop_hook(_ZN11CourseTimer8get_timeEv, (void *)&coop_race_get, 0);
    coop_hook(_ZN11CourseTimer10stop_timerEv, (void *)&coop_race_stop, 0);
    coop_hook(_ZN11CourseTimer11start_timerEv, (void *)&coop_race_start, 0);
    coop_hook(_ZN11CourseTimer11reset_timerEv, (void *)&coop_race_reset, 0);
}
/* each session frame's start, before the stage runs (coop_sync_step) */
static void coop_race_frame(s32 F) {
    if (!coop_race_frames(&g_race_timer))
        return;
    if (F != s_race.F) {
        if (g_race_timer.m_is_running)
            s_race.n += (u32)(F - s_race.F > 0 ? F - s_race.F : 1);
        s_race.F = F;
    }
}
#if !COOP_NOLS
/* The first one's race section, made at frame F (coop_transfer_generate):
   id -3, then shown, running, the frames counted, the frame they count to. */
static int coop_race_fill(u8 *out) {
    u32 n;
    coop_race_frames(&g_race_timer);
    n = s_race.n; /* (as counted up to frame s_race.F, that frame's start) */
    out[0] = (u8)COOP_RACE_ID;
    out[1] = (u8)((u16)COOP_RACE_ID >> 8);
    out[2] = g_show_race_timer;
    out[3] = g_race_timer.m_is_running;
    out[4] = (u8)n;
    out[5] = (u8)(n >> 8);
    out[6] = (u8)(n >> 16);
    out[7] = (u8)(n >> 24);
    out[8] = (u8)s_race.F;
    out[9] = (u8)(s_race.F >> 8);
    out[10] = (u8)(s_race.F >> 16);
    out[11] = (u8)(s_race.F >> 24);
    return COOP_RACE_LEN;
}
/* ...applied at the same frame on every console of the transfer: the
   first one keeps its own (the same, counted since), the others take it */
static int coop_race_take(const u8 *d, int len) {
    u32 n;
    s32 f;
    if (len < COOP_RACE_LEN)
        return -1;
    if (s_transfer.role == 1 || !coop_race_frames(&g_race_timer))
        return COOP_RACE_LEN;
    n = (u32)d[4] | (u32)d[5] << 8 | (u32)d[6] << 16 | (u32)d[7] << 24;
    f = (s32)((u32)d[8] | (u32)d[9] << 8 | (u32)d[10] << 16 | (u32)d[11] << 24);
    if (d[3] && s_race.F > f)
        n += (u32)(s_race.F - f); /* (its frames since: the first one's count at this frame, counted before the chunks) */
    coop_log(313, s_sync.F, (int)n, d[2] * 10 + d[3]);
    g_show_race_timer = d[2];
    g_race_timer.m_is_running = d[3];
    g_race_timer.m_time = d[3] ? 0 : (s64)n * COOP_RACE_TPF;
    s_race.n = n;
    return COOP_RACE_LEN;
}
#endif /* !COOP_NOLS */
