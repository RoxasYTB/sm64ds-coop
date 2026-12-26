/* sm64ds-coop: the retail WBT public API, never used by the co-op link
   (only the retail WFS code called it): stubbed, its space hosts the
   particle sync. */
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "coop.h"
#include "engine/particle/particle_engine.h"
#include "nitro/hw/memory_map.h"
extern "C" char _ZN5g_oam14g_mm_cap_iconsE[], _ZN5g_oam17g_mm_vs_cap_iconsE[];
#define coop_minimap_cap_icons _ZN5g_oam14g_mm_cap_iconsE
#define coop_minimap_vs_cap_icons _ZN5g_oam17g_mm_vs_cap_iconsE
extern "C" {
int sLastServedAid = -1;
int sOwnAid = -1;
/* The retail range's bss: +0..+0x86c was the WBT work (now only the Yoshi life icon's
   row, +0 and +0x20); +0x86c.. holds live retail labels the full build places inside this
   object (CTRDGi_Work, the C runtime's __cs / atexit / s_signal_handlers, the destructor chain):
   it keeps its 0xf60 */
u8 sWbtBssTail[3936] __attribute__((aligned(4)));
}

extern "C" daPly_c *g_players[];
extern "C" unsigned char g_game_mode;
#if COOP_NATIVE /* coop_native() whenever active: the old state streaming never runs */
static inline int coop_on(void) { return 0; }
#else
static inline int coop_on(void) { return coop_is_active() && g_game_mode != 1 && !coop_native(); }
#endif

/* sm64ds-coop: the particles our player's code starts go to the other
   console too (d_a_ply_methods calls these instead of Particle::EffectSystem's). */
static CoopPlayerState *coop_local_stats(void) {
    CoopFx *fx = coop_local_fx();
    return fx ? (CoopPlayerState *)((u8 *)fx - 28) : 0;
}

static void coop_particle_note(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d, int kind = 0) {
    CoopSync *sy;
    CoopPlayerState *st;
    CoopParticle *c;
    daPly_c *me = g_players[0];
    int k;
    if (!coop_on() || me == 0 || (st = coop_local_stats()) == 0)
        return;
    sy = coop_get_sync();
    if (sy->cur != (dActor_c *)me)
        return; /* not our player's own update (the puppet's, or another actor) */
    pid &= COOP_PTCL_ID_MASK;
    if (uid == U32_MAX) { /* new_simple */
        uid = 0;
        pid |= COOP_PTCL_SIMPLE;
    }
    if (d != 0)
        pid |= COOP_PTCL_DIR;
    if (uid != 0) { /* a kept emitter: state, every frame */
        for (k = 0; k < 3 && ((st->em[k].pid & COOP_PTCL_ID_MASK) != (pid & COOP_PTCL_ID_MASK) || st->em[k].kind != kind); k++)
            ;
        if (k == 3)
            for (k = 0; k < 3 && st->em[k].pid != 0; k++)
                ;
        if (k == 3)
            k = 0;
        c = &st->em[k];
        sy->emF[k] = sy->logFrame;
    } else {
        c = &st->one[st->ptSeq % 3];
        st->ptSeq++;
    }
    c->pid = (u16)pid;
    c->kind = (u16)kind;
    c->o[0] = (s16)((x - me->m_pos.x) >> 12);
    c->o[1] = (s16)((y - me->m_pos.y) >> 12);
    c->o[2] = (s16)((z - me->m_pos.z) >> 12);
    c->d[0] = d ? d->x : 0;
    c->d[1] = d ? d->y : 0;
    c->d[2] = d ? d->z : 0;
}

/* the running/sliding/landing dust: its own helpers, ids 0x3ffe / 0x3ffd */
extern "C++" void coop_dust_at(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, COOP_PTCL_RUN_DUST, x, y, z, 0);
    ParticleFx::running_sliding_dust_at(x, y, z);
}

