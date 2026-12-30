/* coop_world/w_clock_dsn.inc (30/12, x222): a Thwomp's long gap run dry, in the overlay of each level that has one (WF's
   two, TTC's). Its hover and its rest are drawn (its tick's stream, coop_wclk_rng), so it has no round to jump
   (w_clock_per.inc): replayed at 48 updates a frame, WF's two were out of phase 10.7 s after 4 minutes away, TTC's
   19.7 s (ph.py, l78lean). Here only what its phase is made of runs (its height, its state, its timers, its eyes' frame;
   daDsn_c::behavior's switch), with its draws at its ticks: no collider, model, shadow, dust nor sound. The gap's last
   update is a real one. COOP_WCN_LV names it, as w_clock_per.inc's */
#include "game/actors/enemy/thwomp.h"
#include "game/actors/enemy/thwomp_states.h"
#define WDSN_P(lv, x) coop_lv##lv##_wclk_##x
#define WDSN_Q(lv, x) WDSN_P(lv, x)
#define WDSN(x) WDSN_Q(COOP_WCN_LV, x)
#define WDSN_RUNS 1500 /* updates a frame at most (~2 ms) */
#pragma push
#pragma thumb on
static s32 WDSN(dsn_clk)(dActor_c *act, int op, s32 e) {
    daDsn_c *a = (daDsn_c *)act;
    s32 keep, n, i; /* (CourseRandom: its word) */
    u32 t = coop_wclk_tick(act), h, f;
    if (op == COOP_LV_CLK_CAN)
        return 1;
    if (op == COOP_LV_CLK_SEE || t == 0 || e < 2 || a->m_triggered != 0 || act->m_death_table_id < 0)
        return 0; /* (an egg at it: as retail replays it) */
    n = e - 1 < WDSN_RUNS ? e - 1 : WDSN_RUNS;
    keep = *(s32 *)(void *)&g_actor_rng;
    for (i = 0; i < n; i++, t++) {
        if (a->m_state == DSN_STATE_RISE || a->m_state == DSN_STATE_REST) { /* (coop_sync_rng's, its tick its frame) */
            h = t * COOP_HASH_GOLDEN ^ (u32)(u16)act->m_death_table_id * COOP_HASH_MIX1 ^ act->actor_id_value;
            h ^= h >> 16;
            h *= COOP_HASH_LOWBIAS1;
            h ^= h >> 15;
            h *= COOP_HASH_LOWBIAS2;
            *(s32 *)(void *)&g_actor_rng = (s32)(h ^ h >> 16);
        }
        switch (a->m_state) {
        case DSN_STATE_RISE:
            f = (u16)(a->m_texture_sequence.curr_frame >> 12);
            if (f != 0) {
                a->m_texture_sequence.curr_frame = (s32)((f - 1) << 12);
                if (f == 1)
                    a->m_hold_timer = 10; /* DSN_HOLD_RISE */
            } else if (a->m_hold_timer != 0)
                a->m_hold_timer--;
            else
                a->state_rise();
            break;
        case DSN_STATE_HOVER:
            a->state_hover();
            break;
        case DSN_STATE_SLAM:
            a->m_texture_sequence.advance();
            if (!a->m_texture_sequence.finished())
                a->m_hold_timer = 5; /* DSN_HOLD_SLAM */
            else if (a->m_hold_timer != 0)
                a->m_hold_timer--;
            else { /* (state_slam's fall, its landing's dust, quake and sound left out) */
                a->m_speed.y -= FX32_CONST(4);
                a->m_pos.y += a->m_speed.y;
                if (a->m_pos.y <= a->m_ground_y) {
                    a->m_pos.y = a->m_ground_y;
                    a->m_speed.y = 0;
                    a->m_state = DSN_STATE_REST;
                    a->m_timer = 10; /* DSNBASE_REST_TIME */
                }
            }
            break;
        case DSN_STATE_REST:
            a->state_rest();
            break;
        default:
            a->state_recover();
            break;
        }
    }
    *(s32 *)(void *)&g_actor_rng = keep;
    act->m_prev_pos.y = act->m_pos.y; /* (its passengers' and its collider's move: none over the gap) */
    coop_wclk_tick_set(act, t);
    return n;
}
#pragma pop
#undef WDSN_RUNS
#undef WDSN
#undef WDSN_P
#undef WDSN_Q
