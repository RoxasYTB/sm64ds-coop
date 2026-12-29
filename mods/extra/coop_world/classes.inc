#include "coop_world/lv_sections.inc" /* (first, before any package: each level's section declared, HOOKS.md wpr-lvsec) */
/* coop_world.cpp's part: what each kind of object shares (include/coop_world.h,
   CORE-API.md: how to add one). One line a class, its functions in its own
   part (coop_world/w_<name>.inc) when the common ones are not enough. A
   kind not here is not shared: each console runs its own, alone (its
   deaths still go out as COOP_WEV_KILL, its meetings with our player as
   COOP_WEV_HIT). */
#include "coop_world/w_held.inc"
#include "coop_world/w_push.inc" /* (G5's push blocks: a package in WDW's overlay and one in BS's) */
#include "coop_world/w_g7a.inc" /* G7a: the puppet as a player (what the world reads, the guards) */
#include "coop_world/w_g7a_foes.inc" /* G7a: the enemies no package had, their own cases */
#include "coop_world/w_g7b.inc" /* G7b: the puppet as its player's hand, player against player */
#include "coop_world/w_race.inc" /* WP-R: the races (their level parts: lv_pkgs.inc) */
#include "coop_world/w_ride.inc"
#include "coop_world/w_fpkn.inc" /* (B) the small fire piranhas' fireballs: in THI's tiny island's and BitS's overlays (before WP-L's: its BitS package carries them) */
#include "coop_world/w_wpl.inc" /* WP-L: the platforms their rider moves, tilts or rolls (a resident core; their classes in their levels' packages) */
#include "coop_world/w_mount.inc"
#include "coop_world/w_wpy.inc" /* WP-Y: Yoshi's mouth and eggs */

#include "coop_world/w_clock.inc" /* (G12) the CLOCK actors' phase */
#include "coop_world/w_take.inc" /* the takes (CORE-API.md §11.7: coop_world_take; WP-K's, B's to review) */
#include "coop_world/w_cap.inc" /* WP-K: the caps */
#include "coop_world/w_door.inc" /* WP-P: the doors and star doors */
#include "coop_world/w_trap.inc" /* WP-P: CASTLE_1F's package, the castle's trapdoor (its level part) */
#include "coop_world/w_boo.inc" /* WP-B3: the Boos, Big Boo, King Boo, the manor's traps */
#include "coop_world/w_talk.inc"
#include "coop_world/w_cannon.inc"
#include "coop_world/w_wpg.inc" /* WP-G: the enemies that grab a player (every grab ends, on every console) */

/* ---- the level packages (include/coop_world.h CoopLvPkg, CORE-API.md §10): their code in their
   level's overlay, their hooks called after the resident packages', only while it is loaded ---- */
