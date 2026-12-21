/* coop_native.cpp's part: the frame's timings on the bottom screen and in the log (debug builds). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
#if COOP_PERF
#include "nitro/os/os_irq_vblank.h"
#include "nitro/os/os_ticks.h"
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#include "engine/math/calc.h"
#include "engine/render/sprite_oam.h"
/* Every 64 game frames (~2 s at 30 fps), on the bottom screen:
     row 1: vblanks lost in the window (a game frame is 2 vblanks; each one
            more is a dropped picture), the worst frame (vblanks), the mean
            and the worst wait for the other console (% of a 30 fps frame);
     row 2: logic and draw (mean, % of a 30 fps frame), the worst logic+draw
            frame (%), and the vblanks lost since the level began.
   All of it in 32 bits: a long hitch shows as long. */
#define COOP_PF_WIN 64
static u32 sPfVb, sPfLost, sPfLostAll, sPfVbMax, sPfN;
static u32 sPfWait, sPfWaitMax, sPfWaitNow;
static u16 sPfShow[8];
static u32 sPfE, sPfD, sPfNs, sPfEdMax;
static u8 sPfLv;
static u16 sPfNs0;
static u32 sPfCc, sPfSh, sPfShN, sPfShCut; /* touch pass, shadows: ticks; shadows queued, left out */
/* Spike log (100-103): a frame that took more than its 2 vblanks, or whose
   link step waited over COOP_PF_SPW ticks, gets one record, by session frame F
   (the same F on both consoles: host and guest records pair up), times in
   tenths of % of a 30 fps frame (17,455 ticks):
     100 F vblanks total       (F -1: the link step did not finish that frame)
     101 execute draw wait     (wait: the link step holding for the other's input)
     102 step loads gx         (step: the link step without its wait; loads:
                                Coop_LoadFile, any phase; gx: MI_SendGXCommand,
                                inside draw)
     103 other cdc dropped     (cdc: main_loop's delete+create+connect; other:
                                total minus execute, draw, cdc, wait and step:
                                the vblank wait, input, sound, scene spawn, the
                                perf bookkeeping; dropped: records not written,
                                since boot)
   At most 4 records per 64 frames, at most 2 of them for a wait alone. A
   frame runs from one Coop_PerfFrame (the link step's start) to the next. */
