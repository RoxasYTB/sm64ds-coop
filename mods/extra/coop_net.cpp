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
   A host never blinks: with no guest there (started alone, the last one
   gone) the icon is hidden, back with a guest's link.
   Log 121 on a change: state*100+wm*10+bars, held vblanks, gap*1000+misses. */
#include "base_types.h"
#include "coop.h"
#include "nitro/hw/memory_map.h"
#include "nitro/hw/io_registers.h"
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
#define NET_OAM ((volatile u16 *)HW_OAM)
#define NET_DISP_A_TOP 0x8000 /* REG_POWCNT1 bit 15 (GX_SetDispSelect's): engine A on the top screen */
#define NET_OAM_CHAR_NAME 0x3ff /* attr2: the character name */
#define NET_OAM_OFF 0x200 /* attr0 bit 9 (not affine): not drawn */

/* the blob's tile for each level (0x94 + n: 0, 1, 2 and 3 bars) */
static const u8 s_net_src[4] = {0, 2, 4, 8};
static const u8 s_net_palette[4] = {8, 8, 9, 9};
/* VS palette 5 -> row 8 / 9: f black, 5 white, 6 unlit bar (cream / pale
   green), 4 red, 1 orange, b green (the frame) */
static const u8 s_net_map_8[16] = {0, 3, 0, 0, 6, 11, 12, 0, 0, 0, 0, 0, 0, 0, 0, 1};
static const u8 s_net_map_9[16] = {0, 0, 0, 0, 0, 2, 15, 0, 0, 0, 0, 13, 0, 0, 0, 1};
static u16 s_net_px[4][64];  /* each level's four tiles (TL TR BL BR), recoloured */
static u16 s_net_original[64];   /* the sheet's own, while ours are in */
static u8 s_net_ok;
static OamEntry s_net_oam = {248, 16888, 0, 65535}; /* 16x16 at -8,-8 (the lobby's) */

static volatile u16 s_net_recv_n;  /* the other's packets since the last frame (wireless interrupt) */
static volatile u8 s_net_recv_gap; /* ...the longest gap between two (vblanks) */
static volatile u32 s_net_recv_vblank; /* ...the vblank of the last one */
static struct {
    u32 vb;          /* vblank count at the last frame */
    u16 lost;        /* this window: vblanks lost in holds */
    u8 gap, miss;    /* ...longest silence, frames with no packet */
    u8 f, n;         /* ...frames judged, frames */
    u8 wm;           /* ...best radio level */
    u16 hold;        /* the last step: vblanks its hold took (from the step's start) */
    u8 held, count;  /* ...whether it held, whether it judges (coop_net_held) */
    u8 shown;        /* the bars shown */
    u8 up;           /* windows in a row better than that */
    u8 state;        /* 0 hidden (solo, no link), 1 shown, 2 lost (blinks) */
    s8 slot;         /* the level whose tiles are in the slot, -1 the sheet's own */
    s16 oam;         /* the main OAM entry of the frame on screen, -1 none */
    s16 oamNow;      /* ...of the frame being drawn */
} s_net = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, -1, -1, -1};

/* the other's packet (coop_on_port_recv_x, wireless interrupt) */
extern "C" void coop_net_recv(void) {
    u32 v = OS_GetVBlankCount(), g = v - s_net_recv_vblank;
    s_net_recv_vblank = v;
    if (g > s_net_recv_gap)
        s_net_recv_gap = (u8)(g > 255 ? 255 : g);
    s_net_recv_n++;
}

/* the end of a session step's hold (coop_sync_step); count: a frame that
   judges the link */
extern "C" void coop_net_held(int held, int count) {
    s_net.held = (u8)held;
    s_net.count = (u8)count;
    s_net.hold = held ? (u16)(OS_GetVBlankCount() - s_net.vb) : 0;
}

static void coop_net_window(void) {
    s_net.lost = 0;
    s_net.gap = s_net.miss = s_net.f = s_net.n = s_net.wm = 0;
}
/* the bars the window's counters allow; end: its radio level too */
static int coop_net_raw(int end) {
    int r = 3, k;
    if (end)
        r = s_net.wm >= 2 ? 3 : s_net.wm + 1;
    if (s_net.f != 0) {
        k = s_net.lost <= 2 ? 3 : s_net.lost <= 6 ? 2 : s_net.lost <= 15 ? 1 : 0;
        if (k < r)
            r = k;
        k = s_net.gap <= 4 ? 3 : s_net.gap <= 8 ? 2 : s_net.gap <= 20 ? 1 : 0;
        if (k < r)
            r = k;
        k = s_net.miss <= 3 ? 3 : s_net.miss <= 8 ? 2 : 1;
        if (k < r)
            r = k;
    }
    return r;
}
static void coop_net_set(int state, int shown) {
    if (state == s_net.state && shown == s_net.shown)
        return;
    s_net.state = (u8)state;
    s_net.shown = (u8)shown;
    coop_log(121, state * 100 + s_net.wm * 10 + shown, s_net.lost, s_net.gap * 1000 + s_net.miss);
}

static void coop_net_give(void);

