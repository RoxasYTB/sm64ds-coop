/* sm64ds-coop: the link runtime (mods/Link.cpp), shared with mods/extra
   (its send state, for the world transfer). Layout only, no code. */
#ifndef SM64DS_COOP_RT_H
#define SM64DS_COOP_RT_H
#include "coop.h"
enum CoopWmState {
    COOP_WM_IDLE = 0,
    COOP_WM_INITING,
    COOP_WM_HOST_SETPARAM,
    COOP_WM_HOST_PARENT,
    COOP_WM_HOST_MP,
    COOP_WM_CHILD_SCAN,
    COOP_WM_CHILD_SCAN_RETRY,
    COOP_WM_CHILD_ENDSCAN,
    COOP_WM_CHILD_CONNECT,
    COOP_WM_CHILD_MP,
    COOP_WM_RUNNING
};

/* the WM buffers' sizes (32-byte multiples) */
#define COOP_WM_BUF_BYTES          0x1300
#define COOP_WM_SEND_BYTES         0x240 /* >= the 512-byte parent / 508-byte child packet + WM header */
#define COOP_WM_RECV_BYTES         0x4c0 /* 2 x (512 + headers), 32-rounded */
#define COOP_WM_PARENT_PARAM_BYTES 0x40
#define COOP_WM_SCAN_PARAM_BYTES   0x20
#define COOP_WM_BSS_BYTES          0xc0
#define COOP_WM_TX_BYTES           0x200
#define COOP_SAVED_FILE_BYTES      0x44 /* sizeof g_save_block.file */
typedef struct CoopRuntime {
    /* 32-byte aligned WM DMA buffers (struct itself is allocated 32-byte aligned) */
    u8 wmBuf[COOP_WM_BUF_BYTES];
    u8 sendBuf[COOP_WM_SEND_BYTES];
    u8 recv_buf[COOP_WM_RECV_BYTES];
    u8 parentParamBuf[COOP_WM_PARENT_PARAM_BYTES];
    u8 scanParamBuf[COOP_WM_SCAN_PARAM_BYTES];
    u8 scanBssBuf[COOP_WM_BSS_BYTES];
    u8 connectBssBuf[COOP_WM_BSS_BYTES];
    u8 txBuf[COOP_WM_TX_BYTES];

    volatile u8 active;
    volatile u8 isHost;
    volatile u8 wmState;
    volatile u8 localAid;
    volatile u8 connectedMask;
    volatile u8 sendBusy;
    volatile u8 scanChanIdx;
    volatile u8 saveSelectGreen;
    u16 broadcastSeq;
    u16 sendCooldown;

    CoopPlayerState localState;
    CoopPlayerState peers[COOP_MAX_PLAYERS];
    CoopParentBroadcast broadcast;
    u8 dbgTick;
    u8 rxAge; /* coop_tick calls since the last peer packet (saturates) */
    u8 started;     /* host: TOUCH TO START pressed in the lobby */
    u8 hostStarted; /* guest: the host's started bit (bit 7 of its broadcast mask) */
    u8 inLobby;     /* coop_enter_lobby already ran (the menu repeats its result) */
    u8 autoStart;   /* 1: the title menu starts the adventure at once */
    u8 goDelay;     /* frames since the lobby was told to start */
    u8 askState;    /* 1: COMMENCER touched with friends, 2: prompt open */
    u8 askTimer;
    u8 solo;        /* started alone: drop the link once in the castle */
    u8 promptOpen;  /* the start prompt is up: leave its text alone */
    u8 prevTouch;
    u8 savedActive;
    u8 savedFile[COOP_SAVED_FILE_BYTES]; /* g_save_block.file when the lobby started the game */
    u32 slot0Sum;   /* checksum of the slot-0 name last drawn */
    u8 hostAsking;  /* guest: the host's start prompt is open (bit 6) */
    u8 introFrames; /* frames on the "YOU ARE" screen (0: not there) */
    u8 lobbyFrames; /* link steps since the lobby opened (slot 0 redraw waits) */
    u16 remoteHeld[COOP_MAX_PLAYERS]; /* last held keys applied per peer */
    u8 remoteSeq[COOP_MAX_PLAYERS];   /* last input seq applied per peer */
    u8 remoteEv[COOP_MAX_PLAYERS];    /* last event seq applied per peer */
    u32 dbg[4];
    CoopSync sync;
    CoopEnemyBlock rxEnemies;
    CoopEnemyBlock txEnemies; /* child: its own block */
    u8 four;        /* the 4-player mode (COOP_GGID4_LO, compact packets: mods/extra/coop_four.cpp) */
    u8 fin;         /* (in its padding) the ending's heroes, told with the Grand Star's take: 0x80, its taker's aid << 4,
                       their aids' mask (coop_world/w_fin.inc) */
    u8 finCh;       /* (the same) their characters then, two bits an aid: the credits' farewell has them again, whoever left since */
} CoopRuntime;
#ifdef __cplusplus
extern "C" {
#endif
void coop_char_doors(CoopRuntime *rt);  /* the castle's character doors, from the other's character */
void coop_char_doors_x(CoopRuntime *rt); /* the same, outside courses only (coop_native.cpp) */
#ifdef __cplusplus
}
#endif
#endif
