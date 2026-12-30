/* coop_native.cpp's part (1.3.8): the rooms. Included after lobby.inc (one
   translation unit: not built alone).

   A host no longer waits in the lobby: it starts its game at once
   (coop_rooms_enter) and stays open, its beacon telling who plays whom
   (its userGameInfo: CoopRoomBeacon). Before it becomes a parent it listens
   for about a second: its room letter is the first one no other host uses.
   Two hosts that took the same letter at once: the guests give the one of
   the larger MAC the next free letter (coop_rooms_letters), so every guest
   sees the same letters.

   A guest opens the lobby (dScEntry_c, as the host did) with no link: its
   recruit step is the rooms screen, "LOOKING FOR A GROUP..." (the mock-up in
   tools/room-mock), PictoChat's list in SM64DS's look: a row a room, its
   letter in the room's colour, the host's name, the players' HUD life icons,
   n/4 and the antenna; with no room heard, the title over the empty list
   alone (Join a Group in NSMB DS's VS mini-games, RedRobocon's idea). The
   top screen shows the hovered room's line-up in
   the lobby (its figures re-dressed and placed at once: coop_rooms_preview).
   A (or a tap) joins, B goes back to the title. Once linked the lobby's own
   steps run again (coop_lobby_link): the joiner walks in, then "YOU ARE"
   once every figure stands, then the adventure, in the castle grounds.

   The bottom screen is ours while the screen is up: twelve 64x64 bitmap
   sprites (direct colour, 1D bitmap mapping) over the lobby's parchment
   (BG3), "JOINING..."'s 16x16 letters as tile sprites (1D, 128-byte
   steps) above them. The OAM and the display mode go in from the scene's
   graph callback 3 (after its OAM flush), each vblank. */
#include "nitro/gx/gx_display.h"
#include "nitro/wm/wm_functions.h"
#include "nitro/wm/wm_types.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
extern "C" {
void decompress_lz16(void *src, void *dst);
WMErrCode coop_end_scan(WMCallbackFunc cb);
void coop_on_set_parent_param(void *arg);
void coop_start_next_scan(CoopRuntime *rt);
int coop_want_four(void);
int coop_host_ver_ok(const u8 *gi);
int coop_saved_char_of(const u8 *f, int aid); /* (coop_four.cpp: a seat's character, the host's file) */
int coop_lobby_cap(int slot, int c);
void coop_error_version(u16 host);
void OS_GetMacAddress(void *p);
void session_leave(void);
extern u8 g_link_local_player_id;
extern MBUserInfo g_player_profiles[];
extern u8 g_session_slot_present[4];
extern s8 g_session_slot_rank[4];
extern u16 g_coop_proto_want;
}

#define COOP_RM_RT          ((CoopRuntime *)g_mb_segment_buffer)
#define COOP_RM_MAX         8    /* rooms kept */
#define COOP_RM_LETTERS     26
#define COOP_RM_SETTLE      90 /* a new room's letter, by (claimed, mac) among the new ones, then kept: every host heard by then */
#define COOP_RM_AGE_OUT     240  /* frames a room stays unheard (8 s: the frames are the game's, 30 a second) */
#define COOP_RM_AIM_AGE     12   /* frames unheard before a scan asks for that room alone */
#define COOP_RM_AIM_LATE    60   /* past it, every scan asks for it (no open scan between) */
#define COOP_RM_PRESCAN     60   /* frames a host listens before it opens */
#define COOP_RM_BEACON_LEN  32
#define COOP_RM_BEACON_VER  1
#define COOP_RM_NONE        0xff
#define COOP_RM_WHO_CAPLESS 4
#define COOP_RM_GI_USER     16   /* gameInfo: userGameInfo's offset (WMGameInfo) */
#define COOP_RM_GI_USER_LEN 10
#define COOP_RM_PENDING     4
#define COOP_RM_JOIN_WAIT   600  /* frames a JOIN waits for its link (20 s) */
/* once the radio is in (the host took this aid), the host's packets can
   take longer: it admits one newcomer at a time (lobby.inc, the seats'
   hold), a late one waits for the one before to arrive. A reset at 600
   frames there cut the host's new link (it saw this aid leave): a fourth
   player's first JOIN sometimes failed. */
#define COOP_RM_JOIN_WAIT_IN 2400 /* (80 s) */
/* A JOIN whose room closed (its host's BACK, a Save & Quit, a console off,
   at the guest's A): its scans, aimed at that host alone, heard nothing for
   5 s. It waited the whole 20 s on JOINING..., then fell back to a list
   that had lost the room by then (8 s unheard): the player saw a JOIN that
   failed for no reason (Discord, 25/12, v1.3.8). It ends now, the room out
   of the list. Counted in the scan's states only: a link on its way (the
   radio connecting, its first packets) hears no beacon and keeps its wait. */
#define COOP_RM_JOIN_GONE   150
/* (issue #59) A JOIN whose radio hangs half way: an END_SCAN or a
   connection that never calls back (a command the radio dropped: their
   return codes are not read, wireless_session.cpp coop_on_scan and
   coop_on_end_scan; only the scan has its watchdog). It stayed on
   JOINING... for the whole 20 s, then the list, where a second JOIN went in
   at once (DSi XL + New 3DS XL, v1.3.9: the room unheard by then, out of
   the list). The radio is reset after this many frames and its JOIN goes
   on: scans for its room, a new connection. */
#define COOP_RM_JOIN_HANG   90
#define COOP_RM_BAD_VER_AT  240  /* frames with no room but another version's host: its error */
#define COOP_RM_SCAN_DELAY  6    /* 0..5 frames between two scans (no host's beacon phase hides another's) */
#define COOP_RM_GI_ATTR     (WM_ATTR_FLAG_ENTRY | WM_ATTR_FLAG_CS)
#define COOP_RM_GI_PERIOD   30   /* frames between two beacon checks */

/* the beacon (userGameInfo), 32 bytes */
struct CoopRoomBeacon {
    u8 tag[2];     /* 'R', 'M' */
    u8 ver;        /* COOP_RM_BEACON_VER */
    u8 letter;     /* claimed: 0 A, 1 B... */
    u8 n;          /* players */
    u8 flags;
    u8 nameLen;
    u8 seq;
    u8 who[4];     /* by seat: character | capless << 2, COOP_RM_NONE none */
    u16 name[10];  /* the host's DS name */
};
typedef char CoopRoomBeaconSize[sizeof(CoopRoomBeacon) == COOP_RM_BEACON_LEN ? 1 : -1];
struct CoopRoom {
    u8 mac[6];
    u8 used, letter, sig, n, nameLen, claimed;
    u8 who[4];
    u8 fresh;      /* frames since first heard (used 1: its letter still by (claimed, mac), COOP_RM_SETTLE) */
    u16 name[10];
    u16 age;
};
struct CoopRmScanCb { /* the scan's callback (wireless_session.cpp CoopStartScanCallback) */
    u16 apiid, errcode, wlCmdID, wlResult, state;
    u8 macAddress[6];
    u16 channel, linkLevel, ssidLength;
    u16 ssid[16];
    u16 gameInfoLength;
    u8 gameInfo[128];
};
struct CoopRoomPending { /* from the scan callback (an interrupt) */
    u8 mac[6];
    u8 full;
    u8 sig;
    CoopRoomBeacon b;
};
enum { COOP_RM_OFF = 0, COOP_RM_BROWSE, COOP_RM_JOINING, COOP_RM_JOINED };
static CoopRoom s_room[COOP_RM_MAX];
static u8 s_room_order[COOP_RM_MAX]; /* shown: by letter */
static u8 s_room_n;
static volatile CoopRoomPending s_room_pend[COOP_RM_PENDING];
static CoopRoomBeacon s_beacon __attribute__((aligned(32)));
static u8 s_beacon_sent[COOP_RM_BEACON_LEN];
static volatile u8 s_gi_busy;
static u8 s_gi_t, s_beacon_on;
static u8 s_rm_state, s_prescan, s_scan_parked, s_rm_rand_seed;
static u8 s_rm_join_mac[6];
static volatile u8 s_rm_join_armed;
static volatile u8 s_rm_join_heard; /* (the scan callback: a beacon of the room to join) */
static u16 s_rm_join_t, s_bad_t, s_joined_t, s_rm_join_quiet;
static volatile u8 s_bad_seen;
static volatile u16 s_bad_ver;
static u8 s_sel_mac[6];
static s8 s_sel, s_off;
static u8 s_sel_had;
static u16 s_prev_keys, s_prev_touch;
static u8 s_rep_t;
static u32 s_rand;

