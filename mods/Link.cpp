//cpp
#include "types.h"
#include "coop.h"
#include "private/mb_views.h"
#include "nitro/mi/memory.h"
#include "private/player_input_record.h"
#include "LinkSettings.h"
#include "Link.h"
#include "nitro/mb/mb.h"
#include "private/wm_views.h"
#include "private/arm9_a0f90_channel_measure.h"
#include "Memory.h"
#include "private/fs_views.h"
#include "nitro/fs/archive.h"
#include "nitro/wm/wm_api.h"
#include "nitro/pad/pad.h"
#include "private/controller_input.h"
extern ControllerInput gControllerInputs[];
#include "nitro/spi/tp.h"
#include "nitro/os/thread.h"
#include "nitro/os/tick.h"
#include "nitro/wm/wm.h"
#include "private/arm9_a1fc0_file_share.h"
#include "nitro/os/cache.h"
#include "nitro/os/printf.h"
#include "nitro/os/system.h"
#include "nitro/fs/file.h"
#include "nitro/card/card_rom.h"
#include "private/file_share_alloc.h"
#include "nitro/fs/overlay.h"
#include "private/arm9_wbt.h"
#include "nitro/hw/registers.h"
#include "nitro/os/interrupt.h"
#include "WmWork.h"
#include "Heap.h"
#include "dScene_c.h"
#include "private/arm9_archive_table.h"
#include "dFdBrightness_c.h"
#include "fBase_c.h"
#include "Message.h"
#include "SaveBlock.h"

/* NitroSDK's FS_IsBusy (fs_file.h). */
static inline int FS_IsBusy(const FSFile *p_file) {
    return (p_file->stat & FS_FILE_STATUS_BUSY) != 0;
}

/* The link module and the wireless layer under it: the input record each
   console samples every frame (gLocalInputRecord), the four players' copies of
   it (gPlayerInputRecords), the link's status and error bits (gLinkStatusFlags) and
   their accessors, the per-frame step for each link mode (Link_Step:
   local only, wireless, download-play parent), and below them the WM
   parent/child state machine, the measured-channel pick, data sharing, the
   WBT file share and the child's "rom" archive over it. The name is coined
   from the first address; no file name for it survives in the ROM.

   One translation unit, 0x0203d7b8..0x02042804, 121 functions:
   - Start: cstd::sqrt (0x0203d744..0x0203d7b8) is its own unit with its
     own .init and .ctors, and Link_HasFileReadFailed is the first function after it.
   - End: SaveData2 (0x02042804..0x02042fe4) is its own unit; its private
     magic gSaveMagic is used by its three functions and nothing else.
   - Data: the bss run from 0x020a0ef0 (the status words, the send packet
     gLinkSendPacket, the two input records, the parent parameters
     gLinkParentParamTemplate and the download-play profiles gPlayerProfiles/10fc) is
     used by the link half and the wireless half alike, their words
     interleaved.
   - Static init: sEmptyInit's empty constructor gives the file its .init
     (the bx lr at 0x02075150) and .ctors word (0x02086bb4). Both sit
     directly after cstd::sqrt's (0x0207511c, 0x02086bb0), the unit before.
   - Order: mwccarm emits a file's functions in reverse source order, so
     the file runs from the highest address (OS_InitTick_Veneer) down.
     Link_StepWireless also carries ClearLinkErrors inlined, and only a
     function in the same file can be inlined.

   Everything here has C linkage; it is C++ for Memory::Allocate
   (Link_StepDownloadPlayParent, Link_AllocateOrFree, Link_AllocateBuffers) and the
   file-scope object. */

#define HW_SYSTEM_CLOCK 33514000
#define gGameCardSentinel   gWfsStat

typedef struct {
    int start;
    int end;
} Entry;
/* WFS's ROM-table block: one leading word, then variable-length sections
 * whose first word is their uncompressed length. The FAT section comes first. */
typedef struct {
    u32 length;
    u8 data[1];
} WFSTableSection;
typedef struct {
    u32 largestFileSize;
    WFSTableSection fat;
} WFSTableBlock;
struct Pair {
    int *f0;
    int f4;
};
typedef struct {
    char stack[0x400];
    OSThread thread;
    /* 0x494, just past the OSThread (0x94 bytes in this SDK). In this SDK a
       thread queue is a u16 bitmask, and OS_InitThreadQueue is a store of 0,
       which is the only use of it in src/ (WFSi_CreateTaskThread). */
    OSThreadQueue threadQueue;
} WFSiTask;
typedef struct {
    u32 kind : 4;
    u32 packetSizeHigh : 4; /* bits 8-11 of the packet size */
    u32 length : 24;
    u32 offset;
    u8 packetSizeLow;
} OpenRequest;
typedef struct {
    u32 f0 : 4;
    u32 f4 : 4;
    u32 f8 : 24;
    u32 w1;
    u8 b8;
    u8 b9;
    u8 ba;
    u8 bb;
    s16 hc;
} RawMsg;
typedef char
    WFSParentContext_list_must_be_0xc0[(int)&((WFSParentContext *)0)->list == 0xc0 ? 1 : -1];
typedef char WFSChildContext_recv_pkt_bmp_buf_must_be_0xc70
    [(int)&((WFSChildContext *)0)->recv_pkt_bmp_buf == 0xc70 ? 1 : -1];
struct EmptyInit {
    EmptyInit() {}
};

