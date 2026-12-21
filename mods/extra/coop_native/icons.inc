/* coop_native.cpp's part: the player icons: the minimap, the life icons, the star select. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The minimap's player icons (dMap_c::render). Co-op loads the VS icon sheet
   (arc0 0x8000) at sub OBJ +0x2000 (tiles 0x100..0x1ff, 2D mapping): its
   player icons are Yoshis coloured per AID wearing cap f (3: none). A real
   Yoshi keeps them. A real Mario, Luigi or Wario gets the story minimap icon
   (g_mm_player_icons, dMap_c::render's own story choice), whose tiles are in
   the story sheet (0x0229) only: Coop_LoadStoryHeads copies them into tiles
   the VS sheet leaves empty and no level sprite uses:
     Mario head 0x180 (4x4) and the three no-cap hairs 0x192 (10x2): in place;
     Luigi + Wario heads 0x184 (8x4) -> 0x109: drawn with tile - 0x7b
     (0x184, 0x188 and the no-cap lower halves 0x1c4, 0x1c8).
   No room for the story cross-cap overlays (Mario in Luigi's cap...): the
   VS cap of that colour (0x100 + 3f, rows 14/15) is drawn at their place.
   Colours: each one's own VS row (Coop_MapPlayerIcon; the life icon too,
   Coop_FixStarSelIconX), the other's. The other's icon (small): the story has none, the big one at
   half size. */
