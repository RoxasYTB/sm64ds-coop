/* coop_world/w_wpw_lv.inc (w_wpw.inc's): one level's shared Event bits and, with WPW_SW, its purple
   switches (HANSWITCH), in that level's section: included once a level, its code there each time
   (CORE-API.md §10: a package of several levels, here one CoopLvPkg a level; lots/wpw.md: measured
   against the resident one). Before it:
   - WPW_L(x): this level's name for x (coop_lvNN_##x);
   - WPW_SW: 1, the level has switches; WPW_SW_N: how many (lots/wpw.md, a sweep of every star);
   - WPW_SW_TIMED: 1, one of them ends (a timed or a hold switch: its presser's timer rules its bit's
     end, the authority's bits at an arrival); 0, permanent ones only (star_switch.cpp's type 0: once
     pressed its bit stays, so it goes one way, as bit 0xe: every member's at an arrival);
   - WPW_SW_EV: with permanent switches only (WPW_SW_TIMED 0), 0: no switch events, their bits alone go (ECHG)
     and a switch whose bit comes in is pressed (BoB, HMC: the level data's param, & 3 == 0); 1 (the default):
     a switch's state goes too (COOP_WPW_SW, its class);
   - WPW_MONO: 1, Event bit 0xe, one way (THI's islands, SSL's pyramid).
   It gives WPW_L(b), its state, and WPW_L(bcls), WPW_L(bframe), WPW_L(blevel_in) for the level's CoopLvPkg (its
   frame: WPW_L(bframe), the level's own part, then coop_wpw_flush). The resident part (w_wpw.inc): the
   session (s_wpw.arr), our events out, the level's bits for a meeting (s_wpw.ev). */
#if !WPW_SW
#undef WPW_SW_TIMED
#define WPW_SW_TIMED 0
#endif
#ifndef WPW_SW_EV
#define WPW_SW_EV 1
#define WPW_SW_EV_DEF 1
#endif
#if WPW_SW_TIMED && !WPW_SW_EV
#error "a switch that ends needs its events (WPW_SW_EV 1)"
#endif

static struct {
    u8 gen;                  /* the level start it is for (s_wpw.gen) */
    u8 now;                  /* the one-way bit set just now elsewhere: its sender | 0x80 (the level's part: as there) */
    u16 eMask, eMono, eSeen; /* the level's ending switch bits, its one-way bits, the bits as last seen */
#if WPW_SW
    u8 n, any;
    struct CoopWpwObj o[WPW_SW_N]; /* the switches */
#endif
#if WPW_SW_TIMED
    u8 eAdopt, eGotOk;
    u16 eGot[4];             /* each member's newest E_FULL bits */
#endif
} WPW_L(b);

/* (Event::get_bit, set_bit, clear_bit: s_event_flags' bit, nothing else; read and written here at once) */
static u16 WPW_L(bits)(void) { return (u16)((u32)s_event_flags & (u32)(WPW_L(b).eMask | WPW_L(b).eMono)); }
#if WPW_SW_TIMED
static void WPW_L(bits_set)(u16 set, u16 clr) {
    s_event_flags = (s32)(((u32)s_event_flags & ~(u32)clr) | set); /* (a bit in both: set, as Event:: did) */
    WPW_L(b).eSeen = (u16)((WPW_L(b).eSeen | set) & ~clr);
    WPW_VF(eF);
}
#else
static void WPW_L(bits_set)(u16 set) { /* (one-way bits only: never cleared from elsewhere) */
    s_event_flags |= (s32)set;
    WPW_L(b).eSeen |= set;
    WPW_VF(eF);
}
#endif

