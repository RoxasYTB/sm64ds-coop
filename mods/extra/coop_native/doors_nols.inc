/* coop_native.cpp's part (doors.inc's end): the doors with no lockstep
   (COOP_NOLS, 1.4: WP-P). One translation unit: not built alone. The star
   gates' part is coop_door.cpp's, the castle's trapdoor CASTLE_1F's level
   package (coop_world/w_trap.inc).

   Each console runs its doors for its own player alone, with their retail
   code (calculate_relative_player_pos reads g_players[0]): the opener's
   console decides its swing, its unlock, its character change. The frame
   after a swing starts its door sends one event (COOP_WEV_CLASS on the
   door's id, code COOP_WDC_SWING): its kind (1 plain, 2 the character
   change), its start on the level clock (coop_world_clock: the leaf's frame
   is the clock since; its leaf's frame then too, the start from there while
   the two clocks are not the authority's yet), its variant. Every other console shows it on its own
   copy (coop_wd_show: no player method, the puppet goes through on its
   truths): the leaf at the opener's frame now, both rooms shown, the
   sounds; a character change stays shut once swung, till the same player's
   walk out comes (its own swing), COOP_WD_HOLD frames at most.
   The door is this console's player's again as soon as it stands in front
   of it, unlocked (coop_door_plain): its own swing from there (coop_wd_join:
   the retail sequence for it, the far room at its own swing's end), the
   leaf kept where it is if the other one's is COOP_WD_KEEP frames old at
   most. Another one's swing that comes while ours goes on shows once ours
   is over and the leaf shut a frame, from its frame then (its player still
   in the doorway); a later one's through a plain door another one's shows
   takes it over, the leaf held till it comes to it (x84). A shown leaf never jumps ahead: it starts shut, then
   opens to its swing's frame COOP_WD_CATCH frames a frame at most, so a
   late one (a late event, a held swing) catches it up (coop_wd_show,
   coop_wd_drive). A shown swing whose player goes (into another level:
   its slot dropped, the world off with it) plays on to shut on the level
   clock, which runs on, before the door is ours again, by this step also
   once the session stops (coop_sync_cull), never the retail's swing (it
   would end it on our player: the camera behind ours, its rooms): no
   longer snapped shut (coop_doors_drop_slot) the frame its player went
   through the castle's door, wide open on its own screen till its fade. Its
   message (a star door it cannot open yet) gives way to another
   player's swing, as in 1.3.9 (FIXES.md DOORMSG); its unlock, its change
   and its character intro do not.
   Two players becoming one character at once (issue #54: the two leaves of
   a character door, each pushed before the other's event came): the change
   that started first on the level clock keeps it (then the lowest aid), on
   every console alike from the same two events; the other one's door turns
   white (the empty room) before its swap; the claims are the castle's
   part's (coop_door.cpp: coop_wchar_*). The records' rule
   (coop_rec_chars_end) stays for a change that came too late for that.
   The doors and star gates have no death table id (load_door_objects
   spawns them with -1): they get one here, 511 down in their order (class,
   x, z, y), the same on every console (COOP_WID_DOORS, coop_world.h).
   pad_146[0]: 1 | (slot - 1) << 4 while another player's swing shows
   (doors.inc's marker: coop_doors_drop_slot closes it), pad_146[1] the
   rooms shown before it. Log 73: F, 21 sent / 22 shown / 23 joined /
   24 white (a change lost) / 25 shut / 27 ids, its kind or count. */
#if COOP_NOLS
#include "coop_world.h"
extern "C" char s_open_close_near_end_state[]; /* arriving through it (the leaf from near its end) */
extern "C++" void show_area(int idx);
#define COOP_WD_N 64       /* doors and star gates shared in a level (ids 511 down) */
#define COOP_WD_HOLD 300   /* frames a character change stays shut, waiting for its walk out */
#define COOP_WD_KEEP 8     /* frames: another one's swing joined this early keeps its leaf */
#define COOP_WD_CATCH 4    /* frames a frame at most a shown leaf moves ahead: a late swing's leaf catches up, never jumps */
#define COOP_WDC_SWING 1   /* COOP_WEV_CLASS code: a door's swing (w_door.inc) */
#define COOP_WD_SANE 60    /* frames on the way at most: a start further on the level clock is not ours (not agreed yet) */
/* lab counters (/api/mem at the xMAP's address): 0 swings sent, 1 taken,
   2 shown, 3 joined, 4 merged (ours swung already), 5 dropped (over, busy),
   6 changes lost (white), 7 walk-outs shown, 8 holds timed out, 9 gates
   sent, 10 gates taken, 11 gates shown, 12 gates joined or held open,
   13 traps sent, 14 traps taken, 15 id builds. lag: 0 frames late at
   show (sum), 1 shows, 2 the most, 3 id clashes, 4 starts from the leaf's
   frame (the level clock not agreed yet) */
