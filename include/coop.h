#ifndef SM64DS_COOP_H
#define SM64DS_COOP_H

#include "base_types.h"
#include "coop_names.h"

#ifdef __cplusplus
extern "C" {
#endif

#define COOP_MAX_PLAYERS 4
#define COOP_BC_PLAYERS 2
#define COOP_PORT        4
#define COOP_GGID_LO     0x64C2 /* +1 per packet layout change: older builds do not pair (C2: whole blob in the bulk room) */
/* The beacon's second game id word: the link's protocol version (issue: a
   v1.3.2 paired with a v1.3.3 and drifted). A guest joins a host of its own
   version only (coop_four.cpp coop_host_ver_ok; another's: the link's error
   sound, coop_native.cpp coop_ver_signal); builds before 1.3.4 sent 0 and
   join a 0 only. */
#define COOP_PROTO       0x0135
#define COOP_GGID_HI     COOP_PROTO
#define COOP_PKT_CHILD   0xC0
#define COOP_PKT_PARENT  0xC1
/* The 4-player mode (the host held R on its save file): its own game id, so
   a 2-player build or host never pairs with it, and compact packets for 3
   children (MP: 330 + 4 (P + 38) + n (112 + 4 (C + 32)) <= 5600 us,
   src/engine/wm/WM_Standard.c; and the runtime's 0x4c0 receive buffer). The
   2-player mode keeps the v1.1 link byte for byte. */
#define COOP_GGID4_LO    0x64D3 /* D3: v1.3, the 3-4 player reach (a v1.2 game of 4 never pairs) */
#define COOP_P4          512   /* parent packet */
#define COOP_C4          180   /* child packet */
#define COOP_PKT4_CHILD  0xC2
#define COOP_PKT4_PARENT 0xC3
#define COOP_PKT4_WXC    0xC4  /* a child's world transfer part (the frame's second packet) */
#define COOP_PKT4_WXP    0xC5  /* the host's: every console's, relayed */
#define COOP_WX4_DATA    152   /* a world transfer chunk's bytes there (COOP_C4 - 4 - its 24-byte head) */

/* ARM encodings the hooks write and check (ARM ARM A4/A5: cond 31-28, then the opcode) */
#define COOP_ARM_LDR_PC_NEXT  0xe51ff004u /* ldr pc, [pc, #-4]: on to the word after it */
#define COOP_ARM_NOP          0xe1a00000u /* mov r0, r0 */
#define COOP_ARM_MOV_LR_PC    0xe1a0e00fu /* mov lr, pc (before a bx or an ldr pc: a call) */
#define COOP_ARM_PUSH_R4_R11_LR 0xe92d4ff0u /* stmdb sp!, {r4-r11, lr} */
#define COOP_ARM_OP_MASK      0xff000000u /* the condition and the opcode */
#define COOP_ARM_COND_SHIFT   28
#define COOP_ARM_COND_AL 14 /* always */
#define COOP_ARM_COND_LE 13
#define COOP_ARM_B            0xea000000u /* b, always */
#define COOP_ARM_BL           0xeb000000u /* bl, always */
#define COOP_ARM_B_ANY_COND   0x0a000000u /* b's opcode, its condition apart */
#define COOP_ARM_BL_ANY_COND  0x0b000000u /* bl's opcode, its condition apart */
#define COOP_ARM_LINK_OP_MASK 0x0f000000u /* (bl<cond>: the opcode bits without the condition) */
#define COOP_ARM_BLX_IMM      0xfa000000u /* blx <imm> */
#define COOP_ARM_BLX_IMM_MASK 0xfe000000u
#define COOP_ARM_BX_REG       0x012fff10u /* bx rm, its condition and rm apart */
#define COOP_ARM_BLX_REG      0x012fff30u /* blx rm */
#define COOP_ARM_BX_REG_MASK  0x0ffffff0u
#define COOP_ARM_BRANCH_OFFSET 0xffffffu   /* a branch's offset field (words) */
#define COOP_ARM_BRANCH_REACH 0x2000000    /* a branch's reach (bytes, either way) */
/* a log argument: an address's low 24 bits (its bank is known) */
#define COOP_LOG_LOW24        0xffffff
#define COOP_LOG_LOW12 0xfff    /* (a log's value split in 12-bit halves: low, then >> 12) */
/* main RAM with the debugger's extra 4 MB (a pointer test), and VRAM's bank */
#define COOP_RAM_END          0x02800000u
/* the link's DTCM (HW_DTCM, the SDK's SDK_AUTOLOAD_DTCM_START), as a constant: our
   blocks in it (sync_state.inc's map), for C and the ITCM asm alike */
#define COOP_DTCM             0x023c0000
#define COOP_DTCM_HOT         (COOP_DTCM + 0x100)
#define COOP_DTCM_COLLISION   (COOP_DTCM + 0x400)
#define COOP_VRAM_BANK        6
#define COOP_DISPCNT_OBJ_EXT_PLTT 0x80000000u /* DISPCNT bit 31: OBJ extended palettes */

/* A coin's collider is on with a player nearer than this (coop_coin_mag's
   callers: vec3_dist >> 3), i.e. COOP_COIN_NEAR in fx32 (800 units) */
#define COOP_COIN_MAG_NEAR 0x64000
#define COOP_COIN_NEAR     (COOP_COIN_MAG_NEAR << 3)
/* round(sqrt(sq)) < COOP_COIN_NEAR (cstd::sqrt rounds) is sq < N^2 - N + 1 */
#define COOP_COIN_NEAR_SQ  ((u64)COOP_COIN_NEAR * COOP_COIN_NEAR - COOP_COIN_NEAR + 1)

/* Lobby messages appended to the message banks (tools/add_coop_messages.py). */
/* Random seeds the consoles share: the stage's (link_get_frame_counter, the world
   transfer's hash) and the actors' random state at a common frame */
#define COOP_NO_LEVEL   0xff /* coop_my_level() and the blobs' levels: not in a level */
#define COOP_SEED       0x5eed
#define COOP_ACTOR_SEED 0x5eed1234
#define COOP_MSG_HOST  711
#define COOP_MSG_GUEST 712

/* Bit flags in CoopPlayerState::flags */
#define COOP_FLAG_ACTIVE   0x01
#define COOP_FLAG_IN_STAGE 0x02
#define COOP_FLAG_READY    0x04
#define COOP_FLAGS_MASK    0x0f /* the flags above; the high nibble is the debug phase */
#define COOP_PHASE_SHIFT   4
#define COOP_PHASE(n)      ((n) << COOP_PHASE_SHIFT)
/* connectedMask: one bit per aid (0 the host, 1-3 children; 6 bits), bit 6 the host asking */
#define COOP_AID_MASK      0x3f
#define COOP_CHILD_AIDS    0x0e
#define COOP_WMEV_CONNECTED 0x80 /* coop_wm_event: a child's connect, its state code ORed in */

/* The processed controller of a player (dScStage_c::check_input's
   PadInputState fields daPly_c reads), so a remote player runs the real
   player code on every console. 16 bytes. */
typedef struct CoopFx {
    u8  headAnim;     /* 0x00: bits 0-3 Yoshi head anim (COOP_HEAD_*), bit 5 airborne, bit 6 in-air state,
                         bit 7 the sleep bubble in the attack slots (COOP_FX_HEAD_*) */
    u8  dustCnt;      /* 0x01: bumps on each running/sliding dust puff */
    u16 headFrame;    /* 0x02: head model 3 curr_frame >> 8 */
    s16 speed_y;       /* 0x04: m_speed.y >> 8 */
    u16 atkRadius;    /* 0x06: attack clsn radius >> 8 */
    u32 bodyFlags;    /* 0x08: body clsn flags (0x1 = off) */
    u32 bodyVuln;     /* 0x0C */
    u32 atkFlags;     /* 0x10: attack clsn flags, 0 = no attack this frame */
    u32 atkVuln;      /* 0x14 */
    s16 bodyOfs[3];   /* 0x18: body clsn pos - m_pos, >> 8 */
    s16 atkOfs[3];    /* 0x1E: attack clsn pos - m_pos, >> 8 */
    u16 atkHeight;    /* 0x24: >> 8 */
    u8  evSeq;        /* 0x26: bumps per interaction event */
    u8  evType;       /* 0x27: COOP_EV_* */
    u8  evTarget;     /* 0x28: target aid */
    u8  evArg;        /* 0x29 */
    s16 groundDy;     /* 0x2A: (m_pos.y - m_ground_y) >> 8, for the drop shadow */
    u8  opacity;      /* 0x2C: m_opacity (0 while hidden in a mouth or an egg) */
    u8  pstate;       /* 0x2D: bit 0 = in st_in_yoshi_mouth (mouth or egg) */
    u16 status;       /* 0x2E: bit 0 no control, 1 taking damage, 2 invincible */
    u16 scaleXZ;      /* 0x30: m_scale.x >> 4 (the stomp squash) */
    u16 scale_y;       /* 0x32: m_scale.y >> 4 */
    s16 deaths[4];    /* 0x34: last death-table ids this console killed (ring) */
    u16 coinGain;     /* 0x3C: coins this console collected itself in this course */
    u8  deathCnt;     /* 0x3E: bumps per death-table kill */
    u8  starMask;     /* 0x3F: stars collected in this course (bits 0-7) */
    u32 deathWord;    /* 0x40: one 32-id page of this console's death table... */
    u8  deathPage;    /* 0x44: ...which page (rotates 0-15: late joiners catch up) */
    u8  powers;       /* 0x45: drawn power-ups (COOP_POWER_*) */
    s16 shellId;      /* 0x46: the shell it rides (shared id), 0 = none */
} CoopFx;            /* 72 bytes */
#define COOP_FX_HEAD_ANIM_MASK    0x0f
#define COOP_FX_HEAD_AIRBORNE     0x20
#define COOP_FX_HEAD_IN_AIR_STATE 0x40
#define COOP_FX_HEAD_SLEEP_BUBBLE 0x80
#define COOP_POWER_METAL       0x01 /* CoopFx::powers: drawn metal */
#define COOP_POWER_VANISH      0x02 /* ...the vanish cap's see-through frame */
#define COOP_POWER_WINGS       0x04
#define COOP_POWER_BALLOON     0x08
#define COOP_POWER_FIRE        0x10
#define COOP_POWER_METAL_STATE 0x20 /* ...the metal state itself (m_is_metal) */

/* Each enemy is run by the console whose player is nearest to it: that
   console sends it (a rotating window per frame) and the others snap theirs. */
typedef struct CoopEnemy {
    s16 id;           /* shared id: death-table id, or a spawned one (<= -0x400) */
    s16 x, y, z;      /* m_pos >> 12 */
    u8  rx, ry, rz;   /* m_angle >> 8 */
    u8  aux;          /* bit 7: hidden (in a mouth); bits 0-6: Bob-omb fuse left */
    u16 file;         /* its animation's FAT file id (0 = none / unknown) */
    u16 frame;        /* curr_frame >> 12 */
    u8  st;           /* Goomba: m_death_state; Bob-omb: m_state | drawn << 7 */
    u8  pad;
} CoopEnemy;         /* 18 bytes */
#define COOP_ENEMY_AUX_HIDDEN     0x80 /* CoopEnemy::aux: in a mouth */
#define COOP_ENEMY_AUX_FUSE_MASK  0x7f /* ...a Bob-omb's fuse left */
#define COOP_ENEMY_ST_DRAWN       0x80 /* CoopEnemy::st: a Bob-omb's drawn bit */
#define COOP_ENEMY_ST_STATE_MASK  0x7f /* ...its m_state */
/* Shared ids: a death-table id (0..), or one a spawn made (COOP_SPAWN_ID_TOP and below,
   COOP_SPAWN_ID_TOP - a 14-bit hash) */
#define COOP_SPAWN_ID_TOP       (-0x400)
#define COOP_SPAWN_ID_HASH_MASK 0x3fff
/* A death event (coop_apply_death): the death-table id, and whether it came with a death
   page (already in our table: not set again) */
#define COOP_DEATH_ID_MASK   0xfff
#define COOP_DEATH_FROM_PAGE 0x4000
/* An object event (objEv): its kind in bits 12-14, the owner's death-table id below */
#define COOP_OBJEV_KIND_SHIFT 12
#define COOP_OBJEV_ID_MASK    0xfff
/* A particle note's pid: the effect id, a new_simple one, one with a direction */
#define COOP_PTCL_ID_MASK 0x3fff
#define COOP_PTCL_SIMPLE  0x4000
#define COOP_PTCL_DIR     0x8000
#define COOP_PTCL_RUN_DUST  0x3ffe /* our own dust helpers' ids */
#define COOP_PTCL_LAND_DUST 0x3ffd
#define COOP_ENEMIES 3
/* Something an actor we run spawned: the others create it too, same id. */
typedef struct CoopSpawn {
    s16 id;           /* the child's shared id (0 = empty) */
    s16 parent;       /* the spawner's shared id */
    u16 actor_id_value;
    u8  n;            /* the spawner's child counter it used */
    u8  age;          /* frames since it was spawned (resent while < 30) */
    u32 param;        /* create_param */
    s16 x, y, z;      /* m_pos >> 12 */
    s16 ry;
} CoopSpawn;         /* 20 bytes */
#define COOP_SPQ 8
typedef struct CoopEnemyBlock {
    s8  level;        /* g_current_sublevel the block is for */
    u8  count;
    CoopEnemy e[COOP_ENEMIES];
    u8  objCnt;       /* bumps per object hit (objEv ring) */
    u8  flags;        /* bit 0: this course's cannon is open */
    s16 objEv[4];     /* (kind << 12) | death id: a hit the local player dealt */
    u8  spCount;
    u8  pad2;
    CoopSpawn sp[2];
} CoopEnemyBlock;    /* 108 bytes */
/* Object hits (TerrainContactEvent): kind = the dActor_c event the level object got. */
#define COOP_OBJ_POUND  0
#define COOP_OBJ_ATK1   1
#define COOP_OBJ_ATK2   2
#define COOP_OBJ_KICK   3
#define COOP_OBJ_PUSH   4
#define COOP_OBJ_CANNON 5
#define COOP_OBJ_MEGA   6
#define COOP_OBJ_UNDER  7
struct dActor_c;
void coop_object_event(struct dActor_c *owner, struct dActor_c *other, int kind);
struct SharedFileRef;
void coop_note_file(struct SharedFileRef *f);
int coop_new_id(int id, struct dActor_c *a);
/* COOP_DEBUG: the one switch between a test build (1) and the release (0).
   1: the debug journal (COOP_LOG), the FPS / PING counter on the touch
   screen (coop_stats.cpp) and the debug warp (COOP_DEBUG_LEVEL); 0: none
   of them. Each can still be set alone (-D...). */
#ifndef COOP_DEBUG
#define COOP_DEBUG 0
#endif
/* COOP_FIX_SPINY 1: the Spinies a Lakitu threw (TOGEZO 0x104) go with the
   world to a player who comes later, made there as the rolling rocks are
   (coop_native.cpp coop_transfer_make_kind); 0: as v1.3.2 (none there). */
#ifndef COOP_FIX_SPINY
#define COOP_FIX_SPINY 1
#endif
/* COOP_FIX_SNDOBJ 1: the music cue objects (SOUND_OBJ 0x167) are out of the
   state fingerprint (coop_spawn.cpp coop_spawn_own_view); 0: in it, as v1.3.2. */
#ifndef COOP_FIX_SNDOBJ
#define COOP_FIX_SNDOBJ 1
#endif
/* COOP_FIX_TPSYNC 1: every player's teleport request (warp_player,
   is_player_warping, clear_player_warp) is kept per slot in a session, so the
   other player's copy teleports on its own at the owner's frame
   (coop_two.cpp); 0: our player's only, as v1.3.2 (the copy follows its
   truths late, a COOP 20 at every pad). */
#ifndef COOP_FIX_TPSYNC
#define COOP_FIX_TPSYNC 1
#endif
/* COOP_FIX_DOORMSG 1: a door or star gate that is showing our player its
   message ("N stars", "only Mario", "no key") still lets the others' players
   through as on their consoles, where it is waiting (coop_native.cpp
   coop_door_step, coop_door.cpp coop_gate_step); 0: as v1.3.2 (it served our
   player alone till the message's music faded: the others' unlock or
   opening ran on their consoles only, a COOP 20 and an unlock star on one). */
#ifndef COOP_FIX_DOORMSG
#define COOP_FIX_DOORMSG 1
#endif
/* COOP_FIX_WXDEAD 1: the join transfer packs only objects still in the
   actor list (coop_native.cpp coop_transfer_fill_data, coop_transfer_fill_late): a rolling
   rock that fell between two chunks keeps its heap block's 'UD' and its
   number, and its destroyed image (its collider's vtable reset to dCc_c's)
   went onto the live rock of its rank on the other consoles, whose next
   collision pass called a pure virtual (L13 4P, a crash); 0: as v1.3.2. */
#ifndef COOP_FIX_WXDEAD
#define COOP_FIX_WXDEAD 1
#endif
/* COOP_FIX_SANBOKILL 1: a Pokey's body part the co-op removes (the join
   transfer's gone rows, the gone-table share: coop_native.cpp coop_sync_kill)
   leaves its chain first, as retail's knock-offs do (unlink_segment): its
   head's next pointer went on to its freed block, and the head's end
   (on_pending_destroy, the level left) poofed whatever lay there (Shifting
   Sand Land 4P, warp sweep L4 #11: a crash on the consoles that had parts
   to remove); 0: as v1.3.2. */
#ifndef COOP_FIX_SANBOKILL
#define COOP_FIX_SANBOKILL 1
#endif
/* COOP_FIX_EATNOCTL 1: a Yoshi's tongue does not swallow a player that is
   in a cutscene or out of its own control (a key or star dance, a message,
   a door, a warp, a cannon, a death: coop_native.cpp coop_eat_refused).
   Swallowed in the key's dance, the dance's camera and freeze never ended
   and both players stayed stuck (issue #19); 0: as v1.3.2. */
#ifndef COOP_FIX_EATNOCTL
#define COOP_FIX_EATNOCTL 1
#endif
/* COOP_FIX_TALKER 1: a message an actor opens on a player who is not in a talk
   with it, while another player is frozen in a talk with it waiting for that
   box (st_talk step 0 or 3), goes to that player (coop_talk.cpp
   coop_show_message). The key Boo of the Luigi boss level (daTrs_c) starts its
   intro talk with the player nearest when it begins and opens its box on the
   player nearest when it speaks: another player come nearer got the box, the
   talker stayed frozen for good and the fight never began (issue #23); 0: as
   v1.3.2. */
#ifndef COOP_FIX_TALKER
#define COOP_FIX_TALKER 1
#endif
/* COOP_FIX_YOSHIMSG 1: the key Boo's two Yoshi messages (222, 226) are empty
   in every bank (Yoshi cannot reach it alone): Mario's (219, 223) are shown
   (coop_talk.cpp coop_show_message, issue #23); 0: as v1.3.2 (a blank box). */
#ifndef COOP_FIX_YOSHIMSG
#define COOP_FIX_YOSHIMSG 1
#endif
/* COOP_FIX_MIRLUIGI 1: the mirror's Luigi (LUIGI 0xc3, daLuigi_c) is out of
   the state fingerprint (coop_spawn.cpp coop_spawn_level_view): it mirrors each
   console's own player, a COOP 20 and a repair every 150 frames in the Luigi
   boss level (issue #23); 0: in it, as v1.3.2. */
#ifndef COOP_FIX_MIRLUIGI
#define COOP_FIX_MIRLUIGI 1
#endif
/* COOP_FIX_WATERH 1: each player has its own water height (g_water_height,
   the surface its last probe found), put in place for its own update only
   (coop_native.cpp coop_water_height_in / coop_water_height_out). It was one value for all: in
   Jolly Roger Bay the cave's water (its surface at -2947) found by one player
   took every other player swimming in the bay out of the water (st_swim ->
   st_fall), to walk on the sea floor for good, and at the first frame on one
   console only (the players' update order: a COOP 20) (issue #22); 0: as
   v1.3.2. */
#ifndef COOP_FIX_WATERH
#define COOP_FIX_WATERH 1
#endif
/* COOP_FIX_PLANSTAR 1: in a course where no session runs yet, the host's plan
   (coop_native.cpp coop_sync_plan_make) groups the consoles free to meet on the
   star most of them play, not the lowest aid's: one console on another star
   (its star select, or a lab warp after a death) kept the three others of the
   same star from ever meeting there (each waited on the plan, log 169 why 2);
   0: as v1.3.2. */
#ifndef COOP_FIX_PLANSTAR
#define COOP_FIX_PLANSTAR 1
#endif
/* COOP_FIX_INVTIMER 1: a player's truth carries its invincibility after a
   hit (m_invincible_timer, 36 frames at most, 6 bits in CoopLinkStepOwn.mouth, the
   mouth's timer in the 9 below), and the corrections take it onto its copy
   (coop_native.cpp coop_sync_fix): a newcomer's copy came with 0, so a Skeeter
   (MENBO 0xe6) that hit the player again inside the 36 frames hurt and
   pushed it on the newcomer alone, Wet-Dry World 4P, a COOP 20;
   0: as v1.3.2 (the copy's own). */
#ifndef COOP_FIX_INVTIMER
#define COOP_FIX_INVTIMER 1
#endif
/* COOP_FIX_HOSTLOAD 1: 4 players, the host out of our session (it left it,
   or never was in it): its silence is a load (its castle after Exit Course,
   a level), and the guests' session holds through it, COOP_HOST_LOAD_VB
   link ticks (about vblanks), instead of 30. At 30 the guests ended their
   session (log 247), each played on alone, and the session they formed
   again went out of step in 3 runs of 5 (Exit Course by the host, the host
   back in the level); 0: as v1.3.3. (A host in our session that goes
   silent is off or out of range: 30, as before.) */
#ifndef COOP_FIX_HOSTLOAD
#define COOP_FIX_HOSTLOAD 1
#endif
#define COOP_HOST_LOAD_VB 200 /* (under coop_peer_linked's 240: past it the host counts as gone) */
/* COOP_FIX_FLOWER 1: the mirror room's Power Flowers (castle, upper floor)
   are Luigi's only, as in the retail game, where they are made for Luigi
   alone: another character's touch is dropped (coop_native.cpp
   coop_flower_gate). Mario's balloon there froze both consoles (issue #24);
   0: as v1.3.3. */
#ifndef COOP_FIX_FLOWER
#define COOP_FIX_FLOWER 1
#endif
/* COOP_FIX_WXSPLIT 1: a world transfer's tables that fit in no heap whole
   come in two blocks, the chunk buffers and the index tables, each in the
   first heap with room (the ARM7 arena's, the actors', the root)
   (coop_native.cpp coop_transfer_index): 4-player Rainbow Ride, the root full, the
   arena's biggest block 30224 bytes for the host's 30228 (log 178), and the
   others met without it; 0: as v1.3.2 (one block or none). */
#ifndef COOP_FIX_WXSPLIT
#define COOP_FIX_WXSPLIT 1
#endif
/* COOP_FIX_FLPUZZLE 1: the world transfer copies a Lethal Lava Land puzzle
   piece's script step, timer, state and kind as plain values (coop_native.cpp
   coop_transfer_kind): the timer, state and kind share a word, and the piece of kind
   6 (death id 40) has 0x0601tttt there, a VRAM-looking word kept as it was on
   the newcomer (the piece slid 5 frames off the others') or written 0 (its
   kind then 0); 0: as v1.3.2. */
#ifndef COOP_FIX_FLPUZZLE
#define COOP_FIX_FLPUZZLE 1
#endif
/* COOP_FIX_TRSPOSE 1: a Boo's (daTrs_c, TERESA and BOSS_TERESA) model pose
   is made before its update, from its animation frame, whenever its render
   would make it (coop_native.cpp coop_trs_pose): update_clsn_offset reads the
   root bone's matrix that only dExtAnmModel_c::render writes, so its body's
   collision offset (m_clsn_off, the hit box at full opacity, m_cap_pos) came
   from the last frame THIS console drew it, each console's camera its own:
   the courtyard's Boos 1 or 2 units apart in height, 2-3 4P runs in 5 a
   COOP 20 (lab act-watch, offsets 0x534-0x53c and 0x568); 0: as v1.3.2. */
#ifndef COOP_FIX_TRSPOSE
#define COOP_FIX_TRSPOSE 1
#endif
/* COOP_PROBE 1 (debug): the word probes at fixed session frames (log 217/218,
   coop_spawn.cpp coop_spawn_trace), each a frame over budget: off for measurements. */
#ifndef COOP_PROBE
#define COOP_PROBE 0
#endif
/* COOP_LOG 0 (release): the debug journal and its calls compile away. */
#ifndef COOP_LOG
#define COOP_LOG COOP_DEBUG
#endif
/* COOP_STATS 1: "FPS : NN" and "PING : NN" under the lives (coop_stats.cpp) */
#ifndef COOP_STATS
#define COOP_STATS COOP_DEBUG
#endif
/* COOP_STATS_DRAW 1: and drawn (0: only counted, for log 180 and the lab) */
#ifndef COOP_STATS_DRAW
#define COOP_STATS_DRAW 0
#endif
#if COOP_LOG
void coop_log(int t, int a, int b, int c);
#else
#define coop_log(t, a, b, c) ((void)0)
#endif
/* COOP_PERF 1 (measurement build, for a real DS): the bottom screen shows,
   every 32 frames, the mean and worst game frame and the lockstep wait, in %
   of a 30 fps frame (100 = on time, 200 = half speed), and the stalls. */
#ifndef COOP_PERF
#define COOP_PERF 0
#endif
/* COOP_OPT_*: the actor loop's exact shortcuts (mods/extra/coop_bones.cpp,
   docs/perf-actors.md), one switch each, 0 = the retail path. */
/* the BCA sampler with its 9 track interpolations in line (same arithmetic) */
#ifndef COOP_OPT_BCA_FUSE
#define COOP_OPT_BCA_FUSE 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* ModelParts' bone-tree walks: the sampler and the rotation matrix in
   line, the sibling call a loop, the root's product by identity a copy */
#ifndef COOP_OPT_BONE_TREE
#define COOP_OPT_BONE_TREE 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* matrix4_x3_from_rotation_translation's other callers: the same products, the
   ones by sine 0 / cosine 1.0 left out (exact) */
#ifndef COOP_OPT_ROT_TR
#define COOP_OPT_ROT_TR 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* The other players as puppets where only this console's drawing reads them
   (mods/extra/coop_two.cpp, coop_limb_mask). Their logic, collision, state
   and every bone the world reads still run each frame on every console (the
   owner's truth comes COOP_LS delay frames too late to stand in for them in
   lockstep); a remote player drawn beyond COOP_PUP_LOD units of the camera
   samples its legs (and its left arm without wings) every other frame, the
   bones only daPly_c::render reads. Debug builds: g_coop_perf_ab 0x100000 = off. */
#ifndef COOP_OPT_PUPPET
#define COOP_OPT_PUPPET 1
#endif
#ifndef COOP_PUP_LOD
#define COOP_PUP_LOD 2000
#endif
/* COOP_PROF 1: frame/tick profile in log 14-16 every 256 frames. */
#ifndef COOP_PROF
#define COOP_PROF 0
#endif
/* Collision and map CPU switches (docs/perf-collision.md). Each one gives
   the same collision results, bit for bit, on every console; 0 = the code
   as it was before it. */
/* dBgW_Kc::detect_clsn(dBgCh_Gnd&): a floor prism whose plane height under
   the probe is sure to fail the height tests (not above the best floor or
   the octree's bottom, not below the probe) is left before its FX_Div:
   the bound is |FX_Div - exact| < 1, with a margin of 3 (coop_kc_ground_div). */
#ifndef COOP_OPT_KCGND_DIV
#define COOP_OPT_KCGND_DIV 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* the same function's is_near_zero_divisor(ny) call, made where ny > 0 is
   already known: |ny| <= 8 is ny <= 8, a compare in place of the call. */
#ifndef COOP_OPT_KCGND_NZ
#define COOP_OPT_KCGND_NZ 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* dCc_c pairs (coop_collision_process): overlap = r1 + r2 - vec3_horz_len <= 0 is
   known from the square, 4 * (x^2 + z^2) >= (2R - 1)^2, the exact form of
   cstd::sqrt's rounding: no hardware root for a pair that cannot touch. */
#ifndef COOP_OPT_CC_HORZSQ
#define COOP_OPT_CC_HORZSQ 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* the level mesh's ground probe memo (coop_gm_probe): 128 entries instead
   of 64 (4 players and their objects overflowed it); same key, same answer. */
#ifndef COOP_OPT_GM_BIG
#define COOP_OPT_GM_BIG 0 /* (18/12 lab A/B, HMC 2P/4P: no gain) */
#endif
/* The actor loop's rest by distance and its per-actor scans (coop_sync_cull,
   mods/extra/coop_native.cpp). Each one decides from the lockstep state only
   (the players' positions and record yaws, the plan's members), the same on
   every console; a debug build's lab A/B (g_coop_perf_ab bit, cmd 5) turns it
   off at run time. */
/* the logic's and the drawing's reach, in 16ths of retail's m_clip_distance /
   m_far_distance, from the session's player count (s_sync.nm + 1): 2 players
   COOP_REACH2, 3-4 COOP_REACH4 (players themselves keep retail's). Taken
   once a frame into the DTCM (coop_view_frame). Off (bit 0x1000): v1.3's,
   2 players retail's, 3-4 10/16. */
#ifndef COOP_OPT_REACH
#define COOP_OPT_REACH 1
#endif
#ifndef COOP_REACH2
#define COOP_REACH2 12
#endif
#ifndef COOP_REACH4
#define COOP_REACH4 8
#endif
/* the nearest player's distance for players and bosses (coop_near_d): the
   least square, then one root (cstd::sqrt rounds, a monotonic map: the same
   answer as the least of the roots). Bit 0x2000. */
#ifndef COOP_OPT_NEARD_SQ
#define COOP_OPT_NEARD_SQ 1
#endif
/* an off-screen coin's collider test (coop_coin_mag): the players' positions
   of the frame's start, copied once into the DTCM (coop_view_frame), in place
   of a main RAM read of g_players and of each player per coin. Bit 0x4000. */
#ifndef COOP_OPT_COIN_SNAP
#define COOP_OPT_COIN_SNAP 1
#endif
/* the rooms shown (is_area_showing, the drawing only): the eight areas' flags
   of the frame's start in one DTCM byte, no call per actor. Bit 0x8000. */
#ifndef COOP_OPT_AREA_SNAP
#define COOP_OPT_AREA_SNAP 1
#endif
/* an actor's own RNG seed (its death id's hash) made only once it is sure to
   run, not for one the logic's view stops. Bit 0x10000. */
#ifndef COOP_OPT_RNG_LATE
#define COOP_OPT_RNG_LATE 1
#endif
/* the collider pass's gather (coop_native.cpp coop_collision_gather): the players'
   colliders put just below index 12 and the rest from 12 on, the walk
   starting at the first one, instead of every other collider moved up
   behind the players each frame. Same order, same pairs. Debug builds:
   g_coop_perf_ab 0x200000 = off. */
#ifndef COOP_OPT_CC_NOSHIFT
#define COOP_OPT_CC_NOSHIFT 1
#endif
/* the hooks with no retail body kept (coop_native.cpp coop_hook: the
   nearest player, the collider pass, the shadows...): one ARM `b` over
   the first word, not ldr pc, [pc, #-4] and its literal (no data read on
   each of their calls). Debug builds: g_coop_perf_ab 0x400000 = off. */
#ifndef COOP_OPT_HOOK_B
#define COOP_OPT_HOOK_B 1
#endif
/* COOP_NATIVE's wrappers that stand down in it, called no more: the
   particles (wbt_api.cpp Coop_Ptcl*, d_a_ply_methods.cpp, d_actor.cpp), the
   level objects' hits (wbt_context.cpp coop_object_event, d_bg_actor.cpp), the
   collider pass's puppet filter (coop_collision_skip), fBase_c's empty after_render
   (d_actor.cpp, kept in COOP_PERF builds: its timer) and the 4-player
   receive counters' log (coop_four.cpp coop_recv_4_diag, COOP_LOG builds). */
#ifndef COOP_OPT_NATIVE_DIRECT
#define COOP_OPT_NATIVE_DIRECT 1
#endif
/* COOP_OPT_WX_MANH 1: the world transfer's manifest (the newcomer's stream:
   each of its objects' fingerprints, coop_native.cpp coop_transfer_fill_man) carries
   one 32-bit hash of an object's block fingerprints instead of the 16-bit
   fingerprint of each 64-byte block (13 bytes an object, was 9 + 2 per
   block: 2.3 KB in place of 6.3 KB at Bob-omb Battlefield, 4 players). The
   source sent an object whole when any block differed (coop_transfer_take_man): the
   same choice from one compare. The manifest goes twice a newcomer (the
   arrival's second pass) at a packet a frame from a 3rd or 4th console: the
   4-player joins, one at a time, wait less. 0: one fingerprint a block, as
   v1.3.2 (the two do not pair: every console needs the same). Debug builds:
   the lab's cmd 5 bit 0x2000000 flips it (every console at once, between
   transfers). */
#ifndef COOP_OPT_WX_MANH
#define COOP_OPT_WX_MANH 1
#endif
/* COOP_OPT_LS4_D2 1: the input delay of 2 frames (67 ms, COOP_LS_DELAY2) in
   sessions of 3 and 4 players too, not 3 (100 ms): every console's input
   frames out a frame sooner (coop_native.cpp COOP_LS_D). Debug builds: the
   lab's cmd 5 bit 0x1000000 flips it live (each console files its own
   samples by frame: a change mid-session is safe). */
#ifndef COOP_OPT_LS4_D2
#define COOP_OPT_LS4_D2 0
#endif
CoopEnemyBlock *coop_send_enemies(void);
const CoopEnemyBlock *coop_recv_enemies(void);

/* The latest state received for an enemy the other console runs: ours is
   put back on it before every update (dActor_c::before_behavior). */
typedef struct CoopSnap {
    CoopEnemy e;
    u8  age;          /* link frames since received (stale past 30) */
    u8  pad;
    s32 vx, vy, vz;   /* fx32 per frame, from the last two receipts (extrapolation) */
} CoopSnap;
#define COOP_SNAPS 12
struct SharedFileRef;
typedef struct CoopLobby {
    u32 fp[26];      /* 13 SharedFileRef: M/L/W x (body, head, wait, wait_end), Luigi's head BTP */
    u8 done[4];      /* each figure set (or left a Yoshi) */
    u32 btp[12];     /* an empty texture sequence */
    u32 nmat[12];    /* each model's material count (0 in the file while shown) */
} CoopLobby;
typedef struct CoopSync {
    u8  seenDeath[4];
    u16 seenCoin[4];
    u16 coinRemote;   /* coins peers added to ours this course */
    s8  syncLevel;    /* course the counters belong to */
    u8  pageOut;      /* next death-table page to send */
    u16 enemyStart;   /* host: first enemy of this frame's window */
    CoopSnap snap[COOP_SNAPS];
    s16 hidden[6];
    u8  pad0;
    u8  spqNext;      /* next CoopSpawn slot to write */
    u8  spqSend;      /* rotating send index */
    u8  goneNext;
    s16 gone[8];      /* spawned ids removed lately: not spawned again (for 60 frames) */
    u16 goneF[8];
    CoopSpawn spq[COOP_SPQ]; /* what we spawned lately (sent in turn) */
    struct dActor_c *cur;    /* the actor whose update is running */
    struct dActor_c *dupe[4]; /* spawned twice: removed on its first update */
    u8  dupeNext, pendNext;
    u16 liveNext;     /* host: spawned object sent next */
    struct dActor_c *burstParent;
    struct dActor_c *rep[4];  /* replaying the other's action: its spawns are theirs */
    u8  repT[4];
    u8  repNext, pad6;
    s16 lastEv;       /* last object hit sent, and when (logFrame) */
    u16 lastEvF;
    s16 pin[4][4];    /* spawned items the owner stopped sending: id, x, y, z (kept there) */
    u8 pinNext, pinPad;
    u16 emF[3];       /* frame each local emitter was last kept */
    u32 emUid[3];     /* the remote player's emitters, here */
    u16 emPid[3];
    u8 ptSeen, ptPad2;
    u16 burstFrame;
    u8  burstN, pad5;
    u32 goneBits[16]; /* level objects gone here or there (any reason) */
    s16 pendId[4];    /* objects the other player broke: hit here, removed if still there */
    u8  pendT[4];
    struct SharedFileRef *files[128]; /* loaded files: anim pointer <-> FAT id */
    u8  seenObj;      /* objCnt of the received block already replayed */
    s8  objLevel;     /* course seenObj belongs to */
    u16 dc[8];        /* debug counters (read over gdb) */
    s16 dlast[4];
    char dbuf[40];    /* debug-print line (main RAM: the emulator reads it there) */
    u16 logN;         /* entries written (log[logN & 15] is next) */
    u16 logFrame;
    struct CoopLobby *lobby; /* the lobby figures' files (root heap; coop_lobby_drop frees them) */
    u16 storyPal[48]; /* Mario, Luigi, Wario's story icon rows */
    u8 storyPalOk;
    u16 profLast, profGt, profMax; /* DEBUG profile: tick at the last game frame, its g_global_timer, worst frame */
    u8 profSlow;
    u32 prof[5];      /* frame ticks, coop_tick ticks, coop_skip_actor ticks, coop_collision_skip calls, frames */
} CoopSync;
CoopSync *coop_get_sync(void);

#ifndef COOP_SWEEP
#define COOP_SWEEP 0
#endif
/* COOP_DEBUG_LEVEL n >= 0 (debug build): each console goes to level n once
   its player has control in the castle (coop_cannon.cpp): 0 the Test Map,
   7 Whomp's Fortress (its cannon opened). -1: off (release). */
/* COOP_START_LEVEL: where the co-op adventure starts (coop_start_file):
   1 the castle grounds (release), 2 inside the castle, at the course exits'
   entrance 0 (the debug build: no walk in for each test). */
#ifndef COOP_START_LEVEL
#if COOP_DEBUG
#define COOP_START_LEVEL 2
#else
#define COOP_START_LEVEL 1
#endif
#endif
#ifndef COOP_DEBUG_LEVEL
#if COOP_DEBUG
#define COOP_DEBUG_LEVEL -1 /* 0: Test Map */
#else
#define COOP_DEBUG_LEVEL -1
#endif
#endif

#define COOP_EV_NONE   0
#define COOP_EV_BOUNCE 1 /* the target stomped someone: bounce it off */
#define COOP_EV_EATEN  2 /* the sender's Yoshi took the target into its mouth */
#define COOP_EV_HIDE   3 /* ...swallowed it out of sight */
#define COOP_EV_EGG    4 /* ...laid it as an egg */
#define COOP_EV_SPIT   5 /* ...spat it out */
#define COOP_EV_ESCAPE 6 /* the sender mashed its way out of the target's mouth */

/* 100-byte per-player state packet (4x in one 466-byte MP broadcast). */
/* A particle effect the player's own code started: what, where (from the
   player, >> 12) and which way. pid: bits 0-13 id, 14 via new_simple, 15 has dir. */
typedef struct CoopParticle {
    u16 pid;
    s16 o[3];
    s16 d[3];
    u16 kind;         /* which Particle::EffectSystem starter: 0 New/new_simple, 1.. the water ones */
} CoopParticle;

/* Native sync (lockstep, like VS mode): every console runs every player with
   the real code from the same inputs. A packet carries the sender's input for
   its last COOP_LS_N frames (redundancy: a lost packet costs nothing) and a
   state fingerprint now and then. */
#ifndef COOP_NATIVE
#define COOP_NATIVE 1
#endif
#define COOP_LS_DELAY 3   /* input delay in frames (100 ms at 30 fps): the frame a sample is filed under, 4 players */
#define COOP_LS_DELAY2 2  /* ...2 players (67 ms): one hop. With 4 a client's input reaches the other
                             clients through the host's relay (ping 50-100 ms): at 2 the game held
                             for inputs every few frames (~22 fps), at 3 it keeps its 30 */
#define COOP_LS_MEET  3   /* the session's first common frame: the other player spawns, both reseed */
#define COOP_LS_N     6
typedef char CoopLinkStepDelayOk[COOP_LS_DELAY2 >= 1 && COOP_LS_DELAY2 <= COOP_LS_DELAY && COOP_LS_DELAY <= COOP_LS_MEET ? 1 : -1]; /* MEET's record is taken at frame MEET - DELAY >= 0 */
typedef struct CoopLinkStepIn {
    u16 keys;
    u16 yaw;          /* the camera's input yaw (g_local_input_record.input_yaw) */
    u8  tx, ty, touch, pad;
} CoopLinkStepIn;          /* 8 bytes */
/* its bits */
#define COOP_IN_KEYS        0x2fff /* keys: the buttons (PAD_ALL_MASK) */
#define COOP_IN_REPAIR      0x8000 /* keys: a repair asked, of the aid in bits 12 and 14 */
#define COOP_IN_REPAIR_LO   12     /* (the aid's bit 0 at 12, its bit 1 at 13 + 1) */
#define COOP_IN_REPAIR_HI   13
#define COOP_IN_BOSS_WAIT   0x4000 /* keys: a boss arena's intro waits (coop_boss_session) */
#define COOP_IN_HAS_PLAYER  0x20   /* touch: a player in the level, its character in bits 3-4 */
#define COOP_IN_CHAR_SHIFT  3
#define COOP_IN_CHAR_MASK   3
#define COOP_IN_LAKITU_DONE 0x40   /* touch: Lakitu's talk done on this console */
#define COOP_IN_PAUSED      0x80   /* touch: this console's pause menu open */
#define COOP_IN_PAUSED_SHIFT 7
#define COOP_IN_MSG_SEQ     0x3f   /* pad: the message boxes closed (count), the last choice above */
#define COOP_IN_ANS_SHIFT   6
/* CoopSyncV.tm (coop_sync_take_v): the state's timer (15 bits), or in a talk the talk's id
   (6 low bits) and the head's pitch; the body's animation plays once */
#define COOP_TM_ONCE       0x8000u
#define COOP_TM_TALK       0x4000u
#define COOP_TM_TALK_ID    0x3f
#define COOP_TM_TALK_SHIFT 8
typedef struct CoopLinkStepOwn {   /* the sender's own player after frame f: the truth */
    s16 f;            /* -1 = none yet */
    s16 ry;
    s32 x, y, z;
    u16 anim, afr;    /* animation (m_char_file_base >> 2) and its frame (curr_frame >> 8) */
    u32 st;           /* m_state */
    u16 mouth;        /* m_mouth_hold_timer: Yoshi swallows on its own when it runs out
                         (COOP_FIX_INVTIMER: bits 0-8, m_invincible_timer in 9-14); bit 15 m_is_airborne */
    s8  area;         /* m_area_id (a change of area empties the mouth timer) */
    u8  pad;
} CoopLinkStepOwn;         /* 28 bytes */
typedef struct CoopLinkStep {
    u8  magic;        /* 'L' */
    u8  epoch;        /* the session key: the level it runs (g_current_sublevel) */
    s16 last;         /* frame of in[COOP_LS_N - 1] */
    CoopLinkStepIn in[COOP_LS_N];
    u32 hash;         /* fingerprint of the state at hashFrame */
    s16 hashFrame;
    s16 sry;          /* the sender's player at the session start: angle... */
    s32 sx, sy, sz;   /* ...and position (initial state, exchanged once) */
    u8  sch;          /* ...and character (create_param & 3), star + 1 << 2. From own.f
                         COOP_NS_VF on, own.f's speeds (sx..sz), state timer (sry)
                         and step (sch) instead (coop_sync_take_v) */
    u8  sess;         /* 1: running the lockstep session `epoch`, 0: not (left, elsewhere), 3: on its way to `epoch` */
    u8  rng;          /* the actor random state after frame own.f (low 8 bits): desync alarm */
    u8  ack;          /* low byte of the newest peer input frame held: the sender resends from there */
    CoopLinkStepOwn own;
    u32 echoH;        /* a level change this console made: seq 3 | level 7 | entrance 8 | star+1 4 | mode 3 | return+1 7 */
} CoopLinkStep;            /* 108 bytes: rides in the enemy block's place (unused in native sync) */
typedef char CoopLinkStepFits[sizeof(CoopLinkStep) <= sizeof(CoopEnemyBlock) ? 1 : -1];
/* The 4-player mode (mods/extra/coop_four.cpp): a record as the host relays
   it, with what rides along it frame by frame. sess there is the state
   (bits 0-1) | the session's number << 3 (the host's plan; 0 in the
   2-player mode, whose bytes stay the v1.1 ones). */
#define COOP_LS4_NCMD 4
typedef struct CoopLinkStep4X {
    s16 cmdLast;              /* the world transfer's source: the frame of cmd[NCMD - 1] */
    u8  cmd[COOP_LS4_NCMD];   /* ...its apply counts by frame (as CoopTransfer's) */
    u8  age8;                 /* frames in this level / 8 (255: more) */
    u8  wxf;                  /* bit 0: a world transfer runs here */
} CoopLinkStep4X;                   /* 8 bytes */
typedef struct CoopLinkStep4 {
    CoopLinkStep ls;                /* its console's record (ls.ack: ours, set on receipt) */
    u8 ack[COOP_MAX_PLAYERS]; /* low byte of the newest input frame it holds of each aid */
    CoopLinkStep4X x;
} CoopLinkStep4;                    /* 120 bytes */
/* The host's plan (every parent packet): which consoles form a session. */
typedef struct CoopPlan {
    u8  pl[COOP_MAX_PLAYERS]; /* by aid: its session's number << 3 | its role (0 none / both fresh,
                                 1 the world's source, 2 the newcomer, 3 a member who has the world) */
    u8  frOld;                /* the session that starts over at its frame fr (0: none) */
    u8  pad;
    s16 fr;
} CoopPlan;                   /* 8 bytes */
#define COOP_SESS(s) ((s) & 3)
#define COOP_MINIGAME_RNG_SEED 0x0badcafe /* g_minigame_rng at a session's start, every console alike */
#define COOP_PLAYER_RNG_SEED   0x1234abcd
/* file_flags: a door unlocked (with a star, with a key), shifted by its
   variant's entry; a key held (door.cpp's DOOR_SAVE_* and key bits) */
#define COOP_DOOR_STAR_UNLOCKED 0x8000u
#define COOP_DOOR_KEY_UNLOCKED  0x100u
#define COOP_DOOR_KEY_HELD      2u
#define COOP_HEAP_SPARE 0x10000 /* (a heap keeps 64 KB more than our block: the game's own) */
#define COOP_HOST_BIT   0x01 /* connectedMask: the host (aid 0) */
#define COOP_GUEST_BITS 0x0e /* connectedMask: the guests (aids 1-3) */
#define COOP_GEN(s)  ((u8)(s) >> 3)
int coop_native(void);        /* native sync on (replication code stands down) */
int coop_native_running(void); /* the lockstep is running in this stage */
void coop_start_file(void);    /* the co-op adventure starts: start_file(1, 0), intro skipped, players apart */
void coop_native_begin(void);  /* stage start: new session, same seeds everywhere */

typedef struct CoopPlayerState {
    u8  magic;        /* 0x00: COOP_PKT_CHILD */
    u8  flags;        /* 0x01: COOP_FLAG_* */
    u8  levelId;      /* 0x02: g_current_sublevel */
    u8  areaId;       /* 0x03: m_area_id */
    s32 pos_x;         /* 0x04: fx32 */
    s32 pos_y;         /* 0x08: fx32 */
    s32 pos_z;         /* 0x0C: fx32 */
    s16 rot_y;         /* 0x10: m_angle.y */
    u16 animId;       /* 0x12: m_char_file_base >> 2 */
    u16 anim_frame;    /* 0x14: curr_frame >> 8 (4.4 fixed) */
    u8  character;    /* 0x16: create_param & 3 (0=Mario,1=Luigi,2=Wario,3=Yoshi) */
    u8  hatCharacter; /* 0x17: m_character & 3 */
    u16 eventSeq;     /* 0x18: monotonic event counter (Phase 2) */
    u8  eventType;    /* 0x1A: world/enemy/star event type */
    u8  eventParam;   /* 0x1B: event payload */
    CoopFx fx;        /* 0x1C */
    u8  ptSeq;        /* bumps per one-shot particle (one[]) */
    u8  ptPad;
    CoopParticle em[3];   /* the emitters its player keeps alive this frame */
    CoopParticle one[3];  /* the last one-shot particles (ring, ptSeq) */
} CoopPlayerState;

/* 116-byte parent broadcast packet: all 4 players' latest states. */
#define COOP_BULK 200 /* the world transfer's room in a packet (parent: players[1]) */
typedef struct CoopChildPacket {
    CoopPlayerState st;
    CoopEnemyBlock en;  /* the enemies nearest to this child's player */
    u8 bulk[COOP_BULK]; /* the world transfer (mods/extra/coop_native.cpp) */
} CoopChildPacket;
/* the link's sends and receives, through the world transfer's bulk room */
void coop_send_echo(const void *src, void *dst, unsigned int n);
void coop_send_tail(const void *src, void *dst, unsigned int n);
void coop_on_port_recv_x(void *arg);
int coop_repl_on(void); /* active, outside a lockstep session: one console acts for the other */
void coop_on_port_recv(void *arg); /* the link's own (coop_on_port_recv_x calls it first) */

typedef struct CoopParentBroadcast {
    u8  magic;         /* 0x00: COOP_PKT_PARENT */
    u8  connectedMask; /* 0x01: bitmask of connected AIDs (bit 0 = host) */
    u16 seq;           /* 0x02: broadcast sequence */
    CoopPlayerState players[COOP_BC_PLAYERS]; /* 0x04 (two players: maxEntry 1) */
    CoopEnemyBlock enemies;                    /* the host's enemies */
} CoopParentBroadcast;

/* Lifecycle */
void coop_start_host(void);
void coop_start_join(void);
void coop_stop(void);
void coop_tick(void);
void coop_tick_outside(void); /* coop_tick unless a lockstep session sends (coop_sync_step) */

/* Queries */
int coop_is_active(void);
void coop_fix_life_icon(void);
void coop_fix_life_icon_heads(void); /* coop_fix_life_icon + the story minimap heads (dMeter_c::init_resources) */
void coop_lobby_mario(void);  /* the lobby figures as the saved characters (mods/wbt_context.cpp) */
int coop_lobby_char(int);     /* figure slot 0 host, 1 guest: its saved character, -1 not known yet */
void coop_entry_frame(void);  /* coop_tick, every frame: coop_lobby_mario + the "YOU ARE" screen */
void coop_intro_in_place(u32, u32, u16);
void coop_intro_aid(void);    /* leaving "YOU ARE": g_link_local_player_id back to 0 once the lobby scene is gone */ /* lobby START: "YOU ARE" in the live lobby (start_scene_fade's arguments: its fallback) */
int coop_peer_linked(void);
void coop_enter_lobby(void); /* title menu -> VS lobby scene */
void coop_lobby_link(void);  /* link mode 3 step while the co-op lobby runs */
void coop_lobby_link_x(void); /* the same, then the arrival hold, the "Touch to start" gate and the guest's slot 0 name (mods/extra) */
void coop_lobby_start(void); /* host: leave the lobby for the adventure */
int coop_menu_hook(int result);  /* main menu: VS -> co-op save select; a test ROM's role picks for it */
int coop_take_auto_start(void *menuFader); /* title menu: start the adventure after the lobby (once) */
int coop_lobby_go(void);     /* this console should leave the lobby now */ /* connected and a peer packet arrived recently */
int coop_is_host(void);
int coop_get_local_aid(void);
int coop_get_connected_mask(void);
int coop_get_wm_state(void);
int coop_debug_due(void);

/* Hybrid remote players: fill player slot's PadInputState (0x18 bytes)
   from its peer's last input; 0 when it is not in this stage/area. */
CoopFx *coop_local_fx(void);
const CoopFx *coop_peer_fx(int slot);
u8 *coop_seen_dust(int slot);
u8 *coop_seen_event(int slot);
void coop_send_event(int type, int target_slot, int arg);

/* State access */
CoopPlayerState *coop_get_local_state(void);
const CoopPlayerState *coop_get_peer_state(int aid);

/* Menu state (Green Co-Op save selection screen) */
void coop_set_save_select_green(int enabled);
int  coop_is_save_select_green(void);
void coop_tint_sub_bg_green(void);

/* Puppet / color mapping helpers */
int  coop_puppet_to_aid(int slot);
int  coop_slot_of_aid(int aid);  /* its player's g_players slot: 0 ours, the others in aid order (coop_puppet_to_aid's inverse) */
int  coop_color_aid(int player_no);
void coop_map_player_icon(int slot, int x, int y, int big); /* minimap: the head of the character played */
/* The link quality icon (mods/extra/coop_net.cpp) */
void coop_net_recv(void);                     /* a packet of the other's came (wireless interrupt) */
void coop_net_frame(void);                  /* each frame's link step (coop_sync_step) */
void coop_net_held(int held, int count);    /* its hold; count: a session frame that judges the link */
void coop_net_hold(int waited, int paused); /* each vblank of a hold */
void coop_net_load(void);                   /* the HUD's sheets are in (coop_fix_life_icon_heads) */
void coop_net_draw(void);                   /* the icon, with the minimap's sprites */
int coop_net_level(void);                   /* the bars, 0-3 (the lobby's icon, link_get_signal_level) */
void coop_net_loading_scene(void);                     /* the icon on "LOADING GAME DATA..." (coop_guest_wait_link) */
int  coop_is_peer_in_stage(int slot, u8 levelId, s8 areaId);
int  coop_read_puppet_state(int slot, u8 levelId, s8 areaId, s32 *posXYZ, s16 *rot_y, u16 *animId, u16 *anim_frame);
int  coop_publish_local_state(u8 levelId, s8 areaId, const s32 *posXYZ, s16 rot_y, u16 animId, u16 anim_frame, u8 ch, u8 hatCh);

#ifdef __cplusplus
}
#endif

#endif /* SM64DS_COOP_H */
