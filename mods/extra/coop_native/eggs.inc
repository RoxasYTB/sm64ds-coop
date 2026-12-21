/* coop_native.cpp's part: Yoshi's eggs and their colours. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* A red, blue or yellow Yoshi's eggs are spotted in its colour, on every
   console: the egg model's palette with its greens turned to that Yoshi's
   colour, put in palette VRAM once per stage (it is reset at each one), and
   given to the materials of its eggs (colour aid 1-3: Coop_ColorAid). */
#include "game/actors/item/yoshi_egg.h"
#include "engine/model/model_file.h"
#include "nitro/os/os_cache_ops.h"
extern u32 s_vram_pal_start, s_vram_pal_end;
extern u32 s_particle_pal_vram_low_cursor, s_particle_pal_vram_high_cursor; /* (Particle.cpp) */
#include "engine/particle/particle_engine.h"
unsigned int vram_alloc_palette_from_end(const void *src, unsigned int size); /* palette VRAM, from the top */
static struct { BMDFile *file; u32 pid; u32 vram; u8 k; } sRedPal[24]; /* (k: the colour, 1-3: three colours with 4 players) */
static u8 sRedPalN;
static u16 sRedBuf[256];
static void Coop_EggReset(void) { sRedPalN = 0; }
/* Yoshi's egg (one at most: it eats only with none held), as the game carries
   it to the next level (daPly_c::behavior): its m_param_high, 0 = none. */
static u8 Coop_EggOf(daPly_c *p) {
    daYegg_c *e;
    if (p == 0 || (p->create_param & PLAYER_PARAM_CHAR_MASK) != 3 || p->m_held_obj_queue == 0)
        return 0;
    e = (daYegg_c *)p->m_held_obj_queue[0];
    return e != 0 ? e->m_param_high : 0;
}
/* Its held eggs go, silently (no burst: no coins, no star). */
static void Coop_EggsDrop(daPly_c *p) {
    int i;
    if (p == 0 || p->m_held_obj_queue == 0)
        return;
    for (i = 0; i < 5; i++) {
        daYegg_c *e = (daYegg_c *)p->m_held_obj_queue[i];
        if (e == 0)
            continue;
        p->m_held_obj_queue[i] = 0;
        if (e->m_param_high & 0x80)
            e->untrack_star(e->m_star_slot);
        e->mark_for_destruction();
    }
}
/* The other player at the meeting (frame COOP_LS_MEET, every console alike):
   what it held before here goes, and it gets the egg its owner has, as
   daPly_c::init_resources gives the carried one. */
