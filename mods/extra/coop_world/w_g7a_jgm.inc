/* (G7a) a level's Lakitus and their Spinies, the same on every console (w_g7a_foes.inc's RR comment says how): RR's
   first, then (28/12, SYNC-AUDIT.md's 9) the Sunshine Isles' and THI huge's (w_g7a_lv.inc), each console's own Spinies
   till then. Included once in each such level's section, its names given: G7J(x) its functions', G7JS(x) its statics'
   (RR's as they were: coop_lv28_x, s_g7a_x); its defines w_g7a_foes.inc's (COOP_G7A_JGM_N...). No include guard. */
static struct {
    CoopWid wid;
    u8 used, mine, seen; /* (in use; its throws ours last frame: the authority's; a word of the authority's came) */
    u8 walk;             /* (its walk ours last frame: its way round streamed) */
    u8 last;             /* its m_state last frame */
    u8 count;            /* its throws (7 bits): ours counted, or the authority's last word */
    u8 pend;             /* (a copy) a throw of the authority's to play once it hovers */
    u8 tagq;             /* a throw of its started, its Spiny still to come */
    u8 doa;              /* (1 + a throw's number) told dead before its Spiny came */
    u8 here;             /* (seen this frame) */
    u8 byte, sent;       /* (ours) its byte this frame (jgm_byte), and last streamed */
    u8 late;             /* its next late name (ours), or past the last one the authority streamed (0..126) */
} G7JS(jgm)[COOP_G7A_JGM_N];
static struct {
    u32 uid;                  /* its unique_id */
    CoopWid wid;              /* its Lakitu's */
    u8 used, seq, seen, told; /* (in use; its throw's number; here this frame; dead by a member's word) */
    u8 mine;                  /* (ours, the authority's: its place streamed) */
    u8 pos[11];               /* (ours) its place this frame (coop_world_put_pos), for the stream: no list walk there */
    u8 fresh;                 /* (made here: our walks left till it is, its create deferred) */
    u8 grave;                 /* (dead by a word: our walks left till its slot is free) */
} G7JS(tgz)[COOP_G7A_TGZ_N];
static struct {
    CoopWid wid;
    u8 seq, reps; /* (told reps times more) */
} G7JS(dead)[4];  /* our Spinies dead here */
static u8 G7JS(tick), G7JS(next), G7JS(news), G7JS(fr), G7JS(on); /* (our stream's turns; the next Spiny it tells; a
                                                   throw or a wall of ours not streamed yet; our frames; the world's on) */
