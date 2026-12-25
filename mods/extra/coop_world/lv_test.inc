/* COOP_LV_TEST 1 (a test build only, never a release): the level packages' mechanism's own test,
   a package in Bob-omb Battlefield's overlay (OV014). g_coop_lv_test (the lab: /api/mem):
     0 its frames since its overlay was loaded (its bss: 0 at each load)
     1 its class asks (coop_world_class for a profile the core's table has not)
     2 the times the core found it (one each load of OV014)
     3 the frames the core ran it (its frame hook called)
     4 its level when it last ran (SUBLEVEL_BOMBHEI_MAP), 5 s_loaded_level_overlay then
   In BoB: 0 and 3 count up together, 2 one more each time the level is entered; out of it,
   all still. */
#if COOP_LV_TEST
extern "C" u32 g_coop_lv_test[6];
u32 g_coop_lv_test[6];
extern CoopLvPkg coop_lv06_test;
#pragma define_section coop_lv06 ".coop_lv06" ".coop_lv06_bss" RWX
#pragma section coop_lv06 begin
static u32 s_lv06_frames; /* (in the overlay's bss: cleared at its load) */
static const CoopWorldClass *coop_lv06_cls(u16 profile) {
    (void)profile;
    g_coop_lv_test[1]++;
    return 0;
}
static void coop_lv06_frame(void) {
    g_coop_lv_test[0] = ++s_lv06_frames;
    g_coop_lv_test[4] = (u32)(s32)g_current_sublevel;
    g_coop_lv_test[5] = (u32)s_loaded_level_overlay;
}
CoopLvPkg coop_lv06_test = {COOP_LV_MAGIC, SUBLEVEL_BOMBHEI_MAP, {0, 0, 0}, coop_lv06_cls, coop_lv06_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv06 end
#endif
