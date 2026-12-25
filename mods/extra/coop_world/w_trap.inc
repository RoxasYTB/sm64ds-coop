/* coop_world.cpp's part (classes.inc): WP-P, the castle's trapdoor (C1_TRAP 36,
   Bowser's: castle_trap.cpp), CASTLE_1F's alone: a level package, its code
   and data in that level's overlay (OV010, CORE-API.md §10), its line in
   coop_world/lv_pkgs.inc; nothing of it resident.
   Its two leaves open when a player stands on one (on_stood_upon: the
   passenger's own floor query, our player's alone here: a puppet runs
   none). Our player's opening goes out (COOP_WEV_STATE on the spawner, a
   level object with its own id, key COOP_WDS_TRAP); the others open theirs
   if shut (m_trap_active, as a player standing on it would): a player
   standing on it there falls too. Each frame (the package's frame, before
   the stage runs) the first leaf's look is kept in its m_player_dist (the
   spawner alone reads its own); the spawner's m_open_speed (the leaves alone
   read theirs) is 1 while an opening another console sent plays (not sent
   back). */
#include "game/actors/object/castle_trap.h"
#include "game/stage/area_ids.h" /* (SUBLEVEL_CASTLE_1F) */
#define COOP_WDS_TRAP 0x54 /* COOP_WEV_STATE key: the trapdoor opened (on C1_TRAP's spawner) */
#if COOP_DEBUG
extern "C" u32 g_coop_wdoor_st[16]; /* (coop_native/doors_nols.inc: its lab counters 13 sent, 14 taken) */
#define WTST(i) (g_coop_wdoor_st[i]++)
#else
#define WTST(i) ((void)0)
#endif
extern signed char g_current_sublevel;
extern CoopLvPkg coop_lv02_trap;
#pragma section coop_lv02 begin /* (Thumb, as the core around it: coop_world.cpp) */
/* a leaf: our player's opening out (the first leaf tells) */
static void coop_lv02_trap_step(daObjC1_Trap_c *t) {
    daObjC1_Trap_c *sp;
    s32 was = t->m_player_dist;
    CoopWorldEv e;
    if (t->m_is_spawner || (t->create_param & 0xff) != 0)
        return;
    t->m_player_dist = t->m_state;
    sp = t->m_spawner_id != 0 ? (daObjC1_Trap_c *)dActor_c::find_with_id(t->m_spawner_id) : 0;
    if (sp == 0)
        return;
    if (was == 0 && t->m_state == 1 && sp->m_open_speed == 0) { /* shut -> opening: ours */
        MI_CpuClear8(&e, sizeof(e));
        e.type = COOP_WEV_STATE;
        e.wid = coop_world_wid(sp);
        e.arg[0] = COOP_WDS_TRAP;
        e.arg[1] = (u8)g_current_sublevel;
        if (e.wid != COOP_WID_NONE && coop_world_send(&e))
            WTST(13);
    }
    if (t->m_state != 0 || !sp->m_trap_active)
        sp->m_open_speed = 0;
}
static void coop_lv02_frame(void) {
    dActor_c *x = 0;
    if (!coop_world_on())
        return;
    while ((x = dActor_c::find_with_actor_id(36, x)) != 0)
        coop_lv02_trap_step((daObjC1_Trap_c *)x);
}
/* another player's opening (COOP_WEV_STATE on the spawner) */
static void coop_lv02_trap_ev(dActor_c *a, const CoopWorldEv *e) {
    daObjC1_Trap_c *sp = (daObjC1_Trap_c *)a;
    dActor_c *x = 0;
    if (e->type != COOP_WEV_STATE || !sp->m_is_spawner || e->arg[0] != COOP_WDS_TRAP || (s8)e->arg[1] != g_current_sublevel ||
        e->from == coop_world_me())
        return;
    WTST(14);
    while ((x = dActor_c::find_with_actor_id(36, x)) != 0) {
        const daObjC1_Trap_c *t = (const daObjC1_Trap_c *)x;
        if (!t->m_is_spawner && t->m_spawner_id == sp->unique_id && t->m_state != 0)
            return; /* open here too, or on its way: nothing more */
    }
    sp->m_trap_active = 1; /* both leaves open (state_closed) */
    sp->m_open_speed = 1;
}
static CoopWorldClass s_lv02_trap_cls = COOP_WCLASS_EVENTS(36, coop_lv02_trap_ev); /* (not const: in the overlay) */
static const CoopWorldClass *coop_lv02_cls(u16 profile) {
    return profile == 36 ? &s_lv02_trap_cls : 0;
}
CoopLvPkg coop_lv02_trap = {COOP_LV_MAGIC, SUBLEVEL_CASTLE_1F, {0, 0, 0}, coop_lv02_cls, coop_lv02_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv02 end
