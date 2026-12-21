/* coop_native.cpp's part: the YOU ARE screen, the star select's face, the lobby's link step. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ------------------------------------------------------------------------ */
/* The "YOU ARE" screen, in the live lobby (dScEntry_c, ENTRY 6, link mode 3):
   no scene replay, so the figures Coop_LobbyMario dressed stay as they are.
   "Touch to start" (update_recruit; the guest's simulated START too) asks for
   the session start steps (s_entry_session_start_steps: enter_session_start, the
   waiting screen 0x8409 with message 0x225 "One moment please...") after a
   20-tick delay, the solo YES for s_entry_solo_start_steps; Coop_EntryFrame hands
   that delay entry_player_select_intro_steps instead. Its enter step puts up the
   bottom screen: BG2 0x840a (or 0x980c outside English) with a 9x10-tile
   Yoshi head (rows 11..20, columns 11..19) in this player's VS row; a real
   Mario, Luigi or Wario gets the star select's big head over it instead
   (d_2d_player_select_*_8bit, the dScStarSel_c face); a real Yoshi keeps it.
   Top: the local figure raises its hand under the arrow (play_select_anim) once
   the step is up. Coop_LobbyLink's START block then sets link mode 1, so
   Coop_IntroLink leaves for the adventure after its 60 frames. */
#include "game/scene/versus_entry_scene.h"
#include "game/scene/versus_entry_object.h"
#include "nitro/gx/gx_background_control.h"
extern dGraph_c::callback_c *g_graph_callback;
extern dScEntry_c::VsStepSet s_entry_session_start_steps; /* session start ("One moment please...") */
extern dScEntry_c::VsStepSet s_entry_solo_start_steps; /* solo start */
extern "C" int get_local_player_id(void);
static u8 sIntroFace;     /* 1 + the character whose head is drawn, 0 none */
static u32 sEntryGcVt[6]; /* s_entry_graph_callback's vtable (header + 4 slots), slot 1 ours */

/* An ENTRY scene that is alive: dScEntry_c::init_resources registers
   s_entry_graph_callback, cleanup_resources drops it (the scene pointer may still
   name a freed scene for a frame). */
static dScEntry_c *Coop_EntryScene(void) {
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != 6 || (void *)g_graph_callback != (void *)&s_entry_graph_callback)
        return 0;
    return (dScEntry_c *)(void *)sc;
}
static int Coop_SameStep(const dScEntry_c::StepProc *a, const dScEntry_c::StepProc *b) {
    return ((const u32 *)(const void *)a)[0] == ((const u32 *)(const void *)b)[0] &&
           ((const u32 *)(const void *)a)[1] == ((const u32 *)(const void *)b)[1];
}
/* ...on its "YOU ARE" step. */
static dScEntry_c *Coop_IntroScene(void) {
    dScEntry_c *s = Coop_EntryScene();
    if (s == 0 || !Coop_SameStep(&s->m_behavior_step, &entry_player_select_intro_steps.m_behavior_slot))
        return 0;
    return s;
}
/* Coop_LobbyLink's START block, in place of start_scene_fade(6) (same
   arguments): "YOU ARE" now if the delay above has not put it up yet; with
   no live lobby, the old replay. */
extern "C" void Coop_IntroInPlace(u32 scene, u32 param, u16 color) {
    dScEntry_c *s = Coop_EntryScene();
    if (s == 0) {
        dScene_c::start_scene_fade(scene, param, color);
        return;
    }
    if (Coop_IntroScene() == 0)
        s->set_steps(&entry_player_select_intro_steps);
}
/* s_entry_graph_callback's slot 1 (run_graph_callback1, after the scenes' Behavior and
   Render, before the OAM flush): the head, the star select's four 64x64
   8-bit sprites (OAM::g_player_select_mario; the four share the sheet, so one
   order fits all three), centred on the Yoshi head's panel. The base
   graph_callback1 just returns 1. (code, not a table) */
