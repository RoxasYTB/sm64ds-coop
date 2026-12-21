/* sm64ds-coop: the retail WBT (wireless block transfer) context, never used
   by the co-op link: stubbed, its space hosts part of the world sync. */
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "coop.h"
#include "game/actors/item/koopa_shell.h"
#include "game/actor/profile_ids.h"
extern "C" {
int sLastSentSeqNo = -1;
int sLastSentBlockId = -1;
int sPrevSentSeqNo = -1;
}
extern "C" daPly_c *g_players[];
extern "C" unsigned char g_game_mode;
static inline int IsVsMode(void) { return g_game_mode == 1; }
extern "C" void coop_note_death(int id);
/* ---- object hits (TerrainContactEvent) ----
   A ground pound, punch, kick or bump from below the local player deals to a
   level object (sign posts, stakes, blocks, switches...) is delivered as
   usual and noted in our enemy block; the other consoles deal it again with
   our puppet (coop_sync_enemies, d_a_ply_methods). */
#include "game/actors/enemy/goomba.h"
#include "game/actors/enemy/bob_omb.h"
#include "engine/file/shared_file_ref.h"
#include "engine/render/sprite_attributes.h"
#include "nitro/pad/pad_input.h"
#include "engine/model/model_animated.h"
extern "C" char _ZTV10dBgW_KcMbg[], _ZTV14dExtAnmModel_c[], _ZTV15dExtAnm2Model_c[], _ZTV17dExtSimpleModel_c[];
extern "C" char OV075_TEXT_START[], OV075_BSS_END[];
#include "engine/model/model_dual_anim.h"
#include "engine/math/calc.h"
#include "game/actors/object/question_switch.h"
#include "game/actors/item/power_star.h"
extern "C" signed char g_num_stage_stars[];
#include "engine/save/save_section.h"
extern "C" u8 sWbtBssTail[];

static inline int coop_is_enemy_kind(const dActor_c *a) {
    u16 id = a->actor_id_value;
    return (id >= 200 && id <= 202) /* Goombas */ || id == 206 /* Bob-omb */;
}
#if COOP_NATIVE /* coop_native() whenever active: the old state streaming never runs */
static inline int coop_on(void) { return 0; }
#else
static inline int coop_on(void) { return coop_is_active() && !IsVsMode() && !coop_native(); }
#endif

/* A platform-like object (dBgActor_c: a model and a moving mesh collider,
   whose vtable sits at +0x124): the other console's copy keeps running its
   own update -- players stand on it -- and is only put where the owner's is. */
int coop_is_bg(const dActor_c *a) {
    return *(const u32 *)((const u8 *)a + 292) == (u32)_ZTV10dBgW_KcMbg;
}

/* ---- loaded files: an animation is sent as its FAT file id (each console
   has the file at its own heap address) ---- */
#pragma thumb on
void coop_note_file(SharedFileRef *f) {
    CoopSync *sy;
    int i, j = -1;
    if (!coop_is_active() || (u32)f - (u32)OV075_TEXT_START < (u32)OV075_BSS_END - (u32)OV075_TEXT_START)
        return; /* the lobby's handles (ov075) are gone with it */
    sy = coop_get_sync();
    for (i = 0; i < 128; i++) {
        SharedFileRef *e = sy->files[i];
        if (e == f)
            return;
        if (j < 0 && (e == 0 || e->num_refs == 0 || e->file_ptr == 0))
            j = i;
    }
    if (j >= 0)
        sy->files[j] = f;
}
int coop_file_id(const void *ptr) {
    CoopSync *sy = coop_get_sync();
    int i;
    if (ptr != 0)
        for (i = 0; i < 128; i++) {
            SharedFileRef *e = sy->files[i];
            if (e != 0 && e->file_ptr == ptr && e->num_refs != 0)
                return e->fileID;
        }
    return 0;
}
void *coop_file_ptr(int id) {
    CoopSync *sy = coop_get_sync();
    int i;
    for (i = 0; i < 128; i++) {
        SharedFileRef *e = sy->files[i];
        if (e != 0 && e->fileID == id && e->num_refs != 0 && e->file_ptr != 0)
            return e->file_ptr;
    }
    return 0;
}
#pragma thumb off