#ifndef COOP_LV_TEST
#define COOP_LV_TEST 0 /* (1: lv_test.inc, the mechanism's own test package: a test build only) */
#endif
extern int s_loaded_level_overlay;      /* (stage_scene.cpp) the level overlay loaded now (-1: none) */
extern const int s_level_overlay_ids[]; /* (stage_scene.cpp) each level's overlay */
#include "game/stage/area_ids.h" /* (SUBLEVEL_*: the packages' lines) */
#include "coop_world/w_wpd.inc" /* WP-D: the scenery a player hits (bricks, "?" blocks, posts, ice) */
#include "coop_world/w_wan.inc" /* (B) BoB's Chain Chomp: its landings its decider's (its class, its package) */
#include "coop_world/w_star.inc" /* (WP-S: its water rings and chests in coop_lv08, 09, 18) */
#include "coop_world/lv_test.inc"
#include "coop_world/w_b2.inc" /* WP-B2: the bosses to grab or to hit (after lv_sections.inc: its level sections; their lines: lv_pkgs.inc) */
#include "coop_world/w_b1.inc" /* WP-B1: Bowser's three fights (their levels' sections) */
#include "coop_world/w_rock.inc" /* (B) the Monty Moles' rocks (HMC's and TTM's packages: before theirs) */
#include "coop_world/w_g7a_lv.inc" /* G7a: SSL's tornado, HMC's star rock, THI's plants' star, SL's snowman, CCM's slide star
                                       (their levels' sections; their hooks in w_wpw.inc, w_b4_lv.inc, w_talk.inc) */
#include "coop_world/w_wpw.inc" /* WP-W: the level's global states (its level parts: after lv_sections.inc) */
#include "coop_world/w_mips.inc" /* (WP-M: the rabbits, and the closet's level package) */
#include "coop_world/w_mky_cap.inc" /* (issues, #50: the thief Ukiki's cap number checked; resident, its hook in TTM's overlay) */
#define COOP_LV(lv, name, ev) extern CoopLvPkg name; /* (not const: in its overlay, cf. coop_world.h) */
#include "coop_world/lv_pkgs.inc"
#undef COOP_LV
/* each line's package and level, two tables (dead 28/12: one of {s8, pointer, u32} took 12 bytes a line, 3 of them
   padding, and every evbits but a few is 0), all the lines' evbits one constant */
#define COOP_LV(lv, name, ev) &name,
static CoopLvPkg *const s_lv_lines_p[] = {
#include "coop_world/lv_pkgs.inc"
    0};
#undef COOP_LV
#define COOP_LV(lv, name, ev) (s8)(lv),
static const s8 s_lv_lines_lv[] = {
#include "coop_world/lv_pkgs.inc"
    -1};
#undef COOP_LV
#define COOP_LV(lv, name, ev) | (u32)(ev)
static const u32 s_lv_lines_ev = 0u
#include "coop_world/lv_pkgs.inc"
    ;
#undef COOP_LV
#define COOP_LV_MAX 6 /* (a level's packages loaded at once: the build stops on a level with more, tools/fast_mod_build.py level_check) */
static int s_lv_ov = -2;                     /* the overlay s_lv_pkg is for (-2: none looked up yet) */
static u8 s_lv_n, s_lv_turn;                 /* its packages; the next one's turn to stream */
static u8 s_lv_line[COOP_LV_MAX];            /* their lines (a stream record's tag) */
static const CoopLvPkg *s_lv_pkg[COOP_LV_MAX];
/* the loaded level overlay's packages, s_lv_pkg[0..n): the guard (none out of their level) */
static int coop_world_lv_pkgs(void) {
    int ov = s_loaded_level_overlay, k;
    if (ov != s_lv_ov) {
        s_lv_ov = ov;
        s_lv_n = 0;
        for (k = 0; s_lv_lines_p[k] != 0; k++) {
            const CoopLvPkg *p = s_lv_lines_p[k];
            if (ov < 0 || s_lv_lines_lv[k] < 0 || s_level_overlay_ids[s_lv_lines_lv[k]] != ov)
                continue; /* (not this level's: its overlay is not here, nor may it be read) */
            if (p->magic != COOP_LV_MAGIC || p->level != s_lv_lines_lv[k] || s_lv_n >= COOP_LV_MAX)
                continue; /* (a line naming a package of another level's section) */
            s_lv_line[s_lv_n] = (u8)k;
            s_lv_pkg[s_lv_n++] = p;
        }
#if COOP_LV_TEST
        if (s_lv_n != 0)
            g_coop_lv_test[2]++;
#endif
    }
    return s_lv_n;
}
static const CoopWorldClass *coop_world_lv_class(u16 profile) {
    int k, n = coop_world_lv_pkgs();
    for (k = 0; k < n; k++)
        if (s_lv_pkg[k]->cls != 0) {
            const CoopWorldClass *c = s_lv_pkg[k]->cls(profile);
            if (c != 0)
                return c;
        }
    return 0;
}
/* (G12 26/12 l7, HOOKS.md g12-clk) a CLOCK actor's fast-forward: its level's package's (CoopLvPkg.clk, the first
   that has one); 0 none (out of its level) */
extern "C" s32 coop_world_lv_clk(dActor_c *a, int op, s32 e, int n) {
    int k, m = coop_world_lv_pkgs();
    for (k = 0; k < m; k++)
        if (s_lv_pkg[k]->clk != 0)
            return s_lv_pkg[k]->clk(a, op, e, n);
    return 0;
}
/* (SYNC-FX 29/12, l69) a level's own effect: its first package's, a fx package (CoopLvFxTab, coop_world/w_fx_lv.inc;
   their lines first in lv_pkgs.inc, before any other of their levels'); op & 1 with none (out of their levels:
   retail's, the flow up) */
extern "C" u32 coop_world_lv_fx(dActor_c *a, u32 op) {
    if (coop_world_lv_pkgs() != 0 && s_lv_pkg[0]->pad[0] == COOP_LV_FX)
        return ((const CoopLvFxTab *)s_lv_pkg[0]->tab)->fx(a, op);
    return op & 1;
}
static void coop_world_lv_frame(void) {
    int k, n = coop_world_lv_pkgs();
    for (k = 0; k < n; k++)
        if (s_lv_pkg[k]->frame != 0) {
            s_lv_pkg[k]->frame();
#if COOP_LV_TEST
            g_coop_lv_test[3]++;
#endif
        }
}
static int coop_world_lv_play(const CoopWorldEv *e) {
    int k, n = coop_world_lv_pkgs();
    for (k = 0; k < n; k++)
        if (s_lv_pkg[k]->play != 0 && s_lv_pkg[k]->play(e))
            return 1;
    return 0;
}
static int coop_world_lv_level_in(const CoopWorldEv *e) {
    int k, n = coop_world_lv_pkgs();
    for (k = 0; k < n; k++)
        if (s_lv_pkg[k]->level_in != 0 && s_lv_pkg[k]->level_in(e))
            return 1;
    return 0;
}
static int coop_world_lv_meet(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind) {
    int k, n = coop_world_lv_pkgs();
    for (k = 0; k < n; k++)
        if (s_lv_pkg[k]->meet != 0 && s_lv_pkg[k]->meet(cc, t, w, flags, kind))
            return 1;
    return 0;
}
/* a level package's bulk, the packages in turn: a whole record at d (room bytes free): wid
   COOP_WID_LVSTREAM, its len, its package's line, its bytes; its size (0: none) */
static int coop_world_lv_stream_out(u8 *d, int room) {
    int k, n = coop_world_lv_pkgs(), max = room - 4, m;
    if (max > COOP_WSNAP_MAX - 1)
        max = COOP_WSNAP_MAX - 1;
    if (n == 0 || max < 1)
        return 0;
    for (k = 0; k < n; k++) {
        int j = (s_lv_turn + k) % n;
        const CoopLvPkg *p = s_lv_pkg[j];
        if (p->stream_out == 0)
            continue;
        m = p->stream_out(d + 4, max);
        if (m > 0 && m <= max) {
            coop_w_put16(d, COOP_WID_LVSTREAM);
            d[2] = (u8)(1 + m);
            d[3] = s_lv_line[j];
            s_lv_turn = (u8)(j + 1);
            return 4 + m;
        }
    }
    return 0;
}
/* a member's COOP_WID_LVSTREAM record (d: its line, its bytes): to that package if it is loaded here */
static void coop_world_lv_stream_in(int aid, const u8 *d, int len, s16 f) {
    int k, n = coop_world_lv_pkgs();
    if (len < 2)
        return;
    for (k = 0; k < n; k++)
        if (s_lv_line[k] == d[0] && s_lv_pkg[k]->stream_in != 0)
            s_lv_pkg[k]->stream_in(aid, d + 1, len - 1, f);
}
static u32 coop_world_lv_evbits(void) { return s_lv_lines_ev; } /* (every line's: resident, its level loaded or not) */
#include "coop_world/w_b4.inc" /* (WP-B4: the boss Bullies, Chief Chilly, his arena's ice) */

/* the walkers: their place from their decider, their own code everywhere, their landing dust their decider's
   (coop_w_walker_ev, coop_dust: coop_world.cpp) */
extern "C" void coop_w_walker_ev(dActor_c *a, const CoopWorldEv *e);
#define COOP_WCLASS_WALKER(p) {(p), COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_world_put_pos, coop_world_take_pos, \
                               coop_w_walker_ev}