static int coop_rm_mac_eq(const volatile u8 *a, const u8 *b) {
    int i;
    for (i = 0; i < 6; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}
#pragma section coop_rmui begin /* (the new rooms' order, coop_rooms_letters': ov075) */
static int coop_rm_mac_cmp(const u8 *a, const u8 *b) {
    int i;
    for (i = 0; i < 6; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}
#pragma section coop_rmui end
static u32 coop_rm_rand(void) {
    s_rand = s_rand * 1103515245u + 12345u + (u32)OS_GetTick();
    return s_rand >> 16;
}

/* ---- the scan's side (the wireless callback, an interrupt): a room of
   ours goes to the pending slots; 1 for the one to join (its version
   taken: coop_host_ver_ok) */
extern "C" int coop_room_found(const void *arg) {
    const CoopRmScanCb *cb = (const CoopRmScanCb *)arg;
    const u8 *gi = cb->gameInfo;
    const CoopRoomBeacon *b = (const CoopRoomBeacon *)(gi + COOP_RM_GI_USER);
    u16 gg = (u16)(gi[4] | gi[5] << 8), ver = (u16)(gi[6] | gi[7] << 8);
    int i;
    if (gg != COOP_GGID4_LO)
        return 0;
    if (ver != g_coop_proto_want) {
        s_bad_seen = 1;
        s_bad_ver = ver;
        return 0;
    }
    if (gi[COOP_RM_GI_USER_LEN] < COOP_RM_BEACON_LEN || b->tag[0] != 'R' || b->tag[1] != 'M' || b->ver != COOP_RM_BEACON_VER)
        return 0;
    for (i = 0; i < COOP_RM_PENDING; i++) /* (a slot not taken yet, or this host's own again) */
        if (!s_room_pend[i].full || coop_rm_mac_eq(s_room_pend[i].mac, cb->macAddress))
            break;
    if (i < COOP_RM_PENDING) {
        volatile CoopRoomPending *p = &s_room_pend[i];
        MI_CpuCopy8(cb->macAddress, (void *)p->mac, 6);
        MI_CpuCopy8(b, (void *)&p->b, sizeof(CoopRoomBeacon));
        p->sig = (u8)(cb->linkLevel > 3 ? 3 : cb->linkLevel);
        p->full = 1;
    }
    if (s_rm_join_armed && coop_rm_mac_eq(s_rm_join_mac, cb->macAddress)) {
        s_rm_join_heard = 1; /* (its room still open: COOP_RM_JOIN_GONE) */
        if (b->n < COOP_MAX_PLAYERS)
            return coop_host_ver_ok(gi);
    }
    return 0;
}

/* The scan's BSSID (coop_start_next_scan). A scan ends at the first beacon
   it hears (WM_StartScan), so hosts whose beacons came just after another's
   were seldom heard: with 5 hosts started together, rooms left the list
   (COOP_RM_AGE_OUT) and came back with another letter. Every other scan now
   asks for the room heard longest ago, by its MAC (every scan when it is
   late); a JOIN, for its room. */
static u8 s_scan_n;
extern "C" void coop_scan_aim(u16 *bssid) {
    const CoopRoom *r = 0;
    int i;
    bssid[0] = bssid[1] = bssid[2] = 0xffff; /* (any host) */
    if (s_rm_join_armed) { /* (issue #59: every other one for any host, should its room's aimed scans go unheard) */
        if (++s_scan_n & 1)
            MI_CpuCopy8(s_rm_join_mac, bssid, 6);
        return;
    }
    for (i = 0; i < COOP_RM_MAX; i++)
        if (s_room[i].used && (r == 0 || s_room[i].age > r->age))
            r = &s_room[i];
    if ((++s_scan_n & 1) && (r == 0 || r->age < COOP_RM_AIM_LATE))
        return;
    if (r != 0 && r->age >= COOP_RM_AIM_AGE)
        MI_CpuCopy8(r->mac, bssid, 6);
}

/* ---- the list: the pending slots in, the old ones out, the letters (ov075:
   only in the lobby scene, coop_rooms_tick) */
#pragma section coop_rmui begin
static void coop_rooms_letters(void) {
    int i, j, n = 0, m = 0;
    u32 taken = 0;
    u8 ord[COOP_RM_MAX];
    for (i = 0; i < COOP_RM_MAX; i++) /* a settled room keeps its letter (used 2) */
        if (s_room[i].used == 2)
            taken |= 1u << s_room[i].letter;
    for (i = 0; i < COOP_RM_MAX; i++)
        if (s_room[i].used == 1)
            ord[m++] = (u8)i;
    for (i = 1; i < m; i++) /* the new ones by (claimed, mac): on a clash the larger MAC moves on */
        for (j = i; j > 0; j--) {
            const CoopRoom *a = &s_room[ord[j - 1]], *b = &s_room[ord[j]];
            if (a->claimed < b->claimed || (a->claimed == b->claimed && coop_rm_mac_cmp(a->mac, b->mac) <= 0))
                break;
            u8 t = ord[j];
            ord[j] = ord[j - 1];
            ord[j - 1] = t;
        }
    for (i = 0; i < m; i++) {
        CoopRoom *r = &s_room[ord[i]];
        int l = r->claimed < COOP_RM_LETTERS ? r->claimed : 0;
        while (l < COOP_RM_LETTERS - 1 && (taken >> l) & 1)
            l++;
        if ((taken >> l) & 1) /* (from the claim to Z all taken: the first free one) */
            for (l = 0; l < COOP_RM_LETTERS - 1 && (taken >> l) & 1; l++)
                ;
        taken |= 1u << l;
        r->letter = (u8)l;
        if (++r->fresh >= COOP_RM_SETTLE)
            r->used = 2;
    }
    for (i = 0; i < COOP_RM_MAX; i++)
        if (s_room[i].used)
            ord[n++] = (u8)i;
    for (i = 1; i < n; i++) /* shown by letter */
        for (j = i; j > 0 && s_room[ord[j - 1]].letter > s_room[ord[j]].letter; j--) {
            u8 t = ord[j];
            ord[j] = ord[j - 1];
            ord[j - 1] = t;
        }
    for (i = 0; i < n; i++)
        s_room_order[i] = ord[i];
    s_room_n = (u8)n;
}
static void coop_rooms_take(void) {
    int i, k;
    for (k = 0; k < COOP_RM_PENDING; k++) {
        volatile CoopRoomPending *p = &s_room_pend[k];
        CoopRoom *r = 0;
        OSIntrMode e;
        if (!p->full)
            continue;
        for (i = 0; i < COOP_RM_MAX && r == 0; i++)
            if (s_room[i].used && coop_rm_mac_eq(p->mac, s_room[i].mac))
                r = &s_room[i];
        for (i = 0; i < COOP_RM_MAX && r == 0; i++)
            if (!s_room[i].used)
                r = &s_room[i];
        e = OS_DisableInterrupts();
        if (r != 0) {
            MI_CpuCopy8((const void *)p->mac, r->mac, 6);
            if (!r->used) {
                r->used = 1; /* (new: its letter at the next coop_rooms_letters) */
                r->fresh = 0;
            }
            r->age = 0;
            r->sig = p->sig;
            r->claimed = p->b.letter;
            r->n = (u8)(p->b.n < 1 ? 1 : p->b.n > COOP_MAX_PLAYERS ? COOP_MAX_PLAYERS : p->b.n);
            r->nameLen = (u8)(p->b.nameLen > 10 ? 10 : p->b.nameLen);
            MI_CpuCopy8((const void *)p->b.who, r->who, 4);
            MI_CpuCopy8((const void *)p->b.name, r->name, sizeof(r->name));
        }
        p->full = 0;
        OS_RestoreInterrupts(e);
    }
}
static void coop_rooms_age(void) {
    int i;
    for (i = 0; i < COOP_RM_MAX; i++)
        if (s_room[i].used && ++s_room[i].age > COOP_RM_AGE_OUT)
            s_room[i].used = 0;
}
#pragma section coop_rmui end
static void coop_rooms_clear(void) {
    int i;
    for (i = 0; i < COOP_RM_MAX; i++)
        s_room[i].used = 0;
    for (i = 0; i < COOP_RM_PENDING; i++)
        s_room_pend[i].full = 0;
    s_room_n = 0;
    s_sel = 0;
    s_off = 0;
    s_sel_had = 0;
    s_rm_join_armed = 0;
    s_bad_seen = 0;
    s_bad_t = 0;
}

/* ---- the host: its parent, its beacon */
static void coop_rooms_parent(CoopRuntime *rt) {
    WMParentParam *pp = (WMParentParam *)rt->parentParamBuf;
    MI_CpuClear8(pp, sizeof(WMParentParam));
    rt->four = (u8)coop_want_four(); /* R held on the save file (coop_four.cpp) */
    pp->ggid[0] = rt->four ? COOP_GGID4_LO : COOP_GGID_LO;
    pp->ggid[1] = COOP_GGID_HI;
    pp->tgid = 1;
    pp->entry_flag = 1;
    pp->maxEntry = rt->four ? 3 : 1; /* two players: room for the world sync */
    pp->multi_boot_flag = 0;
    pp->KS_Flag = 0;
    pp->CS_Flag = 1;
    { /* Its own beacon period, 90-110 TU (its MAC's, at random): hosts that
         started together beaconed in step for good, and a scan (it ends at
         the first beacon) heard the same one each time; now they drift */
        u8 m[6];
        OS_GetMacAddress(m);
        pp->beacon_period = (u16)(90 + (u32)(m[5] ^ m[4] ^ m[3] ^ coop_rm_rand()) % 21);
    }
    pp->channel = 1;
    pp->parentMaxSize = rt->four ? COOP_P4 : sizeof(CoopParentBroadcast);
    pp->childMaxSize = rt->four ? COOP_C4 : sizeof(CoopChildPacket);
    pp->userGameInfo = (u16 *)(void *)&s_beacon;
    pp->userGameInfoLength = COOP_RM_BEACON_LEN;
    DC_FlushRange(&s_beacon, sizeof(s_beacon));
    MI_CpuCopy8(&s_beacon, s_beacon_sent, COOP_RM_BEACON_LEN);
    s_beacon_on = 1;
    rt->wmState = COOP_WM_HOST_SETPARAM;
    WM_SetParentParameter(coop_on_set_parent_param, pp);
}
static void coop_rooms_prescan_end(void *arg) {
    CoopRuntime *rt = COOP_RM_RT;
    (void)arg;
    if (rt != 0 && rt->isHost)
        coop_rooms_parent(rt);
}
extern "C" void coop_on_init_done_x(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = COOP_RM_RT;
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_IDLE;
        return;
    }
    coop_rooms_clear();
    s_scan_parked = 0;
    s_beacon_on = 0;
    s_gi_busy = 0;
    s_prescan = rt->isHost ? COOP_RM_PRESCAN : 0; /* the host first listens: its letter */
    rt->scanChanIdx = 0;
    coop_start_next_scan(rt);
}
/* who plays whom, in seat order (the aids'), and the host's name: the
   firmware's (g_player_profiles is the lobby's seats: a newcomer's profile
   came in at 0, a guest's name on the host's row) */
extern "C" void OS_GetOwnerInfo(void *dst);
typedef struct CoopRmOwner { /* NitroSDK's OSOwnerInfo, the older 0x50 bytes (wireless_session.cpp's OwnerInfo) */
    u8 language, favoriteColor, birthday[2];
    u16 nickName[10], nickNameLength, comment[26], commentLength;
} CoopRmOwner;
static void coop_rooms_beacon(const CoopRuntime *rt) {
    CoopRoomBeacon *b = &s_beacon;
    int a, n = 0, c, cap;
    CoopRmOwner me;
    OS_GetOwnerInfo(&me);
    b->tag[0] = 'R';
    b->tag[1] = 'M';
    b->ver = COOP_RM_BEACON_VER;
    for (a = 0; a < 4; a++)
        b->who[a] = COOP_RM_NONE;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopPlayerState *ps = a == 0 ? &rt->localState : &rt->peers[a];
        if (a != 0 && !(rt->connectedMask & (1u << a)))
            continue;
        if (ps->flags & COOP_FLAG_IN_STAGE) {
            c = ps->character & 3;
            cap = c != 3 && (ps->hatCharacter & COOP_RM_WHO_CAPLESS) != 0;
        } else { /* in the lobby: its figure's (the host's file, its own lost caps; by seat, the seats in aid order as here) */
            c = coop_saved_char_of((const u8 *)&g_save_block.file, a);
            cap = coop_lobby_cap(n, c) == 1;
        }
        b->who[n++] = (u8)(c | (cap ? COOP_RM_WHO_CAPLESS : 0));
    }
    b->n = (u8)n;
    b->flags = 0;
    b->nameLen = (u8)(me.nickNameLength > 10 ? 10 : me.nickNameLength);
    for (a = 0; a < 10; a++)
        b->name[a] = a < b->nameLen ? me.nickName[a] : 0;
}
static void coop_rooms_gi_done(void *arg) {
    (void)arg;
    s_gi_busy = 0;
}
/* every console in a stage: its lost cap (its file's) in hatCharacter's bit
   2, for its host's beacon (every reader keeps & 3) */
static void coop_rooms_own_cap(CoopRuntime *rt) {
    int c;
    if (!(rt->localState.flags & COOP_FLAG_IN_STAGE))
        return;
    c = rt->localState.character & 3;
    if (c != 3 && ((g_save_block.file.file_flags >> (24 + c)) & 1))
        rt->localState.hatCharacter |= COOP_RM_WHO_CAPLESS;
    else
        rt->localState.hatCharacter &= ~COOP_RM_WHO_CAPLESS;
}

