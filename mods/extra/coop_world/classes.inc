/* coop_world.cpp's part: what each kind of object shares (include/coop_world.h,
   CORE-API.md: how to add one). One line a class, its functions in its own
   part (coop_world/w_<name>.inc) when the common ones are not enough. A
   kind not here is not shared: each console runs its own, alone (its
   deaths still go out as COOP_WEV_KILL, its meetings with our player as
   COOP_WEV_HIT). */

/* the walkers: their place from their decider, their own code everywhere */
#define COOP_WCLASS_WALKER(p) {(p), COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_world_put_pos, coop_world_take_pos, 0}
static const CoopWorldClass s_coop_world_classes[] = {
    COOP_WCLASS_WALKER(PROFILE_KURIBO),
    COOP_WCLASS_WALKER(PROFILE_KURIBO_S),
    COOP_WCLASS_WALKER(PROFILE_KURIBO_L),
    COOP_WCLASS_WALKER(PROFILE_NOKONOKO),
    COOP_WCLASS_WALKER(PROFILE_NOKONOKO_S),
    COOP_WCLASS_WALKER(PROFILE_BOMBHEI),
    COOP_WCLASS_WALKER(PROFILE_WANWAN),
    {0, 0, 0, 0, 0, 0}
};
#define COOP_WCLASS_PROFILES 512 /* (profile ids are below this) */
static u8 s_wcls_idx[COOP_WCLASS_PROFILES]; /* profile -> its line + 1 (0: none) */
static u8 s_wcls_ok;
extern "C" const CoopWorldClass *coop_world_class(u16 profile) {
    if (!s_wcls_ok) {
        int k;
        for (k = 0; s_coop_world_classes[k].profile != 0 && k < 255; k++)
            if (s_coop_world_classes[k].profile < COOP_WCLASS_PROFILES)
                s_wcls_idx[s_coop_world_classes[k].profile] = (u8)(k + 1);
        s_wcls_ok = 1;
    }
    if (profile >= COOP_WCLASS_PROFILES || s_wcls_idx[profile] == 0)
        return 0;
    return &s_coop_world_classes[s_wcls_idx[profile] - 1];
}
