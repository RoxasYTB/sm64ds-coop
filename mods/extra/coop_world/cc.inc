/* coop_world.cpp's part: the collision pass with no lockstep (dCc_c::process,
   mods/hitbox.cpp, branches here: its retail code, and who may mark whom).
   Each pair of colliders that meet marks both (hit_flags: the other's flags,
   other_owner: the other's actor); each actor's own code then plays what
   marks it (a Goomba stomped, a coin taken, Mario hurt). With no lockstep:
    - a puppet marks no object here (its owner's console decides what its
      player does to the world: the object's marks come from there, as a
      COOP_WEV_HIT played after our own pass), nor pushes one;
    - a puppet marks our player with its passive flags only (we bounce on
      its head, it pushes us), not its attacks (its console sends those, a
      COOP_WEV_PHIT); its own marks here are harmless (its code does not run);
    - our player marks as in the solo game, and each new meeting with an
      object (a puppet) goes out: COOP_WEV_HIT (COOP_WEV_PHIT), once while
      it lasts, and an object of a COOP_WCF_CLAIM kind becomes ours. */
#define DCC_NO_VERTICAL_PUSHBACK 0x10000000
/* a player's flags that are its doing (an attack, a grab, a tongue...), not its body */
#define COOP_WACT (DCC_MEGA_CHARACTER | DCC_GROUND_POUND | DCC_PUNCH | DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK | \
                   DCC_DIVE | 0x800u | DCC_GRAB | DCC_EGG | DCC_EXPLOSION | DCC_YOSHI_TONGUE | 0x10000u | 0x20000u | DCC_FIRE)
extern "C" int coop_collision_skip(u32 a, u32 b); /* (collision.inc) */
void d_cc_c_start_player_climb(u32 id, dCc_c *self); /* (mods/hitbox.cpp) */

