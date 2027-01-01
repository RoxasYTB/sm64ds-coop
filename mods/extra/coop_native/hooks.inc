/* coop_native.cpp's part: star counts, boss hooks, the YOU ARE voice, LOADING GAME DATA. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* count_stars: the save's star bits counted, course 0..0x1d, bit 0..7 (retail
   asks is_star_collected 240 times; the HUD counts every frame) */
extern "C" char _Z11count_starsv[];
extern unsigned char g_course_star_bits[];
extern "C" u8 coop_number_stars(void) {
    static const u8 s_nibble[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
    u32 count = 0;
    int c;
    for (c = 0; c < 30; c++) {
        u32 b = g_course_star_bits[c];
        count += s_nibble[b & 15] + s_nibble[b >> 4];
    }
    return (u8)count;
}
/* each player's lost cap (cap_loss.inc): the save file's cap functions (arm9) and
   three of the player's (ov002, loaded in every stage) */
extern "C" char _ZN9SaveImage19has_player_lost_capEv[], _ZN9SaveImage15player_lose_capEv[], _Z17player_regain_capv[];
extern "C" char is_cap_held_by_toad[], _Z20set_cap_held_by_toadv[], _Z22clear_cap_held_by_toadv[];
extern "C" char _ZN7daPly_c10has_no_capEv[], _ZN7daPly_c17is_collecting_capEv[], _ZN7daPly_c11take_damageEii[];
/* the player's three (ov002): that overlay is loaded again after coop_cap_hook_in
   put them in (its code over theirs), so they go in again each stage frame
   (coop_hook leaves a hook in place). Without them the minimap and the icons
   asked has_no_cap through has_player_lost_cap, of no player of theirs: the
   last actor's, so a capless player's bit made every icon capless. */
static void coop_cap_player_hooks(void) {
    coop_hook(_ZN7daPly_c10has_no_capEv, (void *)&coop_has_no_cap, 0);
    coop_hook(_ZN7daPly_c17is_collecting_capEv, (void *)&coop_is_collecting_cap, 0);
    coop_hook(_ZN7daPly_c11take_damageEii, (void *)&coop_take_damage, s_take_damage_t);
#if COOP_NOLS
    coop_g7a_hooks(); /* the effect functions do nothing on a puppet (coop_world/w_g7a.inc) */
#endif
}
static void coop_cap_hooks(void) {
    coop_hook(_ZN9SaveImage19has_player_lost_capEv, (void *)&coop_cap_has_lost, 0);
    coop_hook(_ZN9SaveImage15player_lose_capEv, (void *)&coop_cap_lose, 0);
    coop_hook(_Z17player_regain_capv, (void *)&coop_cap_regain, 0);
    coop_hook(is_cap_held_by_toad, (void *)&coop_cap_toad_has, 0);
    coop_hook(_Z20set_cap_held_by_toadv, (void *)&coop_cap_toad_set, 0);
    coop_hook(_Z22clear_cap_held_by_toadv, (void *)&coop_cap_toad_clear, 0);
    coop_cap_player_hooks();
}
/* The three wave archives every single-player group has (groups 2 to 42 but 39, the minigames': sound_data.sdat),
   231 KB, were freed and read again at each scene's group (from a flashcard's SD, a long part of a level's load).
   Kept: read once above the resident group, the heap's "after the base group" level moved over them. A group
   without them (the intro's logo, the minigames, VS) gets the heap back to the real base first: their room is its.
   48 and over (voices, power-up music: above the stage's group) pass through. */
extern "C" char _Z16load_sound_groupPvP7SndHeap[];
extern int s_heap_state_after_base_group;
static u32 s_load_group_t[4];
static s16 s_base_level; /* the real base's level while they are kept, else 0 */
static int coop_load_group(u32 g, struct SndHeap *h) {
    int (*volatile fn)(u32, struct SndHeap *) = (int (*)(u32, struct SndHeap *))(void *)s_load_group_t;
    int kept = g - 2 <= 40 && g != 39;
    if (g - 1 < 47 && s_heap_state_after_base_group > 0 && kept != (s_base_level != 0)) {
        if (kept) {
            s_base_level = (s16)s_heap_state_after_base_group;
            NNS_SndArcLoadWaveArc(49, h); /* NCS_WAVE_BGM_RESIDENT, _SE_ACTOBJ, _SE_OBJECT */
            NNS_SndArcLoadWaveArc(7, h);
            NNS_SndArcLoadWaveArc(6, h);
            s_heap_state_after_base_group = NNS_SndHeapSaveState(h);
        } else {
            NNS_SndHeapLoadState(h, s_heap_state_after_base_group = s_base_level);
            s_base_level = 0;
        }
    }
    return fn(g, h);
}
/* The ROM's file table: each file opened read its 8-byte entry, a 512-byte page of the cartridge (a jump on a
   flashcard's SD there, then back for the file: half the jumps of a level's load). Its last page is kept here. */
#include "nitro/fs/fs_internal_views.h"
extern "C" FSArchive g_fs_rom_archive;
extern "C" void CARDi_ReadRom(u32 dma, const void *src, void *dst, u32 len, void (*cb)(void *), void *arg, int async);
static u32 s_fat_page[128];
static u32 s_fat_at; /* the page's ROM offset, 0: none */
static int coop_fat_read(FSArchive *a, void *dst, u32 src, u32 len) {
    u32 at = src & ~511;
    if (src - at + len > 512)
        return a->read_func(a, dst, src, len);
    if (at != s_fat_at) {
        CARDi_ReadRom(~0u, (const void *)at, s_fat_page, 512, 0, 0, 0);
        s_fat_at = at;
    }
    MI_CpuCopy8((const u8 *)s_fat_page + (src - at), dst, len);
    return 0; /* FS_RESULT_SUCCESS: done, nothing to wait for */
}
static void coop_boss_hooks(void) {
    if (g_fs_rom_archive.table_func == g_fs_rom_archive.read_func) /* (not a table in RAM) */
        g_fs_rom_archive.table_func = coop_fat_read;
    coop_hook(_Z16load_sound_groupPvP7SndHeap, (void *)&coop_load_group, s_load_group_t);
    coop_hook(_Z11count_starsv, (void *)&coop_number_stars, 0);
    coop_race_hooks(); /* the slide's timer (race_timer.inc) */
    coop_cap_hooks(); /* each player's lost cap (cap_loss.inc) */
    coop_hook(_ZN10ParticleFx11Coordinator10add_systemEiR6FxVec3, (void *)&coop_add_system, s_add_system_t);
    coop_hook(_ZN8dActor_c14closest_playerEv, (void *)&coop_closest_player, 0);
    coop_hook(_ZN8dActor_c16dist_to_c_playerEv, (void *)&coop_dist_to_c, 0);
    coop_hook(_ZN8dActor_c25closest_non_vanish_playerEv, (void *)&coop_closest_non_vanish, 0);
    coop_hook((void *)&camera_ease_out_toward, (void *)&coop_camera_ease, s_camera_ease_t);
    coop_hook((void *)&dCc_c::process, (void *)&coop_collision_process_a, 0); /* (one word: an ARM way in) */
    coop_hook((void *)&dExtShadowModel_c::render_all, (void *)&coop_shadow_render_all, 0);
    coop_hook(_ZN8dActor_c22drop_shadow_rad_heightER17dExtShadowModel_cR6Mat4x3iih, (void *)&coop_drop_shadow_rh, 0);
    coop_hook(_ZN8dActor_c21drop_shadow_scale_xyzER17dExtShadowModel_cR6Mat4x3iiih, (void *)&coop_drop_shadow_xyz, 0);
#if COOP_PERF
    coop_hook(_ZN9FManagerC9main_loopEv, (void *)&coop_perf_main_loop, 0);
#endif
}
extern "C" void coop_actor_hooks(void); /* coop_actors.cpp: its hooks, each frame */
#if COOP_OPT_HOOK_B && COOP_LOG
static u32 s_hook_b_ab; /* (the A/B bit coop_boss_hooks last ran with) */
#endif
static void coop_cap_hook_in(void) {
    fBase_c *sc = (fBase_c *)g_current_scene;
    volatile u32 *f = (volatile u32 *)(void *)&cap_icon_mgr_update;
    coop_actor_hooks();
    coop_load_file_hook();
#if COOP_OPT_HOOK_B && COOP_LOG
    if (f[0] == COOP_ARM_LDR_PC_NEXT && (g_coop_perf_ab & COOP_AB_HOOK_B) != s_hook_b_ab) {
        s_hook_b_ab = g_coop_perf_ab & COOP_AB_HOOK_B; /* (lab, cmd 5: in a stage, b or ldr pc again as that bit says) */
        coop_boss_hooks();
        return;
    }
#endif
    if (!coop_is_active() || sc == 0 || sc->actor_id_value != 3)
        return;
    if (f[0] == COOP_ARM_LDR_PC_NEXT) {
        coop_cap_player_hooks();
        return;
    }
    coop_log(85, (int)(u32)f, (int)f[0], (int)(u32)(void *)&coop_cap_tick); /* the hook goes in */
    f[0] = COOP_ARM_LDR_PC_NEXT;
    f[1] = (u32)(void *)&coop_cap_tick;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    coop_cap_enemy_hook();
#if COOP_OPT_HOOK_B && COOP_LOG
    s_hook_b_ab = g_coop_perf_ab & COOP_AB_HOOK_B;
#endif
    coop_boss_hooks();
    {   /* the stage's first frame ran the retail tick for our player alone:
           its own character's caps were set aside (state 2, never looked at
           again); looked at anew, the same way on both consoles */
        int i;
        for (i = 0; i < 3; i++)
            g_cap_icon_request_flags[i] &= ~3;
        s_cap_as = 255; /* (coop_cap_tick: a new level's lists) */
    }
}

/* "YOU ARE" in its figure's voice. enter_player_select_intro ends with
   sound_play_bank2_2_d(0x122): NCS_SE_BTL_YOU_ARE (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_VOICE_YOSSY), the only "YOU ARE" voice in the archive (VS mode
   has Yoshis only; no Mario/Luigi/Wario one, used or not). Instead: the
   voice a character says walking out of its door, NCS_SE_VO_AFTER_CHG
   (NCS_SEQARC_VOICE 0x21 + 0x40 * character: what coop_door_swing and the
   retail door play through play_char_voice; 2D here, play_char_voice2_d's
   play2_d(1, ...)), for this console's figure (the host's 0, the guest's 1)
   dressed as Mario, Luigi or Wario; a Yoshi keeps 0x122.
   Its clips need the character's two voice wave archives (NCS_WAVE_SE_VOICE_x
   and _x_MG; the banks are resident); the lobby's group (0x2b,
   NCS_GRP_VS_CASTLE) has Yoshi's only. They are loaded above it once per
   lobby, as soon as the figure's character is known (a frame's file read,
   during the lobby, not at "YOU ARE"); the main menu's group load (state
   s_heap_state_after_base_group) frees them. While they are in, 0x122 plays at volume 0 (its
   NNSSndSeqParam in the resident seqarc: bank u16, volume u8, ...), put back
   when the lobby is gone or the voice cannot play.
   The guest's arrow: coop_intro_link set g_link_local_player_id (get_local_player_id)
   back to 0 with the fade to the main menu, and dEntObj_c's Behavior puts
   the arrow over get_local_player_id()'s figure every frame (set_marker_position,
   while m_anim_active): it jumped onto the host's figure for the whole fade.
   Now it goes back to 0 the first frame the lobby is gone (cleanup_resources
   drops s_entry_graph_callback in the same call that lets the next scene spawn,
   which can only happen the frame after: the main menu's init, whose sound
   group load needs link_is_not_host() == 0, sees it 0). */
extern "C" u8 g_link_local_player_id;
static const u8 s_voice_wave_archive[3][2] = {{37, 41}, {39, 42}, {38, 43}};
static dScEntry_c *s_voice_scene;
extern "C" void *NNS_SndArcGetSeqArcParam(int kind, int id);
static u8 s_voice_tried, s_voice_said, s_voice_mute; /* s_voice_mute: 1 + 0x122's volume, 0 untouched */
static u8 s_aid_hold;
extern "C" void coop_white_hold_on(void); /* (coop_pace.cpp) */
extern "C" void coop_intro_aid(void) {
    coop_white_hold_on(); /* white from the lobby's fade out to the stage's fade in */
    if (coop_entry_scene() != 0)
        s_aid_hold = 1; /* coop_entry_voice, once the lobby is gone */
    else
        g_link_local_player_id = 0;
}
static void coop_entry_voice_up(dScEntry_c *s, u8 *prm); /* (ov075) */
static void coop_entry_voice(dScEntry_c *s) {
    u8 *prm = (u8 *)NNS_SndArcGetSeqArcParam(2, 290);
    if (s == 0) {
        if (s_voice_mute != 0 && prm != 0)
            prm[2] = (u8)(s_voice_mute - 1);
        s_voice_mute = 0;
        s_voice_scene = 0;
        if (s_aid_hold) {
            s_aid_hold = 0;
            g_link_local_player_id = 0;
        }
        return;
    }
    coop_entry_voice_up(s, prm);
}
/* the lobby's part (ov075: the ENTRY scene alive) */
#pragma section coop_rmui begin
static void coop_entry_voice_up(dScEntry_c *s, u8 *prm) {
    int c, i, ok;
    u32 n;
    if (s != s_voice_scene) {
        s_voice_scene = s;
        s_voice_tried = 0;
        s_voice_said = 0;
    }
    c = coop_my_lobby_char();
    ok = c >= 0 && c <= 2;
    if (ok && !s_voice_tried) {
        s_voice_tried = 1;
        for (i = 0; i < 2; i++) {
            int w;
            if ((n = coop_wave_archive_need(s_voice_wave_archive[c][i])) == 0 || n + 256 > NNS_SndHeapGetFreeSize(s_snd_heap))
                continue;
            w = watchdog_suspend(&g_watchdog); /* as load_sound_group loads a group */
            NNS_SndArcLoadWaveArc(s_voice_wave_archive[c][i], s_snd_heap);
            watchdog_reset_base(&g_watchdog);
            watchdog_set_suspended(&g_watchdog, w);
        }
    }
    ok = ok && coop_wave_archive_need(s_voice_wave_archive[c][0]) == 0 && coop_wave_archive_need(s_voice_wave_archive[c][1]) == 0;
    if (prm != 0) {
        if (ok && s_voice_mute == 0) {
            s_voice_mute = (u8)(prm[2] + 1);
            prm[2] = 0;
        } else if (!ok && s_voice_mute != 0) {
            prm[2] = (u8)(s_voice_mute - 1);
            s_voice_mute = 0;
        }
    }
    if (coop_intro_scene() != 0 && !s_voice_said) { /* its enter step ran this frame or the last */
        s_voice_said = 1;
        if (s_voice_mute != 0)
            Audio::play2_d(1, 33 + 64 * c);
    }
}
#pragma section coop_rmui end
/* (dead: the guest's "LOADING GAME DATA..." beep removed. dScMB_c is a Download Play child's boot
   only (dScene_c::prepare_to_spawn_boot), and since the rooms (1.3.8) no guest goes there: talks_bosses.inc) */
