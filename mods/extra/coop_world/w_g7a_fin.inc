/* coop_world/w_g7a_fin.inc (G7a 29/12, the user's ask of 04:49; the plan: lots/cine.md, « La fin vue des deux côtés », G7b's
   review of 05:3x): the ending seen from both sides in the castle grounds. A player who was not in the last fight plays on
   there while the heroes' ending runs (CINÉ-FIN: w_fin.inc), and each side sees the other in its picture. No session
   between them: a hero (g_game_mode 2) stays out of every level (coop_my_level: #63's guard whole, the grounds' world the
   free players' alone, no hero its authority, none of its objects sent or played there). Each console of the other side
   is a body here, a player actor out of g_players[] with a vtable of its own (daPly_c's, in this overlay's data): its
   update is nothing (none of its code runs, its colliders never in their lists: no object and no player meets it), it is
   drawn as player 0 is (daPly_c::render's gate, coop_cannon_peer_gate, is for the session's numbers), and this package
   places and poses it each frame from its console's record's own block, relayed in every packet (four consoles: once a
   frame). Nothing resident: the bodies, their vtable and their table are this overlay's, new at each load (a body never
   outlives the grounds). A session writes that block where it runs; here we write it where none does (a hero; a free
   player alone while a hero is shown), its state 0 once we leave (the credits, a door, a pipe: f carries no mark, a
   session's runs through every 16-bit value). A hero: its record's first word CINÉ-FIN's (coop_fin_tell: 'L', 0xf0 + its
   script's number, its frame + 1, the taker, the heroes; one hero, the game's own ending: coop_fin_alone's, the same), from
   its fall on in this load of the grounds only (the credits never come back here as a hero); the spare bytes of the block
   we write: its body's height (m_model_offset_y >> 4, a kiss's) in mouth, its cap (m_has_no_cap) in the pad's bit 7, its
   character in its bits 0-1, the cap in its hand in its bits 2-3 (coop_gh_capk), the pad's bit 6 our mark.
   Here: a free player sees each hero (his fall, his flight, the script's poses); a hero sees each free player in the
   grounds (the other heroes stay the script's players, CINÉ-FIN's). Four heroes or alone: no body, nothing. */
#include "nitro/os/os_cpu_mode.h"
extern "C" const CoopLinkStep *coop_recv_4_link_step(int aid); /* (coop_four.cpp) a console's newest record */
extern "C" int coop_four(void);
extern "C" u8 g_carried_yoshi_egg_params; /* (crash_log.inc's) */
extern unsigned char g_prev_return_state;
void coop_head_held(daPly_c *p, u32 st, u16 aid, u16 afr, s32 lag); /* (coop_head.cpp) a puppet's animation at its frame */
#ifndef COOP_FIN_ROWS_READY
#define COOP_FIN_ROWS_READY() 0 /* (CINÉ-FIN's v2: coop_fin_rows_ready, its rows past the animation table filled here) */
#endif
#pragma section coop_lv01 begin
namespace coop_gh {
#define COOP_GH_STALE 150  /* frames with no new block: its body hidden (5 s: a console paused, off, a level left unsaid) */
#define COOP_GH_DROP  60   /* frames hidden: its body gone (its models' heap back) */
#define COOP_GH_ME    0x40 /* own.pad: a block of ours (bits 0-1 its character, 2-3 the cap in its hand, 7 no cap) */
#define COOP_GH_CAP   0x0c /* ...the cap in its hand (coop_gh_capk) */
#define COOP_GH_YOSHI 2    /* m_vs_yoshi_material_param per colour (daPly_c::render; w_b1.inc's COOP_B1_YOSHI_STEP) */
#define COOP_GH_VT    40   /* daPly_c's vtable, its slots copied (fBase_c's 17, dActor_c's 13, the rest daPly_c's or past) */
#define COOP_GH_VT_UPDATE 6 /* fBase_c::behavior */
#define COOP_GH_VT_DRAW   9 /* fBase_c::render (coop_native/opening.inc's COOP_ACTOR_RENDER_SLOT) */
#define COOP_GH_XN 3      /* a lone hero's script players besides its own player (the game's scene: Mario, Yoshi, Luigi,
                             Wario, cutscene_script.cpp): their bodies too, after the aids' */
