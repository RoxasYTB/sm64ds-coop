/* G5's push blocks, one level's package (coop_world/w_push.inc includes it inside that level's
   section, COOP_PB(x) giving its names that level's number): its code and its state in the level's
   overlay, nothing resident but s_wh.pushed (the wall our player pushed, coop_world_held_pushed).
   A push block our player pushes is ours while it does (claimed: its snapshots go out, ours wins
   over the others'), and where it stopped goes out once the push is over (COOP_WH_PUSHED). Its
   state is its bss: 0 at each load of the overlay (no push of ours yet). */
static u8 COOP_PB(s_pb_on);  /* 1: our player pushes s_pb_w */
static CoopWid COOP_PB(s_pb_w);
static s32 COOP_PB(s_pb_F);  /* our frame of its last push */

/* its model and its collider where it is now (moved by a snapshot or a push's end) */
static void COOP_PB(coop_pb_moved)(dActor_c *a) {
    daObjPushblock_c *b = (daObjPushblock_c *)a;
    b->update_model_pos_and_rot_y();
    b->update_clsn_pos_and_rot();
}
static int COOP_PB(coop_pb_ours)(dActor_c *a) { return COOP_PB(s_pb_on) && coop_world_wid(a) == COOP_PB(s_pb_w); }
/* its snapshot: toward its pusher's place (not while ours pushes it) */
static void COOP_PB(coop_pb_take)(dActor_c *a, const u8 *d, s32 age) {
    if (COOP_PB(coop_pb_ours)(a))
        return;
    coop_world_take_pos(a, d, age);
    COOP_PB(coop_pb_moved)(a);
}
/* another's push over: its last place (not while ours pushes it), its owner's only: two pushing at
   once both claimed it, the authority's ruling says whose last place it is */
static void COOP_PB(coop_pb_event)(dActor_c *a, const CoopWorldEv *e) {
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WH_PUSHED || COOP_PB(coop_pb_ours)(a) ||
        coop_world_owner(coop_world_wid(a)) != e->from)
        return;
    coop_wh_put_at(a, e->arg + 1);
    COOP_PB(coop_pb_moved)(a);
    HST(19);
}
static CoopWorldClass COOP_PB(s_pb_class) = /* (not const: in the overlay) */
    {PROFILE_PUSHBLOCK, COOP_WSNAP_POS, COOP_WCF_CLAIM, coop_world_put_pos, COOP_PB(coop_pb_take), COOP_PB(coop_pb_event)};
static const CoopWorldClass *COOP_PB(coop_pb_cls)(u16 profile) {
    return profile == PROFILE_PUSHBLOCK ? &COOP_PB(s_pb_class) : 0;
}
/* each frame: the push our player began (the last frame's wall push, if a push block's), or its end */
static void COOP_PB(coop_pb_frame)(void) {
    CoopWid w = s_wh.pushed;
    dActor_c *a;
    s_wh.pushed = COOP_WID_NONE;
    if (!s_w.on) {
        COOP_PB(s_pb_on) = 0;
        return;
    }
    a = w != COOP_WID_NONE ? coop_world_find(w) : 0;
    if (a != 0 && a->actor_id_value == PROFILE_PUSHBLOCK) {
        if (!COOP_PB(s_pb_on) || COOP_PB(s_pb_w) != w) {
            COOP_PB(s_pb_on) = 1;
            COOP_PB(s_pb_w) = w;
            coop_world_claim(w);
        }
        COOP_PB(s_pb_F) = s_w.s.F;
    } else if (COOP_PB(s_pb_on) && (u32)(s_w.s.F - COOP_PB(s_pb_F)) > COOP_WH_PUSH_END) {
        COOP_PB(s_pb_on) = 0; /* (our push is over: where it stopped, out, if it is still ours) */
        if ((a = coop_world_find(COOP_PB(s_pb_w))) != 0 && coop_world_owner(COOP_PB(s_pb_w)) == coop_wh_me()) {
            coop_wh_send_at(a, COOP_PB(s_pb_w), COOP_WH_PUSHED, 0);
            HST(18);
        }
    }
}
CoopLvPkg COOP_PB(coop_lv_push) = {COOP_LV_MAGIC, COOP_PB_LEVEL, {0, 0, 0}, COOP_PB(coop_pb_cls), COOP_PB(coop_pb_frame), 0, 0, 0, 0, 0};