extern "C" {

extern void MB_End(void);
extern u32 MB_GetSegmentLength(FSFile *file);
extern int MB_Init(void *work, const MBUserInfo *user, int ggid0, int ggid1, u16 tgid, int dma);
extern int MB_ReadSegment(FSFile *file, void *buf, u32 len);
extern int MB_RegisterFile(MBGameRegistry *game_reg, const void *buf);
extern int MB_SetParentCommParam(int a, int b, int c);
extern int MB_StartParent(int param0);
extern void OS_GetMacAddress(void *p);
extern void OS_GetOwnerInfo(void *dst);
extern int OS_GetTickLo(void);
extern void WBT_MpChildRecvHook(int data, int length);
extern void WBT_MpParentRecvHook(int data, int length, int aid);

extern void WaitForVBlank(void);
extern void ReadTouchPanel(TPData *out);
extern WMErrCode WMi_SetMPParentFlag(WMCallbackFunc callback, u32 param);

extern const char gWbtBlockUserData[32] = {0};
u8 gLinkPresentPlayerCount = 1;
u8 gLinkNeedsBuffers __attribute__((aligned(4))) = 1;
int gChannelMeasureState = 3;
/* \x0a, not \n: without -nomapcr, mwccarm compiles \n to 0x0d, and the
   ROM has 0x0a. */
char sForceWakeupCardMessage[72] =
    "WFSi_ForceWakeupCard() called! (unknown bug has been force-recovered)\x0a";
char sWfsRomArchiveName[] = "rom";
u8 gLinkInitialized;
u8 gChannelMeasureCandidateCount;
u8 gProfileExchangeCountdown;
u8 gLinkResyncCountdown;
u8 gOwnerLanguage;
u8 gLinkMode;
u8 gLinkPostedPlayerCount;
unsigned char gChannelMeasureDone;
u8 gLinkLocalPlayerId;
unsigned short gLinkBufferMode;
s16 gChannelMeasureOutcome;
u16 gLinkStatusFlags;
u16 gParentTgid; /* 0x020a0f20 - counter */
unsigned short gWirelessAid;
unsigned short gLinkChannel;
unsigned short gWirelessEntryOpen;
u16 gLinkHandshakePassed;
unsigned short gChannelMeasureBestRatio;
int gWfsStat;
void *gMbWorkBuffer;
s32 gDownloadPlayStopRequest;

/* The WMParentParam Wireless_SetParentParameter hands to WM_SetParentParameter. */
WMParentParam *gWirelessParentParam;

void *data_020a0f48;
void *gWmSystemBuffer;
s32 gDownloadPlayParentStep;
WMBssDesc *gParentBssDesc;
unsigned int gMpSendBufferSize;
int gWirelessTargetMode;
void *gMpSendBuffer;
unsigned int gMpRecvBufferSize;
void *gMpRecvBuffer;
s32 data_020a0f6c;
int gDownloadPlayWaitReleased;
WMDataSharingInfo *gDataSharingInfo;
s32 data_020a0f78;
void *gMbSegmentBuffer;
WMDataSet *gDataSharingSet;
int gWfsInitialized;
int data_020a0f88;
int gWfsWakeupCardCounter;
ChannelMeasureCallback gChannelMeasureCallback;
int gWirelessStatus;
int gPrevLinkMode;
u8 gDownloadPlayChildAccepted[4]; /* slot 0 is unused; uses start at gDownloadPlayChildAcceptedFromAid1 */
extern u8 gDownloadPlayChildAcceptedFromAid1[];
u16 gPlayerMacAddresses[4][3];
u16 gDownloadPlayMacAddresses[4][3];
extern u16 gDownloadPlayMacAddressesFromAid1[][3];
u16 gChannelMeasureCandidates[0xe];
MBGameRegistry gLinkGameRegistry;

/* gLinkSendPacket is the packet this console sends each frame, packed from
   the local record and unpacked the same way into gPlayerInputRecords below: +0x0
   flags, +0x2 frame, +0x6 keys, +0x8/+0x9/+0xa touch x/y/touch (one byte
   each), +0xb inputYaw, +0xd gLinkPostedPlayerCount, +0xe gOwnerLanguage, +0xf the
   0x11 bytes at the record's 0x12. While gProfileExchangeCountdown counts down it
   carries instead a chunk index at +0x2 and one of the 0x16-byte chunks at
   gPlayerProfiles at +0x3. */
u8 gLinkSendPacket[0x20] __attribute__((aligned(32)));

/* The WMParentParam template Link_Init keeps. */
WMParentParam gLinkParentParamTemplate;

/* A player's 0x16-byte profile as the link exchanges it (Link_StepWireless sends
   them a chunk at a time): the owner's favourite colour and nickname.
   gDownloadPlayProfiles and gPlayerProfiles are each a table of four (0x58 bytes,
   cleared by Link_Init); Link_GetPlayerProfile hands out player i's from
   gDownloadPlayProfiles in link mode 3 and from gPlayerProfiles otherwise. Off a
   download-play child Link_Init fills in entry 0 of both from the owner
   settings. Entries 1..3 of
   gDownloadPlayProfiles are the download-play children's, which Link_StepDownloadPlayParent
   fills in as they connect. */
MBUserInfo gPlayerProfiles[4];
MBUserInfo gDownloadPlayProfiles[4];
PlayerInputRecord gLocalInputRecord;
PlayerInputRecord gPlayerInputRecords[4];
/* (gWfsTaskBlock, the WFS task block with its OSThread at +0x400, and
   gWmStatus, the WFS WMStatus: gone with the file share, nothing names them) */
WFSWork gWfsWork __attribute__((aligned(32)));
extern char gWfsWorkContext[];
extern char gWfsRecvMsgArgs[];
extern u8 gWfsRecvMsgPacketLows[];
extern u8 gWfsRecvMsgTailBytes[];

int Wireless_Reset(void);
int Link_PollHandshake(void);
void Link_ClearHandshakeLatch(void);
int Link_IsLoadSignalRaised(void);
void Link_RaiseLoadRequest(void);
void Link_Step(void);
void Link_StepLocal(void);
void Link_StepDownloadPlayParent(void);
void Link_OnChannelMeasured(ChannelMeasureReply *reply);
void Link_OnParentStateChanged(u16 aid, u32 status, void *arg);
void Link_StepWireless(void);
void *Link_AllocateOrFree(void *arg, unsigned int size, void *ptr);
void Link_OnWfsStateChanged(int state);
void ChannelMeasure_Report(int x);
void ChannelMeasure_SetState(int v);
void ChannelMeasure_EndWm(void);
void ChannelMeasure_Finish(short v);
int ChannelMeasure_MeasureNext(u16 channel);
void ChannelMeasure_Begin(void);
void ChannelMeasure_WmCallback(void *arg);
int Wireless_StartDataSharing(void);
int Wireless_StartMP(void);
int Wireless_StartConnect(void);
int Wireless_StartParent(void);
int Wireless_SetParentParameter(void);
int Wireless_SetIndicationCallback(void);
int Wireless_PowerOff(void);
int Wireless_PowerOn(void);
int Wireless_Disable(void);
int Wireless_Enable(void);
int Wireless_SetEntry(void);
void Wireless_OnStartMP(void *arg);
void Wireless_OnStartConnect(void *arg);
void Wireless_OnStartParent(void *arg);
void Wireless_OnSetParentParameter(void *arg);
void Wireless_OnReset(void *arg);
void Wireless_OnIndication(void *arg);
void Wireless_OnPowerOff(void *arg);
void Wireless_OnPowerOn(void *arg);
void Wireless_OnDisable(void *arg);
void Wireless_OnEnable(void *arg);
void Wireless_OnSetEntry(void *arg);
void Wireless_ReloadParentParam(void);
void *Wireless_GetSharedData(unsigned short aid);
int Wireless_StepDataSharing(unsigned char *sendData, unsigned short *out);
int Wireless_GetAid(void);
int Wireless_GetStatus(void);
void Wireless_Shutdown(void);
void Wireless_StartAsChild(void);
void Wireless_StartAsParent(void);
void Link_AllocateBuffers(unsigned short arg);
void WFS_EnableSync(u32 val);
int WFS_GetCurrentBitmap(void);
int WFS_GetStatus(void);
void WFS_End(void);
void WFS_Start(void);
void WFSi_OnChildSystemCallback(void *arg);
void WFSi_ReallocBitmap(WFSChildContext *child, int n);
void WFSi_OnParentSystemCallback(void *arg);
void WFSi_ForceWakeupCard(void);
void WFSi_PortCallback(void *arg);
void WFSi_OnSetMPDataDone(void *arg);
void WFSi_SetMPData(void);
void WFSi_ReadRequest(FSFile *file);
void WFSi_FromBusyToFree(WFSParentContext *area, WFSiFileList *node);
void WFSi_FromAliveToBusy(WFSParentContext *area, WFSiFileList *node);
void WFSi_FromBusyToAlive(WFSParentContext *area, WFSiFileList *node);
WFSiFileList *WFSi_FromFreeToBusy(WFSParentContext *area);
void WFSi_MoveList(WFSiFileList **from, WFSiFileList **to, WFSiFileList *node);
WFSiFileList *WFSi_FindAliveForID(WFSParentContext *area, int blockId);
WFSiFileList *WFSi_FindBusy(WFSParentContext *area, int offset, int size);
WFSiFileList *WFSi_FindAlive(WFSParentContext *area, int offset, int size);
void WFSi_SendOpenAck(char *r7, WFSiFileList *node, int);
void WFSi_SendAck(void);
void WFSi_OnSendMessageDone(void *arg);
void WFSi_EndTaskThread(void);
void WFSi_CreateTaskThread(void);
void WFSi_TaskThread(void);
void WFSi_NotifyBusy(void);
int WFSi_ReplaceRomArchive(int *r6);
void WFSi_LoadTables(void);
int WFSi_RomArchiveProc(FSFile *self, int sel);
int WFSi_WriteRomCallback(FSArchive *p_arc, const void *src, u32 pos, u32 size);
int WFSi_ReadRomCallback(FSArchive *p_arc, void *dst, u32 pos, u32 size);
int MacAddress_IsZero(unsigned short *o);
int MacAddress_Equals(unsigned short *a, unsigned short *b);
void WaitForVBlank_Veneer(void);
u64 Tick_GetMicroseconds(void);
u64 Tick_GetMilliseconds(void);
void OS_InitTick_Veneer(void);

void WFS_Init(int isParent, int port, void (*stateCallback)(int),
                   void *(*allocFunc)(void *arg, unsigned int size, void *ptr), void *allocArg);

/* OS_InitTick_Veneer @ 0x20427f8 (arm9) -- tail-call veneer to OS_InitTick (0x2059788).
 * ldr ip, [pc]; bx ip; .word 0x2059788
 */

void OS_InitTick_Veneer(void) {
    OS_InitTick();
}

/* The OS tick count in milliseconds: ticks * 64 / (HW_SYSTEM_CLOCK / 1000).
 * A tick is 64 system-clock cycles (OSi_TICK_TIMERCONTROL runs timer 0 at
 * prescaler 64). pret's pokediamond spells the same expression in
 * Timer3CountToMilliSeconds. ShowCrashScreen hands the result to nds_printt
 * with the time template "99h59m59s999".
 * The quotient goes through _ll_udiv. */

u64 Tick_GetMilliseconds(void) {
    return OS_GetTick() * 64ULL / (HW_SYSTEM_CLOCK / 1000);
}

/* The OS tick count in microseconds: ticks * 64 * 1000 / (HW_SYSTEM_CLOCK /
 * 1000). A tick is 64 system-clock cycles (OSi_TICK_TIMERCONTROL runs timer
 * 0 at prescaler 64), and HW_SYSTEM_CLOCK is the SDK's 33514000.
 * The quotient goes through _ll_udiv. */

u64 Tick_GetMicroseconds(void) {
    return OS_GetTick() * 64000ULL / (HW_SYSTEM_CLOCK / 1000);
}

/* WaitForVBlank_Veneer @ 0x2042778 (arm9) -- tail-call veneer to WaitForVBlank (0x201a4d0).
 * ldr ip, [pc]; bx ip; .word 0x201a4d0
 */

void WaitForVBlank_Veneer(void) {
    WaitForVBlank();
}

/* 1 if two 6-byte MAC addresses (three halfwords each) are equal, else 0.
   The parent's WM_StartParent callback (Wireless_OnStartParent) admits a child
   with it, and Link_StepWireless matches addresses with it. */
int MacAddress_Equals(unsigned short *a, unsigned short *b) {
    int i;
    for (i = 0; i < 3; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

/* 1 if a 6-byte MAC address (three halfwords) is all zero, else 0.
   Link_StepWireless skips the empty entries of its address table with it. */
int MacAddress_IsZero(unsigned short *o) {
    int i;
    for (i = 0; i < 3; i++) {
        if (o[i] != 0)
            return 0;
    }
    return 1;
}

/* sm64ds-coop: the Download-Play file share (WFS) is gone; its work block
   gWfsWork now holds the co-op runtime. Only the entry points the link
   code still names remain, as no-ops. */
void WFS_Init(int isParent, int port, void (*stateCallback)(int),
                   void *(*allocFunc)(void *arg, unsigned int size, void *ptr), void *allocArg) {}
void WFS_Start(void) {}
void WFS_End(void) {}
int WFS_GetStatus(void) { return 0; }
int WFS_GetCurrentBitmap(void) { return 0; }
void WFS_EnableSync(u32 val) {}

/* Allocate the link's buffers. On a download-play child, rebuild the parent's WMBssDesc into gParentBssDesc, keep its
   channel in gLinkChannel (and in gLinkParentParamTemplate's channel) and step its tgid. */
void Link_AllocateBuffers(unsigned short arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Start the link as the parent (target mode 3), as Wireless_StartAsChild does
   for a child: from idle enable the hardware, while starting retarget,
   while running as child retarget and reset. Link_StepWireless starts it
   from idle when gLinkMode is 1. */
void Wireless_StartAsParent(void) {
    switch (gWirelessStatus) {
    case 0:
        gWirelessStatus = 2;
        gWirelessTargetMode = 3;
        Wireless_Enable();
        break;
    case 2:
        gWirelessTargetMode = 3;
        break;
    case 4:
        gWirelessTargetMode = 3;
        Wireless_Reset();
        break;
    case 1:
    case 3:
        break;
    }
}

/* Start the link as a child (target mode 4): from idle, mark it starting
   (status 2) and enable the hardware (Wireless_Enable); while starting,
   just retarget; while running as parent, retarget and reset
   (Wireless_Reset), which reconnects as a child. Link_StepWireless starts it
   from idle when gLinkMode is 2. */
void Wireless_StartAsChild(void) {
    switch (gWirelessStatus) {
    case 0:
        gWirelessStatus = 2;
        gWirelessTargetMode = 4;
        Wireless_Enable();
        break;
    case 2:
        gWirelessTargetMode = 4;
        break;
    case 3:
        gWirelessTargetMode = 4;
        Wireless_Reset();
        break;
    case 1:
    case 4:
        break;
    }
}

/* Shut the link down by its status gWirelessStatus: while starting (2),
   clear the target mode gWirelessTargetMode so the callback chain winds down;
   while running (3 or 4), clear it and reset (Wireless_Reset). Idle or
   error does nothing. Link_Init calls it when a handshake times out,
   Link_Step when the link mode drops to 0, and the card pull-out
   thread CardPulledOutThread until the status reads 0 or 1. */
void Wireless_Shutdown(void) {
    switch (gWirelessStatus) {
    case 0:
        break;
    case 1:
        break;
    case 2:
        gWirelessTargetMode = 0;
        break;
    case 3:
    case 4:
        gWirelessTargetMode = 0;
        Wireless_Reset();
        break;
    }
}

/* The link status gWirelessStatus: 0 idle, 1 error, 2 starting, 3 running
   as parent, 4 running as child (Wireless_OnStartMP copies the target mode
   into it). */
int Wireless_GetStatus(void) {
    return gWirelessStatus;
}

/* This console's AID, gWirelessAid (0 for the parent); Wireless_OnStartConnect
   keeps it once connected and Wireless_OnReset clears it on a reset. */
int Wireless_GetAid(void) {
    return gWirelessAid;
}

/* Step the data sharing: WM_StepDataSharing sends sendData and receives into
   gDataSharingSet.
   On success store the received set's receivedBitmap in *out and return 1;
   else 0. */
int Wireless_StepDataSharing(unsigned char *sendData, unsigned short *out) {
    if (WM_StepDataSharing(gDataSharingInfo, sendData, gDataSharingSet) != WM_ERRCODE_SUCCESS)
        return 0;
    *out = gDataSharingSet->receivedBitmap;
    return 1;
}

/* daPly_c aid's packet in the last shared-data step: WM_GetSharedDataAddress
   on the sharing info gDataSharingInfo and received set gDataSharingSet.
   Link_StepWireless unpacks each player's packet through it. */
void *Wireless_GetSharedData(unsigned short aid) {
    return WM_GetSharedDataAddress(gDataSharingInfo, gDataSharingSet, aid);
}

/* Reload the parent parameters from the template at gLinkParentParamTemplate
 * and give the session the next tgid. */
void Wireless_ReloadParentParam(void) {
    MI_CpuCopy32(&gLinkParentParamTemplate, gWirelessParentParam, sizeof(WMParentParam));
    gParentTgid = gParentTgid + 1;
    gWirelessParentParam->tgid = gParentTgid;
}

/* Empty: the callback Wireless_SetEntry hands its open/close-entry request. */
void Wireless_OnSetEntry(void *arg) {}

/* The callback Wireless_Enable hands WM_Enable. On success, for target mode gWirelessTargetMode 0 disable the
   hardware again (Wireless_Disable); for 3 or 4 power it on (Wireless_PowerOn).
   An error sets the link status gWirelessStatus to 1. */
void Wireless_OnEnable(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback Wireless_Disable hands WM_Disable. On success the link status gWirelessStatus drops to 0 (idle),
   and a pending target mode gWirelessTargetMode starts the link again: 3 as
   parent (Wireless_StartAsParent), 4 as child (Wireless_StartAsChild). An error sets the
   status to 1. */
void Wireless_OnDisable(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback Wireless_PowerOn hands WM_PowerOn. On success, for target mode gWirelessTargetMode 0 power off again
   (Wireless_PowerOff). For 3 (parent), install the indication callback
   (Wireless_SetIndicationCallback), then set the parent up (Wireless_ReloadParentParam,
   Wireless_SetParentParameter); for 4 (child), install it and connect
   (Wireless_StartConnect). A refused request clears the mode and resets
   (Wireless_Reset). An error sets the link status gWirelessStatus to 1. */
void Wireless_OnPowerOn(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback Wireless_PowerOff hands WM_PowerOff. On success, for target mode gWirelessTargetMode 0 disable the
   hardware (Wireless_Disable); for 3 or 4 power it on again (Wireless_PowerOn).
   An error sets the link status gWirelessStatus to 1. */
void Wireless_OnPowerOff(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Empty: the WM indication callback Wireless_SetIndicationCallback installs. */
void Wireless_OnIndication(void *arg) {}

/* A file-scope object with an empty inline constructor. mwcc emits the
   4-byte bx lr at 0x02075150. The object stays static so the linker drops
   it: the cartridge has no storage for it, since this file's .bss run
   starts at 0x020a0ef0, right after cstd_sqrt's. */
static EmptyInit sEmptyInit;

/* The callback Wireless_Reset hands WM_Reset (command 1).
   On success clear the AID gWirelessAid and go on by target mode
   gWirelessTargetMode: 0 powers off (Wireless_PowerOff); 3 sets the parent up
   again (Wireless_ReloadParentParam, then Wireless_SetParentParameter); 4 connects to the parent
   again (Wireless_StartConnect). A refused request clears the mode and resets.
   An error sets the link status gWirelessStatus to 1. */
void Wireless_OnReset(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback Wireless_SetParentParameter hands WM_SetParentParameter. On success, for target mode gWirelessTargetMode 3 (parent) start
   the parent (Wireless_StartParent); if that is refused, clear the mode and
   reset (Wireless_Reset). For 0 and 4 (child) just reset. An error
   clears the mode and resets. */
void Wireless_OnSetParentParameter(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The parent's WM_StartParent callback. A connecting child stays only when
 * its MAC address equals one of the three entries of gDownloadPlayMacAddressesFromAid1 whose
 * gDownloadPlayChildAcceptedFromAid1 flag is set (MacAddress_Equals compares the three halfwords);
 * gPlayerMacAddresses[aid] then takes the address. Any other child is
 * disconnected (WM_Disconnect). */
void Wireless_OnStartParent(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback Wireless_StartConnect hands WM_StartConnect. An
   error clears gWirelessTargetMode and resets the link (Wireless_Reset). On
   success it resets when gWirelessTargetMode is 0 or 3, returns when it is
   anything but 4, and at 4 follows the state:
     CONNECTED: keep the AID in gWirelessAid (Wireless_GetAid returns
       it); unless gWirelessStatus is 4, start MP (Wireless_StartMP returns 1
       when WM_StartMP is accepted) and clear gWirelessTargetMode and reset if not.
     DISCONNECTED: clear gWirelessTargetMode; reset unless gWirelessStatus is 2.
     CONNECT_START, BEACON_LOST: nothing.
     anything else: clear gWirelessTargetMode and reset. */
void Wireless_OnStartConnect(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The WM_StartMP callback Wireless_StartMP installs. On MP_START: in link
   mode 0 reset; as parent (3) or child (4) start data sharing
   (Wireless_StartDataSharing), and if that fails clear the mode and reset, else copy
   the mode into the link status gWirelessStatus and go on (WFS_Start).
   TIMEOUT, INVALID_POLLBITMAP and SEND_FAILED are let pass; any other
   error clears the mode and resets. */
void Wireless_OnStartMP(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Open (gWirelessEntryOpen 1) or close (0) the parent to new children:
   WMi_SetMPParentFlag sends WM command 0x23 with that flag, MP-parent state only,
   and Wireless_OnSetEntry (empty) as the callback. Link_StepWireless closes it when
   every child slot is taken and reopens it when one frees, which is what
   the SDK's WM_SetEntry does. As Wireless_PowerOff otherwise. */
int Wireless_SetEntry(void) {
    if (WMi_SetMPParentFlag(Wireless_OnSetEntry, gWirelessEntryOpen) != WM_ERRCODE_OPERATING) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

/* Enable the wireless hardware: WM_Enable sends WM command 3 (the
   SDK's WM_APIID_ENABLE, ready state only) with Wireless_OnEnable as the
   callback. As Wireless_PowerOff otherwise. */
int Wireless_Enable(void) {
    if (WM_Enable(Wireless_OnEnable) != WM_ERRCODE_OPERATING) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

/* Disable the wireless hardware: WM_Disable sends WM command 4 (the
   SDK's WM_APIID_DISABLE, stop state only) with Wireless_OnDisable as the
   callback. As Wireless_PowerOff otherwise. */
int Wireless_Disable(void) {
    if (WM_Disable(Wireless_OnDisable) != WM_ERRCODE_OPERATING) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

/* Power the wireless hardware on: WM_PowerOn sends WM command 5 (the
   SDK's WM_APIID_POWER_ON, stop state only) with Wireless_OnPowerOn as the
   callback. As Wireless_PowerOff otherwise. */
int Wireless_PowerOn(void) {
    if (WM_PowerOn(Wireless_OnPowerOn) != WM_ERRCODE_OPERATING) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

/* Power the wireless hardware off: WM_PowerOff sends WM command 6 (the
   SDK's WM_APIID_POWER_OFF, idle state only) with Wireless_OnPowerOff as the
   callback. A refusal sets the link status gWirelessStatus to 1 (error) and
   returns 0; otherwise 1. Wireless_PowerOn, Wireless_Disable, Wireless_Enable
   and Wireless_SetEntry are the same wrapper on other commands.
   Wireless_Reset is close: it sends WM command 1 (WM_Reset)
   but shuts the file share down (WFS_End) before it checks the
   result. */
int Wireless_PowerOff(void) {
    if (WM_PowerOff(Wireless_OnPowerOff) != WM_ERRCODE_OPERATING) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

/* Install Wireless_OnIndication as the WM indication callback. A refusal sets the link status gWirelessStatus to 1
   (error). */
int Wireless_SetIndicationCallback(void) {
    if (WM_SetIndCallback(Wireless_OnIndication) != WM_ERRCODE_SUCCESS) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

int Wireless_Reset(void) {
    int r = WM_Reset(Wireless_OnReset);
    WFS_End();
    if (r != WM_ERRCODE_OPERATING) {
        gWirelessStatus = 1;
        return 0;
    }
    return 1;
}

/* Set the parent parameters: WM_SetParentParameter on the
   WMParentParam in gWirelessParentParam, with Wireless_OnSetParentParameter as the callback, which
   starts the parent (Wireless_StartParent). 1 when the request is accepted (2). */
int Wireless_SetParentParameter(void) {
    return WM_SetParentParameter(Wireless_OnSetParentParameter, gWirelessParentParam) == WM_ERRCODE_OPERATING;
}

/* Start as parent: WM_StartParent sends WM command 8 (the SDK's
   WM_APIID_START_PARENT) with Wireless_OnStartParent as the callback. 1 when the
   request is accepted (2). */
int Wireless_StartParent(void) {
    return WM_StartParent(Wireless_OnStartParent) == WM_ERRCODE_OPERATING;
}

/* Connect to the chosen parent: WM_StartConnect on the
   WMBssDesc in gParentBssDesc, no SSID, with Wireless_OnStartConnect as the callback.
   1 when the request is accepted (2). */
int Wireless_StartConnect(void) {
    return WM_StartConnect(Wireless_OnStartConnect, gParentBssDesc, 0) == WM_ERRCODE_OPERATING;
}

/* Wireless_StartMP at 0x0203faa8 (arm9), size 0xb4
 * Compiler mwccarm 1.2/sp2p3, flags:
 * -O4,p -enum int -lang c99 -char signed -interworking -proc arm946e -gccext,on -msgstyle gcc
 * The ne-path must be textually first: plain ==/!= return spellings canonicalize to
 * moveq-first (see notes/mwccarm-codegen.md); return r == 2, ?1:0, if/else and a
 * switch were re-tried and differ, so the r == 2 arm is left empty. */

/* WM_StartMPEx's mpFreq (the sixth argument) is 1 unless the parent
 * parameters ask for continuous MP (CS_Flag). */
int Wireless_StartMP(void) { return 0; /* sm64ds-coop: retail VS wireless, unused */ }

/* Start data sharing once MP is running: WM_StartDataSharing
   on the 0x420-byte WMDataSharingInfo Link_AllocateBuffers allocates
   into gDataSharingInfo, port 0xc, the four AIDs 0..3 (0xf), 0x20 bytes per
   station, and double mode when gLinkBufferMode (Link_AllocateBuffers's argument) is
   at most 1. 1 when it succeeds, 0 when it fails. */
int Wireless_StartDataSharing(void) {
    int flag = (gLinkBufferMode <= 1) ? 1 : 0;
    if (WM_StartDataSharing(gDataSharingInfo, 0xc, 0xf, 0x20, flag) != WM_ERRCODE_SUCCESS)
        return 0;
    return 1;
}

/* Pick a quiet wireless channel. sysBuf is the WM system buffer
   (Link_StepDownloadPlayParent allocates 0xb000 bytes), callback the one that receives
   the {result, channel} pair (Link_OnChannelMeasured). Refuse with -10 unless idle
   (state 3); then initialize WM (WM_Initialize, command 0, DMA 1) with
   ChannelMeasure_WmCallback as the callback: -1 if that is refused, else state 0.
   Every allowed channel is then measured and one of the least busy drawn
   at random (OnChannelMeasured), the shape of NitroSDK's wireless sample
   library's channel measurement. */
void ChannelMeasure_Start(void *sysBuf, ChannelMeasureCallback callback) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The WM callback for the channel measurement, by the API id of the
   result: WM_Initialize fails with -2 or starts measuring,
   WM_MeasureChannel goes to OnChannelMeasured, and WM_End returns to idle,
   reports gChannelMeasureOutcome and drops the caller's callback. Anything else
   just reports. */
void ChannelMeasure_WmCallback(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Begin measuring once WM has initialized: clear the outcome, seed the
   best busy ratio above any real one (0x65, past 100 percent) and measure
   from channel 1. No allowed channel ends with -9, a refused request with
   -3; otherwise enter state 1. */
void ChannelMeasure_Begin(void) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Measure the next channel from `channel` on that the allowed-channel mask
   (WM_GetAllowedChannel, read from the WM status) permits: 1 when none is left
   up to channel 14, 2 when the measure request (WM_MeasureChannel: WM command
   0x1e, the SDK's WM_APIID_MEASURE_CHANNEL, with ccaMode 3, edThreshold
   0x11 and a measure time of 0x1e) is refused, else 0. */
int ChannelMeasure_MeasureNext(u16 channel) {
    u16 n = channel;
    u16 mask = WM_GetAllowedChannel();
    while (((1 << (n - 1)) & mask) == 0) {
        n++;
        if (n > 0xe)
            return 1;
    }
    if (WM_MeasureChannel(ChannelMeasure_WmCallback, 3, 0x11, n, 0x1e) != WM_ERRCODE_OPERATING)
        return 2;
    return 0;
}

/* One channel measured: end with -4 if it failed. Otherwise keep the least
   busy ratio in gChannelMeasureBestRatio and the channels that share it in
   gChannelMeasureCandidates (gChannelMeasureCandidateCount of them), then measure the next allowed
   channel. Once none is left, draw one of the kept channels with
   OS_GetTickLo and finish with it; a refused request finishes with -3. */
void WMMeasureChannelCallback::OnChannelMeasured() { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Finish a measurement with outcome v (a channel, or a negative error):
   keep it in gChannelMeasureOutcome for the WM_End callback to report, start
   WM_End and enter state 2. */
void ChannelMeasure_Finish(short v) {
    gChannelMeasureOutcome = v;
    ChannelMeasure_EndWm();
    ChannelMeasure_SetState(2);
}

/* Shut the wireless hardware down after a measurement: WM_End
   sends WM_APIID_END (2) through callback slot 2, with
   ChannelMeasure_WmCallback as the callback, and anything but 2 (the SDK's
   WM_ERRCODE_OPERATING, "accepted") halts. */
void ChannelMeasure_EndWm(void) {
    if (WM_End(ChannelMeasure_WmCallback) == WM_ERRCODE_OPERATING)
        return;
    OS_Terminate();
}

/* Set the channel measurement's state word. As the callers use it: 0
   initializing WM (ChannelMeasure_Start), 1 measuring (ChannelMeasure_Begin), 2 shutting
   WM down (ChannelMeasure_Finish), 3 idle, set when WM_End completes
   (ChannelMeasure_WmCallback). ChannelMeasure_Start refuses to start unless it reads 3. */
void ChannelMeasure_SetState(int v) {
    gChannelMeasureState = v;
}

/* Report the channel measurement's outcome to the caller's callback
   (gChannelMeasureCallback, set by ChannelMeasure_Start): a positive x is the chosen channel,
   sent with result 0; zero or a negative error code is sent as the result
   with channel 0. */
void ChannelMeasure_Report(int x) {
    ChannelMeasureReply reply;
    ChannelMeasureCallback fn = gChannelMeasureCallback;
    if (fn == 0)
        return;
    if (x > 0) {
        reply.result = 0;
        reply.channel = (unsigned short)x;
    } else {
        reply.result = (short)x;
        reply.channel = 0;
    }
    fn(&reply);
}

/* Link_OnWfsStateChanged @ 0x203f644 (arm9) -- tail-call veneer to WFS_GetStatus (0x2040a94).
 * ldr ip, [pc]; bx ip; .word 0x2040a94
 */

void Link_OnWfsStateChanged(int state) {
    WFS_GetStatus();
}

/* Link_AllocateOrFree at 0x0203f604
 *
 * Combined allocate/free helper. r0 (first arg) is unused.
 *   if (ptr == 0) return Memory::Allocate(size, 0x20);
 *   Memory::Deallocate(ptr);
 *   return 0;
 *
 *   0x0203c1d8 = Memory::Allocate(u32 size, s32 align)
 *   0x0203c1b4 = Memory::Deallocate(void *ptr)
 */

void *Link_AllocateOrFree(void *arg, unsigned int size, void *ptr) {
    if (ptr == 0)
        return Memory::Allocate(size, 0x20);
    Memory::Deallocate(ptr);
    return 0;
}

/* The link step for modes 1 and 2 (Link_Step): pack the local input
   record into the send packet (see gLinkSendPacket), hand it to the link, and
   unpack each player's received packet (Wireless_GetSharedData, by player index) into
   gPlayerInputRecords. The loop runs until the link reports the frame synced or
   the timeout (0x12C frames, 0x4B0 the first time) runs out. */
void Link_StepWireless(void) { Link_StepLocal(); }

/* The parent state callback Link_StepDownloadPlayParent installs
   (MB_CommSetParentStateCallback). When child aid (0..3) connects it keeps
   the child's MAC address in that slot of gDownloadPlayMacAddresses; on
   MB_COMM_PSTATE_END it raises gDownloadPlayWaitReleased, which Link_StepDownloadPlayParent waits on.
   The other states are ignored. */
void Link_OnParentStateChanged(u16 aid, u32 status, void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback Link_StepDownloadPlayParent hands ChannelMeasure_Start: on success, keep the
   channel in gLinkChannel (as Link_AllocateBuffers sets it from the parent's
   WMBssDesc) and raise gChannelMeasureDone. */
void Link_OnChannelMeasured(ChannelMeasureReply *reply) {
    if (reply->result != 0)
        return;
    gLinkChannel = reply->channel;
    gChannelMeasureDone = 1;
}

/* Link mode 3's step (Link_Step), a download-play parent by its
   shape. Step 0 allocates 0xb000 bytes of work and picks a channel
   (ChannelMeasure_Start, with Link_OnChannelMeasured keeping it). Step 2 starts the
   parent with ids from gLinkParentParamTemplate (the block Link_Init keeps),
   this console's profile and Link_OnParentStateChanged as the state callback. Step 3
   seats up to three children: a child in state 0xa is answered with 1,
   one past the third with 0, and once gDownloadPlayWaitReleased is up and all are
   counted every child is answered with 2. Step 4 waits until each seated
   child is ready (MB_CommIsBootable), step 5 answers them with 3, and step 6
   ends it. A stop request (gDownloadPlayStopRequest) in step 3, or a child lost in
   steps 4 and 5, jumps to step 6; a lost child also sets link error bit
   4. Every frame the local input record gLocalInputRecord is copied into all
   four records of gPlayerInputRecords, and the channel goes into bits 8-11 of
   gLinkStatusFlags. */
void Link_StepDownloadPlayParent(void) { Link_StepLocal(); }

/* The local-only link step (Link_Step, mode 0): clear the record's 0x8000
   flag and copy this frame's input record (gLocalInputRecord) into all four
   player records of gPlayerInputRecords. Each field is copied with one chained
   assignment, record 3 first: the cartridge reads every record back before
   it stores the next, which is how mwccarm evaluates a = b = c, and takes
   the touch samples of records 3, 2 and 1 from their own addresses (the
   pool's 0x020a11c4, 0x020a11a0 and 0x020a117c). The byte loop runs 0x11
   times, over every settings byte. */
void Link_StepLocal(void) {
    int i;

    gLocalInputRecord.flags &= 0x7fff;
    gPlayerInputRecords[0].flags = gPlayerInputRecords[1].flags = gPlayerInputRecords[2].flags =
        gPlayerInputRecords[3].flags = gLocalInputRecord.flags;
    gPlayerInputRecords[0].keys = gPlayerInputRecords[1].keys = gPlayerInputRecords[2].keys = gPlayerInputRecords[3].keys =
        gLocalInputRecord.keys;
    gPlayerInputRecords[0].touch = gPlayerInputRecords[1].touch = gPlayerInputRecords[2].touch =
        gPlayerInputRecords[3].touch = gLocalInputRecord.touch;
    gPlayerInputRecords[0].inputYaw = gPlayerInputRecords[1].inputYaw = gPlayerInputRecords[2].inputYaw =
        gPlayerInputRecords[3].inputYaw = gLocalInputRecord.inputYaw;
    for (i = 0; i < 17; i++) {
        gPlayerInputRecords[0].settings[i] = gPlayerInputRecords[1].settings[i] = gPlayerInputRecords[2].settings[i] =
            gPlayerInputRecords[3].settings[i] = gLocalInputRecord.settings[i];
    }
}

/* Sample this frame's local input into gLocalInputRecord, the buttons and the
   calibrated touch point, then run the link step for the current mode
   (gLinkMode: 0 local only, Link_StepLocal; 1 and 2 Link_StepWireless; 3
   Link_StepDownloadPlayParent) and count the frame. When the mode has just dropped back to
   0 from 1 or 2, it shuts the link down with Wireless_Shutdown. */
void Coop_IntroLink(void);
void Coop_GuestWaitLink(void);
int Coop_NsStep(void);
void Coop_NsPreScene(void);
extern "C" int gSessionState;
extern "C" u8 gSessionAbortRequested;
#define COOP_SCENE_MULTIBOOT 0x168 /* g_profile_MULTIBOOT's id (dScMB_c) */
void Link_Step(void) {
    TPData sample;
    u8 sel;

    gLocalInputRecord.keys = PAD_Read();

    ReadTouchPanel(&sample);

    gLocalInputRecord.touch.x = sample.x;
    gLocalInputRecord.touch.y = sample.y;
    gLocalInputRecord.touch.touch = sample.touch;
    gLocalInputRecord.touch.validity = sample.validity;
    gLocalInputRecord.flags |= 0x8000;

    Coop_NsPreScene();
    sel = gLinkMode;
    switch (sel) {
    case 1:
        if (Coop_IsActive()) {
            Link_StepLocal();
            Coop_IntroLink(); /* the "YOU ARE" screen before the adventure */
            break;
        }
        Link_StepWireless();
        break;
    case 2:
        if (Coop_IsActive()) {
            Link_StepLocal();
            Coop_GuestWaitLink(); /* the Download Play child's scenes */
            break;
        }
        Link_StepWireless();
        break;
    case 3:
        if (Coop_IsActive()) {
            Link_StepLocal(); /* the menu reads its touch/keys from these records */
            Coop_LobbyLinkX(); /* Coop_LobbyLink + the arrival hold (mods/extra) */
            break;
        }
        Link_StepDownloadPlayParent();
        break;
    default:
        gLinkMode = 0;
    case 0:
        Link_StepLocal();
        if (Coop_NsStep())
            break;
        Coop_Tick();
        break;
    }

    gLocalInputRecord.frame += 1;

    if (gLinkMode == 0) {
        switch (gPrevLinkMode) {
        default:
        case 0:
        case 3:
            break;
        case 1:
        case 2:
            gLinkStatusFlags &= 0x7fff;
            Wireless_Shutdown();
            gLinkPresentPlayerCount = 1;
            gLinkLocalPlayerId = 0;
            break;
        }
    }

    gPrevLinkMode = gLinkMode;
}

/* The owner settings OS_GetOwnerInfo copies out of the firmware's user info at
   0x27ffc80: NitroSDK's OSOwnerInfo, which OS_GetOwnerInfo fills in (the
   language there is the one StartLink switches on). This is the older
   SDK's 0x50-byte layout: nickName and comment have no terminator slot. */
typedef struct {
    u8 language;        /* 0x00 */
    u8 favoriteColor;   /* 0x01 */
    u8 birthday[2];     /* 0x02 -- month, day */
    u16 nickName[10];   /* 0x04 */
    u16 nickNameLength; /* 0x18 */
    u16 comment[26];    /* 0x1a */
    u16 commentLength;  /* 0x4e */
} OwnerInfo;

/* Start the link (StartLink passes per-language data): keep the 0x40 and
   0x1c bytes it is given, clear the input records, profiles and link state.
   A download-play child (MB_IsMultiBootChild) takes mode 2 and runs the
   link step (Link_Step) until each of four handshake waits is met, 0x4b0
   frames for the first and 0x258 for the rest; a wait that runs out flags
   gLinkStatusFlags bit 0, shuts the link down and parks the thread. Otherwise
   this console fills in its own profile from the owner settings. */
void Link_Init(void *parentParam, const void *gameRegistry) {
    OwnerInfo buf;

    gLinkInitialized = 0;
    MI_CpuCopy8(parentParam, &gLinkParentParamTemplate, sizeof(WMParentParam));
    MI_CpuCopy8(gameRegistry, &gLinkGameRegistry, sizeof(MBGameRegistry));
    MI_CpuClear8(&gLocalInputRecord, 0x24);
    MI_CpuClear8(gDownloadPlayMacAddresses, 0x18);
    MI_CpuClear8(gPlayerMacAddresses, 0x18);
    MI_CpuClear8(gDownloadPlayProfiles, 0x58);
    MI_CpuClear8(gPlayerProfiles, 0x58);
    MI_CpuClear8(gPlayerInputRecords, 0x90);
    gLinkPostedPlayerCount = 0;
    gLinkStatusFlags = 0;
    gLinkHandshakePassed = 0;
    gLinkChannel = 0;
    gLinkPresentPlayerCount = 1;
    gLinkLocalPlayerId = 0;
    gLinkMode = 0;
    /* sm64ds-coop: never a download-play child (each DS runs its own card) */
    OS_GetOwnerInfo(&buf);
    MI_CpuClear8(&gDownloadPlayProfiles[0], 0x16);
    gDownloadPlayProfiles[0].favoriteColor = buf.favoriteColor;
    gDownloadPlayProfiles[0].nameLength = buf.nickNameLength;
    gPlayerProfiles[0].favoriteColor = gDownloadPlayProfiles[0].favoriteColor;
    gDownloadPlayProfiles[0].playerNo = 0;
    gPlayerProfiles[0].playerNo = gDownloadPlayProfiles[0].playerNo;
    gPlayerProfiles[0].nameLength = gDownloadPlayProfiles[0].nameLength;
    MI_CpuCopy8(buf.nickName, gDownloadPlayProfiles[0].name, buf.nickNameLength * 2);
    MI_CpuCopy8(buf.nickName, gPlayerProfiles[0].name, buf.nickNameLength * 2);
    gOwnerLanguage = buf.language;
    OS_GetMacAddress(gDownloadPlayMacAddresses[0]);
    OS_GetMacAddress(gPlayerMacAddresses);
    gLinkInitialized = 1;
}

/* Settings byte `byte` of link player `player` (gPlayerInputRecords[player].
   settings; a link player is one console, 0 the parent). SetLinkByte writes the same bytes in
   this console's own record, gLocalInputRecord. LinkSettings.h maps the bytes
   and declares the accessors that give the bits their roles (ready, warp,
   go, course, session mask, controller mode). */
unsigned char GetLinkByte(int player, int byte) {
    return gPlayerInputRecords[player].settings[byte];
}

/* Set link settings byte `byte` in this console's own input record
   gLocalInputRecord: the writer the LinkSettings.h accessors pair with
   GetLinkByte. */
void SetLinkByte(int byte, int value) {
    gLocalInputRecord.settings[byte] = value;
}

/* Player i's camera input yaw, as Link_SetPlayerInputYaw stored it. The field is
   unsigned (both record copies read it back with ldrh); returning it as a
   short is what gives this read its ldrsh. */
short GetAngleToCamera(int i) {
    return gPlayerInputRecords[i].inputYaw;
}

/* Set player idx's input yaw (GetAngleToCamera reads it back). */
void Link_SetPlayerInputYaw(int idx, unsigned short val) {
    gPlayerInputRecords[idx].inputYaw = val;
}

/* Store the camera's input yaw in the input record (gLocalInputRecord.inputYaw);
   dCamera_c::Behavior passes mAngle.y + mInputYawLag. */
void Link_SetLocalInputYaw(int v) {
    gLocalInputRecord.inputYaw = v;
}

/* daPly_c idx's held buttons (UpdatePadData and the DSMT scene read them). */
unsigned short Link_GetPlayerKeys(int idx) {
    return gPlayerInputRecords[idx].keys;
}

/* The input record's frame counter (gLocalInputRecord.frame, counted up by
   Link_Step). The VS stage seeds from it. */
int Coop_Native(void);
u32 Link_GetFrameCounter(void) {
    /* sm64ds-coop native sync: the stage seeds the actors' random state from
       this (VS keeps the frame counters equal); the same value everywhere */
    if (Coop_Native())
        return 0x5eed;
    return gLocalInputRecord.frame;
}

/* daPly_c idx's touch sample (x, y, touch, validity at +0x4); UpdateTouchInfo
   and the DSMT scene read it. */
TPData *Link_GetPlayerTouch(int idx) {
    return &gPlayerInputRecords[idx].touch;
}

/* How many players are present: Link_StepWireless counts the records whose
   flag 0x8000 is set; it is 1 for local play (Link_Step) and while
   Link_Init starts the link. */
int Link_GetPresentPlayerCount(void) {
    return gLinkPresentPlayerCount;
}

/* This console's player index on the link, gLinkLocalPlayerId (0 for the
   parent): the AID Link_StepWireless takes from Wireless_GetAid. dScStage_c::
   InitResources keeps it as gLocalPlayerId; the LinkSettings.h setters
   read this player's byte back before rewriting it. */
int GetLocalPlayerId(void) {
    return gLinkLocalPlayerId;
}

/* The link status bits of gLinkStatusFlags that mask selects.
   Session_Update and RunMainLoop test the error bits 0x9d with it, and
   Watchdog_AlarmHandler the busy bit 0x2000, held while a link step waits for the
   other consoles. */
unsigned short GetLinkStatus(unsigned short mask) {
    return gLinkStatusFlags & mask;
}

/* Clear the link error bits 0x9f of gLinkStatusFlags and the two sync bytes of
   the local input record gLocalInputRecord (one byte on the cartridge, cleared
   twice: see LINK_BYTE_SYNC_WINGS). Session_Start calls it when a session starts,
   and dMeter_c when it sets up. Link_StepWireless runs the same three statements
   inline in its error countdown, so the two shared a translation unit. */
void ClearLinkErrors(void) {
    gLinkStatusFlags &= 0xff60;
    gLocalInputRecord.settings[LINK_BYTE_SYNC_POSITION] = 0;
    gLocalInputRecord.settings[LINK_BYTE_SYNC_WINGS] = 0;
}

/* The link mode gLinkMode that Link_SetMode sets (0 local only, 1 and 2
   Link_StepWireless, 3 Link_StepDownloadPlayParent). */
int Link_GetMode(void) {
    return gLinkMode;
}

/* Set the link mode gLinkMode (Link_Step runs the link step for it:
   0 local only, 1 and 2 Link_StepWireless, 3 Link_StepDownloadPlayParent). */
void Link_SetMode(int v) {
    gLinkMode = v;
}

/* While link bit 0x8000 of gLinkStatusFlags is set (Link_StepDownloadPlayParent sets it
   with 0x1000), WM_GetLinkLevel's value, else 0. Session_DrawLinkIcon indexes its
   link icon table gLinkIconOamTable with it. */
int Link_GetSignalLevel(void) {
    if (Coop_IsActive())
        return Coop_NetLevel(); /* sm64ds-coop: the co-op link's bars (mods/extra/coop_net.cpp) */
    if ((gLinkStatusFlags & 0x8000) == 0)
        return 0;
    return WM_GetLinkLevel();
}

/* This console's player index on the link (see Link_IsNotHost). */

/* Nonzero only on the host: not a download-play child
   (MB_IsMultiBootChild) and player 0. The inverse of Link_IsNotHost. */
int Link_IsHost(void) {
    if (MB_IsMultiBootChild())
        return 0;
    return gLinkLocalPlayerId == 0;
}

/* gLinkLocalPlayerId is this console's player index on the link: the AID that
   Link_StepWireless takes from Wireless_GetAid, 0 for the parent. */

/* Nonzero unless this console is the host: a download-play child
   (MB_IsMultiBootChild) or any player but 0.
   Link_IsHost is the same test the other way round. */
int Coop_HostInIntro(void);
int Link_IsNotHost(void) {
    if (MB_IsMultiBootChild())
        return 1;
    /* co-op host on "YOU ARE": take the child's path so its Yoshi gets the arrow */
    return gLinkLocalPlayerId != 0 || Coop_HostInIntro();
}

/* Whether player i's record has flag 0x8000 (Link_Step sets it in each
 * frame's local record, gLocalInputRecord). */
int Link_IsPlayerPresent(int i) {
    return (gPlayerInputRecords[i].flags & 0x8000) != 0;
}

/* Drop the load request, flag 0x4000 of this console's input record
   (Link_RaiseLoadRequest), once the course resources are in (dScEntry_c, dScMB_c). */
void Link_DropLoadRequest(void) {
    gLocalInputRecord.flags &= 0xbfff;
}

/* Raise flag 0x4000 of this console's input record, the load request:
   once every present child has it, player 0 sets 0x2000 in its own record
   (Link_StepWireless), which Link_IsLoadSignalRaised reads. dScEntry_c::EnterMatchLoading
   and Link_Init raise it; Link_DropLoadRequest drops it. */
void Link_RaiseLoadRequest(void) {
    gLocalInputRecord.flags |= 0x4000;
}

/* Flag 0x2000 of player 0's input record (gPlayerInputRecords[0].flags): the load
   signal player 0 raises once every present child has posted its load
   request (Link_RaiseLoadRequest), and drops when none has. */
int Link_IsLoadSignalRaised(void) {
    return (gPlayerInputRecords[0].flags & 0x2000) != 0;
}

/* Raise gDownloadPlayWaitReleased, the flag the mode-3 link step (Link_StepDownloadPlayParent)
   waits on in steps 3 and 7; Link_OnParentStateChanged raises it on parent state 12.
   dScEntry_c reaches it through the veneer Link_ReleaseDownloadPlayWait_Veneer. */
void Link_ReleaseDownloadPlayWait(void) {
    if (Coop_IsActive()) { /* co-op lobby: START leaves for the adventure */
        if (Coop_IsHost())
            Coop_LobbyStart();
        return;
    }
    gDownloadPlayWaitReleased = 1;
}

/* Raise gDownloadPlayStopRequest, which tells the mode-3 link step (Link_StepDownloadPlayParent)
   to wind down. Session_Stop calls it. */
void Coop_OnStartPrompt(void);
void Link_RequestDownloadPlayStop(void) {
    /* co-op: the solo prompt opened; the lobby link stays up and
       Coop_LobbyLink catches its YES. */
    if (Coop_IsActive()) {
        Coop_OnStartPrompt();
        return;
    }
    gDownloadPlayStopRequest = 1;
}

/* daPly_c idx's 0x16-byte profile: from gDownloadPlayProfiles in link mode 3,
   else from gPlayerProfiles (four entries each; see Link_Init). */
MBUserInfo *Link_GetPlayerProfile(int idx) {
    if (gLinkMode == 3)
        return &gDownloadPlayProfiles[idx];
    return &gPlayerProfiles[idx];
}

/* gLinkPostedPlayerCount, the player count the parent posts: a child copies it from
   byte 0xd of the parent's packet (Link_StepWireless), and Link_Init waits
   until the counted players (Link_GetPresentPlayerCount) reach it. */
int Link_GetPostedPlayerCount(void) {
    return gLinkPostedPlayerCount;
}

int GetOwnerLanguage(void) {
    return gOwnerLanguage;
}

/* Raise the link handshake flag, 0x1000 of this console's input record
   (Session_ArmHandshake; Link_PollHandshake polls it). */
void Link_RaiseHandshakeFlag(void) {
    gLocalInputRecord.flags |= 0x1000;
}

/* Clear the link handshake's passed latch (Session_ArmHandshake). */
void Link_ClearHandshakeLatch(void) {
    gLinkHandshakePassed = 0;
}

/* The link handshake's poll (Session_IsHandshakeDone): keep flag 0x1000 raised in this
   console's input record (gLocalInputRecord.flags) and return 1, clearing the
   latch, once Link_StepWireless has set gLinkHandshakePassed -- which it does when every
   present player's record carries 0x1000. */
int Link_PollHandshake(void) {
    gLocalInputRecord.flags |= 0x1000;
    if (gLinkHandshakePassed != 0) {
        gLinkHandshakePassed = 0;
        return 1;
    }
    return 0;
}

/* Check a file operation's result: nonzero passes (1). Zero sets link
   error bit 0x80 in gLinkStatusFlags and returns whether this is a
   download-play child (MB_IsMultiBootChild), which cannot read the
   card again; myFS_ReportFailure then sleeps the thread (see myFS_ReadFile.c). */
int Link_CheckFileResult(int arg) {
    if (arg != 0)
        return 1;
    gLinkStatusFlags |= 0x80;
    return MB_IsMultiBootChild() != 0;
}

/* Whether a file read has failed (link error bit 0x80 of gLinkStatusFlags,
   set by Link_CheckFileResult). LoadOverlay, UnloadOverlay and UnloadOverlayIfLoaded
   then leave the overlay's RAM alone, and dScMb_c waits on it. */
int Link_HasFileReadFailed(void) {
    return (gLinkStatusFlags & 0x80) != 0;
}

/* =========================================================================
 * sm64ds-coop: Zero-BSS Multi-Cart Wireless Engine (WM_SetMPDataToPort)
 * Stores its single pointer in gMbSegmentBuffer (reclaimed MB Download-Play ptr)
 * so ARM9 .bss size is 100% IDENTICAL to retail (0 bytes shifted!).
 * ========================================================================= */

typedef struct CoopStartScanCallback {
    u16 apiid;
    u16 errcode;
    u16 wlCmdID;
    u16 wlResult;
    u16 state;
    u8  macAddress[6];
    u16 channel;
    u16 linkLevel;
    u16 ssidLength;
    u16 ssid[16];
    u16 gameInfoLength;
    u8  gameInfo[128];
} CoopStartScanCallback;

#include "coop_rt.h"

typedef char CoopRtFitsWfsBlock[(sizeof(CoopRuntime) <= sizeof(gWfsWork)) ? 1 : -1];

static inline CoopRuntime *Coop_GetRt(void) {
    return (CoopRuntime *)gMbSegmentBuffer;
}

static CoopRuntime *Coop_EnsureRt(void) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0) {
        /* Static, never freed: reuse the Download-Play WFS work block (0x2b80 bytes,
           32-aligned), unused now that VS/Download Play are gone. Heap memory from the
           title menu could be overlaid by stage overlays on a map change. */
        rt = (CoopRuntime *)(void *)&gWfsWork;
        if (rt != 0) {
            MI_CpuClear8(rt, sizeof(CoopRuntime));
            gMbSegmentBuffer = rt;
        }
    }
    return rt;
}

static WMErrCode Coop_EndScan(WMCallbackFunc cb) {
    WMErrCode err = WM_CheckStateEx(1, WM_STATE_SCAN);
    if (err != WM_ERRCODE_SUCCESS)
        return err;
    WM_SetCallbackTable(WM_APIID_END_SCAN, cb);
    return WM_SendCommand(WM_APIID_END_SCAN, 0);
}

/* the body is Coop_OnSendDoneX (mods/extra/coop_pace.cpp): it clears
   sendBusy, and may send the frame's packet once more */
extern "C" void Coop_OnSendDoneX(void *arg);
static asm void Coop_OnSendDone(void *arg) {
    b Coop_OnSendDoneX
}

void Coop_OnPortRecv(void *arg) {
    WMPortRecvCallback *cb = (WMPortRecvCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0 || cb->errcode != WM_ERRCODE_SUCCESS)
        return;

    if (cb->state == WM_STATECODE_CONNECTED) {
        if (rt->isHost && cb->aid >= 1 && cb->aid < COOP_MAX_PLAYERS)
            rt->connectedMask |= (u8)(1u << cb->aid);
        return;
    }
    if (cb->state == WM_STATECODE_DISCONNECTED) {
        if (rt->isHost && cb->aid >= 1 && cb->aid < COOP_MAX_PLAYERS) {
            rt->connectedMask &= (u8)~(1u << cb->aid);
            rt->peers[cb->aid].flags = 0;
        }
        return;
    }
    if (cb->state != WM_STATECODE_PORT_RECV || cb->data == 0)
        return;

    if (rt->isHost) {
        if (cb->aid >= 1 && cb->aid < COOP_MAX_PLAYERS && cb->length >= sizeof(CoopPlayerState)) {
            const CoopPlayerState *pkt = (const CoopPlayerState *)cb->data;
            if (pkt->magic == COOP_PKT_CHILD) {
                MI_CpuCopy8(pkt, &rt->peers[cb->aid], sizeof(CoopPlayerState));
                if (cb->length >= sizeof(CoopChildPacket))
                    MI_CpuCopy8(&((const CoopChildPacket *)pkt)->en, &rt->rxEnemies, sizeof(CoopEnemyBlock));
                rt->connectedMask |= (u8)(1u << cb->aid);
                rt->rxAge = 0;
            }
        }
    } else {
        if (cb->aid == 0 && cb->length >= sizeof(CoopParentBroadcast)) {
            const CoopParentBroadcast *pkt = (const CoopParentBroadcast *)cb->data;
            if (pkt->magic == COOP_PKT_PARENT) {
                int i;
                rt->connectedMask = (u8)(pkt->connectedMask & 0x3f);
                rt->hostAsking = (u8)((pkt->connectedMask >> 6) & 1);
                rt->hostStarted = (u8)(pkt->connectedMask >> 7);
                rt->rxAge = 0;
                for (i = 0; i < COOP_BC_PLAYERS; i++) {
                    if (i != (int)rt->localAid)
                        MI_CpuCopy8(&pkt->players[i], &rt->peers[i], sizeof(CoopPlayerState));
                }
                MI_CpuCopy8(&pkt->enemies, &rt->rxEnemies, sizeof(CoopEnemyBlock));
            }
        }
    }
}

/* the body is Coop_OnStartMPX (mods/extra/coop_native.cpp): as before, plus
   the exchanges counted in the perf build */
extern "C" void Coop_OnStartMPX(void *arg);
static asm void Coop_OnStartMP(void *arg) {
    b Coop_OnStartMPX
}
/* 1: a failed MP exchange retried by ARM7 within its vblank (retry 1,
   fixFreq 0) instead of waiting for the next one. Off until tried on
   hardware (logs 27/28 in the perf build tell the losses). */
#define COOP_WM_RETRY 0

extern "C" void Coop_WmEvent(int state, int aid); /* (mods/extra/coop_four.cpp: log 186) */
static void Coop_OnStartParent(void *arg) {
    WmStartParentCallback *cb = (WmStartParentCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS)
        return;

    if (cb->state == WM_STATECODE_PARENT_START) {
        rt->localAid = 0;
        rt->connectedMask = 0x01;
        WM_SetPortCallback(COOP_PORT, Coop_OnPortRecvX, 0);
        rt->wmState = COOP_WM_HOST_MP;
        WM_StartMPEx(Coop_OnStartMP,
                     (u16 *)rt->recvBuf, sizeof(rt->recvBuf),
                     (u16 *)rt->sendBuf, sizeof(rt->sendBuf),
                     1, COOP_WM_RETRY, 0, 0, !COOP_WM_RETRY, 1);
    } else if (cb->state == WM_STATECODE_CONNECTED) {
        Coop_WmEvent(cb->state, cb->aid);
        if (cb->aid >= 1 && cb->aid < COOP_MAX_PLAYERS)
            rt->connectedMask |= (u8)(1u << cb->aid);
        else
            WM_Disconnect(0, cb->aid);
    } else if (cb->state == WM_STATECODE_DISCONNECTED) {
        Coop_WmEvent(cb->state, cb->aid);
        if (cb->aid >= 1 && cb->aid < COOP_MAX_PLAYERS) {
            rt->connectedMask &= (u8)~(1u << cb->aid);
            rt->peers[cb->aid].flags = 0;
        }
    }
}

static void Coop_OnSetParentParam(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_IDLE;
        return;
    }
    rt->wmState = COOP_WM_HOST_PARENT;
    WM_StartParent(Coop_OnStartParent);
}

static void Coop_OnConnect(void *arg) {
    WmStartConnectCallback *cb = (WmStartConnectCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        return;
    }
    if (cb->state == WM_STATECODE_CONNECTED) {
        Coop_WmEvent(0x80 | cb->state, cb->aid);
        rt->localAid = (u8)cb->aid;
        rt->connectedMask = (u8)(0x01u | (1u << rt->localAid));
        WM_SetPortCallback(COOP_PORT, Coop_OnPortRecvX, 0);
        rt->wmState = COOP_WM_CHILD_MP;
        WM_StartMPEx(Coop_OnStartMP,
                     (u16 *)rt->recvBuf, sizeof(rt->recvBuf),
                     (u16 *)rt->sendBuf, sizeof(rt->sendBuf),
                     1, COOP_WM_RETRY, 0, 0, !COOP_WM_RETRY, 1);
    } else if (cb->state == WM_STATECODE_DISCONNECTED) {
        rt->connectedMask = 0;
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
    }
}

static void Coop_OnEndScan(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        return;
    }
    rt->wmState = COOP_WM_CHILD_CONNECT;
    WM_StartConnect(Coop_OnConnect, (const WMBssDesc *)rt->connectBssBuf, 0);
}

static void Coop_OnScan(void *arg) {
    CoopStartScanCallback *cb = (CoopStartScanCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    WMBssDesc *bss;
    if (rt == 0)
        return;
    if (cb->errcode == WM_ERRCODE_OPERATING)
        return; /* still scanning; the result comes in a later callback */
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        return;
    }
    if (cb->state == WM_STATECODE_SCAN_START)
        return;
    if (cb->state == WM_STATECODE_PARENT_FOUND) {
        bss = (WMBssDesc *)rt->scanBssBuf;
        u16 gg = (u16)(cb->gameInfo[4] | cb->gameInfo[5] << 8);
        /* (every host runs the 2-4 player mode, Coop_WantFour: a v1.1 host's
           COOP_GGID_LO is not joined, its link is not this build's) */
        if (gg == COOP_GGID4_LO && cb->gameInfo[6] == 0 && cb->gameInfo[7] == 0) {
            rt->four = 1; /* the host's mode */
            DC_InvalidateRange(bss, 0xc0);
            MI_CpuCopy8(bss, rt->connectBssBuf, sizeof(WMBssDesc));
            rt->wmState = COOP_WM_CHILD_ENDSCAN;
            Coop_EndScan(Coop_OnEndScan);
            return;
        }
    }
    rt->scanChanIdx = (u8)((rt->scanChanIdx + 1) % 3);
    rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
}

static void Coop_StartNextScan(CoopRuntime *rt) {
    WMScanParam *sp = (WMScanParam *)rt->scanParamBuf;
    u16 ch = 1;
    MI_CpuClear8(sp, sizeof(WMScanParam));
    sp->scanBuf = (WMBssDesc *)rt->scanBssBuf;
    sp->channel = ch;
    sp->maxChannelTime = 200;
    sp->bssid[0] = 0xffff;
    sp->bssid[1] = 0xffff;
    sp->bssid[2] = 0xffff;
    rt->wmState = COOP_WM_CHILD_SCAN;
    rt->sendCooldown = 0;
    if (WM_StartScan(Coop_OnScan, sp) != WM_ERRCODE_OPERATING)
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
}

extern "C" int Coop_WantFour(void); /* (mods/extra/coop_four.cpp) */
extern "C" void Coop_SaveGuestChars(CoopRuntime *rt);
extern "C" int Coop_SavedCharOf(const u8 *f, int aid);
extern "C" int Coop_SeatAid(int seat);
extern "C" void Coop_Tx4(void);
static void Coop_OnInitDone(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_IDLE;
        return;
    }
    if (rt->isHost) {
        WMParentParam *pp = (WMParentParam *)rt->parentParamBuf;
        MI_CpuClear8(pp, sizeof(WMParentParam));
        rt->four = (u8)Coop_WantFour(); /* R held on the save file (coop_four.cpp) */
        pp->ggid[0] = rt->four ? COOP_GGID4_LO : COOP_GGID_LO;
        pp->ggid[1] = COOP_GGID_HI;
        pp->tgid = 1;
        pp->entryFlag = 1;
        pp->maxEntry = rt->four ? 3 : 1; /* two players: room for the world sync */
        pp->multiBootFlag = 0;
        pp->KS_Flag = 0;
        pp->CS_Flag = 1;
        pp->beaconPeriod = 100;
        pp->channel = 1;
        pp->parentMaxSize = rt->four ? COOP_P4 : sizeof(CoopParentBroadcast);
        pp->childMaxSize = rt->four ? COOP_C4 : sizeof(CoopChildPacket);
        rt->wmState = COOP_WM_HOST_SETPARAM;
        WM_SetParentParameter(Coop_OnSetParentParam, pp);
    } else {
        rt->scanChanIdx = 0;
        Coop_StartNextScan(rt);
    }
}

static void Coop_ResetState(int asHost) {
    CoopRuntime *rt = Coop_EnsureRt();
    u8 keepGreen;
    if (rt == 0)
        return;
    keepGreen = rt->saveSelectGreen;
    MI_CpuClear8(&rt->localState, sizeof(rt->localState));
    MI_CpuClear8(rt->peers, sizeof(rt->peers));
    MI_CpuClear8(&rt->broadcast, sizeof(rt->broadcast));
    rt->localState.magic = COOP_PKT_CHILD;
    rt->localState.flags = COOP_FLAG_ACTIVE;
    rt->isHost = (u8)(asHost ? 1 : 0);
    rt->localAid = 0;
    rt->connectedMask = asHost ? 0x01 : 0x00;
    rt->sendBusy = 0;
    rt->broadcastSeq = 0;
    rt->sendCooldown = 0;
    rt->saveSelectGreen = keepGreen;
    rt->rxAge = 250;
    rt->inLobby = 0;
    rt->lobbyFrames = 0;
    rt->autoStart = 0;
    rt->goDelay = 0;
    rt->askState = 0;
    rt->introFrames = 0;
    rt->hostAsking = 0;
    rt->slot0Sum = 0;
    rt->solo = 0;
    rt->promptOpen = 0;
    rt->started = 0;
    rt->hostStarted = 0;
    rt->active = 1;
    rt->wmState = COOP_WM_INITING;
    WM_Initialize(rt->wmBuf, Coop_OnInitDone, 1);
}

void Coop_StartHost(void) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt != 0 && rt->active && rt->isHost)
        return;
    Coop_ResetState(1);
}

void Coop_StartJoin(void) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt != 0 && rt->active && !rt->isHost)
        return;
    Coop_ResetState(0);
}

/* the body is Coop_StopX (mods/extra/coop_four.cpp): the same, and the radio
   taken down from any state (WM_End alone fails out of IDLE, issue #8) */
extern "C" void Coop_StopX(void);
asm void Coop_Stop(void) {
    b Coop_StopX
}

void Coop_Stop(void);
extern "C" u8 sWbtBssTail[];
extern "C" void Coop_FixStarSelIcon(void);
extern "C" void Coop_EntryFrame(void); /* Coop_LobbyMario + the "YOU ARE" screen (mods/extra) */
#include "SaveData.h"
extern "C" s16 gCurrentMsgId;
extern "C" u8 gMsgAutoCloseTimer;
extern "C" void Coop_SaveSync(u8 *mine, u8 peer, int inStage); /* mods/extra/coop_native.cpp */

extern "C" int SublevelToLevel(int i);
/* Each player picked a star at the course select: a different one loads a
   different set of objects, so the two are not together then (no puppet, no
   world sync). The castle and the courses without a select always match. */
extern u8 gCurrentStarId;
extern "C" signed char gCurrentSublevel;
int Coop_SameStar(int flags) {
    int course = SublevelToLevel(gCurrentSublevel);
    return course < 0 || course > 14 || ((flags >> 4) & 7) == (gCurrentStarId & 7);
}
#pragma thumb on
#include "daDoor_c.h"
extern daPly_c *gPlayers[];
extern "C" char sCharChangeState[], sOpenCloseState[];
/* A character door whose character the other player is (really) now acts as
   the white door: no change, the Mamma mia. Doors mid-swing are left alone. */
void Coop_CharDoors(CoopRuntime *rt) {
    dActor_c *a = 0;
    const CoopPlayerState *o = &rt->peers[rt->isHost ? 1 : 0];
    int mine, c, idx;
    if (gPlayers[0] == 0)
        return;
    mine = ((dActor_c *)(void *)gPlayers[0])->param1 & 3;
    while ((a = dActor_c::FindWithActorID(353 /* DOOR */, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        idx = d->mKeyModelIdx;
        if (idx < 1 || idx > 3 || d->mState == sCharChangeState || d->mState == sOpenCloseState)
            continue;
        c = idx - 1; /* the character behind it (sKeyModelCharacters) */
        a->param1 = (c != mine && o->magic != 0 && (o->flags & COOP_FLAG_IN_STAGE) && (o->character & 3) == c)
                        ? 0xd : (u32)(idx + 8);
    }
}
#pragma thumb off
#pragma thumb on
static void Coop_TickBody(CoopRuntime *rt);
/* DEBUG profile (log 14/15 every 256 game frames, ticks of 1.9 us; a 30 fps
   frame is 17476): game frame (gGlobalTimer step) mean and worst, frames over
   1.5x, Coop_Tick, Coop_SkipActor, Coop_CcSkip calls. */
extern "C" s32 gGlobalTimer;
void Coop_Tick(void) {
    CoopRuntime *rt = Coop_GetRt();
    CoopSync *sy;
    u16 t0, d;
    if (rt == 0 || !rt->active)
        return;
    sy = &rt->sync;
#if COOP_PROF
    t0 = (u16)OS_GetTickLo();
    if ((u16)gGlobalTimer != sy->profGt) { /* a new game frame */
        sy->profGt = (u16)gGlobalTimer;
        d = (u16)(t0 - sy->profLast);
        sy->profLast = t0;
        sy->prof[0] += d;
        if (d > sy->profMax)
            sy->profMax = d;
        if (d > 26214)
            sy->profSlow++;
        sy->prof[4]++;
    }
    Coop_TickBody(rt);
    sy->prof[1] += (u16)((u16)OS_GetTickLo() - t0);
    if (sy->prof[4] >= 256) {
        Coop_Log(14, sy->profSlow, (int)(sy->prof[0] >> 8), sy->profMax);
        Coop_Log(15, 0, (int)(sy->prof[1] >> 8), (int)(sy->prof[2] >> 8));
        Coop_Log(16, 0, (int)(sy->prof[3] >> 8), 0);
        sy->prof[0] = sy->prof[1] = sy->prof[2] = sy->prof[3] = sy->prof[4] = 0;
        sy->profMax = 0;
        sy->profSlow = 0;
    }
}
#else
    (void)sy; (void)t0; (void)d;
    Coop_TickBody(rt);
}
#endif
#if COOP_SWEEP
extern "C" void LoadLevelNoReturn(int levelID, u32 entranceID, u32 starID, u32 loadMode);
extern unsigned int gNextActorUpdateMask;
extern unsigned int gActorUpdateMask;
#endif
static void Coop_TickBody(CoopRuntime *rt) {
    Coop_FixStarSelIcon();
    Coop_EntryFrame();

    Coop_SaveSync(&rt->localState.ptPad, rt->peers[rt->isHost ? 1 : 0].ptPad, rt->localState.flags & COOP_FLAG_IN_STAGE);
    if (rt->localState.flags & COOP_FLAG_IN_STAGE) {
        if (rt->isHost) /* the guests' real ones (param1): mods/extra/coop_four.cpp */
            Coop_SaveGuestChars(rt);
        Coop_CharDoorsX(rt); /* (not in a course: no character door there) */
        rt->autoStart = 0; /* the adventure is up: no more menu auto-start */
        rt->localState.flags &= ~COOP_FLAG_READY;
        if (rt->isHost)
            rt->hostAsking = 0;
        if (rt->solo) { /* "practice alone": a plain adventure from here */
            rt->solo = 0;
            Coop_Stop();
            return;
        }
    }
    if (rt->rxAge < 250)
        rt->rxAge++;
    if (rt->wmState == COOP_WM_CHILD_SCAN_RETRY) {
        Coop_StartNextScan(rt);
        return;
    }
    /* A scan whose callback never came (the command was dropped): retry. */
    if (rt->wmState == COOP_WM_CHILD_SCAN) {
        if (++rt->sendCooldown > 120)
            rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        return;
    }
    if (rt->wmState != COOP_WM_RUNNING)
        return;
    if (rt->sendBusy) {
        if (++rt->sendCooldown > 15) {
            rt->sendBusy = 0;
            rt->sendCooldown = 0;
        }
        return;
    }
    rt->sendCooldown = 0;
    if (rt->four) { /* the 4-player packets (mods/extra/coop_four.cpp) */
        Coop_Tx4();
        return;
    }

    if (rt->isHost) {
        u16 childMask = (u16)(rt->connectedMask & 0x0Eu);
        if (childMask == 0)
            return;
        rt->broadcast.magic = COOP_PKT_PARENT;
        rt->broadcast.connectedMask = (u8)(rt->connectedMask | (rt->started << 7) | (rt->hostAsking << 6));
        rt->broadcast.seq = ++rt->broadcastSeq;
        MI_CpuCopy8(&rt->localState, &rt->broadcast.players[0], sizeof(CoopPlayerState));
        Coop_TxEcho(&rt->peers[1], &rt->broadcast.players[1], sizeof(CoopPlayerState) * (COOP_BC_PLAYERS - 1)); /* or the world transfer's bulk */
        MI_CpuCopy8(&rt->broadcast, rt->txBuf, sizeof(CoopParentBroadcast));
        DC_FlushRange(rt->txBuf, sizeof(CoopParentBroadcast));
        rt->sendBusy = 1;
        if (WM_SetMPDataToPort(Coop_OnSendDone, (const u16 *)rt->txBuf, sizeof(CoopParentBroadcast),
                               childMask, COOP_PORT, WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING)
            rt->sendBusy = 0;
    } else {
        rt->localState.magic = COOP_PKT_CHILD;
        rt->localState.flags |= COOP_FLAG_ACTIVE;
        MI_CpuCopy8(&rt->localState, rt->txBuf, sizeof(CoopPlayerState));
        Coop_TxTail(&rt->txEnemies, rt->txBuf + sizeof(CoopPlayerState), sizeof(CoopEnemyBlock)); /* + bulk */
        DC_FlushRange(rt->txBuf, sizeof(CoopChildPacket));
        rt->sendBusy = 1;
        if (WM_SetMPDataToPort(Coop_OnSendDone, (const u16 *)rt->txBuf, sizeof(CoopChildPacket),
                               0x0001, COOP_PORT, WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING)
            rt->sendBusy = 0;
    }
}
#pragma thumb off

extern "C" {
void LoadTextNarcs(void);
int LoadArchive(int);
void UnloadArchive(int);
void *CreateOverlayGapHeap(void);
void LoadOverlay(int);
void Session_Leave(void);
void StartFile(s8, u8);
extern int OVERLAY_100_ID;
extern int OVERLAY_102_ID;
extern unsigned char gMatchPlayerCount;
}
/* The VS lobby (dScEntry_c recruit steps, link mode 3) run over the co-op
   link instead of Download Play: the nicknames ride in the lobby packets'
   position bytes (unused outside a stage), each present AID gets its
   profile in gDownloadPlayProfiles, and the player count goes to gLinkPostedPlayerCount. */
static inline u16 Coop_Hex(int v) { v &= 15; return (u16)(v < 10 ? '0' + v : 'A' - 10 + v); }
extern "C" int gVsMessageBankBase;
/* Overwrite VS text 0x11 ("Practice alone?") in the loaded language's table
   with "Start the game?" when it fits: the prompt also starts a game with
   friends. The text is built in code (a data table here breaks the link). */
#pragma thumb on
static void Coop_PatchStartText(void) {
    u32 w[6];
    u8 *src = (u8 *)w, *dst;
    int lang = GetOwnerLanguage();
    int bank = gVsMessageBankBase, info, len, old;
    if (bank == 0)
        return;
    if (lang == 2) { /* Lancer la partie? */
        w[0] = 0x2f3a2d15;
        w[1] = 0x384d3e31;
        w[2] = 0x2d3c4d2d;
        w[3] = 0x3135403e;
        w[4] = 0xffffff26;
    }
    else if (lang == 3) { /* Spiel starten? */
        w[0] = 0x31353c1c;
        w[1] = 0x403f4d38;
        w[2] = 0x31403e2d;
        w[3] = 0xffff263a;
    }
    else if (lang == 4) { /* Iniziare la partita? */
        w[0] = 0x46353a12;
        w[1] = 0x313e2d35;
        w[2] = 0x4d2d384d;
        w[3] = 0x403e2d3c;
        w[4] = 0x262d4035;
        w[5] = 0xffffffff;
    }
    else if (lang == 5) { /* Empezar la partida? */
        w[0] = 0x313c390e;
        w[1] = 0x4d3e2d46;
        w[2] = 0x3c4d2d38;
        w[3] = 0x35403e2d;
        w[4] = 0xff262d30;
    }
    else { /* Start the game? */
        w[0] = 0x3e2d401c;
        w[1] = 0x34404d40;
        w[2] = 0x2d334d31;
        w[3] = 0xff263139;
    }
    info = bank + 0x20;
    dst = (u8 *)(info + *(u32 *)(info + 4) + 8 + *(u32 *)(bank + 0x30 + 0x11 * 8));
    for (len = 0; src[len] != 0xff; len++) {}
    for (old = 0; dst[old] != 0xff; old++) {}
    if (len > old)
        return;
    MI_CpuCopy8(src, dst, len + 1);
}
#pragma thumb off
extern "C" u8 gSessionSlotPresent[];
extern "C" u8 gSessionPlayerCount;
extern "C" PadData gPadData[];
#pragma thumb on
void Coop_LobbyLink(void) {
    CoopRuntime *rt = Coop_GetRt();
    MBUserInfo *me = &gPlayerProfiles[0];
    CoopPlayerState *ls;
    int i, n;
    Coop_Tick();
    if (rt == 0)
        return;
    if (rt->autoStart)
        return; /* leaving: the menu takes it from here */
    if (!rt->isHost) {
        /* The guest sees the host's lobby screen but cannot use it. */
        for (i = 0; i < 4; i++) {
            gPlayerInputRecords[i].keys = 0;
            gPlayerInputRecords[i].touch.touch = 0;
        }
    }

    ls = &rt->localState;
    if (!rt->introFrames)
        rt->localState.flags = (u8)((rt->localState.flags & 0x0f) | 0x10); /* DEBUG phase */
    if (!(ls->flags & COOP_FLAG_IN_STAGE)) {
        MI_CpuCopy8(me->name, &ls->posX, 20);
        ls->eventParam = me->nameLength;
        if (rt->isHost) { /* the host's file: the guest plays it too */
            MI_CpuCopy8(&gSaveBlock.file, &ls->fx, sizeof(gSaveBlock.file));
            ((u8 *)&ls->fx)[0x46] = gSaveBlock.activeFile;
        }
    }
    /* Slots in AID order: the host (AID 0) first, then each guest at its
       own place. The scene draws slot 0 only once, so redraw it here. */
    n = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        MBUserInfo *u;
        if (i != (int)rt->localAid && !(rt->connectedMask & (1u << i)))
            continue;
        u = &gDownloadPlayProfiles[n];
        if (i == (int)rt->localAid) {
            MI_CpuCopy8(me, u, sizeof(MBUserInfo));
        } else {
            MI_CpuCopy8(&rt->peers[i].posX, u->name, 20);
            u->nameLength = rt->peers[i].eventParam;
        }
        u->playerNo = n;
        n++;
    }
    gLinkPostedPlayerCount = n;
    if (rt->lobbyFrames == 0)
        gMatchPlayerCount = 0; /* the solo prompt's YES sets it to 1 */
    if (rt->lobbyFrames < 2)
        Coop_PatchStartText();
    if (rt->lobbyFrames < 60)
        rt->lobbyFrames++;
    else if (!rt->promptOpen && !rt->hostStarted) {
        /* Redraw slot 0 only when its name changes: drawing it every frame
           paints over the scene's own messages. */
        u32 sum = 0;
        for (i = 0; i < 10; i++)
            sum = sum * 31 + gDownloadPlayProfiles[0].name[i];
        if (sum != rt->slot0Sum) {
            rt->slot0Sum = sum;
            Message::DrawPlayerNameVS(0, 0, 0);
        }
    }
    if (rt->isHost && gMatchPlayerCount == 1 && !rt->started) {
        rt->started = 1;
        rt->solo = (u8)(rt->askState == 0);
        rt->goDelay = 0;
    }
    /* Leave the lobby: back to link mode 0 and no session (Session_Leave), the
       common archive dScEntry_c unloaded, then the adventure. The fade that
       StartFile starts holds dScEntry_c's steps until the scene is gone. */
    /* START: half a second, then go. */
    if (Coop_LobbyGo() && !rt->autoStart && !rt->introFrames && ++rt->goDelay >= 30) {
        /* A started session (link mode 1): this same lobby scene is on its
           "YOU ARE" step by now (Coop_EntryFrame took it instead of "One
           moment please"); Coop_IntroLink leaves for the adventure. */
        MI_CpuCopy8(&gSaveBlock.file, rt->savedFile, sizeof(gSaveBlock.file));
        rt->savedActive = gSaveBlock.activeFile;
        if (!rt->isHost && rt->peers[0].magic != 0) { /* the host's file and slot */
            MI_CpuCopy8(&rt->peers[0].fx, rt->savedFile, sizeof(gSaveBlock.file));
            rt->savedActive = ((const u8 *)&rt->peers[0].fx)[0x46];
        }
        rt->introFrames = 1;
        rt->askTimer = 0;
        rt->localState.flags = (u8)((rt->localState.flags & 0x0f) | 0x20); /* DEBUG phase */
        if (!rt->isHost) /* "YOU ARE": the guest's own Yoshi and arrow */
            gLinkLocalPlayerId = rt->localAid ? rt->localAid : 1;
        Link_SetMode(1);
        Coop_IntroInPlace(6, 0, 0x7fff); /* (was StartSceneFade: a replay of the lobby) */
    }
}
#pragma thumb off
/* The title menu's old VS entry (dScDSMT_c::Behavior, choice 6): the VS
   archive, the text banks and overlays 100/102 that dScEntry_c needs, then
   the fade to scene 6. */
void Coop_EnterLobby(void) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0 || rt->inLobby)
        return;
    rt->inLobby = 1;
    if (!rt->isHost) {
        /* The multiboot scene loads the lobby's resources itself. */
        gLinkLocalPlayerId = 1;
        dScene_c::StartSceneFade(COOP_SCENE_MULTIBOOT, 0, 0x7fff);
        return;
    }
    if (gOverlayGapHeap == 0) {
        Heap *archiveHeap = (Heap *)CreateOverlayGapHeap();
        Heap *previousHeap = archiveHeap->SetDefault();
        LoadArchive(1);
        LoadTextNarcs();
        archiveHeap->Rescue();
        previousHeap->SetDefault();
        LoadOverlay((int)&OVERLAY_100_ID);
        LoadOverlay((int)&OVERLAY_102_ID);
    }
    dScene_c::StartSceneFade(6, 0, 0x7fff);
}
void Coop_LobbyStart(void) { CoopRuntime *rt = Coop_GetRt(); if (rt != 0) rt->started = 1; }
int Coop_LobbyGo(void) {
    CoopRuntime *rt = Coop_GetRt();
    return rt != 0 && rt->active && (rt->isHost ? rt->started : rt->hostStarted);
}
/* The lobby's one-player prompt opened (Link_RequestDownloadPlayStop). */
/* The guest follows a Download Play child: the multiboot scene ("LOADING
   GAME DATA...", link mode 2) waits for the host's start, then goes to the
   lobby's "YOU ARE" screen on its own; about 4 s after the start it leaves
   for the adventure like the host. */
extern mHeap::Heap_t *gSoundMemoryHeap;
void Coop_GuestWaitLink(void) {
    CoopRuntime *rt = Coop_GetRt();
    MBUserInfo *me = &gPlayerProfiles[0];
    Coop_Tick();
    Coop_NetMb(); /* the link icon on its screen (mods/extra/coop_net.cpp) */
    /* No Download Play session runs: keep the session watchdog
       (Session_Update) from reporting "DS Download Play Failed!". */
    gSessionState = 0;
    gSessionAbortRequested = 0;
    gLinkStatusFlags &= ~0x9d;
    if (rt == 0 || rt->autoStart)
        return;
    if (!(rt->localState.flags & COOP_FLAG_IN_STAGE)) {
        MI_CpuCopy8(me->name, &rt->localState.posX, 20);
        rt->localState.eventParam = me->nameLength;
    }
    gLinkLocalPlayerId = rt->localAid ? rt->localAid : 1;
    /* Let the multiboot scene show "LOADING GAME DATA..." and load the lobby
       at once (its go, Link_IsLoadSignalRaised); the host's start is awaited below. */
    gPlayerInputRecords[0].flags |= 0x2000;
    /* Leave "LOADING GAME DATA..." once the host is up (it picked its file
       and opened the lobby): pass the scene's handshake (Session_IsHandshakeDone, the
       latch a retail link step sets) and drop to link mode 0, so the lobby
       scene it fades to opens its recruit screen (mode 3, Coop_LobbyLink:
       the host's screen, not interactive) instead of "YOU ARE". */
    if (!Coop_PeerLinked() || !(gLocalInputRecord.flags & 0x1000))
        return;
    gLinkHandshakePassed = 1;
    gLinkLocalPlayerId = 0;
    Link_SetMode(0);
    /* The multiboot scene made the child heap (CreateHeapInSoundMemory, a root heap on
       a block of the sound heap) and mounted archive 7 (VS courses) in it.
       Nothing here plays a VS match: free both now, while the block is still
       sound, or the sound reset later corrupts the heap list and the main
       menu loops in FindContainHeap. */
    UnloadArchive(7);
    if (gSoundMemoryHeap != 0) {
        ((Heap *)gSoundMemoryHeap)->Destroy();
        gSoundMemoryHeap = 0;
    }
}
extern void *gCurrentScene;
extern u8 gSceneAlive;
extern u16 gNextSceneId;
extern dFdBrightness_c *gSceneFader;
void Coop_IntroLink(void) {
    CoopRuntime *rt = Coop_GetRt();
    Coop_Tick();
    if (rt != 0 && rt->autoStart) {
        return;
    }
    if (rt == 0 || rt->introFrames == 0)
        return;
    /* About 3 s of "YOU ARE" (the fade in included), then through the main
       menu (scene 1, dScDSMT_c): its init unloads the VS overlays and
       archive heap, and Coop_TakeAutoStart starts the saved file. */
    if (++rt->introFrames < 60)
        return;
    rt->introFrames = 0;
    rt->autoStart = 1;
    /* The guest's multiboot scene mounted archive 7 in the child heap
       (CreateHeapInSoundMemory), which is gone by the main menu: forget it there, or
       the menu's UnloadArchives frees it into a dead heap (data abort). */
    if (!rt->isHost)
        gArchiveTable[7].archive = 0;
    rt->goDelay = 0;
    rt->askState = 0;
    Coop_IntroAid(); /* back to player 0 outside the lobby, once the lobby is gone (mods/extra) */
    dScene_c::StartSceneFade(1, 0, 0x7fff);
}
void Coop_OnStartPrompt(void) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt != 0)
        rt->promptOpen = 1;
    if (rt != 0 && rt->askState != 0) {
        rt->askState = 2;
        rt->askTimer = 0;
    }
}
#pragma thumb on
int Coop_TakeAutoStart(void *menuFader) {
    CoopRuntime *rt = Coop_GetRt();
    /* Half a second into the main menu, put back the file picked before the
       lobby (the menu reloads the save) and start it. Until the fade takes
       over, the menu stays frozen. */
    if (rt == 0 || rt->autoStart == 0)
        return 0;
    /* A fade still running ignores the request: retry every 30 frames. */
    if (!rt->isHost)
        rt->localState.flags |= COOP_FLAG_READY; /* tell the host we are here */
    if ((rt->localState.flags >> 4) < 4)
        rt->localState.flags = (u8)((rt->localState.flags & 0x0f) | 0x40); /* DEBUG phase */
    if (++rt->autoStart >= 5) {
        rt->autoStart = 1;
        /* Start together: the host waits for the guest to reach this menu,
           the guest waits for the host's go (bit 6), 10 s at most. */
        if (rt->isHost && !rt->solo) {
            int i, ready = 1; /* every guest linked here (2 to 4 players), not the first one */
            for (i = 1; i < COOP_MAX_PLAYERS; i++)
                if ((rt->connectedMask & (1u << i)) && !(rt->peers[i].flags & COOP_FLAG_READY))
                    ready = 0;
            if (!ready && ++rt->askTimer < 20)
                goto hold;
            rt->hostAsking = 1;
        } else if (!rt->isHost && !rt->hostAsking && ++rt->askTimer < 20) {
            goto hold;
        }
        Session_Leave(); /* link mode 0, no session */
        MI_CpuCopy8(rt->savedFile, &gSaveBlock.file, sizeof(gSaveBlock.file));
        gSaveBlock.activeFile = rt->savedActive;
        {   /* the host's file keeps each one's real character: 0x41 the host's
               (the game's own), 0x43 the guest's (bit 7 once known) */
            u8 *f = (u8 *)&gSaveBlock.file;
            if (!rt->isHost)
                f[0x41] = (u8)Coop_SavedCharOf(f, rt->localAid);
        }
        Coop_StartFile(); /* StartFile(COOP_START_LEVEL, 0), no intro (mods/extra) */
        rt->localState.flags = (u8)((rt->localState.flags & 0x0f) | 0x50); /* DEBUG phase */
    }
hold:
    dScene_c::SetFaders((dFdBrightness_c *)menuFader);
    /* Keep the main menu hidden behind white until the adventure fades in. */
    *(vu16 *)0x0400006c = 0x4010;
    *(vu16 *)0x0400106c = 0x4010;
    return 1;
}
#pragma thumb off
int Coop_PeerLinked(void) {
    CoopRuntime *rt = Coop_GetRt();
    return rt != 0 && rt->active && rt->wmState == COOP_WM_RUNNING && rt->rxAge < 240;
}
int Coop_HostInIntro(void) { CoopRuntime *rt = Coop_GetRt(); return rt != 0 && rt->active && rt->isHost && rt->introFrames > 25; }
int Coop_IsActive(void) { CoopRuntime *rt = Coop_GetRt(); return rt != 0 && rt->active != 0; }
int Coop_IsHost(void) { CoopRuntime *rt = Coop_GetRt(); return rt != 0 && rt->active != 0 && rt->isHost != 0; }
int Coop_GetLocalAid(void) { CoopRuntime *rt = Coop_GetRt(); return rt != 0 ? (int)rt->localAid : 0; }


CoopPlayerState *Coop_GetLocalState(void) {
    CoopRuntime *rt = Coop_EnsureRt();
    return rt != 0 ? &rt->localState : 0;
}

const CoopPlayerState *Coop_GetPeerState(int aid) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0 || aid < 0 || aid >= COOP_MAX_PLAYERS)
        return 0;
    return &rt->peers[aid];
}

void Coop_SetSaveSelectGreen(int enabled) {
    CoopRuntime *rt = Coop_EnsureRt();
    if (rt != 0)
        rt->saveSelectGreen = (u8)(enabled ? 1 : 0);
}

int Coop_IsSaveSelectGreen(void) {
    CoopRuntime *rt = Coop_GetRt();
    return rt != 0 && rt->saveSelectGreen != 0;
}

/* The co-op HUD uses the VS bottom-screen icons (arc0 file 1 palettes):
   10 red, 11 blue, 12 yellow, 13 green Yoshi, whose scales (colours 14
   and 15) are black there. Give them the story palette's red-orange (a
   yellow-orange on the red Yoshi), and draw the life icon in this player's
   colour: host green, then red, blue, yellow. */
extern "C" u16 gLifeIconYoshi[];

/* (removed: unused) */

int Coop_PuppetToAid(int slot) {
    int localAid = Coop_GetLocalAid();
    int seen = 0;
    int aid;
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        if (aid == localAid)
            continue;
        seen++;
        if (seen == slot)
            return aid;
    }
    return 0;
}

int Coop_ColorAid(int playerNo) {
    if (!Coop_IsActive())
        return playerNo;
    return (playerNo == 0) ? Coop_GetLocalAid() : Coop_PuppetToAid(playerNo);
}

int Coop_IsPeerInStage(int slot, u8 levelId, s8 areaId) {
    CoopRuntime *rt = Coop_GetRt();
    int peerAid;
    const CoopPlayerState *st;
    if (rt == 0 || !rt->active)
        return 0;
    peerAid = Coop_PuppetToAid(slot);
    if ((rt->connectedMask & (1u << peerAid)) == 0)
        return 0;
    st = &rt->peers[peerAid];
    if ((st->flags & COOP_FLAG_IN_STAGE) == 0)
        return 0;
    /* Same course is enough: the castle's rooms are areas, and a door can
       leave the two consoles a frame or two apart (or on different area ids
       for the same room), which hid the other player for good. */
    (void)areaId;
    return st->levelId == levelId && Coop_SameStar(st->flags);
}

int Coop_ReadPuppetState(int slot, u8 levelId, s8 areaId, s32 *posXYZ, s16 *rotY, u16 *animId, u16 *animFrame) {
    CoopRuntime *rt = Coop_GetRt();
    int peerAid;
    const CoopPlayerState *st;
    if (!Coop_IsPeerInStage(slot, levelId, areaId))
        return 0;
    peerAid = Coop_PuppetToAid(slot);
    st = &rt->peers[peerAid];
    posXYZ[0] = st->posX;
    posXYZ[1] = st->posY;
    posXYZ[2] = st->posZ;
    *rotY = st->rotY;
    *animId = st->animId;
    *animFrame = st->animFrame;
    return 1;
}

CoopSync *Coop_GetSync(void) { return &Coop_GetRt()->sync; }
CoopEnemyBlock *Coop_TxEnemies(void) { CoopRuntime *rt = Coop_GetRt(); return rt->isHost ? &rt->broadcast.enemies : &rt->txEnemies; }
const CoopEnemyBlock *Coop_RxEnemies(void) { return &Coop_GetRt()->rxEnemies; }


CoopFx *Coop_LocalFx(void) {
    CoopRuntime *rt = Coop_GetRt();
    return rt != 0 ? &rt->localState.fx : 0;
}

const CoopFx *Coop_PeerFx(int slot) {
    CoopRuntime *rt = Coop_GetRt();
    return rt != 0 ? &rt->peers[Coop_PuppetToAid(slot)].fx : 0;
}

/* Per-peer "already replayed" counters for the dust and event streams. */

u8 *Coop_SeenEv(int slot) {
    return &Coop_GetRt()->remoteEv[Coop_PuppetToAid(slot) & 3];
}

void Coop_SendEvent(int type, int targetSlot, int arg) {
    CoopRuntime *rt = Coop_GetRt();
    if (rt == 0)
        return;
    rt->localState.fx.evType = (u8)type;
    rt->localState.fx.evTarget = (u8)Coop_PuppetToAid(targetSlot);
    rt->localState.fx.evArg = (u8)arg;
    rt->localState.fx.evSeq++;
}

int Coop_PublishLocalState(u8 levelId, s8 areaId, const s32 *posXYZ, s16 rotY, u16 animId, u16 animFrame, u8 ch, u8 hatCh) {
    CoopRuntime *rt = Coop_GetRt();
    int slotMask = 0;
    int slot;
    if (rt == 0 || !rt->active)
        return 0;
    rt->localState.magic = COOP_PKT_CHILD;
    rt->localState.flags = COOP_FLAG_ACTIVE | COOP_FLAG_IN_STAGE | (gCurrentStarId & 7) << 4; /* the star picked */
    rt->localState.levelId = levelId;
    rt->localState.areaId = (u8)areaId;
    rt->localState.posX = posXYZ[0];
    rt->localState.posY = posXYZ[1];
    rt->localState.posZ = posXYZ[2];
    rt->localState.rotY = rotY;
    rt->localState.animId = animId;
    rt->localState.animFrame = animFrame;
    rt->localState.character = ch;
    rt->localState.hatCharacter = hatCh;
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
        if ((rt->connectedMask & (1u << Coop_PuppetToAid(slot))) != 0)
            slotMask |= (1 << slot);
    }
    return slotMask;
}

} /* extern "C" */

/* ===== sm64ds-coop player glue (moved here for the ov002 .text budget) ===== */
#include "daPly_c.h"
#include "dExtAnmModel_c.h"
#include "SharedFilePtr.h"
#include "Particle__System.h"
#include "dCc_c.h"
extern daPly_c *gPlayers[];
extern unsigned char gGameMode;
static inline int IsVsMode(void) { return gGameMode == 1; }
void Coop_PlyApplyFx(daPly_c *p);
void Coop_PlyPublishFx(daPly_c *p);
int Coop_PlyBounce(daPly_c *other);
void Coop_PlyNoteDust(daPly_c *p);
void Coop_PlyFwd(daPly_c *target, int ev);
void Coop_SyncWorld(CoopFx *fx);
extern "C" u32 *Coop_Dbg(void);
/* ---- sm64ds-coop: puppet effects and player-vs-player interactions ----
   The puppet only mirrors its owner's position/animation; what made VS players
   touch each other is carried here in CoopFx: Yoshi's head (tongue) animation,
   dust puffs, airborne/speed for stomps, and both collision cylinders. With the
   owner's cylinders registered on the puppet, the dCc pass hits the LOCAL
   player exactly as in VS, and the local player's own VS code reacts to it.
   What that code does to the attacker (the stomp bounce) is sent back as an
   event, since only the owner's console can move its player. */
extern AnimFile gCarryPoseAnimationFile;
extern AnimFile gWCarryPoseAnimationFile;
extern AnimFile gYHeadEatOutAnimationFile;
extern AnimFile gYHeadEatFailAnimationFile;
extern AnimFile gYHeadEatSuccessAnimationFile;
extern AnimFile gYHeadEatAnimationFile;
extern AnimFile gWingFlutterAnimationFile;

static void *CoopHeadFile(int k) {
    switch (k) {
    case 1: return gCarryPoseAnimationFile.filePtr;
    case 2: return gWCarryPoseAnimationFile.filePtr;
    case 3: return gYHeadEatOutAnimationFile.filePtr;
    case 4: return gYHeadEatFailAnimationFile.filePtr;
    case 5: return gYHeadEatSuccessAnimationFile.filePtr;
    case 6: return gYHeadEatAnimationFile.filePtr;
    case 7: return gWingFlutterAnimationFile.filePtr;
    }
    return 0;
}

extern "C" {
extern daPly_c::State St_InYoshiMouth; /* St_InYoshiMouth */
extern daPly_c::State St_Walk; /* walk */
}

/* An interaction another console's player did to ours. `src` is its puppet. */
static void Coop_PlyOnEvent(daPly_c *p, daPly_c *src, int ev) {
    switch (ev) {
    case COOP_EV_BOUNCE:
        if (p->IsInAir())
            p->BounceOffPlayer();
        break;
    case COOP_EV_EATEN:
        if (p->EatenByYoshi(src))
            src->mObjInMouth = p; /* our InYoshiMouth step checks the eater holds us */
        break;
    case COOP_EV_HIDE:
        p->mFlags &= ~0x20000;
        src->mMouthHoldTimer = 90;
        p->HideInYoshiMouth();
        break;
    case COOP_EV_EGG:
        p->mAngle = src->mAngle;
        p->TurnIntoYoshiEgg();
        src->mObjInMouth = 0;
        break;
    case COOP_EV_SPIT:
        src->mObjInMouth = 0;
        p->BeSpitOut();
        break;
    case COOP_EV_ESCAPE: { /* the one we held broke free: we take the hit */
        Vector3 v = src->mPos;
        if (p->mObjInMouth == src)
            p->mObjInMouth = 0;
        p->Hurt(v, 1, 0, 0, (src->param1 + 1) & 0xff, 1);
        break;
    }
    }
}

void Coop_PlySyncEggs(daPly_c *p, int want);

int Coop_EggCount(daPly_c *p) {
    int i, n = 0;
    if (p->mHeldObjQueue == 0)
        return 0;
    for (i = 0; i < 5; i++)
        if (p->mHeldObjQueue[i] != 0)
            n++;
    return n;
}

static inline s16 CoopOfs(s32 a, s32 b) { return (s16)((a - b) >> 8); }

/* d_actor's TrackInDeathTable: the local console destroyed this for good. */
/* d_actor's TrackInDeathTable: the local console destroyed this for good.
   Ring entry: the id, | 0x4000 for "gone only" (Coop_NoteGone), or
   0x2000 | n for a dropped coin tagged -2 - n (Coop_TagCoins). */
extern "C" void Coop_NoteDeath(int id) {
    CoopRuntime *rt = Coop_GetRt();
    CoopFx *fx;
    if (id == -1 || rt == 0 || !rt->active || gGameMode == 1)
        return;
    if (id < -1 && id > -0x400)
        return; /* old tags: not shared */
    fx = &rt->localState.fx;
    fx->deaths[fx->deathCnt & 3] = (s16)id;
    fx->deathCnt++;
}

void Coop_PowersOut(daPly_c *p, CoopFx *fx);
void Coop_PlyPublishFx(daPly_c *p) {
    if (Coop_NativeRunning()) /* in a session every console runs this player itself */
        return;
    CoopFx *fx = Coop_LocalFx();
    int k = 0;
    if (fx == 0)
        return;
    if ((p->param1 & 0xff) == 3 && p->mModels.mHeadModels[3] != 0) {
        dExtAnmModel_c *h = (dExtAnmModel_c *)p->mModels.mHeadModels[3];
        int i;
        for (i = 1; i <= 7; i++) {
            if (h->file != 0 && (void *)h->file == CoopHeadFile(i)) {
                k = i;
                break;
            }
        }
        fx->headFrame = (u16)(h->currFrame >> 8);
    }
    fx->headAnim = (u8)(k | (p->mIsAirborne ? 0x20 : 0) | (p->mIsInAirState ? 0x40 : 0));
    fx->speedY = (s16)(p->mSpeed.y >> 8);
    fx->opacity = (u8)p->mOpacity;
    Coop_SyncWorld(fx);
    fx->scaleXZ = (u16)(p->mScale.x >> 4);
    fx->scaleY = (u16)(p->mScale.y >> 4);
    fx->status = (u16)((p->mIsNoControl ? 1 : 0) | (p->mIsTakingDamage ? 2 : 0) | (p->mInvincibleTimer ? 4 : 0) | (p->mUseAltBodyModel ? 8 : 0) | (Coop_EggCount(p) << 4) |
                       ((p->mInvincibleTimer > 0xff ? 0xff : p->mInvincibleTimer) << 8));
    fx->pstate = p->IsState(St_InYoshiMouth) ? 1 : 0;
    Coop_PowersOut(p, fx);
    {
        s32 g = (p->mPos.y - p->mGroundY) >> 8;
        fx->groundDy = (s16)(g > 0x7fff ? 0x7fff : g < -0x8000 ? -0x8000 : g);
    }
    fx->bodyFlags = p->mIsBodyClsnEnabled ? p->mdCcAcPos_c.flags : 1;
    fx->bodyVuln = p->mdCcAcPos_c.vulnFlags;
    fx->bodyOfs[0] = CoopOfs(p->mdCcAcPos_c.pos.x, p->mPos.x);
    fx->bodyOfs[1] = CoopOfs(p->mdCcAcPos_c.pos.y, p->mPos.y);
    fx->bodyOfs[2] = CoopOfs(p->mdCcAcPos_c.pos.z, p->mPos.z);
    /* The attack cylinder is live this frame iff it sits in the dCc list
       (it is linked at the head, and anything linked later sets its prev). */
    if (dCc_c::listHead == &p->mAttackClsn || p->mAttackClsn.prev != 0) {
        fx->atkFlags = p->mAttackClsn.flags;
        fx->atkVuln = p->mAttackClsn.vulnFlags;
        fx->atkRadius = (u16)(p->mAttackClsn.radius >> 8);
        fx->atkHeight = (u16)(p->mAttackClsn.height >> 8);
        fx->atkOfs[0] = CoopOfs(p->mAttackClsn.pos.x, p->mPos.x);
        fx->atkOfs[1] = CoopOfs(p->mAttackClsn.pos.y, p->mPos.y);
        fx->atkOfs[2] = CoopOfs(p->mAttackClsn.pos.z, p->mPos.z);
    } else {
        fx->atkFlags = 0;
        if (p->HasSleepBubble()) { /* idle attack slots carry the sleep bubble */
            fx->headAnim |= 0x80;
            fx->atkOfs[0] = (s16)(p->mSleepBubbleScale.x >> 4);
            fx->atkOfs[1] = (s16)(p->mSleepBubbleScale.y >> 4);
            fx->atkOfs[2] = (s16)(p->mSleepBubbleScale.z >> 4);
        }
    }
    {   /* events other consoles sent to us */
        int slot;
        int me = Coop_GetLocalAid();
        for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
            const CoopFx *pf = Coop_PeerFx(slot);
            u8 *seen = Coop_SeenEv(slot);
            if (pf == 0 || gPlayers[slot] == 0 || pf->evSeq == *seen)
                continue;
            *seen = pf->evSeq;
            if (pf->evTarget != me)
                continue;
            Coop_PlyOnEvent(p, gPlayers[slot], pf->evType);
        }
    }
}

void Coop_PowersOut(daPly_c *p, CoopFx *fx);
void Coop_PowersIn(daPly_c *p, const CoopFx *fx);
void Coop_PlyApplyFx(daPly_c *p) {
    const CoopFx *fx = Coop_PeerFx(p->mPlayerNo);
    if (fx == 0)
        return;
    {   /* its player put on another character's cap (or lost it): same
           change here, through the game's own model swap */
        const CoopPlayerState *st = (const CoopPlayerState *)((const u8 *)fx - 0x1c);
        u32 want = st->character & 3;
        if (p->mCapFlags != 0)
            p->UpdateCharacterChange();
        else if ((p->param1 & 3) != want)
            p->SetNewHatCharacter(want, 0, 1);
    }
    if ((p->param1 & 0xff) == 3 && p->mModels.mHeadModels[3] != 0) {
        dExtAnmModel_c *h = (dExtAnmModel_c *)p->mModels.mHeadModels[3];
        void *f = CoopHeadFile(fx->headAnim & 0xf);
        if (f != 0 && (void *)h->file != f)
            h->SetAnim((BCA_File *)f, 0x40000000, 0x1000, 0);
        h->currFrame = (fx32)((u32)fx->headFrame << 8);
    }
    p->mIsAirborne = (fx->headAnim >> 5) & 1;
    p->mIsInAirState = (fx->headAnim >> 6) & 1;
    p->mSpeed.y = (s32)fx->speedY << 8;
    p->mGroundY = p->mPos.y - ((s32)fx->groundDy << 8);
    p->mAttackClashed = 0;
    /* Out of a mouth/egg on its console: drop it here too (frees the egg). */
    /* Not while a local Yoshi holds it: its console enters the state a few
       frames late, and dropping it here would make our eater let go. */
    if ((fx->pstate & 1) == 0 && p->mEatingPlayer == 0 && p->IsState(St_InYoshiMouth)) {
        p->mEatingPlayer = 0;
        p->ChangeState(St_Walk);
    }
    Coop_PowersIn(p, fx);
    /* What makes a VS player hittable/eatable: mirror the owner's. */
    p->mIsNoControl = fx->status & 1;
    p->mIsTakingDamage = (fx->status >> 1) & 1;
    p->mInvincibleTimer = fx->status >> 8; /* its low bits drive the blink */
    p->mUseAltBodyModel = (fx->status >> 3) & 1; /* puffed cheeks: mouth full */
    Coop_PlySyncEggs(p, (fx->status >> 4) & 7); /* Yoshi's trailing eggs */
    if (fx->headAnim & 0x80) {
        p->mSleepStage = 2;
        p->mStatePhase = 0;
        p->mSleepBubbleScale.x = (s32)fx->atkOfs[0] << 4;
        p->mSleepBubbleScale.y = (s32)fx->atkOfs[1] << 4;
        p->mSleepBubbleScale.z = (s32)fx->atkOfs[2] << 4;
    } else {
        p->mSleepStage = 0;
    }
    p->mdCcAcPos_c.Clear();
    if ((fx->bodyFlags & 1) == 0) {
        p->mdCcAcPos_c.flags = fx->bodyFlags;
        p->mdCcAcPos_c.vulnFlags = fx->bodyVuln;
        p->mdCcAcPos_c.pos.x = p->mPos.x + ((s32)fx->bodyOfs[0] << 8);
        p->mdCcAcPos_c.pos.y = p->mPos.y + ((s32)fx->bodyOfs[1] << 8);
        p->mdCcAcPos_c.pos.z = p->mPos.z + ((s32)fx->bodyOfs[2] << 8);
        p->mdCcAcPos_c.Update();
    }
    p->mAttackClsn.Clear();
    if (fx->atkFlags != 0) {
        p->mAttackClsn.owner = p;
        p->mAttackClsn.flags = fx->atkFlags;
        p->mAttackClsn.vulnFlags = fx->atkVuln;
        p->mAttackClsn.radius = (fx32)fx->atkRadius << 8;
        p->mAttackClsn.height = (fx32)fx->atkHeight << 8;
        p->mAttackClsn.pos.x = p->mPos.x + ((s32)fx->atkOfs[0] << 8);
        p->mAttackClsn.pos.y = p->mPos.y + ((s32)fx->atkOfs[1] << 8);
        p->mAttackClsn.pos.z = p->mPos.z + ((s32)fx->atkOfs[2] << 8);
        p->mAttackClsn.Update();
    }
}

/* The local player was stomped by `other`: a puppet cannot bounce itself, so
   ask its console to (the landing dust and sounds still play here). */
int Coop_PlyBounce(daPly_c *other) {
    if (Coop_ReplOn() && !IsVsMode() && other->mPlayerNo != 0) { /* (a session: both bounce it) */
        Coop_SendEvent(COOP_EV_BOUNCE, other->mPlayerNo, 0);
        return 1;
    }
    return other->BounceOffPlayer();
}

/* Running/sliding dust of the local player: count it so puppets replay it. */
/* (removed: unused) */

/* The local player did something to a puppet that only its own console can
   carry out: forward it. */
void Coop_PlyFwd(daPly_c *target, int ev) {
    if (target != 0 && target->mPlayerNo != 0 && Coop_IsActive() && !IsVsMode())
        Coop_SendEvent(ev, target->mPlayerNo, 0);
}

void Coop_ApplySpawn(const CoopSpawn *q);
void Coop_MarkReplay(dActor_c *o);
int Coop_IsBg(const dActor_c *a);
int Coop_IsShared(dActor_c *a);
void Coop_PoseOut(dActor_c *a, CoopEnemy *e);
void Coop_DoObjEv(dActor_c *o, dActor_c *by, int kind);
dActor_c *Coop_FindObj(int id);
int Coop_IsHeldHidden(const dActor_c *a);
static inline int Coop_IsEnemyKind(const dActor_c *a) {
    u16 id = a->actorID;
    return (id >= 200 && id <= 202) || id == 206;
}
/* ---- world sync: kills, coins, stars, enemies, object hits ----
   Each console runs its own enemies and objects. What one player destroys
   for good (the level's death table: enemies, coins, boxes...), the coins it
   picks up, the stars it gets, the hits it deals to level objects and the
   cannon it opens are mirrored on the other consoles in the same course.
   Each enemy is run by the console whose player is nearest; the others snap
   theirs to it. */
#include "math/CalcLib.h"
#include "dEnemyBase_c.h"
#include "daCoin_c.h"
#include "daBmb_c.h"
#include "daObjCannonShutter_c.h"
extern "C" short gNumCoins[];
extern "C" signed char gNumStageStars[];
extern "C" signed char gCurrentSublevel;
extern "C" int IsCannonOpenInCurLevel(void);
extern "C" void OpenCannonInCurLevel(void);
void DeathTable_SetBit(int id);
unsigned int DeathTable_GetBit(int id);
int IsStarCollectedInCurLevel(int starID);
void CollectStarInCurLevel(int i);
int Coop_OwnsEnemy(const dActor_c *a);

/* The course's row of the death table (d_s_stage_methods' static
   sActorDeathTable[3][16], 0x0209f4f8 in the zero-shift link). */
signed char GetLevelPart(int level);
extern "C" u32 sActorDeathTable[3][16];
static inline u32 *Coop_DeathRow(void) {
    return sActorDeathTable[GetLevelPart(gCurrentSublevel)];
}

dActor_c *Coop_FindObj(int id);
int Coop_IsHeldHidden(const dActor_c *a);

/* An enemy whose position we share: ours to send (1), theirs to follow (2). */
/* (removed: unused) */

#if !COOP_NATIVE /* native sync: every console runs the enemies itself */
static void Coop_SyncEnemies(void) {
    dActor_c *a;
    int i, h, k = 0, n = 0;
    CoopSync *sy = Coop_GetSync();
    CoopEnemyBlock *b = Coop_TxEnemies();
    const CoopEnemyBlock *r = Coop_RxEnemies();
    u8 cnt = r->objCnt;
    b->level = gCurrentSublevel;
    b->flags = (IsCannonOpenInCurLevel() ? 1 : 0) | ((gSaveBlock.file.flags1 >> 30) & 2); /* 2: the "?" switch */
    /* what we run that the other player can see: the two nearest to it every
       frame, plus one more in turn */
    n = 0;
    if (gPlayers[1] != 0) {
        dActor_c *b0 = 0, *b1 = 0, *rot = 0;
        s32 d0 = 0x7fffffff, d1 = 0x7fffffff;
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
            s32 d;
            if (!Coop_IsShared(a))
                continue;
            d = Vec3_Dist(&a->mPos, &gPlayers[1]->mPos);
            if (d > 0xbb8000 /* 3000 */)
                continue;
            if (k++ == sy->enemyStart)
                rot = a;
            if (d < d0) {
                b1 = b0, d1 = d0;
                b0 = a, d0 = d;
            } else if (d < d1)
                b1 = a, d1 = d;
        }
        sy->enemyStart = sy->enemyStart + 1 < k ? sy->enemyStart + 1 : 0;
        if (b0 != 0)
            Coop_PoseOut(b0, &b->e[n++]);
        if (b1 != 0)
            Coop_PoseOut(b1, &b->e[n++]);
        if (rot != 0 && rot != b0 && rot != b1)
            Coop_PoseOut(rot, &b->e[n++]);
    }
    b->count = (u8)n;
    for (i = 0; i < COOP_SPQ; i++)
        if (sy->spq[i].age < 255)
            sy->spq[i].age++;
    h = 0;
    if (Coop_IsHost()) { /* the host's word: one of its spawned objects in turn */
        dActor_c *o, *pick = 0;
        int c = 0;
        for (o = dActor_c::Next(0); o != 0; o = dActor_c::Next(o))
            if (o->mDeathTableID <= -0x400 && !o->shouldBeKilled) {
                if (c == sy->liveNext)
                    pick = o;
                c++;
            }
        sy->liveNext = sy->liveNext + 1 < c ? sy->liveNext + 1 : 0;
        if (pick != 0) {
            CoopSpawn *q = &b->sp[h++];
            q->id = pick->mDeathTableID;
            q->parent = -1; /* a listing, not a spawn */
            q->actorID = pick->actorID;
            q->n = 0;
            q->age = 0;
            q->param = pick->param1;
            q->x = (s16)(pick->mPos.x >> 12);
            q->y = (s16)(pick->mPos.y >> 12);
            q->z = (s16)(pick->mPos.z >> 12);
            q->ry = pick->mAngle.y;
        }
    }
    for (i = 0; i < COOP_SPQ && h < 2; i++) {
        const CoopSpawn *q = &sy->spq[sy->spqSend++ & (COOP_SPQ - 1)];
        if (q->id != 0 && q->age < 30)
            b->sp[h++] = *q;
    }
    for (; h < 2; h++)
        b->sp[h].id = 0;
    i = r->level == gCurrentSublevel && Coop_IsPeerInStage(1, (u8)gCurrentSublevel, 0);
    if (!i || sy->objLevel != gCurrentSublevel) {
        sy->objLevel = i ? gCurrentSublevel : -1;
        sy->seenObj = cnt; /* hits from before we got here are not replayed */
        return;
    }
    /* object hits the other player dealt: deal them here, by its puppet */
    for (i = (u8)(cnt - sy->seenObj); i > 0; i--) {
        int ev;
        dActor_c *o;
        if (i > 4)
            continue;
        ev = r->objEv[(u8)(cnt - i) & 3];
        o = Coop_FindObj(ev & 0xfff);
        sy->dc[o != 0 ? 1 : 2]++;
        if (o == 0)
            Coop_Log(2, 0xff, ev & 0xfff, -1);
        sy->dlast[1] = (s16)ev;
        if (o != 0 && gPlayers[1] != 0) {
            int b4 = *(s32 *)((u8 *)o + 0x3e8);
            Coop_MarkReplay(o);
            Coop_DoObjEv(o, gPlayers[1], (ev >> 12) & 7);
            sy->dlast[2] = (s16)((b4 << 8) | (*(s32 *)((u8 *)o + 0x3e8) & 0xff)); /* debug: block state */
            sy->dc[5] = (u16)o->actorID;
            Coop_Log(2, (ev >> 12) & 7, ev & 0xfff, sy->dlast[2]);
        }
    }
    sy->seenObj = cnt;
    for (i = 0; i < 2; i++)
        Coop_ApplySpawn(&r->sp[i]);
    if ((r->flags & 1) && !IsCannonOpenInCurLevel()) {
        OpenCannonInCurLevel();
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
            if (a->actorID == 0xe)
                ((daObjCannonShutter_c *)a)->mOpening = 1;
    }
    for (i = 0; i < r->count && i < COOP_ENEMIES; i++) {
        const CoopEnemy *e = &r->e[i];
        for (h = 0; h < 6 && sy->hidden[h] != e->id; h++)
            ;
        if (e->aux & 0x80) { /* in their player's mouth: hold ours hidden */
            if (h == 6)
                for (h = 0; h < 6 && sy->hidden[h] >= 0; h++)
                    ;
            if (h < 6)
                sy->hidden[h] = e->id;
        } else if (h < 6)
            sy->hidden[h] = -1; /* back out (spat): follow it again */
        {   /* keep it: Coop_SkipActor puts ours on it every frame */
            CoopSnap *sn = &sy->snap[0];
            for (h = 0; h < COOP_SNAPS; h++)
                if (sy->snap[h].e.id == e->id) {
                    sn = &sy->snap[h];
                    break;
                } else if (sy->snap[h].age > sn->age)
                    sn = &sy->snap[h];
            if (sn->e.id == e->id && sn->age > 0 && sn->age < 10) {
                sn->vx = (((s32)e->x - sn->e.x) << 12) / sn->age;
                sn->vy = (((s32)e->y - sn->e.y) << 12) / sn->age;
                sn->vz = (((s32)e->z - sn->e.z) << 12) / sn->age;
            } else
                sn->vx = sn->vy = sn->vz = 0;
            sn->e = *e;
            sn->age = 0;
        }
    }
    for (h = 0; h < COOP_SNAPS; h++)
        if (sy->snap[h].age < 255)
            sy->snap[h].age++;
}
#else
static void Coop_SyncEnemies(void) {}
#endif

/* id | 0x4000: gone only (eaten, removed), not a death-table kill. */
static void Coop_ApplyDeath(int id) {
    dActor_c *a;
    int hid, h;
    CoopSync *sy = Coop_GetSync();
    if (id <= -0x400) /* something spawned: gone over there */
        sy->goneF[sy->goneNext & 7] = sy->logFrame, sy->gone[sy->goneNext++ & 7] = (s16)id;
    else if (id < 0)
        return;
    else {
        if (!(id & 0x4000))
            DeathTable_SetBit(id);
        id &= 0xfff;
    }
    a = Coop_FindObj(id);
    if (a == 0)
        return;
    Coop_Log(4, Coop_IsBg(a), id, a->actorID);
    hid = Coop_IsHeldHidden(a);
    for (h = 0; h < 6; h++)
        if (sy->hidden[h] == id)
            sy->hidden[h] = -1;
    if (a->actorID == 0x121 && gPlayers[0] != 0) {
        /* a red coin: count it here too (popup, star at 8); its 2 coins
           already came through coinGain */
        ((daCoin_c *)a)->CollectRedCoin(gPlayers[0]);
        gNumCoins[0] -= 2;
    }
    if (a->actorID == 179) /* a silver star: counted here too */
        gNumStageStars[0]++;
    (void)hid; /* what it dropped comes as its console's spawns */
    if (id <= -0x400) {
        a->mDeathTableID = -1; /* gone over there already: no echo */
        a->MarkForDestruction();
        return;
    }
    if (Coop_IsBg(a) && gPlayers[1] != 0) {
        /* a block or box: break it as the other player did (its animation,
           what it holds); removed for good in 2 s if it is still there */
        int k;
        for (k = 0; k < 4; k++)
            if (sy->pendT[k] != 0 && sy->pendId[k] == a->mDeathTableID)
                return; /* already breaking */
        k = sy->pendNext++ & 3;
        sy->pendId[k] = a->mDeathTableID;
        sy->pendT[k] = 120;
        Coop_MarkReplay(a);
        Coop_DoObjEv(a, gPlayers[1], COOP_OBJ_UNDER);
        Coop_DoObjEv(a, gPlayers[1], COOP_OBJ_POUND);
        Coop_DoObjEv(a, gPlayers[1], COOP_OBJ_ATK1);
        return;
    }
    a->MarkForDestruction();
}
extern "C" void *sEntranceObjs;
extern "C" u8 gCurrentEntranceId;
extern "C" u8 sNumEntranceObjs;

void Coop_FollowTo(int level);
extern "C" void Coop_FlagsRx(const CoopPlayerState *ps); /* the other's save word, ORed into ours */
void Coop_SyncWorld(CoopFx *fx) {
    CoopSync *rt = Coop_GetSync();
    int slot, i, mine = 0;
    s32 gain;
    if (rt->dc[6] != (u16)(u32)gPlayers[0]) { /* just spawned: our own entrance */
        /* LoadEntranceObjects puts player i at entrance entry (id + i) -- the
           scrapped 4-player story's spawns; alone, the game uses entry id */
        typedef struct { u16 raw; s16 x, y, z, rx, ry, rz; u16 param; } Ent;
        const Ent *e = (const Ent *)sEntranceObjs;
        int id = gCurrentEntranceId, k = id + (Coop_GetLocalAid() & 3);
        rt->dc[6] = (u16)(u32)gPlayers[0];
        if (e != 0 && k < sNumEntranceObjs) {
            s32 dx = e[k].x - e[id].x, dz = e[k].z - e[id].z;
            Coop_Log(12, k, dx, dz);
            if (dx > -400 && dx < 400 && dz > -400 && dz < 400) { /* the same spot, not another door */
                gPlayers[0]->mPos.x = (s32)e[k].x << 12;
                gPlayers[0]->mPos.y = (s32)e[k].y << 12;
                gPlayers[0]->mPos.z = (s32)e[k].z << 12;
                gPlayers[0]->mAngle.y = e[k].ry;
            }
        }
    }
    if (rt->syncLevel != gCurrentSublevel) { /* new course: counters restart */
        rt->syncLevel = gCurrentSublevel;
        rt->coinRemote = 0;
        for (i = 0; i < 6; i++)
            rt->hidden[i] = -1;
        for (i = 0; i < COOP_SNAPS; i++)
            rt->snap[i].age = 255, rt->snap[i].e.id = -1;
        for (i = 0; i < COOP_SPQ; i++)
            rt->spq[i].id = 0;
        for (i = 0; i < 8; i++)
            rt->gone[i] = 0;
        for (i = 0; i < 4; i++)
            rt->pendT[i] = rt->repT[i] = rt->pin[i][0] = 0;
        for (i = 0; i < 16; i++)
            rt->goneBits[i] = 0;
        rt->pad0 = 0;
        rt->pinPad = 0;
    }
    gain = gNumCoins[0] - rt->coinRemote;
    if (gain < 0) {
        rt->coinRemote = 0;
        gain = gNumCoins[0];
    }
    fx->coinGain = (u16)gain;
    for (i = 0; i < 8; i++)
        if (IsStarCollectedInCurLevel(i))
            mine |= 1 << i;
    fx->starMask = (u8)mine;
    /* switches pressed, keys and doors opened (save flags, high half):
       what one player did counts for both */
    {   /* and one word of the save file per frame (flags, cannons, stars):
           eventSeq/Type/Param carry it, deathPage's high nibble says which */
        CoopPlayerState *ls = Coop_GetLocalState();
        u32 v = ((u32 *)&gSaveBlock.file)[rt->logFrame & 15];
        ls->eventSeq = (u16)v;
        ls->eventType = (u8)(v >> 16);
        ls->eventParam = (u8)(v >> 24);
    }
    {   /* one page of our death table per frame */
        fx->deathPage = (u8)((rt->pageOut & 15) | (rt->logFrame & 15) << 4);
        fx->deathWord = Coop_DeathRow()[rt->pageOut & 15] | rt->goneBits[rt->pageOut & 15];
        rt->pageOut++;
    }
    rt->logFrame++;
#if COOP_SWEEP /* DEBUG: the host visits every level, 10 s each, and logs the heap room (KB) */
    if (Coop_IsHost() && Memory::rootHeapPtr != 0 && (rt->logFrame & 511) == 450) {
        int lv = (u8)gCurrentSublevel;
        Coop_Log(13, lv, (int)(Memory::rootHeapPtr->VMaxAllocatableSize() >> 10),
                 (int)(Memory::rootHeapPtr->VMemoryLeft() >> 10));
        {
            int nx = lv + 1; /* the big courses only */
            while (nx < 29 && !((0x196575c0u >> nx) & 1))
                nx++;
            if (nx < 29)
                Coop_FollowTo(nx);
        }
    }
#endif
    if (!Coop_Native()) /* native sync: the enemy block carries the inputs */
        Coop_SyncEnemies();
    for (i = 0; i < 4; i++)
        if (rt->repT[i] != 0)
            rt->repT[i]--;
    for (i = 0; i < 4; i++)
        if (rt->pendT[i] != 0 && --rt->pendT[i] == 0) {
            dActor_c *o = Coop_FindObj(rt->pendId[i]);
            if (o != 0) {
                Coop_Log(9, 0, rt->pendId[i], o->actorID);
                o->MarkForDestruction();
            }
        }
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
        int aid = Coop_PuppetToAid(slot) & 3;
        const CoopPlayerState *pst = Coop_GetPeerState(aid);
        const CoopFx *pf = &pst->fx;
        u8 n;
        s32 d;
        if (gPlayers[slot] != 0 && gPlayers[0]->mEatingPlayer == gPlayers[slot] && pst->levelId != (u8)gCurrentSublevel)
            Coop_FollowTo(pst->levelId); /* it swallowed us and left */
        if (Coop_Native()) {
            /* native sync: each console's level is its own (a shared one runs
               in lockstep), only the save is merged, wherever each one is */
            if (Coop_PeerLinked())
                Coop_FlagsRx(pst); /* its trigger words (mods/extra/coop_flags.cpp) */
            rt->seenDeath[aid] = pf->deathCnt;
            rt->seenCoin[aid] = 0;
            continue;
        }
        if (!Coop_IsPeerInStage(slot, (u8)gCurrentSublevel, 0)) {
            rt->seenDeath[aid] = pf->deathCnt; /* elsewhere: nothing to replay later */
            rt->seenCoin[aid] = 0;
            continue;
        }
        n = (u8)(pf->deathCnt - rt->seenDeath[aid]);
        if (n > 4)
            n = 4;
        for (i = n; i > 0; i--)
            Coop_ApplyDeath(pf->deaths[(u8)(pf->deathCnt - i) & 3]);
 rt->seenDeath[aid] = pf->deathCnt;
        {
            /* the other's page: whatever is gone there goes here (sent again
               and again: nothing is missed) */
            u32 nw = pf->deathWord & ~(Coop_DeathRow()[pf->deathPage & 15] | rt->goneBits[pf->deathPage & 15]);
            rt->goneBits[pf->deathPage & 15] |= nw;
            for (i = 0; nw != 0; i++, nw >>= 1)
                if (nw & 1)
                    Coop_ApplyDeath(0x4000 | (((pf->deathPage & 15) << 5) + i));
        }
        d = (s32)pf->coinGain - rt->seenCoin[aid];
        if (d > 0 && d < 200) {
            gNumCoins[0] += (short)d;
            rt->coinRemote += (u16)d;
        }
        rt->seenCoin[aid] = pf->coinGain;
        if (rt->pinPad == 0) /* first frame together here: what it had before stays */
            rt->pad6 = pf->starMask, rt->pinPad = 1;
        rt->pad0 |= pf->starMask & ~rt->pad6; /* taken over there now: ours goes */
        rt->pad6 = pf->starMask;
        for (i = 0; i < 8; i++)
            if ((pf->starMask >> i) & 1 & ~(mine >> i))
                CollectStarInCurLevel(i);
        Coop_FlagsRx(pst);
    }
    if (rt->pad0 != 0) {
        dActor_c *a = 0;
        while ((a = dActor_c::FindWithActorID(0xb2, a)) != 0)
            if ((rt->pad0 >> (*((u8 *)a + 0x49d) & 7)) & 1)
                a->MarkForDestruction();
    }
}



/* Coins an enemy just dropped (SpawnCoin: 120 units above it) get a shared
   tag, -2 - its death id, on every console: picking one up then removes the
   others' copy (never written to the death table: negative ids are skipped). */



/* Coop_SaveSync: mods/extra/coop_native.cpp (the mirror save waits for a
   moment with no lockstep frame to hold) */

#pragma thumb on
/* The lobby's figures (slot 0 the host, 1 the guest): their characters in the
   host's file, -1 while the guest has not got it yet. */
extern "C" int Coop_LobbyChar(int slot) {
    CoopRuntime *rt = Coop_GetRt();
    const u8 *f;
    if (rt == 0)
        return -1;
    if (rt->isHost)
        f = (const u8 *)&gSaveBlock.file;
    else if (rt->peers[0].magic != 0)
        f = (const u8 *)&rt->peers[0].fx;
    else
        return -1;
    slot = Coop_SeatAid(slot); /* (the seats in aid order) */
    if (slot < 0)
        return -1;
    return Coop_SavedCharOf(f, slot);
}
#pragma thumb off

#if COOP_THUMB_RUNTIME
/* Thumb runtime helper: mwccarm Thumb code calls it, the ARM-only retail never did. */
extern "C" long long _ll_mul(long long a, long long b) { return a * b; }
#endif


