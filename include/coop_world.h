/* coop_world.h: the shared world with no lockstep (1.4, COOP_NOLS: include/coop.h).
 *
 * Each console runs its own player from its own pad and every object of the
 * level with its retail code, at once, and never waits for another console.
 * What is not ours comes three ways:
 *  - truths: every other player's state, every frame: its puppet here (a
 *    daPly_c in g_players[1..3] whose own code does not run: nols.inc puts it
 *    where its owner says, coop_world_puppet tells the rest);
 *  - events (CoopWorldEv): reliable and in order, per sender: each record
 *    carries the oldest ones not yet acked by every member, again and again,
 *    until each member's record acks them (coop_world_send);
 *  - snapshots: an object's state from the console that decides for it,
 *    newest first, never resent (CoopWorldClass.put / .take).
 *
 * ONE console decides each interaction, and every console plays its result:
 *  - our own player's doing (a stomp, a punch, a coin or a star taken, a
 *    grab, a door, a talk, an enemy touched): ours. coop_cc_process (the
 *    collision pass) sends each new meeting of our player's colliders with an
 *    object (COOP_WEV_HIT) or a puppet (COOP_WEV_PHIT); the others write it
 *    into that object's (that player's) collider after their own pass, as if
 *    our puppet had met it there: its own retail code plays it.
 *  - damage to our own player: ours. A puppet's colliders never land on
 *    anything here (coop_cc_process drops their marks on objects and keeps
 *    only the passive ones on our player), and a puppet is never vulnerable
 *    (daPly_c::is_vulnerable): its owner's console decides, its truth shows it.
 *  - what an object does on its own: the console that owns it (the nearest
 *    player's, with hysteresis, or the one whose player acts on it, a held
 *    object's holder: COOP_WCF_NEAREST / COOP_WCF_CLAIM), else the level
 *    authority's. The others run it too (a prediction) and ease it toward
 *    its owner's snapshots.
 *  - the level authority (coop_world_authority): the member longest in the
 *    level (the first to come); when it goes, the next oldest, its own copy
 *    of the level the truth from then on (no world transfer). It decides for
 *    the objects nobody owns, the level-wide state, and two claims at once.
 *
 * An object's id (CoopWid) is the same on every console: its death table id
 * for the level's own objects. Every function here is C, and runs only under
 * COOP_NOLS while a session runs (coop_world_on): out of one, they answer as
 * the solo game (we own everything, no puppet, no event sent).
 *
 * Stable interface: extend it (new event types, new class flags, new fields
 * at the END of a struct), never change what is here. CORE-API.md (stability
 * notes) says how to add one actor class. */
#ifndef COOP_WORLD_H
#define COOP_WORLD_H
#include "coop.h"

#ifdef __cplusplus
struct dActor_c;
struct daPly_c;
struct dCc_c;
extern "C" {
#else
typedef struct dActor_c dActor_c;
typedef struct daPly_c daPly_c;
typedef struct dCc_c dCc_c;
#endif

/* ---- ids ---- */
typedef u16 CoopWid;
#define COOP_WID_NONE 0xffff
#define COOP_WID_RIDE 0xfffe /* (a snapshot's wid) our player's place on what it stands on (G6: classes.inc) */
#define COOP_WID_STREAM 0xfffd /* (a snapshot's wid) a package's bulk, in the room the snapshots left (G12: classes.inc) */
#define COOP_WID_LVSTREAM 0xfffc /* (a snapshot's wid) a level package's bulk: its level (1 byte), its bytes (CoopLvPkg) */
#define COOP_WID_DIDS 512    /* 0..511: a level object's death table id (m_death_table_id) */
#define COOP_WID_DYN  0x8000 /* an object born in play: COOP_WID_DYN | its maker's aid << 12 | its number (0x8000-0xbfff,
                                in its m_death_table_id: CORE-API.md §11, coop_world/w_dyn.inc) */
#define COOP_WID_IS_DYN(w) (((w) & 0xc000) == COOP_WID_DYN)
#define COOP_WID_PLY(aid) (0xfff0 | (aid)) /* (a COOP_WEV_SPAWN's maker) a player: its aid */
#define COOP_AID_NONE 0xff
CoopWid coop_world_wid(const dActor_c *a);  /* a's id (COOP_WID_NONE: not shared: each console runs its own) */
dActor_c *coop_world_find(CoopWid w);       /* the live object of that id here (0: none) */

/* ---- the session as the core sees it ---- */
int coop_world_on(void);                    /* 1: a session runs (others here) */
int coop_world_me(void);                    /* our aid */
u32 coop_world_members(void);               /* the aids in the session, ours too (bit a) */
daPly_c *coop_world_player(int aid);        /* aid's player here: ours, or its puppet (0: none) */
int coop_world_aid_of(const dActor_c *a);   /* a player's aid (-1: not a player of the session) */

/* ---- puppets: what the world may read of another player ----
   Its daPly_c holds its owner's newest truth carried on (m_pos, m_prev_pos,
   m_angle, m_speed, m_horz_speed, m_area_id, m_is_airborne, its animation
   (coop_head_held), its mouth and invincibility timers, and its owner's
   m_state and m_state_step while the stage runs: coop_puppet_in puts them,
   coop_puppet_out takes them back); this holds the rest. */
typedef struct CoopPuppet {
    u8  aid;        /* its player's aid */
    u8  on;         /* 1: a truth shown (0: none yet, or gone) */
    u8  ch;         /* its character (create_param & 3) | the real one << 2 */
    u8  age;        /* our frames since its newest truth */
    u16 floorWid;   /* the object it stands on (COOP_WID_NONE: the level's ground) */
    u16 heldWid;    /* the object in its hands or mouth (COOP_WID_NONE: none) */
    s32 vx, vy, vz; /* its step per frame (fx32) */
} CoopPuppet;
const CoopPuppet *coop_world_puppet(const dActor_c *a); /* a puppet's (0: our own player, or not a player) */
int coop_world_is_puppet(const dActor_c *a);

