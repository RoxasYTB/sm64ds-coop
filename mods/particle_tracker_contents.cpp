/* The particle emitters (src/engine/particle/particle_tracker_contents.cpp), the co-op's version at the unit's
   retail size. In a session each player updates with its own water height (coop_water_height_in, actor_fixes.inc),
   but the water callbacks (fitWater: a surface's rings; checkWater: a swimmer's trail; checkWaterRipple, splash:
   drops into rings; bubble; fitWaterSimple: the rings) read g_water_height in tick_emitters, after every update:
   the world's (our player's). Another player's copy swimming in other water than ours (ours never in one, or in
   another) had its rings set on that height and its bubbles and trail killed on the spot: Mario's surface rings in
   Tall, Tall Mountain's pond seen on his console alone (BOT-S4, 4P). Here each emitter keeps the player who last
   asked for it (pad_00b: his g_players slot; 0, ours or no player's: the world's, as before), made or renewed (New,
   by find_emitter) in his update or by a callback of an emitter of his (a bubble's ring: pad_005[0], 4 | his
   slot, while tick_emitters runs it), and its callback runs on his water. The systems every player shares (the
   rings', the bubbles', the splashes') follow the last one: two players in two waters at once, the rings of one on
   the other's height, as every copy's were. Its room, and a copy's effects its truth's state makes (below): the
   whole unit in Thumb, at its retail size to the byte. */
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "game/player/player_actor.h"
#include "game/stage/area_ids.h"

#define PA_EMITTERS_PER_LEVEL   0x40
#define PA_NUM_BUCKETS          16
#define PA_BUCKET_MASK          0xf
#define PA_SYSTEM_SELF_DESTRUCT     0x4000
#define PA_FIXED_POLYGON_ID     5

extern int g_water_height;
extern s32 s_water_height_player[]; /* (coop_native, actor_fixes.inc: each g_players slot's water height) */
extern void *s_water_height_current; /* (the actor whose update has its water height in place) */
extern u8 s_water_height_save;       /* (1: that actor is a player) */

#pragma thumb on

/* the player who asks for an emitter: in tick_emitters its callback's emitter's (4 | his slot), else the player
   whose update runs, else none (0: the world's) */
static u32 coop_ptcl_player(const dPa_c::level_c* level)
{
    u32 k = level->pad_005[0];
    if (k == 0 && s_water_height_current != 0 && s_water_height_save)
        k = ((daPly_c*)s_water_height_current)->m_player_no;
    return k & 3;
}

bool dPa_c::level_c::LevelEmitter::entry(
        u32 id, u32 name_id, FxVec3& position, const Vector316f* direction, callback_c* callback
)
{
    ParticleFx::Coordinator* manager = g_particle_control->m_manager; /* (read once) */
    ParticleFx::EffectSystemDef::PoolData& data = *manager->m_definitions[name_id].data;
    data.flags &= ~PA_SYSTEM_SELF_DESTRUCT;
    m_emitter = manager->add_system(name_id, position);
    if (m_emitter == 0)
        return false;
    if (name_id == 0x52 || name_id == 0x50) {
        if (m_emitter->polygon_ids.min <= PA_FIXED_POLYGON_ID
            && m_emitter->polygon_ids.max >= PA_FIXED_POLYGON_ID)
            m_emitter->polygon_ids.current = PA_FIXED_POLYGON_ID;
    }
    m_saved_callback_value = data.callback_value;
    data.callback_value = 0;
    if (direction != 0) { /* (as halfwords: the same bits, by ldrh's offsets) */
        u16* to = (u16*)&m_emitter->direction;
        const u16* from = (const u16*)direction;
        to[0] = from[0];
        to[1] = from[1];
        to[2] = from[2];
    }
    if (callback != 0)
        callback->emit_particles(*m_emitter);
    m_id = id;
    m_name_id = name_id;
    m_status = 1;
    m_callback = callback;
    m_pre = 0;
    m_next = 0;
    return true;
}

void dPa_c::level_c::LevelEmitter::release_all()
{
    ParticleFx::EffectSystemDef::PoolData& data = *g_particle_control->m_manager->m_definitions[m_name_id].data;
    data.callback_value = m_saved_callback_value;
    m_emitter->terminate = 1;
    m_id = 0;
}

dPa_c::level_c::level_c()
{
    LevelEmitter* emitter = m_emitter;
    int i;
    do {
        emitter->m_id = 0;
        emitter++;
    } while (emitter != &m_emitter[PA_EMITTERS_PER_LEVEL]);
    m_last_id = 0;
    m_free_no = 0;
    pad_005[0] = 0; /* (no callback's emitter running: tick_emitters' own) */
    for (i = 0; i < PA_NUM_BUCKETS; i++)
        m_table[i] = 0;
}