static int G7J(jgm_of)(CoopWid w) {
    int k;
    for (k = 0; k < COOP_G7A_JGM_N; k++)
        if (G7JS(jgm)[k].used && G7JS(jgm)[k].wid == w)
            return k;
    return -1;
}
static int G7J(jgm_slot)(CoopWid w) {
    int k = G7J(jgm_of)(w);
    if (k >= 0)
        return k;
    for (k = 0; k < COOP_G7A_JGM_N; k++)
        if (!G7JS(jgm)[k].used) {
            MI_CpuClear8(&G7JS(jgm)[k], sizeof(G7JS(jgm)[k]));
            G7JS(jgm)[k].used = 1;
            G7JS(jgm)[k].wid = w;
            return k;
        }
    return -1;
}
static u8 G7J(jgm_byte)(const dActor_c *a, int k) {
    return (u8)((((const daJgm_c *)a)->m_turn_dir & 1) | G7JS(jgm)[k].count << 1);
}
static int G7J(tgz_of)(CoopWid w, int seq) {
    int i;
    for (i = 0; i < COOP_G7A_TGZ_N; i++)
        if (G7JS(tgz)[i].used && G7JS(tgz)[i].wid == w && G7JS(tgz)[i].seq == seq)
            return i;
    return -1;
}
static daTgz_c *G7J(tgz_actor)(int i) { /* (its Spiny, alive, or 0) */
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_TOGEZO, a)) != 0)
        if (a->unique_id == G7JS(tgz)[i].uid)
            return COOP_G7A_LIVE(a) ? (daTgz_c *)a : 0;
    return 0;
}
static int G7J(tgz_room)(void) { /* (a free slot, else the oldest grave's; none: -1) */
    int i, b = -1;
    for (i = 0; i < COOP_G7A_TGZ_N; i++) {
        if (!G7JS(tgz)[i].used)
            return i;
        if (G7JS(tgz)[i].grave != 0 && (b < 0 || G7JS(tgz)[i].grave < G7JS(tgz)[b].grave))
            b = i;
    }
    return b;
}
void coop_sync_kill(dActor_c *a); /* (coop_native's sync_state.inc) */
static void G7J(tgz_kill)(int i, daTgz_c *t) {
    G7JS(tgz)[i].told = 1; /* (not told again: dead by a member's word) */
    G7JS(tgz)[i].mine = 0; /* (its place not streamed any more) */
    G7JS(tgz)[i].grave = COOP_G7A_GRAVE;
    t->poof_dust();
    play_bank3_sound_at_position(NCS_SE_SCT_ENEMYDOWN, &t->m_cam_space_pos); /* (spiny.cpp's, with its poof) */
    coop_sync_kill(t); /* (in a Yoshi's mouth: once let go, else that Yoshi's pointer dangles) */
}
/* a Spiny new here: the throw of the nearest Lakitu throwing, its Spiny still to come (none: no throw's) */
static void G7J(tgz_new)(daTgz_c *t) {
    dActor_c *a = 0;
    s32 d, bd = 0x7fffffff;
    int i = G7J(tgz_room)(), k, kb = -1;
    if (i < 0)
        return;
    while ((a = dActor_c::find_with_actor_id(PROFILE_JUGEM, a)) != 0) {
        const daJgm_c *j = (const daJgm_c *)a;
        CoopWid w = coop_world_wid(a);
        if (w == COOP_WID_NONE || j->m_state != COOP_G7A_JGM_THROW || (k = G7J(jgm_of)(w)) < 0 || !G7JS(jgm)[k].tagq)
            continue;
        d = coop_w_abs((t->m_pos.x - j->m_throw_pos.x) >> 12) + coop_w_abs((t->m_pos.z - j->m_throw_pos.z) >> 12);
        if (d < bd) {
            bd = d;
            kb = k;
        }
    }
    MI_CpuClear8(&G7JS(tgz)[i], sizeof(G7JS(tgz)[i]));
    G7JS(tgz)[i].used = G7JS(tgz)[i].seen = 1;
    G7JS(tgz)[i].uid = t->unique_id;
    G7JS(tgz)[i].seq = COOP_G7A_NOSEQ;
    if (kb < 0)
        return;
    G7JS(jgm)[kb].tagq = 0;
    if (G7J(tgz_of)(G7JS(jgm)[kb].wid, G7JS(jgm)[kb].count) >= 0)
        return; /* (that throw's Spiny already here: this one of no throw's, its name to come) */
    G7JS(tgz)[i].wid = G7JS(jgm)[kb].wid;
    G7JS(tgz)[i].seq = G7JS(jgm)[kb].count;
    if (G7JS(jgm)[kb].doa == G7JS(jgm)[kb].count + 1) {
        G7JS(jgm)[kb].doa = 0;
        G7J(tgz_kill)(i, t); /* (told dead before it came) */
    }
}
/* (a word of the authority's on its Spiny of throw seq, none of that name here) the Spiny of no throw's nearest
   its place takes that name: one a newcomer got with the level (late_arrival.inc's transfer, born at its
   member's places); never while that Lakitu's throw of seq is still to come here (-2); none: -1 */
static int G7J(tgz_adopt)(CoopWid w, int seq, const u8 *pos) {
    dActor_c *a = 0;
    s32 x = (s16)coop_w_get16(pos), z = (s16)coop_w_get16(pos + 4), d, bd = 0x7fffffff;
    int i, k = G7J(jgm_of)(w), bi = -1;
    if (k >= 0 && G7JS(jgm)[k].count == seq && (G7JS(jgm)[k].tagq || G7JS(jgm)[k].pend))
        return -2;
    while ((a = dActor_c::find_with_actor_id(PROFILE_TOGEZO, a)) != 0) {
        if (!COOP_G7A_LIVE(a))
            continue;
        for (i = 0; i < COOP_G7A_TGZ_N && !(G7JS(tgz)[i].used && G7JS(tgz)[i].uid == a->unique_id); i++)
            ;
        if (i == COOP_G7A_TGZ_N || G7JS(tgz)[i].seq != COOP_G7A_NOSEQ)
            continue;
        d = coop_w_abs((a->m_pos.x >> 12) - x) + coop_w_abs((a->m_pos.z >> 12) - z);
        if (d < bd) {
            bd = d;
            bi = i;
        }
    }
    if (bi >= 0) {
        G7JS(tgz)[bi].wid = w;
        G7JS(tgz)[bi].seq = (u8)seq;
    }
    return bi;
}
/* (none to adopt) one made here at its place, as its Lakitu throws one (lakitu.cpp's update_throw_state), unless
   it died here (its death still told: the authority's word on it from before ours) or a death of that throw's came
   first; a throw's ahead of our count (its count's words lost): that throw done here, not played again */
