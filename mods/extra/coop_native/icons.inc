/* coop_native.cpp's part: the player icons: the minimap, the life icons, the star select. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The minimap's player icons (dMap_c::render). Co-op loads the VS icon sheet
   (arc0 0x8000) at sub OBJ +0x2000 (tiles 0x100..0x1ff, 2D mapping): its
   player icons are Yoshis coloured per AID wearing cap f (3: none). A real
   Yoshi keeps them. A real Mario, Luigi or Wario gets the story minimap icon
   (g_mm_player_icons, dMap_c::render's own story choice), whose tiles are in
   the story sheet (0x0229) only: coop_load_story_heads copies them into tiles
   the VS sheet leaves empty and no level sprite uses:
     Mario head 0x180 (4x4) and the three no-cap hairs 0x192 (10x2): in place;
     Luigi + Wario heads 0x184 (8x4) -> 0x109: drawn with tile - 0x7b
     (0x184, 0x188 and the no-cap lower halves 0x1c4, 0x1c8).
   No room for the story cross-cap overlays (Mario in Luigi's cap...): the
   VS cap of that colour (0x100 + 3f, rows 14/15) is drawn at their place.
   Colours: each one's own VS row (coop_map_player_icon; the life icon too,
   coop_fix_star_sel_icon_x), the other's. The other's icon (small): the story has none, the big one at
   half size. */
#include "engine/render/sprite_oam.h"
#include "engine/render/sprite_attributes.h"
#include "engine/heap/memory_api.h"
#include "nitro/gx/gx_background_control.h"
extern "C" void decompress_lz16(void *src, void *dst);
/* An OAM entry's size in pixels: square 8 16 32 64; wide 16 32 32 64 by 8 8 16 32; tall the other way */
static void coop_object_size(const OamEntry *a, int *w, int *h) {
    int sh = (a->attr0 >> 14) & 3, sz = (a->attr1 >> 14) & 3;
    *w = 8 << sz;
    *h = *w;
    if (sh == 1 || sh == 2) {
        int lo = sz < 2 ? 8 : sz == 2 ? 16 : 32, hi = sz == 0 ? 16 : sz == 3 ? 64 : 32;
        *w = sh == 1 ? hi : lo;
        *h = sh == 1 ? lo : hi;
    }
}
/* The story sheet's player icons, kept here (the VS sheet holds the sub OBJ
   tiles): heads r4-7 c0-11 (48 tiles), caps worn by another r0-3 c9-17 (36),
   no-cap hairs r4-5 c18-27 (20). */
extern "C" {
u16 s_minimap_story[104 * 16] __attribute__((aligned(32))); /* (coop_error.cpp's line too: no map under its screen, the next
                                                              level loads them again) */
u8 s_minimap_story_ok;
}
static u32 s_minimap_key[4], s_minimap_sig[4]; /* each area's (coop_map_player_icon) */
static int coop_minimap_tile(int t) { /* its index in s_minimap_story, -1 */
    int r = (t - 256) >> 5, c = t & 31;
    if (r >= 4 && r < 8 && c < 12)
        return (r - 4) * 12 + c;
    if (r >= 0 && r < 4 && c >= 9 && c <= 17)
        return 48 + r * 9 + c - 9;
    if (r >= 4 && r < 6 && c >= 18 && c <= 27)
        return 84 + (r - 4) * 10 + c - 18;
    return -1;
}
/* the castle key's map icon (dim and bright): the VS sheet co-op shows has
   none, its tiles 0x112.. are blank; the story sheet's key, in VS palette
   row 15's gold ramp (the VS star's), dim at 0x112, bright at 0x116 */
