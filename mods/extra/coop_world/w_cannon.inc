/* WP-C (canons): the player cannon, its token and its ride, and the walls its
   shot breaks. The code is mods/extra/coop_cannon.cpp's (its header: "No
   lockstep"); the CANNON class line only routes our COOP_WEV_CLASS events there.
   No snapshot (len 0): a cannon's ride is its rider's truth, a wall's break an
   event. Codes 0x30-0x34 on a cannon (CNN_REQ, GRANT, FREE, AIM, SHOT), 0x38
   on a wall (CNN_WALL). The walls (BK_KABE00/01, Whomp's Fortress only) are a
   level package in WF's overlay: coop_lv07_cannon (lv_pkgs.inc), its class and
   its frame there. */
extern "C" void coop_wpc_event(dActor_c *a, const CoopWorldEv *e); /* coop_cannon.cpp */
/* (B, coordinator 27/12 19:59) the water bomb cannons' snapshot (variants 0, 1: their aim for one who comes), coop_cannon.cpp */
extern "C" void coop_cannon_put(const dActor_c *a, u8 *d);
extern "C" void coop_cannon_take(dActor_c *a, const u8 *d, s32 age);
extern "C" int coop_cannon_want(const dActor_c *a);