#if COOP_DEBUG
extern "C" u32 g_coop_wdoor_st[16], g_coop_wdoor_lag[5];
u32 g_coop_wdoor_st[16], g_coop_wdoor_lag[5];
#define WDST(i) (g_coop_wdoor_st[i]++)
#define WDLAG(i) (g_coop_wdoor_lag[i]++)
/* each shared door's and gate's look at its step (by rank: 511 - its id):
   the leaf's frame (a gate: how far open, units / 4), what shows (0 shut,
   1 our swing, 2 our change, 3 our arrival, 4 + another's: 5 swing, 6
   change, 7 shut; a gate 1 ours, 5 another's), our clock's low byte */
extern "C" u8 g_coop_wdoor_view[64][4];
u8 g_coop_wdoor_view[64][4];
#else
#define WDST(i) ((void)0)
#define WDLAG(i) ((void)0)
#endif
#pragma push
#pragma thumb on /* (a few doors a frame: half the bytes) */
/* a shared door's own state: in its actor, where m_horz_speed and
   m_vert_accel are (a door never moves: nothing reads them), so nothing
   resident but s_wd */
struct CoopWDoor {
    u8 st, lf;  /* our step's last look: 0 none of ours, 1 swing, 2 change, 3 arrival; the leaf's frame then */
    u8 sk, sa;  /* another one's shown: 0 none, 1 swing, 2 change, 3 shut (its walk out to come); its aid */
    s16 sT;     /* its start on our level clock (low 16 bits) */
    u16 hold;   /* frames shut (sk 3); sk 0, 1-2: another one's swing to show once ours is over; sk 1: a later one's wait (x84) */
};
typedef char CoopWDoorFits[sizeof(CoopWDoor) == 8 ? 1 : -1]; /* (game_actor.h: m_horz_speed, then m_vert_accel) */
static struct { u32 uid; u8 n, pad[3]; } s_wd; /* the newest door or gate when numbered; how many have ids */
/* the castle's character doors (issue #54: coop_door.cpp): a member's
   claim on a character (c -1: none; aid -1: everyone's), and whether one
   comes after another's (then none) */
extern "C" void coop_wchar_set(int aid, int c, s16 T);
extern "C" int coop_wchar_lost(int aid, int c);

/* ---- ids ---- */
static int coop_wd_before(const dActor_c *a, const dActor_c *b) {
    if (a->actor_id_value != b->actor_id_value)
        return a->actor_id_value < b->actor_id_value;
    if (a->m_pos.x != b->m_pos.x)
        return a->m_pos.x < b->m_pos.x;
    if (a->m_pos.z != b->m_pos.z)
        return a->m_pos.z < b->m_pos.z;
    return a->m_pos.y < b->m_pos.y;
}
/* the doors, then the star gates, after a (0: the first) */
static dActor_c *coop_wd_next(dActor_c *a) {
    int g = a != 0 && a->actor_id_value == PROFILE_STAR_GATE;
    a = dActor_c::find_with_actor_id(g ? PROFILE_STAR_GATE : PROFILE_DOOR, a);
    return a == 0 && !g ? dActor_c::find_with_actor_id(PROFILE_STAR_GATE, 0) : a;
}
/* who: a door or gate with no id yet (a new level's): all of them numbered
   again (each one's rank: how many come before it), unless it was there
   when they last were (left out: a clash, too many) */
