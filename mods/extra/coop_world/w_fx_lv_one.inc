/* coop_world.cpp's part (w_fx_lv.inc includes it once a level, in that level's section): one level's copy of the
   players' effects its own geometry or its own objects make (SYNC-FX 29/12, l69; their arena 0: nothing resident but
   its line: CoopLvFxTab). FXL_LV the level on two digits, FXL_NUM its SUBLEVEL_*, FXL_OPS its parts: 1 its jet
   streams, 2 its whirlpool. FXL(x) coop_lvNN_fx_x, its package coop_lvNN_fx (nothing const). */
#define FXL_P(lv, x) coop_lv##lv##_fx##x
#define FXL_Q(lv, x) FXL_P(lv, x)
#define FXL(x) FXL_Q(FXL_LV, x)
#define FXL_KP(lv) coop_lv##lv##_fx
#define FXL_KQ(lv) FXL_KP(lv)
#pragma push
#pragma thumb on /* (a few frames' code: half the bytes) */
#pragma dont_inline on
static u32 FXL(_fn)(dActor_c *a, u32 op) {
    u32 r = op & 1; /* (none read) */
#if FXL_OPS & 3
    if (op >= COOP_LVFX_JET && g_players[0] != 0) {
        daPly_c *p = g_players[0];
#if FXL_OPS & 1
        if (op == COOP_LVFX_JET) { /* (x70) The jet stream pushes ours alone, by our distance; its rings' count kept
                                      while anyone is near, as retail (a copy's pass counts too: daWater_Ring_c),
                                      dropped once all are more than 2000 away. A copy nearer than ours was pushed here,
                                      off its truth, and ours left alone in its reach. JRB 6 2P */
            s32 m = a->dist_to_c_player(), d = vec3_dist(&a->m_pos, &p->m_pos); /* (anyone's, its root taken: lzOn 0; ours) */
            if (m < COOP_FXL_JET_REACH)
                m = COOP_FXL_JET_REACH;
            g_closest_player_dist = d < m ? d : m;
        }
#endif
        g_closest_player_cache = p; /* (the jet's push, the whirlpool's closest_player in every state: ours) */
#if FXL_OPS & 2
        if (op == COOP_LVFX_WHIRL) { /* (issue #31, l67) its spin draws in and catches ours alone, its drag drags and
                                        kills ours alone; a drag whose catch is not ours (a state come from another
                                        console): it spins again */
            daWater_Tatumaki_c *w = (daWater_Tatumaki_c *)a;
            if (w->m_state == &s_drag_state && p->m_state != &st_dead_pit) {
                w->m_player_killed = 0; /* (its next catch of ours killed at the bottom) */
                w->set_state(&s_spin_state);
            }
        }
#endif
    }
#endif
    return r;
}
#pragma pop
static CoopLvFxTab FXL(_tab) = {{0}, FXL(_fn)};
CoopLvPkg FXL_KQ(FXL_LV) = {COOP_LV_MAGIC, FXL_NUM, {COOP_LV_FX, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0, &FXL(_tab).t};
#undef FXL
#undef FXL_Q
#undef FXL_P
#undef FXL_KQ
#undef FXL_KP
