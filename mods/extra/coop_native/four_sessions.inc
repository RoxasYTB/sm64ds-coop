/* coop_native.cpp's part: the 4-player mode's sessions: the meeting, the host's plan. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- The 4-player mode's sessions ----
   The host plans (coop_sync_plan_make, every packet of its): in each level, the
   consoles free to meet there get a session number together, and its world
   transfer roles (the one there longest has the world). A session that runs
   takes a newcomer by starting over, all its members at one frame fr (the
   newest frame the host saw of them + COOP_PLAN_FR), the newcomer once one
   of them runs the new number; one newcomer at a time, a transfer done
   first. A console goes alone when its level changes: the others run its
   player to its last frame and go on (coop_sync_drop). */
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
static int coop_star_of(int aid, int lv, u8 *star) {
    const CoopBlobPeer *pb = &s_blob_p[aid & (COOP_MAX_PLAYERS - 1)];
    if (aid == coop_get_local_aid()) {
        *star = g_current_star_id;
        return 1;
    }
#if COOP_NOLS
    if (pb->pCtl && pb->ctlAge <= 30 && pb->pLevel == (u8)lv && pb->pStar != 0) {
        *star = (u8)(pb->pStar - 1); /* (its control part first: every packet's, the star it plays now. A blob
                                        from its last visit of this level, on another star, kept it out of the
                                        others' session for minutes: dead, HMC stars 4 to 6) */
        return 1;
    }
#endif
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
extern "C" int coop_is_peer_in_stage(int slot, u8 levelId, s8 areaId);
extern "C++" s8 g_current_area_id;
static void coop_diag_4(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, s;
    if (rt == 0 || !coop_four() || (s_level_age & 127) != 64)
        return;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a == coop_get_local_aid() || !(rt->connectedMask & (1u << a)))
            continue;
        coop_log(173, a * 1000 + pb->pCtl * 100 + (pb->ctlAge > 99 ? 99 : pb->ctlAge), pb->pLevel * 1000 + (pb->haveOk ? pb->have[5] : 255),
                 pb->haveOk * 100 + pb->haveVer);
    }
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        int aid = coop_puppet_to_aid(s) & (COOP_MAX_PLAYERS - 1);
        const CoopPlayerState *st = &rt->peers[aid];
        coop_log(174, s * 100 + aid, (g_players[s] != 0) * 10 + (coop_is_peer_in_stage(s, (u8)g_current_sublevel, g_current_area_id) != 0),
                 st->levelId * 1000 + (u8)st->areaId);
    }
}
#endif
#if COOP_LOG
static u8 s_meet_why; /* (debug: log 169, why a member does not start the host's session) */
static u16 s_meet_why_t;
static int coop_meet_no(int why, int a, int b) {
    if (why != s_meet_why || ++s_meet_why_t >= 120) {
        s_meet_why = (u8)why;
        s_meet_why_t = 0;
        if (why == 1 && (a & 128) && g_players[0] != 0) /* entering: which state, step, arg */
            b = (g_players[0]->is_state(st_level_enter) ? 1 : 2) | g_players[0]->m_state_step << 4 | g_players[0]->m_state_work << 12 |
                (g_players[0]->m_state_timer & U8_MAX) << 16, a |= (g_players[0]->m_pos.y >> 12 & 0xfff) << 12;
        coop_log(169, why, a, b);
    }
    return 0;
}
#else
#define coop_meet_no(why, a, b) 0
#endif
#if COOP_NOLS
/* (no lockstep) the net under the meeting: no session while another member's console plays our level
   (its control part fresh) for 5 s: log 323 then every 5 s (why we do not start: coop_can_meet_why | 4096
   pending | 65536 * seconds; our plan's byte << 8 | the number just done; how many there | coop_meet_now_4's
   last no << 8). Past 10 s nothing of ours keeps it off: the number just done is free again (a plan still
   giving it: taken), no cooldown. g_coop_meet_net_n: its catches, in every build (the gates of lean and
   release, as g_coop_fade_unstick_n: 0 expected). In a course, a member on our star only: on another star
   no session is ours to have (coop_meet_now_4's no 4, the plan's same star), each alone is the game's own
   way (QA 26/12, signrep3c: two consoles alone on stars 0 and 1 of LLL, the net taken on both). */
