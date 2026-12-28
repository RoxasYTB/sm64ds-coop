/* coop_native.cpp's part: the Coop Lab's mailbox (debug builds). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
#if COOP_DEBUG
/* ---- Coop Lab (debug builds): the browser test bench's mailbox ----
   /home/yohan/Projets/cooplab runs the consoles on melonDS's core and finds
   this block by its magic in main RAM. It writes arg, then cmd, then seq + 1;
   each frame (coop_fix_star_sel_icon_x: every scene) a new seq runs its command
   and ack takes seq. The rest is this console's state, written every frame:
   what it sees of each slot's player (the 3D view, the palette checks).
   cmd 1: go to level arg & 0xff, entrance (arg >> 8) & 0xff, star
          (arg >> 16) & 0xff minus 1 (0: as it is) (load_level_no_return), health full;
          sent with no player (a menu, a level loading), in a level change or a fade,
          it waits for the level to be playable (log 263, 264).
   cmd 2: our player to (ax, ay, az), standing, angle arg if arg < 0x10000.
   cmd 3: play character arg & 3 (the file's, in its own form), this level loaded again;
          it waits as cmd 1.
   cmd 4: trace the level object of death id arg (0xffff: none), log 136.
   cmd 5: g_coop_perf_ab = arg (frame.inc: optimizations off, log 272).
   cmd 9: no game frame for arg & 0xffff ms, interrupts off too if bit 16 (coop_lab_stall).
   cmd 7: as cmd 2 for the player of aid (arg >> 16) & 3, on every console at
          session frame arg & 0xffff (coop_lab_warp, log 262), angle arg >> 18 << 4.
   hold != 0: our player kept at (ax, ay, az) every frame (the bench's drag). */
#include "nitro/os/os_irq_vblank.h"
extern "C" void load_level_no_return(int level_id, u32 entrance_id, u32 star_id, u32 load_mode);
extern unsigned int g_next_actor_update_mask;
extern unsigned int g_actor_update_mask;
extern "C" void start_exit_fader_wipe(int); /* (stage_scene.cpp: a fall's, an exit's) */
#define COOP_LAB_WIPE_CIRCLE 6 /* WIPE_CIRCLE */
struct CoopLabPlan {
    s32 x, y, z;
    s16 ry;
    u8 ch, form, on, aid, inSes, pad;
};
struct CoopLabAnim {
    u16 bca;   /* the animation's file id (0xffff: none) */
    u16 bm;    /* the body model's slot (get_body_model_id: 4 metal) */
    u32 body;  /* that model (dExtAnm2Model_c *): the bench reads its frame */
};
struct CoopLab {
    char magic[8];
    volatile u32 cmd, arg, seq, ack;
    u32 vbl;
    s8 level, area;
    u8 aid, phase, nm, isHost, connected, star;
    s32 F;
    u32 hash;
    CoopLabPlan pl[COOP_MAX_PLAYERS]; /* by slot (0: ours) */
    u32 tick;                       /* frames of the game (this tick's calls) */
    u32 holdN, holdMs, holdMax;     /* lockstep holds (log 181): count, time, longest */
    s16 stFps, stPing;              /* the touch screen counter's (coop_stats.cpp) */
    u16 stLate, stLost;             /* ...its last second's late frames, vblanks lost */
    u32 rxN;                        /* packets received */
    s32 ax, ay, az;                 /* cmd 2's position (fx32) */
    u8 hold, ver;                   /* 164: hold (see above); 3 */
    u16 pad;
    CoopLabAnim anim[COOP_MAX_PLAYERS]; /* 168: each slot's body animation */
    u32 actList;                       /* 200: &s_actor_list (the bench walks it) */
    u32 tabA, tabB;                    /* the animation handles' tables (196 + 540) */
    u32 heapMax, heapLeft;             /* 212: the root heap: its largest free block, all it has free */
};
extern "C" s16 g_coop_lab_stats[4];
extern "C" CoopLab g_coop_lab;
CoopLab g_coop_lab = {{'C', 'O', 'O', 'P', 'L', 'A', 'B', '1'}};
extern "C++" s8 g_current_area_id;
extern SharedFileRef *const g_player_anim_files[196];
extern SharedFileRef *const g_player_char_anim_files[540];
extern "C++" u8 g_player_characters[]; /* (each slot's form: the cap it wears) */
struct ActorList;
extern ActorList s_actor_list;
extern "C++" s8 g_num_lives;
#define COOP_LAB_LIVES 4 /* stage_scene.cpp START_NUM_LIVES */
/* a cmd 1 or 3 this console cannot run yet stays (no ack) until it can: no
   player (a menu, a level loading), its scene already ending (a level change
   under way, the session's own), a level change asked, or the scene's fade
   not at its start. An ack lost it: the console stayed where it was, nothing
   said (QA's wing case, 26/12: a guest left behind looked like the coop's; a
   cmd 3 sent in a level change ran nowhere, the new level kept the old
   character). Run in an arrival's fade-in, its load_level stopped the fade
   there: the console frozen for good (QA's JOIN in progress, 26/12: the cmd 3
   46 frames into the hall's fade-in; LAB-RULES' "a warp during an arrival
   never ends"). Each wait in the journal: log 263 (cmd, why: COOP_LAB_WHY_*,
   the arg's low 24 bits) at its start and at each change of why, log 264
   (cmd | the cmd acked in its place << 8, frames waited, arg) at its end */