static const CoopWorldClass s_coop_world_classes[] = {
    {PROFILE_KURIBO, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_world_put_pos, coop_wkrb_take, coop_w_walker_ev,
     coop_wkrb_want}, /* (WP-K: no place out while it sleeps or dies, w_cap.inc; the 71 capped ones of the levels are
        all KURIBO. A copy asleep wakes at its decider's first place: B, d14) */
    COOP_WCLASS_WALKER(PROFILE_KURIBO_S),
    COOP_WCLASS_WALKER(PROFILE_KURIBO_L),
    COOP_WCLASS_WALKER(PROFILE_NOKONOKO),
    COOP_WCLASS_WALKER(PROFILE_NOKONOKO_S),
    COOP_WCLASS_WALKER(PROFILE_BOMBHEI),
    /* (WANWAN: its class in BoB's package, w_wan.inc, with its landings' event) */
    {PROFILE_WATERBOMB, COOP_WSNAP_POS, COOP_WCF_DYN, coop_world_put_pos, coop_world_take_pos, 0}, /* (B: the born bombs,
        not their droppers, w_dyn.inc: a bomb's maker's console decides it) */
    {PROFILE_COIN, COOP_WSNAP_POS + 1, COOP_WCF_DYN, coop_wcoin_put, coop_wcoin_take, 0}, /* (WP-K: the born coins, not
        the level's, dyn.inc: their flight from their launcher's decider, its speed too, w_take.inc; a take, mods/coin.cpp's) */
    {PROFILE_BLUE_COIN, COOP_WSNAP_POS + 1, COOP_WCF_DYN, coop_wcoin_put, coop_wcoin_take, 0},
    /* G5, the grab token (coop_world/w_held.inc): held, carried, thrown. The
       crates, signs and shells never move on their own: no snapshot, their
       release is played where it was. The rest walk or jump: their place
       from their decider, and none while in a player's hands. (BOMBHEI's
       line takes the walkers' place: the last line of a profile holds.) */
#define COOP_WCLASS_HELD(p) {(p), 0, COOP_WCF_CLAIM, 0, 0, coop_wh_class_event}
#define COOP_WCLASS_HELD_WALKER(p) {(p), COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_world_put_pos, coop_wh_take_pos, coop_wh_class_event}
    COOP_WCLASS_HELD(PROFILE_BLOCK_S),
    COOP_WCLASS_HELD(PROFILE_TATEFUDA),
    COOP_WCLASS_HELD(PROFILE_SHELL),
    {PROFILE_BOMBHEI, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_world_put_pos, coop_wh_take_pos, coop_wh_class_event,
     coop_wh_bmb_want}, /* (its fuse its decider's too: coop_wh_bmb_want) */
    COOP_WCLASS_HELD_WALKER(PROFILE_BATTA_BLOCK),
    COOP_WCLASS_HELD_WALKER(PROFILE_PENGUIN_BABY),
    /* G7a (COUVERTURE §4 group 5): the enemies no package had, walkers like the Goomba; the
       Pokey, Mr. I, the Monty Moles and the Fly Guy's fireballs their own way (RR's Lakitu's way
       round by RR's package, lv_pkgs.inc), the ones that stand still and answer the nearest player
       none (coop_world/w_g7a_foes.inc); Mr. Blizzard: CCM's package (w_wpl.inc, coop_lv10_wpl) */
    COOP_WCLASS_WALKER(PROFILE_HUWAHUWA),
    /* (the Skeeter, MENBO: its class in DDD's and WDW's packages, coop_cannon.cpp, WP-C) */
    {PROFILE_PROPELLER_HEYHO, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS, coop_world_put_pos, coop_g7a_heyho_take, coop_g7a_heyho_event}, /* (ALWAYS, G7a 27/12: it flies 2600-4800 from the others, G12's SL, SSL, TTM, RR) */
    COOP_WCLASS_WALKER(PROFILE_SPIDER),
    /* (the Snufit, YUREI_MUCHO: its class in HMC's and the cavern's packages, coop_cannon.cpp, WP-C) */
    COOP_WCLASS_WALKER(PROFILE_BASABASA),
    COOP_WCLASS_WALKER(PROFILE_JUGEM),
    COOP_WCLASS_WALKER(PROFILE_BATAN),
    COOP_WCLASS_WALKER(PROFILE_CHAIR),
    COOP_WCLASS_WALKER(PROFILE_KILLER_BOOK),
    COOP_WCLASS_WALKER(PROFILE_MORAY),
    /* (B 29/12, x57) the unchained Chomp roams at 23 a frame, its copies each their own way between two snapshots: far
       from every other player, the far crown's one in 32 frames left them 662 apart for 1.8 s, on both screens (BoB 3
       2J, did 180, every player 2,197 or more from it: BOT-NAV on l66s2). Its snapshots at each pass, as a boss's
       (ALWAYS) */
    {PROFILE_WANWAN2, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS, coop_world_put_pos,
     coop_world_take_pos, coop_w_walker_ev},
    COOP_WCLASS_WALKER(PROFILE_GAMAGUCHI),
    COOP_WCLASS_WALKER(PROFILE_PUKUPUKU),
    COOP_WCLASS_WALKER(PROFILE_PIANO),
    /* (SL's bridge penguin, PENGUIN_DEFENDER: a CLOCK profile since l47, w_clock.inc's list, its tick in phase) */
    /* (the Pokey, SANBO: its class in SSL's package, w_g7a_lv.inc, G7a) */
    {PROFILE_EYEKUN, 1, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_g7a_eyk_put, coop_g7a_eyk_take, coop_g7a_eyk_event},
    {PROFILE_CHOROPU, 0, COOP_WCF_NEAREST | COOP_WCF_CLAIM, 0, 0, coop_g7a_mole_event},
    /* G6 (puppets standing on objects, w_ride.inc): the seesaws' tilt from
       the one on them; the blocks that fall and the lifts that latch their
       rider hear a landing by event too (HMC's arrow lift: w_ride.inc's level package) */
#define COOP_WCLASS_SEESAW(p) {(p), COOP_WRIDE_SEESAW_SNAP, COOP_WCF_NEAREST, coop_wride_seesaw_put, coop_wride_seesaw_take, 0}
#define COOP_WCLASS_FOOT(p) {(p), 0, COOP_WCF_FOOT, 0, 0, coop_wride_foot_only_ev}
    COOP_WCLASS_SEESAW(PROFILE_SEESAW),
    COOP_WCLASS_SEESAW(PROFILE_BOMB_SEESAW),
    COOP_WCLASS_SEESAW(PROFILE_RC_SEESAW),
    COOP_WCLASS_SEESAW(PROFILE_KM1_SEESAW),
    COOP_WCLASS_SEESAW(PROFILE_KM2_YOKOSEESAW),
    COOP_WCLASS_SEESAW(PROFILE_KM3_SEESAW),
    COOP_WCLASS_SEESAW(PROFILE_KM3_YOKOSEESAW),
    COOP_WCLASS_FOOT(PROFILE_BK_DOWN_B),
    COOP_WCLASS_FOOT(PROFILE_TH_DOWN_B),
    COOP_WCLASS_FOOT(PROFILE_FL_KUZURE),
    COOP_WCLASS_FOOT(PROFILE_KM2_KUZURE),
    COOP_WCLASS_FOOT(PROFILE_UDLIFT),
    COOP_WCLASS_FOOT(PROFILE_UDLIFT_TERESA),
    COOP_WCLASS_FOOT(PROFILE_RC_RIFT02),
    /* WP-K: the caps, the power flowers, the feathers (w_cap.inc): their takes and places as events, no snapshot */
    {PROFILE_OBJ_MARIO_CAP, 0, 0, 0, 0, coop_wcap_class_ev},
    {PROFILE_POWER_UP_ITEM, 0, 0, 0, 0, coop_wcap_class_ev},
    {PROFILE_FEATHER, 0, 0, 0, 0, coop_wcap_class_ev},
    /* WP-H (w_mount.inc): Hoot (its rider's console's: the others' copy in its puppet's hands; its last claimer's
       otherwise, no COOP_WCF_NEAREST: its talker, often the farthest, lost it at once to the nearest, its talk then
       on its own console only and its end nowhere else, s40-s41); the cage's Ukiki and Dorrie: their level's
       packages (lv_pkgs.inc: coop_lv22_wph, coop_lv13_wph) */
    {PROFILE_OWL, COOP_WPH_OWL_SNAP, COOP_WCF_CLAIM | COOP_WCF_ALWAYS, coop_wph_owl_put, coop_wph_owl_take, coop_wph_owl_ev, coop_wph_owl_want},
    /* WP-P: doors and star doors (coop_world/w_door.inc) */
    COOP_WCLASS_EVENTS(PROFILE_DOOR, coop_wdoor_ev),
    COOP_WCLASS_EVENTS(PROFILE_STAR_GATE, coop_wgate_ev),
    /* WP-B3 (w_boo.inc): a Boo, its nearest player's (Big Boo, King Boo: their levels' packages). ALWAYS: a chasing
       Boo 3,000 or more from the other players went its own way there between the far crown's snapshots (the
       courtyard's west ones, 3,000-4,600 from a player in the east: did 16 at two places 1.6 s, up to 1,026 apart,
       on both screens, and 1.9-3.0 s near its home, QA yard1 l45lean); one asleep sends nothing (coop_wboo_want) */
    {PROFILE_TERESA, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS, coop_wboo_put, coop_wboo_take, coop_wboo_event, coop_wboo_want},
    /* WP-B4 (w_b4.inc): the level authority's, its snapshot first in its record (coop_b4_frame) */
    {PROFILE_DONKETU, COOP_B4_BSNAP, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_b4_bully_put, coop_b4_dk_take, coop_b4_dk_event, 0}, /* (the other Bullies: the core's scan) */
    /* (the Big Bully, the Chill Bully, Chief Chilly and the arena's ice: their levels' packages, w_b4_lv.inc,
       w_b4_ex.inc, lv_pkgs.inc) */
    /* WP-S, the stars and the level's counters (coop_world/w_star.inc): no
       snapshot, no owner (each console runs them; what a player does to them
       goes out as WP-S's events: these about the object, the rest the level's) */
    {PROFILE_STAR, 0, 0, 0, 0, coop_wps_ev},
    {PROFILE_SILVER_STAR, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_ALWAYS, coop_wps_sput, coop_wps_stake, coop_wps_ev, coop_wps_swant},
    /* (WP-S 28/12: the one a hurt drops, born (dyn.inc), its place its maker's. 29/12, x78: the level's own too, its
       nearest player's console's, always (its place on the maps): only one bouncing on its own, coop_wps_swant) */
    {PROFILE_STAR_SWITCH, 0, 0, 0, 0, coop_wps_ev},
    /* WP-T, the NPCs' talks (coop_world/w_talk.inc): each talk its talker's
       console's, the NPC busy elsewhere, its reward out once by event. No
       snapshot: they stand. The mother penguin and the snowman: in Cool,
       Cool Mountain's overlay (coop_lv10_wpt, its class). */
#define WTALK_CLASS(p) {(p), 0, 0, 0, 0, coop_wtalk_class_event}
    WTALK_CLASS(PROFILE_KINOPIO),
    WTALK_CLASS(PROFILE_RED_BOMBHEI),
    /* WP-M, the rabbits (coop_world/w_mips.inc): each decided by the nearest
       player of its lot's character, its catch and its end as events */
    {PROFILE_MIP, COOP_WMIPS_SNAP, COOP_WCF_ALWAYS, coop_wmips_put, coop_wmips_take, coop_wmips_event, coop_wmips_want},
    {PROFILE_OBJ_MIP_KEY, COOP_WSNAP_POS, COOP_WCF_DYN | COOP_WCF_ALWAYS, coop_world_put_pos, coop_world_take_pos,
     coop_wmips_key_event}, /* (WP-S 28/12) a key's copy, its place alone: its flight and its taker's hands at its
        catcher's (dyn.inc: held there); its reward's event on its own id (w_mips.inc) */
    /* WP-C (canons): the player cannon's events, coop_cannon.cpp (WF's walls: its level package, lv_pkgs.inc);
       (B, coordinator 27/12 19:59) the water bomb cannons' aim, state and count for one who comes, 6 bytes, the
       authority's: never the player cannon's (want) */
    {PROFILE_CANNON, 6, 0, coop_cannon_put, coop_cannon_take, coop_wpc_event, coop_cannon_want},
    /* WP-G: the enemies that grab a player (coop_world/w_wpg.inc) */
    COOP_WCLASS_WPG_HOLHEI,
    COOP_WCLASS_WPG_FLYER(PROFILE_POPOI), /* (G5 28/12, ALWAYS: each copy wanders its own console's way, its heading
        and how long from g_actor_rng (heave_ho.cpp enter_wander_state); the far crown's place 8 frames in 32 let them
        go 236 apart, 3,310 from the players (TTC 6 2J, BOT-S5's s5s; popsim.py: one place in 64 frames, 1.3 s at most
        past 198 apart; one in 12 or less, none)) */
    COOP_WCLASS_WPG_WALKER(PROFILE_BAKUBAKU),
    COOP_WCLASS_WPG_FLYER(PROFILE_JANGO),
    {PROFILE_MONKEY_THIEF, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS, coop_world_put_pos, coop_wg_take_pos, coop_wh_class_event}, /* (WP-H,
        ALWAYS: it waits 3,800-4,300 from the others, the far crown's 8 frames in 32 there: its copies 184 apart for 2 s, s42.
        Its event G5's grab token's: its holder's puppet holds it here too, it takes or gives back the cap there as on its
        holder's console, its own grabbed state run with the puppet: that one's talk refused (G7a's change_state guard,
        no box here), its camera hold undone (the grab played here makes it the holder's cinematic: WP-S's quiet actor),
        its give-back with no cap made a let-go (w_mky_cap.inc); dropped here once the puppet's truth ends its talk, or at
        the holder's release. Before, the grab went out but nothing here played it: its copy ran off with no cap) */
    COOP_WCLASS_WPG_WALKER(PROFILE_HYUHYU),
    /* (B 28/12, dyn.inc's BOMBHEI line) an ENEMY_CREATE: no state, its decider the nearest player's console (its
       switch's presser, as a rule), where its Event bit rises at once: the Bob-omb it drops is born there. The
       others' bit rises later, by the blob's union (health_objects.inc), and their spawn gives none (ONE). Its own
       code runs everywhere, so a decider given it sees no old rise */
    {PROFILE_ENEMY_CREATE, 0, COOP_WCF_NEAREST, 0, 0, 0},
    /* (B 28/12, the coordinator 12:26, dyn.inc's KERONPA_FIRE line) a flaming Chomp: no state, its decider the nearest
       player's console, where the fire it spits is born (its idle timer runs while a player is within 700 of it,
       puppets too: about the same spit everywhere, one latency apart). Unclassed, its did made it the authority's,
       however far */
    {PROFILE_KERONPA, 0, COOP_WCF_NEAREST, 0, 0, 0},
    {0, 0, 0, 0, 0, 0}
};
#define COOP_WCLASS_PROFILES PROFILE_COUNT /* (profile ids are below it; was 512: 121 resident bytes more) */
static u8 s_wcls_idx[COOP_WCLASS_PROFILES]; /* profile -> its line + 1 (0: none) */
static u8 s_wcls_ok;
/* (HOOKS.md g12-class) a profile with no line here: a package's class for a list of profiles (0: none) */
static const CoopWorldClass *coop_world_pkg_class(u16 profile) {
    if (coop_wclk_is(profile))
        return coop_wclk_class(profile); /* (G12) the CLOCK actors: coop_world/w_clock.inc */
    /* (the resident packages' lines: here) */
    if (coop_wpd_kind(profile) != COOP_WPD_NONE)
        return &s_wpd_class; /* WP-D */
    return coop_world_lv_class(profile);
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
    coop_wclk_native_frame(); /* (G12) the CLOCK actors' corrections: coop_native/clock.inc */
    /* (the resident packages' lines: here) */
    coop_wh_frame(); /* G5: the grab tokens (coop_world/w_held.inc) */
    coop_g7a_frame(); /* G7a: our player's flags out */
    coop_g7a_foes_frame(); /* G7a: the moles' and the Fly Guy's hooks, a Mr. I of ours that falls, out, the moray star's trigger */
    coop_g7b_frame(); /* G7b: the holds and the mouths shown, our replays' answers */
    coop_wtake_frame(); /* the takes (w_take.inc) */
    coop_wph_frame(); /* WP-H */
    coop_wpd_frame(); /* WP-D */
    coop_b4_frame();
    coop_wps_frame();
    coop_wtalk_frame(); /* WP-T */
    coop_wpw_frame(); /* WP-W */
    coop_wpy_frame(); /* WP-Y */
    coop_wg_frame(); /* WP-G: our player's grab watched, the others' copies spinning till their throw */
    coop_mky_cap_frame(); /* (issues, #50: the thief Ukiki's hook in, w_mky_cap.inc) */
    coop_world_lv_frame();
}
/* a COOP_WEV_* type the core does not play (coop_w_play's default) */
static void coop_world_pkg_play(const CoopWorldEv *e) {
    /* (the resident packages' lines: here) */
    if (e->type == COOP_WEV_PLY) coop_g7a_play(e); /* G7a: a member's player's flags */
    if (e->type == COOP_WEV_ACT) coop_g7b_play(e); /* G7b: a member's player's acts */
    if (e->type == COOP_WEV_TAKE)
        coop_world_take_in(e); /* the takes (w_take.inc) */
    (void)coop_world_lv_play(e);
}
/* our player's collider met cc of t (w its id; kind 2: a puppet, w its aid)
   with flags, before the core sends it: 1, a package sends it itself, later */
