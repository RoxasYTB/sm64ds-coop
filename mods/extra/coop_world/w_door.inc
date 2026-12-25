/* coop_world.cpp's part (classes.inc): WP-P, the doors and star doors. What
   they do is coop_native.cpp's (coop_native/doors_nols.inc: the doors, the
   castle's trapdoor) and coop_door.cpp's (the star gates): each event about
   one goes there, played the frame it comes (before the stage runs). The
   doors and gates get their ids there too (load_door_objects spawns them
   with no death table id: COOP_WID_DOORS). No snapshot, no owner: the
   opener's console decides its swing and sends it once. */
extern "C" void coop_wdoor_take(dActor_c *a, int from, const u8 *arg); /* a swing (COOP_WEV_CLASS) */
extern "C" void coop_wgate_take(dActor_c *a, int from, const u8 *arg); /* an opening (COOP_WEV_CLASS) */
extern "C" void coop_wtrap_take(dActor_c *a, int from, const u8 *arg); /* the trapdoor (COOP_WEV_STATE) */
static void coop_wdoor_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_CLASS)
        coop_wdoor_take(a, e->from, e->arg);
}
static void coop_wgate_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_CLASS)
        coop_wgate_take(a, e->from, e->arg);
}
static void coop_wtrap_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_STATE)
        coop_wtrap_take(a, e->from, e->arg);
}
#define COOP_WCLASS_EVENTS(p, f) {(p), 0, 0, 0, 0, (f)} /* (its events only) */