/* ---- events ---- */
enum {
    COOP_WEV_NONE = 0,
    COOP_WEV_KILL,    /* wid gone for good (its death table bit set): arg[0] how (COOP_WHOW_*), arg[1] by aid */
    COOP_WEV_HIT,     /* our player's collider met wid's: arg[0..3] the flags wid's got (dCc_c hit_flags),
                         arg[4..5] wid's collider (its byte offset in the actor): played here by the sender's puppet */
    COOP_WEV_PHIT,    /* ...a puppet's (wid: its aid): its own console plays it on its own player */
    COOP_WEV_OWN,     /* wid decided by arg[0] from now (a handover, a claim, the authority's ruling) */
    COOP_WEV_STATE,   /* wid's state: arg[0] its key, arg[1..4] its value (a switch, a door, a box): its class's event */
    COOP_WEV_SPAWN,   /* wid (COOP_WID_DYN) born at its maker's decider: arg[0..1] profile (bits 0-8), its area + 1
                         (bits 9-12), arg[2..5] param, arg[6..7] its maker's wid (COOP_WID_PLY: a player); a PLACE follows */
    COOP_WEV_DESPAWN, /* wid (COOP_WID_DYN) gone at its decider: a copy here has its line's wait, then goes */
    COOP_WEV_CLASS,   /* its class's own: arg[0] its code, arg[1..7] its payload (CoopWorldClass.event) */
    COOP_WEV_LEVEL,   /* the level's state, no object (wid COOP_WID_NONE): arg[0] its key, arg[1..7] its value:
                         coop_world_level_in (classes.inc), keys by package: 0x10-0x1f WP-W, 0x20-0x2f WP-S,
                         0x30-0x37 WP-K, 0x38-0x3f WP-R, 0x40-0x47 WP-Y, 0x48-0x4f WP-D, 0x50-0x57 WP-B3,
                         0x58-0x5f G7a (coop_world/w_g7a_lv.inc), 0x60-0x67 WP-H (0x60: SSL's Klepto, its decider's
                         state and path node: coop_lv16_wph, coop_world/w_mount.inc) (a key range: HOOKS.md) */
    COOP_WEV_PLY,     /* (G7a) its sender's player's flags the world reads (metal, vanish, wings...): 4 bytes */
    COOP_WEV_ACT,     /* (G7b) a hit's verdict, a player against a player: arg[0] its code, arg[1..7] its data
                         (wid: the object, or the player's aid) */
    COOP_WEV_PLACE,   /* (B, CORE-API.md §11.5) a born object's place: arg[0..5] x, y, z >> 12, arg[6..7] its angle y */
    COOP_WEV_TAKE,    /* (§11.7, coop_world/w_take.inc) a take of wid: arg[0] 0 by its sender (arg[1] its aid; 0xff: it
                         asks the authority), 1 the authority's verdict (arg[1] the aid that takes it); arg[2-3] its
                         taker's coins after it (WP-K), arg[4] a red coin's number there (WP-S) */
    /* a new type: here, before COOP_WEV_N, its length in s_wev_len (coop_world.cpp), played by coop_world_pkg_play */
    COOP_WEV_N
};
#define COOP_WHOW_ANY   0 /* (a death table bit seen: how is not known) */
#define COOP_WHOW_HIT   1 /* by a player's collider (a COOP_WEV_HIT came first: its death plays there) */
typedef struct CoopWorldEv {
    u8  type;    /* COOP_WEV_* */
    u8  from;    /* its sender's aid (set on receipt) */
    u16 wid;     /* what it is about (COOP_WID_NONE: nothing) */
    u8  arg[8];  /* by type (only its type's bytes go out: coop_world.cpp's s_wev_len) */
} CoopWorldEv;
int coop_world_send(const CoopWorldEv *e);  /* out to every member, in order, until each has it (0: the queue is full) */

/* ---- who decides ---- */
u8  coop_world_authority(void);             /* the level authority's aid */
int coop_world_am_authority(void);
int coop_world_auth_final(void);            /* 1: the authority picked with every member's frames in the level known (it stays until the members change); 0: a first pick, or no session */
u8  coop_world_owner(CoopWid w);            /* the aid deciding for w (COOP_AID_NONE: nobody: the authority) */
int coop_world_decides(const dActor_c *a);  /* 1: this console decides what a does (its owner, or the authority) */
void coop_world_claim(CoopWid w);           /* ours from now (our player acts on it): sent; the authority settles two claims */
void coop_world_give(CoopWid w, u8 aid);    /* ours to aid (its player nearer): sent */

/* ---- classes: what a kind of object shares ---- */
#define COOP_WSNAP_MAX 16
typedef struct CoopWorldClass {
    u16 profile;    /* the actor's actor_id_value (PROFILE_*); 0 ends the table */
    u8  len;        /* its snapshot's bytes (0..COOP_WSNAP_MAX; 0: none) */
    u8  flags;      /* COOP_WCF_* */
    void (*put)(const dActor_c *a, u8 *d);             /* its decider: its state now, len bytes */
    void (*take)(dActor_c *a, const u8 *d, s32 age);   /* the others: toward that state (age: about our frames since it was taken) */
    void (*event)(dActor_c *a, const CoopWorldEv *e);  /* a COOP_WEV_STATE / COOP_WEV_CLASS about it (0: none) */
    int (*want)(const dActor_c *a);  /* its snapshot's turn, with a place free: 1 it goes out now, 0 not this
                                        time (0: no function, always: a line without it is one) */
} CoopWorldClass;
#define COOP_WCF_NEAREST 0x01 /* decided by the nearest player's console (hysteresis), else the authority's */
#define COOP_WCF_CLAIM   0x02 /* our player's colliders meeting it make it ours (pushed, grabbed, kicked) */
#define COOP_WCF_CLOCK   0x04 /* moved by the level clock (coop_world_clock): no snapshot, no owner */
#define COOP_WCF_ALWAYS  0x08 /* snapshots even far from every other player (a boss) */
#define COOP_WCF_DYN     0x10 /* (B) only the born copies of its profile (a COOP_WID_DYN wid), not the level's own of it
                                 (the bombs, not their droppers). The class flags' last free bit: the next flag goes in
                                 the line's CoopWorldDyn or in G7a's table line */
const CoopWorldClass *coop_world_class(u16 profile); /* (0: not shared: its retail code on each console, alone) */
/* the common snapshot: position (x, y, z >> 12), angle y, step per frame >> 12: 11 bytes */
#define COOP_WSNAP_POS 11
void coop_world_put_pos(const dActor_c *a, u8 *d);
void coop_world_take_pos(dActor_c *a, const u8 *d, s32 age); /* carried on by its step, eased (3/4 a snapshot), put at once past 400 units */

/* ---- the level clock ---- */
s32 coop_world_clock(void); /* frames since the authority came in (its count, eased to here): what timed movers read */

/* ---- lab counters (COOP_DEBUG, /api/mem at the xMAP's address) ----
   0 events sent (first time) 1 events resent 2 events taken 3 events dropped (queue full)
   4 HIT out 5 PHIT out 6 hits played 7 owner changes 8 snapshots out 9 snapshots in
   10 snapshots put at once 11 clock snaps 12 rulings (two claims) 13 HIT with no object here
   14 the longest queue 15 records with a world block taken */
extern u32 g_coop_world_st[16];

/* ---- the core's own hooks (nols.inc, mods/hitbox.cpp) ---- */
#define COOP_WORLD_BLK 46 /* a record's world block: CoopLinkStep in[0..4] (40 bytes: only in[5], the newest
                             input, is read with no lockstep) and hash, hashFrame (6: no fingerprints) */
typedef struct CoopWorldSes {
    s32 F;          /* our session frame (-1: no session) */
    s8  level;      /* g_current_sublevel */
    u8  me;         /* our aid */
    u8  mask;       /* the aids in the session, ours too */
    u8  slot[4];    /* each aid's player slot here (g_players[slot]; 255: none) */
    u8  ch;         /* our player's character byte (CoopPuppet.ch) */
    u8  pad;
    u16 inLvl;      /* our frames in this level (the authority: the longest here) */
} CoopWorldSes;
void coop_world_frame(const CoopWorldSes *s);   /* each frame, before the stage runs */
void coop_world_out(u8 *blk);                   /* our record's world block */
void coop_world_in(int aid, const u8 *blk, s16 f); /* a member's record's (f: its frame) */
void coop_world_truth(int aid, const s32 *step, u8 age); /* its puppet's step and age (nols.inc) */
int  coop_world_char_of(int aid);               /* its character byte (CoopPuppet.ch; -1: none yet) */
void coop_world_gone_in(int did);               /* (nols.inc) a KILL taken: the death table bit, its object later
                                                   (~did: at once, no death of its own plays here) */
