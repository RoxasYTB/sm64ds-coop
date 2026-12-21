/* coop_native.cpp's part: the other player's voice, the save, the main menu. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- the other player's voice (log 84) ----
   A character's voice clips (NCS_SEQARC_VOICE, one sound player each) need
   its two wave archives in the sound heap, NCS_WAVE_SE_VOICE_x and _x_MG
   (group 0x30 + character; the banks are resident): with one missing the
   clip does not start (snd_arc_player_start_seq_arc). play_character_sound loads this
   console's player's only (sound_load_voice_group: heap back to level s_heap_state_before_voices,
   the group, level s_heap_state_after_voices), so the other's voice was silent unless
   it was the same character. In a session ours is loaded, then the other's
   archives above it, _MG first (alone, its "_M" bank's clips play: the
   jumps, big hurts, falls), each only while the sound heap keeps room for
   the largest character music group, which sound_load_group_above_voices loads later above
   level s_heap_state_after_voices: that level is moved over them, so those loads keep
   them. Same character: nothing to add (one sound player: one clip at a
   time). The biggest level groups (NCS_GRP_CASTLE, _SAMUI, _CHIBIDEKA,
   _EX_MARIO) leave room for the _MG one alone with most pairs. */
#include "engine/watchdog/hang_detector.h"
struct SndHeap;
extern struct SndHeap *s_snd_heap;
extern int s_heap_state_after_voices;
extern u8 s_player_voice_group;
void sound_load_voice_group(void *g);
extern "C" {
int link_is_not_host(void);
int NNS_SndArcLoadWaveArc(u32 id, struct SndHeap *heap); /* a wave archive by id, once */
s32 NNS_SndHeapSaveState(struct SndHeap *heap);
void NNS_SndHeapLoadState(struct SndHeap *heap, int level);
u32 NNS_SndHeapGetFreeSize(struct SndHeap *heap);
void *NNS_SndArcGetGroupInfo(int id);      /* u32 count, then {u8 kind (2: wave archive), 3 u8, u32 id} */
void *NNS_SndArcGetWaveArcInfo(int id);    /* u32 sound_file_id */
void *NNS_SndArcGetFileAddress(u32 sound_file_id);
int NNS_SndArcGetFileSize(u32 sound_file_id);
}
/* The sound heap a wave archive still takes (NNSi_SndArcLoadFile's block), 0 once in. */
static u32 Coop_WarNeed(u32 id) {
    const u32 *w = (const u32 *)NNS_SndArcGetWaveArcInfo((int)id);
    if (w == 0)
        return 0x100000;
    if (NNS_SndArcGetFileAddress(*w) != 0)
        return 0;
    return (((u32)NNS_SndArcGetFileSize(*w) + 63) & ~0x1fu) + 32;
}
static u32 Coop_GroupNeed(int g) {
    const u32 *l = (const u32 *)NNS_SndArcGetGroupInfo(g);
    u32 i, n = 0;
    if (l != 0)
        for (i = 0; i < l[0]; i++)
            if ((l[1 + i * 2] & U8_MAX) == 2)
                n += Coop_WarNeed(l[2 + i * 2]);
    return n;
}
/* The heap level sound_load_voice_group left right above our group (its
   s_heap_state_after_voices, before the other's voice went on it) and that group:
   while ours is still in, the other's voice is swapped above it alone. */
static s16 sVoLvl = -1;
static u8 sVoG;
static u32 sVoTry; /* the last read's (voices wanted, heap state, sVoLvl): a voice that only partly fits is not read again for the same ones */
static u32 Coop_VoKey(const int *pcs, int np) {
    u32 m = 0;
    int j;
    for (j = 0; j < np; j++)
        m |= 1u << pcs[j];
    return m | (u32)(u16)s_heap_state_after_voices << 8 | (u32)(u16)sVoLvl << 20 | 0x80000000u;
}
/* The other's character (m_character & 3) for its voice: its player, else
   its last state (a level load, before it is spawned); -1: none. */
