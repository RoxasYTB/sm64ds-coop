/* sm64ds-coop: star gates under native sync, and the star count a door asks
   of the other player. A mods/extra file: no retail slot. The plain, star,
   key and character doors (daDoor_c) are in coop_native.cpp (coop_door_step).

   ---- Star gates (daStarGate_c, STAR_GATE 354, ov100) ----
   The retail gate serves this console's player only
   (calculate_relative_player_pos), so the other player's walk through it on its
   console (try_enter_star_door: no control kind 0xa) left it shut here, the
   player a puppet walking through it. As for the doors, a waiting gate now
   takes whichever player is in front of it first, by aid, on every console
   alike. For the other player its unlock (St_Unlocking: try_talk_to_door(1),
   the star, its "unlocked" message, a talk whose box is its console's) and
   its opening run here, less this console's view: the camera hold bit
   (hold_for_script), the camera behind our player, change_area and the music fade
   the end waits for (its console's: the end does not wait here). The
   decision is its console's: its star count (coop_door_stars, from its
   truths), its character for "is Mario" (retail: its save's), the save bit
   (both saves alike: mods/extra/coop_flags.cpp). Its messages ("N stars",
   "only Mario") stay its console's. pad_115[0] is 1 while the gate opens
   for g_players[1] (actors are zeroed at birth), 2 while it unlocks for it
   (bits 4-5: the slot - 1, the 4-player mode's 2 and 3);
   pad_115[1] which of its two rooms were showing before. Returns 1 to run
   the retail Behavior (this console's player), 2 when the gate was run here.
   Log 73: F, 11 opened / 12 done / 13 dropped / 14 unlock, the area. */
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "game/actors/object/star_door.h"
#include "game/actors/object/door.h"
#include "game/camera/camera.h"
#include "engine/save/save_section.h"
#include "engine/math/approach.h"

extern daPly_c *g_players[];
extern dCamera_c *g_camera;
extern DaStarGateInfo s_star_gate_infos[];
extern "C++" unsigned char count_stars(void);
extern "C++" u8 is_area_showing(int areaId);
extern "C++" void hide_area(int idx);
extern "C++" s8 g_current_area_id;
extern "C++" FxVec3 g_zero_vector3;
extern "C++" void play_bank3_sound_at_position(unsigned int a, const FxVec3 *b);
extern "C" {
void vec3_sub(FxVec3 *, const FxVec3 *, const FxVec3 *);
void vec3_rotate_y_and_translate(FxVec3 *, const FxVec3 *, short, const FxVec3 *);
unsigned char dec_if_above0_byte(unsigned char *);
extern u8 g_level_clear_screen_active, g_vs_exit_screen_active;
s32 coop_door_frame(void); /* s_sync.F once the other player runs here, else -1 (coop_native.cpp) */
int coop_door_stars(int slot); /* the other player's star count (coop_native.cpp) */
int coop_door_held(int slot);  /* the other player held: its state is not its owner's (coop_native.cpp) */
int coop_sync_has_slot(int slot); /* that slot's player is in the session (coop_native.cpp) */
}

/* Our star count for the truths' spare byte (coop_sync_publish), counted again
   every 32 frames */
static u8 s_stars_out;
static s32 s_stars_at = -0x10000;
extern "C" u8 coop_stars_out(s32 F) {
    if (F - s_stars_at >= 32 || F < s_stars_at) {
        s_stars_out = count_stars();
        s_stars_at = F;
    }
    return s_stars_out;
}

/* calculate_relative_player_pos for any player */
static void coop_gate_rel(daStarGate_c *g, daPly_c *p) {
    FxVec3 v;
    vec3_sub(&v, &p->m_pos, &g->m_pos);
    vec3_rotate_y_and_translate(&g->m_scale, &g_zero_vector3, (short)-g->m_angle.y, &v);
}
static u8 coop_gate_shown(daStarGate_c *g) {
    return (u8)((is_area_showing((s8)g->m_angle.x) ? 1 : 0) | (is_area_showing((s8)g->m_angle.z) ? 2 : 0));
}
/* The rooms the other player's opening showed and this console did not: hidden again */
static void coop_gate_rooms(daStarGate_c *g) {
    s8 ax = (s8)g->m_angle.x, az = (s8)g->m_angle.z;
    if (!(g->pad_115[1] & 1) && ax != g_current_area_id)
        hide_area(ax);
    if (!(g->pad_115[1] & 2) && az != g_current_area_id)
        hide_area(az);
}
#if !COOP_NOLS /* (lockstep: with none, coop_gate_step_nols) */
/* try_open_door for the other player, without its camera hold bit nor the
   touch-screen delay here */
