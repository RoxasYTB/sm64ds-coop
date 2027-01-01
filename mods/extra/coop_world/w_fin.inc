/* coop_world/w_fin.inc (included by w_b1.inc, before the castle grounds' package, which calls coop_fin_frame): the
   ending's castle, for every player who has it (#63).

   Retail's scene has four parts, by character: Mario falls to the castle, lets the star go and is kissed, Yoshi stands
   by Peach's side, Luigi and Wario come up behind Mario. Here the parts are the players', by number (rt->fin, told with
   the take: coop_b1_end): the first has Yoshi's, the second Mario's, the third Luigi's, the fourth Wario's, each with
   the character he plays, in his own colours, the same on every console; the parts left are nobody's, as retail's
   for a character not found yet. Each is his own player's actor or one of the script's. They all fall to the castle,
   the one who took the star first, he lets it go from his own place, and Peach kisses each in turn, walking from
   one to the next.

   Retail's scripts still play the scene (camera, Peach, star, sounds, lines, and their four players' lines), each
   from a copy where a player's line goes to the hero who has that part here (coop_fin_copy): the game's own are never
   touched, and alone, or out of a session, the ending is retail's. The fall, the star's gesture and the kisses are
   ours, up to retail's last view of everyone (coop_fin_everyone).

   (Its tables are not const: a const one goes to the resident .rodata, not to this level's overlay.)

   Each console plays the scene by itself: they start it together, and the kiss too, each waiting a moment for the
   others to be there (coop_fin_hold: our packets go on, coop_tick). */