#include "engine/render/sprite_oam.h"
#include "engine/render/sprite_attributes.h"
#include "engine/heap/memory_api.h"
extern "C" void decompress_lz16(void *src, void *dst);
/* An OAM entry's size in pixels: square 8 16 32 64; wide 16 32 32 64 by 8 8 16 32; tall the other way */
static void Coop_ObjSize(const OamEntry *a, int *w, int *h) {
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
static u16 sMmStory[104 * 16];
static u8 sMmStoryOk;
static u32 sMmKey[4], sMmSig[4]; /* each area's (Coop_MapPlayerIcon) */
static int Coop_MmTile(int t) { /* its index in sMmStory, -1 */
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
static void Coop_KeyIcon(const u16 *s) {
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
static void Coop_LoadStoryHeads(void) {
    void *h;
    u16 *s;
    int i, k, t;
    sMmKey[0] = sMmKey[1] = sMmKey[2] = sMmKey[3] = 0; /* (a new VS sheet: drawn again) */
    if (!Coop_GetSync()->storyPalOk)
        return;
    h = load_file(553); /* d_2d_btm_icon_ncg.bin: the story sheet (LZ, 0x2000 bytes) */
    if (h == 0)
        return;
    s = (u16 *)Memory::allocate(8192);
    if (s != 0) {
        decompress_lz16(h, s);
        for (t = 256; t < 512; t++)
            if ((i = Coop_MmTile(t)) >= 0)
                for (k = 0; k < 16; k++)
                    sMmStory[i * 16 + k] = s[(t - 256) * 16 + k];
        sMmStoryOk = 1;
        Coop_KeyIcon(s);
        Memory::deallocate(s);
    }
    deallocate(h);
}
extern "C" void Coop_StatsDraw(void);
static void Coop_VsPalLoad(void);
extern "C" void Coop_FixLifeIconHeads(void) {
    Coop_FixLifeIcon();
    Coop_VsPalLoad();
    Coop_LoadStoryHeads();
    Coop_NetLoad(); /* the link icon's tiles (coop_net.cpp) */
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
static const u16 sMmArea[4] = {384, 269, 265, 400};
static u8 sMmPx[32 * 32];
static u16 sMmPal[4][16]; /* each area's row */
static u16 sMmUse[3];     /* the story indices each character's own icons use (0: not known yet) */
static u16 Coop_MmUse(int ch) { /* its four icons' head pieces (its own row) */
    int f, n, k, w, h, xx, yy;
    u16 u = 1;
    if (sMmUse[ch] != 0)
        return sMmUse[ch];
    for (f = 0; f < 4; f++) {
        const OamEntry *s = g_oam::g_mm_player_icons[ch * 4 + f];
        for (n = 0; n < 3; n++) {
            int t = s[n].attr2 & 0x3ff;
            if ((s[n].attr2 >> 12) == 10 + ch) {
                Coop_ObjSize(&s[n], &w, &h);
                for (yy = 0; yy < h; yy++)
                    for (xx = 0; xx < w; xx++) {
                        int m = Coop_MmTile(t + (yy >> 3) * 32 + (xx >> 3));
                        if (m >= 0)
                            u |= (u16)(1 << ((sMmStory[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15));
                    }
            }
            if (s[n].attr3 == 65535)
                break;
        }
    }
    return sMmUse[ch] = u;
}
static int Coop_MmNear(const u16 *pal, u16 c) {
    int j, best = 1, bd = S32_MAX;
    for (j = 1; j < 16; j++) {
        int dr = (int)(pal[j] & 31) - (int)(c & 31), dg = (int)((pal[j] >> 5) & 31) - (int)((c >> 5) & 31),
            db = (int)((pal[j] >> 10) & 31) - (int)((c >> 10) & 31), d = dr * dr + dg * dg + db * db;
        if (d < bd) {
            bd = d;
            best = j;
        }
    }
    return best;
}
static void Coop_MmCompose(int area, const OamEntry *s, int own, const u16 *story) {
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    u16 *pal = sMmPal[area], use = Coop_MmUse(own), taken;
    static u8 ownpx[32 * 32]; /* (a pixel of the head's own colours) */
    u8 map[3][16];
    int n, k, w, h, xx, yy;
    MI_CpuClear8(sMmPx, sizeof(sMmPx));
    MI_CpuClear8(ownpx, sizeof(ownpx));
    MI_CpuFill8(map, 255, sizeof(map));
    for (k = 0; k < 16; k++)
        pal[k] = story[own * 16 + k];
    taken = use;
    for (n = 0; n < 2 && s[n].attr3 != 65535; n++)
        ;
    for (k = n; k >= 0; k--) { /* the last entry is the bottom one */
        int t = s[k].attr2 & 0x3ff, row = (s[k].attr2 >> 12) - 10, mine;
        int ax = s[k].attr1 & 0x1ff, ay = s[k].attr0 & U8_MAX;
        if (row < 0 || row > 2)
            row = own;
        mine = row == own;
        Coop_ObjSize(&s[k], &w, &h);
        if (ax >= 256)
            ax -= 512;
        if (ay >= 128)
            ay -= 256;
        for (yy = 0; yy < h; yy++)
            for (xx = 0; xx < w; xx++) {
                int cx = ax + 16 + xx, cy = ay + 16 + yy, m = Coop_MmTile(t + (yy >> 3) * 32 + (xx >> 3)), v, j;
                if (m < 0 || cx < 0 || cx >= 32 || cy < 0 || cy >= 32)
                    continue;
                v = (sMmStory[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15;
                if (v == 0 || (!mine && ownpx[cy * 32 + cx])) /* (the head's own colours above the cap) */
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
                            j = Coop_MmNear(pal, c);
                    }
                    map[row][v] = (u8)j;
                }
                sMmPx[cy * 32 + cx] = (u8)j;
                ownpx[cy * 32 + cx] = (u8)mine;
            }
    }
    for (yy = 0; yy < 32; yy++)
        for (xx = 0; xx < 32; xx += 4) {
            const u8 *q = &sMmPx[yy * 32 + xx];
            obj[(sMmArea[area] + (yy >> 3) * 32 + (xx >> 3)) * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] =
                (u16)(q[0] | q[1] << 4 | q[2] << 8 | q[3] << 12);
        }
}
static u32 Coop_MmSig(int area) { /* (the VS sheet loaded again over it: its tile r1 c1) */
    volatile u32 *t = (volatile u32 *)(HW_DB_OBJ_VRAM + (sMmArea[area] + 33) * 32);
    u32 v = 0;
    int k;
    for (k = 0; k < 8; k++)
        v = v * 31 + t[k];
    return v;
}
/* Palette rows: aid a's VS Yoshi row is 13 (aid 0) or 9 + a (Coop_FixLifeIcon).
   A non-Yoshi's icon goes in its own VS row (its Yoshi icon is not shown),
   its composed colours (Coop_MmCompose); a Yoshi's row gets its VS colours
   back each frame (another console's player may have been a Mario in it).
   Our row is the life icon's too (Coop_FixStarSelIconX: sMmOur, the same
   story colours where the head icons use them). */
static u16 sMmOur[16];
static u8 sMmOurOk; /* sMmOur is our non-Yoshi's row this level */
static u16 sVsPal[4][16]; /* rows 10..13 as Coop_FixLifeIcon leaves them */
static u8 sVsPalOk;
static int Coop_VsRow(int aid) { return (aid & 3) == 0 ? 13 : 9 + (aid & 3); }
static void Coop_VsPalLoad(void) { /* (d_2d_battle_btm_icon_ncl.bin, rows 9..15: d_meter loads it in co-op) */
    u16 *h = (u16 *)load_file(32769);
    int r, i;
    if (h == 0)
        return;
    for (r = 10; r <= 13; r++)
        for (i = 0; i < 16; i++)
            sVsPal[r - 10][i] = h[(r - 9) * 16 + i];
    for (r = 10; r <= 13; r++) { /* (Coop_FixLifeIcon's cap colours) */
        sVsPal[r - 10][14] = r == 10 ? 6815 : 1343;
        sVsPal[r - 10][15] = r == 10 ? 15199 : 12863;
    }
    sVsPalOk = 1;
    deallocate(h);
}
static int Coop_MmShown(int s) { /* slot s's player may be on this map */
    if (g_players[s] == 0)
        return 0;
    if (s == 0)
        return 1;
    if (Coop_Native() && !Coop_NativeRunning())
        return 0;
    return !sFour || Coop_NsHasSlot(s);
}
static void Coop_RowPut(int row, const u16 *pal) {
    volatile u16 *sub = (volatile u16 *)(0x05000600 + row * 32);
    int k;
    for (k = 0; k < 16; k++)
        sub[k] = pal[k];
}
void Coop_MapPlayerIcon(int slot, int x, int y, int big) {
#if COOP_PERF
    if (slot == 0 && big)
        Coop_PerfDraw();
#endif
    if (big)
        Coop_NetDraw(); /* the link icon (coop_net.cpp) */
#if COOP_STATS
    if (slot == 0 && big)
        Coop_StatsDraw(); /* FPS and PING under the lives (coop_stats.cpp) */
#endif
    daPly_c *p = g_players[slot];
    CoopSync *sy = Coop_GetSync();
    /* the character it really is (m_character) and the cap it wears (create_param) */
    int ch = p->m_character & 3, form = p->create_param & 3, aid = Coop_ColorAid(slot) & 3, nocap, row;
    int heads, area, s;
    OamEntry l[1];
    u32 key;
    if (slot != 0 && Coop_Native() && !Coop_NativeRunning())
        return; /* the other player is elsewhere (hidden here) */
    area = 0; /* the non-Yoshis before it */
    for (s = 0; s < slot; s++)
        if (Coop_MmShown(s) && (g_players[s]->m_character & 3) != 3)
            area++;
    heads = sy->storyPalOk && sMmStoryOk && area < 4;
    {   /* (log 62 on a change: what the icon shows) */
        static u8 sMapLast[COOP_MAX_PLAYERS];
        u8 v = (u8)(0x80 | ch << 4 | form << 2 | heads);
        if (sMapLast[slot & 3] != v) {
            sMapLast[slot & 3] = v;
            Coop_Log(62, slot, ch * 10 + form, heads);
        }
    }
    if (ch == 3 || !heads) {
        /* a Yoshi: its VS head in its colour, with the cap it wears (3: none);
           (no story heads loaded: the same for the others) */
        if (sVsPalOk)
            Coop_RowPut(Coop_VsRow(aid), sVsPal[Coop_VsRow(aid) - 10]);
        if (slot == 0)
            sMmOurOk = 0;
        g_oam::render_sub(big ? g_oam::g_mm_vs_player_icons[aid * 4 + form] : g_oam::g_mm_vs_player_icons_s[aid * 4 + form], x, y, -1, 2);
        return;
    }
    /* The story's icon, composed (Coop_MmCompose), in its own VS row */
    nocap = p->has_no_cap() != 0;
    row = Coop_VsRow(aid);
    key = 0x80000000u | (u32)slot << 8 | (u32)ch << 4 | (u32)form << 2 | (u32)nocap;
    if (sMmKey[area] != key || sMmSig[area] != Coop_MmSig(area)) {
        Coop_MmCompose(area, g_oam::g_mm_player_icons[nocap ? ch * 4 + 3 : ch * 4 + form], ch, sy->storyPal);
        sMmKey[area] = key;
        sMmSig[area] = Coop_MmSig(area);
    }
    Coop_RowPut(row, sMmPal[area]);
    if (slot == 0) {
        Coop_Cpy(sMmPal[area], sMmOur, sizeof(sMmOur));
        sMmOurOk = 1;
    }
    l[0].attr0 = 240;
    l[0].attr1 = 33264; /* 32x32 at -16, -16 */
    l[0].attr2 = (u16)(row << 12 | sMmArea[area]);
    l[0].attr3 = 65535;
    if (big)
        g_oam::render_sub(l, x, y, -1, 2);
    else
        g_oam::render(1, l, x, y, -1, 2, 5461, 5461, 0, -1); /* 3/4: 24 px */
}
/* Every frame (Coop_FixStarSelIcon, mods/wbt_context.cpp): the shown
   character's life icon colours. Yoshi: this player's VS row p (the star
   select reloads the story palettes: row p back); Mario, Luigi, Wario: their
   story row, in row p on both engines, which their icons are given (it was
   row 11: aid 2's VS row with four players, a blue Yoshi in a Mario's colours). */
extern "C" u8 sWbtBssTail[];
extern "C" OamEntry g_life_icon_wario[], g_life_icon_mario[], g_life_icon_luigi[];
#if COOP_DEBUG
static void Coop_LabTick(void);
extern "C" void Coop_CrashTest(u32 kind);
#endif
extern "C" void Coop_CrashArm(void);
extern "C" void Coop_FixStarSelIconX(void) {
    int i, p = sWbtBssTail[32], ch, star;
    CoopSync *sy = Coop_GetSync();
    Coop_CrashArm(); /* (the crash screen: armed once; it lends the actor pool only at a crash) */
#if COOP_DEBUG
    Coop_LabTick(); /* (every frame, every scene: the lab's mailbox) */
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
                ((volatile u32 *)(0x05000200 + p * 32))[i] = ((u32 *)(sWbtBssTail + 0))[i];
        return;
    }
    if (!sy->storyPalOk)
        return;
    for (i = 0; i < 16; i++) /* (in a level: the minimap's row, the same where the head uses it) */
        ((volatile u16 *)(0x05000600 + p * 32))[i] = ((volatile u16 *)(0x05000200 + p * 32))[i] =
            !star && sMmOurOk ? sMmOur[i] : sy->storyPal[ch * 16 + i];
    {
        OamEntry *l = ch == 0 ? g_life_icon_mario : ch == 1 ? g_life_icon_luigi : g_life_icon_wario;
        for (i = 0; i < 4; i++)
            l[i].attr2 = (u16)((l[i].attr2 & 0x0fff) | (p << 12));
    }
}
