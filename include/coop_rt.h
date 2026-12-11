/* sm64ds-coop: the link runtime (mods/unit0203d7b8.cpp), shared with mods/extra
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

typedef struct CoopRuntime {
    /* 32-byte aligned WM DMA buffers (struct itself is allocated 32-byte aligned) */
    u8 wmBuf[0x1300];
    u8 sendBuf[0x240];  /* >= the 512-byte parent / 508-byte child packet + WM header */
    u8 recvBuf[0x4c0];  /* 2 x (512 + headers), 32-rounded */
    u8 parentParamBuf[0x40];
    u8 scanParamBuf[0x20];
    u8 scanBssBuf[0xC0];
    u8 connectBssBuf[0xC0];
    u8 txBuf[0x200];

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
    u8 rxAge; /* Coop_Tick calls since the last peer packet (saturates) */
    u8 started;     /* host: TOUCH TO START pressed in the lobby */
    u8 hostStarted; /* guest: the host's started bit (bit 7 of its broadcast mask) */
    u8 inLobby;     /* Coop_EnterLobby already ran (the menu repeats its result) */
    u8 autoStart;   /* 1: the title menu starts the adventure at once */
    u8 goDelay;     /* frames since the lobby was told to start */
    u8 askState;    /* 1: COMMENCER touched with friends, 2: prompt open */
    u8 askTimer;
    u8 solo;        /* started alone: drop the link once in the castle */
    u8 promptOpen;  /* the start prompt is up: leave its text alone */
    u8 prevTouch;
    u8 savedActive;
    u8 savedFile[0x44]; /* gSaveBlock.file when the lobby started the game */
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
} CoopRuntime;
#ifdef __cplusplus
extern "C" {
#endif
void Coop_CharDoors(CoopRuntime *rt);  /* the castle's character doors, from the other's character */
void Coop_CharDoorsX(CoopRuntime *rt); /* the same, outside courses only (coop_native.cpp) */
#ifdef __cplusplus
}
#endif
#endif
