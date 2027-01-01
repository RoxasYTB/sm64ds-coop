/* coop_world.cpp's part (classes.inc includes it): WP-B1, Bowser's three
   fights with no lockstep (INVENTAIRE-1.4.md §4 WP-B1): the Dark World's
   (sublevel 36), the Fire Sea's (38) and the Sky's (40).

   Bowser (daKpa_c) is decided by the level authority (his class has no
   owner of its own: COOP_WCF_ALWAYS, his snapshot at each turn of the
   scan), by the console whose player holds his tail from the grab to his
   landing (it claims him, and gives him back COOP_B1_GIVE frames after),
   and at his defeat by the console whose player comes to talk to him
   (COOP_B1_EV_ASK: the authority gives him to it). Every console runs his
   retail code: daKpa_c::behavior's call of bowser_loop goes to
   coop_b1_loop, with these around it (coop_b1_hooks: three calls of his
   overlay sent here, four in the Fire Sea's and the Sky's, the retail
   functions untouched):
   - his state machine's choices are his decider's. The others never leave
     his idle state on their own (his pickers' rolls, the players' places):
     they take his decider's state from his snapshot, at its step 0, when
     its epoch (his decider's count of his changes << 2 | its aid) is new;
     what follows on its own (an attack's end, a fall, a landing) they run
     as a prediction. His own rolls (his fire's rows, his fireballs'
     count) come from his own random number, started anew from each epoch
     (the same rolls everywhere);
   - his target is his decider's (its aid in his snapshot), but in his
     intro and at his defeat: there, each console's own player;
   - his intro and his end are his decider's player's cinematics (the camera
     rule, user 26/12: coop_b1_cine): his intro talk and its camera run on
     his decider's console only; elsewhere no talk begins (g_coop_boss_hold),
     his intro camera never starts, its player keeps its camera and its
     controls, and his updates there run quiet under that player's mark
     (coop_native/cine.inc), from his defeat on too; his decider starts the
     fight after its own talk once every other member sent COOP_B1_EV_INTRO
     (at once with no talk; a talk begun before the session, at its end; at
     most COOP_B1_INTRO_WAIT frames after its own);
   - a grab of his tail is the grabber's (COOP_B1_EV_GRAB: the others put him
     in that puppet's hands), its release too (COOP_B1_REL_*: the swing and
     the angle that throw him, his retail launch everywhere);
   - a mine he lands on is his decider's (check_hit_mine answers 0
     elsewhere; COOP_B1_EV_MINE: that mine goes off, his health and state
     after it); the mines' rearm is the authority's (daKirai_c::rearm,
     COOP_B1_EV_REARM); a player's own meeting with a mine is the core's
     (COOP_WEV_HIT: the mines have death ids);
   - his defeat talk is the one who came's; the others hold his act_dead
     between its steps and play its end with it (his snapshot's bit: the
     music stops, he twirls up, the key or the star comes out at the same
     place, its camera that player's: quiet here); whoever takes the key, the
     others see it go with that puppet (COOP_B1_EV_KEY); the Sky's star is
     each console's own, and its take by one the ending of every player in
     his arena, each on its own console (COOP_B1_EV_END: coop_b1_end, #63);
   - the Sky's floor: a piece he lands on falls at his decider's only
     (COOP_B1_EV_PIECE); the floor's end (his health at 1) follows his state;
   - a newcomer (a member come in the middle of his fight, its copy of him
     fresh): no intro there, as on any other console than his decider's
     (no talk, no camera); a fight on takes
     him to its state with no talk (coop_b1_force), his health as low, the
     Sky's pieces fallen there (his snapshot's mask) where his decider's are,
     falling or gone (COOP_B1_PIECE_ASK); after his end (his
     snapshot, now and then) he is at his end at once, hidden, and his key
     comes out only if nobody took it (coop_b1_ended).
   The damage he, his fire, his shockwave and his mines do to a player is
   that player's console's (coop_ply_vulnerable). His fire is each
   console's own (its rows from his rolls). His floor spit's fireballs (the
   Fire Sea's, the Sky's) are his decider's: the others spit none of their
   own, and one from his mouth at its word (COOP_B1_EV_SPIT). The Sky's
   shockwave of his landing back on his floor is his decider's too: the
   others make none of their own, and one where his decider's came down at
   its word (COOP_B1_EV_RING). Our player's meetings with his body are not
   sent (coop_b1_meet: they only hurt the one who meets him).

   Where: w_b1_body.inc, once a fight, in that level's overlay (CORE-API.md §10: OV044, OV046,
   OV048, loaded with the level, in the slot all level overlays share), each copy with only its
   fight's parts (B1_FS the floor's tilt, B1_SKY its pieces, B1_KEY the key) and its own
   CoopLvPkg (coop_world/lv_pkgs.inc): nothing of him resident but those three lines. (The sections
   are declared in coop_world.h.) His
   overlay's calls sent to the loaded copy (coop_b1_hooks) are safe: ov060 is loaded for
   these three levels only, with their overlay, and both go together (stage_scene.cpp's
   load_level_overlays, unload_level_overlays); a new load is retail code again.
   COOP_B1_RESIDENT 1 (a measure only): one copy for the three, resident, with their three
   CoopLvPkg resident too.

   The way up to the Sky is every character's with 80 stars (the user's of 28/12: the endless
   stairs, player_states.cpp loop_endless_stairs). Castle 2F's package (coop_lv05_b1, in OV013,
   nothing resident but its line) puts two words of retail code in, each frame their overlays are
   loaded (g_loaded_overlays), so that the rest of the way is Mario's for every character: the
   80-star door's is_mario is its is_special for another character (no "only Mario" talk, it
   opens as for him; the other star doors untouched), and with 80 stars the stairs' music and fog
   are never the endless ones (daMugenBGM_c::behavior's test of the character gone). Each console
   its own player's, alone too; a new load of ov002 or ov100 is retail code again, put in anew.

   The ending's flight is Mario's for every character too: the player animation table's two lines
   for it (ED_FLY_START, ED_FLY) give Luigi, Wario and Yoshi Yoshi's two poses of the ending's cake
   scene, whose take-off never came (coop_b1_fly). The Sky's package puts Mario's files in those
   lines, the castle grounds' (coop_lv01_b1, the ending's level, in OV009, nothing resident but its
   line) puts retail's back before the ending's Yoshi takes his poses from them; each once no
   player holds one of the two lines. (ov002, the table's, stays loaded from one level to the next.) */