/* each frame's link step (coop_sync_step's start): the last frame's counts */
extern "C" void coop_net_frame(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    u32 v = OS_GetVBlankCount(), dv = v - s_net.vb, rx, gap, quiet;
    int held = s_net.held, count = s_net.count, hold = s_net.hold, r;
    OSIntrMode e;
    s_net.vb = v;
    s_net.held = s_net.count = 0;
    s_net.oam = s_net.oamNow; /* (the last frame's OAM is the one shown) */
    s_net.oamNow = -1;
    if (g_level_clear_screen_active != 0)
        coop_net_give(); /* (also if its frame drew no map) */
    e = OS_DisableInterrupts();
    rx = s_net_recv_n;
    gap = s_net_recv_gap;
    quiet = v - s_net_recv_vblank;
    s_net_recv_n = 0;
    s_net_recv_gap = 0;
    OS_RestoreInterrupts(e);
    if (quiet > gap)
        gap = quiet; /* (still silent) */
    if (rt == 0 || !rt->active || rt->solo) {
        coop_net_window();
        s_net.up = 0;
        coop_net_set(0, 3);
        return;
    }
    if (!coop_peer_linked() || (quiet >= 90 && WM_GetLinkLevel() == WM_LINK_LEVEL_0)) {
        coop_net_window();
        s_net.up = 0;
        coop_net_set(2 & (rt->isHost - 1), 0); /* (2 lost; a host alone: 0, hidden) */
        return;
    }
    /* (a frame longer than its hold explains: a load, our own stall, not judged) */
    if (count && dv <= (u32)hold + 4 && dv < 600) {
        s_net.f++;
        if (held && dv > 2)
            s_net.lost = (u16)(s_net.lost + dv - 2);
        if (rx == 0 && dv >= 2 && s_net.miss < 255) /* (not a 1-vblank catch-up frame) */
            s_net.miss++;
        if (gap > s_net.gap)
            s_net.gap = (u8)(gap > 255 ? 255 : gap);
    }
    if ((s_net.n & 7) == 0) {
        u8 wm = (u8)WM_GetLinkLevel();
        if (wm > s_net.wm)
            s_net.wm = wm;
    }
    if (s_net.state != 1) { /* (back: from what the radio says, at once) */
        s_net.up = 0;
        coop_net_set(1, coop_net_raw(1));
    }
    r = coop_net_raw(0);
    if (r < s_net.shown) { /* worse: at once */
        s_net.up = 0;
        coop_net_set(1, r);
    }
    if (++s_net.n < NET_WIN)
        return;
    r = coop_net_raw(1);
    if (r < s_net.shown) {
        s_net.up = 0;
        coop_net_set(1, r);
    } else if (r > s_net.shown) {
        if (++s_net.up >= 2) { /* better: a bar per two windows */
            s_net.up = 0;
            coop_net_set(1, s_net.shown + 1);
        }
    } else
        s_net.up = 0;
    coop_net_window();
}

static volatile u16 *coop_net_vram(int q) {
    return (volatile u16 *)(HW_OBJ_VRAM + (NET_T0 + (q & 1) + (q >> 1) * 32) * 32);
}
static int coop_net_is(const u16 *p) {
    int i;
    for (i = 0; i < 64; i++)
        if (coop_net_vram(i >> 4)[i & 15] != p[i])
            return 0;
    return 1;
}
static void coop_net_copy(u16 *to, const u16 *from) { /* (one of them 0: VRAM) */
    int i;
    for (i = 0; i < 64; i++) {
        volatile u16 *v = coop_net_vram(i >> 4) + (i & 15);
        if (to != 0)
            to[i] = *v;
        else
            *v = from[i];
    }
}
/* the frame on screen's entry, if still ours */
static volatile u16 *coop_net_hw(void) {
    volatile u16 *o;
    if (s_net.oam < 0)
        return 0;
    o = NET_OAM + s_net.oam * 4;
    return (o[2] & NET_OAM_CHAR_NAME) == NET_T0 ? o : 0;
}
/* ours in the slot (not when the sheet was loaded again over them) */
static int coop_net_mine(void) {
    if (s_net.slot >= 0 && !coop_net_is(s_net_px[s_net.slot]))
        s_net.slot = -1;
    return s_net.slot >= 0;
}
/* level L's tiles in the slot; the frame on screen takes its palette at once */
static void coop_net_show(int L) {
    volatile u16 *o;
    if (!coop_net_mine())
        coop_net_copy(s_net_original, 0);
    else if (s_net.slot == L)
        return;
    if ((o = coop_net_hw()) != 0)
        o[2] = (u16)(s_net_palette[L] << 12 | NET_T0);
    coop_net_copy(0, s_net_px[L]);
    s_net.slot = (s8)L;
}
/* the sheet's own back (the icon on screen off first) */
static void coop_net_give(void) {
    volatile u16 *o;
    if (!coop_net_mine())
        return;
    if ((o = coop_net_hw()) != 0)
        o[0] |= NET_OAM_OFF;
    coop_net_copy(0, s_net_original);
    s_net.slot = -1;
}

