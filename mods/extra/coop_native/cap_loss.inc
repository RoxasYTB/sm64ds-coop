/* coop_native.cpp's part: each player's lost cap. Included by coop_native.cpp in its place (one translation
   unit: not built alone). */
/* ---- each player's lost cap ----
   Alone, the save file holds a lost cap per character (file_flags bit 24 + c:
   Klepto, Ukiki, the wind took it; bit 27 + c: the castle's Toad holds it) and
   every function reads the file's character: SaveImage::has_player_lost_cap,
   player_lose_cap, player_regain_cap, is/set/clear_cap_held_by_toad. In a
   session every console ran every player through those, so each read its own
   player's bit for all of them: a console whose player lost its cap drew every
   other player capless (model, minimap), a copy that took its cap back cleared
   the local player's bit, a capless player took 1.5x damage on its own console
   only (a COOP 20), and a guest, playing the host's file, had the host's bit.
   Here, in a session, the bits are the session's, one per character (Mario,
   Luigi and Wario are one player each; a Yoshi has no cap), the same on every
   console:
   - each player's own bits are its console's file (a guest's file gets its own
     file's bits: coop_save.cpp coop_guest_file); its lockstep record carries
     them, lost on even frames, Toad on odd ones (COOP_IN_CAP), and every
     console sets them at that frame (coop_cap_record);
   - the game's writes change the session's bits at once, on every console
     alike (the same run), and the file only for this console's own player; for
     a few frames after a write the records (older than it) are not taken;
   - who "the player" is for a call: coop_cap_who.
   With no lockstep (COOP_NOLS) frames are not common: a member's bits are
   read from its newest record (the only one held) at its own frame (lost
   on its even ones, Toad on its odd ones), and the game's writes here
   change only our own player's bits: another player's are its own
   console's (the victim decides), its records bring them.
   daPly_c::has_no_cap reads its own player's bit (the model, the minimap, the
   icons). The Toad holding caps holds one while a player of the session has
   its bit (coop_cap_toad_fix); it gives it to the one who talks to it, if that
   one's cap is there. Logs 293 (a bit changed: slot << 4 | char, kind, on),
   295 (the Toad's cap: made 1 / gone 0, char). */
#include "game/actors/npc/toad.h"
#include "game/actors/enemy/ukiki.h"
#include "game/actors/item/cap.h"
#include "engine/save/save_file.h"
#include "engine/save/save_section.h"
#include "game/stage/area_ids.h"
extern "C" u8 g_game_mode; /* (1: VS, 2: the castle's fall cutscene) */
#define COOP_CAP_LOST_BIT(c) (0x1000000u << (c)) /* (save_file.cpp SAVE_FILE_CAP_LOST_FIRST) */
#define COOP_CAP_TOAD_BIT(c) (0x8000000u << (c)) /* (SAVE_FILE_CAP_TOAD_FIRST) */
#define COOP_CAP_CHARS 3                         /* Mario, Luigi, Wario: Yoshi (3) has none */
#define COOP_CAP_WINDOW (COOP_LS_DELAY + 3)     /* frames after a write the records are older than */
#define COOP_CAP_NOBODY ((daPly_c *)1)          /* coop_cap_force: a call for no player (a copy's spawn) */
#define COOP_CAP_TOAD_FIRST_FIX (COOP_LS_MEET + 4) /* the Toad looked at once, every console, all records in */
#define KINOPIO_CAP_TYPE_DORMANT 0xd             /* (toad.cpp: the cap a Toad holds) */
#define KINOPIO_CAP_CHARACTER_SHIFT 8
static u8 s_cap_lost, s_cap_toad;                /* the session's bits, bit c: character c */
static u8 s_cap_ok, s_cap_epoch, s_cap_toad_seen;
static u8 s_cap_rc[COOP_MAX_PLAYERS];            /* each slot's character, as its records gave it (255: none yet) */
static s32 s_cap_wf[COOP_CAP_CHARS];             /* the frame of the game's last write, by character */
static s32 s_cap_F;
static daPly_c *s_cap_force;                     /* the player of the calls, set by a caller (0: found) */
static daPly_c *s_cap_hint;                      /* the player whose is_collecting_cap an actor read last... */
static dActor_c *s_cap_hint_actor;               /* ...that actor... */
static s32 s_cap_hint_f;                         /* ...that frame */
static void coop_cap_force(daPly_c *p) { s_cap_force = p; }
static int coop_cap_is_player(const daPly_c *p) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        if (p != 0 && g_players[i] == p)
            return 1;
    return 0;
}
/* The player a call is for: a caller's (take_damage, a copy's spawn); the
   player whose update runs; the cap's taker, the Toad's talker, the Ukiki's
   holder; the player whose cap state the actor just read (the wind, Klepto);
   else the actor's nearest. The same on every console (the lockstep's). Out
   of a session, ours (retail). */