static int Coop_VoPeer(void) {
    daPly_c *me = g_players[0], *o = g_players[1];
    const CoopPlayerState *ps;
    if (o != 0 && o != me)
        return o->m_character & 3;
    ps = Coop_GetPeerState(Coop_IsHost() ? 1 : 0);
    if (!Coop_PeerLinked() || ps == 0 || ps->magic == 0)
        return -1;
    return ps->hatCharacter & 3;
}
/* The other characters whose voices go above ours (group g), each once:
   the 2-player mode's one (Coop_VoPeer), the 4-player mode's session players
   in slot order (none out of a session). Their count. */
static int Coop_VoPeers(int *pcs, int g) {
    int s, n = 0, j, c;
    if (!sFour) {
        c = Coop_VoPeer();
        if (c >= 0 && 48 + c != g)
            pcs[n++] = c;
        return n;
    }
    if (!Coop_NativeRunning()) {
        /* no session (the level load's call): every linked console's
           character, as the 2-player mode has its one, so a meeting finds
           their voices in. Read at the meeting instead (Coop_VoiceSync) the
           archives cost a 4-player arrival 70-115 % of a frame (log 202) */
        const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
        int a;
        if (rt == 0 || !Coop_PeerLinked())
            return 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            const CoopPlayerState *ps;
            if (a == rt->localAid || !((rt->connectedMask >> a) & 1) || (ps = Coop_GetPeerState(a)) == 0 ||
                ps->magic == 0 || 48 + (c = ps->hatCharacter & 3) == g)
                continue;
            for (j = 0; j < n && pcs[j] != c; j++)
                ;
            if (j == n)
                pcs[n++] = c;
        }
        return n;
    }
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        daPly_c *q = Coop_SesPly(s);
        if (q == 0 || q == g_players[0] || 48 + (c = q->m_character & 3) == g)
            continue;
        for (j = 0; j < n && pcs[j] != c; j++)
            ;
        if (j == n)
            pcs[n++] = c;
    }
    return n;
}
/* daPly_c::play_character_sound's sound_load_voice_group (any player's: set_real_character).
   In the co-op: always ours, read again only when it is not in (a level
   load, our own character change); then the other's voice when missing.
   The level load's call (player 0's init_resources) loads the other's too,
   behind the loading screen, so a meeting finds it in (Coop_VoiceSync). */
