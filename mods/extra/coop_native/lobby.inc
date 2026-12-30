/* coop_native.cpp's part: the YOU ARE screen, the star select's face, the lobby's link step. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ------------------------------------------------------------------------ */
/* The "YOU ARE" screen, in the live lobby (dScEntry_c, ENTRY 6, link mode 3):
   no scene replay, so the figures coop_lobby_mario dressed stay as they are.
   "Touch to start" (update_recruit; the guest's simulated START too) asks for
   the session start steps (s_entry_session_start_steps: enter_session_start, the
   waiting screen 0x8409 with message 0x225 "One moment please...") after a
   20-tick delay, the solo YES for s_entry_solo_start_steps; coop_entry_frame hands
   that delay entry_player_select_intro_steps instead. Its enter step puts up the
   bottom screen: BG2 0x840a (or 0x980c outside English) with a 9x10-tile
   Yoshi head (rows 11..20, columns 11..19) in this player's VS row; a real
   Mario, Luigi or Wario gets the star select's big head over it instead
   (d_2d_player_select_*_8bit, the dScStarSel_c face); a real Yoshi keeps it.
   A capless player keeps that face too, as the star select shows it alone
   (the game has none without its cap); its figure above is capless.
   Top: the local figure raises its hand under the arrow (play_select_anim) once
   the step is up. coop_lobby_link's START block then sets link mode 1, so
   coop_intro_link leaves for the adventure after its 60 frames. */
#include "game/scene/versus_entry_scene.h"
#include "game/scene/versus_entry_object.h"
#include "nitro/gx/gx_background_control.h"
extern dGraph_c::callback_c *g_graph_callback;
extern dScEntry_c::VsStepSet s_entry_session_start_steps; /* session start ("One moment please...") */
extern dScEntry_c::VsStepSet s_entry_solo_start_steps; /* solo start */
extern "C" int get_local_player_id(void);
static u8 s_intro_face;     /* 1 + the character whose head is drawn, 0 none */
static u32 s_entry_gc_vt[6]; /* s_entry_graph_callback's vtable (header + 4 slots), slot 1 ours */

/* An ENTRY scene that is alive: dScEntry_c::init_resources registers
   s_entry_graph_callback, cleanup_resources drops it (the scene pointer may still
   name a freed scene for a frame). */
static dScEntry_c *coop_entry_scene(void) {
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != 6 || (void *)g_graph_callback != (void *)&s_entry_graph_callback)
        return 0;
    return (dScEntry_c *)(void *)sc;
}
static int coop_same_step(const dScEntry_c::StepProc *a, const dScEntry_c::StepProc *b) {
    return ((const u32 *)(const void *)a)[0] == ((const u32 *)(const void *)b)[0] &&
           ((const u32 *)(const void *)a)[1] == ((const u32 *)(const void *)b)[1];
}
/* ...on its "YOU ARE" step. */
static dScEntry_c *coop_intro_scene(void) {
    dScEntry_c *s = coop_entry_scene();
    if (s == 0 || !coop_same_step(&s->m_behavior_step, &entry_player_select_intro_steps.m_behavior_slot))
        return 0;
    return s;
}
/* coop_lobby_link's START block, in place of start_scene_fade(6) (same
   arguments): "YOU ARE" now if the delay above has not put it up yet; with
   no live lobby, the old replay. */
extern "C" void coop_intro_in_place(u32 scene, u32 param, u16 color) {
    dScEntry_c *s = coop_entry_scene();
    if (s == 0) {
        dScene_c::start_scene_fade(scene, param, color);
        return;
    }
    if (coop_intro_scene() == 0)
        s->set_steps(&entry_player_select_intro_steps);
}
/* s_entry_graph_callback's slot 1 (run_graph_callback1, after the scenes' Behavior and
   Render, before the OAM flush): the head, the star select's four 64x64
   8-bit sprites (OAM::g_player_select_mario; the four share the sheet, so one
   order fits all three), centred on the Yoshi head's panel. The base
   graph_callback1 just returns 1. (code, not a table; ov075: only an ENTRY scene that is alive
   has the callback registered) */
