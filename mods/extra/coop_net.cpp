/* sm64ds-coop: the link quality icon during play (the VS lobby's antenna
   and bars), where the lobby has it: top screen, bottom left (x 0..15,
   y 176..191, session_draw_link_icon's 8,184). A mods/extra file (no retail slot).
   No other top-screen sprite there in play (the HUD's are all at y < 48,
   the health meter centred; the bouncing arrows: level clear, pause).
   Tiles: engine A's OBJ bank (G, 16 KB) is full (cmn icon 0..0xff, cee 14
   0x100..0x1ff), so one 2x2 slot is borrowed: tiles 0x1d6 0x1d7 0x1f6
   0x1f7, a piece of g_lc_congratulations (the five languages': 0x1d0..0x1de
   in each), drawn by dScStage_c::lc_render only while g_level_clear_screen_active
   (level clear) is set. No other sprite of a level, the castle or its
   courtyards uses them (every template in the ROM checked: the others are
   VS, the touch screen, the star select, minigames, the lobby). Only the
   shown level's tiles are in it, written when the level changes (128
   bytes); the sheet's own are kept and put back at a level clear (the
   icon off first), or found back when the sheet is loaded again.
   Graphics: the download-play scene's copy of the lobby icons (arm9
   s_multiboot_obj_tiles_lz, LZ, OBJ tiles 0x94..), recoloured once into rows the
   game leaves alone in play: 8 (cee 10's, the same in every language:
   0 and 1 bar, red/orange, cream unlit bars) and 9 (c2d 15's: 2 and 3
   bars, green, pale green unlit). No palette is touched.
   Level (0-3 bars), what the player feels first:
     - holds: vblanks this console's frames lost waiting for the other's
       input (a frame that held and took more than 2 vblanks), per window;
     - the longest silence between two of the other's packets (vblanks,
       ~1-2 normal: a frame's packet and its resend);
     - frames with no packet of the other's at all;
     - the radio's link level (WM_GetLinkLevel, RSSI: the lobby's), the
       window's best sample.
   The first three only in a running session, on frames that judge the
   link (not at its start, in a pause, in the world transfer). A window is
   32 frames; the bars drop at once (within the window, from the lockstep
   counters), rise one at a time after two better windows. Link lost (no
   packet for ~8 s, or the radio gone and 1.5 s silent): the empty icon
   blinks. While a hold freezes the picture, the icon on screen turns
   empty (0.13 s), then blinks (0.5 s): the frozen OAM entry is patched.
   Log 121 on a change: state*100+wm*10+bars, held vblanks, gap*1000+misses. */
#include "base_types.h"
#include "coop.h"
#include "coop_rt.h"
#include "engine/render/sprite_oam.h"
#include "engine/render/sprite_attributes.h"
#include "engine/heap/memory_api.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_irq_vblank.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/wm/wm_types.h"
#include "nitro/wm/wm_functions.h"
#include "game/scene/download_play_scene.h"
extern dScMB_c::graphCallback_c s_mb_graph_callback; /* (d_s_mb.cpp) */
extern "C" {
extern OamEntry *g_link_icon_oam_table[]; /* the lobby's link icons, 0-3 bars (session_draw_link_icon) */
extern int g_session_state;        /* the retail session state (0 in co-op) */
extern u8 s_multiboot_obj_tiles_lz[];  /* dScMB_c's link icons: LZ, 0x540 bytes from OBJ tile 0x94 */
extern void *g_mb_segment_buffer; /* the link runtime */
extern u8 g_level_clear_screen_active;    /* the level clear (lc_render draws its message) */
void decompress_lz16(void *src, void *dst);
}

#define NET_T0 0x1d6 /* the slot: main OBJ tiles NET_T0, +1 and +32, +33 */
#define NET_X 8
#define NET_Y 184
#define NET_WIN 32   /* frames a window */
#define NET_OAM ((volatile u16 *)0x07000000)
#define NET_POWCNT1 (*(volatile u16 *)0x04000304) /* bit 15: engine A on the top screen */

/* the blob's tile for each level (0x94 + n: 0, 1, 2 and 3 bars) */
static const u8 sNetSrc[4] = {0, 2, 4, 8};
static const u8 sNetPal[4] = {8, 8, 9, 9};
/* VS palette 5 -> row 8 / 9: f black, 5 white, 6 unlit bar (cream / pale
   green), 4 red, 1 orange, b green (the frame) */