static int coop_gate_open(daStarGate_c *g, daPly_c *pl, s32 F) {
    u32 cam = g_camera->m_flags;
    if (pl->try_enter_star_door(g->m_pos, (s16)(g->m_scale.z < 0 ? g->m_angle.y : g->m_angle.y + DEG(180))) == 0)
        return 0;
    g->change_state(&daStarGate_c::s_state_open_close, pl);
    g_camera->m_flags = cam;
    g->pad_115[0] = (u8)(1 | ((pl->m_player_no - 1) & 3) << 4);
    coop_log(73, F, 11, pl->m_area_id);
    return 1;
}
#endif
/* st_open_close_main for the other player: what its console runs, less this
   console's view */
static void coop_gate_swing(daStarGate_c *g, daPly_c *pl, s32 F) {
    FxVec3 v;
    daDoor_c::fade_out_kuppa_msg_bgm(); /* (our player's message music, when the gate left it for this: music only) */
    if (approach_linear(g->m_horz_speed, g->m_terminal_velocity, FX32_CONST(8)) != 0) {
        if (g->m_terminal_velocity != 0) {
            if (g->m_close_door_timer == 0) {
                g->m_close_door_timer = 28;
            } else if (dec_if_above0_byte(&g->m_close_door_timer) == 0) {
                g->m_terminal_velocity = 0;
                play_bank3_sound_at_position(79, &g->m_cam_space_pos);
            } /* (at 8 not go_behind_player: the camera follows our player) */
        } else {
            g->change_state(&daStarGate_c::s_state_wait, pl);
            g->pad_115[0] = 0;
            pl->m_area_id = (s8)(g->m_scale.z < 0 ? g->m_angle.x : g->m_angle.z);
            coop_gate_rooms(g); /* not change_area: ours */
            coop_log(73, F, 12, pl->m_area_id);
        }
    }
    v.x = g->m_horz_speed; /* (s_star_gate_local_speed: y and z stay 0) */
    v.y = 0;
    v.z = 0;
    vec3_rotate_y_and_translate(&g->m_speed, &g_zero_vector3, g->m_angle.y, &v);
}
extern "C" void coop_gates_drop_slot(s32 F, int slot);
#if COOP_NOLS
/* ---- With no lockstep (COOP_NOLS, 1.4: WP-P): the castle's part ----
   The star gates, the castle's trapdoor (C1_TRAP) and the character doors'
   claims (issue #54) are the castle's alone: their code is here, apart from
   the doors' (coop_native/doors_nols.inc), reached only from coop_door_step
   (the gates), coop_door_step_nols (the trapdoor), the doors' code for a
   character door (coop_wchar_*; once a level, its doors numbered: none),
   and from their class lines' handlers (w_door.inc).
   Each console runs its gates for its own player alone (the retail code):
   the opener's console decides (its stars, its character, its unlock), and
   the frame after the gate starts to open for it, it sends one event
   (COOP_WEV_CLASS on the gate's id, coop_native/doors_nols.inc's numbering,
   code COOP_WDC_GATE): its start on the level clock (its frames open then
   too: the start from there while the clocks are not agreed). Every other console
   opens its own copy for that player (coop_wgate_take: the retail opening's
   init, less the camera hold, then coop_gate_swing caught up to the
   opener's frame), or holds it open longer if it is open already (the
   close timer from the start again, reopened if it was closing): ours goes
   on, the other one goes through on its truths. Our player at the gate
   meanwhile, with the right to go through (coop_wgate_may: st_wait_main's
   own test, on our save): through it with the retail sequence, the gate
   ours from there (its far room at the end) and held open for it. The
   unlock (its star, its message) stays its console's; the save bit comes
   with the save words (coop_flags.cpp). pad_115[2] bit 0: our opening
   sent. */
