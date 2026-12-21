/* sm64ds-coop: the music and the 2D (system) sounds that daPly_c starts, for
   this console's player only. A mods/extra file (no retail slot).
   Both consoles run both players: g_players[1] is the other one, run here from
   its owner's inputs. Its power-up, state and talk music is its console's, as
   are the music volume ducks and the full-volume system jingles (a cap change,
   the mega mushroom, the star dance, a pipe, a star door, the low-health
   alarm). Its positioned sounds (voice, steps, transform) stay.
   Sound::set_music / Sound::end_music (Start/end_powerup_music, Start/end_state_music:
   the wing, metal, vanish, mega, fire, balloon, shell, owl and swim music)
   already ignore any player but g_local_player_id; this covers the calls that
   take no player.
   The call sites in mods/d_a_ply_methods.cpp only change their target (or
   shrink): its .text keeps its retail budget. */
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "audio/sound_player.h"
#include "game/player/player_controls.h"

extern daPly_c *g_players[];
extern u8 g_local_player_id;

/* The other player's code runs: its update (g_active_player_slot = m_player_no
   from its update_event on) or a state the lockstep fix enters for it
   (coop_sync_fix sets the slot too). 0 for ours. For the sites that have no
   player at hand (state code only). */
static int coop_music_other(void) {
    return coop_native_running() && g_active_player_slot != 0;
}
/* p is not this console's player (in a session) */
static int coop_music_not_ours(daPly_c *p) {
    return coop_native_running() && p != g_players[0];
}

/* sound_play_bank2_2_d (Sound::play2_d(2, id), NCS_SEQARC_SYSTEM) from a state:
   0x18 KUPPA_LAUGH (level entry), 0x16 DOKAN_IN / 0x17 POWER_UP / 0x1d
   RETURN_CASTLE (st_level_enter_init), 0x2d GET_STAR (the star dance,
   start_no_control_camera), 0x3a STARDOOR_UNLOCK, 0xe BUZZER (the far camera) */
extern "C" unsigned int coop_system_sound_effect(unsigned int id) {
    if (coop_music_other())
        return 0;
    return sound_play_bank2_2_d(id);
}

/* set_new_hat_character's 2D sound (CHANGE_CHAR / RETURN_CHAR, quiet: none) and
   load_character_voices, which reloads NCS_GRP_CHARBGM_x for the new hat: the
   power-up music's wave archive (Mario: BALLOON, Luigi: MUTEKI, Wario:
   METAL, Yoshi: FIRE). For the other player it freed ours in the sound heap
   (any power-up music of ours playing lost its waves) and left its own in
   (ours then played with the wrong ones). init_resources loads it for
   g_local_player_id only, as here. */
/* (issue #5) The face of the form a change goes to: the texture pattern
   set_anim gives it for the animation playing (m_char_file_base = animation id
   * 4), as when create_param is that form. A form's pattern changes only in
   set_anim while it is worn: a Mario cap taken again after a hit (st_hurt's
   set_anim ran as Mario, then the cap flew) showed the hurt face, frozen
   until the next animation change. All 100 patterns are loaded with the
   player (init_resources). Visual only. */
#include "engine/file/shared_file_ref.h"
#include "engine/animation/texture_pattern_anim_file.h"
extern SharedFileRef *const g_player_tex_seq_files[100];
static void coop_cap_face(daPly_c *p) {
    u32 c = p->m_hat_character & 3;
    s32 t = p->m_char_file_base;
    if (t >= 96)
        t = 96;
    t += (s32)c;
    p->m_models.m_tex_seq_body[c].set_file(*(BTPFile *)g_player_tex_seq_files[t]->file_ptr, (t >> 2) == 1 ? 0x40000000 : 0,
                                      4096, 0);
}
void coop_cap_change(daPly_c *p, bool quiet) {
    coop_cap_face(p);
    if (!quiet && !coop_music_not_ours(p))
        sound_play_bank2_2_d(p->m_hat_character != p->m_character ? 11 : 12);
    if (p->m_player_no == g_local_player_id)
        p->load_character_voices();
}

/* init_mega: set_no_control_state(0xd) and 0x2e SYS_BIG, ours only */
void coop_mega_start(daPly_c *p) {
    p->set_no_control_state(13, -1, 0);
    if (!coop_music_not_ours(p))
        sound_play_bank2_2_d(46);
}

/* The music ducked to 0x14 (update_door_reward: a character's cap given
   back or a star; update_unlock_star_door), and put back to 0x7f by st_talk_main
   (m_restore_music_volume): ours only. The other's flag clears at once. */
void coop_music_duck(daPly_c *p) {
    if (!coop_music_not_ours(p))
        Audio::change_music_volume(20, 0x15666);
}
int coop_music_back(daPly_c *p) {
    if (coop_music_not_ours(p))
        return 1;
    return Audio::change_music_volume(127, 29218);
}

/* st_talk_cleanup's castle music (m_play_music_after_talk: the first visit's
   Kuppa message, our save's flag): ours only */
void coop_talk_bgm(daPly_c *p) {
    if (!coop_music_not_ours(p))
        Audio::load_and_set_music_layer1(57);
}

/* update_ground_sub_sound's play_sub(0x35, NCS_BGM_MERRY): Big Boo's merry-go-round
   music fades in by our player's ground only (1: taken, as when it plays) */
bool coop_ground_sub(u32 a, u32 b, u32 c, fx32 d, int e) {
    if (coop_music_other())
        return true;
    return Audio::play_sub(a, b, c, d, e);
}

/* play_long(h, 2, 0x27): SYS_ALARM_LV, the low-health alarm (health 2 or less
   under water or in the gas): ours only (0: no sound, as out of range) */
int coop_alarm_long(u32 h, u32 a, u32 b, const FxVec3 &pos, s16 e) {
    if (coop_music_other())
        return 0;
    return Audio::play_long(h, a, b, pos, e);
}

/* Our player's NCS_GRP_CHARBGM_x (s_character_voice_groups: 0x34 + create_param) back in
   after the other's character change (coop_set_peer_char_of) or its voice load
   (coop_voice_sync), only when a wave archive of it is out: a reload frees it
   first and cuts a power-up music of ours that is playing. */
extern "C" {
void *NNS_SndArcGetGroupInfo(int id);   /* u32 count, then {u8 kind (2: wave archive), 3 u8, u32 id} */
void *NNS_SndArcGetWaveArcInfo(int id); /* u32 sound_file_id */
void *NNS_SndArcGetFileAddress(u32 sound_file_id);
}
void coop_our_char_bgm(void) {
    daPly_c *me = g_players[0];
    const u32 *l, *w;
    u32 i;
    if (me == 0)
        return;
    l = (const u32 *)NNS_SndArcGetGroupInfo(52 + (me->create_param & 3));
    if (l == 0)
        return;
    for (i = 0; i < l[0]; i++) {
        if ((l[1 + i * 2] & U8_MAX) != 2)
            continue;
        w = (const u32 *)NNS_SndArcGetWaveArcInfo((int)l[2 + i * 2]);
        if (w == 0 || NNS_SndArcGetFileAddress(*w) == 0) {
            me->load_character_voices();
            return;
        }
    }
}