#include "game/cutscene/cutscene_script.h"
#include "game/actors/trigger/cutscene_object.h"
#include "nitro/fs/fs_file_handle.h"
extern u8 *g_running_kuppa_script;
extern u16 g_kuppa_script_frame;
extern "C" s32 g_frame_step;
extern u8 g_game_mode;
extern u8 g_level_entry_band;
extern u8 s_cutscene_ending_mario_fall[], s_cutscene_ending_mario_land[], s_cutscene_ending_mario_land_hold[];
extern u8 s_cutscene_ending_mario_land_closeup[], s_cutscene_ending_start_music[], s_cutscene_ending_stars_free_peach[];
extern u8 s_cutscene_ending_peach_descends[], s_cutscene_ending_mario_to_peach[];
extern u8 s_cutscene_ending_peach_wakeup[], s_cutscene_ending_dialog[], s_cutscene_ending_kiss[], s_cutscene_ending_cake_for_mario[];
extern u8 s_cutscene_end_waving[];
extern "C" const CoopLinkStep *coop_recv_4_link_step(int aid); /* (coop_four.cpp) a console's newest record */
extern "C" int coop_four(void); /* (a room of three or four: two have no such records, coop_fin_told) */
void evaluate_cubic_spline(FxVec3 *out, s32 t, FxVec3 *p0, FxVec3 *p1, FxVec3 *p2, FxVec3 *p3); /* (a B-spline's piece) */
struct CoopFinStep { s32 anim, flags; }; /* (player_states.cpp's anim_script_step) */
extern "C" CoopFinStep *s_anim_scripts[];
/* the sound library's (sound_system.cpp, sound_player.cpp) */
void *sound_alloc_free_heap(int *size);
extern "C" {
u32 *NNS_SndArcGetWaveArcInfo(int id); /* (its first word: its file's number) */
void *NNS_SndArcGetFileAddress(u32 file);
void NNS_SndArcSetFileAddress(u32 file, void *address);
int NNS_SndArcReadFile(u32 file, void *buffer, u32 size, u32 offset);
u8 *NNS_SndArcGetCurrent(void);
void wave_arc_dispose_callback(void *mem, u32 size, u32 arc, u32 file);
void DC_FlushRange(const void *p, u32 n);
}
#pragma section coop_lv01 begin
namespace coop_fin {

/* the four parts, by hero (the players who have the ending, by number); a script's player's line (by retail's
   character: 0 Mario, 1 Luigi, 2 Wario, 3 Yoshi) is the hero's who has that part. One hero: Mario's, nobody else's; Yoshi's
   in the cake, the one she calls from the door */
#define COOP_FIN_SIDE 0 /* Yoshi's: by Peach's side, called by her twice */
#define COOP_FIN_LEAD (s_fin.n > 1) /* Mario's: before her */
#define COOP_FIN_RIGHT 2 /* Luigi's */
#define COOP_FIN_MIDDLE 3 /* Wario's */
#define COOP_FIN_PLAYERS 3 /* (a line's type up to there: a player's) */
/* the players' script commands (daPly_c::run_command), the camera's and Peach's, the scripts' own */
#define COOP_FIN_POSE  0
#define COOP_FIN_WALK  1
#define COOP_FIN_FLAGS 2
#define COOP_FIN_WINGS 8
#define COOP_FIN_ANIM  0xa
#define COOP_FIN_CAMERA 4      /* (the camera's lines) */
#define COOP_FIN_CAM_BEHIND 8  /* its look behind Mario: at the star's taker here */
#define COOP_FIN_SOUND   8
#define COOP_FIN_MESSAGE 0xa
#define COOP_FIN_PEACH 0x13
#define COOP_FIN_STAR  0x18
#define COOP_FIN_PEACH_ANIM 0xc
#define COOP_FIN_P_WAIT 2
#define COOP_FIN_P_NOTICE 5 /* she turns to Yoshi's place */
#define COOP_FIN_P_STEP_UP 8
#define COOP_FIN_P_KISS 9
#define COOP_FIN_P_WALK 11
/* the players' animation scripts (daPly_c::change_anim_script): the game's, but for the steps of those in s_fin_scripts */
#define COOP_FIN_A_STILL     1  /* the wait for her kiss, his cap on (9: in his hand) */
#define COOP_FIN_A_AMAZED    3  /* KISS_POSE for a Mario out of Mario's part */
#define COOP_FIN_A_WAIT      5
#define COOP_FIN_A_LEFT      6
#define COOP_FIN_A_NOD       7
#define COOP_FIN_A_CAP_OFF   8
#define COOP_FIN_A_KISS_WAIT 9
#define COOP_FIN_A_TOSS      10 /* he throws his cap, it comes back on his head */
#define COOP_FIN_A_VICTORY   11 /* a Yoshi's in Mario's part, no cap to throw */
#define COOP_FIN_A_LOOK_UP   12
#define COOP_FIN_A_KISS_POSE 13
#define COOP_FIN_A_RIGHT     16
#define COOP_FIN_A_SHY       18 /* a Yoshi's hello, no cap to take off, and once kissed */

#define COOP_FIN_CLOSE 30 /* (s_cutscene_ending_mario_land_closeup's frame: seen close) */
#define COOP_FIN_FALL 32 /* (a frame: daPly_c::run_command's wings) */
#define COOP_FIN_LATE 30 /* what a late one makes up at most (retail's bars close until that frame) */
#define COOP_FIN_LAG  2  /* a record's way to the others, frames (coop_fin_tell; the lab, four consoles: 1 to 2) */
#define COOP_FIN_FLOOR(z) (976 - ((z) < 850 ? 850 - (z) : (z) - 850) * 49 / 512) /* the terrace's, its top at 850: a hero put
                             under it (retail's, 928) is drawn there a frame, before his own ground check */
/* ---- the row and its times (the kiss script's frames) ---- */
#define COOP_FIN_ROW_Z   860 /* the first one's place, retail's for the one kissed (x 0; of four, a step to the right of it:
                                the row's end still far from the terrace's wall); each other further along, */
#define COOP_FIN_STEP    110 /* that much nearer to the view and further from the castle: a kiss's close view has nobody
                                else in it (the ones after are behind the camera, the one before behind Peach) */
#define COOP_FIN_PEACH_Z 160 /* Peach, before the one she kisses, */
#define COOP_FIN_PEACH_Y 4   /* over his floor (retail's), or on her own where it is higher (daDemo_c::behavior) */
#define COOP_FIN_FIRST   92  /* the camera leaves the first (retail's pace up to there) */
#define COOP_FIN_CYCLE   132 /* from one to the next */
#define COOP_FIN_LEAVE   8   /* Peach leaves that long after the camera; the one just kissed reacts then (retail's frame), */
#define COOP_FIN_HOP     8   /* a Yoshi that long after: he hops, too tall for the close view */
#define COOP_FIN_GO      48  /* her walk to the next one */
#define COOP_FIN_CAM     76  /* the camera's way: back to see her walk, then close to him */
#define COOP_FIN_HIDE    44  /* the one just kissed goes behind her, then out of the view as it closes on the next (seen past */
#define COOP_FIN_BEHIND_HER 140 /* her, he was gone at once): that far from his place, a Yoshi's wider view _WIDER, */
#define COOP_FIN_BEHIND_WIDER 240
#define COOP_FIN_OUT     82  /* then out of the next views too */
#define COOP_FIN_TURN    8   /* a turn, a walk's first and last steps */
#define COOP_FIN_BOW     20  /* his nose comes to her lips' height, then leaves it */
/* her kiss's file has her body a step ahead of where she is: that much at its first frame, back from its frame _BACK to
   its last (150: her wait's first). Played faster from there on, that much less at the frame she leaves at: her walk
   starts there and ends where the next kiss's first frame has her (put at her place at once, she jumped) */
#define COOP_FIN_AHEAD   76
#define COOP_FIN_BACK    60
#define COOP_FIN_BACK_TO 105
#define COOP_FIN_BACK_AHEAD 36
/* the last one's: retail's last view of everyone (its script from its frame _ALL on, its own places and camera), that
   long after the camera would have left him; the cap in the air there is thrown _POSED before it (retail's) */
#define COOP_FIN_ALL     160
#define COOP_FIN_END     68
#define COOP_FIN_POSED   60
#define COOP_FIN_CRY     69  /* (the throw's own frame: Mario's cry, daPly_c::update_anim_script) */
#define COOP_FIN_HUSH    66
#define COOP_FIN_RISE    10  /* a Yoshi in Mario's part is hidden that long: his head as big as the view, close as it starts */
#define COOP_FIN_HOME    34  /* Peach's way back to her place there */
#define COOP_FIN_BEAT    45  /* the others waited for before the first kiss (coop_fin_hold) */
#define COOP_FIN_BACK_UP 36  /* the last one's: the camera's way back, to see him whole as he reacts */
#define COOP_FIN_CALL    46  /* she says the next one's name as she comes to him: the one just kissed is done with his cry */
#define COOP_FIN_CALL_1  322 /* the first one's: at the talk's end (its script's frame), as she turns to him by her side */
#define COOP_FIN_CALLED  40  /* (a name's time on the screen: retail's at the door) */

static struct {
    u8 *script;  /* the game's script played (its copy in s_fin_buf); (the lab's: first) */
    u8 state;    /* COOP_FIN_S_* */
    u8 me;       /* our aid */
    u8 n;        /* heroes */
    u8 take;     /* the one who took the star */
    u8 aid[COOP_MAX_PLAYERS];
    u8 ch[COOP_MAX_PLAYERS];
    u8 slot[COOP_MAX_PLAYERS]; /* a line's player for him (CutsceneScript::find_script_player) */
    u32 id[COOP_MAX_PLAYERS];  /* 0: our own player */
    u8 step;     /* the script's number (coop_fin_tell) */
    u8 wait;     /* frames held for the others */
    u8 late;     /* this script's frames already gone at the first of them */
    u8 all;      /* the last view (coop_fin_everyone) */
    u8 slow;     /* ours waits a vblank more a frame (coop_fin_pace) */
    u8 toss;     /* the cap's throw is ours (s_fin_toss) */
    u8 named;    /* Peach's calls have their place in the sound memory (coop_fin_voices), at snd */
    u8 mask;     /* the heroes' aids */
    s16 fov;     /* the scene's own (a Yoshi's kiss is seen wider) */
    s16 tilt[COOP_MAX_PLAYERS]; /* a Yoshi's head, lowered (coop_fin_face) */
    u8 cut;      /* frames left of a view's first ones (coop_fin_melt) */
    FxVec3 eye;  /* the camera's place, last frame's */
    u8 *snd, *snd_end; /* what the sound memory had left (coop_fin_voices) */
} s_fin;
#define COOP_FIN_S_NEW    0
#define COOP_FIN_S_RETAIL 1 /* out of a session: the game's own */
#define COOP_FIN_S_ON     2
#define COOP_FIN_S_BYE    3 /* the credits' farewell (coop_fin_bye) */

/* the script played: first a line of ours, never reached (a script with nothing left to do ends: CutsceneScript::process),
   then the game's */
#define COOP_FIN_LINE 7
static u8 s_fin_buf[COOP_FIN_LINE + 0x314] = {COOP_FIN_LINE, 0, 0, 0x7f, 0xff, 0x7f, COOP_FIN_FLAGS};

/* ---- the animations: retail has one file by character for each, his own part's; here each part's, for whoever plays it
   (the four bodies have the same bones). Rows of four like g_player_anim_files's, at a whole number of rows from it: its
   animation numbers go on in them (daPly_c::set_anim: loaded and let go as its own) ---- */
#define COOP_FIN_R_LEFT      0 /* Mario's look to his left, */
#define COOP_FIN_R_LEFT_WAIT 1
#define COOP_FIN_R_RIGHT     2 /* the others' to their right */
#define COOP_FIN_R_RIGHT_WAIT 3
#define COOP_FIN_R_STAR      4 /* Mario's star held up, */
#define COOP_FIN_R_LOOK_UP   5 /* the others' eyes on it */
#define COOP_FIN_R_CALLED    6 /* Yoshi's two, called at the door */
#define COOP_FIN_R_TURN      7
#define COOP_FIN_R_TOSS      8 /* Mario's cap thrown */
#define COOP_FIN_R_AMAZED    9 /* the others around him */
#define COOP_FIN_ROWS        10
static u16 s_fin_rows[COOP_FIN_ROWS] = {0x2e0, 0x2e4, 0x2e1, 0x2e5, 0x2f0, 0x2f1, 0x301, 0x305, 4, 5}; /* (their first
                                       file in the game's table) */
static SharedFileRef *s_fin_files[COOP_FIN_ROWS * 4 + 3];
#define COOP_FIN_ONCE 0x40000000
static u16 s_fin_sits; /* the file of a Yoshi's wait between two lines, the opening's: he sits down and gets up in it (retail's
                          ending has none walk). His ending's in its place (coop_fin_cast) until they are in */
#define COOP_FIN_YOSHI_FILE(anim) (g_player_anim_files[(anim) * 4 + PLAYER_CHAR_YOSHI]->fileID)
static CoopFinStep s_fin_steps[] = { /* (< 0: a row of ours, coop_fin_files) */
    {~COOP_FIN_R_LEFT, COOP_FIN_ONCE}, {~COOP_FIN_R_LEFT_WAIT, 0},   /* 0 */
    {~COOP_FIN_R_RIGHT, COOP_FIN_ONCE}, {~COOP_FIN_R_RIGHT_WAIT, 0}, /* 2 */
    {PLAYER_ANIM_ED_LOOK_LEFT_END, COOP_FIN_ONCE}, {PLAYER_ANIM_WAIT, COOP_FIN_ONCE}, /* 4 */
    {PLAYER_ANIM_ED_NOD, COOP_FIN_ONCE}, {~COOP_FIN_R_STAR, 0},
    {~COOP_FIN_R_LOOK_UP, 0},                                        /* 8 */
    {~COOP_FIN_R_CALLED, COOP_FIN_ONCE}, {PLAYER_ANIM_ED_KISS_WAIT, 0}, /* 9, 10 (its animation is number 0: after
                                                                           another, the script's end) */
    {~COOP_FIN_R_TURN, COOP_FIN_ONCE}, {0, 0},                       /* 11 */
    {~COOP_FIN_R_AMAZED, 0},                                         /* 13 */
    {PLAYER_ANIM_STAR_GET, COOP_FIN_ONCE}, {0, 0},                   /* 14 */
    {PLAYER_ANIM_ED_KISS_TO_POSE, COOP_FIN_ONCE}, {PLAYER_ANIM_ED_CAP_OFF_WAIT, COOP_FIN_ONCE}, /* 16 (a Yoshi's files: shy, */
    {PLAYER_ANIM_ED_WAIT, 0},                                        /* out of it) */
    {~COOP_FIN_R_TOSS, COOP_FIN_ONCE}, {0, 0},                       /* 19 */
};
static struct CoopFinScript {
    s32 script; /* (its number; its steps here, the game's once ours are in place) */
    CoopFinStep *steps;
} s_fin_scripts[] = {
    {COOP_FIN_A_TOSS, s_fin_steps + 19}, /* (first: coop_fin_toss) */
    {COOP_FIN_A_LEFT, s_fin_steps}, {COOP_FIN_A_RIGHT, s_fin_steps + 2}, {COOP_FIN_A_NOD, s_fin_steps + 4},
    {COOP_FIN_A_LOOK_UP, s_fin_steps + 8}, {14, s_fin_steps + 9}, {15, s_fin_steps + 11}, /* (the cake's calls) */
    {COOP_FIN_A_STILL, s_fin_steps + 10}, {COOP_FIN_A_AMAZED, s_fin_steps + 13},
    {COOP_FIN_A_VICTORY, s_fin_steps + 14}, {COOP_FIN_A_SHY, s_fin_steps + 16},
};
#define COOP_FIN_LAND_X 96 /* (retail's Mario's) */
static s16 s_fin_land[COOP_MAX_PLAYERS] = {-COOP_FIN_LAND_X, COOP_FIN_LAND_X, -288, 288}; /* where each lands: retail's places (one
                                                      hero: before the door, coop_fin_list) */
/* what each character does of himself: the lean he waits his kiss in is Mario's (his file fits them all); measured on the
   models at her kiss's 45th frame, as retail's Mario is: her lips on the tip of his nose, hers clear of it */
static struct CoopFinOwn {
    s16 z;      /* from the row, */
    s16 y;      /* her feet over his: (both in quarters) */
    u16 turn;   /* his actor's angle just kissed: Luigi's file looks aside */
    u8 back;    /* the third one's: further back in the view from behind them as she wakes up, his nose off the second's face */
    u8 aside;   /* Mario's part's: further right in the last view, and twice that further from it, Peach's face clear of him; the
                   one behind him, further right too, between him and the next */
} s_fin_own[4] = {
    {0, 16, 0x8000, 0, 0},
    {-38, 38, 0xc000, 0, 0},
    {35, 13, 0xa000, 40, 19},
    {50, 111, 0x8000, 65, 0}, /* (on the head he has: his other one, his mouth full, has a longer nose) */
};
/* her walks: from where (x, y, z), by how much, how far bowed aside then ahead (fx12), her angle on the way and what it
   turns by, her angle at rest, the frames she already walks for: round the one just kissed to the next (her dress clears
   him; from: coop_fin_kiss), then, in the last view, back to her place, where she turns to them all */
static s16 s_fin_walk[2][11] = {
    {0, 0, 0, -COOP_FIN_STEP, 0, COOP_FIN_STEP + COOP_FIN_AHEAD - COOP_FIN_BACK_AHEAD, 0x733, (s16)0xd37c, 0x216c, 0, 0},
    {5, 992, 830, 35, -12, -130, 0, 0x7543, 0, (s16)0xe000, 12},
};
/* the camera's places from a hero's (x, y from Peach's feet, z, then what it looks at), and its way from one kiss to the
   next: back to see her walk, then close again (the last one's: back, to see him) */
static s16 s_fin_cam[4][6] = {
    {-78, 103, -32, 100, 121, -40}, /* a kiss: retail's close view, */
    {-95, 107, -22, 100, 121, -34}, /* a Yoshi's, his whole head in it (wider too: COOP_FIN_WIDE) */
    {-330, 139, 10, -40, 76, -10},  /* her walk */
    {-350, 141, 40, -75, 76, 30},
};
#define COOP_FIN_NEARER 50 /* (the row's end at three or four: the camera there would be over the terrace's wall, seen), */
#define COOP_FIN_LOWER  16 /* looking that much lower: his feet in it */
/* the voices (coop_fin_voices): a wave archive of one character's, the place in its table where a plain voice of his finds its
   wave, the wave put there: his cry as time runs out in the minigame of the face in the crowd, for the short jump's
   voice (once kissed: Mario's own is a long jump's), and his throw's, in its own place (Yoshi's needs his other archive, empty) */
#define COOP_FIN_V_YES       0
#define COOP_FIN_V_YES_MARIO 4
#define COOP_FIN_V_THROW     51 /* Mario's cry as he throws his cap (retail's): each has his own */
#define COOP_FIN_CLIP  0x2400 /* (SLOT there) */
#define COOP_FIN_CLIPS 3      /* a character's there: her two calls of the first one, then the one before his kiss (a Yoshi's: */
#define COOP_FIN_BEFORE 2     /* four, one for each Yoshi) */
#define COOP_FIN_TABLE 0xa0   /* an archive's head and table (23 waves at most) */
#define COOP_FIN_WAVE  0x1800 /* (a wave, at most) */
#define COOP_FIN_PEACH_ARC 2
#define COOP_FIN_NONE  0xff
#define COOP_FIN_WAVES 7
static struct CoopFinWave {
    u8 ch, arc, at, wave;
} s_fin_waves[COOP_FIN_WAVES] = {
    {PLAYER_CHAR_LUIGI, 42, 2, 8}, {PLAYER_CHAR_LUIGI, 39, 12, 12}, {PLAYER_CHAR_WARIO, 43, 0, 7}, {PLAYER_CHAR_WARIO, 38, 9, 9},
    {PLAYER_CHAR_YOSHI, 44, 6, 8}, {PLAYER_CHAR_YOSHI, 44, 4, 4}, {PLAYER_CHAR_YOSHI, 40, 0, COOP_FIN_NONE},
};
/* the scripts by step (coop_fin_tell; the kiss: twice, its last view after the kisses), for those who only see the scene */
#define COOP_FIN_N_LAND 2
#define COOP_FIN_N_STAR 6 /* the star let go (stars_free_peach), then her descent, the kisses, the last view, the cake */
#define COOP_FIN_N_DOWN 7
#define COOP_FIN_N_KISS 11
#define COOP_FIN_N_ALL  12
#define COOP_FIN_N_CAKE 13
static u8 *s_fin_scene[COOP_FIN_N_CAKE] = {
    s_cutscene_ending_mario_fall, s_cutscene_ending_mario_land, s_cutscene_ending_mario_land_hold, s_cutscene_ending_mario_land_closeup,
    s_cutscene_ending_start_music, s_cutscene_ending_stars_free_peach, s_cutscene_ending_peach_descends, s_cutscene_ending_mario_to_peach,
    s_cutscene_ending_peach_wakeup, s_cutscene_ending_dialog, s_cutscene_ending_kiss, s_cutscene_ending_kiss, s_cutscene_ending_cake_for_mario,
};
static struct {
    u32 glow; /* the star's light in its taker's hand */
    u16 next; /* the script's next frame here */
    u8 tries; /* her files loaded, that many times */
} s_fin_seen;
/* a name's two lines (coop_fin_call): its text, her voice (her first "Yoshi!") */
static u8 s_fin_called[18] = {8, COOP_FIN_MESSAGE, 0, 0, 0, 0, 0, 0, 10, COOP_FIN_SOUND, 0, 0, 0, 0, 0x06, 0x01, 0, 0};

/* a pose into the next one (coop_fin_melt) */
#define COOP_FIN_MELT  8  /* frames it takes */
#define COOP_FIN_BONES 21 /* Peach's; a player's: */
#define COOP_FIN_BODY  16
static struct CoopFinMelt {
    u32 file;  /* its animation's */
    int left;  /* frames */
    s16 ang;   /* as last drawn: his turn, his place, his body's from it, each joint's angles */
    s32 pos[3], root[3];
    s16 was[COOP_FIN_BONES][3];
    s16 turn[COOP_FIN_BONES][3]; /* what they changed by with the new file, going as frames go: his joints' angles, */
    s32 at[3], in[3];            /* his place, his body's */
} *s_fin_melt; /* (COOP_FIN_MELTS of them, the last Peach's; in the actors' heap while the scene plays) */
#define COOP_FIN_MELTS (COOP_MAX_PLAYERS + 1)
#define COOP_FIN_VT        40 /* daPly_c's vtable, its slots copied (its own are its first) */
#define COOP_FIN_VT_BEFORE 10 /* fBase_c::before_render */
#define COOP_FIN_VT_MODEL  7  /* dExtAnmModel_c's */
#define COOP_FIN_VT_VERTS  3  /* its update_verts */
static void *s_fin_vt[1 + COOP_FIN_VT], *s_fin_vt_peach[1 + COOP_FIN_VT_MODEL]; /* (the game's; its copy, one ours) */

/* its code, from here to its end, in OV089, bank 4's first, the castle grounds' (stage_scene.cpp s_level_actor_banks: loaded
   and dropped with their overlay; tools/fast_mod_build.py OV_SECTIONS), not in their overlay: its room in the level slot.
   Code only: its data, above, stays in theirs */
#pragma section coop_lv01 end
#pragma define_section coop_ov089 ".coop_ov089" ".coop_ov089_bss" RWX
#pragma section coop_ov089 begin
static s32 coop_fin_abs(s32 v) { return v < 0 ? -v : v; }
static void coop_fin_swap(int i) {
    CoopFinStep **g = &s_anim_scripts[s_fin_scripts[i].script - 1], *s = *g;
    *g = s_fin_scripts[i].steps;
    s_fin_scripts[i].steps = s;
}
/* ours in the game's place; the game's again (they go with this level) */
static void coop_fin_scripts(int i) {
    for (; i < (int)(sizeof(s_fin_scripts) / sizeof(s_fin_scripts[0])); i++)
        coop_fin_swap(i);
}
static void coop_fin_files(void) {
    SharedFileRef **f = s_fin_files + ((((u32)g_player_anim_files - (u32)s_fin_files) >> 2) & 3);
    int i, c, n = (s32)((u32)f - (u32)g_player_anim_files) >> 4;
    for (i = 0; i < COOP_FIN_ROWS; i++)
        for (c = 0; c < 4; c++) /* (Mario, out of his part: as Luigi) */
            f[i * 4 + c] = g_player_anim_files[s_fin_rows[i] + ((i == COOP_FIN_R_LOOK_UP || i == COOP_FIN_R_AMAZED) && c > 1 ? c - 1 : 0)];
    for (i = 0; i < (int)(sizeof(s_fin_steps) / sizeof(s_fin_steps[0])); i++)
        if (s_fin_steps[i].anim < 0)
            s_fin_steps[i].anim = n + ~s_fin_steps[i].anim;
}

static daPly_c *coop_fin_who(int h) {
    if (h >= s_fin.n)
        return 0;
    return s_fin.id[h] == 0 ? g_players[0] : (daPly_c *)dActor_c::find_with_id(s_fin.id[h]);
}
static void coop_fin_do(int h, int op, int a) {
    u8 c[8];
    daPly_c *p = coop_fin_who(h);
    c[6] = (u8)op;
    c[7] = (u8)a;
    if (p != 0)
        p->run_command(c, g_kuppa_script_frame, 0);
}
static void coop_fin_put(dActor_c *a, int x, int y, int z, int ang) {
    if (a == 0)
        return;
    a->m_pos.x = x << 12;
    a->m_pos.y = y << 12;
    a->m_pos.z = z << 12;
    a->m_angle.y = a->m_prev_angle.y = (s16)ang;
    a->m_horz_speed = 0; /* (standing there: no more of a walk's glide) */
}
static void coop_fin_stand(int h, int x, int z, int ang) { coop_fin_put(coop_fin_who(h), x, COOP_FIN_FLOOR(z), z, ang); }

/* ---- the voices. The ending's sounds have Mario's and Peach's alone: each other hero's two are read from the game's sound
   file into what the sound memory has left (its next level takes it all back), after their archive's table, where a voice
   finds its waves (the others: none there). And Peach calls each hero by his name, by clips from past that file's own end
   (tools/add_coop_voices.py), one at a time there: her two "Yoshi!" (the waves of their two sounds) are played from it ---- */
#define COOP_FIN_ARC(n) (*NNS_SndArcGetWaveArcInfo(n))
static void coop_fin_voices(void) {
    u32 *a = (u32 *)NNS_SndArcGetFileAddress(COOP_FIN_ARC(COOP_FIN_PEACH_ARC)), t[COOP_FIN_TABLE / 4];
    int size = 0, i, k, h;
    u8 *at = (u8 *)sound_alloc_free_heap(&size);
    if (at == 0)
        return;
    s_fin.snd = at;
    s_fin.snd_end = at + size;
    if (a != 0 && size >= COOP_FIN_CLIP) {
        a[15 + 2] = a[15 + 10] = (u32)at - (u32)a;
        DC_FlushRange(a, COOP_FIN_TABLE);
        at += COOP_FIN_CLIP;
        s_fin.named = 1;
    }
    for (i = 0; i < COOP_FIN_WAVES; i++) {
        const CoopFinWave *w = s_fin_waves + i;
        u32 f = COOP_FIN_ARC(w->arc);
        for (h = 0; h < s_fin.n && s_fin.ch[h] != w->ch; h++)
            ;
        if (h == s_fin.n || at + COOP_FIN_TABLE + COOP_FIN_WAVE > s_fin.snd_end)
            continue;
        a = (u32 *)NNS_SndArcGetFileAddress(f);
        if (a != 0 && (u8 *)a < s_fin.snd) { /* (the game's own, whole) */
            if (w->wave != COOP_FIN_NONE)
                a[15 + w->at] = a[15 + w->wave];
            DC_FlushRange(a, COOP_FIN_TABLE);
            continue;
        }
        NNS_SndArcReadFile(f, t, COOP_FIN_TABLE, 0);
        if (a == 0) {
            a = (u32 *)(void *)at;
            at += COOP_FIN_TABLE;
            for (k = 0; k < COOP_FIN_TABLE / 4; k++)
                a[k] = k < 15 ? t[k] : 0;
            NNS_SndArcSetFileAddress(f, a);
        }
        if (w->wave != COOP_FIN_NONE) {
            size = (w->wave + 1 < (int)t[14] ? t[15 + w->wave + 1] : t[2]) - t[15 + w->wave]; /* (the last one: to its file's end) */
            NNS_SndArcReadFile(f, at, size, t[15 + w->wave]);
            a[15 + w->at] = (u32)at - (u32)a;
            at += (size + 31) & ~31;
        }
    }
    DC_FlushRange(s_fin.snd, at - s_fin.snd);
}
/* one of her calls, in place of the one there (long said): clip i of hero h's */
static void coop_fin_clip(int h, int i) {
    u8 *snd = NNS_SndArcGetCurrent();
    FSFile *file = (FSFile *)(void *)(snd + 0x30); /* (NNSSndArc: its file's head, its blocks' places, then its file) */
    int k;
    if (i == COOP_FIN_BEFORE && s_fin.ch[h] == PLAYER_CHAR_YOSHI)
        for (k = 0; k < h; k++)
            i += s_fin.ch[k] == PLAYER_CHAR_YOSHI; /* (the second Yoshi's, ...) */
    if (s_fin.named && FS_SeekFile(file, *(s32 *)(void *)(snd + 8) + (s_fin.ch[h] * COOP_FIN_CLIPS + i) * COOP_FIN_CLIP, FS_SEEK_SET)) {
        FS_ReadFile(file, s_fin.snd, COOP_FIN_CLIP);
        DC_FlushRange(s_fin.snd, COOP_FIN_CLIP);
    }
}
/* (they are in: the archives' places given back, before the next level takes the memory) */
static void coop_fin_quiet(void) {
    int i;
    for (i = 0; i < COOP_FIN_WAVES; i++) {
        u32 f = COOP_FIN_ARC(s_fin_waves[i].arc);
        u8 *a = (u8 *)NNS_SndArcGetFileAddress(f);
        if (a >= s_fin.snd && a < s_fin.snd_end)
            wave_arc_dispose_callback(a, COOP_FIN_TABLE, (u32)NNS_SndArcGetCurrent(), f);
    }
}
static void coop_fin_say(int h, int voice) {
    daPly_c *p = coop_fin_who(h);
    if (p != 0)
        Audio::play_char_voice(s_fin.ch[h], voice, p->m_cam_space_pos);
}

/* the heroes: their aids, who took the star, their characters; no actor yet, but ours */
static void coop_fin_list(int mask, int take) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    int k, h;
    s_fin.me = (u8)(rt->localAid & 3);
    s_fin.mask = (u8)mask;
    s_fin.n = 0;
    for (k = 0; k < COOP_MAX_PLAYERS; k++) {
        if (!(mask >> k & 1))
            continue;
        h = s_fin.n++;
        if (k == take)
            s_fin.take = (u8)h;
        s_fin.aid[h] = (u8)k;
        s_fin.ch[h] = s_fin.slot[h] = (u8)((k == s_fin.me ? g_players[0]->m_character : rt->peers[k].hatCharacter) & 3);
        s_fin.id[h] = k == s_fin.me ? 0 : 0xffffffff;
    }
    s_fin_land[0] = s_fin.n == 1 ? 0 : -COOP_FIN_LAND_X;
}
/* their actors: ours, the ones the script had born for its first frame, new ones for the others */
static void coop_fin_born(void) {
    u32 *ids = g_kuppa_script_player_i_ds;
    int mine = g_players[0]->create_param & 3, k, h, c, nos = 1, slot = 0;
    dActor_c *p;
    for (h = 0; h < s_fin.n; h++) {
        c = s_fin.ch[h];
        if (s_fin.id[h] == 0 || c == mine || ids[c] == 0)
            continue;
        s_fin.id[h] = ids[c];
        ids[c] = 0;
        if ((p = dActor_c::find_with_id(s_fin.id[h])) != 0)
            nos |= 1 << ((daPly_c *)p)->m_player_no;
    }
    for (c = 0; c < COOP_MAX_PLAYERS; c++)
        if (ids[c] != 0) {
            if ((p = dActor_c::find_with_id(ids[c])) != 0)
                p->mark_for_destruction();
            ids[c] = 0;
        }
    for (h = 0; h < s_fin.n; h++) {
        if (s_fin.id[h] == 0)
            continue;
        if (s_fin.id[h] == 0xffffffff) {
            for (k = 1; k < COOP_MAX_PLAYERS - 1 && (nos >> k & 1); k++)
                ;
            nos |= 1 << k;
            c = s_fin.ch[h];
            p = dActor_c::spawn(PROFILE_PLAYER, (u32)(c | c << 3 | k << 6), *(const FxVec3 *)0, 0, -1, -1);
            if (p == 0)
                continue;
            s_fin.id[h] = p->unique_id;
        }
        slot += slot == mine; /* (a line of our own character's is our player's) */
        ids[slot] = s_fin.id[h];
        s_fin.slot[h] = (u8)slot++;
    }
}
static void coop_fin_cast(int fin) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    int h;
    coop_fin_list(fin & 15, fin >> 4 & 3);
    for (h = 0, rt->finCh = 0; h < s_fin.n; h++)
        rt->finCh |= s_fin.ch[h] << 2 * s_fin.aid[h];
    g_level_entry_band = 0; /* (the credits' clock and Wet-Dry World's water: else as high as each one jumped into the last
                               painting or hole, one screen's clock faster than another's, x202) */
    {   /* (1.4.1, issue #77) no rabbits in the scene: each console's own fled from its player alone, about on one screen and
           still on the others' */
        dActor_c *m = 0;
        while ((m = dActor_c::find_with_actor_id(PROFILE_MIP, m)) != 0)
            m->mark_for_destruction();
    }
    coop_fin_born();
    coop_fin_files();
    coop_fin_scripts(1);
    if ((s_fin_melt = (struct CoopFinMelt *)::operator new[](COOP_FIN_MELTS * sizeof(struct CoopFinMelt))) != 0)
        MI_CpuClear8(s_fin_melt, COOP_FIN_MELTS * sizeof(struct CoopFinMelt));
    s_fin_sits = COOP_FIN_YOSHI_FILE(PLAYER_ANIM_OP_WAIT);
    COOP_FIN_YOSHI_FILE(PLAYER_ANIM_OP_WAIT) = COOP_FIN_YOSHI_FILE(PLAYER_ANIM_ED_WAIT);
    coop_fin_voices();
}
static void coop_fin_shift(u8 *d, int x) {
    x += d[0] | d[1] << 8;
    d[0] = (u8)x, d[1] = (u8)(x >> 8);
}
/* a player's line for hero h: his place no lower than the floor at once (COOP_FIN_FLOOR); a Yoshi has no cap; in the last
   view, turned as retail's one in that place, by what his file looks at */