/* ---- each tick (coop_entry_frame, in coop_tick_body first) */
static u32 s_rm_gt;
static void coop_rm_screen_off(void);
static int coop_rm_screen_is_on(void);
static void coop_rooms_tick(void) {
    CoopRuntime *rt = COOP_RM_RT;
    int frame;
    if (rt == 0 || !rt->active)
        return;
    frame = s_rm_gt != g_global_timer;
    s_rm_gt = g_global_timer;
    coop_rooms_own_cap(rt);
    /* joined: our screen down at "YOU ARE" (link mode 1: the link step that browses no longer runs) */
    if (coop_rm_screen_is_on() && !s_rm_host && s_rm_state != COOP_RM_BROWSE && s_rm_state != COOP_RM_JOINING &&
        (s_rm_state == COOP_RM_OFF || rt->introFrames || coop_intro_scene() != 0 || coop_entry_scene() == 0)) {
        s_rm_state = COOP_RM_OFF;
        coop_rm_screen_off();
    }
    if (coop_rm_screen_is_on() && coop_entry_scene() == 0) /* (the scene gone under it: the block back) */
        coop_rm_screen_off();
    /* the scans: a few frames apart, at random */
    if (rt->wmState == COOP_WM_CHILD_SCAN_RETRY) {
        if (s_scan_parked) {
            s_scan_parked = 0; /* (the wait is over: coop_tick_body scans) */
        } else {
            int d = (int)(coop_rm_rand() % COOP_RM_SCAN_DELAY);
            if (d > 0) {
                s_scan_parked = 1;
                rt->wmState = COOP_WM_CHILD_SCAN; /* (its "no callback" wait runs out in d frames: SCAN_RETRY) */
                rt->sendCooldown = (u16)(121 - d);
            }
        }
    }
    if (frame && coop_entry_scene() != 0) { /* (ov075's: the lobby scene up) */
        coop_rooms_take();
        coop_rooms_age();
        coop_rooms_letters();
    }
    if (!rt->isHost)
        return;
    /* the host: its letter, then its parent */
    if (s_prescan > 0) {
        if (frame && s_prescan > 1 && coop_entry_scene() != 0) /* (the list's letters: the lobby's) */
            s_prescan--;
        if (s_prescan == 1 && (rt->wmState == COOP_WM_CHILD_SCAN_RETRY || (rt->wmState == COOP_WM_CHILD_SCAN && s_scan_parked))) {
            int i, l = 0;
            u32 taken = 0;
            for (i = 0; i < s_room_n; i++)
                taken |= 1u << s_room[s_room_order[i]].letter;
            while (l < COOP_RM_LETTERS - 1 && (taken >> l) & 1)
                l++;
            s_prescan = 0;
            s_scan_parked = 0;
            coop_rooms_beacon(rt);
            s_beacon.letter = (u8)l;
            coop_log(300, l, s_room_n, 0);
            rt->wmState = COOP_WM_HOST_SETPARAM;
            if (coop_end_scan(coop_rooms_prescan_end) != WM_ERRCODE_OPERATING)
                coop_rooms_parent(rt);
        }
        return;
    }
    /* its beacon, as players come and go */
    if (!s_beacon_on || !frame || ++s_gi_t < COOP_RM_GI_PERIOD || s_gi_busy || rt->wmState != COOP_WM_RUNNING)
        return;
    s_gi_t = 0;
    {
        u8 l = s_beacon.letter;
        coop_rooms_beacon(rt);
        s_beacon.letter = l;
        s_beacon.seq = ((CoopRoomBeacon *)(void *)s_beacon_sent)->seq;
    }
    {
        int i, same = 1;
        for (i = 0; i < COOP_RM_BEACON_LEN; i++)
            if (((const u8 *)&s_beacon)[i] != s_beacon_sent[i])
                same = 0;
        if (same)
            return;
    }
    s_beacon.seq++;
    MI_CpuCopy8(&s_beacon, s_beacon_sent, COOP_RM_BEACON_LEN);
    DC_FlushRange(&s_beacon, sizeof(s_beacon));
    s_gi_busy = 1;
    {
        const WMParentParam *pp = (const WMParentParam *)rt->parentParamBuf;
        if (WM_SetGameInfo(coop_rooms_gi_done, (const u16 *)(void *)&s_beacon, COOP_RM_BEACON_LEN, pp->ggid[0], pp->ggid[1],
                           pp->tgid, COOP_RM_GI_ATTR) != WM_ERRCODE_OPERATING)
            s_gi_busy = 0;
    }
}

/* ---- the host's start, a guest's rooms (coop_enter_lobby, wireless_session.cpp) */
extern "C" int coop_rooms_enter(void) {
    CoopRuntime *rt = COOP_RM_RT;
    if (rt == 0)
        return 1;
    if (rt->isHost) { /* its lobby, open from now on (rooms.inc's beacon) */
        s_rm_state = COOP_RM_OFF;
        return 0;
    }
    s_rm_state = COOP_RM_BROWSE;
    s_rm_join_t = 0;
    g_link_local_player_id = 0;
    return 0; /* (the lobby: coop_enter_lobby loads it) */
}

/* ======================================================================
   The bottom screen */
#define COOP_RM_VRAM        ((u8 *)0x06600000)  /* sub OBJ (bank D, 128 KB) */
#define COOP_RM_OAM         ((volatile u16 *)0x07000400)
#define COOP_RM_OBJ_PLTT    ((volatile u16 *)0x05000600)
#define COOP_RM_BLOCK       8192   /* a 64x64 direct colour sprite */
#define COOP_RM_TILES_AT    0x18000 /* "JOINING..."'s glyphs (name 768 + slot, 128-byte steps) */
#define COOP_RM_TILE_NAME   768
#define COOP_RM_FONT8_AT    0x1a000 /* the 8x16 font, as the ROM has it (16 KB) */
#define COOP_RM_FONT8_BYTES 0x4000
#define COOP_RM_WAVE_PAL    14
#define COOP_RM_OAM_N       128
#define COOP_RM_WAVE_MAX    24
#define COOP_RM_G16_MAX     48
/* DISPCNT_SUB: OBJ 1D (tiles and bitmaps, 128-byte steps) */
#define COOP_RM_DISP_VAL    ((1u << 4) | (1u << 6) | (2u << 20)) /* (the sub engine's bitmaps: 128-byte steps, no bit 22) */
#define COOP_RM_DISP_MASK   ((1u << 4) | (1u << 5) | (1u << 6) | (3u << 20) | (1u << 22))
#define COOP_RM_DISP_PLANES 0x1f00u
#define COOP_RM_PLANES      ((u32)(GX_PLANEMASK_BG3 | GX_PLANEMASK_OBJ) << 8)
/* files */
#define COOP_RM_F_FONT16    0x980d /* LZ, 32 KB */
#define COOP_RM_F_FONT8     0x980e
#define COOP_RM_F_ICON_PAL  0x980f /* d_2d_upr_icon_P_ncl: rows 1 Mario, 2 Luigi, 3 Wario, 4 Yoshi */
#define COOP_RM_F_ICONS     0x269  /* d_2d_cmn_icon_E_ncg: LZ, 8 KB, 32 tiles wide */
#define COOP_RM_F_ANT       0xa003 /* d_2d_battle_cmn_icon_E_ncg: LZ, 8 KB */
#define COOP_RM_F_ANT_PAL   0xa00a /* cee 10: row 8 */
/* the mock-up's colours */
#define COOP_RM_C(h)        ((u16)(0x8000 | ((((h) >> 16 & 255) * 31 + 127) / 255) | ((((h) >> 8 & 255) * 31 + 127) / 255) << 5 | \
                                   ((((h) & 255) * 31 + 127) / 255) << 10))
#define COOP_RM_PAPER       COOP_RM_C(0xd3cb9a)
#define COOP_RM_PAPER2      COOP_RM_C(0xe8dfb0)
#define COOP_RM_BROWN       COOP_RM_C(0x824118)
#define COOP_RM_DARK        COOP_RM_C(0x4a1c08)
#define COOP_RM_LIT         COOP_RM_C(0xfff8dc)
/* the screen's code, pictures and buffers: in ov075 (the lobby scene's overlay,
   loaded whenever the screen can be up, poisoned in a level), not in the
   resident binary (1.3.8: a level's heap as 1.3.7's). Resident: the tick, the
   beacons and scans, coop_rm_screen_off, the preview, the browse's head
   (tools/fast_mod_build.py OV_SECTIONS). No const in there: a const goes
   to .rodata, resident. */
static void *s_ui_p;        /* the buffers while the screen is up (0 off) */
static volatile u8 s_rs_on; /* 0 off, 1 asked (OBJ hidden a frame), 2 up */
static u32 s_rs_disp;       /* DISPCNT_SUB's OBJ mapping bits before */
#pragma section coop_rmui begin
static u32 s_rm_room_rgb[8] = {0xFF7320, 0xA4D539, 0x5A8CFF, 0xC060E0, 0xE04848, 0xF6A439, 0x9AA0A8, 0xE8B060};
static u32 s_rm_blue_rgb[6] = {0x000000, 0xe3e3fb, 0xaaaafb, 0x8a8afb, 0x6169fb, 0x4149fb}; /* indices 1..6 */
static s8 s_rm_steps[5] = {72, 42, 18, -8, -34}; /* % towards white, then black (indices 2..6) */
#define COOP_RM_VS_RED      0xF66220
#define COOP_RM_JOIN_GREEN  0xA4D539
#define COOP_RM_JOIN_GREY   0x9AA0A8
/* layout (PictoChat's, measured) */
#define COOP_RM_LX 4
#define COOP_RM_LY 32
#define COOP_RM_LW 240
#define COOP_RM_LH 32
#define COOP_RM_ROWS 4
#define COOP_RM_BAR_X 250
#define COOP_RM_BTN_Y 170
#define COOP_RM_BACK_X 31
#define COOP_RM_JOIN_X 144
#define COOP_RM_WAVE_Y 88 /* the list's middle (32..160), less half a letter */

struct CoopRmText { /* (arrays: string literals would be resident) */
    char title[24], back[12], join[12], joining[16];
};
/* (UTF-8 escapes: a string is cut where a hex digit follows one) */
static CoopRmText s_rm_text[5] = {
    {"LOOKING FOR A GROUP...", "BACK", "JOIN", "JOINING..."},
    {"CHOISIS UNE PARTIE", "RETOUR", "REJOINDRE", "CONNEXION..."},
    {"W\xc3\x84HLE EIN SPIEL", "ZUR\xc3\x9c" "CK", "BEITRETEN", "VERBINDE..."},
    {"SCEGLI UNA PARTITA", "INDIETRO", "ENTRA", "CONNESSIONE..."},
    {"ELIGE UNA PARTIDA", "VOLVER", "UNIRSE", "UNI\xc3\x89NDOSE..."},
};

/* the host's lobby: BACK (s_rm_text's) and CONTINUE */
static char s_hp_go[5][12] = {"CONTINUE", "CONTINUER", "WEITER", "CONTINUA", "CONTINUAR"};

