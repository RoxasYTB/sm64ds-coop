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
extern "C" u32 coop_sx_keep(int consoles); /* the room left for the root's (coop_anim.cpp) */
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
static u32 coop_wave_archive_need(u32 id) {
    const u32 *w = (const u32 *)NNS_SndArcGetWaveArcInfo((int)id);
    if (w == 0)
        return 0x100000;
    if (NNS_SndArcGetFileAddress(*w) != 0)
        return 0;
    return (((u32)NNS_SndArcGetFileSize(*w) + 63) & ~0x1fu) + 32;
}
static u32 coop_group_need(int g) {
    const u32 *l = (const u32 *)NNS_SndArcGetGroupInfo(g);
    u32 i, n = 0;
    if (l != 0)
        for (i = 0; i < l[0]; i++)
            if ((l[1 + i * 2] & U8_MAX) == 2)
                n += coop_wave_archive_need(l[2 + i * 2]);
    return n;
}
/* The heap level sound_load_voice_group left right above our group (its
   s_heap_state_after_voices, before the other's voice went on it) and that group:
   while ours is still in, the other's voice is swapped above it alone. */
static s16 s_voice_level = -1;
static u8 s_voice_g;
static u32 s_voice_try; /* the last read's (voices wanted, heap state, s_voice_level): a voice that only partly fits is not read again for the same ones */
static u32 coop_voice_key(const int *pcs, int np) {
    u32 m = 0;
    int j;
    for (j = 0; j < np; j++)
        m |= 1u << pcs[j];
    return m | (u32)(u16)s_heap_state_after_voices << 8 | (u32)(u16)s_voice_level << 20 | 0x80000000u;
}
/* The other's character (m_character & 3) for its voice: its player, else
   its last state (a level load, before it is spawned); -1: none. */
static int coop_voice_peer(void) {
    daPly_c *me = g_players[0], *o = g_players[1];
    const CoopPlayerState *ps;
    if (o != 0 && o != me)
        return o->m_character & 3;
    ps = coop_get_peer_state(coop_is_host() ? 1 : 0);
    if (!coop_peer_linked() || ps == 0 || ps->magic == 0)
        return -1;
    return ps->hatCharacter & 3;
}
/* The other characters whose voices go above ours (group g), each once:
   the 2-player mode's one (coop_voice_peer), the 4-player mode's session players
   in slot order (none out of a session). Their count. */