static u16 s_meet_watch;
extern "C" u8 g_coop_meet_net_n;
u8 g_coop_meet_net_n;
static void coop_meet_watch(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, n = 0, lv = coop_my_level(), me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1), course;
    u8 st;
    if (coop_native_running() || lv == COOP_NO_LEVEL || rt == 0 || !coop_native()) {
        s_meet_watch = 0;
        return;
    }
    course = coop_in_course();
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a != me && (rt->connectedMask & (1u << a)) && pb->pCtl && pb->ctlAge <= 30 && pb->pLevel == (u8)lv &&
            (!course || (coop_star_of(a, lv, &st) && st == g_current_star_id)))
            n++;
    }
    if (n == 0) {
        s_meet_watch = 0;
        return;
    }
    if (++s_meet_watch % 150 != 0)
        return;
#if COOP_LOG
    coop_log(323, coop_can_meet_why() | s_sync_pending << 12 | (s_meet_watch / 30) << 16,
             (coop_four() ? coop_plan_4()->pl[me] : 0) << 8 | s_sync_generate_done, n | s_meet_why << 8);
#endif
    if (s_meet_watch >= 300) {
        if (s_meet_watch == 300)
            g_coop_meet_net_n++; /* (once a catch: it frees again every 5 s while nothing meets) */
        s_sync_generate_done = 0;
        s_blob.cool = 0;
    }
}
#endif
static int coop_meet_now_4(void) {
    const CoopPlan *pl = coop_plan_4();
    int me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1), lv = coop_my_level(), a, n = 0, on = 0;
    u8 g = (u8)(pl->pl[me] >> 3), st;
    if (!coop_can_meet())
        return coop_meet_no(1, coop_can_meet_why(), s_blob.cool);
    if (g == 0 || g == s_sync_generate_done)
        return coop_meet_no(2, g, s_sync_generate_done);
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        const CoopLinkStep *r;
        if (a == me || (pl->pl[a] >> 3) != g)
            continue;
        if (!pb->pCtl || pb->ctlAge > 12 || pb->pLevel != (u8)lv)
            return coop_meet_no(3, a * 1000 + pb->pCtl * 100 + pb->ctlAge, pb->pLevel * 1000 + lv); /* (not here yet, or no more) */
        if (coop_in_course() && (!coop_star_of(a, lv, &st) || st != g_current_star_id))
            return coop_meet_no(4, a, g_current_star_id); /* other stars, other objects (known first) */
        r = coop_recv_4_link_step(a);
        if (r->magic == 'L' && r->epoch == (u8)lv && r->sess == (u8)(1 | g << 3))
            on = 1;
        n++;
    }
    if (n == 0)
        return coop_meet_no(5, n, pl->frOld * 10 + on); /* (a start over: coop_sync_pending_start waits for its members) */
    s_sync_generate = g;
    s_sync_role = (u8)(pl->pl[me] & 7);
    s_sync_generate_done = g;
    coop_sync_reset();
    coop_log(53, lv, 100 + g, s_sync_role * 10 + n);
    return 1;
}
/* what rides along our record (coop_four.cpp) */
extern "C" void coop_sync_link_step_4_x(CoopLinkStep4X *x) {
#if COOP_NOLS /* (no world transfer: cmdLast, cmd[] free, kept at 0: the core's reserve, CORE-API §6) */
    int i;
    x->cmdLast = 0;
    for (i = 0; i < COOP_LS4_NCMD; i++)
        x->cmd[i] = 0;
    {   /* (x137) our player's newest voice and sound since our last record, as player_states.cpp played them (voice.inc's
           coop_vo, coop_b0, coop_b0p), each with a count: a state, a record lost loses none (the next carries it), a
           burst plays its last; and the loop it kept (coop_lps) since then, one record a frame (coop_sync_step's
           send). A voice 0-55, Yoshi's sounds of its archive (252-258: its tongue, swallow, spit, egg, fire, throw) as
           56-62 */
        struct CoopSnd *n = &s_snd;
        u32 v = n->vo - 1, e = n->se << 1;
        if (e == 0 && n->sp != 0)
            e = n->sp << 1 | 1; /* (bit 0: a step, by its speed) */
        if (v >= 252)
            v -= 196; /* (none: past 63) */
        else if (v >= 56)
            v = 63; /* (the animation scripts' voices 56-59, the intro's: none, B) */
        if (v < 63)
            n->vw = (u8)(((n->vw + 64) & 0xc0) | v);
        if (e != 0)
            n->sw = (u16)(((n->sw >> 10) + 1) << 10 | e);
        x->cmd[0] = n->vw;
        x->cmdLast = (s16)n->sw;
        {   /* (x179) its loop this frame (226-241, 0 none), told in 4 records at least from its start: a skid of 1 to 3
               frames heard at its copies too, its start there though its state be over when its record comes, a
               record passed over (their newest played) losing none of it. Its byte only: the slips 226-241, the
               loops with a pitch 260-263 as 4-7 (the wings, a tree's slide, a pole's), their pitch / 8 in cmd[3]
               (a pole's falls 4 a frame from 0: -1024, its byte's end, 8 s down it) */
            u32 l = (u8)n->lp;
            if (l != 0 && l != n->ll)
                n->lh = 4;
            if (n->lh != 0) {
                n->lh--;
                if (l == 0)
                    l = n->ll;
            }
            n->ll = (u8)l;
            x->cmd[2] = (u8)l;
            x->cmd[3] = (u8)(n->lq >> 3);
        }
        n->se = 0;
        n->vo = 0;
        n->sp = 0;
        n->lp = 0;
        n->me = &g_players[0]->m_cam_space_pos; /* (none: a place no sound has) */
    }
#else
    int i;
    x->cmdLast = (s16)s_transfer_publish_last;
    for (i = 0; i < COOP_LS4_NCMD; i++)
        x->cmd[i] = s_transfer.cmd[(s_transfer_publish_last - (COOP_LS4_NCMD - 1) + i) & 31];
#endif
    x->age8 = (u8)(s_level_age >= 255 * 8 ? 255 : s_level_age >> 3);
    /* busy too from an arrival's first pass to its second (asked at the
       first's end, coop_transfer_end; the frames coop_transfer_repair waits for the ask
       to be in every record): the host's plan saw a gap there and let the
       next arrival start a new session, which cut the second pass short,
       its console kept what moved meanwhile (L8 4P: a goomba on aid 1,
       COOP 20 360 frames later). (60 frames at most: an ask none takes
       stops no arrival.) */
    x->wxf = (u8)(coop_transfer_flag_now() | s_folded << 4); /* (bits 4-7: issue #52) */
}
/* the host's plan */
static struct {
    u8 g[COOP_MAX_PLAYERS], r[COOP_MAX_PLAYERS]; /* by aid: number, role */
    u8 t[COOP_MAX_PLAYERS];                      /* frames since given, not running it */
    u8 lv[32];                                   /* by number: its level */
    u8 next, frOld, frT;
    s16 fr;
    u8 mg;                                       /* (no lockstep) the aids given a start over's number out of another
                                                    session here (a merge): kept while they run their old one */
} s_plan;
typedef struct CoopPlanInfo { u8 lv, meet, run, age, busy; s32 f; } CoopPlanInfo;
static void coop_plan_info(int a, CoopPlanInfo *o) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    MI_CpuClear8(o, sizeof(*o));
    o->lv = COOP_NO_LEVEL;
    if (a == coop_get_local_aid()) {
        o->lv = (u8)coop_my_level();
        o->meet = (u8)(coop_can_meet() != 0);
        o->run = coop_native_running() || s_sync_pending ? s_sync_generate : 0;
        o->age = (u8)(s_level_age >= 255 * 8 ? 255 : s_level_age >> 3);
        o->busy = (u8)(coop_native_running() && coop_transfer_busy());
        o->f = s_sync.F;
        return;
    }
    if (!(rt->connectedMask & (1u << a)))
        return;
    {
        const CoopBlobPeer *pb = &s_blob_p[a];
        const CoopLinkStep *r = coop_recv_4_link_step(a);
        const CoopLinkStep4X *x = coop_recv_4_x(a);
        if (!pb->pCtl || pb->ctlAge > 30)
            return;
        o->lv = pb->pLevel;
        o->meet = pb->pMeet;
        if (r->magic == 'L' && COOP_SESS(r->sess) == 1 && r->epoch == o->lv)
            o->run = COOP_GEN(r->sess);
        o->age = x->age8;
        o->busy = (u8)(x->wxf & 1);
        o->f = coop_frame_from_16(r->own.f);
    }
}
static u8 coop_plan_new(const CoopPlanInfo *in) {
    int k, a, used;
    for (k = 0; k < 31; k++) {
        s_plan.next = (u8)(s_plan.next % 31 + 1);
        used = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            used |= s_plan.g[a] == s_plan.next || in[a].run == s_plan.next;
        if (!used)
            return s_plan.next;
    }
    return 0;
}
static void coop_plan_give(int a, u8 g, u8 r) {
    s_plan.g[a] = g;
    s_plan.r[a] = r;
    s_plan.t[a] = 0;
}
extern "C" u8 coop_chars_pad(void); /* (coop_four.cpp) */
extern "C" void coop_sync_plan_make(CoopPlan *out) {
    CoopPlanInfo in[COOP_MAX_PLAYERS];
    int a, b;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        coop_plan_info(a, &in[a]);
    /* what was given: kept while it runs, else for COOP_PLAN_WAIT frames in its level */
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        u8 g = s_plan.g[a];
        if (in[a].run != 0 && in[a].run != g && in[a].run != s_plan.frOld && !((s_plan.mg >> a) & 1))
            coop_plan_give(a, in[a].run, s_plan.r[a]); /* (it runs another: that one) */
        else if (g != 0 && in[a].run == g)
            s_plan.t[a] = 0, s_plan.mg &= (u8)~(1u << a);
        else if (g != 0 && (in[a].lv != s_plan.lv[g & 31] || ++s_plan.t[a] > COOP_PLAN_WAIT) &&
                 (s_plan.frOld == 0 || in[a].run != s_plan.frOld)) {
            /* (frOld 0 is no start over: a console running nothing loses its
               number too, else a session over kept it forever, never a new one) */
            coop_log(175, a, g, in[a].lv * 1000 + s_plan.lv[g & 31]);
            s_plan.g[a] = s_plan.r[a] = 0;
            s_plan.mg &= (u8)~(1u << a);
        }
    }
    if (s_plan.frOld != 0) { /* a start over: done when none runs the old number (or given up) */
        int left = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            left |= in[a].run == s_plan.frOld;
        if (!left || ++s_plan.frT > COOP_PLAN_WAIT)
            s_plan.frOld = 0;
    }
    if (s_plan.frOld == 0) {
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            u8 lv = in[a].lv, rg = 0, st0 = 0, st;
            int nR = 0, nC = 0, busy = 0, c[COOP_MAX_PLAYERS], src = -1, n = -1, fresh = COOP_PLAN_TRUST, course;
            int nO = 0, o[COOP_MAX_PLAYERS]; /* (no lockstep) another session's members here: into the main one */
            s32 fmax = 0;
            if (lv == COOP_NO_LEVEL)
                continue;
            for (b = 0; b < a; b++)
                if (in[b].lv == lv)
                    break;
            if (b < a)
                continue; /* (this level done at its lowest aid) */
            course = coop_is_course((s8)lv);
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
                    busy |= in[b].busy || (b == coop_get_local_aid() && coop_transfer_flag_now());
                    if (src < 0 || b == coop_get_local_aid())
                        src = b; /* (the host if it is one: its stream goes out direct) */
                    if (in[b].f > fmax)
                        fmax = in[b].f;
                    if (in[b].age >= COOP_PLAN_FRESH)
                        fresh = 0;
                } else if (in[b].run == 0 && in[b].meet && s_plan.g[b] == 0) {
                    c[nC++] = b;
                } else if (COOP_NOLS && rg != 0 && in[b].run != 0 && !((s_plan.mg >> b) & 1)) {
                    o[nO++] = b; /* (two sessions in one level: with no world to copy, the smaller one's members
                                    join the other's start over, at once: B4, level 49) */
                }
            }
            if (course) { /* the same star only (the session's, or the first one's) */
                int k = 0, ok = 0;
                if (nR > 0)
                    ok = coop_star_of(src, lv, &st0);
                /* (no session yet: the star most of them play, the lowest aid's on a tie) */
                for (b = 0; b < nC && nR == 0; b++) {
                    int j, cnt = 0;
                    u8 sb, sj;
                    if (!coop_star_of(c[b], lv, &sb))
                        continue;
                    for (j = 0; j < nC; j++)
                        cnt += coop_star_of(c[j], lv, &sj) && sj == sb;
                    if (cnt > k) {
                        k = cnt;
                        st0 = sb;
                        ok = 1;
                    }
                }
                k = 0;
                for (b = 0; b < nC; b++) {
                    if (!coop_star_of(c[b], lv, &st))
                        continue;
                    if (!ok) {
                        st0 = st;
                        ok = 1;
                    }
                    if (st == st0)
                        c[k++] = c[b];
                }
                nC = k;
                k = 0;
                for (b = 0; b < nO; b++) /* (another star's session: other objects, each its own) */
                    if (ok && coop_star_of(o[b], lv, &st) && st == st0)
                        o[k++] = o[b];
                nO = k;
            }
            if (nR >= 2) {
                u8 g;
                if (busy || nC + nO == 0)
                    continue;
                n = nC > 0 ? c[0] : o[0];
                if (in[n].age >= COOP_PLAN_FRESH)
                    fresh = 0;
                for (b = 0; b < COOP_MAX_PLAYERS && fresh; b++) /* (came together with the group's) */
                    if (in[b].lv == lv && in[b].run == rg &&
                        (in[b].age > in[n].age + COOP_PLAN_SAME || in[n].age > in[b].age + COOP_PLAN_SAME))
                        fresh = 0;
                g = coop_plan_new(in);
                if (g == 0)
                    continue;
                s_plan.lv[g] = lv;
                for (b = 0; b < COOP_MAX_PLAYERS; b++)
                    if (in[b].lv == lv && in[b].run == rg)
                        coop_plan_give(b, g, fresh ? 0 : b == src ? 1 : 3);
#if COOP_NOLS
                {   /* (no world transfer: every newcomer here at once, another session's members too, which go
                       over at once, the start over's frame being the old session's: frame.inc) */
                    int k, om = 0;
                    for (k = 0; k < nC; k++)
                        coop_plan_give(c[k], g, fresh ? 0 : 2);
                    for (k = 0; k < nO; k++) {
                        coop_plan_give(o[k], g, 2);
                        om |= 1 << o[k];
                    }
                    s_plan.mg |= (u8)om;
                    if (om)
                        coop_log(324, lv, g, rg * 1000 + om * 10 + nC);
                }
#else
                coop_plan_give(n, g, fresh ? 0 : 2);
#endif
                s_plan.frOld = rg;
                s_plan.frT = 0;
                s_plan.fr = (s16)(fmax + COOP_PLAN_FR);
                coop_log(165, lv, g, rg * 1000 + n * 100 + src * 10 + fresh);
            } else if (nR == 0 && nC >= 2) {
                u8 g = coop_plan_new(in);
                int k;
                if (g == 0)
                    continue;
                for (k = 0; k < nC; k++)
                    if (in[c[k]].age >= COOP_PLAN_FRESH ||
                        in[c[k]].age > in[c[0]].age + COOP_PLAN_SAME || in[c[0]].age > in[c[k]].age + COOP_PLAN_SAME)
                        fresh = 0; /* (old, or not come together) */
                s_plan.lv[g] = lv;
                if (fresh) { /* all just came: the same fresh level, no transfer */
                    for (k = 0; k < nC; k++)
                        coop_plan_give(c[k], g, 0);
                } else { /* the one there longest has the world; one newcomer */
                    src = c[0];
                    for (k = 1; k < nC; k++)
                        if (in[c[k]].age > in[src].age)
                            src = c[k];
                    n = src == c[0] ? c[1] : c[0];
                    for (k = 0; k < nC; k++)
                        if (c[k] != src && in[c[k]].age > in[n].age)
                            n = c[k];
                    coop_plan_give(src, g, 1);
                    coop_plan_give(n, g, 2);
                }
                coop_log(166, lv, g, nC * 100 + fresh);
            }
        }
    }
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        out->pl[a] = (u8)(s_plan.g[a] << 3 | s_plan.r[a]);
    out->frOld = s_plan.frOld;
    out->pad = coop_chars_pad(); /* (1.3.9: the guests' characters, coop_four.cpp) */
    out->fr = s_plan.fr;
}
/* At the meeting's first common frame, on both consoles alike. */
static void coop_meet_sync(void) {
    g_actor_rng = COOP_ACTOR_SEED; /* the random states: the same from here */
    g_minigame_rng = COOP_MINIGAME_RNG_SEED;
    s_player_rng = COOP_PLAYER_RNG_SEED;
    {
        int k, nk = s_four ? s_sync.nm : 1;
        for (k = 0; k < nk; k++) { /* (4-player mode: every member's, by aid) */
            if (s_four)
                coop_blob_for(s_sync.m[k].aid);
            if (coop_blob_ready()) {
                u32 ev = 0;
                int i, w;
                s_by_id_n = 0; /* a new coop_object_by_id batch */
                for (i = 0; i < 4; i++)
                    ev |= (u32)coop_blob_1()->have[6 + i] << (i * 8);
#if COOP_NOLS
                s_event_flags |= (s32)(ev & ~coop_world_pkg_evbits()); /* the union, both sides, of the bits no
                                   package owns: theirs come from their events (a blob taken earlier brought back a
                                   switch just run out, its bit stuck with no switch running: WP-W) */
#else
                s_event_flags |= (s32)ev; /* the union, both sides */
#endif
                for (w = 0; w < 16; w++)
                    coop_gone_apply(w, coop_have_word(w));
                coop_object_apply(0); /* both consoles: the further state of each object */
            }
        }
        coop_blob_for(-1);
    }
#if COOP_NOLS
    {   /* (B 27/12, DESYNC.md's THI return row, G7a's find) a big fire piranha plant is made even dead (its
           profile's ACTOR_FLAG_SPAWN_IF_DEAD: on_create only puts m_alive at 0, it fights again), so the row
           bit coop_gone_apply put before it was made (the share's first pass, at once for one back in the
           level) never kept it away. One whose bit is set here now goes, as on the console that beat it
           (G7a's 74ff6af: the first one alive then leads them, its counts as seen here) */
        dActor_c *a;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if (a->actor_id_value == PROFILE_FIREPAKUN && !a->should_be_killed && a->get_bit_in_death_table())
                coop_sync_kill(a);
    }
#endif
    coop_log(55, g_current_sublevel, g_current_star_id, coop_blob_ready());
}
/* The other player's counters, from its blob (both consoles alike). */
static void coop_peer_counters(int slot) { /* (the blob: coop_blob_1's) */
    if (!coop_blob_ready())
        return;
    g_num_coins[slot] = (short)(coop_blob_1()->have[1] | coop_blob_1()->have[2] << 8);
    g_num_red_coins[slot] = (s8)coop_blob_1()->have[3];
    g_num_stage_stars[slot] = (s8)coop_blob_1()->have[4];
    /* (B 29/12, night review) its own count here: its park not shown too (coop_hud_coins). A join's start over parks
       every member's (coop_sync_end) and the counters' loop gives them again from frame 4 (boss_arena.inc), before its
       spawn unparks it (players.inc): both on our HUD a frame or more, at each join, the 100 coins' star with them */
    s_coin_park[coop_puppet_to_aid(slot) & (COOP_MAX_PLAYERS - 1)].on = 0;
}
/* The other player's character changed (a character door on its console):
   the same body swap here. set_real_character writes the save's character (put
   back) and loads the voices: in a session, ours and its new one (coop_voice_group). */
#include "engine/save/save_section.h"
void coop_our_char_bgm(void); /* coop_music.cpp: our NCS_GRP_CHARBGM_x back in when out */
void coop_set_peer_char_of(int slot, int c) {
    daPly_c *q = g_players[slot & (COOP_MAX_PLAYERS - 1)];
    u8 mine = g_save_block.file.m_character;
    q->set_real_character((u32)c);
    g_save_block.file.m_character = mine;
    if (g_players[0] != 0) {
        if (!coop_native_running())
            g_players[0]->play_character_sound();
        coop_our_char_bgm(); /* our power-up music group, if a voice load took it out (coop_music.cpp) */
    }
    coop_log(56, s_sync.F, c, 0);
}
