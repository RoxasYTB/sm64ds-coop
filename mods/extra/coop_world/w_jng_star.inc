/* coop_world/w_jng_star.inc: WP-H, the Klepto's star (w_mount.inc's), its code once in each level's overlay
   whose Klepto carries one (CORE-API.md §10, as w_btfly.inc: WJS_LV the level on two digits, WJS(x)
   coop_lvNN_wjs_x): Shifting Sand Land's (coop_lv16_wph's frame and level_in call these), the tiny
   island's (coop_lv25_wph). One Klepto in each of those levels.
   (29/12, x72, BOT-NAV's thi.4 2J on l66lean) Mario hit it, its star fell on both consoles; he died and came
   back, his level made again: his Klepto had its star in its claws again, at his console alone (that star 18.2 s
   and 18.9 s his alone), and Luigi's, its star dropped, went as retail's does once off screen (behavior:
   CARRIES_STAR, nothing in its claws: mark_for_destruction, no death bit, nothing told), Mario's copy
   stood on (10.9 s, then 15.9 s his alone, seen from Luigi's view).
   Its star dropped at one console, it is dropped at every one: each console it dropped at says so
   (COOP_WEV_LEVEL COOP_WJS_KEY, arg[1] 1) at its drop and every COOP_WJNG_AGAIN frames (a member come: at once,
   its session's frame from 0), and a Klepto with its star still in its claws COOP_WJS_WAIT frames after it
   heard it lets it go as it is there: its star gone from its claws, no sound, no star falls (the fallen one
   is the level's, out at the others: WP-S's to a console arriving, COOP_WPS_C_BORN_OLD, 30 frames on, once
   ours is gone). (The wait: a hit sent with that word, its first, plays here after our next pass, cc.inc's
   s_w.rep, and its star falls here then, as there.)
   Its end stays retail's, off screen (the logic's view, every player's, the same on every console:
   coop_sync_cull's flags), but its decider's alone: once its star dropped its m_carried_item is
   COOP_WJS_OURS (2: CARRIES_STAR to all its code but that end), and its decider ends it out of every
   player's view (mark_for_destruction, as retail's) with its word (arg[1] 2); a copy ends at its own first
   frame out of view. Every console it ended at says so every COOP_WJNG_AGAIN frames, and one that comes in
   later, its Klepto still with its star in its claws, has both go at once (as the core's blobs' union does
   with what went before it came). No death bit: the death table's rows stay while its course does (the
   tiny island's through the huge one, SSL's through its pyramid: stage_scene.cpp's clear), and retail's
   Klepto, gone, comes back with its star once a player comes back from there (its fallen star, born, gone
   with the level): here too, once every player left its level. One gone with its star in its claws takes
   its star with it. Alone, the same end, ours (a member come later is told). */
