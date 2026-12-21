/* coop_native.cpp's part: star counts, boss hooks, the YOU ARE voice, LOADING GAME DATA. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* count_stars: the save's star bits counted, course 0..0x1d, bit 0..7 (retail
   asks is_star_collected 240 times; the HUD counts every frame) */
extern "C" char _Z11count_starsv[];
extern unsigned char g_course_star_bits[];
extern "C" u8 Coop_NumStars(void) {
    static const u8 sNib[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
    u32 count = 0;
    int c;
    for (c = 0; c < 30; c++) {
        u32 b = g_course_star_bits[c];
        count += sNib[b & 15] + sNib[b >> 4];
    }
    return (u8)count;
}
static void Coop_BossHooks(void) {
    Coop_Hook(_Z11count_starsv, (void *)&Coop_NumStars, 0);
    Coop_Hook(_ZN10ParticleFx11Coordinator10add_systemEiR6FxVec3, (void *)&Coop_AddSystem, sAddSysT);
    Coop_Hook(_ZN8dActor_c14closest_playerEv, (void *)&Coop_ClosestPlayer, 0);
    Coop_Hook(_ZN8dActor_c16dist_to_c_playerEv, (void *)&Coop_DistToC, 0);
    Coop_Hook(_ZN8dActor_c25closest_non_vanish_playerEv, (void *)&Coop_ClosestNonVanish, 0);
    Coop_Hook((void *)&camera_ease_out_toward, (void *)&Coop_CamEase, sCamEaseT);
    Coop_Hook((void *)&dCc_c::process, (void *)&Coop_CcProcess, 0);
    Coop_Hook((void *)&dExtShadowModel_c::render_all, (void *)&Coop_ShadowRenderAll, 0);
    Coop_Hook(_ZN8dActor_c22drop_shadow_rad_heightER17dExtShadowModel_cR6Mat4x3iih, (void *)&Coop_DropShadowRH, 0);
    Coop_Hook(_ZN8dActor_c21drop_shadow_scale_xyzER17dExtShadowModel_cR6Mat4x3iiih, (void *)&Coop_DropShadowXYZ, 0);
#if COOP_PERF
    Coop_Hook(_ZN9FManagerC9main_loopEv, (void *)&Coop_PerfMainLoop, 0);
#endif
}
extern "C" void Coop_ActorHooks(void); /* coop_actors.cpp: its hooks, each frame */
#if COOP_OPT_HOOK_B && COOP_LOG
static u32 sHookBAb; /* (the A/B bit Coop_BossHooks last ran with) */
#endif
static void Coop_CapHookIn(void) {
    fBase_c *sc = (fBase_c *)g_current_scene;
    volatile u32 *f = (volatile u32 *)(void *)&cap_icon_mgr_update;
    Coop_ActorHooks();
    Coop_LoadFileHook();
#if COOP_OPT_HOOK_B && COOP_LOG
    if (f[0] == 0xe51ff004u && (gCoopPerfAB & 0x400000) != sHookBAb) {
        sHookBAb = gCoopPerfAB & 0x400000; /* (lab, cmd 5: in a stage, b or ldr pc again as that bit says) */
        Coop_BossHooks();
        return;
    }
#endif
    if (!Coop_IsActive() || sc == 0 || sc->actor_id_value != 3 || f[0] == 0xe51ff004u)
        return;
    Coop_Log(85, (int)(u32)f, (int)f[0], (int)(u32)(void *)&Coop_CapTick); /* the hook goes in */
    f[0] = 0xe51ff004u;
    f[1] = (u32)(void *)&Coop_CapTick;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    Coop_CapEnemyHook();
#if COOP_OPT_HOOK_B && COOP_LOG
    sHookBAb = gCoopPerfAB & 0x400000;
#endif
    Coop_BossHooks();
    {   /* the stage's first frame ran the retail tick for our player alone:
           its own character's caps were set aside (state 2, never looked at
           again); looked at anew, the same way on both consoles */
        int i;
        for (i = 0; i < 3; i++)
            g_cap_icon_request_flags[i] &= ~3;
        sCapAs = 255; /* (Coop_CapTick: a new level's lists) */
    }
}

/* "YOU ARE" in its figure's voice. enter_player_select_intro ends with
   sound_play_bank2_2_d(0x122): NCS_SE_BTL_YOU_ARE (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_VOICE_YOSSY), the only "YOU ARE" voice in the archive (VS mode
   has Yoshis only; no Mario/Luigi/Wario one, used or not). Instead: the
   voice a character says walking out of its door, NCS_SE_VO_AFTER_CHG
   (NCS_SEQARC_VOICE 0x21 + 0x40 * character: what Coop_DoorSwing and the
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
   The guest's arrow: Coop_IntroLink set g_link_local_player_id (get_local_player_id)
   back to 0 with the fade to the main menu, and dEntObj_c's Behavior puts
   the arrow over get_local_player_id()'s figure every frame (set_marker_position,
   while m_anim_active): it jumped onto the host's figure for the whole fade.
   Now it goes back to 0 the first frame the lobby is gone (cleanup_resources
   drops s_entry_graph_callback in the same call that lets the next scene spawn,
   which can only happen the frame after: the main menu's init, whose sound
   group load needs link_is_not_host() == 0, sees it 0). */
extern "C" u8 g_link_local_player_id;
static const u8 sVoiceWar[3][2] = {{37, 41}, {39, 42}, {38, 43}};
static dScEntry_c *sVoiceScene;
extern "C" void *NNS_SndArcGetSeqArcParam(int kind, int id);
static u8 sVoiceTried, sVoiceSaid, sVoiceMute; /* sVoiceMute: 1 + 0x122's volume, 0 untouched */
static u8 sAidHold;
extern "C" void Coop_IntroAid(void) {
    if (Coop_EntryScene() != 0)
        sAidHold = 1; /* Coop_EntryVoice, once the lobby is gone */
    else
        g_link_local_player_id = 0;
}
static void Coop_MbBeep(void); /* (the end of this file) */
static void Coop_EntryVoice(dScEntry_c *s) {
    u8 *prm = (u8 *)NNS_SndArcGetSeqArcParam(2, 290);
    int c, i, ok;
    u32 n;
    Coop_MbBeep();
    if (s == 0) {
        if (sVoiceMute != 0 && prm != 0)
            prm[2] = (u8)(sVoiceMute - 1);
        sVoiceMute = 0;
        sVoiceScene = 0;
        if (sAidHold) {
            sAidHold = 0;
            g_link_local_player_id = 0;
        }
        return;
    }
    if (s != sVoiceScene) {
        sVoiceScene = s;
        sVoiceTried = 0;
        sVoiceSaid = 0;
    }
    c = Coop_MyLobbyChar();
    ok = c >= 0 && c <= 2;
    if (ok && !sVoiceTried) {
        sVoiceTried = 1;
        for (i = 0; i < 2; i++) {
            int w;
            if ((n = Coop_WarNeed(sVoiceWar[c][i])) == 0 || n + 256 > NNS_SndHeapGetFreeSize(s_snd_heap))
                continue;
            w = watchdog_suspend(&g_watchdog); /* as load_sound_group loads a group */
            NNS_SndArcLoadWaveArc(sVoiceWar[c][i], s_snd_heap);
            watchdog_reset_base(&g_watchdog);
            watchdog_set_suspended(&g_watchdog, w);
        }
    }
    ok = ok && Coop_WarNeed(sVoiceWar[c][0]) == 0 && Coop_WarNeed(sVoiceWar[c][1]) == 0;
    if (prm != 0) {
        if (ok && sVoiceMute == 0) {
            sVoiceMute = (u8)(prm[2] + 1);
            prm[2] = 0;
        } else if (!ok && sVoiceMute != 0) {
            prm[2] = (u8)(sVoiceMute - 1);
            sVoiceMute = 0;
        }
    }
    if (Coop_IntroScene() != 0 && !sVoiceSaid) { /* its enter step ran this frame or the last */
        sVoiceSaid = 1;
        if (sVoiceMute != 0)
            Audio::play2_d(1, 33 + 64 * c);
    }
}

/* The guest's "LOADING GAME DATA..." (dScMB_c, scene 0x168, link mode 2:
   Coop_GuestWaitLink) with the lobby's waiting beep. dScMB_c plays no loop of
   its own (only 0x11f, NCS_SE_BTL_FINISH_DOWNLOAD, with its fade to the
   lobby); the beep is dScEntry_c::update_recruit's: sound_play_if_not_active(h,
   2, 0x11c) every frame, NCS_SE_BTL_CONNECTING (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_SYSTEM on NCS_WAVE_RESIDENT: all in the static group, so no
   group to load, and no music). The sound registry (g_sound_registry) keeps
   a sound only while it is asked for again before each frame's sweep
   (sound_update, snd_reg_table_sweep), so asking every frame here loops it, and
   it stops once the guest leaves link mode 2 for the lobby (Coop_GuestWaitLink
   drops to 0 as the scene starts its fade and chime) or the scene is gone
   (dScene_c::before_cleanup_resources clears the registry). */
int sound_play_if_not_active(int handle, int bank, int id, short arg);
extern "C" int link_get_mode(void); /* the link mode */
static int sMbBeep;
static void Coop_MbBeep(void) {
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != PROFILE_MULTIBOOT || link_get_mode() != 2 || !Coop_IsActive() || Coop_IsHost()) {
        sMbBeep = 0;
        return;
    }
    sMbBeep = sound_play_if_not_active(sMbBeep, 2, 284, 0);
}