/* The models inside an actor, found by their vtables (any class): up to 2. */
int coop_models(dActor_c *a, dExtSimpleModel_c **out) {
    int n = 0;
    u32 o;
    for (o = 212; o < 896 && n < 2; o += 4) {
        u32 v = *(u32 *)((u8 *)a + o);
        if (v == (u32)_ZTV14dExtAnmModel_c || v == (u32)_ZTV15dExtAnm2Model_c ||
            v == (u32)_ZTV17dExtSimpleModel_c) {
            out[n++] = (dExtSimpleModel_c *)((u8 *)a + o);
            o += 76;
        }
    }
    return n;
}
dExtAnmModel_c *coop_anim_model(dActor_c *a) {
    dExtSimpleModel_c *m[2];
    int i, n = coop_models(a, m);
    for (i = 0; i < n; i++)
        if (*(u32 *)m[i] != (u32)_ZTV17dExtSimpleModel_c)
            return (dExtAnmModel_c *)m[i];
    return 0;
}

/* ---- shared ids for what actors spawn ----
   A level object has its death-table id on every console. What an actor
   spawns while it runs gets one derived from its spawner's and its count of
   children: the same on every console. When the spawner is run by this
   console (the others only show it), the spawn is sent so they create it. */
dActor_c *coop_find_object(int id);
extern "C" int coop_new_id(int id, dActor_c *a) {
    CoopSync *sy;
    dActor_c *p;
    int n, h;
    a->pad_0cd[0] = 0; /* frames the host has not listed it (coop_skip_actor) */
    if (id != -1 || !coop_on())
        return id;
    switch (a->actor_id_value) { /* sounds, score popups, cameras: each console's own */
    case 177: case 330: case 331: case 332: case 333: case 334: case 335:
    case 350: case 351: case 352: case 359:
        return -1;
    }
    sy = coop_get_sync();
    p = sy->cur;
    if (p == 0 || p->should_be_killed ||
        ((p->m_death_table_id == -1 || p->actor_id_value == PROFILE_PLAYER) &&
         !(a->actor_id_value == PROFILE_SILVER_STAR && p == (dActor_c *)g_players[0]))) /* a silver star our player drops: shared */
        return -1;
    for (h = 0; h < 4; h++)
        if (sy->repT[h] != 0 && sy->rep[h] == p && a->actor_id_value != PROFILE_STAR) { /* the other console's copy comes
               (not a star: ours runs the "a star appears" pause, which waits for it) */
            a->pad_0cd[0] = 254; /* removed on its first update */
            return -1;
        }
    /* same spawner, same kind, same spot (64-unit grid) -> same id on every
       console; n tells apart several from one update (a coin spray) */
    if (sy->burstParent != p || sy->burstFrame != sy->logFrame)
        sy->burstN = 0;
    sy->burstParent = p;
    sy->burstFrame = sy->logFrame;
    n = sy->burstN++;
    h = (a->m_pos.x >> 18) * 7 + (a->actor_id_value == PROFILE_STAR ? 0 : (a->m_pos.y >> 18) * 13) + (a->m_pos.z >> 18) * 29; /* a star's height: the hitter's */
    id = COOP_SPAWN_ID_TOP - ((p->m_death_table_id * 37 + a->actor_id_value * 11 + h * 3 + n * 101 + 1) & COOP_SPAWN_ID_HASH_MASK);
    if (a->actor_id_value == PROFILE_STAR) { /* a star: keep ours (its pause waits for it), drop theirs */
        dActor_c *o = coop_find_object(id);
        if (o != 0) {
            o->m_death_table_id = -1;
            o->mark_for_destruction();
        }
    } else if (coop_find_object(id) != 0) { /* the other console's copy came first: drop ours */
        a->pad_0cd[0] = 254;
        return -1;
    }
    coop_log(5, n, id, a->actor_id_value);
    {
        CoopSpawn *q = &sy->spq[sy->spqNext++ & (COOP_SPQ - 1)];
        q->id = (s16)id;
        q->parent = p->m_death_table_id;
        q->actor_id_value = a->actor_id_value;
        q->n = (u8)n;
        q->age = 0;
        q->param = a->create_param;
        q->x = (s16)(a->m_pos.x >> 12);
        q->y = (s16)(a->m_pos.y >> 12);
        q->z = (s16)(a->m_pos.z >> 12);
        q->ry = a->m_angle.y;
    }
    return id;
}