static void coop_fin_line(u8 *d, int h, int kiss) {
    int y, c = s_fin.ch[h];
    d[1] = s_fin.slot[h];
    if (d[6] == COOP_FIN_ANIM && c == PLAYER_CHAR_YOSHI) {
        if (d[7] == COOP_FIN_A_CAP_OFF)
            d[7] = COOP_FIN_A_SHY;
        if (d[7] == COOP_FIN_A_KISS_WAIT)
            d[7] = COOP_FIN_A_STILL;
    }
    if (d[6] > COOP_FIN_WALK) /* (a place, a walk to one) */
        return;
    y = (s16)(d[11] | d[12] << 8);
    y = COOP_FIN_FLOOR(y);
    if ((s16)(d[9] | d[10] << 8) < y)
        d[9] = (u8)y, d[10] = (u8)(y >> 8);
    if (kiss && (h == COOP_FIN_LEAD || h == COOP_FIN_MIDDLE)) {
        int a = s_fin_own[s_fin.ch[COOP_FIN_LEAD]].aside;
        coop_fin_shift(d + 11, h == COOP_FIN_LEAD ? a : a * 9 / 4);
        if (h == COOP_FIN_LEAD)
            coop_fin_shift(d + 7, a * 2);
    }
    if (kiss)
        d[14] = (u8)(h == COOP_FIN_LEAD ? c == PLAYER_CHAR_YOSHI ? 0xc0 : 0x80
                                        : (h == COOP_FIN_SIDE ? 0xe0 : 0xc0) + (c <= PLAYER_CHAR_LUIGI ? 0x20 : 0));
}
/* a script of the game's, its players' lines to the heroes who have their parts (none where we play them all: ours);
   the fall's first frame's lines went by at the level's load (the staff roll's block would be made again); the kiss:
   none of it until its last view, then its camera and places (Peach's walk back and the poses: ours); the star let go
   seen from before the one who took it, wherever he stands; the first one called by his own name, written and said
   (coop_fin_clip), then each before his kiss, the first as the talk ends: she turns to him, not to Mario's part */