#pragma section coop_rmui begin
static int coop_intro_gc_1(void *self) {
    OamEntry l[4];
    (void)self;
    if (s_intro_face == 0 || coop_intro_scene() == 0)
        return 1;
    l[0].attr0 = 8424; l[0].attr1 = 49624; l[0].attr2 = 576; l[0].attr3 = 0;
    l[1].attr0 = 8424; l[1].attr1 = 49640; l[1].attr2 = 580; l[1].attr3 = 0;
    l[2].attr0 = 8408; l[2].attr1 = 49624; l[2].attr2 = 512; l[2].attr3 = 0;
    l[3].attr0 = 8408; l[3].attr1 = 49640; l[3].attr2 = 516; l[3].attr3 = 65535;
    g_oam::render(true, l, 124, 128, -1, -1, 4096, 4096, 0, -1);
    return 1;
}
#pragma section coop_rmui end
static void coop_entry_voice(dScEntry_c *s); /* (the end of this file) */
/* the rooms (rooms.inc, 1.3.8) */
static u32 s_entry_gc_cb3; /* the scene's own graph callback 3 */
static int coop_rooms_gc_3(void *self);
static void coop_rooms_tick(void);
static int coop_rooms_browse(void);
static int coop_rooms_screen_on(void);
static int coop_rooms_walking(dScEntry_c *s);
static void coop_rooms_host_frame(int block);
static void coop_rm_bar_hide(void);
static u8 s_rm_host;
static void coop_rm_screen_off(void);
/* the scene's graph callback through our copy of its vtable: slot 1 the
   YOU ARE face (coop_intro_gc_1), slot 3 the rooms' screen. The vptr stays
   ours until ov075 is loaded again (its static init). */
static int coop_intro_gc_1(void *self);
#pragma section coop_rmui begin /* (ov075: the YOU ARE step's and the rooms' screen's) */
static void coop_entry_gc_hook(void) {
    u32 **o = (u32 **)(void *)&s_entry_graph_callback;
    int i;
    if (*o == &s_entry_gc_vt[2])
        return;
    for (i = 0; i < 6; i++)
        s_entry_gc_vt[i] = (*o)[i - 2];
    s_entry_gc_cb3 = s_entry_gc_vt[5];
    s_entry_gc_vt[3] = (u32)&coop_intro_gc_1;
    s_entry_gc_vt[5] = (u32)&coop_rooms_gc_3;
    *o = &s_entry_gc_vt[2];
}
#pragma section coop_rmui end
extern "C" void coop_lobby_cap_out(void);
/* coop_tick_body, every frame (the link step, after the frame's vblank). */
#include "nitro/gx/gx_vram_load.h"
/* The star select's face (dScStarSel_c, scene 4): init_resources puts
   d_2d_player_select_yoshi_8bit_ncl (0x249, 256 colours) in sub OBJ ext
   palette slot 0, once. A red, blue or yellow Yoshi (colour aid 1-3) gets it
   again with its greens in its colour (coop_colour_of), once per scene, under
   its fade-in. */
static u32 s_star_sel_uid;
static void coop_star_sel_face(void) {
    fBase_c *sc = g_current_scene;
    u16 *q;
    int i, k = coop_color_aid(0) & 3;
    if (sc == 0 || sc->actor_id_value != 4 || sc->alive_state != 1 || sc->unique_id == s_star_sel_uid)
        return;
    s_star_sel_uid = sc->unique_id;
    if (!coop_is_active() || k == 0 || (g_save_block.file.m_character & 3) != 3)
        return;
    q = (u16 *)load_file(585);
    if (q == 0)
        return;
    for (i = 0; i < 256; i++)
        q[i] = coop_colour_of(q[i], k);
    DC_FlushRange(q, FX32_CONST(0.125)); /* the load is a DMA */
    GXS_BeginLoadOBJExtPltt();
    GXS_LoadOBJExtPltt(q, 0, 512);
    GXS_EndLoadOBJExtPltt();
    deallocate(q);
}
/* (issue #63) wireless_session.cpp's "it swallowed us and left": an eater in
   its ending publishes no level (coop_entry_frame), and its ending starts in
   the castle grounds (sCutsceneEndingMarioFall), where we go, as before. */