static int Coop_IntroGc1(void *self) {
    OamEntry l[4];
    (void)self;
    if (sIntroFace == 0 || Coop_IntroScene() == 0)
        return 1;
    l[0].attr0 = 8424; l[0].attr1 = 49624; l[0].attr2 = 576; l[0].attr3 = 0;
    l[1].attr0 = 8424; l[1].attr1 = 49640; l[1].attr2 = 580; l[1].attr3 = 0;
    l[2].attr0 = 8408; l[2].attr1 = 49624; l[2].attr2 = 512; l[2].attr3 = 0;
    l[3].attr0 = 8408; l[3].attr1 = 49640; l[3].attr2 = 516; l[3].attr3 = 65535;
    g_oam::render(true, l, 124, 128, -1, -1, 4096, 4096, 0, -1);
    return 1;
}
static void Coop_EntryVoice(dScEntry_c *s); /* (the end of this file) */
/* Coop_TickBody, every frame (the link step, after the frame's vblank). */
#include "nitro/gx/gx_vram_load.h"
/* The star select's face (dScStarSel_c, scene 4): init_resources puts
   d_2d_player_select_yoshi_8bit_ncl (0x249, 256 colours) in sub OBJ ext
   palette slot 0, once. A red, blue or yellow Yoshi (colour aid 1-3) gets it
   again with its greens in its colour (Coop_ColOf), once per scene, under
   its fade-in. */
static u32 sStarSelUid;
static void Coop_StarSelFace(void) {
    fBase_c *sc = g_current_scene;
    u16 *q;
    int i, k = Coop_ColorAid(0) & 3;
    if (sc == 0 || sc->actor_id_value != 4 || sc->alive_state != 1 || sc->unique_id == sStarSelUid)
        return;
    sStarSelUid = sc->unique_id;
    if (!Coop_IsActive() || k == 0 || (g_save_block.file.m_character & 3) != 3)
        return;
    q = (u16 *)load_file(585);
    if (q == 0)
        return;
    for (i = 0; i < 256; i++)
        q[i] = Coop_ColOf(q[i], k);
    DC_FlushRange(q, FX32_CONST(0.125)); /* the load is a DMA */
    GXS_BeginLoadOBJExtPltt();
    GXS_LoadOBJExtPltt(q, 0, 512);
    GXS_EndLoadOBJExtPltt();
    deallocate(q);
}
extern "C" void Coop_EntryFrame(void) {
    dScEntry_c *s = Coop_EntryScene();
    fBase_c *sc = g_current_scene;
    int c, i, k;
    Coop_StarSelFace();
    Coop_EntryVoice(s);
    if (s != 0 || sc == 0 || sc->actor_id_value != 6) /* (not on a dying ENTRY scene) */
        Coop_LobbyMario();
    if (s == 0)
        return;
    /* "Touch to start": "YOU ARE" instead of "One moment please..." (and of
       the solo start, which waits for link mode 0). While the delay step
       runs, its pending set; past it, at once. */
    if (s->m_pending_steps == &s_entry_session_start_steps || s->m_pending_steps == &s_entry_solo_start_steps) {
        if (Coop_SameStep(&s->m_behavior_step, &entry_delay_steps.m_behavior_slot))
            s->m_pending_steps = &entry_player_select_intro_steps;
        else if (Coop_SameStep(&s->m_behavior_step, &s->m_pending_steps->m_behavior_slot))
            s->set_steps(&entry_player_select_intro_steps);
    }
    if (Coop_IntroScene() == 0) {
        sIntroFace = 0;
        return;
    }
    /* Top: the local figure's hand-up under the arrow once every figure
       stands (what update_player_select_intro does on a child, and the host only
       25 frames into link mode 1: Coop_HostInIntro); repeats are no-ops. The
       step's own delay is held, so it never reaches its ready / go signal
       (the course select): Coop_IntroLink leaves first. */
    if (s->m_ent_obj != 0) {
        s->m_ent_obj->walk_players_to_slots();
        s->m_ent_obj->play_select_anim_when_idle(get_local_player_id());
    }
    if (s->m_step_delay < 60)
        s->m_step_delay = 60;
    /* Bottom */
    sIntroFace = 0;
    c = Coop_MyLobbyChar();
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
                    ((volatile u16 *)0x05000600)[i] = ((const u16 *)q)[i];
                *(volatile u32 *)0x04001000 &= ~0x80000000u; /* DISPCNT_SUB: no OBJ ext palettes */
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
    {   /* Draw it from the graph callback's slot 1: Coop_Tick runs after the
           OAM flush, and the next frame's OAM::reset would drop it. The vptr
           stays ours until ov075 is loaded again (its static init). */
        u32 **o = (u32 **)(void *)&s_entry_graph_callback;
        if (*o != &sEntryGcVt[2]) {
            for (i = 0; i < 6; i++)
                sEntryGcVt[i] = (*o)[i - 2];
            sEntryGcVt[3] = (u32)&Coop_IntroGc1;
            *o = &sEntryGcVt[2];
        }
    }
    sIntroFace = (u8)(c + 1);
}