static int G7J(tgz_make)(const dActor_c *j, CoopWid w, int seq, const u8 *pos) {
    FxVec3 p;
    Vector316 r;
    dActor_c *t;
    int i, k = G7J(jgm_of)(w), g;
    for (i = 0; i < 4; i++)
        if (G7JS(dead)[i].reps != 0 && G7JS(dead)[i].wid == w && G7JS(dead)[i].seq == seq)
            return -1;
    if ((k >= 0 && seq < COOP_G7A_LATE && G7JS(jgm)[k].doa == seq + 1) || (i = G7J(tgz_room)()) < 0)
        return -1;
    p.x = (fx32)(s16)coop_w_get16(pos) << 12;
    p.y = (fx32)(s16)coop_w_get16(pos + 2) << 12;
    p.z = (fx32)(s16)coop_w_get16(pos + 4) << 12;
    r.x = r.z = 0;
    r.y = (s16)coop_w_get16(pos + 6);
    if ((t = dActor_c::spawn(PROFILE_TOGEZO, 0, p, &r, j->m_area_id, -1)) == 0)
        return -1;
    if (k >= 0 && seq < COOP_G7A_LATE && (g = (seq - G7JS(jgm)[k].count) & 0x7f) >= 1 && g <= 3) {
        G7JS(jgm)[k].count = (u8)seq;
        G7JS(jgm)[k].pend = 0;
    }
    MI_CpuClear8(&G7JS(tgz)[i], sizeof(G7JS(tgz)[i]));
    G7JS(tgz)[i].used = G7JS(tgz)[i].seen = 1;
    G7JS(tgz)[i].fresh = 4; /* (not alive till its create: not gone, nor dead, before it is) */
    G7JS(tgz)[i].uid = t->unique_id;
    G7JS(tgz)[i].wid = w;
    G7JS(tgz)[i].seq = (u8)seq;
    return i;
}
/* (ours, a Spiny of no throw's: thrown while we were alone in the level) the next late name of the nearest Lakitu we throw
   for (the authority) */
static void G7J(tgz_late)(int i, const daTgz_c *t) {
    dActor_c *l;
    s32 d, bd = 0x7fffffff;
    int k, kb = -1;
    for (k = 0; k < COOP_G7A_JGM_N; k++) {
        if (!G7JS(jgm)[k].used || !G7JS(jgm)[k].mine || (l = coop_world_find(G7JS(jgm)[k].wid)) == 0 || !COOP_G7A_LIVE(l) ||
            !coop_world_am_authority())
            continue;
        d = coop_w_abs((t->m_pos.x - l->m_pos.x) >> 12) + coop_w_abs((t->m_pos.z - l->m_pos.z) >> 12);
        if (d < bd) {
            bd = d;
            kb = k;
        }
    }
    if (kb < 0)
        return;
    G7JS(tgz)[i].wid = G7JS(jgm)[kb].wid;
    G7JS(tgz)[i].seq = (u8)(COOP_G7A_LATE + G7JS(jgm)[kb].late);
    G7JS(jgm)[kb].late = (u8)(G7JS(jgm)[kb].late >= 126 ? 0 : G7JS(jgm)[kb].late + 1);
}
/* a Lakitu (each other frame, before the stage): the authority counts its throws as they start (the first ones
   a second on at least); a copy plays the authority's, and never picks one of its own. Its byte goes out from the
   console that walks it (its way round) and from the authority (its count) */
