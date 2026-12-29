/* coop_native.cpp's part: shadows and effects of the far player. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* dExtShadowModel_c::render_all: each queued shadow volume costs two model
   renders and three matrix products, and retail draws them all, off screen
   too. One the camera's frustum misses (drawing only: no logic reads it) is
   left out here. */
extern dExtShadowModel_c *s_shadow_model_list;
extern u8 s_shadow_models_rendered;
extern Mat4x3 g_scratch_mtx;
extern "C" void MTX_Scale43_Veneer(Mat4x3 *m, fx32 sx, fx32 sy, fx32 sz);
extern "C" void MTX_Concat43(const Mat4x3 *a, const Mat4x3 *b, Mat4x3 *out);
/* one shadow volume, as render_all draws a queued one */
static void coop_shadow_draw(ModelParts *model, const Mat4x3 *mat, const FxVec3 *scale, u8 opacity) {
    FxVec3 vp;
    fx32 r = scale->x;
    if (scale->y > r)
        r = scale->y;
    if (scale->z > r)
        r = scale->z;
    MTX_MultVec43((const FxVec3 *)(const void *)&mat->t, &g_view_mtx, &vp);
#if COOP_PERF
    s_perf_shadow_n++;
#endif
    if (g_clipper.clip_sphere(vp, (r << 1) + FX32_CONST(16), 0) == S32_MAX) {
#if COOP_PERF
        s_perf_shadow_cut++;
#endif
        return;
    }
    MTX_Scale43_Veneer(&g_scratch_mtx, scale->x, scale->y, scale->z);
    MTX_Concat43(&g_scratch_mtx, mat, &g_scratch_mtx);
    g_scratch_mtx.t.y += FX32_CONST(2);
    MTX_Concat43(&g_scratch_mtx, &g_view_mtx, &g_scratch_mtx);
    model->set_shadow_mask(opacity);
    model->render(&g_scratch_mtx, 0);
    model->set_shadow_draw(opacity, 1);
    model->render(&g_scratch_mtx, 0);
}
/* The roof's sleepers (opening.inc): our Yoshi's shadow is queued at the
   game's spot, where no one sleeps in a session; each sleeper gets it under
   its own place instead: the same cylinder, size and opacity, its matrix
   moved by the sleeper's offset from that spot (update_player_matrices:
   1/8 units). */
static void coop_roof_shadows(daPly_c *p) {
    dExtShadowModel_c *own = &p->m_shadow_model;
    FxVec3 home = p->m_pos, at;
    int aid, me, n, rank;
    if (p->m_hide_shadow || own->data == 0)
        return;
    me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    n = coop_roof_sleepers(me);
    for (aid = 0, rank = 0; aid < COOP_MAX_PLAYERS; aid++) {
        Mat4x3 m;
        if (!coop_opening_sleeper(COOP_RT, aid, me))
            continue;
        coop_roof_place(p, &home, rank++, n, &at);
        m = p->m_shadow_matrix;
        m.t.x += (at.x >> 3) - (home.x >> 3);
        m.t.y += (at.y >> 3) - (home.y >> 3);
        m.t.z += (at.z >> 3) - (home.z >> 3);
        coop_shadow_draw(own->data, &m, &own->scale, own->opacity);
    }
}
static void coop_shadow_render_all(void) {
    dExtShadowModel_c *node = s_shadow_model_list;
    daPly_c *roof = coop_roof_yoshi();
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
#endif
    int met = coop_peer_settling(0); /* (players just met: none of theirs, but those kept shown, players.inc) */
    for (; node != 0; node = node->next)
        if ((roof == 0 || node != &roof->m_shadow_model) && !(met && coop_peer_shadow(node)))
            coop_shadow_draw(node->data, node->mat, &node->scale, node->opacity);
    if (roof != 0)
        coop_roof_shadows(roof);
    s_shadow_models_rendered = 1;
#if COOP_PERF
    s_perf_shadow += (u16)(OS_GetTickLo() - t0);
#endif
}
/* The far other player (CamBits 7, coop_other_camera) and what goes with it:
   its ridden shell, its eggs, a Bob-omb or baby penguin it holds (their
   Render only draws the model). Drawing only. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_far_held(dActor_c *a) {
    int s;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) { /* (the 2-player mode: slot 1 alone) */
        daPly_c *q = g_players[s];
        if (q == 0 || !(CamBits((dActor_c *)q) & 4))
            continue;
        if (a == (dActor_c *)(void *)q || a == (dActor_c *)(void *)q->m_riding_shell)
            return 1;
        if (a->actor_id_value == 9 ? ((daYegg_c *)a)->m_player == q
                            : a == q->m_held_obj && (a->actor_id_value == PROFILE_BOMBHEI || a->actor_id_value == PROFILE_PENGUIN_BABY))
            return 1;
    }
    return 0;
}
#pragma section ITCM end
/* dActor_c::drop_shadow*: retail leaves the shadow out at m_flags 0x10, which
   before_behavior took from the camera (far 0x10, culled 0x18, room 0x38).
   In a session m_flags holds the logic's view of both players, so what ran
   near the other one queued its shadow here with no model under it. The
   shadow list is drawing only: this console's camera decides (CamBits).
   Players keep retail's rule (never far), the far other player goes. */