#include "coop_world.h"
#include "nitro/mi/mi_memory_ops.h"
#include "game/actors/object/castle_trap.h"
extern "C" void coop_wd_ids(const dActor_c *who); /* (coop_native.cpp, doors_nols.inc) */
#if COOP_DEBUG
extern "C" u32 g_coop_wdoor_st[16]; /* (doors_nols.inc: its lab counters 9-12) */
#define WGST(i) (g_coop_wdoor_st[i]++)
extern "C" u8 g_coop_wdoor_view[64][4];
#else
#define WGST(i) ((void)0)
#endif
extern "C" int coop_slot_of_aid(int aid);
extern signed char g_current_sublevel;
extern daPly_c::MachineState st_no_control;
#define COOP_WDC_GATE 2 /* COOP_WEV_CLASS code: a star gate's opening (coop_world/w_door.inc) */
#define COOP_WDS_TRAP 0x54 /* COOP_WEV_STATE key: the trapdoor opened (on C1_TRAP's spawner) */
#pragma thumb on /* (one gate a frame: half the bytes) */
static void coop_wgate_send(daStarGate_c *g) {
    CoopWorldEv e;
    s32 lf = -g->m_horz_speed >> 15; /* (frames open: 8 units a frame) */
    u16 T = (u16)(coop_world_clock() - lf);
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = coop_world_wid(g);
    e.arg[0] = COOP_WDC_GATE;
    e.arg[1] = 1;
    e.arg[2] = (u8)T;
    e.arg[3] = (u8)(T >> 8);
    e.arg[4] = (u8)g->create_param;
    e.arg[5] = (u8)(g->m_scale.z < 0);
    e.arg[6] = (u8)(lf > 255 ? 255 : lf);
    e.arg[7] = (u8)g_current_sublevel;
    if (e.wid != COOP_WID_NONE && coop_world_send(&e))
        WGST(9);
}
/* st_wait_main's test for our player: the gate lets it through now (no message, no unlock) */
static int coop_wgate_may(daStarGate_c *g) {
    const DaStarGateInfo *e = &s_star_gate_infos[g->create_param];
    if (g_save_block.file.file_flags & (COOP_DOOR_STAR_UNLOCKED << e->save_flag))
        return 1;
    return e->numStars == 80 && !(g->m_scale.z > 0 && (count_stars() < e->numStars || g_save_block.file.m_character != 0));
}
static void coop_wgate_hold(daStarGate_c *g) { /* open already: held open for one more */
    if (g->m_terminal_velocity == 0)
        play_bank3_sound_at_position(78, &g->m_cam_space_pos); /* (reopened: NCS_SE_SCT_AUTODOOR_OPEN) */
    g->m_terminal_velocity = -FX32_CONST(138);
    g->m_close_door_timer = 0;
    WGST(12);
}
/* (coop_world/w_door.inc) another player's opening */
extern "C" void coop_wgate_take(dActor_c *a, int from, const u8 *arg) {
    daStarGate_c *g = (daStarGate_c *)a;
    daPly_c *q = coop_world_player(from);
    s32 n, k, F = coop_door_frame();
    u32 cam;
    if (arg[0] != COOP_WDC_GATE || (s8)arg[7] != g_current_sublevel || q == 0 || from == coop_world_me())
        return;
    WGST(10);
    n = (s16)(u16)((u16)coop_world_clock() - (u16)(arg[2] | arg[3] << 8));
    if (n < arg[6] || n > arg[6] + 60)
        n = arg[6] + 2; /* its clock or ours not the authority's yet: its frame then, and the way */
    if (g->m_state == &daStarGate_c::s_state_open_close) {
        coop_wgate_hold(g);
        return;
    }
    if (g->m_state == &daStarGate_c::s_state_unlocking)
        return; /* our unlock goes on */
    g->pad_115[1] = coop_gate_shown(g);
    cam = g_camera->m_flags;
    g->change_state(&daStarGate_c::s_state_open_close, q); /* (the rooms, the sound; not the camera's hold) */
    g_camera->m_flags = cam;
    g->pad_115[0] = (u8)(1 | ((coop_slot_of_aid(from) - 1) & 3) << 4);
    g->pad_115[2] = 0;
    for (k = 0; k < n && g->pad_115[0] != 0; k++)
        coop_gate_swing(g, q, F); /* (to the opener's frame) */
    WGST(11);
}
static int coop_gate_step_nols(daStarGate_c *g, s32 F) {
    daPly_c *p0 = g_players[0], *q;
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 1; /* before_behavior's own gate stops it */
    if (g->m_death_table_id < 0)
        coop_wd_ids(g);
#if COOP_DEBUG
    if (g->m_death_table_id >= COOP_WID_DOORS) {
        u8 *v = g_coop_wdoor_view[(COOP_WID_DIDS - 1 - g->m_death_table_id) & 63];
        v[0] = (u8)(-g->m_horz_speed >> 14);
        v[1] = (u8)(g->pad_115[0] != 0 ? 5 : g->m_state == &daStarGate_c::s_state_open_close);
        v[2] = (u8)coop_world_clock();
        v[3] = (u8)(COOP_WID_DIDS - 1 - g->m_death_table_id);
    }
#endif
    if (g->pad_115[0] == 0) { /* ours: an opening just started goes out */
        if (g->m_state != &daStarGate_c::s_state_open_close)
            g->pad_115[2] &= ~1;
        else if (!(g->pad_115[2] & 1) && coop_world_on()) {
            coop_wgate_send(g);
            g->pad_115[2] |= 1;
        }
        return 1;
    }
    q = g_players[1 + ((g->pad_115[0] >> 4) & 3)];
    if ((g->pad_115[0] & 15) != 1 || g->m_state != &daStarGate_c::s_state_open_close || q == 0 || !coop_world_on()) {
        coop_gates_drop_slot(F, 1 + ((g->pad_115[0] >> 4) & 3)); /* (gone: closed, not for our player) */
        return 1;
    }
    if (p0 != 0 && p0->m_state != &st_no_control) { /* ours at it: through it too */
        coop_gate_rel(g, p0);
        if (g->is_in_front_of_player(p0) && coop_wgate_may(g) &&
            p0->try_enter_star_door(g->m_pos, (s16)(g->m_scale.z < 0 ? g->m_angle.y : g->m_angle.y + DEG(180))) != 0) {
            g->change_state(&daStarGate_c::s_state_open_close, p0); /* (its camera's hold: ours) */
            g->m_close_door_timer = 0;
            g->pad_115[0] = 0;
            g->pad_115[2] = 0; /* (sent next frame) */
            WGST(12);
            return 1;
        }
    }
    coop_gate_swing(g, q, F);
    return 2;
}
/* ---- The castle's trapdoor (C1_TRAP 36, Bowser's: castle_trap.cpp) ----
   Its two leaves open when a player stands on one (on_stood_upon: the
   passenger's own floor query, our player's alone here: a puppet runs
   none). Our player's opening goes out (COOP_WEV_STATE on the spawner, a
   level object with its own id, key COOP_WDS_TRAP); the others open theirs
   if shut (m_trap_active, as a player standing on it would): a player
   standing on it there falls too. A leaf's m_player_dist (the spawner alone
   reads its own): the state its last step saw. The spawner's m_open_speed
   (the leaves alone read theirs): 1 while an opening another console sent
   plays (not sent back). */