void Coop_VoiceGroup(void *g) {
    daPly_c *me = g_players[0];
    const u32 *l;
    u32 res = 0, n;
    int i, k = 0, s, og = 0, full = 0, pcs[3], np, j;
    int co = Coop_IsActive() && Coop_Native();
#if COOP_PERF
    u32 vt0 = (u32)OS_GetTick();
#define COOP_VO_T(w) Coop_Log(35, sNs.F, (w), (int)(((u32)OS_GetTick() - vt0) / 52)) /* (tenths of ms) */
#else
#define COOP_VO_T(w) ((void)0)
#endif
    if (co && me != 0)
        g = (void *)(48 + (me->m_character & 3)); /* s_character_sound_groups: always ours */
    if (co && link_is_not_host() == 0 && sVoLvl > 0 && sVoG == (u8)(int)g && s_player_voice_group == sVoG &&
        s_heap_state_after_voices >= sVoLvl && Coop_GroupNeed((int)g) == 0) {
        np = Coop_VoPeers(pcs, (int)g);
        for (j = 0; j < np && Coop_GroupNeed(48 + pcs[j]) == 0; j++)
            ;
        if (j == np || sVoTry == Coop_VoKey(pcs, np))
            return; /* all in (or read already for the same voices, as far as it fit): nothing read, the music above kept */
        NNS_SndHeapLoadState(s_snd_heap, sVoLvl); /* the other's old voice and the music only */
        s_heap_state_after_voices = sVoLvl;
    } else {
        sound_load_voice_group(g);
        sVoTry = 0;
        sVoLvl = (s16)s_heap_state_after_voices;
        sVoG = (u8)(int)g;
        full = 1;
        if (!co || link_is_not_host() != 0 || s_player_voice_group != sVoG)
            return;
        np = Coop_VoPeers(pcs, (int)g);
        if (np == 0) {
            COOP_VO_T(1000);
            return;
        }
    }
    for (i = 52; i < 56; i++) { /* NCS_GRP_CHARBGM_*: room for the largest */
        n = Coop_GroupNeed(i);
        if (n > res)
            res = n;
    }
    res += FX32_CONST(0.0625); /* the level record and section NNS_SndHeapSaveState adds */
    for (j = 0; j < np; j++) { /* each other's voice in turn, while there is room */
        og = 48 + pcs[j];
        l = (const u32 *)NNS_SndArcGetGroupInfo(og);
        if (l == 0)
            continue;
        for (i = (int)l[0] - 1; i >= 0; i--) {
            if ((l[1 + i * 2] & U8_MAX) != 2 || (n = Coop_WarNeed(l[2 + i * 2])) == 0)
                continue;
            if (n + res > NNS_SndHeapGetFreeSize(s_snd_heap))
                break;
            s = watchdog_suspend(&g_watchdog); /* as load_sound_group loads a group */
            n = (u32)NNS_SndArcLoadWaveArc(l[2 + i * 2], s_snd_heap);
            watchdog_reset_base(&g_watchdog);
            watchdog_set_suspended(&g_watchdog, s);
            if (n == 0)
                break;
            k++;
        }
        if (i >= 0)
            break; /* no room left (or a load failed): the next ones neither */
    }
    if (k != 0 && (s = NNS_SndHeapSaveState(s_snd_heap)) >= 0)
        s_heap_state_after_voices = s;
    sVoTry = Coop_VoKey(pcs, np);
    Coop_Log(84, sNs.F, og * 10 + k, (int)(NNS_SndHeapGetFreeSize(s_snd_heap) >> 10));
    COOP_VO_T(full * 1000 + og * 10 + k); /* (log 35, perf: 1xxx ours read again too) */
#undef COOP_VO_T
}
/* A session starts (Coop_NsSpawn): the other's voice, unless ours is not
   loaded (as retail there) or its is already in (the level load's). Only
   its archives and the music are read: ours stays. */
static void Coop_VoiceSync(void) {
    daPly_c *me = g_players[0], *o = g_players[1];
    if (sFour) { /* (any session player's voice still missing) */
        int pcs[3], np, j;
        if (me == 0 || s_player_voice_group != 48 + (me->m_character & 3))
            return;
        np = Coop_VoPeers(pcs, s_player_voice_group);
        for (j = 0; j < np && Coop_GroupNeed(48 + pcs[j]) == 0; j++)
            ;
        if (j == np || sVoTry == Coop_VoKey(pcs, np))
            return;
    } else if (me == 0 || o == 0 || s_player_voice_group != 48 + (me->m_character & 3) ||
        (o->m_character & 3) == (me->m_character & 3) || Coop_GroupNeed(48 + (o->m_character & 3)) == 0)
        return;
    me->play_character_sound();  /* Coop_VoiceGroup: its, above ours */
    Coop_OurCharBgm(); /* the character music above them again */
}

/* A save on one console saves the other too (its file got our words already):
   the message box save (0x295 at its frame 60) or the course-clear save
   (s_save_menu_timer set to 120) bump ptPad. A new peer ptPad saves our file
   2 s later at the earliest, then only once no lockstep frame can be held
   by the EEPROM write (no session, or our exit queued: the session ends
   there), ~1-2 min at the latest. Only the file record: the other's save
   changes nothing else (not the mini-game block). dc[4]: ticks pending + 1.
   A guest's console writes nothing (its file is the host's: coop_save.cpp);
   its own saves bump ptPad there, so the host saves.
   With coop_save.cpp's writer on, the 2 s are the only wait. */