#pragma push
#pragma thumb on /* (dead 28/12) what a meeting, a hit replayed or the pass's end runs, not each pair: Thumb, half the
                    bytes, as the rest of coop_world.cpp. The pair loop (coop_cc_process) stays ARM, hot, its way in
                    an asm b (mods/hitbox.cpp); coop_ply_vulnerable too (mods/player_states.cpp's asm b) */
/* 0: an object (or none), 1: our player, 2: a puppet */
static int coop_cc_kind(u32 id) {
    int k;
    if (id == 0 || !s_w.on)
        return 0;
    if (g_players[0] != 0 && g_players[0]->unique_id == id)
        return 1;
    for (k = 1; k < 4; k++)
        if (g_players[k] != 0 && g_players[k]->unique_id == id)
            return coop_world_aid_of(g_players[k]) >= 0 ? 2 : 0;
    return 0;
}
/* our player marked cc (of the actor id, kind 0 an object / 2 a puppet) with flags: out, once */
static void coop_cc_out(dCc_c *cc, u32 id, u32 flags, int kind) {
    dActor_c *t = (dActor_c *)dActor_c::find_with_id(id);
    CoopWid w;
    s32 off;
    int k;
    u8 arg[6];
    if (t == 0)
        return;
    off = (s32)((u8 *)cc - (u8 *)t);
    if (off < 0 || off >= 0x800)
        return; /* (not a collider of its own) */
    if (flags & COOP_WACT)
        COOP_ACTOR_CINE(t) &= (u8)~7; /* (WP-S: our player's attack met it: what it sets off now is ours, coop_native/cine.inc) */
    if (kind == 2) {
        int aid = coop_world_aid_of(t);
        flags &= COOP_WACT; /* (its body against ours: each console plays its own) */
        if (aid < 0 || flags == 0)
            return;
        w = (CoopWid)aid;
    } else {
        w = coop_world_wid(t);
        if (w == COOP_WID_NONE)
            return; /* (not shared: each console its own) */
    }
    /* Our player's two colliders (its body, its attack) can both meet one
       collider in a pass: one meeting, the union of their flags; it goes out
       again only when an attack's flags come in that the first had not (a
       grab, a punch: HOOKS.md g5-meet) */
    for (k = 0; k < s_w.hitN; k++)
        if (s_w.hit[k].wid == w && s_w.hit[k].off == (u16)off) {
            u32 more = flags & ~s_w.hit[k].flags & COOP_WACT;
            s_w.hit[k].flags |= flags;
            if (more == 0)
                return;
            flags = s_w.hit[k].flags;
            break;
        }
    if (k == s_w.hitN && s_w.hitN < COOP_WHITS) {
        CoopWHit *h = &s_w.hit[s_w.hitN++];
        h->wid = w;
        h->off = (u16)off;
        h->flags = flags;
    }
    for (k = 0; k < s_w.hitOldN; k++)
        if (s_w.hitOld[k].wid == w && s_w.hitOld[k].off == (u16)off && (flags & ~s_w.hitOld[k].flags) == 0) {
            if (((u32)s_w.s.F + w) & (COOP_WHOLD - 1))
                return; /* (the same meeting as the last pass, nothing new: sent then) */
            break; /* (it lasts: out again every COOP_WHOLD frames, each object on its own frame, as
                      retail marks it each frame it lasts; the others play a part of those: HOOKS.md
                      g7a-cchold) */
        }
    arg[0] = (u8)flags; arg[1] = (u8)(flags >> 8); arg[2] = (u8)(flags >> 16); arg[3] = (u8)(flags >> 24);
    coop_w_put16(arg + 4, (u32)off);
    if (!coop_world_pkg_meet(cc, t, w, flags, kind)) { /* (1: a package sends it, later: classes.inc) */
        coop_w_ev(kind == 2 ? COOP_WEV_PHIT : COOP_WEV_HIT, w, arg);
        ST(kind == 2 ? 5 : 4);
    }
    if (kind != 2 && (flags & COOP_WACT)) {
        const CoopWorldClass *c = coop_world_class(t->actor_id_value);
        if (c != 0 && (c->flags & COOP_WCF_CLAIM))
            coop_world_claim(w); /* (kicked, grabbed, punched: ours) */
    }
}
/* a touching pair (h of the actor id hid, o of oid, shared their common
   flags): each marked as the rules above say, our player's new meetings
   out. Bit 0: h may be pushed, bit 1: o (a puppet pushes no object here).
   The fast pass (coop_native/collision.inc, coop_collision_touch) calls it
   too: both passes keep the same rules. Out of a session: retail's marks. */
extern "C" int coop_cc_mark(dCc_c *h, dCc_c *o, u32 hid, u32 oid, u32 shared) {
    int ka = coop_cc_kind(hid), kb = coop_cc_kind(oid), wa = 1, wb = 1;
    u32 fa = o->flags, fb = h->flags, t = (shared & DCC_TOUCH) ? DCC_TOUCHED : 0;
    if (kb == 2) {
        if (ka == 1)
            fa &= ~COOP_WACT;
        else if (ka == 0)
            wa = 0;
    }
    if (ka == 2) {
        if (kb == 1)
            fb &= ~COOP_WACT;
        else if (kb == 0)
            wb = 0;
    }
    if (wa) {
        h->hit_flags = fa | t;
        h->other_owner = oid;
    }
    if (wb) {
        o->hit_flags = fb | t;
        o->other_owner = hid;
    }
    if (ka == 1 && kb != 1 && wb)
        coop_cc_out(o, oid, o->hit_flags, kb);
    if (kb == 1 && ka != 1 && wa)
        coop_cc_out(h, hid, h->hit_flags, ka);
    return wa | wb << 1;
}
/* after the pass: the others' hits, marked as their puppet's here */
static void coop_cc_end(void) {
    int k;
    MI_CpuCopy8(s_w.hit, s_w.hitOld, sizeof(s_w.hit));
    s_w.hitOldN = s_w.hitN;
    s_w.hitN = 0;
    for (k = 0; k < s_w.repN; k++) {
        const CoopWRep *r = &s_w.rep[k];
        dActor_c *t = r->ply ? (dActor_c *)g_players[0] : coop_world_find(r->wid);
        daPly_c *by = coop_world_player(r->by);
        dCc_c *cc;
        if (t == 0 || by == 0 || r->off >= 0x800 || (r->off & 3)) {
            ST(13);
            continue;
        }
        cc = (dCc_c *)((u8 *)t + r->off);
        cc->hit_flags = r->flags;
        cc->other_owner = by->unique_id;
        if (!r->ply)
            COOP_ACTOR_CINE(t) = (u8)((COOP_ACTOR_CINE(t) & ~7) | (r->by + 1)); /* (WP-S: what this hit sets off is its player's cinematic) */
        ST(6);
    }
    s_w.repN = 0;
}
extern "C" void coop_cc_after(void) {
    if (s_w.on)
        coop_cc_end();
}
/* (HOOKS.md g5-rep) a hit to play after the next pass, as a COOP_WEV_HIT taken is */
extern "C" int coop_world_replay_hit(CoopWid w, u16 off, u32 flags, u8 by) {
    CoopWRep *r;
#if COOP_STATS
    if (s_w.on && s_w.repN >= COOP_WREP)
        ST(5); /* (rep full: refused, as coop_w_play's dropped hits; the lab's count, none in a lean or release build) */
#endif
    if (!s_w.on || s_w.repN >= COOP_WREP || off >= 0x800 || (off & 3) || by >= 4)
        return 0;
    r = &s_w.rep[s_w.repN++];
    r->wid = w;
    r->off = off;
    r->flags = flags;
    r->by = by;
    r->ply = 0;
    return 1;
}
/* the colliders of w our player met, in this pass (so far) and the last: their offsets (each once) */
extern "C" int coop_world_met(CoopWid w, u16 *off, int max) {
    int k, j, n = 0;
    for (k = 0; k < s_w.hitN + s_w.hitOldN && n < max; k++) {
        const CoopWHit *h = k < s_w.hitN ? &s_w.hit[k] : &s_w.hitOld[k - s_w.hitN];
        if (h->wid != w)
            continue;
        for (j = 0; j < n && off[j] != h->off; j++)
            ;
        if (j == n)
            off[n++] = h->off;
    }
    return n;
}
#pragma pop /* (ARM again: the pair loop, below) */
extern "C" void coop_cc_process(void) {
    u32 ownerID;
    fx32 vertical_overlap;
    FxVec3 *position;
    dCc_c *other;
    fx32 horizontal_distance;
    fx32 overlap;
    u32 shared_flags;
    u32 oid;
    FxVec3 separation;

    if (dCc_c::s_list_head == 0) {
        if (s_w.on)
            coop_cc_end();
        return;
    }
    do {
        dCc_c *h = dCc_c::s_list_head;
        position = &h->get_pos();
        ownerID = h->get_owner_id();
        for (other = h->next; other != 0; other = other->next) {
            int m, wa, wb;
            FxVec3 keepA, keepB;
            shared_flags = (h->flags & other->vuln_flags) | (h->vuln_flags & other->flags);
            if (shared_flags == 0)
                continue;
            oid = other->get_owner_id();
            if ((ownerID != 0 && ownerID == oid) || coop_collision_skip(ownerID, oid))
                continue;

            FxVec3 &other_position = other->get_pos();
            separation.y = other_position.y - position->y;
            if (separation.y < 0)
                vertical_overlap = other->height + separation.y;
            else
                vertical_overlap = h->height - separation.y;
            if (vertical_overlap <= 0)
                continue;

            separation.x = other_position.x - position->x;
            separation.z = other_position.z - position->z;
            horizontal_distance = vec3_horz_len(&separation);
            if (horizontal_distance == 0) {
                horizontal_distance = FX32_ONE;
                separation.x = FX32_ONE;
            }
            overlap = h->radius + other->radius - horizontal_distance;
            if (overlap <= 0)
                continue;

            /* who may mark whom (wa: h by other, wb: other by h) */
            m = coop_cc_mark(h, other, ownerID, oid, shared_flags);
            wa = m & 1;
            wb = m >> 1;
            keepA = h->pushback;
            keepB = other->pushback;
            if (shared_flags & DCC_TOUCH) {
                overlap -= FX32_CONST(80);
                if (overlap < 0)
                    continue;
            }

            {
                u32 flags = h->flags;
                if (flags & 2)
                    continue;
                u32 other_flags = other->flags;
                if (other_flags & 2)
                    continue;

                if (flags & 4) {
                    if (other_flags & 4) {
                        if (separation.y < 0) {
                            fx32 half_vertical_overlap = vertical_overlap >> 1;
                            h->pushback.y = half_vertical_overlap;
                            other->pushback.y = -half_vertical_overlap;
                        } else {
                            fx32 half_vertical_overlap = vertical_overlap >> 1;
                            h->pushback.y = -half_vertical_overlap;
                            other->pushback.y = half_vertical_overlap;
                        }
                        other->pushback.x = 0;
                        other->pushback.z = 0;
                    } else {
                        if (separation.y < 0)
                            other->pushback.y = -vertical_overlap;
                        else
                            other->pushback.y = vertical_overlap;
                        if (h->flags & 8) {
                            fx32 radius = h->radius;
                            fx32 adjusted_overlap = overlap - (radius - (((radius << 1) + radius) >> 3));
                            if (adjusted_overlap < 0)
                                overlap = 0;
                            else
                                overlap = FX_Div(adjusted_overlap, horizontal_distance);
                            if (wa)
                                d_cc_c_start_player_climb(h->other_owner, h);
                        } else
                            overlap = FX_Div(overlap, horizontal_distance);
                        other->pushback.x = FX_MUL(separation.x, overlap);
                        other->pushback.z = FX_MUL(separation.z, overlap);
                    }
                    h->pushback.x = 0;
                    h->pushback.z = 0;
                } else if (other_flags & 4) {
                    if (separation.y < 0)
                        h->pushback.y = vertical_overlap;
                    else
                        h->pushback.y = -vertical_overlap;
                    if (other->flags & 8) {
                        fx32 radius = h->radius;
                        fx32 adjusted_overlap = overlap - (radius - (((radius << 1) + radius) >> 3));
                        if (adjusted_overlap < 0)
                            overlap = 0;
                        else
                            overlap = FX_Div(adjusted_overlap, horizontal_distance);
                        if (wb)
                            d_cc_c_start_player_climb(other->other_owner, other);
                    } else
                        overlap = FX_Div(overlap, horizontal_distance);
                    h->pushback.x = -FX_MUL(separation.x, overlap);
                    h->pushback.z = -FX_MUL(separation.z, overlap);
                    other->pushback.x = 0;
                    other->pushback.z = 0;
                } else if (!(flags & DCC_NO_VERTICAL_PUSHBACK) && !(other_flags & DCC_NO_VERTICAL_PUSHBACK)) {
                    if (separation.y < 0) {
                        fx32 half_vertical_overlap = vertical_overlap >> 1;
                        h->pushback.y = half_vertical_overlap;
                        other->pushback.y = -half_vertical_overlap;
                    } else {
                        fx32 half_vertical_overlap = vertical_overlap >> 1;
                        h->pushback.y = -half_vertical_overlap;
                        other->pushback.y = half_vertical_overlap;
                    }
                    fx32 ratio = FX_Div(overlap, horizontal_distance) >> 1;
                    h->pushback.x = -FX_MUL(separation.x, ratio);
                    h->pushback.z = -FX_MUL(separation.z, ratio);
                    other->pushback.x = FX_MUL(separation.x, ratio);
                    other->pushback.z = FX_MUL(separation.z, ratio);
                }
            }
            if (!wa)
                h->pushback = keepA; /* (a puppet pushes no object here) */
            if (!wb)
                other->pushback = keepB;
        }
        {
            dCc_c *next_collider = h->next;
            h->prev = 0;
            h->next = 0;
            dCc_c::s_list_head = next_collider;
        }
    } while (dCc_c::s_list_head != 0);
    if (s_w.on)
        coop_cc_end();
}

/* daPly_c::is_vulnerable (mods/player_states.cpp branches here): a puppet
   never is (its owner's console decides its damage: its truth shows it) */
extern "C" int coop_ply_vulnerable(daPly_c *p) {
    if (coop_world_is_puppet(p))
        return 0;
    if (p->m_invincible_timer != 0)
        return 0;
    if (p->m_is_mega != 0)
        return 0;
    if (p->m_cap_flags != 0)
        return 0;
    if (p->m_is_vanish != 0)
        return 0;
    if (p->m_is_taking_damage != 0 || p->m_is_no_control != 0)
        return 0;
    return 1;
}
