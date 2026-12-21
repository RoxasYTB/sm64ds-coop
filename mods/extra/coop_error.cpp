/* sm64ds-coop: the error screen (a link error a guest cannot play on from:
   a host of another version, the host gone).

   In the style of the guest's "LOADING GAME DATA..." (dScMB_c,
   download_play_scene.cpp): a white screen, a title whose letters rise and
   fall one after the other along a sine (each 45 degrees behind the one
   before, then still for 120 frames), on both screens; under it a line or
   three in the dialogue box's font. The title's letters are the game's
   16x16 font (d_2d_mario_3Dfont_16_16_PAL_ncg, the stars' and the courses'
   titles), the lines its 8x16 dialogue font (d_2d_mario_3Dfont_PAL_ncg),
   both from the 2D archive the stage and the lobby have mounted
   (load_font, message_screen.cpp).

   The screen takes the display for good (as the game's own link error,
   show_connection_error_screen + run_link_error_loop): the scene's graph
   callback is replaced (no display commit, no OAM of the scene's), the
   link stopped, the music too. The console waits there until it is turned
   off (no way back to a game whose host is gone). The game alone never
   comes here. */
#include "base_types.h"
#include "coop.h"
#include "coop_rt.h"
#include "engine/render/graphics_callback.h"
#include "engine/render/graphics_state.h"
#include "engine/watchdog/hang_detector.h"
#include "nitro/gx/gx_display.h"
#include "nitro/gx/gx_background_control.h"
#include "nitro/gx/gx_vram_banks.h"
#include "nitro/gx/gx_vram_load.h"
#include "nitro/gx/gx_2d.h"
#include "nitro/fx/fx_trigonometry.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_cpu_mode.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "engine/render/sprite_attributes.h"

extern "C" {
void *load_file(int id);
void deallocate(void *p);
void decompress_lz16(void *src, void *dst);
void disable3_d_engines(void);
void turn_screens_back_on(void);
void wait_for_next_frame(void);
void sound_update(void);
void Coop_StopX(void);
extern dGraph_c::callback_c *g_graph_callback;
extern u8 g_sound_initialized;
extern u8 g_waiting_for_frame;
extern int g_v_blanks_this_frame;
extern int g_frame_step;
}

/* the 2D archive's two fonts (message_screen.cpp load_font) */
#define COOP_ER_FONT16_FILE 0x980d /* d_2d_mario_3Dfont_16_16_PAL_ncg.bin: LZ, 4bpp, a sheet 32 tiles wide */
#define COOP_ER_FONT8_FILE  0x980e /* d_2d_mario_3Dfont_PAL_ncg.bin: 4bpp, 8x16 glyphs, a sheet 32 tiles wide */
#define COOP_ER_SHEET_W     32     /* tiles per row of either sheet */
#define COOP_ER_TILE_BYTES  32     /* a 4bpp 8x8 tile */
#define COOP_ER_ROW_BYTES   4      /* a 4bpp tile's row */

/* the screen */
#define COOP_ER_W          256
#define COOP_ER_TITLE_Y    56   /* the title's top (16 high) */
#define COOP_ER_LINES_ROW  12   /* the first line's tile row (y 96) */
#define COOP_ER_LINES_MAX  4
#define COOP_ER_LINE_CHARS 48
#define COOP_ER_TITLE_MAX  20
#define COOP_ER_GAP16      (-1) /* between two title letters (their outlines touch, as dsfont's) */
#define COOP_ER_SPACE16    6
#define COOP_ER_SPACE8     4
#define COOP_ER_GAP8       1
#define COOP_ER_WHITE      COOP_ER_RGB(31, 31, 31)
#define COOP_ER_INK        COOP_ER_RGB(5, 5, 5) /* the lines' grey (the dialogue box's text is white on blue: here dark on white) */

/* the wave (dScMB_c::graphCallback_c::graph_callback3: MB_WAVE_SHIFT, 45 degrees a letter, MB_STILL_FRAMES) */
#define COOP_ER_TURN        0x10000
#define COOP_ER_LAG         (COOP_ER_TURN / 8)
#define COOP_ER_STEP        0x400  /* a vblank's turn (its frame_step << 10 at 60 frames a second) */
#define COOP_ER_IDX_SHIFT   4      /* a turn to FX_SinIdx's 4096 */
#define COOP_ER_WAVE_SHIFT  10     /* fx 1.0 >> 10: 4 pixels up and down */
#define COOP_ER_STILL       120
#define COOP_ER_ALARM_AT    60     /* vblanks: the alarm after the chime */
#define COOP_PROTO_LAST_UNSENT 0x0133 /* the last version whose beacon has no version (0): v1.3.3 */