void coop_follow_to(int level);
void coop_follow_eater(int level) { coop_follow_to(level == COOP_NO_LEVEL ? SUBLEVEL_MAIN_CASTLE : level); }
extern "C" void coop_save_guest_chars(CoopRuntime *rt); /* (coop_four.cpp) */
static void coop_entry_frame_up(dScEntry_c *s); /* (ov075) */
extern "C" void coop_entry_frame(void) {
    dScEntry_c *s = coop_entry_scene();
    fBase_c *sc = g_current_scene;
    {   /* (1.3.9) the host's guests' characters in its lobby too (in a stage: coop_tick_body) */
        CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
        if (s != 0 && rt != 0 && rt->active && rt->isHost && !(rt->localState.flags & COOP_FLAG_IN_STAGE))
            coop_save_guest_chars(rt);
        /* (issue #63) the ending and its credits (g_game_mode 2, coop_my_level): our
           state, published each frame by our player, goes out with no level, so no
           console shows our ending's Mario as a puppet in its own level
           (coop_is_peer_in_stage). IN_STAGE stays: with it cleared a peer reads
           the lobby's name and file in its place. Nor the credits' Mario
           (coop_credits_mario): the host keeps each guest's in its file. */
        if (rt != 0 && g_game_mode == 2) {
            rt->localState.levelId = COOP_NO_LEVEL;
            rt->localState.character = rt->localState.hatCharacter = s_own_char;
        }
    }
    coop_rooms_tick(); /* (the beacons, the scans: rooms.inc) */
    coop_lobby_cap_out(); /* (our lost caps in our lobby state, for the figures: coop_four.cpp) */
    coop_star_sel_face();
    coop_entry_voice(s);
    if (s != 0 || sc == 0 || sc->actor_id_value != 6) /* (not on a dying ENTRY scene) */
        coop_lobby_mario();
    if (s != 0)
        coop_entry_frame_up(s);
}
/* the lobby's part (ov075: the ENTRY scene alive) */
#pragma section coop_rmui begin
static void coop_entry_frame_up(dScEntry_c *s) {
    int c, i, k;
    /* "Touch to start": "YOU ARE" instead of "One moment please..." (and of
       the solo start, which waits for link mode 0). While the delay step
       runs, its pending set; past it, at once. */
    if (s->m_pending_steps == &s_entry_session_start_steps || s->m_pending_steps == &s_entry_solo_start_steps) {
        if (coop_same_step(&s->m_behavior_step, &entry_delay_steps.m_behavior_slot))
            s->m_pending_steps = &entry_player_select_intro_steps;
        else if (coop_same_step(&s->m_behavior_step, &s->m_pending_steps->m_behavior_slot))
            s->set_steps(&entry_player_select_intro_steps);
    }
    if (coop_intro_scene() == 0) {
        s_intro_face = 0;
        return;
    }
    /* Top: the local figure's hand-up under the arrow once every figure
       stands (what update_player_select_intro does on a child, and the host only
       25 frames into link mode 1: coop_host_in_intro); repeats are no-ops. The
       step's own delay is held, so it never reaches its ready / go signal
       (the course select): coop_intro_link leaves first. */
    if (s->m_ent_obj != 0) {
        s->m_ent_obj->walk_players_to_slots();
        s->m_ent_obj->play_select_anim_when_idle(get_local_player_id());
    }
    if (s->m_step_delay < 60)
        s->m_step_delay = 60;
    /* Bottom */
    s_intro_face = 0;
    c = coop_my_lobby_char();
    if (c < 0 || c > 2)
        return; /* not known yet, or a real Yoshi: the retail head */
    {
        u16 *scr = (u16 *)G2S_GetBG2ScrPtr();
        u16 blank = scr[10 * 32 + 11]; /* above the head: 0 (English), 0xc378 */
        if (scr[13 * 32 + 11] != blank) {
            /* The Yoshi head is up. The star select's face: LZ sheet at sub
               OBJ +0x4000 (char 0x200) as there; its 256 colours, which the
               star select puts in the sub OBJ extended palette (bank I: the
               entry scene's sub BG has it), in the plain sub OBJ palette (the
               lobby's sprites are gone with its icons and texts). */
            void *g = load_file(c == 0 ? 580 : c == 1 ? 578 : 582);
            void *q = load_file(c == 0 ? 581 : c == 1 ? 579 : 583);
            if (g != 0 && q != 0) {
                decompress_lz16(g, (u8 *)G2S_GetOBJCharPtr() + 16384);
                for (i = 0; i < 256; i++)
                    ((volatile u16 *)HW_DB_OBJ_PLTT)[i] = ((const u16 *)q)[i];
                REG_DISPCNT_SUB &= ~COOP_DISPCNT_OBJ_EXT_PLTT; /* DISPCNT_SUB: no OBJ ext palettes */
                for (k = 11; k <= 20; k++)
                    for (i = 11; i <= 19; i++)
                        scr[k * 32 + i] = blank;
            }
            if (g != 0)
                deallocate(g);
            if (q != 0)
                deallocate(q);
        }
        if (scr[13 * 32 + 11] != blank)
            return; /* (not loaded: the Yoshi head stays) */
    }
    /* Draw it from the graph callback's slot 1: coop_tick runs after the
       OAM flush, and the next frame's OAM::reset would drop it. */
    coop_entry_gc_hook();
    s_intro_face = (u8)(c + 1);
}
#pragma section coop_rmui end