void load_silver_star_and_number(void);
static void Coop_EggsGive(daPly_c *p, u8 egg) {
    if (p == 0 || p->m_held_obj_queue == 0)
        return;
    Coop_EggsDrop(p);
    if (egg == 0 || (p->create_param & PLAYER_PARAM_CHAR_MASK) != 3)
        return;
    p->m_egg_params = egg;
    p->spawn_egg(); /* clears m_egg_params */
    if ((egg & 0x80) && (p->m_loaded_resource_flags & 1) == 0) {
        load_silver_star_and_number();
        p->m_loaded_resource_flags |= 1;
    }
    Coop_Log(61, sNs.F, egg, 0);
}
#include "engine/file/shared_file_ref.h"
#include "nitro/os/os_cache_ops.h"
extern "C" void *load_file(int handle);
extern "C" void deallocate(void *ptr);
extern SharedFileRef g_yoshi_egg_model_file, g_yoshi_cube_egg_model_file; /* the two egg models */
/* a green made colour aid k's: 1 red (as v1.1), 2 blue, 3 yellow; 0 as is */
static u16 Coop_ColOf(u32 c, int k) {
    u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31, hi;
    if (k == 0 || !(g > r + 3 && g > b + 3))
        return (u16)c;
    hi = g + (g >> 1);
    hi = hi > 31 ? 31 : hi;
    if (k == 1)
        c = hi | r << 5 | b << 10 | (c & 0x8000);
    else if (k == 2)
        c = r | ((g * 5) >> 3) << 5 | hi << 10 | (c & 0x8000);
    else {
        u32 y = g + (g >> 3);
        c = (y > 31 ? 31 : y) | g << 5 | b << 10 | (c & 0x8000);
    }
    return (u16)c;
}
static int Coop_RedHas(BMDFile *f, u32 pid, int k) {
    u32 i;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid && sRedPal[i].k == k)
            return 1;
    return 0;
}
static u32 Coop_RedPal(BMDFile *f, u32 pid, int k, char *pre) {
    const u16 *src;
    u32 sz, i, off;
    SharedFileRef *h;
    char *raw;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid && sRedPal[i].k == k)
            return sRedPal[i].vram;
    if (sRedPalN >= 24 || pid >= f->num_palettes)
        return 0;
    /* the loaded model is trimmed to its header once its texels and palettes
       are in VRAM: the palette is read again from the ROM file */
    h = g_yoshi_egg_model_file.file_ptr == f ? &g_yoshi_egg_model_file :
        g_yoshi_cube_egg_model_file.file_ptr == f ? &g_yoshi_cube_egg_model_file : 0;
    sz = f->palettes[pid].size;
    off = (u32)(f->palettes[pid].data - (char *)f);
    /* The particles (dPa_c's init) take their palettes down from the top
       they read then (s_particle_pal_vram_high_cursor) without lowering
       s_vram_pal_end, and up from s_vram_pal_start likewise: ours from
       s_vram_pal_end went over the dust's (red and blue lines in it). Below
       theirs, above both bottoms. */
    if (g_particle_control != 0 && s_particle_pal_vram_high_cursor < s_vram_pal_end)
        s_vram_pal_end = s_particle_pal_vram_high_cursor;
    if (h == 0 || sz > sizeof(sRedBuf) || s_vram_pal_start + ((sz + 15) & ~0xfu) > s_vram_pal_end ||
        (g_particle_control != 0 && s_particle_pal_vram_low_cursor + ((sz + 15) & ~0xfu) > s_vram_pal_end))
        return 0;
    raw = pre != 0 ? pre : (char *)load_file(h->fileID); /* (the meeting's: read once for all its palettes) */
    sRedPal[sRedPalN].file = f;
    sRedPal[sRedPalN].pid = pid;
    sRedPal[sRedPalN].k = (u8)k;
    sRedPal[sRedPalN].vram = 0;
    if (raw == 0) {
        sRedPalN++; /* remembered (vram 0: its own palette): no ROM read again each frame this stage */
        return 0;
    }
    src = (const u16 *)(raw + off);
    for (i = 0; i < sz / 2; i++)
        sRedBuf[i] = Coop_ColOf(src[i], k); /* a green: that Yoshi's colour */
    if (pre == 0)
        deallocate(raw);
    Coop_Log(58, off, sz, sRedBuf[1]); /* the red egg palette */
    DC_FlushRange(sRedBuf, sz);
    sRedPal[sRedPalN].vram = vram_alloc_palette_from_end(sRedBuf, sz);
    return sRedPal[sRedPalN++].vram;
}
/* The meeting (Coop_NsSpawn: the spawn loaded the egg models): a red
   Yoshi's palettes made now, not at its first egg's draw mid-play. */
static void Coop_RedPrep(void) {
    SharedFileRef *hs[2] = {&g_yoshi_egg_model_file, &g_yoshi_cube_egg_model_file};
    BMDFile *f;
    u32 i;
    int k, s, c;
    if (!Coop_IsActive())
        return;
    for (s = 0; s < COOP_MAX_PLAYERS; s++) { /* each Yoshi of a colour of its own here */
        daPly_c *q = Coop_SesPly(s);
        if (q == 0 || (q->create_param & PLAYER_PARAM_CHAR_MASK) != 3 || (c = Coop_ColorAid(q->m_player_no) & 3) == 0)
            continue;
        for (k = 0; k < 2; k++)
            if ((f = (BMDFile *)hs[k]->file_ptr) != 0 && f->materials != 0) {
                char *raw = 0; /* the model's file, read from the ROM once for all its palettes still to make */
                for (i = 0; i < f->num_materials; i++)
                    if (f->materials[i].palette_id < f->num_palettes && f->materials[i].texture_id < f->num_textures) {
                        if (raw == 0 && !Coop_RedHas(f, f->materials[i].palette_id, c))
                            raw = (char *)load_file(hs[k]->fileID);
                        if (raw != 0)
                            Coop_RedPal(f, f->materials[i].palette_id, c, raw);
                    }
                if (raw != 0)
                    deallocate(raw);
            }
    }
}
struct CoopMatState { u32 texture_id, palette_id; u32 pad[6]; u32 tex_pltt_base; u32 polyAttr, dif_amb, spe_emi; };
/* the colours the egg's Yoshi wears (its colour aid: 0 green, 1 red, 2 blue, 3 yellow) */
static int Coop_EggIsRed(daYegg_c *e) {
    if (e->m_player == 0 || (e->m_player->create_param & U8_MAX) != 3 || !Coop_IsActive())
        return 0;
    return Coop_ColorAid(e->m_player->m_player_no) & 3;
}
static void Coop_EggColour(dActor_c *a) {
    daYegg_c *e = (daYegg_c *)a;
    BMDFile *f = e->m_anm_model.data.model_file;
    CoopMatState *m = (CoopMatState *)(void *)e->m_anm_model.data.materials;
    int red;
    u32 i;
    if (f == 0 || m == 0 || e->m_player == 0)
        return;
    red = Coop_EggIsRed(e);
    for (i = 0; i < f->num_materials; i++) {
        u32 pid = m[i].palette_id, t = m[i].texture_id, v, sh;
        if (pid >= f->num_palettes || t >= f->num_textures)
            continue;
        sh = ((f->textures[t].flags >> 26) & 7) == 2 ? 3 : 4;
        v = red ? Coop_RedPal(f, pid, red, 0) : 0;
        m[i].tex_pltt_base = (v != 0 ? v : f->palettes[pid].vram_offset) >> sh;
    }
}