#include "engine/render/sprite_attributes.h"
static void coop_key_icon(const u16 *s) {
    static const u8 dim[7] = {0, 1, 12, 10, 9, 8, 7}, hi[7] = {0, 2, 12, 12, 13, 13, 14};
    static const u16 tl[4] = {274, 275, 306, 307};
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    int i, k, n;
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 16; k++) {
            u16 v = s[(tl[i] - 256) * 16 + k], a = 0, b = 0;
            for (n = 0; n < 16; n += 4) {
                int c = (v >> n) & 15;
                if (c > 6)
                    c = 0;
                a |= (u16)(dim[c] << n);
                b |= (u16)(hi[c] << n);
            }
            obj[tl[i] * 16 + k] = a;
            obj[(tl[i] + 4) * 16 + k] = b;
        }
    }
    g_oam::g_mm_star_keys[0]->attr2 = 61714;
    g_oam::g_mm_star_keys[1]->attr2 = 61718;
}
static void coop_load_story_heads(void) {
    void *h;
    u16 *s;
    int i, k, t;
    s_minimap_key[0] = s_minimap_key[1] = s_minimap_key[2] = s_minimap_key[3] = 0; /* (a new VS sheet: drawn again) */
    if (!coop_get_sync()->storyPalOk)
        return;
    h = load_file(553); /* d_2d_btm_icon_ncg.bin: the story sheet (LZ, 0x2000 bytes) */
    if (h == 0)
        return;
    s = (u16 *)Memory::allocate(8192);
    if (s != 0) {
        decompress_lz16(h, s);
        for (t = 256; t < 512; t++)
            if ((i = coop_minimap_tile(t)) >= 0)
                for (k = 0; k < 16; k++)
                    s_minimap_story[i * 16 + k] = s[(t - 256) * 16 + k];
        s_minimap_story_ok = 1;
        coop_key_icon(s);
        Memory::deallocate(s);
    }
    deallocate(h);
}
extern "C" void coop_stats_draw(void);
static void coop_vs_palette_load(void);
static OamEntry *s_story_cap_icons[3]; /* g_mm_cap_icons as ov002 loads it (coop_hud_retail) */
extern "C" void coop_fix_life_icon_heads(void) {
    if (g_oam::g_mm_cap_icons[0] != g_oam::g_mm_vs_cap_icons[0])
        MI_CpuCopy32(g_oam::g_mm_cap_icons, s_story_cap_icons, sizeof(s_story_cap_icons));
    coop_fix_life_icon();
    coop_vs_palette_load();
    coop_load_story_heads();
    coop_net_load(); /* the link icon's tiles (coop_net.cpp) */
}
/* Each non-Yoshi player's icon, made here: the story icon of what it is and
   wears (g_mm_player_icons: the head in its own story row, a cap worn from
   another in that one's row) drawn into one 32x32 sprite of one palette row,
   its own VS row: its character's story colours, the cap's colours in the
   indices its head icons leave unused (a colour the row has already is
   shared; none left: the nearest). So every character in every cap (and
   none) shows in its colours with one row a player, whoever else is there.
   Areas, one a non-Yoshi in slot order (one character a player: three at
   most): 4x4 tiles the VS sheet leaves blank (and the key, the stats glyphs
   do not use): 0x180, 0x10d, 0x109, 0x190. */
static const u16 s_minimap_area[4] = {384, 269, 265, 400};
/* the head's pixels (low nibble); above, our cap apart (coop_minimap_cap_row), or with none apart
   16 on a pixel of the head's own colours */
