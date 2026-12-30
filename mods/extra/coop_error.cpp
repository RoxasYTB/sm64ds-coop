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
   link stopped, the music too. CONNECTION LOST (back): A goes back to the
   title as the game's own soft reset does (L+R+START+SELECT: the scene
   destroyed, dScDSMT_c's init frees the archives, the overlays and the
   lobby's heap), the radio down first and the runtime cleared at that title
   (coop_title_quit). The other screens (another version, a crash) wait
   until the console is turned off. The game alone never comes here. */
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
#include "engine/display/fader_brightness.h"
#include "nitro/pad/pad_input.h"
#include "nitro/hw/memory_map.h"
#if COOP_NOLS
#include "engine/heap/memory_api.h"
#include "engine/heap/heap_core.h"
#include "nitro/fs/fs_file_handle.h"
#include "nitro/mi/mi_memory_ops.h"
extern "C" int open_game_file(FSFile *file, unsigned int id);
#endif

extern "C" {
void *load_file(int id);
void deallocate(void *p);
void decompress_lz16(void *src, void *dst);
void disable3_d_engines(void);
void turn_screens_back_on(void);
void wait_for_next_frame(void);
void sound_update(void);
void coop_stop_x(void);
int coop_wm_down_wait(int ms);
void enable3_d_engines(void);
void link_set_mode(int v);
extern int g_session_state;
extern u8 g_session_abort_requested;
extern u8 g_soft_reset_pending;
extern u8 g_soft_reset_disabled;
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
#define COOP_ER_LINES_MAX  5    /* (the version screen's: its two, its use and A's two) */
#define COOP_ER_CR_LINES   4    /* the crash screen's */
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
#define COOP_ER_BACK_AT     60     /* vblanks before A is taken (a jump's A still held) */
#define COOP_ER_KEY_A       1      /* reg_PAD_KEYINPUT bit 0, 0 while pressed */
#define COOP_ER_RADIO_MS    1000   /* the radio's way down, at most */
#define COOP_ER_BLACK       (-16)  /* master brightness: black */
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
#define COOP_ER_MAP_BYTES   (COOP_ER_MAP_ENTRIES * 2)

#define COOP_ER_RGB(r, g, b) ((u16)((r) | (g) << 5 | (b) << 10)) /* (BGR555) */
#define COOP_ER_NIB_LO      15 /* a 4bpp byte's left pixel; its right one above */
#define COOP_ER_NIB_HI      (COOP_ER_NIB_LO << 4)
/* the title's palette: the font's shading indices 1-6 (outline, highlight,
   upper fill, inner edge, main fill, bottom shade: dsfont.py), red */
static const u16 s_error_palette_16[16] = {
    0, COOP_ER_RGB(2, 2, 2), COOP_ER_RGB(31, 26, 26), COOP_ER_RGB(15, 11, 10),
    COOP_ER_RGB(22, 2, 3), COOP_ER_RGB(29, 9, 4), COOP_ER_RGB(19, 2, 2),
};

/* the texts as the fonts' codes (coop_error_decode), COOP_ER_END last */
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
static CoopErr s_error;
/* the title's sprites, OAM's first COOP_ER_TITLE_MAX entries at each vblank (graph_callback3); the
   others hidden once on both screens, written there (coop_error_display): nothing else writes OAM while
   this screen is up (the scene's callback replaced: BeginFrame and commit_display_state leave it) */
static u16 s_error_oam[COOP_ER_TITLE_MAX * 4] __attribute__((aligned(4))); /* (GX_LoadOAM: a 32-bit DMA) */
/* a line's 32x2 tiles (its map written into VRAM, coop_error_display; the lobby's LZ window in ov075, below) */
/* (30/12) in the map's story icons (icons.inc, 3328 bytes): 2 KB of arena back at 4 players */
extern "C" u16 s_minimap_story[];
extern "C" u8 s_minimap_story_ok;
#define s_error_line (*(u8 (*)[COOP_ER_SHEET_W * 2 * COOP_ER_TILE_BYTES])s_minimap_story)
static u16 s_error_ink[16]; /* (not on the stack: the DMA does not read DTCM) */
/* the crash screen's (coop_crash.cpp): the bottom screen a 32x24 text map in
   the game's debug font (the hidden crash screen's, g_debug_font_chars: ASCII
   order, one colour), no title there; 0 for the error screens (the same on both) */
extern "C" u8 g_debug_font_chars[];
#define COOP_ER_DEBUG_FONT_BYTES 0x2000 /* 256 glyphs, 4bpp (fatal_error_screen.cpp CRASH_FONT_CHAR_SIZE) */
static const u16 *s_error_sub;

/* the fonts' code points (msgfont.py, dsfont.py: the same in both) of an
   ASCII character, -1 for none */
static int coop_error_ascii(int c) {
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
static void coop_error_decode(u8 *d, const char *s, int max) {
    int n = 0;
    const u8 *p = (const u8 *)s;
    while (p != 0 && *p && n < max) {
        int c = -1;
        if (*p < COOP_ER_ASCII_END) {
            c = coop_error_ascii(*p);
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
static int coop_error_px(const u8 *sheet, int t, int x, int y) {
    u8 b = sheet[t * COOP_ER_TILE_BYTES + y * COOP_ER_ROW_BYTES + (x >> 1)];
    return (x & 1) ? b >> 4 : b & 15;
}
/* a glyph's ink columns [l, r] (w tiles wide, h high from tile t0) */
static int coop_error_span(const u8 *sheet, int t0, int w, int h, int *l) {
    int x, y, lo = -1, hi = -1;
    for (x = 0; x < w * 8; x++)
        for (y = 0; y < h * 8; y++)
            if (coop_error_px(sheet, t0 + (y >> 3) * COOP_ER_SHEET_W + (x >> 3), x & 7, y & 7)) {
                if (lo < 0)
                    lo = x;
                hi = x;
                break;
            }
    *l = lo < 0 ? 0 : lo;
    return lo < 0 ? 0 : hi - lo + 1;
}
static int coop_error_t_16(int c) { /* a title glyph's first tile (dsfont.py) */
    return (c & 15) * 2 + (c >> 4) * (COOP_ER_SHEET_W * 2);
}
static int coop_error_t_8(int c) { /* a dialogue glyph's top tile (msgfont.py) */
    return (c / COOP_ER_SHEET_W) * (COOP_ER_SHEET_W * 2) + c % COOP_ER_SHEET_W;
}

/* the title's letters: their places (centred), the sheet read in OBJ VRAM */
static void coop_error_title(const u8 *sheet) {
    int i, x = 0, l, w, n = 0;
    s16 px[COOP_ER_TITLE_MAX];
    for (i = 0; s_error.title[i] != COOP_ER_END && n < COOP_ER_TITLE_MAX; i++) {
        int c = s_error.title[i];
        if (c == COOP_ER_SPACE) {
            x += COOP_ER_SPACE16;
            continue;
        }
        w = coop_error_span(sheet, coop_error_t_16(c), 2, 2, &l);
        px[n] = (s16)(x - l);
        s_error.code[n] = (u16)coop_error_t_16(c);
        n++;
        x += w + COOP_ER_GAP16;
    }
    s_error.n = (u8)n;
    for (i = 0; i < n; i++)
        s_error.x[i] = (s16)(px[i] + (COOP_ER_W - x) / 2);
}

/* a line in the dialogue font, centred, into tile row 2k (and 2k + 1) */
static void coop_error_line(const u8 *font, int k) {
    const u8 *s = s_error.line[k];
    int i, x, w, l, total = 0, t0;
    for (i = 0; s[i] != COOP_ER_END; i++) {
        int c = s[i];
        if (c == COOP_ER_SPACE) {
            total += COOP_ER_SPACE8;
            continue;
        }
        total += coop_error_span(font, coop_error_t_8(c), 1, 2, &l) + COOP_ER_GAP8;
    }
    s_minimap_story_ok = 0;
    for (i = 0; i < (int)sizeof(s_error_line); i++)
        s_error_line[i] = 0;
    x = (COOP_ER_W - total) / 2;
    if (x < 0)
        x = 0;
    for (i = 0; s[i] != COOP_ER_END; i++) {
        int c = s[i], gx, gy;
        if (c == COOP_ER_SPACE) {
            x += COOP_ER_SPACE8;
            continue;
        }
        t0 = coop_error_t_8(c);
        w = coop_error_span(font, t0, 1, 2, &l);
        for (gy = 0; gy < 16; gy++)
            for (gx = 0; gx < w; gx++) {
                int v = coop_error_px(font, t0 + (gy >> 3) * COOP_ER_SHEET_W, l + gx, gy & 7), cx = x + gx;
                u8 *b;
                if (v == 0 || cx < 0 || cx >= COOP_ER_W)
                    continue;
                b = &s_error_line[((gy >> 3) * COOP_ER_SHEET_W + (cx >> 3)) * COOP_ER_TILE_BYTES + (gy & 7) * COOP_ER_ROW_BYTES + ((cx & 7) >> 1)];
                *b = (u8)((cx & 1) ? (*b & COOP_ER_NIB_LO) | (v << 4) : (*b & COOP_ER_NIB_HI) | v);
            }
        x += w + COOP_ER_GAP8;
    }
    DC_FlushRange(s_error_line, sizeof(s_error_line));
    GX_LoadBG1Char(s_error_line, (u32)k * sizeof(s_error_line), sizeof(s_error_line));
    if (s_error_sub == 0)
        GXS_LoadBG1Char(s_error_line, (u32)k * sizeof(s_error_line), sizeof(s_error_line));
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
    if (!s_error.on)
        return 1;
    for (i = 0; i < s_error.n; i++) {
        s32 a = s_error.spin - i * COOP_ER_LAG;
        int y = COOP_ER_TITLE_Y;
        if (!s_error.still && a >= 0 && a < COOP_ER_TURN) {
            y += FX_SinIdx((int)(a >> COOP_ER_IDX_SHIFT)) >> COOP_ER_WAVE_SHIFT;
            any = 1;
        }
        s_error_oam[i * 4 + 0] = (u16)(y & COOP_ER_OAM_Y_MASK);
        s_error_oam[i * 4 + 1] = (u16)((s_error.x[i] & COOP_ER_OAM_X_MASK) | COOP_ER_OAM_16);
        s_error_oam[i * 4 + 2] = (u16)(s_error.code[i] | COOP_ER_OAM_PRIO0);
    }
    if (s_error.still) {
        s_error.still--;
    } else {
        s_error.spin += COOP_ER_STEP;
        if (!any) {
            s_error.still = COOP_ER_STILL;
            s_error.spin = 0;
        }
    }
    DC_FlushRange(s_error_oam, sizeof(s_error_oam));
    GX_LoadOAM(s_error_oam, 0, sizeof(s_error_oam));
    if (s_error_sub == 0)
        GXS_LoadOAM(s_error_oam, 0, sizeof(s_error_oam));
    return 1;
}

#if COOP_NOLS
/* The fonts come from c2d, which a full level has let go (coop_anim.cpp coop_txt_out): read
   alone they would take twice their size from a heap that may have none. So none: a file
   goes through s_error_line (main RAM: VRAM takes no byte stores) into the main BG's
   VRAM above the lines' tiles, copied on as words, and is read from there. */
#define COOP_ER_FONT_AT ((u8 *)HW_BG_VRAM + 0x10000) /* (bank A: the lines' tiles, from 0x4000, end at 0x6820) */
static const u8 *coop_error_font(int id) {
    FSFile f;
    u8 *at = COOP_ER_FONT_AT;
    s32 n;
    open_game_file(&f, (unsigned int)id); /* (no heap: c2d's own handle, or the file alone) */
    do {
        DC_FlushRange(s_error_line, sizeof(s_error_line));
        n = FS_ReadFile(&f, s_error_line, sizeof(s_error_line));
        if (n > 0)
            MI_CpuCopy32(s_error_line, at, ((u32)n + 3) & ~3u);
        at += sizeof(s_error_line);
    } while (n == (s32)sizeof(s_error_line));
    FS_CloseFile(&f);
    return COOP_ER_FONT_AT;
}
#endif
/* the display as ours: BG1 the lines, OBJ the title, on both screens */
static void coop_error_display(void) {
    int i;
#if !COOP_NOLS
    void *f;
#else
    const u8 *f;
#endif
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
    s_error_ink[0] = COOP_ER_WHITE;
    for (i = 1; i < 16; i++)
        s_error_ink[i] = COOP_ER_INK;
    DC_FlushRange(s_error_ink, sizeof(s_error_ink)); /* (the loads are DMA) */
    GX_LoadBGPltt(s_error_ink, 0, sizeof(s_error_ink));
    GXS_LoadBGPltt(s_error_ink, 0, sizeof(s_error_ink));
    GX_LoadOBJPltt(s_error_palette_16, 0, sizeof(s_error_palette_16));
    GXS_LoadOBJPltt(s_error_palette_16, 0, sizeof(s_error_palette_16));
    /* every OAM entry hidden: the title's in s_error_oam, all 128 of both screens written there (an
       entry's two words: attr0 and attr1, attr2 and attr3; GX_LoadOAM's place, HW_OAM, HW_DB_OAM) */
    for (i = 0; i < COOP_ER_TITLE_MAX; i++) {
        s_error_oam[i * 4 + 0] = COOP_ER_OAM_HIDE;
        s_error_oam[i * 4 + 1] = s_error_oam[i * 4 + 2] = s_error_oam[i * 4 + 3] = 0;
    }
    for (i = 0; i < COOP_ER_OAM_N * 2; i++) {
        u32 w = (i & 1) != 0 ? 0 : COOP_ER_OAM_HIDE;
        ((vu32 *)HW_OAM)[i] = w;
        ((vu32 *)HW_DB_OAM)[i] = w;
    }
    /* the map, written there too (GX_LoadBG1Scr's place; VRAM takes halfwords): line k at rows 2k,
       2k + 1 from COOP_ER_LINES_ROW, on both screens but the crash screen's bottom (its own map) */
    {
        vu16 *m = (vu16 *)G2_GetBG1ScrPtr(), *ms = (vu16 *)G2S_GetBG1ScrPtr();
        for (i = 0; i < COOP_ER_MAP_ENTRIES; i++) {
            int row = i / 32 - COOP_ER_LINES_ROW, col = i % 32; /* (elsewhere: the blank tile after the lines) */
            u16 v = (u16)(row >= 0 && row < COOP_ER_LINES_MAX * 2 ? (row >> 1) * (COOP_ER_SHEET_W * 2) + (row & 1) * COOP_ER_SHEET_W + col
                                                                  : COOP_ER_LINES_MAX * COOP_ER_SHEET_W * 2);
            m[i] = v;
            if (s_error_sub == 0)
                ms[i] = v;
        }
    }
    if (s_error_sub != 0) {
        DC_FlushRange((void *)s_error_sub, COOP_ER_MAP_BYTES);
        GXS_LoadBG1Scr(s_error_sub, 0, COOP_ER_MAP_BYTES);
        GXS_LoadBG1Char(g_debug_font_chars, 0, COOP_ER_DEBUG_FONT_BYTES);
    }
    /* a blank tile after the lines (the rest of the map) */
    for (i = 0; i < COOP_ER_TILE_BYTES; i++)
        s_error_line[i] = 0;
    DC_FlushRange(s_error_line, COOP_ER_TILE_BYTES);
    GX_LoadBG1Char(s_error_line, COOP_ER_LINES_MAX * sizeof(s_error_line), COOP_ER_TILE_BYTES);
    if (s_error_sub == 0)
        GXS_LoadBG1Char(s_error_line, COOP_ER_LINES_MAX * sizeof(s_error_line), COOP_ER_TILE_BYTES);
    /* the title's font into both OBJ blocks, its letters placed; the lines drawn */
#if !COOP_NOLS
    f = load_file(COOP_ER_FONT16_FILE);
    if (f != 0) {
        decompress_lz16(f, G2_GetOBJCharPtr());
        decompress_lz16(f, G2S_GetOBJCharPtr());
        deallocate(f);
        coop_error_title((const u8 *)G2_GetOBJCharPtr());
    }
    f = load_file(COOP_ER_FONT8_FILE);
    if (f != 0) {
        for (i = 0; i < COOP_ER_LINES_MAX; i++)
            coop_error_line((const u8 *)f, i);
        deallocate(f);
    }
#else
    f = coop_error_font(COOP_ER_FONT16_FILE);
    decompress_lz16((void *)f, G2_GetOBJCharPtr());
    decompress_lz16((void *)f, G2S_GetOBJCharPtr());
    coop_error_title((const u8 *)G2_GetOBJCharPtr());
    f = coop_error_font(COOP_ER_FONT8_FILE);
    for (i = 0; i < COOP_ER_LINES_MAX; i++)
        coop_error_line(f, i);
#endif
    GX_SetVisiblePlane(GX_PLANEMASK_BG1 | GX_PLANEMASK_OBJ);
    GXS_SetVisiblePlane(GX_PLANEMASK_BG1 | GX_PLANEMASK_OBJ);
    turn_screens_back_on();
    GX_DispOn();
    GXS_DispOn();
}

/* (dead, l71) the version screen's own code (coop_error_ver, coop_error_cat, coop_error_version) in the lobby
   scene's overlay (OV075, fast_mod_build OV_SECTIONS), not resident: its one caller is coop_rm_browse_ui's (rooms.inc,
   there too), and the screen it shows waits for A within it, the lobby still loaded */
#pragma define_section coop_rmui ".coop_rmui" ".coop_rmui_bss" RWX
#pragma section coop_rmui begin
/* "v1.3.4" from a protocol word (COOP_PROTO: a digit a nibble) */
static void coop_error_ver(char *d, u16 v) {
    d[0] = 'v';
    d[1] = (char)('0' + ((v >> 8) & 15));
    d[2] = '.';
    d[3] = (char)('0' + ((v >> 4) & 15));
    d[4] = '.';
    d[5] = (char)('0' + (v & 15));
    d[6] = 0;
}
#pragma section coop_rmui end

/* the screen, for good: the title, up to COOP_ER_LINES_MAX lines under it;
   on the bottom screen the same, or (sub) a text map in the debug font */
extern "C" u8 g_coop_error_up;
u8 g_coop_error_up; /* (coop_stop_x: the HUD's files not loaded again) */
extern dFader_c *g_soft_reset_fader;
extern dFdBrightness_c g_soft_reset_brightness_fader;
/* back to the title (A): the soft reset's way (dScene_c::before_behavior,
   g_soft_reset_pending), its fade already at its end (black, the scene
   destroyed at the next frame, dScDSMT_c next); the screens off meanwhile
   (the scene's VRAM is ours by now). Under a session the game disables the
   soft reset (session_start): none is left (session_leave's). */
static void coop_error_back(dGraph_c::callback_c *was, u8 wd) {
    OSIntrMode ie;
    (void)coop_wm_down_wait(COOP_ER_RADIO_MS);
    s_error.on = 0;
    GX_SetMasterBrightness(COOP_ER_BLACK);
    GXS_SetMasterBrightness(COOP_ER_BLACK);
    GX_DispOff();
    GXS_DispOff();
    ie = OS_DisableInterrupts();
    g_graph_callback = was;
    OS_RestoreInterrupts(ie);
    enable3_d_engines();
    link_set_mode(0);
    g_session_state = 0;
    g_session_abort_requested = 0;
    g_soft_reset_disabled = 0;
    g_soft_reset_brightness_fader.set_to_end();
    g_soft_reset_fader = &g_soft_reset_brightness_fader;
    g_soft_reset_pending = 1;
    g_coop_error_up = 0;
    coop_log(282, 1, 0, 0);
    watchdog_reset_base(&g_watchdog);
    watchdog_set_suspended(&g_watchdog, wd); /* (as it was: off in a level, main_loop.cpp) */
}
static void coop_error_show_back(const char *title, const char *const *lines, int nl, const u16 *sub, int back) {
    OSIntrMode ie;
    int n, up = 0;
    dGraph_c::callback_c *was = g_graph_callback;
    u8 wd;
    CoopErCallback cb; /* (on the stack, which this never leaves: the mods have no static constructors, a static one keeps a null vtable) */
    wd = watchdog_suspend(&g_watchdog); /* (first: the font loads below take longer than its alarm) */
    coop_log(282, 0, 0, 0);
    g_coop_error_up = 1;
    coop_stop_x();
    if (g_sound_initialized)
        Audio::stop_loaded_music_layer1(4);
    ie = OS_DisableInterrupts();
    g_graph_callback = &cb; /* (the vblank: our letters, no commit of the scene's) */
    OS_RestoreInterrupts(ie);
    coop_error_decode(s_error.title, title, COOP_ER_TITLE_MAX);
    for (n = 0; n < COOP_ER_LINES_MAX; n++)
        coop_error_decode(s_error.line[n], n < nl ? lines[n] : 0, COOP_ER_LINE_CHARS);
    s_error_sub = sub;
    s_error.spin = 0;
    s_error.still = 0;
    coop_error_display();
    s_error.on = 1;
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
        if (back && n >= COOP_ER_BACK_AT) {
            if (reg_PAD_KEYINPUT & COOP_ER_KEY_A)
                up = 1; /* (released once: a new press) */
            else if (up)
                break;
        }
    }
    coop_error_back(was, wd);
}
extern "C" void coop_error_show(const char *title, const char *const *lines, int nl, const u16 *sub) {
    coop_error_show_back(title, lines, nl, sub, 0);
}
static void coop_error_screen_back(const char *title, const char *l0, const char *l1, const char *l2, int back) {
    const char *l[3];
    l[0] = l0;
    l[1] = l1;
    l[2] = l2;
    coop_error_show_back(title, l, 3, 0, back);
}
/* 1 while an error screen is up (the freeze watchdog's, coop_crash.cpp) */
extern "C" int coop_error_on(void) { return s_error.on; }

/* the cases, in the game's language (get_language_index: English, French,
   German, Italian, Spanish; the firmware's, as the game's texts) */
extern "C" int get_language_index(void);
#define COOP_ER_LANGS 5
struct CoopErrorText {
    const char *verTitle, *verHost, *verOlder, *verMine, *verUse; /* VERSION MISMATCH */
    const char *lostTitle, *lost0, *lost1, *lost2;              /* CONNECTION LOST */
    const char *friends;                                         /* the lobby's "WAITING FOR FRIENDS..." */
    const char *crTitle, *frTitle, *cr[COOP_ER_CR_LINES];        /* the crash screen (coop_crash.cpp): crash, freeze */
};
/* (UTF-8 escapes: the compiler reads its sources as Shift-JIS; a string is cut where a hex digit follows one) */
static const CoopErrorText s_error_text[COOP_ER_LANGS] = {
    {"VERSION MISMATCH", "Host: ", " or older", "This console: ", "Use the same version everywhere.",
     "CONNECTION LOST", "The host left or is out of range.", "Press A to go back", "to the title screen.",
     "WAITING FOR FRIENDS...",
     "THE GAME CRASHED", "THE GAME FROZE",
     {"Take a photo of both screens and", "report it on GitHub:", "github.com/RoxasYTB/sm64ds-coop", "Then turn the console off and on."}},
    {"MAUVAISE VERSION", "H\xc3\xb4te : ", " ou plus ancienne", "Cette console : ", "Mets la m\xc3\xaame version partout.",
     "CONNEXION PERDUE", "L'h\xc3\xb4te est parti ou hors de port\xc3\xa9" "e.", "Appuie sur A pour revenir",
     "\xc3\xa0 l'\xc3\xa9" "cran titre.", "ATTENTE D'AMIS...",
     "LE JEU A PLANT\xc3\x89", "LE JEU EST BLOQU\xc3\x89",
     {"Prends les deux \xc3\xa9" "crans en photo et", "signale-le sur GitHub :", "github.com/RoxasYTB/sm64ds-coop",
      "Puis \xc3\xa9teins et rallume la console."}},
    {"FALSCHE VERSION", "Host: ", " oder \xc3\xa4lter", "Diese Konsole: ", "\xc3\x9c" "berall dieselbe Version nutzen.",
     "VERBINDUNG GETRENNT", "Der Host ist weg oder au\xc3\x9f" "er Reichweite.", "Dr\xc3\xbc" "cke A, um zum",
     "Titelbild zur\xc3\xbc" "ckzukehren.", "WARTE AUF FREUNDE...",
     "SPIEL ABGEST\xc3\x9cRZT", "SPIEL H\xc3\x84NGT",
     {"Fotografiere beide Bildschirme und", "melde es auf GitHub:", "github.com/RoxasYTB/sm64ds-coop",
      "Dann die Konsole aus- und einschalten."}},
    {"VERSIONE DIVERSA", "Host: ", " o precedente", "Questa console: ", "Usa la stessa versione ovunque.",
     "CONNESSIONE PERSA", "L'host \xc3\xa8 uscito o \xc3\xa8 fuori portata.", "Premi A per tornare",
     "alla schermata del titolo.", "IN ATTESA DI AMICI...",
     "ARRESTO ANOMALO", "GIOCO BLOCCATO",
     {"Fai una foto a entrambi gli schermi", "e segnalalo su GitHub:", "github.com/RoxasYTB/sm64ds-coop",
      "Poi spegni e riaccendi la console."}},
    {"VERSI\xc3\x93N DISTINTA", "Anfitri\xc3\xb3n: ", " o anterior", "Esta consola: ", "Usa la misma versi\xc3\xb3n en todas.",
     "CONEXI\xc3\x93N PERDIDA", "El anfitri\xc3\xb3n se fue o est\xc3\xa1 lejos.", "Pulsa A para volver",
     "a la pantalla de t\xc3\xadtulo.", "ESPERANDO AMIGOS...",
     "EL JUEGO HA FALLADO", "EL JUEGO SE COLG\xc3\x93",
     {"Haz una foto de las dos pantallas y", "av\xc3\xadsanos en GitHub:", "github.com/RoxasYTB/sm64ds-coop",
      "Luego apaga y enciende la consola."}},
};
static const CoopErrorText *coop_error_texts(void) {
    int l = get_language_index();
    return &s_error_text[l >= 0 && l < COOP_ER_LANGS ? l : 0];
}
#pragma section coop_rmui begin /* (dead, l71: the lobby's overlay, as coop_error_ver) */
static int coop_error_cat(char *d, int i, const char *s) {
    while (*s && i < COOP_ER_LINE_CHARS)
        d[i++] = *s++;
    d[i] = 0;
    return i;
}
extern "C" u16 g_coop_proto_want;
/* a host of another version (the rooms, rooms.inc coop_room_found): its version and ours, then
   A to the title as CONNECTION LOST, so that the screen always has a way out */
extern "C" void coop_error_version(u16 host) {
    const CoopErrorText *t = coop_error_texts();
    char v[8], l0[COOP_ER_LINE_CHARS + 1], l1[COOP_ER_LINE_CHARS + 1];
    const char *l[COOP_ER_LINES_MAX];
    int i;
    coop_error_ver(v, host == 0 ? COOP_PROTO_LAST_UNSENT : host); /* (builds before 1.3.4 send 0) */
    i = coop_error_cat(l0, 0, t->verHost);
    i = coop_error_cat(l0, i, v);
    if (host == 0)
        coop_error_cat(l0, i, t->verOlder);
    coop_error_ver(v, g_coop_proto_want);
    i = coop_error_cat(l1, 0, t->verMine);
    coop_error_cat(l1, i, v);
    l[0] = l0;
    l[1] = l1;
    l[2] = t->verUse;
    l[3] = t->lost1; /* (both: the German sentence goes on in the second) */
    l[4] = t->lost2;
    coop_error_show_back(t->verTitle, l, COOP_ER_LINES_MAX, 0, 1); /* (A: the title) */
}
#pragma section coop_rmui end
/* a guest whose host is gone (in a level, in the lobby) */
extern "C" void coop_error_host_lost(void) {
    const CoopErrorText *t = coop_error_texts();
    coop_error_screen_back(t->lostTitle, t->lost0, t->lost1, t->lost2, 1); /* (A: the title) */
}

/* the crash screen (coop_crash.cpp): a crash or a freeze, the details on the
   bottom screen (sub: the debug font's text map) */
extern "C" void coop_error_crash(int freeze, const u16 *sub) {
    const CoopErrorText *t = coop_error_texts();
    coop_error_show(freeze ? t->frTitle : t->crTitle, t->cr, COOP_ER_CR_LINES, sub);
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
#define COOP_LZ_SIZE_SHIFT 8    /* its header: the size above the type byte */
#define COOP_LZ_HDR        4
#define COOP_LZ_FLAG_TOP   0x80
#define COOP_LZ_LEN_SHIFT  4
#define COOP_LZ_LEN_MIN    3
#define COOP_LZ_DISP_HI    15
#define COOP_FONT16_CODES  256  /* the sheet: 16 glyphs a row, 16 rows */
/* (the letters' code and their buffers: in the lobby scene's overlay, ov075,
   tools/fast_mod_build.py OV_SECTIONS: only coop_lobby_link_x's lobby part
   calls coop_lobby_friends, an ENTRY scene alive. Its buffers there too, its
   bss cleared at each load: the slots and the letters made anew at each call,
   the game's lists, s_recruit_text_sprites_by_language, in ov075's data,
   theirs again at each load) */
#pragma define_section coop_rmui ".coop_rmui" ".coop_rmui_bss" RWX
#pragma section coop_rmui begin
static OamEntry s_letter_oam[COOP_FR_MAX];
static OamEntry *s_letter_game[COOP_ER_LANGS]; /* the game's lists, while ours is in */
static u8 s_letter_slot[COOP_FONT16_CODES];
#define COOP_LZ_WIN        4096 /* LZ10: a reference reaches 4 KB back */
/* (here, as the slots, not in the error screen's block with its line and map: ov075 is
   placed before the arena alone, far below it, so its bss costs no resident byte) */
static u8 s_letter_window[COOP_LZ_WIN];
#if COOP_NOLS
/* no lockstep: the stage a block of the root heap while coop_lobby_friends
   writes it (the lobby: no level in). The error screens' line stays
   resident: they open in a level, its heap at its lowest, and the crash
   screen takes nothing from a heap. Room asked first (Memory::allocate
   stops the game when short), the font's file after it; short: the game's text */
#define COOP_FR_ROOM       0x8000 /* (the font's file loaded after: under its 32 KB sheet) */
static u8 *s_letter_stage;
static int coop_letter_take(void) {
    if (Memory::root_heap_ptr->v_max_allocatable_size() < COOP_FR_STAGE + COOP_FR_ROOM)
        return 0;
    s_letter_stage = (u8 *)Memory::allocate(COOP_FR_STAGE, 32, Memory::root_heap_ptr);
    return s_letter_stage != 0;
}
static void coop_letter_give(void) {
    Memory::deallocate(s_letter_stage, Memory::root_heap_ptr);
    s_letter_stage = 0;
}
#else
static u8 s_letter_stage[COOP_FR_STAGE] __attribute__((aligned(32)));
#endif
/* one byte of the font's sheet at p: into its glyph's slot, if one */
static void coop_letter_keep(u32 p, u8 v) {
    u32 t = p / COOP_ER_TILE_BYTES, r = t / COOP_ER_SHEET_W, c = t % COOP_ER_SHEET_W;
    u32 slot = s_letter_slot[(r >> 1) * (COOP_ER_SHEET_W / 2) + (c >> 1)];
    if (slot == COOP_FR_NONE)
        return;
    s_letter_stage[(slot * 2 + (r & 1) * COOP_ER_SHEET_W + (c & 1)) * COOP_ER_TILE_BYTES + p % COOP_ER_TILE_BYTES] = v;
}
static void coop_letter_inflate(const u8 *lz) {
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
                    u8 v = s_letter_window[(p - d) % COOP_LZ_WIN];
                    s_letter_window[p % COOP_LZ_WIN] = v;
                    coop_letter_keep(p++, v);
                }
            } else {
                s_letter_window[p % COOP_LZ_WIN] = *s;
                coop_letter_keep(p++, *s++);
            }
        }
    }
}
/* the lobby's recruit step (coop_native.cpp coop_lobby_link_x): ours in (on)
   or the game's back */
extern "C" void coop_lobby_friends(int on) {
    const u8 *f;
    u8 txt[COOP_FR_MAX + 1];
    int i, n = 0, slots = 0, x = 0, l, lang = get_language_index();
    if (lang < 0 || lang >= COOP_ER_LANGS)
        lang = 0;
    if (!on) {
        if (s_letter_game[lang] != 0 && s_recruit_text_sprites_by_language[lang] == s_letter_oam)
            s_recruit_text_sprites_by_language[lang] = s_letter_game[lang];
        return;
    }
    if (s_recruit_text_sprites_by_language[lang] != s_letter_oam) /* (in already: the tiles again) */
        s_letter_game[lang] = s_recruit_text_sprites_by_language[lang];
    coop_error_decode(txt, s_error_text[lang].friends, COOP_FR_MAX);
    for (i = 0; i < COOP_FONT16_CODES; i++)
        s_letter_slot[i] = COOP_FR_NONE;
    for (i = 0; txt[i] != COOP_ER_END; i++)
        if (txt[i] != COOP_ER_SPACE && s_letter_slot[txt[i]] == COOP_FR_NONE && slots < COOP_FR_SLOTS)
            s_letter_slot[txt[i]] = (u8)slots++;
#if COOP_NOLS
    if (!coop_letter_take())
        return;
#endif
    for (i = 0; i < COOP_FR_STAGE; i++)
        s_letter_stage[i] = 0;
    f = (const u8 *)load_file(COOP_ER_FONT16_FILE);
    if (f == 0) {
#if COOP_NOLS
        coop_letter_give();
#endif
        return;
    }
    coop_letter_inflate(f);
    deallocate((void *)f);
    /* the letters, centred on the wave's x */
    for (i = 0; txt[i] != COOP_ER_END && n < COOP_FR_MAX; i++) {
        int c = txt[i], w;
        if (c == COOP_ER_SPACE || s_letter_slot[c] == COOP_FR_NONE) {
            x += COOP_FR_SPACE;
            continue;
        }
        w = coop_error_span(s_letter_stage, s_letter_slot[c] * 2, 2, 2, &l);
        s_letter_oam[n].attr0 = COOP_FR_Y;
        s_letter_oam[n].attr1 = (u16)(x - l); /* (centred below) */
        s_letter_oam[n].attr2 = (u16)(s_letter_slot[c] * 2);
        s_letter_oam[n].attr3 = 0;
        n++;
        x += w + COOP_FR_GAP;
    }
    if (n == 0) {
#if COOP_NOLS
        coop_letter_give();
#endif
        return;
    }
    for (i = 0; i < n; i++)
        s_letter_oam[i].attr1 = (u16)(((s16)s_letter_oam[i].attr1 - x / 2) & COOP_ER_OAM_X_MASK) | COOP_ER_OAM_16;
    s_letter_oam[n - 1].attr3 = OAM_ATTR3_LAST;
    DC_FlushRange(s_letter_stage, COOP_FR_STAGE);
    GXS_LoadOBJ(s_letter_stage, 0, COOP_FR_STAGE); /* (the copy done on return: the block can go) */
#if COOP_NOLS
    coop_letter_give();
#endif
    s_recruit_text_sprites_by_language[lang] = s_letter_oam;
}
#pragma section coop_rmui end