/* OAM, square 16x16 4bpp, 2D character mapping (the sheet's rows as they are) */
#define COOP_ER_OAM_N       128
#define COOP_ER_OAM_HIDE    0x0200 /* attr0: not shown */
#define COOP_ER_OAM_Y_MASK  0x00ff
#define COOP_ER_OAM_X_MASK  0x01ff
#define COOP_ER_OAM_16      0x4000 /* attr1: size 1 (16x16, square) */
#define COOP_ER_OAM_PRIO0   0x0000

/* BG1, the lines: 256x256 text, 16 colours; its map at 0, its tiles at 16 KB */
#define COOP_ER_MAP_ENTRIES (32 * 32)

#define COOP_ER_RGB(r, g, b) ((u16)((r) | (g) << 5 | (b) << 10)) /* (BGR555) */
#define COOP_ER_NIB_LO      15 /* a 4bpp byte's left pixel; its right one above */
#define COOP_ER_NIB_HI      (COOP_ER_NIB_LO << 4)
/* the title's palette: the font's shading indices 1-6 (outline, highlight,
   upper fill, inner edge, main fill, bottom shade: dsfont.py), red */
static const u16 sErPal16[16] = {
    0, COOP_ER_RGB(2, 2, 2), COOP_ER_RGB(31, 26, 26), COOP_ER_RGB(15, 11, 10),
    COOP_ER_RGB(22, 2, 3), COOP_ER_RGB(29, 9, 4), COOP_ER_RGB(19, 2, 2),
};

/* the texts as the fonts' codes (Coop_ErDecode), COOP_ER_END last */
#define COOP_ER_END         0xff
#define COOP_ER_SPACE       0x4d /* the game's space (message_bank.py) */
#define COOP_ER_LATIN1      0xa0 /* U+00A0-U+00FF: the code 0x30 below (cp1252 - 0x30, message_bank.py, dsfont.py) */
#define COOP_ER_LATIN1_SUB  0x30
#define COOP_ER_LATIN1_LAST 0xff
struct CoopErr {
    u8 title[COOP_ER_TITLE_MAX + 1];
    u8 line[COOP_ER_LINES_MAX][COOP_ER_LINE_CHARS + 1];
    s16 x[COOP_ER_TITLE_MAX];
    u16 code[COOP_ER_TITLE_MAX];
    u8 n;
    u8 still;
    u8 on;
    s32 spin;
};
static CoopErr sEr;
static u16 sErOam[COOP_ER_OAM_N * 4];
static u8 sErLine[COOP_ER_SHEET_W * 2 * COOP_ER_TILE_BYTES]; /* a line's 32x2 tiles */
static u16 sErMap[COOP_ER_MAP_ENTRIES];
static u16 sErInk[16]; /* (not on the stack: the DMA does not read DTCM) */
/* the crash screen's (coop_crash.cpp): the bottom screen a 32x24 text map in
   the game's debug font (the hidden crash screen's, g_debug_font_chars: ASCII
   order, one colour), no title there; 0 for the error screens (the same on both) */
extern "C" u8 g_debug_font_chars[];
#define COOP_ER_DEBUG_FONT_BYTES 0x2000 /* 256 glyphs, 4bpp (fatal_error_screen.cpp CRASH_FONT_CHAR_SIZE) */
static const u16 *sErSub;

/* the fonts' code points (msgfont.py, dsfont.py: the same in both) of an
   ASCII character, -1 for none */
static int Coop_ErAscii(int c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 45;
    switch (c) {
    case ' ': return COOP_ER_SPACE;
    case '?': return 38;
    case '!': return 39;
    case ',': return 41;
    case '-': return 71;
    case '.': return 72;
    case '\'': return 73;
    case ':': return 74;
    case '&': return 76;
    case '/': return 78;
    case '(': return 208;
    case ')': return 209;
    }
    return -1;
}
/* UTF-8 (the texts below: ASCII and Latin-1 letters) to the codes, at most
   max of them, COOP_ER_END after */
#define COOP_ER_UTF8_LEAD2  0xc0 /* a 2-byte sequence's lead: 110xxxxx */
#define COOP_ER_UTF8_LEAD_M 0xe0
#define COOP_ER_UTF8_LOW5   0x1f
#define COOP_ER_UTF8_LOW6   0x3f
#define COOP_ER_ASCII_END   0x80
static void Coop_ErDecode(u8 *d, const char *s, int max) {
    int n = 0;
    const u8 *p = (const u8 *)s;
    while (p != 0 && *p && n < max) {
        int c = -1;
        if (*p < COOP_ER_ASCII_END) {
            c = Coop_ErAscii(*p);
            p++;
        } else if ((*p & COOP_ER_UTF8_LEAD_M) == COOP_ER_UTF8_LEAD2 && p[1]) {
            int u = (p[0] & COOP_ER_UTF8_LOW5) << 6 | (p[1] & COOP_ER_UTF8_LOW6);
            if (u >= COOP_ER_LATIN1 && u <= COOP_ER_LATIN1_LAST)
                c = u - COOP_ER_LATIN1_SUB;
            p += 2;
        } else {
            p++; /* (none of ours) */
        }
        if (c >= 0)
            d[n++] = (u8)c;
    }
    d[n] = COOP_ER_END;
}