static daPly_c *coop_cap_who(void) {
    dActor_c *a;
    daPly_c *p = 0;
    if (s_cap_force != 0)
        return s_cap_force == COOP_CAP_NOBODY ? 0 : s_cap_force;
    if (!coop_native_running())
        return g_players[0];
    a = COOP_HOT.nsCur; /* (the actor whose update runs: coop_sync_cull) */
    if (a == 0)
        return g_players[0];
    switch (a->actor_id_value) {
    case PROFILE_PLAYER:
        return (daPly_c *)a;
    case PROFILE_OBJ_MARIO_CAP:
        p = ((daObjMarioCap_c *)a)->m_player;
        break;
    case PROFILE_KINOPIO:
        p = ((daKinopio_c *)a)->m_talk_player;
        break;
    case PROFILE_MONKEY_THIEF:
        p = ((daMky_c *)a)->m_player;
        break;
    }
    if (p != 0 && coop_cap_is_player(p))
        return p;
    if (s_cap_hint != 0 && s_cap_hint_actor == a && s_cap_hint_f == s_sync.F)
        return s_cap_hint;
    p = a->closest_player();
    return p != 0 ? p : g_players[0];
}
/* p's lost cap (bit) or the Toad's (toad), as the game asks it */
static int coop_cap_retail(void) { /* (out of a session: the file's character, as retail) */
    return !coop_native_running() || !s_cap_ok || s_cap_epoch != s_sync.epoch;
}
static int coop_cap_bit_of(const daPly_c *p, int toad) {
    u32 c;
    if (g_game_mode == 1)
        return 0;
    if (coop_cap_retail() && (p == 0 || p == g_players[0])) { /* alone, a menu: the file, as retail */
        c = g_save_block.file.m_character;
        return c < COOP_CAP_CHARS && (g_save_block.file.file_flags & (toad ? COOP_CAP_TOAD_BIT(c) : COOP_CAP_LOST_BIT(c))) != 0;
    }
    if (p == 0 || coop_cap_retail())
        return 0;
    c = p->m_character;
    if (c >= COOP_CAP_CHARS)
        return 0;
    return ((toad ? s_cap_toad : s_cap_lost) >> c) & 1;
}
/* the game sets (on) or clears a bit of p's */
static void coop_cap_write_of(daPly_c *p, int toad, int on) {
    u32 c, fb;
    u8 *m, was;
    if (g_game_mode == 1)
        return;
    if (coop_cap_retail()) { /* alone, a menu: the file, as retail */
        c = g_save_block.file.m_character;
        fb = toad ? COOP_CAP_TOAD_BIT(c) : COOP_CAP_LOST_BIT(c);
        if (c < COOP_CAP_CHARS && (p == 0 || p == g_players[0]))
            g_save_block.file.file_flags = on ? g_save_block.file.file_flags | fb : g_save_block.file.file_flags & ~fb;
        return;
    }
    if (p == 0)
        return;
#if COOP_NOLS
    if (p != g_players[0])
        return; /* (another player's bits: its own console's, its records bring them) */
#endif
    c = p->m_character;
    if (c >= COOP_CAP_CHARS)
        return;
    fb = toad ? COOP_CAP_TOAD_BIT(c) : COOP_CAP_LOST_BIT(c);
    if (p == g_players[0]) /* our own: the file (its records give it to the others) */
        g_save_block.file.file_flags = on ? g_save_block.file.file_flags | fb : g_save_block.file.file_flags & ~fb;
    if (toad && on)
        return; /* (the Toad's bit is set by its owner's return alone: the others learn it from the records) */
    m = toad ? &s_cap_toad : &s_cap_lost;
    was = *m;
    *m = (u8)(on ? was | (1u << c) : was & ~(1u << c));
    s_cap_wf[c] = s_sync.F;
    if (*m != was)
        coop_log(293, (int)(p->m_player_no & 3) << 4 | (int)c, toad, on);
}
/* the hooks (coop_boss_hooks): the save file's cap functions */
extern "C" int coop_cap_has_lost(void) { return coop_cap_bit_of(coop_cap_who(), 0); }
extern "C" void coop_cap_lose(void) { coop_cap_write_of(coop_cap_who(), 0, 1); }
extern "C" void coop_cap_regain(void) {
    daPly_c *p = coop_cap_who();
    coop_cap_write_of(p, 0, 0);
    coop_cap_write_of(p, 1, 0);
}
extern "C" int coop_cap_toad_has(void) { return coop_cap_bit_of(coop_cap_who(), 1); }
extern "C" void coop_cap_toad_set(void) {
    daPly_c *p = coop_cap_who();
    if (p == g_players[0]) /* (a copy's spawn never: its owner's return) */
        coop_cap_write_of(p, 1, 1);
}
extern "C" void coop_cap_toad_clear(void) { coop_cap_write_of(coop_cap_who(), 1, 0); }
/* daPly_c::has_no_cap, its own player's bit */
extern daPly_c::MachineState st_ending_fly;
extern "C" int coop_has_no_cap(daPly_c *p) {
    if (g_current_sublevel == SUBLEVEL_HABATAKE)
        return 0;
    if (g_game_mode != 2 && (u32)p->m_state != (u32)&st_ending_fly && g_game_mode != 1 && coop_cap_bit_of(p, 0))
        return 1;
    if (p->create_param == PLAYER_CHAR_YOSHI)
        return 0;
    return p->m_has_no_cap != 0;
}
/* daPly_c::is_collecting_cap, and who an actor asked it of (coop_cap_who) */
extern "C" int coop_is_collecting_cap(daPly_c *p) {
    u16 v = p->m_cap_flags;
    if (coop_native_running() && COOP_HOT.nsCur != (dActor_c *)p) {
        s_cap_hint = p;
        s_cap_hint_actor = COOP_HOT.nsCur;
        s_cap_hint_f = s_sync.F;
    }
    return v != 0 && (v & 7) < 5;
}
/* daPly_c::take_damage: its own bit (the 1.5x of a capless player), whoever hurts it */
static u32 s_take_damage_t[4];
#if COOP_NOLS
extern "C" int coop_g7a_guarded(const daPly_c *p); /* (coop_world/w_g7a.inc) */
#endif
/* (Thumb: the code buffer called through a volatile pointer, a BLX register, HOOKS.md « thumb » case 4;
   take_damage returns by bx lr only) */