void coop_world_restart(void);                  /* (frame.inc) our session left for another in this level: what we knew of
                                                   it goes, as at its end (its owners, its events not taken), the world on */
void coop_cc_process(void);                     /* dCc_c::process (mods/hitbox.cpp branches here) */
int  coop_cc_mark(dCc_c *h, dCc_c *o, u32 hid, u32 oid, u32 shared); /* a touching pair marked as the rules say,
                                                   our meetings out: bit 0 h may be pushed, bit 1 o (both passes) */
void coop_cc_after(void);                       /* after a pass: the others' hits played (coop_native's fast pass) */
int  coop_ply_vulnerable(daPly_c *p);           /* daPly_c::is_vulnerable (a puppet never is) */
void coop_world_pkg_frame(void);                 /* (classes.inc) the packages' frame, just after coop_world_frame */
u32  coop_world_pkg_evbits(void);                /* (classes.inc) the s_event_flags bits the packages own: their events set
                                                   and clear them, a meeting's union (coop_meet_sync) leaves them */

/* ---- for the packages ---- */
int coop_world_replay_hit(CoopWid w, u16 off, u32 flags, u8 by); /* wid's collider (off) marked by aid by's player after
                                                   the next pass, as a COOP_WEV_HIT is (1: queued, 0: full or no such off) */
int coop_world_met(CoopWid w, u16 *off, int max); /* wid's colliders our player met in this pass and the last: their offs */
int coop_world_snap_now(CoopWid w, const u8 *d, int len); /* a snapshot of ours (len bytes) first among this frame's
                                                   (after coop_world_frame, which picks them): the others one place on, one
                                                   of the scan's dropped when all were taken, in turn (none: the last)
                                                   (1: taken, 0: no session or bad len) */
int coop_world_take(dActor_c *a); /* (CORE-API.md §11.7, coop_world/w_take.inc) our player's collect code, a shared object
                                     it is about to take: 1 take it now, 0 not now (another has it, or the authority
                                     decides: its class's event gets the verdict, COOP_WEV_TAKE) */

/* ---- (B, CORE-API.md §11, lots/b-dyn.md) objects born in play: one console makes each ----
   The decider of its maker (the actor whose code makes it, or coop_world_parent_set's) makes it with its
   retail code and gives it its wid; its word goes out the next frame (COOP_WEV_SPAWN, COOP_WEV_PLACE, its
   class's first snapshot). The others never make it with their own code: ONE (their spawn gives 0: a call
   site that tests it), DEAD (born dead, as one killed before: a site that does not), HOLD (the launcher
   itself held: its update does not run there); the core makes their copy at the PLACE (MAKE), with the
   same wid. Each copy ends by its own code (a replayed HIT); its decider's DESPAWN is the net. Its
   maker's console decides it (the authority once it left; AUTH: the authority, its maker each console's own): coop_world_wid, find, owner and decides, the
   snapshots of its class and the replayed HITs are as for a level object; claim and give not yet (they
   pass it by), nor is a member who comes told the ones born before (lots/b-dyn.md: their lives are
   short). One line per shared child: */
enum { /* (enum, not macros: B3's and WP-D's code under #ifdef COOP_WDF_ONE / COOP_WDF_MAKE waits for its own switch) */
    COOP_WDF_MAKE  = 0x01, /* the others' copy made by the core at the PLACE (coop_spawn, as its maker did) */
    COOP_WDF_ONE   = 0x02, /* elsewhere its spawn gives 0 (its call site tests it) */
    COOP_WDF_KEEP  = 0x04, /* not shared: each console its own (a line that keeps a narrower param out of a wider one) */
    COOP_WDF_PLACE = 0x08, /* the copy takes the PLACE's course (m_prev_angle.y) */
    COOP_WDF_DEAD  = 0x10, /* elsewhere it is born dead (the default with no ONE: a call site that writes in it) */
    COOP_WDF_HOLD  = 0x20, /* its launcher (hprof, hval) not run where it is not decided (an unseen one: no model) */
    COOP_WDF_AUTH  = 0x40, /* a maker each console has its own (no wid: a butterfly): the level's authority makes it */
    COOP_WDF_OURS  = 0x80  /* (WP-S 28/12) ours whatever code runs: our player's own (the silver star its hurt drops,
                              daPly_c::drop_star, inside its hurter's call under water: st_hurt_water_init). The
                              flags' last bit (B 28/12): a next flag goes in CoopWorldDyn's pad */
};
typedef struct CoopWorldDyn {
    u16 profile;      /* the child's actor_id_value (0 ends a table) */
    u8  flags;        /* COOP_WDF_* */
    u8  wait;         /* frames a copy may outlive its decider's DESPAWN (its own end first) (0: 30) */
    dActor_c *(*make)(dActor_c *parent, const CoopWorldEv *spawn); /* (reserved: 0; MAKE's copy is the core's, at the PLACE) */
    void (*born)(dActor_c *a, dActor_c *parent, int made); /* each console, its wid set (made 1: the core's copy) (0: none) */
    void (*gone)(dActor_c *a); /* a copy still here wait frames after the DESPAWN (0: destroyed; never one a player holds or stands on) */
    u16 pmask, pval;  /* shared when (param & pmask) == pval (its low 16 bits) */
    u16 hprof, hval;  /* HOLD (resident lines): its launcher, profile hprof with (param & pmask) == hval */
    u16 sfx, pad;     /* the sound its launcher plays there, played here as its copy comes (0: none) */
} CoopWorldDyn;
void coop_world_parent_set(dActor_c *a); /* the maker of what is born now (a retail call replayed out of its actor: WP-D's
                                            break, B3's respawn), 0 after it; the core puts it back to 0 each frame */
/* (coop_native's hooks: coop_spawn, coop_before_init, coop_sync_cull, the cleanup) */
int  coop_world_dyn_spawn(u32 profile, u32 param, s16 did, u16 *parent); /* before a spawn: 0 as retail, 1 none (ONE),
                                            2 born dead (DEAD), 3 ours to tell (its maker's wid: coop_world_dyn_new after) */
void coop_world_dyn_new(dActor_c *a, u32 param, u16 parent);
int  coop_world_dyn_hold(const dActor_c *a); /* 1: a HOLD launcher another console decides: its update not run here */
void coop_world_dyn_hold_mask(u32 *own); /* the HOLD launchers' profiles, in coop_sync_cull's */
void coop_world_dyn_end(dActor_c *a);    /* a born one's cleanup: ours, its DESPAWN */
extern u8 g_coop_wdyn_dead;              /* the next actor born dead (coop_before_init) */

/* ---- a shared seed (B, G7a 27/12): a retail draw the same on every console ----
   Retail code that draws (g_actor_rng) where every console must draw alike (a butterfly's release, a boss's
   flames): seed it from what every console shares (an object's placement, a boss's phase, an object's own age
   since its birth; never the frame, never a count of this console's), run it, put the stream back:
       int was = coop_world_rng_in(coop_world_seed(a, b));
       ... the retail code ...
       coop_world_rng_out(was);
   Inline: no resident byte, so a level package's code may use it too. The LCG takes any seed, 0 too. */