#include "game/actors/boss/bowser.h"
#include "game/actors/boss/bowser_tail.h"
#include "game/actors/boss/bowser_fire.h"
#include "game/actors/boss/bowser_fire_sea_arena.h"
#include "game/actors/boss/bowser_sky_arena.h"
#include "game/actors/enemy/spike_bomb.h"
#include "game/actors/enemy/piranha_fireball.h" /* (daFPknBall_c: coop_b1_balls) */
#include "game/actors/item/key.h"
#include "game/camera/camera.h"
#include "game/stage/area_ids.h"
#include "game/stage/stage_events.h" /* (Event::set_bit: coop_b1_end) */
#include "engine/math/course_random.h"
#include "engine/math/vector3.h"
#include "nitro/fx/fx_trigonometry.h"    /* (FX_SinIdx: coop_b1_spit_in) */
#include "engine/animation/frame_control.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"          /* (NCS_SE_SCT_KPP_LAND: coop_b1_force) */
#include "nitro/os/os_cache_ops.h"
#include "engine/file/overlay_control.h" /* (OVERLAY_2_ID, OVERLAY_100_ID: coop_lv05_b1) */
#include "nitro/hw/memory_map.h"           /* (HW_DB_OBJ_VRAM) */
#include "engine/render/sprite_oam.h"      /* (g_oam::g_mm_spike_bomb) */
#include "engine/render/sprite_attributes.h"
#include "engine/heap/memory_api.h"
#include "engine/file/shared_file_ref.h" /* (the player animation table's lines: coop_b1_fly) */

#include "game/player/player_controls.h" /* (g_active_player_slot) */

extern "C" {
/* (his overlay's calls coop_b1_hooks sends to ours: ov060, loaded with him) */
extern char _ZN7daKpa_c8behaviorEv[], _ZN7daKpa_c11bowser_loopEv[], _ZN7daKpa_c10act_thrownEv[];
extern char _ZN7daKpa_c14check_hit_mineEv[], _ZN9daKirai_c11state_spentEv[], _ZN9daKirai_c5rearmEv[];
extern char _ZN7daKpa_c24act_spit_fire_onto_floorEv[], _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij[];
extern char _ZN7daKpa_c19act_jump_onto_stageEv[], _ZN7daKpa_c15spawn_shockwaveEv[];
/* (the mines' minimap icon: the story sheet's, coop_b1_mine_icon) */
void *load_file(int handle);
void deallocate(void *ptr);
void decompress_lz16(void *src, void *dst);
int coop_eat_refused(daPly_c *o); /* (coop_native/caps.inc: a player out of its own control, or dying) */
}
extern daPly_c::MachineState st_walk, st_ending_fly, st_in_yoshi_mouth, st_yoshi_power;
extern dCamera_c *g_camera;
extern daPly_c *g_closest_player_cache; /* closest_player's answer, this actor (0 before each behavior) */
extern SharedFileRef *const g_player_anim_files[196]; /* (the table's head, anim * 4 + character on to its end: coop_b1_fly) */
extern AnimationFileRef g_y_ed_look_cam_animation_file, g_y_ed_turn_animation_file; /* (the flight lines' retail files
                                                                                      for Luigi, Wario, Yoshi) */
extern "C" u32 g_kuppa_script_player_i_ds[COOP_MAX_PLAYERS]; /* (cutscene_script.cpp: its own players' ids, by
                                                                 character: coop_b1_cake_yoshi) */
