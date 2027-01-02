/* coop_native.cpp's part: doors under native sync. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- Doors under native sync (daDoor_c, ov100) ----
   The retail door serves g_players[g_local_player_id] only
   (calculate_relative_player_pos), so a player went through a door on its own
   console only: there the door's try_open_door put it in NoControl kind 7
   (can_enter_door: the push/pull animation on root motion, no ground or body
   collision), place_player snapped it 100 units from the door and the swing's
   end gave it the far room (m_area_id). Its copy on the other console never got
   any of it: it walked on with its inputs, a puppet of the truths
   (coop_sync_fix hold) until its owner's door sequence ended, and drifted.
   A plain door (no star, key or character left to settle: those stay this
   console's player's, as before) now takes whichever player is in front of
   it first, by aid, on every console alike, and stays with it to the end of
   the swing. The other player's swing leaves this console's view alone: its
   camera bits 0xc00, the rooms shown (put back at the end), change_area and
   go_behind_player. pad_146[0] is 1 while the door swings for g_players[1]
   (actors are zeroed at birth; bits 4-5: the slot - 1 it swings for, the
   4-player mode's 2 and 3), pad_146[1] which of its two rooms were showing
   before. Returns 1 to run the retail Behavior (this console's player), 2 when
   the door was run here. Log 73: F, 1 opened / 2 done / 3 dropped, the area.
   The character doors (m_key_model_idx 1..3, and the white one, 5) too, once
   unlocked and with no character intro running (the latch): their variant
   (the reserved door, coop_char_doors, is the white one) is set from the
   passing player and the other one, both consoles alike; for the other
   player st_char_change_main runs here (coop_door_change: the swap through
   Coop_SetPeerChar, without our 2D sounds and music) and then the swing out. */
#include "game/actors/object/door.h"
#include "audio/sound_player.h"
extern "C" char s_char_change_state[]; /* the character change */
extern "C" char s_unlocking_with_star_state[], s_unlocking_with_key_state[]; /* unlocking with a star / a key */
extern "C++" unsigned char count_stars(void);
extern "C" u8 s_key_model_characters[];   /* by m_key_model_idx - 1: the character behind the door */
extern "C" unsigned char dec_if_above0_byte(unsigned char *);
extern "C" void vec3_sub(FxVec3 *, const FxVec3 *, const FxVec3 *); /* (math/CalcLib.h: its vec3_dist clashes with ours) */
extern "C" void vec3_rotate_y_and_translate(FxVec3 *, const FxVec3 *, short, const FxVec3 *);
extern "C" char s_stay_closed_state[], s_open_close_state[]; /* closed / swinging */
extern "C" char s_talking_to_player_state[], s_wait_state[]; /* our player's message / its music's end */
extern "C" s8 g_door_variant_table[]; /* DoorVariantInfo[19], 16 bytes: stars_needed +8, key_index +9, flag_shift +0xa */
extern "C" u8 g_door_character_intro_active;   /* the character-intro latch */
extern "C++" FxVec3 g_zero_vector3;
extern "C++" void hide_area(int idx);
extern "C++" s8 g_current_area_id;
extern "C++" void play_bank3_sound_at_position(unsigned int a, const FxVec3 *b);
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern SharedFileRef g_power_star_get_animation_file, g_power_star_swim_get_animation_file; /* the star's pose (under water) */
/* The other player's star (coop_star_other): what state_collect_begin/Hold/Talk
   show of it, nothing else (no sound object, camera, music, message, save):
   on the player, at scale 1 (3 mega), the pose playing and its sparkles
   (spawn_collect_effects, till the pose ends; its effects' ids cleared first,
   as Collect does: a flight's trail not taken for them), while the player is
   in that dance's no-control state; then it goes (or after 5 s if the dance
   never comes, or when the session ends). A star of a level with words after
   its dance (PLAYER_NOCTRL_STAR_STAY: the castle's, Bowser's levels', the
   character rooms') stays on after it while its owner is held by its save's
   and its star count's messages (state_save_message: G7a's flag on the
   puppet, nothing else sets it but Mips), as it stays over there. The flag
   comes some frames after the dance's end (COOP_G7A_GAP): the star waits
   COOP_STAR_PUP_HELD frames for it (none: no save, it goes then), and goes
   as the flag goes. A silver star the same (WP-S 29/12), with its trail
   (270) each frame and its taker's number at its end (its count after it:
   coop_wps_star_gone's m_talk_step). */