static int coop_world_pkg_meet(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind) {
    /* (the resident packages' lines: here, G7b's last: it holds any object's meeting and sends its HIT
       2 frames on, so the lines that send their own event instead, and no HIT, come first. B4's review
       of 4f9f095, 27/12: B4's, WP-K's, WP-S's and the levels' lines were never reached) */
    if (kind != 2 && t != 0 && coop_wcap_meet(t, w))
        return 1; /* WP-K: a cap's, a flower's, a feather's take goes out as its own event (w_cap.inc) */
    if (coop_b4_meet(t, kind))
        return 1;
    if (kind == 0 && coop_wps_meet(t))
        return 1; /* (WP-S: a star taken goes out as its event, never as a HIT) */
    if (coop_world_lv_meet(cc, t, w, flags, kind))
        return 1; /* (a level's package: B1's Bowser, B2's kings) */
    return coop_g7b_meet(cc, t, w, flags, kind); /* G7b: a hit on a puppet, its own act; an object's, held for its verdict */
}
/* a COOP_WEV_LEVEL (HOOKS.md wpw-level, wps-level): its key's package (0x10-0x1f WP-W, 0x20-0x2f WP-S, 0x40-0x47 WP-Y) */
static void coop_world_level_in(const CoopWorldEv *e) {
    /* (the resident packages' lines: here) */
    if (e->arg[0] >= 0x30 && e->arg[0] < 0x38)
        coop_wcap_level_in(e); /* WP-K (HOOKS.md wpk-level) */
    if (e->arg[0] >= 0x48 && e->arg[0] < 0x50)
        coop_wpd_level_in(e); /* WP-D (HOOKS.md wpd-level) */
    if (e->arg[0] >= 0x20 && e->arg[0] < 0x30)
        coop_wps_ev(0, e);
    if (e->arg[0] >= 0x40 && e->arg[0] < 0x48)
        coop_wpy_level_in(e); /* WP-Y */
    (void)coop_world_lv_level_in(e);
}
/* what our player stands on (the record's bytes 6-7; COOP_WID_NONE: the level's ground) (HOOKS.md g6) */
static CoopWid coop_world_pkg_floor(void) {
    return coop_world_ride_floor(); /* G6 */
}
/* our player's place on it: a whole snapshot of wid COOP_WID_RIDE (wid, len, bytes) put
   first in d (room bytes free), its size (0: none) (HOOKS.md g6) */