/* The other console spawned this: create ours, with its id. */
#pragma thumb on
void coop_apply_spawn(const CoopSpawn *q) {
    CoopSync *sy = coop_get_sync();
    int i, h;
    FxVec3 pos;
    Vector316 rot;
    dActor_c *o;
    if (q->id == 0 || q->age >= 30)
        return;
    if ((o = coop_find_object(q->id)) != 0) {
        o->pad_0cd[0] = 0; /* still there on the host */
        return;
    }
    for (i = 0; i < 8; i++)
        if (sy->gone[i] == q->id && (u16)(sy->logFrame - sy->goneF[i]) < 60)
            return;
    h = q->parent & 127;
    pos.x = (s32)q->x << 12;
    pos.y = (s32)q->y << 12;
    pos.z = (s32)q->z << 12;
    rot.x = 0;
    rot.y = q->ry;
    rot.z = 0;
    coop_log(6, q->parent == -1, q->id, q->actor_id_value);
    o = dActor_c::spawn(q->actor_id_value, q->param, pos, &rot, -1, q->id);
    if (o != 0 && q->actor_id_value == PROFILE_SILVER_STAR && q->param == 16 && g_players[1] != 0) {
        /* a silver star the other player dropped: one less here too, and it heads home */
        if (g_num_stage_stars[0] > 0)
            g_num_stage_stars[0]--;
        ((daStar_c *)o)->seek_new_marker(g_players[1], 0);
    }
}
#pragma thumb off

#pragma thumb on
void coop_do_object_event(dActor_c *o, dActor_c *by, int kind) {
    CoopSync *sy = 0;
    dActor_c *was = 0;
    if (coop_on()) {
        sy = coop_get_sync();
        was = sy->cur;
        sy->cur = o; /* what pops out of it is its child, on every console */
    }
    switch (kind) {
    case COOP_OBJ_POUND: o->on_ground_pounded(*by); break;
    case COOP_OBJ_ATK1: o->on_attacked1(*by); break;
    case COOP_OBJ_ATK2: o->on_attacked2(*by); break;
    case COOP_OBJ_KICK: o->on_kicked(*by); break;
    case COOP_OBJ_CANNON: o->on_hit_by_cannon_blasted_char(*by); break;
    case COOP_OBJ_MEGA: o->on_hit_by_mega_char(*(daPly_c *)by); break;
    default: o->on_hit_from_underneath(*by); break;
    }
    if (sy != 0)
        sy->cur = was;
}
#pragma thumb off

#pragma thumb on
extern "C" void coop_object_event(dActor_c *owner, dActor_c *other, int kind) {
    coop_do_object_event(owner, other, kind);
    if (other == (dActor_c *)g_players[0] && owner->m_death_table_id >= 0 && coop_on()) {
        CoopEnemyBlock *b = coop_send_enemies();
        CoopSync *sy = coop_get_sync();
        s16 ev = (s16)((kind << COOP_OBJEV_KIND_SHIFT) | (owner->m_death_table_id & COOP_OBJEV_ID_MASK));
        /* the same hit held on (Mega Mario leaning on it): once per 30 frames */
        if (ev == sy->lastEv && (u16)(sy->logFrame - sy->lastEvF) < 30)
            return;
        sy->lastEv = ev;
        sy->lastEvF = sy->logFrame;
        b->objEv[b->objCnt & 3] = (s16)((kind << COOP_OBJEV_KIND_SHIFT) | (owner->m_death_table_id & COOP_OBJEV_ID_MASK));
        coop_log(1, kind, owner->m_death_table_id, owner->actor_id_value);
        coop_get_sync()->dlast[0] = b->objEv[b->objCnt & 3];
        b->objCnt++;
    }
}
#pragma thumb off

/* The live object with this shared id (not a player). */
dActor_c *coop_find_object(int id) {
    dActor_c *a;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (a->m_death_table_id == id && a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed)
            return a;
    return 0;
}