static const u8 sNetMap8[16] = {0, 3, 0, 0, 6, 11, 12, 0, 0, 0, 0, 0, 0, 0, 0, 1};
static const u8 sNetMap9[16] = {0, 0, 0, 0, 0, 2, 15, 0, 0, 0, 0, 13, 0, 0, 0, 1};
static u16 sNetPx[4][64];  /* each level's four tiles (TL TR BL BR), recoloured */
static u16 sNetOrig[64];   /* the sheet's own, while ours are in */
static u8 sNetOk;
static OamEntry sNetOam = {248, 16888, 0, 65535}; /* 16x16 at -8,-8 (the lobby's) */

static volatile u16 sNetRxN;  /* the other's packets since the last frame (wireless interrupt) */
static volatile u8 sNetRxGap; /* ...the longest gap between two (vblanks) */
static volatile u32 sNetRxVb; /* ...the vblank of the last one */
static struct {
    u32 vb;          /* vblank count at the last frame */
    u16 lost;        /* this window: vblanks lost in holds */
    u8 gap, miss;    /* ...longest silence, frames with no packet */
    u8 f, n;         /* ...frames judged, frames */
    u8 wm;           /* ...best radio level */
    u16 hold;        /* the last step: vblanks its hold took (from the step's start) */
    u8 held, count;  /* ...whether it held, whether it judges (Coop_NetHeld) */
    u8 shown;        /* the bars shown */
    u8 up;           /* windows in a row better than that */
    u8 state;        /* 0 hidden (solo, no link), 1 shown, 2 lost (blinks) */
    s8 slot;         /* the level whose tiles are in the slot, -1 the sheet's own */
    s16 oam;         /* the main OAM entry of the frame on screen, -1 none */
    s16 oamNow;      /* ...of the frame being drawn */
} sNet = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, -1, -1, -1};

/* the other's packet (Coop_OnPortRecvX, wireless interrupt) */
extern "C" void Coop_NetRx(void) {
    u32 v = OS_GetVBlankCount(), g = v - sNetRxVb;
    sNetRxVb = v;
    if (g > sNetRxGap)
        sNetRxGap = (u8)(g > 255 ? 255 : g);
    sNetRxN++;
}

/* the end of a session step's hold (Coop_NsStep); count: a frame that
   judges the link */
extern "C" void Coop_NetHeld(int held, int count) {
    sNet.held = (u8)held;
    sNet.count = (u8)count;
    sNet.hold = held ? (u16)(OS_GetVBlankCount() - sNet.vb) : 0;
}

static void Coop_NetWin(void) {
    sNet.lost = 0;
    sNet.gap = sNet.miss = sNet.f = sNet.n = sNet.wm = 0;
}
/* the bars the window's counters allow; end: its radio level too */
static int Coop_NetRaw(int end) {
    int r = 3, k;
    if (end)
        r = sNet.wm >= 2 ? 3 : sNet.wm + 1;
    if (sNet.f != 0) {
        k = sNet.lost <= 2 ? 3 : sNet.lost <= 6 ? 2 : sNet.lost <= 15 ? 1 : 0;
        if (k < r)
            r = k;
        k = sNet.gap <= 4 ? 3 : sNet.gap <= 8 ? 2 : sNet.gap <= 20 ? 1 : 0;
        if (k < r)
            r = k;
        k = sNet.miss <= 3 ? 3 : sNet.miss <= 8 ? 2 : 1;
        if (k < r)
            r = k;
    }
    return r;
}
static void Coop_NetSet(int state, int shown) {
    if (state == sNet.state && shown == sNet.shown)
        return;
    sNet.state = (u8)state;
    sNet.shown = (u8)shown;
    Coop_Log(121, state * 100 + sNet.wm * 10 + shown, sNet.lost, sNet.gap * 1000 + sNet.miss);
}

static void Coop_NetGive(void);

