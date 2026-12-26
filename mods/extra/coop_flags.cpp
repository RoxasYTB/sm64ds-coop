/* sm64ds-coop: what one player triggered is done for the other too.
   The save file's trigger words (file_flags, event_flags, the minigame rabbits, the
   cannons, the stars) go over one word per frame in the player state packet
   (eventSeq/Type/Param, the word's index in fx.deathPage's high nibble) and
   are ORed into this console's file, so a one-time message, a key door's
   unlock, a star door, a character's unlock or Lakitu's talk never plays
   again here, and the next save (this console's own or the mirror one,
   coop_save_sync) writes them. Outside a session coop_sync_world sends the
   words (mods/Link.cpp) and hands what comes to coop_flags_recv; in a
   session it stands down, so coop_flags_step sends and takes them.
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
static u32 coop_flags_mask(u32 w) {
    if (w == 1) /* file_flags: each character's lost cap (24..27) and the cap a Toad holds (27..29): cleared again */
        return ~0x3f000000u;
    if (w == 2) /* event_flags: the main door's "Lakitu, come" (0x10000), cleared at every visit: not a done flag */
        return ~0x10000u;
    if (w == 12) /* stars[28], stars[29]; not the coin records after them */
        return 65535u;
    return w >= 3 && w <= 11 ? ~0u : 0; /* minigame rabbits, cannons, stars[0..27] */
}

extern "C" u32 coop_flags_mask_of(u32 w) { return coop_flags_mask(w); } /* (a late guest's file: coop_save.cpp) */

/* (WP-M) Word 3, the minigame rabbits: a rabbit caught elsewhere (another
   level: its key's event never comes here) gives its bit, and its minigame
   (save_file.cpp collect_minigame_key: the same bit of mg.unlocked) is
   unlocked here too, or this console's next load of the file drops the bit
   again (read_file_data: minigame_rabbits &= mg.unlocked): the host's
   file, the one a guest plays, would lose a guest's rabbit. */
#define COOP_FLAGS_RABBITS 3

/* Lakitu (C_JUGEM variant 1) spawns only while its talk is not done, then
   hides until the main door sets 0x10000. The talk done elsewhere (the
   other's word, the lockstep record) after it spawned: the hidden one goes,
   or it would fly to this console's player and talk again. */
static u8 s_lakitu_done;
extern "C" void coop_flags_lakitu(void) {
    dActor_c *a = 0;
    u8 on = (g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE) != 0;
    if (on == s_lakitu_done)
        return;
    s_lakitu_done = on;
    if (!on)
        return;
    while ((a = dActor_c::find_with_actor_id(235 /* C_JUGEM */, a)) != 0) {
        daC_Jugem_c *j = (daC_Jugem_c *)a;
        if (j->m_variant == 1 && j->m_state == s_hidden_state && !a->should_be_killed) {
            a->mark_for_destruction();
            coop_log(120, 0, 0, 0); /* (word "0": the hidden Lakitu gone) */
        }
    }
}

/* The other's word, as its last packet has it (read with the interrupts off:
   the radio's callback writes the packet). */
extern "C" int coop_four(void);
extern "C" int coop_flag_4_take(int *aid, int *h, u16 *v);
extern "C" void coop_flags_recv(const CoopPlayerState *ps) {
    OSIntrMode e;
    u32 w, v, *f = (u32 *)&g_save_block.file;
    if (coop_four())
        return; /* (the 4-player link: whole halves, coop_flags_4) */
    if (ps == 0 || ps->magic == 0 || !(ps->flags & COOP_FLAG_IN_STAGE))
        return; /* (in the lobby these fields hold its name) */
    e = OS_DisableInterrupts();
    w = ps->fx.deathPage >> 4;
    v = ps->eventSeq | (u32)ps->eventType << 16 | (u32)ps->eventParam << 24;
    OS_RestoreInterrupts(e);
    v &= coop_flags_mask(w) & ~f[w];
    if (v == 0)
        return;
    f[w] |= v;
    if (w == COOP_FLAGS_RABBITS)
        g_save_block.mg.unlocked |= v; /* (WP-M) their minigames too, as collect_minigame_key */
    coop_log(120, (int)w, (int)(v >> 16), (int)(v & U16_MAX)); /* the bits it gave, in halves */
}

/* In a session (coop_sync_world stands down): ours out, one word a frame
   (1..12, ~0.4 s for all), and the other's in. Every frame, from the link
   step (coop_blob_step). */
/* The 4-player link (coop_four.cpp): the halves the others gave, each
   whole with its number, ORed in at once, session or not, once our own
   file is the one played. */
static void coop_flags_4(void) {
    int a, h;
    u16 hv;
    u32 *f = (u32 *)&g_save_block.file;
    CoopPlayerState *ls = coop_get_local_state();
    int on = ls != 0 && (ls->flags & COOP_FLAG_IN_STAGE);
    while (coop_flag_4_take(&a, &h, &hv)) {
        u32 w = (u32)h / 2 + 1, v = (u32)hv << ((h & 1) * 16);
        if (!on)
            continue;
        v &= coop_flags_mask(w) & ~f[w];
        if (v == 0)
            continue;
        f[w] |= v;
        if (w == COOP_FLAGS_RABBITS)
            g_save_block.mg.unlocked |= v; /* (WP-M) their minigames too */
        coop_log(120, (int)w, (int)(v >> 16), (int)(v & U16_MAX) + a * 100000); /* (+ whose * 100000) */
    }
}
static u8 s_send_w;
extern "C" void coop_flags_step(void) {
    if (coop_four()) {
        coop_flags_4();
        coop_flags_lakitu();
        return;
    }
    if (coop_native_running() && coop_peer_linked()) {
        CoopPlayerState *ls = coop_get_local_state();
        u32 w, v;
        OSIntrMode e;
        if (ls != 0) {
            w = s_send_w = (u8)(s_send_w % 12 + 1);
            v = ((u32 *)&g_save_block.file)[w];
            e = OS_DisableInterrupts();
            ls->eventSeq = (u16)v;
            ls->eventType = (u8)(v >> 16);
            ls->eventParam = (u8)(v >> 24);
            ls->fx.deathPage = (u8)((ls->fx.deathPage & 15) | w << 4); /* (its page, frozen in a session, kept) */
            OS_RestoreInterrupts(e);
        }
        coop_flags_recv(coop_get_peer_state(coop_puppet_to_aid(1) & 3));
    }
    coop_flags_lakitu();
}
