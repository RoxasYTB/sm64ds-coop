/* sm64ds-coop: "FPS : NN" and "PING : NN" (ms) on the touch screen, under
   the lives counter, in co-op. A mods/extra file: no retail slot.

   FPS: the frames the game really showed (this function runs once per drawn
   frame, from the minimap's own icon, coop_map_player_icon; a second call in
   one vblank is not a frame), counted over each second of vblanks. Log 180's
   miss: the vblanks of that second lost, the frame not done when its wake was due
   (coop_pace_miss_take, the vblank hook: exact, whatever the frame does in
   between). (The time between two calls here is not the picture's: a
   frame's work moves within it.) Log 180 each second something was lost
   (every 8th else): fps lost call-gaps(3+ vblanks*1000+1-vblank) lost-gaps*10+longest.
   The emulator's own slowdown is not seen here (its vblanks slow down too):
   melonDS's FPS shows it. PING: the mean round trip of our input frames to the
   other consoles and back (coop_ping_take, coop_native.cpp), over the same
   second; "--" with no session running.

   The letters are the HUD digits' style (outline 1, a ramp 2..6 top to
   bottom, sub OBJ palette 1, 8x16), made here and put in tiles the VS icon
   sheet (sub OBJ tiles 0x100..0x1ff, 2D mapping) leaves blank and no sprite
   uses: rows 4-5, columns 20-27 (0x194.. and 0x1b4..). Nothing else (a
   "LAG" line's L and A in other tiles there spoilt the lives' icons; its
   count is log 180's). They are written again each frame shown (a scene
   loads the sheet again over them). */
#include "base_types.h"
#include "coop.h"
#include "nitro/gx/gx_2d_oam.h"
#include "engine/render/sprite_oam.h"
#include "engine/render/sprite_attributes.h"
#if COOP_STATS
#include "nitro/os/os_irq_vblank.h"
extern "C" int coop_ping_take(void);
extern "C" void coop_pace_watch(void);
extern "C" int coop_pace_miss_take(void);

#if COOP_STATS_DRAW /* (the letters: the drawn build only) */
#define COOP_ST_T0 0x194 /* the first glyph's top tile; its lower half + 32 */
enum { G_F, G_P, G_S, G_I, G_N, G_G, G_COLON, G_DASH, G_NUM };
#define COOP_ST_TILE(g) (COOP_ST_T0 + (g))
/* 6x12 masks, a row a byte (bit 5: x 1 .. bit 0: x 6; y 2..13 of the 8x16 cell) */
static const u8 kGlyph[G_NUM][12] = {
    {0x3f, 0x3f, 0x30, 0x30, 0x30, 0x3e, 0x3e, 0x30, 0x30, 0x30, 0x30, 0x30}, /* F */
    {0x3e, 0x3f, 0x33, 0x33, 0x33, 0x3f, 0x3e, 0x30, 0x30, 0x30, 0x30, 0x30}, /* P */
    {0x1f, 0x3f, 0x30, 0x30, 0x3e, 0x1f, 0x03, 0x03, 0x03, 0x03, 0x3f, 0x3e}, /* S */
    {0x3f, 0x3f, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x3f, 0x3f}, /* I */
    {0x33, 0x3b, 0x3b, 0x3f, 0x3f, 0x37, 0x37, 0x33, 0x33, 0x33, 0x33, 0x33}, /* N */
    {0x1f, 0x3f, 0x30, 0x30, 0x30, 0x37, 0x37, 0x33, 0x33, 0x33, 0x3f, 0x1e}, /* G */
    {0, 0, 0x0c, 0x0c, 0, 0, 0, 0, 0x0c, 0x0c, 0, 0}, /* : */
    {0, 0, 0, 0, 0, 0x3f, 0x3f, 0, 0, 0, 0, 0}, /* - */
};
static u16 s_stats_gl[G_NUM][32]; /* each glyph's two tiles, as VRAM holds them */
#endif
static u8 s_stats_ok;
static u32 s_stats_vblank, s_stats_frame, s_stats_last;
static u16 s_stats_late, s_stats_lost, s_stats_quick, s_stats_window; /* this second's late frames, vblanks they lost, 1-vblank ones */
static u8 s_stats_long;                              /* ...its longest frame (vblanks) */
static s16 s_stats_fps = -1, s_stats_ping = -1;
#if COOP_DEBUG
extern "C" s16 g_coop_lab_stats[4]; /* the lab's mailbox reads them (coop_native.cpp) */
s16 g_coop_lab_stats[4] = {-1, -1, 0, 0};
#endif