/* The co-op lobby's link step (link_step case 3, in place of
   Coop_LobbyLink, which it runs first).
   Arrival: the second figure walks in on both consoles at about the same
   time. Coop_LobbyLink posts the player count (g_link_posted_player_count, which session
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
   Coop_LobbyLink just put in g_download_play_profiles[0], is drawn over it in the same
   frame (under the scene's fade-in), then again whenever it changes. */
#include "nitro/mb/mb_internal_views.h"
#include "engine/file/archive_table.h"
extern "C" u8 g_link_posted_player_count;
extern "C" u8 g_session_player_count; /* the seated player count */
extern "C" MBUserInfo g_download_play_profiles[4];
extern dScEntry_c::VsStepSet s_entry_recruit_steps; /* recruit ("Touch to start") */
#define COOP_JOIN_HOLD 30
static dScEntry_c *sJoinScene;
static void Coop_JoinForget(void) { sJoinScene = 0; } /* (a quit: the next lobby is new, wherever it is) */
static u8 sJoinT, sJoinOk, sStartGate, sHostGone, sFriendsIn;
extern "C" void Coop_LobbyFriends(int on); /* (coop_error.cpp) */
static u16 sJoinWait; /* host: frames the guest is linked (a fallback: 10 s) */
static u8 sJoinTa[COOP_MAX_PLAYERS], sJoinOka[COOP_MAX_PLAYERS]; /* host: each guest's (by aid) */
static u16 sJoinWaita[COOP_MAX_PLAYERS];
static u32 sSlot0Sum;
extern "C" char _ZN10dScEntry_c14update_recruitEv[]; /* (ov075) */
/* Actors' numbers (unique_id, one up per actor made from 1 at boot) high
   above any plain value: the transfer tells a number from a timer, a
   counter or a coordinate only by its value (Coop_WxIsUid), and 100-300
   is a Grindel's frame counter as much as an actor's number. Coop only
   (the lobby, the session step): numbers are only compared, never shown. */