extern "C" void *g_mb_segment_buffer; /* the link runtime (coop_rt.h: coop_b1_cake_yoshi) */
extern "C" SharedFileRef *const s_koopa_animation_files[]; /* (bowser.cpp: his animations, init_animation's index) */
extern "C" const u16 s_mouth_pose_rows[]; /* (bowser_fire.cpp: his mouth fire's place and angles by row, 5 each) */
#define COOP_B1_YOSHI_STEP 2 /* m_vs_yoshi_material_param per colour (daPly_c::render) */
#define COOP_B1_FLY_CHARS 4 /* (a line's files, one per character) */
#define COOP_B1_FLY_LINE(anim) ((SharedFileRef **)g_player_anim_files + (anim) * COOP_B1_FLY_CHARS)
/* a player that holds one of the two flight lines' files (set_anim releases the file of the line it loaded) */
#define COOP_B1_FLY_HELD(p) \
    ((p) != 0 && (p)->m_char_file_base - (u32)(PLAYER_ANIM_ED_FLY_START * COOP_B1_FLY_CHARS) < 2 * COOP_B1_FLY_CHARS)
/* (his fire's class, ov060: its behavior() wrapped, coop_b1_fire) */
typedef s32 (*CoopB1Behavior)(dActor_c *);
extern "C" CoopB1Behavior _ZTV11daKpaFire_c[];
#define COOP_B1_FIRE_SLOT    6 /* (an actor's behavior() in its vtable) */
/* (bowser_fire.cpp's variants) */
#define COOP_B1_FIRE_MOUTH   0 /* his mouth's (his breath's rows) */
#define COOP_B1_FIRE_GROW    1 /* his spit into the sky's: its flights from its rolls */
#define COOP_B1_FIRE_FLIGHT  2
#define COOP_B1_FIRE_SCATTER 3 /* (its first frame only: its three bounces) */
#define COOP_B1_FIRE_BOUNCE  4
#define COOP_B1_FIRE_SPRAY   5 /* his breath's (from his mouth fire): a fall from its roll as it lands */
#define COOP_B1_FIRE_FALL    6
#define COOP_B1_FIRE_TOSS    7
extern "C" u8 g_coop_boss_hold; /* daPly_c::start_talk refuses a boss's talk while it is set (issue #12's, boss_arena.inc) */

/* his states (bowser.cpp's BowserState) */
#define COOP_B1_IDLE        0x00
#define COOP_B1_THROWN      0x01
#define COOP_B1_RECOVER     0x02
#define COOP_B1_DEFEATED    0x04
#define COOP_B1_INTRO_WAIT  0x05
#define COOP_B1_INTRO       0x06
#define COOP_B1_FIRE_BREATH 0x08
#define COOP_B1_FIREBALLS   0x09
#define COOP_B1_HURT_HOP    0x0c
#define COOP_B1_JUMP        0x0d
#define COOP_B1_WALK        0x0e /* act_walk_to_mario (TURN_TO_TARGET) */
#define COOP_B1_WALK_GAIT   2    /* ...its last slow gait's step (KPA_WALK_STEPS_SLOW_GAIT), its stop next */
#define COOP_B1_ANIM_CHAIN  0x0f
#define COOP_B1_QUICK_JUMP  0x11 /* act_quick_jump */
#define COOP_B1_TILT        0x13
/* his hold states, his tail's */
#define COOP_B1_HOLD_NONE   0
#define COOP_B1_HOLD_HELD   1
#define COOP_B1_HOLD_NOW    2
#define COOP_B1_HOLD_AFTER  3
#define COOP_B1_TAIL_COOL   1
#define COOP_B1_TAIL_HOLD   2
#define COOP_B1_SWING       4096 /* (DEG(22.5): his holder's fastest turn in a frame) */
#define COOP_B1_HOLD_FRAMES 150 /* (KPA_HOLD_FRAMES) */
/* act_dead's steps */
#define COOP_B1_DEAD_WAIT   2   /* waits for the player to come */
#define COOP_B1_DEAD_TALK   3   /* his talk, then he twirls up (4: done) */
#define COOP_B1_DEAD_HOLD   5   /* (no case: nothing) his steps held over a talk on another console */
#define COOP_B1_DEAD_FINAL  10  /* the Sky's: his talk, then he fades (11: done) */
#define COOP_B1_TALK_OVER   3   /* m_talk_step past a talk */
#define COOP_B1_CAM_START   0   /* m_cutscene_step: the intro's camera not begun */
#define COOP_B1_CAM_RELEASE 4   /* m_cutscene_step: the intro's camera let go */
#define COOP_B1_CAM_WAIT    5   /* m_cutscene_step (no retail step: update_intro_camera does nothing): his intro's
                                   camera held back, a level session forming (coop_b1_cam_wait) */
#define COOP_B1_CAM_WAIT_F  20  /* frames his intro's camera waits for a session, another player seen in his level, at most */
#define COOP_B1_CAM_LOOK_F  8   /* ...of which it looks for another player in his level first (none, and no session given us
                                   with another console by the host's plan: it begins) */