#define COOP_FIN_YOSHI 4 /* "Yoshi!" (0xc: the same, at the door) */
#define COOP_FIN_NAMES 5 /* (tools/add_coop_messages.py: "Mario!", "Luigi!", "Wario!") */
#define COOP_FIN_TO_YOU 15 /* the dialog's "...and it's all thanks to you!", "grâce à toi" in French */
#define COOP_FIN_THANKS 11 /* (tools/add_coop_messages.py: the same to them all, "grâce à vous") */
#define COOP_FIN_TO_ONE 21 /* (the same to one hero: "grazie al tuo aiuto") */
#define COOP_FIN_THANK_ALL 16 /* "Thank you all!" */
#define COOP_FIN_SPECIAL 17 /* "We have to do something special for you...", "Listen...", "Let's bake a delicious cake...": to one, */
#define COOP_FIN_ONE_BY  9  /* that much lower (the game's own lines for a Yoshi alone, never shown) */
#define COOP_FIN_NOBODY  140 /* the wake-up, to one hero: the brothers are there by that frame (retail's) */
#define COOP_FIN_SOONER  110
#define COOP_FIN_FOR_HEROES 20 /* "...for my heroes..." */
#define COOP_FIN_NAME(h) ((u8)(s_fin.ch[h] == PLAYER_CHAR_YOSHI ? COOP_FIN_YOSHI : COOP_FIN_NAMES + s_fin.ch[h]))
static void coop_fin_when(u8 *d, int first, int last) { /* a line's frames */
    d[2] = (u8)first, d[3] = (u8)(first >> 8), d[4] = (u8)last, d[5] = (u8)(last >> 8);
}
/* hero h's name from that frame of the script: its text's line, then her voice's */
static u8 *coop_fin_call(u8 *d, int h, int at) {
    int i;
    for (i = 0; i < 18; i++)
        d[i] = s_fin_called[i];
    coop_fin_when(d, at, at + COOP_FIN_CALLED);
    d[6] = COOP_FIN_NAME(h);
    coop_fin_when(d + 8, at, at);
    return d + (s_fin.named ? 18 : 8);
}
static void coop_fin_copy(const u8 *s) {
    u8 *d = s_fin_buf + COOP_FIN_LINE;
    int fall = s == s_cutscene_ending_mario_fall, close = s == s_cutscene_ending_mario_land_closeup, kiss = s == s_cutscene_ending_kiss;
    int talk = s == s_cutscene_ending_dialog, cake = s == s_cutscene_ending_cake_for_mario, wake = s == s_cutscene_ending_peach_wakeup;
    int one = s_fin.n == 1;
    int ours = fall || close || s == s_cutscene_ending_mario_land || s == s_cutscene_ending_mario_land_hold, i, h;
    if (wake || cake)
        coop_fin_clip(0, cake);
    if (talk) {
        coop_fin_clip(0, COOP_FIN_BEFORE);
        d = coop_fin_call(d, 0, COOP_FIN_CALL_1);
    }
    for (h = 1; kiss && !s_fin.all && h < s_fin.n; h++)
        d = coop_fin_call(d, h, COOP_FIN_FIRST + (h - 1) * COOP_FIN_CYCLE + COOP_FIN_CALL);
    if (!kiss || s_fin.all)
        for (; *s != 0; s += *s) {
            int type = s[1], player = type <= COOP_FIN_PLAYERS;
            h = (type + (s_fin.n > 1 || cake)) & 3;
            if (fall && (s[4] | s[5]) == 0)
                continue;
            if (!player && s_fin.state == COOP_FIN_S_BYE)
                continue;
            if (kiss && (s[2] < COOP_FIN_ALL || (type == COOP_FIN_PEACH && !one) || (player && s[6] != COOP_FIN_POSE)))
                continue;
            if (player ? ours || h >= s_fin.n : type == COOP_FIN_CAMERA && s[6] == COOP_FIN_CAM_BEHIND)
                continue;
            for (i = 0; i < *s; i++)
                d[i] = s[i];
            if (player)
                coop_fin_line(d, h, kiss);
            if (close && type == COOP_FIN_CAMERA) {
                i = s_fin_land[s_fin.take] - COOP_FIN_LAND_X;
                coop_fin_shift(d + 7, i);
                coop_fin_shift(d + 13, i);
            }
            if (type == COOP_FIN_MESSAGE && (s[6] == COOP_FIN_YOSHI || s[6] == 0xc))
                d[6] = COOP_FIN_NAME(0);
            if (type == COOP_FIN_MESSAGE && s[6] == COOP_FIN_TO_YOU)
                d[6] = one ? COOP_FIN_TO_ONE : COOP_FIN_THANKS;
            if (one) {
                for (i = 2; wake && i <= 4; i += 2) { /* (nobody runs in: she wakes that much earlier) */
                    int f = s[i] | s[i + 1] << 8;
                    if (f >= COOP_FIN_NOBODY && f != 0xffff)
                        d[i] = (u8)(f - COOP_FIN_SOONER), d[i + 1] = (u8)((f - COOP_FIN_SOONER) >> 8);
                }
                if ((type == COOP_FIN_MESSAGE && s[6] == COOP_FIN_THANK_ALL) || (type == COOP_FIN_SOUND && s[7] == 1 && s[6] == 0x0c) ||
                    (type == COOP_FIN_PEACH && s[6] == COOP_FIN_PEACH_ANIM && s[7] == COOP_FIN_P_NOTICE))
                    continue;
                if (type == COOP_FIN_MESSAGE && s[6] >= COOP_FIN_SPECIAL && s[6] <= COOP_FIN_FOR_HEROES)
                    d[6] = s[6] == COOP_FIN_FOR_HEROES ? COOP_FIN_NAME(0) : (u8)(s[6] - COOP_FIN_ONE_BY);
                if (type == COOP_FIN_SOUND && s[7] == 1 && s[6] == 0x11)
                    d[6] = 0x12; /* (his name, as at the door) */
            }
            if (type == COOP_FIN_SOUND && !s_fin.named && s_fin.ch[0] != PLAYER_CHAR_YOSHI && s[7] == 1 && (d[6] == 0x06 || d[6] == 0x12))
                continue; /* (no room for her voice: the name is only written) */
            if (talk && type == COOP_FIN_PEACH && s[7] == COOP_FIN_P_STEP_UP && !one) {
                coop_fin_when(d, COOP_FIN_CALL_1, COOP_FIN_CALL_1);
                d[7] = COOP_FIN_P_NOTICE;
            }
            d += *s;
        }
    *d = 0;
}

/* The credits' last scene, the farewell: Peach and four heroes wave before the castle. Theirs again, by the ending's rule:
   each in the place of his part (player 1 in Yoshi's, by her side, then Mario's, Luigi's, Wario's), himself, in his colour,
   the same on every console. A part nobody has keeps one of the game's characters not there yet, its own if it can. The
   players' lines are all on the scene's first frame, gone by for the game's own at the level's load: again, from a copy, for
   them; then the game's script goes on (its end gives the sounds back: CutsceneScript::wrap_up) */
static void coop_fin_bye(int fin) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    int h, c, k, left = 15;
    coop_fin_list(fin & 15, fin >> 4 & 3);
    for (h = 0; h < s_fin.n; h++) {
        s_fin.ch[h] = s_fin.slot[h] = (u8)(rt->finCh >> 2 * s_fin.aid[h] & 3);
        left &= ~(1 << s_fin.ch[h]);
    }
    for (; h < COOP_MAX_PLAYERS; h++)
        s_fin.id[h] = 0;
    for (k = 0; k < 2; k++)
        for (h = s_fin.n; h < COOP_MAX_PLAYERS; h++) {
            c = (h + COOP_FIN_PLAYERS) & 3; /* (COOP_FIN_PART's, back) */
            if (s_fin.id[h] != 0 || (k == 0 && !(left >> c & 1)))
                continue;
            for (; !(left >> c & 1); c = (c + 1) & 3)
                ;
            left &= ~(1 << c);
            s_fin.ch[h] = (u8)c;
            s_fin.aid[h] = 0; /* (a Yoshi's colour: the game's green) */
            s_fin.id[h] = 0xffffffff;
        }
    s_fin.n = COOP_MAX_PLAYERS;
    coop_fin_born();
    coop_fin_copy(s_cutscene_end_waving);
}