#define COOP_UID_BASE 0x3c000000u
static void Coop_UidBase(void) {
    if (fBase_c::m_root_unique_id < COOP_UID_BASE)
        fBase_c::m_root_unique_id = COOP_UID_BASE;
}
extern "C" int Coop_HostFileWait(void *scene);
extern "C" void Coop_LobbyLinkX(void) {
    dScEntry_c *s;
    const CoopPlayerState *ps;
    int i, hold, block;
    Coop_UidBase();
    if (Coop_HostFileWait(Coop_EntryScene())) /* a late guest: the host's file first (coop_save.cpp) */
        ((CoopRuntime *)g_mb_segment_buffer)->goDelay = 0;
    Coop_LobbyLink();
    s = Coop_EntryScene();
    if (s != sJoinScene) { /* a new lobby (or none) */
        sJoinScene = s;
        sJoinT = 0;
        sJoinWait = 0;
        sJoinOk = 0;
        sStartGate = 0;
        sHostGone = 0;
        sFriendsIn = 0;
        sSlot0Sum = 0;
        for (i = 0; i < COOP_MAX_PLAYERS; i++)
            sJoinTa[i] = sJoinOka[i] = 0, sJoinWaita[i] = 0;
    }
    if (s != 0) { /* update_recruit's `player_count < 4` (cmp r4, #4): a full lobby (4) skipped
                     "Touch to start" and left at once. In co-op it waits for the host's
                     touch at 4 too (#5); retail's again outside co-op (ov075 reloads it anyway) */
        volatile u32 *w = (volatile u32 *)(void *)(_ZN10dScEntry_c14update_recruitEv + 116);
        u32 want = Coop_IsActive() ? 0xe3540005u : 0xe3540004u;
        if ((*w & ~1u) == 0xe3540004u && *w != want) {
            *w = want;
            DC_FlushRange((const void *)w, 4);
            IC_InvalidateRange((void *)w, 4);
        }
    }
    if (s != 0 && !Coop_IsActive())
        Coop_LobbyFriends(0); /* (versus mode: the game's "WAITING FOR OPPONENTS...") */
    if (s == 0 || !Coop_IsActive())
        return;
    /* "WAITING FOR FRIENDS..." (coop_error.cpp), once a lobby, at its first
       recruit step (its sheets loaded by then) */
    if (!sFriendsIn && Coop_SameStep(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot)) {
        sFriendsIn = 1;
        Coop_LobbyFriends(1);
    }
    /* Arrival: each guest (by aid; the seats go in aid order) */
    if (Coop_IsHost()) {
        int seats = 1, mask = COOP_RT->connectedMask, a;
        hold = 0;
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            ps = Coop_GetPeerState(a);
            if (!(mask & (1 << a)) || !Coop_PeerLinked() || ps == 0) {
                sJoinTa[a] = 0; /* nobody joined there, or gone */
                sJoinWaita[a] = 0;
                sJoinOka[a] = 0;
                continue;
            }
            if (!sJoinOka[a]) {
                if ((ps->flags >> 4) == 1 && !(ps->flags & COOP_FLAG_IN_STAGE) && ++sJoinTa[a] >= COOP_JOIN_HOLD)
                    sJoinOka[a] = 1;
                if (++sJoinWaita[a] >= 600) /* its phase never came: let it in anyway */
                    sJoinOka[a] = 1;
            }
            if (!sJoinOka[a])
                hold = 1; /* (the seats before it stay: its own and the ones after wait) */
            else if (!hold)
                seats++;
        }
        sJoinOk = !hold;
        if (hold && g_link_posted_player_count > seats)
            g_link_posted_player_count = (u8)seats;
    } else {
        /* The host gone (issue #9): it went back to its title (its radio
           down) or lost the link. Its slot went to this console (the slots
           are packed from connectedMask) and the guest, whose lobby takes no
           keys, stayed there for good. Now the error screen (coop_error.cpp,
           CONNECTION LOST), as from a level (Coop_LinkLost): at once when the
           link to it is down (connectedMask 0, wireless_session.cpp
           Coop_OnConnect: the lobby's list was packed again without it, this
           console's name twice and the host's player gone, for the 120 frames
           this waited), after 120 frames of a link up but silent. Log 261:
           the mask, the link state, rxAge. */
        if (!Coop_LobbyGo() && !(Coop_PeerLinked() && (COOP_RT->connectedMask & 1))) {
            if (++sHostGone >= (COOP_RT->connectedMask & 1 ? COOP_HOST_GONE_SILENT : COOP_HOST_GONE_DOWN)) {
                const CoopRuntime *rt = COOP_RT;
                sHostGone = 0;
                Coop_Log(261, rt->connectedMask, rt->wmState, rt->rxAge);
                Coop_ErrorHostLost(); /* (coop_error.cpp: the error screen, for good) */
                return;
            }
        } else {
            sHostGone = 0;
        }
        if (!sJoinOk && (Coop_LobbyGo() || ++sJoinT >= COOP_JOIN_HOLD))
            sJoinOk = 1;
        hold = !sJoinOk;
        if (hold && g_link_posted_player_count > 1)
            g_link_posted_player_count = 1;
    }
    if (s->m_ent_obj == 0 || !Coop_SameStep(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot)) {
        sStartGate = 0;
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
        sStartGate = 1;
    else if (sStartGate && !(g_local_input_record.keys & 0x0c) && !g_local_input_record.touch.touch)
        sStartGate = 0;
    if (sStartGate)
        for (i = 0; i < 4; i++) {
            g_player_input_records[i].keys &= ~0x0c;
            g_player_input_records[i].touch.touch = 0;
        }
    /* The guest's slot 0: the host's name */
    if (!Coop_IsHost() && !Coop_LobbyGo()) {
        MBUserInfo *u = &g_download_play_profiles[0];
        ps = Coop_GetPeerState(0);
        if (ps != 0 && ps->magic != 0 && u->nameLength >= 1 && u->nameLength <= 10 &&
            u->nameLength == ps->eventParam) {
            u32 sum = u->nameLength;
            for (i = 0; i < 10; i++)
                sum = sum * 31 + u->name[i];
            if (sum != sSlot0Sum) {
                sSlot0Sum = sum;
                DialogMessage::draw_player_name_vs(0, 0, 0);
            }
        }
    }
}