/* the fonts' codes (coop_error.cpp's): ASCII, Latin-1 less 0x30, upper case */
#define COOP_RM_SPACE 0x4d
#define COOP_RM_END   0xff
static int coop_rm_code(int c) {
    if (c >= 'a' && c <= 'z')
        c -= 32;
    if (c >= 0xe0 && c <= 0xfe && c != 0xf7)
        c -= 32;
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    if (c >= 0xa0 && c <= 0xff)
        return c - 0x30;
    switch (c) {
    case ' ': return COOP_RM_SPACE;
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
static int coop_rm_decode(u8 *d, const char *s, int max) {
    int n = 0;
    const u8 *p = (const u8 *)s;
    while (*p && n < max) {
        int u = *p++, c;
        if ((u & 0xe0) == 0xc0 && *p) {
            u = (u & 0x1f) << 6 | (*p & 0x3f);
            p++;
        }
        c = coop_rm_code(u);
        if (c >= 0)
            d[n++] = (u8)c;
    }
    d[n] = COOP_RM_END;
    return n;
}
/* an accented letter the 16x16 font lacks: its plain one */
static int coop_rm_plain(int c) {
    int u = c + 0x30; /* Latin-1 */
    if (c < 0x70 || c > 0xcf)
        return c;
    if (u >= 0xc0 && u <= 0xc5) return 10;
    if (u == 0xc7) return 12;
    if (u >= 0xc8 && u <= 0xcb) return 14;
    if (u >= 0xcc && u <= 0xcf) return 18;
    if (u == 0xd1) return 23;
    if (u >= 0xd2 && u <= 0xd6) return 24;
    if (u >= 0xd9 && u <= 0xdc) return 30;
    return c;
}

/* ---- the screen's state */
struct CoopRmGlyph {
    u8 px[128]; /* 4bpp, 1D: top left, top right, bottom left, bottom right tiles */
    u8 l, w;    /* ink columns from l, w wide (0: none) */
    u8 pad[2];  /* (word-aligned: copied by words) */
};
struct CoopRmIcon {
    u8 w, h;
    u8 px[24 * 24];
};
struct CoopRmScreen {
    u8 wave_on;
    u8 joining;  /* 1: JOIN pressed, "JOINING..." alone on the parchment */
    u8 lang;
    u8 still;
    s32 spin;
    u8 g16_code[COOP_RM_G16_MAX];
    u8 g16_slot[256];
    u8 g16_n;
    u8 w8[256];      /* the 8x16 glyphs' widths (max ink column + 1) */
    u8 wave_n;
    s16 wave_x[COOP_RM_WAVE_MAX];
    u8 wave_slot[COOP_RM_WAVE_MAX];
    u32 row_key[COOP_RM_ROWS];
    u32 bar_key;
    s8 join_lit;     /* the JOIN plank drawn: 1 green, 0 grey, -1 none */
    u8 hp_go;        /* the host's CONTINUE: 1 pressed (its players still walking in), 2 started */
    s8 br_row;       /* the brackets' row drawn, -1 none */
    u16 br_under[400];
    u16 pulse;
    u16 pal_icon[4][16];
    u16 pal_ant[16];
    u16 pal_blue[16];
    u16 oam[COOP_RM_OAM_N * 4];
};
/* the brackets: a list of offsets around the row (dx, dy, dark) */
struct CoopRmBr { s16 dx; s16 dy; u8 dark; };
/* all of it (~15 KB) a heap block while the screen is up, given back at
   its end: never a level's room taken (static, the debug build's L28 4P/2P
   ran out of heap) */
struct CoopRmUi {
    CoopRmScreen rs;
    CoopRmGlyph g16[COOP_RM_G16_MAX];
    CoopRmIcon icon[4];
    u8 ant[4][16 * 16];
    u16 ant_pal[4][16];
    CoopRmBr br[400];
    u16 br_n;
    u8 live; /* (1 from the screen up: 0 again if ov075 came back under it) */
};
static CoopRmUi s_ui_mem; /* (ov075's bss: zero at each load, cleared at each screen up) */
#define s_ui ((CoopRmUi *)s_ui_p)
#define s_rs (s_ui->rs)
#define s_g16 (s_ui->g16)
#define s_icon (s_ui->icon)
#define s_ant (s_ui->ant)
#define s_ant_pal (s_ui->ant_pal)
#define s_br (s_ui->br)
#define s_br_n (s_ui->br_n)
static int coop_rm_ui_take(void) {
    if (s_ui_p == 0) {
        MI_CpuClear8(&s_ui_mem, sizeof(CoopRmUi));
        s_ui_p = &s_ui_mem;
    }
    return 1;
}

/* ---- the bitmap */
/* (the host's: only the bottom 64 rows, four sprites from COOP_RM_HOST_VRAM,
   the lobby's own tiles below it untouched) */
#define COOP_RM_HOST_Y0     128
#define COOP_RM_HOST_VRAM   0x10000 /* (2D tile sprites reach 32 KB: the rest of bank D is free) */
static inline u16 *coop_rm_at(int x, int y) {
    if (s_rm_host)
        return (u16 *)(COOP_RM_VRAM + COOP_RM_HOST_VRAM + (((y - COOP_RM_HOST_Y0) >> 6) * 4 + (x >> 6)) * COOP_RM_BLOCK +
                       (((y & 63) << 6) + (x & 63)) * 2);
    return (u16 *)(COOP_RM_VRAM + ((y >> 6) * 4 + (x >> 6)) * COOP_RM_BLOCK + (((y & 63) << 6) + (x & 63)) * 2);
}
static inline int coop_rm_row_ok(int y) { return (u32)y < 192 && (!s_rm_host || y >= COOP_RM_HOST_Y0); }
static inline void coop_rm_px(int x, int y, u16 c) {
    if ((u32)x < 256 && coop_rm_row_ok(y))
        *coop_rm_at(x, y) = c;
}
static void coop_rm_fill(int x, int y, int w, int h, u16 c) {
    int i, j;
    for (j = y; j < y + h; j++) {
        if (!coop_rm_row_ok(j))
            continue;
        for (i = x; i < x + w;) {
            u16 *p;
            int run;
            if ((u32)i >= 256) {
                i++;
                continue;
            }
            p = coop_rm_at(i, j);
            run = 64 - (i & 63);
            if (run > x + w - i)
                run = x + w - i;
            i += run;
            while (run--)
                *p++ = c;
        }
    }
}
static void coop_rm_inset(int x, int y, int w, int h, u16 fill) {
    coop_rm_fill(x, y, w, h, fill);
    coop_rm_fill(x, y, w, 1, COOP_RM_BROWN);
    coop_rm_fill(x, y, 1, h, COOP_RM_BROWN);
    coop_rm_fill(x, y + h - 1, w, 1, COOP_RM_LIT);
    coop_rm_fill(x + w - 1, y, 1, h, COOP_RM_LIT);
}
static u16 coop_rm_rgb(u32 h) { return COOP_RM_C(h); }
static u16 coop_rm_light(u32 h) { /* 55 % towards white */
    u32 r = h >> 16 & 255, g = h >> 8 & 255, b = h & 255;
    r += (255 - r) * 55 / 100;
    g += (255 - g) * 55 / 100;
    b += (255 - b) * 55 / 100;
    return COOP_RM_C(r << 16 | g << 8 | b);
}

/* ---- the 16x16 font */
static int coop_rm_g16_px(const CoopRmGlyph *g, int x, int y) {
    u8 b = g->px[((y >> 3) * 2 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];
    return (x & 1) ? b >> 4 : b & 15;
}
static const CoopRmGlyph *coop_rm_g16(int c) {
    u8 s = s_rs.g16_slot[c & 255];
    return s == COOP_RM_NONE ? 0 : &s_g16[s];
}
/* a glyph drawn from its cell's column 0 to its last ink column (the mock-up's), pal[1..6] */
static int coop_rm_glyph16(int c, int x, int y, const u16 *pal) {
    const CoopRmGlyph *g = coop_rm_g16(c);
    int i, j, w;
    if (g == 0 || g->w == 0)
        return 0;
    w = g->l + g->w;
    for (j = 0; j < 16; j++)
        for (i = 0; i < w; i++) {
            int v = coop_rm_g16_px(g, i, j);
            if (v != 0 && v < 7)
                coop_rm_px(x + i, y + j, pal[v]);
        }
    return w;
}
static int coop_rm_width16(const u8 *t) {
    int i, x = 0;
    for (i = 0; t[i] != COOP_RM_END; i++) {
        const CoopRmGlyph *g = coop_rm_g16(t[i]);
        if (t[i] == COOP_RM_SPACE)
            x += 6;
        else if (g != 0 && g->w)
            x += g->l + g->w;
    }
    return x;
}
static void coop_rm_text16(const u8 *t, int cx, int y, const u16 *pal) {
    int i, x = cx - coop_rm_width16(t) / 2;
    for (i = 0; t[i] != COOP_RM_END; i++)
        x += t[i] == COOP_RM_SPACE ? 6 : coop_rm_glyph16(t[i], x, y, pal);
}

/* ---- the 8x16 font (in VRAM, the ROM's sheet: 32 tiles wide, a glyph 1x2 tiles) */
static int coop_rm_f8_px(int c, int x, int y) {
    const u8 *f = COOP_RM_VRAM + COOP_RM_FONT8_AT;
    int t = (c / 32) * 64 + c % 32 + (y >> 3) * 32;
    u16 h = *(const u16 *)(f + t * 32 + (y & 7) * 4 + ((x & 7) >> 2) * 2);
    return (h >> ((x & 3) * 4)) & 15;
}
static int coop_rm_sheet8_px(int sx, int sy) { /* the sheet's pixel (its A / B glyphs) */
    const u8 *f = COOP_RM_VRAM + COOP_RM_FONT8_AT;
    int t = (sy >> 3) * 32 + (sx >> 3);
    u16 h = *(const u16 *)(f + t * 32 + (sy & 7) * 4 + ((sx & 7) >> 2) * 2);
    return (h >> ((sx & 3) * 4)) & 15;
}
static int coop_rm_width8(const u8 *t, int n) {
    int i, x = 0;
    for (i = 0; i < n && t[i] != COOP_RM_END; i++)
        x += t[i] == COOP_RM_SPACE ? 4 : s_rs.w8[t[i]] + 1;
    return x - 1;
}
static int coop_rm_text8(const u8 *t, int n, int x, int y, u16 col) {
    int i, gx, gy;
    for (i = 0; i < n && t[i] != COOP_RM_END; i++) {
        int c = t[i], w = s_rs.w8[c];
        if (c == COOP_RM_SPACE) {
            x += 4;
            continue;
        }
        for (gy = 0; gy < 16; gy++)
            for (gx = 0; gx < w; gx++)
                if (coop_rm_f8_px(c, gx, gy))
                    coop_rm_px(x + gx, y + gy, col);
        x += w + 1;
    }
    return x;
}

/* ---- the wood (rooms_art.inc: 4bpp, row-major, low nibble first) */
#include "coop_native/rooms_art.inc"
static void coop_rm_art(const u8 *a, const u16 *pal, int w, int h, int x, int y, int rows) {
    int i, j;
    for (j = 0; j < h && j < rows; j++)
        for (i = 0; i < w; i++) {
            int k = j * w + i, v = (a[k >> 1] >> ((k & 1) * 4)) & 15;
            if (v)
                coop_rm_px(x + i, y + j, (u16)(pal[v] | 0x8000));
        }
}

/* ---- loading: the glyphs, icons and antenna out of the ROM's sheets (decoded in
   the bitmap's VRAM first, which is drawn over after) */
static void coop_rm_take16(const u8 *sheet, int c) {
    CoopRmGlyph *g;
    int t0, k, x, y, lo = -1, hi = -1;
    if (s_rs.g16_slot[c] != COOP_RM_NONE || s_rs.g16_n >= COOP_RM_G16_MAX || c == COOP_RM_SPACE)
        return;
    g = &s_g16[s_rs.g16_n];
    t0 = (c & 15) * 2 + (c >> 4) * 64;
    for (k = 0; k < 4; k++)
        MIi_CpuCopy32(sheet + (t0 + (k >> 1) * 32 + (k & 1)) * 32, g->px + k * 32, 32);
    for (x = 0; x < 16; x++)
        for (y = 0; y < 16; y++)
            if (coop_rm_g16_px(g, x, y)) {
                if (lo < 0)
                    lo = x;
                hi = x;
                break;
            }
    g->l = (u8)(lo < 0 ? 0 : lo);
    g->w = (u8)(lo < 0 ? 0 : hi - lo + 1);
    s_rs.g16_code[s_rs.g16_n] = (u8)c;
    s_rs.g16_slot[c] = s_rs.g16_n++;
}
/* a text's glyphs: an accented one the font lacks becomes its plain letter */
static void coop_rm_take_text(const u8 *sheet, u8 *t) {
    int i;
    for (i = 0; t[i] != COOP_RM_END; i++) {
        coop_rm_take16(sheet, t[i]);
        if (coop_rm_g16(t[i]) != 0 && coop_rm_g16(t[i])->w == 0 && coop_rm_plain(t[i]) != t[i]) {
            t[i] = (u8)coop_rm_plain(t[i]);
            coop_rm_take16(sheet, t[i]);
        }
    }
}
static int coop_rm_sheet_px(const u8 *s, int x, int y) { /* a 4bpp sheet 32 tiles wide */
    u16 h = *(const u16 *)(s + ((y >> 3) * 32 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 2) * 2);
    return (h >> ((x & 3) * 4)) & 15;
}
static void coop_rm_take_icon(const u8 *s, CoopRmIcon *ic, int x0, int y0, int w, int h) {
    int x, y, l = w, r = -1, t = h, b = -1;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (coop_rm_sheet_px(s, x0 + x, y0 + y)) {
                l = x < l ? x : l;
                r = x > r ? x : r;
                t = y < t ? y : t;
                b = y > b ? y : b;
            }
    if (r < 0) {
        ic->w = ic->h = 0;
        return;
    }
    ic->w = (u8)(r - l + 1);
    ic->h = (u8)(b - t + 1);
    for (y = 0; y < ic->h; y++)
        for (x = 0; x < ic->w; x++)
            ic->px[y * ic->w + x] = (u8)coop_rm_sheet_px(s, x0 + l + x, y0 + t + y);
}
static void coop_rm_load(void) {
    u8 *v = COOP_RM_VRAM;
    const CoopRmText *tx = &s_rm_text[s_rs.lang];
    u8 t[32];
    void *f;
    int i, x, y;
    for (i = 0; i < 256; i++)
        s_rs.g16_slot[i] = COOP_RM_NONE;
    s_rs.g16_n = 0;
    /* the 16x16 font: the letters A-H, the title's, "JOINING..."'s */
    f = load_file(COOP_RM_F_FONT16);
    if (f != 0) {
        decompress_lz16(f, v);
        deallocate(f);
        for (i = 0; i < 8; i++)
            coop_rm_take16(v, 10 + i);
        coop_rm_decode(t, tx->title, 30);
        coop_rm_take_text(v, t);
        coop_rm_decode(t, tx->joining, 30);
        coop_rm_take_text(v, t);
    }
    /* the life icons (2D sheet; OAM::LIFE_ICONS) and their palettes */
    f = load_file(COOP_RM_F_ICONS);
    if (f != 0) {
        decompress_lz16(f, v + 0x8000);
        deallocate(f);
        coop_rm_take_icon(v + 0x8000, &s_icon[0], 72, 24, 24, 24);
        coop_rm_take_icon(v + 0x8000, &s_icon[1], 96, 24, 24, 24);
        coop_rm_take_icon(v + 0x8000, &s_icon[2], 120, 24, 24, 24);
        coop_rm_take_icon(v + 0x8000, &s_icon[3], 144, 24, 24, 16);
    }
    f = load_file(COOP_RM_F_ICON_PAL);
    if (f != 0) {
        for (i = 0; i < 4; i++)
            for (x = 0; x < 16; x++)
                s_rs.pal_icon[i][x] = (u16)(((const u16 *)f)[(i + 1) * 16 + x] | 0x8000);
        deallocate(f);
    }
    /* the antenna: 0-1 bars in cee 10's row 8, 2-3 lit (coop_net.cpp's) */
    f = load_file(COOP_RM_F_ANT_PAL);
    if (f != 0) {
        for (x = 0; x < 16; x++)
            s_rs.pal_ant[x] = (u16)(((const u16 *)f)[8 * 16 + x] | 0x8000);
        deallocate(f);
    }
    f = load_file(COOP_RM_F_ANT);
    if (f != 0) {
        static u8 ax[4] = {160, 176, 192, 224};
        decompress_lz16(f, v + 0xa000);
        deallocate(f);
        for (i = 0; i < 4; i++) {
            for (y = 0; y < 16; y++)
                for (x = 0; x < 16; x++)
                    s_ant[i][y * 16 + x] = (u8)coop_rm_sheet_px(v + 0xa000, ax[i] + x, 32 + y);
            for (x = 0; x < 16; x++)
                s_ant_pal[i][x] = 0;
            s_ant_pal[i][15] = COOP_RM_C(0x000000);
            if (i < 2) {
                s_ant_pal[i][5] = s_rs.pal_ant[11];
                s_ant_pal[i][6] = s_rs.pal_ant[12];
                s_ant_pal[i][4] = s_rs.pal_ant[6];
                s_ant_pal[i][1] = s_rs.pal_ant[4];
            } else {
                s_ant_pal[i][5] = COOP_RM_C(0xfbfbfb);
                s_ant_pal[i][11] = COOP_RM_C(0x38b249);
                if (i == 2)
                    s_ant_pal[i][6] = s_rs.pal_ant[12];
            }
        }
    }
    /* the 8x16 font, kept in VRAM; its widths */
    f = load_file(COOP_RM_F_FONT8);
    if (f != 0) {
        MIi_CpuCopy32(f, v + COOP_RM_FONT8_AT, COOP_RM_FONT8_BYTES);
        deallocate(f);
    }
    for (i = 0; i < 256; i++) {
        int w = 0;
        for (x = 0; x < 8; x++)
            for (y = 0; y < 16; y++)
                if (coop_rm_f8_px(i, x, y)) {
                    w = x + 1;
                    break;
                }
        s_rs.w8[i] = (u8)w;
    }
    /* the 16x16 glyphs as tiles (name 768 + slot), "JOINING..."'s among them */
    for (i = 0; i < s_rs.g16_n; i++)
        MIi_CpuCopy32(s_g16[i].px, v + COOP_RM_TILES_AT + i * 128, 128);
    s_rs.pal_blue[0] = 0;
    for (i = 0; i < 6; i++)
        s_rs.pal_blue[1 + i] = COOP_RM_C(s_rm_blue_rgb[i]);
    for (i = 7; i < 16; i++)
        s_rs.pal_blue[i] = 0;
}

/* ---- "JOINING...": its letters placed (centred) */
static void coop_rm_wave_place(void) {
    u8 t[32];
    int i, x = 0, n = 0;
    coop_rm_decode(t, s_rm_text[s_rs.lang].joining, 30);
    for (i = 0; t[i] != COOP_RM_END; i++)
        if (coop_rm_g16(t[i]) != 0 && coop_rm_g16(t[i])->w == 0 && coop_rm_plain(t[i]) != t[i])
            t[i] = (u8)coop_rm_plain(t[i]);
    for (i = 0; t[i] != COOP_RM_END && n < COOP_RM_WAVE_MAX; i++) {
        const CoopRmGlyph *g = coop_rm_g16(t[i]);
        if (t[i] == COOP_RM_SPACE || g == 0 || g->w == 0) {
            x += 6;
            continue;
        }
        s_rs.wave_x[n] = (s16)(x - g->l);
        s_rs.wave_slot[n] = s_rs.g16_slot[t[i]];
        n++;
        x += g->w;
    }
    for (i = 0; i < n; i++)
        s_rs.wave_x[i] = (s16)(s_rs.wave_x[i] + (256 - x) / 2);
    s_rs.wave_n = (u8)n;
    coop_log(301, s_rs.lang, n, x);
}

/* ---- rows */
static void coop_rm_room_pal(int letter, u16 *pal) { /* the 16x16 font's blues in a room's colour */
    u32 h = s_rm_room_rgb[letter & 7];
    int k, ch;
    pal[1] = COOP_RM_C(0x000000);
    for (k = 0; k < 5; k++) {
        u32 o = 0;
        for (ch = 0; ch < 3; ch++) {
            s32 v = (s32)(h >> (16 - ch * 8) & 255), t = s_rm_steps[k];
            v = t > 0 ? v + (255 - v) * t / 100 : v * (100 + t) / 100;
            o |= (u32)(v < 0 ? 0 : v > 255 ? 255 : v) << (16 - ch * 8);
        }
        pal[2 + k] = COOP_RM_C(o);
    }
}
static void coop_rm_icon(int c, int seat, int x0, int y0) {
    const CoopRmIcon *ic = &s_icon[c & 3];
    int x, y;
    for (y = 0; y < ic->h; y++)
        for (x = 0; x < ic->w; x++) {
            int v = ic->px[y * ic->w + x];
            u16 col;
            if (v == 0)
                continue;
            col = s_rs.pal_icon[c & 3][v];
            if ((c & 3) == 3 && seat > 0)
                col = coop_colour_of(col, seat & 3);
            coop_rm_px(x0 + x, y0 + y, (u16)(col | 0x8000));
        }
}
static void coop_rm_row(int k, const CoopRoom *r) {
    int x = COOP_RM_LX, y = COOP_RM_LY + k * COOP_RM_LH, j, n, bx, w;
    u16 pal[8];
    u8 t[16];
    coop_rm_fill(x, y, COOP_RM_LW, COOP_RM_LH, 0);
    if (r == 0)
        return;
    coop_rm_inset(x, y, COOP_RM_LW, COOP_RM_LH, COOP_RM_PAPER);
    coop_rm_fill(x, y + COOP_RM_LH - 1, COOP_RM_LW, 1, COOP_RM_BROWN);
    coop_rm_fill(x + 1, y + 1, 4, COOP_RM_LH - 2, coop_rm_rgb(s_rm_room_rgb[r->letter & 7]));
    /* its letter */
    coop_rm_inset(x + 8, y + 4, 24, 24, COOP_RM_PAPER2);
    coop_rm_room_pal(r->letter, pal);
    {
        const CoopRmGlyph *g = coop_rm_g16(10 + r->letter % 8);
        int gw = g != 0 ? g->l + g->w : 16;
        coop_rm_glyph16(10 + (r->letter < 8 ? r->letter : r->letter % 8), x + 8 + (24 - gw + 1) / 2, y + 8, pal);
    }
    /* the host's name, cut to 56 px */
    for (j = n = 0; j < r->nameLen && n < 10; j++) {
        int c = coop_rm_code(r->name[j] < 0x100 ? r->name[j] : '?');
        if (c >= 0)
            t[n++] = (u8)c;
    }
    t[n] = COOP_RM_END;
    while (n > 0 && coop_rm_width8(t, n) > 56)
        t[--n] = COOP_RM_END;
    coop_rm_text8(t, n, x + 35, y + 7, COOP_RM_BROWN);
    /* who plays whom: a 24 px slot each, the host in front */
    bx = x + 92;
    coop_rm_inset(bx, y + 3, 100, 26, COOP_RM_PAPER2);
    for (j = r->n - 1; j >= 0; j--) {
        int c = r->who[j] == COOP_RM_NONE ? 3 : r->who[j] & 3;
        const CoopRmIcon *ic = &s_icon[c];
        coop_rm_icon(c, j, bx + 2 + j * 24 + (24 - ic->w) / 2, y + 4 + (24 - ic->h + 1) / 2);
    }
    /* n/4, the antenna */
    t[0] = (u8)r->n;
    t[1] = 78;
    t[2] = 4;
    t[3] = COOP_RM_END;
    coop_rm_text8(t, 3, x + 195, y + 6, COOP_RM_BROWN);
    w = r->sig & 3;
    for (j = 0; j < 256; j++) {
        int v = s_ant[w][j];
        if (v && s_ant_pal[w][v])
            coop_rm_px(x + 219 + (j & 15), y + 8 + (j >> 4), s_ant_pal[w][v]);
    }
}
static u32 coop_rm_row_key(const CoopRoom *r) {
    u32 k = 0x811c9dc5u;
    int i;
    if (r == 0)
        return 0;
    k = (k ^ r->letter) * 16777619u;
    k = (k ^ r->n) * 16777619u;
    k = (k ^ r->sig) * 16777619u;
    for (i = 0; i < 4; i++)
        k = (k ^ (i < r->n ? r->who[i] : 0xff)) * 16777619u;
    for (i = 0; i < 10; i++)
        k = (k ^ (i < r->nameLen ? r->name[i] : 0)) * 16777619u;
    return k | 1;
}

/* ---- the brackets (PictoChat's corner marks), gold that pulses */
static void coop_rm_br_make(void) {
    static s8 sx[4] = {1, -1, 1, -1}, sy[4] = {1, 1, -1, -1};
    int k, a, b, n = 0;
    for (k = 0; k < 4; k++) {
        int cx = sx[k] > 0 ? -4 : COOP_RM_LW + 3, cy = sy[k] > 0 ? -4 : COOP_RM_LH + 3;
        for (b = -1; b <= 8; b++)
            for (a = -1; a <= 8; a++) {
                int in = a >= 0 && b >= 0 && ((a < 8 && b < 2) || (a < 2 && b < 8)), edge = 0;
                if (!in) {
                    static s8 d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    int q;
                    for (q = 0; q < 4; q++) {
                        int aa = a + d[q][0], bb = b + d[q][1];
                        if (aa >= 0 && bb >= 0 && ((aa < 8 && bb < 2) || (aa < 2 && bb < 8)))
                            edge = 1;
                    }
                    if (!edge)
                        continue;
                }
                if (n < 400) {
                    s_br[n].dx = (s16)(cx + sx[k] * a);
                    s_br[n].dy = (s16)(cy + sy[k] * b);
                    s_br[n].dark = (u8)!in;
                    n++;
                }
            }
    }
    s_br_n = (u16)n;
}
static void coop_rm_br_erase(void) {
    int i, y;
    if (s_rs.br_row < 0)
        return;
    y = COOP_RM_LY + s_rs.br_row * COOP_RM_LH;
    for (i = 0; i < s_br_n; i++)
        coop_rm_px(COOP_RM_LX + s_br[i].dx, y + s_br[i].dy, s_rs.br_under[i]);
    s_rs.br_row = -1;
}
static u16 coop_rm_gold(void) {
    /* (255, 255 - 41k, 255 - 255k), k = .5 + .5 sin: a second a turn */
    s32 k = (FX32_ONE + FX_SinIdx((int)(s_rs.pulse * 65536 / 60) >> 4)) / 2; /* 0..4096 */
    u32 g = 255 - (41 * k >> 12), b = 255 - (255 * k >> 12);
    return COOP_RM_C(0xff0000 | g << 8 | b);
}
static void coop_rm_br_draw(int row, int fresh) {
    int i, y = COOP_RM_LY + row * COOP_RM_LH;
    u16 gold = coop_rm_gold();
    for (i = 0; i < s_br_n; i++) {
        int x = COOP_RM_LX + s_br[i].dx, yy = y + s_br[i].dy;
        if ((u32)x >= 256 || (u32)yy >= 192)
            continue;
        if (fresh)
            s_rs.br_under[i] = *coop_rm_at(x, yy);
        if (fresh || !s_br[i].dark)
            *coop_rm_at(x, yy) = s_br[i].dark ? COOP_RM_DARK : gold;
    }
    s_rs.br_row = (s8)row;
}

/* ---- the scroll bar (more than 4 rooms) */
static void coop_rm_bar(int n, int off) {
    int top = COOP_RM_LY, len = COOP_RM_ROWS * COOP_RM_LH, x = COOP_RM_BAR_X, th, ty, j;
    coop_rm_fill(x - 2, top - 1, 7, len + 2, 0);
    if (n <= COOP_RM_ROWS)
        return;
    coop_rm_fill(x - 1, top - 1, 5, len + 2, COOP_RM_DARK);
    coop_rm_art(s_rm_art_track, s_rm_art_track_pal, COOP_RM_ART_TRACK_W, COOP_RM_ART_TRACK_H, x, top, len);
    th = len * COOP_RM_ROWS / n;
    th = th < 12 ? 12 : th;
    ty = top + (len - th) * off / (n - COOP_RM_ROWS);
    coop_rm_fill(x - 2, ty, 7, th, COOP_RM_DARK);
    coop_rm_art(s_rm_art_thumb, s_rm_art_thumb_pal, COOP_RM_ART_THUMB_W, COOP_RM_ART_THUMB_H, x - 1, ty + 1, th - 2);
    for (j = ty + 1; j < ty + th - 1; j++) { /* its lit edge */
        u16 *p = coop_rm_at(x - 1, j), c = *p;
        u32 r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        r += (31 - r) * 55 / 100;
        g += (30 - (g < 30 ? g : 30)) * 55 / 100;
        b += (27 - (b < 27 ? b : 27)) * 55 / 100;
        *p = (u16)(0x8000 | r | g << 5 | b << 10);
    }
}

/* ---- the buttons: wood, the pad button's glyph, the label engraved */
static void coop_rm_button_w(int x, int y, int w, const u8 *art, const u16 *pal, u32 col, int glyph_x, const char *label) {
    u8 t[24];
    int n = coop_rm_decode(t, label, 20), tw, x0, gx, gy;
    coop_rm_fill(x, y, w, 21, 0);
    coop_rm_art(art, pal, w, 21, x, y, 21);
    tw = 14 + 3 + coop_rm_width8(t, n);
    x0 = x + (w - tw + 1) / 2;
    for (gy = 0; gy < 16; gy++)
        for (gx = 0; gx < 14; gx++)
            if (coop_rm_sheet8_px(glyph_x + gx, 112 + gy))
                coop_rm_px(x0 + gx, y + 1 + gy, COOP_RM_DARK);
    coop_rm_text8(t, n, x0 + 17, y + 1, coop_rm_light(col));
    coop_rm_text8(t, n, x0 + 17, y, COOP_RM_DARK);
}
static void coop_rm_button(int x, const u8 *art, const u16 *pal, u32 col, int glyph_x, const char *label) {
    coop_rm_button_w(x, COOP_RM_BTN_Y, 80, art, pal, col, glyph_x, label);
}
static void coop_rm_join_button(int lit) {
    if (s_rs.join_lit == lit)
        return;
    s_rs.join_lit = (s8)lit;
    if (lit)
        coop_rm_button(COOP_RM_JOIN_X, s_rm_art_join, s_rm_art_join_pal, COOP_RM_JOIN_GREEN, 162, s_rm_text[s_rs.lang].join);
    else
        coop_rm_button(COOP_RM_JOIN_X, s_rm_art_joinoff, s_rm_art_joinoff_pal, COOP_RM_JOIN_GREY, 162, s_rm_text[s_rs.lang].join);
}

/* ---- the screen up (two frames: the sprites hidden while the VRAM fills) */
extern "C" int get_language_index(void);
static void coop_rm_screen_up(void) {
    u8 t[32];
    int i, l = get_language_index();
    s_rs.lang = (u8)(l >= 0 && l < 5 ? l : 0);
    coop_rm_load();
    coop_rm_fill(0, 0, 256, 192, 0);
    coop_rm_decode(t, s_rm_text[s_rs.lang].title, 30);
    for (i = 0; t[i] != COOP_RM_END; i++)
        if (coop_rm_g16(t[i]) != 0 && coop_rm_g16(t[i])->w == 0 && coop_rm_plain(t[i]) != t[i])
            t[i] = (u8)coop_rm_plain(t[i]);
    coop_rm_text16(t, 128, 4, s_rs.pal_blue);
    coop_rm_button(COOP_RM_BACK_X, s_rm_art_back, s_rm_art_back_pal, COOP_RM_VS_RED, 178, s_rm_text[s_rs.lang].back);
    s_rs.join_lit = -1;
    s_rs.br_row = -1;
    s_rs.bar_key = 0;
    for (i = 0; i < COOP_RM_ROWS; i++)
        s_rs.row_key[i] = 0;
    coop_rm_br_make();
    s_rs.joining = 0;
    s_rs.wave_on = 0;
    s_rs.spin = 0;
    s_rs.still = 0;
    s_ui->live = 1;
}
static void coop_rm_screen_draw(void) {
    int k, n = s_room_n, drew = 0;
    u32 bk;
    if (!s_ui->live) /* (ov075 loaded again, its bss cleared: all of it again) */
        coop_rm_screen_up();
    if (s_rm_state == COOP_RM_JOINING || s_rm_state == COOP_RM_JOINED) {
        /* JOIN pressed: the parchment and "JOINING..." alone (the room can't change now) */
        if (!s_rs.joining) {
            s_rs.joining = 1;
            coop_rm_fill(0, 0, 256, 192, 0);
            coop_rm_wave_place();
            s_rs.spin = 0;
            s_rs.still = 0;
            s_rs.br_row = -1;
        }
        s_rs.wave_on = 1;
        return;
    }
    if (s_rs.joining) /* (a join that never linked: the list again) */
        coop_rm_screen_up();
    coop_rm_join_button(n > 0);
    s_rs.wave_on = 0; /* (no room: the title over the empty list, no other text) */
    if (s_off > n - COOP_RM_ROWS)
        s_off = (s8)(n - COOP_RM_ROWS);
    if (s_off < 0)
        s_off = 0;
    {
        int dirty = 0, row = s_sel - s_off, left = 0;
        u32 keys[COOP_RM_ROWS];
        for (k = 0; k < COOP_RM_ROWS; k++) {
            int i = s_off + k;
            keys[k] = i < n ? coop_rm_row_key(&s_room[s_room_order[i]]) ^ (u32)i << 24 : 0;
            if (keys[k] != s_rs.row_key[k])
                dirty = 1;
        }
        if (n == 0 || row < 0 || row >= COOP_RM_ROWS)
            row = -1;
        if (dirty || row != s_rs.br_row) {
            /* one row a frame (4 at once, a scroll, took more than a frame: a lag frame) */
            coop_rm_br_erase();
            for (k = 0; k < COOP_RM_ROWS; k++)
                if (keys[k] != s_rs.row_key[k]) {
                    int i = s_off + k;
                    s_rs.row_key[k] = keys[k];
                    coop_rm_row(k, i < n ? &s_room[s_room_order[i]] : 0);
                    drew = 1;
                    break;
                }
            for (k = 0; k < COOP_RM_ROWS; k++)
                if (keys[k] != s_rs.row_key[k])
                    left = 1;
            if (row >= 0 && !left)
                coop_rm_br_draw(row, 1);
        } else if (row >= 0) {
            coop_rm_br_draw(row, 0); /* (the pulse) */
        }
    }
    bk = n > COOP_RM_ROWS ? (u32)(n << 8 | s_off) : 1;
    if (bk != s_rs.bar_key && !drew) { /* (the bar in a frame of its own too) */
        s_rs.bar_key = bk;
        coop_rm_bar(n, s_off);
    }
    s_rs.pulse = (u16)((s_rs.pulse + 1) % 60);
}

/* ---- each vblank, after the scene's (graph callback 3): our OAM, the mode */
static int coop_rooms_gc_3(void *self) {
    int i, r = s_entry_gc_cb3 != 0 ? ((int (*)(void *))s_entry_gc_cb3)(self) : 1;
    u16 *o = s_rs.oam;
    int n = 0;
    if (s_rs_on == 0)
        return r;
    if (s_rm_host) { /* the host's buttons: four 64x64 bitmap sprites at the bottom, in the lobby's last OAM slots */
        if (s_rs_on == 2) {
            for (i = 0; i < 4; i++) {
                volatile u16 *e = COOP_RM_OAM + (COOP_RM_OAM_N - 4 + i) * 4;
                e[0] = (u16)(COOP_RM_HOST_Y0 | 3 << 10);
                e[1] = (u16)((i * 64) | 3 << 14);
                e[2] = (u16)((COOP_RM_HOST_VRAM / 128 + i * (COOP_RM_BLOCK / 128)) | 15 << 12);
            }
            /* (bitmap sprites 1D, 128-byte steps; the lobby's tile sprites stay 2D) */
            REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~((1u << 5) | (1u << 6) | (1u << 22))) | (1u << 6);
        }
        return r;
    }
    if (s_rs_on == 1) { /* the VRAM fills: no sprite this frame */
        REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~COOP_RM_DISP_PLANES) | ((u32)GX_PLANEMASK_BG3 << 8);
        return r;
    }
    if (s_rs.wave_on) { /* "JOINING...", along its wave (dScMB_c's: 45 degrees a letter, then still) */
        int any = 0;
        for (i = 0; i < s_rs.wave_n; i++) {
            s32 a = s_rs.spin - i * (0x10000 / 8);
            int y = COOP_RM_WAVE_Y;
            if (!s_rs.still && a >= 0 && a < 0x10000) {
                y += FX_SinIdx((int)(a >> 4)) >> 10;
                any = 1;
            }
            o[n * 4 + 0] = (u16)(y & 255);
            o[n * 4 + 1] = (u16)((s_rs.wave_x[i] & 511) | 0x4000);
            o[n * 4 + 2] = (u16)((COOP_RM_TILE_NAME + s_rs.wave_slot[i]) | COOP_RM_WAVE_PAL << 12);
            n++;
        }
        if (s_rs.still) {
            s_rs.still--;
        } else {
            s_rs.spin += 0x400;
            if (!any) {
                s_rs.still = 120;
                s_rs.spin = 0;
            }
        }
    }
    for (i = 0; i < 12; i++, n++) { /* the bitmap: 12 sprites 64x64, alpha 15 */
        o[n * 4 + 0] = (u16)(((i >> 2) * 64) | 3 << 10);
        o[n * 4 + 1] = (u16)(((i & 3) * 64) | 3 << 14);
        o[n * 4 + 2] = (u16)((i * (COOP_RM_BLOCK / 128)) | 15 << 12);
    }
    for (; n < COOP_RM_OAM_N; n++) {
        o[n * 4 + 0] = 0x200;
        o[n * 4 + 1] = 0;
        o[n * 4 + 2] = 0;
    }
    for (i = 0; i < COOP_RM_OAM_N * 4; i++)
        if ((i & 3) != 3)
            COOP_RM_OAM[i] = o[i];
    for (i = 0; i < 16; i++)
        COOP_RM_OBJ_PLTT[COOP_RM_WAVE_PAL * 16 + i] = s_rs.pal_blue[i];
    REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~(COOP_RM_DISP_PLANES | COOP_RM_DISP_MASK)) | COOP_RM_PLANES | COOP_RM_DISP_VAL;
    return r;
}
#pragma section coop_rmui end
/* the scene's graph callback: our copy of its vtable, slot 1 lobby.inc's
   (the YOU ARE face), slot 3 ours (lobby.inc coop_entry_gc_hook) */