/* sm64ds-coop: a puppet's trailing egg. The egg's model comes from the
   player's m_egg_params (0 picks the square variant), which only the owner's
   swallow sets: give it the plain egg. */
void coop_spawn_puppet_egg(daPly_c *p) {
    p->m_egg_params = 1;
    p->spawn_egg();
}

int coop_is_held_hidden(const dActor_c *a);
void coop_pose_in(dActor_c *a, const CoopSnap *sn);
int coop_owns_enemy(const dActor_c *a);
/* dActor_c::before_behavior: 1 = skip the update. What the other console
   runs (a fresh state of it came in) shows that state and runs nothing of its
   own here; a platform still runs (coop_is_bg). */
static int coop_skip_actor_body(dActor_c *a, CoopSync *sy);
extern "C" u16 OS_GetTickLo(void);
extern "C" int coop_skip_actor(dActor_c *a) {
    CoopSync *sy;
    u16 t0;
    int r;
    if (!coop_on())
        return 0;
    sy = coop_get_sync();
#if COOP_PROF
    t0 = OS_GetTickLo();
    r = coop_skip_actor_body(a, sy);
    sy->prof[2] += (u16)(OS_GetTickLo() - t0);
    return r;
#else
    (void)t0; (void)r;
    return coop_skip_actor_body(a, sy);
#endif
}
static int coop_skip_actor_body(dActor_c *a, CoopSync *sy) {
    int i;
    if (a->m_death_table_id == -1 && a->pad_0cd[0] == 254) { /* a second copy of something shared */
        a->pad_0cd[0] = 0;
        a->mark_for_destruction();
        return 1;
    }
    sy->cur = a;
    if (a->m_death_table_id == -1 || a->actor_id_value == PROFILE_PLAYER)
        return 0;
    if (a->m_death_table_id <= COOP_SPAWN_ID_TOP && !coop_is_host() && coop_peer_linked()) {
        /* the host keeps the list of what exists: gone there, gone here */
        if (a->pad_0cd[0] < 255)
            a->pad_0cd[0]++;
        if (a->pad_0cd[0] > 200) {
            coop_log(7, 0, a->m_death_table_id, a->actor_id_value);
            a->m_death_table_id = -1; /* gone on the host already: no echo */
            a->mark_for_destruction();
            return 1;
        }
    }
    if (coop_is_enemy_kind(a) && coop_is_held_hidden(a)) {
        a->m_flags |= ACTOR_MFLAG_AREA_HIDDEN; /* not drawn (before_render); before_behavior clears it later */
        return 1;
    }
    for (i = 0; i < COOP_SNAPS; i++) {
        const CoopSnap *sn = &sy->snap[i];
        if (sn->e.id == a->m_death_table_id && sn->age < 30) {
            if (coop_owns_enemy(a))
                return 0;
            coop_pose_in(a, sn);
            if (a->m_death_table_id <= COOP_SPAWN_ID_TOP) { /* where it stops, it stays */
                int k;
                for (k = 0; k < 4 && sy->pin[k][0] != a->m_death_table_id; k++)
                    ;
                if (k == 4)
                    k = sy->pinNext++ & 3;
                sy->pin[k][0] = a->m_death_table_id;
                sy->pin[k][1] = sn->e.x;
                sy->pin[k][2] = sn->e.y;
                sy->pin[k][3] = sn->e.z;
            }
            /* spawned items keep their own update (rise out of the box, get
               drawn); only their place comes from the owner */
            return a->m_death_table_id > -DEG(5.625) && !coop_is_bg(a);
        }
    }
    if (a->m_death_table_id <= COOP_SPAWN_ID_TOP && !coop_owns_enemy(a))
        for (i = 0; i < 4; i++)
            if (sy->pin[i][0] == a->m_death_table_id) { /* the owner stopped sending: hold its last place */
                a->m_pos.x = (s32)sy->pin[i][1] << 12;
                a->m_pos.y = (s32)sy->pin[i][2] << 12;
                a->m_pos.z = (s32)sy->pin[i][3] << 12;
                break;
            }
    return 0;
}

