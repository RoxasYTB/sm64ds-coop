/* coop_world.cpp's level packages (B, coordinator 27/12 17:46, lots/b-dyn.md §3.10): the butterflies
   (daBtfly_c, ov100) draw alike on every console. Each draws from a stream of its own (coop_world_seed,
   coop_world.h), seeded at its first update here by what every console gives it (its home, its param, its
   angle at its birth: two born at one place were given two angles), then by its state and its count at each
   update. So a swarm comes out the same everywhere (which one is the 1-up, which ones the bombs), each one flies
   the same way and turns into its 1-up or its bomb where it does everywhere, a few frames apart (its nearest
   player: a puppet a few frames late). The 1-up, born in play of a butterfly each console has its own, is
   made once, by the level's authority (its line here: COOP_WDF_AUTH), the others' copy made at its place.
   Its code once in each level's overlay with such butterflies (CORE-API.md §10: BTF_LV the level on two
   digits, BTF_NUM its number; BTF(x) coop_lvNN_btf_x), each copy its own CoopLvPkg (nothing const).
   ov100 is loaded in those levels (s_level_actor_banks: its bank 6, variant 1). */
#ifndef COOP_BTF_ONCE
#define COOP_BTF_ONCE
#define BTF_P(lv, x) coop_lv##lv##_btf_##x
#define BTF_Q(lv, x) BTF_P(lv, x)
#define BTF(x) BTF_Q(BTF_LV, x)
#define BTF_SEED_AT 0x3f2           /* its seed, 0 before its first update here: daBtfly_c's 2 bytes after m_use_anim_model, its
                                       last field (0x3f1), free (butterfly.h's size, 0x3f4) */
#define BTF_BEHAVIOR_SLOT 6         /* (an actor's behavior() in its vtable) */
#define BTF_GROUP_MASK 0x30         /* (butterfly.cpp's) a released one's group: plain or bombs; else a swarm's */
#define BTF_GROUP_PLAIN 0x10
#define BTF_GROUP_BOMB 0x20
#define BTF_BOB_FRAMES 100          /* (butterfly.cpp's BTFLY_BOB_FRAMES: init_resources' count for a swarm's) */
#define BTF_WAIT 1                  /* (butterfly.cpp's BTFLY_STATE_WAIT, _FOLLOW_PLAYER, _RETURN_HOME) */
#define BTF_FOLLOW 2
#define BTF_HOME 3
#define BTF_FOLLOW_R FX32_CONST(1200) /* (update_follow_player's: past this from its home, flat, it goes back) */
#define BTF_FOLLOW_DY FX32_CONST(1000) /* (update_wait's 1000: no wake for a player that far above or below) */
#define BTF_KIND_SWARM 0            /* (butterfly.cpp's BTFLY_KIND_SWARM) */
#define BTF_SEED(b) ((u16 *)((u8 *)(b) + BTF_SEED_AT))
#define BTF_REC 11                  /* a swarm butterfly away from its home in its level's stream (WP-C 28/12): its name
                                       (its seed), its place, its heading and pitch (their high bytes), its way home
                                       (bit 7) and its count */
extern daPly_c *g_closest_player_cache; /* closest_player's answer, this actor (0 before each behavior) */
typedef int (*BtfBehavior)(daBtfly_c *);
extern "C" BtfBehavior _ZTV9daBtfly_c[]; /* (ov100: its class's vtable) */
#endif

static BtfBehavior BTF(retail); /* (its level's: retail's behavior, ov100 loaded again with each level) */
/* (WP-C, coordinator 28/12, BOT-S1's WF: a butterfly at Luigi's feet on his console, at its home on Mario's, 8.3 s)
   Retail's swarm butterfly wakes at 1000 (3D), goes home past 1200 from its home (flat), and keeps going home while
   a player is within 3000: a threshold one console crossed a few frames before the other (a puppet a few frames
   late) left them in two states for as long as the player stayed. Here it follows while the nearest player to its
   home is within 1200 of it flat (its follow's own test) and less than 1000 above or below it (the coordinator 28/12:
   as retail's wake, never up to a player far above), and goes home otherwise, waiting, going home or following: one
   state for one place of the players, on every console (each one's flight from there its own, a few frames apart). */
static void BTF(follow)(daBtfly_c *b) {
    daPly_c *p;
    FxVec3 d;
    s32 x, y, z;
    int near;
    if ((u32)(b->m_state - BTF_WAIT) > (u32)(BTF_HOME - BTF_WAIT))
        return; /* (the swarm's three states only: a released one's are its own) */
    x = b->m_pos.x; /* (G7b: the nearest to its home, as update_follow_player asks, not to where it flies back now: */
    y = b->m_pos.y; /*  update_return_home's answer, in the cache, is from there) */
    z = b->m_pos.z;
    b->m_pos.x = b->m_home_pos.x;
    b->m_pos.y = b->m_home_pos.y;
    b->m_pos.z = b->m_home_pos.z;
    g_closest_player_cache = 0;
    p = b->closest_player();
    g_closest_player_cache = 0;
    b->m_pos.x = x;
    b->m_pos.y = y;
    b->m_pos.z = z;
    if (p == 0)
        return;
    vec3_sub(&d, &b->m_home_pos, &p->m_pos);
    near = vec3_horz_len(&d) <= BTF_FOLLOW_R && d.y < BTF_FOLLOW_DY && d.y > -BTF_FOLLOW_DY;
    if (b->m_state == BTF_FOLLOW) {
        if (!near)
            b->m_state = BTF_HOME; /* (update_follow_player's own way home) */
        return;
    }
    if (!near)
        return;
    if (b->m_state == BTF_WAIT)
        b->m_prev_angle.y = vec3_horz_angle(&b->m_pos, &p->m_pos); /* (update_wait's: its heading to the player) */
    b->m_state = BTF_FOLLOW;
}
static int BTF(behavior)(daBtfly_c *b) {
    u16 *seed = (u16 *)((u8 *)b + BTF_SEED_AT);
    u32 g = b->create_param & BTF_GROUP_MASK;
    int was, r;
    if (*seed == 0) { /* its first update here: its seed, and init_resources' draws again from it */
        *seed = (u16)(coop_world_seed((u32)(b->m_home_pos.x ^ b->m_home_pos.z), b->create_param ^ (u32)(u16)b->m_prev_angle.y << 16) | 1);
        was = coop_world_rng_in(coop_world_seed(*seed, 0xffffffffu));
        if (g != BTF_GROUP_PLAIN && g != BTF_GROUP_BOMB)
            b->m_state_timer = (s32)(((u32)random_int_internal(&g_actor_rng.value) >> 16) % BTF_BOB_FRAMES);
        r = random_int_internal(&g_actor_rng.value);
        b->m_anm_model.curr_frame = (fx32)((((u32)r % b->m_anm_model.get_frame_count()) << 16) >> 4);
        coop_world_rng_out(was);
    }
    was = coop_world_rng_in(coop_world_seed(*seed, (u32)b->m_state << 16 ^ (u32)b->m_state_timer));
    r = BTF(retail)(b);
    coop_world_rng_out(was);
    BTF(follow)(b);
    return r;
}
/* each frame (its level's packages): the butterflies' behavior ours, once the level's ov100 is in (retail's vtable again) */
static void BTF(frame)(void) {
    if (_ZTV9daBtfly_c[BTF_BEHAVIOR_SLOT] != BTF(behavior)) {
        BTF(retail) = _ZTV9daBtfly_c[BTF_BEHAVIOR_SLOT];
        _ZTV9daBtfly_c[BTF_BEHAVIOR_SLOT] = BTF(behavior);
    }
}
/* (WP-C, coordinator 28/12 05:19, BOT-S1's WF 5 in 4P on l46lean, DESYNC.md:354-355: as Wario came in, two butterflies
   686 and 570 apart for 3.0 and 1.8 s; as Yoshi did, one for 2.5 s) Its state is the same everywhere (BTF(follow): the
   nearest player to its home), not its place: a console coming in has its swarm at home, where the others' already fly
   by a player. The authority streams its swarm butterflies away from home (following or going back) in turn, one a
   record: the others take its place (eased, at once when far), its heading and pitch, its state and its count (its
   draws from there the same). Its name its seed (two of one name: the nearest); one not run here yet (no seed)
   waits. */
static u16 BTF(turn); /* (bss) the butterflies away streamed in this round */
static int BTF(out)(u8 *d, int room) {
    dActor_c *a = 0;
    daBtfly_c *b;
    u32 k = 0;
    if (room < BTF_REC || !coop_world_am_authority())
        return 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_BUTTERFLY, a)) != 0) {
        b = (daBtfly_c *)a;
        if (b->m_kind == BTF_KIND_SWARM && (u32)(b->m_state - BTF_FOLLOW) <= (u32)(BTF_HOME - BTF_FOLLOW) &&
            *BTF_SEED(b) != 0 && k++ >= BTF(turn)) {
            BTF(turn) = (u16)k;
            coop_w_put16(d, *BTF_SEED(b));
            coop_w_put16(d + 2, (u32)(a->m_pos.x >> 12));
            coop_w_put16(d + 4, (u32)(a->m_pos.y >> 12));
            coop_w_put16(d + 6, (u32)(a->m_pos.z >> 12));
            d[8] = (u8)((u16)a->m_prev_angle.y >> 8);
            d[9] = (u8)((u16)a->m_prev_angle.x >> 8);
            d[10] = (u8)((b->m_state == BTF_HOME) << 7 | ((u32)b->m_state_timer & 0x7f));
            return BTF_REC;
        }
    }
    BTF(turn) = 0; /* (the round over: from the first again) */
    return 0;
}
static void BTF(in)(int aid, const u8 *d, int len, s16 f) {
    dActor_c *a = 0, *c = 0;
    daBtfly_c *b;
    u8 t[11];
    u32 m, best = 0xffffffffu;
    s32 x, y, z;
    (void)f;
    if (len != BTF_REC || aid != coop_world_authority())
        return;
    x = (s16)coop_w_get16(d + 2);
    y = (s16)coop_w_get16(d + 4);
    z = (s16)coop_w_get16(d + 6);
    while ((a = dActor_c::find_with_actor_id(PROFILE_BUTTERFLY, a)) != 0) { /* (of its name, the nearest) */
        b = (daBtfly_c *)a;
        if (b->m_kind == BTF_KIND_SWARM && (u32)(b->m_state - BTF_WAIT) <= (u32)(BTF_HOME - BTF_WAIT) &&
            (u32)*BTF_SEED(b) == coop_w_get16(d) &&
            (m = (u32)coop_w_abs(x - (a->m_pos.x >> 12)) + (u32)coop_w_abs(y - (a->m_pos.y >> 12)) +
                 (u32)coop_w_abs(z - (a->m_pos.z >> 12))) < best) {
            best = m;
            c = a;
        }
    }
    if (c == 0)
        return;
    b = (daBtfly_c *)c;
    MI_CpuCopy8(d + 2, t, 6); /* (the core's snapshot: its place, its heading, no step) */
    t[6] = 0;
    t[7] = d[8];
    t[8] = t[9] = t[10] = 0;
    coop_world_take_pos(c, t, 0);
    c->m_prev_angle.y = c->m_angle.y; /* (its behavior puts m_angle.y from it) */
    c->m_prev_angle.x = (s16)((u32)d[9] << 8);
    b->m_state = d[10] & 0x80 ? BTF_HOME : BTF_FOLLOW;
    b->m_state_timer = d[10] & 0x7f;
}
/* the 1-up a butterfly turns into (butterfly.cpp's spawn, param 0: its call site does not read it, ONE); a ? block's or
   an item tag's of the level too, made by its decider (their wid) */
static CoopWorldDyn BTF(dyn)[] = {
    {PROFILE_ONEUPKINOKO, COOP_WDF_ONE | COOP_WDF_MAKE | COOP_WDF_AUTH, 0, 0, 0, 0, 0xffff, 0, 0, 0, 0, 0},
#ifdef BTF_DYN_MORE
    BTF_DYN_MORE, /* (another part of this level's, on this package's line: coop_world.cpp) */
#endif
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab BTF(tab) = {BTF(dyn)};
CoopLvPkg BTF(pkg) = {COOP_LV_MAGIC, BTF_NUM, {0, 0, 0},
#ifdef BTF_CLS
                      BTF_CLS, /* (its classes, the same) */
#else
                      0,
#endif
                      BTF(frame), 0, 0, 0, BTF(out), BTF(in), 0, &BTF(tab)};