static inline u32 coop_world_seed(u32 a, u32 b) {
    u32 h = a * COOP_HASH_GOLDEN ^ b * COOP_HASH_MIX1;
    h ^= h >> 16;
    h *= COOP_HASH_LOWBIAS1;
    h ^= h >> 15;
    h *= COOP_HASH_LOWBIAS2;
    return h ^ h >> 16;
}
static inline int coop_world_rng_swap(int *v, int seed) {
    int was = *v;
    *v = seed;
    return was;
}
#define coop_world_rng_in(seed) coop_world_rng_swap(&g_actor_rng.value, (int)(seed)) /* g_actor_rng's value before */
#define coop_world_rng_out(was) ((void)(g_actor_rng.value = (was)))

/* ---- level packages: a package's code in its level's own overlay (CORE-API.md §10) ----
   A level's overlay (s_level_overlay_ids, stage_scene.cpp) is loaded only while that level runs,
   in the slot every level overlay shares: code there costs no resident byte, up to the overlay's
   room in the slot (dead.md: 4 to 18 KB a level; HIGH_MT none). A package's code and data for
   level NN (SUBLEVEL_*, two digits) go between
       #pragma section coop_lvNN begin
       ...
       #pragma section coop_lvNN end
   (every level's section is declared once, just below: a package never
   writes its own define_section; fast_mod_build puts .coop_lvNN in that overlay, from any unit, its
   report says the room left, and it stops the build if a CoopLvPkg is not in its level's overlay),
   with its
   CoopLvPkg there too, and its line COOP_LV(NN, name, evbits) in coop_world/lv_pkgs.inc.
   Nothing const in it: CodeWarrior puts const data in .rodata, resident, section or not (the
   CoopLvPkg and the package's tables: plain data, loaded with the overlay, as rooms.inc's).
   The core calls a level package's hooks only while its overlay is loaded (the guard:
   s_loaded_level_overlay), each after the resident packages' (classes.inc); out of its level
   (another one, or between two) nothing of it runs and what comes for it is dropped. Nothing
   resident may point into it (it is another level's code in the next level): the core asks
   again each time (coop_world_class: the profile's class, the loaded level's then). */
/* ---- every level package's section, declared once (CORE-API.md §10, HOOKS.md wps-lv, wpr-lvsec).
   Here in coop_world.h, so any unit that has CoopLvPkg has every section declared before its
   code: coop_world.cpp's packages and a package in its own unit alike (WP-C, coop_cannon.cpp).
   A package writes only "#pragma section coop_lvNN begin" and "... end" around its code, no
   define_section of its own (a unit that keeps one writes it word for word as below: CodeWarrior
   takes the same one twice, p16dup). CodeWarrior ignores, without a word, a "section ...
   begin" on a section not declared yet: the code goes resident; fast_mod_build stops the build then
   (each CoopLvPkg of coop_world/lv_pkgs.inc must sit in its level's overlay). NN is the level's
   SUBLEVEL_* on two digits; fast_mod_build puts .coop_lvNN and .coop_lvNN_bss in that level's
   overlay, from any unit. A section no package uses costs nothing (no byte, no lcf line). */
#ifndef COOP_LV_SECTIONS_H
#define COOP_LV_SECTIONS_H
#pragma define_section coop_lv00 ".coop_lv00" ".coop_lv00_bss" RWX
#pragma define_section coop_lv01 ".coop_lv01" ".coop_lv01_bss" RWX
#pragma define_section coop_lv02 ".coop_lv02" ".coop_lv02_bss" RWX
#pragma define_section coop_lv03 ".coop_lv03" ".coop_lv03_bss" RWX
#pragma define_section coop_lv04 ".coop_lv04" ".coop_lv04_bss" RWX
#pragma define_section coop_lv05 ".coop_lv05" ".coop_lv05_bss" RWX
#pragma define_section coop_lv06 ".coop_lv06" ".coop_lv06_bss" RWX
#pragma define_section coop_lv07 ".coop_lv07" ".coop_lv07_bss" RWX
#pragma define_section coop_lv08 ".coop_lv08" ".coop_lv08_bss" RWX
#pragma define_section coop_lv09 ".coop_lv09" ".coop_lv09_bss" RWX
#pragma define_section coop_lv10 ".coop_lv10" ".coop_lv10_bss" RWX
#pragma define_section coop_lv11 ".coop_lv11" ".coop_lv11_bss" RWX
#pragma define_section coop_lv12 ".coop_lv12" ".coop_lv12_bss" RWX
#pragma define_section coop_lv13 ".coop_lv13" ".coop_lv13_bss" RWX
#pragma define_section coop_lv14 ".coop_lv14" ".coop_lv14_bss" RWX
#pragma define_section coop_lv15 ".coop_lv15" ".coop_lv15_bss" RWX
#pragma define_section coop_lv16 ".coop_lv16" ".coop_lv16_bss" RWX
#pragma define_section coop_lv17 ".coop_lv17" ".coop_lv17_bss" RWX
#pragma define_section coop_lv18 ".coop_lv18" ".coop_lv18_bss" RWX
#pragma define_section coop_lv19 ".coop_lv19" ".coop_lv19_bss" RWX
#pragma define_section coop_lv20 ".coop_lv20" ".coop_lv20_bss" RWX
#pragma define_section coop_lv21 ".coop_lv21" ".coop_lv21_bss" RWX
#pragma define_section coop_lv22 ".coop_lv22" ".coop_lv22_bss" RWX
#pragma define_section coop_lv23 ".coop_lv23" ".coop_lv23_bss" RWX
#pragma define_section coop_lv24 ".coop_lv24" ".coop_lv24_bss" RWX
#pragma define_section coop_lv25 ".coop_lv25" ".coop_lv25_bss" RWX
#pragma define_section coop_lv26 ".coop_lv26" ".coop_lv26_bss" RWX
#pragma define_section coop_lv27 ".coop_lv27" ".coop_lv27_bss" RWX
#pragma define_section coop_lv28 ".coop_lv28" ".coop_lv28_bss" RWX
#pragma define_section coop_lv29 ".coop_lv29" ".coop_lv29_bss" RWX
#pragma define_section coop_lv30 ".coop_lv30" ".coop_lv30_bss" RWX
#pragma define_section coop_lv31 ".coop_lv31" ".coop_lv31_bss" RWX
#pragma define_section coop_lv32 ".coop_lv32" ".coop_lv32_bss" RWX
#pragma define_section coop_lv33 ".coop_lv33" ".coop_lv33_bss" RWX
#pragma define_section coop_lv34 ".coop_lv34" ".coop_lv34_bss" RWX
#pragma define_section coop_lv35 ".coop_lv35" ".coop_lv35_bss" RWX
#pragma define_section coop_lv36 ".coop_lv36" ".coop_lv36_bss" RWX
#pragma define_section coop_lv37 ".coop_lv37" ".coop_lv37_bss" RWX
#pragma define_section coop_lv38 ".coop_lv38" ".coop_lv38_bss" RWX
#pragma define_section coop_lv39 ".coop_lv39" ".coop_lv39_bss" RWX
#pragma define_section coop_lv40 ".coop_lv40" ".coop_lv40_bss" RWX
#pragma define_section coop_lv41 ".coop_lv41" ".coop_lv41_bss" RWX
#pragma define_section coop_lv42 ".coop_lv42" ".coop_lv42_bss" RWX
#pragma define_section coop_lv43 ".coop_lv43" ".coop_lv43_bss" RWX
#pragma define_section coop_lv44 ".coop_lv44" ".coop_lv44_bss" RWX
#pragma define_section coop_lv45 ".coop_lv45" ".coop_lv45_bss" RWX
#pragma define_section coop_lv46 ".coop_lv46" ".coop_lv46_bss" RWX
#pragma define_section coop_lv47 ".coop_lv47" ".coop_lv47_bss" RWX
#pragma define_section coop_lv48 ".coop_lv48" ".coop_lv48_bss" RWX
#pragma define_section coop_lv49 ".coop_lv49" ".coop_lv49_bss" RWX
#pragma define_section coop_lv50 ".coop_lv50" ".coop_lv50_bss" RWX
#pragma define_section coop_lv51 ".coop_lv51" ".coop_lv51_bss" RWX
#endif
#define COOP_LV_MAGIC 0x564c5043 /* "CPLV": a pointer into another level's overlay finds no such word there */
typedef struct CoopLvTab {   /* (B and G7a 27/12) a level package's data lines, read at each use */
    const CoopWorldDyn *dyn; /* its born children (dyn.inc's lines), ended by a profile 0 (0: none) */
    /* (G7a: cls and kind next, here at the end) */
} CoopLvTab;
typedef struct CoopLvPkg {
    u32 magic;  /* COOP_LV_MAGIC */
    s8  level;  /* its level (SUBLEVEL_*): its line's */
    u8  pad[3];
    const CoopWorldClass *(*cls)(u16 profile); /* a class for a profile the core's table has not (0: none of its) */
    void (*frame)(void);                       /* each frame, after coop_world_frame and the resident packages' */
    int (*play)(const CoopWorldEv *e);         /* an event type the core does not play: 1 it was its own */
    int (*level_in)(const CoopWorldEv *e);     /* a COOP_WEV_LEVEL: 1 its key (its key range: HOOKS.md) */
    int (*meet)(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind); /* as coop_world_pkg_meet: 1 it sends it */
    int (*stream_out)(u8 *d, int room);        /* its bulk in this record (room: at most COOP_WSNAP_MAX - 1 bytes):
                                                  its size (0: none now); the core adds the wid and its level */
    void (*stream_in)(int aid, const u8 *d, int len, s16 f); /* a member's (only its own level's: the core checks) */
    /* (new hooks: here, at the end; 0 in a package that does not set them) */
    s32 (*clk)(dActor_c *a, int op, s32 e, int n); /* (G12 26/12 l7, HOOKS.md g12-clk) a CLOCK actor of its level behind
                                                      its decider by e updates (n its extra updates now, then those
                                                      left): op COOP_LV_CLK_*; the updates it jumped (CAN: 1 it can) */
    const CoopLvTab *tab; /* (B, G7a 27/12) its data lines (0: none) */
} CoopLvPkg;
/* (SYNC-FX 29/12, l69) a level's own effects of a player or an object (coop_world/w_fx_lv.inc: the arena keeps none
   of them): its package's pad[0] COOP_LV_FX, its tab a CoopLvFxTab (no data lines), op COOP_LVFX_* */