/* our place in the scene, for the others: in our packets' record, where only a session writes (none runs here), its
   epoch and last, with its 'L' (coop_blob_step writes it each frame) one word, read in one go (the wireless interrupt
   writes the others' records): the script we are in, past every level's number (a session's left there), 1 for the fall,
   one more for each after it and for the last view (12, the kiss's end), then its frame + 1, or 0 while we wait there, the
   aid of the one who took the star, and all of theirs (coop_fin_see) */
#define COOP_FIN_TOLD(step, f) ('L' | (0xf0 + (step)) << 8 | (f) << 16)
#define COOP_FIN_TOLD_FRAME(w) ((int)((w) >> 16 & 0x3ff))
static void coop_fin_tell(void) {
    if (coop_is_active()) /* (else the link is gone: nobody waits for anybody any more) */
        *(u32 *)(void *)coop_send_enemies() =
            COOP_FIN_TOLD(s_fin.step, s_fin.wait != 0 ? 0 : g_kuppa_script_frame + 1) | s_fin.aid[s_fin.take] << 26 | s_fin.mask << 28;
}
/* aid a's, as he told it (two consoles: the other's) */
static u32 coop_fin_told(int a) {
    return *(const u32 *)(coop_four() ? (const void *)coop_recv_4_link_step(a) : (const void *)coop_recv_enemies());
}
/* such a script's first frame: 1, this frame again, the others are not all there yet (max frames at most; s_fin.wait is
   that frame's count, coop_fin_frame); one of them left it already: from where he is now (s_fin.late) */
static int coop_fin_hold(int max) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    int h, all = 1, late = 0;
    for (h = 0; h < s_fin.n && coop_is_active(); h++) {
        int a = s_fin.aid[h], f;
        u32 w = coop_fin_told(a);
        if (a == s_fin.me || !(rt->connectedMask >> a & 1))
            continue;
        if ((u16)w < COOP_FIN_TOLD(s_fin.step, 0))
            all = 0;
        else if ((f = (u16)w > COOP_FIN_TOLD(s_fin.step, 0) ? COOP_FIN_LATE : COOP_FIN_TOLD_FRAME(w)) != 0 && f - 1 + COOP_FIN_LAG > late)
            late = f - 1 + COOP_FIN_LAG;
    }
    s_fin.late = (u8)(late > COOP_FIN_LATE ? COOP_FIN_LATE : late);
    if (all || late != 0 || s_fin.wait > max) {
        s_fin.wait = 0;
        return 0;
    }
    s_fin.wait++;
    return 1;
}
/* the one who throws his cap: a Luigi, a Wario too in Mario's part, Mario's file with his own cap (the game's own script
   does it all for a Mario: coop_fin_keep, for them) */
static void coop_fin_toss(int h) {
    daPly_c *p = coop_fin_who(h);
    if (p == 0)
        return;
    if (s_fin.ch[h] != PLAYER_CHAR_MARIO && !s_fin.toss) {
        s_fin.toss = 1;
        coop_fin_swap(0);
    }
    p->m_has_no_cap = 1;
    coop_fin_do(h, COOP_FIN_ANIM, COOP_FIN_A_TOSS);
}
/* each frame, for each: a Yoshi in his own player's colours (render adds our aid's to a script's player: coop_b1_cake_yoshi);
   his cap on his head, but where he holds it; and what daPly_c::update_anim_script does for a Mario alone */
static void coop_fin_keep(void) {
    int h;
    for (h = 0; h < s_fin.n; h++) {
        daPly_c *p = coop_fin_who(h);
        dExtAnm2Model_c *m;
        int a, step, f;
        if (p == 0)
            continue;
        if (s_fin.ch[h] == PLAYER_CHAR_YOSHI && s_fin.id[h] != 0)
            p->m_vs_yoshi_material_param =
                g_players[0]->m_vs_yoshi_material_param + (s_fin.aid[h] - s_fin.me) * COOP_B1_YOSHI_STEP;
        a = p->m_anim_script_id;
        step = p->m_anim_script_step;
        m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & 7, 0)];
        f = m == 0 ? 0 : m->curr_frame >> 12; /* (none yet: just born) */
        if (a == COOP_FIN_A_KISS_WAIT)
            p->m_has_no_cap = 1;
        else if (a != COOP_FIN_A_CAP_OFF && a != COOP_FIN_A_TOSS)
            p->m_has_no_cap = 0;
        if (a == COOP_FIN_A_NOD && (step == 3 || (step == 2 && f >= 30))) /* (the star's light in his hand) */
            p->m_particle1 = ParticleFx::EffectSystem::New(p->m_particle1, PTCL_ED_PUTUP_WAIT, p->m_pos.x,
                                                           p->m_pos.y + FX32_CONST(75), p->m_pos.z, 0, 0);
        if (a == COOP_FIN_A_TOSS && !s_fin.all && f >= COOP_FIN_HUSH) /* (his cry is the last view's: not behind Peach, on
                                                                         the next one's kiss) */
            m->curr_frame = COOP_FIN_HUSH << 12;
        if (a == COOP_FIN_A_TOSS && s_fin.toss) {
            if (f == COOP_FIN_CRY)
                ParticleFx::EffectSystem::new_simple(PTCL_ED_KISS_THROW, p->m_pos.x, p->m_pos.y + FX32_CONST(80), p->m_pos.z);
            if (f == 93)
                p->m_has_no_cap = 0;
        }
    }
}

/* a Yoshi seen from his own height or lower, where retail has another (the star let go, the last view but in Yoshi's part): his
   nose before his eyes; his head bowed there, whatever his file lifts it by. In Mario's part he also comes up from under
   the last view (COOP_FIN_RISE) */
#define COOP_FIN_BOWED   0x4e39 /* his head's own angle then (his neck's bone: 85 degrees at rest, 110 here), */
#define COOP_FIN_BOWED_BY 0x1200 /* or that much, a nod still seen */
static void coop_fin_face(const u8 *s, int frame) {
    int on = s == s_cutscene_ending_start_music || (s == s_cutscene_ending_mario_land_closeup && frame >= COOP_FIN_CLOSE - 10) ||
             (s == s_cutscene_ending_stars_free_peach && frame < 3), h, by;
    for (h = 0; h < s_fin.n; h++) {
        daPly_c *p = coop_fin_who(h);
        if (p == 0 || s_fin.ch[h] != PLAYER_CHAR_YOSHI ||
            !(s_fin.all ? (h == COOP_FIN_LEAD ? frame >= COOP_FIN_ALL + 26 /* (turned to us) */ : h != COOP_FIN_SIDE)
                        : on && h == s_fin.take)) {
            s_fin.tilt[h] = 0;
            continue;
        }
        by = COOP_FIN_BOWED - (s16)(p->m_head_bone_rot[2] - s_fin.tilt[h]); /* (his last frame's, less ours) */
        approach_linear2(s_fin.tilt[h], (s16)(by < COOP_FIN_BOWED_BY ? COOP_FIN_BOWED_BY : by), 0x300);
        p->m_head_rot[0] = p->m_head_rot[1] = 0;
        p->m_head_rot[2] = s_fin.tilt[h];
        p->m_head_rot_mode = 1; /* (added to his file's, that frame: daPly_c::update_bone_rotations) */
    }
}

/* ---- the fall: every hero from the sky, the one who took the star first, then the others, to the row before the bridge ---- */
#define COOP_FIN_SKY   8000 /* (retail's height) */
#define COOP_FIN_APART 192
#define COOP_FIN_MEET  120  /* the others waited for in the sky (the screen still dark: a taker's flight ends up to 2 s
                               after the others', coop_b1_end) */
#define COOP_FIN_STOOD 47   /* (the landing script's frame) the first one, down for 17 frames, stands (retail's) */
static int coop_fin_turn_of(int h) { return h == s_fin.take ? 0 : h < s_fin.take ? h + 1 : h; }
static void coop_fin_fall(int frame, int land) {
    daPly_c *p;
    int h;
    for (h = 0; h < s_fin.n && frame == 0 && !land; h++) {
        coop_fin_put(coop_fin_who(h), s_fin_land[h], COOP_FIN_SKY + coop_fin_turn_of(h) * COOP_FIN_APART, 2000, 0x8000);
        coop_fin_do(h, COOP_FIN_FLAGS, 0);
    }
    if (frame == 0 && !land && !coop_fin_hold(COOP_FIN_MEET))
        g_kuppa_script_frame = s_fin.late; /* (others already fall: at their height at once) */
    for (h = 0; h < s_fin.n; h++) {
        if ((p = coop_fin_who(h)) == 0)
            continue;
        if (land && frame == COOP_FIN_STOOD + coop_fin_turn_of(h) * (COOP_FIN_APART / COOP_FIN_FALL))
            coop_fin_do(h, COOP_FIN_ANIM, COOP_FIN_A_WAIT);
        else
            coop_fin_do(h, COOP_FIN_WINGS, 0);
        if (frame == 0 && !land)
            p->m_pos.y -= s_fin.late * FX32_CONST(COOP_FIN_FALL);
    }
    if ((p = coop_fin_who(s_fin.take)) != 0 && !land) {
        s32 d = p->m_pos.y - g_camera->pos.y, v = FX_MUL(d < 0 ? -d : d, 0x199); /* (set_look_at_behind_script_player) */
        if (d > -FX32_CONST(768)) {
            g_camera->lookAt.x = p->m_pos.x;
            g_camera->lookAt.y = p->m_pos.y + FX32_CONST(80);
            g_camera->lookAt.z = p->m_pos.z + (v < FX32_CONST(100) ? FX32_CONST(100) : v);
        }
    }
}
/* the star let go by the one who took it: he looks for the others, nods and holds it up; they turn to him, then look up at it
   (retail's: to his left, where one is; its Wario does not turn to Mario). To his right (nobody on the other side), he is
   back from there with no file of its own: at the close view's first frame */
#define COOP_FIN_HOLD_TURN 10
static void coop_fin_give(int frame, int close) {
    int t = s_fin.take, right = t == COOP_FIN_RIGHT || (t == COOP_FIN_SIDE && s_fin.n == COOP_FIN_RIGHT), h, a;
    for (h = 0; h < s_fin.n; h++) {
        a = 0;
        if (h == t) {
            if (frame == (close && right ? COOP_FIN_CLOSE : 0))
                a = close ? COOP_FIN_A_NOD : right ? COOP_FIN_A_RIGHT : COOP_FIN_A_LEFT;
        } else if (close) {
            if (frame == COOP_FIN_CLOSE)
                a = COOP_FIN_A_LOOK_UP;
        } else if (frame == COOP_FIN_HOLD_TURN && (h != COOP_FIN_MIDDLE || t != COOP_FIN_LEAD))
            a = s_fin_land[h] < s_fin_land[t] ? COOP_FIN_A_RIGHT : COOP_FIN_A_LEFT;
        if (a == 0)
            continue;
        coop_fin_do(h, COOP_FIN_ANIM, a);
        if (a == COOP_FIN_A_NOD && right && coop_fin_who(h) != 0)
            coop_fin_who(h)->m_anim_script_step = 1;
    }
}