extern "C" char _ZN8dActor_c22drop_shadow_rad_heightER17dExtShadowModel_cR6Mat4x3iih[];
extern "C" char _ZN8dActor_c21drop_shadow_scale_xyzER17dExtShadowModel_cR6Mat4x3iiih[];
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_shadow_off(dActor_c *a) {
    int off;
    if (!coop_native_running())
        return a->m_flags & ACTOR_MFLAG_BEYOND_FAR;
    off = (a->actor_id_value == PROFILE_PLAYER ? (a->m_flags & ACTOR_MFLAG_BEYOND_FAR) : (CamBits(a) & 2)) || coop_far_held(a);
#if COOP_PERF
    if (off)
        s_shadow_off++;
#endif
    return off;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" void coop_drop_shadow_rh(dActor_c *a, dExtShadowModel_c *s, Mat4x3 *m, fx32 r, fx32 depth,
                                  u8 op) {
    if (!coop_shadow_off(a))
        s->init_model(m, r, depth, r, op);
}
extern "C" void coop_drop_shadow_xyz(dActor_c *a, dExtShadowModel_c *s, Mat4x3 *m, fx32 x, fx32 y,
                                   fx32 z, u8 op) {
    if (!coop_shadow_off(a))
        s->init_model(m, x, y, z, op);
}
#pragma section ITCM end
/* An update that runs for the other player alone (coop_sync_cull) starts no
   new particle system on this console: Manager::add_system pops
   m_free_systems.head, and with it 0 every spawn fails as on a full pool
   (retail: the callers get 0 and skip; live emitters go on). Particles are
   per console already (their own random state and pool; the camera's
   weather, the pause). Put back at every COOP_RNG_BACK. Not for: bosses,
   our player, the other one unless far (CamBits 7: not drawn here; off
   screen only, its dust and splashes come into view as it moves or the
   camera turns, as in retail's VS), Mr. I and Pokey (their
   death smoke takes from_unique_id of New's result unchecked: 0 reads junk). */
/* (s_fx_hid: coop_add_system, the particle manager's spawn, gives none) */
extern "C" char _ZN10ParticleFx11Coordinator10add_systemEiR6FxVec3[];
static u32 s_add_system_t[4];
/* (Thumb: the code buffer called through a volatile pointer, a BLX register, HOOKS.md « thumb » case 4;
   add_system returns by bx lr only) */
static ParticleFx::EffectSystem *coop_add_system(ParticleFx::Coordinator *m, int def, FxVec3 &pos) {
    ParticleFx::EffectSystem *(*volatile fn)(ParticleFx::Coordinator *, int, FxVec3 &) =
        (ParticleFx::EffectSystem * (*)(ParticleFx::Coordinator *, int, FxVec3 &))(void *)s_add_system_t;
    if (s_fx_hid && g_particle_control != 0 && m == g_particle_control->m_manager)
        return 0; /* (as its free list empty: nothing taken) */
    return fn(m, def, pos);
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void coop_fx_hide(dActor_c *a, int boss) {
    ParticleFx::Coordinator *m;
    u32 id = a->actor_id_value;
#if COOP_PERF
    s_perf_oth_a = a; /* (log 80: an update for the other player alone) */
#endif
    if (boss || s_fx_hid || id == PROFILE_SANBO || id == PROFILE_SANBO_BODY || id == PROFILE_EYEKUN || id == PROFILE_EYEKUN_BOSS ||
        (id == PROFILE_PLAYER && (!coop_other_slot(a) || !(CamBits(a) & 4))))
        return;
    if (g_particle_control == 0 || (m = g_particle_control->m_manager) == 0)
        return;
    s_fx_hid = 1;
#if COOP_PERF
    s_fx_n++;
#endif
}
#pragma section ITCM end
/* (WP-B3 29/12, x20) s_fx_hid for the world's packages: v from now, the old one back. BoB's Chain Chomp's landing at
   its decider, told to the others: they make its dust at its word wherever they look, ours is made too, its update
   hidden here or not (coop_world/w_wan.inc) */
extern "C" int coop_fx_hid_swap(int v) {
    int o = s_fx_hid;
    s_fx_hid = (u8)v;
    return o;
}