#define COOP_LV_FX 'F'
typedef struct CoopLvFxTab {
    CoopLvTab t; /* (its dyn 0) */
    u32 (*fx)(dActor_c *a, u32 op);
} CoopLvFxTab;
#define COOP_LVFX_FLOW  0     /* (coop_puppet_behavior, | its owner's word: COOP_FXEV_*, its pm->wind) a copy a's wind: 1
                                 back its flow up (coop_echo_state_fx's, its word's bit 0), 0 none (none, or its wind
                                 floor's made here) */
#define COOP_LVFX_JET   0x100 /* (coop_sync_pre, in ITCM) a jet stream a (WATER_HAKIDASI), before its update: ours alone */
#define COOP_LVFX_WHIRL 0x101 /* (the same) a whirlpool a (WATER_TATUMAKI), before its update: ours alone */
u32 coop_world_lv_fx(dActor_c *a, u32 op); /* (classes.inc) the loaded level's package's fx; op & 1 with none */
#define COOP_LV_CLK_SEE  0 /* (coop_native/clock.inc) its state seen (its gate, its update or an extra one): n > 0, it may jump */
#define COOP_LV_CLK_GATE 1 /* its gate, its gap e and its extra updates n known (coop_wclk_fix): before its update, it may jump */
#define COOP_LV_CLK_CAN  2 /* (w_clock.inc's take) 1: its gap is the package's (replayed with its jumps, not copied) */
s32 coop_world_lv_clk(dActor_c *a, int op, s32 e, int n); /* (classes.inc) the loaded level's package's clk; 0 none */
/* ---- G6: what a player stands on (coop_world/w_ride.inc) ----
   Our record's world block says what our player stands on (bytes 6-7:
   CoopPuppet.floorWid elsewhere) and, on a moving collider, where on it (a
   snapshot of wid COOP_WID_RIDE), through classes.inc's coop_world_pkg_floor,
   _ride_out and _ride_in: each puppet stands on its copy of that object
   here, and the object's stood_on callback hears of it as of a rider. */
#define COOP_WRIDE_LEN   7      /* COOP_WID_RIDE's bytes: the collider (its offset in its object >> 4), x, y, z on it (s16 units, its frame) */
#define COOP_WCF_FOOT    0x40   /* a class whose objects hear a landing on them by event too (a trigger: a block that falls):
                                   its event handler passes COOP_WEV_STATE on to coop_world_ride_foot_ev */
#define COOP_WCF_RIDER   0x20   /* a class whose objects are ours while our player stands on them (coop_world_claim on landing:
                                   a lift its rider steers). (HOOKS.md coord-bits: 0x40 and 0x20 G6's, 0x80 G12's COOP_WCF_TICK) */
#define COOP_WSTATE_FOOT 0xf0   /* COOP_WEV_STATE key: the sender's player landed on wid: arg[1] the collider, arg[2..3] the level clock
                                   (keys 0xf0-0xff: G6's, on every class) */
#define COOP_WSTATE_GO   0xf1   /* COOP_WEV_STATE key: the sender's player made wid leave (an object that waits for its passenger,
                                   G12's CLOCK actors: w_ride.inc's list): arg[1..2] its tick then (COOP_ACTOR_TICK); again every 2 s while it travels */
void coop_world_ride_go_ev(dActor_c *a, const CoopWorldEv *e); /* (with G12) coop_world_pkg_clock_ev passes COOP_WSTATE_GO here */
void coop_world_ride_puppet(daPly_c *p);                      /* a puppet's update (coop_puppet_behavior): on its floor here, the floor told */
int  coop_world_ride_foot_ev(dActor_c *a, const CoopWorldEv *e); /* a COOP_WCF_FOOT class's event: 1 if it was a landing */
extern u32 g_coop_wride_st[16];                               /* lab counters (w_ride.inc) */

/* ---- the puppet as a player (G7a, coop_world/w_g7a.inc) ----
   Each frame a puppet gets what the world reads of a player from its owner
   (its state and step: session.inc's coop_puppet_in, already): its flags below
   and its m_state_flags' HELD_BY_MESSAGE (COOP_WEV_PLY, on change), its cap's form (CoopPuppet.ch),
   its body cylinder as its behavior sizes it. The effect functions the world
   calls on a player (bounce_off, set_no_control_state, start_talk, init_mega,
   give_player_coins...) do nothing on a puppet: its own console decides. */