extern "C++" void coop_mega_dust_at(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, COOP_PTCL_LAND_DUST, x, y, z, 0);
    ParticleFx::mega_running_sliding_dust_at(x, y, z);
}

#define COOP_WATER(N, K) \
extern "C++" u32 coop_##N(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d) { \
    coop_particle_note(uid ? uid : 0, pid, x, y, z, d, K); \
    return ParticleFx::EffectSystem::N(uid, pid, x, y, z, d); \
}
COOP_WATER(new_fit_water, 1)
COOP_WATER(new_check_water_ripple, 2)
COOP_WATER(new_fit_water_raised, 3)
COOP_WATER(new_check_water, 4)
extern "C++" u32 coop_new_splash(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, 1, x, y, z, 0, 5);
    return ParticleFx::EffectSystem::new_splash(x, y, z);
}
extern "C++" void coop_new_big_splash(fx32 x, fx32 y, fx32 z) {
    coop_particle_note(0, 1, x, y, z, 0, 6);
    ParticleFx::EffectSystem::new_big_splash(x, y, z);
}

extern "C++" u32 coop_new_bubble(const FxVec3 &v) {
    coop_particle_note(1, 1, v.x, v.y, v.z, 0, 7); /* kept: the ring stays free for the splashes */
    return ParticleFx::EffectSystem::new_bubble(v.x, v.y, v.z);
}

static u32 coop_particle_start(int kind, u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d) {
    switch (kind) {
    case 1: return ParticleFx::EffectSystem::new_fit_water(uid, pid, x, y, z, d);
    case 2: return ParticleFx::EffectSystem::new_check_water_ripple(uid, pid, x, y, z, d);
    case 3: return ParticleFx::EffectSystem::new_fit_water_raised(uid, pid, x, y, z, d);
    case 4: return ParticleFx::EffectSystem::new_check_water(uid, pid, x, y, z, d);
    case 5: return ParticleFx::EffectSystem::new_splash(x, y, z);
    case 6: ParticleFx::EffectSystem::new_big_splash(x, y, z); return 0;
    case 7: return ParticleFx::EffectSystem::new_bubble(x, y, z);
    }
    return (u32)ParticleFx::EffectSystem::New(uid, pid, x, y, z, d, 0);
}

extern "C++" void *coop_particle_simple(u32 pid, fx32 x, fx32 y, fx32 z) {
    coop_particle_note(U32_MAX, pid, x, y, z, 0);
    return ParticleFx::EffectSystem::new_simple(pid, x, y, z);
}

extern "C++" int coop_particle_new(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector316f *d,
                              dPa_c::level_c::callback_c *cb) {
    coop_particle_note(uid, pid, x, y, z, d);
    return ParticleFx::EffectSystem::New(uid, pid, x, y, z, d, cb);
}

/* each frame: drop the emitters our player no longer keeps */
void coop_particle_out(void) {
    CoopSync *sy = coop_get_sync();
    CoopPlayerState *st = coop_local_stats();
    int k;
    if (st == 0)
        return;
    for (k = 0; k < 3; k++)
        if ((u16)(sy->logFrame - sy->emF[k]) > 1)
            st->em[k].pid = 0;
}