extern "C" void coop_wd_ids(const dActor_c *who) {
    dActor_c *a, *b;
    u32 top = 0;
    int n = 0, r;
    if (s_wd.uid != 0 && who->unique_id <= s_wd.uid)
        return;
    for (a = coop_wd_next(0); a != 0; a = coop_wd_next(a)) {
        if (a->unique_id > top)
            top = a->unique_id;
        n += !a->should_be_killed;
    }
    s_wd.uid = top;
    s_wd.n = 0;
    coop_wchar_set(-1, -1, 0);
    WDST(15);
    for (a = dActor_c::next_after(0); a != 0 && n <= COOP_WD_N; a = dActor_c::next_after(a))
        if (a->actor_id_value != PROFILE_DOOR && a->actor_id_value != PROFILE_STAR_GATE && a->m_death_table_id >= COOP_WID_DIDS - n &&
            a->m_death_table_id < COOP_WID_DIDS)
            n = COOP_WD_N + 1; /* another object's id */
    if (n > COOP_WD_N) {
        WDLAG(3);
        coop_log(73, s_sync.F, 27, -1);
        return; /* none shared in this level */
    }
    for (a = coop_wd_next(0); a != 0; a = coop_wd_next(a)) {
        if (a->should_be_killed)
            continue;
        for (r = 0, b = coop_wd_next(0); b != 0; b = coop_wd_next(b))
            r += b != a && !b->should_be_killed && coop_wd_before(b, a);
        a->m_death_table_id = (s16)(COOP_WID_DIDS - 1 - r);
        if (a->actor_id_value == PROFILE_DOOR)
            MI_CpuClear8(&a->m_horz_speed, sizeof(CoopWDoor)); /* (its state: none yet) */
    }
    s_wd.n = (u8)n;
    coop_log(73, s_sync.F, 27, n);
}
static int coop_wd_rank(const dActor_c *a) { return COOP_WID_DIDS - 1 - a->m_death_table_id; }
static CoopWDoor *coop_wd_of(const dActor_c *a) { /* (a door: its state; 0, not shared) */
    int r = coop_wd_rank(a);
    return a->actor_id_value == PROFILE_DOOR && a->m_death_table_id >= 0 && r >= 0 && r < s_wd.n
               ? (CoopWDoor *)&((dActor_c *)a)->m_horz_speed : 0;
}