/* a 4bpp pixel of a sheet 32 tiles wide (tile t, x, y in it) */
static int Coop_ErPx(const u8 *sheet, int t, int x, int y) {
    u8 b = sheet[t * COOP_ER_TILE_BYTES + y * COOP_ER_ROW_BYTES + (x >> 1)];
    return (x & 1) ? b >> 4 : b & 15;
}
/* a glyph's ink columns [l, r] (w tiles wide, h high from tile t0) */
static int Coop_ErSpan(const u8 *sheet, int t0, int w, int h, int *l) {
    int x, y, lo = -1, hi = -1;
    for (x = 0; x < w * 8; x++)
        for (y = 0; y < h * 8; y++)
            if (Coop_ErPx(sheet, t0 + (y >> 3) * COOP_ER_SHEET_W + (x >> 3), x & 7, y & 7)) {
                if (lo < 0)
                    lo = x;
                hi = x;
                break;
            }
    *l = lo < 0 ? 0 : lo;
    return lo < 0 ? 0 : hi - lo + 1;
}
static int Coop_ErT16(int c) { /* a title glyph's first tile (dsfont.py) */
    return (c & 15) * 2 + (c >> 4) * (COOP_ER_SHEET_W * 2);
}
static int Coop_ErT8(int c) { /* a dialogue glyph's top tile (msgfont.py) */
    return (c / COOP_ER_SHEET_W) * (COOP_ER_SHEET_W * 2) + c % COOP_ER_SHEET_W;
}

/* the title's letters: their places (centred), the sheet read in OBJ VRAM */
static void Coop_ErTitle(const u8 *sheet) {
    int i, x = 0, l, w, n = 0;
    s16 px[COOP_ER_TITLE_MAX];
    for (i = 0; sEr.title[i] != COOP_ER_END && n < COOP_ER_TITLE_MAX; i++) {
        int c = sEr.title[i];
        if (c == COOP_ER_SPACE) {
            x += COOP_ER_SPACE16;
            continue;
        }
        w = Coop_ErSpan(sheet, Coop_ErT16(c), 2, 2, &l);
        px[n] = (s16)(x - l);
        sEr.code[n] = (u16)Coop_ErT16(c);
        n++;
        x += w + COOP_ER_GAP16;
    }
    sEr.n = (u8)n;
    for (i = 0; i < n; i++)
        sEr.x[i] = (s16)(px[i] + (COOP_ER_W - x) / 2);
}

/* a line in the dialogue font, centred, into tile row 2k (and 2k + 1) */
static void Coop_ErLine(const u8 *font, int k) {
    const u8 *s = sEr.line[k];
    int i, x, w, l, total = 0, t0;
    for (i = 0; s[i] != COOP_ER_END; i++) {
        int c = s[i];
        if (c == COOP_ER_SPACE) {
            total += COOP_ER_SPACE8;
            continue;
        }
        total += Coop_ErSpan(font, Coop_ErT8(c), 1, 2, &l) + COOP_ER_GAP8;
    }
    for (i = 0; i < (int)sizeof(sErLine); i++)
        sErLine[i] = 0;
    x = (COOP_ER_W - total) / 2;
    if (x < 0)
        x = 0;
    for (i = 0; s[i] != COOP_ER_END; i++) {
        int c = s[i], gx, gy;
        if (c == COOP_ER_SPACE) {
            x += COOP_ER_SPACE8;
            continue;
        }
        t0 = Coop_ErT8(c);
        w = Coop_ErSpan(font, t0, 1, 2, &l);
        for (gy = 0; gy < 16; gy++)
            for (gx = 0; gx < w; gx++) {
                int v = Coop_ErPx(font, t0 + (gy >> 3) * COOP_ER_SHEET_W, l + gx, gy & 7), cx = x + gx;
                u8 *b;
                if (v == 0 || cx < 0 || cx >= COOP_ER_W)
                    continue;
                b = &sErLine[((gy >> 3) * COOP_ER_SHEET_W + (cx >> 3)) * COOP_ER_TILE_BYTES + (gy & 7) * COOP_ER_ROW_BYTES + ((cx & 7) >> 1)];
                *b = (u8)((cx & 1) ? (*b & COOP_ER_NIB_LO) | (v << 4) : (*b & COOP_ER_NIB_HI) | v);
            }
        x += w + COOP_ER_GAP8;
    }
    DC_FlushRange(sErLine, sizeof(sErLine));
    GX_LoadBG1Char(sErLine, (u32)k * sizeof(sErLine), sizeof(sErLine));
    if (sErSub == 0)
        GXS_LoadBG1Char(sErLine, (u32)k * sizeof(sErLine), sizeof(sErLine));
}