/* on the puppet's console: the same effects, at the puppet */
void coop_particle_in(daPly_c *p, const CoopFx *fx) {
    const CoopPlayerState *st = (const CoopPlayerState *)((const u8 *)fx - 28);
    CoopSync *sy = coop_get_sync();
    int k, n;
    for (k = 0; k < 3; k++) {
        const CoopParticle *c = &st->em[k];
        Vector316f d;
        u32 pid = c->pid & COOP_PTCL_ID_MASK;
        if (c->pid == 0) {
            sy->emPid[k] = 0;
            continue;
        }
        if (sy->emPid[k] != (u16)(pid | c->kind << 12))
            sy->emUid[k] = 0;
        sy->emPid[k] = (u16)(pid | c->kind << 12);
        d.x = c->d[0], d.y = c->d[1], d.z = c->d[2];
        sy->emUid[k] = coop_particle_start(c->kind, sy->emUid[k], pid, p->m_pos.x + ((s32)c->o[0] << 12),
            p->m_pos.y + ((s32)c->o[1] << 12), p->m_pos.z + ((s32)c->o[2] << 12), (c->pid & COOP_PTCL_DIR) ? &d : 0);
    }
    n = (u8)(st->ptSeq - sy->ptSeen);
    if (n > 3)
        n = 3;
    sy->ptSeen = st->ptSeq;
    for (; n > 0; n--) {
        const CoopParticle *c = &st->one[(u8)(st->ptSeq - n) % 3];
        fx32 x = p->m_pos.x + ((s32)c->o[0] << 12), y = p->m_pos.y + ((s32)c->o[1] << 12), z = p->m_pos.z + ((s32)c->o[2] << 12);
        Vector316f d;
        d.x = c->d[0], d.y = c->d[1], d.z = c->d[2];
        if (c->pid == COOP_PTCL_RUN_DUST)
            ParticleFx::running_sliding_dust_at(x, y, z);
        else if (c->pid == COOP_PTCL_LAND_DUST)
            ParticleFx::mega_running_sliding_dust_at(x, y, z);
        else if (c->pid & COOP_PTCL_SIMPLE)
            ParticleFx::EffectSystem::new_simple(c->pid & COOP_PTCL_ID_MASK, x, y, z);
        else
            coop_particle_start(c->kind, 0, c->pid & COOP_PTCL_ID_MASK, x, y, z, (c->pid & COOP_PTCL_DIR) ? &d : 0);
    }
}



#pragma thumb on
extern "C" void *load_file(int handle);
extern "C" void deallocate(void *handle);
/* sm64ds-coop: the life icon and minimap caps in the co-op (VS) colours */
extern "C" u16 g_life_icon_yoshi[];
void coop_fix_life_icon(void) {
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_PLTT;
    int i, p;
    for (p = 10; p <= 13; p++) {
        obj[p * 16 + 14] = GX_RGB(31, 9, 1); /* the scales: every Yoshi's red-orange, the red one's too */
        obj[p * 16 + 15] = GX_RGB(31, 17, 12);
    }
    p = coop_get_local_aid() & 3;
    p = p == 0 ? 13 : 9 + p;
    for (i = 0; i < 2; i++)
        g_life_icon_yoshi[i * 4 + 2] = (u16)((g_life_icon_yoshi[i * 4 + 2] & OAM_ATTR2_NO_PALETTE) | (p << OAM_ATTR2_PALETTE_SHIFT));
    /* co-op loads the VS minimap sheet: its caps need the VS cap icons (palettes) */
    for (i = 0; i < 3; i++)
        ((void **)coop_minimap_cap_icons)[i] = ((void **)coop_minimap_vs_cap_icons)[i];
    /* the same row on the main engine: the icon is drawn there when the HUD is on the top screen */
    for (i = 0; i < 16; i++)
        ((volatile u16 *)HW_OBJ_PLTT)[p * 16 + i] = ((u16 *)(sWbtBssTail + 0))[i] = obj[p * 16 + i];
    sWbtBssTail[32] = (u8)p;
    {   /* Mario, Luigi and Wario's own rows (the story palette, rows 10..12):
           kept to show their icons in row 11 (a VS row two players leave free) */
        u16 *h = (u16 *)load_file(554); /* d_2d_btm_icon_ncl.bin (rows 9..15) */
        CoopSync *sy = coop_get_sync();
        if (h != 0) {
            for (i = 0; i < 48; i++)
                sy->storyPal[i] = h[16 + i];
            sy->storyPalOk = 1;
            deallocate(h);
        }
    }
}
#pragma thumb off
/* (never run) the 28 bytes the red Yoshi's own scale colours took in coop_fix_life_icon: a mods/ unit keeps its
   retail size, and its neighbours their places */
asm void coop_fix_life_icon_pad(void) {
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
}
