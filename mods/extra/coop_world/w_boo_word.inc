/* coop_world/w_boo_word.inc (WP-B3): the one-way states' words and their resending, in a level's overlay.
   w_boo.inc includes it in the section of each level that has such states (the courtyard, Big Boo's Haunt,
   King Boo's arena); B3P(name) names its functions and its table for that section (nothing const:
   CORE-API.md §10). Its table is the overlay's bss: empty at each entry, its level loaded again with it.
   - A one-way state (a hunt Boo's kill, a Big Boo's defeat, the bookshelf open, Big Mr. I's death, the
     merry-go-round stopped) goes out once from the console where it happens (B3P(say): COOP_WEV_STATE on its
     object, arg[1] our aid, arg[2] >> 4 its cinematic's player: its COOP_ACTOR_CINE here, else ours (all in
     arg[0..4]: a COOP_WEV_STATE carries no more), arg[3..4] its angle y), is noted there and where it comes in
     (B3P(note));
   - a member who comes in later gets every noted state again from each member (B3_RESYNC: the union), once
     B3_RESYNC_DELAY frames have passed (B3P(resend), each frame from its level's frame, a session on or not:
     the members it saw last). */
static struct {
    u8 mem;             /* the members last frame */
    u8 gn, rs;          /* states noted; 1 + the next one to send again (0: none) */
    u8 rsT;             /* frames to the resend */
    u16 g[B3_GONE_MAX]; /* each: its object (wid < COOP_WID_DIDS) | its key - B3_KEY_HUNT << 9 */
} B3P(w);
static void B3P(note)(CoopWid w, u8 key) { /* a one-way state, for a member who comes later */
    int k;
    u16 g = (u16)(w | (key - B3_KEY_HUNT) << 9);
    if (w >= COOP_WID_DIDS)
        return;
    for (k = 0; k < B3P(w).gn; k++)
        if (B3P(w).g[k] == g)
            return;
    if (B3P(w).gn < B3_GONE_MAX)
        B3P(w).g[B3P(w).gn++] = g;
}
static int B3P(send)(CoopWid w, u8 key, u8 a1, u8 a2) {
    CoopWorldEv e;
    dActor_c *o;
    u16 y;
    u8 c;
    if (w == COOP_WID_NONE)
        return 1;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_STATE;
    e.wid = w;
    e.arg[0] = key;
    e.arg[1] = a1;
    o = coop_world_find(w); /* (arg[3..4] its angle y: where the merry-go-round stopped) */
    y = o != 0 ? (u16)o->m_angle.y : 0;
    e.arg[3] = (u8)y;
    e.arg[4] = (u8)(y >> 8);
    c = (u8)(o != 0 ? COOP_ACTOR_CINE(o) & 7 : 0); /* (what it sets off: the camera rule's player, aid + 1) */
    if (c == 0)
        c = (u8)(coop_world_me() + 1); /* (ours: our player's hit, ours alone) */
    e.arg[2] = (u8)(a2 | c << 4);
    return coop_world_send(&e);
}
static int B3P(say)(dActor_c *a, u8 key) { /* our word on a one-way state (noted for a member who comes): 1 sent */
    CoopWid w = coop_world_wid(a);
    if (!B3P(send)(w, key, (u8)coop_world_me(), 0))
        return 0;
    B3P(note)(w, key);
    return 1;
}
#if B3_WITH_BIG
/* a member's word on a one-way state: what it sets off here (a boss's defeat, a star) its cinematic's player's
   (arg[2] >> 4; the camera rule, WP-S's cine.inc: on every other console its camera and lock given back) */
static void B3P(cine)(dActor_c *o, const CoopWorldEv *e) {
    u8 t = (u8)(e->arg[2] >> 4 & 7);
    if (t == 0)
        t = g_coop_cine_ctx; /* (its sender's, coop_world_in) */
    COOP_ACTOR_CINE(o) = (u8)((COOP_ACTOR_CINE(o) & ~7) | t);
}
static int B3P(down)(const daTrs_c *t) { /* a Big Boo's, King Boo's defeat started here */
    if (t->m_boo_flags.defeated)
        return 1;
#if B3_WITH_KING
    if (t->m_variant == B3_KING) /* (his defeat's talk, then his key) */
        return t->m_state == B3_KING_DEFEATED || t->m_state == B3_KING_TALK ||
               (t->m_state == B3_BIG_HIT && t->m_hit_points == 0);
#endif
    return t->m_state == B3_BIG_DEFEATED || (t->m_state == B3_BIG_HIT && t->m_hit_points == 0);
}
#endif
/* a one-way state noted here, still so in our world */
static int B3P(still)(CoopWid w, int key) {
    dActor_c *o = coop_world_find(w);
    if (o == 0)
        return 1; /* (gone here) */
    if (key == B3_KEY_HUNT)
        return ((daTrs_c *)o)->m_state == B3_TRS_DYING || ((daTrs_c *)o)->m_state == B3_TRS_DEFEATED;
#if B3_WITH_BIG
    if (key == B3_KEY_BIG_DOWN)
        return B3P(down)((daTrs_c *)o);
#endif
#if B3_WITH_TRAPS
    if (key == B3_KEY_SHELF || key == B3_KEY_MGR) /* (BOOKSHELF_STATE_WAIT_BOOKS, the merry-go-round turning: 0) */
        return ((daTrsTrap_c *)o)->m_state != 0;
    if (key == B3_KEY_EYE)
        return ((daEykn_c *)o)->mStateID == B3_EYE_DIE;
#endif
    return 1;
}
static void B3P(resend)(void) {
    u8 mem, me;
    if (!coop_world_on()) {
        B3P(w).mem = 0;
        return;
    }
    me = (u8)(1u << coop_world_me());
    mem = (u8)coop_world_members();
    if (mem & ~B3P(w).mem & ~me & 15) { /* a member came: our one-way states again, soon */
        B3P(w).rsT = B3_RESYNC_DELAY;
        B3P(w).rs = 0;
    }
    B3P(w).mem = mem;
    if (B3P(w).rsT != 0 && --B3P(w).rsT == 0)
        B3P(w).rs = 1;
    while (B3P(w).rs != 0 && B3P(w).rs <= B3P(w).gn) {
        u16 g = B3P(w).g[B3P(w).rs - 1];
        CoopWid w = (CoopWid)(g & (COOP_WID_DIDS - 1));
        u8 key = (u8)(B3_KEY_HUNT + (g >> 9));
        if (B3P(still)(w, key)) {
            if (s_w.qn >= COOP_WQ / 2)
                break; /* (our queue half full: the rest next frame; a full one pushes our oldest event out, which
                          a member not yet past it never gets: coop_world_send) */
            B3P(send)(w, key, (u8)coop_world_me(), B3_RESYNC);
            B3ST(11);
        }
        B3P(w).rs++;
    }
    if (B3P(w).rs > B3P(w).gn)
        B3P(w).rs = 0;
}