#pragma thumb on
extern "C" void coop_note_gone(dActor_c *a) {
    CoopSync *sy;
    int i;
    if (!coop_on())
        return;
    sy = coop_get_sync();
    if (sy->cur == a)
        sy->cur = 0;
    for (i = 0; i < 4; i++) {
        if (sy->dupe[i] == a)
            sy->dupe[i] = 0;
        if (sy->rep[i] == a)
            sy->repT[i] = 0;
    }
    /* not while the whole stage is being torn down (our player goes too) */
    if (g_players[0] == 0 || g_players[0]->should_be_killed)
        return;
    if (a->m_death_table_id <= COOP_SPAWN_ID_TOP) {
        sy->goneF[sy->goneNext & 7] = sy->logFrame, sy->gone[sy->goneNext++ & 7] = a->m_death_table_id;
        coop_note_death(a->m_death_table_id);
        coop_log(3, 1, a->m_death_table_id, a->actor_id_value);
    } else if (a->m_death_table_id >= 0 && a->m_death_table_id < 512 && a->actor_id_value != PROFILE_PLAYER && !coop_is_held_hidden(a)) {
        sy->goneBits[a->m_death_table_id >> 5] |= 1u << (a->m_death_table_id & 31);
        coop_log(3, 0, a->m_death_table_id, a->actor_id_value);
    }
}
#pragma thumb off

#pragma thumb on
extern "C" int coop_collision_skip(u32 a, u32 b) {
    int i;
    u32 me;
    if (g_players[0] == 0 || !coop_on())
        return 0;
#if COOP_PROF
    coop_get_sync()->prof[3]++;
#endif
    me = g_players[0]->unique_id;
    if (a == me || b == me)
        return 0;
    for (i = 1; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && (p->unique_id == a || p->unique_id == b))
            return 1;
    }
    return 0;
}
#pragma thumb off

/* Is this enemy held hidden by the other console (in its player's mouth)? */
int coop_is_held_hidden(const dActor_c *a) {
    CoopSync *sy;
    int i;
    if (!coop_is_active() || a->m_death_table_id < 0)
        return 0;
    sy = coop_get_sync();
    for (i = 0; i < 6; i++)
        if (sy->hidden[i] == a->m_death_table_id)
            return 1;
    return 0;
}

void death_table_set_bit(int id);
extern "C" void coop_track_death(int id) {
    death_table_set_bit(id); /* sent by the paged death table: no event */
    if (id < 0)
        coop_note_death(id);
}

extern "C" void *coop_load_file(SharedFileRef *f) {
    void *p = f->load();
    if (p != 0)
        coop_note_file(f);
    return p;
}

extern "C" void DC_FlushRange(const void *p, u32 n);
#if COOP_LOG
/* Debug journal, read live by tools/coopmon.py. */
extern "C" void coop_log(int t, int a, int b, int c) {
    CoopSync *sy;
    if (!coop_is_active())
        return;
    sy = coop_get_sync();
    {   /* and push it out: the emulator's debug-print port (no$gba style,
           melonDS prints it to its log); a real DS ignores the write */
        char *buf = sy->dbuf;
        int k = 0, j, v;
        int vals[5];
        vals[0] = coop_is_host();
        vals[1] = sy->logFrame;
        vals[2] = t;
        vals[3] = a;
        vals[4] = b;
        buf[k++] = 'C'; buf[k++] = 'O'; buf[k++] = 'O'; buf[k++] = 'P';
        for (j = 0; j < 6; j++) {
            v = j < 5 ? vals[j] : c;
            buf[k++] = ' ';
            if (v < 0) {
                buf[k++] = '-';
                v = -v;
            }
            {
                char d[6];
                int m = 0;
                do {
                    d[m++] = (char)('0' + v % 10);
                    v /= 10;
                } while (v != 0 && m < 6);
                while (m > 0)
                    buf[k++] = d[--m];
            }
        }
        buf[k++] = '\n';
        buf[k] = 0;
        DC_FlushRange(buf, 40);
        *(volatile u32 *)NOCASH_DEBUG_PRINT_PORT = (u32)buf;
    }
}
#endif

/* We are about to play the other console's action on this object: what it
   spawns in the next 2 s is the other console's to send. */
void coop_mark_replay(dActor_c *o) {
    CoopSync *sy = coop_get_sync();
    int i = sy->repNext++ & 3;
    sy->rep[i] = o;
    sy->repT[i] = 120;
}

