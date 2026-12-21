/* coop_native.cpp's part: the 4-player mode's sessions: the meeting, the host's plan. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- The 4-player mode's sessions ----
   The host plans (Coop_NsPlanMake, every packet of its): in each level, the
   consoles free to meet there get a session number together, and its world
   transfer roles (the one there longest has the world). A session that runs
   takes a newcomer by starting over, all its members at one frame fr (the
   newest frame the host saw of them + COOP_PLAN_FR), the newcomer once one
   of them runs the new number; one newcomer at a time, a transfer done
   first. A console goes alone when its level changes: the others run its
   player to its last frame and go on (Coop_NsDrop). */
#define COOP_PLAN_FR 12     /* frames ahead for a session's start over */
#define COOP_PLAN_WAIT 120  /* frames a planned console has to start */
#define COOP_PLAN_FRESH 18  /* age8 under this (150 frames): a level just come to (no transfer)... */
#define COOP_PLAN_SAME 2    /* ...when all came within this (age8: 16-23 frames, COOP_WX_SAME) */
/* 0: never trust that consoles come to a level with one world. Even 2-5
   frames apart each ran its level alone, around its own player: a fish
   school spawns around it from that console's random state, a 1-up wakes
   (COOP 20 a second later in the castle grounds, most sessions). A transfer
   every time: the differing blocks and the spawned section only. */
#define COOP_PLAN_TRUST 0
/* a console's blob says it plays this level, and the same star there */
static int Coop_StarOf(int aid, int lv, u8 *star) {
    const CoopBlPeer *pb = &sBlP[aid & (COOP_MAX_PLAYERS - 1)];
    if (aid == Coop_GetLocalAid()) {
        *star = g_current_star_id;
        return 1;
    }
    if (pb->haveOk && pb->have[0] == (u8)lv) {
        *star = pb->have[5];
        return 1;
    }
    /* its control part says it too (a meeting waited ~48 frames for the
       whole blob: the first console began alone and held 0.5 s at frame
       0, then 0.25 s more at frame 3, log 184) */
    if (pb->pCtl && pb->pLevel == (u8)lv && pb->pStar != 0) {
        *star = (u8)(pb->pStar - 1);
        return 1;
    }
    return 0;
}
#if COOP_LOG
/* (debug, every 128 frames of a level, 4-player link) each console's level
   state as we see it, and the players by slot:
     173 aid*1000+ctl*100+age  level*1000+star  haveOk*100+haveVer
     174 slot*100+aid  player?*10+inStage  level*1000+area (its peers[] entry) */
