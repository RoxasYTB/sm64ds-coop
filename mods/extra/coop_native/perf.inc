/* coop_native.cpp's part: the frame's timings on the bottom screen and in the log (debug builds). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
#if COOP_PERF
#include "nitro/os/os_irq_vblank.h"
#include "nitro/os/os_ticks.h"
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#include "engine/math/calc.h"
#include "engine/render/sprite_oam.h"
/* ProcessTree::CallbackList, whose run_callbacks the timed loop below calls (FManagerC::m_connect_manage):
   game/framework/process_manager.h only declares it, and the decomp defines it in
   src/game/framework/process_tree_node.cpp, not in a header. Its definition here, the same token for token */
namespace ProcessTree {
struct CallbackList {
    fBase_c::SceneTreeNode* head;
    fBase_c::process_function callback;

    CallbackList(fBase_c::process_function& p)
    {
        callback = p;
        head = 0;
    }
    int run_callbacks();
};
}
/* Every 64 game frames (~2 s at 30 fps), on the bottom screen:
     row 1: vblanks lost in the window (a game frame is 2 vblanks; each one
            more is a dropped picture), the worst frame (vblanks), the mean
            and the worst wait for the other console (% of a 30 fps frame);
     row 2: logic and draw (mean, % of a 30 fps frame), the worst logic+draw
            frame (%), and the vblanks lost since the level began.
   All of it in 32 bits: a long hitch shows as long. */
#define COOP_PF_WIN 64
static u32 s_perf_vblank, s_perf_lost, s_perf_lost_all, s_perf_vblank_max, s_perf_n;
static u32 s_perf_wait, s_perf_wait_max, s_perf_wait_now;
static u16 s_perf_show[8];
static u32 s_perf_e, s_perf_d, s_perf_sync, s_perf_ed_max;
static u8 s_perf_level;
static u16 s_perf_sync_0;
static u32 s_perf_collision, s_perf_shadow, s_perf_shadow_n, s_perf_shadow_cut; /* touch pass, shadows: ticks; shadows queued, left out */
/* Spike log (100-103): a frame that took more than its 2 vblanks, or whose
   link step waited over COOP_PF_SPW ticks, gets one record, by session frame F
   (the same F on both consoles: host and guest records pair up), times in
   tenths of % of a 30 fps frame (17,455 ticks):
     100 F vblanks total       (F -1: the link step did not finish that frame)
     101 execute draw wait     (wait: the link step holding for the other's input)
     102 step loads gx         (step: the link step without its wait; loads:
                                coop_load_file, any phase; gx: MI_SendGXCommand,
                                inside draw)
     103 other cdc dropped     (cdc: main_loop's delete+create+connect; other:
                                total minus execute, draw, cdc, wait and step:
                                the vblank wait, input, sound, scene spawn, the
                                perf bookkeeping; dropped: records not written,
                                since boot)
   At most 4 records per 64 frames, at most 2 of them for a wait alone. A
   frame runs from one coop_perf_frame (the link step's start) to the next. */