extern "C" int coop_take_damage(daPly_c *p, int damage, int do_pre) {
    int (*volatile fn)(daPly_c *, int, int) = (int (*)(daPly_c *, int, int))(void *)s_take_damage_t;
    daPly_c *was = s_cap_force;
    int r;
#if COOP_NOLS
    if (coop_g7a_guarded(p))
        return 0; /* a puppet: its own console hurts it (G7a) */
#endif
    s_cap_force = p;
    r = fn(p, damage, do_pre);
    s_cap_force = was;
    return r;
}
/* our record for frame f: our player's bit for f (lost on even frames, the Toad's on odd ones) */
static void coop_cap_put(CoopLinkStepIn *r, s32 f) {
    u32 c;
    if (g_players[0] == 0 || (r->keys & COOP_IN_REPAIR) || g_game_mode == 1)
        return;
    c = g_players[0]->m_character;
    if (c < COOP_CAP_CHARS && (g_save_block.file.file_flags & ((f & 1) ? COOP_CAP_TOAD_BIT(c) : COOP_CAP_LOST_BIT(c))))
        r->keys |= COOP_IN_CAP;
}
/* The Toad holding caps (variant 1): a cap in its hands while a player of
   the session has its cap there, none else (made at its init for our player
   alone). The same frame on every console: the records' bits. */
