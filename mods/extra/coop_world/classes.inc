/* coop_world.cpp's part: what each kind of object shares (include/coop_world.h,
   CORE-API.md: how to add one). One line a class, its functions in its own
   part (coop_world/w_<name>.inc) when the common ones are not enough. A
   kind not here is not shared: each console runs its own, alone (its
   deaths still go out as COOP_WEV_KILL, its meetings with our player as
   COOP_WEV_HIT). */
#include "coop_world/w_b2.inc" /* WP-B2: the bosses to grab or to hit */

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
    /* WP-B2 (coop_world/w_b2.inc): the bosses, the authority's snapshots everywhere, their hits B2_HURT */
    COOP_WCLASS_B2(PROFILE_BOMBKING),
    COOP_WCLASS_B2(PROFILE_BATANKING),
    COOP_WCLASS_B2(PROFILE_KURIKING),
    COOP_WCLASS_B2(PROFILE_IWANTE),
    COOP_WCLASS_B2(PROFILE_HANACHAN),
    {0, 0, 0, 0, 0, 0}
};
#define COOP_WCLASS_PROFILES 512 /* (profile ids are below this) */
static u8 s_wcls_idx[COOP_WCLASS_PROFILES]; /* profile -> its line + 1 (0: none) */
static u8 s_wcls_ok;
/* (HOOKS.md g12-class) a profile with no line here: a package's class for a list of profiles (0: none) */
static const CoopWorldClass *coop_world_pkg_class(u16 profile) {
    (void)profile;
    return 0;
}
extern "C" const CoopWorldClass *coop_world_class(u16 profile) {
    if (!s_wcls_ok) {
        int k;
        for (k = 0; s_coop_world_classes[k].profile != 0 && k < 255; k++)
            if (s_coop_world_classes[k].profile < COOP_WCLASS_PROFILES)
                s_wcls_idx[s_coop_world_classes[k].profile] = (u8)(k + 1);
        s_wcls_ok = 1;
    }
    if (profile >= COOP_WCLASS_PROFILES || s_wcls_idx[profile] == 0)
        return coop_world_pkg_class(profile);
    return &s_coop_world_classes[s_wcls_idx[profile] - 1];
}

/* ---- the packages' hooks in the core (HOOKS.md: g7b-play, g7b-meet, g7b-frame), one line a package ---- */
/* each frame, just after coop_world_frame, before the stage runs (coop_native/frame.inc) */
extern "C" void coop_world_pkg_frame(void) {
    coop_b2_frame(); /* WP-B2: the bosses' hits and talks */
}
/* a COOP_WEV_* type the core does not play (coop_w_play's default) */
static void coop_world_pkg_play(const CoopWorldEv *e) {
    (void)e;
}
/* our player's collider met cc of t (w its id; kind 2: a puppet, w its aid)
   with flags, before the core sends it: 1, a package sends it itself, later */
static int coop_world_pkg_meet(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind) {
    (void)cc; (void)t; (void)w; (void)flags; (void)kind;
    if (kind != 2 && coop_b2_meet(t)) return 1; /* WP-B2: a boss's hits go out as B2_HURT */
    return 0;
}
/* a COOP_WEV_LEVEL (HOOKS.md wpw-level, wps-level): its key's package (0x10-0x1f WP-W, 0x20-0x2f WP-S) */
static void coop_world_level_in(const CoopWorldEv *e) {
    (void)e;
}
/* what our player stands on (the record's bytes 6-7; COOP_WID_NONE: the level's ground) (HOOKS.md g6) */
static CoopWid coop_world_pkg_floor(void) {
    return COOP_WID_NONE;
}
/* our player's place on it: a whole snapshot of wid COOP_WID_RIDE (wid, len, bytes) put
   first in d (room bytes free), its size (0: none) (HOOKS.md g6) */
static int coop_world_pkg_ride_out(u8 *d, int room) {
    (void)d; (void)room;
    return 0;
}
/* a member's COOP_WID_RIDE snapshot (d its len bytes; f: its record's frame) (HOOKS.md g6) */
static void coop_world_pkg_ride_in(int aid, const u8 *d, int len, s16 f) {
    (void)aid; (void)d; (void)len; (void)f;
}
/* (HOOKS.md g12-stream) a package's bulk after the snapshots, in the room left (room bytes at d): a whole
   record (wid COOP_WID_STREAM, its len <= COOP_WSNAP_MAX, its bytes), its size (0: none) */
static int coop_world_pkg_stream_out(u8 *d, int room) {
    (void)d; (void)room;
    return 0;
}
/* a member's COOP_WID_STREAM record (d its len bytes; f: its record's frame) */
static void coop_world_pkg_stream_in(int aid, const u8 *d, int len, s16 f) {
    (void)aid; (void)d; (void)len; (void)f;
}
/* (WP-W, 25/12) the s_event_flags bits a package owns (its events set and clear them): a meeting's union
   of the members' blobs (coop_meet_sync) leaves them. One line a package: m |= its bits */
extern "C" u32 coop_world_pkg_evbits(void) {
    u32 m = 0;
    return m;
}