/* each vblank: the letters along the wave (dScMB_c's), on both screens */
class CoopErCallback : public dGraph_c::callback_c {
public:
    virtual int graph_callback0() { return 0; }
    virtual int graph_callback1() { return 0; }
    virtual int graph_callback2() { return 0; } /* (commit_display_state: none of the scene's) */
    virtual int graph_callback3();
};
int CoopErCallback::graph_callback3() {
    int i, any = 0;
    if (!sEr.on)
        return 1;
    for (i = 0; i < sEr.n; i++) {
        s32 a = sEr.spin - i * COOP_ER_LAG;
        int y = COOP_ER_TITLE_Y;
        if (!sEr.still && a >= 0 && a < COOP_ER_TURN) {
            y += FX_SinIdx((int)(a >> COOP_ER_IDX_SHIFT)) >> COOP_ER_WAVE_SHIFT;
            any = 1;
        }
        sErOam[i * 4 + 0] = (u16)(y & COOP_ER_OAM_Y_MASK);
        sErOam[i * 4 + 1] = (u16)((sEr.x[i] & COOP_ER_OAM_X_MASK) | COOP_ER_OAM_16);
        sErOam[i * 4 + 2] = (u16)(sEr.code[i] | COOP_ER_OAM_PRIO0);
    }
    if (sEr.still) {
        sEr.still--;
    } else {
        sEr.spin += COOP_ER_STEP;
        if (!any) {
            sEr.still = COOP_ER_STILL;
            sEr.spin = 0;
        }
    }
    DC_FlushRange(sErOam, sizeof(sErOam));
    GX_LoadOAM(sErOam, 0, sizeof(sErOam));
    if (sErSub == 0)
        GXS_LoadOAM(sErOam, 0, sizeof(sErOam));
    return 1;
}

