/* coop_native.cpp's part: character caps: the same on every console. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- character caps: the same on every console ----
   A cap lying in a level (OBJ_MARIO_CAP, or the one a Goomba/Boo wears) is
   dormant -- not drawn, not touchable, no map icon -- until the cap-icon
   manager (CapIconMgr, ov001; mods/CapIconMgr.cpp) sets its node's "real"
   bit. Retail asks one player, g_players[0]: its character's list is never
   dispatched (cap_icon_mgr_should_dispatch), the cap it wears is not committed
   (ShouldCommit), and while it has no cap only its own shows (DispatchNoCap).
   Under co-op g_players[0] is this console's player: each console showed the
   other's caps and not its own. So the dispatchers see one player for all:
   while every player of the level (the session's) is the same character
   wearing its cap, that player, as retail (its caps stay away); else a
   neutral one (a capless Yoshi: retail shows it every list), so a cap is
   there while one player is not its character, for that one to take.
   Collecting while any player collects. The caps of characters not
   unlocked stay away as in retail (the request's "unlocked" bit, 0x10, is
   the save's: the unlocks travel with the shared save words). A change of
   who is there looks at every list again. Who may take a cap is decided
   per player when it touches it (coop_cap_gate). */
#include "menu/hud/cap_icon_manager.h"
#include "game/actors/item/cap.h"
void cap_icon_mgr_set_map_icon_shown(dCapIcon_c *icon, int shown);
void cap_icon_mgr_dispatch(void);
void cap_icon_mgr_dispatch_no_cap(void);
extern "C" void cap_icon_mgr_dispatch_vs(void);
extern unsigned char g_show_touch_screen_arrows;
/* the character the dispatchers see: the one every player of the level is
   (wearing its own cap), else 3 (neutral) */
static u8 s_cap_as = 255;
static u8 coop_cap_as(void) {
    int i, c = -1;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p == 0 || (i != 0 && !(coop_native_running() && coop_sync_has_slot(i))))
            continue;
        if (p->m_character > 2 || p->has_no_cap() || (int)(p->create_param & PLAYER_PARAM_CHAR_MASK) != p->m_character)
            return 3;
        if (c >= 0 && c != p->m_character)
            return 3;
        c = p->m_character;
    }
    return c < 0 ? 3 : (u8)c;
}
static u16 coop_cap_collecting(void) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && (i == 0 || coop_native_running()) && p->is_collecting_cap())
            return 1; /* m_cap_flags 1: is_collecting_cap */
    }
    return 0;
}
/* (issue #47) A map cap slot (g_map_cap_icon_owners) that no linked icon
   holds any more: its actor gone without giving it back. dMap_c::behavior
   reads each slot's actor every frame (get_minimap_id: its area): once the
   memory was reused, a data abort (Shifting Sand Land, a guest). Every
   held slot is checked against the icon lists, a slot no node owns is
   given back here, before the map reads it again. (#47 #49 #50) The
   dispatch, just after, can leave one more: a commit claims a new slot for
   an icon that already held one (best->m_slot, cap_icon_manager.cpp), and
   the old one still names its actor. Checked only at the next frame's
   render, that slot was read by the map in between, even if its actor had
   gone at that frame's DELETE: checked again after the dispatch (log 323). */
