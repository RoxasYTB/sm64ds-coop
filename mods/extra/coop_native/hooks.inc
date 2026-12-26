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
    coop_g7a_hooks(); /* the effect functions do nothing on a puppet (G7a: coop_world/w_g7a.inc) */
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
static void coop_boss_hooks(void) {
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
static void coop_loading_scene_beep(void); /* (the end of this file) */
static void coop_entry_voice_up(dScEntry_c *s, u8 *prm); /* (ov075) */
static void coop_entry_voice(dScEntry_c *s) {
    u8 *prm = (u8 *)NNS_SndArcGetSeqArcParam(2, 290);
    coop_loading_scene_beep();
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

/* The guest's "LOADING GAME DATA..." (dScMB_c, scene 0x168, link mode 2:
   coop_guest_wait_link) with the lobby's waiting beep. dScMB_c plays no loop of
   its own (only 0x11f, NCS_SE_BTL_FINISH_DOWNLOAD, with its fade to the
   lobby); the beep is dScEntry_c::update_recruit's: sound_play_if_not_active(h,
   2, 0x11c) every frame, NCS_SE_BTL_CONNECTING (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_SYSTEM on NCS_WAVE_RESIDENT: all in the static group, so no
   group to load, and no music). The sound registry (g_sound_registry) keeps
   a sound only while it is asked for again before each frame's sweep
   (sound_update, snd_reg_table_sweep), so asking every frame here loops it, and
   it stops once the guest leaves link mode 2 for the lobby (coop_guest_wait_link
   drops to 0 as the scene starts its fade and chime) or the scene is gone
   (dScene_c::before_cleanup_resources clears the registry). */
int sound_play_if_not_active(int handle, int bank, int id, short arg);
extern "C" int link_get_mode(void); /* the link mode */
static int s_loading_scene_beep;
static void coop_loading_scene_beep(void) {
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != PROFILE_MULTIBOOT || link_get_mode() != 2 || !coop_is_active() || coop_is_host()) {
        s_loading_scene_beep = 0;
        return;
    }
    s_loading_scene_beep = sound_play_if_not_active(s_loading_scene_beep, 2, 284, 0);
}