/* ---- the kiss ---- */
/* a hero's place in the row; Peach's height before him */
static int coop_fin_x(int h) { return ((s_fin.n > 3) - h) * COOP_FIN_STEP; }
static int coop_fin_z(int h) { return COOP_FIN_ROW_Z + h * COOP_FIN_STEP; }
static int coop_fin_y(int h) {
    int z = coop_fin_z(h), y = COOP_FIN_FLOOR(z) + COOP_FIN_PEACH_Y;
    z = COOP_FIN_FLOOR(z - COOP_FIN_PEACH_Z);
    return y > z ? y : z;
}
static s32 coop_fin_ease(int a, int b) { /* a of b, eased at both ends (fx12) */
    s32 u = a <= 0 ? 0 : a >= b ? FX32_ONE : (a << 12) / b;
    return FX_MUL(FX_MUL(u, u), 3 * FX32_ONE - 2 * u);
}
static s32 coop_fin_pace(int a, int b) { /* a of b, at an even pace but for its first and last frames */
    int r = COOP_FIN_TURN;
    a = a < r ? a * a : a > b ? 2 * r * (b - r) : a > b - r ? 2 * r * (b - r) - (b - a) * (b - a) : r * (2 * a - r);
    return (a << 12) / (2 * r * (b - r));
}
static void coop_fin_turn(dActor_c *a, int from, int to, s32 e) {
    if (a != 0)
        a->m_angle.y = a->m_prev_angle.y = (s16)(from + FX_MUL(e, (s16)(to - from)));
}
static void coop_fin_peach(int anim) {
    u8 c[8];
    c[1] = COOP_FIN_PEACH;
    c[6] = COOP_FIN_PEACH_ANIM;
    c[7] = (u8)anim;
    CutsceneScript::run_demo_command(c, 0, 0);
}
/* Peach before hero h, his kiss from its first frame */
static void coop_fin_kissed(dActor_c *peach, int h) {
    coop_fin_put(peach, coop_fin_x(h), coop_fin_y(h), coop_fin_z(h) - COOP_FIN_PEACH_Z, 0);
    coop_fin_peach(COOP_FIN_P_KISS);
}
static void coop_fin_steps(dActor_c *peach, const s16 *w, int go, int n) {
    s32 s = coop_fin_pace(go, n), b = FX_MUL(FX_MUL(s, FX32_ONE - s), w[6]);
    if (go == 0)
        coop_fin_peach(COOP_FIN_P_WALK);
    coop_fin_put(peach, w[0], w[1], w[2], 0);
    if (peach == 0)
        return;
    peach->m_pos.x += w[3] * (s + b);
    peach->m_pos.y += w[4] * s;
    peach->m_pos.z += w[5] * (s - b);
    coop_fin_turn(peach, FX_MUL(coop_fin_ease(go + w[10], 12), w[7] + FX_MUL(s, w[8])), w[9], coop_fin_ease(go - (n - 8), 8 + w[10]));
}
static void coop_fin_camera(int from, s32 u) { /* (u: 0 to 5, fx12) */
    int e, k;
    for (e = 0; e < 6; e += 3) {
        FxVec3 v[4];
        for (k = 0; k < 4; k++) {
            int i = (u >> 12) + k - 2, h;
            const s16 *q;
            i = i < 0 ? 0 : i > 3 ? 3 : i; /* (its two ends three times: at rest there) */
            h = from + (i == 3);
            q = s_fin_cam[i == 0 || i == 3 ? s_fin.ch[h] == PLAYER_CHAR_YOSHI : i + 1] + e;
            v[k].x = (q[0] + coop_fin_x(h)) << 12;
            v[k].y = (q[1] + coop_fin_y(h)) << 12;
            v[k].z = (q[2] + coop_fin_z(h)) << 12;
            if (i == 1 && coop_fin_x(h) < -200)
                (e == 0 ? v[k].x : v[k].y) += e == 0 ? FX32_CONST(COOP_FIN_NEARER) : -FX32_CONST(COOP_FIN_LOWER);
        }
        evaluate_cubic_spline(e ? &g_camera->lookAt : &g_camera->pos, u & (FX32_ONE - 1), &v[0], &v[1], &v[2], &v[3]);
    }
}
#define COOP_FIN_WIDE(fov) ((fov) * 5 / 4)
static void coop_fin_fov(int wide, int step) {
    approach_linear2(g_camera->m_fov_angle, (s16)(wide ? COOP_FIN_WIDE(s_fin.fov) : s_fin.fov), (s16)step);
}
/* Mario's part, whoever has it (a Yoshi: no cap): his cap is in his hand from the talk until he throws it in the last view,
   as he is kissed too; every other hero's is on his head from the first view to the last */
static int coop_fin_bare(int h) { return h == COOP_FIN_LEAD && s_fin.ch[h] != PLAYER_CHAR_YOSHI; }
/* just kissed: that one is about to throw it (retail's), each other his own file as he looks at Mario kissed (a Mario: Luigi's) */
static void coop_fin_react(int h) {
    if (coop_fin_bare(h))
        coop_fin_toss(h);
    else
        coop_fin_do(h, COOP_FIN_ANIM, s_fin.ch[h] == PLAYER_CHAR_YOSHI   ? COOP_FIN_A_SHY
                                      : s_fin.ch[h] == PLAYER_CHAR_MARIO ? COOP_FIN_A_AMAZED
                                                                         : COOP_FIN_A_KISS_POSE);
}
/* retail's last view, everyone around Peach (its script's end: its camera draws back from the close view, put here where
   retail has the one kissed): each in his part's place there, Mario's part throwing his cap (since _POSED frames, unseen
   but for the last one kissed), a Yoshi's there as with a star, the others looking at him */
static void coop_fin_everyone(void) {
    const s16 *q = s_fin_cam[s_fin.ch[s_fin.n - 1] == PLAYER_CHAR_YOSHI];
    int h, c, y = coop_fin_y(0);
    for (h = 0; h < s_fin.n; h++) {
        c = s_fin.ch[h];
        if (coop_fin_bare(h))
            continue;
        coop_fin_do(h, COOP_FIN_ANIM, h == COOP_FIN_LEAD ? COOP_FIN_A_VICTORY : c == PLAYER_CHAR_MARIO ? COOP_FIN_A_AMAZED : COOP_FIN_A_KISS_POSE);
    }
    g_camera->pos.x = q[0] << 12;
    g_camera->pos.y = (q[1] + y) << 12;
    g_camera->pos.z = (q[2] + COOP_FIN_ROW_Z) << 12;
    g_camera->lookAt.x = q[3] << 12;
    g_camera->lookAt.y = (q[4] + y) << 12;
    g_camera->lookAt.z = (q[5] + COOP_FIN_ROW_Z) << 12;
    s_fin.all = 1;
    s_fin.step++;
    g_kuppa_script_frame = COOP_FIN_ALL;
    coop_fin_copy(s_cutscene_ending_kiss);
}
/* Peach in the row, each frame: her kiss, then round him to the next one's */
static void coop_fin_her(dActor_c *peach, int f) {
    int last = s_fin.n - 1, k = f < COOP_FIN_FIRST ? 0 : (f - COOP_FIN_FIRST) / COOP_FIN_CYCLE, t;
    k = k > last ? last : k;
    t = f - COOP_FIN_FIRST - k * COOP_FIN_CYCLE;
    if (f == 0)
        coop_fin_kissed(peach, 0);
    if (peach != 0 && (f == COOP_FIN_BACK || (k + 1 < last && t == COOP_FIN_LEAVE + COOP_FIN_GO + COOP_FIN_BACK)))
        ((daDemo_c *)peach)->m_anm_model->speed =
            (COOP_FIN_BACK_TO - COOP_FIN_BACK) * FX32_ONE /
            ((f == COOP_FIN_BACK ? COOP_FIN_FIRST + COOP_FIN_LEAVE : COOP_FIN_CYCLE - COOP_FIN_GO) - COOP_FIN_BACK);
    if (k < last && t >= COOP_FIN_LEAVE && t <= COOP_FIN_LEAVE + COOP_FIN_GO) {
        s16 *w = s_fin_walk[0];
        w[0] = coop_fin_x(k);
        w[1] = coop_fin_y(k);
        w[2] = coop_fin_z(k) + COOP_FIN_BACK_AHEAD - COOP_FIN_PEACH_Z;
        w[4] = coop_fin_y(k + 1) - w[1];
        coop_fin_steps(peach, w, t - COOP_FIN_LEAVE, COOP_FIN_GO);
        if (t == COOP_FIN_LEAVE + COOP_FIN_GO)
            coop_fin_kissed(peach, k + 1);
    }
}
/* (then, in the last view, back to her place) */
static void coop_fin_home(dActor_c *peach, int f) {
    coop_fin_steps(peach, s_fin_walk[1], f, COOP_FIN_HOME);
    if (f == COOP_FIN_HOME)
        coop_fin_peach(COOP_FIN_P_WAIT);
}
static void coop_fin_kiss(int f) {
    dActor_c *peach = CutsceneScript::find_demo_actor(COOP_FIN_PEACH);
    int last = s_fin.n - 1, k, t, h, yoshi, turn;
    daPly_c *p;
    if (f == 0) {
        for (h = 0; h <= last; h++) {
            coop_fin_stand(h, coop_fin_x(h), coop_fin_z(h), 0x8000);
            if ((p = coop_fin_who(h)) != 0)
                p->m_pos.z += s_fin_own[s_fin.ch[h]].z << 10;
            if (s_fin.wait != 1) /* (the first of the frames held) */
                continue;
            coop_fin_do(h, COOP_FIN_ANIM, COOP_FIN_A_WAIT); /* (standing: st_wait) */
            coop_fin_do(h, COOP_FIN_ANIM, coop_fin_bare(h) ? COOP_FIN_A_KISS_WAIT : COOP_FIN_A_STILL);
        }
        coop_fin_hold(COOP_FIN_BEAT); /* (until all are there: her kiss's first frame again) */
        g_kuppa_script_frame = s_fin.late;
        if (s_fin.fov == 0)
            s_fin.fov = g_camera->m_fov_angle;
        coop_fin_fov(s_fin.ch[0] == PLAYER_CHAR_YOSHI, 0x4000);
    }
    coop_fin_her(peach, f);
    for (h = 0; h <= last; h++)
        if ((p = coop_fin_who(h)) != 0 && peach != 0)
        { /* the tip of his nose at her lips' height while she kisses him: his body drawn that much lower or higher, his feet
             out of the view (t: since the camera left him) */
            t = f - COOP_FIN_FIRST - h * COOP_FIN_CYCLE;
            p->m_model_offset_y = FX_MUL(coop_fin_ease(h == 0 ? COOP_FIN_BOW : t + COOP_FIN_CYCLE - (COOP_FIN_LEAVE + COOP_FIN_GO), COOP_FIN_BOW) -
                                             coop_fin_ease(t + COOP_FIN_BOW, COOP_FIN_BOW),
                                         peach->m_pos.y - (s_fin_own[s_fin.ch[h]].y << 10) - p->m_pos.y);
        }
    /* hero k, just kissed (t: since the camera left him) */
    k = f < COOP_FIN_FIRST ? 0 : (f - COOP_FIN_FIRST) / COOP_FIN_CYCLE;
    k = k > last ? last : k;
    t = f - COOP_FIN_FIRST - k * COOP_FIN_CYCLE;
    yoshi = s_fin.ch[k] == PLAYER_CHAR_YOSHI;
    coop_fin_camera(k, k == last           ? FX_MUL(coop_fin_ease(t, COOP_FIN_BACK_UP), 2 * FX32_ONE - 1)
                       : t < COOP_FIN_CAM ? (t < 0 ? 0 : t) * (5 * FX32_ONE - 1) / COOP_FIN_CAM
                                          : 5 * FX32_ONE - 1);
    coop_fin_fov(t < 20 ? yoshi : k < last && s_fin.ch[k + 1] == PLAYER_CHAR_YOSHI, 0x20);
    if (t == 0 && k < last)
        coop_fin_clip(k + 1, COOP_FIN_BEFORE);
    h = COOP_FIN_LEAVE + yoshi * COOP_FIN_HOP;
    if (t == h)
        coop_fin_say(k, s_fin.ch[k] == PLAYER_CHAR_MARIO ? COOP_FIN_V_YES_MARIO : COOP_FIN_V_YES);
    if (k < last || !coop_fin_bare(k)) { /* (Mario's part the last kissed: his cap's throw, below) */
        if (t == COOP_FIN_LEAVE) /* (a Yoshi's hop: once shy, _HOP later) */
            coop_fin_react(k);
        turn = s_fin_own[coop_fin_bare(k) ? PLAYER_CHAR_MARIO : s_fin.ch[k] == PLAYER_CHAR_MARIO ? PLAYER_CHAR_LUIGI : s_fin.ch[k]].turn; /* (his file's) */
        if (t >= h && t <= h + COOP_FIN_TURN) /* (from her) */
            coop_fin_turn(coop_fin_who(k), 0x8000, turn, coop_fin_ease(t - h, COOP_FIN_TURN));
    }
    if (k < last && t >= COOP_FIN_HIDE && t < COOP_FIN_OUT && (p = coop_fin_who(k)) != 0)
        p->m_pos.z = (coop_fin_z(k) << 12) + (s_fin_own[s_fin.ch[k]].z << 10) -
                     (s_fin.ch[k + 1] == PLAYER_CHAR_YOSHI ? COOP_FIN_BEHIND_WIDER : COOP_FIN_BEHIND_HER) *
                         coop_fin_ease(t - COOP_FIN_HIDE, COOP_FIN_OUT - COOP_FIN_HIDE);
    if (k < last && t == COOP_FIN_OUT) { /* (by the castle's door) */
        coop_fin_do(k, COOP_FIN_ANIM, COOP_FIN_A_WAIT);
        coop_fin_stand(k, k * 80 - 80, 430, 0);
    }
    h = COOP_FIN_FIRST + last * COOP_FIN_CYCLE + COOP_FIN_END;
    if (f == h - COOP_FIN_POSED && coop_fin_bare(COOP_FIN_LEAD))
        coop_fin_toss(COOP_FIN_LEAD);
    if (f == h)
        coop_fin_everyone();
}