extern int g_map_cap_icon_owners[];
extern u8 g_map_cap_icon_shown[];
#define COOP_MAP_CAP_SLOTS 9 /* (stage_scene.cpp NUM_MAP_CAP_ICONS) */
static void coop_cap_slots_check(int code) {
    u32 held = 0;
    int i;
    (void)code; /* (the journal's only) */
    for (i = 0; i < 3; i++) {
        dCapIcon_c *node;
        for (node = g_cap_icon_list_heads[i]; node != 0; node = node->m_next)
            if ((u32)node->m_slot < COOP_MAP_CAP_SLOTS && g_map_cap_icon_owners[node->m_slot] == (int)node->m_owner)
                held |= 1u << node->m_slot;
    }
    for (i = 0; i < COOP_MAP_CAP_SLOTS; i++)
        if (!(held >> i & 1) && g_map_cap_icon_owners[i] != 0) {
            coop_log(code, i, g_map_cap_icon_owners[i] & COOP_LOG_LOW24, 0); /* log 321 (323 after the dispatch) slot owner */
            g_map_cap_icon_owners[i] = 0;
            g_map_cap_icon_shown[i] = 0;
        }
}
/* cap_icon_mgr_update (dScStage_c::render, every frame) */
extern "C" void coop_cap_tick(void) {
    daPly_c *player = g_players[0];
    int i;
    coop_cap_slots_check(321);
    if (g_cap_icon_flash_timer != 0) { /* the map icon's blink after a commit: as retail */
        g_cap_icon_flash_timer -= 1;
        for (i = 0; i < 3; i++) {
            dCapIcon_c *node = g_cap_icon_list_heads[i];
            while (node) {
                if (node->m_slot != -1 && node->m_flash_frames != 0) {
                    int frames;
                    node->m_flash_frames -= 1;
                    frames = node->m_flash_frames;
                    if (frames == 0)
                        cap_icon_mgr_set_map_icon_shown(node, 1);
                    else if (frames % 10 == 0)
                        cap_icon_mgr_set_map_icon_shown(node, ((frames / 10) & 1) == 0);
                }
                node = node->m_next;
            }
        }
        if (g_cap_icon_flash_timer == 0)
            g_show_touch_screen_arrows = 0;
    }
    if (g_game_mode == 1) {
        cap_icon_mgr_dispatch_vs();
        return;
    }
    if (!coop_is_active() && player->has_no_cap() && !player->is_collecting_cap()) {
        cap_icon_mgr_dispatch_no_cap();
        g_cap_icon_dispatch_locked = 1;
        return;
    }
    for (i = 0; i < 3; i++) {
        if (g_cap_icon_dispatch_flags[i] & 2)
            g_cap_icon_dispatch_flags[i] &= ~3;
    }
    if (coop_is_active() && player != 0) {
        u32 pa = player->create_param;
        u8 ch = player->m_character;
        u16 cf = player->m_cap_flags;
        u16 any = coop_cap_collecting();
        u8 as = coop_cap_as();
        if (as != s_cap_as) { /* other players: every list looked at again (one set aside would stay so) */
            if (s_cap_as != 255)
                for (i = 0; i < 3; i++) {
                    g_cap_icon_request_flags[i] &= ~3;
                    g_cap_icon_dispatch_flags[i] &= ~3;
                }
            s_cap_as = as;
        }
        player->m_character = as; /* only read by the dispatchers, put back below */
        player->create_param = as;
        player->m_cap_flags = any;
        cap_icon_mgr_dispatch();
        player->m_character = ch;
        player->create_param = pa;
        player->m_cap_flags = cf;
        coop_cap_slots_check(323); /* (#47 #49 #50: a slot its commits let go, before the map's next read) */
    } else {
        cap_icon_mgr_dispatch();
    }
    g_cap_icon_dispatch_locked = 0;
}
/* Who may not take a cap: a player with no cap, every one but its own (as
   retail shows it); a player's lost cap is for that player only. A player
   may take its own character's cap (it is there for another one). */
static int coop_cap_refused(daPly_c *p, int c) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS && coop_native_running(); i++) {
        daPly_c *q = g_players[i];
        if (q != 0 && q != p && q->m_character == c && q->has_no_cap() && (!s_four || coop_sync_has_slot(i)))
            return 1;
    }
    if (p->has_no_cap())
        return c != p->m_character;
    /* Issues #14, #15: wearing that very cap already (a Yoshi who took Mario's
       is Mario now: create_param, not m_character). Retail keeps such a cap dormant;
       taken, a respawning cap came back inside the player, taken again, and
       the cap grab never ended (BBH, THI). */
    return (int)(p->create_param & PLAYER_PARAM_CHAR_MASK) == c;
}
/* Before a cap's update (coop_sync_cull): check_touch takes the touch dCc_c::process
   left in its collider (the toucher's unique_id), so a touch by a player that
   may not take it is dropped there. A level cap once taken is gone from the
   death table row too (retail only mark_for_destruction's it), so the other
   console's copy goes as well when they meet (coop_gone_apply). With no
   lockstep a puppet's touch is its own console's: dropped here, its take
   comes as an event (coop_world/w_cap.inc), and ours goes out. */