static void coop_rm_screen_off(void) { /* (resident: the tick's, ov075 maybe gone) */
    OSIntrMode e;
    if (s_rs_on == 0)
        return;
    e = OS_DisableInterrupts();
    s_rs_on = 0;
    REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~COOP_RM_DISP_MASK) | (s_rs_disp & COOP_RM_DISP_MASK);
    s_rm_host = 0;
    OS_RestoreInterrupts(e);
    s_ui_p = 0;
}

/* ---- the guest's browsing (coop_lobby_link_x first, each frame): 1 while
   the lobby's own link step must wait */
extern dScEntry_c::VsStepSet s_entry_recruit_steps;
#pragma section coop_rmui begin
static void coop_rm_place(dScEntry_c *s, int n) { /* the hovered room's line-up, at once */
    dEntObj_c *e = s->m_ent_obj;
    int p;
    g_link_posted_player_count = (u8)n;
    for (p = 0; p < 4; p++) {
        g_session_slot_present[p] = (u8)(p < n);
        g_session_slot_rank[p] = (s8)(p < n ? p : -1);
    }
    g_session_player_count = (u8)n;
    if (e == 0)
        return;
    for (p = 0; p < 4; p++) {
        VsEntryPlayer *f = &e->m_players[p];
        int x = e->get_standing_x(p);
        if (f->m_position.x != x || f->m_target_pos.x != x) {
            f->m_position.x = x;
            f->m_target_pos.x = x;
            f->m_angle_y = 0;
            f->start_idle();
        }
    }
    e->m_player_count = (u8)n; /* (no "appended" sound) */
}
/* (the hovered room's: ov075 too, coop_anim.cpp's figures ask it there) */
static const CoopRoom *coop_rm_hovered(void) {
    return s_room_n > 0 && s_sel >= 0 && s_sel < s_room_n ? &s_room[s_room_order[s_sel]] : 0;
}
extern "C" int coop_rooms_preview(int p, int *c, int *nc) {
    const CoopRoom *r;
    if (s_rm_state != COOP_RM_BROWSE && s_rm_state != COOP_RM_JOINING)
        return 0;
    r = coop_rm_hovered();
    *c = 3;
    *nc = 0;
    if (r != 0 && p < r->n && r->who[p] != COOP_RM_NONE) {
        *c = r->who[p] & 3;
        *nc = *c != 3 && (r->who[p] & COOP_RM_WHO_CAPLESS) != 0;
    }
    return 1;
}
static void coop_rm_select(int i) {
    const CoopRoom *r;
    if (s_room_n == 0)
        return;
    i = i < 0 ? 0 : i >= s_room_n ? s_room_n - 1 : i;
    if (i != s_sel)
        sound_play_bank2_2_d(NCS_SE_SYS_CURSOR);
    s_sel = (s8)i;
    s_sel_had = 2; /* (the player's choice: followed from now on) */
    if (s_off > s_sel)
        s_off = s_sel;
    if (s_off < s_sel - COOP_RM_ROWS + 1)
        s_off = (s8)(s_sel - COOP_RM_ROWS + 1);
    r = coop_rm_hovered();
    if (r != 0)
        MI_CpuCopy8(r->mac, s_sel_mac, 6);
}
static void coop_rm_join(void) {
    const CoopRoom *r = coop_rm_hovered();
    if (r == 0 || r->n >= COOP_MAX_PLAYERS) {
        sound_play_bank2_2_d(NCS_SE_SYS_BUZZER);
        return;
    }
    sound_play_bank2_2_d(NCS_SE_SYS_DECIDE);
    MI_CpuCopy8(r->mac, s_rm_join_mac, 6);
    s_rm_join_heard = 0;
    s_rm_join_quiet = 0;
    s_rm_join_armed = 1;
    s_rm_join_t = 0;
    s_rm_state = COOP_RM_JOINING;
    coop_log(302, r->letter, r->n, 0);
}
static void coop_rm_back(void) {
    sound_play_bank2_2_d(NCS_SE_SYS_DECIDE);
    s_rm_state = COOP_RM_OFF;
    s_rm_join_armed = 0;
    coop_rm_screen_off();
    session_leave();
    coop_stop();
    dScene_c::start_scene_fade(1, 0, S16_MAX);
}
static void coop_rm_input(void) {
    u16 k = g_local_input_record.keys, down = (u16)(k & ~s_prev_keys);
    u16 tch = g_local_input_record.touch.touch, tap = (u16)(tch && !s_prev_touch);
    int tx = g_local_input_record.touch.x, ty = g_local_input_record.touch.y;
    s_prev_keys = k;
    s_prev_touch = tch;
    if (s_rm_state != COOP_RM_BROWSE)
        return;
    if (k & (PAD_KEY_UP | PAD_KEY_DOWN)) { /* held: again every 6 frames after 20 */
        if (down & (PAD_KEY_UP | PAD_KEY_DOWN))
            s_rep_t = 0;
        else if (++s_rep_t >= 20) {
            s_rep_t = 14;
            down |= k & (PAD_KEY_UP | PAD_KEY_DOWN);
        }
    }
    if (down & PAD_KEY_UP)
        coop_rm_select(s_sel - 1);
    else if (down & PAD_KEY_DOWN)
        coop_rm_select(s_sel + 1);
    if (tap) {
        if (ty >= COOP_RM_LY && ty < COOP_RM_LY + COOP_RM_ROWS * COOP_RM_LH && tx >= COOP_RM_LX && tx < COOP_RM_LX + COOP_RM_LW) {
            int i = s_off + (ty - COOP_RM_LY) / COOP_RM_LH;
            if (i < s_room_n) {
                if (i == s_sel)
                    down |= PAD_BUTTON_A; /* (a tap on the chosen room joins it) */
                else
                    coop_rm_select(i);
            }
        } else if (ty >= COOP_RM_BTN_Y && ty < COOP_RM_BTN_Y + 21) {
            if (tx >= COOP_RM_BACK_X && tx < COOP_RM_BACK_X + 80)
                down |= PAD_BUTTON_B;
            else if (tx >= COOP_RM_JOIN_X && tx < COOP_RM_JOIN_X + 80)
                down |= PAD_BUTTON_A;
        } else if (s_room_n > COOP_RM_ROWS && tx >= COOP_RM_BAR_X - 3 && tx < COOP_RM_BAR_X + 6 && ty >= COOP_RM_LY &&
                   ty < COOP_RM_LY + COOP_RM_ROWS * COOP_RM_LH) {
            coop_rm_select(s_sel + (ty < COOP_RM_LY + COOP_RM_ROWS * COOP_RM_LH / 2 ? -COOP_RM_ROWS : COOP_RM_ROWS));
        }
    }
    if (down & PAD_BUTTON_B)
        coop_rm_back();
    else if (down & PAD_BUTTON_A)
        coop_rm_join();
}
#pragma section coop_rmui end
static void coop_rm_reset_done(void *arg) { /* (WM callback: WM_Reset of a join that never linked) */
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    (void)arg;
    if (rt != 0 && rt->wmState == COOP_WM_INITING)
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
}
#pragma section coop_rmui begin
/* the choice: room A (the first one) until the player moves, then by MAC across list changes */
static void coop_rm_follow(void) {
    int i;
    if (s_room_n == 0) {
        s_sel_had = 0;
        s_sel = 0;
        return;
    }
    if (s_sel_had < 2) { /* (not moved yet: the first room, A, whatever came first) */
        s_sel_had = 1;
        s_sel = 0;
        s_off = 0;
        MI_CpuCopy8(s_room[s_room_order[0]].mac, s_sel_mac, 6);
        return;
    }
    for (i = 0; i < s_room_n; i++)
        if (coop_rm_mac_eq(s_room[s_room_order[i]].mac, s_sel_mac)) {
            s_sel = (s8)i;
            break;
        }
    if (i == s_room_n) { /* (gone: the next one) */
        s_sel = (s8)(s_sel >= s_room_n ? s_room_n - 1 : s_sel);
        MI_CpuCopy8(s_room[s_room_order[s_sel]].mac, s_sel_mac, 6);
    }
    if (s_off > s_sel)
        s_off = s_sel;
    if (s_off < s_sel - COOP_RM_ROWS + 1)
        s_off = (s8)(s_sel - COOP_RM_ROWS + 1);
}
static void coop_entry_gc_hook(void); /* (lobby.inc) */
static u8 s_rm_hang; /* (frames its JOIN's radio has been half way: COOP_RM_JOIN_HANG) */
/* (the entry scene up: ov075 loaded) */
static int coop_rm_browse_ui(CoopRuntime *rt, dScEntry_c *s, int linked) {
    int i;
    for (i = 0; i < 4; i++) { /* the lobby takes no keys of ours */
        g_player_input_records[i].keys = 0;
        g_player_input_records[i].touch.touch = 0;
    }
    if (s_rm_state == COOP_RM_JOINING && linked) {
        s_rm_state = COOP_RM_JOINED;
        s_joined_t = 0;
        s_rm_join_armed = 0;
        coop_log(303, rt->localAid, rt->connectedMask, 0);
        return 0;
    }
    if (s_rm_state == COOP_RM_JOINING) { /* its room's beacons, while the scans look for it (COOP_RM_JOIN_GONE) */
        if (s_rm_join_heard) {
            s_rm_join_heard = 0;
            s_rm_join_quiet = 0;
        } else if (rt->wmState == COOP_WM_CHILD_SCAN || rt->wmState == COOP_WM_CHILD_SCAN_RETRY) {
            s_rm_join_quiet++;
        }
    }
    if (s_rm_state == COOP_RM_JOINING && (rt->wmState == COOP_WM_CHILD_ENDSCAN || rt->wmState == COOP_WM_CHILD_CONNECT)) {
        if (++s_rm_hang >= COOP_RM_JOIN_HANG) { /* (COOP_RM_JOIN_HANG: the radio reset, the JOIN goes on) */
            s_rm_hang = 0;
            coop_log(306, rt->wmState, s_rm_join_t, 0); /* 306 a JOIN's radio that hung half way (its state): reset */
            rt->connectedMask = 0;
            rt->wmState = COOP_WM_INITING;
            if (WM_Reset(coop_rm_reset_done) != WM_ERRCODE_OPERATING)
                rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        }
    } else {
        s_rm_hang = 0;
    }
    if (s_rm_state == COOP_RM_JOINING &&
        (s_rm_join_quiet >= COOP_RM_JOIN_GONE ||
         ++s_rm_join_t >= (rt->wmState >= COOP_WM_CHILD_MP && (rt->connectedMask & (1u << rt->localAid)) && rt->localAid != 0
                               ? COOP_RM_JOIN_WAIT_IN : COOP_RM_JOIN_WAIT))) { /* never linked: choose again */
        int gone = s_rm_join_quiet >= COOP_RM_JOIN_GONE;
        s_rm_state = COOP_RM_BROWSE;
        s_rm_join_armed = 0;
        coop_log(304, rt->wmState, rt->connectedMask, gone); /* 304 a join that never linked: the radio's state then (1: its room closed) */
        if (gone) /* (its row out at the next ageing, coop_rooms_age: no A again on a room gone) */
            for (i = 0; i < COOP_RM_MAX; i++)
                if (s_room[i].used && coop_rm_mac_eq(s_rm_join_mac, s_room[i].mac))
                    s_room[i].age = COOP_RM_AGE_OUT;
        if (rt->wmState >= COOP_WM_CHILD_ENDSCAN && rt->wmState <= COOP_WM_RUNNING) {
            /* (connected or half way: back to the scan, else the list stays empty) */
            rt->connectedMask = 0;
            rt->wmState = COOP_WM_INITING;
            if (WM_Reset(coop_rm_reset_done) != WM_ERRCODE_OPERATING)
                rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        }
        sound_play_bank2_2_d(NCS_SE_SYS_BUZZER);
    }
    /* another version's host and none of ours: its error (coop_error.cpp) */
    if (s_bad_seen && s_room_n == 0) {
        if (++s_bad_t >= COOP_RM_BAD_VER_AT) {
            s_bad_t = 0;
            coop_rm_screen_off();          /* (first, as BACK's: s_rs_on 0 again, or the next JOIN skips its screen's start) */
            coop_error_version(s_bad_ver); /* (x63: back with A, the title at the next frame) */
            return 1;                      /* (nothing more of the rooms: the radio is down) */
        }
    } else {
        s_bad_t = 0;
    }
    coop_rm_follow();
    coop_rm_input();
    if (s_rm_state == COOP_RM_OFF)
        return 1;
    {
        const CoopRoom *r = coop_rm_hovered();
        coop_rm_place(s, r != 0 ? r->n : 1);
    }
    /* the screen, from the recruit step on (its sheets loaded by then) */
    if (s_rs_on == 0 && coop_same_step(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot) &&
        coop_rm_ui_take()) {
        coop_entry_gc_hook();
        s_rs_disp = REG_DISPCNT_SUB;
        s_rs_on = 1;
    } else if (s_rs_on == 1) {
        coop_rm_screen_up();
        s_rs_on = 2;
    } else if (s_rs_on == 2) {
        coop_entry_gc_hook(); /* (a reloaded overlay puts the scene's vtable back) */
        coop_rm_screen_draw();
    }
    return 1;
}
/* ---- the host's lobby (after HOST): the lobby's own screen, its "TOUCH TO
   START" bar under our two planks, BACK (B) and CONTINUE (A). The host waits
   there until CONTINUE, which waits for the players still walking in; BACK
   takes its room down and goes back to the title, as a guest's BACK. */