#define COOP_PF_SPW 873 /* 5 % */
static u32 s_perf_t_0, s_perf_t_actors, s_perf_t_step, s_perf_frame_e, s_perf_frame_d, s_perf_frame_c, s_perf_spawn_drop;
static u32 s_perf_index, s_perf_fingerprint; /* (log 104) this frame's world-transfer indexing and fingerprints, ticks */
static u32 s_perf_s[10]; /* (log 212-214) the link step's sections, tick stamps */
static u32 s_perf_w[4]; /* (log 215) the apply's parts: chunks written, chunks, fingerprints, manager (ticks) */
static u32 s_perf_k[4]; /* (log 226) in the chunks: spawned section, makes, blocks (ticks), blocks written */
static u32 s_perf_b[4]; /* (log 228) in the blocks: setup ticks, word-loop ticks, words changed, uid searches */
static u32 s_perf_m[5]; /* (log 217) send..merge: publish, wx publish, pace, ns merge, wx merge+tick+kill (stamps) */
static s32 s_perf_step_f;
static u16 s_perf_spawn_window;
static u8 s_perf_spawn_n, s_perf_spawn_wait_n;
extern "C" void coop_profile_take(u32 *ld, u32 *gx); /* coop_prof.cpp */
extern "C" void coop_profile_frame(void);
static int coop_perf_t(u32 t) { /* ticks -> tenths of % of a 30 fps frame */
    u32 v = t < 4000000u ? t * 1000u / 17455u : t / 17455u * 1000u;
    return (int)(v > 999999u ? 999999u : v);
}
static void coop_perf_spike(u32 d, u32 now) {
    u32 tot = now - s_perf_t_0, wait = s_perf_wait_now, step = 0, ld, gx, sum, oth;
    s32 F = -1;
    coop_profile_take(&ld, &gx);
    if (s_perf_t_step != 0) {
        step = s_perf_t_step - s_perf_t_actors;
        step = step > wait ? step - wait : 0;
        F = s_perf_step_f;
    }
    sum = s_perf_frame_e + s_perf_frame_d + s_perf_frame_c + wait + step;
    oth = tot > sum ? tot - sum : 0;
    if (s_perf_t_0 != 0 && d < 600 && (d > 2 || wait > COOP_PF_SPW)) {
        if (s_perf_spawn_n < 4 && (d > 2 || s_perf_spawn_wait_n < 2)) {
            s_perf_spawn_n++;
            if (d <= 2)
                s_perf_spawn_wait_n++;
            coop_log(100, F, (int)d, coop_perf_t(tot));
            coop_log(101, coop_perf_t(s_perf_frame_e), coop_perf_t(s_perf_frame_d), coop_perf_t(wait));
            coop_log(102, coop_perf_t(step), coop_perf_t(ld), coop_perf_t(gx));
            coop_log(103, coop_perf_t(oth), coop_perf_t(s_perf_frame_c), (int)(s_perf_spawn_drop % 1000000));
            coop_log(201, F, coop_perf_t(s_perf_index), coop_perf_t(s_perf_fingerprint)); /* 201 F index fingerprints */
            /* 212-214 the step's parts: blob, capture, hash | send+merge+tick, after-wait, players | meeting, records..repair, apply */
            coop_log(212, coop_perf_t((u16)(s_perf_s[1] - s_perf_s[0])), coop_perf_t((u16)(s_perf_s[2] - s_perf_s[1])), coop_perf_t((u16)(s_perf_s[3] - s_perf_s[2])));
            coop_log(213, coop_perf_t((u16)(s_perf_s[4] - s_perf_s[3])), coop_perf_t((u16)(s_perf_s[6] - s_perf_s[5])), 0);
            coop_log(214, coop_perf_t((u16)(s_perf_s[7] - s_perf_s[6])), coop_perf_t((u16)(s_perf_s[8] - s_perf_s[7])), coop_perf_t((u16)(s_perf_s[9] - s_perf_s[8])));
            coop_log(215, (int)s_perf_w[0] * 10000 + coop_perf_t(s_perf_w[1]), coop_perf_t(s_perf_w[2]), coop_perf_t(s_perf_w[3]));
            coop_log(226, coop_perf_t(s_perf_k[0]), coop_perf_t(s_perf_k[1]), (int)s_perf_k[3] * 10000 + coop_perf_t(s_perf_k[2]));
            coop_log(228, coop_perf_t(s_perf_b[0]) * 1000 + coop_perf_t(s_perf_b[1]), (int)s_perf_b[2], (int)s_perf_b[3]);
            coop_log(227, coop_perf_t((u16)(s_perf_m[1] - s_perf_s[3])) * 1000 + coop_perf_t((u16)(s_perf_m[2] - s_perf_m[1])),
                     coop_perf_t((u16)(s_perf_m[3] - s_perf_m[2])) * 1000 + coop_perf_t((u16)(s_perf_m[4] - s_perf_m[3])), coop_perf_t((u16)(s_perf_s[4] - s_perf_m[4])));
        } else {
            s_perf_spawn_drop++;
        }
    }
    if (++s_perf_spawn_window >= 64) {
        s_perf_spawn_window = 0;
        s_perf_spawn_n = s_perf_spawn_wait_n = 0;
    }
    s_perf_t_0 = now;
    s_perf_t_step = 0;
    s_perf_frame_e = s_perf_frame_d = s_perf_frame_c = 0;
    s_perf_index = s_perf_fingerprint = 0;
}
/* coop_sync_step's end (COOP_PF_STEPEND, before g_num_players = 2): the frame F it ran */
static void coop_perf_step_end(void) {
    s_perf_t_step = (u32)OS_GetTick() | 1;
    s_perf_step_f = s_sync.F;
}
#define COOP_PF_STEPEND() coop_perf_step_end()
/* Two players (log 80, every 256 frames: 80 kind time n). Kinds 0-2:
   updates that ran 0 for the other player alone (coop_fx_hide's test: out of
   this camera and not kept by our view), 1 in a room neither player stands
   in, 2 of the other player; time in tenths of % of a frame (mean), n the
   updates per frame times 10. Kinds 3-4: the other player's two bone passes
   (coop_two.cpp) 3 with its limbs left out, 4 whole; time in ticks per
   frame (mean, 1 tick = 64 cycles), n the frames. */