#define COOP_GH_N  (COOP_MAX_PLAYERS + COOP_GH_XN)
#define COOP_GH_XB 12     /* bytes of one in its record's in[1..] (no session writes them there): x, y, z in quarter units
                             (s16), its angle's high byte, 0x80 | its character | no cap << 2 | the cap in its hand << 3,
                             its animation, its frame */
typedef s32 (*CoopGhFn)(daPly_c *);
static struct {
    CoopLinkStepOwn t[COOP_MAX_PLAYERS]; /* by aid: its newest block, read whole */
    CoopLinkStepOwn xt[COOP_GH_XN];      /* the lone hero's script players, as blocks */
    u32 uid[COOP_GH_N];                  /* by aid, then the script players: its body's unique_id (0: none) */
    u8 age[COOP_MAX_PLAYERS];            /* frames since its block last changed (255: more) */
    u8 off[COOP_GH_N];                   /* frames its body has been hidden (255: more) */
    u8 xin[COOP_GH_XN * COOP_GH_XB];     /* the lone hero's script players, as its record had them */
    u32 cap[COOP_GH_N];                  /* by body: the cap in its hand, its unique_id (0: none) */
    u8 capk[COOP_GH_N];                  /* ...its kind, as made (coop_gh_capk's; 0: none) */
    u8 hero;                             /* by aid: its record says it plays the ending */
    u8 shown;                            /* by body: shown this frame */
    u8 seen;                             /* 0: the grounds just loaded, 1: their first frame, 2: on */
    u8 fell;                             /* the ending's fall ran in this load of the grounds: in mode 2, a hero */
    s16 our;                             /* our block's f, where we write it */
    CoopGhFn draw;                       /* daPly_c's render, as its vtable had it */
    void *vt[COOP_GH_VT];                /* the bodies' vtable */
} s_gh;
static int coop_gh_lone(u32 w) { u32 m = w >> 28; return m != 0 && (m & (m - 1)) == 0; } /* (CINÉ-FIN's word: one hero, the
                                                                                     game's own scene, RETAIL) */
static void coop_gh_xout(daPly_c *q, int lone);
static void coop_gh_xframe(int me, int *spawn);
static u32 coop_gh_capk(const daPly_c *p);
static void coop_gh_cap(daPly_c *p, int k, u32 kind);
}
#pragma section coop_lv01 end
/* its code in OV089, bank 4's first, the castle grounds' (stage_scene.cpp s_level_actor_banks: loaded and dropped with
   their overlay), in CINÉ-FIN's section there (w_fin.inc's coop_ov089, tools/fast_mod_build.py OV_SECTIONS): their level
   slot's room; its data, above, in theirs */
