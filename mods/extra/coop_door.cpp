/* sm64ds-coop: star gates under native sync, and the star count a door asks
   of the other player. A mods/extra file: no retail slot. The plain, star,
   key and character doors (daDoor_c) are in coop_native.cpp (Coop_DoorStep).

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
   decision is its console's: its star count (Coop_DoorStars, from its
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
s32 Coop_DoorFrame(void); /* sNs.F once the other player runs here, else -1 (coop_native.cpp) */
int Coop_DoorStars(int slot); /* the other player's star count (coop_native.cpp) */
int Coop_DoorHeld(int slot);  /* the other player held: its state is not its owner's (coop_native.cpp) */
int Coop_NsHasSlot(int slot); /* that slot's player is in the session (coop_native.cpp) */
}

/* Our star count for the truths' spare byte (Coop_NsPublish), counted again
   every 32 frames */
static u8 sStarsOut;
static s32 sStarsAt = -0x10000;
extern "C" u8 Coop_StarsOut(s32 F) {
    if (F - sStarsAt >= 32 || F < sStarsAt) {
        sStarsOut = count_stars();
        sStarsAt = F;
    }
    return sStarsOut;
}

/* calculate_relative_player_pos for any player */
static void Coop_GateRel(daStarGate_c *g, daPly_c *p) {
    FxVec3 v;
    vec3_sub(&v, &p->m_pos, &g->m_pos);
    vec3_rotate_y_and_translate(&g->m_scale, &g_zero_vector3, (short)-g->m_angle.y, &v);
}
static u8 Coop_GateShown(daStarGate_c *g) {
    return (u8)((is_area_showing((s8)g->m_angle.x) ? 1 : 0) | (is_area_showing((s8)g->m_angle.z) ? 2 : 0));
}
/* The rooms the other player's opening showed and this console did not: hidden again */
static void Coop_GateRooms(daStarGate_c *g) {
    s8 ax = (s8)g->m_angle.x, az = (s8)g->m_angle.z;
    if (!(g->pad_115[1] & 1) && ax != g_current_area_id)
        hide_area(ax);
    if (!(g->pad_115[1] & 2) && az != g_current_area_id)
        hide_area(az);
}
/* try_open_door for the other player, without its camera hold bit nor the
   touch-screen delay here */
static int Coop_GateOpen(daStarGate_c *g, daPly_c *pl, s32 F) {
    u32 cam = g_camera->m_flags;
    if (pl->try_enter_star_door(g->m_pos, (s16)(g->m_scale.z < 0 ? g->m_angle.y : g->m_angle.y + DEG(180))) == 0)
        return 0;
    g->change_state(&daStarGate_c::s_state_open_close, pl);
    g_camera->m_flags = cam;
    g->pad_115[0] = (u8)(1 | ((pl->m_player_no - 1) & 3) << 4);
    Coop_Log(73, F, 11, pl->m_area_id);
    return 1;
}
/* st_open_close_main for the other player: what its console runs, less this
   console's view */
static void Coop_GateSwing(daStarGate_c *g, daPly_c *pl, s32 F) {
    FxVec3 v;
#if COOP_FIX_DOORMSG
    daDoor_c::fade_out_kuppa_msg_bgm(); /* (our player's message music, when the gate left it for this: music only) */
#endif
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
            Coop_GateRooms(g); /* not change_area: ours */
            Coop_Log(73, F, 12, pl->m_area_id);
        }
    }
    v.x = g->m_horz_speed; /* (s_star_gate_local_speed: y and z stay 0) */
    v.y = 0;
    v.z = 0;
    vec3_rotate_y_and_translate(&g->m_speed, &g_zero_vector3, g->m_angle.y, &v);
}
extern "C" int Coop_GateStep(dActor_c *a) {
    daStarGate_c *g = (daStarGate_c *)a;
    const DaStarGateInfo *e;
    daPly_c *pl = 0, *q = g_players[1 + ((g->pad_115[0] >> 4) & 3)];
    s32 F = Coop_DoorFrame();
    int aid, slot = 0, special, enough, mario, busy;
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 1; /* before_behavior's own gate stops it */
    if (g->pad_115[0] != 0) {
        if (q != 0 && F >= 0) {
            Coop_GateRel(g, q);
            if ((g->pad_115[0] & 15) == 1 && g->m_state == &daStarGate_c::s_state_open_close) {
                Coop_GateSwing(g, q, F);
                return 2;
            }
            if ((g->pad_115[0] & 15) == 2 && g->m_state == &daStarGate_c::s_state_unlocking) {
                if (!q->is_opening_door_with_star()) { /* st_unlocking_main */
                    g_save_block.file.file_flags |= 0x8000u << s_star_gate_infos[g->create_param].save_flag;
                    Coop_GateOpen(g, q, F);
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
       whoever comes (COOP_FIX_DOORMSG), so here too. Nothing for the other
       one: the retail state for ours goes on (1). */
    busy = g->m_state != &daStarGate_c::s_state_wait;
    if (busy && !(COOP_FIX_DOORMSG && (g->m_state == &daStarGate_c::s_state_talking_to_player ||
                                       g->m_state == &daStarGate_c::s_state_stay_closed)))
        return 1;
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        int me = Coop_GetLocalAid();
        slot = aid == me ? 0 : aid < me ? aid + 1 : aid;
        pl = g_players[slot];
        if (pl == 0 || !Coop_NsHasSlot(slot))
            continue;
        Coop_GateRel(g, pl);
        if (g->is_in_front_of_player(pl))
            break;
    }
    if (aid == COOP_MAX_PLAYERS || slot == 0)
        return 1; /* nobody, or ours first: the retail gate (calculate_relative_player_pos again) */
    if (Coop_DoorHeld(slot))
        return busy ? 1 : 2; /* its state here is not its owner's: no decision from it */
    /* st_wait_main for the other player, from its console's view */
    e = &s_star_gate_infos[g->create_param];
    special = e->numStars == 80;
    enough = Coop_DoorStars(slot) >= e->numStars;
    mario = pl->m_character == 0;
    g->pad_115[1] = Coop_GateShown(g);
    if (!(g_save_block.file.file_flags & (0x8000u << e->save_flag)) &&
        (!special || (g->m_scale.z > 0 && (!enough || !mario)))) {
        if (!(mario && !special && enough))
            return busy ? 1 : 2; /* its message: its console's */
        if (pl->try_talk_to_door(1) != 0) {
            g->change_state(&daStarGate_c::s_state_unlocking, pl); /* (open_big_door) */
            g->pad_115[0] = (u8)(2 | (slot - 1) << 4);
            Coop_Log(73, F, 14, pl->m_area_id);
            return 2;
        }
    }
    if (!Coop_GateOpen(g, pl, F) && busy)
        return 1;
    return 2;
}
/* The session ends: a gate opening for the other player (a puppet from now
   on) closes, so the retail one does not finish it for ours */
extern "C" void Coop_GatesDropSlot(s32 F, int slot);
extern "C" void Coop_GatesDrop(s32 F) {
    Coop_GatesDropSlot(F, 0);
}
/* (slot 0: every other player's) */
extern "C" void Coop_GatesDropSlot(s32 F, int slot) {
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
            Coop_GateRooms(g);
        }
        Coop_Log(73, F, 13, 0);
    }
}