static int coop_voice_peers(int *pcs, int g) {
    int s, n = 0, j, c;
    if (!s_four) {
        c = coop_voice_peer();
        if (c >= 0 && 48 + c != g)
            pcs[n++] = c;
        return n;
    }
    if (!coop_native_running()) {
        /* no session (the level load's call): every linked console's
           character, as the 2-player mode has its one, so a meeting finds
           their voices in. Read at the meeting instead (coop_voice_sync) the
           archives cost a 4-player arrival 70-115 % of a frame (log 202) */
        const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
        int a;
        if (rt == 0 || !coop_peer_linked())
            return 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            const CoopPlayerState *ps;
            if (a == rt->localAid || !((rt->connectedMask >> a) & 1) || (ps = coop_get_peer_state(a)) == 0 ||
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
        daPly_c *q = coop_session_player(s);
        if (q == 0 || q == g_players[0] || 48 + (c = q->m_character & 3) == g)
            continue;
        for (j = 0; j < n && pcs[j] != c; j++)
            ;
        if (j == n)
            pcs[n++] = c;
    }
    return n;
}
/* the consoles in play (coop_sx_keep) */
static int coop_voice_consoles(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    u32 m;
    int n = 0;
    if (!s_four)
        return 2;
    if (rt == 0)
        return COOP_MAX_PLAYERS;
    for (m = rt->connectedMask | 1u << rt->localAid; m != 0; m &= m - 1)
        n++;
    return n;
}
/* daPly_c::play_character_sound's sound_load_voice_group (any player's: set_real_character).
   In the co-op: always ours, read again only when it is not in (a level
   load, our own character change); then the other's voice when missing.
   The level load's call (player 0's init_resources) loads the other's too,
   behind the loading screen, so a meeting finds it in (coop_voice_sync). */
void coop_voice_group(void *g) {
    daPly_c *me = g_players[0];
    const u32 *l;
    u32 res = 0, n;
    int i, k = 0, s, og = 0, full = 0, pcs[3], np, j;
    int co = coop_is_active() && coop_native();
#if COOP_PERF
    u32 vt0 = (u32)OS_GetTick();
#define COOP_VO_T(w) coop_log(35, s_sync.F, (w), (int)(((u32)OS_GetTick() - vt0) / 52)) /* (tenths of ms) */
#else
#define COOP_VO_T(w) ((void)0)
#endif
    if (co && me != 0)
        g = (void *)(48 + (me->m_character & 3)); /* s_character_sound_groups: always ours */
    if (co && link_is_not_host() == 0 && s_voice_level > 0 && s_voice_g == (u8)(int)g && s_player_voice_group == s_voice_g &&
        s_heap_state_after_voices >= s_voice_level && coop_group_need((int)g) == 0) {
        np = coop_voice_peers(pcs, (int)g);
        for (j = 0; j < np && coop_group_need(48 + pcs[j]) == 0; j++)
            ;
        if (j == np || s_voice_try == coop_voice_key(pcs, np))
            return; /* all in (or read already for the same voices, as far as it fit): nothing read, the music above kept */
        NNS_SndHeapLoadState(s_snd_heap, s_voice_level); /* the other's old voice and the music only */
        s_heap_state_after_voices = s_voice_level;
    } else {
        sound_load_voice_group(g);
        s_voice_try = 0;
        s_voice_level = (s16)s_heap_state_after_voices;
        s_voice_g = (u8)(int)g;
        full = 1;
        if (!co || link_is_not_host() != 0 || s_player_voice_group != s_voice_g)
            return;
        np = coop_voice_peers(pcs, (int)g);
        if (np == 0) {
            COOP_VO_T(1000);
            return;
        }
    }
    for (i = 52; i < 56; i++) { /* NCS_GRP_CHARBGM_*: room for the largest */
        n = coop_group_need(i);
        if (n > res)
            res = n;
    }
    res += FX32_CONST(0.0625) + coop_sx_keep(coop_voice_consoles()); /* the level record and section NNS_SndHeapSaveState adds */
    for (j = 0; j < np; j++) { /* each other's voice in turn, while there is room */
        og = 48 + pcs[j];
        l = (const u32 *)NNS_SndArcGetGroupInfo(og);
        if (l == 0)
            continue;
        for (i = (int)l[0] - 1; i >= 0; i--) {
            if ((l[1 + i * 2] & U8_MAX) != 2 || (n = coop_wave_archive_need(l[2 + i * 2])) == 0)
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
    s_voice_try = coop_voice_key(pcs, np);
    coop_log(84, s_sync.F, og * 10 + k, (int)(NNS_SndHeapGetFreeSize(s_snd_heap) >> 10));
    COOP_VO_T(full * 1000 + og * 10 + k); /* (log 35, perf: 1xxx ours read again too) */
#undef COOP_VO_T
}
/* (x137, no lockstep) player_states.cpp's sounds: a copy runs no state code, so none of its owner's were heard (1.3.9
   had them, the lockstep ran it). Its calls of Audio::play_char_voice (all), Audio::play_bank0 (its jumps, landings,
   punches, rolls, swims...), sound_play_at_with_pitch (its steps, by its speed) and sound_keep_looping_at_scaled (its
   slips: a skid as it brakes or turns, a wall's slide, a slide's (play_slide_sound_and_dust: x179), kept each frame)
   come here: ours (at s_snd.me) noted, then the same call (a B: its arguments, its stack and its return as they were).
   Told in our record's 4X (four_sessions.inc), each copy plays them there at its place, in its character's voice
   (nols.inc's coop_nols_snd). Left on their calls, the copies' echoes making them already: the pound's
   (wbt_interface.cpp), the dive's splash and Yoshi's wake (actor_fixes.inc), a stomp's and a hit's on a player
   (w_g7b.inc). And sound_keep_looping_at_with_pitch (a pole's or a tree's slide, the wings, by their pitch: coop_lpp).
   Solo and VS: only played, as before */
extern "C" u32 _ZN5Audio15play_char_voiceEjjRK6FxVec3(u32 character, u32 voice, const FxVec3 *pos); /* (their names in */
extern "C" void _ZN5Audio10play_bank0EjRK6FxVec3(u32 id, const FxVec3 *pos);                        /*  the link) */
#pragma push
#pragma thumb off /* (ARM: a B to an ARM function, the callers ARM) */
extern "C" asm u32 coop_vo(u32 character, u32 voice, const FxVec3 &pos) {
    ldr     r12, =s_snd
    ldr     r3, [r12]
    cmp     r3, r2
    addeq   r3, r1, #1
    streq   r3, [r12, #8]
    b       _ZN5Audio15play_char_voiceEjjRK6FxVec3
}
extern "C" asm void coop_b0(u32 id, const FxVec3 &pos) {
    ldr     r12, =s_snd
    ldr     r2, [r12]
    cmp     r2, r1
    streq   r0, [r12, #4]
    b       _ZN5Audio10play_bank0EjRK6FxVec3
}
extern "C" asm void coop_b0p(int arc, int id, const FxVec3 *pos, int pitch) {
    ldr     r12, =s_snd
    ldr     r12, [r12]
    cmp     r12, r2
    ldreq   r12, =s_snd
    streq   r1, [r12, #16]
    b       sound_play_at_with_pitch
}
extern "C" asm int coop_lps(int h, int arc, int id, const FxVec3 *pos, int scale, short fade) {
    ldr     r12, =s_snd
    ldr     r12, [r12]
    cmp     r12, r3
    ldreq   r12, =s_snd
    streq   r2, [r12, #20]
    b       sound_keep_looping_at_scaled
}
/* sound_keep_looping_at_with_pitch: a pole's or a tree's slide (play_climb_slide_sound), the wings
   (st_fly's NCS_SE_PL_FLY_LV); its place the 6th argument, its pitch the 5th (the stack's words 1 and 0). Its archive
   is 0 at both its calls: r1 a scratch here, given back 0 */
extern "C" asm int coop_lpp(int h, int arc, int id, int vol, int pitch, const FxVec3 *pos, short fade) {
    ldr     r12, =s_snd
    ldr     r1, [sp, #4]
    ldr     r12, [r12]
    cmp     r12, r1
    ldreq   r12, =s_snd
    streq   r2, [r12, #20]
    ldreq   r1, [sp]
    streq   r1, [r12, #28]
    mov     r1, #0
    b       sound_keep_looping_at_with_pitch
}
#pragma pop
/* A session starts (coop_sync_spawn): the other's voice, unless ours is not
   loaded (as retail there) or its is already in (the level load's). Only
   its archives and the music are read: ours stays. */
static void coop_voice_sync(void) {
    daPly_c *me = g_players[0], *o = g_players[1];
    if (s_four) { /* (any session player's voice still missing) */
        int pcs[3], np, j;
        if (me == 0 || s_player_voice_group != 48 + (me->m_character & 3))
            return;
        np = coop_voice_peers(pcs, s_player_voice_group);
        for (j = 0; j < np && coop_group_need(48 + pcs[j]) == 0; j++)
            ;
        if (j == np || s_voice_try == coop_voice_key(pcs, np))
            return;
    } else if (me == 0 || o == 0 || s_player_voice_group != 48 + (me->m_character & 3) ||
        (o->m_character & 3) == (me->m_character & 3) || coop_group_need(48 + (o->m_character & 3)) == 0)
        return;
    me->play_character_sound();  /* coop_voice_group: its, above ours */
    coop_our_char_bgm(); /* the character music above them again */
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
extern "C" int coop_save_bg(void);
extern "C" int coop_save_lent_now(void);
extern "C" s16 g_current_msg_id;
extern "C" u8 g_msg_auto_close_timer;
extern "C" u8 s_save_menu_timer;
/* The other consoles' saves, counted (2 to 4 players). This was the sum of
   the ptPad of the consoles linked now, so a console that left took its
   count out of the sum and one that came in put its own in: the host saved
   when a guest went away, about 2 s after the link let it go, as if that
   guest had saved. On a real DS that save came while the radio was still
   calling the consoles just switched off, and the host froze there: its
   game thread waited for good for the card, held by another (a backup
   access: only our save writer makes one in play), in the middle of a file
   load (Discord report, 4 Yoshis in the castle, v1.3.6: the freeze screen
   in CARDi_LockResource from FSi_RomArchiveProc). Now only a
   rise of a count is a save: each console's count is taken as it is when it
   links (its earlier saves are not ours to repeat), and a console that left
   takes nothing away. Log 299 aid, its count, the total (a count that
   moved). */
static u8 s_save_pt_of[COOP_MAX_PLAYERS]; /* each linked console's ptPad, as last seen */
static u8 s_save_pt_linked;               /* the consoles counted (connectedMask, ours out) */
static u8 s_save_pt_total;                /* their saves since they linked */
static u8 coop_save_peer_count(const CoopRuntime *rt) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        u8 bit = (u8)(1u << a), now = rt->peers[a].ptPad;
        if (a == rt->localAid || !((rt->connectedMask >> a) & 1)) {
            s_save_pt_linked &= (u8)~bit; /* (gone, or ours: not counted) */
            continue;
        }
        if (!(s_save_pt_linked & bit)) { /* just linked: its count as it is now */
            s_save_pt_linked |= bit;
            s_save_pt_of[a] = now;
            continue;
        }
        if (now != s_save_pt_of[a]) {
            u8 d = (u8)(now - s_save_pt_of[a]);
            if (d < 128) /* (a count that went down: a console started again in that seat, nothing saved) */
                s_save_pt_total = (u8)(s_save_pt_total + d);
            s_save_pt_of[a] = now;
            coop_log(299, a, now, s_save_pt_total);
        }
    }
    return s_save_pt_total;
}
extern "C" void coop_save_sync(u8 *mine, u8 peer, int inStage) {
    CoopSync *sy = coop_get_sync();
    u8 t = s_save_menu_timer;
    u16 w;
    {   /* every other console's count, not one's (2 to 4 players): their sum moves when one does */
        const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
        if (rt != 0 && rt->four)
            peer = coop_save_peer_count(rt);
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
    if (w <= 120 || (coop_native_running() && g_next_sublevel < 0 && w <= 3600 && !coop_save_bg()))
        return; /* (coop_save_bg: written by coop_save.cpp's thread, held nowhere) */
    sy->dc[4] = 0;
    if (!coop_save_lent_now()) /* (a guest's copy of the host's file: the host's console has it, issue #10) */
        SaveImage::save_file(g_save_block.active_file, &g_save_block.file);
    coop_log(29, s_sync.F, w, coop_native_running() + 2 * coop_save_lent_now()); /* the mirror save: ticks waited, in a session (+2: a guest, not written) */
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
#pragma section coop_ov007 begin /* (OV007's alone: coop_menu_hook, title.inc) */
static int coop_menu_no_solo(int result) {
    MenuMenuState *cs;
    if (s_cursor != 0 && (cs = *(MenuMenuState **)s_cursor) != 0) {
        if (cs->requested_state == 0)
            cs->requested_state = cs->current_state == 1 ? 2 : 1;
        else if (cs->current_state == 0 && cs->requested_state == -1)
            cs->requested_state = 1;
    }
    if ((unsigned)(result - 3) <= 2 && !coop_is_active() && !coop_is_save_select_green())
        coop_set_save_select_green(1);
    return result;
}
#pragma section coop_ov007 end