#if COOP_NOLS
extern "C" int coop_wcap_gate(dActor_c *a); /* (coop_world/w_cap.inc) */
extern "C" int coop_wcap_race(dActor_c *a); /* (coop_world/w_cap.inc: our touch with another player near waits for the authority) */
extern s16 s_next_death_table_id;           /* (stage_object_list.cpp: the level's ids; the ones above, the caps' own) */
#endif
static void coop_cap_gate(dActor_c *a) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    u32 who;
    int i;
    if (!coop_is_active() || g_game_mode == 1)
        return;
    if (cap->m_taken && cap->m_type != daObjMarioCap_c::TYPE_RESPAWNING &&
        a->m_death_table_id >= 0 && a->m_death_table_id < 512
#if COOP_NOLS
        && a->m_death_table_id < s_next_death_table_id
#endif
        )
        coop_gone_row()[a->m_death_table_id >> 5] |= 1u << (a->m_death_table_id & 31);
#if COOP_NOLS
    if (coop_wcap_gate(a))
        return;
#endif
    who = cap->md_cc_ac_c.other_owner;
    if (who == 0 || (unsigned)(cap->m_type - 6) <= 3) /* vanish / metal: for anyone */
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && p->unique_id == who) {
            if (coop_cap_refused(p, cap->m_model_index)
#if COOP_NOLS
                || (p == g_players[0] && coop_wcap_race(a))
#endif
                )
                cap->md_cc_ac_c.other_owner = 0;
            return;
        }
    }
}
/* The mirror room's flowers (the castle's upper floor; create_param
   COOP_FLOWER_LUIGI, they never go): retail makes them only for Luigi, its
   nearest player when they are made (daObjPowerUpItem_c::init_resources),
   so no one else ever touches them. In a session every console has them
   (made where Luigi was nearest, or by the world transfer), and Mario's
   balloon there (its music, which the castle does not load) froze the game
   on every console (issue #24). A touch by any other character is dropped,
   as coop_cap_gate's (check_pickup reads the toucher from the collider). */
#include "game/actors/item/power_flower.h"
#define COOP_FLOWER_LUIGI U16_MAX /* (power_flower.cpp FLOWER_PARAM_PERSISTENT) */
static void coop_flower_gate(dActor_c *a) {
    daObjPowerUpItem_c *f = (daObjPowerUpItem_c *)a;
    u32 who = f->md_cc_ac_c.other_owner;
    int i;
    if (!coop_is_active() || g_game_mode == 1 || who == 0 || a->create_param != COOP_FLOWER_LUIGI)
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && p->unique_id == who) {
            if ((p->create_param & PLAYER_PARAM_CHAR_MASK) != PLAYER_CHAR_LUIGI)
                f->md_cc_ac_c.other_owner = 0;
            return;
        }
    }
}

/* The cap manager's per-frame tick (ov001, called from the stage's Render)
   goes to coop_cap_tick: its first two words become ldr pc,[pc,#-4] and its
   address, in the stage only (ov000 shares that RAM elsewhere), again after
   each load of ov001. (A mods/ copy of CapIconMgr.cpp broke the boot.) */
void cap_icon_mgr_update(void);
/* A Goomba or Boo wearing a cap (dCapEnemy_c) is not made when its cap is the
   nearest player's character (destroy_if_cap_not_needed): in co-op every cap is
   there, as the caps on the ground (coop_cap_tick); who may take it is
   decided at the pickup (coop_cap_gate). The arm9 function is sent here once. */