#define COOP_WPLY_METAL      0x0001 /* m_is_metal */
#define COOP_WPLY_VANISH     0x0002 /* m_is_vanish */
#define COOP_WPLY_WINGS      0x0004 /* m_has_wings */
#define COOP_WPLY_BALLOON    0x0008 /* m_is_balloon */
#define COOP_WPLY_FIRE       0x0010 /* m_is_fire */
#define COOP_WPLY_MEGA       0x0020 /* m_is_mega */
#define COOP_WPLY_UNDERWATER 0x0040 /* m_is_underwater */
#define COOP_WPLY_SHALLOW    0x0080 /* m_is_in_shallow_water */
#define COOP_WPLY_NO_CONTROL 0x0100 /* m_is_no_control */
#define COOP_WPLY_DAMAGE     0x0200 /* m_is_taking_damage */
#define COOP_WPLY_NO_BODY    0x0400 /* !m_is_body_clsn_enabled */
#define COOP_WPLY_PROJ       0x0800 /* its body cylinder's DCC_CHAR_PROJECTILE (disable_interaction) */
#define COOP_WPLY_ALT_BODY   0x1000 /* m_use_alt_body_model (Yoshi's full mouth) */
#define COOP_WPLY_DIZZY      0x2000 /* its dizzy stars: st_hurt's phase 2 while its timer runs (not a byte: wbt_interface.cpp's coop_fx_echo) */
/* (0x4000, 0x8000: free; its hurt stars by the record since 1.4, COOP_FXEV_HURT: wbt_interface.cpp's coop_hurt_mine) */
u32  coop_g7a_expose(daPly_c *p, int aid, u32 st); /* (coop_puppet_behavior's held path; st: its truth's state) its COOP_WPLY_* */
void coop_fx_echo(daPly_c *p, int aid, u32 st, u32 afr); /* (in its place there) it, then a copy's own effects from its truth (wbt_interface.cpp; afr: its truth's frame) */
u32  coop_fx_flags(const daPly_c *p); /* (coop_g7a_flags_of) COOP_WPLY_PROJ, COOP_WPLY_DIZZY of a player (wbt_interface.cpp) */
int  coop_g7a_free(daPly_c *p);     /* (its own code runs this frame: its own calls go through) 0 */
void coop_g7a_spawned(int slot);    /* (coop_sync_spawn) */
void coop_g7a_frame(void);          /* (each frame, after the core's) our flags out */
void coop_g7a_play(const CoopWorldEv *e); /* a COOP_WEV_PLY in */
void coop_g7a_hooks(void);          /* (each stage frame) the guards in */
int  coop_g7a_guarded(const daPly_c *p); /* 1: the world's calls on p do nothing here (a member's puppet) */
void coop_g7a_pass(int on);         /* 1 .. 0: our own calls into a puppet's code go through (nested) */
int  coop_g7a_start_holding(const daPly_c *p); /* (G5's start_holding, first) 1: refused (it returns 0, touches nothing) */
int  coop_g7a_be_thrown(const daPly_c *p);     /* (G7b's be_thrown, first) 1: refused (it returns at once) */
/* lab counters (COOP_DEBUG builds only): 0 exposed 3 PLY out 4 PLY in
   5 calls refused (debug: g_coop_g7a_blk, by hook) 6 hooks put in 8 forms changed 9 mega on/off;
   g_coop_g7a_hk: each hook's (1 in, 2 refused: pc-relative, 3 another's there, 4 its rewriter's: start_holding 12,
   be_thrown 27, their guard coop_g7a_start_holding / coop_g7a_be_thrown) */
extern u32 g_coop_g7a_st[16];
extern u8  g_coop_g7a_hk[];
extern u16 g_coop_g7a_blk[];
/* ---- WP-B3 (coop_world/w_boo.inc): the Boos, Big Boo, King Boo, the manor's traps ---- */
extern u32 g_coop_wboo_st[16];   /* lab counters (w_boo.inc) */
void coop_b3_boo_born(dActor_c *a, dActor_c *parent, int made); /* (dyn.inc's TERESA line: CORE-API.md §11) */

/* ---- (G12) the CLOCK actors' phase (coop_world/w_clock.inc, coop_native/clock.inc) ----
   Every actor counts its updates (dActor_c::after_behavior): its tick, the
   u16 at 0xc6 (dActor_c's padding after m_clip_result; 0 at its spawn). A
   COOP_WCF_TICK class's decider's snapshots (COOP_WCLK_LEN bytes: F - tick,
   F's low byte, the level's band) bring every other copy to the same tick at
   the same session frame: updated again in a frame (behind) or held a frame
   (ahead), its randomness drawn as its decider's was at that tick
   (coop_sync_rng's stream, seeded by its tick). */