static void G7J(jgm_frame)(daJgm_c *j) {
    CoopWid w = coop_world_wid(j);
    int k, th;
    if (w == COOP_WID_NONE || (k = G7J(jgm_slot)(w)) < 0)
        return;
    G7JS(jgm)[k].here = 1;
    G7JS(jgm)[k].walk = (u8)(coop_world_decides(j) != 0);
    th = coop_world_am_authority() && G7JS(on) >= COOP_G7A_ON_WAIT; /* (a second of the world on first: a newcomer
                                                takes itself for the authority till its member's first block is taken) */
    if (th && G7JS(jgm)[k].mine) {
        if (j->m_state == COOP_G7A_JGM_THROW && G7JS(jgm)[k].last != COOP_G7A_JGM_THROW) {
            G7JS(jgm)[k].count = (u8)((G7JS(jgm)[k].count + 1) & 0x7f);
            G7JS(jgm)[k].tagq = 1;
        }
        G7JS(jgm)[k].last = (u8)j->m_state;
    } else {
        G7JS(jgm)[k].mine = (u8)th; /* (ours from now: the count goes on from its last word, a throw of it still to
                                       play played) */
        G7JS(jgm)[k].last = (u8)j->m_state;
        if (j->m_state == COOP_G7A_JGM_HOVER) {
            if (G7JS(jgm)[k].pend) {
                G7JS(jgm)[k].pend = 0;
                G7JS(jgm)[k].tagq = 1;
                j->m_state_handlers += COOP_G7A_JGM_THROW - COOP_G7A_JGM_HOVER; /* (set_state(STATE_THROW)'s) */
                j->enter_throw_state();
                G7JS(jgm)[k].last = COOP_G7A_JGM_THROW;
            } else if (j->m_timer < (G7JS(jgm)[k].mine ? COOP_G7A_JGM_TAKE : 3))
                j->m_timer = G7JS(jgm)[k].mine ? COOP_G7A_JGM_TAKE : 3; /* (a copy: two of its hover's countdowns till
                                                                          our next look, never its own throw) */
        } else if (G7JS(jgm)[k].mine)
            G7JS(jgm)[k].pend = 0; /* (ours from now, mid-throw: no word of the authority's to play any more) */
    }
    if (G7JS(jgm)[k].walk || G7JS(jgm)[k].mine) {
        G7JS(jgm)[k].byte = G7J(jgm_byte)(j, k);
        if (G7JS(jgm)[k].byte != G7JS(jgm)[k].sent)
            G7JS(news) = 1;
    }
}
/* a Spiny, alive (each other frame): a new one named; ours (the authority's) its place kept for the stream, a copy
   kept to the authority's way */
static void G7J(tgz_frame)(daTgz_c *t) {
    int i;
    for (i = 0; i < COOP_G7A_TGZ_N && !(G7JS(tgz)[i].used && G7JS(tgz)[i].uid == t->unique_id); i++)
        ;
    if (i == COOP_G7A_TGZ_N) {
        G7J(tgz_new)(t);
        return;
    }
    G7JS(tgz)[i].seen = 1;
    G7JS(tgz)[i].mine = 0;
    G7JS(tgz)[i].fresh = 0;
    if (G7JS(tgz)[i].told) {
        if (G7JS(tgz)[i].grave == 0)
            G7J(tgz_kill)(i, t); /* (made here, told dead before it was alive; killed already: in a mouth till let go) */
        return;
    }
    if (G7JS(tgz)[i].seq == COOP_G7A_NOSEQ && G7JS(on) >= COOP_G7A_ON_WAIT)
        G7J(tgz_late)(i, t);
    if (G7JS(tgz)[i].seq == COOP_G7A_NOSEQ)
        return; /* (its Lakitu's wid a name only: its Spinies shared on once it is dead, x105 WP-B4 29/12) */
    if (coop_world_am_authority()) {
        G7JS(tgz)[i].mine = 1;
        coop_world_put_pos(t, G7JS(tgz)[i].pos);
    } else if (t->m_state == COOP_G7A_TGZ_WALK) {
        t->m_turn_target = t->m_angle.y; /* (a copy's: the authority's way only, jugem_in) */
        if (t->m_action_timer < 3)
            t->m_action_timer = 3;
    }
}
/* each other frame, before the stage: the level's Lakitus and Spinies in one walk of the actor list (~800 nodes), then
   each Spiny gone since told (dead here), unless its Lakitu is gone too (the level left: all its actors going) */
