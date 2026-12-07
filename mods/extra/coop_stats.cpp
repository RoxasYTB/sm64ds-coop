/* sm64ds-coop: "FPS : NN" and "PING : NN" (ms) on the touch screen, under
   the lives counter, in co-op. A mods/extra file: no retail slot.

   FPS: the frames the game really showed (this function runs once per drawn
   frame, from the minimap's own icon, Coop_MapPlayerIcon), counted over each
   second of vblanks. PING: the mean round trip of our input frames to the
   other consoles and back (Coop_PingTake, coop_native.cpp), over the same
   second; "--" with no session running.

   The letters are the HUD digits' style (outline 1, a ramp 2..6 top to
   bottom, sub OBJ palette 1, 8x16), made here and put in tiles the VS icon
   sheet (sub OBJ tiles 0x100..0x1ff, 2D mapping) leaves blank and no sprite
   uses: rows 4-5, columns 20-27 (0x194.. and 0x1b4..). They are written
   again each frame shown (a scene loads the sheet again over them). */
#include "types.h"
#include "coop.h"
#include "OAM.h"
#include "OamAttr.h"
#if COOP_STATS
#include "nitro/os/interrupt_vblank.h"
extern "C" int Coop_PingTake(void);

#define COOP_ST_T0 0x194 /* the first glyph's top tile; its lower half + 32 */
enum { G_F, G_P, G_S, G_I, G_N, G_G, G_COLON, G_DASH, G_NUM };
/* 6x12 masks, a row a byte (bit 5: x 1 .. bit 0: x 6; y 2..13 of the 8x16 cell) */
static const u8 kGlyph[G_NUM][12] = {
    {0x3f, 0x3f, 0x30, 0x30, 0x30, 0x3e, 0x3e, 0x30, 0x30, 0x30, 0x30, 0x30}, /* F */
    {0x3e, 0x3f, 0x33, 0x33, 0x33, 0x3f, 0x3e, 0x30, 0x30, 0x30, 0x30, 0x30}, /* P */
    {0x1f, 0x3f, 0x30, 0x30, 0x3e, 0x1f, 0x03, 0x03, 0x03, 0x03, 0x3f, 0x3e}, /* S */
    {0x3f, 0x3f, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x3f, 0x3f}, /* I */
    {0x33, 0x3b, 0x3b, 0x3f, 0x3f, 0x37, 0x37, 0x33, 0x33, 0x33, 0x33, 0x33}, /* N */
    {0x1f, 0x3f, 0x30, 0x30, 0x30, 0x37, 0x37, 0x33, 0x33, 0x33, 0x3f, 0x1e}, /* G */
    {0x00, 0x00, 0x0c, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x0c, 0x0c, 0x00, 0x00}, /* : */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00}, /* - */
};
static u16 sStGl[G_NUM][32]; /* each glyph's two tiles, as VRAM holds them */
static u8 sStOk;
static u32 sStVb, sStFr;
static s16 sStFps = -1, sStPing = -1;

static int Coop_StOn(int g, int x, int y) {
    if (x < 1 || x > 6 || y < 2 || y > 13)
        return 0;
    return (kGlyph[g][y - 2] >> (6 - x)) & 1;
}
static void Coop_StMake(void) {
    int g, x, y;
    for (g = 0; g < G_NUM; g++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 8; x++) {
                int v = 0, dx, dy;
                if (Coop_StOn(g, x, y))
                    v = y <= 3 ? 2 : y <= 5 ? 3 : y <= 8 ? 4 : y <= 11 ? 5 : 6;
                else
                    for (dy = -1; dy <= 1 && v == 0; dy++)
                        for (dx = -1; dx <= 1; dx++)
                            if (Coop_StOn(g, x + dx, y + dy)) {
                                v = 1; /* the outline */
                                break;
                            }
                sStGl[g][(y >> 3) * 16 + (y & 7) * 2 + (x >> 2)] |= (u16)(v << ((x & 3) * 4));
            }
    sStOk = 1;
}
static void Coop_StPut(void) {
    volatile u16 *obj = (volatile u16 *)0x06600000;
    int g, k;
    for (g = 0; g < G_NUM; g++)
        for (k = 0; k < 16; k++) {
            obj[(COOP_ST_T0 + g) * 16 + k] = sStGl[g][k];
            obj[(COOP_ST_T0 + 32 + g) * 16 + k] = sStGl[g][16 + k];
        }
}
static void Coop_StGlyph(int g, int x, int y) {
    OamAttr e;
    e.attr0 = 0x8000; /* tall, 8x16 */
    e.attr1 = 0x0000;
    e.attr2 = (u16)(0x1000 | (COOP_ST_T0 + g)); /* palette 1: the digits' */
    e.attr3 = 0xffff;
    OAM::Render(true, &e, x, y, -1, 1, 0);
}
static int Coop_StNum(int v, int x, int y) { /* -1: "--" */
    int d[3], n = 0, i;
    if (v < 0) {
        Coop_StGlyph(G_DASH, x, y);
        Coop_StGlyph(G_DASH, x + 8, y);
        return x + 16;
    }
    if (v > 999)
        v = 999;
    do {
        d[n++] = v % 10;
        v /= 10;
    } while (v != 0 && n < 3);
    for (i = n - 1; i >= 0; i--, x += 8)
        OAM::Render(true, OAM::NUMBERS[d[i]], x, y, -1, 1, 0);
    return x;
}
extern "C" void Coop_StatsDraw(void) {
    u32 vb = OS_GetVBlankCount(), dv;
    if (!Coop_IsActive())
        return;
    if (!sStOk)
        Coop_StMake();
    sStFr++;
    dv = vb - sStVb;
    if (dv >= 60 || sStFps < 0) {
        if (sStVb != 0 && dv < 600)
            sStFps = (s16)((sStFr * 60 + dv / 2) / dv);
        else
            sStFps = 0;
        sStVb = vb;
        sStFr = 0;
        sStPing = Coop_NativeRunning() ? (s16)Coop_PingTake() : -1;
        if (!Coop_NativeRunning())
            Coop_PingTake(); /* (none kept from before a session) */
    }
    Coop_StPut();
    /* FPS  : NN
       PING : NN */
    Coop_StGlyph(G_F, 4, 28);
    Coop_StGlyph(G_P, 12, 28);
    Coop_StGlyph(G_S, 20, 28);
    Coop_StGlyph(G_COLON, 38, 28);
    Coop_StNum(sStFps, 48, 28);
    Coop_StGlyph(G_P, 4, 46);
    Coop_StGlyph(G_I, 12, 46);
    Coop_StGlyph(G_N, 20, 46);
    Coop_StGlyph(G_G, 28, 46);
    Coop_StGlyph(G_COLON, 38, 46);
    Coop_StNum(sStPing, 48, 46);
}
#endif /* COOP_STATS */