#include "game/actor/capturable_enemy.h"
extern "C" char _ZN11dCapEnemy_c25destroy_if_cap_not_neededEv[];
extern "C" int coop_cap_needed(dCapEnemy_c *e) {
    daPly_c *p;
    if (e->m_cap_id >= 6 || g_game_mode == 1 || coop_is_active())
        return 1;
    p = (daPly_c *)e->closest_player();
    if (p != 0 && e->m_cap_id != p->m_character)
        return 1;
    e->unlink_cap_icon();
    return 0;
}
static void coop_cap_enemy_hook(void) {
    volatile u32 *f = (volatile u32 *)(void *)_ZN11dCapEnemy_c25destroy_if_cap_not_neededEv;
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    f[1] = (u32)(void *)&coop_cap_needed;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
/* (issue #19) daPly_c::try_swallow_player: no swallowing (and no cap taken)
   of a player out of its own control: in a key's or a star's dance, a
   message, a door (a key door's unlock: st_no_control), a warp, a cannon,
   a death. Swallowed in the key's dance,
   its camera and freeze never ended: both players stuck for good. The same
   on every console (the player's state, the lockstep's). */
extern daPly_c::MachineState st_no_control, st_talk, st_level_enter, st_teleport, st_cannon;
extern daPly_c::MachineState st_dead_hit, st_dead_pit, st_respawn;
extern "C" int coop_eat_refused(daPly_c *o) {
    u32 st = (u32)o->m_state;
    if (!coop_is_active())
        return 0;
    return st == (u32)&st_no_control || st == (u32)&st_talk || st == (u32)&st_level_enter ||
           st == (u32)&st_teleport || st == (u32)&st_cannon || st == (u32)&st_dead_hit || st == (u32)&st_dead_pit ||
           st == (u32)&st_respawn;
}
/* An arm9 function sent elsewhere for good: ldr pc, [pc, #-4] and the
   address. With `tramp`, its first two words (no pc-relative ones) go there
   first, then a jump back past them: the retail body, callable. */
#if COOP_OPT_HOOK_B
#define COOP_AB_HOOK_B 0x400000 /* g_coop_perf_ab (the lab's, cmd 5): this one off, ldr pc again */
#if COOP_LOG
extern "C" u32 g_coop_perf_ab;
#define COOP_HOOK_B_ON (!(g_coop_perf_ab & COOP_AB_HOOK_B))
#else
#define COOP_HOOK_B_ON 1
#endif
#endif
static void coop_hook(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
#if COOP_OPT_HOOK_B
    /* (no body kept: one `b to` over the first word, to within 32 MB; a
       debug build's A/B turns it back into the ldr pc pair, and back) */
    s32 off = (s32)((u32)to - ((u32)fn + 8));
    u32 b = COOP_ARM_B | (((u32)off >> 2) & COOP_ARM_BRANCH_OFFSET);
    if (tramp == 0 && (((u32)fn | (u32)to) & 3) == 0 && off >= -COOP_ARM_BRANCH_REACH && off < COOP_ARM_BRANCH_REACH) {
        if (COOP_HOOK_B_ON) {
            if (f[0] == b)
                return;
            if (f[0] == COOP_ARM_LDR_PC_NEXT && f[1] != (u32)to)
                return; /* (someone else's hook) */
            f[0] = b;
            DC_FlushRange((const void *)f, 4);
            IC_InvalidateRange((void *)f, 4);
            return;
        }
        if (f[0] == b) {
            f[1] = (u32)to;
            f[0] = COOP_ARM_LDR_PC_NEXT;
            DC_FlushRange((const void *)f, 8);
            IC_InvalidateRange((void *)f, 8);
            return;
        }
    }
#endif
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    if (tramp != 0) {
        tramp[0] = f[0];
        tramp[1] = f[1];
        tramp[2] = COOP_ARM_LDR_PC_NEXT;
        tramp[3] = (u32)fn + 8;
        DC_FlushRange(tramp, 16);
        IC_InvalidateRange(tramp, 16);
    }
    f[0] = COOP_ARM_LDR_PC_NEXT;
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