/* each vblank of a hold (the picture stands still): the icon drawn last
   turns empty, then blinks. Not for the other's pause. */
extern "C" void coop_net_hold(int waited, int paused) {
    volatile u16 *o;
    if (paused || waited < 8 || s_net.state != 1 || g_level_clear_screen_active != 0 || (o = coop_net_hw()) == 0)
        return;
    coop_net_show(0);
    o[0] = (u16)((o[0] & ~NET_OAM_OFF) | (waited >= 30 && (waited & 8) ? NET_OAM_OFF : 0));
}

/* the four icons, recoloured (once: the HUD's init_resources, co-op; the
   sheet is in again: the slot is its own) */
extern "C" void coop_net_load(void) {
    u16 *s;
    int L, q, k, n;
    s_net.slot = -1;
    if (s_net_ok)
        return;
    s = (u16 *)Memory::allocate(1344);
    if (s == 0)
        return;
    decompress_lz16(s_multiboot_obj_tiles_lz, s);
    for (L = 0; L < 4; L++) {
        const u8 *m = s_net_palette[L] == 8 ? s_net_map_8 : s_net_map_9;
        for (q = 0; q < 4; q++) {
            const u16 *t = s + (s_net_src[L] + (q & 1) + (q >> 1) * 32) * 16;
            for (k = 0; k < 16; k++) {
                u16 w = t[k], c = 0;
                for (n = 0; n < 16; n += 4)
                    c |= (u16)(m[(w >> n) & 15] << n);
                s_net_px[L][q * 16 + k] = c;
            }
        }
    }
    Memory::deallocate(s);
    s_net_ok = 1;
}
/* with the minimap's sprites (coop_map_player_icon, every frame of play) */
extern "C" void coop_net_draw(void) {
    int L, ix;
    if (s_net.state == 0 || !s_net_ok || g_level_clear_screen_active != 0 || coop_opening_running()) {
        coop_net_give(); /* (the level clear: its message; a new file's opening: retail's screen) */
        return;
    }
    if ((REG_POWCNT1 & NET_DISP_A_TOP) == 0)
        return; /* (engine A on the touch screen) */
    L = s_net.state == 2 ? 0 : s_net.shown;
    coop_net_show(L);
    if (s_net.state == 2 && (OS_GetVBlankCount() & 16))
        return; /* lost: blinks */
    s_net_oam.attr2 = (u16)(s_net_palette[L] << 12 | NET_T0);
    ix = g_oam::obj_count_main;
    g_oam::render(false, &s_net_oam, NET_X, NET_Y, -1, -1, FX32_CONST(1), FX32_CONST(1), 0, -1);
    if (g_oam::obj_count_main > ix)
        s_net.oamNow = (s16)ix;
}

/* the lobby's icon (link_get_signal_level, co-op): in play the bars shown, else
   the radio's level while the other is there */
extern "C" int coop_net_level(void) {
    if (!coop_peer_linked())
        return 0;
    if (s_net.state == 1 && OS_GetVBlankCount() - s_net.vb < 8)
        return s_net.shown;
    return (int)WM_GetLinkLevel();
}

/* The guest's "LOADING GAME DATA..." (dScMB_c): retail draws the lobby's
   icon there (session_draw_link_icon from its graph callback's slot 3, in the vblank
   interrupt, with the sheet's tiles 0x94.. and palette 5 that the scene
   loads), but only while g_session_state is set, which coop_guest_wait_link
   keeps at 0 (no Download Play session: its watchdog). Slot 3 is ours (the
   vptr of s_mb_graph_callback, a static object: ours until the next boot):
   the scene's, then the same icon at the same place, sent again (OAM::load).
   No session yet: the radio's level. (code, not a table) */
static u32 s_net_loading_scene_vt[6]; /* its vtable (header + 4 slots) */
static u32 s_net_loading_scene_gc_3;   /* ...the scene's slot 3 */
static int coop_net_loading_scene_gc_3(void *self) {
    int r = ((int (*)(void *))s_net_loading_scene_gc_3)(self), L;
    if (coop_is_active() && g_session_state == 0) {
        L = (int)WM_GetLinkLevel();
        g_oam::render(false, g_link_icon_oam_table[L > 3 ? 3 : L], 8, 184, -1, -1, 4096, 4096, 0, -1);
        g_oam::Flush();
        g_oam::load();
    }
    return r;
}
/* each frame of the guest's wait (coop_guest_wait_link) */
extern "C" void coop_ver_signal(void); /* (coop_native.cpp: a host of another version seen) */
extern "C" void coop_net_loading_scene(void) {
    u32 **o = (u32 **)(void *)&s_mb_graph_callback;
    int i;
    coop_ver_signal();
    if (*o == &s_net_loading_scene_vt[2])
        return;
    for (i = 0; i < 6; i++)
        s_net_loading_scene_vt[i] = (*o)[i - 2];
    s_net_loading_scene_gc_3 = s_net_loading_scene_vt[5];
    s_net_loading_scene_vt[5] = (u32)&coop_net_loading_scene_gc_3;
    *o = &s_net_loading_scene_vt[2]; /* (last: the vblank interrupt calls it) */
}
