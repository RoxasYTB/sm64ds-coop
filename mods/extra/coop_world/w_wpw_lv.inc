/* coop_world/w_wpw_lv.inc (w_wpw.inc's): one level's shared Event bits and, with WPW_SW, its purple
   switches (HANSWITCH), in that level's section: included once a level, its code there each time
   (CORE-API.md §10: a package of several levels, here one CoopLvPkg a level; lots/wpw.md: measured
   against the resident one). Before it:
   - WPL(x): this level's name for x (coop_lvNN_##x);
   - WPW_SW: 1, the level has switches; WPW_SW_N: how many (lots/wpw.md, a sweep of every star);
   - WPW_SW_TIMED: 1, one of them ends (a timed or a hold switch: its presser's timer rules its bit's
     end, the authority's bits at an arrival); 0, permanent ones only (star_switch.cpp's type 0: once
     pressed its bit stays, so it goes one way, as bit 0xe: every member's at an arrival);
   - WPW_SW_EV: with permanent switches only (WPW_SW_TIMED 0), 0: no switch events, their bits alone go (ECHG)
     and a switch whose bit comes in is pressed (BoB, HMC: the level data's param, & 3 == 0); 1 (the default):
     a switch's state goes too (COOP_WPW_SW, its class);
   - WPW_MONO: 1, Event bit 0xe, one way (THI's islands, SSL's pyramid).
   It gives WPL(b), its state, and WPL(bcls), WPL(bframe), WPL(blevel_in) for the level's CoopLvPkg (its
   frame: WPL(bframe), the level's own part, then coop_wpw_flush). The resident part (w_wpw.inc): the
   session (s_wr.arr), our events out, the level's bits for a meeting (s_wr.ev). */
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
    u8 gen;                  /* the level start it is for (s_wr.gen) */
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
} WPL(b);

/* (Event::get_bit, set_bit, clear_bit: s_event_flags' bit, nothing else; read and written here at once) */
static u16 WPL(bits)(void) { return (u16)((u32)s_event_flags & (u32)(WPL(b).eMask | WPL(b).eMono)); }
#if WPW_SW_TIMED
static void WPL(bits_set)(u16 set, u16 clr) {
    s_event_flags = (s32)(((u32)s_event_flags & ~(u32)clr) | set); /* (a bit in both: set, as Event:: did) */
    WPL(b).eSeen = (u16)((WPL(b).eSeen | set) & ~clr);
    WVF(eF);
}
#else
static void WPL(bits_set)(u16 set) { /* (one-way bits only: never cleared from elsewhere) */
    s_event_flags |= (s32)set;
    WPL(b).eSeen |= set;
    WVF(eF);
}
#endif

#if WPW_SW
#if WPW_SW_EV
static void WPL(sw_send)(const struct CoopWpwObj *o, int asState) {
    const daObjSwitch_c *s = (const daObjSwitch_c *)o->a;
    u8 d[4];
    if (s == 0)
        return;
    d[0] = (u8)s->m_state;
    coop_w_put16(d + 1, s->m_timer);
    d[3] = (u8)(asState != 0);
    coop_wpw_post(o->wid, COOP_WPW_SW, d, 4);
    WST(10);
}
#endif
static void WPL(scan)(void) { /* the level's switches this frame */
    u32 nw;
    int k;
    if (s_wr.F > 90 && !WPL(b).any && (s_wr.F & 31) != 0)
        return; /* (none yet: looked at now and then) */
    nw = coop_wpw_find(WPL(b).o, &WPL(b).n, WPW_SW_N, s_wpw_swprof, 1);
    for (k = 0; k < WPL(b).n; k++)
        if ((nw >> k) & 1) {
            struct CoopWpwObj *o = &WPL(b).o[k];
            u16 m;
            o->bit = ((daObjSwitch_c *)o->a)->m_event_bit & 15;
            o->st = (u8)((daObjSwitch_c *)o->a)->m_state;
            m = (u16)(1u << o->bit);
#if WPW_SW_TIMED
            WPL(b).eMask |= m;
            if (Event::get_bit(o->bit) != 0) /* (its bit as it is now: not a change) */
                WPL(b).eSeen |= m;
            else
                WPL(b).eSeen &= (u16)~m;
#else
            WPL(b).eMono |= m; /* (a permanent switch: its bit one way; set already, it goes once more: no matter) */
#endif
            WPL(b).any = 1;
        }
}
#if WPW_SW_EV
/* a switch's press (CoopWorldClass.event, HANSWITCH: a is the object of the wid, alive here) */
static void WPL(swev)(dActor_c *a, const CoopWorldEv *e) {
    struct CoopWpwObj *o = coop_wpw_obj_in(WPL(b).o, WPL(b).n, coop_world_wid(a));
    daObjSwitch_c *s = (daObjSwitch_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WPW_SW || o == 0)
        return;
    WST(3);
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
        WST(11);
    }
    o->st = (u8)s->m_state;
}
static CoopWorldClass WPL(swc) = {PROFILE_HANSWITCH, 0, 0, 0, 0, WPL(swev), 0};
static const CoopWorldClass *WPL(bcls)(u16 profile) { return profile == PROFILE_HANSWITCH ? &WPL(swc) : 0; }
#endif
#endif