#define COOP_STAR_PUP_HELD 30 /* frames */
#define COOP_STAR_PUP_SHELL 15 /* (WP-S 29/12, x133) its talk kind, a silver star taken on a shell (w_star.inc's COOP_WPS_SHELL) */
#define COOP_STAR_PUP_SPIN 30  /* frames: state_spin_and_end's STAR_SPIN_VS_STAR_FRAME, its number's */
static int coop_star_puppet(daStar_c *s) {
    struct CoopStarPup *p = &s_star_pup[COOP_ACTOR_CINE(s) >> 4 & (COOP_MAX_PLAYERS - 1)]; /* (x134: its slot's, its mark's) */
    daPly_c *q = coop_other_slot(s->m_player) ? s->m_player : 0; /* (the other player it was taken by) */
#if COOP_NOLS /* (no lockstep: its truth's state, WP-S: the puppet's own m_state is not its owner's) */
    int land = 0;
    int on = coop_native_running() && q != 0 && s->m_player == q && !s_star_pup_cut &&
             coop_sync_has_slot(q->m_player_no) && /* (WP-S 29/12, x169, WP-C's found) its console still in the session:
                 switched off during its save's question at 3 or 4, its parked copy kept its last word's message flag
                 for good (w_g7a.inc, none comes after it), the star in its hands all the rest of the level */
             (q->is_in_no_control_kind(p->k) || (land = coop_wps_truth_noctrl(q)) == 1 ||
              (q->m_state_flags & PLAYER_SF_HELD_BY_MESSAGE));
#else
    int on = coop_native_running() && q != 0 && s->m_player == q && q->is_in_no_control_kind(p->k);
#endif
    if (p->id != s->unique_id)
        goto gone; /* (x134: not its slot's own: a newer one put there over it, its taker's next take, coop_star_other) */
    CamBits(s) = 0;
    s->md_cc_c.clear();
    /* (WP-S 29/12, x4: BOT-NAV's BoB 3 2J on l65, its sparkles 277 278 1.2 s apart, and Sunshine's numbers at its
       spot) compute_star_center's cache cleared each frame, as behavior's first lines do (its behavior never runs
       here): its sparkles, its trail and its number where the star is now, in q's hands, not where it last was out
       there before its take (every one of them there all its dance) */
    s->m_center.x = s->m_center.y = s->m_center.z = 0;
    if (!on) {
#if COOP_NOLS
        /* (WP-S 29/12, x133: a silver star taken on a shell, nothing of it here, its number and count 2.5 to 5 s late,
           and any other take here in those 5 s with none in its hands) its taker on a shell, no dance there
           (state_spin_and_end): over it, turning, its sparkles and its trail for COOP_STAR_PUP_SPIN frames, then its
           number and its count (its end below), as there */
        if (p->k == COOP_STAR_PUP_SHELL && q != 0 && !s_star_pup_cut && p->t < COOP_STAR_PUP_SPIN) {
            if (p->t++ == 0) {
                s->m_particle[0] = s->m_particle[1] = 0;
                s->m_state = daStar_c::STATE_SPIN_AND_END; /* (its sparkles at its center, not 50 over it: spawn_collect_effects,
                                                               WP-L's note; its behavior runs no more) */
            }
            p->on = 1;
            s->m_bits.visible = 1;
            s->m_pos = q->m_pos;
            s->m_pos.y += FX32_CONST(260);
            s->m_angle.y += 0x800; /* (11.25 degrees a frame, update_model_matrix's 16.875 with it) */
            goto turn;
        }
#endif
        if (++p->t > (!p->on ? 300 : p->k == PLAYER_NOCTRL_STAR_STAY &&
                          s->actor_id_value != PROFILE_SILVER_STAR ? COOP_STAR_PUP_HELD : 0) || /* (x211, 30/12: a silver
                          star's no save to wait for, its number and its count 30 frames late in a level with words after
                          its star, Sunshine and the Fort 2J, 1.0 s) */
            !coop_native_running() || q == 0 || s->m_player != q) {
            if (p->on && s->actor_id_value == PROFILE_SILVER_STAR) { /* (WP-S 29/12: its number at its end,
                                                                                   as its taker's; coop_wps_star_gone) */
                s->spawn_number(s->compute_star_center(), s->m_talk_step & 15, true, 0, q);
                /* (WP-S 29/12, Sunshine 2J on l65: 3 silver stars on its taker's screen, 1 here) and its taker's count
                   here with it, as there at its give, not from its blob 2 to 5 s later (none counted within
                   COOP_STARS_SETTLE frames of a change, hop's takes 2 s apart). Its blob's after it: the same (a set) */
                if (q != 0 && g_num_stage_stars[q->m_player_no] < (s8)(s->m_talk_step & 15))
                    g_num_stage_stars[q->m_player_no] = (s8)(s->m_talk_step & 15);
            }
        gone: /* (its slot's id stays: no other actor has it, a newer one's put takes the slot) */
            s->m_bits.visible = 0;
            s->mark_for_destruction();
            return 2;
        }
#if COOP_NOLS
        if (land) { /* its owner's landing (2): the star above it, as state_collect_begin keeps it there till the ground.
                       (WP-S 29/12, x92) Over its last frame's place (m_prev_pos, coop_nols_drive's: its step back), as
                       there: the star's state, before its player's move, reads where it was (200 less its fall, its
                       taker's screen), not its place this frame (200 on the dot here, 30 over its head and then on its
                       cap) */
            s->m_bits.visible = 1;
            s->m_pos = q->m_prev_pos;
            s->m_pos.y += FX32_CONST(200);
            s->update_model_matrix();
        }
#endif
        return 2;
    }
    p->t = (q->m_state_flags & PLAYER_SF_HELD_BY_MESSAGE) ? COOP_STAR_PUP_HELD : 0; /* (held: none to wait at its end) */
    /* (held by its save's messages: where its dance left it, as state_save_message keeps
       it there, its owner free some frames between the question and « File saved. »;
       G7a 29/12, x41: Luigi ran 1.7 m there, his star 1.3 s over him here, Chilly 1 2J) */
    if (!p->t)
        s->m_pos = q->m_pos;
    if (!p->on) {
        p->on = 1;
        s->m_bits.visible = 1;
        s->m_bits.collected_model = 0;
        s->m_bits.no_spin = 1;
        s->m_angle.x = 0;
        s->m_scale.x = s->m_scale.y = s->m_scale.z = q->m_is_mega ? FX32_CONST(3) : FX32_CONST(1);
        s->stop_motion();
        s->m_anm_model1.set_anim((BCAFile *)(q->m_is_underwater ? g_power_star_swim_get_animation_file : g_power_star_get_animation_file).file_ptr,
                              ANIM_PLAY_ONCE, FX32_ONE, 0);
        s->m_particle[0] = s->m_particle[1] = 0;
    }
    s->m_prev_angle.y = q->m_angle.y;
    s->m_anm_model1.advance();
#if COOP_NOLS
turn:
#endif
    s->spawn_collect_effects();
    s->update_model_matrix();
    s->update_silver_trail_effect(); /* (a silver star's trail 270, each frame as its behavior's: WP-S 29/12) */
    return 2;
}
/* The door's save bit, from the first frame of its unlock (retail: the
   last), whoever unlocks it: the other player cannot find it locked again
   while the unlock still plays, nor after a session that ends mid-way */