#if COOP_STATS_DRAW
static int coop_stats_on(int g, int x, int y) {
    if (x < 1 || x > 6 || y < 2 || y > 13)
        return 0;
    return (kGlyph[g][y - 2] >> (6 - x)) & 1;
}
static void coop_stats_make(void) {
    int g, x, y;
    for (g = 0; g < G_NUM; g++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 8; x++) {
                int v = 0, dx, dy;
                if (coop_stats_on(g, x, y))
                    v = y <= 3 ? 2 : y <= 5 ? 3 : y <= 8 ? 4 : y <= 11 ? 5 : 6;
                else
                    for (dy = -1; dy <= 1 && v == 0; dy++)
                        for (dx = -1; dx <= 1; dx++)
                            if (coop_stats_on(g, x + dx, y + dy)) {
                                v = 1; /* the outline */
                                break;
                            }
                s_stats_gl[g][(y >> 3) * 16 + (y & 7) * 2 + (x >> 2)] |= (u16)(v << ((x & 3) * 4));
            }
    s_stats_ok = 1;
}
static void coop_stats_put(void) {
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    int g, k;
    for (g = 0; g < G_NUM; g++)
        for (k = 0; k < 16; k++) {
            obj[COOP_ST_TILE(g) * 16 + k] = s_stats_gl[g][k];
            obj[(COOP_ST_TILE(g) + 32) * 16 + k] = s_stats_gl[g][16 + k];
        }
}
static void coop_stats_glyph(int g, int x, int y) {
    OamEntry e;
    e.attr0 = 32768; /* tall, 8x16 */
    e.attr1 = 0;
    e.attr2 = (u16)(1 << GX_OAM_ATTR2_CPARAM_SHIFT | COOP_ST_TILE(g)); /* palette 1: the digits' */
    e.attr3 = 65535;
    g_oam::render(true, &e, x, y, -1, 1, 0);
}
static int coop_stats_number(int v, int x, int y) { /* -1: "--" */
    int d[3], n = 0, i;
    if (v < 0) {
        coop_stats_glyph(G_DASH, x, y);
        coop_stats_glyph(G_DASH, x + 8, y);
        return x + 16;
    }
    if (v > 999)
        v = 999;
    do {
        d[n++] = v % 10;
        v /= 10;
    } while (v != 0 && n < 3);
    for (i = n - 1; i >= 0; i--, x += 8)
        g_oam::render(true, g_oam::g_numbers[d[i]], x, y, -1, 1, 0);
    return x;
}
#endif
extern "C" void coop_stats_draw(void) {
    u32 vb = OS_GetVBlankCount(), dv;
    if (!coop_is_active())
        return;
    if (!s_stats_ok) {
#if COOP_STATS_DRAW
        coop_stats_make();
#else
        s_stats_ok = 1; /* (no tiles written) */
#endif
        coop_pace_watch();
    }
    dv = vb - s_stats_last;
    if (dv != 0) { /* (0: drawn twice in a vblank, one frame) */
        s_stats_last = vb;
        s_stats_frame++;
        if (dv >= 3 && dv < 600) {
            s_stats_late++;
            s_stats_lost = (u16)(s_stats_lost + dv - 2);
            if (dv > s_stats_long)
                s_stats_long = (u8)(dv > 255 ? 255 : dv);
        } else if (dv == 1) {
            s_stats_quick++;
        }
    }
    dv = vb - s_stats_vblank;
    if (dv >= 60 || s_stats_fps < 0) {
        if (s_stats_vblank != 0 && dv < 600)
            s_stats_fps = (s16)((s_stats_frame * 60 + dv / 2) / dv);
        else
            s_stats_fps = 0;
        {
            int miss = coop_pace_miss_take();
            if (s_stats_vblank != 0 && (miss != 0 || (++s_stats_window & 7) == 0))
                coop_log(180, s_stats_fps * 1000 + (miss > 999 ? 999 : miss), s_stats_late * 1000 + s_stats_quick,
                         s_stats_lost * 10 + (s_stats_long > 9 ? 9 : s_stats_long));
        }
#if COOP_DEBUG
        g_coop_lab_stats[0] = s_stats_fps;
        g_coop_lab_stats[2] = (s16)s_stats_late;
        g_coop_lab_stats[3] = (s16)s_stats_lost;
#endif
        s_stats_vblank = vb;
        s_stats_frame = 0;
        s_stats_late = s_stats_lost = s_stats_quick = 0;
        s_stats_long = 0;
        s_stats_ping = coop_native_running() ? (s16)coop_ping_take() : -1;
#if COOP_DEBUG
        g_coop_lab_stats[1] = s_stats_ping;
#endif
        if (!coop_native_running())
            coop_ping_take(); /* (none kept from before a session) */
    }
#if COOP_STATS_DRAW
    coop_stats_put();
    /* FPS  : NN
       PING : NN */
    coop_stats_glyph(G_F, 4, 28);
    coop_stats_glyph(G_P, 12, 28);
    coop_stats_glyph(G_S, 20, 28);
    coop_stats_glyph(G_COLON, 38, 28);
    coop_stats_number(s_stats_fps, 48, 28);
    coop_stats_glyph(G_P, 4, 46);
    coop_stats_glyph(G_I, 12, 46);
    coop_stats_glyph(G_N, 20, 46);
    coop_stats_glyph(G_G, 28, 46);
    coop_stats_glyph(G_COLON, 38, 46);
    coop_stats_number(s_stats_ping, 48, 46);
#endif
}
#endif /* COOP_STATS */