#pragma section coop_ov089 begin
namespace coop_gh {
static int coop_gh_told(u32 w) { return (w & 0xff) == 'L' && (w >> 8 & 0xff) >= 0xf0; } /* (w_fin.inc's COOP_FIN_TOLD) */
/* (a body: none of its code; this package poses it) its visibility here, after a session's coop_sync_cull rewrote the
   bits 0x38 of every actor (actor_fixes.inc: our hide undone, the body drawn on frozen with its shadow; or a shown one
   hidden by the players' clip bits): shown or hidden as our last frame said (G7b 29/12) */
static s32 coop_gh_update(daPly_c *p) {
    int k;
    for (k = 0; k < COOP_GH_N && s_gh.uid[k] != p->unique_id; k++)
        ;
    p->m_flags = k < COOP_GH_N && (s_gh.shown >> k & 1) != 0 ? p->m_flags & ~0x38u : p->m_flags | 0x38u;
    return 1;
}
static s32 coop_gh_draw(daPly_c *p) { /* (as player 0: drawn wherever its console is) */
    u8 no = p->m_player_no;
    s32 r;
    p->m_player_no = 0;
    r = s_gh.draw(p);
    p->m_player_no = no;
    return r;
}
/* aid's newest record (two consoles: the other's; 0 none) */
static const CoopLinkStep *coop_gh_rec(int a, int me) {
    if (coop_four())
        return coop_recv_4_link_step(a);
    return a == (me ^ 1) ? (const CoopLinkStep *)(const void *)coop_recv_enemies() : 0;
}
/* our block, where no session writes it: our player now (as coop_sync_take), or none (state 0) as we leave */
static void coop_gh_out(daPly_c *q, int leaving) {
    CoopLinkStepOwn *o = &((CoopLinkStep *)(void *)coop_send_enemies())->own;
    dExtAnm2Model_c *body = q->m_models.m_body_models[q->get_body_model_id(q->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    OSIntrMode e = OS_DisableInterrupts(); /* (sent from an interrupt: never half written) */
    o->f = s_gh.our = (s16)((s_gh.our + 1) & 0x7fff);
    o->ry = q->m_angle.y;
    o->x = q->m_pos.x;
    o->y = q->m_pos.y;
    o->z = q->m_pos.z;
    o->anim = (u16)(q->m_char_file_base >> 2);
    o->afr = (u16)(body ? (u32)body->curr_frame >> 8 : 0);
    o->st = leaving ? 0 : (u32)q->m_state;
    o->mouth = (u16)(q->m_model_offset_y >> 4);
    o->area = q->m_area_id;
    o->pad = (u8)(COOP_GH_ME | (q->create_param & 3) | coop_gh_capk(q) << 2 | (q->m_has_no_cap ? 0x80 : 0));
    coop_gh_xout(q, !leaving && coop_gh_lone(*(const u32 *)(const void *)coop_send_enemies()));
    OS_RestoreInterrupts(e);
}
/* aid a's body (0: none) */
static daPly_c *coop_gh_body(int a) {
    daPly_c *p = s_gh.uid[a] != 0 ? (daPly_c *)dActor_c::find_with_id(s_gh.uid[a]) : 0;
    if (p == 0)
        s_gh.uid[a] = 0;
    return p;
}
static void coop_gh_hide(daPly_c *p, int a) {
    coop_gh_cap(p, a, 0); /* (the cap in its hand gone with it) */
    p->m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
    if (s_gh.off[a] < 255)
        s_gh.off[a]++;
    if (s_gh.off[a] > COOP_GH_DROP && !p->should_be_killed)
        p->mark_for_destruction();
}
/* a new body (k: its place in s_gh) of aid a's console, character ch, where its block says, its vtable ours */
static daPly_c *coop_gh_new(int k, int a, int me, int ch, const CoopLinkStepOwn *t) {
    daPly_c *p;
    FxVec3 at;
    Vector316 ang;
    u8 egg = g_carried_yoshi_egg_params, ret = g_prev_return_state;
    void **v;
    at.x = t->x;
    at.y = t->y;
    at.z = t->z;
    ang.x = ang.z = 0;
    ang.y = t->ry;
    g_carried_yoshi_egg_params = 0; /* (ours: init_resources gives it to any Yoshi it makes) */
    g_prev_return_state = 0;        /* (a death's return heals its number's health: a member's) */
    p = (daPly_c *)dActor_c::spawn(PROFILE_PLAYER, (u32)(a != 0 ? a : me) << 6 | (u32)ch << 3 | (u32)ch, at, &ang, -1, -1);
    g_carried_yoshi_egg_params = egg;
    g_prev_return_state = ret;
    if (p == 0)
        return 0;
    v = *(void ***)(void *)p;
    if (s_gh.vt[0] == 0) {
        int j;
        for (j = 0; j < COOP_GH_VT; j++)
            s_gh.vt[j] = v[j];
        s_gh.draw = (CoopGhFn)v[COOP_GH_VT_DRAW];
        s_gh.vt[COOP_GH_VT_UPDATE] = (void *)&coop_gh_update;
        s_gh.vt[COOP_GH_VT_DRAW] = (void *)&coop_gh_draw;
    }
    *(void ***)(void *)p = s_gh.vt;
    s_gh.uid[k] = p->unique_id;
    return p;
}
/* body k (aid a's console's) as its block says, its character ch, the colour of aid col's Yoshi (spawned at most one a
   frame: *spawn) */
static void coop_gh_pose(int k, int a, int me, int ch, int col, const CoopLinkStepOwn *t, int *spawn) {
    daPly_c *p = coop_gh_body(k), *q = g_players[0];
    u32 anim = t->anim;
    if (p != 0 && (p->should_be_killed || (p->create_param & 3) != (u32)ch)) {
        if (!p->should_be_killed)
            p->mark_for_destruction(); /* (its console plays another now: the new one once it is gone) */
        return;
    }
    if (p == 0) {
        if (*spawn || (p = coop_gh_new(k, a, me, ch, t)) == 0)
            return;
        *spawn = 1;
    }
    s_gh.off[k] = 0;
    s_gh.shown |= (u8)(1 << k);
    p->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
    p->m_pos.x = t->x;
    p->m_pos.y = t->y;
    p->m_pos.z = t->z;
    p->m_prev_pos = p->m_pos;
    p->m_angle.y = p->m_prev_angle.y = t->ry;
    p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
    if ((t->pad & COOP_GH_ME) != 0 && (s_gh.hero >> a & 1) != 0) { /* (a hero's: its height in a kiss, its cap) */
        p->m_model_offset_y = (s32)(s16)t->mouth << 4;
        p->m_has_no_cap = (u8)(t->pad >> 7);
        coop_gh_cap(p, k, (u32)(t->pad & COOP_GH_CAP) >> 2);
    }
    if (anim < PLAYER_ANIM_COUNT)
        coop_head_held(p, t->st, (u16)anim, t->afr, s_gh.age[a]);
    else if (COOP_FIN_ROWS_READY()) { /* (CINÉ-FIN's rows past the table: theirs, filled here before Peach) */
        dExtAnm2Model_c *body;
        if (anim << 2 != p->m_char_file_base)
            p->set_anim(anim, 0, FX32_ONE, 0);
        body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        if (body)
            body->curr_frame = (fx32)((u32)t->afr << 8);
        p->reset_head_and_spine_rot();
    } /* (else its pose as it was) */
    if (q != 0)
        p->m_vs_yoshi_material_param = q->m_vs_yoshi_material_param + (col - me) * COOP_GH_YOSHI; /* (drawn as player 0:
                                                                                    render adds our aid's) */
    p->md_cc_ac_pos_c.clear();
    p->m_attack_clsn.clear();
    p->prepare_draw(); /* its model, its shadow */
}
static void coop_gh_frame(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    daPly_c *q = g_players[0];
    u32 *o;
    int a, me, spawn = 0, mode2 = g_game_mode == GAME_MODE_CASTLE_FALL, hero, on;
    u8 was = s_gh.shown;
    if (rt == 0) /* (no runtime: no link, nothing; the 1.4 has no solo, G7b 29/12: no read at 0 ever) */
        return;
    o = (u32 *)(void *)coop_send_enemies();
    me = rt->localAid & (COOP_MAX_PLAYERS - 1);
    if (mode2 && (g_running_kuppa_script == s_cutscene_ending_mario_fall || (*o & 0xffff) == ('L' | 0xf1 << 8)))
        s_gh.fell = 1; /* (its fall: the game's, or CINÉ-FIN's first step, told before us this frame) */
    hero = mode2 && s_gh.fell;
    on = q != 0 && coop_is_active() && (!mode2 || hero); /* (mode 2 with no fall here: the credits' end, nothing) */
    if (!s_gh.seen) { /* (the grounds just loaded: a block is new once it changes before us, not an old one) */
        s_gh.seen = 1;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            s_gh.age[a] = 255;
    }
    s_gh.shown = s_gh.hero = 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopLinkStep *r;
        daPly_c *p;
        u32 w;
        int want = 0;
        if (a != me && on && (r = coop_gh_rec(a, me)) != 0) {
            OSIntrMode e = OS_DisableInterrupts(); /* (the link's interrupt writes it) */
            w = *(const u32 *)(const void *)r;
            if (r->own.f != s_gh.t[a].f && s_gh.seen > 1)
                s_gh.age[a] = 0;
            else if (s_gh.age[a] < 255)
                s_gh.age[a]++;
            s_gh.t[a] = r->own;
            OS_RestoreInterrupts(e);
            if (coop_gh_told(w))
                s_gh.hero |= (u8)(1 << a);
            want = (rt->connectedMask >> a & 1) && s_gh.t[a].st != 0 && s_gh.age[a] < COOP_GH_STALE &&
                   (hero ? !coop_gh_told(w) && rt->peers[a].levelId == SUBLEVEL_MAIN_CASTLE /* (a free player here) */
                         : coop_gh_told(w) && (s_gh.t[a].pad & COOP_GH_ME) != 0); /* (a hero, its block ours) */
        }
        if (want)
            coop_gh_pose(a, a, me, hero ? rt->peers[a].character & 3 : s_gh.t[a].pad & 3, a, &s_gh.t[a], &spawn);
        else if ((p = coop_gh_body(a)) != 0)
            coop_gh_hide(p, a);
    }
    s_gh.seen = 2;
    coop_gh_xframe(hero || !on ? -1 : me, &spawn); /* (a free player: a lone hero's script players) */
    if (!on)
        return;
    if (!coop_native_running() && (hero || (was | s_gh.shown) != 0)) /* (no session writes our block: we do) */
        coop_gh_out(q, g_next_sublevel >= 0);
}
}
#pragma section coop_ov089 end
#pragma section coop_lv01 begin /* (OV009's room: CINÉ-FIN 29/12, OV089 near full) */
namespace coop_gh {
/* (our record, a lone hero's, the interrupts off) its script players but our own, 3 at most: 0x80 off where none */
static void coop_gh_xout(daPly_c *q, int lone) {
    u8 *d = (u8 *)(void *)&((CoopLinkStep *)(void *)coop_send_enemies())->in[1];
    int i, k = 0;
    for (i = 0; i < COOP_MAX_PLAYERS && k < COOP_GH_XN; i++) {
        u32 id = g_kuppa_script_player_i_ds[i];
        daPly_c *p;
        dExtAnm2Model_c *body;
        u32 fr;
        if (!lone || id == 0 || id == q->unique_id || (p = (daPly_c *)dActor_c::find_with_id(id)) == 0)
            continue;
        body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        fr = body ? (u32)body->curr_frame >> 8 : 0;
        d[0] = (u8)(p->m_pos.x >> 10);
        d[1] = (u8)(p->m_pos.x >> 18);
        d[2] = (u8)(p->m_pos.y >> 10);
        d[3] = (u8)(p->m_pos.y >> 18);
        d[4] = (u8)(p->m_pos.z >> 10);
        d[5] = (u8)(p->m_pos.z >> 18);
        d[6] = (u8)((u16)p->m_angle.y >> 8);
        d[7] = (u8)(0x80 | (p->create_param & 3) | (p->m_has_no_cap ? 4 : 0) | coop_gh_capk(p) << 3);
        d[8] = (u8)(p->m_char_file_base >> 2);
        d[9] = (u8)(p->m_char_file_base >> 10);
        d[10] = (u8)fr;
        d[11] = (u8)(fr >> 8);
        d += COOP_GH_XB;
        k++;
    }
    for (; k < COOP_GH_XN; k++, d += COOP_GH_XB)
        d[7] = 0;
}
/* (a free player's frame, me -1 elsewhere) the lone hero's script players, by its record, with its body: theirs too, its
   lag theirs; the script's Yoshi green (aid 0's colour, as coop_b1_cake_yoshi alone) */
static void coop_gh_xframe(int me, int *spawn) {
    int a, k;
    for (a = 0; me >= 0 && a < COOP_MAX_PLAYERS; a++) {
        const CoopLinkStep *r;
        OSIntrMode e;
        int lone;
        if ((s_gh.shown >> a & 1) == 0 || (r = coop_gh_rec(a, me)) == 0)
            continue;
        e = OS_DisableInterrupts();
        if ((lone = coop_gh_lone(*(const u32 *)(const void *)r)) != 0)
            MI_CpuCopy8(&r->in[1], s_gh.xin, sizeof(s_gh.xin));
        OS_RestoreInterrupts(e);
        if (lone)
            break;
    }
    for (k = 0; k < COOP_GH_XN; k++) {
        const u8 *d = s_gh.xin + k * COOP_GH_XB;
        CoopLinkStepOwn *t = &s_gh.xt[k];
        daPly_c *p;
        if (me >= 0 && a < COOP_MAX_PLAYERS && (d[7] & 0x80) != 0) {
            t->x = (s32)(s16)(d[0] | d[1] << 8) << 10;
            t->y = (s32)(s16)(d[2] | d[3] << 8) << 10;
            t->z = (s32)(s16)(d[4] | d[5] << 8) << 10;
            t->ry = (s16)(d[6] << 8);
            t->anim = (u16)(d[8] | d[9] << 8);
            t->afr = (u16)(d[10] | d[11] << 8);
            t->st = 1;
            t->mouth = 0;
            t->pad = (u8)(COOP_GH_ME | (d[7] & 3) | (d[7] & 4) << 5 | (d[7] >> 1 & COOP_GH_CAP));
            coop_gh_pose(COOP_MAX_PLAYERS + k, a, me, d[7] & 3, 0, t, spawn);
        } else if ((p = coop_gh_body(COOP_MAX_PLAYERS + k)) != 0)
            coop_gh_hide(p, COOP_MAX_PLAYERS + k);
    }
}
#define COOP_GH_CAP_TYPE 0x13 /* (cap.cpp: TYPE_ENDING_A, B, C are 0x14-0x16) */
/* p's cap in its hand (a hero's, a script player's): the kind of the actor change_anim_script makes for its ending's
   script (ED_CAP_OFF, ED_KISS_WAIT, ED_KISS_TO_POSE: 8-10, the cap's types 0x14-0x16), 1-3; 0 none */
static u32 coop_gh_capk(const daPly_c *p) {
    u32 s = (u32)p->m_anim_script_id - 7;
    return p->m_cap_actor != 0 && s - 1 < 3 ? s : 0;
}
/* (body p, its place k: a hero's) the cap in its hand as its block says (kind: coop_gh_capk's; x174): retail's actor, made
   as change_anim_script makes it (its own animation from its start, as the hero's there), kept on the body as
   update_anim_script keeps it on its player; its collider off (refresh_frame: never in the list, so no player meets it,
   none takes it, no tongue). Another kind, another cap (retail's change); one that ends by itself (the toss) is not made
   again */
static void coop_gh_cap(daPly_c *p, int k, u32 kind) {
    dActor_c *c = s_gh.cap[k] != 0 ? dActor_c::find_with_id(s_gh.cap[k]) : 0;
    if (kind != s_gh.capk[k]) {
        if (c != 0 && !c->should_be_killed)
            c->mark_for_destruction();
        s_gh.capk[k] = (u8)kind;
        s_gh.cap[k] = 0;
        c = kind != 0 ? dActor_c::spawn(PROFILE_OBJ_MARIO_CAP, (kind + COOP_GH_CAP_TYPE) | (p->create_param & 3) << 8,
                                        p->m_pos, 0, p->m_area_id, -1)
                      : 0;
        if (c == 0)
            return;
        ((daObjMarioCap_c *)c)->md_cc_ac_c.flags |= DCC_DISABLED;
        s_gh.cap[k] = c->unique_id;
    }
    if (c != 0) {
        c->m_pos = p->m_pos;
        c->m_angle = p->m_angle;
    }
}
}
#pragma section coop_lv01 end
/* (no package of its own: a line in lv_pkgs.inc is 5 resident bytes, _dadd's phase 20 mod 32 lost; the grounds'
   package, coop_b1_01_frame in w_b1.inc, calls coop_gh_frame right after CINÉ-FIN's coop_fin_frame) */