#if WPW_SW_TIMED
static struct CoopWpwObj *WPL(switch_of)(int bit) {
    int k;
    for (k = 0; k < WPL(b).n; k++)
        if (WPL(b).o[k].bit == bit)
            return &WPL(b).o[k];
    return 0;
}
#endif
/* what changed here since the last frame (not by an event of ours): out */
static void WPL(watch)(void) {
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
    for (k = 0; k < WPL(b).n; k++) {
        struct CoopWpwObj *o = &WPL(b).o[k];
        u8 s;
        if (o->a == 0)
            continue;
        s = (u8)((daObjSwitch_c *)o->a)->m_state;
#if WPW_SW_TIMED
        o->act = (u8)(o->st != COOP_WPW_SW_IDLE || s != COOP_WPW_SW_IDLE);
#endif
        if (o->st == COOP_WPW_SW_IDLE && s != COOP_WPW_SW_IDLE) { /* pressed by our player */
            o->by = COOP_AID_NONE;
            o->st = s;
            WPL(sw_send)(o, 0);
        }
        o->st = s;
    }
#endif
    cur = WPL(bits)();
    diff = (u16)(cur ^ WPL(b).eSeen);
    if (diff == 0)
        return;
#if !WPW_SW_TIMED
    WVF(eF); /* (only one-way bits here: only their setting goes) */
    WPL(b).eSeen = cur;
    if (s_wr.on && (diff & cur))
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
            if ((WPL(b).eMono >> b) & 1) {
                if ((cur >> b) & 1)
                    set |= (u16)(1u << b); /* (one way: only its setting goes) */
                continue;
            }
#if WPW_SW_TIMED
            sw = WPL(switch_of)(b);
            if (sw != 0 && sw->a != 0 && !sw->act) { /* (not its switch's doing: set back) */
                if ((WPL(b).eSeen >> b) & 1)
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
    if (cur != WPL(b).eSeen)
        WVF(eF);
    WPL(b).eSeen = cur;
    if (s_wr.on && (set | clr))
        coop_wpw_echg(set, clr, 1);
#endif
}
#if WPW_SW_TIMED
/* the authority's switch bits, once it is known */
static void WPL(take)(void) {
    u8 au;
    if (WPL(b).eAdopt || !coop_wpw_known() || coop_world_am_authority())
        return;
    au = coop_world_authority();
    if (au < 4 && ((WPL(b).eGotOk >> au) & 1)) {
        u16 m = (u16)(WPL(b).eMask & ~WPL(b).eMono), v = (u16)(WPL(b).eGot[au] & m);
        WPL(bits_set)(v, (u16)(m & ~v));
        WPL(b).eAdopt = 1;
        WST(9);
    }
}
#endif
/* our COOP_WEV_LEVEL keys (CoopLvPkg.level_in): 1, ours */
static int WPL(blevel_in)(const CoopWorldEv *e) {
#if WPW_SW_TIMED || WPW_MONO
    u8 from = (u8)(e->from & 3);
#endif
#if WPW_SW_TIMED
    if (e->arg[0] == COOP_WPW_EFULL) {
        WST(3);
        WPL(b).eGot[from] = (u16)coop_w_get16(e->arg + 1);
        WPL(b).eGotOk |= (u8)(1u << from);
        WPL(take)();
        return 1;
    }
#endif
    if (e->arg[0] == COOP_WPW_ECHG) {
        u16 set = (u16)coop_w_get16(e->arg + 1);
#if WPW_SW_TIMED
        u16 clr = (u16)coop_w_get16(e->arg + 3);
#endif
        WST(3);
        set &= (u16)(WPL(b).eMask | WPL(b).eMono);
        set &= (u16)~WPL(b).eSeen;
#if WPW_SW_TIMED
        clr &= (u16)(WPL(b).eMask & ~WPL(b).eMono); /* (a one-way bit is never cleared from elsewhere) */
        clr &= WPL(b).eSeen;
#endif
#if WPW_MONO
        if (e->arg[5] && ((set >> COOP_WPW_MONO_BIT) & 1))
            WPL(b).now = (u8)(from | 0x80); /* (just now elsewhere: the level's part, as there) */
#endif
#if WPW_SW_TIMED
        WPL(bits_set)(set, clr);
#else
        WPL(bits_set)(set);
#endif
#if WPW_SW && !WPW_SW_EV
        { /* (no switch events: a switch whose bit came in pressed here, if at rest; out of its area the game
             keeps it at rest, its bit as set, as for a player gone out of it) */
            int k;
            for (k = 0; k < WPL(b).n; k++) {
                daObjSwitch_c *s = (daObjSwitch_c *)WPL(b).o[k].a;
                if (s != 0 && ((set >> WPL(b).o[k].bit) & 1) && s->m_state == COOP_WPW_SW_IDLE) {
                    s->set_state(COOP_WPW_SW_PRESSED);
                    WST(11);
                }
            }
        }
#endif
        WST(9);
        return 1;
    }
    return 0;
}
/* each frame (the level's CoopLvPkg.frame, first): s_wr.arr, what the resident part saw this frame */
static void WPL(bframe)(void) {
    u8 arr = s_wr.arr;
    if (WPL(b).gen != s_wr.gen) { /* (this level's start: its BSS from 0, or a level again in the same overlay) */
        MI_CpuClear8(&WPL(b), sizeof(WPL(b)));
        WPL(b).gen = s_wr.gen;
#if WPW_MONO
        WPL(b).eMono = (u16)(1u << COOP_WPW_MONO_BIT);
#endif
        WPL(b).eSeen = WPL(bits)();
    }
#if WPW_SW
    WPL(scan)();
#if COOP_DEBUG
    if ((g_coop_wpw_test & 0xff) == 1) { /* (lab: the switch of Event bit n pressed by our player) */
        int k, n = (int)((g_coop_wpw_test >> 8) & 0xff);
        g_coop_wpw_test = 0;
        for (k = 0; k < WPL(b).n; k++) {
            daObjSwitch_c *s = (daObjSwitch_c *)WPL(b).o[k].a;
            if (s != 0 && !s->should_be_killed && WPL(b).o[k].bit == n && s->m_state == COOP_WPW_SW_IDLE)
                s->set_state(COOP_WPW_SW_PRESSED);
        }
    }
#endif
#endif
    WPL(watch)();
#if WPW_SW_TIMED
    if (arr & COOP_WPA_BEGIN) /* (a session begins: the authority's bits to take) */
        WPL(b).eAdopt = WPL(b).eGotOk = 0;
#endif
    if (arr & COOP_WPA_MONO) { /* (a member new to us: our one-way bits) */
        u16 v = (u16)(WPL(b).eSeen & WPL(b).eMono);
        if (v != 0)
            coop_wpw_echg(v, 0, 0);
    }
#if WPW_SW && WPW_SW_EV
    if (arr & COOP_WPA_BURST) { /* (the authority's, at an arrival: its ending switch bits, its switches not idle) */
        int k;
#if WPW_SW_TIMED
        u16 m = (u16)(WPL(b).eMask & ~WPL(b).eMono);
        if (m != 0) {
            u8 d[4];
            coop_w_put16(d, WPL(b).eSeen & m);
            coop_w_put16(d + 2, m);
            coop_wpw_post(COOP_WID_NONE, COOP_WPW_EFULL, d, 4);
        }
#endif
        for (k = 0; k < WPL(b).n; k++)
            if (WPL(b).o[k].a != 0 && ((daObjSwitch_c *)WPL(b).o[k].a)->m_state != COOP_WPW_SW_IDLE)
                WPL(sw_send)(&WPL(b).o[k], 1);
    }
#endif
#if WPW_SW_TIMED
    if (coop_wpw_am_auth())
        WPL(b).eAdopt = 1;
    WPL(take)();
#endif
    s_wr.ev = (u16)(WPL(b).eMask | WPL(b).eMono); /* (coop_world_pkg_evbits: a meeting leaves them) */
#if COOP_DEBUG
    {
        CoopWpwView *v = &g_coop_wpw_view;
        v->bits = WPL(b).eSeen;
        v->mask = s_wr.ev;
#if WPW_SW
        {
            int k;
            v->n = WPL(b).n;
            for (k = 0; k < 4; k++)
                v->sw[k] = k < WPL(b).n && WPL(b).o[k].a != 0 ? (u8)((daObjSwitch_c *)WPL(b).o[k].a)->m_state : 0;
        }
#endif
    }
#endif
}
#ifdef WPW_SW_EV_DEF
#undef WPW_SW_EV
#undef WPW_SW_EV_DEF
#endif