/* the display as ours: BG1 the lines, OBJ the title, on both screens */
static void Coop_ErDisplay(void) {
    int i;
    void *f;
    GX_DispOff();
    GXS_DispOff();
    disable3_d_engines();
    Gfx::disable_all_banks();
    GX_SetBankForBG(GX_VRAM_BG_128_A);
    GX_SetBankForOBJ(GX_VRAM_OBJ_128_B);
    GX_SetBankForSubBG(GX_VRAM_SUB_BG_128_C);
    GX_SetBankForSubOBJ(GX_VRAM_SUB_OBJ_128_D);
    GX_SetBGCharOffset(0);
    GX_SetBGScrOffset(0);
    GX_SetDispSelect(GX_DISP_SELECT_MAIN_SUB);
    G2_BlendNone();
    G2S_BlendNone();
    GX_SetVisibleWnd(GX_WNDMASK_NONE);
    GXS_SetVisibleWnd(GX_WNDMASK_NONE);
    GX_SetMasterBrightness(0);
    GXS_SetMasterBrightness(0);
    GX_SetGraphicsMode(GX_DISPMODE_GRAPHICS, GX_BGMODE_0, GX_BG0_AS_2D);
    GXS_SetGraphicsMode(GX_BGMODE_0);
    GX_SetOBJVRamModeChar(GX_OBJVRAMMODE_CHAR_2D);
    GXS_SetOBJVRamModeChar(GX_OBJVRAMMODE_CHAR_2D);
    G2_SetBG1Control(GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_16, GX_BG_SCRBASE_0x0000, GX_BG_CHARBASE_0x04000,
                     GX_BG_EXTPLTT_01);
    G2S_SetBG1Control(GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_16, GX_BG_SCRBASE_0x0000, GX_BG_CHARBASE_0x04000,
                      GX_BG_EXTPLTT_01); /* (the crash screen's text map: its font from the same char base) */
    G2_SetBG1Priority(1);
    G2S_SetBG1Priority(1);
    G2_SetBG1Offset(0, 0);
    G2S_SetBG1Offset(0, 0);
    /* the backdrop white, the lines' ink */
    sErInk[0] = COOP_ER_WHITE;
    for (i = 1; i < 16; i++)
        sErInk[i] = COOP_ER_INK;
    DC_FlushRange(sErInk, sizeof(sErInk)); /* (the loads are DMA) */
    GX_LoadBGPltt(sErInk, 0, sizeof(sErInk));
    GXS_LoadBGPltt(sErInk, 0, sizeof(sErInk));
    GX_LoadOBJPltt(sErPal16, 0, sizeof(sErPal16));
    GXS_LoadOBJPltt(sErPal16, 0, sizeof(sErPal16));
    /* every OAM entry hidden, the map: line k at rows 2k, 2k + 1 from COOP_ER_LINES_ROW */
    for (i = 0; i < COOP_ER_OAM_N; i++) {
        sErOam[i * 4 + 0] = COOP_ER_OAM_HIDE;
        sErOam[i * 4 + 1] = sErOam[i * 4 + 2] = sErOam[i * 4 + 3] = 0;
    }
    DC_FlushRange(sErOam, sizeof(sErOam));
    GX_LoadOAM(sErOam, 0, sizeof(sErOam));
    GXS_LoadOAM(sErOam, 0, sizeof(sErOam));
    for (i = 0; i < COOP_ER_MAP_ENTRIES; i++) {
        int row = i / 32 - COOP_ER_LINES_ROW, col = i % 32; /* (elsewhere: the blank tile after the lines) */
        sErMap[i] = (u16)(row >= 0 && row < COOP_ER_LINES_MAX * 2 ? (row >> 1) * (COOP_ER_SHEET_W * 2) + (row & 1) * COOP_ER_SHEET_W + col
                                                                   : COOP_ER_LINES_MAX * COOP_ER_SHEET_W * 2);
    }
    DC_FlushRange(sErMap, sizeof(sErMap));
    GX_LoadBG1Scr(sErMap, 0, sizeof(sErMap));
    if (sErSub != 0) {
        DC_FlushRange((void *)sErSub, sizeof(sErMap));
        GXS_LoadBG1Scr(sErSub, 0, sizeof(sErMap));
        GXS_LoadBG1Char(g_debug_font_chars, 0, COOP_ER_DEBUG_FONT_BYTES);
    } else {
        GXS_LoadBG1Scr(sErMap, 0, sizeof(sErMap));
    }
    /* a blank tile after the lines (the rest of the map) */
    for (i = 0; i < COOP_ER_TILE_BYTES; i++)
        sErLine[i] = 0;
    DC_FlushRange(sErLine, COOP_ER_TILE_BYTES);
    GX_LoadBG1Char(sErLine, COOP_ER_LINES_MAX * sizeof(sErLine), COOP_ER_TILE_BYTES);
    if (sErSub == 0)
        GXS_LoadBG1Char(sErLine, COOP_ER_LINES_MAX * sizeof(sErLine), COOP_ER_TILE_BYTES);
    /* the title's font into both OBJ blocks, its letters placed; the lines drawn */
    f = load_file(COOP_ER_FONT16_FILE);
    if (f != 0) {
        decompress_lz16(f, G2_GetOBJCharPtr());
        decompress_lz16(f, G2S_GetOBJCharPtr());
        deallocate(f);
        Coop_ErTitle((const u8 *)G2_GetOBJCharPtr());
    }
    f = load_file(COOP_ER_FONT8_FILE);
    if (f != 0) {
        for (i = 0; i < COOP_ER_LINES_MAX; i++)
            Coop_ErLine((const u8 *)f, i);
        deallocate(f);
    }
    GX_SetVisiblePlane(GX_PLANEMASK_BG1 | GX_PLANEMASK_OBJ);
    GXS_SetVisiblePlane(GX_PLANEMASK_BG1 | GX_PLANEMASK_OBJ);
    turn_screens_back_on();
    GX_DispOn();
    GXS_DispOn();
}

/* "v1.3.4" from a protocol word (COOP_PROTO: a digit a nibble) */
static void Coop_ErVer(char *d, u16 v) {
    d[0] = 'v';
    d[1] = (char)('0' + ((v >> 8) & 15));
    d[2] = '.';
    d[3] = (char)('0' + ((v >> 4) & 15));
    d[4] = '.';
    d[5] = (char)('0' + (v & 15));
    d[6] = 0;
}

/* the screen, for good: the title, up to COOP_ER_LINES_MAX lines under it;
   on the bottom screen the same, or (sub) a text map in the debug font */
extern "C" void Coop_ErrorShow(const char *title, const char *const *lines, int nl, const u16 *sub) {
    OSIntrMode ie;
    int n;
    CoopErCallback cb; /* (on the stack, which this never leaves: the mods have no static constructors, a static one keeps a null vtable) */
    watchdog_suspend(&g_watchdog); /* (first: the font loads below take longer than its alarm) */
    Coop_Log(282, 0, 0, 0);
    Coop_StopX();
    if (g_sound_initialized)
        Audio::stop_loaded_music_layer1(4);
    ie = OS_DisableInterrupts();
    g_graph_callback = &cb; /* (the vblank: our letters, no commit of the scene's) */
    OS_RestoreInterrupts(ie);
    Coop_ErDecode(sEr.title, title, COOP_ER_TITLE_MAX);
    for (n = 0; n < COOP_ER_LINES_MAX; n++)
        Coop_ErDecode(sEr.line[n], n < nl ? lines[n] : 0, COOP_ER_LINE_CHARS);
    sErSub = sub;
    sEr.spin = 0;
    sEr.still = 0;
    Coop_ErDisplay();
    sEr.on = 1;
    /* the sounds: "LOADING GAME DATA..."'s chime as the screen comes up (dScMB_c, its load
       done), then the link's error alarm (show_connection_error_screen's) */
    if (g_sound_initialized)
        sound_play_bank2_2_d(NCS_SE_BTL_FINISH_DOWNLOAD);
    for (n = 0;; n += g_frame_step) { /* (run_link_error_loop; n in vblanks: 30 or 60 frames a second) */
        if (n < COOP_ER_ALARM_AT && n + g_frame_step >= COOP_ER_ALARM_AT && g_sound_initialized)
            sound_play_bank2_2_d(NCS_SE_BTL_CONNECT_ERROR);
        g_waiting_for_frame = 1;
        wait_for_next_frame();
        g_waiting_for_frame = 0;
        g_v_blanks_this_frame = 0;
        if (g_sound_initialized)
            sound_update();
    }
}
extern "C" void Coop_ErrorScreen(const char *title, const char *l0, const char *l1, const char *l2) {
    const char *l[3];
    l[0] = l0;
    l[1] = l1;
    l[2] = l2;
    Coop_ErrorShow(title, l, 3, 0);
}
/* 1 while an error screen is up (the freeze watchdog's, coop_crash.cpp) */
extern "C" int Coop_ErOn(void) { return sEr.on; }