/* each frame's link step (Coop_NsStep's start): the last frame's counts */
extern "C" void Coop_NetFrame(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    u32 v = OS_GetVBlankCount(), dv = v - sNet.vb, rx, gap, quiet;
    int held = sNet.held, count = sNet.count, hold = sNet.hold, r;
    OSIntrMode e;
    sNet.vb = v;
    sNet.held = sNet.count = 0;
    sNet.oam = sNet.oamNow; /* (the last frame's OAM is the one shown) */
    sNet.oamNow = -1;
    if (g_level_clear_screen_active != 0)
        Coop_NetGive(); /* (also if its frame drew no map) */
    e = OS_DisableInterrupts();
    rx = sNetRxN;
    gap = sNetRxGap;
    quiet = v - sNetRxVb;
    sNetRxN = 0;
    sNetRxGap = 0;
    OS_RestoreInterrupts(e);
    if (quiet > gap)
        gap = quiet; /* (still silent) */
    if (rt == 0 || !rt->active || rt->solo) {
        Coop_NetWin();
        sNet.up = 0;
        Coop_NetSet(0, 3);
        return;
    }
    if (!Coop_PeerLinked() || (quiet >= 90 && WM_GetLinkLevel() == WM_LINK_LEVEL_0)) {
        Coop_NetWin();
        sNet.up = 0;
        Coop_NetSet(2, 0);
        return;
    }
    /* (a frame longer than its hold explains: a load, our own stall, not judged) */
    if (count && dv <= (u32)hold + 4 && dv < 600) {
        sNet.f++;
        if (held && dv > 2)
            sNet.lost = (u16)(sNet.lost + dv - 2);
        if (rx == 0 && dv >= 2 && sNet.miss < 255) /* (not a 1-vblank catch-up frame) */
            sNet.miss++;
        if (gap > sNet.gap)
            sNet.gap = (u8)(gap > 255 ? 255 : gap);
    }
    if ((sNet.n & 7) == 0) {
        u8 wm = (u8)WM_GetLinkLevel();
        if (wm > sNet.wm)
            sNet.wm = wm;
    }
    if (sNet.state != 1) { /* (back: from what the radio says, at once) */
        sNet.up = 0;
        Coop_NetSet(1, Coop_NetRaw(1));
    }
    r = Coop_NetRaw(0);
    if (r < sNet.shown) { /* worse: at once */
        sNet.up = 0;
        Coop_NetSet(1, r);
    }
    if (++sNet.n < NET_WIN)
        return;
    r = Coop_NetRaw(1);
    if (r < sNet.shown) {
        sNet.up = 0;
        Coop_NetSet(1, r);
    } else if (r > sNet.shown) {
        if (++sNet.up >= 2) { /* better: a bar per two windows */
            sNet.up = 0;
            Coop_NetSet(1, sNet.shown + 1);
        }
    } else
        sNet.up = 0;
    Coop_NetWin();
}

static volatile u16 *Coop_NetVram(int q) {
    return (volatile u16 *)(0x06400000 + (NET_T0 + (q & 1) + (q >> 1) * 32) * 32);
}
static int Coop_NetIs(const u16 *p) {
    int i;
    for (i = 0; i < 64; i++)
        if (Coop_NetVram(i >> 4)[i & 15] != p[i])
            return 0;
    return 1;
}
static void Coop_NetCopy(u16 *to, const u16 *from) { /* (one of them 0: VRAM) */
    int i;
    for (i = 0; i < 64; i++) {
        volatile u16 *v = Coop_NetVram(i >> 4) + (i & 15);
        if (to != 0)
            to[i] = *v;
        else
            *v = from[i];
    }
}
/* the frame on screen's entry, if still ours */
static volatile u16 *Coop_NetHw(void) {
    volatile u16 *o;
    if (sNet.oam < 0)
        return 0;
    o = NET_OAM + sNet.oam * 4;
    return (o[2] & 0x3ff) == NET_T0 ? o : 0;
}
/* ours in the slot (not when the sheet was loaded again over them) */
static int Coop_NetMine(void) {
    if (sNet.slot >= 0 && !Coop_NetIs(sNetPx[sNet.slot]))
        sNet.slot = -1;
    return sNet.slot >= 0;
}
/* level L's tiles in the slot; the frame on screen takes its palette at once */
static void Coop_NetShow(int L) {
    volatile u16 *o;
    if (!Coop_NetMine())
        Coop_NetCopy(sNetOrig, 0);
    else if (sNet.slot == L)
        return;
    if ((o = Coop_NetHw()) != 0)
        o[2] = (u16)(sNetPal[L] << 12 | NET_T0);
    Coop_NetCopy(0, sNetPx[L]);
    sNet.slot = (s8)L;
}
/* the sheet's own back (the icon on screen off first) */
static void Coop_NetGive(void) {
    volatile u16 *o;
    if (!Coop_NetMine())
        return;
    if ((o = Coop_NetHw()) != 0)
        o[0] |= 0x0200;
    Coop_NetCopy(0, sNetOrig);
    sNet.slot = -1;
}

/* each vblank of a hold (the picture stands still): the icon drawn last
   turns empty, then blinks. Not for the other's pause. */
extern "C" void Coop_NetHold(int waited, int paused) {
    volatile u16 *o;
    if (paused || waited < 8 || sNet.state != 1 || g_level_clear_screen_active != 0 || (o = Coop_NetHw()) == 0)
        return;
    Coop_NetShow(0);
    o[0] = (u16)((o[0] & ~0x0200) | (waited >= 30 && (waited & 8) ? 512 : 0)); /* (bit 9: off) */
}