#include "engine/save/save_file.h"
extern "C" int Coop_SaveBg(void);
extern "C" int Coop_SvLentNow(void);
extern "C" s16 g_current_msg_id;
extern "C" u8 g_msg_auto_close_timer;
extern "C" u8 s_save_menu_timer;
extern "C" void Coop_SaveSync(u8 *mine, u8 peer, int inStage) {
    CoopSync *sy = Coop_GetSync();
    u8 t = s_save_menu_timer;
    u16 w;
    {   /* every other console's count, not one's (2 to 4 players): their sum moves when one does */
        const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
        int a;
        if (rt != 0 && rt->four) {
            peer = 0;
            for (a = 0; a < COOP_MAX_PLAYERS; a++)
                if (a != rt->localAid && (rt->connectedMask >> a) & 1)
                    peer = (u8)(peer + rt->peers[a].ptPad);
        }
    }
    if ((g_current_msg_id == 661 && g_msg_auto_close_timer == 60) || (t == 120 && sy->pad5 != 120))
        (*mine)++;
    sy->pad5 = t;
    if (!inStage || sy->dc[3] == 0) {
        sy->ptPad2 = peer;
        sy->dc[3] = 1;
        return;
    }
    if (peer != sy->ptPad2) {
        sy->ptPad2 = peer;
        if (sy->dc[4] == 0)
            sy->dc[4] = 1;
    }
    if ((w = sy->dc[4]) == 0)
        return;
    if (w < 65535)
        sy->dc[4] = ++w;
    if (w <= 120 || (Coop_NativeRunning() && g_next_sublevel < 0 && w <= 3600 && !Coop_SaveBg()))
        return; /* (Coop_SaveBg: written by coop_save.cpp's thread, held nowhere) */
    sy->dc[4] = 0;
    if (!Coop_SvLentNow()) /* (a guest's copy of the host's file: the host's console has it, issue #10) */
        SaveImage::save_file(g_save_block.active_file, &g_save_block.file);
    Coop_Log(29, sNs.F, w, Coop_NativeRunning() + 2 * Coop_SvLentNow()); /* the mirror save: ticks waited, in a session (+2: a guest, not written) */
}

/* The main menu without "Adventure" (the solo story: item 0). Its button is
   already gone from the screen and from the stylus (mods/dsmt_item_view.cpp:
   layout y 0x1c0, below the screen; hit box 1 empty), which leaves HOST
   (item 1, the old VS) and JOIN (item 2, the old Rec Room), x 0x40 and 0xc0,
   and the corner button above them (item 7). The d-pad cursor still went
   there: ov007's cursor_next_state moves 1 -> 0 on right and 2 -> 0 on left,
   its first press from the parked cursor (cursor_update_parked) asks for 0,
   and down from item 7 goes back to the last one. Every frame, right after
   the menu's frame (menu_update, which leaves the request for the
   next frame's tick in the cursor's state machine), a request for 0 becomes
   the other co-op button, so left/right swap HOST and JOIN, and a cursor
   that still sits on 0 goes to HOST. A confirm (A/START) on HOST or JOIN
   is a touch at that button (cursor_touch_item), as before.
   No solo start either: a file picked outside the co-op save selector
   (results 3..5 without the green mode) starts as the co-op host. */
#include "menu/core/menu_state.h"
extern void *s_cursor; /* ov007's Ov007Cursor (unit020b2cdc): its first word is its state machine */
static int Coop_MenuNoSolo(int result) {
    MenuMenuState *cs;
    if (s_cursor != 0 && (cs = *(MenuMenuState **)s_cursor) != 0) {
        if (cs->requested_state == 0)
            cs->requested_state = cs->current_state == 1 ? 2 : 1;
        else if (cs->current_state == 0 && cs->requested_state == -1)
            cs->requested_state = 1;
    }
    if ((unsigned)(result - 3) <= 2 && !Coop_IsActive() && !Coop_IsSaveSelectGreen())
        Coop_SetSaveSelectGreen(1);
    return result;
}
