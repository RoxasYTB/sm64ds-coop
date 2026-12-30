/* coop_world/w_clock_per.inc (30/12, x219): the mechanisms of WF, SSL and RR whose long gap is jumped, as RR's
   turntables (w_clock_rr.inc), in their levels' overlays (their nets' packages' clk; nothing resident). A member back in
   a level, its first one there for 90 s, had each of its mechanisms ~3 000 updates behind, replayed one after the other
   at 48 a frame (COOP_WCLK_BUDGET), 2 s each: WF's five bars then its two Thwomps out of place for 12.9 s, RR's wings,
   swings and arms for 14.9 s, SSL's Tox Boxes for 3.6 s (ph.py, l77lean; G12's thw.py saw WF's on l69, x85: a Thwomp's
   dust on one console alone). Each here is a pure function of its tick (no rng, no player, all of its state put back at
   each round's end), its whole rounds the same: its gap's jumped at its gate, its tick on, the rest replayed (under a
   round). Their rounds, by their code and read on both consoles (per.py, 160 reads each):
   WF: its bars that slide 2 x (50 moves + 15 - 1 of pause); its pushers 10 + 25 + 20 + 10 + 5 + 24, both sizes; its
   turning platforms' angle 1 024 updates a turn, its turning bridge 1 122 (its stops with it).
   RR: its two lifts 2 x (80 + 14); its wings 64 (m_frame << 10); its swings 256 (from 45 degrees at rest, + or - 4 a
   frame of a frame); its arms' angle alone, at their speed: 512.
   The Dark World (10.5 s): 4 x 60, 256, 2 x (69 + 14), its flames 60 on, 60 off; the Fire Sea (22.9 s): 256, 255 moves
   and two rests of 59 with one between, 2 x (150 + 14), 2 x (60 + 14), 258 up and 258 down (its sines' sums nil,
   computed over a round); the Sky: 256, 2 x (80 + 14), 2 x (78 + 14), its turntables' angle at their speed, any gap.
   SSL: its Tox Boxes' moves, 8 updates a roll, 21 a stop: 24 rolls and 27 stops, 16 and 18, 16 and 19 (not one along a
   path, m_move_kind 3, nor one knocked away: m_move_dir past 5). The net cannot copy those (COOP_WCLK_ASKW). */
#define WCN_P(lv, x) coop_lv##lv##_wclk_##x /* (w_clock_net.inc's, included next: its own again there) */
#define WCN_Q(lv, x) WCN_P(lv, x)
#define WCN(x) WCN_Q(COOP_WCN_LV, x)
#if COOP_WCN_NUM == 7
#define COOP_WCP_ROUND(a, p) ((p) == PROFILE_BK_TRANSBAR ? 128u : (u32)((p) - PROFILE_BK_DOSSUNBAR_L) < 2u ? 94u : \
                              (p) == PROFILE_BK_UKISIMA ? 1024u : (p) == PROFILE_BK_ROTEBAR ? 1122u : 0u)
#elif COOP_WCN_NUM == 28
#define COOP_WCP_ROUND(a, p) ((p) == PROFILE_RC_HANE ? 64u : (p) == PROFILE_RC_BURANKO ? 256u : \
                              (p) == PROFILE_RC_RIFT01 ? 188u : (p) == PROFILE_RC_GURUGURU ? 512u : \
                              (p) == PROFILE_OBJ_FLAMETHROWER ? 120u : 0u)
#elif COOP_WCN_NUM == 35
#define COOP_WCP_ROUND(a, p) ((p) == PROFILE_KM1_UKISHIMA ? 240u : (p) == PROFILE_KM1_KURUMAJIKU ? 256u : \
                              (p) == PROFILE_KM1_DERU ? 166u : (p) == PROFILE_OBJ_FLAMETHROWER ? 120u : 0u)
#elif COOP_WCN_NUM == 37
#define COOP_WCP_ROUND(a, p) ((p) == PROFILE_KM2_AMI_BOU ? 256u : (p) == PROFILE_KM2_UKISHIMA ? 374u : \
                              (p) == PROFILE_KM2_RIFUT02 ? 328u : (p) == PROFILE_KM2_RIFUT01 ? 148u : \
                              (p) == PROFILE_KM2_NOBIRU ? 516u : (p) == PROFILE_OBJ_FLAMETHROWER ? 120u : 0u)
#elif COOP_WCN_NUM == 39
#define COOP_WCP_TURN(p) ((p) == 156 /* KM3_KAITENDAI */)
#define COOP_WCP_ROUND(a, p) ((p) == PROFILE_KM3_KURUMAJIKU ? 256u : (p) == PROFILE_KM3_DERU01 ? 188u : \
                              (p) == PROFILE_KM3_DERU02 ? 184u : (p) == PROFILE_OBJ_FLAMETHROWER ? 120u : 0u)
#else
#include "game/actors/enemy/tox_box.h"
static u32 WCN(tox)(const daOnms_c *a) {
    u32 k = a->m_move_kind;
    return (u32)a->m_move_dir > 5u ? 0u : k == 0 ? 759u : k == 1 ? 506u : k == 2 ? 527u : 0u;
}
#define COOP_WCP_ROUND(a, p) ((p) == PROFILE_ONIMASU ? WCN(tox)((const daOnms_c *)(a)) : 0u)
#endif
#if COOP_WCN_NUM == 7
#include "coop_world/w_clock_dsn.inc"
#endif
#pragma push
#pragma thumb on
static s32 WCN(per_clk)(dActor_c *a, int op, s32 e, int n) {
    u32 p = a->actor_id_value, r, t;
    (void)n;
#if COOP_WCN_NUM == 7
    if (p == PROFILE_DOSUN)
        return WCN(dsn_clk)(a, op, e); /* (x222) */
#endif
    if (op == COOP_LV_CLK_SEE)
        return 0;
#ifdef COOP_WCP_TURN
    if (COOP_WCP_TURN(p)) { /* (as RR's, w_clock_rr.inc) */
        if (op == COOP_LV_CLK_CAN)
            return 1;
        if (e <= 0)
            return 0;
        a->m_prev_angle.y = (s16)(a->m_prev_angle.y + e * a->m_prev_angle.z);
        a->m_angle.y = a->m_prev_angle.y;
        coop_wclk_tick_set(a, coop_wclk_tick(a) + (u32)e);
        return e;
    }
#endif
    r = COOP_WCP_ROUND(a, p);
    if (r == 0 || op == COOP_LV_CLK_CAN)
        return r != 0;
    t = coop_wclk_tick(a);
    if (t == 0 || e < (s32)r) /* (its first update not run yet: replayed first) */
        return 0;
    e -= (s32)((u32)e % r);
    coop_wclk_tick_set(a, t + (u32)e);
    return e;
}
#pragma pop
#undef COOP_WCP_ROUND
#undef COOP_WCP_TURN
#undef WCN
#undef WCN_P
#undef WCN_Q