#define COOP_HP_W      112
#define COOP_HP_Y      158 /* on the bar (y 152-185) */
#define COOP_HP_BACK_X 12
#define COOP_HP_GO_X   132
#define REG_BG2CNT_SUB (*(volatile u16 *)0x0400100C)
#define REG_BG0CNT_SUB (*(volatile u16 *)0x04001008)
/* the lobby's "TOUCH TO START" off (rows 19-23 of sub BG2, the bar, GAMESTART_P,
   and of BG0, its words; both text 32x32): the host's planks there, a guest
   can't use it */
static void coop_rm_bar_hide(void) {
    int b, i;
    for (b = 0; b < 2; b++) {
        u16 *scr = (u16 *)(0x06200000 + (((b ? REG_BG2CNT_SUB : REG_BG0CNT_SUB) >> 8) & 31) * 0x800);
        for (i = 19 * 32; i < 24 * 32; i++)
            scr[i] = 0;
    }
}
static void coop_hp_draw(void) {
    coop_rm_fill(0, COOP_RM_HOST_Y0, 256, 192 - COOP_RM_HOST_Y0, 0);
    coop_rm_button_w(COOP_HP_BACK_X, COOP_HP_Y, COOP_HP_W, s_rm_art_quit, s_rm_art_quit_pal, COOP_RM_VS_RED, 178, s_rm_text[s_rs.lang].back);
    coop_rm_button_w(COOP_HP_GO_X, COOP_HP_Y, COOP_HP_W, s_rm_art_go, s_rm_art_go_pal, COOP_RM_JOIN_GREEN, 162, s_hp_go[s_rs.lang]);
}
static void coop_hp_up(void) {
    int l = get_language_index(), i, x, y;
    void *f;
    s_rs.lang = (u8)(l >= 0 && l < 5 ? l : 0);
    f = load_file(COOP_RM_F_FONT8); /* (the 8x16 font only: the lobby's tiles are below COOP_RM_HOST_VRAM) */
    if (f != 0) {
        MIi_CpuCopy32(f, COOP_RM_VRAM + COOP_RM_FONT8_AT, COOP_RM_FONT8_BYTES);
        deallocate(f);
    }
    for (i = 0; i < 256; i++) {
        int w = 0;
        for (x = 0; x < 8; x++)
            for (y = 0; y < 16; y++)
                if (coop_rm_f8_px(i, x, y)) {
                    w = x + 1;
                    break;
                }
        s_rs.w8[i] = (u8)w;
    }
    coop_hp_draw();
    s_ui->live = 1;
}
static int coop_hp_hit(int tx, int ty, int x) {
    return ty >= COOP_HP_Y - 4 && ty < COOP_HP_Y + 25 && tx >= x && tx < x + COOP_HP_W;
}
static void coop_hp_frame(CoopRuntime *rt, int block) {
    u16 k = g_local_input_record.keys, down = (u16)(k & ~s_prev_keys);
    u16 tch = g_local_input_record.touch.touch, tap = (u16)(tch && !s_prev_touch);
    int tx = g_local_input_record.touch.x, ty = g_local_input_record.touch.y, i;
    s_prev_keys = k;
    s_prev_touch = tch;
    for (i = 0; i < 4; i++) { /* the lobby's own start (its bar, START) is ours now */
        g_player_input_records[i].keys = 0;
        g_player_input_records[i].touch.touch = 0;
    }
    if (s_rs_on == 0) {
        if (!coop_rm_ui_take())
            return;
        coop_entry_gc_hook();
        s_rs_disp = REG_DISPCNT_SUB;
        s_rm_host = 1;
        s_rs_on = 1;
        s_rs.hp_go = 0;
        return;
    }
    coop_entry_gc_hook(); /* (a reloaded overlay puts the scene's vtable back) */
    if (s_rs_on == 1 || !s_ui->live) {
        coop_hp_up();
        s_rs_on = 2;
    }
    coop_rm_bar_hide();
    if (s_rs.hp_go) {
        if (s_rs.hp_go == 1 && !block) {
            s_rs.hp_go = 2;
            rt->started = 1; /* (coop_lobby_link: YOU ARE for everyone half a second later) */
            rt->solo = 0;
            rt->goDelay = 0;
            coop_log(305, rt->connectedMask, 0, 0);
        }
        return;
    }
    if ((down & PAD_BUTTON_B) || (tap && coop_hp_hit(tx, ty, COOP_HP_BACK_X))) {
        coop_log(305, rt->connectedMask, 1, 0);
        coop_rm_back(); /* (the link down: the guests' CONNECTION LOST, the room gone) */
    } else if ((down & (PAD_BUTTON_A | PAD_BUTTON_START)) || (tap && coop_hp_hit(tx, ty, COOP_HP_GO_X))) {
        sound_play_bank2_2_d(NCS_SE_SYS_DECIDE);
        s_rs.hp_go = 1;
    }
}
#pragma section coop_rmui end
static int coop_rooms_browse(void) {
    CoopRuntime *rt = COOP_RM_RT;
    dScEntry_c *s = coop_entry_scene();
    int linked;
    if (s_rm_state == COOP_RM_OFF)
        return 0;
    if (rt == 0 || !rt->active || rt->isHost || s == 0) {
        s_rm_state = COOP_RM_OFF;
        coop_rm_screen_off();
        return 0;
    }
    linked = coop_peer_linked() && (rt->connectedMask & 1) && rt->peers[0].magic != 0;
    if (s_rm_state == COOP_RM_JOINED) {
        /* the lobby's steps again; our screen until "YOU ARE" */
        if (rt->introFrames || coop_intro_scene() != 0) {
            s_rm_state = COOP_RM_OFF;
            coop_rm_screen_off();
            return 0;
        }
        if (s_joined_t < 0xffff)
            s_joined_t++;
        /* a room still in its lobby: JOINING... was the link's wait, now our
           walk in and the lobby with the others until the host starts */
        if (s_rs_on != 0 && !rt->hostStarted && s_joined_t >= 2)
            coop_rm_screen_off();
        if (s_rs_on == 2)
            coop_rm_screen_draw();
        return 0;
    }
    coop_tick();
    if (rt->autoStart || s_rm_state == COOP_RM_OFF) /* (BACK) */
        return 1;
    return coop_rm_browse_ui(rt, s, linked);
}
#pragma section coop_rmui begin
/* (issue #61) a guest's arrival (lobby.inc): once the figures it will seat
   wear their looks (coop_lobby_mario_x: l->done), or after t frames (a
   figure never known stays the lobby's Yoshi, as before). With no lobby
   files of ours, its Yoshis stay: nothing to wait for. */