/* the four icons, recoloured (once: the HUD's init_resources, co-op; the
   sheet is in again: the slot is its own) */
extern "C" void Coop_NetLoad(void) {
    u16 *s;
    int L, q, k, n;
    sNet.slot = -1;
    if (sNetOk)
        return;
    s = (u16 *)Memory::allocate(1344);
    if (s == 0)
        return;
    decompress_lz16(s_multiboot_obj_tiles_lz, s);
    for (L = 0; L < 4; L++) {
        const u8 *m = sNetPal[L] == 8 ? sNetMap8 : sNetMap9;
        for (q = 0; q < 4; q++) {
            const u16 *t = s + (sNetSrc[L] + (q & 1) + (q >> 1) * 32) * 16;
            for (k = 0; k < 16; k++) {
                u16 w = t[k], c = 0;
                for (n = 0; n < 16; n += 4)
                    c |= (u16)(m[(w >> n) & 15] << n);
                sNetPx[L][q * 16 + k] = c;
            }
        }
    }
    Memory::deallocate(s);
    sNetOk = 1;
}
/* with the minimap's sprites (Coop_MapPlayerIcon, every frame of play) */
extern "C" void Coop_NetDraw(void) {
    int L, ix;
    if (sNet.state == 0 || !sNetOk || g_level_clear_screen_active != 0) {
        Coop_NetGive(); /* (the level clear: its message) */
        return;
    }
    if ((NET_POWCNT1 & 0x8000) == 0)
        return; /* (engine A on the touch screen) */
    L = sNet.state == 2 ? 0 : sNet.shown;
    Coop_NetShow(L);
    if (sNet.state == 2 && (OS_GetVBlankCount() & 16))
        return; /* lost: blinks */
    sNetOam.attr2 = (u16)(sNetPal[L] << 12 | NET_T0);
    ix = g_oam::obj_count_main;
    g_oam::render(false, &sNetOam, NET_X, NET_Y, -1, -1, FX32_CONST(1), FX32_CONST(1), 0, -1);
    if (g_oam::obj_count_main > ix)
        sNet.oamNow = (s16)ix;
}

/* the lobby's icon (link_get_signal_level, co-op): in play the bars shown, else
   the radio's level while the other is there */
extern "C" int Coop_NetLevel(void) {
    if (!Coop_PeerLinked())
        return 0;
    if (sNet.state == 1 && OS_GetVBlankCount() - sNet.vb < 8)
        return sNet.shown;
    return (int)WM_GetLinkLevel();
}

/* The guest's "LOADING GAME DATA..." (dScMB_c): retail draws the lobby's
   icon there (session_draw_link_icon from its graph callback's slot 3, in the vblank
   interrupt, with the sheet's tiles 0x94.. and palette 5 that the scene
   loads), but only while g_session_state is set, which Coop_GuestWaitLink
   keeps at 0 (no Download Play session: its watchdog). Slot 3 is ours (the
   vptr of s_mb_graph_callback, a static object: ours until the next boot):
   the scene's, then the same icon at the same place, sent again (OAM::load).
   No session yet: the radio's level. (code, not a table) */
static u32 sNetMbVt[6]; /* its vtable (header + 4 slots) */
static u32 sNetMbGc3;   /* ...the scene's slot 3 */
static int Coop_NetMbGc3(void *self) {
    int r = ((int (*)(void *))sNetMbGc3)(self), L;
    if (Coop_IsActive() && g_session_state == 0) {
        L = (int)WM_GetLinkLevel();
        g_oam::render(false, g_link_icon_oam_table[L > 3 ? 3 : L], 8, 184, -1, -1, 4096, 4096, 0, -1);
        g_oam::Flush();
        g_oam::load();
    }
    return r;
}
/* each frame of the guest's wait (Coop_GuestWaitLink) */
extern "C" void Coop_VerSignal(void); /* (coop_native.cpp: a host of another version seen) */
extern "C" void Coop_NetMb(void) {
    u32 **o = (u32 **)(void *)&s_mb_graph_callback;
    int i;
    Coop_VerSignal();
    if (*o == &sNetMbVt[2])
        return;
    for (i = 0; i < 6; i++)
        sNetMbVt[i] = (*o)[i - 2];
    sNetMbGc3 = sNetMbVt[5];
    sNetMbVt[5] = (u32)&Coop_NetMbGc3;
    *o = &sNetMbVt[2]; /* (last: the vblank interrupt calls it) */
}