/* the cases, in the game's language (get_language_index: English, French,
   German, Italian, Spanish; the firmware's, as the game's texts) */
extern "C" int get_language_index(void);
#define COOP_ER_LANGS 5
struct CoopErText {
    const char *verTitle, *verHost, *verOlder, *verMine, *verUse; /* VERSION MISMATCH */
    const char *lostTitle, *lost0, *lost1, *lost2;              /* CONNECTION LOST */
    const char *friends;                                         /* the lobby's "WAITING FOR FRIENDS..." */
    const char *crTitle, *frTitle, *cr[COOP_ER_LINES_MAX];       /* the crash screen (coop_crash.cpp): crash, freeze */
};
/* (UTF-8 escapes: the compiler reads its sources as Shift-JIS; a string is cut where a hex digit follows one) */
static const CoopErText sErText[COOP_ER_LANGS] = {
    {"VERSION MISMATCH", "Host: ", " or older", "This console: ", "Use the same version everywhere.",
     "CONNECTION LOST", "The host left or is out of range.", "Turn this console off and on", "to play again.",
     "WAITING FOR FRIENDS...",
     "THE GAME CRASHED", "THE GAME FROZE",
     {"Take a photo of both screens and", "report it on GitHub:", "github.com/RoxasYTB/sm64ds-coop", "Then turn the console off and on."}},
    {"MAUVAISE VERSION", "H\xc3\xb4te : ", " ou plus ancienne", "Cette console : ", "Mets la m\xc3\xaame version partout.",
     "CONNEXION PERDUE", "L'h\xc3\xb4te est parti ou hors de port\xc3\xa9" "e.", "\xc3\x89teins et rallume cette console",
     "pour rejouer.", "ATTENTE D'AMIS...",
     "LE JEU A PLANT\xc3\x89", "LE JEU EST BLOQU\xc3\x89",
     {"Prends les deux \xc3\xa9" "crans en photo et", "signale-le sur GitHub :", "github.com/RoxasYTB/sm64ds-coop",
      "Puis \xc3\xa9teins et rallume la console."}},
    {"FALSCHE VERSION", "Host: ", " oder \xc3\xa4lter", "Diese Konsole: ", "\xc3\x9c" "berall dieselbe Version nutzen.",
     "VERBINDUNG GETRENNT", "Der Host ist weg oder au\xc3\x9f" "er Reichweite.", "Schalte diese Konsole aus und an,",
     "um wieder zu spielen.", "WARTE AUF FREUNDE...",
     "SPIEL ABGEST\xc3\x9cRZT", "SPIEL H\xc3\x84NGT",
     {"Fotografiere beide Bildschirme und", "melde es auf GitHub:", "github.com/RoxasYTB/sm64ds-coop",
      "Dann die Konsole aus- und einschalten."}},
    {"VERSIONE DIVERSA", "Host: ", " o precedente", "Questa console: ", "Usa la stessa versione ovunque.",
     "CONNESSIONE PERSA", "L'host \xc3\xa8 uscito o \xc3\xa8 fuori portata.", "Spegni e riaccendi la console",
     "per giocare di nuovo.", "IN ATTESA DI AMICI...",
     "ARRESTO ANOMALO", "GIOCO BLOCCATO",
     {"Fai una foto a entrambi gli schermi", "e segnalalo su GitHub:", "github.com/RoxasYTB/sm64ds-coop",
      "Poi spegni e riaccendi la console."}},
    {"VERSI\xc3\x93N DISTINTA", "Anfitri\xc3\xb3n: ", " o anterior", "Esta consola: ", "Usa la misma versi\xc3\xb3n en todas.",
     "CONEXI\xc3\x93N PERDIDA", "El anfitri\xc3\xb3n se fue o est\xc3\xa1 lejos.", "Apaga y enciende esta consola",
     "para volver a jugar.", "ESPERANDO AMIGOS...",
     "EL JUEGO HA FALLADO", "EL JUEGO SE COLG\xc3\x93",
     {"Haz una foto de las dos pantallas y", "av\xc3\xadsanos en GitHub:", "github.com/RoxasYTB/sm64ds-coop",
      "Luego apaga y enciende la consola."}},
};
static const CoopErText *Coop_ErTexts(void) {
    int l = get_language_index();
    return &sErText[l >= 0 && l < COOP_ER_LANGS ? l : 0];
}
static int Coop_ErCat(char *d, int i, const char *s) {
    while (*s && i < COOP_ER_LINE_CHARS)
        d[i++] = *s++;
    d[i] = 0;
    return i;
}
extern "C" u16 g_coop_proto_want;
/* a host of another version (Coop_HostVerOk): its version and ours */
extern "C" void Coop_ErrorVersion(u16 host) {
    const CoopErText *t = Coop_ErTexts();
    char v[8], l0[COOP_ER_LINE_CHARS + 1], l1[COOP_ER_LINE_CHARS + 1];
    int i;
    Coop_ErVer(v, host == 0 ? COOP_PROTO_LAST_UNSENT : host); /* (builds before 1.3.4 send 0) */
    i = Coop_ErCat(l0, 0, t->verHost);
    i = Coop_ErCat(l0, i, v);
    if (host == 0)
        Coop_ErCat(l0, i, t->verOlder);
    Coop_ErVer(v, g_coop_proto_want);
    i = Coop_ErCat(l1, 0, t->verMine);
    Coop_ErCat(l1, i, v);
    Coop_ErrorScreen(t->verTitle, l0, l1, t->verUse);
}
/* a guest whose host is gone (in a level, in the lobby) */
extern "C" void Coop_ErrorHostLost(void) {
    const CoopErText *t = Coop_ErTexts();
    Coop_ErrorScreen(t->lostTitle, t->lost0, t->lost1, t->lost2);
}