static void coop_door_flag(daDoor_c *d) {
    const s8 *e = g_door_variant_table + (d->create_param << 4);
    if (d->m_state == (void *)s_unlocking_with_star_state)
        g_save_block.file.file_flags |= COOP_DOOR_STAR_UNLOCKED << e[10];
    else if (d->m_state == (void *)s_unlocking_with_key_state)
        g_save_block.file.file_flags |= COOP_DOOR_KEY_UNLOCKED << e[10];
}
#if !COOP_NOLS /* (lockstep: with none, doors_nols.inc) */
/* The other player missed the door's start here (a puppet of its truths,
   coop_sync_fix hold: here it was not walking or waiting when it reached the
   door): its owner has it in no control and our run did not at the same
   frame. Its unlock starts here now (its star or key, the door's save bit),
   later than there. */
static int coop_door_late(daPly_c *pl, int kind) {
    const CoopSyncMember *pm = coop_sync_member_of(pl->m_player_no);
    const CoopLinkStepOwn *t, *h;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    h = &pm->hist[t->f & 15];
    if (coop_frame_from_16(t->f) < 0 || h->f != t->f || t->st != (u32)&st_no_control || h->st == t->st ||
        (u32)pl->m_state == t->st || t->anim != (kind == 14 ? 146 : 147)) /* (its unlock's own animation) */
        return 0;
    if (kind == 14)
        pl->m_state_arg = 0; /* try_talk_to_door(0) */
    if (pl->set_no_control_state((u8)kind, -1, 0) == 0)
        return 0;
    coop_log(73, s_sync.F, 5, kind);
    return 1;
}
#endif
/* What a door asks of the other player is its console's: its star count
   (the truths' spare byte from COOP_NS_VF on, coop_sync_publish; ours till
   then). A held player's state is not its owner's: it decides nothing
   (coop_door_step, coop_gate_step), its truths do. (coop_door.cpp too, its lockstep gate step: with no lockstep,
   this file's only, static inline: inlined, no copy; a static one alone still had its copy) */