/* ...and its shards are red too. The burst (burst_and_pay_out, ov002)
   starts 0x3f..0x42 with Particle::EffectSystem::new_simple; 0x41 is the green
   shell: texture 36 (grey) tinted by the particle colour, which spl_anim_color
   rewrites every update from the system's definition (base colour 0x0e60,
   ramp 0x1fe1..0x1fe1). Every read goes through System::m_definition, so that
   one system gets a copy of the definition with those colours made red: the
   other eggs' shards keep the shared one. The burst ends with
   mark_for_destruction, which calls the egg's vtable slot 12 (on_pending_destroy,
   fBase_c's empty one): Coop_Spawn points that slot at Coop_EggPendingDestroy,
   which finds the 0x41 system the burst has just pushed at the head of the
   active list (age 0: not updated, no particle yet) at the egg's position. */
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
typedef void (*CoopPendFn)(daYegg_c *);
static CoopPendFn sEggPendOrig;
/* one per colour (k - 1: red, blue, yellow) */
static ParticleFx::EffectSystemDef sRedShard[3];
static u32 sRedShardData[3][0x38 / 4]; /* the definition's header record */
static u32 sRedShardRamp[3][0xc / 4];  /* its colour ramp (flags bit 9) */
static ParticleFx::EffectSystemDef *Coop_RedShardDef(const ParticleFx::EffectSystemDef *g, int k) {
    const u32 *src = (const u32 *)(const void *)g->data;
    u16 *h;
    int i;
    /* rebuilt at each burst: behaviors lives in this stage's particle heap */
    k--;
    for (i = 0; i < 56 / 4; i++)
        sRedShardData[k][i] = src[i];
    h = (u16 *)(void *)sRedShardData[k];
    h[18 / 2] = Coop_ColOf(h[18 / 2], k + 1); /* the base colour */
    sRedShard[k] = *g;
    sRedShard[k].data = (ParticleFx::EffectSystemDef::PoolData *)(void *)sRedShardData[k];
    if (g->optional_b != 0) {
        src = (const u32 *)g->optional_b;
        for (i = 0; i < 12 / 4; i++)
            sRedShardRamp[k][i] = src[i];
        h = (u16 *)(void *)sRedShardRamp[k];
        h[0] = Coop_ColOf(h[0], k + 1); /* start_color */
        h[1] = Coop_ColOf(h[1], k + 1); /* endColor */
        sRedShard[k].optional_b = sRedShardRamp[k];
    }
    return &sRedShard[k];
}
static void Coop_EggPendingDestroy(daYegg_c *e) {
    ParticleFx::Coordinator *m;
    ParticleFx::EffectSystemDef *g;
    ParticleFx::EffectSystem *s;
    int i, k;
    if (sEggPendOrig != 0)
        sEggPendOrig(e);
    if (g_particle_control == 0 || (m = g_particle_control->m_manager) == 0 ||
        m->m_num_definitions <= PTCL_YOSHI_EGG_BREAK_C || (k = Coop_EggIsRed(e)) == 0)
        return;
    g = &m->m_definitions[PTCL_YOSHI_EGG_BREAK_C];
    for (s = m->m_active_systems.head, i = 0; s != 0 && i < 4; s = s->next, i++) {
        if (s->m_definition == g && s->age == 0 && s->position.x == e->m_pos.x >> 3 &&
            s->position.y == e->m_pos.y >> 3 && s->position.z == e->m_pos.z >> 3) {
            s->m_definition = Coop_RedShardDef(g, k);
            return;
        }
    }
}
static void Coop_EggHook(dActor_c *o) { /* daYegg_c's vtable (ov002 .data, reloaded with it) */
    CoopPendFn *vt = *(CoopPendFn **)(void *)o;
    if (vt[12] != Coop_EggPendingDestroy) {
        sEggPendOrig = vt[12];
        vt[12] = Coop_EggPendingDestroy;
    }
}