/* the crash screen (coop_crash.cpp): a crash or a freeze, the details on the
   bottom screen (sub: the debug font's text map) */
extern "C" void Coop_ErrorCrash(int freeze, const u16 *sub) {
    const CoopErText *t = Coop_ErTexts();
    Coop_ErrorShow(freeze ? t->frTitle : t->crTitle, t->cr, COOP_ER_LINES_MAX, sub);
}

/* ---- the co-op lobby's "WAITING FOR FRIENDS..." (v1.3.4: "OPPONENTS")
   dScEntry_c::render_recruit_text waves one OAM sprite a letter
   (s_recruit_text_sprites_by_language: 16x16 letters from the language's
   sheet, 45 degrees between two, as "LOADING GAME DATA..."). In the co-op
   lobby its list is ours: the text above in the 16x16 font, its letters in
   the sub OBJ tiles of the language sheet (g_language_obj_graphics: the
   download play screen's letters, nothing of the lobby's), in the sprites'
   palette (the same shading indices as the font). The font's LZ stream is
   decoded through a 4 KB window, its glyphs kept as they pass (no 32 KB
   buffer). Versus mode keeps the game's. */
extern OamEntry *s_recruit_text_sprites_by_language[COOP_ER_LANGS];
#define COOP_FR_MAX        24   /* letters */
#define COOP_FR_SLOTS      16   /* glyphs: the language sheet's 16x16 slots (tiles 0-63, rows 0-1) */
#define COOP_FR_STAGE      (COOP_FR_SLOTS * 4 * COOP_ER_TILE_BYTES)
#define COOP_FR_Y          0xf8 /* attr0: y -8 from the wave's centre (the game's) */
#define COOP_FR_GAP        0    /* between two letters (the game's text: 1, with its narrower letters) */
#define COOP_FR_SPACE      6
#define COOP_FR_NONE       0xff
#define COOP_LZ_WIN        4096 /* LZ10: a reference reaches 4 KB back */
#define COOP_LZ_SIZE_SHIFT 8    /* its header: the size above the type byte */
#define COOP_LZ_HDR        4
#define COOP_LZ_FLAG_TOP   0x80
#define COOP_LZ_LEN_SHIFT  4
#define COOP_LZ_LEN_MIN    3
#define COOP_LZ_DISP_HI    15
#define COOP_FONT16_CODES  256  /* the sheet: 16 glyphs a row, 16 rows */
static OamEntry sFrOam[COOP_FR_MAX];
static OamEntry *sFrGame[COOP_ER_LANGS]; /* the game's lists, while ours is in */
static u8 sFrSlot[COOP_FONT16_CODES];
static u8 sFrWin[COOP_LZ_WIN];
static u8 sFrStage[COOP_FR_STAGE] __attribute__((aligned(32)));
/* one byte of the font's sheet at p: into its glyph's slot, if one */
static void Coop_FrKeep(u32 p, u8 v) {
    u32 t = p / COOP_ER_TILE_BYTES, r = t / COOP_ER_SHEET_W, c = t % COOP_ER_SHEET_W;
    u32 slot = sFrSlot[(r >> 1) * (COOP_ER_SHEET_W / 2) + (c >> 1)];
    if (slot == COOP_FR_NONE)
        return;
    sFrStage[(slot * 2 + (r & 1) * COOP_ER_SHEET_W + (c & 1)) * COOP_ER_TILE_BYTES + p % COOP_ER_TILE_BYTES] = v;
}
static void Coop_FrInflate(const u8 *lz) {
    u32 size = (lz[0] | lz[1] << 8 | lz[2] << 16 | lz[3] << 24) >> COOP_LZ_SIZE_SHIFT, p = 0;
    const u8 *s = lz + COOP_LZ_HDR;
    while (p < size) {
        int k;
        u8 flags = *s++;
        for (k = 0; k < 8 && p < size; k++, flags <<= 1) {
            if (flags & COOP_LZ_FLAG_TOP) {
                u32 n = (s[0] >> COOP_LZ_LEN_SHIFT) + COOP_LZ_LEN_MIN, d = ((s[0] & COOP_LZ_DISP_HI) << 8 | s[1]) + 1;
                s += 2;
                while (n-- && p < size) {
                    u8 v = sFrWin[(p - d) % COOP_LZ_WIN];
                    sFrWin[p % COOP_LZ_WIN] = v;
                    Coop_FrKeep(p++, v);
                }
            } else {
                sFrWin[p % COOP_LZ_WIN] = *s;
                Coop_FrKeep(p++, *s++);
            }
        }
    }
}
/* the lobby's recruit step (coop_native.cpp Coop_LobbyLinkX): ours in (on)
   or the game's back */