#define COOP_PF_SPW 873 /* 5 % */
static u32 sPfT0, sPfTAc, sPfTStep, sPfFrE, sPfFrD, sPfFrC, sPfSpDrop;
static u32 sPfIx, sPfFp; /* (log 104) this frame's world-transfer indexing and fingerprints, ticks */
static u32 sPfS[10]; /* (log 212-214) the link step's sections, tick stamps */
static u32 sPfW[4]; /* (log 215) the apply's parts: chunks written, chunks, fingerprints, manager (ticks) */
static u32 sPfK[4]; /* (log 226) in the chunks: spawned section, makes, blocks (ticks), blocks written */
static u32 sPfB[4]; /* (log 228) in the blocks: setup ticks, word-loop ticks, words changed, uid searches */
static u32 sPfM[5]; /* (log 217) send..merge: publish, wx publish, pace, ns merge, wx merge+tick+kill (stamps) */
static s32 sPfStepF;
static u16 sPfSpWin;
static u8 sPfSpN, sPfSpWaitN;
extern "C" void Coop_ProfTake(u32 *ld, u32 *gx); /* coop_prof.cpp */
extern "C" void Coop_ProfFrame(void);
static int Coop_PfT(u32 t) { /* ticks -> tenths of % of a 30 fps frame */
    u32 v = t < 4000000u ? t * 1000u / 17455u : t / 17455u * 1000u;
    return (int)(v > 999999u ? 999999u : v);
}
static void Coop_PfSpike(u32 d, u32 now) {
    u32 tot = now - sPfT0, wait = sPfWaitNow, step = 0, ld, gx, sum, oth;
    s32 F = -1;
    Coop_ProfTake(&ld, &gx);
    if (sPfTStep != 0) {
        step = sPfTStep - sPfTAc;
        step = step > wait ? step - wait : 0;
        F = sPfStepF;
    }
    sum = sPfFrE + sPfFrD + sPfFrC + wait + step;
    oth = tot > sum ? tot - sum : 0;
    if (sPfT0 != 0 && d < 600 && (d > 2 || wait > COOP_PF_SPW)) {
        if (sPfSpN < 4 && (d > 2 || sPfSpWaitN < 2)) {
            sPfSpN++;
            if (d <= 2)
                sPfSpWaitN++;
            Coop_Log(100, F, (int)d, Coop_PfT(tot));
            Coop_Log(101, Coop_PfT(sPfFrE), Coop_PfT(sPfFrD), Coop_PfT(wait));
            Coop_Log(102, Coop_PfT(step), Coop_PfT(ld), Coop_PfT(gx));
            Coop_Log(103, Coop_PfT(oth), Coop_PfT(sPfFrC), (int)(sPfSpDrop % 1000000));
            Coop_Log(201, F, Coop_PfT(sPfIx), Coop_PfT(sPfFp)); /* 201 F index fingerprints */
            /* 212-214 the step's parts: blob, capture, hash | send+merge+tick, after-wait, players | meeting, records..repair, apply */
            Coop_Log(212, Coop_PfT((u16)(sPfS[1] - sPfS[0])), Coop_PfT((u16)(sPfS[2] - sPfS[1])), Coop_PfT((u16)(sPfS[3] - sPfS[2])));
            Coop_Log(213, Coop_PfT((u16)(sPfS[4] - sPfS[3])), Coop_PfT((u16)(sPfS[6] - sPfS[5])), 0);
            Coop_Log(214, Coop_PfT((u16)(sPfS[7] - sPfS[6])), Coop_PfT((u16)(sPfS[8] - sPfS[7])), Coop_PfT((u16)(sPfS[9] - sPfS[8])));
            Coop_Log(215, (int)sPfW[0] * 10000 + Coop_PfT(sPfW[1]), Coop_PfT(sPfW[2]), Coop_PfT(sPfW[3]));
            Coop_Log(226, Coop_PfT(sPfK[0]), Coop_PfT(sPfK[1]), (int)sPfK[3] * 10000 + Coop_PfT(sPfK[2]));
            Coop_Log(228, Coop_PfT(sPfB[0]) * 1000 + Coop_PfT(sPfB[1]), (int)sPfB[2], (int)sPfB[3]);
            Coop_Log(227, Coop_PfT((u16)(sPfM[1] - sPfS[3])) * 1000 + Coop_PfT((u16)(sPfM[2] - sPfM[1])),
                     Coop_PfT((u16)(sPfM[3] - sPfM[2])) * 1000 + Coop_PfT((u16)(sPfM[4] - sPfM[3])), Coop_PfT((u16)(sPfS[4] - sPfM[4])));
        } else {
            sPfSpDrop++;
        }
    }
    if (++sPfSpWin >= 64) {
        sPfSpWin = 0;
        sPfSpN = sPfSpWaitN = 0;
    }
    sPfT0 = now;
    sPfTStep = 0;
    sPfFrE = sPfFrD = sPfFrC = 0;
    sPfIx = sPfFp = 0;
}
/* Coop_NsStep's end (COOP_PF_STEPEND, before g_num_players = 2): the frame F it ran */
static void Coop_PfStepEnd(void) {
    sPfTStep = (u32)OS_GetTick() | 1;
    sPfStepF = sNs.F;
}
#define COOP_PF_STEPEND() Coop_PfStepEnd()
/* Two players (log 80, every 256 frames: 80 kind time n). Kinds 0-2:
   updates that ran 0 for the other player alone (Coop_FxHide's test: out of
   this camera and not kept by our view), 1 in a room neither player stands
   in, 2 of the other player; time in tenths of % of a frame (mean), n the
   updates per frame x10. Kinds 3-4: the other player's two bone passes
   (coop_two.cpp) 3 with its limbs left out, 4 whole; time in ticks per
   frame (mean, 1 tick = 64 cycles), n the frames. */