static void G7J(frame)(void) {
    dActor_c *a;
    int i, k;
    if (!coop_world_on()) {
        G7JS(on) = 0;
        return;
    }
    if (G7JS(on) < COOP_G7A_ON_WAIT)
        G7JS(on)++;
    if ((++G7JS(fr) & 1) != 0)
        return;
    for (k = 0; k < COOP_G7A_JGM_N; k++)
        G7JS(jgm)[k].here = 0;
    for (i = 0; i < COOP_G7A_TGZ_N; i++)
        G7JS(tgz)[i].seen = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (a->actor_id_value == PROFILE_JUGEM)
            G7J(jgm_frame)((daJgm_c *)a);
        else if (a->actor_id_value == PROFILE_TOGEZO && COOP_G7A_LIVE(a))
            G7J(tgz_frame)((daTgz_c *)a);
    for (i = 0; i < COOP_G7A_TGZ_N; i++) {
        if (!G7JS(tgz)[i].used || G7JS(tgz)[i].seen)
            continue;
        if (G7JS(tgz)[i].grave != 0) { /* (dead by a word: its name kept a while, nothing told) */
            if (--G7JS(tgz)[i].grave == 0)
                G7JS(tgz)[i].used = 0;
            continue;
        }
        if (G7JS(tgz)[i].fresh != 0) { /* (made here, its create to come: gone unseen, no death of the authority's) */
            if (--G7JS(tgz)[i].fresh == 0)
                G7JS(tgz)[i].used = 0;
            continue;
        }
        G7JS(tgz)[i].used = 0; /* (gone) */
        if (G7JS(tgz)[i].told || G7JS(tgz)[i].seq == COOP_G7A_NOSEQ || g_next_sublevel >= 0)
            continue; /* (the level left: all its actors going; its Lakitu dead: its Spinies' deaths told still) */
        for (k = 0; k < 3 && G7JS(dead)[k].reps != 0; k++)
            ;
        G7JS(dead)[k].wid = G7JS(tgz)[i].wid; /* (four at once at most: else the last one's place) */
        G7JS(dead)[k].seq = G7JS(tgz)[i].seq;
        G7JS(dead)[k].reps = COOP_G7A_DEAD_REPS;
    }
}
/* our record, in turn (every other one ours, our dead and our Lakitus' news at once): our dead Spinies, our
   Lakitus, or one of our Spinies' places; from what our last frame saw (frame: no list walk here) */
static int G7J(jugem_out)(u8 *d, int room) {
    int n = 1, k, i, news = G7JS(news);
    if (!coop_world_on() || room < 4)
        return 0;
    G7JS(tick)++;
    for (k = 0; k < 4; k++)
        if (G7JS(dead)[k].reps != 0 && n + 3 <= room && (G7JS(dead)[k].reps == COOP_G7A_DEAD_REPS || (G7JS(tick) & 3) == 0)) {
            d[n] = (u8)G7JS(dead)[k].wid;
            d[n + 1] = (u8)(G7JS(dead)[k].wid >> 8);
            d[n + 2] = G7JS(dead)[k].seq;
            n += 3;
            G7JS(dead)[k].reps--;
        }
    if (n > 1) {
        d[0] = COOP_G7A_RR_D;
        return n;
    }
    if (!news && (G7JS(tick) & 1) != 0)
        return 0;
    if (!news && (G7JS(tick) & 6) != 0 && room >= 15)
        for (k = 0; k < COOP_G7A_TGZ_N; k++) {
            i = (G7JS(next) + k) % COOP_G7A_TGZ_N;
            if (!G7JS(tgz)[i].used || !G7JS(tgz)[i].mine)
                continue;
            G7JS(next) = (u8)(i + 1);
            d[0] = COOP_G7A_RR_S;
            d[1] = (u8)G7JS(tgz)[i].wid;
            d[2] = (u8)(G7JS(tgz)[i].wid >> 8);
            d[3] = G7JS(tgz)[i].seq;
            MI_CpuCopy8(G7JS(tgz)[i].pos, d + 4, 11);
            return 15;
        }
    for (k = 0; k < COOP_G7A_JGM_N && n + 3 <= room; k++) {
        if (!G7JS(jgm)[k].used || !G7JS(jgm)[k].here || !(G7JS(jgm)[k].mine || G7JS(jgm)[k].walk))
            continue;
        G7JS(jgm)[k].sent = G7JS(jgm)[k].byte;
        d[n] = (u8)G7JS(jgm)[k].wid;
        d[n + 1] = (u8)(G7JS(jgm)[k].wid >> 8);
        d[n + 2] = G7JS(jgm)[k].byte;
        n += 3;
    }
    G7JS(news) = 0; /* (each of ours with room told; the rest's news again next frame) */
    if (n == 1)
        return 0;
    d[0] = COOP_G7A_RR_L;
    return n;
}
/* a member's record: its dead Spinies (anyone's word), its Spinies' (the authority's only), or its Lakitus' (their
   way round from their walk's decider, their count from the authority) */