void dPa_c::level_c::tick_emitters()
{
    LevelEmitter* emitter = m_emitter;
    s32 w = g_water_height; /* (the world's: what the updates left) */
    int i;
    for (i = 0; i < PA_EMITTERS_PER_LEVEL; i++, emitter++) {
        if (emitter->m_id == 0)
            continue;
        if (emitter->m_callback != 0) {
            u32 k = emitter->pad_00b;
            pad_005[0] = (u8)(4 | k);
            g_water_height = k != 0 ? s_water_height_player[k] : w;
            /* (its m_status as the bool: a used emitter's is 0 or 1, set by entry, New and here alone) */
            if (emitter->m_callback->on_update(*emitter->m_emitter, *(const bool*)&emitter->m_status))
                emitter->m_status = 1;
        }
        if (emitter->m_status == 1) {
            emitter->m_status = 0;
            continue;
        }
        cut_table(emitter);
        m_free_no = i;
    }
    pad_005[0] = 0;
    g_water_height = w;
}

void dPa_c::level_c::release_all()
{
    LevelEmitter* emitter = m_emitter;
    int i;
    for (i = 0; i < PA_EMITTERS_PER_LEVEL; i++, emitter++) {
        if (emitter->m_id != 0) {
            emitter->m_status = 0;
            cut_table(emitter);
            m_free_no = i;
        }
    }
}

dPa_c::level_c::LevelEmitter* dPa_c::level_c::find_emitter(u32 id)
{
    LevelEmitter* emitter = m_table[id & PA_BUCKET_MASK]; /* (id 0: none, as before; no emitter in the table has it) */
    while (emitter) {
        if (id == emitter->m_id) {
            emitter->pad_00b = (u8)coop_ptcl_player(this); /* (renewed: whose water) */
            return emitter;
        }
        emitter = emitter->m_next;
    }
    return 0;
}

u32 dPa_c::level_c::entry(u32 name_id, FxVec3& position, const Vector316f* direction, callback_c* callback)
{
    int i;
    for (i = 0; i < PA_EMITTERS_PER_LEVEL; i++) {
        LevelEmitter* emitter = &m_emitter[m_free_no];
        if (emitter->m_id == 0) {
            ++m_last_id;
            if (m_last_id == 0)
                ++m_last_id;
            if (!emitter->entry(m_last_id, name_id, position, direction, callback))
                return 0;
            emitter->pad_00b = (u8)coop_ptcl_player(this); /* (whose water) */
            add_table(emitter);
            return m_last_id;
        }
        m_free_no = (m_free_no + 1) & (PA_EMITTERS_PER_LEVEL - 1); /* (% 64, without _s32_div_f) */
    }
    return 0;
}

void dPa_c::level_c::add_table(LevelEmitter* emitter)
{
    LevelEmitter** slot = &m_table[emitter->m_id & PA_BUCKET_MASK];
    LevelEmitter* head = *slot;
    emitter->m_next = head; /* (0 with no head: as entry left it) */
    if (head != 0)
        head->m_pre = emitter;
    *slot = emitter;
}

void dPa_c::level_c::cut_table(LevelEmitter* emitter)
{
    LevelEmitter* pre = emitter->m_pre;
    LevelEmitter* next = emitter->m_next;
    if (pre == 0)
        m_table[emitter->m_id & PA_BUCKET_MASK] = next;
    else
        pre->m_next = next;
    if (next != 0)
        next->m_pre = pre;
    emitter->release_all();
}