/* ---- the swing ---- */
static s32 coop_wd_age(s16 T) { /* frames since T on the level clock */
    s32 n = (s16)(u16)((u16)coop_world_clock() - (u16)T);
    return n < 0 ? 0 : n;
}
static s32 coop_wd_last(daDoor_c *d) { return (s32)d->m_model.get_frame_count() - 1; }
static void coop_wd_send(daDoor_c *d, int kind, s32 lf) {
    CoopWorldEv e;
    u16 T = (u16)(coop_world_clock() - lf);
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = coop_world_wid(d);
    e.arg[0] = COOP_WDC_SWING;
    e.arg[1] = (u8)kind;
    e.arg[2] = (u8)T;
    e.arg[3] = (u8)(T >> 8);
    e.arg[4] = (u8)d->create_param;
    e.arg[5] = (u8)(d->m_scale.z < 0); /* (its side: the room it goes to) */
    e.arg[6] = (u8)(lf > 255 ? 255 : lf);
    e.arg[7] = (u8)g_current_sublevel;
    if (e.wid != COOP_WID_NONE && coop_world_send(&e))
        WDST(0);
    if (kind == 2 && d->m_key_model_idx >= 1 && d->m_key_model_idx <= 3 && d->create_param != 13)
        coop_wchar_set(coop_world_me(), d->m_key_model_idx - 1, (s16)T); /* (our claim, as sent) */
    coop_log(73, s_sync.F, 21, kind);
}
/* another player's swing on d from now: the leaf where it is there */
static void coop_wd_show(daDoor_c *d, CoopWDoor *e, int kind, int aid, s16 T, int var) {
    s32 n = coop_wd_age(T), last = coop_wd_last(d);
#if COOP_DEBUG
    g_coop_wdoor_lag[0] += (u32)n;
    g_coop_wdoor_lag[1]++;
    if ((u32)n > g_coop_wdoor_lag[2])
        g_coop_wdoor_lag[2] = (u32)n;
#endif
    if (d->pad_146[0] == 0)
        d->pad_146[1] = (u8)((is_area_showing((s8)d->m_angle.x) ? 1 : 0) | (is_area_showing((s8)d->m_angle.z) ? 2 : 0));
    show_area((s8)d->m_angle.x);
    show_area((s8)d->m_angle.z);
    d->m_state = kind == 2 ? s_char_change_state : s_open_close_state; /* (no enter: nothing of the player's, no camera) */
    d->m_timer = 0;
    if (d->m_key_model_idx >= 1 && d->m_key_model_idx <= 3 && (var == 13 || (var >= 9 && var <= 11)))
        d->create_param = (u32)var; /* (a character door: what it gives there) */
    d->m_model.speed = FX32_ONE;
    if (n > last)
        n = last;
    e->sk = (u8)(kind == 2 && n >= last ? 3 : kind);
    if (n < last)
        n = 0; /* (from shut, no jump: coop_wd_drive opens it to its frame, COOP_WD_CATCH frames a frame; one over shows over) */
    d->m_model.curr_frame = n << 12;
    if (n < 6)
        play_bank3_sound_at_position(d->create_param == 16 ? 6 : 4, &d->m_cam_space_pos);
    d->pad_146[0] = (u8)(1 | ((coop_slot_of_aid(aid) - 1) & 3) << 4);
    e->sa = (u8)aid;
    e->sT = T;
    e->hold = 0;
    WDST(2);
    coop_log(73, s_sync.F, 22, kind);
}
static void coop_wd_close(daDoor_c *d, CoopWDoor *e) {
    if (e->sk >= 2)
        coop_wchar_set(e->sa, -1, 0); /* (its change here over) */
    d->m_state = s_stay_closed_state;
    d->pad_146[0] = 0;
    e->sk = 0;
    e->hold = 0;
    coop_door_rooms(d); /* not change_area: ours */
}
/* a shown swing, each frame: the leaf from the clock, its sounds (its player gone, a swing plays on to shut). 0: over */
static int coop_wd_drive(daDoor_c *d, CoopWDoor *e) {
    s32 last = coop_wd_last(d), was = d->m_model.curr_frame >> 12, n;
    daPly_c *q = coop_world_player(e->sa);
    int c = d->m_key_model_idx - 1;
    if (q == 0 && e->sk != 1) {
        coop_wd_close(d, e);
        return 0; /* (it left: a change shut, not waiting for its walk out) */
    }
    if (!daDoor_c::is_kuppa_msg_bgm_over())
        daDoor_c::fade_out_kuppa_msg_bgm(); /* (our message's music, when the door left it for this) */
    if (e->sk == 3) {
        if (++e->hold < COOP_WD_HOLD)
            return 1;
        WDST(8);
        coop_wd_close(d, e);
        return 0;
    }
    n = coop_wd_age(e->sT);
    if (n > last)
        n = last;
    if (e->hold != 0 && n < was && ++e->hold < COOP_WD_HOLD)
        n = was; /* (x84: a later one's swing took it over, coop_wdoor_take: the leaf where it is till that swing
                    comes to it. hold is 0 in any other shown swing: coop_wd_show, and sk 3's own count returned) */
    if (n > was + COOP_WD_CATCH)
        n = was + COOP_WD_CATCH; /* (behind its swing: catching up, no jump) */
    d->m_model.curr_frame = n << 12;
    if (e->sk == 2 && d->create_param != 13 && coop_wchar_lost(e->sa, c)) {
        d->create_param = 13; /* (issue #54) another's change came first: the empty room for this one, as there */
        coop_log(73, s_sync.F, 24, c);
    }
    if (q != 0 && d->m_key_model_idx != 0 && e->sk == 1 && was < last - 28 && n >= last - 28) { /* (st_open_close_main: the walk out's voice) */
        if (d->create_param != 13)
            Audio::play_char_voice(q->m_character, 33, d->m_cam_space_pos);
        else
            q->play_mamma_mia_sound();
    }
    if (n < last)
        return 1;
    play_bank3_sound_at_position(d->create_param == 16 ? 7 : 5, &d->m_cam_space_pos);
    if (e->sk == 2) {
        e->sk = 3; /* shut: its change there, then its walk out */
        e->hold = 0;
        coop_log(73, s_sync.F, 25, 0);
        return 1;
    }
    coop_wd_close(d, e);
    return 0;
}
/* our player in front of a door another one's swing holds: through it too, its own swing */
static int coop_wd_join(daDoor_c *d, CoopWDoor *e, daPly_c *p0) {
    s32 lf = d->m_model.curr_frame >> 12;
    void *to;
    if (COOP_DOOR_PASSING(p0) || !coop_door_plain(d))
        return 0;
    coop_door_rel(d, p0);
    if (!d->is_in_front_of_player(p0))
        return 0;
    coop_door_variant(d, p0, s_four ? 0 : g_players[1]);
    to = d->m_key_model_idx != 0 ? s_char_change_state : s_open_close_state;
    d->m_state = s_stay_closed_state;
    if (d->try_open_door(to, p0) == 0) {
        d->m_state = s_open_close_state;
        d->m_model.curr_frame = lf << 12;
        return 0;
    }
    if (to == (void *)s_open_close_state && lf <= COOP_WD_KEEP)
        d->m_model.curr_frame = lf << 12; /* (its leaf where it was) */
    d->pad_146[0] = 0;
    e->sk = 0;
    e->hold = 0; /* (x84's hold: ours now) */
    WDST(3);
    coop_log(73, s_sync.F, 23, lf);
    return 1;
}
/* (w_door.inc) another player's swing (COOP_WEV_CLASS on a door) */
extern "C" void coop_wdoor_take(dActor_c *a, int from, const u8 *arg) {
    daDoor_c *d = (daDoor_c *)a;
    CoopWDoor *e = coop_wd_of(a);
    int kind = arg[1], var = arg[4], c;
    s16 T = (s16)(u16)(arg[2] | arg[3] << 8);
    s32 n = coop_wd_age(T), lf = arg[6];
    void *st = d->m_state;
    if (e == 0 || arg[0] != COOP_WDC_SWING || (s8)arg[7] != g_current_sublevel || (kind != 1 && kind != 2) ||
        (u32)from >= COOP_MAX_PLAYERS || from == coop_world_me() || coop_world_player(from) == 0)
        return;
    WDST(1);
    /* its change: its claim, as sent (the same numbers on every console); its walk out: none */
    coop_wchar_set(from, kind == 2 && var >= 9 && var <= 11 ? var - 9 : -1, T);
    if (n < lf || n > lf + COOP_WD_SANE) {
        n = lf + 2; /* its clock or ours not the authority's yet: its leaf's frame then, and the way */
        WDLAG(4);
    }
    T = (s16)(coop_world_clock() - n); /* (its start on our clock) */
    if (d->pad_146[0] != 0 && e->sk != 0) { /* another one's shown already */
        if (e->sa == from) {
            if (kind == 1 && e->sk >= 2)
                WDST(7); /* its walk out */
            coop_wd_show(d, e, kind, from, T, var);
        } else if (kind == 1 && e->sk == 1 && d->m_key_model_idx == 0 && n < coop_wd_age(e->sT)) {
            /* (x84, 3 and 4 players) a later swing of another one through the door one's shows: the leaf on to its
               end, held meanwhile (coop_wd_drive). Dropped, the leaf shut at the first one's end on the second one
               still in the doorway here, who walked through it shut */
            goto later;
        } else {
            WDST(4);
        }
        return;
    }
    if (st != (void *)s_stay_closed_state && st != (void *)s_talking_to_player_state && st != (void *)s_wait_state) {
        c = st == (void *)s_open_close_state || st == (void *)s_char_change_state || st == (void *)s_open_close_near_end_state;
        WDST(c ? 4 : 5);
        if (c && kind == 1) { /* (its swing then, from where it is: once ours is over, coop_door_step_nols) */
        later:
            e->sa = (u8)from;
            e->sT = T;
            e->hold = 1;
        }
        return; /* ours: its swing, its unlock, its intro go on */
    }
    if (kind == 1 && n >= coop_wd_last(d)) {
        WDST(5);
        return; /* over there already */
    }
    coop_wd_show(d, e, kind, from, T, var);
}
/* our char change before its swap: the white door if another's came first */
static void coop_wd_change(daDoor_c *d) {
    int c = d->m_key_model_idx - 1;
    if (c < 0 || c > 2 || d->create_param == 13 || d->m_model.finished() != 0)
        return; /* (white already, or its swap done) */
    if (g_players[0] != 0)
        coop_door_claim(d, g_players[0]); /* (issue #54: another record holds it) */
    if (d->create_param == 13) {
        coop_wchar_set(coop_world_me(), -1, 0);
        return;
    }
    if (coop_wchar_lost(coop_world_me(), c)) {
        d->create_param = 13; /* another one's change came first: the empty room */
        WDST(6);
        coop_log(73, s_sync.F, 24, c);
    }
}
static int coop_door_step_nols(dActor_c *a) {
    daDoor_c *d = (daDoor_c *)a;
    daPly_c *p0 = g_players[0];
    CoopWDoor *e;
    void *st;
    s32 lf;
    int code = 0;
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 1; /* before_behavior's own gate stops it */
    coop_door_flag(d);
    /* (Discord, 27/12) our Yoshi at a big key door, a player in its mouth: the key turned in the lock, it waits
       for the door (st_no_control, step WAIT_FOR_BIG_DOOR), whose try_open_door (can_enter_door) asks it to swallow
       first: change_state(st_swallow), a player's spit, which st_no_control refuses (change_state, m_is_no_control).
       It stood there for good. The player comes out first, as release_held_and_mouth_objs spits one (its console
       told), and the door takes our Yoshi in. */
    if (p0 != 0 && p0->m_obj_in_mouth != 0 && p0->m_obj_in_mouth->actor_id_value == PROFILE_PLAYER && p0->m_is_opening_big_door != 0 &&
        p0->m_state_step == PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR && p0->is_state_no_control())
        p0->release_held_and_mouth_objs(0);
    if (a->m_death_table_id < 0)
        coop_wd_ids(a);
    e = coop_wd_of(a);
    if (e == 0 || !coop_world_on()) {
        if (e != 0 && d->pad_146[0] != 0 && coop_wd_drive(d, e))
            return 2; /* (another one's swing, its player gone with the world: on to shut first, not the retail's) */
        return 1; /* alone: the retail door */
    }
    if (d->pad_146[0] == 0)
        e->sk = 0; /* (closed meanwhile: coop_doors_drop_slot) */
    st = d->m_state;
    lf = d->m_model.curr_frame >> 12;
#if COOP_DEBUG
    {
        u8 *v = g_coop_wdoor_view[coop_wd_rank(a) & 63];
        v[0] = (u8)(lf > 255 ? 255 : lf);
        v[1] = (u8)(d->pad_146[0] != 0 ? 4 + e->sk : e->st);
        v[2] = (u8)coop_world_clock();
        v[3] = (u8)coop_wd_rank(a);
    }
#endif
    if (d->pad_146[0] == 0)
        code = st == (void *)s_open_close_state ? 1 : st == (void *)s_char_change_state ? 2 : st == (void *)s_open_close_near_end_state ? 3 : 0;
    if (code != 0 && (code != e->st || lf < e->lf))
        coop_wd_send(d, code == 2 ? 2 : 1, lf); /* ours, new: out */
    if (code == 0 && e->hold != 0 && d->pad_146[0] == 0 && st == (void *)s_stay_closed_state) {
        if (e->st != 0) {
            e->hold = 2; /* ours over: the leaf shut this frame */
        } else if (e->hold == 2) {
            e->hold = 0; /* then another one's swing that came meanwhile, from where it is, if its player is not
                            past the leaf yet (st_open_close_main's camera behind it, 24 frames before the end) */
            if (coop_world_player(e->sa) != 0 && coop_wd_age(e->sT) < coop_wd_last(d) - 24)
                coop_wd_show(d, e, 1, e->sa, e->sT, (int)d->create_param);
        }
    }
    if (e->st == 2 && code != 2 && (u32)(d->m_key_model_idx - 1) <= 2)
        coop_wchar_set(coop_world_me(), -1, 0); /* (our change done) */
    e->st = (u8)code;
    e->lf = (u8)(lf > 255 ? 255 : lf);
    if (code == 2)
        coop_wd_change(d);
    if (d->pad_146[0] != 0) { /* another one's shown */
        if (e->sk == 0) {
            coop_wd_close(d, e); /* (a 1.3.9 marker: none of ours) */
            return 1;
        }
        if (e->sk == 1 && p0 != 0 && coop_wd_join(d, e, p0))
            return 1;
        return coop_wd_drive(d, e) ? 2 : 1;
    }
    if (st == (void *)s_stay_closed_state && p0 != 0 && g_door_character_intro_active == 0) {
        coop_door_rel(d, p0); /* ours in front: the variant first (the retail door then sees it there) */
        if (d->is_in_front_of_player(p0)) {
            coop_door_variant(d, p0, s_four ? 0 : g_players[1]);
            if (d->create_param == 13 && (u32)(d->m_key_model_idx - 1) <= 2) {
                /* (issue #54) the white door: straight into the empty room. Variant 13 is the retail's
                   rabbit-key door: its lock would show the rabbits' message, or unlock it with key 6 */
                d->try_open_door(s_char_change_state, p0);
                return 2;
            }
        }
    }
    return 1;
}

#pragma pop
#endif