/* The co-op lobby's link step (link_step case 3, in place of
   coop_lobby_link, which it runs first).
   Arrival: the second figure walks in on both consoles at about the same
   time. coop_lobby_link posts the player count (g_link_posted_player_count, which session
   state 1, session_seat_posted_players, seats right after this step) as soon as the guest
   is linked, which on the host is while the guest still loads; here the
   count stays 1 until the guest has been in its own lobby (phase 1) for
   COOP_JOIN_HOLD frames on the host, and on the guest for its first
   COOP_JOIN_HOLD lobby frames (its fade-in), or until the host started.
   "Touch to start" (the recruit step, update_recruit: the start icon's touch
   or START/SELECT, read the next frame from g_player_input_records) only once every
   figure stands at its slot: none held back, the seated count the posted
   one, every figure idle (movement state 0, as "YOU ARE"'s hand-up asks) and
   aimed at its slot. A press held through the gate counts only once let go.
   Guest: its lobby draws slot 0 at once in enter_recruit, in link mode 0
   (link_get_player_profile: g_player_profiles, its own profile); the host's name, which
   coop_lobby_link just put in g_download_play_profiles[0], is drawn over it in the same
   frame (under the scene's fade-in), then again whenever it changes. */
#include "nitro/mb/mb_internal_views.h"
#include "engine/file/archive_table.h"
extern "C" u8 g_link_posted_player_count;
extern "C" u8 g_session_player_count; /* the seated player count */
extern "C" MBUserInfo g_download_play_profiles[4];
extern dScEntry_c::VsStepSet s_entry_recruit_steps; /* recruit ("Touch to start") */
#define COOP_JOIN_HOLD 30
#define COOP_JOIN_DRESS_MAX 60 /* (issue #61) frames a guest's arrival waits for its figures' looks (2 s) */
static dScEntry_c *s_join_scene;
#pragma section coop_ov007 begin /* (OV007's alone: coop_title_quit) */
static void coop_join_forget(void) { s_join_scene = 0; } /* (a quit: the next lobby is new, wherever it is) */
#pragma section coop_ov007 end
static u8 s_join_t, s_join_ok, s_start_gate, s_host_gone, s_friends_in, s_join_dress_t;
static int coop_rm_dressed(int t); /* (rooms.inc, ov075: the seated figures in their looks, or t frames waited) */
extern "C" void coop_lobby_friends(int on); /* (coop_error.cpp) */
static u16 s_join_wait; /* host: frames the guest is linked (a fallback: 10 s) */
static u8 s_join_ta[COOP_MAX_PLAYERS], s_join_oka[COOP_MAX_PLAYERS]; /* host: each guest's (by aid) */
static u16 s_join_waita[COOP_MAX_PLAYERS];
static u32 s_slot_0_sum;
extern "C" char _ZN10dScEntry_c14update_recruitEv[]; /* (ov075) */
/* Actors' numbers (unique_id, one up per actor made from 1 at boot) high
   above any plain value: the transfer tells a number from a timer, a
   counter or a coordinate only by its value (coop_transfer_is_uid), and 100-300
   is a Grindel's frame counter as much as an actor's number. Coop only
   (the lobby, the session step): numbers are only compared, never shown. */
