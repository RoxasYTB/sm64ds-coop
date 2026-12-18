/* sm64ds-coop: the music and the 2D (system) sounds that daPly_c starts, for
   this console's player only. A mods/extra file (no retail slot).
   Both consoles run both players: gPlayers[1] is the other one, run here from
   its owner's inputs. Its power-up, state and talk music is its console's, as
   are the music volume ducks and the full-volume system jingles (a cap change,
   the mega mushroom, the star dance, a pipe, a star door, the low-health
   alarm). Its positioned sounds (voice, steps, transform) stay.
   Sound::SetMusic / Sound::EndMusic (Start/EndPowerupMusic, Start/EndStateMusic:
   the wing, metal, vanish, mega, fire, balloon, shell, owl and swim music)
   already ignore any player but gLocalPlayerId; this covers the calls that
   take no player.
   The call sites in mods/d_a_ply_methods.cpp only change their target (or
   shrink): its .text keeps its retail budget. */
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "Sound.h"
#include "PlayerInput.h"

extern daPly_c *gPlayers[];
extern u8 gLocalPlayerId;

/* The other player's code runs: its update (gActivePlayerSlot = mPlayerNo
   from its UpdateEvent on) or a state the lockstep fix enters for it
   (Coop_NsFix sets the slot too). 0 for ours. For the sites that have no
   player at hand (state code only). */
static int Coop_MuOther(void) {
    return Coop_NativeRunning() && gActivePlayerSlot != 0;
}
/* p is not this console's player (in a session) */
static int Coop_MuNotOurs(daPly_c *p) {
    return Coop_NativeRunning() && p != gPlayers[0];
}

/* Sound_PlayBank2_2D (Sound::Play2D(2, id), NCS_SEQARC_SYSTEM) from a state:
   0x18 KUPPA_LAUGH (level entry), 0x16 DOKAN_IN / 0x17 POWER_UP / 0x1d
   RETURN_CASTLE (St_LevelEnter_Init), 0x2d GET_STAR (the star dance,
   StartNoControlCamera), 0x3a STARDOOR_UNLOCK, 0xe BUZZER (the far camera) */
extern "C" unsigned int Coop_SysSe(unsigned int id) {
    if (Coop_MuOther())
        return 0;
    return Sound_PlayBank2_2D(id);
}

/* SetNewHatCharacter's 2D sound (CHANGE_CHAR / RETURN_CHAR, quiet: none) and
   LoadCharacterVoices, which reloads NCS_GRP_CHARBGM_x for the new hat: the
   power-up music's wave archive (Mario: BALLOON, Luigi: MUTEKI, Wario:
   METAL, Yoshi: FIRE). For the other player it freed ours in the sound heap
   (any power-up music of ours playing lost its waves) and left its own in
   (ours then played with the wrong ones). InitResources loads it for
   gLocalPlayerId only, as here. */
/* (issue #5) The face of the form a change goes to: the texture pattern
   SetAnim gives it for the animation playing (mCharFileBase = animation id
   * 4), as when param1 is that form. A form's pattern changes only in
   SetAnim while it is worn: a Mario cap taken again after a hit (St_Hurt's
   SetAnim ran as Mario, then the cap flew) showed the hurt face, frozen
   until the next animation change. All 100 patterns are loaded with the
   player (InitResources). Visual only. */
#include "SharedFilePtr.h"
#include "private/BTP_File.h"
extern SharedFilePtr *const gPlayerTexSeqFiles[100];
static void Coop_HatFace(daPly_c *p) {
    u32 c = p->mHatCharacter & 3;
    s32 t = p->mCharFileBase;
    if (t >= 0x60)
        t = 0x60;
    t += (s32)c;
    p->mModels.mTexSeqBody[c].SetFile(*(BTP_File *)gPlayerTexSeqFiles[t]->filePtr, (t >> 2) == 1 ? 0x40000000 : 0,
                                      0x1000, 0);
}
void Coop_HatChange(daPly_c *p, bool quiet) {
    Coop_HatFace(p);
    if (!quiet && !Coop_MuNotOurs(p))
        Sound_PlayBank2_2D(p->mHatCharacter != p->mCharacter ? 0xb : 0xc);
    if (p->mPlayerNo == gLocalPlayerId)
        p->LoadCharacterVoices();
}

/* InitMega: SetNoControlState(0xd) and 0x2e SYS_BIG, ours only */
void Coop_MegaStart(daPly_c *p) {
    p->SetNoControlState(0xd, -1, 0);
    if (!Coop_MuNotOurs(p))
        Sound_PlayBank2_2D(0x2e);
}

/* The music ducked to 0x14 (UpdateDoorReward: a character's cap given
   back or a star; UpdateUnlockStarDoor), and put back to 0x7f by St_Talk_Main
   (mRestoreMusicVolume): ours only. The other's flag clears at once. */
void Coop_MusicDuck(daPly_c *p) {
    if (!Coop_MuNotOurs(p))
        Sound::ChangeMusicVolume(0x14, 0x15666);
}
int Coop_MusicBack(daPly_c *p) {
    if (Coop_MuNotOurs(p))
        return 1;
    return Sound::ChangeMusicVolume(0x7f, 0x7222);
}

/* St_Talk_Cleanup's castle music (mPlayMusicAfterTalk: the first visit's
   Kuppa message, our save's flag): ours only */
void Coop_TalkBgm(daPly_c *p) {
    if (!Coop_MuNotOurs(p))
        Sound::LoadAndSetMusic_Layer1(0x39);
}

/* UpdateGroundSubSound's PlaySub(0x35, NCS_BGM_MERRY): Big Boo's merry-go-round
   music fades in by our player's ground only (1: taken, as when it plays) */
bool Coop_GroundSub(u32 a, u32 b, u32 c, fx32 d, int e) {
    if (Coop_MuOther())
        return true;
    return Sound::PlaySub(a, b, c, d, e);
}

/* PlayLong(h, 2, 0x27): SYS_ALARM_LV, the low-health alarm (health 2 or less
   under water or in the gas): ours only (0: no sound, as out of range) */
int Coop_AlarmLong(u32 h, u32 a, u32 b, const Vector3 &pos, s16 e) {
    if (Coop_MuOther())
        return 0;
    return Sound::PlayLong(h, a, b, pos, e);
}

/* Our player's NCS_GRP_CHARBGM_x (sCharacterVoiceGroups: 0x34 + param1) back in
   after the other's character change (Coop_SetPeerCharOf) or its voice load
   (Coop_VoiceSync), only when a wave archive of it is out: a reload frees it
   first and cuts a power-up music of ours that is playing. */
extern "C" {
void *NNS_SndArcGetGroupInfo(int id);   /* u32 count, then {u8 kind (2: wave archive), 3 u8, u32 id} */
void *NNS_SndArcGetWaveArcInfo(int id); /* u32 fileId */
void *NNS_SndArcGetFileAddress(u32 fileId);
}
void Coop_OurCharBgm(void) {
    daPly_c *me = gPlayers[0];
    const u32 *l, *w;
    u32 i;
    if (me == 0)
        return;
    l = (const u32 *)NNS_SndArcGetGroupInfo(0x34 + (me->param1 & 3));
    if (l == 0)
        return;
    for (i = 0; i < l[0]; i++) {
        if ((l[1 + i * 2] & 0xff) != 2)
            continue;
        w = (const u32 *)NNS_SndArcGetWaveArcInfo((int)l[2 + i * 2]);
        if (w == 0 || NNS_SndArcGetFileAddress(*w) == 0) {
            me->LoadCharacterVoices();
            return;
        }
    }
}