static int coop_world_pkg_ride_out(u8 *d, int room) {
    return coop_world_ride_out(d, room); /* G6 */
}
/* a member's COOP_WID_RIDE snapshot (d its len bytes; f: its record's frame) (HOOKS.md g6) */
static void coop_world_pkg_ride_in(int aid, const u8 *d, int len, s16 f) {
    coop_world_ride_in(aid, d, len, f); /* G6 */
}
/* (HOOKS.md g12-clock-ev) a COOP_WEV_STATE / COOP_WEV_CLASS about a CLOCK actor (its class G12's,
   coop_world/w_clock.inc) that is not G12's own: a package's (G6: 0xf0 FOOT, 0xf1 a lift's departure) */
static void coop_world_pkg_clock_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_STATE && e->arg[0] == COOP_WSTATE_GO) coop_world_ride_go_ev(a, e); /* G6: a waiting lift's departure (w_ride.inc) */
}
/* (HOOKS.md g12-stream) a package's bulk after the snapshots, in the room left (room bytes at d): a whole
   record (wid COOP_WID_STREAM, its len <= COOP_WSNAP_MAX, its bytes), its size (0: none) */
static int coop_world_pkg_stream_out(u8 *d, int room) {
    return coop_wclk_stream_out(d, room); /* (G12) a CLOCK actor's state, G2's net: coop_world/w_clock.inc */
}
/* a member's COOP_WID_STREAM record (d its len bytes; f: its record's frame) */
static void coop_world_pkg_stream_in(int aid, const u8 *d, int len, s16 f) {
    coop_wclk_stream_in(aid, d, len, f); /* (G12) */
}
/* (WP-W, 25/12) the s_event_flags bits a package owns (its events set and clear them): a meeting's union
   of the members' blobs (coop_meet_sync) leaves them. One line a package: m |= its bits */
extern "C" u32 coop_world_pkg_evbits(void) {
    u32 m = coop_world_lv_evbits();
    m |= coop_wps_evbits(); /* (WP-S: the blue coin switch's bit while it is there) */
    m |= coop_wpw_evbits(); /* WP-W */
    return m;
}