#define COOP_UID_BASE 0x3c000000u
static void coop_uid_base(void) {
    if (fBase_c::m_root_unique_id < COOP_UID_BASE)
        fBase_c::m_root_unique_id = COOP_UID_BASE;
}
extern "C" int coop_host_file_wait(void *scene);
/* The seats' names (coop_lobby_link: g_download_play_profiles from each
   peer's pos_x and eventParam). A peer in a level sends its player there,
   not its name: eventParam is then an event's, often over 10, and the
   lobby's recruit step (update_recruit, each frame) draws seats 1-3 with
   that length: a late third guest's lobby drew the second guest's "name"
   ~3.5 KB past g_vs_msg_glyph_buffer, over the runtime's pointer (a data
   abort). The name it last sent from a lobby, else none. */
extern "C" MBUserInfo g_player_profiles[];
static u16 s_seat_name[COOP_MAX_PLAYERS][10];
static u8 s_seat_name_n[COOP_MAX_PLAYERS];
static void coop_lobby_names(void) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    int i, n = 0;
    if (rt == 0 || !rt->active)
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const CoopPlayerState *ps = &rt->peers[i];
        MBUserInfo *u;
        if (i != (int)rt->localAid && !(rt->connectedMask & (1u << i)))
            continue;
        u = &g_download_play_profiles[n++];
        if (i == (int)rt->localAid)
            continue;
        if (ps->magic != 0 && !(ps->flags & COOP_FLAG_IN_STAGE) && ps->eventParam <= 10) {
            s_seat_name_n[i] = ps->eventParam;
            MI_CpuCopy8(&ps->pos_x, s_seat_name[i], sizeof(s_seat_name[i]));
        } else {
            u->nameLength = s_seat_name_n[i];
            MI_CpuCopy8(s_seat_name[i], u->name, sizeof(u->name));
        }
    }
    for (; n < 4; n++) /* (a seat left: no name there, the lobby's list draws every seat) */
        g_download_play_profiles[n].nameLength = 0;
    for (i = 0; i < 4; i++) { /* (never a length past the name's 10) */
        if (g_download_play_profiles[i].nameLength > 10)
            g_download_play_profiles[i].nameLength = 0;
        if (g_player_profiles[i].nameLength > 10)
            g_player_profiles[i].nameLength = 0;
    }
}
/* update_recruit's `player_count < 4` (cmp r4, #4): a full lobby (4) skipped
   "Touch to start" and left at once. In co-op it waits for the host's touch at
   4 too (#5); retail's again outside co-op (ov075 reloads it anyway). Before
   the rooms' browse: a guest hovering a full room (its line-up, 4) would else
   start that lobby's session under the list (the parchment faded white). */