#define s_minimap_px s_scratch.px /* (eggs.inc's block, the red palette's too: each one call's) */
static u8 s_minimap_cap_row;         /* its VS row, 0: none */
static u16 s_minimap_palette[4][16]; /* each area's row */
static u16 s_minimap_use[3];     /* the story indices each character's own icons use (0: not known yet) */
#define COOP_OAM_CHAR_NAME 0x3ff /* attr2: the character name (its first tile) */
#define COOP_OAM_X         0x1ff /* attr1: x */
static u16 coop_icon_use(const OamEntry *s, int ch) { /* the story indices an icon's head pieces use (its own row) */
    int n, w, h, xx, yy;
    u16 u = 1;
    for (n = 0; n < 3; n++) {
        int t = s[n].attr2 & COOP_OAM_CHAR_NAME;
        if ((s[n].attr2 >> GX_OAM_ATTR2_CPARAM_SHIFT) == 10 + ch) {
            coop_object_size(&s[n], &w, &h);
            for (yy = 0; yy < h; yy++)
                for (xx = 0; xx < w; xx++) {
                    int m = coop_minimap_tile(t + (yy >> 3) * 32 + (xx >> 3));
                    if (m >= 0)
                        u |= (u16)(1 << ((s_minimap_story[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15));
                }
        }
        if (s[n].attr3 == 65535)
            break;
    }
    return u;
}
static u16 coop_minimap_use(int ch) { /* its four icons' head pieces (its own row) */
    int f;
    u16 u = 1;
    if (s_minimap_use[ch] != 0)
        return s_minimap_use[ch];
    for (f = 0; f < 4; f++)
        u |= coop_icon_use(g_oam::g_mm_player_icons[ch * 4 + f], ch);
    return s_minimap_use[ch] = u;
}
static int coop_minimap_near_d(const volatile u16 *pal, u16 c, int *dist) {
    int j, best = 1, bd = S32_MAX;
    for (j = 1; j < 16; j++) {
        int dr = (int)(pal[j] & 31) - (int)(c & 31), dg = (int)((pal[j] >> 5) & 31) - (int)((c >> 5) & 31),
            db = (int)((pal[j] >> 10) & 31) - (int)((c >> 10) & 31), d = dr * dr + dg * dg + db * db;
        if (d < bd) {
            bd = d;
            best = j;
        }
    }
    if (dist != 0)
        *dist = bd;
    return best;
}
static int coop_minimap_near(const u16 *pal, u16 c) { return coop_minimap_near_d(pal, c, 0); }
/* Our own icon with another's cap (issue #27): our row is the life icon's too,
   which keeps the character's own cap as alone (power_meter.cpp
   render_life_count: g_life_icons[m_character]), and a head's colours leave no
   room for a cap's. The cap goes in a sprite of its own above the head, in the
   spare area, in the VS cap row (14, 15) whose colours are the nearest to it
   (row 14 has Luigi's greens and Mario's reds, row 15 Wario's yellows). */
#define COOP_MINIMAP_CAP_AREA 3 /* (three non-Yoshis at most: areas 0..2) */
#define COOP_VS_CAP_ROW_A     14
#define COOP_VS_CAP_ROW_B     15
static int coop_minimap_cap_row(const OamEntry *s, int form, const u16 *story) {
    u16 u = coop_icon_use(s, form);
    int r, v, d, best = COOP_VS_CAP_ROW_A, bd = S32_MAX;
    for (r = COOP_VS_CAP_ROW_A; r <= COOP_VS_CAP_ROW_B; r++) {
        int e = 0;
        for (v = 1; v < 16; v++)
            if (u >> v & 1) {
                coop_minimap_near_d((const volatile u16 *)(HW_DB_OBJ_PLTT + r * 32), story[form * 16 + v], &d);
                e += d;
            }
        if (e < bd) {
            bd = e;
            best = r;
        }
    }
    return best;
}
static void coop_minimap_put(int area, int sh) { /* (sh: 0 the head, 4 the cap apart) */
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    int xx, yy;
    for (yy = 0; yy < 32; yy++)
        for (xx = 0; xx < 32; xx += 4) {
            u32 q = *(const u32 *)&s_minimap_px[yy * 32 + xx] >> sh & 0x0f0f0f0f;
            q |= q >> 4;
            obj[(s_minimap_area[area] + (yy >> 3) * 32 + (xx >> 3)) * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] =
                (u16)((q & 0xff) | (q >> 8 & 0xff00));
        }
}
/* cap_row: 0, or the cap's pieces apart (COOP_MINIMAP_CAP_AREA, in VS row cap_row's nearest colours) */
static void coop_minimap_compose(int area, const OamEntry *s, int own, const u16 *story, int cap_row) {
    u16 *pal = s_minimap_palette[area], use = coop_minimap_use(own), taken;
    u8 map[3][16];
    int n, k, w, h, xx, yy;
    MI_CpuClear8(s_minimap_px, sizeof(s_minimap_px));
    MI_CpuFill8(map, 255, sizeof(map));
    for (k = 0; k < 16; k++)
        pal[k] = story[own * 16 + k];
    taken = use;
    for (n = 0; n < 2 && s[n].attr3 != 65535; n++)
        ;
    for (k = n; k >= 0; k--) { /* the last entry is the bottom one */
        int t = s[k].attr2 & COOP_OAM_CHAR_NAME, row = (s[k].attr2 >> GX_OAM_ATTR2_CPARAM_SHIFT) - 10, mine;
        int ax = s[k].attr1 & COOP_OAM_X, ay = s[k].attr0 & U8_MAX;
        if (row < 0 || row > 2)
            row = own;
        mine = row == own;
        coop_object_size(&s[k], &w, &h);
        if (ax >= 256)
            ax -= 512;
        if (ay >= 128)
            ay -= 256;
        for (yy = 0; yy < h; yy++)
            for (xx = 0; xx < w; xx++) {
                int cx = ax + 16 + xx, cy = ay + 16 + yy, m = coop_minimap_tile(t + (yy >> 3) * 32 + (xx >> 3)), v, j;
                u8 *o;
                if (m < 0 || cx < 0 || cx >= 32 || cy < 0 || cy >= 32)
                    continue;
                o = &s_minimap_px[cy * 32 + cx];
                v = (s_minimap_story[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15;
                if (v == 0)
                    continue;
                if (cap_row != 0 && !mine) { /* the cap, apart: VS row cap_row's nearest */
                    if ((j = map[row][v]) == 255)
                        map[row][v] = (u8)(j = coop_minimap_near_d((const volatile u16 *)(HW_DB_OBJ_PLTT + cap_row * 32),
                                                                   story[row * 16 + v], 0));
                    *o = (u8)((*o & 15) | j << 4);
                    continue;
                }
                if (!mine && (*o & 16)) /* (the head's own colours above the cap) */
                    continue;
                if (mine)
                    j = v;
                else if ((j = map[row][v]) == 255) { /* a cap colour: one the row has, a free index, the nearest */
                    u16 c = story[row * 16 + v];
                    for (j = 1; j < 16 && pal[j] != c; j++)
                        ;
                    if (j == 16) {
                        for (j = 15; j >= 1 && (taken >> j & 1); j--)
                            ;
                        if (j >= 1) {
                            pal[j] = c;
                            taken |= (u16)(1 << j);
                        } else
                            j = coop_minimap_near(pal, c);
                    }
                    map[row][v] = (u8)j;
                }
                *o = (u8)((*o & 0xf0) | j | (mine && cap_row == 0 ? 16 : 0));
            }
    }
    coop_minimap_put(area, 0);
    if (cap_row != 0)
        coop_minimap_put(COOP_MINIMAP_CAP_AREA, 4);
}
static u32 coop_minimap_sig(int area) { /* (the VS sheet loaded again over it: its tile r1 c1) */
    volatile u32 *t = (volatile u32 *)(HW_DB_OBJ_VRAM + (s_minimap_area[area] + 33) * 32);
    u32 v = 0;
    int k;
    for (k = 0; k < 8; k++)
        v = v * 31 + t[k];
    return v;
}
/* Palette rows: aid a's VS Yoshi row is 13 (aid 0) or 9 + a (coop_fix_life_icon).
   A non-Yoshi's icon goes in its own VS row (its Yoshi icon is not shown),
   its composed colours (coop_minimap_compose); a Yoshi's row gets its VS colours
   back each frame (another console's player may have been a Mario in it).
   Our row is the life icon's too (coop_fix_star_sel_icon_x: s_minimap_our, the same
   story colours where the head icons use them). */
static u16 s_minimap_our[16];
static u8 s_minimap_our_ok; /* s_minimap_our is our non-Yoshi's row this level */
static u16 s_vs_palette[4][16]; /* rows 10..13 as coop_fix_life_icon leaves them */
static u8 s_vs_palette_ok;
static int coop_vs_row(int aid) { return (aid & 3) == 0 ? 13 : 9 + (aid & 3); }
static void coop_vs_palette_load(void) { /* (d_2d_battle_btm_icon_ncl.bin, rows 9..15: d_meter loads it in co-op) */
    u16 *h = (u16 *)load_file(32769);
    int r, i;
    if (h == 0)
        return;
    for (r = 10; r <= 13; r++)
        for (i = 0; i < 16; i++)
            s_vs_palette[r - 10][i] = h[(r - 9) * 16 + i];
    for (r = 10; r <= 13; r++) { /* (coop_fix_life_icon's scale colours: every Yoshi's red-orange) */
        s_vs_palette[r - 10][14] = 1343;  /* GX_RGB(31, 9, 1) */
        s_vs_palette[r - 10][15] = 12863; /* GX_RGB(31, 17, 12) */
    }
    s_vs_palette_ok = 1;
    deallocate(h);
}
static int coop_minimap_shown(int s) { /* slot s's player may be on this map */
    if (g_players[s] == 0)
        return 0;
    if (s == 0)
        return 1;
    if (coop_native() && !coop_native_running())
        return 0;
    return !s_four || coop_sync_has_slot(s);
}
static void coop_row_put(int row, const u16 *pal) {
    volatile u16 *sub = (volatile u16 *)(HW_DB_OBJ_PLTT + row * 32);
    int k;
    for (k = 0; k < 16; k++)
        sub[k] = pal[k];
}
void coop_map_player_icon(int slot, int x, int y, int big) {
#if COOP_PERF
    if (slot == 0 && big)
        coop_perf_draw();
#endif
    if (big)
        coop_net_draw(); /* the link icon (coop_net.cpp) */
#if COOP_STATS
    if (slot == 0 && big)
        coop_stats_draw(); /* FPS and PING under the lives (coop_stats.cpp) */
#endif
    daPly_c *p = g_players[slot];
    CoopSync *sy = coop_get_sync();
    /* the character it really is (m_character) and the cap it wears (create_param) */
    int ch = p->m_character & 3, form = p->create_param & 3, aid = coop_color_aid(slot) & 3, nocap, row;
    int heads, area, s;
    OamEntry l[2];
    u32 key;
    if (!coop_minimap_shown(slot))
        return; /* the other player is elsewhere (hidden here), or (3-4 players) out of the session's plan */
    /* Its area: the one its head is in, else one no shown non-Yoshi's head is in. A player gone frees its
       area, and no other head moves: a head written at once over a gone one's area showed in its colours for a
       frame, under the frame before's OAM (a Mario ending his level: Luigi's head in Mario's row) */
    for (area = 0; area < 4 && (s_minimap_key[area] & 0x80000300u) != (0x80000000u | (u32)slot << 8); area++)
        ;
    if (area == 4)
        for (area = 0; area < 4; area++) {
            s = s_minimap_key[area] >> 8 & 3;
            if ((s32)s_minimap_key[area] >= 0 || !coop_minimap_shown(s) || (g_players[s]->m_character & 3) == 3)
                break;
        }
    heads = sy->storyPalOk && s_minimap_story_ok && area < 4;
    {   /* (log 62 on a change: what the icon shows) */
        static u8 s_map_last[COOP_MAX_PLAYERS];
        u8 v = (u8)(0x80 | ch << 4 | form << 2 | heads);
        if (s_map_last[slot & 3] != v) {
            s_map_last[slot & 3] = v;
            coop_log(62, slot, ch * 10 + form, heads);
        }
    }
    if (ch == 3 || !heads) {
        /* a Yoshi: its VS head in its colour, with the cap it wears (3: none);
           (no story heads loaded: the same for the others) */
        if (s_vs_palette_ok)
            coop_row_put(coop_vs_row(aid), s_vs_palette[coop_vs_row(aid) - 10]);
        if (slot == 0)
            s_minimap_our_ok = 0;
        g_oam::render_sub(big ? g_oam::g_mm_vs_player_icons[aid * 4 + form] : g_oam::g_mm_vs_player_icons_s[aid * 4 + form], x, y, -1, 2);
        return;
    }
    /* The story's icon, composed (coop_minimap_compose), in its own VS row */
    nocap = p->has_no_cap() != 0;
    row = coop_vs_row(aid);
    key = 0x80000000u | (u32)slot << 8 | (u32)ch << 4 | (u32)form << 2 | (u32)nocap;
    if (s_minimap_key[area] != key || s_minimap_sig[area] != coop_minimap_sig(area)) {
        /* (issue #27) a cap of another's. Another player's icon: its row the cap's
           colours, the head's fitted in (in the head's row, the cap's green had
           none free and took the nearest red: Luigi's cap on Mario showed as his
           own). Ours: the head in its own colours (the life icon's), the cap
           apart above it (coop_minimap_cap_row). */
        const OamEntry *e = g_oam::g_mm_player_icons[nocap ? ch * 4 + 3 : ch * 4 + form];
        int cross = !nocap && form != ch && form < 3, ours = cross && slot == 0;
        int cap = ours ? coop_minimap_cap_row(e, form, sy->storyPal) : 0;
        if (slot == 0)
            s_minimap_cap_row = (u8)cap;
        coop_minimap_compose(area, e, cross && !ours ? form : ch, sy->storyPal, cap);
        s_minimap_key[area] = key;
        s_minimap_sig[area] = coop_minimap_sig(area);
    }
    coop_row_put(row, s_minimap_palette[area]);
    if (slot == 0) {
        coop_copy(s_minimap_palette[area], s_minimap_our, sizeof(s_minimap_our));
        s_minimap_our_ok = 1;
    }
    s = 0;
    if (slot == 0 && s_minimap_cap_row != 0) { /* our cap, above the head */
        l[0].attr0 = 240;
        l[0].attr1 = 33264;
        l[0].attr2 = (u16)(s_minimap_cap_row << 12 | s_minimap_area[COOP_MINIMAP_CAP_AREA]);
        l[0].attr3 = 0;
        s = 1;
    }
    l[s].attr0 = 240;
    l[s].attr1 = 33264; /* 32x32 at -16, -16 */
    l[s].attr2 = (u16)(row << 12 | s_minimap_area[area]);
    l[s].attr3 = 65535;
    if (big)
        g_oam::render_sub(l, x, y, -1, 2);
    else
        g_oam::render(1, l, x, y, -1, 2, 5461, 5461, 0, -1); /* 3/4: 24 px */
}
/* Every frame (coop_fix_star_sel_icon, mods/wbt_context.cpp): the shown
   character's life icon colours. Yoshi: this player's VS row p (the star
   select reloads the story palettes: row p back); Mario, Luigi, Wario: their
   story row, in row p on both engines, which their icons are given (it was
   row 11: aid 2's VS row with four players, a blue Yoshi in a Mario's colours). */
extern "C" u8 sWbtBssTail[];
extern "C" OamEntry g_life_icon_wario[], g_life_icon_mario[], g_life_icon_luigi[];
#if COOP_DEBUG
static void coop_lab_tick(void);
extern "C" void coop_crash_test(u32 kind);
#endif
/* A level change asked during the scene's fade (an arrival's fade-in): load_level
   stops the colour fade where it is (dScene_c::set_and_stop_color_fader). The
   stage's behavior waits for the fade at its start, the scene's for it at its
   end, and neither comes: the console stays in the level for good, its player
   frozen (the stage ending), every later level change refused (a join in
   progress: the lab's cmd 3 sent 46 frames into the hall's fade-in). After
   COOP_FADE_STUCK_FRAMES so, the fade goes back to its start: the stage then
   takes the change (log 269: the fade's point, the level asked). */
#include "engine/display/screen_fader.h"
extern "C" dFader_c *g_scene_fader; /* the scene's fade (dScene_c::set_faders) */
#define COOP_FADE_STUCK_FRAMES 10
#define COOP_FADE_RESUME_FRAMES 30 /* (the scene's own fade: scene_base.cpp SCENE_FADE_FRAMES) */
static u8 s_fade_stuck;
extern "C" u8 g_coop_fade_unstick_n; /* (its count, for the gates of a build with no journal: lean, release) */
u8 g_coop_fade_unstick_n;
static void coop_fade_unstick(void) {
    dFader_c *f = g_scene_fader;
    if (g_next_sublevel < 0 || f == 0 || f->speed != 0 || !f->is_between_start_and_end() ||
        g_current_scene == 0 || g_current_scene->actor_id_value != PROFILE_STAGE) {
        s_fade_stuck = 0;
        return;
    }
    if (++s_fade_stuck < COOP_FADE_STUCK_FRAMES)
        return;
    s_fade_stuck = 0;
    g_coop_fade_unstick_n++;
    coop_log(269, f->curr_interp, g_next_sublevel, 0);
    (void)f->set_backward_time(COOP_FADE_RESUME_FRAMES, 0);
}
extern "C" void coop_fix_star_sel_icon_x(void) {
    int i, p = sWbtBssTail[32], ch, star;
    CoopSync *sy = coop_get_sync();
    coop_fade_unstick(); /* (every frame, every scene) */
#if COOP_DEBUG
    coop_lab_tick(); /* (every frame, every scene: the lab's mailbox) */
#endif
    star = g_current_scene != 0 && *(u16 *)((u8 *)g_current_scene + 12) == 4;
    if (!star && g_players[0] == 0)
        return; /* (menus: not our palettes) */
    if (p < 10 || p > 13)
        return;
    ch = g_players[0] != 0 && !star ? g_players[0]->m_character & 3 : g_save_block.file.m_character & 3;
    if (ch == 3) {
        if (star)
            for (i = 0; i < 8; i++)
                ((volatile u32 *)(HW_OBJ_PLTT + p * 32))[i] = ((u32 *)(sWbtBssTail + 0))[i];
        return;
    }
    if (!sy->storyPalOk)
        return;
    for (i = 0; i < 16; i++) {
        /* the life icon (main engine): the character's own story colours, its own
           cap, as alone (issue #27: power_meter.cpp render_life_count draws
           g_life_icons[m_character], whatever cap it wears); the bottom screen's
           row is the minimap's (in a level: another's cap there, as alone too) */
        u16 own = sy->storyPal[ch * 16 + i];
        ((volatile u16 *)(HW_OBJ_PLTT + p * 32))[i] = own;
        ((volatile u16 *)(HW_DB_OBJ_PLTT + p * 32))[i] = !star && s_minimap_our_ok ? s_minimap_our[i] : own;
    }
    {
        OamEntry *l = ch == 0 ? g_life_icon_mario : ch == 1 ? g_life_icon_luigi : g_life_icon_wario;
        for (i = 0; i < 4; i++)
            l[i].attr2 = (u16)((l[i].attr2 & (u16)~GX_OAM_ATTR2_CPARAM_MASK) | (p << GX_OAM_ATTR2_CPARAM_SHIFT));
    }
}
/* Issue #28: the co-op HUD left on once the co-op stops in a level ("practice
   alone": the first level loads under the session; a guest that left). The
   life icons back in their story rows (Mario 10, Luigi 11, Wario 12, Yoshi 13:
   row p was the next level's Yoshi green), and in a level the story sheet and
   palettes d_meter loads alone (the minimap's own heads, not the VS sheet's caps). */
extern "C" u16 g_life_icon_yoshi[];
extern "C" void GX_LoadOBJPltt(const void *, unsigned int, unsigned int);
extern "C" void GXS_LoadOBJPltt(const void *, unsigned int, unsigned int);
extern "C" void coop_hud_retail(int sheets) {
    static OamEntry *const life[3] = {g_life_icon_mario, g_life_icon_luigi, g_life_icon_wario};
    void *h;
    int i, c;
    if (sWbtBssTail[32] == 0)
        return; /* (no co-op HUD loaded since boot) */
    sWbtBssTail[32] = 0; /* (coop_fix_star_sel_icon_x: off) */
    for (c = 0; c < 3; c++)
        for (i = 0; i < 4; i++)
            life[c][i].attr2 = (u16)((life[c][i].attr2 & (u16)~GX_OAM_ATTR2_CPARAM_MASK) | ((10 + c) << GX_OAM_ATTR2_CPARAM_SHIFT));
    for (i = 0; i < 2; i++)
        g_life_icon_yoshi[i * 4 + 2] = (u16)((g_life_icon_yoshi[i * 4 + 2] & (u16)~GX_OAM_ATTR2_CPARAM_MASK) | (13 << GX_OAM_ATTR2_CPARAM_SHIFT));
    if (!sheets || g_players[0] == 0)
        return;
    if (s_story_cap_icons[0] != 0 && g_oam::g_mm_cap_icons[0] == g_oam::g_mm_vs_cap_icons[0])
        MI_CpuCopy32(s_story_cap_icons, g_oam::g_mm_cap_icons, sizeof(s_story_cap_icons));
    if ((h = load_file(553)) != 0) { /* d_2d_btm_icon_ncg.bin */
        decompress_lz16(h, (u8 *)G2S_GetOBJCharPtr() + 0x2000);
        deallocate(h);
    }
    if ((h = load_file(554)) != 0) { /* d_2d_btm_icon_ncl.bin */
        GXS_LoadOBJPltt(h, 0x120, 0xE0);
        deallocate(h);
    }
    if ((h = load_file(0x980f)) != 0) { /* d_2d_upr_icon_p_ncl.bin */
        GX_LoadOBJPltt(h, 0x120, 0xE0);
        deallocate(h);
    }
}