#ifndef COOP_WJS_ONCE
#define COOP_WJS_ONCE
#define WJS_P(lv, x) coop_lv##lv##_wjs_##x
#define WJS_Q(lv, x) WJS_P(lv, x)
#define WJS(x) WJS_Q(WJS_LV, x)
#define COOP_WJS_KEY    0x61 /* (HOOKS.md wph-level) arg[1]: 1 its star dropped there, 2 its decider ended it */
#define COOP_WJS_OURS   2    /* its m_carried_item once its star dropped (retail's CARRIES_STAR, 1, ends it off screen) */
#define COOP_WJS_SILVER 2    /* (klepto_condor.cpp's JANGO_SILVER_STAR_MODE: the core's, health_objects.inc) */
#define COOP_WJS_WAIT   8    /* frames from a member's word to ours letting its star go (its hit replayed here first) */
typedef struct CoopWjs {
    CoopWphRef ref;  /* the Klepto */
    s32 held, tellF; /* its star's id in its claws at our last look (0: none); the session's frame at our last word */
    u16 n, hn;       /* our frames in the level (the first 64: a look for it each, then every COOP_WPH_SCAN); n at its first word */
    CoopWid wid;     /* its id (our words', once it is gone too) */
    u8 heard, told;  /* 1 its star dropped (there or here), 2 ended (there or here); told: 1 a word of ours out since */
    u8 mm;           /* (WP-S 29/12, x143) the world's members at our last look */
} CoopWjs;
#endif
static CoopWjs WJS(s); /* (the overlay's bss: 0 at each entry in the level) */
static daJango_c *WJS(find)(void) {
    CoopWjs *s = &WJS(s);
    dActor_c *k = coop_wph_ref(&s->ref);
    if (k == 0 && (s->n < 64 || (s->n & (COOP_WPH_SCAN - 1)) == 0)) { /* (at once: its star in its claws known) */
        k = dActor_c::find_with_actor_id(PROFILE_JANGO, 0);
        coop_wph_ref_set(&s->ref, k);
    }
    s->n++;
    return (daJango_c *)k;
}
/* our word (1 dropped, 2 ended), every COOP_WJNG_AGAIN frames (now: at once); 1 sent */
static int WJS(tell)(CoopWjs *s, int what, int now) {
    CoopWorldEv e;
    if (!s_w.on || (!now && s->told && (u32)(s_w.s.F - s->tellF) < COOP_WJNG_AGAIN))
        return 0;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    e.wid = s->wid;
    e.arg[0] = COOP_WJS_KEY;
    e.arg[1] = (u8)what;
    if (!coop_world_send(&e))
        return 0;
    s->told = 1;
    s->tellF = s_w.s.F;
    return 1;
}
static void WJS(frame)(void) {
    CoopWjs *s = &WJS(s);
    daJango_c *k = WJS(find)();
    dActor_c *h;
    u8 m = (u8)coop_world_members();
    /* (a member come: told at once, once it is in the world's members. WP-S 29/12, x143, WP-B1's: at 3 or 4 players,
       the world on through an arrival, the word of F 0 went before a newcomer's first record, acked by the others
       alone, the next one 90 frames on: its Klepto's star in its claws there till then, with the fallen one born
       there 30 frames after that record, two stars there ~1 s) */
    if (!s_w.on || (m & ~s->mm))
        s->told = 0;
    s->mm = m;
    if (k == 0) {
        if (s->held != 0 && (h = dActor_c::find_with_id((u32)s->held)) != 0 && h->actor_id_value == PROFILE_STAR && !h->should_be_killed)
            h->mark_for_destruction(); /* (it went with its star in its claws: its star with it) */
        s->held = 0;
        if (s->heard == 2)
            WJS(tell)(s, 2, 0); /* (ended: a member come is told) */
        return;
    }
    if (k->m_silver_star_flag == COOP_WJS_SILVER)
        return;
    s->wid = coop_world_wid(k);
    if (s->heard != 0 && (u16)(s->n - s->hn) >= COOP_WJS_WAIT && k->m_carried_item == 1 && k->m_held_actor_id != 0) {
        if ((h = dActor_c::find_with_id((u32)k->m_held_actor_id)) != 0)
            h->mark_for_destruction(); /* (dropped there: ours lets it go as it is there) */
        k->m_held_actor_id = 0;
        if (s->heard == 2) {
            k->mark_for_destruction(); /* (ended there before we came: ours at once too) */
            s->held = 0;
            return;
        }
    }
    s->held = k->m_held_actor_id;
    if (k->m_held_actor_id != 0 || (u32)(k->m_carried_item - 1) > 1u)
        return; /* (its star in its claws, or none: a cap's Klepto) */
    k->m_carried_item = COOP_WJS_OURS;
    if ((k->m_flags & ACTOR_MFLAG_OFF_SCREEN) &&
        (s->heard == 2 || !s_w.on || (coop_world_decides((const dActor_c *)k) && WJS(tell)(s, 2, 1)))) {
        k->mark_for_destruction(); /* (out of every player's view: retail's end) */
        s->heard = 2;
        s->held = 0;
        return;
    }
    WJS(tell)(s, 1, 0);
}
static int WJS(level_in)(const CoopWorldEv *e) {
    CoopWjs *s = &WJS(s);
    if (e->arg[0] != COOP_WJS_KEY)
        return 0;
    if (s->heard == 0)
        s->hn = s->n;
    if (e->arg[1] > s->heard)
        s->heard = e->arg[1]; /* (its frame acts on it, our Klepto found or not yet) */
    return 1;
}