#define COOP_WCF_TICK 0x80 /* (G12) its phase kept by its tick (above): no owner, its snapshots w_clock.inc's */
#ifndef COOP_WCLK_COPY
#define COOP_WCLK_COPY 2 /* G2's net, a CLOCK actor's whole state from its decider: 2 in the overlays of its levels
                            (coop_world/lv_pkgs.inc, w_clock.inc's end: 2,112 B each, 704 B resident), 1 resident in
                            every level (2,528 B), 0 the phase alone */
#endif
#define COOP_WCLK_LEN 4
#define COOP_ACTOR_TICK(a) (*(u16 *)((u8 *)(a) + 0xc6))
/* (G12) a CLOCK actor's whole tick: 21 bits (19 h at 30 updates a second), its
   bits 16-20 in bits 3-7 of the byte at 0xc5 (bits 0-2: coop_native's CamBits,
   this console's view of it, written whole by coop_sync_cull: coop_native/clock.inc
   keeps the others); the other actors' tick is the u16 alone */
#define COOP_ACTOR_TICK_HI(a) (*((u8 *)(a) + 0xc5))
#define COOP_WCLK_TICK_BITS 21
#define coop_wclk_tick(a) ((u32)(COOP_ACTOR_TICK_HI(a) >> 3) << 16 | COOP_ACTOR_TICK(a))
#define COOP_WCLK_FIX_SEEN 2 /* (coop_wclk_fix's stop) it runs in this console's view: its updates due before the unseen ones' */
extern u32 g_coop_wclk_tm[3]; /* (G12, the lab's: COOP_DEBUG builds) OS ticks (1.91 us) in CLOCK actors' extra updates, the
                                 most in a frame, the frames with any (their count: g_coop_wclk_st[5]) */
int  coop_wclk_fix(const dActor_c *a, s16 *err, int stop); /* (coop_native/clock.inc) -1: hold it this frame, n > 0: n more updates
                                           now, 0: as it is; *err its gap; stop 1: the players' view stops it (COOP_WCLK_STOPPED) */
/* (G12) coop_sync_cull's stop by the players' view (the same on every console: its decider's copy stops too) */
#define COOP_WCLK_STOPPED(a) (((a)->m_flags & ACTOR_MFLAG_OFF_SCREEN) && ((a)->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_NO_FORCE_THINK)))
void coop_wclk_frame(void);             /* (coop_native/clock.inc) each frame, after coop_world_frame */
void coop_wclk_native_frame(void);      /* (coop_world_pkg_frame) coop_native/clock.inc's frame, then coop_wclk_frame */
extern u8  g_coop_wclk_n;               /* corrections due (0: no CLOCK actor's gate looks further) */
extern u8  g_coop_wclk_cp;              /* 1: a copy here stands still while its state comes (G2's net) */
extern u32 g_coop_wclk_st[18];          /* the lab's: put, taken, dropped, corrections, holds, extra updates, bands, largest gap,
                                           taken in phase, taken out of phase, copies asked, taken, sent, their records,
                                           TTC's band wait at our last arrival (frames), bands given to WP-W at an arrival,
                                           bands given to WP-W once our mechanisms ran (come late), replays cut short by
                                           the actors' heap (coop_native/clock.inc's COOP_WCLK_HEAP_KEEP) */
extern u8  g_coop_wclk_bh;              /* TTC's band at our arrival: 1 our CLOCK actors there stand at their start (from
                                           the level change on) till TTC's net lets them go, 2 the authority's came (given
                                           to WP-W next frame, coop_wpw_band_in), 3 given (they stand one frame more: WP-W's
                                           TTC part sets them again first), 0 they run */
extern const u32 g_coop_wclk_bits[12];  /* the CLOCK profiles' bits (coop_wclk_is's mask, read in place by clock.inc's gate) */
int  coop_wclk_band_others(int trans); /* (coop_native/clock.inc, TTC's overlay: TTC's net alone) someone whose band can be TTC's */
int  coop_wclk_held(const dActor_c *a); /* 1: its state is coming from its decider (it stands still) */
int  coop_wclk_is(u32 profile);         /* a CLOCK profile (w_clock.inc's mask) */
void coop_wclk_copy(const dActor_c *a); /* (WP-W, after coop_wpw_band_in: what its start did not set again) its whole state
                                           from its decider, G2's net (COOP_WCLK_COPY 0: nothing); nothing for one at tick 0
                                           (it has not run: its start set again is its state) */
#define COOP_WCLK_SHIFT_MAX 120 /* frames */
int  coop_wclk_shift(dActor_c *a, int n); /* (G6) a's state n updates on from its tick's (n < 0: |n| frames behind),
                                           its tick its decider's still: n more updates now (COOP_WCLK_RUNS a frame)
                                           or it waits |n| frames, on any console, its decider's too; 0: not a CLOCK
                                           actor here, |n| past COOP_WCLK_SHIFT_MAX, or no place (next frame) */
/* ---- G7b's (mods/extra/coop_world/w_g7b.inc), and its player side in Thumb in retail's room (mods/player_states.cpp) ---- */
#define COOP_G7B_ACT_GRAB  7  /* (COOP_WEV_ACT codes) wid: the aid whose Wario holds us now */
#define COOP_G7B_ACT_THROW 8  /* wid: the aid our Wario let go of: arg[1..2] its horizontal speed, 3..4 its vertical one
                                 (1/16 units), 5..6 the angle */
#define COOP_G7B_ACT_DROP  9  /* wid: the aid whose Wario held us: we are out of its hands */
#define COOP_G7B_PATK 0x27fe0u /* a player's attack flags another player takes (player_states.cpp's PLAYER_ATTACK_HIT_MASK) */
#define COOP_G7B_ACT_PCLASH 4 /* wid: the aid whose attack clashed with ours here: its half (arg[2..3] the angle from it to us) */
#define COOP_G7B_ACT_PFX   5  /* wid: our aid, hit by another's attack: its sparks and sound for the others (arg[2..3] our angle, 4-7 the flags) */
#define COOP_G7B_EV_CAP    0x20 /* (a COOP_G7B_ACT_FWD's) our Yoshi took its cap: a Yoshi again */
#define COOP_G7B_NO_DAMAGE 0x248   /* g_debug_settings: take_damage takes nothing */
#define COOP_G7B_CAP_ACTOR 269     /* OBJ_MARIO_CAP (player_states.cpp's da_ply_actor_obj_mario_cap) */
#define COOP_G7B_IN_MOUTH  0x20000u /* m_flags: on Yoshi's tongue (MFLAG_YOSHI_MOUTH_A, ACTOR_FLAG_IN_MOUTH) */
#define COOP_G7B_MOUTH_TTL 90 /* frames a puppet held in a Yoshi's mouth waits for its truth */
typedef struct CoopG7bAt { s16 ang, dx, dz; } CoopG7bAt;        /* a player's pose from an actor: its angle, its x and z from it (units) */
typedef struct CoopG7bPose { u8 ttl, clashed; CoopG7bAt at; } CoopG7bPose; /* by attacker aid: where it was when its attack met us */
extern CoopG7bPose g_coop_g7b_pose[4];
typedef struct CoopG7bMouth { u8 eat, hide; } CoopG7bMouth; /* a puppet held, by aid: what its eater decided, till its truth shows it */
extern CoopG7bMouth g_coop_g7b_mouth[4];
#define COOP_G7B_VJ_ASKED 0x01 /* (a verdict's bits) jumped_on_by_player was asked */
#define COOP_G7B_VJ_YES   0x02
#define COOP_G7B_VB_ASKED 0x04 /* bumped_underneath_by_player was asked */
#define COOP_G7B_VB_YES   0x08
#define COOP_G7B_VK_POSE  0x10 /* kill_by_attack: our angle and place then */
void coop_g7b_ev(int code, u16 wid, CoopWorldEv *e); /* a COOP_WEV_ACT, cleared */
int  coop_g7b_jumped_retail(const dActor_c *self, const dCc_c *clsn, const daPly_c *player); /* the base game's stomp test */
int  coop_g7b_bumped_retail(const dActor_c *self, const daPly_c *player); /* ...and its bump from below */
int  coop_g7b_ask(const dActor_c *self, const daPly_c *player, int r, u32 ask); /* an object's reaction asked one of
                                                   them (its answer r): noted, or a puppet's console's answer */
void coop_g7b_pressed(daPly_c *v, int ours);         /* the victim's half of a stomp on its head (ours: its own) */
int  coop_g7b_contact(daPly_c *self);                /* daPly_c::update_player_contact's body */
int  coop_g7b_contact_retail(daPly_c *self, daPly_c *other); /* ...the base game's, alone */
int  coop_g7b_swallow(daPly_c *self, daPly_c *other); /* daPly_c::try_swallow_player's body */
int  coop_g7b_grab(daPly_c *me, daPly_c *w, int aid); /* Wario's grab (its PHIT) on our player: 1 taken */
void coop_g7b_unhold(daPly_c *h, daPly_c *p);         /* h holds p no more (what shows here) */
void coop_g7b_safe(daPly_c *p, FxVec3 *at);         /* our player p let go from *at: on its safe place's side */
void coop_g7b_mouths(void);                          /* (our update_player_contact, each frame) the puppets held in mouths */
void coop_g7b_at_put(dActor_c *a, const dActor_c *t, const CoopG7bAt *p); /* a put where p says, from t */
int  coop_g7b_open(const daPly_c *p);               /* a puppet's truth would let it be eaten */
void coop_g7b_fwd_t(daPly_c *t, int ev);             /* our player's code did ev to t, a puppet: its console plays it */
#if COOP_STATS
extern u32 g_coop_g7b_st[32];                         /* (the lab's counters: w_g7b.inc) */
#define G7ST(i) (g_coop_g7b_st[i]++)
#else
#define G7ST(i) ((void)0)
#endif

/* ---- held objects: the grab token (G5, coop_world/w_held.inc) ----
   An object a player holds is its holder's: its grab (retail, at once) goes
   out, and every other console puts it in that player's puppet's hands (the
   object's own code takes it from the puppet's try_grab); its release
   (thrown, dropped, put down: where and toward where) is played there by
   the puppet. A thrown object is its thrower's till it lands. Two grabs at
   once: the level authority's ruling, the first it knew holds, the loser
   lets go. The events are COOP_WEV_CLASS ones of these codes: a class line
   COOP_WCLASS_HELD plays them, or a package's own class event hands them to
   coop_world_held_event (an enemy that grabs, Bowser's tail). */
#define COOP_WH_GRAB 0xf0 /* wid grabbed: arg[1] its holder, arg[2] 1: the authority's ruling, arg[3..4] its collider the grab met */
#define COOP_WH_BOOM 0xf1 /* wid (a Bob-omb its holder or thrower had) going off: arg[1..6] where (x, y, z, units) */
#define COOP_WH_PUSHED 0xf2 /* wid (a push block) its pusher's push over: arg[1..6] where it stopped (x, y, z, units) */
#define COOP_WH_LAND 0xf3 /* wid where it lies: arg[1..6] (x, y, z, units), arg[7] 1: broken. Its thrower's as its throw
                             ends (a crate, a sign, a held shell: no snapshots; the others' copy put there once it lies
                             still), or a crate broken anywhere (every copy broken) */
#define COOP_WH_REL  0xf8 /* | how: wid let go: arg[1..6] where (x, y, z, units), arg[7] its holder's angle >> 8 */
enum {
    COOP_WH_HOW_REL = 0, /* release_held_actor (nothing set) */
    COOP_WH_HOW_THROW,   /* throw_held_obj (ACTOR_FLAG_THROWN) */
    COOP_WH_HOW_DROP,    /* drop_held_obj (ACTOR_FLAG_DROPPED) */
    COOP_WH_HOW_LETGO,   /* drop_held_object (ACTOR_FLAG_LET_GO) */
    COOP_WH_HOW_LOST,    /* the loser of two grabs at once */
    COOP_WH_HOW_ALL      /* drop_actor (every hold flag cleared) */
};
int coop_world_held_event(dActor_c *a, const CoopWorldEv *e); /* the token's events (1: it was one) */
int coop_world_held_by(CoopWid w);       /* its holder's aid (-1: nobody holds it) */
int coop_world_held_pinned(CoopWid w);   /* its holder's, or its thrower's till it lands (-1: anyone's) */
void coop_world_held_puppet(daPly_c *p); /* (coop_puppet_behavior, each puppet each frame: its hands) */
int  coop_world_held_may(const dActor_c *a);                 /* may our player take a (0: another player holds it) */
void coop_world_held_out(daPly_c *p, dActor_c *a, int how); /* (mods/player_states.cpp) our grab (how < 0), release */
void coop_world_held_pushed(dActor_c *a, const dActor_c *by); /* (mods/terrain_actor.cpp) a wall push, after retail's */
/* a puppet's hands (mods/player_states.cpp): */
void coop_world_held_let(daPly_c *p, int how);    /* it lets go as a release how did: the flags only */
daPly_c *coop_world_held_hands(const dActor_c *a); /* the player that holds a here (0: none) */
void coop_world_held_carry(daPly_c *p);           /* what it holds carried once its lift is past */
/* lab counters: 0 grabs out 1 releases out 2 grabs in 3 releases in 4 puppets' grabs taken 5 grabs played
   again 6 rulings sent 7 our player lost one 8 tokens put right by heldWid 9 frames another's Bob-omb waited for its BOOM 10 a riding puppet's shell found 12 releases played
   13 no collider known 14 our grabs refused 15 landed 16 Bob-ombs going off out 17 in, played 18 our
   pushes over, out 19 the others', played; 11 our crate's break out 20 our throw's landing out 21 another's
   landing played 22 another's crate break played */
extern u16 g_coop_held_st[24];

/* ---- (WP-P) the doors' and star gates' ids ----
   load_door_objects spawns them with no death table id: each console gives
   them one, from 512 - their count up to 511, in their order (class, x, z,
   y), the same everywhere (coop_native/doors_nols.inc, coop_wd_ids). No
   other object may hold one up there (checked: none of them shared in that
   level then). */
#define COOP_WID_DOORS 448 /* (the lowest it may give: 64 at most) */
/* (G12) the stage's fade in held while the mechanisms in view come into phase: dead's g_coop_fade_hold
   (mods/extra/coop_pace.cpp: vblanks, 120 at most: 1 s from our session's start, after 1 s at most waiting for it),
   set by coop_native/clock.inc at a level's first frame with another player there, let go once those in view are in
   phase (or counted down), put back to 0 at the next level's first frame if it still holds */
/* (G12 27/12 l10) in TTC's random band, 2 s from the level's first frame: TTC's package puts it back after
   coop_wclk_hold_frame's 1 s from our session's start (coop_world/w_clock_ff.inc, coop_lv27_wclk_hold) */
extern volatile u8 g_coop_fade_hold;
int  coop_wclk_unready(const dActor_c *a); /* (w_clock.inc) 1: a CLOCK actor not in its decider's phase yet (the session
                                           or its authority not known, its snapshot to come, its correction due, its
                                           state on its way), 0 in phase or ours */
extern u32 g_coop_wclk_hs[7]; /* (the lab's: COOP_DEBUG builds) holds set, let go in phase, counted down, their frames,
                                 frames past 2 vblanks in them, CLOCK actors in view still out of phase at a count down,
                                 frames held for a blob alone (coop_share_pending) */
/* ---- WP-W: the level's global states (coop_world/w_wpw.inc) ---- */
#define COOP_WPW_BAND 1         /* (G1's coop_world/w_clock.inc: our band functions, not its defaults) */
u8   coop_wpw_band_out(void);   /* the band a member takes from us: g_level_entry_band (TTC's, WDW's start) */
void coop_wpw_band_in(u8 band); /* the authority's band, after our level's start, once an arrival: TTC's mechanisms in its phase */
extern u32 g_coop_wpw_st[16];   /* (lab counters: w_wpw.inc) */

/* ---- (WP-S) the camera rule (user 26/12): a cinematic plays on its trigger's console only ----
   The player who set an event off gets retail's cinematic (its camera, its lock); every other console sees
   what the event does (a star coming out, the Chain Chomp breaking free, a key, a boss going down) with its
   own camera and controls (coop_native/cine.inc). An actor's byte +0xcd (fBase_c's new zeroes it; free
   under COOP_NATIVE: game_actor.cpp gives no id there): bits 0-2 that player's aid + 1 (0: none, retail's),
   COOP_CINE_HOLD the star cutscene's hold it keeps for that player (ACTOR_UPDATE_MASK_STAR_CUTSCENE, hidden
   from the rest of our world), COOP_CINE_NEAR its nearest player that player's puppet in its update. */
#define COOP_ACTOR_CINE(a) (*((u8 *)(a) + 0xcd))
#define COOP_CINE_HOLD 0x08
#define COOP_CINE_NEAR 0x80
#define COOP_CINE_QUIET(a) ((COOP_ACTOR_CINE(a) & 7) != 0 && (COOP_ACTOR_CINE(a) & 7) != coop_world_me() + 1) /* another player's */
extern u8 g_coop_cine_ctx; /* the aid + 1 whose action plays now (an event of its, its hit played here, the update of
                              an actor it set off; 0: none): a star or a key born meanwhile takes it */
void coop_wps_h100(daPly_c *p); /* (WP-S, coop_world/w_star.inc) a member's blob brought its count here, p its player: the
                                   100 coins' star, the authority's, if none came out at a give_coins */

#ifdef __cplusplus
}
#endif
#endif