extern "C" void Coop_LobbyFriends(int on) {
    const u8 *f;
    u8 txt[COOP_FR_MAX + 1];
    int i, n = 0, slots = 0, x = 0, l, lang = get_language_index();
    if (lang < 0 || lang >= COOP_ER_LANGS)
        lang = 0;
    if (!on) {
        if (sFrGame[lang] != 0 && s_recruit_text_sprites_by_language[lang] == sFrOam)
            s_recruit_text_sprites_by_language[lang] = sFrGame[lang];
        return;
    }
    if (s_recruit_text_sprites_by_language[lang] != sFrOam) /* (in already: the tiles again) */
        sFrGame[lang] = s_recruit_text_sprites_by_language[lang];
    Coop_ErDecode(txt, sErText[lang].friends, COOP_FR_MAX);
    for (i = 0; i < COOP_FONT16_CODES; i++)
        sFrSlot[i] = COOP_FR_NONE;
    for (i = 0; txt[i] != COOP_ER_END; i++)
        if (txt[i] != COOP_ER_SPACE && sFrSlot[txt[i]] == COOP_FR_NONE && slots < COOP_FR_SLOTS)
            sFrSlot[txt[i]] = (u8)slots++;
    for (i = 0; i < COOP_FR_STAGE; i++)
        sFrStage[i] = 0;
    f = (const u8 *)load_file(COOP_ER_FONT16_FILE);
    if (f == 0)
        return;
    Coop_FrInflate(f);
    deallocate((void *)f);
    /* the letters, centred on the wave's x */
    for (i = 0; txt[i] != COOP_ER_END && n < COOP_FR_MAX; i++) {
        int c = txt[i], w;
        if (c == COOP_ER_SPACE || sFrSlot[c] == COOP_FR_NONE) {
            x += COOP_FR_SPACE;
            continue;
        }
        w = Coop_ErSpan(sFrStage, sFrSlot[c] * 2, 2, 2, &l);
        sFrOam[n].attr0 = COOP_FR_Y;
        sFrOam[n].attr1 = (u16)(x - l); /* (centred below) */
        sFrOam[n].attr2 = (u16)(sFrSlot[c] * 2);
        sFrOam[n].attr3 = 0;
        n++;
        x += w + COOP_FR_GAP;
    }
    if (n == 0)
        return;
    for (i = 0; i < n; i++)
        sFrOam[i].attr1 = (u16)(((s16)sFrOam[i].attr1 - x / 2) & COOP_ER_OAM_X_MASK) | COOP_ER_OAM_16;
    sFrOam[n - 1].attr3 = OAM_ATTR3_LAST;
    DC_FlushRange(sFrStage, sizeof(sFrStage));
    GXS_LoadOBJ(sFrStage, 0, sizeof(sFrStage));
    s_recruit_text_sprites_by_language[lang] = sFrOam;
}