static void G7J(jugem_in)(int aid, const u8 *d, int len, s16 f) {
    dActor_c *a;
    daTgz_c *t;
    int k, s, g, i;
    u8 o;
    CoopWid w;
    (void)f;
    if (len < 1)
        return;
    if (d[0] == COOP_G7A_RR_D) {
        for (k = 1; k + 3 <= len; k += 3) {
            w = (CoopWid)(d[k] | d[k + 1] << 8);
            if ((i = G7J(tgz_of)(w, d[k + 2])) >= 0) {
                if (!G7JS(tgz)[i].told && (t = G7J(tgz_actor)(i)) != 0)
                    G7J(tgz_kill)(i, t);
                else if (G7JS(tgz)[i].fresh != 0)
                    G7JS(tgz)[i].told = 1; /* (made here, not alive yet: it dies as it comes) */
            } else if (d[k + 2] < COOP_G7A_LATE && (s = G7J(jgm_of)(w)) >= 0)
                G7JS(jgm)[s].doa = (u8)(d[k + 2] + 1); /* (a throw's, its Spiny not come yet) */
        }
        return;
    }
    if (d[0] == COOP_G7A_RR_S) {
        if (len < 15)
            return;
        w = (CoopWid)(d[1] | d[2] << 8);
        a = coop_world_find(w);
        if ((a != 0 && a->actor_id_value != PROFILE_JUGEM) || coop_world_am_authority() || coop_world_authority() != aid)
            return; /* (not the authority's word; its Lakitu dead: its Spinies known here still guided) */
        if (d[3] >= COOP_G7A_LATE && d[3] != COOP_G7A_NOSEQ && (s = G7J(jgm_slot)(w)) >= 0 &&
            (g = d[3] - COOP_G7A_LATE + 1 > 126 ? 126 : d[3] - COOP_G7A_LATE + 1) > G7JS(jgm)[s].late)
            G7JS(jgm)[s].late = (u8)g; /* (ours from a handover on: past the authority's; 0..126, never NOSEQ) */
        if ((i = G7J(tgz_of)(w, d[3])) < 0 && (i = G7J(tgz_adopt)(w, d[3], d + 4)) == -1)
            i = a != 0 ? G7J(tgz_make)(a, w, d[3], d + 4) : -1; /* (a new one: from its Lakitu, alive) */
        if (i < 0)
            return; /* (its throw still to come here, dead here, or no room) */
        if ((t = G7J(tgz_actor)(i)) == 0 || (t->m_state != COOP_G7A_TGZ_SPIN && t->m_state != COOP_G7A_TGZ_WALK))
            return; /* (knocked, or in a mouth, here: its own) */
        coop_world_take_pos(t, d + 4, 2);
        t->m_turn_target = t->m_angle.y;
        return;
    }
    if (d[0] != COOP_G7A_RR_L)
        return;
    for (k = 1; k + 3 <= len; k += 3) {
        w = (CoopWid)(d[k] | d[k + 1] << 8);
        a = coop_world_find(w);
        o = coop_world_owner(w);
        if (a == 0 || a->actor_id_value != PROFILE_JUGEM || (s = G7J(jgm_slot)(w)) < 0)
            continue;
        if (!coop_world_decides(a) && (o == COOP_AID_NONE ? coop_world_authority() : o) == aid)
            ((daJgm_c *)a)->m_turn_dir = (u8)(d[k + 2] & 1); /* (its walk's decider's word) */
        if (coop_world_am_authority() || coop_world_authority() != aid)
            continue; /* (its throws: the authority's word only) */
        g = ((d[k + 2] >> 1) - G7JS(jgm)[s].count) & 0x7f;
        if (G7JS(jgm)[s].seen && g >= 0x7d)
            continue; /* (1-3 behind ours: an older word come after a newer one, ours kept: no throw played twice) */
        if (G7JS(jgm)[s].seen && g >= 1 && g <= 3)
            G7JS(jgm)[s].pend = 1; /* (one throw on, or a few words missed: one throw; a jump: none) */
        G7JS(jgm)[s].count = (u8)(d[k + 2] >> 1);
        G7JS(jgm)[s].seen = 1;
    }
}