#define COOP_ARM_CMP_R4_4 0xe3540004u /* cmp r4, #4 */
#define COOP_ARM_CMP_R4_5 0xe3540005u /* cmp r4, #5 */
/* (dead, l71: ov075's, the ENTRY scene alive: its caller's coop_entry_scene()) */
#pragma section coop_rmui begin
static void coop_recruit_full_wait(void) {
    volatile u32 *w;
    u32 want;
    w = (volatile u32 *)(void *)(_ZN10dScEntry_c14update_recruitEv + 116);
    want = coop_is_active() ? COOP_ARM_CMP_R4_5 : COOP_ARM_CMP_R4_4;
    if ((*w & ~1u) == COOP_ARM_CMP_R4_4 && *w != want) {
        *w = want;
        DC_FlushRange((const void *)w, 4);
        IC_InvalidateRange((void *)w, 4);
    }
}
#pragma section coop_rmui end
static void coop_lobby_link_up(dScEntry_c *s); /* (ov075) */
extern "C" void coop_lobby_link_x(void) {
    dScEntry_c *s;
    int i;
    coop_uid_base();
    if (coop_entry_scene() != 0)
        coop_recruit_full_wait(); /* (ov075) */
    if (coop_rooms_browse()) /* a guest choosing its room, no link yet (rooms.inc) */
        return;
    if (coop_host_file_wait(coop_entry_scene()) || ((s = coop_entry_scene()) != 0 && coop_rooms_walking(s))) /* (ov075's walk) */
        ((CoopRuntime *)g_mb_segment_buffer)->goDelay = 0; /* a late guest: the host's file first (coop_save.cpp), its walk in */
    coop_lobby_link();
    coop_lobby_names();
    s = coop_entry_scene();
    if (s != s_join_scene) { /* a new lobby (or none) */
        s_join_scene = s;
        s_join_t = 0;
        s_join_wait = 0;
        s_join_ok = 0;
        s_join_dress_t = 0;
        s_start_gate = 0;
        s_host_gone = 0;
        s_friends_in = 0;
        s_slot_0_sum = 0;
        for (i = 0; i < COOP_MAX_PLAYERS; i++)
            s_join_ta[i] = s_join_oka[i] = 0, s_join_waita[i] = 0;
    }
    if (s != 0 && !coop_is_active())
        coop_lobby_friends(0); /* (versus mode: the game's "WAITING FOR OPPONENTS...") */
    if (s != 0 && coop_is_active())
        coop_lobby_link_up(s);
}
/* the lobby's part (ov075: the ENTRY scene alive) */
#pragma section coop_rmui begin
static void coop_lobby_link_up(dScEntry_c *s) {
    const CoopPlayerState *ps;
    int i, hold, block;
    /* "WAITING FOR FRIENDS..." (coop_error.cpp), once a lobby, at its first
       recruit step (its sheets loaded by then) */
    if (!s_friends_in && !coop_rooms_screen_on() && coop_same_step(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot)) {
        s_friends_in = 1;
        coop_lobby_friends(1);
    }
    /* Arrival: each guest (by aid; the seats go in aid order) */
    if (coop_is_host()) {
        int seats = 1, mask = COOP_RT->connectedMask, a;
        hold = 0;
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            ps = coop_get_peer_state(a);
            if (!(mask & (1 << a)) || !coop_peer_linked() || ps == 0) {
                s_join_ta[a] = 0; /* nobody joined there, or gone */
                s_join_waita[a] = 0;
                s_join_oka[a] = 0;
                continue;
            }
            if (!s_join_oka[a]) {
                if ((ps->flags >> 4) == 1 && !(ps->flags & COOP_FLAG_IN_STAGE) && ++s_join_ta[a] >= COOP_JOIN_HOLD)
                    s_join_oka[a] = 1;
                if (++s_join_waita[a] >= 600) /* its phase never came: let it in anyway */
                    s_join_oka[a] = 1;
            }
            if (!s_join_oka[a])
                hold = 1; /* (the seats before it stay: its own and the ones after wait) */
            else if (!hold)
                seats++;
        }
        s_join_ok = !hold;
        if (hold && g_link_posted_player_count > seats)
            g_link_posted_player_count = (u8)seats;
    } else {
        /* The host gone (issue #9): it went back to its title (its radio
           down) or lost the link. Its slot went to this console (the slots
           are packed from connectedMask) and the guest, whose lobby takes no
           keys, stayed there for good. Now the error screen (coop_error.cpp,
           CONNECTION LOST), as from a level (coop_lobby_step): at once when the
           link to it is down (connectedMask 0, wireless_session.cpp
           coop_on_connect: the lobby's list was packed again without it, this
           console's name twice and the host's player gone, for the 120 frames
           this waited), after 120 frames of a link up but silent. Log 261:
           the mask, the link state, rxAge. */
        if (!coop_lobby_go() && !(coop_peer_linked() && (COOP_RT->connectedMask & 1))) {
            if (++s_host_gone >= (COOP_RT->connectedMask & 1 ? COOP_HOST_GONE_SILENT : COOP_HOST_GONE_DOWN)) {
                const CoopRuntime *rt = COOP_RT;
                s_host_gone = 0;
                coop_log(261, rt->connectedMask, rt->wmState, rt->rxAge);
                coop_error_host_lost(); /* (coop_error.cpp: the error screen, A: the title) */
                return;
            }
        } else {
            s_host_gone = 0;
        }
        /* (issue #61) and once its figures wear their looks: a game already
           running seats a guest at once (coop_lobby_go), and its own figure
           walked in as its seat's Yoshi, its character only once the host's
           state was whole (coop_lobby_char), 10 frames later */
        if (!s_join_ok && (coop_lobby_go() || ++s_join_t >= COOP_JOIN_HOLD) && coop_rm_dressed(++s_join_dress_t))
            s_join_ok = 1;
        hold = !s_join_ok;
        if (hold && g_link_posted_player_count > 1)
            g_link_posted_player_count = 1;
    }
    if (s->m_ent_obj == 0 || !coop_same_step(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot)) {
        s_start_gate = 0;
        if (s_rm_host)
            coop_rm_screen_off(); /* (YOU ARE: the host's buttons down) */
        return;
    }
    /* "Touch to start" */
    block = hold || g_session_player_count != g_link_posted_player_count;
    for (i = 0; i < 4; i++) {
        VsEntryPlayer *f = &s->m_ent_obj->m_players[i];
        if (f->m_move_state != VsEntryPlayer::MOTION_IDLE || f->m_target_pos.x != s->m_ent_obj->get_standing_x(i))
            block = 1;
    }
    if (block)
        s_start_gate = 1;
    else if (s_start_gate && !(g_local_input_record.keys & (PAD_BUTTON_SELECT | PAD_BUTTON_START)) && !g_local_input_record.touch.touch)
        s_start_gate = 0;
    if (s_start_gate)
        for (i = 0; i < 4; i++) {
            g_player_input_records[i].keys &= ~(PAD_BUTTON_SELECT | PAD_BUTTON_START);
            g_player_input_records[i].touch.touch = 0;
        }
    if (coop_is_host())
        coop_rooms_host_frame(block); /* BACK / CONTINUE (rooms.inc) */
    else if (!coop_rooms_screen_on())
        coop_rm_bar_hide(); /* (rooms.inc) */
    /* The guest's slot 0: the host's name */
    if (!coop_is_host() && !coop_lobby_go()) {
        MBUserInfo *u = &g_download_play_profiles[0];
        ps = coop_get_peer_state(0);
        if (ps != 0 && ps->magic != 0 && u->nameLength >= 1 && u->nameLength <= 10 &&
            u->nameLength == ps->eventParam) {
            u32 sum = u->nameLength;
            for (i = 0; i < 10; i++)
                sum = sum * 31 + u->name[i];
            if (sum != s_slot_0_sum) {
                s_slot_0_sum = sum;
                DialogMessage::draw_player_name_vs(0, 0, 0);
            }
        }
    }
}
#pragma section coop_rmui end