static int coop_rm_dressed(int t) {
    const CoopLobby *l = coop_get_sync()->lobby;
    int p;
    if (t >= COOP_JOIN_DRESS_MAX)
        return 1;
    if (l == 0)
        return 0;
    for (p = 0; p < g_link_posted_player_count; p++)
        if (!l->done[p & 3])
            return 0;
    return 1;
}
/* the joiner's walk: "YOU ARE" (coop_lobby_link's go) once every figure stands (dead, l71: ov075's, its caller's
   coop_entry_scene() first) */
static int coop_rooms_walking(dScEntry_c *s) {
    int p;
    if (s_rm_state != COOP_RM_JOINED || s == 0 || s->m_ent_obj == 0)
        return 0;
    if (s_joined_t < 20 || !s_join_ok) /* (lobby.inc: its arrival, its figures dressed first) */
        return 1;
    if (g_session_player_count != g_link_posted_player_count)
        return 1;
    for (p = 0; p < 4; p++) {
        const VsEntryPlayer *f = &s->m_ent_obj->m_players[p];
        if (f->m_move_state != VsEntryPlayer::MOTION_IDLE || f->m_target_pos.x != s->m_ent_obj->get_standing_x(p))
            return 1;
    }
    return 0;
}
static int coop_rooms_screen_on(void) { return s_rs_on != 0; } /* (lobby.inc's, ov075) */
static void coop_rooms_host_frame(int block) {
    coop_hp_frame(COOP_RM_RT, block);
}
#pragma section coop_rmui end
static int coop_rm_screen_is_on(void) { return s_rs_on != 0; }