#define COOP_B1_CAM_FINAL_F 45  /* frames of the wait in all for a session the host's plan gave us, and in a session for its
                                   final authority (lab, l7 key k7b1b, 4P warped together: two children's session came at
                                   clock 17-20; l6's 20 had its end come first there, his intro camera theirs a frame) */
#define COOP_B1_CAM_BEGUN   0xff /* camWaitF: begun, never held back again in this visit */
#define COOP_B1_ANIM_DEAD_ED 4
#define COOP_B1_FIRE_SEA    1   /* m_variant_id */
#define COOP_B1_SKY         2
#define COOP_B1_KEY_CARRY   3   /* daObjKey_c's carry (KEY_ANIM_CARRY) */
#define COOP_B1_KEY_HIDDEN  0x40000
#define COOP_B1_MINE_ARMED  0
#define COOP_B1_MINE_SPENT  3
#define COOP_B1_PIECE_START 0
#define COOP_B1_PIECE_CHECK 1
#define COOP_B1_PIECE_FALL  2
#define COOP_B1_PIECE_RISE  22   /* its state_fall's frames up, 8 a frame; then down, 4 a frame faster, 30 at most */
#define COOP_B1_PIECE_ASK   0x40 /* COOP_B1_EV_PIECE's arg[1]: a newcomer asks his decider's console what fell there */
#define COOP_B1_PIECE_TOLD  0x80 /* ...its answer: arg[2..7] up to three pieces falling there (variant | (its fall's
                                    frame + 1) << 4; 0: none), bit 0 the last (the others asked about are gone there) */
#define COOP_B1_PIECE_WAIT  30   /* frames a newcomer waits for it (then those still asked about go all the same) */
/* the Grand Star's take (s_b1.grand: coop_b1_end) */
#define COOP_B1_END_TOLD    1    /* a member's take heard (COOP_B1_EV_END) */
#define COOP_B1_END_SENT    2    /* ours told, or ours ended after another's (no echo) */
#define COOP_B1_END_GONE    4    /* our copy of the star gone (heard while our player could not end) */
#define COOP_B1_STAR_WAIT   3    /* daObjKey_c's FLY_STEP_WAIT_TOUCH: its flight over, its camera let go (key.cpp) */
#define COOP_B1_STAR_HOVER  FX32_CONST(200) /* its hover over its birth's place (key.cpp's KEY_HOVER_Y) */
#define COOP_B1_STAR_HIT_OFF 1   /* its hitbox off over its flight (KEY_HITBOX_OFF) */
#define COOP_B1_STAR_FLY    1    /* FLY_STEP_FLY: its wait at its birth's place (m_state_timer to 70), then its rise */
#define COOP_B1_STAR_GRAVITY (-0x2000) /* (KEY_GRAVITY) its fall over FLY_STEP_BOUNCE */
#define COOP_B1_MOUTH_FLAGS 0x60000 /* m_flags: on a Yoshi's tongue, in his mouth (MFLAG_YOSHI_MOUTH_A, _B) */
#define COOP_B1_END_LOW     FX32_CONST(300) /* under his home (his floor) by more: fallen off (reset_fallen_off_stage's) */
#define COOP_B1_FLY_WAIT    90   /* frames a player waits, standing, for the ending's others to land (coop_b1_fly_ready) */
#define COOP_B1_FLY_LAG     3    /* ...ours after we told them: the event's way */
/* his snapshot: COOP_WSNAP_POS, then 11 epoch | 12 state (5 bits), hold state << 5, his
   defeat talk over << 7 | 13 step (4 bits), health << 4, target's aid << 6 | 14 timer (4 bits,
   at most 15), the Sky's fallen pieces 0-3 << 4 | 15 its pieces 4-9, else 1 + his key's taker's
   aid (0: none) (a newcomer's catch-up: coop_b1_follow, coop_b1_ended) */
#define COOP_B1_SNAP        16
#define COOP_B1_PIECES      0x3ff /* the Sky's ten pieces (by variant) */
#define COOP_B1_TALK_START  0    /* m_talk_step: his talk not begun */
#define COOP_B1_ENDED_EVERY 8    /* frames between his snapshots after his end (a newcomer's) */
#define COOP_B1_INTRO_WAIT_F 600 /* frames his decider's fight waits for the others' intro talks */
#define COOP_B1_GIVE        6    /* frames after his landing: back to the authority */
#define COOP_B1_ASK_AGAIN   90   /* frames: our ask again (his decider had not his talk free) */
#define COOP_B1_LOST        20   /* frames another console owns him while ours holds him: ours lost */
#define COOP_B1_MISM        8    /* his snapshots with another state at the same epoch: his decider's */
#define COOP_B1_MISM_PRED   30   /* ...ours ran ahead of it */
/* his COOP_WEV_CLASS codes (arg[0]; on his wid) */
#define COOP_B1_EV_GRAB      0x01 /* its sender's player holds his tail */
#define COOP_B1_EV_REL_NOW   0x02 /* thrown: arg[1..2] his swing, arg[3..4] his angle */
#define COOP_B1_EV_REL_AFTER 0x03 /* ...let go (his throw animation first) */
#define COOP_B1_EV_MINE      0x04 /* he hit a mine: arg[1..2] its id, arg[3] his health, arg[4] his state, arg[5] his epoch */
#define COOP_B1_EV_INTRO     0x05 /* its sender's intro talk is over */
#define COOP_B1_EV_ASK       0x06 /* its sender's player came to his defeat talk */
#define COOP_B1_EV_KEY       0x07 /* its sender's player took his key */
#define COOP_B1_EV_PIECE     0x08 /* the Sky's floor: arg[1] the piece he made fall (else COOP_B1_PIECE_ASK, _TOLD) */
#define COOP_B1_EV_REARM     0x09 /* a mine back: arg[1..2] its id */
#define COOP_B1_EV_SPIT      0x0a /* his floor spit's fireball: arg[1..2] his heading, arg[3] its number */
#define COOP_B1_EV_RING      0x0b /* the Sky: his landing back on his floor's shockwave: arg[1..6] his place (x, y, z) */
#define COOP_B1_EV_BALL      0x0c /* his floor fireball gone short of its range's end at its sender's (its player
                                     burnt, a wall, its floor gone): arg[1..6] its last place (x, y, z), arg[7] its
                                     number */