#if COOP_NOLS
#define COOP_DOOR_ASK static inline
#else
#define COOP_DOOR_ASK extern "C"
#endif
COOP_DOOR_ASK int coop_door_stars(int slot) { /* (slot: the other player's g_players slot) */
    const CoopSyncMember *pm = coop_sync_member_of(slot);
    return pm != 0 && coop_frame_from_16(pm->rx.f) >= COOP_NS_VF ? (int)pm->rx.pad : (int)count_stars();
}
COOP_DOOR_ASK int coop_door_held(int slot) {
    const CoopSyncMember *pm = coop_sync_member_of(slot);
    return pm != 0 && pm->stDiff >= 2;
}
/* The held other player's newest truth (coop_cannon.cpp): its state, 0 when
   not held; its position, its step (0xff: not sent) */
extern "C" u32 coop_held_truth(int slot, FxVec3 *pos, u8 *step) {
    const CoopSyncMember *pm = coop_sync_member_of(slot);
    const CoopLinkStepOwn *t;
    const CoopSyncV *v;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    v = &pm->rxv[COOP_NS_AT(t->f)];
    if (!coop_native_running() || s_sync.F <= COOP_LS_MEET || pm->stDiff < 2 || coop_frame_from_16(t->f) < 0)
        return 0;
    pos->x = t->x; pos->y = t->y; pos->z = t->z;
    *step = v->f == t->f ? (u8)(v->step & 15) : 255;
    return t->st;
}
/* another player's state as its console last said (its copy here can be in another: a puppet's own runs
   nothing that counts); 0: none */
extern "C" u32 coop_truth_state(int slot) {
    const CoopSyncMember *pm = coop_sync_member_of(slot);
    return pm != 0 && coop_native_running() ? pm->rx.st : 0;
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" int coop_sync_has_slot(int slot) {
    if ((u32)slot < COOP_MAX_PLAYERS) /* (coop_sync_member_of's own test) */
        return slot == 0 || (COOP_HOT.run && COOP_HOT.mem[slot] != 0);
    return COOP_HOT.run && coop_sync_member_of(slot) != 0;
}
#pragma section ITCM end
extern "C" s32 coop_door_frame(void) {
    return coop_native_running() && s_sync.F > COOP_LS_MEET ? s_sync.F : -1;
}
#if !COOP_NOLS /* (lockstep: with none, doors_nols.inc) */
/* A plain or character door the other player went through on its console
   and not here (held, or met mid-way): its truth plays the push or pull
   (no control kind 7, anims 140/141) by this door. It goes in now, the door
   and its animation as far along as there: parked first (no control kind
   0x13, the big-door flag), the step can_enter_door takes from any state. */