#pragma section coop_ov089 end
#pragma section coop_lv01 begin
/* ---- no pose gone in one frame. A player's model goes from one file to the next at once, and his ending's files do not all
   join (the game blends its enemies' and its menus' poses: ModelParts::blend_bones). Here, within a view, what a new
   file changes in his joints, with what his place and his turn change then (some files have the body a step ahead, or
   turned), is given back, then goes in _MELT frames. A view's first frames are as the game has them ---- */
static int coop_fin_far(const s32 *a, const s32 *b) {
    return (coop_fin_abs(a[0] - b[0]) + coop_fin_abs(a[1] - b[1]) + coop_fin_abs(a[2] - b[2])) >> 12;
}
/* hero k's model, or Peach's (n: its joints; file: its animation's, 0 no blend into it), its joints' angles just put for this
   frame: 1, some changed here */
static int coop_fin_melt(int k, dActor_c *a, dExtAnmModel_c *m, int n, u32 file, int join) {
    struct CoopFinMelt *b = &s_fin_melt[k];
    ModelJoint *j = m->data.bones;
    s32 *pos = &a->m_pos.x, *root = &j[1].trans_x, d[3], e;
    int i, c, left;
    if (coop_fin_far(&s_fin.eye.x, &g_camera->pos.x) > 60)
        s_fin.cut = 3;
    if (file != b->file) {
        b->left = b->file != 0 && join && coop_fin_far(b->pos, pos) < 100 && coop_fin_abs((s16)(b->ang - a->m_angle.y)) < 0x2000
                      ? COOP_FIN_MELT
                      : 0;
        b->file = file;
        b->was[0][1] += b->ang - a->m_angle.y;
        for (c = 0; c < 3; c++) {
            b->at[c] = b->pos[c] - pos[c];
            b->in[c] = b->root[c] - root[c];
        }
        for (i = 0; i < n; i++) {
            s16 *r = (s16 *)&j[i].rot_x, *w = b->was[i], *t = b->turn[i], o[3]; /* (o: the same turn, by its other three angles) */
            int x = 0;
            for (c = 0; c < 3; c++) {
                t[c] = (s16)(w[c] - r[c]);
                o[c] = (s16)((c == 1 ? -w[c] : w[c]) + 0x8000 - r[c]);
                x += coop_fin_abs(t[c]) - coop_fin_abs(o[c]);
            }
            for (c = 0; c < 3 && x > 0; c++)
                t[c] = o[c];
        }
    }
    left = s_fin.cut != 0 ? 0 : b->left;
    b->left = left - (left != 0);
    e = coop_fin_ease(b->left, COOP_FIN_MELT);
    for (c = 0; c < 3; c++) {
        d[c] = FX_MUL(b->at[c], e);
        b->pos[c] = pos[c] + d[c];
        d[c] >>= 3; /* (a model is drawn eight times its file's size) */
        b->root[c] = root[c] += FX_MUL(b->in[c], e);
    }
    vec3_rotate_y_and_translate((FxVec3 *)&j[0].trans_x, (FxVec3 *)&j[0].trans_x, -a->m_angle.y, (FxVec3 *)d);
    for (i = 0; i < n; i++)
        for (c = 0; c < 3; c++)
            b->was[i][c] = (&j[i].rot_x)[c] += FX_MUL(b->turn[i][c], e);
    b->ang = a->m_angle.y;
    return left;
}
/* a hero just before he is drawn (his cap in his hand is an actor, by its own file: these join as they are) */
static int coop_fin_drawn(daPly_c *p) {
    int h, r = ((int (*)(daPly_c *))((void **)s_fin_vt[0])[COOP_FIN_VT_BEFORE])(p);
    dExtAnm2Model_c *m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & 7, 0)];
    for (h = 0; h < s_fin.n && coop_fin_who(h) != p; h++)
        ;
    if (h == s_fin.n || !coop_fin_melt(h, p, m, COOP_FIN_BODY, p->m_char_file_base + 1, p->m_cap_actor == 0))
        return r;
    m->data.update_verts_using_bones();
    if (s_fin.ch[h] == PLAYER_CHAR_YOSHI) /* (his head is a model of its own) */
        p->m_models.m_head_models[PLAYER_CHAR_YOSHI]->pose_from_root(m->data.transforms[COOP_FIN_BODY - 1]);
    return r;
}
static void coop_fin_peach_verts(dExtAnmModel_c *m) {
    m->update_bones_only();
    coop_fin_melt(COOP_MAX_PLAYERS, CutsceneScript::find_demo_actor(COOP_FIN_PEACH), m, COOP_FIN_BONES, (u32)m->file, 1);
    m->data.update_verts_using_bones();
}
/* an object's vtable: ours, a copy of its own but for one slot (fn), or its own again (fn 0) */
static void coop_fin_vtable(void *of, void **vt, int n, int slot, void *fn) {
    void ***v = (void ***)of;
    int i;
    if (fn == 0 && *v == vt + 1)
        *v = (void **)vt[0];
    if (fn == 0 || *v == vt + 1)
        return;
    vt[0] = (void *)*v;
    for (i = 0; i < n; i++)
        vt[1 + i] = (*v)[i];
    vt[1 + slot] = fn;
    *v = vt + 1;
}
static void coop_fin_blend(int on) {
    dActor_c *peach = CutsceneScript::find_demo_actor(COOP_FIN_PEACH);
    int h;
    if (s_fin_melt == 0) /* (no room) */
        return;
    for (h = 0; h < s_fin.n; h++)
        if (coop_fin_who(h) != 0)
            coop_fin_vtable(coop_fin_who(h), s_fin_vt, COOP_FIN_VT, COOP_FIN_VT_BEFORE, on ? (void *)&coop_fin_drawn : 0);
    if (peach != 0 && ((daDemo_c *)peach)->m_anm_model != 0)
        coop_fin_vtable(((daDemo_c *)peach)->m_anm_model, s_fin_vt_peach, COOP_FIN_VT_MODEL, COOP_FIN_VT_VERTS,
                        on ? (void *)&coop_fin_peach_verts : 0);
    if (!on) {
        ::operator delete[](s_fin_melt);
        s_fin_melt = 0;
    }
}

/* ---- the castle grounds' other players: one who was not in the arena has no ending, and sees it from where he stands: Peach,
   the star and their light, from the same lines, at the frame the heroes tell (coop_fin_tell), wherever it is as he comes.
   No camera, text, sound or music of it here, and nothing of his is touched. (The heroes: the bodies of their own blocks,
   w_g7a_fin.inc. In the level's overlay, OV089 full with the two of them) ---- */
#define COOP_FIN_IN    599 /* (the cake's frame: she is in the castle) */
#define COOP_FIN_ROOM  0x20000 /* her files' in the actors' heap (109 KB), and a little more */
#define COOP_FIN_LIT   28  /* the star's light in his hand, from that frame of start_music until he walks to her */
#define COOP_FIN_LAND_Z 2000 /* (where they land; the ground there) */
#define COOP_FIN_LAND_Y 790
#define COOP_FIN_DOWN  30  /* (the landing script's frame) the first one lands */
/* where hero h lands */
static s32 coop_fin_landed(int h) { return s_fin_land[h] << 12; }
/* what the heroes' own bodies do not make here: the dust they land in, the sparkles of the cap thrown in the last view (a
   Yoshi there has none) */
