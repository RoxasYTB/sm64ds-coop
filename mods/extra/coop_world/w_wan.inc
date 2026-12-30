/* ---- Bob-omb Battlefield (its overlay: coop_lv06): the Chain Chomp's landings (B 28/12) ----
   Its landing's dust and sound (play_landing_effects: the huge landing dust, effect 177, and its step's sound) are
   its decider's only, the others' at its word. Each console's copy ran its own retail AI between two snapshots,
   its own hops and lunges, and each made its dust at its own landings: 177 at one console alone 1.23 s, at another
   0.5 s twice (BOT-S1's BoB 7 2J, l48 and l49; QA's EFFETS.md). behavior's call of play_landing_effects (its only
   one) is sent to coop_lv06_wan_land: a BL in BoB's overlay, put back by retail at each load, set again by the
   package's frame. In a session its decider plays them and tells the others its place (COOP_WEV_CLASS,
   COOP_WWAN_LAND); a copy plays none of its own, and its decider's at its word, at that place (its own may be
   up: its hop goes on, its snapshots bring it down). Its class is here, the core's walker with its event (the
   core's table has no line for it: a package's class is for a profile the core's table has not). Its release
   (WP-D, w_wpd.inc) unshares it (m_death_table_id -1): from there each console plays its own, as before.
   (WP-B3 29/12, x20) Its decider's own dust is made as its copies' are, wherever its camera looks: its update one for
   the other players alone here (out of our camera: coop_fx_hide) made no particle, theirs at its word came all the
   same (an event's, out of any update). BoB 7 4J, Mario's console the Chomp's decider (given at the end of his arrival's
   window, back by the lab's warp), the Chomp 169 off its landing, out of his camera: its dust at Luigi's, Wario's and
   Yoshi's, none at his, 0.6 s, his camera on it (BOT-NAV, l69lean; the scanner's FX_HIDE: his WANWAN hidden) */
extern "C" int coop_fx_hid_swap(int v); /* (coop_native/shadows_fx.inc) */
extern CoopLvPkg coop_lv06_wan;
#pragma section coop_lv06 begin
extern "C" char _ZN10daWanwan_c8behaviorEv[], _ZN10daWanwan_c20play_landing_effectsEv[];
#define COOP_WWAN_LAND 1   /* (its class's code) its landing: arg[1..6] its decider's place, x, y, z >> 12 */
#define COOP_WWAN_WORDS 74 /* behavior's words (0x128 bytes) */
static u8 s_lv06_wan_at;   /* (its BSS: 0 at each load) behavior's word with the BL, once found */
static void coop_lv06_wan_ev(dActor_c *a, const CoopWorldEv *e) {
    daWanwan_c *w = (daWanwan_c *)a;
    FxVec3 was = w->m_pos;
    int k;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WWAN_LAND)
        return;
    for (k = 0; k < 3; k++)
        (&w->m_pos.x)[k] = (s32)(s16)(e->arg[1 + 2 * k] | e->arg[2 + 2 * k] << 8) << 12;
    w->play_landing_effects(); /* (its dust where its decider's came down; its sound at ours) */
    w->m_pos = was;
}
static CoopWorldClass s_lv06_wan_cls = {PROFILE_WANWAN, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS, /* (x212, 30/12: seen from
    past COOP_WNEAR, a snapshot a second, 171 apart for 1.4 s, BoB 7 2J) */ coop_world_put_pos,
                                        coop_world_take_pos, coop_lv06_wan_ev, 0}; /* (not const: in its overlay) */
static const CoopWorldClass *coop_lv06_wan_cls(u16 profile) { return profile == PROFILE_WANWAN ? &s_lv06_wan_cls : 0; }
#pragma push
#pragma thumb off /* (called by its overlay's ARM code: a BL, no change of state; tools/arm_only.txt) */
extern "C" void coop_lv06_wan_land(daWanwan_c *w) {
    int h = -1;
    if (coop_world_on() && coop_world_wid(w) != COOP_WID_NONE) {
        CoopWorldEv e;
        int k;
        if (!coop_world_decides(w))
            return; /* (a copy: its decider's at its word) */
        for (k = 0; k < 4; k++)
            if (k != (s_w.s.me & 3) && coop_w_dist2(w, k) < (u32)COOP_WFAR * COOP_WFAR)
                break; /* (another player this near: told. Nobody: none told, its walk's hop each 20 frames all the
                          session long, a third of its decider's block each, G7b; coop_w_dist2 in w_clock.inc) */
        if (k < 4) {
            e.type = COOP_WEV_CLASS;
            e.from = 0;
            e.wid = coop_world_wid(w);
            e.arg[0] = COOP_WWAN_LAND;
            for (k = 0; k < 3; k++) {
                u32 v = (u32)((&w->m_pos.x)[k] >> 12);
                e.arg[1 + 2 * k] = (u8)v;
                e.arg[2 + 2 * k] = (u8)(v >> 8);
            }
            e.arg[7] = 0;
            (void)coop_world_send(&e); /* (the queue full: theirs lost, ours still made) */
            h = coop_fx_hid_swap(0); /* (x20: ours made as theirs, above) */
        }
    }
    w->play_landing_effects();
    if (h >= 0)
        (void)coop_fx_hid_swap(h);
}
#pragma pop
/* behavior's BL to play_landing_effects one to coop_lv06_wan_land (its overlay reloaded with the level: retail's
   again, set again) */
static void coop_lv06_wan_frame(void) {
    volatile u32 *c = (volatile u32 *)_ZN10daWanwan_c8behaviorEv;
    u32 n;
    for (n = s_lv06_wan_at; n < COOP_WWAN_WORDS; n++) {
        u32 v = c[n], at = (u32)&c[n] + 8, t = at + (u32)((s32)(v << 8) >> 6);
        if ((v & 0x0f000000) != 0x0b000000 || v >> 28 == 0xf ||
            (t != (u32)_ZN10daWanwan_c20play_landing_effectsEv && t != (u32)&coop_lv06_wan_land))
            continue;
        s_lv06_wan_at = (u8)n;
        if (t == (u32)&coop_lv06_wan_land)
            return; /* (ours already) */
        c[n] = (v & 0xff000000) | (((u32)&coop_lv06_wan_land - at) >> 2 & 0xffffff);
        DC_FlushRange((const void *)&c[n], 4);
        IC_InvalidateRange((void *)&c[n], 4);
        return;
    }
    s_lv06_wan_at = 0;
}
CoopLvPkg coop_lv06_wan = {COOP_LV_MAGIC, SUBLEVEL_BOMBHEI_MAP, {0, 0, 0}, coop_lv06_wan_cls, coop_lv06_wan_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv06 end