#if WPW_SW
#if WPW_SW_EV
static void WPW_L(sw_send)(const struct CoopWpwObj *o, int asState) {
    const daObjSwitch_c *s = (const daObjSwitch_c *)o->a;
    u8 d[4];
    if (s == 0)
        return;
    d[0] = (u8)s->m_state;
    coop_w_put16(d + 1, s->m_timer);
    d[3] = (u8)(asState != 0);
    coop_wpw_post(o->wid, COOP_WPW_SW, d, 4);
    WPW_ST(10);
}
#endif
static void WPW_L(scan)(void) { /* the level's switches this frame */
    u32 nw;
    int k;
    if (s_wpw.F > 90 && !WPW_L(b).any && (s_wpw.F & 31) != 0)
        return; /* (none yet: looked at now and then) */
    nw = coop_wpw_find(WPW_L(b).o, &WPW_L(b).n, WPW_SW_N, s_wpw_swprof, 1);
    for (k = 0; k < WPW_L(b).n; k++)
        if ((nw >> k) & 1) {
            struct CoopWpwObj *o = &WPW_L(b).o[k];
            u16 m;
            o->bit = ((daObjSwitch_c *)o->a)->m_event_bit & 15;
            o->st = (u8)((daObjSwitch_c *)o->a)->m_state;
            m = (u16)(1u << o->bit);
#if WPW_SW_TIMED
            WPW_L(b).eMask |= m;
            if (Event::get_bit(o->bit) != 0) /* (its bit as it is now: not a change) */
                WPW_L(b).eSeen |= m;
            else
                WPW_L(b).eSeen &= (u16)~m;
#else
            WPW_L(b).eMono |= m; /* (a permanent switch: its bit one way; set already, it goes once more: no matter) */
#endif
            WPW_L(b).any = 1;
        }
}
#if WPW_SW_EV
/* a switch's press (CoopWorldClass.event, HANSWITCH: a is the object of the wid, alive here) */
static void WPW_L(swev)(dActor_c *a, const CoopWorldEv *e) {
    struct CoopWpwObj *o = coop_wpw_obj_in(WPW_L(b).o, WPW_L(b).n, coop_world_wid(a));
    daObjSwitch_c *s = (daObjSwitch_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WPW_SW || o == 0)
        return;
    WPW_ST(3);
    o->a = a;
    if (s->m_state == COOP_WPW_SW_IDLE) {
        if (e->arg[4] && e->arg[1] == COOP_WPW_SW_TICKING) { /* (an arrival: ticking for as long as there) */
            s->set_state(COOP_WPW_SW_TICKING);
            s->m_timer = (u16)(coop_w_get16(e->arg + 2) + COOP_WPW_SW_LAG);
            s->m_draw_scale.y = FX32_CONST(0.2);
            s->m_displacement_y = FX32_CONST(48);
        } else if (!e->arg[4] || e->arg[1] == COOP_WPW_SW_PRESSED) {
            s->set_state(COOP_WPW_SW_PRESSED);
        }
        o->by = (u8)(e->from & 3); /* (its bit: its presser's to send) */
        WPW_ST(11);
    }
    o->st = (u8)s->m_state;
}
static CoopWorldClass WPW_L(swc) = {PROFILE_HANSWITCH, 0, 0, 0, 0, WPW_L(swev), 0};
static const CoopWorldClass *WPW_L(bcls)(u16 profile) { return profile == PROFILE_HANSWITCH ? &WPW_L(swc) : 0; }
#endif
#endif