/* A copy's effects its truth's state makes, as its owner's (the copy runs none of its states' code; its call:
   coop_puppet_behavior, actor_fixes.inc):
   - its stars at a wall (BOT-S2, b42): start_wall_bonk's PTCL_WALL_BONK, its owner into st_hurt by a wall, the only
     one to put 0x20 in its step (its speeds' record's, `step`), the frame its truth goes into st_hurt (the echo's
     last state not COOP_K_HURT, 11: wbt_interface.cpp's COOP_ECHO_E + its aid + COOP_E_K, 0x24 + 32), 50 above it,
     by New(0, ...) as start_wall_bonk: a level emitter of its own, cut by tick_emitters the next frame (new_simple's
     system, once our own player's first stars took the self-destruct off the definition for good in
     LevelEmitter::entry, would never end: a system lost at each of the copy's, G7b);
   - its flame and smoke as it burns (BOT-S5's THI 1, LLL, BBH, Bowser): st_burn_fire_main's and st_burn_lava_main's
     PTCL_PLAYER_BURN_A and _B each frame, in its m_particle1 and 2, 30 behind its place (the fire's 50 up), the
     lava's not in the snow's levels nor while it falls;
   - its sparks (the Amps, Bowser's shock waves): st_electrocute_main's PTCL_ELECTROCUTE_A to _C each frame, in its
     m_particle1 to 3, 50 above it;
   - its surface rings as it swims in (BOT-S1's JRB 1, BOT-S2's b45 in BBH 2's pool): update_swim_water_surface's
     go by its swim speed, m_prev_vert_speed, the moving ones (232) while it is not 0, and in st_swim's entry step
     (PLAYER_SWIM_STEP_ENTER, 0) it never is (that step ends at 0). The copy's (coop_fx_echo, next) go by its
     horizontal speed, there always 0 (split at its pitch's -90 degrees): the still ones (233). Its m_horz_speed 1
     for them in that step, its truth's again the next frame (nols.inc);
   - its wind's flow as a wind carries it up (BOT-S6's Chief Chilly 4P, BOT-S2's CCM 2 2P): its owner's each frame
     its floor is a wind (type 19: check_ground_events' try_enter_wind_carry, up, 700 under it, its st_wind_carry
     from there). A copy has no floor: here by that state, as there. Not one out of the wind and still carried (its
     flow till it lands), nor one over it in no st_wind_carry (metal, mega, on the ground: none); nor its loop sound
     (4 bytes short).
   Not the others' direction, its facing: they come from a point with no axis speed (the particle file), it moves
   none. Not here: their sounds */
extern "C" u8 sWbtBssTail[];
extern daPly_c::MachineState st_hurt, st_burn_fire, st_burn_lava, st_electrocute, st_swim, st_wind_carry;
/* daPly_c::spawn_current_flow_particle, its Vector316f by value as the compiler passes it (in r1 and r2: x and y,
   then z), here built in them: through the stack, as it copies one, 28 bytes more */
extern "C" void _ZN7daPly_c27spawn_current_flow_particleE10Vector316f(daPly_c* p, u32 xy, u32 z);
#define coop_flow_up _ZN7daPly_c27spawn_current_flow_particleE10Vector316f
extern "C" void coop_echo_state_fx(daPly_c* p, u32 aid, u32 st, u32 step)
{
    u32 tag = sWbtBssTail[0x24 + 32 + (aid & 3)]; /* (the stars' test, below: read first, 8 bytes less) */
    fx32 y = p->m_pos.y + FX32_CONST(50), z = p->m_pos.z;
    s32 bonk = 0; /* (the stars' handle: start_wall_bonk's New(0, ...)) */
    s32* h = &p->m_particle1;
    u32 id = PTCL_PLAYER_BURN_A, n = PTCL_PLAYER_BURN_B;
    if (st == (u32)&st_hurt) {
        if (tag == 11 || !(step & 0x20))
            return;
        h = &bonk, id = n = PTCL_WALL_BONK;
    } else if (st == (u32)&st_electrocute)
        id = PTCL_ELECTROCUTE_A, n = PTCL_ELECTROCUTE_C;
    else if (st == (u32)&st_wind_carry) {
        coop_flow_up(p, (u32)FX32_ONE << 16, 0); /* (try_enter_wind_carry's flow, up: x 0, y 1.0, z 0) */
        n = 0; /* (none of the loop's: the one epilogue) */
    } else {
        z -= FX32_CONST(30);
        if (st != (u32)&st_burn_fire) {
            if (st != (u32)&st_burn_lava || g_current_sublevel == SUBLEVEL_SNOW_LAND
                || g_current_sublevel == SUBLEVEL_EX_WARIO || p->m_speed.y < 0) {
                if (st == (u32)&st_swim && step == PLAYER_SWIM_STEP_ENTER)
                    p->m_horz_speed = 1; /* (its surface rings swimming in, above) */
                n = 0; /* (none of them: the loop below runs none) */
            }
            y -= FX32_CONST(50);
        }
    }
    for (; id <= n; id++, h++)
        *h = ParticleFx::EffectSystem::New(*h, id, p->m_pos.x, y, z, 0, 0);
}
#pragma thumb off
/* (never run) the rest of the unit's retail size, 24 bytes (dead's 56: add_table, find_emitter, tick_emitters and
   LevelEmitter::entry the same work in fewer; 32 of them the wind's flow, above): its neighbours keep their places,
   and a next fix has its room */
asm void coop_ptcl_pad(void)
{
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
}