static void coop_cap_toad_fix(void) {
    dActor_c *a = 0;
    u32 m = s_cap_toad & 7, c = 0;
    s_cap_toad_seen = (u8)(m | 0x80);
    while (c < COOP_CAP_CHARS - 1 && !((m >> c) & 1))
        c++;
    while ((a = dActor_c::find_with_actor_id(PROFILE_KINOPIO, a)) != 0) {
        daKinopio_c *t = (daKinopio_c *)a;
        dActor_c *held;
        if (t->m_variant != 1 || a->should_be_killed)
            continue;
        held = t->m_cap_unique_id != 0 ? dActor_c::find_with_id(t->m_cap_unique_id) : 0;
        if (m != 0 && held == 0) {
            held = dActor_c::spawn(PROFILE_OBJ_MARIO_CAP, KINOPIO_CAP_TYPE_DORMANT | c << KINOPIO_CAP_CHARACTER_SHIFT,
                                   a->m_pos, 0, a->m_area_id, -1);
            t->m_cap_unique_id = held != 0 ? held->unique_id : 0;
            coop_log(295, s_sync.F, 1, (int)c);
        } else if (m == 0 && held != 0) {
            held->mark_for_destruction();
            t->m_cap_unique_id = 0;
            coop_log(295, s_sync.F, 0, 0);
        }
    }
}
/* slot's player's bit (toad: the Toad's) as one of its records gives it */
static void coop_cap_bit_in(int slot, u32 c, int toad, u32 on) {
    u8 *m = toad ? &s_cap_toad : &s_cap_lost, was = *m;
    *m = (u8)(on ? was | (1u << c) : was & ~(1u << c));
    if (*m != was)
        coop_log(293, slot << 4 | (int)c, toad | 2, (int)on);
}
#if COOP_NOLS
static CoopSyncMember *coop_sync_member_of(int slot); /* (session.inc) */
#endif
/* Frame F's record of slot's player (frame.inc, every slot, in order): its bit
   for F. A new session starts from our own bits alone. */
static void coop_cap_record(int slot, s32 F, const CoopLinkStepIn *in) {
    u32 c, o;
    if (!s_cap_ok || s_cap_epoch != s_sync.epoch || F < s_cap_F) {
        int k;
        s_cap_ok = 1;
        s_cap_epoch = s_sync.epoch;
        s_cap_lost = s_cap_toad = 0;
        s_cap_toad_seen = 0;
        for (k = 0; k < COOP_MAX_PLAYERS; k++)
            s_cap_rc[k] = 255;
        for (k = 0; k < COOP_CAP_CHARS; k++)
            s_cap_wf[k] = -1000;
        c = g_players[0] != 0 ? g_players[0]->m_character : COOP_CAP_CHARS;
        if (c < COOP_CAP_CHARS && g_game_mode != 1) {
            if (g_save_block.file.file_flags & COOP_CAP_LOST_BIT(c))
                s_cap_lost = (u8)(1u << c);
            if (g_save_block.file.file_flags & COOP_CAP_TOAD_BIT(c))
                s_cap_toad = (u8)(1u << c);
        }
    }
    s_cap_F = F;
    if ((slot != 0 && F < COOP_LS_MEET) || !(in->touch & COOP_IN_HAS_PLAYER))
        return; /* (a member's records before the meeting: not this session's) */
    c = (in->touch >> COOP_IN_CHAR_SHIFT) & COOP_IN_CHAR_MASK;
    if (c != s_cap_rc[slot]) { /* its character changed (a door): the old one's bits are no one's */
        o = s_cap_rc[slot];
        if (o < COOP_CAP_CHARS) {
            s_cap_lost &= (u8)~(1u << o);
            s_cap_toad &= (u8)~(1u << o);
        }
        s_cap_rc[slot] = (u8)c;
    }
#if COOP_NOLS
    if (slot != 0) {
        /* its newest record (`in`), at its own frame pm->last: a member keeps that one alone (COOP_NS_IN 1). Its
           two newest were read here as in[f & 31], past the end of in[1], into the member's next fields: bits
           made up, the other players' caps flickered on the model, the map and the icons */
        const CoopSyncMember *pm = coop_sync_member_of(slot);
        if (c >= COOP_CAP_CHARS || pm == 0 || pm->last < 0 || (in->keys & COOP_IN_REPAIR))
            return;
        coop_cap_bit_in(slot, c, (int)(pm->last & 1), (in->keys & COOP_IN_CAP) != 0);
        return;
    }
#endif
    if (c >= COOP_CAP_CHARS || (in->keys & COOP_IN_REPAIR) || F - s_cap_wf[c] <= COOP_CAP_WINDOW)
        return;
    coop_cap_bit_in(slot, c, (int)(F & 1), (in->keys & COOP_IN_CAP) != 0);
}
/* after every slot's record of frame F */
static void coop_cap_frame(s32 F) {
    if (s_cap_ok && (F == COOP_CAP_TOAD_FIRST_FIX || (s_cap_toad_seen & 0x80 && (s_cap_toad_seen & 7) != (s_cap_toad & 7))))
        coop_cap_toad_fix();
}