static const dActor_c *sPfOthA; /* the actor Coop_FxHide was asked for */
static u32 sPf2T[3], sPf2N[3];
extern "C" u32 gCoopLimbT[2];
extern "C" u16 gCoopLimbN[2];
static void Coop_PfTwo(const dActor_c *a, u16 t) {
    daPly_c *p0 = g_players[0], *p1 = g_players[1];
    if (a == sPfOthA) {
        sPf2T[0] += t;
        sPf2N[0]++;
    }
    if (a->m_area_id >= 0 && p0 != 0 && p1 != 0 && a->m_area_id != p0->m_area_id && a->m_area_id != p1->m_area_id) {
        sPf2T[1] += t;
        sPf2N[1]++;
    }
    if (a == (const dActor_c *)(void *)p1) {
        sPf2T[2] += t;
        sPf2N[2]++;
    }
}
static void Coop_PfTwoLog(void) {
    int k;
    if ((sPf2N[0] | sPf2N[1] | sPf2N[2] | gCoopLimbN[0] | gCoopLimbN[1]) != 0) {
        for (k = 0; k < 3; k++)
            Coop_Log(80, k, (int)(sPf2T[k] / 4474), (int)(sPf2N[k] * 10 / 256));
        for (k = 1; k >= 0; k--)
            Coop_Log(80, 4 - k, gCoopLimbN[k] ? (int)(gCoopLimbT[k] / gCoopLimbN[k]) : 0, gCoopLimbN[k]);
    }
    MI_CpuClear8(sPf2T, sizeof(sPf2T));
    MI_CpuClear8(sPf2N, sizeof(sPf2N));
    gCoopLimbT[0] = gCoopLimbT[1] = 0;
    gCoopLimbN[0] = gCoopLimbN[1] = 0;
}
/* per actor kind (actor_id_value): Behavior and Render ticks over 256 frames */
#define COOP_ACN 512
static u32 sAcE[COOP_ACN], sAcD[COOP_ACN];
static u16 sAcN[COOP_ACN], sAcFr;
static u16 sAcT0, sAcR0;
static const void *sAcCur, *sAcRCur;
static void Coop_AcTop(u32 *t, int code) {
    int k, i, best;
    u32 all = 0;
    for (i = 0; i < COOP_ACN; i++)
        all += t[i];
    Coop_Log(code, -1, (int)(all / 4474), 0); /* tenths of % of a 30 fps frame */
    for (k = 0; k < 8; k++) {
        best = 0;
        for (i = 1; i < COOP_ACN; i++)
            if (t[i] > t[best])
                best = i;
        if (t[best] == 0)
            break;
        Coop_Log(code, best, (int)(t[best] / 4474), sAcN[best] >> 8);
        t[best] = 0;
    }
}
static void Coop_AcDump(void);
static void Coop_AcFrame(void) {
    if (++sAcFr >= 256) {
        sAcFr = 0;
        Coop_AcDump();
    }
    Coop_ProfFrame(); /* the sampler and the load/GX timers (coop_prof.cpp) */
    sPfTAc = (u32)OS_GetTick(); /* the frame's perf bookkeeping ends, the link step's time starts */
}
static void Coop_AcDump(void) {
    Coop_Log(19, (int)(sPfCc / 4474), (int)(sPfSh / 4474), (int)(sPfShCut * 1000 / (sPfShN + 1)));
    sPfCc = sPfSh = sPfShN = sPfShCut = 0;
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
        Coop_Log(92, (int)r, (c->y - q->m_pos.y) >> 12, (int)(s16)(vec3_horz_angle(&q->m_pos, c) - (s16)sNs.camYaw[0]));
    }
    Coop_AcTop(sAcE, 90);
    Coop_AcTop(sAcD, 91);
    Coop_PfTwoLog();
    MI_CpuClear8(sAcE, sizeof(sAcE));
    MI_CpuClear8(sAcD, sizeof(sAcD));
    MI_CpuClear8(sAcN, sizeof(sAcN));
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
static void Coop_PerfMainLoop(void) {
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
    sPfE += t1 - t0;
    sPfD += t2 - t1;
    if (t2 - t0 > sPfEdMax)
        sPfEdMax = t2 - t0;
    sPfFrE += t1 - t0; /* this frame's (spike log) */
    sPfFrD += t2 - t1;
    sPfFrC += (t0 - ta) + (tb - t2);
}
static void Coop_PerfFrame(void) {
    u32 vb = OS_GetVBlankCount(), d = vb - sPfVb;
    sPfVb = vb;
    Coop_PfSpike(d, (u32)OS_GetTick()); /* the frame that ended (before its wait is taken below) */
    if (d > 2 && d < 600) {
        sPfLost += d - 2;
        sPfLostAll += d - 2;
    }
    if (d < 600 && d > sPfVbMax)
        sPfVbMax = d;
    if ((u8)Coop_MyLevel() != sPfLv) { /* a new level: the total starts again */
        sPfLv = (u8)Coop_MyLevel();
        sPfLostAll = 0;
    }
    sPfWait += sPfWaitNow;
    if (sPfWaitNow > sPfWaitMax)
        sPfWaitMax = sPfWaitNow;
    sPfWaitNow = 0;
    if (++sPfN < COOP_PF_WIN)
        return;
#define COOP_PF_CAP(v) ((u16)((v) > 999 ? 999 : (v)))
    sPfShow[0] = COOP_PF_CAP(sPfLost);
    sPfShow[1] = COOP_PF_CAP(sPfVbMax);
    sPfShow[2] = COOP_PF_CAP(sPfWait / (COOP_PF_WIN * 175));
    sPfShow[3] = COOP_PF_CAP(sPfWaitMax / 175);
    sPfShow[4] = COOP_PF_CAP(sPfE / (COOP_PF_WIN * 175));
    sPfShow[5] = COOP_PF_CAP(sPfD / (COOP_PF_WIN * 175));
    sPfShow[6] = COOP_PF_CAP(sPfEdMax / 175);
    sPfShow[7] = COOP_PF_CAP(sPfLostAll);
    Coop_Log(17, sPfShow[0], sPfShow[1], sPfShow[2]); /* vblanks lost, worst frame, mean wait % */
    Coop_Log(18, sPfShow[4], sPfShow[5], sPfShow[6]); /* logic %, draw %, worst logic+draw % */
    Coop_Log(11, sPfShow[3], sPfShow[7], (int)(sPfNs / (COOP_PF_WIN * 17))); /* worst wait %, lost in the level, co-op step (tenths of %) */
    sPfE = sPfD = sPfNs = sPfEdMax = 0;
    sPfLost = sPfVbMax = sPfWait = sPfWaitMax = 0;
    sPfN = 0;
}
static void Coop_PerfNum(int v, int x, int y) {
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
static void Coop_PerfDraw(void) {
    int i;
    for (i = 0; i < 8; i++)
        Coop_PerfNum(sPfShow[i], 56 + (i & 3) * 40, 26 + (i >> 2) * 18);
}
#else
#define COOP_PF_STEPEND() ((void)0)
#endif