extern "C" int Coop_IsPeerInStage(int slot, u8 levelId, s8 areaId);
extern "C++" s8 g_current_area_id;
static void Coop_Diag4(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, s;
    if (rt == 0 || !Coop_Four() || (sLvAge & 127) != 64)
        return;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        if (a == Coop_GetLocalAid() || !(rt->connectedMask & (1u << a)))
            continue;
        Coop_Log(173, a * 1000 + pb->pCtl * 100 + (pb->ctlAge > 99 ? 99 : pb->ctlAge), pb->pLevel * 1000 + (pb->haveOk ? pb->have[5] : 255),
                 pb->haveOk * 100 + pb->haveVer);
    }
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        int aid = Coop_PuppetToAid(s) & (COOP_MAX_PLAYERS - 1);
        const CoopPlayerState *st = &rt->peers[aid];
        Coop_Log(174, s * 100 + aid, (g_players[s] != 0) * 10 + (Coop_IsPeerInStage(s, (u8)g_current_sublevel, g_current_area_id) != 0),
                 st->levelId * 1000 + (u8)st->areaId);
    }
}
#endif
#if COOP_LOG
static u8 sMeetWhy; /* (debug: log 169, why a member does not start the host's session) */
static u16 sMeetWhyT;
static int Coop_MeetNo(int why, int a, int b) {
    if (why != sMeetWhy || ++sMeetWhyT >= 120) {
        sMeetWhy = (u8)why;
        sMeetWhyT = 0;
        if (why == 1 && (a & 128) && g_players[0] != 0) /* entering: which state, step, arg */
            b = (g_players[0]->is_state(st_level_enter) ? 1 : 2) | g_players[0]->m_state_step << 4 | g_players[0]->m_state_work << 12 |
                (g_players[0]->m_state_timer & U8_MAX) << 16, a |= (g_players[0]->m_pos.y >> 12 & 0xfff) << 12;
        Coop_Log(169, why, a, b);
    }
    return 0;
}
#else
#define Coop_MeetNo(why, a, b) 0
#endif
static int Coop_MeetNow4(void) {
    const CoopPlan *pl = Coop_Plan4();
    int me = Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1), lv = Coop_MyLevel(), a, n = 0, on = 0;
    u8 g = (u8)(pl->pl[me] >> 3), st;
    if (!Coop_CanMeet())
        return Coop_MeetNo(1, Coop_CanMeetWhy(), sBl.cool);
    if (g == 0 || g == sNsGenDone)
        return Coop_MeetNo(2, g, sNsGenDone);
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        const CoopLs *r;
        if (a == me || (pl->pl[a] >> 3) != g)
            continue;
        if (!pb->pCtl || pb->ctlAge > 12 || pb->pLevel != (u8)lv)
            return Coop_MeetNo(3, a * 1000 + pb->pCtl * 100 + pb->ctlAge, pb->pLevel * 1000 + lv); /* (not here yet, or no more) */
        if (Coop_InCourse() && (!Coop_StarOf(a, lv, &st) || st != g_current_star_id))
            return Coop_MeetNo(4, a, g_current_star_id); /* other stars, other objects (known first) */
        r = Coop_Rx4Ls(a);
        if (r->magic == 'L' && r->epoch == (u8)lv && r->sess == (u8)(1 | g << 3))
            on = 1;
        n++;
    }
    if (n == 0)
        return Coop_MeetNo(5, n, pl->frOld * 10 + on); /* (a start over: Coop_NsPendStart waits for its members) */
    sNsGen = g;
    sNsRole = (u8)(pl->pl[me] & 7);
    sNsGenDone = g;
    Coop_NsReset();
    Coop_Log(53, lv, 100 + g, sNsRole * 10 + n);
    return 1;
}
/* what rides along our record (coop_four.cpp) */
extern "C" void Coop_NsLs4X(CoopLs4X *x) {
    int i;
    x->cmdLast = (s16)sWxPubLast;
    for (i = 0; i < COOP_LS4_NCMD; i++)
        x->cmd[i] = sWx.cmd[(sWxPubLast - (COOP_LS4_NCMD - 1) + i) & 31];
    x->age8 = (u8)(sLvAge >= 255 * 8 ? 255 : sLvAge >> 3);
    /* busy too from an arrival's first pass to its second (asked at the
       first's end, Coop_WxEnd; the frames Coop_WxRepair waits for the ask
       to be in every record): the host's plan saw a gap there and let the
       next arrival start a new session, which cut the second pass short,
       its console kept what moved meanwhile (L8 4P: a goomba on aid 1,
       COOP 20 360 frames later). (60 frames at most: an ask none takes
       stops no arrival.) */
    x->wxf = (u8)Coop_WxfNow();
}
/* the host's plan */
static struct {
    u8 g[COOP_MAX_PLAYERS], r[COOP_MAX_PLAYERS]; /* by aid: number, role */
    u8 t[COOP_MAX_PLAYERS];                      /* frames since given, not running it */
    u8 lv[32];                                   /* by number: its level */
    u8 next, frOld, frT;
    s16 fr;
} sPlan;
typedef struct CoopPlInfo { u8 lv, meet, run, age, busy; s32 f; } CoopPlInfo;
static void Coop_PlInfo(int a, CoopPlInfo *o) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    MI_CpuClear8(o, sizeof(*o));
    o->lv = COOP_NO_LEVEL;
    if (a == Coop_GetLocalAid()) {
        o->lv = (u8)Coop_MyLevel();
        o->meet = (u8)(Coop_CanMeet() != 0);
        o->run = Coop_NativeRunning() || sNsPend ? sNsGen : 0;
        o->age = (u8)(sLvAge >= 255 * 8 ? 255 : sLvAge >> 3);
        o->busy = (u8)(Coop_NativeRunning() && Coop_WxBusy());
        o->f = sNs.F;
        return;
    }
    if (!(rt->connectedMask & (1u << a)))
        return;
    {
        const CoopBlPeer *pb = &sBlP[a];
        const CoopLs *r = Coop_Rx4Ls(a);
        const CoopLs4X *x = Coop_Rx4X(a);
        if (!pb->pCtl || pb->ctlAge > 30)
            return;
        o->lv = pb->pLevel;
        o->meet = pb->pMeet;
        if (r->magic == 'L' && COOP_SESS(r->sess) == 1 && r->epoch == o->lv)
            o->run = COOP_GEN(r->sess);
        o->age = x->age8;
        o->busy = (u8)(x->wxf & 1);
        o->f = Coop_Uf(r->own.f);
    }
}
static u8 Coop_PlanNew(const CoopPlInfo *in) {
    int k, a, used;
    for (k = 0; k < 31; k++) {
        sPlan.next = (u8)(sPlan.next % 31 + 1);
        used = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            used |= sPlan.g[a] == sPlan.next || in[a].run == sPlan.next;
        if (!used)
            return sPlan.next;
    }
    return 0;
}
static void Coop_PlanGive(int a, u8 g, u8 r) {
    sPlan.g[a] = g;
    sPlan.r[a] = r;
    sPlan.t[a] = 0;
}
extern "C" void Coop_NsPlanMake(CoopPlan *out) {
    CoopPlInfo in[COOP_MAX_PLAYERS];
    int a, b;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        Coop_PlInfo(a, &in[a]);
    /* what was given: kept while it runs, else for COOP_PLAN_WAIT frames in its level */
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        u8 g = sPlan.g[a];
        if (in[a].run != 0 && in[a].run != g && in[a].run != sPlan.frOld)
            Coop_PlanGive(a, in[a].run, sPlan.r[a]); /* (it runs another: that one) */
        else if (g != 0 && in[a].run == g)
            sPlan.t[a] = 0;
        else if (g != 0 && (in[a].lv != sPlan.lv[g & 31] || ++sPlan.t[a] > COOP_PLAN_WAIT) &&
                 (sPlan.frOld == 0 || in[a].run != sPlan.frOld)) {
            /* (frOld 0 is no start over: a console running nothing loses its
               number too, else a session over kept it forever, never a new one) */
            Coop_Log(175, a, g, in[a].lv * 1000 + sPlan.lv[g & 31]);
            sPlan.g[a] = sPlan.r[a] = 0;
        }
    }
    if (sPlan.frOld != 0) { /* a start over: done when none runs the old number (or given up) */
        int left = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            left |= in[a].run == sPlan.frOld;
        if (!left || ++sPlan.frT > COOP_PLAN_WAIT)
            sPlan.frOld = 0;
    }
    if (sPlan.frOld == 0) {
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            u8 lv = in[a].lv, rg = 0, st0 = 0, st;
            int nR = 0, nC = 0, busy = 0, c[COOP_MAX_PLAYERS], src = -1, n = -1, fresh = COOP_PLAN_TRUST, course;
            s32 fmax = 0;
            if (lv == COOP_NO_LEVEL)
                continue;
            for (b = 0; b < a; b++)
                if (in[b].lv == lv)
                    break;
            if (b < a)
                continue; /* (this level done at its lowest aid) */
            course = Coop_IsCourse((s8)lv);
            /* the session running here (the number most of them run) */
            for (b = 0; b < COOP_MAX_PLAYERS; b++)
                if (in[b].lv == lv && in[b].run != 0) {
                    int k, cnt = 0, best = 0;
                    for (k = 0; k < COOP_MAX_PLAYERS; k++) {
                        cnt += in[k].lv == lv && in[k].run == in[b].run;
                        best += in[k].lv == lv && rg != 0 && in[k].run == rg;
                    }
                    if (cnt > best)
                        rg = in[b].run;
                }
            for (b = 0; b < COOP_MAX_PLAYERS; b++) {
                if (in[b].lv != lv)
                    continue;
                if (rg != 0 && in[b].run == rg) {
                    nR++;
                    busy |= in[b].busy || (b == Coop_GetLocalAid() && Coop_WxfNow());
                    if (src < 0 || b == Coop_GetLocalAid())
                        src = b; /* (the host if it is one: its stream goes out direct) */
                    if (in[b].f > fmax)
                        fmax = in[b].f;
                    if (in[b].age >= COOP_PLAN_FRESH)
                        fresh = 0;
                } else if (in[b].run == 0 && in[b].meet && sPlan.g[b] == 0) {
                    c[nC++] = b;
                }
            }
            if (course) { /* the same star only (the session's, or the first one's) */
                int k = 0, ok = 0;
                if (nR > 0)
                    ok = Coop_StarOf(src, lv, &st0);
#if COOP_FIX_PLANSTAR
                /* (no session yet: the star most of them play, the lowest aid's on a tie) */
                for (b = 0; b < nC && nR == 0; b++) {
                    int j, cnt = 0;
                    u8 sb, sj;
                    if (!Coop_StarOf(c[b], lv, &sb))
                        continue;
                    for (j = 0; j < nC; j++)
                        cnt += Coop_StarOf(c[j], lv, &sj) && sj == sb;
                    if (cnt > k) {
                        k = cnt;
                        st0 = sb;
                        ok = 1;
                    }
                }
                k = 0;
#endif
                for (b = 0; b < nC; b++) {
                    if (!Coop_StarOf(c[b], lv, &st))
                        continue;
                    if (!ok) {
                        st0 = st;
                        ok = 1;
                    }
                    if (st == st0)
                        c[k++] = c[b];
                }
                nC = k;
            }
            if (nR >= 2) {
                u8 g;
                if (busy || nC == 0)
                    continue;
                n = c[0];
                if (in[n].age >= COOP_PLAN_FRESH)
                    fresh = 0;
                for (b = 0; b < COOP_MAX_PLAYERS && fresh; b++) /* (came together with the group's) */
                    if (in[b].lv == lv && in[b].run == rg &&
                        (in[b].age > in[n].age + COOP_PLAN_SAME || in[n].age > in[b].age + COOP_PLAN_SAME))
                        fresh = 0;
                g = Coop_PlanNew(in);
                if (g == 0)
                    continue;
                sPlan.lv[g] = lv;
                for (b = 0; b < COOP_MAX_PLAYERS; b++)
                    if (in[b].lv == lv && in[b].run == rg)
                        Coop_PlanGive(b, g, fresh ? 0 : b == src ? 1 : 3);
                Coop_PlanGive(n, g, fresh ? 0 : 2);
                sPlan.frOld = rg;
                sPlan.frT = 0;
                sPlan.fr = (s16)(fmax + COOP_PLAN_FR);
                Coop_Log(165, lv, g, rg * 1000 + n * 100 + src * 10 + fresh);
            } else if (nR == 0 && nC >= 2) {
                u8 g = Coop_PlanNew(in);
                int k;
                if (g == 0)
                    continue;
                for (k = 0; k < nC; k++)
                    if (in[c[k]].age >= COOP_PLAN_FRESH ||
                        in[c[k]].age > in[c[0]].age + COOP_PLAN_SAME || in[c[0]].age > in[c[k]].age + COOP_PLAN_SAME)
                        fresh = 0; /* (old, or not come together) */
                sPlan.lv[g] = lv;
                if (fresh) { /* all just came: the same fresh level, no transfer */
                    for (k = 0; k < nC; k++)
                        Coop_PlanGive(c[k], g, 0);
                } else { /* the one there longest has the world; one newcomer */
                    src = c[0];
                    for (k = 1; k < nC; k++)
                        if (in[c[k]].age > in[src].age)
                            src = c[k];
                    n = src == c[0] ? c[1] : c[0];
                    for (k = 0; k < nC; k++)
                        if (c[k] != src && in[c[k]].age > in[n].age)
                            n = c[k];
                    Coop_PlanGive(src, g, 1);
                    Coop_PlanGive(n, g, 2);
                }
                Coop_Log(166, lv, g, nC * 100 + fresh);
            }
        }
    }
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        out->pl[a] = (u8)(sPlan.g[a] << 3 | sPlan.r[a]);
    out->frOld = sPlan.frOld;
    out->pad = 0;
    out->fr = sPlan.fr;
}
/* At the meeting's first common frame, on both consoles alike. */
static void Coop_MeetSync(void) {
    g_actor_rng = COOP_ACTOR_SEED; /* the random states: the same from here */
    g_minigame_rng = 0x0badcafe;
    s_player_rng = 0x1234abcd;
    {
        int k, nk = sFour ? sNs.nm : 1;
        for (k = 0; k < nk; k++) { /* (4-player mode: every member's, by aid) */
            if (sFour)
                Coop_BlFor(sNs.m[k].aid);
            if (Coop_BlobReady()) {
                u32 ev = 0;
                int i, w;
                sByIdN = 0; /* a new Coop_ObjById batch */
                for (i = 0; i < 4; i++)
                    ev |= (u32)Coop_Bl1()->have[6 + i] << (i * 8);
                s_event_flags |= (s32)ev; /* the union, both sides */
                for (w = 0; w < 16; w++)
                    Coop_GoneApply(w, Coop_HaveWord(w));
                Coop_ObjApply(0); /* both consoles: the further state of each object */
            }
        }
        Coop_BlFor(-1);
    }
    Coop_Log(55, g_current_sublevel, g_current_star_id, Coop_BlobReady());
}
/* The other player's counters, from its blob (both consoles alike). */
static void Coop_PeerCounters(int slot) { /* (the blob: Coop_Bl1's) */
    if (!Coop_BlobReady())
        return;
    g_num_coins[slot] = (short)(Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8);
    g_num_red_coins[slot] = (s8)Coop_Bl1()->have[3];
    g_num_stage_stars[slot] = (s8)Coop_Bl1()->have[4];
}
/* The other player's character changed (a character door on its console):
   the same body swap here. set_real_character writes the save's character (put
   back) and loads the voices: in a session, ours and its new one (Coop_VoiceGroup). */
#include "engine/save/save_section.h"
void Coop_OurCharBgm(void); /* coop_music.cpp: our NCS_GRP_CHARBGM_x back in when out */
void Coop_SetPeerCharOf(int slot, int c) {
    daPly_c *q = g_players[slot & (COOP_MAX_PLAYERS - 1)];
    u8 mine = g_save_block.file.m_character;
    q->set_real_character((u32)c);
    g_save_block.file.m_character = mine;
    if (g_players[0] != 0) {
        if (!Coop_NativeRunning())
            g_players[0]->play_character_sound();
        Coop_OurCharBgm(); /* our power-up music group, if a voice load took it out (coop_music.cpp) */
    }
    Coop_Log(56, sNs.F, c, 0);
}
