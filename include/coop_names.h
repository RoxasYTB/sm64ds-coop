#ifndef SM64DS_COOP_NAMES_H
#define SM64DS_COOP_NAMES_H
/* Readable spellings for the co-op's values: units, limits, and the names the decomp
 * keeps inside its own units (its .cpp files) that the co-op's files need too.
 * Every name here is the decomp's spelling where the decomp has one. */

#include "engine/math/unit_scales.h"   /* FX32_CONST, FX16_CONST, DEG, GX_RGB */

/* A retail value the game's authors truncated instead of rounding: FX32_TRUNC(0.8) is
 * 0xccc (3276), where FX32_CONST(0.8) would round to 0xccd. DEG_TRUNC likewise. */
#define FX32_TRUNC(x) ((fx32)((x) * 4096.0))
#define DEG_TRUNC(d)  ((int)((d) * 65536.0 / 360.0))

/* integer limits (no <limits.h> in the decomp) */
#define U8_MAX  0xff
#define S8_MAX  0x7f
#define U16_MAX 0xffff
#define S16_MAX 0x7fff
#define S16_MIN (-S16_MAX - 1)
#define S32_MAX 0x7fffffff
#define S32_MIN (-S32_MAX - 1)
#define U32_MAX 0xffffffffu

#ifndef MFLAG_FAR_AWAY
#define MFLAG_FAR_AWAY 0x10 /* game/player/player_states.cpp */
#endif

#ifndef DCC_NO_VERTICAL_PUSHBACK
#define DCC_NO_VERTICAL_PUSHBACK 0x10000000 /* engine/collision/hitbox.cpp */
#endif

#ifndef ACTOR_FLAG_IN_MOUTH
#define ACTOR_FLAG_IN_MOUTH   0x20000 /* game/actor/capturable_enemy_main.cpp */
#endif

#ifndef MIRROR_LUIGI_HIDE_BIT
#define MIRROR_LUIGI_HIDE_BIT 0x20000 /* game/actors/npc/mirror_luigi.cpp: HIDE_BIT */
#endif

/* Hardware the decomp's headers do not name */
#define OAM_ATTR2_PALETTE_SHIFT 12      /* an OBJ's attribute 2: its palette row in bits 12-15 */
#define OAM_ATTR2_NO_PALETTE    0x0fff  /* ...the rest (character, priority) */
#define GX_MASTER_BRIGHT_MODE_UP     0x4000 /* REG_MASTER_BRIGHT: towards white */
#define GX_MASTER_BRIGHT_MODE_DOWN   0x8000 /* REG_MASTER_BRIGHT: towards black */
#define GX_MASTER_BRIGHT_MAX         16
#define GX_MASTER_BRIGHT_WHITE_FULL  (GX_MASTER_BRIGHT_MODE_UP | GX_MASTER_BRIGHT_MAX)
#define NOCASH_DEBUG_PRINT_PORT 0x04fffa10 /* no$gba/melonDS: a string's address written here is printed */

/* The game's message font: a glyph per character (digits, A-Z, a-z, space, '?'), 0xff ends
   a text. COOP_TEXT4 packs four of them, little-endian, into a word. */
#define COOP_GLYPH_END 0xff
#define COOP_GLYPH(c) ((c) == 0 ? COOP_GLYPH_END : (c) == ' ' ? 0x4d : (c) == '?' ? 0x26 \
                       : (c) >= 'a' ? (c) - 'a' + 0x2d : (c) >= 'A' ? (c) - 'A' + 0x0a : (c) - '0')
#define COOP_TEXT4(a, b, c, d) ((u32)COOP_GLYPH(a) | (u32)COOP_GLYPH(b) << 8 \
                                | (u32)COOP_GLYPH(c) << 16 | (u32)COOP_GLYPH(d) << 24)

#ifndef MFLAG_YOSHI_MOUTH_B
#define MFLAG_YOSHI_MOUTH_B 0x40000 /* game/actors/boss/goomboss.cpp */
#endif

#ifndef CAM_FLAG_FIXED_LIMIT_BITS
#define CAM_FLAG_FIXED_LIMIT_BITS 0xc00 /* game/camera/camera.cpp */
#endif

/* the geometry engine's read-back matrices (GBATEK: CLIPMTX_RESULT, VECMTX_RESULT) */
#ifndef REG_CLIPMTX_RESULT_ADDR
#define REG_CLIPMTX_RESULT_ADDR 0x04000640
#define REG_VECMTX_RESULT_ADDR  0x04000680
#endif

/* hash multipliers: 2^32 / golden ratio (Fibonacci hashing), MurmurHash3's
   fmix32 constants, and the "lowbias32" integer hash's */
#define COOP_HASH_GOLDEN   0x9e3779b1u
#define COOP_HASH_MIX1     0x85ebca6bu
#define COOP_HASH_MIX2     0xc2b2ae35u
#define COOP_HASH_LOWBIAS1 0x7feb352du
#define COOP_HASH_LOWBIAS2 0x846ca68bu

#endif