static int coop_door_late_in(daDoor_c *d, daPly_c *pl, void *st) {
    const CoopSyncMember *pm = coop_sync_member_of(pl->m_player_no);
    const CoopLinkStepOwn *t, *h;
    dExtAnm2Model_c *body;
    FxVec3 tp;
    s32 n, fr, end;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    h = &pm->hist[t->f & 15];
    n = s_sync.F - 1 - coop_frame_from_16(t->f);
    if (coop_frame_from_16(t->f) < 0 || h->f != t->f || t->st != (u32)&st_no_control || h->st == t->st ||
        (u32)pl->m_state == t->st || (t->anim != 140 && t->anim != 141) || n < 0 || n > 15)
        return 0;
    tp.x = t->x; tp.y = t->y; tp.z = t->z;
    if (vec3_dist(&tp, &d->m_pos) > (200 << 12))
        return 0; /* another door's */
    pl->set_no_control_state(19, -1, 1);
    pl->m_is_opening_big_door = 1;
    if (d->try_open_door(st, pl) == 0) {
        pl->m_is_opening_big_door = 0; /* (st_no_control_main: back to the walk) */
        return 0;
    }
    fr = ((s32)t->afr << 8) + (n << 12);
    end = ((s32)d->m_model.get_frame_count() - 1) << 12;
    if (fr > end)
        fr = end;
    d->m_model.curr_frame = fr;
    body = pl->m_models.m_body_models[pl->get_body_model_id(pl->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (body && (u32)(t->anim << 2) == pl->m_char_file_base)
        body->curr_frame = fr;
    coop_log(73, s_sync.F, 6, n);
    return 1;
}
#endif
/* calculate_relative_player_pos for any player: its offset in the door's frame, in m_scale */
static void coop_door_rel(daDoor_c *d, daPly_c *p) {
    FxVec3 v;
    vec3_sub(&v, &p->m_pos, &d->m_pos);
    vec3_rotate_y_and_translate(&d->m_scale, &g_zero_vector3, (short)-d->m_angle.y, &v);
}
/* st_stay_closed_main would send anyone in front straight through (try_open_door;
   a character door into St_CharChange) */
static int coop_door_plain(daDoor_c *d) {
    const s8 *e = g_door_variant_table + (d->create_param << 4);
    u32 f = g_save_block.file.file_flags;
    if (g_door_character_intro_active != 0)
        return 0;
    if (e[8] >= 0)
        return (f & (COOP_DOOR_STAR_UNLOCKED << e[10])) != 0;
    if (e[9] >= 0)
        return (f & (COOP_DOOR_KEY_UNLOCKED << e[10])) != 0;
    return 1;
}
/* (issue #54) The characters the character doors are giving now, but for
   d: a door in its character change (not the white one) swaps its player at
   the end of the push, once it has shut (st_char_change_main); till then the
   player is still its old character, yet that door's character is spoken for.
   A double door is two of them: a second player at the other leaf, while the
   first was still in, became the same character. Every console alike: the
   doors' states are the session's, and the actor list's order settles two
   players pushing on the same frame (the first leaf's, the other the white
   door: the Mamma mia). */
static int coop_doors_giving(const daDoor_c *d) {
    dActor_c *a = 0;
    int m = 0;
    while ((a = dActor_c::find_with_actor_id(353, a)) != 0) {
        const daDoor_c *o = (const daDoor_c *)a;
        int idx = o->m_key_model_idx;
        if (o != d && idx >= 1 && idx <= 3 && o->m_state == (void *)s_char_change_state && o->create_param != 13)
            m |= 1 << (idx - 1);
    }
    return m;
}
/* A character door's variant for the player passing it (coop_char_doors' rule,
   from the players themselves): the white door when the other one really is
   the character behind it, or another door is giving it */
static void coop_door_variant(daDoor_c *d, daPly_c *pl, daPly_c *other) {
    int c = d->m_key_model_idx - 1, s, taken;
    if (c < 0 || c > 2 || pl == 0 || COOP_DOOR_PASSING(pl))
        return; /* (issue #48: the door it is going through stays as it was) */
    taken = (other != 0 && other->m_character == c) || (coop_doors_giving(d) >> c & 1) != 0;
    for (s = 1; s < COOP_MAX_PLAYERS && s_four && coop_native_running(); s++) { /* (any other player of the session) */
        daPly_c *o = g_players[s];
        if (o != 0 && o != pl && coop_sync_member_of(s) != 0 && o->m_character == c)
            taken = 1;
    }
    if (s_four && g_players[0] != 0 && g_players[0] != pl && g_players[0]->m_character == c)
        taken = 1;
    if ((g_save_block.file.file_flags & (COOP_DOOR_KEY_UNLOCKED << (c + 2))) == 0)
        taken = 0; /* (still locked: its own lock, its message or its key; variants 9-11, keys 2-4) */
    d->create_param = (taken && c != pl->m_character) ? 13 : (u32)(c + 9);
}
/* the slot a door swings for (pad_146[0] != 0) */
static int coop_door_slot(const daDoor_c *d) { return 1 + ((d->pad_146[0] >> 4) & 3); }
/* The rooms the other player's swing showed and this console did not: hidden again */
static void coop_door_rooms(daDoor_c *d) {
    s8 ax = (s8)d->m_angle.x, az = (s8)d->m_angle.z;
    if (!(d->pad_146[1] & 1) && ax != g_current_area_id)
        hide_area(ax);
    if (!(d->pad_146[1] & 2) && az != g_current_area_id)
        hide_area(az);
}
#if !COOP_NOLS /* (lockstep: with none, doors_nols.inc) */
/* st_open_close_main of a plain door (no latch, no m_key_model_idx), for the other
   player: what its console runs, less this console's view */
static void coop_door_swing(daDoor_c *d, daPly_c *pl) {
    if (!daDoor_c::is_kuppa_msg_bgm_over())
        daDoor_c::fade_out_kuppa_msg_bgm(); /* (our player's message music, when the door left it for this: music only) */
    d->m_model.advance();
    if (d->m_model.finished() != 0) {
        d->m_state = s_stay_closed_state; /* set_state: the closed door has no enter member */
        d->pad_146[0] = 0;
        pl->m_area_id = (s8)(d->m_scale.z < 0 ? d->m_angle.x : d->m_angle.z);
        coop_door_rooms(d); /* not change_area, nor the camera bits: ours */
        play_bank3_sound_at_position(d->create_param == 16 ? 7 : 5, &d->m_cam_space_pos);
        coop_log(73, s_sync.F, 2, pl->m_area_id);
    } else if (d->m_key_model_idx != 0) {
        if (d->m_model.will_hit_frame((u16)(d->m_model.get_frame_count() - 28)) != 0) {
            /* (the camera bits: ours) its voice: the save's character on its console */
            if (d->create_param != 13)
                Audio::play_char_voice(pl->m_character, 33, d->m_cam_space_pos);
            else
                pl->play_mamma_mia_sound();
        }
    } else if (d->m_model.will_hit_frame((u16)(d->m_model.get_frame_count() - 24)) != 0) {
        if (g_next_sublevel >= 0)
            d->m_model.speed = 0;
        /* not go_behind_player: the camera follows our player */
    }
}
/* st_char_change_main (no latch) for the other player: once the door has shut
   behind it, its new character (the same frame as on its console), then out
   through the swing */
static void coop_door_change(daDoor_c *d, daPly_c *pl) {
    coop_door_claim(d, pl); /* (issue #54) */
    d->m_model.advance();
    if (d->m_model.finished() == 0)
        return;
    if (d->m_timer == 0) {
        if (d->create_param != 13) {
            u32 ch = s_key_model_characters[d->m_key_model_idx - 1];
            if (ch == pl->m_character) /* retail: the save's, its owner's own player there */
                ch = 3;
            coop_set_peer_char_of(pl->m_player_no, (int)ch); /* set_real_character, our save and voices kept */
            s_peer_char_fs[pl->m_player_no & (COOP_MAX_PLAYERS - 1)] = s_sync.F;
        } else {
            d->m_timer = 64; /* (its 2D sound and music fade: ours) */
        }
        play_bank3_sound_at_position(d->create_param == 16 ? 7 : 5, &d->m_cam_space_pos);
    }
    if (dec_if_above0_byte(&d->m_timer) == 0) {
        u32 cam = g_camera->m_flags & CAM_FLAG_FIXED_LIMIT_BITS;
        if (d->try_open_door(s_open_close_state, pl) != 0)
            g_camera->m_flags = (g_camera->m_flags & ~CAM_FLAG_FIXED_LIMIT_BITS) | cam;
        else
            d->m_timer += 1;
    }
}
/* st_stay_closed_main's unlocks for the other player: a star door with stars
   enough (try_talk_to_door: its star, its "unlocked" message, a talk whose box
   is its console's), a key door with its key (try_talk_to_key_door: the key
   spawned, the turn). The messages that keep a door shut ("N stars", "no
   key") and a character door's first unlock (the intro latch) stay its
   console's: 0. 1: done as there (started, or refused: nothing). */
static int coop_door_unlock(daDoor_c *d, daPly_c *pl) {
    const s8 *e = g_door_variant_table + (d->create_param << 4);
    u32 f = g_save_block.file.file_flags;
    int held = coop_door_held(pl->m_player_no);
    if (e[8] >= 0) {
        if ((f & (COOP_DOOR_STAR_UNLOCKED << e[10])) != 0 || coop_door_stars(pl->m_player_no) < e[8]) /* (its stars, not ours) */
            return 0;
        if ((!held && pl->try_talk_to_door(0) != 0) || coop_door_late(pl, 14))
            d->set_state(s_unlocking_with_star_state, (int)pl);
        return 1;
    }
    if (e[9] < 0 || d->m_key_model_idx != 0 || (f & (COOP_DOOR_KEY_UNLOCKED << e[10])) != 0 || (f & (COOP_DOOR_KEY_HELD << e[9])) == 0)
        return 0;
    if ((!held && pl->try_talk_to_key_door() != 0) || coop_door_late(pl, 11))
        d->set_state(s_unlocking_with_key_state, (int)pl); /* its enter: place_player, the key */
    return 1;
}
#endif
#if COOP_NOLS
static int coop_door_step_nols(dActor_c *a); /* (no lockstep: doors_nols.inc) */
#endif
static int coop_door_step(dActor_c *a) {
    daDoor_c *d = (daDoor_c *)a;
    daPly_c *pl = 0;
    int aid, slot = 0, unl = 0, busy;
    if (a->actor_id_value == 354)
        return coop_gate_step(a); /* (STAR_GATE: coop_sync_own_end sends it here, coop_door.cpp) */
#if COOP_NOLS
    (void)d; (void)pl; (void)aid; (void)slot; (void)unl; (void)busy;
    return coop_door_step_nols(a);
#else
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 1; /* before_behavior's own gate stops it */
    coop_door_flag(d);
    if (d->pad_146[0] != 0) {
        void *st = d->m_state;
        int ds = coop_door_slot(d);
        daPly_c *q = g_players[ds];
        if ((st == (void *)s_open_close_state || st == (void *)s_char_change_state ||
             st == (void *)s_unlocking_with_star_state || st == (void *)s_unlocking_with_key_state) && q != 0) {
            coop_door_rel(d, q);
            if (st == (void *)s_char_change_state) {
                coop_door_change(d, q);
            } else if (st == (void *)s_open_close_state) {
                coop_door_swing(d, q);
            } else if (st == (void *)s_unlocking_with_star_state) { /* then through (try_open_door) */
                u32 cam = g_camera->m_flags & CAM_FLAG_FIXED_LIMIT_BITS;
                d->st_unlocking_with_star_main(q);
                g_camera->m_flags = (g_camera->m_flags & ~CAM_FLAG_FIXED_LIMIT_BITS) | cam;
            } else { /* then closed, unlocked: through from there */
                d->st_unlocking_with_key_main(q);
                if (d->m_state == (void *)s_stay_closed_state)
                    d->pad_146[0] = (u8)(2 | (ds - 1) << 4); /* (next frame: through, from its parked step) */
            }
            return 2;
        }
        unl = (d->pad_146[0] & 15) == 2 && st == (void *)s_stay_closed_state ? ds : 0;
        d->pad_146[0] = 0;
    }
    if (d->m_state == (void *)s_char_change_state && g_players[0] != 0) /* (issue #54) ours */
        coop_door_claim(d, g_players[0]);
    /* (busy: showing our player its message, s_talking_to_player_state then
       s_wait_state till its music fades. That is this console's alone:
       elsewhere the door stays closed and serves whoever comes, so here
       too, FIXES.md DOORMSG; nothing for the other one: the retail state
       for ours goes on, 1) */
    busy = d->m_state != (void *)s_stay_closed_state;
    if (!coop_native_running() || s_sync.F <= COOP_LS_MEET ||
        (busy && !((d->m_state == (void *)s_talking_to_player_state ||
                                        d->m_state == (void *)s_wait_state))) ||
        g_door_character_intro_active != 0)
        return 1; /* alone (the other a hidden puppet): the retail door */
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        slot = coop_slot_of_aid(aid);
        pl = g_players[slot];
        if (pl == 0 || (slot != 0 && coop_sync_member_of(slot) == 0))
            continue; /* (a console not in the session: its hidden player) */
        coop_door_rel(d, pl);
        if (d->is_in_front_of_player(pl) != 0)
            break;
    }
    if (aid == COOP_MAX_PLAYERS)
        return 1; /* nobody: the retail door (from g_players[0]) */
    coop_door_variant(d, pl, s_four ? 0 : g_players[slot ^ 1]);
    if (slot == 0)
        return 1; /* ours first: the retail door, with its variant */
    if (!coop_door_plain(d)) {
        d->pad_146[1] = (u8)((is_area_showing((s8)d->m_angle.x) ? 1 : 0) | (is_area_showing((s8)d->m_angle.z) ? 2 : 0));
        void *st0 = d->m_state;
        if (coop_door_unlock(d, pl)) {
            if (d->m_state != st0) {
                d->pad_146[0] = (u8)(1 | (slot - 1) << 4);
                coop_log(73, s_sync.F, 4, pl->m_area_id);
                return 2;
            }
            return busy ? 1 : 2;
        }
        coop_door_variant(d, g_players[0], s_four ? 0 : g_players[1]); /* a message: our player's alone, as before */
        return 1;
    }
    {   /* the other player first (and only it, even when it cannot enter: the
           same as its own console, where the door looks at it alone) */
        u32 cam = g_camera->m_flags & CAM_FLAG_FIXED_LIMIT_BITS;
        u8 was = (u8)((is_area_showing((s8)d->m_angle.x) ? 1 : 0) | (is_area_showing((s8)d->m_angle.z) ? 2 : 0));
        void *to = d->m_key_model_idx != 0 ? s_char_change_state : s_open_close_state;
        if ((u32)pl->m_state == (u32)&st_no_control && unl != slot)
            return busy ? 1 : 2; /* parked in its door (can_enter_door's step 0x13): its console's, not again here
                         (but for its key unlock's end here: st_stay_closed_main sends it through) */
        if ((!coop_door_held(pl->m_player_no) && d->try_open_door(to, pl) != 0) || coop_door_late_in(d, pl, to)) {
            g_camera->m_flags = (g_camera->m_flags & ~CAM_FLAG_FIXED_LIMIT_BITS) | cam;
            d->pad_146[0] = (u8)(1 | (slot - 1) << 4);
            d->pad_146[1] = was;
            coop_log(73, s_sync.F, 1, pl->m_area_id);
        } else if (busy) {
            return 1;
        }
    }
    return 2;
#endif
}
/* The session ends: a door swinging for the other player (a puppet from now
   on) closes, so the retail swing does not finish it for ours (the star
   gates too, coop_door.cpp); without lockstep a plain swing shown plays on
   to shut by our own step instead (coop_sync_cull, doors_nols.inc) */
extern "C" void coop_gates_drop(s32 F);
static void coop_doors_drop_slot(int slot);
extern "C" void coop_warp_drop(int slot); /* (coop_two.cpp) */
static void coop_doors_drop(void) {
    coop_gates_drop(s_sync.F);
    coop_doors_drop_slot(0);
}
/* (slot 0: every other player's) */
static void coop_doors_drop_slot(int slot) {
    dActor_c *a = 0;
    {   /* (its warp request too; slot 0: everyone's) */
        int s;
        for (s = 0; s < COOP_MAX_PLAYERS; s++)
            if (slot == 0 || s == slot)
                coop_warp_drop(s);
    }
    while ((a = dActor_c::find_with_actor_id(353, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        if (d->pad_146[0] == 0 || (slot != 0 && coop_door_slot(d) != slot))
            continue;
#if COOP_NOLS
        if (d->m_state == (void *)s_open_close_state)
            continue; /* (a plain swing shown: on to shut, then closed, coop_wd_drive, the session stopped too, coop_sync_cull;
                         snapped shut here, the castle's door did so the moment its player went through into the castle) */
#endif
        d->pad_146[0] = 0;
        if (d->m_state == (void *)s_open_close_state || d->m_state == (void *)s_char_change_state ||
            d->m_state == (void *)s_unlocking_with_star_state || d->m_state == (void *)s_unlocking_with_key_state) {
            d->m_state = s_stay_closed_state; /* (the retail ones would finish it on our player) */
            d->m_model.curr_frame = 0;
            coop_door_rooms(d);
        }
        coop_log(73, s_sync.F, 3, 0);
    }
}
#if COOP_NOLS
#include "coop_native/doors_nols.inc"
#endif
