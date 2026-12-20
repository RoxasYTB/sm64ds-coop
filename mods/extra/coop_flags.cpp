/* sm64ds-coop: what one player triggered is done for the other too.
   The save file's trigger words (file_flags, event_flags, the minigame rabbits, the
   cannons, the stars) go over one word per frame in the player state packet
   (eventSeq/Type/Param, the word's index in fx.deathPage's high nibble) and
   are ORed into this console's file, so a one-time message, a key door's
   unlock, a star door, a character's unlock or Lakitu's talk never plays
   again here, and the next save (this console's own or the mirror one,
   Coop_SaveSync) writes them. Outside a session Coop_SyncWorld sends the
   words (mods/Link.cpp) and hands what comes to Coop_FlagsRx; in a
   session it stands down, so Coop_FlagsStep sends and takes them.
   Each player's own things are not shared: its lost cap, the cap a Toad
   holds, the character, the coin records. */
#include "base_types.h"
#include "coop.h"
#include "engine/save/save_section.h"
#include "game/actor/game_actor.h"
#include "game/actors/npc/camera_lakitu.h"
#include "nitro/os/os_cpu_mode.h"

extern daC_Jugem_c::state_fn s_hidden_state[2]; /* Lakitu's hidden state */

/* the bits of save word w (u32 index in SaveFileData) the other's file gives */
static u32 Coop_FlagsMask(u32 w) {
    if (w == 1) /* file_flags: each character's lost cap (24..27) and the cap a Toad holds (27..29): cleared again */
        return ~0x3f000000u;
    if (w == 2) /* event_flags: the main door's "Lakitu, come" (0x10000), cleared at every visit: not a done flag */
        return ~0x10000u;
    if (w == 12) /* stars[28], stars[29]; not the coin records after them */
        return 65535u;
    return w >= 3 && w <= 11 ? ~0u : 0; /* minigame rabbits, cannons, stars[0..27] */
}

extern "C" u32 Coop_FlagsMaskOf(u32 w) { return Coop_FlagsMask(w); } /* (a late guest's file: coop_save.cpp) */

/* Lakitu (C_JUGEM variant 1) spawns only while its talk is not done, then
   hides until the main door sets 0x10000. The talk done elsewhere (the
   other's word, the lockstep record) after it spawned: the hidden one goes,
   or it would fly to this console's player and talk again. */
static u8 sLakDone;
extern "C" void Coop_FlagsLakitu(void) {
    dActor_c *a = 0;
    u8 on = (g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE) != 0;
    if (on == sLakDone)
        return;
    sLakDone = on;
    if (!on)
        return;
    while ((a = dActor_c::find_with_actor_id(235 /* C_JUGEM */, a)) != 0) {
        daC_Jugem_c *j = (daC_Jugem_c *)a;
        if (j->m_variant == 1 && j->m_state == s_hidden_state && !a->should_be_killed) {
            a->mark_for_destruction();
            Coop_Log(120, 0, 0, 0); /* (word "0": the hidden Lakitu gone) */
        }
    }
}

/* The other's word, as its last packet has it (read with the interrupts off:
   the radio's callback writes the packet). */
extern "C" int Coop_Four(void);
extern "C" int Coop_Flag4Take(int *aid, int *h, u16 *v);
extern "C" void Coop_FlagsRx(const CoopPlayerState *ps) {
    OSIntrMode e;
    u32 w, v, *f = (u32 *)&g_save_block.file;
    if (Coop_Four())
        return; /* (the 4-player link: whole halves, Coop_Flags4) */
    if (ps == 0 || ps->magic == 0 || !(ps->flags & COOP_FLAG_IN_STAGE))
        return; /* (in the lobby these fields hold its name) */
    e = OS_DisableInterrupts();
    w = ps->fx.deathPage >> 4;
    v = ps->eventSeq | (u32)ps->eventType << 16 | (u32)ps->eventParam << 24;
    OS_RestoreInterrupts(e);
    v &= Coop_FlagsMask(w) & ~f[w];
    if (v == 0)
        return;
    f[w] |= v;
    Coop_Log(120, (int)w, (int)(v >> 16), (int)(v & U16_MAX)); /* the bits it gave, in halves */
}

/* In a session (Coop_SyncWorld stands down): ours out, one word a frame
   (1..12, ~0.4 s for all), and the other's in. Every frame, from the link
   step (Coop_BlobStep). */
/* The 4-player link (coop_four.cpp): the halves the others gave, each
   whole with its number, ORed in at once, session or not, once our own
   file is the one played. */
static void Coop_Flags4(void) {
    int a, h;
    u16 hv;
    u32 *f = (u32 *)&g_save_block.file;
    CoopPlayerState *ls = Coop_GetLocalState();
    int on = ls != 0 && (ls->flags & COOP_FLAG_IN_STAGE);
    while (Coop_Flag4Take(&a, &h, &hv)) {
        u32 w = (u32)h / 2 + 1, v = (u32)hv << ((h & 1) * 16);
        if (!on)
            continue;
        v &= Coop_FlagsMask(w) & ~f[w];
        if (v == 0)
            continue;
        f[w] |= v;
        Coop_Log(120, (int)w, (int)(v >> 16), (int)(v & U16_MAX) + a * 100000); /* (+ whose * 100000) */
    }
}
static u8 sTxW;
extern "C" void Coop_FlagsStep(void) {
    if (Coop_Four()) {
        Coop_Flags4();
        Coop_FlagsLakitu();
        return;
    }
    if (Coop_NativeRunning() && Coop_PeerLinked()) {
        CoopPlayerState *ls = Coop_GetLocalState();
        u32 w, v;
        OSIntrMode e;
        if (ls != 0) {
            w = sTxW = (u8)(sTxW % 12 + 1);
            v = ((u32 *)&g_save_block.file)[w];
            e = OS_DisableInterrupts();
            ls->eventSeq = (u16)v;
            ls->eventType = (u8)(v >> 16);
            ls->eventParam = (u8)(v >> 24);
            ls->fx.deathPage = (u8)((ls->fx.deathPage & 15) | w << 4); /* (its page, frozen in a session, kept) */
            OS_RestoreInterrupts(e);
        }
        Coop_FlagsRx(Coop_GetPeerState(Coop_PuppetToAid(1) & 3));
    }
    Coop_FlagsLakitu();
}