#if WPW_SW_TIMED
static struct CoopWpwObj *WPW_L(switch_of)(int bit) {
    int k;
    for (k = 0; k < WPW_L(b).n; k++)
        if (WPW_L(b).o[k].bit == bit)
            return &WPW_L(b).o[k];
    return 0;
}
#endif
/* what changed here since the last frame (not by an event of ours): out */
static void WPW_L(watch)(void) {
#if WPW_SW_TIMED
    u16 cur, diff, set = 0, clr = 0;
#else
    u16 cur, diff;
#endif
#if WPW_SW && WPW_SW_EV
    int k;
#if WPW_SW_TIMED
    u8 me = (u8)coop_world_me();
#endif
    for (k = 0; k < WPW_L(b).n; k++) {
        struct CoopWpwObj *o = &WPW_L(b).o[k];
        u8 s;
#if WPW_SW_TIMED
        if (o->by < 4 && !((s_wpw.mem >> o->by) & 1))
            o->by = COOP_AID_NONE; /* (x164, WP-C's events round: its presser gone, mid-time at 3-4 (a fall, a star, its
                console off), its end is ours to send. Else a member whose copy rests out of its area (star_switch.cpp's
                behavior: IDLE, its bit untouched) kept the bit, its blocks there for good, gone elsewhere: it stood on
                nothing on the others' screens. Several ends told: the receivers clear a bit they still have only.
                Out of a session s_wpw.mem is 0: none sent then) */
#endif
        if (o->a == 0)
            continue;
        s = (u8)((daObjSwitch_c *)o->a)->m_state;
#if WPW_SW_TIMED
        o->act = (u8)(o->st != COOP_WPW_SW_IDLE || s != COOP_WPW_SW_IDLE);
#endif
        if (o->st == COOP_WPW_SW_IDLE && s != COOP_WPW_SW_IDLE) { /* pressed by our player */
            o->by = COOP_AID_NONE;
            o->st = s;
            WPW_L(sw_send)(o, 0);
        }
        o->st = s;
    }
#endif
    cur = WPW_L(bits)();
    diff = (u16)(cur ^ WPW_L(b).eSeen);
    if (diff == 0)
        return;
#if !WPW_SW_TIMED
    WPW_VF(eF); /* (only one-way bits here: only their setting goes) */
    WPW_L(b).eSeen = cur;
    if (s_wpw.on && (diff & cur))
        coop_wpw_echg((u16)(diff & cur), 0, 1);
#else
    {
        int b;
        for (b = 0; b < 16; b++) {
#if WPW_SW_TIMED
            const struct CoopWpwObj *sw;
#endif
            if (!((diff >> b) & 1))
                continue;
            if ((WPW_L(b).eMono >> b) & 1) {
                if ((cur >> b) & 1)
                    set |= (u16)(1u << b); /* (one way: only its setting goes) */
                continue;
            }
#if WPW_SW_TIMED
            sw = WPW_L(switch_of)(b);
            if (sw != 0 && sw->a != 0 && !sw->act) { /* (not its switch's doing: set back) */
                if ((WPW_L(b).eSeen >> b) & 1)
                    Event::set_bit((u32)b);
                else
                    Event::clear_bit((u32)b);
                cur ^= (u16)(1u << b);
                continue;
            }
            if (sw != 0 && sw->by < 4 && sw->by != me)
                continue; /* (a copy of another's press: its presser sends) */
#endif
            if ((cur >> b) & 1)
                set |= (u16)(1u << b);
            else
                clr |= (u16)(1u << b);
        }
    }
    if (cur != WPW_L(b).eSeen)
        WPW_VF(eF);
    WPW_L(b).eSeen = cur;
    if (s_wpw.on && (set | clr))
        coop_wpw_echg(set, clr, 1);
#endif
}
#if WPW_SW_TIMED
/* the authority's switch bits, once it is known */
static void WPW_L(take)(void) {
    u8 au;
    if (WPW_L(b).eAdopt || !coop_world_auth_final() || coop_world_am_authority())
        return;
    au = coop_world_authority();
    if (au < 4 && ((WPW_L(b).eGotOk >> au) & 1)) {
        u16 m = (u16)(WPW_L(b).eMask & ~WPW_L(b).eMono), v = (u16)(WPW_L(b).eGot[au] & m);
        WPW_L(bits_set)(v, (u16)(m & ~v));
        WPW_L(b).eAdopt = 1;
        WPW_ST(9);
    }
}
#endif
/* our COOP_WEV_LEVEL keys (CoopLvPkg.level_in): 1, ours */
static int WPW_L(blevel_in)(const CoopWorldEv *e) {
#if WPW_SW_TIMED || WPW_MONO
    u8 from = (u8)(e->from & 3);
#endif
#if WPW_SW_TIMED
    if (e->arg[0] == COOP_WPW_EFULL) {
        WPW_ST(3);
        WPW_L(b).eGot[from] = (u16)coop_w_get16(e->arg + 1);
        WPW_L(b).eGotOk |= (u8)(1u << from);
        WPW_L(take)();
        return 1;
    }
#endif
    if (e->arg[0] == COOP_WPW_ECHG) {
        u16 set = (u16)coop_w_get16(e->arg + 1);
#if WPW_SW_TIMED
        u16 clr = (u16)coop_w_get16(e->arg + 3);
#endif
        WPW_ST(3);
        set &= (u16)(WPW_L(b).eMask | WPW_L(b).eMono);
        set &= (u16)~WPW_L(b).eSeen;
#if WPW_SW_TIMED
        clr &= (u16)(WPW_L(b).eMask & ~WPW_L(b).eMono); /* (a one-way bit is never cleared from elsewhere) */
        clr &= WPW_L(b).eSeen;
#endif
#if WPW_MONO
        if (e->arg[5] && ((set >> COOP_WPW_MONO_BIT) & 1))
            WPW_L(b).now = (u8)(from | 0x80); /* (just now elsewhere: the level's part, as there) */
#endif
#if WPW_SW_TIMED
        WPW_L(bits_set)(set, clr);
#else
        WPW_L(bits_set)(set);
#endif
#if WPW_SW && !WPW_SW_EV
        { /* (no switch events: a switch whose bit came in pressed here, if at rest; out of its area the game
             keeps it at rest, its bit as set, as for a player gone out of it) */
            int k;
            for (k = 0; k < WPW_L(b).n; k++) {
                daObjSwitch_c *s = (daObjSwitch_c *)WPW_L(b).o[k].a;
                if (s != 0 && ((set >> WPW_L(b).o[k].bit) & 1) && s->m_state == COOP_WPW_SW_IDLE) {
                    s->set_state(COOP_WPW_SW_PRESSED);
                    WPW_ST(11);
                }
            }
        }
#endif
        WPW_ST(9);
        return 1;
    }
    return 0;
}
/* each frame (the level's CoopLvPkg.frame, first): s_wpw.arr, what the resident part saw this frame */
static void WPW_L(bframe)(void) {
    u8 arr = s_wpw.arr;
    if (WPW_L(b).gen != s_wpw.gen) { /* (this level's start: its BSS from 0, or a level again in the same overlay) */
        MI_CpuClear8(&WPW_L(b), sizeof(WPW_L(b)));
        WPW_L(b).gen = s_wpw.gen;
#if WPW_MONO
        WPW_L(b).eMono = (u16)(1u << COOP_WPW_MONO_BIT);
#endif
        WPW_L(b).eSeen = WPW_L(bits)();
    }
#if WPW_SW
    WPW_L(scan)();
#if COOP_DEBUG
    if ((g_coop_wpw_test & 0xff) == 1) { /* (lab: the switch of Event bit n pressed by our player) */
        int k, n = (int)((g_coop_wpw_test >> 8) & 0xff);
        g_coop_wpw_test = 0;
        for (k = 0; k < WPW_L(b).n; k++) {
            daObjSwitch_c *s = (daObjSwitch_c *)WPW_L(b).o[k].a;
            if (s != 0 && !s->should_be_killed && WPW_L(b).o[k].bit == n && s->m_state == COOP_WPW_SW_IDLE)
                s->set_state(COOP_WPW_SW_PRESSED);
        }
    }
#endif
#endif
    WPW_L(watch)();
#if WPW_SW_TIMED
    if (arr & COOP_WPW_A_BEGIN) /* (a session begins: the authority's bits to take) */
        WPW_L(b).eAdopt = WPW_L(b).eGotOk = 0;
#endif
    if (arr & COOP_WPW_A_MONO) { /* (a member new to us: our one-way bits) */
        u16 v = (u16)(WPW_L(b).eSeen & WPW_L(b).eMono);
        if (v != 0)
            coop_wpw_echg(v, 0, 0);
    }
#if WPW_SW && WPW_SW_EV
    if (arr & COOP_WPW_A_BURST) { /* (the authority's, at an arrival: its ending switch bits, its switches not idle) */
        int k;
#if WPW_SW_TIMED
        u16 m = (u16)(WPW_L(b).eMask & ~WPW_L(b).eMono);
        if (m != 0) {
            u8 d[4];
            coop_w_put16(d, WPW_L(b).eSeen & m);
            coop_w_put16(d + 2, m);
            coop_wpw_post(COOP_WID_NONE, COOP_WPW_EFULL, d, 4);
        }
#endif
        for (k = 0; k < WPW_L(b).n; k++)
            if (WPW_L(b).o[k].a != 0 && ((daObjSwitch_c *)WPW_L(b).o[k].a)->m_state != COOP_WPW_SW_IDLE)
                WPW_L(sw_send)(&WPW_L(b).o[k], 1);
    }
#endif
#if WPW_SW_TIMED
    if (coop_wpw_am_auth())
        WPW_L(b).eAdopt = 1;
    WPW_L(take)();
#endif
    s_wpw.ev = (u16)(WPW_L(b).eMask | WPW_L(b).eMono); /* (coop_world_pkg_evbits: a meeting leaves them) */
#if COOP_DEBUG
    {
        CoopWpwView *v = &g_coop_wpw_view;
        v->bits = WPW_L(b).eSeen;
        v->mask = s_wpw.ev;
#if WPW_SW
        {
            int k;
            v->n = WPW_L(b).n;
            for (k = 0; k < 4; k++)
                v->sw[k] = k < WPW_L(b).n && WPW_L(b).o[k].a != 0 ? (u8)((daObjSwitch_c *)WPW_L(b).o[k].a)->m_state : 0;
        }
#endif
    }
#endif
}
#ifdef WPW_SW_EV_DEF
#undef WPW_SW_EV
#undef WPW_SW_EV_DEF
#endif