extern SharedFileRef *const g_player_anim_files[196];
void coop_particle_out(void);
void coop_particle_in(daPly_c *p, const CoopFx *fx);
/* sm64ds-coop: the power-ups and the ridden shell, on the puppet */
/* A "!" or star switch our player pressed: the others press theirs (their
   red/blue boxes turn solid too). Its byte at 0x31e keeps the last state. */
static void coop_switches_out(daPly_c *p) {
    int k;
    for (k = 11; k <= 12; k++) {
        dActor_c *a = 0;
        while ((a = dActor_c::find_with_actor_id(k, a)) != 0) {
            u8 *was = (u8 *)a + 798;
            s32 st = *(s32 *)((u8 *)a + 832);
            if (*was == 0 && st != 0 && a->m_death_table_id >= 0 && vec3_dist(&a->m_pos, &p->m_pos) < FX32_CONST(192))
                coop_object_event(a, p, COOP_OBJ_POUND);
            *was = st != 0;
        }
    }
    /* the "?" switch (26): its save flag (the red boxes read it) comes from
       the other console too (enemy block flags bit 1) */
    {
        const CoopEnemyBlock *r = coop_recv_enemies();
        dActor_c *a = 0;
        if ((r->flags & 2) && coop_get_sync()->objLevel == r->level)
            g_save_block.file.file_flags |= FILE_FLAG_QUESTION_SWITCH_PRESSED;
        if (!(g_save_block.file.file_flags & FILE_FLAG_QUESTION_SWITCH_PRESSED))
            return;
        /* pressed (here or there): every switch shows it, as when the course loads with it */
        while ((a = dActor_c::find_with_actor_id(26, a)) != 0) {
            daObjHatenaSwitch_c *w = (daObjHatenaSwitch_c *)a;
            if (w->m_active_mesh_collider != &w->m_static_mesh_collider)
                continue;
            if (w->m_active_mesh_collider->is_enabled())
                w->m_active_mesh_collider->disable();
            w->m_active_mesh_collider = &w->m_moving_mesh_collider;
            w->m_anm_model.curr_frame = w->m_anm_model.get_frame_count() << 12;
            w->m_anm_model.advance();
        }
    }
}

extern "C++" void coop_powers_out(daPly_c *p, CoopFx *fx) {
    coop_particle_out();
    coop_switches_out(p);
    fx->powers = (u8)((p->m_drawn_is_metal ? COOP_POWER_METAL : 0) | (p->m_player_tex_frame ? COOP_POWER_VANISH : 0) |
                      (p->m_drawn_has_wings ? COOP_POWER_WINGS : 0) | (p->m_drawn_is_balloon ? COOP_POWER_BALLOON : 0) |
                      (p->m_is_fire ? COOP_POWER_FIRE : 0) | (p->m_is_metal ? COOP_POWER_METAL_STATE : 0));
    fx->shellId = p->m_riding_shell ? ((dActor_c *)(void *)p->m_riding_shell)->m_death_table_id : 0;
}