static const dActor_c *s_perf_oth_a; /* the actor coop_fx_hide was asked for */
static u32 s_perf_2_t[3], s_perf_2_n[3];
extern "C" u32 g_coop_limb_t[2];
extern "C" u16 g_coop_limb_n[2];
static void coop_perf_two(const dActor_c *a, u16 t) {
    daPly_c *p0 = g_players[0], *p1 = g_players[1];
    if (a == s_perf_oth_a) {
        s_perf_2_t[0] += t;
        s_perf_2_n[0]++;
    }
    if (a->m_area_id >= 0 && p0 != 0 && p1 != 0 && a->m_area_id != p0->m_area_id && a->m_area_id != p1->m_area_id) {
        s_perf_2_t[1] += t;
        s_perf_2_n[1]++;
    }
    if (a == (const dActor_c *)(void *)p1) {
        s_perf_2_t[2] += t;
        s_perf_2_n[2]++;
    }
}
static void coop_perf_two_log(void) {
    int k;
    if ((s_perf_2_n[0] | s_perf_2_n[1] | s_perf_2_n[2] | g_coop_limb_n[0] | g_coop_limb_n[1]) != 0) {
        for (k = 0; k < 3; k++)
            coop_log(80, k, (int)(s_perf_2_t[k] / 4474), (int)(s_perf_2_n[k] * 10 / 256));
        for (k = 1; k >= 0; k--)
            coop_log(80, 4 - k, g_coop_limb_n[k] ? (int)(g_coop_limb_t[k] / g_coop_limb_n[k]) : 0, g_coop_limb_n[k]);
    }
    MI_CpuClear8(s_perf_2_t, sizeof(s_perf_2_t));
    MI_CpuClear8(s_perf_2_n, sizeof(s_perf_2_n));
    g_coop_limb_t[0] = g_coop_limb_t[1] = 0;
    g_coop_limb_n[0] = g_coop_limb_n[1] = 0;
}
/* per actor kind (actor_id_value): Behavior and Render ticks over 256 frames */
#define COOP_ACN 512
static u32 s_actors_e[COOP_ACN], s_actors_d[COOP_ACN];
static u16 s_actors_n[COOP_ACN], s_actors_frame;
static u16 s_actors_t_0, s_actors_r_0;
static const void *s_actors_current, *s_actors_r_current;
static void coop_actors_top(u32 *t, int code) {
    int k, i, best;
    u32 all = 0;
    for (i = 0; i < COOP_ACN; i++)
        all += t[i];
    coop_log(code, -1, (int)(all / 4474), 0); /* tenths of % of a 30 fps frame */
    for (k = 0; k < 8; k++) {
        best = 0;
        for (i = 1; i < COOP_ACN; i++)
            if (t[i] > t[best])
                best = i;
        if (t[best] == 0)
            break;
        coop_log(code, best, (int)(t[best] / 4474), s_actors_n[best] >> 8);
        t[best] = 0;
    }
}
static void coop_actors_dump(void);
static void coop_actors_frame(void) {
    if (++s_actors_frame >= 256) {
        s_actors_frame = 0;
        coop_actors_dump();
    }
    coop_profile_frame(); /* the sampler and the load/GX timers (coop_prof.cpp) */
    s_perf_t_actors = (u32)OS_GetTick(); /* the frame's perf bookkeeping ends, the link step's time starts */
}
static void coop_actors_dump(void) {
    coop_log(19, (int)(s_perf_collision / 4474), (int)(s_perf_shadow / 4474), (int)(s_perf_shadow_cut * 1000 / (s_perf_shadow_n + 1)));
    s_perf_collision = s_perf_shadow = s_perf_shadow_n = s_perf_shadow_cut = 0;
    if (g_camera != 0 && g_players[0] != 0) { /* the real camera, for COOP_CAM_D */
        FxVec3 *c = &g_camera->pos;
        daPly_c *q = g_players[0];
        s32 dx = (c->x - q->m_pos.x) >> 12, dz = (c->z - q->m_pos.z) >> 12;
        u32 n = (u32)(dx * dx + dz * dz), r = 0, bit = 1u << 30;
        while (bit > n)
            bit >>= 2;
        for (; bit != 0; bit >>= 2) { /* integer square root */
            if (n >= r + bit) {
                n -= r + bit;
                r = (r >> 1) + bit;
            } else
                r >>= 1;
        }
        coop_log(92, (int)r, (c->y - q->m_pos.y) >> 12, (int)(s16)(vec3_horz_angle(&q->m_pos, c) - (s16)s_sync.camYaw[0]));
    }
    coop_actors_top(s_actors_e, 90);
    coop_actors_top(s_actors_d, 91);
    coop_perf_two_log();
    MI_CpuClear8(s_actors_e, sizeof(s_actors_e));
    MI_CpuClear8(s_actors_d, sizeof(s_actors_d));
    MI_CpuClear8(s_actors_n, sizeof(s_actors_n));
}
/* FManagerC::main_loop again, timed: execute (the actors' logic) and draw. */
#include "game/framework/process_manager.h"
namespace ProcessTree {
struct Thing { /* as in fListNode.cpp */
    fBase_c::SceneTreeNode *head;
    fBase_c::process_function callback;
    int run_callbacks();
};
}
namespace ProcessList {
struct ProcessListDescriptor {
    void *run_each_node();
};
}
extern "C" char _ZN9FManagerC9main_loopEv[];
static void coop_perf_main_loop(void) {
    u32 ta, t0, t1, t2, tb; /* (32 bits: a long frame shows as long) */
    ta = (u32)OS_GetTick();
    FManagerC::m_now_loop_proc = FManagerC::DELETE;
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_delete_manage)->run_each_node();
    FManagerC::m_now_loop_proc = FManagerC::CREATE;
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_create_manage)->run_each_node();
    FManagerC::m_now_loop_proc = FManagerC::EXECUTE;
    t0 = (u32)OS_GetTick();
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_execute_manage)->run_each_node();
    t1 = (u32)OS_GetTick();
    FManagerC::m_now_loop_proc = FManagerC::DRAW;
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_draw_manage)->run_each_node();
    t2 = (u32)OS_GetTick();
    FManagerC::m_now_loop_proc = FManagerC::CONNECT;
    FManagerC::m_connect_manage.run_callbacks();
    FManagerC::m_now_loop_proc = FManagerC::NONE;
    tb = (u32)OS_GetTick();
    s_perf_e += t1 - t0;
    s_perf_d += t2 - t1;
    if (t2 - t0 > s_perf_ed_max)
        s_perf_ed_max = t2 - t0;
    s_perf_frame_e += t1 - t0; /* this frame's (spike log) */
    s_perf_frame_d += t2 - t1;
    s_perf_frame_c += (t0 - ta) + (tb - t2);
}
static void coop_perf_frame(void) {
    u32 vb = OS_GetVBlankCount(), d = vb - s_perf_vblank;
    s_perf_vblank = vb;
    coop_perf_spike(d, (u32)OS_GetTick()); /* the frame that ended (before its wait is taken below) */
    if (d > 2 && d < 600) {
        s_perf_lost += d - 2;
        s_perf_lost_all += d - 2;
    }
    if (d < 600 && d > s_perf_vblank_max)
        s_perf_vblank_max = d;
    if ((u8)coop_my_level() != s_perf_level) { /* a new level: the total starts again */
        s_perf_level = (u8)coop_my_level();
        s_perf_lost_all = 0;
    }
    s_perf_wait += s_perf_wait_now;
    if (s_perf_wait_now > s_perf_wait_max)
        s_perf_wait_max = s_perf_wait_now;
    s_perf_wait_now = 0;
    if (++s_perf_n < COOP_PF_WIN)
        return;
#define COOP_PF_CAP(v) ((u16)((v) > 999 ? 999 : (v)))
    s_perf_show[0] = COOP_PF_CAP(s_perf_lost);
    s_perf_show[1] = COOP_PF_CAP(s_perf_vblank_max);
    s_perf_show[2] = COOP_PF_CAP(s_perf_wait / (COOP_PF_WIN * 175));
    s_perf_show[3] = COOP_PF_CAP(s_perf_wait_max / 175);
    s_perf_show[4] = COOP_PF_CAP(s_perf_e / (COOP_PF_WIN * 175));
    s_perf_show[5] = COOP_PF_CAP(s_perf_d / (COOP_PF_WIN * 175));
    s_perf_show[6] = COOP_PF_CAP(s_perf_ed_max / 175);
    s_perf_show[7] = COOP_PF_CAP(s_perf_lost_all);
    coop_log(17, s_perf_show[0], s_perf_show[1], s_perf_show[2]); /* vblanks lost, worst frame, mean wait % */
    coop_log(18, s_perf_show[4], s_perf_show[5], s_perf_show[6]); /* logic %, draw %, worst logic+draw % */
    coop_log(11, s_perf_show[3], s_perf_show[7], (int)(s_perf_sync / (COOP_PF_WIN * 17))); /* worst wait %, lost in the level, co-op step (tenths of %) */
    s_perf_e = s_perf_d = s_perf_sync = s_perf_ed_max = 0;
    s_perf_lost = s_perf_vblank_max = s_perf_wait = s_perf_wait_max = 0;
    s_perf_n = 0;
}
static void coop_perf_number(int v, int x, int y) {
    int k = 100, lead = 0;
    if (v > 999)
        v = 999;
    for (; k > 0; k /= 10) {
        int dg = v / k;
        v %= k;
        if (dg || lead || k == 1) {
            g_oam::render(true, g_oam::g_numbers[dg], x, y, -1, 1, 0);
            lead = 1;
        }
        x += 9;
    }
}
static void coop_perf_draw(void) {
    int i;
    for (i = 0; i < 8; i++)
        coop_perf_number(s_perf_show[i], 56 + (i & 3) * 40, 26 + (i >> 2) * 18);
}
#else
#define COOP_PF_STEPEND() ((void)0)
#endif