#define COOP_LAB_WHY_NO_PLAYER 1
#define COOP_LAB_WHY_ENDING 2
#define COOP_LAB_WHY_LEVEL 4 /* a level change asked (g_next_sublevel), its fade not begun */
#define COOP_LAB_WHY_FADE 8  /* the scene's fade not at its start: an arrival's fade-in, a fade out
                                (load_level stopped it there: coop_fade_unstick) */
#define COOP_LAB_ARG_IN_FADE (1u << 25) /* cmd 1: in a fade all the same (coop_fade_unstick's test) */
static u32 s_lab_wait_arg;
static s32 s_lab_wait_n; /* (frames waited: 0, none waits) */
static u8 s_lab_wait_cmd, s_lab_wait_why;
/* cmd 9: no game frame for arg & 0xffff ms (a load's stall on a real DS, the
   radio still up); bit 16: interrupts off too, the console deaf (what its
   radio got then lost, nothing sent: as the lab's own stall of one console,
   "left out of the shared clock"). Frames counted on the scanline counter (no
   vblank interrupt with them off); log 265 (ms, bit 16) */
#define COOP_LAB_STALL_DEAF (1u << 16)
static void coop_lab_spin_frames(u32 n) {
    u16 was = REG_VCOUNT, vc;
    while (n != 0) {
        vc = REG_VCOUNT;
        if (vc < was) /* (past the last scanline: a frame) */
            n--;
        was = vc;
    }
}
static void coop_lab_stall(u32 a) {
    u32 n = ((a & U16_MAX) * 60 + 999) / 1000; /* frames */
    coop_log(265, (int)(a & U16_MAX), (int)((a & COOP_LAB_STALL_DEAF) != 0), 0);
    if (a & COOP_LAB_STALL_DEAF) {
        OSIntrMode ie = OS_DisableInterrupts();
        coop_lab_spin_frames(n);
        (void)OS_RestoreInterrupts(ie);
    } else {
        coop_lab_spin_frames(n);
    }
}
static void coop_lab_tick(void) {
    CoopLab *l = &g_coop_lab;
    const CoopRuntime *rt = COOP_RT;
    int s, wait = 0;
    if (l->seq != l->ack) {
        u32 a = l->arg;
        int why = (g_players[0] == 0 ? COOP_LAB_WHY_NO_PLAYER : 0) |
                  ((g_next_actor_update_mask & ACTOR_UPDATE_MASK_STAGE_ENDING) != 0 ? COOP_LAB_WHY_ENDING : 0) |
                  (g_next_sublevel >= 0 ? COOP_LAB_WHY_LEVEL : 0) |
                  ((g_scene_fader == 0 || !g_scene_fader->is_at_start()) && !(l->cmd == 1 && (a & COOP_LAB_ARG_IN_FADE))
                       ? COOP_LAB_WHY_FADE : 0);
        if ((l->cmd == 1 || l->cmd == 3) && why != 0) {
            wait = 1;
            if (s_lab_wait_n == 0 || why != s_lab_wait_why || l->cmd != s_lab_wait_cmd || a != s_lab_wait_arg)
                coop_log(263, (int)l->cmd, why, (int)(a & COOP_LOG_LOW24));
            if (l->cmd != s_lab_wait_cmd || a != s_lab_wait_arg)
                s_lab_wait_n = 0; /* (another command in its place: its own wait) */
            s_lab_wait_cmd = (u8)l->cmd;
            s_lab_wait_arg = a;
            s_lab_wait_why = (u8)why;
            s_lab_wait_n++;
        } else if (s_lab_wait_n != 0) {
            coop_log(264, s_lab_wait_cmd | (int)(l->cmd << 8), s_lab_wait_n, (int)(s_lab_wait_arg & COOP_LOG_LOW24));
            s_lab_wait_n = 0;
        }
        if ((l->cmd == 1 || l->cmd == 3) && why == 0) {
            if (l->cmd == 3) {
                g_save_block.file.m_character = (u8)(a & 3);
                /* ...and its form: load_entrance_objects spawns the file's character in
                   g_player_characters[0]'s form, which only the castle sets back to the
                   character (daPly_c's init): elsewhere the body stayed (G7a, e169aa1:
                   four Yoshis, each with another character underneath) */
                g_player_characters[0] = (u8)(a & 3);
                a = (u8)g_current_sublevel;
            } else {
                /* a warp is a new visit, health full: a lab warp has no way back,
                   and the hits an idle player took level after level (the
                   courtyard's Boos) then drowned it in the bay's ship, a death
                   to the castle grounds on that console alone (4P sweep L10/L11) */
                g_player_health[0] = 2176;
                /* ...and lives back to the start's: a 4P bench's walks and jumps
                   fell off level after level (Bowser in the Dark World's start, the
                   Tiny-Huge Island) until the GAME OVER scene, where no player is
                   left for the next warp: every later level "wait" (lab pbench) */
                if (g_num_lives < COOP_LAB_LIVES)
                    g_num_lives = COOP_LAB_LIVES;
                /* ...and its objects back, as a death's way through the castle has them: a warp to the
                   level it was in kept its death table (the stage clears it at a death's return, the
                   castle, a boss or another course only), what went in its first visit gone, Tiny-Huge
                   Island's 1-up spawner with it, its three mushrooms on the other console only after a
                   bot's death (BOT-S5's thi.1, l43lean) */
                MI_CpuClear8(s_actor_death_table, sizeof(s_actor_death_table));
                s_event_flags = 0;
                /* ...and its red coins' counts with it, as the stage clears them: kept, the eight came back with
                   the count at 8, the first one's number 9, past its btp's 9 frames (btp_apply_frame's
                   OS_Terminate: BOT-NAV's cx9, Bowser in the Dark World alone after its 8 reds, l47lean) */
                MI_CpuClear8(g_num_red_coins, COOP_MAX_PLAYERS);
                /* ...its silver stars' and coins' counts too, as a death's return clears them: the silver ones'
                   kept at 5, the replay's silver stars' star came out at once (its run_idle: their sum at 5) and
                   its five silver ones counted for nothing (power_star.cpp: none past 5); the coins kept past 100,
                   the replay's first coin brought the 100 coin star out (its event bit cleared above, the count
                   not: coin.cpp) (a bot's replay of the same level, h1 -> h2) */
                MI_CpuClear8(g_num_stage_stars, COOP_MAX_PLAYERS);
                MI_CpuClear8(g_num_coins, COOP_MAX_PLAYERS * sizeof(short));
            }
            load_level_no_return((int)(a & U8_MAX), (a >> 8) & U8_MAX, (u32)(int)(((a >> 16) & U8_MAX) - 1), 0);
            if (a >> 24 & 1) {
                start_exit_fader_wipe(COOP_LAB_WIPE_CIRCLE); /* (bit 24: the level change as a fall's, its wipe first: issue #52's tests) */
            } else {
                g_next_actor_update_mask |= ACTOR_UPDATE_MASK_STAGE_ENDING; /* (as coop_follow_to) */
                g_actor_update_mask = g_next_actor_update_mask;
            }
        }
#if COOP_LOG
        if (l->cmd == 5)
            g_coop_perf_ab = a; /* (the CPU work's A/B) */
#endif
        if (l->cmd == 4)
        {
            s_lab_trace_did = (s32)(s16)(u16)a; /* (0xffff: off) */
            s_lab_trace_f = (a >> 16) != 0 ? (s32)(a >> 16) : 128; /* (debug: the traced frames' start) */
        }
        if (l->cmd == 6 && (a & 3) == 0 && a >= HW_MAIN_MEM && a < HW_MAIN_MEM_END) {
            /* a word poked (debug: save flags, a boss's hit points): (old & ay) | ax */
            u32 *w = (u32 *)a;
            *w = (*w & (u32)l->ay) | (u32)l->ax;
            DC_FlushRange(w, 4);
        }
        if (l->cmd == 7 && s_sync.phase == 1) { /* aid (bits 16-17)'s player to (ax, ay, az) at session frame arg & 0xffff, angle arg >> 18 << 4 */
            s_lab_warp_f = (s32)(a & U16_MAX);
            s_lab_warp_aid = (u8)((a >> 16) & 3);
            s_lab_warp_ry = (s16)(u16)((a >> 18) << 4);
            s_lab_warp_x = l->ax; s_lab_warp_y = l->ay; s_lab_warp_z = l->az;
        }
        if (l->cmd == 8) { /* a crash or a freeze on purpose (coop_crash.cpp coop_crash_test: 1-8) */
            l->ack = l->seq;
            coop_crash_test(a);
        }
        if (l->cmd == 9) {
            l->ack = l->seq;
            coop_lab_stall(a);
        }
        if (l->cmd == 2 && g_players[0] != 0) {
            daPly_c *p = g_players[0];
            p->m_pos.x = p->m_prev_pos.x = l->ax;
            p->m_pos.y = p->m_prev_pos.y = l->ay;
            p->m_pos.z = p->m_prev_pos.z = l->az;
            p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
            p->m_horz_speed = 0;
            if (a < 0x10000)
                p->m_angle.y = p->m_prev_angle.y = (s16)a;
        }
        if (!wait)
            l->ack = l->seq;
    }
    if (l->hold != 0 && g_players[0] != 0) {
        daPly_c *p = g_players[0];
        p->m_pos.x = p->m_prev_pos.x = l->ax;
        p->m_pos.y = p->m_prev_pos.y = l->ay;
        p->m_pos.z = p->m_prev_pos.z = l->az;
        p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
        p->m_horz_speed = 0;
    }
    l->ver = 3;
    l->vbl = OS_GetVBlankCount();
    l->level = g_current_sublevel;
    l->area = g_current_area_id;
    l->aid = (u8)coop_get_local_aid();
    l->phase = s_sync.phase;
    l->nm = s_sync.nm;
    l->isHost = rt != 0 ? rt->isHost : 0;
    l->connected = rt != 0 ? (u8)rt->connectedMask : 0;
    l->star = (u8)g_current_star_id;
    l->F = s_sync.F;
    l->hash = s_sync.hashOut;
    l->tick++;
#if COOP_LOG /* (frame.inc's, with the journal) */
    l->holdN = s_hold_n;
    l->holdMs = s_hold_ms;
    l->holdMax = s_hold_max;
#endif
#if COOP_STATS /* (coop_stats.cpp's) */
    l->stFps = g_coop_lab_stats[0];
    l->stPing = g_coop_lab_stats[1];
    l->stLate = (u16)g_coop_lab_stats[2];
    l->stLost = (u16)g_coop_lab_stats[3];
#endif
    l->rxN = s_recv_n;
    for (s = 0; s < COOP_MAX_PLAYERS; s++) {
        CoopLabPlan *q = &l->pl[s];
        daPly_c *p = g_players[s];
        q->on = p != 0;
        if (p == 0)
            continue;
        q->x = p->m_pos.x;
        q->y = p->m_pos.y;
        q->z = p->m_pos.z;
        q->ry = p->m_angle.y;
        q->ch = (u8)(p->m_character & 3);
        q->form = (u8)(p->create_param & 3);
        q->aid = (u8)(s == 0 ? coop_get_local_aid() : coop_puppet_to_aid(s));
        q->inSes = (u8)(s == 0 || (coop_native_running() && coop_sync_has_slot(s)));
    }
    /* (no pointer followed here: a level loading leaves g_players[] on freed
       actors for a while; the bench reads RAM, which cannot fault) */
    for (s = 0; s < COOP_MAX_PLAYERS; s++) {
        CoopLabAnim *m = &l->anim[s];
        daPly_c *p = g_players[s];
        u32 k;
        m->bca = 65535;
        m->bm = 0;
        m->body = 0;
        if (p == 0 || g_current_scene == 0 || *(u16 *)((u8 *)g_current_scene + 12) != 3)
            continue; /* (the stage scene only: overlay 2's tables) */
        k = p->m_char_file_base + (p->create_param & 3);
        m->bca = (u16)k; /* the table's index: the bench reads the handle */
        m->bm = (u16)(p->m_is_metal ? 4 : (p->create_param & PLAYER_PARAM_CHAR_MASK)); /* (get_body_model_id) */
        m->body = (u32)p->m_models.m_body_models[m->bm < 5 ? m->bm : 0];
    }
    if ((l->tick & 15) == 0 && Memory::root_heap_ptr != 0) {
        l->heapMax = Memory::root_heap_ptr->v_max_allocatable_size();
        l->heapLeft = Memory::root_heap_ptr->v_memory_left();
    }
    l->actList = (u32)&s_actor_list;
    l->tabA = (u32)g_player_anim_files;
    l->tabB = (u32)g_player_char_anim_files;
    DC_FlushRange(l, sizeof(*l)); /* (the bench reads RAM) */
}
extern "C" void coop_lab_solo(void) { coop_lab_tick(); }
#endif