#define COOP_B1_EV_END       0x0d /* the Sky: its sender's player took the Grand Star (#63: the ending for all): arg[1]
                                     the ending's players (by aid); arg[2] 1: down, ready to fly (coop_b1_fly_ready) */
#define COOP_B1_EV_STAR      0x0e /* the Sky: his decider's Grand Star in its flight, for a newcomer's COOP_B1_PIECE_ASK
                                     after his end: arg[1] 0, its step << 1, its bounce << 3, arg[2] its wait, arg[3..6]
                                     its x, z, arg[7] its speed up; then arg[1] 1, arg[2..7] its y, its speed on (>> 4),
                                     its heading (coop_b1_star_in) */
#define COOP_B1_EV_JOIN      0x0f /* a newcomer's ask at its first snapshot of him in his fight (arg[1] 0); his decider's
                                     answer (arg[1] COOP_B1_JOIN_TOLD | its asker's aid << 1): arg[2] his epoch; in his
                                     fire attack arg[3] his step | floor shots << 4 | animation flags >> 24, arg[4] his
                                     fire timer, arg[5] his animation, arg[6] its frame, arg[7] its speed >> 8
                                     (coop_b1_join_in); then his records (coop_b1_tell_out) */
#define COOP_B1_JOIN_TOLD    1
#define COOP_B1_JOIN_WAIT    30   /* frames a newcomer's copy holds off his attack for the answer (then from its start) */
#define COOP_B1_EV_MINES     0x10 /* his mines: a newcomer's ask at its first snapshot of him (arg[1] COOP_B1_MINES_ASK);
                                     his decider's answer: arg[1] its asker's aid, arg[2] bit n his n-th mine spent there
                                     (coop_b1_mines_in) */
#define COOP_B1_MINES_ASK    0x80
#define COOP_B1_MINES        8    /* ...the most in his fights (the Fire Sea's eight) */
#define COOP_B1_ANIMS        28   /* his animations (KPA_NUM_ANIMATION_FILES) */
#define COOP_B1_FIRE_PERIOD  5    /* his sky spit's: a fire every 5 of his fire timer (KPA_FIRE_PERIOD) */
#define COOP_B1_ANIM_FIRE_ED 7    /* his breath's end (ANIM_FIRE_ED): its rows all out */
#define COOP_B1_ROW_WRAP     30   /* his breath's row as long as its animation (fire's): row 0's place (update_ride_mouth) */
#define COOP_B1_ROW_LAST     40   /* (fire's last frame + KPA_FIRE_ROW_OFFSET) */
#define COOP_B1_TELL_F       240  /* frames (8 s) of a newcomer's ask at most: his decider's records of his fires and floor
                                     fireballs out before it (coop_b1_tell_out, coop_b1_tell_in) */
#define COOP_B1_REC          14   /* a record's bytes: one beside an event in a block without his snapshot */
#define COOP_B1_ROOT_TAG     0x10000 /* a fire's m_sound_id (only his mouth fire's plays): the number of its first, his own
                                        fire (coop_b1_fire_id), | this (coop_b1_kids) */
#define COOP_B1_TOLD         0x20000 /* ...and told to newcomer aid: << aid (coop_b1_tell_out); its children born told */
#define COOP_B1_TOLD_ALL     (COOP_B1_TOLD * 15)
#define COOP_B1_LANDED       0x80 /* a record's speed up: a fall's, a toss's on its floor */
#define COOP_B1_MADE         8    /* his floor fireballs' numbers had here last (coop_b1_ball_had) */
#define COOP_B1_MOUTH_PITCH  0x818 /* (bowser_fire.cpp's KPA_FIRE_MOUTH_PITCH) his breath's spray: its first pitch's add */
#define COOP_B1_SPRAY_LOW    0x800 /* ...down 0x200 a frame (DEG(2.8125)) while over this (update_spray) */
#define COOP_B1_SPRAY_DIP    0x200
#define COOP_B1_SPRAY_GROW   0x255 /* ...its size up from 2.0 so much a frame, 21 frames (KPA_FIRE_SPRAY_GROWTH) */
#define COOP_B1_SPRAY_GROWN  21
#define COOP_B1_GROW_STEP    FX32_CONST(0.125) /* a sky spit's grow: its size up a frame (update_grow_and_split) */
#define COOP_B1_FLIGHT_STEP0 0x3800 /* a flight's speed on: a roll of 10 times this (sub 0), or COOP_B1_FLIGHT_STEP1 */
#define COOP_B1_FLIGHT_STEP1 0x800
#define COOP_B1_FLIGHT_LOW0  (-8) /* ...its speed's floor, units (s_terminal_velocity_by_sub_variant) */
#define COOP_B1_FLIGHT_LOW1  (-6)
#define COOP_B1_BALL_SLOW    0x999 /* a floor fireball's speed down a frame to its target (FPKN_ACCEL_STEP) */
/* his floor fireballs (coop_b1_balls) */
#define COOP_B1_BALLS        6    /* followed at once (three a spit's turn, five seconds each at most: two turns) */
#define COOP_B1_BALL_NEAR    512  /* units: ours of a member's gone one's number lies within this of its place
                                     (two lags ahead of it at his decider's, at 30 a frame at most) */
#define COOP_B1_BALL_TOLD    (-0x8000) /* its life: a member's gone one, ours goes at our next coop_b1_balls (no range
                                     is that short) */
/* (act_spit_fire_onto_floor's fireball: from his mouth, KPA_FLOOR_FIRE_MOUTH_OFFSET ahead and 88 up, its pitch,
   its speeds) */
#define COOP_B1_MOUTH        0xe8
#define COOP_B1_MOUTH_Y      FX32_CONST(88)
#define COOP_B1_SPIT_PITCH   FX32_CONST(1)
#define COOP_B1_SPIT_SPEED   FX32_CONST(30)
#define COOP_B1_SPIT_TARGET  FX32_CONST(10)
/* the mines' minimap icon (issue #64: coop_b1_mine_icon) */
#define COOP_B1_MINE_SHEET   553    /* d_2d_btm_icon_ncg.bin: the story's bottom-screen icon sheet (LZ) */
#define COOP_B1_MINE_SHEET_T0 0x100 /* ...its first tile (sub OBJ +0x2000), 0x2000 bytes */
#define COOP_B1_MINE_SHEET_SZ 0x2000
#define COOP_B1_MINE_TILE    0x114  /* g_mm_spike_bomb's first tile: 32x32, 4 rows of 4 tiles (2D mapping: 32 a row) */
#define COOP_B1_MINE_PROBE   (0x155 * 16) /* a word of its middle tile (the castle key's: 0x116 0x117 0x136 0x137) */
#define COOP_B1_MINE_ATTR2   0xe114 /* its retail attr2: palette row 14, tile 0x114 */
#define COOP_B1_MINE_ATTR2_VS 0xf114 /* ...in VS row 15 */
#define COOP_B1_MINE_MAP_LO  0x0789ac00u /* the story row 14's colours 0-7 in VS row 15 (a nibble each): white 2
                                            to 12, the gold ramp 3-6 to 10 9 8 7 */
#define COOP_B1_MINE_MAP_HI  0x00003661u /* ...8-15: the outline 8 to black 1, the blues 9 10 to 6, 11 to 3 */
#define COOP_B1_MINE_LOADS   4      /* its tiles put in at most this often for one Bowser (the sheet loaded over them) */

#if COOP_DEBUG
#define B1_ST(i) (g_coop_b1_st[i]++)
#define B1_STA(i, n) (g_coop_b1_st[i] += (n))
#define B1_LAG() coop_b1_lag()
#else
#define B1_ST(i) ((void)0)
#define B1_STA(i, n) ((void)0)
#define B1_LAG() ((void)0)
#endif

#ifndef COOP_B1_RESIDENT
#define COOP_B1_RESIDENT 0
#endif
extern CoopLvPkg coop_lv36_b1, coop_lv38_b1, coop_lv40_b1, coop_lv05_b1, coop_lv01_b1;
void coop_sync_kill(dActor_c *a); /* (coop_native's sync_state.inc: once no player has it; out of the namespaces) */
#if COOP_B1_RESIDENT
#define B1_LV  0 /* (the three: each fight's parts, by its sublevel) */
#define B1_FS  1
#define B1_SKY 1
#define B1_KEY 1
namespace coop_b1_all {
#include "coop_world/w_b1_body.inc"
}
#define COOP_B1_PKG(name, lv) \
    CoopLvPkg name = {COOP_LV_MAGIC, lv, {0, 0, 0}, coop_b1_all::coop_b1_cls, coop_b1_all::coop_b1_frame, 0, 0, coop_b1_all::coop_b1_meet, 0, 0};
COOP_B1_PKG(coop_lv36_b1, SUBLEVEL_KOOPA1_BOSS)
COOP_B1_PKG(coop_lv38_b1, SUBLEVEL_KOOPA2_BOSS)
COOP_B1_PKG(coop_lv40_b1, SUBLEVEL_KOOPA3_BOSS)
#undef COOP_B1_PKG
#undef B1_LV
#undef B1_FS
#undef B1_SKY
#undef B1_KEY
#else
/* the Dark World's fight (OV044): the key */
#define B1_LV  36
#define B1_FS  0
#define B1_SKY 0
#define B1_KEY 1
#pragma section coop_lv36 begin
namespace coop_b1_36 {
#include "coop_world/w_b1_body.inc"
}
CoopLvPkg coop_lv36_b1 = {COOP_LV_MAGIC, SUBLEVEL_KOOPA1_BOSS, {0, 0, 0}, coop_b1_36::coop_b1_cls, coop_b1_36::coop_b1_frame, 0, 0,
                          coop_b1_36::coop_b1_meet, coop_b1_36::coop_b1_tell_out, coop_b1_36::coop_b1_tell_in};
#pragma section coop_lv36 end
#undef B1_LV
#undef B1_FS
#undef B1_SKY
#undef B1_KEY
/* the Fire Sea's fight (OV046): the floor's tilt, the key */
#define B1_LV  38
#define B1_FS  1
#define B1_SKY 0
#define B1_KEY 1
#pragma section coop_lv38 begin
namespace coop_b1_38 {
#include "coop_world/w_b1_body.inc"
}
CoopLvPkg coop_lv38_b1 = {COOP_LV_MAGIC, SUBLEVEL_KOOPA2_BOSS, {0, 0, 0}, coop_b1_38::coop_b1_cls, coop_b1_38::coop_b1_frame, 0, 0,
                          coop_b1_38::coop_b1_meet, coop_b1_38::coop_b1_tell_out, coop_b1_38::coop_b1_tell_in};
#pragma section coop_lv38 end
#undef B1_LV
#undef B1_FS
#undef B1_SKY
#undef B1_KEY
/* the Sky's fight (OV048): the floor's pieces, the Grand Star's take (the ending for all) */
#define B1_LV  40
#define B1_FS  0
#define B1_SKY 1
#define B1_KEY 0
#pragma section coop_lv40 begin
namespace coop_b1_40 {
#include "coop_world/w_b1_body.inc"
}
CoopLvPkg coop_lv40_b1 = {COOP_LV_MAGIC, SUBLEVEL_KOOPA3_BOSS, {0, 0, 0}, coop_b1_40::coop_b1_cls, coop_b1_40::coop_b1_frame, 0, 0,
                          coop_b1_40::coop_b1_meet, coop_b1_40::coop_b1_tell_out, coop_b1_40::coop_b1_tell_in};
#pragma section coop_lv40 end
#undef B1_LV
#undef B1_FS
#undef B1_SKY
#undef B1_KEY
#endif

/* castle 2F (OV013): the 80-star door and the endless stairs' music and fog, Mario's for every character
   with 80 stars (the header's end) */
extern "C" char _ZN12daStarGate_c12st_wait_mainEP7daPly_c[], _ZN12daMugenBGM_c8behaviorEv[];
struct CoopB1OvSlot { /* (file_load.cpp's OverlaySlot) */
    int id, start, size;
};
extern CoopB1OvSlot g_loaded_overlays[12];
#define COOP_B1_DOOR_AT   0x78        /* st_wait_main's "movne r6, #0": is_mario 0 for another character */
#define COOP_B1_DOOR_WAS  0x13a06000u
#define COOP_B1_DOOR_NOW  0x11a06005u /* movne r6, r5: its is_special (r5) instead (1 at the 80-star door only) */
#define COOP_B1_MUGEN_AT  0xec        /* behavior's "beq" past the endless part (80 stars and Mario) */
#define COOP_B1_MUGEN_WAS 0x0a000029u
#define COOP_B1_MUGEN_NOW 0xea000029u /* b: past it with 80 stars, whoever the character */
#pragma section coop_lv05 begin
namespace coop_b1_05 {
static void coop_b1_word(int ov, char *fn, int at, u32 was, u32 now) {
    u32 *w = (u32 *)(fn + at);
    int i;
    for (i = 0; i < 12; i++)
        if (g_loaded_overlays[i].id == ov) {
            if (*w == was) {
                *w = now;
                DC_FlushRange((const void *)w, 4);
                IC_InvalidateRange((void *)w, 4);
            }
            return;
        }
}
static void coop_b1_heroes(void) {
    coop_b1_word((int)&OVERLAY_100_ID, _ZN12daStarGate_c12st_wait_mainEP7daPly_c, COOP_B1_DOOR_AT, COOP_B1_DOOR_WAS,
                 COOP_B1_DOOR_NOW);
    coop_b1_word((int)&OVERLAY_2_ID, _ZN12daMugenBGM_c8behaviorEv, COOP_B1_MUGEN_AT, COOP_B1_MUGEN_WAS,
                 COOP_B1_MUGEN_NOW);
}
/* (31/12, issue #67) TTC's clock: a member come up minutes after the other had its hands and its pendulum replay the gap
   in view, 48 updates a frame (5 minutes: 6 s of a mad clock). The whole gap at once here: a hand turns by its speed an
   update (daObjClock_c::behavior), the pendulum's swing is the same every 132 (from its start, 256 a frame: computed) */
static s32 coop_b1_clk(dActor_c *a, int op, s32 e, int n) {
    u32 p = a->actor_id_value - PROFILE_CLOCK_SHORT;
    (void)n;
    if (p > 2 || op == COOP_LV_CLK_SEE)
        return 0;
    if (op == COOP_LV_CLK_CAN && e <= COOP_WCLK_FF_FAR)
        return 1; /* (a longer one, 16 minutes: jumped as it comes, its next word finds it in phase) */
    if (e <= 0 || (p == 2 && coop_wclk_tick(a) == 0))
        return 0;
    if (p == 2)
        e -= e % 132;
    else
        a->m_angle.z = (s16)(a->m_angle.z + e * (p != 0 ? -384 : -32)); /* (s_clock_hand_speeds: the long one, the short one) */
    coop_wclk_tick_set(a, coop_wclk_tick(a) + (u32)e);
    return e;
}
}
CoopLvPkg coop_lv05_b1 = {COOP_LV_MAGIC, SUBLEVEL_CASTLE_2F, {0, 0, 0}, 0, coop_b1_05::coop_b1_heroes, 0, 0, 0, 0, 0, coop_b1_05::coop_b1_clk};
#pragma section coop_lv05 end

#include "coop_world/w_fin.inc" /* (the ending's castle, for every player who has it: coop_fin_frame) */
/* the castle grounds (OV009), the ending's level: the flight lines retail's again (the Sky's package put Mario's
   files in them: coop_b1_fly) before the ending's Yoshi takes his two poses from them, its cake scene's anim
   scripts 14 and 15 (s_cutscene_ending_cake_for_mario, its player 3) */
namespace coop_gh {
static void coop_gh_frame(void); /* (G7a, w_g7a_fin.inc in OV089: the ending seen from both sides, after coop_fin_frame) */
}
#pragma section coop_lv01 begin
namespace coop_b1_01 {
static void coop_b1_unfly(void) {
    SharedFileRef **s = COOP_B1_FLY_LINE(PLAYER_ANIM_ED_FLY_START), **f = COOP_B1_FLY_LINE(PLAYER_ANIM_ED_FLY);
    int i;
    if (s[1] == &g_y_ed_look_cam_animation_file)
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        if (COOP_B1_FLY_HELD(g_players[i]))
            return;
    for (i = 1; i < COOP_B1_FLY_CHARS; i++) {
        s[i] = &g_y_ed_look_cam_animation_file;
        f[i] = &g_y_ed_turn_animation_file;
    }
}
/* The ending's cake has a Yoshi of the script where our player is not Yoshi (CutsceneScript::find_script_player),
   drawn with its number 0 (coop_native's opening.inc, coop_player_render): its colours were its number's plus our
   aid's (daPly_c::render), red, yellow or out of the four (white) on one console or another (BOT-S6's s93 and s94
   on l62). In a session, those of the session's first Yoshi by aid (each console's character as it sent it, the
   same on every console), as a puppet's are from our player's, else the game's green; ours, where we play Yoshi,
   keeps its own. Alone, nothing (no colour drawn there). */
static void coop_b1_cake_yoshi(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    daPly_c *y, *q = g_players[0];
    int aid, me, n = 0;
    if (q == 0 || !coop_is_active() || g_kuppa_script_player_i_ds[PLAYER_CHAR_YOSHI] == 0 ||
        (y = (daPly_c *)dActor_c::find_with_id(g_kuppa_script_player_i_ds[PLAYER_CHAR_YOSHI])) == 0)
        return;
    me = rt->localAid & (COOP_MAX_PLAYERS - 1);
    for (aid = COOP_MAX_PLAYERS - 1; aid >= 0; aid--) /* (the first by aid last) */
        if (((aid == me ? rt->localState.character : rt->peers[aid].character) & 3) == PLAYER_CHAR_YOSHI &&
            (aid == me || (rt->connectedMask & (1u << aid))))
            n = aid;
    y->m_vs_yoshi_material_param = q->m_vs_yoshi_material_param + (n - me) * COOP_B1_YOSHI_STEP; /* (render adds
        our aid's: its number 0 while drawn) */
}
static void coop_b1_01_frame(void) {
    coop_b1_unfly();
    coop_b1_cake_yoshi();
    coop_fin::coop_fin_frame();
    coop_gh::coop_gh_frame();
}
}
CoopLvPkg coop_lv01_b1 = {COOP_LV_MAGIC, SUBLEVEL_MAIN_CASTLE, {0, 0, 0}, 0, coop_b1_01::coop_b1_01_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv01 end