static void coop_fin_sparks(int step, int f) {
    int h;
    for (h = 0; h < s_fin.n && step == COOP_FIN_N_LAND; h++)
        if (f == COOP_FIN_DOWN + coop_fin_turn_of(h) * (COOP_FIN_APART / COOP_FIN_FALL))
            ParticleFx::EffectSystem::new_simple(PTCL_GROUND_PUFF, coop_fin_landed(h), FX32_CONST(COOP_FIN_LAND_Y + 25), FX32_CONST(COOP_FIN_LAND_Z));
    if (f == COOP_FIN_ALL + COOP_FIN_CRY - COOP_FIN_POSED && step == COOP_FIN_N_ALL && s_fin.ch[COOP_FIN_LEAD] != PLAYER_CHAR_YOSHI)
        ParticleFx::EffectSystem::new_simple(PTCL_ED_KISS_THROW, FX32_CONST(-100), FX32_CONST(928 + 80), FX32_CONST(800));
}
/* that script's lines for the two at that frame; or, passed over, those of one frame it had left (their places and gestures) */
static void coop_fin_lines(int frame, int left, int star) {
    u8 *l = s_fin.step == 1 ? s_fin_scene[0] : s_fin_buf + COOP_FIN_LINE; /* (the fall's copy: without its first frame) */
    for (; *l != 0; l += *l) {
        int first = (s16)(l[2] | l[3] << 8), last = (s16)(l[4] | l[5] << 8);
        if ((l[1] != COOP_FIN_PEACH && l[1] != COOP_FIN_STAR) || (left ? first != last || first < frame : first > frame || (last >= 0 && last < frame)))
            continue;
        if (CutsceneScript::find_demo_actor(l[1]) == 0 && !(star && l[1] == COOP_FIN_STAR)) /* (never her other files: init_resources) */
            continue;
        g_kuppa_script_frame = (u16)(left ? first : frame);
        CutsceneScript::run_demo_command(l, first, last);
    }
}
static void coop_fin_gone(int type) {
    dActor_c *a = CutsceneScript::find_demo_actor(type);
    if (a != 0)
        a->mark_for_destruction();
}
static void coop_fin_see(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    int a, step = 0, f = 0, who = 0, n, was = g_kuppa_script_frame, mode = g_game_mode;
    dActor_c *peach;
    for (a = 0; a < COOP_MAX_PLAYERS && coop_is_active(); a++) { /* the furthest on of the heroes */
        u32 w = coop_fin_told(a);
        n = (int)(w >> 8 & 0xff) - 0xf0;
        if (a == (rt->localAid & 3) || !(rt->connectedMask >> a & 1) || (u8)w != 'L' || n <= 0 ||
            (n << 10 | COOP_FIN_TOLD_FRAME(w)) <= (step << 10 | f))
            continue;
        step = n;
        f = COOP_FIN_TOLD_FRAME(w);
        who = w >> 26;
    }
    if (step == 0 || step > COOP_FIN_N_CAKE || (step == COOP_FIN_N_CAKE && f > COOP_FIN_IN)) { /* nobody, or they are in */
        if (s_fin.step != 0) {
            coop_fin_gone(COOP_FIN_PEACH);
            coop_fin_gone(COOP_FIN_STAR);
        }
        s_fin.step = 0;
        return;
    }
    peach = CutsceneScript::find_demo_actor(COOP_FIN_PEACH);
    if (peach == 0) { /* as he comes; or a scene of his own took her away with it (CutsceneScript::wrap_up). Not once the
                         cake is on here: she is in the castle, by her own line, a frame before their word says so */
        if (g_running_kuppa_script != 0 || s_fin.step == COOP_FIN_N_CAKE || s_fin_seen.tries > 2 ||
            g_game_heap->v_max_allocatable_size() < COOP_FIN_ROOM)
            return;
        s_fin_seen.tries++;
        g_game_mode = 2; /* (the ending's files, not the opening's: daDemo_c::init_resources, called there) */
        peach = CutsceneScript::spawn_demo_actor(COOP_FIN_PEACH);
        g_game_mode = (u8)mode;
        s_fin.step = 0;
        coop_fin_list(who >> 2, who & 3);
        coop_fin_files();
        if (peach == 0)
            return;
    }
    while (s_fin.step < step) { /* the next script; he comes in the middle: those before, passed over */
        if (s_fin.step != 0)
            coop_fin_lines(s_fin_seen.next, 1, 0);
        if (s_fin.step == COOP_FIN_N_STAR)
            coop_fin_gone(COOP_FIN_STAR);
        if (s_fin.step == COOP_FIN_N_DOWN) {
            coop_fin_put(peach, 0, COOP_FIN_FLOOR(700), 700, peach->m_angle.y);
            ((daDemo_c *)peach)->m_opacity = 31;
        }
        if (s_fin.step == COOP_FIN_N_DOWN || s_fin.step == COOP_FIN_N_ALL)
            coop_fin_peach(COOP_FIN_P_WAIT);
        s_fin.step++;
        s_fin.all = s_fin.step == COOP_FIN_N_ALL;
        s_fin_seen.next = s_fin.all ? COOP_FIN_ALL : 0;
        coop_fin_copy(s_fin_scene[s_fin.step - 1]);
    }
    n = f == 0 ? s_fin_seen.next == 0 : f + COOP_FIN_LAG - s_fin_seen.next; /* (f: their frame + 1; 0: they wait at its first) */
    if (f != 0 && n > -3 && n < 5)
        n = 1; /* (a record's way is not even: at our own pace) */
    for (; n > 0; n--) {
        f = s_fin_seen.next++;
        coop_fin_lines(f, 0, step <= COOP_FIN_N_STAR);
        coop_fin_sparks(step, f);
        if (step == COOP_FIN_N_KISS)
            coop_fin_her(peach, f);
        if (step == COOP_FIN_N_ALL && s_fin.n > 1)
            coop_fin_home(peach, f - COOP_FIN_ALL);
        if (n > 1)
            peach->behavior(); /* (each frame passed over; this one's: the game's) */
    }
    g_kuppa_script_frame = (u16)was;
    if (step == COOP_FIN_N_STAR || step == COOP_FIN_N_DOWN || (step == COOP_FIN_N_STAR - 1 && s_fin_seen.next > COOP_FIN_LIT))
        s_fin_seen.glow = ParticleFx::EffectSystem::New(s_fin_seen.glow, PTCL_ED_PUTUP_WAIT,
                                                        coop_fin_landed(s_fin.take), FX32_CONST(COOP_FIN_LAND_Y + 75), FX32_CONST(COOP_FIN_LAND_Z), 0, 0);
}

/* for those bodies (w_g7a_fin.inc): 1: our rows of animations are in place (their numbers go on after the game's table:
   coop_fin_files), a hero's may be one of them */
#define COOP_FIN_ROWS_READY() (coop_fin::s_fin.step != 0)

/* (1.4.1, issue #77) a console with less to draw got ahead of the others, a little more at each script: the one ahead
   shows its frames a vblank longer till the last of them is there. The scene's frames are the same, and its own
   last flight, slower in retail too (fly_out_behind_player), is left as it is */
static void coop_fin_pace(void) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    int h, ahead = 0;
    for (h = 0; h < s_fin.n && coop_is_active(); h++) {
        int a = s_fin.aid[h], d;
        u32 w = coop_fin_told(a);
        if (a == s_fin.me || !(rt->connectedMask >> a & 1) || (u8)w != 'L' || COOP_FIN_TOLD_FRAME(w) == 0)
            continue;
        d = s_fin.step - ((int)(w >> 8 & 0xff) - 0xf0);
        if ((d == 0 && (int)g_kuppa_script_frame + 1 - COOP_FIN_TOLD_FRAME(w) > COOP_FIN_LAG + 1) || (d == 1 && g_kuppa_script_frame > COOP_FIN_LAG))
            ahead = 1;
    }
    if (s_fin.wait != 0 || (s_fin.step >= COOP_FIN_N_CAKE && g_kuppa_script_frame >= COOP_FIN_IN))
        ahead = 0;
    if (ahead ? g_frame_step == 2 : s_fin.slow) {
        s_fin.slow = (u8)ahead;
        g_frame_step = 2 + ahead;
    }
}

#pragma section coop_lv01 end
#pragma section coop_ov089 begin
#define COOP_FIN_BEHIND 341 /* (the wake-up's frame that has her seen from behind them) */
#define COOP_FIN_THERE  31  /* the first one's run to Peach is a Yoshi's, there by that frame: a Wario, a step late, was not */
#define COOP_FIN_THERE_Z 650 /* stopped there and slid past her: as fast as it takes */
/* each frame of the castle grounds, before the script's own (CutsceneScript::process) */
static void coop_fin_frame(void) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    u8 *s = g_running_kuppa_script;
    daPly_c *p;
    if (g_game_mode == 0 && g_players[0] != 0)
        coop_fin_see();
    if (g_game_mode != 2 || s == 0 || g_players[0] == 0)
        return;
    if (s_fin.state == COOP_FIN_S_NEW) {
        int fin = rt != 0 ? rt->fin : 0;
        s_fin.state = COOP_FIN_S_RETAIL;
        if (!(fin & 0x80) || !(fin >> (rt->localAid & 3) & 1))
            return;
        if (s == s_cutscene_end_waving) {
            s_fin.state = COOP_FIN_S_BYE;
            coop_fin_bye(fin);
            g_kuppa_script_frame = 0;
            g_running_kuppa_script = s_fin_buf;
        }
        if (s != s_cutscene_ending_mario_fall)
            return;
        coop_fin_cast(fin);
        s_fin.state = COOP_FIN_S_ON; /* (its first frame again: it went by at the level's load, for the game's own) */
        s_fin.wait = 1;
    }
    if (s_fin.state == COOP_FIN_S_BYE) {
        if (g_kuppa_script_frame != 0) /* (else our copy's one frame is still to be played: the level's first ones go by without
                                          the script's) */
            g_running_kuppa_script = s_cutscene_end_waving; /* (its own second frame) */
        coop_fin_keep();
        return;
    }
    if (s_fin.state != COOP_FIN_S_ON)
        return;
    if (s_fin.wait != 0)
        g_kuppa_script_frame = 0; /* (coop_fin_hold) */
    if (s != s_fin_buf) { /* a script's first frame */
        s_fin.script = s;
        s_fin.all = 0;
        s_fin.wait = s == s_cutscene_ending_mario_fall || s == s_cutscene_ending_kiss;
        s_fin.step++;
        coop_fin_copy(s);
        g_running_kuppa_script = s_fin_buf;
    }
    s = s_fin.script;
    s_fin.cut -= s_fin.cut != 0;
    s_fin.eye = g_camera->pos;
    coop_fin_blend(1);
    coop_fin_keep();
    coop_fin_face(s, g_kuppa_script_frame);
    if (s == s_cutscene_ending_kiss && !s_fin.all)
        coop_fin_kiss(g_kuppa_script_frame);
    if (s == s_cutscene_ending_mario_fall || s == s_cutscene_ending_mario_land)
        coop_fin_fall(g_kuppa_script_frame, s == s_cutscene_ending_mario_land);
    if (s == s_cutscene_ending_mario_land_hold || s == s_cutscene_ending_mario_land_closeup)
        coop_fin_give(g_kuppa_script_frame, s == s_cutscene_ending_mario_land_closeup);
    if (s == s_cutscene_ending_mario_to_peach && g_kuppa_script_frame < COOP_FIN_THERE && s_fin.n > 1 && s_fin.ch[COOP_FIN_SIDE] == PLAYER_CHAR_WARIO &&
        (p = coop_fin_who(COOP_FIN_SIDE)) != 0) /* (straight ahead) */
        p->m_horz_speed = (p->m_pos.z - (COOP_FIN_THERE_Z << 12)) / (COOP_FIN_THERE - (int)g_kuppa_script_frame);
    if (s == s_cutscene_ending_peach_wakeup && g_kuppa_script_frame == COOP_FIN_BEHIND && (p = coop_fin_who(COOP_FIN_RIGHT)) != 0)
        p->m_pos.z += s_fin_own[s_fin.ch[COOP_FIN_RIGHT]].back << 12;
    if (s == s_cutscene_ending_kiss && s_fin.all) {
        int f = g_kuppa_script_frame - COOP_FIN_ALL;
        if (s_fin.n > 1) /* (one hero: the game's own line) */
            coop_fin_home(CutsceneScript::find_demo_actor(COOP_FIN_PEACH), f);
        coop_fin_fov(0, 0x60);
        if (f == COOP_FIN_CRY - COOP_FIN_POSED && s_fin.ch[COOP_FIN_LEAD] != PLAYER_CHAR_MARIO) /* (Mario's: the game's) */
            coop_fin_say(COOP_FIN_LEAD, COOP_FIN_V_THROW);
        if (f <= COOP_FIN_RISE && s_fin.ch[COOP_FIN_LEAD] == PLAYER_CHAR_YOSHI && (p = coop_fin_who(COOP_FIN_LEAD)) != 0)
            p->m_model_offset_y = FX_MUL(coop_fin_ease(f, COOP_FIN_RISE), FX32_CONST(90)) - FX32_CONST(90);
    }
    if (s == s_cutscene_ending_cake_for_mario && g_kuppa_script_frame == 600) { /* (they are in) */
        coop_fin_scripts(!s_fin.toss);
        COOP_FIN_YOSHI_FILE(PLAYER_ANIM_OP_WAIT) = s_fin_sits;
        coop_fin_blend(0);
        coop_fin_quiet();
    }
    coop_fin_pace();
    coop_fin_tell();
}
#pragma section coop_ov089 end
}