extern "C++" void coop_powers_in(daPly_c *p, const CoopFx *fx) {
    coop_particle_in(p, fx);
    p->m_opacity = fx->opacity;
    if (fx->scale_y != 0) { /* the stomp squash and other scale anims */
        p->m_scale.x = p->m_scale.z = (fx32)fx->scaleXZ << 4;
        p->m_scale.y = (fx32)fx->scale_y << 4;
    }
    {   /* its power-ups, as its console draws them (blink included) */
        u8 w = fx->powers;
        {   /* metal on/off (0x20, live): hand the animation between the two
               models as init_metal_wario/end_metal do; 1 = drawn (blinks) */
            u32 v = p->create_param & PLAYER_PARAM_CHAR_MASK;
            int on = (w >> 5) & 1;
            if (v >= 4 || p->m_models.m_body_models[4] == 0 || p->m_models.m_body_models[v] == 0)
                on = 0, w &= ~1;
            else if (on && !p->m_is_metal)
                p->m_models.m_body_models[4]->copy_state_from(*p->m_models.m_body_models[v],
                    (char *)g_player_anim_files[p->m_char_file_base + v]->file_ptr, 0);
            else if (!on && p->m_is_metal)
                p->m_models.m_body_models[v]->copy_state_from(*p->m_models.m_body_models[4],
                    (char *)g_player_anim_files[p->m_char_file_base + v]->file_ptr, 0);
            p->m_is_metal = (u8)on;
            p->m_drawn_is_metal = (u8)(on & w);
        }
        p->m_is_vanish = p->m_player_tex_frame = (w >> 1) & 1;
        p->m_has_wings = p->m_drawn_has_wings = (w >> 2) & 1;
        {   /* balloon: its model, its float anim and height, as st_balloon_init */
            extern int g_b_mario_start_animation_file[];
            int on = (w >> 3) & 1;
            if (on && !p->m_is_balloon) {
                p->m_models.m_anm_model1.set_anim((BCAFile *)((void *)g_b_mario_start_animation_file[1]), ANIM_PLAY_ONCE, FX32_ONE, 0);
                p->m_models.m_anm_model1.curr_frame = 0;
            }
            if (on) {
                p->m_models.m_anm_model1.advance();
                p->m_model_offset_y = FX32_CONST(100);
                p->m_balloon_timer = 256; /* no local blink: its console's comes */
            } else if (p->m_is_balloon)
                p->m_model_offset_y = 0;
            p->m_is_balloon = p->m_drawn_is_balloon = (u8)on;
        }
        p->m_is_fire = (w >> 4) & 1;
        p->m_powerup_timer = (w & (COOP_POWER_METAL | COOP_POWER_VANISH | COOP_POWER_WINGS | COOP_POWER_BALLOON | COOP_POWER_METAL_STATE)) ? 256 : 0; /* no local end, no local blink */
        {   /* the shell it rides: same ride here, through the game's own calls */
            dActor_c *sh = (fx->shellId != 0 && fx->shellId != -1) ? coop_find_object(fx->shellId) : 0;
            if (sh != 0 && p->m_riding_shell == 0) {
                if (p->start_shell_ride((daShl_c *)(void *)sh))
                    ((daShl_c *)(void *)sh)->m_carrier = p;
            } else if (sh == 0 && p->m_riding_shell != 0)
                p->leave_shell_ride();
            if (sh != 0 && p->m_riding_shell != 0)
                p->m_model_offset_y = FX32_CONST(70); /* on top, as st_shell_main draws it */
        }
    }
}

extern "C" u8 sWbtBssTail[];

/* the star select reloads the story palettes: its life icon (the co-op
   Yoshi entry) gets this player's VS row back, every frame (arm9: runs in menus) */
extern void *g_current_scene;
extern "C" OamEntry g_life_icon_wario[], g_life_icon_mario[], g_life_icon_luigi[];
#pragma thumb on

/* Every frame: the shown character's icon colours. Yoshi: this player's VS row
   (the star select reloads the story palettes: its row p back); Mario, Luigi,
   Wario: their story row, in row p on both engines (coop_fix_star_sel_icon_x). */
extern "C" void coop_fix_star_sel_icon_x(void); /* mods/extra/coop_native.cpp: row p, not 11 (4 players) */
extern "C" void coop_fix_star_sel_icon(void) {
    coop_fix_star_sel_icon_x();
}
#pragma thumb off


#include "engine/save/save_file.h"


/* sm64ds-coop PROOF OF CONCEPT: the co-op lobby (scene ENTRY, 6) shows
   player 2 as Mario instead of the red Yoshi -- his body model with the
   lobby's own Mario wait (M_ENTRY_WAIT), the Yoshi head hidden. Run from
   coop_tick, every lobby frame. */
#include "game/scene/versus_entry_object.h"
#include "engine/file/shared_file_ref.h"
#pragma thumb on
extern void *g_mb_segment_buffer;
/* The co-op lobby shows each player as the character saved in the host's file
   (arc0 body + cap head, and the unused per-character lobby waits). Files: per character M, L, W: body, head, wait, wait_end;
   then Luigi's head BTP. (code, not a table: a mod's .rodata does not survive the link) */