extern "C" int coop_trap_step(dActor_c *a) { /* (doors_nols.inc's step sends C1_TRAP here) */
    daObjC1_Trap_c *t = (daObjC1_Trap_c *)a, *sp;
    s32 was = t->m_player_dist;
    CoopWorldEv e;
    if (t->m_is_spawner || (t->create_param & 0xff) != 0)
        return 1; /* (the first leaf tells) */
    t->m_player_dist = t->m_state;
    sp = t->m_spawner_id != 0 ? (daObjC1_Trap_c *)dActor_c::find_with_id(t->m_spawner_id) : 0;
    if (sp == 0 || !coop_world_on())
        return 1;
    if (was == 0 && t->m_state == 1 && sp->m_open_speed == 0) { /* shut -> opening: ours */
        MI_CpuClear8(&e, sizeof(e));
        e.type = COOP_WEV_STATE;
        e.wid = coop_world_wid(sp);
        e.arg[0] = COOP_WDS_TRAP;
        e.arg[1] = (u8)g_current_sublevel;
        if (e.wid != COOP_WID_NONE && coop_world_send(&e))
            WGST(13);
    }
    if (t->m_state != 0 || !sp->m_trap_active)
        sp->m_open_speed = 0;
    return 1;
}
/* (w_door.inc) another player's opening (COOP_WEV_STATE on the spawner) */
extern "C" void coop_wtrap_take(dActor_c *a, int from, const u8 *arg) {
    daObjC1_Trap_c *sp = (daObjC1_Trap_c *)a;
    dActor_c *x = 0;
    if (!sp->m_is_spawner || arg[0] != COOP_WDS_TRAP || (s8)arg[1] != g_current_sublevel || from == coop_world_me())
        return;
    WGST(14);
    while ((x = dActor_c::find_with_actor_id(36, x)) != 0) {
        const daObjC1_Trap_c *t = (const daObjC1_Trap_c *)x;
        if (!t->m_is_spawner && t->m_spawner_id == sp->unique_id && t->m_state != 0)
            return; /* open here too, or on its way: nothing more */
    }
    sp->m_trap_active = 1; /* both leaves open (state_closed) */
    sp->m_open_speed = 1;
}
/* ---- The castle's character doors (issue #54) ----
   Two players becoming one character at once (the two leaves of a
   character door, each pushed before the other's event came): the change
   that started first on the level clock keeps it, then the lowest aid, on
   every console alike from the same events (doors_nols.inc shows them and
   turns the other one's door white). Each member's claim: the character its
   change gives + 1 (0: none), its start as sent (the same numbers on every
   console). One a member: it changes through one door at a time. A claim
   older than COOP_WC_STALE frames, or a member gone, is none. */