static u16 coop_lobby_file(u32 i) {
    switch (i) {
    case 0: return DEG(180.72); case 1: return DEG(180.71); case 2: return DEG(7.05); case 3: return 1284;
    case 4: return 32896; case 5: return DEG(180.69); case 6: return DEG(6.92); case 7: return 1261;
    case 8: return DEG(181.02); case 9: return DEG(181.01); case 10: return 1363; case 11: return DEG(7.49);
    default: return 32805; /* L_tx_headtrans.btp: Luigi's head shows its frame 0 */
    }
}
extern "C" int coop_lobby_char(int slot);
extern "C" void coop_lobby_drop(void); /* mods/extra/coop_anim.cpp */
extern "C" void coop_lobby_mario(void) {
    SharedFileRef *m;
    CoopSync *sy;
    CoopLobby *l;
    u8 *sc = (u8 *)g_current_scene;
    dEntObj_c *e;
    VsEntryPlayer *f;
    u32 i, k;
    int p, c;
    if (sc == 0 || *(u16 *)(sc + 12) != 6 || (e = *(dEntObj_c **)(sc + 80)) == 0) {
        if (g_mb_segment_buffer != 0)
            coop_lobby_drop(); /* its 13 files (80 KB on the root heap) go */
        return;
    }
    if (g_mb_segment_buffer == 0)
        return;
    sy = coop_get_sync();
    if (sy->lobby == 0) {
        l = (CoopLobby *)::operator new[](sizeof(CoopLobby));
        if (l == 0)
            return;
        for (i = 0; i < sizeof(CoopLobby) / 4; i++)
            ((u32 *)l)[i] = 0;
        l->btp[0] = 65535; /* the empty eye sequence: any frame the counter reaches */
        sy->lobby = l;
        m = (SharedFileRef *)l->fp;
        for (i = 0; i < 13; i++) {
            m[i].init_handle(coop_lobby_file(i));
            if (i == 12)
                dExtAnmTexPat_c::load_file(m[i]);
            else if ((i & 3) >= 2)
                dExtFrameCtrl_c::load_file(m[i]);
            else
                dExtSimpleModel_c::load_file(m[i]);
        }
        for (i = 0; i < 13; i++)
            if (m[i].file_ptr == 0) {
                l->done[0] = l->done[1] = l->done[2] = l->done[3] = 1; /* (missing: the Yoshis stay) */
                return;
            }
        dExtAnmTexPat_c::prepare(*(BMDFile *)m[5].file_ptr, *(BTPFile *)m[12].file_ptr);
        for (i = 0; i < 12; i++)
            l->nmat[i] = ((BMDFile *)m[i].file_ptr)->num_materials;
    }
    l = sy->lobby;
    m = (SharedFileRef *)l->fp;
    for (p = 0; p < 4; p++) {
        f = &e->m_players[p];
        if (l->done[p] || f->m_model.data.model_file == 0 || f->m_animation.data.model_file == 0)
            continue;
        c = coop_lobby_char(p);
        if (c < 0)
            continue; /* not known yet */
        l->done[p] = 1;
        if (c == 3)
            continue; /* Yoshi: the lobby's own */
        k = (u32)c * 4;
        ((BMDFile *)m[k].file_ptr)->num_materials = (u16)l->nmat[k]; /* real counts while */
        ((BMDFile *)m[k + 1].file_ptr)->num_materials = (u16)l->nmat[k + 1]; /* set_file builds */
        f->m_animation.set_file((BMDFile *)m[k + 1].file_ptr, 1, 1); /* the head, where the Yoshi's was */
        if (c == 1)
            f->m_texture_sequence.set_file(*(BTPFile *)m[12].file_ptr, 0, 0, 0); /* Luigi: held on frame 0 */
        else {
            f->m_texture_sequence.file = (BTPFile *)l->btp; /* no Yoshi eyes */
            f->m_texture_sequence.curr_frame = 0;
        }
        f->m_model.set_file((BMDFile *)m[k].file_ptr, 1, 1);
        f->m_model.set_anim(*(BCAFile *)m[k + 2].file_ptr, 0, 0, 4096, 0);
        f->m_model.data.model_file->num_materials = 0; /* the lobby paints its Yoshi colour into */
        f->m_animation.data.model_file->num_materials = 0; /* every material it counts: none */
    }
}
#pragma thumb off