#define COOP_WC_STALE 500 /* frames (doors_nols.inc: COOP_WD_HOLD, 300, and its walk out) */
static struct { u8 c[COOP_MAX_PLAYERS]; s16 T[COOP_MAX_PLAYERS]; } s_wc;
/* aid's claim: c from T (c -1: none; aid -1: everyone's none, a level's doors numbered) */
extern "C" void coop_wchar_set(int aid, int c, s16 T) {
    if (aid < 0) {
        MI_CpuClear8(&s_wc, sizeof(s_wc));
        return;
    }
    s_wc.c[aid & 3] = (u8)(c + 1);
    s_wc.T[aid & 3] = T;
}
/* x's claim on c comes after another one's: then none (1) */
extern "C" int coop_wchar_lost(int x, int c) {
    int a;
    s16 d;
    x &= 3;
    if ((u32)c > 2 || s_wc.c[x] != c + 1)
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        if (a == x || s_wc.c[a] != c + 1)
            continue;
        if ((s16)(u16)((u16)coop_world_clock() - (u16)s_wc.T[a]) > COOP_WC_STALE || (a != coop_world_me() && coop_world_player(a) == 0)) {
            s_wc.c[a] = 0; /* (stale: its door no longer giving it) */
            continue;
        }
        d = (s16)(u16)((u16)s_wc.T[a] - (u16)s_wc.T[x]);
        if (d < 0 || (d == 0 && a < x)) {
            s_wc.c[x] = 0;
            return 1;
        }
    }
    return 0;
}
#pragma thumb off
#endif
extern "C" int coop_gate_step(dActor_c *a) {
    daStarGate_c *g = (daStarGate_c *)a;
    const DaStarGateInfo *e;
    daPly_c *pl = 0, *q = g_players[1 + ((g->pad_115[0] >> 4) & 3)];
    s32 F = coop_door_frame();
    int aid, slot = 0, special, enough, mario, busy;
#if COOP_NOLS
    (void)e; (void)pl; (void)q; (void)aid; (void)slot; (void)special; (void)enough; (void)mario; (void)busy;
    return coop_gate_step_nols(g, F); /* (no lockstep: above) */
#else
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 1; /* before_behavior's own gate stops it */
    if (g->pad_115[0] != 0) {
        if (q != 0 && F >= 0) {
            coop_gate_rel(g, q);
            if ((g->pad_115[0] & 15) == 1 && g->m_state == &daStarGate_c::s_state_open_close) {
                coop_gate_swing(g, q, F);
                return 2;
            }
            if ((g->pad_115[0] & 15) == 2 && g->m_state == &daStarGate_c::s_state_unlocking) {
                if (!q->is_opening_door_with_star()) { /* st_unlocking_main */
                    g_save_block.file.file_flags |= COOP_DOOR_STAR_UNLOCKED << s_star_gate_infos[g->create_param].save_flag;
                    coop_gate_open(g, q, F);
                }
                return 2;
            }
        }
        g->pad_115[0] = 0;
    }
    if (F < 0)
        return 1; /* alone: the retail gate */
    /* busy with our player: the retail gate. Its message to our player
       (s_state_talking_to_player, then s_state_stay_closed till the message's music
       fades) is this console's alone: elsewhere the gate waits, and serves
       whoever comes (FIXES.md DOORMSG), so here too. Nothing for the other
       one: the retail state for ours goes on (1). */
    busy = g->m_state != &daStarGate_c::s_state_wait;
    if (busy && !((g->m_state == &daStarGate_c::s_state_talking_to_player ||
                                       g->m_state == &daStarGate_c::s_state_stay_closed)))
        return 1;
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        int me = coop_get_local_aid();
        slot = aid == me ? 0 : aid < me ? aid + 1 : aid;
        pl = g_players[slot];
        if (pl == 0 || !coop_sync_has_slot(slot))
            continue;
        coop_gate_rel(g, pl);
        if (g->is_in_front_of_player(pl))
            break;
    }
    if (aid == COOP_MAX_PLAYERS || slot == 0)
        return 1; /* nobody, or ours first: the retail gate (calculate_relative_player_pos again) */
    if (coop_door_held(slot))
        return busy ? 1 : 2; /* its state here is not its owner's: no decision from it */
    /* st_wait_main for the other player, from its console's view */
    e = &s_star_gate_infos[g->create_param];
    special = e->numStars == 80;
    enough = coop_door_stars(slot) >= e->numStars;
    mario = pl->m_character == 0;
    g->pad_115[1] = coop_gate_shown(g);
    if (!(g_save_block.file.file_flags & (COOP_DOOR_STAR_UNLOCKED << e->save_flag)) &&
        (!special || (g->m_scale.z > 0 && (!enough || !mario)))) {
        if (!(mario && !special && enough))
            return busy ? 1 : 2; /* its message: its console's */
        if (pl->try_talk_to_door(1) != 0) {
            g->change_state(&daStarGate_c::s_state_unlocking, pl); /* (open_big_door) */
            g->pad_115[0] = (u8)(2 | (slot - 1) << 4);
            coop_log(73, F, 14, pl->m_area_id);
            return 2;
        }
    }
    if (!coop_gate_open(g, pl, F) && busy)
        return 1;
    return 2;
#endif
}
/* The session ends: a gate opening for the other player (a puppet from now
   on) closes, so the retail one does not finish it for ours */
extern "C" void coop_gates_drop_slot(s32 F, int slot);
extern "C" void coop_gates_drop(s32 F) {
    coop_gates_drop_slot(F, 0);
}
/* (slot 0: every other player's) */
extern "C" void coop_gates_drop_slot(s32 F, int slot) {
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(354, a)) != 0) {
        daStarGate_c *g = (daStarGate_c *)a;
        if (g->pad_115[0] == 0 || (slot != 0 && 1 + ((g->pad_115[0] >> 4) & 3) != slot))
            continue;
        g->pad_115[0] = 0;
        if (g->m_state == &daStarGate_c::s_state_open_close || g->m_state == &daStarGate_c::s_state_unlocking) {
            g->change_state(&daStarGate_c::s_state_wait, g_players[0]);
            g->m_horz_speed = 0;
            g->m_terminal_velocity = 0;
            g->m_close_door_timer = 0;
            g->m_speed.x = g->m_speed.y = g->m_speed.z = 0;
            coop_gate_rooms(g);
        }
        coop_log(73, F, 13, 0);
    }
}
