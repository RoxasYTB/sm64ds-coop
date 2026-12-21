//cpp
#include "base_types.h"
#include "coop.h"
#include "nitro/mb/mb_internal_views.h"
#include "nitro/mi/mi_memory_ops.h"
#include "game/player/player_input_log.h"
#include "engine/link/wireless_settings.h"
#include "engine/link/wireless_session.h"
#include "nitro/mb/mb_api.h"
#include "nitro/wm/wm_internal_views.h"
#include "audio/channel_level_meter.h"
#include "engine/heap/memory_api.h"
#include "nitro/fs/fs_internal_views.h"
#include "nitro/fs/fs_archives.h"
#include "nitro/wm/wm_functions.h"
#include "nitro/pad/pad_input.h"
#include "engine/input/controller_state.h"
#include "game/actor/profile_ids.h"
extern PadInputState g_controller_inputs[];
#include "nitro/spi/spi_touch_panel.h"
#include "nitro/os/os_threads.h"
#include "nitro/os/os_ticks.h"
#include "nitro/wm/wm_types.h"
#include "engine/file/file_share_table.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_formatted_print.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/fs/fs_file_handle.h"
#include "nitro/card/card_rom_read.h"
#include "engine/file/file_share_allocator.h"
#include "nitro/fs/fs_overlays.h"
#include "nitro/wbt/wbt_internal.h"
#include "nitro/hw/io_registers.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/wm/wm_work_area.h"
#include "engine/heap/heap_core.h"
#include "game/scene/scene_base.h"
#include "engine/file/archive_table.h"
#include "engine/display/fader_brightness.h"
#include "game/framework/process_root.h"
#include "menu/message/message_screen.h"
#include "engine/save/save_section.h"

/* NitroSDK's FS_IsBusy (fs_file.h). */
static inline int FS_IsBusy(const FSFile *p_file) {
    return (p_file->stat & FS_FILE_STATUS_BUSY) != 0;
}

/* The link module and the wireless layer under it: the input record each
   console samples every frame (g_local_input_record), the four players' copies of
   it (g_player_input_records), the link's status and error bits (g_link_status_flags) and
   their accessors, the per-frame step for each link mode (link_step:
   local only, wireless, download-play parent), and below them the WM
   parent/child state machine, the measured-channel pick, data sharing, the
   WBT file share and the child's "rom" archive over it. No file name for it
   survives in the ROM: Link.cpp is coined.

   One translation unit, 121 functions:
   - Start: cstd::sqrt is its own unit with its own .init and .ctors, and
     link_has_file_read_failed is the first function after it.
   - End: SaveData2 is its own unit; its private magic g_save_magic is used
     by its three functions and nothing else.
   - Data: the bss run from g_link_initialized (the status words, the send
     packet g_link_send_packet, the two input records, the parent parameters
     g_link_parent_param_template and the profiles g_player_profiles and
     g_download_play_profiles) is used by the link half and the wireless half
     alike, their words interleaved.
   - Static init: s_empty_init's empty constructor gives the file its .init
     (a bx lr) and .ctors word. Both sit directly after cstd::sqrt's, the
     unit before.
   - Order: mwccarm emits a file's functions in reverse source order, so
     the file runs from the highest address (OS_InitTick_Veneer) down.
     link_step_wireless also carries clear_link_errors inlined, and only a
     function in the same file can be inlined.

   Everything here has C linkage; it is C++ for Memory::allocate
   (link_step_download_play_parent, link_allocate_or_free, link_allocate_buffers) and the
   file-scope object. */

#define HW_SYSTEM_CLOCK 33514000

typedef struct {
    int start;
    int end;
} Entry;
/* WFS's ROM-table block: one leading word, then variable-length sections
 * whose first word is their uncompressed length. The FAT section comes first. */
typedef struct {
    u32 length;
    u8 data[1];
} wfs_table_section;
typedef struct {
    u32 largest_file_size;
    wfs_table_section fat;
} wfs_table_block;
struct Pair {
    int *f0;
    int f4;
};
typedef struct {
    char stack[1024];
    OSThread thread;
    /* 0x494, just past the OSThread (0x94 bytes in this SDK). In this SDK a
       thread queue is a u16 bitmask, and OS_InitThreadQueue is a store of 0,
       which is the only use of it in src/ (wf_si_create_task_thread). */
    OSThreadQueue thread_queue;
} wf_si_task;
typedef struct {
    u32 kind : 4;
    u32 packet_size_high : 4; /* bits 8-11 of the packet size */
    u32 length : 24;
    u32 offset;
    u8 packet_size_low;
} open_request;
typedef struct {
    u32 f0 : 4;
    u32 f4 : 4;
    u32 f8 : 24;
    u32 arg;
    u8 packet_size_low;
    u8 tail_0;
    u8 tail_1;
    u8 tail_2;
    s16 pad_0c;
} raw_msg;
typedef char
    WFSParentContextListMustBe0xc0[(int)&((WFSParentContext *)0)->list == 192 ? 1 : -1];
typedef char WFSChildContextRecvPktBmpBufMustBe0xc70
    [(int)&((WFSChildContext *)0)->recv_pkt_bmp_buf == 3184 ? 1 : -1];
struct EmptyInit {
    EmptyInit() {}
};

extern "C" {

extern void MB_End(void);
extern u32 MB_GetSegmentLength(FSFile *file);
extern int MB_Init(void *work, const MBUserInfo *user, int ggid0, int ggid1, u16 tgid, int dma);
extern int MB_ReadSegment(FSFile *file, void *buf, u32 len);
extern int MB_RegisterFile(MBGameRegistry *game_reg, const void *buf);
extern int MB_SetParentCommParam(int parentMaxSize, int childMaxSize, int maxEntry);
extern int MB_StartParent(int channel);
extern void OS_GetMacAddress(void *p);
extern void OS_GetOwnerInfo(void *dst);
extern int OS_GetTickLo(void);
extern void WBT_MpChildRecvHook(int data, int length);
extern void WBT_MpParentRecvHook(int data, int length, int aid);

extern void wait_for_v_blank(void);
extern void read_touch_panel(TPData *out);
extern WMErrCode WMi_SetMPParentFlag(WMCallbackFunc callback, u32 param);

extern const char g_wbt_block_user_data[32] = {0};
u8 g_link_present_player_count = 1;
u8 g_link_needs_buffers __attribute__((aligned(4))) = 1;
int g_channel_measure_state = 3;
/* \x0a, not \n: without -nomapcr, mwccarm compiles \n to 0x0d, and the
   ROM has 0x0a. */
char s_force_wakeup_card_message[72] =
    "WFSi_ForceWakeupCard() called! (unknown bug has been force-recovered)\x0a";
char s_wfs_rom_archive_name[] = "rom";
u8 g_link_initialized;
u8 g_channel_measure_candidate_count;
u8 g_profile_exchange_countdown;
u8 g_link_resync_countdown;
u8 g_owner_language;
u8 g_link_mode;
u8 g_link_posted_player_count;
unsigned char g_channel_measure_done;
u8 g_link_local_player_id;
unsigned short g_link_buffer_mode;
s16 g_channel_measure_outcome;
u16 g_link_status_flags;
u16 g_parent_tgid;
unsigned short g_wireless_aid;
unsigned short g_link_channel;
unsigned short g_wireless_entry_open;
u16 g_link_handshake_passed;
unsigned short g_channel_measure_best_ratio;
int g_wfs_stat;
void *g_mb_work_buffer;
s32 g_download_play_stop_request;

/* The WMParentParam wireless_set_parent_parameter hands to WM_SetParentParameter. */
WMParentParam *g_wireless_parent_param;

void *g_link_unused_buffer;
void *g_wm_system_buffer;
s32 g_download_play_parent_step;
WMBssDesc *g_parent_bss_desc;
unsigned int g_mp_send_buffer_size;
int g_wireless_target_mode;
void *g_mp_send_buffer;
unsigned int g_mp_recv_buffer_size;
void *g_mp_recv_buffer;
s32 g_download_play_unused_step;
int g_download_play_wait_released;
WMDataSharingInfo *g_data_sharing_info;
s32 g_download_play_all_bootable;
void *g_mb_segment_buffer;
WMDataSet *g_data_sharing_set;
int g_wfs_initialized;
int g_wfs_unused_flag;
int g_wfs_wakeup_card_counter;
ChannelMeasureCallback g_channel_measure_callback;
int g_wireless_status;
int g_prev_link_mode;
u8 g_download_play_child_accepted[4]; /* slot 0 is unused; uses start at g_download_play_child_accepted_from_aid1 */
extern u8 g_download_play_child_accepted_from_aid1[];
u16 g_player_mac_addresses[4][3];
u16 g_download_play_mac_addresses[4][3];
extern u16 g_download_play_mac_addresses_from_aid1[][3];
u16 g_channel_measure_candidates[14];
MBGameRegistry g_link_game_registry;

/* g_link_send_packet is the packet this console sends each frame, packed from
   the local record and unpacked the same way into g_player_input_records below: +0x0
   flags, +0x2 frame, +0x6 keys, +0x8/+0x9/+0xa touch x/y/touch (one byte
   each), +0xb input_yaw, +0xd g_link_posted_player_count, +0xe g_owner_language, +0xf the
   0x11 bytes at the record's 0x12. While g_profile_exchange_countdown counts down it
   carries instead a chunk index at +0x2 and one of the 0x16-byte chunks at
   g_player_profiles at +0x3. */
u8 g_link_send_packet[32] __attribute__((aligned(32)));

/* The WMParentParam template link_init keeps. */
WMParentParam g_link_parent_param_template;

/* A player's 0x16-byte profile as the link exchanges it (link_step_wireless sends
   them a chunk at a time): the owner's favourite colour and nickname.
   g_download_play_profiles and g_player_profiles are each a table of four (0x58 bytes,
   cleared by link_init); link_get_player_profile hands out player i's from
   g_download_play_profiles in link mode 3 and from g_player_profiles otherwise. Off a
   download-play child link_init fills in entry 0 of both from the owner
   settings. Entries 1..3 of
   g_download_play_profiles are the download-play children's, which link_step_download_play_parent
   fills in as they connect. */
MBUserInfo g_player_profiles[4];
MBUserInfo g_download_play_profiles[4];
InputLogRecord g_local_input_record;
InputLogRecord g_player_input_records[4];
/* (g_wfs_task_block, the WFS task block with its OSThread at +0x400, and
   g_wm_status, the WFS WMStatus: gone with the file share, nothing names them) */
WFSWork g_wfs_work __attribute__((aligned(32)));
extern char g_wfs_work_context[];
extern char g_wfs_recv_msg_args[];
extern u8 g_wfs_recv_msg_packet_lows[];
extern u8 g_wfs_recv_msg_tail_bytes[];

int wireless_reset(void);
int link_poll_handshake(void);
void link_clear_handshake_latch(void);
int link_is_load_signal_raised(void);
void link_raise_load_request(void);
void link_step(void);
void link_step_local(void);
void link_step_download_play_parent(void);
void link_on_channel_measured(ChannelLevelReply *reply);
void link_on_parent_state_changed(u16 aid, u32 status, void *arg);
void link_step_wireless(void);
void *link_allocate_or_free(void *arg, unsigned int size, void *ptr);
void link_on_wfs_state_changed(int state);
void channel_measure_report(int x);
void channel_measure_set_state(int v);
void channel_measure_end_wm(void);
void channel_measure_finish(short v);
int channel_measure_measure_next(u16 channel);
void channel_measure_begin(void);
void channel_measure_wm_callback(void *arg);
int wireless_start_data_sharing(void);
int wireless_start_mp(void);
int wireless_start_connect(void);
int wireless_start_parent(void);
int wireless_set_parent_parameter(void);
int wireless_set_indication_callback(void);
int wireless_power_off(void);
int wireless_power_on(void);
int wireless_disable(void);
int wireless_enable(void);
int wireless_set_entry(void);
void wireless_on_start_mp(void *arg);
void wireless_on_start_connect(void *arg);
void wireless_on_start_parent(void *arg);
void wireless_on_set_parent_parameter(void *arg);
void wireless_on_reset(void *arg);
void wireless_on_indication(void *arg);
void wireless_on_power_off(void *arg);
void wireless_on_power_on(void *arg);
void wireless_on_disable(void *arg);
void wireless_on_enable(void *arg);
void wireless_on_set_entry(void *arg);
void wireless_reload_parent_param(void);
void *wireless_get_shared_data(unsigned short aid);
int wireless_step_data_sharing(unsigned char *send_data, unsigned short *out);
int wireless_get_aid(void);
int wireless_get_status(void);
void wireless_shutdown(void);
void wireless_start_as_child(void);
void wireless_start_as_parent(void);
void link_allocate_buffers(unsigned short arg);
void WFS_EnableSync(u32 val);
int WFS_GetCurrentBitmap(void);
int WFS_GetStatus(void);
void WFS_End(void);
void WFS_Start(void);
void wf_si_on_child_system_callback(void *arg);
void wf_si_realloc_bitmap(WFSChildContext *child, int n);
void wf_si_on_parent_system_callback(void *arg);
void WFSi_ForceWakeupCard(void);
void wf_si_port_callback(void *arg);
void wf_si_on_set_mp_data_done(void *arg);
void wf_si_set_mp_data(void);
void wf_si_read_request(FSFile *file);
void wf_si_from_busy_to_free(WFSParentContext *area, WFSiFileList *node);
void wf_si_from_alive_to_busy(WFSParentContext *area, WFSiFileList *node);
void wf_si_from_busy_to_alive(WFSParentContext *area, WFSiFileList *node);
WFSiFileList *wf_si_from_free_to_busy(WFSParentContext *area);
void wf_si_move_list(WFSiFileList **from, WFSiFileList **to, WFSiFileList *node);
WFSiFileList *wf_si_find_alive_for_id(WFSParentContext *area, int blockId);
WFSiFileList *wf_si_find_busy(WFSParentContext *area, int offset, int size);
WFSiFileList *wf_si_find_alive(WFSParentContext *area, int offset, int size);
void wf_si_send_open_ack(char *context, WFSiFileList *node, int);
void wf_si_send_ack(void);
void wf_si_on_send_message_done(void *arg);
void wf_si_end_task_thread(void);
void wf_si_create_task_thread(void);
void wf_si_task_thread(void);
void wf_si_notify_busy(void);
int wf_si_replace_rom_archive(int *cursor);
void wf_si_load_tables(void);
int wf_si_rom_archive_proc(FSFile *self, int sel);
int wf_si_write_rom_callback(FSArchive *p_arc, const void *src, u32 pos, u32 size);
int wf_si_read_rom_callback(FSArchive *p_arc, void *dst, u32 pos, u32 size);
int mac_address_is_zero(unsigned short *o);
int mac_address_equals(unsigned short *a, unsigned short *b);
void wait_for_v_blank_veneer(void);
u64 tick_get_microseconds(void);
u64 tick_get_milliseconds(void);
void OS_InitTick_Veneer(void);

void WFS_Init(int is_parent, int port, void (*stateCallback)(int),
                   void *(*allocFunc)(void *arg, unsigned int size, void *ptr), void *allocArg);

/* OS_InitTick_Veneer -- tail-call veneer to OS_InitTick:
 * ldr ip, [pc]; bx ip; then the target's address.
 */

void OS_InitTick_Veneer(void) {
    OS_InitTick();
}

/* The OS tick count in milliseconds: ticks * 64 / (HW_SYSTEM_CLOCK / 1000).
 * A tick is 64 system-clock cycles (OSi_TICK_TIMERCONTROL runs timer 0 at
 * prescaler 64). pret's pokediamond spells the same expression in
 * Timer3CountToMilliSeconds. show_crash_screen hands the result to screen_print_text
 * with the time template "99h59m59s999".
 * The quotient goes through _ll_udiv. */

u64 tick_get_milliseconds(void) {
    return OS_GetTick() * 64ULL / (HW_SYSTEM_CLOCK / 1000);
}

/* The OS tick count in microseconds: ticks * 64 * 1000 / (HW_SYSTEM_CLOCK /
 * 1000). A tick is 64 system-clock cycles (OSi_TICK_TIMERCONTROL runs timer
 * 0 at prescaler 64), and HW_SYSTEM_CLOCK is the SDK's 33514000.
 * The quotient goes through _ll_udiv. */

u64 tick_get_microseconds(void) {
    return OS_GetTick() * 64000ULL / (HW_SYSTEM_CLOCK / 1000);
}

/* wait_for_v_blank_veneer -- tail-call veneer to wait_for_v_blank:
 * ldr ip, [pc]; bx ip; then the target's address.
 */

void wait_for_v_blank_veneer(void) {
    wait_for_v_blank();
}

/* 1 if two 6-byte MAC addresses (three halfwords each) are equal, else 0.
   The parent's WM_StartParent callback (wireless_on_start_parent) admits a child
   with it, and link_step_wireless matches addresses with it. */
int mac_address_equals(unsigned short *a, unsigned short *b) {
    int i;
    for (i = 0; i < 3; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

/* 1 if a 6-byte MAC address (three halfwords) is all zero, else 0.
   link_step_wireless skips the empty entries of its address table with it. */
int mac_address_is_zero(unsigned short *o) {
    int i;
    for (i = 0; i < 3; i++) {
        if (o[i] != 0)
            return 0;
    }
    return 1;
}

/* sm64ds-coop: the Download-Play file share (WFS) is gone; its work block
   g_wfs_work now holds the co-op runtime. Only the entry points the link
   code still names remain, as no-ops. */
void WFS_Init(int is_parent, int port, void (*stateCallback)(int),
                   void *(*allocFunc)(void *arg, unsigned int size, void *ptr), void *allocArg) {}
void WFS_Start(void) {}
void WFS_End(void) {}
int WFS_GetStatus(void) { return 0; }
int WFS_GetCurrentBitmap(void) { return 0; }
void WFS_EnableSync(u32 val) {}

/* Allocate the link's buffers. On a download-play child, rebuild the parent's WMBssDesc into g_parent_bss_desc, keep its
   channel in g_link_channel (and in g_link_parent_param_template's channel) and step its tgid. */
void link_allocate_buffers(unsigned short arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Start the link as the parent (target mode 3), as wireless_start_as_child does
   for a child: from idle enable the hardware, while starting retarget,
   while running as child retarget and reset. link_step_wireless starts it
   from idle when g_link_mode is 1. */
void wireless_start_as_parent(void) {
    switch (g_wireless_status) {
    case 0:
        g_wireless_status = 2;
        g_wireless_target_mode = 3;
        wireless_enable();
        break;
    case 2:
        g_wireless_target_mode = 3;
        break;
    case 4:
        g_wireless_target_mode = 3;
        wireless_reset();
        break;
    case 1:
    case 3:
        break;
    }
}

/* Start the link as a child (target mode 4): from idle, mark it starting
   (status 2) and enable the hardware (wireless_enable); while starting,
   just retarget; while running as parent, retarget and reset
   (wireless_reset), which reconnects as a child. link_step_wireless starts it
   from idle when g_link_mode is 2. */
void wireless_start_as_child(void) {
    switch (g_wireless_status) {
    case 0:
        g_wireless_status = 2;
        g_wireless_target_mode = 4;
        wireless_enable();
        break;
    case 2:
        g_wireless_target_mode = 4;
        break;
    case 3:
        g_wireless_target_mode = 4;
        wireless_reset();
        break;
    case 1:
    case 4:
        break;
    }
}

/* Shut the link down by its status g_wireless_status: while starting (2),
   clear the target mode g_wireless_target_mode so the callback chain winds down;
   while running (3 or 4), clear it and reset (wireless_reset). Idle or
   error does nothing. link_init calls it when a handshake times out,
   link_step when the link mode drops to 0, and the card pull-out
   thread card_pulled_out_thread until the status reads 0 or 1. */
void wireless_shutdown(void) {
    switch (g_wireless_status) {
    case 0:
        break;
    case 1:
        break;
    case 2:
        g_wireless_target_mode = 0;
        break;
    case 3:
    case 4:
        g_wireless_target_mode = 0;
        wireless_reset();
        break;
    }
}

/* The link status g_wireless_status: 0 idle, 1 error, 2 starting, 3 running
   as parent, 4 running as child (wireless_on_start_mp copies the target mode
   into it). */
int wireless_get_status(void) {
    return g_wireless_status;
}

/* This console's AID, g_wireless_aid (0 for the parent); wireless_on_start_connect
   keeps it once connected and wireless_on_reset clears it on a reset. */
int wireless_get_aid(void) {
    return g_wireless_aid;
}

/* Step the data sharing: WM_StepDataSharing sends send_data and receives into
   g_data_sharing_set.
   On success store the received set's receivedBitmap in *out and return 1;
   else 0. */
int wireless_step_data_sharing(unsigned char *send_data, unsigned short *out) {
    if (WM_StepDataSharing(g_data_sharing_info, send_data, g_data_sharing_set) != WM_ERRCODE_SUCCESS)
        return 0;
    *out = g_data_sharing_set->receivedBitmap;
    return 1;
}

/* daPly_c aid's packet in the last shared-data step: WM_GetSharedDataAddress
   on the sharing info g_data_sharing_info and received set g_data_sharing_set.
   link_step_wireless unpacks each player's packet through it. */
void *wireless_get_shared_data(unsigned short aid) {
    return WM_GetSharedDataAddress(g_data_sharing_info, g_data_sharing_set, aid);
}

/* Reload the parent parameters from the template at g_link_parent_param_template
 * and give the session the next tgid. */
void wireless_reload_parent_param(void) {
    MI_CpuCopy32(&g_link_parent_param_template, g_wireless_parent_param, sizeof(WMParentParam));
    g_parent_tgid = g_parent_tgid + 1;
    g_wireless_parent_param->tgid = g_parent_tgid;
}

/* Empty: the callback wireless_set_entry hands its open/close-entry request. */
void wireless_on_set_entry(void *arg) {}

/* The callback wireless_enable hands WM_Enable. On success, for target mode g_wireless_target_mode 0 disable the
   hardware again (wireless_disable); for 3 or 4 power it on (wireless_power_on).
   An error sets the link status g_wireless_status to 1. */
void wireless_on_enable(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback wireless_disable hands WM_Disable. On success the link status g_wireless_status drops to 0 (idle),
   and a pending target mode g_wireless_target_mode starts the link again: 3 as
   parent (wireless_start_as_parent), 4 as child (wireless_start_as_child). An error sets the
   status to 1. */
void wireless_on_disable(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback wireless_power_on hands WM_PowerOn. On success, for target mode g_wireless_target_mode 0 power off again
   (wireless_power_off). For 3 (parent), install the indication callback
   (wireless_set_indication_callback), then set the parent up (wireless_reload_parent_param,
   wireless_set_parent_parameter); for 4 (child), install it and connect
   (wireless_start_connect). A refused request clears the mode and resets
   (wireless_reset). An error sets the link status g_wireless_status to 1. */
void wireless_on_power_on(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback wireless_power_off hands WM_PowerOff. On success, for target mode g_wireless_target_mode 0 disable the
   hardware (wireless_disable); for 3 or 4 power it on again (wireless_power_on).
   An error sets the link status g_wireless_status to 1. */
void wireless_on_power_off(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Empty: the WM indication callback wireless_set_indication_callback installs. */
void wireless_on_indication(void *arg) {}

/* A file-scope object with an empty inline constructor. mwcc emits the
   4-byte bx lr. The object stays static so the linker drops
   it: the cartridge has no storage for it, since this file's .bss run
   starts, right after cstd_sqrt's. */
static EmptyInit s_empty_init;

/* The callback wireless_reset hands WM_Reset (command 1).
   On success clear the AID g_wireless_aid and go on by target mode
   g_wireless_target_mode: 0 powers off (wireless_power_off); 3 sets the parent up
   again (wireless_reload_parent_param, then wireless_set_parent_parameter); 4 connects to the parent
   again (wireless_start_connect). A refused request clears the mode and resets.
   An error sets the link status g_wireless_status to 1. */
void wireless_on_reset(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback wireless_set_parent_parameter hands WM_SetParentParameter. On success, for target mode g_wireless_target_mode 3 (parent) start
   the parent (wireless_start_parent); if that is refused, clear the mode and
   reset (wireless_reset). For 0 and 4 (child) just reset. An error
   clears the mode and resets. */
void wireless_on_set_parent_parameter(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The parent's WM_StartParent callback. A connecting child stays only when
 * its MAC address equals one of the three entries of g_download_play_mac_addresses_from_aid1 whose
 * g_download_play_child_accepted_from_aid1 flag is set (mac_address_equals compares the three halfwords);
 * g_player_mac_addresses[aid] then takes the address. Any other child is
 * disconnected (WM_Disconnect). */
void wireless_on_start_parent(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback wireless_start_connect hands WM_StartConnect. An
   error clears g_wireless_target_mode and resets the link (wireless_reset). On
   success it resets when g_wireless_target_mode is 0 or 3, returns when it is
   anything but 4, and at 4 follows the state:
     CONNECTED: keep the AID in g_wireless_aid (wireless_get_aid returns
       it); unless g_wireless_status is 4, start MP (wireless_start_mp returns 1
       when WM_StartMP is accepted) and clear g_wireless_target_mode and reset if not.
     DISCONNECTED: clear g_wireless_target_mode; reset unless g_wireless_status is 2.
     CONNECT_START, BEACON_LOST: nothing.
     anything else: clear g_wireless_target_mode and reset. */
void wireless_on_start_connect(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The WM_StartMP callback wireless_start_mp installs. On MP_START: in link
   mode 0 reset; as parent (3) or child (4) start data sharing
   (wireless_start_data_sharing), and if that fails clear the mode and reset, else copy
   the mode into the link status g_wireless_status and go on (WFS_Start).
   TIMEOUT, INVALID_POLLBITMAP and SEND_FAILED are let pass; any other
   error clears the mode and resets. */
void wireless_on_start_mp(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Open (g_wireless_entry_open 1) or close (0) the parent to new children:
   WMi_SetMPParentFlag sends WM command 0x23 with that flag, MP-parent state only,
   and wireless_on_set_entry (empty) as the callback. link_step_wireless closes it when
   every child slot is taken and reopens it when one frees, which is what
   the SDK's WM_SetEntry does. As wireless_power_off otherwise. */
int wireless_set_entry(void) {
    if (WMi_SetMPParentFlag(wireless_on_set_entry, g_wireless_entry_open) != WM_ERRCODE_OPERATING) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

/* Enable the wireless hardware: WM_Enable sends WM command 3 (the
   SDK's WM_APIID_ENABLE, ready state only) with wireless_on_enable as the
   callback. As wireless_power_off otherwise. */
int wireless_enable(void) {
    if (WM_Enable(wireless_on_enable) != WM_ERRCODE_OPERATING) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

/* Disable the wireless hardware: WM_Disable sends WM command 4 (the
   SDK's WM_APIID_DISABLE, stop state only) with wireless_on_disable as the
   callback. As wireless_power_off otherwise. */
int wireless_disable(void) {
    if (WM_Disable(wireless_on_disable) != WM_ERRCODE_OPERATING) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

/* Power the wireless hardware on: WM_PowerOn sends WM command 5 (the
   SDK's WM_APIID_POWER_ON, stop state only) with wireless_on_power_on as the
   callback. As wireless_power_off otherwise. */
int wireless_power_on(void) {
    if (WM_PowerOn(wireless_on_power_on) != WM_ERRCODE_OPERATING) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

/* Power the wireless hardware off: WM_PowerOff sends WM command 6 (the
   SDK's WM_APIID_POWER_OFF, idle state only) with wireless_on_power_off as the
   callback. A refusal sets the link status g_wireless_status to 1 (error) and
   returns 0; otherwise 1. wireless_power_on, wireless_disable, wireless_enable
   and wireless_set_entry are the same wrapper on other commands.
   wireless_reset is close: it sends WM command 1 (WM_Reset)
   but shuts the file share down (WFS_End) before it checks the
   result. */
int wireless_power_off(void) {
    if (WM_PowerOff(wireless_on_power_off) != WM_ERRCODE_OPERATING) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

/* Install wireless_on_indication as the WM indication callback. A refusal sets the link status g_wireless_status to 1
   (error). */
int wireless_set_indication_callback(void) {
    if (WM_SetIndCallback(wireless_on_indication) != WM_ERRCODE_SUCCESS) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

int wireless_reset(void) {
    int r = WM_Reset(wireless_on_reset);
    WFS_End();
    if (r != WM_ERRCODE_OPERATING) {
        g_wireless_status = 1;
        return 0;
    }
    return 1;
}

/* Set the parent parameters: WM_SetParentParameter on the
   WMParentParam in g_wireless_parent_param, with wireless_on_set_parent_parameter as the callback, which
   starts the parent (wireless_start_parent). 1 when the request is accepted (2). */
int wireless_set_parent_parameter(void) {
    return WM_SetParentParameter(wireless_on_set_parent_parameter, g_wireless_parent_param) == WM_ERRCODE_OPERATING;
}

/* Start as parent: WM_StartParent sends WM command 8 (the SDK's
   WM_APIID_START_PARENT) with wireless_on_start_parent as the callback. 1 when the
   request is accepted (2). */
int wireless_start_parent(void) {
    return WM_StartParent(wireless_on_start_parent) == WM_ERRCODE_OPERATING;
}

/* Connect to the chosen parent: WM_StartConnect on the
   WMBssDesc in g_parent_bss_desc, no SSID, with wireless_on_start_connect as the callback.
   1 when the request is accepted (2). */
int wireless_start_connect(void) {
    return WM_StartConnect(wireless_on_start_connect, g_parent_bss_desc, 0) == WM_ERRCODE_OPERATING;
}

/* wireless_start_mp
 * Compiler mwccarm 1.2/sp2p3, flags:
 * -O4,p -enum int -lang c99 -char signed -interworking -proc arm946e -gccext,on -msgstyle gcc
 * The ne-path must be textually first: plain ==/!= return spellings canonicalize to
 * moveq-first (see notes/mwccarm-codegen.md); return r == 2, ?1:0, if/else and a
 * switch were re-tried and differ, so the r == 2 arm is left empty. */

/* WM_StartMPEx's mp_freq (the sixth argument) is 1 unless the parent
 * parameters ask for continuous MP (CS_Flag). */
int wireless_start_mp(void) { return 0; /* sm64ds-coop: retail VS wireless, unused */ }

/* Start data sharing once MP is running: WM_StartDataSharing
   on the 0x420-byte WMDataSharingInfo link_allocate_buffers allocates
   into g_data_sharing_info, port 0xc, the four AIDs 0..3 (0xf), 0x20 bytes per
   station, and double mode when g_link_buffer_mode (link_allocate_buffers's argument) is
   at most 1. 1 when it succeeds, 0 when it fails. */
int wireless_start_data_sharing(void) {
    int flag = (g_link_buffer_mode <= 1) ? 1 : 0;
    if (WM_StartDataSharing(g_data_sharing_info, 12, 15, 32, flag) != WM_ERRCODE_SUCCESS)
        return 0;
    return 1;
}

/* Pick a quiet wireless channel. sys_buf is the WM system buffer
   (link_step_download_play_parent allocates 0xb000 bytes), callback the one that receives
   the {result, channel} pair (link_on_channel_measured). Refuse with -10 unless idle
   (state 3); then initialize WM (WM_Initialize, command 0, DMA 1) with
   channel_measure_wm_callback as the callback: -1 if that is refused, else state 0.
   Every allowed channel is then measured and one of the least busy drawn
   at random (OnChannelMeasured), the shape of NitroSDK's wireless sample
   library's channel measurement. */
void channel_measure_start(void *sys_buf, ChannelMeasureCallback callback) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The WM callback for the channel measurement, by the API id of the
   result: WM_Initialize fails with -2 or starts measuring,
   WM_MeasureChannel goes to OnChannelMeasured, and WM_End returns to idle,
   reports g_channel_measure_outcome and drops the caller's callback. Anything else
   just reports. */
void channel_measure_wm_callback(void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Begin measuring once WM has initialized: clear the outcome, seed the
   best busy ratio above any real one (0x65, past 100 percent) and measure
   from channel 1. No allowed channel ends with -9, a refused request with
   -3; otherwise enter state 1. */
void channel_measure_begin(void) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Measure the next channel from `channel` on that the allowed-channel mask
   (WM_GetAllowedChannel, read from the WM status) permits: 1 when none is left
   up to channel 14, 2 when the measure request (WM_MeasureChannel: WM command
   0x1e, the SDK's WM_APIID_MEASURE_CHANNEL, with cca_mode 3, ed_threshold
   0x11 and a measure time of 0x1e) is refused, else 0. */
int channel_measure_measure_next(u16 channel) {
    u16 n = channel;
    u16 mask = WM_GetAllowedChannel();
    while (((1 << (n - 1)) & mask) == 0) {
        n++;
        if (n > 14)
            return 1;
    }
    if (WM_MeasureChannel(channel_measure_wm_callback, 3, 17, n, 30) != WM_ERRCODE_OPERATING)
        return 2;
    return 0;
}

/* One channel measured: end with -4 if it failed. Otherwise keep the least
   busy ratio in g_channel_measure_best_ratio and the channels that share it in
   g_channel_measure_candidates (g_channel_measure_candidate_count of them), then measure the next allowed
   channel. Once none is left, draw one of the kept channels with
   OS_GetTickLo and finish with it; a refused request finishes with -3. */
void WMMeasureChannelCallback::OnChannelMeasured() { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* Finish a measurement with outcome v (a channel, or a negative error):
   keep it in g_channel_measure_outcome for the WM_End callback to report, start
   WM_End and enter state 2. */
void channel_measure_finish(short v) {
    g_channel_measure_outcome = v;
    channel_measure_end_wm();
    channel_measure_set_state(2);
}

/* Shut the wireless hardware down after a measurement: WM_End
   sends WM_APIID_END (2) through callback slot 2, with
   channel_measure_wm_callback as the callback, and anything but 2 (the SDK's
   WM_ERRCODE_OPERATING, "accepted") halts. */
void channel_measure_end_wm(void) {
    if (WM_End(channel_measure_wm_callback) == WM_ERRCODE_OPERATING)
        return;
    OS_Terminate();
}

/* Set the channel measurement's state word. As the callers use it: 0
   initializing WM (channel_measure_start), 1 measuring (channel_measure_begin), 2 shutting
   WM down (channel_measure_finish), 3 idle, set when WM_End completes
   (channel_measure_wm_callback). channel_measure_start refuses to start unless it reads 3. */
void channel_measure_set_state(int v) {
    g_channel_measure_state = v;
}

/* Report the channel measurement's outcome to the caller's callback
   (g_channel_measure_callback, set by channel_measure_start): a positive x is the chosen channel,
   sent with result 0; zero or a negative error code is sent as the result
   with channel 0. */
void channel_measure_report(int x) {
    ChannelLevelReply reply;
    ChannelMeasureCallback fn = g_channel_measure_callback;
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

/* link_on_wfs_state_changed -- the WFS state callback: a tail-call veneer to
 * WFS_GetStatus (ldr ip, [pc]; bx ip; then the target's address). The
 * state argument is unused.
 */

void link_on_wfs_state_changed(int state) {
    WFS_GetStatus();
}

/* The allocator callback the link hands its users: allocate `size` bytes
 * (32-byte aligned) when ptr is 0, else free ptr and return 0. The first
 * argument is unused. */

void *link_allocate_or_free(void *arg, unsigned int size, void *ptr) {
    if (ptr == 0)
        return Memory::allocate(size, 32);
    Memory::deallocate(ptr);
    return 0;
}

/* The link step for modes 1 and 2 (link_step): pack the local input
   record into the send packet (see g_link_send_packet), hand it to the link, and
   unpack each player's received packet (wireless_get_shared_data, by player index) into
   g_player_input_records. The loop runs until the link reports the frame synced or
   the timeout (0x12C frames, 0x4B0 the first time) runs out. */
void link_step_wireless(void) { link_step_local(); }

/* The parent state callback link_step_download_play_parent installs
   (MB_CommSetParentStateCallback). When child aid (0..3) connects it keeps
   the child's MAC address in that slot of g_download_play_mac_addresses; on
   MB_COMM_PSTATE_END it raises g_download_play_wait_released, which link_step_download_play_parent waits on.
   The other states are ignored. */
void link_on_parent_state_changed(u16 aid, u32 status, void *arg) { /* sm64ds-coop: retail VS wireless, unused (co-op runs its own WM link) */ }

/* The callback link_step_download_play_parent hands channel_measure_start: on success, keep the
   channel in g_link_channel (as link_allocate_buffers sets it from the parent's
   WMBssDesc) and raise g_channel_measure_done. */
void link_on_channel_measured(ChannelLevelReply *reply) {
    if (reply->result != 0)
        return;
    g_link_channel = reply->channel;
    g_channel_measure_done = 1;
}

/* Link mode 3's step (link_step), a download-play parent by its
   shape. Step 0 allocates 0xb000 bytes of work and picks a channel
   (channel_measure_start, with link_on_channel_measured keeping it). Step 2 starts the
   parent with ids from g_link_parent_param_template (the block link_init keeps),
   this console's profile and link_on_parent_state_changed as the state callback. Step 3
   seats up to three children: a child in state 0xa is answered with 1,
   one past the third with 0, and once g_download_play_wait_released is up and all are
   counted every child is answered with 2. Step 4 waits until each seated
   child is ready (MB_CommIsBootable), step 5 answers them with 3, and step 6
   ends it. A stop request (g_download_play_stop_request) in step 3, or a child lost in
   steps 4 and 5, jumps to step 6; a lost child also sets link error bit
   4. Every frame the local input record g_local_input_record is copied into all
   four records of g_player_input_records, and the channel goes into bits 8-11 of
   g_link_status_flags. */
void link_step_download_play_parent(void) { link_step_local(); }

/* The local-only link step (link_step, mode 0): clear the record's 0x8000
   flag and copy this frame's input record (g_local_input_record) into all four
   player records of g_player_input_records. Each field is copied with one chained
   assignment, record 3 first: the cartridge reads every record back before
   it stores the next, which is how mwccarm evaluates a = b = maxEntry, and takes
   the touch samples of records 3, 2 and 1 from their own addresses (three
   literal-pool words, one per record). The byte loop runs 0x11
   times, over every settings byte. */
void link_step_local(void) {
    int i;

    g_local_input_record.flags &= S16_MAX;
    g_player_input_records[0].flags = g_player_input_records[1].flags = g_player_input_records[2].flags =
        g_player_input_records[3].flags = g_local_input_record.flags;
    g_player_input_records[0].keys = g_player_input_records[1].keys = g_player_input_records[2].keys = g_player_input_records[3].keys =
        g_local_input_record.keys;
    g_player_input_records[0].touch = g_player_input_records[1].touch = g_player_input_records[2].touch =
        g_player_input_records[3].touch = g_local_input_record.touch;
    g_player_input_records[0].input_yaw = g_player_input_records[1].input_yaw = g_player_input_records[2].input_yaw =
        g_player_input_records[3].input_yaw = g_local_input_record.input_yaw;
    for (i = 0; i < 17; i++) {
        g_player_input_records[0].settings[i] = g_player_input_records[1].settings[i] = g_player_input_records[2].settings[i] =
            g_player_input_records[3].settings[i] = g_local_input_record.settings[i];
    }
}

/* Sample this frame's local input into g_local_input_record, the buttons and the
   calibrated touch point, then run the link step for the current mode
   (g_link_mode: 0 local only, link_step_local; 1 and 2 link_step_wireless; 3
   link_step_download_play_parent) and count the frame. When the mode has just dropped back to
   0 from 1 or 2, it shuts the link down with wireless_shutdown. */
void coop_intro_link(void);
void coop_guest_wait_link(void);
int coop_sync_step(void);
void coop_sync_pre_scene(void);
extern "C" int g_session_state;
extern "C" u8 g_session_abort_requested;
#define COOP_SCENE_MULTIBOOT 360 /* g_profile_multiboot's id (dScMB_c) */
void link_step(void) {
    TPData sample;
    u8 sel;

    g_local_input_record.keys = PAD_Read();

    read_touch_panel(&sample);

    g_local_input_record.touch.x = sample.x;
    g_local_input_record.touch.y = sample.y;
    g_local_input_record.touch.touch = sample.touch;
    g_local_input_record.touch.validity = sample.validity;
    g_local_input_record.flags |= INPUT_RECORD_PRESENT;

    coop_sync_pre_scene();
    sel = g_link_mode;
    switch (sel) {
    case 1:
        if (coop_is_active()) {
            link_step_local();
            coop_intro_link(); /* the "YOU ARE" screen before the adventure */
            break;
        }
        link_step_wireless();
        break;
    case 2:
        if (coop_is_active()) {
            link_step_local();
            coop_guest_wait_link(); /* the Download Play child's scenes */
            break;
        }
        link_step_wireless();
        break;
    case 3:
        if (coop_is_active()) {
            link_step_local(); /* the menu reads its touch/keys from these records */
            coop_lobby_link_x(); /* coop_lobby_link + the arrival hold (mods/extra) */
            break;
        }
        link_step_download_play_parent();
        break;
    default:
        g_link_mode = 0;
    case 0:
        link_step_local();
        if (coop_sync_step())
            break;
        coop_tick();
        break;
    }

    g_local_input_record.frame += 1;

    if (g_link_mode == 0) {
        switch (g_prev_link_mode) {
        default:
        case 0:
        case 3:
            break;
        case 1:
        case 2:
            g_link_status_flags &= S16_MAX;
            wireless_shutdown();
            g_link_present_player_count = 1;
            g_link_local_player_id = 0;
            break;
        }
    }

    g_prev_link_mode = g_link_mode;
}

/* The owner settings OS_GetOwnerInfo copies out of the firmware's user info at
   0x27ffc80: NitroSDK's OSOwnerInfo, which OS_GetOwnerInfo fills in (the
   language there is the one start_link switches on). This is the older
   SDK's 0x50-byte layout: nick_name and comment have no terminator slot. */
typedef struct {
    u8 language;        /* 0x00 */
    u8 favoriteColor;   /* 0x01 */
    u8 birthday[2];     /* 0x02 -- month, day */
    u16 nick_name[10];   /* 0x04 */
    u16 nick_name_length; /* 0x18 */
    u16 comment[26];    /* 0x1a */
    u16 comment_length;  /* 0x4e */
} OwnerInfo;

/* Start the link (start_link passes per-language data): keep the 0x40 and
   0x1c bytes it is given, clear the input records, profiles and link state.
   A download-play child (MB_IsMultiBootChild) takes mode 2 and runs the
   link step (link_step) until each of four handshake waits is met, 0x4b0
   frames for the first and 0x258 for the rest; a wait that runs out flags
   g_link_status_flags bit 0, shuts the link down and parks the thread. Otherwise
   this console fills in its own profile from the owner settings. */
void link_init(void *parentParam, const void *game_registry) {
    OwnerInfo buf;

    g_link_initialized = 0;
    MI_CpuCopy8(parentParam, &g_link_parent_param_template, sizeof(WMParentParam));
    MI_CpuCopy8(game_registry, &g_link_game_registry, sizeof(MBGameRegistry));
    MI_CpuClear8(&g_local_input_record, 36);
    MI_CpuClear8(g_download_play_mac_addresses, 24);
    MI_CpuClear8(g_player_mac_addresses, 24);
    MI_CpuClear8(g_download_play_profiles, 88);
    MI_CpuClear8(g_player_profiles, 88);
    MI_CpuClear8(g_player_input_records, 144);
    g_link_posted_player_count = 0;
    g_link_status_flags = 0;
    g_link_handshake_passed = 0;
    g_link_channel = 0;
    g_link_present_player_count = 1;
    g_link_local_player_id = 0;
    g_link_mode = 0;
    /* sm64ds-coop: never a download-play child (each DS runs its own card) */
    OS_GetOwnerInfo(&buf);
    MI_CpuClear8(&g_download_play_profiles[0], 22);
    g_download_play_profiles[0].favoriteColor = buf.favoriteColor;
    g_download_play_profiles[0].nameLength = buf.nick_name_length;
    g_player_profiles[0].favoriteColor = g_download_play_profiles[0].favoriteColor;
    g_download_play_profiles[0].player_no = 0;
    g_player_profiles[0].player_no = g_download_play_profiles[0].player_no;
    g_player_profiles[0].nameLength = g_download_play_profiles[0].nameLength;
    MI_CpuCopy8(buf.nick_name, g_download_play_profiles[0].name, buf.nick_name_length * 2);
    MI_CpuCopy8(buf.nick_name, g_player_profiles[0].name, buf.nick_name_length * 2);
    g_owner_language = buf.language;
    OS_GetMacAddress(g_download_play_mac_addresses[0]);
    OS_GetMacAddress(g_player_mac_addresses);
    g_link_initialized = 1;
}

/* Settings byte `byte` of link player `player` (g_player_input_records[player].
   settings; a link player is one console, 0 the parent). set_link_byte writes the same bytes in
   this console's own record, g_local_input_record. LinkSettings.h maps the bytes
   and declares the accessors that give the bits their roles (ready, warp,
   go, course, session mask, controller mode). */
unsigned char get_link_byte(int player, int byte) {
    return g_player_input_records[player].settings[byte];
}

/* Set link settings byte `byte` in this console's own input record
   g_local_input_record: the writer the LinkSettings.h accessors pair with
   get_link_byte. */
void set_link_byte(int byte, int value) {
    g_local_input_record.settings[byte] = value;
}

/* Player i's camera input yaw, as link_set_player_input_yaw stored it. The field is
   unsigned (both record copies read it back with ldrh); returning it as a
   short is what gives this read its ldrsh. */
short get_angle_to_camera(int i) {
    return g_player_input_records[i].input_yaw;
}

/* Set player idx's input yaw (get_angle_to_camera reads it back). */
void link_set_player_input_yaw(int idx, unsigned short val) {
    g_player_input_records[idx].input_yaw = val;
}

/* Store the camera's input yaw in the input record (g_local_input_record.input_yaw);
   dCamera_c::behavior passes m_angle.y + m_input_yaw_lag. */
void link_set_local_input_yaw(int v) {
    g_local_input_record.input_yaw = v;
}

/* daPly_c idx's held buttons (update_pad_data and the DSMT scene read them). */
unsigned short link_get_player_keys(int idx) {
    return g_player_input_records[idx].keys;
}

/* The input record's frame counter (g_local_input_record.frame, counted up by
   link_step). The VS stage seeds from it. */
int coop_native(void);
u32 link_get_frame_counter(void) {
    /* sm64ds-coop native sync: the stage seeds the actors' random state from
       this (VS keeps the frame counters equal); the same value everywhere */
    if (coop_native())
        return COOP_SEED;
    return g_local_input_record.frame;
}

/* daPly_c idx's touch sample (x, y, touch, validity at +0x4); update_touch_info
   and the DSMT scene read it. */
TPData *link_get_player_touch(int idx) {
    return &g_player_input_records[idx].touch;
}

/* How many players are present: link_step_wireless counts the records whose
   flag 0x8000 is set; it is 1 for local play (link_step) and while
   link_init starts the link. */
int link_get_present_player_count(void) {
    return g_link_present_player_count;
}

/* This console's player index on the link, g_link_local_player_id (0 for the
   parent): the AID link_step_wireless takes from wireless_get_aid. dScStage_c::
   init_resources keeps it as g_local_player_id; the LinkSettings.h setters
   read this player's byte back before rewriting it. */
int get_local_player_id(void) {
    return g_link_local_player_id;
}

/* The link status bits of g_link_status_flags that mask selects.
   session_update and run_main_loop test the error bits 0x9d with it, and
   watchdog_alarm_handler the busy bit 0x2000, held while a link step waits for the
   other consoles. */
unsigned short get_link_status(unsigned short mask) {
    return g_link_status_flags & mask;
}

/* Clear the link error bits 0x9f of g_link_status_flags and the two sync bytes of
   the local input record g_local_input_record (one byte on the cartridge, cleared
   twice: see LINK_BYTE_SYNC_WINGS). session_start calls it when a session starts,
   and dMeter_c when it sets up. link_step_wireless runs the same three statements
   inline in its error countdown, so the two shared a translation unit. */
void clear_link_errors(void) {
    g_link_status_flags &= (u16)~(LINK_STATUS_ERRORS | LINK_STATUS_FRAME_MISMATCH);
    g_local_input_record.settings[LINK_BYTE_SYNC_POSITION] = 0;
    g_local_input_record.settings[LINK_BYTE_SYNC_WINGS] = 0;
}

/* The link mode g_link_mode that link_set_mode sets (0 local only, 1 and 2
   link_step_wireless, 3 link_step_download_play_parent). */
int link_get_mode(void) {
    return g_link_mode;
}

/* Set the link mode g_link_mode (link_step runs the link step for it:
   0 local only, 1 and 2 link_step_wireless, 3 link_step_download_play_parent). */
void link_set_mode(int v) {
    g_link_mode = v;
}

/* While link bit 0x8000 of g_link_status_flags is set (link_step_download_play_parent sets it
   with 0x1000), WM_GetLinkLevel's value, else 0. session_draw_link_icon indexes its
   link icon table g_link_icon_oam_table with it. */
int link_get_signal_level(void) {
    if (coop_is_active())
        return coop_net_level(); /* sm64ds-coop: the co-op link's bars (mods/extra/coop_net.cpp) */
    if ((g_link_status_flags & LINK_STATUS_SHARING) == 0)
        return 0;
    return WM_GetLinkLevel();
}

/* This console's player index on the link (see link_is_not_host). */

/* Nonzero only on the host: not a download-play child
   (MB_IsMultiBootChild) and player 0. The inverse of link_is_not_host. */
int link_is_host(void) {
    if (MB_IsMultiBootChild())
        return 0;
    return g_link_local_player_id == 0;
}

/* g_link_local_player_id is this console's player index on the link: the AID that
   link_step_wireless takes from wireless_get_aid, 0 for the parent. */

/* Nonzero unless this console is the host: a download-play child
   (MB_IsMultiBootChild) or any player but 0.
   link_is_host is the same test the other way round. */
int coop_host_in_intro(void);
int link_is_not_host(void) {
    if (MB_IsMultiBootChild())
        return 1;
    /* co-op host on "YOU ARE": take the child's path so its Yoshi gets the arrow */
    return g_link_local_player_id != 0 || coop_host_in_intro();
}

/* Whether player i's record has flag 0x8000 (link_step sets it in each
 * frame's local record, g_local_input_record). */
int link_is_player_present(int i) {
    return (g_player_input_records[i].flags & INPUT_RECORD_PRESENT) != 0;
}

/* Drop the load request, flag 0x4000 of this console's input record
   (link_raise_load_request), once the course resources are in (dScEntry_c, dScMB_c). */
void link_drop_load_request(void) {
    g_local_input_record.flags &= (u16)~INPUT_RECORD_LOAD_REQUEST;
}

/* Raise flag 0x4000 of this console's input record, the load request:
   once every present child has it, player 0 sets 0x2000 in its own record
   (link_step_wireless), which link_is_load_signal_raised reads. dScEntry_c::enter_match_loading
   and link_init raise it; link_drop_load_request drops it. */
void link_raise_load_request(void) {
    g_local_input_record.flags |= INPUT_RECORD_LOAD_REQUEST;
}

/* Flag 0x2000 of player 0's input record (g_player_input_records[0].flags): the load
   signal player 0 raises once every present child has posted its load
   request (link_raise_load_request), and drops when none has. */
int link_is_load_signal_raised(void) {
    return (g_player_input_records[0].flags & INPUT_RECORD_LOAD_SIGNAL) != 0;
}

/* Raise g_download_play_wait_released, the flag the mode-3 link step (link_step_download_play_parent)
   waits on in steps 3 and 7; link_on_parent_state_changed raises it on parent state 12.
   dScEntry_c reaches it through the veneer link_release_download_play_wait_veneer. */
void link_release_download_play_wait(void) {
    if (coop_is_active()) { /* co-op lobby: START leaves for the adventure */
        if (coop_is_host())
            coop_lobby_start();
        return;
    }
    g_download_play_wait_released = 1;
}

/* Raise g_download_play_stop_request, which tells the mode-3 link step (link_step_download_play_parent)
   to wind down. session_stop calls it. */
void coop_on_start_prompt(void);
void link_request_download_play_stop(void) {
    /* co-op: the solo prompt opened; the lobby link stays up and
       coop_lobby_link catches its YES. */
    if (coop_is_active()) {
        coop_on_start_prompt();
        return;
    }
    g_download_play_stop_request = 1;
}

/* daPly_c idx's 0x16-byte profile: from g_download_play_profiles in link mode 3,
   else from g_player_profiles (four entries each; see link_init). */
MBUserInfo *link_get_player_profile(int idx) {
    if (g_link_mode == 3)
        return &g_download_play_profiles[idx];
    return &g_player_profiles[idx];
}

/* g_link_posted_player_count, the player count the parent posts: a child copies it from
   byte 0xd of the parent's packet (link_step_wireless), and link_init waits
   until the counted players (link_get_present_player_count) reach it. */
int link_get_posted_player_count(void) {
    return g_link_posted_player_count;
}

int get_owner_language(void) {
    return g_owner_language;
}

/* Raise the link handshake flag, 0x1000 of this console's input record
   (session_arm_handshake; link_poll_handshake polls it). */
void link_raise_handshake_flag(void) {
    g_local_input_record.flags |= INPUT_RECORD_HANDSHAKE;
}

/* Clear the link handshake's passed latch (session_arm_handshake). */
void link_clear_handshake_latch(void) {
    g_link_handshake_passed = 0;
}

/* The link handshake's poll (session_is_handshake_done): keep flag 0x1000 raised in this
   console's input record (g_local_input_record.flags) and return 1, clearing the
   latch, once link_step_wireless has set g_link_handshake_passed -- which it does when every
   present player's record carries 0x1000. */
int link_poll_handshake(void) {
    g_local_input_record.flags |= INPUT_RECORD_HANDSHAKE;
    if (g_link_handshake_passed != 0) {
        g_link_handshake_passed = 0;
        return 1;
    }
    return 0;
}

/* Check a file operation's result: nonzero passes (1). Zero sets link
   error bit 0x80 in g_link_status_flags and returns whether this is a
   download-play child (MB_IsMultiBootChild), which cannot read the
   card again; my_fs_report_failure then sleeps the thread (see myFS_ReadFile.maxEntry). */
int link_check_file_result(int arg) {
    if (arg != 0)
        return 1;
    g_link_status_flags |= LINK_STATUS_FILE_READ_FAILED;
    return MB_IsMultiBootChild() != 0;
}

/* Whether a file read has failed (link error bit 0x80 of g_link_status_flags,
   set by link_check_file_result). load_overlay, unload_overlay and unload_overlay_if_loaded
   then leave the overlay's RAM alone, and dScMb_c waits on it. */
int link_has_file_read_failed(void) {
    return (g_link_status_flags & LINK_STATUS_FILE_READ_FAILED) != 0;
}

/* =========================================================================
 * sm64ds-coop: Zero-BSS Multi-Cart Wireless Engine (WM_SetMPDataToPort)
 * Stores its single pointer in g_mb_segment_buffer (reclaimed MB Download-Play ptr)
 * so ARM9 .bss size is 100% IDENTICAL to retail (0 bytes shifted!).
 * ========================================================================= */

extern "C" u8 g_coop_child_ssid[]; /* (mods/extra/coop_four.cpp: the guest's version as it connects) */
extern "C" void coop_host_child_in(void *cb); /* the host: a guest connected (its version) */
extern "C" int coop_aid_in(int aid);        /* a guest's seat, taken by one of our version */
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

typedef char CoopRtFitsWfsBlock[(sizeof(CoopRuntime) <= sizeof(g_wfs_work)) ? 1 : -1];

static inline CoopRuntime *coop_get_rt(void) {
    return (CoopRuntime *)g_mb_segment_buffer;
}

static CoopRuntime *coop_ensure_rt(void) {
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0) {
        /* Static, never freed: reuse the Download-Play WFS work block (0x2b80 bytes,
           32-aligned), unused now that VS/Download Play are gone. Heap memory from the
           title menu could be overlaid by stage overlays on a map change. */
        rt = (CoopRuntime *)(void *)&g_wfs_work;
        if (rt != 0) {
            MI_CpuClear8(rt, sizeof(CoopRuntime));
            g_mb_segment_buffer = rt;
        }
    }
    return rt;
}

static WMErrCode coop_end_scan(WMCallbackFunc cb) {
    WMErrCode err = WM_CheckStateEx(1, WM_STATE_SCAN);
    if (err != WM_ERRCODE_SUCCESS)
        return err;
    WM_SetCallbackTable(WM_APIID_END_SCAN, cb);
    return WM_SendCommand(WM_APIID_END_SCAN, 0);
}

/* the body is coop_on_send_done_x (mods/extra/coop_pace.cpp): it clears
   sendBusy, and may send the frame's packet once more */
extern "C" void coop_on_send_done_x(void *arg);
static asm void coop_on_send_done(void *arg) {
    b coop_on_send_done_x
}

void coop_on_port_recv(void *arg) {
    WMPortRecvCallback *cb = (WMPortRecvCallback *)arg;
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0 || cb->errcode != WM_ERRCODE_SUCCESS)
        return;

    if (cb->state == WM_STATECODE_CONNECTED) {
        if (rt->isHost && coop_aid_in(cb->aid))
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
        if (coop_aid_in(cb->aid) && cb->length >= sizeof(CoopPlayerState)) {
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
                rt->connectedMask = (u8)(pkt->connectedMask & COOP_AID_MASK);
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

/* the body is coop_on_start_mpx (mods/extra/coop_native.cpp): as before, plus
   the exchanges counted in the perf build */
extern "C" void coop_on_start_mpx(void *arg);
static asm void coop_on_start_mp(void *arg) {
    b coop_on_start_mpx
}
/* 1: a failed MP exchange retried by ARM7 within its vblank (retry 1,
   fixFreq 0) instead of waiting for the next one. Off until tried on
   hardware (logs 27/28 in the perf build tell the losses). */
#define COOP_WM_RETRY 0

extern "C" void coop_wm_event(int state, int aid); /* (mods/extra/coop_four.cpp: log 186) */
static void coop_on_start_parent(void *arg) {
    WmParentStartedArg *cb = (WmParentStartedArg *)arg;
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS)
        return;

    if (cb->state == WM_STATECODE_PARENT_START) {
        rt->localAid = 0;
        rt->connectedMask = 1;
        WM_SetPortCallback(COOP_PORT, coop_on_port_recv_x, 0);
        rt->wmState = COOP_WM_HOST_MP;
        WM_StartMPEx(coop_on_start_mp,
                     (u16 *)rt->recv_buf, sizeof(rt->recv_buf),
                     (u16 *)rt->sendBuf, sizeof(rt->sendBuf),
                     1, COOP_WM_RETRY, 0, 0, !COOP_WM_RETRY, 1);
    } else if (cb->state == WM_STATECODE_CONNECTED) {
        coop_host_child_in(arg); /* (coop_four.cpp: its seat, or disconnected: no seat, another version) */
    } else if (cb->state == WM_STATECODE_DISCONNECTED) {
        coop_wm_event(cb->state, cb->aid);
        if (cb->aid >= 1 && cb->aid < COOP_MAX_PLAYERS) {
            rt->connectedMask &= (u8)~(1u << cb->aid);
            rt->peers[cb->aid].flags = 0;
        }
    }
}

static void coop_on_set_parent_param(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_IDLE;
        return;
    }
    rt->wmState = COOP_WM_HOST_PARENT;
    WM_StartParent(coop_on_start_parent);
}

static void coop_on_connect(void *arg) {
    WmConnectStartedArg *cb = (WmConnectStartedArg *)arg;
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        return;
    }
    if (cb->state == WM_STATECODE_CONNECTED) {
        coop_wm_event(COOP_WMEV_CONNECTED | cb->state, cb->aid);
        rt->localAid = (u8)cb->aid;
        rt->connectedMask = (u8)(1u | (1u << rt->localAid));
        WM_SetPortCallback(COOP_PORT, coop_on_port_recv_x, 0);
        rt->wmState = COOP_WM_CHILD_MP;
        WM_StartMPEx(coop_on_start_mp,
                     (u16 *)rt->recv_buf, sizeof(rt->recv_buf),
                     (u16 *)rt->sendBuf, sizeof(rt->sendBuf),
                     1, COOP_WM_RETRY, 0, 0, !COOP_WM_RETRY, 1);
    } else if (cb->state == WM_STATECODE_DISCONNECTED) {
        rt->connectedMask = 0;
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
    }
}

static void coop_on_end_scan(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
        return;
    }
    rt->wmState = COOP_WM_CHILD_CONNECT;
    WM_StartConnect(coop_on_connect, (const WMBssDesc *)rt->connectBssBuf, g_coop_child_ssid); /* (coop_four.cpp: our version, for the host) */
}

extern "C" int coop_host_ver_ok(const u8 *gi); /* (mods/extra/coop_four.cpp) */
static void coop_on_scan(void *arg) {
    CoopStartScanCallback *cb = (CoopStartScanCallback *)arg;
    CoopRuntime *rt = coop_get_rt();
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
        /* (every host runs the 2-4 player mode, coop_want_four: a v1.1 host's
           COOP_GGID_LO is not joined, its link is not this build's) */
        if (gg == COOP_GGID4_LO && coop_host_ver_ok(cb->gameInfo)) {
            rt->four = 1; /* the host's mode */
            DC_InvalidateRange(bss, 192);
            MI_CpuCopy8(bss, rt->connectBssBuf, sizeof(WMBssDesc));
            rt->wmState = COOP_WM_CHILD_ENDSCAN;
            coop_end_scan(coop_on_end_scan);
            return;
        }
    }
    rt->scanChanIdx = (u8)((rt->scanChanIdx + 1) % 3);
    rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
}

static void coop_start_next_scan(CoopRuntime *rt) {
    WMScanParam *sp = (WMScanParam *)rt->scanParamBuf;
    u16 ch = 1;
    MI_CpuClear8(sp, sizeof(WMScanParam));
    sp->scan_buf = (WMBssDesc *)rt->scanBssBuf;
    sp->channel = ch;
    sp->max_channel_time = 200;
    sp->bssid[0] = 65535;
    sp->bssid[1] = 65535;
    sp->bssid[2] = 65535;
    rt->wmState = COOP_WM_CHILD_SCAN;
    rt->sendCooldown = 0;
    if (WM_StartScan(coop_on_scan, sp) != WM_ERRCODE_OPERATING)
        rt->wmState = COOP_WM_CHILD_SCAN_RETRY;
}

extern "C" int coop_want_four(void); /* (mods/extra/coop_four.cpp) */
extern "C" void coop_guest_file(CoopRuntime *rt); /* (mods/extra/coop_save.cpp, issue #18) */
extern "C" void coop_save_guest_chars(CoopRuntime *rt);
extern "C" int coop_saved_char_of(const u8 *f, int aid);
extern "C" int coop_seat_aid(int seat);
extern "C" void coop_send_4(void);
static void coop_on_init_done(void *arg) {
    WMCallback *cb = (WMCallback *)arg;
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0)
        return;
    if (cb->errcode != WM_ERRCODE_SUCCESS) {
        rt->wmState = COOP_WM_IDLE;
        return;
    }
    if (rt->isHost) {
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
        pp->beacon_period = 100;
        pp->channel = 1;
        pp->parentMaxSize = rt->four ? COOP_P4 : sizeof(CoopParentBroadcast);
        pp->childMaxSize = rt->four ? COOP_C4 : sizeof(CoopChildPacket);
        rt->wmState = COOP_WM_HOST_SETPARAM;
        WM_SetParentParameter(coop_on_set_parent_param, pp);
    } else {
        rt->scanChanIdx = 0;
        coop_start_next_scan(rt);
    }
}

static void coop_reset_state(int asHost) {
    CoopRuntime *rt = coop_ensure_rt();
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
    rt->connectedMask = asHost ? 1 : 0;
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
    WM_Initialize(rt->wmBuf, coop_on_init_done, 1);
}

void coop_start_host(void) {
    CoopRuntime *rt = coop_get_rt();
    if (rt != 0 && rt->active && rt->isHost)
        return;
    coop_reset_state(1);
}

void coop_start_join(void) {
    CoopRuntime *rt = coop_get_rt();
    if (rt != 0 && rt->active && !rt->isHost)
        return;
    coop_reset_state(0);
}

/* the body is coop_stop_x (mods/extra/coop_four.cpp): the same, and the radio
   taken down from any state (WM_End alone fails out of IDLE, issue #8) */
extern "C" void coop_stop_x(void);
asm void coop_stop(void) {
    b coop_stop_x
}

void coop_stop(void);
extern "C" u8 sWbtBssTail[];
extern "C" void coop_fix_star_sel_icon(void);
extern "C" void coop_entry_frame(void); /* coop_lobby_mario + the "YOU ARE" screen (mods/extra) */
#include "engine/save/save_file.h"
extern "C" s16 g_current_msg_id;
extern "C" u8 g_msg_auto_close_timer;
extern "C" void coop_save_sync(u8 *mine, u8 peer, int inStage); /* mods/extra/coop_native.cpp */

extern "C" int sublevel_to_level(int i);
/* Each player picked a star at the course select: a different one loads a
   different set of objects, so the two are not together then (no puppet, no
   world sync). The castle and the courses without a select always match. */
extern u8 g_current_star_id;
extern "C" signed char g_current_sublevel;
int coop_same_star(int flags) {
    int course = sublevel_to_level(g_current_sublevel);
    return course < 0 || course > 14 || ((flags >> 4) & 7) == (g_current_star_id & 7);
}
#pragma thumb on
#include "game/actors/object/door.h"
extern daPly_c *g_players[];
extern "C" char s_char_change_state[], s_open_close_state[];
/* A character door whose character the other player is (really) now acts as
   the white door: no change, the Mamma mia. Doors mid-swing are left alone. */
void coop_char_doors(CoopRuntime *rt) {
    dActor_c *a = 0;
    const CoopPlayerState *o = &rt->peers[rt->isHost ? 1 : 0];
    int mine, maxEntry, idx;
    if (g_players[0] == 0)
        return;
    mine = ((dActor_c *)(void *)g_players[0])->create_param & 3;
    while ((a = dActor_c::find_with_actor_id(353 /* DOOR */, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        idx = d->m_key_model_idx;
        if (idx < 1 || idx > 3 || d->m_state == s_char_change_state || d->m_state == s_open_close_state)
            continue;
        maxEntry = idx - 1; /* the character behind it (s_key_model_characters) */
        a->create_param = (maxEntry != mine && o->magic != 0 && (o->flags & COOP_FLAG_IN_STAGE) && (o->character & 3) == maxEntry)
                        ? 13 : (u32)(idx + 8);
    }
}
#pragma thumb off
#pragma thumb on
static void coop_tick_body(CoopRuntime *rt);
extern "C" void coop_crash_arm(void);
#if COOP_DEBUG
extern "C" void coop_lab_solo(void);
#endif
/* DEBUG profile (log 14/15 every 256 game frames, ticks of 1.9 us; a 30 fps
   frame is 17476): game frame (g_global_timer step) mean and worst, frames over
   1.5x, coop_tick, coop_skip_actor, coop_collision_skip calls. */
extern "C" s32 g_global_timer;
void coop_tick(void) {
    CoopRuntime *rt = coop_get_rt();
    CoopSync *sy;
    u16 t0, d;
    coop_crash_arm(); /* (the full crash screen from the boot scene on: coop_crash.cpp) */
    if (rt == 0 || !rt->active) {
#if COOP_DEBUG
        coop_lab_solo(); /* (the lab's mailbox in a game alone too) */
#endif
        return;
    }
    sy = &rt->sync;
#if COOP_PROF
    t0 = (u16)OS_GetTickLo();
    if ((u16)g_global_timer != sy->profGt) { /* a new game frame */
        sy->profGt = (u16)g_global_timer;
        d = (u16)(t0 - sy->profLast);
        sy->profLast = t0;
        sy->prof[0] += d;
        if (d > sy->profMax)
            sy->profMax = d;
        if (d > 26214)
            sy->profSlow++;
        sy->prof[4]++;
    }
    coop_tick_body(rt);
    sy->prof[1] += (u16)((u16)OS_GetTickLo() - t0);
    if (sy->prof[4] >= 256) {
        coop_log(14, sy->profSlow, (int)(sy->prof[0] >> 8), sy->profMax);
        coop_log(15, 0, (int)(sy->prof[1] >> 8), (int)(sy->prof[2] >> 8));
        coop_log(16, 0, (int)(sy->prof[3] >> 8), 0);
        sy->prof[0] = sy->prof[1] = sy->prof[2] = sy->prof[3] = sy->prof[4] = 0;
        sy->profMax = 0;
        sy->profSlow = 0;
    }
}
#else
    (void)sy; (void)t0; (void)d;
    coop_tick_body(rt);
}
#endif
#if COOP_SWEEP
extern "C" void load_level_no_return(int level_id, u32 entrance_id, u32 star_id, u32 load_mode);
extern unsigned int g_next_actor_update_mask;
extern unsigned int g_actor_update_mask;
#endif
static void coop_tick_body(CoopRuntime *rt) {
    coop_fix_star_sel_icon();
    coop_entry_frame();

    coop_save_sync(&rt->localState.ptPad, rt->peers[rt->isHost ? 1 : 0].ptPad, rt->localState.flags & COOP_FLAG_IN_STAGE);
    if (rt->localState.flags & COOP_FLAG_IN_STAGE) {
        if (rt->isHost) /* the guests' real ones (create_param): mods/extra/coop_four.cpp */
            coop_save_guest_chars(rt);
        coop_char_doors_x(rt); /* (not in a course: no character door there) */
        rt->autoStart = 0; /* the adventure is up: no more menu auto-start */
        rt->localState.flags &= ~COOP_FLAG_READY;
        if (rt->isHost)
            rt->hostAsking = 0;
        if (rt->solo) { /* "practice alone": a plain adventure from here */
            rt->solo = 0;
            coop_stop();
            return;
        }
    }
    if (rt->rxAge < 250)
        rt->rxAge++;
    if (rt->wmState == COOP_WM_CHILD_SCAN_RETRY) {
        coop_start_next_scan(rt);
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
        coop_send_4();
        return;
    }

    if (rt->isHost) {
        u16 child_mask = (u16)(rt->connectedMask & (u32)COOP_CHILD_AIDS);
        if (child_mask == 0)
            return;
        rt->broadcast.magic = COOP_PKT_PARENT;
        rt->broadcast.connectedMask = (u8)(rt->connectedMask | (rt->started << 7) | (rt->hostAsking << 6));
        rt->broadcast.seq = ++rt->broadcastSeq;
        MI_CpuCopy8(&rt->localState, &rt->broadcast.players[0], sizeof(CoopPlayerState));
        coop_send_echo(&rt->peers[1], &rt->broadcast.players[1], sizeof(CoopPlayerState) * (COOP_BC_PLAYERS - 1)); /* or the world transfer's bulk */
        MI_CpuCopy8(&rt->broadcast, rt->txBuf, sizeof(CoopParentBroadcast));
        DC_FlushRange(rt->txBuf, sizeof(CoopParentBroadcast));
        rt->sendBusy = 1;
        if (WM_SetMPDataToPort(coop_on_send_done, (const u16 *)rt->txBuf, sizeof(CoopParentBroadcast),
                               child_mask, COOP_PORT, WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING)
            rt->sendBusy = 0;
    } else {
        rt->localState.magic = COOP_PKT_CHILD;
        rt->localState.flags |= COOP_FLAG_ACTIVE;
        MI_CpuCopy8(&rt->localState, rt->txBuf, sizeof(CoopPlayerState));
        coop_send_tail(&rt->txEnemies, rt->txBuf + sizeof(CoopPlayerState), sizeof(CoopEnemyBlock)); /* + bulk */
        DC_FlushRange(rt->txBuf, sizeof(CoopChildPacket));
        rt->sendBusy = 1;
        if (WM_SetMPDataToPort(coop_on_send_done, (const u16 *)rt->txBuf, sizeof(CoopChildPacket),
                               1, COOP_PORT, WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING)
            rt->sendBusy = 0;
    }
}
#pragma thumb off

extern "C" {
void load_text_narcs(void);
int load_archive(int);
void unload_archive(int);
void *create_overlay_gap_heap(void);
void load_overlay(int);
void session_leave(void);
void start_file(s8, u8);
extern int OVERLAY_100_ID;
extern int OVERLAY_102_ID;
extern unsigned char g_match_player_count;
}
/* The VS lobby (dScEntry_c recruit steps, link mode 3) run over the co-op
   link instead of Download Play: the nicknames ride in the lobby packets'
   position bytes (unused outside a stage), each present AID gets its
   profile in g_download_play_profiles, and the player count goes to g_link_posted_player_count. */
static inline u16 coop_hex(int v) { v &= 15; return (u16)(v < 10 ? '0' + v : 'A' - 10 + v); }
extern "C" int g_vs_message_bank_base;
/* The courses with a star select, one bit per sublevel */
#define COOP_BIG_COURSES ((1u << SUBLEVEL_BOMBHEI_MAP) | (1u << SUBLEVEL_BATTAN_KING_MAP) | (1u << SUBLEVEL_KAIZOKU_IRIE) \
    | (1u << SUBLEVEL_SNOW_MT) | (1u << SUBLEVEL_TERESA_HOUSE) | (1u << SUBLEVEL_CAVE) | (1u << SUBLEVEL_FIRE_LAND) \
    | (1u << SUBLEVEL_DESERT_LAND) | (1u << SUBLEVEL_WATER_LAND) | (1u << SUBLEVEL_WATER_CITY) | (1u << SUBLEVEL_HIGH_MT) \
    | (1u << SUBLEVEL_TIBI_DEKA_D) | (1u << SUBLEVEL_CLOCK_TOWER) | (1u << SUBLEVEL_RAINBOW_CRUISE))
/* Overwrite VS text 0x11 ("Practice alone?") in the loaded language's table
   with "Start the game?" when it fits: the prompt also starts a game with
   friends. The text is built in code (a data table here breaks the link). */
#pragma thumb on
static void coop_patch_start_text(void) {
    u32 w[6];
    u8 *src = (u8 *)w, *dst;
    int lang = get_owner_language();
    int bank = g_vs_message_bank_base, info, len, old;
    if (bank == 0)
        return;
    if (lang == 2) { /* Lancer la partie? */
        w[0] = COOP_TEXT4('L', 'a', 'n', 'c');
        w[1] = COOP_TEXT4('e', 'r', ' ', 'l');
        w[2] = COOP_TEXT4('a', ' ', 'p', 'a');
        w[3] = COOP_TEXT4('r', 't', 'i', 'e');
        w[4] = COOP_TEXT4('?', 0, 0, 0);
    }
    else if (lang == 3) { /* Spiel starten? */
        w[0] = COOP_TEXT4('S', 'p', 'i', 'e');
        w[1] = COOP_TEXT4('l', ' ', 's', 't');
        w[2] = COOP_TEXT4('a', 'r', 't', 'e');
        w[3] = COOP_TEXT4('n', '?', 0, 0);
    }
    else if (lang == 4) { /* Iniziare la partita? */
        w[0] = COOP_TEXT4('I', 'n', 'i', 'z');
        w[1] = COOP_TEXT4('i', 'a', 'r', 'e');
        w[2] = COOP_TEXT4(' ', 'l', 'a', ' ');
        w[3] = COOP_TEXT4('p', 'a', 'r', 't');
        w[4] = COOP_TEXT4('i', 't', 'a', '?');
        w[5] = U32_MAX;
    }
    else if (lang == 5) { /* Empezar la partida? */
        w[0] = COOP_TEXT4('E', 'm', 'p', 'e');
        w[1] = COOP_TEXT4('z', 'a', 'r', ' ');
        w[2] = COOP_TEXT4('l', 'a', ' ', 'p');
        w[3] = COOP_TEXT4('a', 'r', 't', 'i');
        w[4] = COOP_TEXT4('d', 'a', '?', 0);
    }
    else { /* Start the game? */
        w[0] = COOP_TEXT4('S', 't', 'a', 'r');
        w[1] = COOP_TEXT4('t', ' ', 't', 'h');
        w[2] = COOP_TEXT4('e', ' ', 'g', 'a');
        w[3] = COOP_TEXT4('m', 'e', '?', 0);
    }
    info = bank + 32;
    dst = (u8 *)(info + *(u32 *)(info + 4) + 8 + *(u32 *)(bank + 48 + 17 * 8));
    for (len = 0; src[len] != COOP_GLYPH_END; len++) {}
    for (old = 0; dst[old] != COOP_GLYPH_END; old++) {}
    if (len > old)
        return;
    MI_CpuCopy8(src, dst, len + 1);
}
#pragma thumb off
extern "C" u8 g_session_slot_present[];
extern "C" u8 g_session_player_count;
extern "C" PadSample g_pad_data[];
#pragma thumb on
void coop_lobby_link(void) {
    CoopRuntime *rt = coop_get_rt();
    MBUserInfo *me = &g_player_profiles[0];
    CoopPlayerState *ls;
    int i, n;
    coop_tick();
    if (rt == 0)
        return;
    if (rt->autoStart)
        return; /* leaving: the menu takes it from here */
    if (!rt->isHost) {
        /* The guest sees the host's lobby screen but cannot use it. */
        for (i = 0; i < 4; i++) {
            g_player_input_records[i].keys = 0;
            g_player_input_records[i].touch.touch = 0;
        }
    }

    ls = &rt->localState;
    if (!rt->introFrames)
        rt->localState.flags = (u8)((rt->localState.flags & COOP_FLAGS_MASK) | COOP_PHASE(1)); /* DEBUG phase */
    if (!(ls->flags & COOP_FLAG_IN_STAGE)) {
        MI_CpuCopy8(me->name, &ls->pos_x, 20);
        ls->eventParam = me->nameLength;
        if (rt->isHost) { /* the host's file: the guest plays it too */
            MI_CpuCopy8(&g_save_block.file, &ls->fx, sizeof(g_save_block.file));
            ((u8 *)&ls->fx)[70] = g_save_block.active_file;
        }
    }
    /* Slots in AID order: the host (AID 0) first, then each guest at its
       own place. The scene draws slot 0 only once, so redraw it here. */
    n = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        MBUserInfo *u;
        if (i != (int)rt->localAid && !(rt->connectedMask & (1u << i)))
            continue;
        u = &g_download_play_profiles[n];
        if (i == (int)rt->localAid) {
            MI_CpuCopy8(me, u, sizeof(MBUserInfo));
        } else {
            MI_CpuCopy8(&rt->peers[i].pos_x, u->name, 20);
            u->nameLength = rt->peers[i].eventParam;
        }
        u->player_no = n;
        n++;
    }
    g_link_posted_player_count = n;
    if (rt->lobbyFrames == 0)
        g_match_player_count = 0; /* the solo prompt's YES sets it to 1 */
    if (rt->lobbyFrames < 2)
        coop_patch_start_text();
    if (rt->lobbyFrames < 60)
        rt->lobbyFrames++;
    else if (!rt->promptOpen && !rt->hostStarted) {
        /* Redraw slot 0 only when its name changes: drawing it every frame
           paints over the scene's own messages. */
        u32 sum = 0;
        for (i = 0; i < 10; i++)
            sum = sum * 31 + g_download_play_profiles[0].name[i];
        if (sum != rt->slot0Sum) {
            rt->slot0Sum = sum;
            DialogMessage::draw_player_name_vs(0, 0, 0);
        }
    }
    if (rt->isHost && g_match_player_count == 1 && !rt->started) {
        rt->started = 1;
        rt->solo = (u8)(rt->askState == 0);
        rt->goDelay = 0;
    }
    /* Leave the lobby: back to link mode 0 and no session (session_leave), the
       common archive dScEntry_c unloaded, then the adventure. The fade that
       start_file starts holds dScEntry_c's steps until the scene is gone. */
    /* START: half a second, then go. */
    if (coop_lobby_go() && !rt->autoStart && !rt->introFrames && ++rt->goDelay >= 30) {
        /* A started session (link mode 1): this same lobby scene is on its
           "YOU ARE" step by now (coop_entry_frame took it instead of "One
           moment please"); coop_intro_link leaves for the adventure. */
        coop_guest_file(rt); /* the file played: ours, the host's (its slot too), a late guest's blank one (coop_save.cpp) */
        rt->introFrames = 1;
        rt->askTimer = 0;
        rt->localState.flags = (u8)((rt->localState.flags & COOP_FLAGS_MASK) | COOP_PHASE(2)); /* DEBUG phase */
        if (!rt->isHost) /* "YOU ARE": the guest's own Yoshi and arrow */
            g_link_local_player_id = rt->localAid ? rt->localAid : 1;
        link_set_mode(1);
        coop_intro_in_place(6, 0, S16_MAX); /* (was start_scene_fade: a replay of the lobby) */
    }
}
#pragma thumb off
/* The title menu's old VS entry (dScDSMT_c::behavior, choice 6): the VS
   archive, the text banks and overlays 100/102 that dScEntry_c needs, then
   the fade to scene 6. */
void coop_enter_lobby(void) {
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0 || rt->inLobby)
        return;
    rt->inLobby = 1;
    if (!rt->isHost) {
        /* The multiboot scene loads the lobby's resources itself. */
        g_link_local_player_id = 1;
        dScene_c::start_scene_fade(COOP_SCENE_MULTIBOOT, 0, S16_MAX);
        return;
    }
    if (g_overlay_gap_heap == 0) {
        HeapBase *archive_heap = (HeapBase *)create_overlay_gap_heap();
        HeapBase *previous_heap = archive_heap->set_default();
        load_archive(1);
        load_text_narcs();
        archive_heap->rescue();
        previous_heap->set_default();
        load_overlay((int)&OVERLAY_100_ID);
        load_overlay((int)&OVERLAY_102_ID);
    }
    dScene_c::start_scene_fade(6, 0, S16_MAX);
}
void coop_lobby_start(void) { CoopRuntime *rt = coop_get_rt(); if (rt != 0) rt->started = 1; }
int coop_lobby_go(void) {
    CoopRuntime *rt = coop_get_rt();
    return rt != 0 && rt->active && (rt->isHost ? rt->started : rt->hostStarted);
}
/* The lobby's one-player prompt opened (link_request_download_play_stop). */
/* The guest follows a Download Play child: the multiboot scene ("LOADING
   GAME DATA...", link mode 2) waits for the host's start, then goes to the
   lobby's "YOU ARE" screen on its own; about 4 s after the start it leaves
   for the adventure like the host. */
extern mHeap::Heap_t *g_sound_memory_heap;
void coop_guest_wait_link(void) {
    CoopRuntime *rt = coop_get_rt();
    MBUserInfo *me = &g_player_profiles[0];
    coop_tick();
    coop_net_loading_scene(); /* the link icon on its screen (mods/extra/coop_net.cpp) */
    /* No Download Play session runs: keep the session watchdog
       (session_update) from reporting "DS Download Play Failed!". */
    g_session_state = 0;
    g_session_abort_requested = 0;
    g_link_status_flags &= ~LINK_STATUS_ERRORS;
    if (rt == 0 || rt->autoStart)
        return;
    if (!(rt->localState.flags & COOP_FLAG_IN_STAGE)) {
        MI_CpuCopy8(me->name, &rt->localState.pos_x, 20);
        rt->localState.eventParam = me->nameLength;
    }
    g_link_local_player_id = rt->localAid ? rt->localAid : 1;
    /* Let the multiboot scene show "LOADING GAME DATA..." and load the lobby
       at once (its go, link_is_load_signal_raised); the host's start is awaited below. */
    g_player_input_records[0].flags |= INPUT_RECORD_LOAD_SIGNAL;
    /* Leave "LOADING GAME DATA..." once the host is up (it picked its file
       and opened the lobby): pass the scene's handshake (session_is_handshake_done, the
       latch a retail link step sets) and drop to link mode 0, so the lobby
       scene it fades to opens its recruit screen (mode 3, coop_lobby_link:
       the host's screen, not interactive) instead of "YOU ARE". */
    if (!coop_peer_linked() || !(g_local_input_record.flags & INPUT_RECORD_HANDSHAKE))
        return;
    g_link_handshake_passed = 1;
    g_link_local_player_id = 0;
    link_set_mode(0);
    /* The multiboot scene made the child heap (create_heap_in_sound_memory, a root heap on
       a block of the sound heap) and mounted archive 7 (VS courses) in it.
       Nothing here plays a VS match: free both now, while the block is still
       sound, or the sound reset later corrupts the heap list and the main
       menu loops in find_contain_heap. */
    unload_archive(7);
    if (g_sound_memory_heap != 0) {
        ((HeapBase *)g_sound_memory_heap)->destroy();
        g_sound_memory_heap = 0;
    }
}
extern void *g_current_scene;
extern u8 g_scene_alive;
extern u16 g_next_scene_id;
extern dFdBrightness_c *g_scene_fader;
void coop_intro_link(void) {
    CoopRuntime *rt = coop_get_rt();
    coop_tick();
    if (rt != 0 && rt->autoStart) {
        return;
    }
    if (rt == 0 || rt->introFrames == 0)
        return;
    /* About 3 s of "YOU ARE" (the fade in included), then through the main
       menu (scene 1, dScDSMT_c): its init unloads the VS overlays and
       archive heap, and coop_take_auto_start starts the saved file. */
    if (++rt->introFrames < 60)
        return;
    rt->introFrames = 0;
    rt->autoStart = 1;
    /* The guest's multiboot scene mounted archive 7 in the child heap
       (create_heap_in_sound_memory), which is gone by the main menu: forget it there, or
       the menu's unload_archives frees it into a dead heap (data abort). */
    if (!rt->isHost)
        g_archive_table[7].archive = 0;
    rt->goDelay = 0;
    rt->askState = 0;
    coop_intro_aid(); /* back to player 0 outside the lobby, once the lobby is gone (mods/extra) */
    dScene_c::start_scene_fade(1, 0, S16_MAX);
}
void coop_on_start_prompt(void) {
    CoopRuntime *rt = coop_get_rt();
    if (rt != 0)
        rt->promptOpen = 1;
    if (rt != 0 && rt->askState != 0) {
        rt->askState = 2;
        rt->askTimer = 0;
    }
}
#pragma thumb on
int coop_take_auto_start(void *menuFader) {
    CoopRuntime *rt = coop_get_rt();
    /* Half a second into the main menu, put back the file picked before the
       lobby (the menu reloads the save) and start it. Until the fade takes
       over, the menu stays frozen. */
    if (rt == 0 || rt->autoStart == 0)
        return 0;
    /* A fade still running ignores the request: retry every 30 frames. */
    if (!rt->isHost)
        rt->localState.flags |= COOP_FLAG_READY; /* tell the host we are here */
    if ((rt->localState.flags >> COOP_PHASE_SHIFT) < 4)
        rt->localState.flags = (u8)((rt->localState.flags & COOP_FLAGS_MASK) | COOP_PHASE(4)); /* DEBUG phase */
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
        session_leave(); /* link mode 0, no session */
        MI_CpuCopy8(rt->savedFile, &g_save_block.file, sizeof(g_save_block.file));
        g_save_block.active_file = rt->savedActive;
        {   /* the host's file keeps each one's real character: 0x41 the host's
               (the game's own), 0x43 the guest's (bit 7 once known) */
            u8 *f = (u8 *)&g_save_block.file;
            if (!rt->isHost)
                f[65] = (u8)coop_saved_char_of(f, rt->localAid);
        }
        coop_start_file(); /* start_file(COOP_START_LEVEL, 0), no intro (mods/extra) */
        rt->localState.flags = (u8)((rt->localState.flags & COOP_FLAGS_MASK) | COOP_PHASE(5)); /* DEBUG phase */
    }
hold:
    dScene_c::set_faders((dFdBrightness_c *)menuFader);
    /* Keep the main menu hidden behind white until the adventure fades in. */
    REG_MASTER_BRIGHT = GX_MASTER_BRIGHT_WHITE_FULL;
    REG_DB_MASTER_BRIGHT = GX_MASTER_BRIGHT_WHITE_FULL;
    return 1;
}
#pragma thumb off
int coop_peer_linked(void) {
    CoopRuntime *rt = coop_get_rt();
    return rt != 0 && rt->active && rt->wmState == COOP_WM_RUNNING && rt->rxAge < 240;
}
int coop_host_in_intro(void) { CoopRuntime *rt = coop_get_rt(); return rt != 0 && rt->active && rt->isHost && rt->introFrames > 25; }
int coop_is_active(void) { CoopRuntime *rt = coop_get_rt(); return rt != 0 && rt->active != 0; }
int coop_is_host(void) { CoopRuntime *rt = coop_get_rt(); return rt != 0 && rt->active != 0 && rt->isHost != 0; }
int coop_get_local_aid(void) { CoopRuntime *rt = coop_get_rt(); return rt != 0 ? (int)rt->localAid : 0; }


CoopPlayerState *coop_get_local_state(void) {
    CoopRuntime *rt = coop_ensure_rt();
    return rt != 0 ? &rt->localState : 0;
}

const CoopPlayerState *coop_get_peer_state(int aid) {
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0 || aid < 0 || aid >= COOP_MAX_PLAYERS)
        return 0;
    return &rt->peers[aid];
}

void coop_set_save_select_green(int enabled) {
    CoopRuntime *rt = coop_ensure_rt();
    if (rt != 0)
        rt->saveSelectGreen = (u8)(enabled ? 1 : 0);
}

int coop_is_save_select_green(void) {
    CoopRuntime *rt = coop_get_rt();
    return rt != 0 && rt->saveSelectGreen != 0;
}

/* The co-op HUD uses the VS bottom-screen icons (arc0 file 1 palettes):
   10 red, 11 blue, 12 yellow, 13 green Yoshi, whose scales (colours 14
   and 15) are black there. Give them the story palette's red-orange (a
   yellow-orange on the red Yoshi), and draw the life icon in this player's
   colour: host green, then red, blue, yellow. */
extern "C" u16 g_life_icon_yoshi[];

/* (removed: unused) */

int coop_puppet_to_aid(int slot) {
    int localAid = coop_get_local_aid();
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

int coop_color_aid(int player_no) {
    if (!coop_is_active())
        return player_no;
    return (player_no == 0) ? coop_get_local_aid() : coop_puppet_to_aid(player_no);
}

int coop_is_peer_in_stage(int slot, u8 levelId, s8 areaId) {
    CoopRuntime *rt = coop_get_rt();
    int peerAid;
    const CoopPlayerState *st;
    if (rt == 0 || !rt->active)
        return 0;
    peerAid = coop_puppet_to_aid(slot);
    if ((rt->connectedMask & (1u << peerAid)) == 0)
        return 0;
    st = &rt->peers[peerAid];
    if ((st->flags & COOP_FLAG_IN_STAGE) == 0)
        return 0;
    /* Same course is enough: the castle's rooms are areas, and a door can
       leave the two consoles a frame or two apart (or on different area ids
       for the same room), which hid the other player for good. */
    (void)areaId;
    return st->levelId == levelId && coop_same_star(st->flags);
}

int coop_read_puppet_state(int slot, u8 levelId, s8 areaId, s32 *posXYZ, s16 *rot_y, u16 *animId, u16 *anim_frame) {
    CoopRuntime *rt = coop_get_rt();
    int peerAid;
    const CoopPlayerState *st;
    if (!coop_is_peer_in_stage(slot, levelId, areaId))
        return 0;
    peerAid = coop_puppet_to_aid(slot);
    st = &rt->peers[peerAid];
    posXYZ[0] = st->pos_x;
    posXYZ[1] = st->pos_y;
    posXYZ[2] = st->pos_z;
    *rot_y = st->rot_y;
    *animId = st->animId;
    *anim_frame = st->anim_frame;
    return 1;
}

CoopSync *coop_get_sync(void) { return &coop_get_rt()->sync; }
CoopEnemyBlock *coop_send_enemies(void) { CoopRuntime *rt = coop_get_rt(); return rt->isHost ? &rt->broadcast.enemies : &rt->txEnemies; }
const CoopEnemyBlock *coop_recv_enemies(void) { return &coop_get_rt()->rxEnemies; }


CoopFx *coop_local_fx(void) {
    CoopRuntime *rt = coop_get_rt();
    return rt != 0 ? &rt->localState.fx : 0;
}

const CoopFx *coop_peer_fx(int slot) {
    CoopRuntime *rt = coop_get_rt();
    return rt != 0 ? &rt->peers[coop_puppet_to_aid(slot)].fx : 0;
}

/* Per-peer "already replayed" counters for the dust and event streams. */

u8 *coop_seen_event(int slot) {
    return &coop_get_rt()->remoteEv[coop_puppet_to_aid(slot) & 3];
}

void coop_send_event(int type, int target_slot, int arg) {
    CoopRuntime *rt = coop_get_rt();
    if (rt == 0)
        return;
    rt->localState.fx.evType = (u8)type;
    rt->localState.fx.evTarget = (u8)coop_puppet_to_aid(target_slot);
    rt->localState.fx.evArg = (u8)arg;
    rt->localState.fx.evSeq++;
}

int coop_publish_local_state(u8 levelId, s8 areaId, const s32 *posXYZ, s16 rot_y, u16 animId, u16 anim_frame, u8 ch, u8 hatCh) {
    CoopRuntime *rt = coop_get_rt();
    int slotMask = 0;
    int slot;
    if (rt == 0 || !rt->active)
        return 0;
    rt->localState.magic = COOP_PKT_CHILD;
    rt->localState.flags = COOP_FLAG_ACTIVE | COOP_FLAG_IN_STAGE | (g_current_star_id & 7) << 4; /* the star picked */
    rt->localState.levelId = levelId;
    rt->localState.areaId = (u8)areaId;
    rt->localState.pos_x = posXYZ[0];
    rt->localState.pos_y = posXYZ[1];
    rt->localState.pos_z = posXYZ[2];
    rt->localState.rot_y = rot_y;
    rt->localState.animId = animId;
    rt->localState.anim_frame = anim_frame;
    rt->localState.character = ch;
    rt->localState.hatCharacter = hatCh;
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
        if ((rt->connectedMask & (1u << coop_puppet_to_aid(slot))) != 0)
            slotMask |= (1 << slot);
    }
    return slotMask;
}

} /* extern "C" */

/* ===== sm64ds-coop player glue (moved here for the ov002 .text budget) ===== */
#include "game/player/player_actor.h"
#include "engine/model/model_animated.h"
#include "engine/file/shared_file_ref.h"
#include "engine/particle/particle_engine.h"
#include "engine/collision/hitbox.h"
extern daPly_c *g_players[];
extern unsigned char g_game_mode;
static inline int IsVsMode(void) { return g_game_mode == 1; }
void coop_player_apply_fx(daPly_c *p);
void coop_player_publish_fx(daPly_c *p);
int coop_player_bounce(daPly_c *other);
void coop_player_note_dust(daPly_c *p);
void coop_player_fwd(daPly_c *target, int ev);
void coop_sync_world(CoopFx *fx);
extern "C" u32 *coop_debug(void);
/* ---- sm64ds-coop: puppet effects and player-vs-player interactions ----
   The puppet only mirrors its owner's position/animation; what made VS players
   touch each other is carried here in CoopFx: Yoshi's head (tongue) animation,
   dust puffs, airborne/speed for stomps, and both collision cylinders. With the
   owner's cylinders registered on the puppet, the dCc pass hits the LOCAL
   player exactly as in VS, and the local player's own VS code reacts to it.
   What that code does to the attacker (the stomp bounce) is sent back as an
   event, since only the owner's console can move its player. */
extern AnimationFileRef g_carry_pose_animation_file;
extern AnimationFileRef g_w_carry_pose_animation_file;
extern AnimationFileRef g_y_head_eat_out_animation_file;
extern AnimationFileRef g_y_head_eat_fail_animation_file;
extern AnimationFileRef g_y_head_eat_success_animation_file;
extern AnimationFileRef g_y_head_eat_animation_file;
extern AnimationFileRef g_wing_flutter_animation_file;

static void *CoopHeadFile(int k) {
    switch (k) {
    case 1: return g_carry_pose_animation_file.file_ptr;
    case 2: return g_w_carry_pose_animation_file.file_ptr;
    case 3: return g_y_head_eat_out_animation_file.file_ptr;
    case 4: return g_y_head_eat_fail_animation_file.file_ptr;
    case 5: return g_y_head_eat_success_animation_file.file_ptr;
    case 6: return g_y_head_eat_animation_file.file_ptr;
    case 7: return g_wing_flutter_animation_file.file_ptr;
    }
    return 0;
}

extern "C" {
extern daPly_c::MachineState st_in_yoshi_mouth; /* st_in_yoshi_mouth */
extern daPly_c::MachineState st_walk; /* walk */
}

/* An interaction another console's player did to ours. `src` is its puppet. */
static void coop_player_on_event(daPly_c *p, daPly_c *src, int ev) {
    switch (ev) {
    case COOP_EV_BOUNCE:
        if (p->is_in_air())
            p->bounce_off_player();
        break;
    case COOP_EV_EATEN:
        if (p->eaten_by_yoshi(src))
            src->m_obj_in_mouth = p; /* our InYoshiMouth step checks the eater holds us */
        break;
    case COOP_EV_HIDE:
        p->m_flags &= ~ACTOR_FLAG_IN_MOUTH;
        src->m_mouth_hold_timer = 90;
        p->hide_in_yoshi_mouth();
        break;
    case COOP_EV_EGG:
        p->m_angle = src->m_angle;
        p->turn_into_yoshi_egg();
        src->m_obj_in_mouth = 0;
        break;
    case COOP_EV_SPIT:
        src->m_obj_in_mouth = 0;
        p->be_spit_out();
        break;
    case COOP_EV_ESCAPE: { /* the one we held broke free: we take the hit */
        FxVec3 v = src->m_pos;
        if (p->m_obj_in_mouth == src)
            p->m_obj_in_mouth = 0;
        p->hurt(v, 1, 0, 0, (src->create_param + 1) & U8_MAX, 1);
        break;
    }
    }
}

void coop_player_sync_eggs(daPly_c *p, int want);

int coop_egg_count(daPly_c *p) {
    int i, n = 0;
    if (p->m_held_obj_queue == 0)
        return 0;
    for (i = 0; i < 5; i++)
        if (p->m_held_obj_queue[i] != 0)
            n++;
    return n;
}

static inline s16 CoopOffset(s32 a, s32 b) { return (s16)((a - b) >> 8); }

/* d_actor's track_in_death_table: the local console destroyed this for good. */
/* d_actor's track_in_death_table: the local console destroyed this for good.
   Ring entry: the id, | 0x4000 for "gone only" (coop_note_gone), or
   0x2000 | n for a dropped coin tagged -2 - n (Coop_TagCoins). */
extern "C" void coop_note_death(int id) {
    CoopRuntime *rt = coop_get_rt();
    CoopFx *fx;
    if (id == -1 || rt == 0 || !rt->active || g_game_mode == 1)
        return;
    if (id < -1 && id > COOP_SPAWN_ID_TOP)
        return; /* old tags: not shared */
    fx = &rt->localState.fx;
    fx->deaths[fx->deathCnt & 3] = (s16)id;
    fx->deathCnt++;
}

void coop_powers_out(daPly_c *p, CoopFx *fx);
void coop_player_publish_fx(daPly_c *p) {
    if (coop_native_running()) /* in a session every console runs this player itself */
        return;
    CoopFx *fx = coop_local_fx();
    int k = 0;
    if (fx == 0)
        return;
    if ((p->create_param & PLAYER_PARAM_CHAR_MASK) == PLAYER_CHAR_YOSHI && p->m_models.m_head_models[3] != 0) {
        dExtAnmModel_c *h = (dExtAnmModel_c *)p->m_models.m_head_models[3];
        int i;
        for (i = 1; i <= 7; i++) {
            if (h->file != 0 && (void *)h->file == CoopHeadFile(i)) {
                k = i;
                break;
            }
        }
        fx->headFrame = (u16)(h->curr_frame >> 8);
    }
    fx->headAnim = (u8)(k | (p->m_is_airborne ? COOP_FX_HEAD_AIRBORNE : 0) | (p->m_is_in_air_state ? COOP_FX_HEAD_IN_AIR_STATE : 0));
    fx->speed_y = (s16)(p->m_speed.y >> 8);
    fx->opacity = (u8)p->m_opacity;
    coop_sync_world(fx);
    fx->scaleXZ = (u16)(p->m_scale.x >> 4);
    fx->scale_y = (u16)(p->m_scale.y >> 4);
    fx->status = (u16)((p->m_is_no_control ? 1 : 0) | (p->m_is_taking_damage ? 2 : 0) | (p->m_invincible_timer ? 4 : 0) | (p->m_use_alt_body_model ? 8 : 0) | (coop_egg_count(p) << 4) |
                       ((p->m_invincible_timer > 255 ? 255 : p->m_invincible_timer) << 8));
    fx->pstate = p->is_state(st_in_yoshi_mouth) ? 1 : 0;
    coop_powers_out(p, fx);
    {
        s32 g = (p->m_pos.y - p->m_ground_y) >> 8;
        fx->groundDy = (s16)(g > S16_MAX ? S16_MAX : g < S16_MIN ? S16_MIN : g);
    }
    fx->bodyFlags = p->m_is_body_clsn_enabled ? p->md_cc_ac_pos_c.flags : 1;
    fx->bodyVuln = p->md_cc_ac_pos_c.vuln_flags;
    fx->bodyOfs[0] = CoopOffset(p->md_cc_ac_pos_c.pos.x, p->m_pos.x);
    fx->bodyOfs[1] = CoopOffset(p->md_cc_ac_pos_c.pos.y, p->m_pos.y);
    fx->bodyOfs[2] = CoopOffset(p->md_cc_ac_pos_c.pos.z, p->m_pos.z);
    /* The attack cylinder is live this frame iff it sits in the dCc list
       (it is linked at the head, and anything linked later sets its prev). */
    if (dCc_c::s_list_head == &p->m_attack_clsn || p->m_attack_clsn.prev != 0) {
        fx->atkFlags = p->m_attack_clsn.flags;
        fx->atkVuln = p->m_attack_clsn.vuln_flags;
        fx->atkRadius = (u16)(p->m_attack_clsn.radius >> 8);
        fx->atkHeight = (u16)(p->m_attack_clsn.height >> 8);
        fx->atkOfs[0] = CoopOffset(p->m_attack_clsn.pos.x, p->m_pos.x);
        fx->atkOfs[1] = CoopOffset(p->m_attack_clsn.pos.y, p->m_pos.y);
        fx->atkOfs[2] = CoopOffset(p->m_attack_clsn.pos.z, p->m_pos.z);
    } else {
        fx->atkFlags = 0;
        if (p->has_sleep_bubble()) { /* idle attack slots carry the sleep bubble */
            fx->headAnim |= COOP_FX_HEAD_SLEEP_BUBBLE;
            fx->atkOfs[0] = (s16)(p->m_sleep_bubble_scale.x >> 4);
            fx->atkOfs[1] = (s16)(p->m_sleep_bubble_scale.y >> 4);
            fx->atkOfs[2] = (s16)(p->m_sleep_bubble_scale.z >> 4);
        }
    }
    {   /* events other consoles sent to us */
        int slot;
        int me = coop_get_local_aid();
        for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
            const CoopFx *pf = coop_peer_fx(slot);
            u8 *seen = coop_seen_event(slot);
            if (pf == 0 || g_players[slot] == 0 || pf->evSeq == *seen)
                continue;
            *seen = pf->evSeq;
            if (pf->evTarget != me)
                continue;
            coop_player_on_event(p, g_players[slot], pf->evType);
        }
    }
}

void coop_powers_out(daPly_c *p, CoopFx *fx);
void coop_powers_in(daPly_c *p, const CoopFx *fx);
void coop_player_apply_fx(daPly_c *p) {
    const CoopFx *fx = coop_peer_fx(p->m_player_no);
    if (fx == 0)
        return;
    {   /* its player put on another character's cap (or lost it): same
           change here, through the game's own model swap */
        const CoopPlayerState *st = (const CoopPlayerState *)((const u8 *)fx - 28);
        u32 want = st->character & 3;
        if (p->m_cap_flags != 0)
            p->update_character_change();
        else if ((p->create_param & 3) != want)
            p->set_new_hat_character(want, 0, 1);
    }
    if ((p->create_param & PLAYER_PARAM_CHAR_MASK) == PLAYER_CHAR_YOSHI && p->m_models.m_head_models[3] != 0) {
        dExtAnmModel_c *h = (dExtAnmModel_c *)p->m_models.m_head_models[3];
        void *f = CoopHeadFile(fx->headAnim & COOP_FX_HEAD_ANIM_MASK);
        if (f != 0 && (void *)h->file != f)
            h->set_anim((BCAFile *)f, ANIM_PLAY_ONCE, FX32_ONE, 0);
        h->curr_frame = (fx32)((u32)fx->headFrame << 8);
    }
    p->m_is_airborne = (fx->headAnim >> 5) & 1;
    p->m_is_in_air_state = (fx->headAnim >> 6) & 1;
    p->m_speed.y = (s32)fx->speed_y << 8;
    p->m_ground_y = p->m_pos.y - ((s32)fx->groundDy << 8);
    p->m_attack_clashed = 0;
    /* Out of a mouth/egg on its console: drop it here too (frees the egg). */
    /* Not while a local Yoshi holds it: its console enters the state a few
       frames late, and dropping it here would make our eater let go. */
    if ((fx->pstate & 1) == 0 && p->m_eating_player == 0 && p->is_state(st_in_yoshi_mouth)) {
        p->m_eating_player = 0;
        p->change_state(st_walk);
    }
    coop_powers_in(p, fx);
    /* What makes a VS player hittable/eatable: mirror the owner's. */
    p->m_is_no_control = fx->status & 1;
    p->m_is_taking_damage = (fx->status >> 1) & 1;
    p->m_invincible_timer = fx->status >> 8; /* its low bits drive the blink */
    p->m_use_alt_body_model = (fx->status >> 3) & 1; /* puffed cheeks: mouth full */
    coop_player_sync_eggs(p, (fx->status >> 4) & 7); /* Yoshi's trailing eggs */
    if (fx->headAnim & COOP_FX_HEAD_SLEEP_BUBBLE) {
        p->m_sleep_stage = 2;
        p->m_state_phase = 0;
        p->m_sleep_bubble_scale.x = (s32)fx->atkOfs[0] << 4;
        p->m_sleep_bubble_scale.y = (s32)fx->atkOfs[1] << 4;
        p->m_sleep_bubble_scale.z = (s32)fx->atkOfs[2] << 4;
    } else {
        p->m_sleep_stage = 0;
    }
    p->md_cc_ac_pos_c.clear();
    if ((fx->bodyFlags & 1) == 0) {
        p->md_cc_ac_pos_c.flags = fx->bodyFlags;
        p->md_cc_ac_pos_c.vuln_flags = fx->bodyVuln;
        p->md_cc_ac_pos_c.pos.x = p->m_pos.x + ((s32)fx->bodyOfs[0] << 8);
        p->md_cc_ac_pos_c.pos.y = p->m_pos.y + ((s32)fx->bodyOfs[1] << 8);
        p->md_cc_ac_pos_c.pos.z = p->m_pos.z + ((s32)fx->bodyOfs[2] << 8);
        p->md_cc_ac_pos_c.refresh_frame();
    }
    p->m_attack_clsn.clear();
    if (fx->atkFlags != 0) {
        p->m_attack_clsn.owner = p;
        p->m_attack_clsn.flags = fx->atkFlags;
        p->m_attack_clsn.vuln_flags = fx->atkVuln;
        p->m_attack_clsn.radius = (fx32)fx->atkRadius << 8;
        p->m_attack_clsn.height = (fx32)fx->atkHeight << 8;
        p->m_attack_clsn.pos.x = p->m_pos.x + ((s32)fx->atkOfs[0] << 8);
        p->m_attack_clsn.pos.y = p->m_pos.y + ((s32)fx->atkOfs[1] << 8);
        p->m_attack_clsn.pos.z = p->m_pos.z + ((s32)fx->atkOfs[2] << 8);
        p->m_attack_clsn.refresh_frame();
    }
}

/* The local player was stomped by `other`: a puppet cannot bounce itself, so
   ask its console to (the landing dust and sounds still play here). */
int coop_player_bounce(daPly_c *other) {
    if (coop_repl_on() && !IsVsMode() && other->m_player_no != 0) { /* (a session: both bounce it) */
        coop_send_event(COOP_EV_BOUNCE, other->m_player_no, 0);
        return 1;
    }
    return other->bounce_off_player();
}

/* Running/sliding dust of the local player: count it so puppets replay it. */
/* (removed: unused) */

/* The local player did something to a puppet that only its own console can
   carry out: forward it. */
void coop_player_fwd(daPly_c *target, int ev) {
    if (target != 0 && target->m_player_no != 0 && coop_is_active() && !IsVsMode())
        coop_send_event(ev, target->m_player_no, 0);
}

void coop_apply_spawn(const CoopSpawn *q);
void coop_mark_replay(dActor_c *o);
int coop_is_bg(const dActor_c *a);
int coop_is_shared(dActor_c *a);
void coop_pose_out(dActor_c *a, CoopEnemy *e);
void coop_do_object_event(dActor_c *o, dActor_c *by, int kind);
dActor_c *coop_find_object(int id);
int coop_is_held_hidden(const dActor_c *a);
static inline int coop_is_enemy_kind(const dActor_c *a) {
    u16 id = a->actor_id_value;
    return (id >= 200 && id <= 202) || id == 206;
}
/* ---- world sync: kills, coins, stars, enemies, object hits ----
   Each console runs its own enemies and objects. What one player destroys
   for good (the level's death table: enemies, coins, boxes...), the coins it
   picks up, the stars it gets, the hits it deals to level objects and the
   cannon it opens are mirrored on the other consoles in the same course.
   Each enemy is run by the console whose player is nearest; the others snap
   theirs to it. */
#include "engine/math/calc.h"
#include "game/actor/enemy.h"
#include "game/actors/item/coin.h"
#include "game/actors/enemy/bob_omb.h"
#include "game/actors/object/cannon_shutter.h"
extern "C" short g_num_coins[];
extern "C" signed char g_num_stage_stars[];
extern "C" signed char g_current_sublevel;
extern "C" int is_cannon_open_in_cur_level(void);
extern "C" void open_cannon_in_cur_level(void);
void death_table_set_bit(int id);
unsigned int death_table_get_bit(int id);
int is_star_collected_in_cur_level(int star_id);
void collect_star_in_cur_level(int i);
int coop_owns_enemy(const dActor_c *a);

/* The course's row of the death table (d_s_stage_methods' static
   s_actor_death_table[3][16], 0x0209f4f8 in the zero-shift link). */
signed char get_level_part(int level);
extern "C" u32 s_actor_death_table[3][16];
static inline u32 *coop_death_row(void) {
    return s_actor_death_table[get_level_part(g_current_sublevel)];
}

dActor_c *coop_find_object(int id);
int coop_is_held_hidden(const dActor_c *a);

/* An enemy whose position we share: ours to send (1), theirs to follow (2). */
/* (removed: unused) */

#if !COOP_NATIVE /* native sync: every console runs the enemies itself */
static void coop_sync_enemies(void) {
    dActor_c *a;
    int i, h, k = 0, n = 0;
    CoopSync *sy = coop_get_sync();
    CoopEnemyBlock *b = coop_send_enemies();
    const CoopEnemyBlock *r = coop_recv_enemies();
    u8 cnt = r->objCnt;
    b->level = g_current_sublevel;
    b->flags = (is_cannon_open_in_cur_level() ? 1 : 0) | ((g_save_block.file.file_flags >> 30) & 2); /* 2: the "?" switch */
    /* what we run that the other player can see: the two nearest to it every
       frame, plus one more in turn */
    n = 0;
    if (g_players[1] != 0) {
        dActor_c *b0 = 0, *b1 = 0, *rot = 0;
        s32 d0 = S32_MAX, d1 = S32_MAX;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
            s32 d;
            if (!coop_is_shared(a))
                continue;
            d = vec3_dist(&a->m_pos, &g_players[1]->m_pos);
            if (d > FX32_CONST(3000) /* 3000 */)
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
            coop_pose_out(b0, &b->e[n++]);
        if (b1 != 0)
            coop_pose_out(b1, &b->e[n++]);
        if (rot != 0 && rot != b0 && rot != b1)
            coop_pose_out(rot, &b->e[n++]);
    }
    b->count = (u8)n;
    for (i = 0; i < COOP_SPQ; i++)
        if (sy->spq[i].age < 255)
            sy->spq[i].age++;
    h = 0;
    if (coop_is_host()) { /* the host's word: one of its spawned objects in turn */
        dActor_c *o, *pick = 0;
        int maxEntry = 0;
        for (o = dActor_c::next_after(0); o != 0; o = dActor_c::next_after(o))
            if (o->m_death_table_id <= COOP_SPAWN_ID_TOP && !o->should_be_killed) {
                if (maxEntry == sy->liveNext)
                    pick = o;
                maxEntry++;
            }
        sy->liveNext = sy->liveNext + 1 < maxEntry ? sy->liveNext + 1 : 0;
        if (pick != 0) {
            CoopSpawn *q = &b->sp[h++];
            q->id = pick->m_death_table_id;
            q->parent = -1; /* a listing, not a spawn */
            q->actor_id_value = pick->actor_id_value;
            q->n = 0;
            q->age = 0;
            q->param = pick->create_param;
            q->x = (s16)(pick->m_pos.x >> 12);
            q->y = (s16)(pick->m_pos.y >> 12);
            q->z = (s16)(pick->m_pos.z >> 12);
            q->ry = pick->m_angle.y;
        }
    }
    for (i = 0; i < COOP_SPQ && h < 2; i++) {
        const CoopSpawn *q = &sy->spq[sy->spqSend++ & (COOP_SPQ - 1)];
        if (q->id != 0 && q->age < 30)
            b->sp[h++] = *q;
    }
    for (; h < 2; h++)
        b->sp[h].id = 0;
    i = r->level == g_current_sublevel && coop_is_peer_in_stage(1, (u8)g_current_sublevel, 0);
    if (!i || sy->objLevel != g_current_sublevel) {
        sy->objLevel = i ? g_current_sublevel : -1;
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
        o = coop_find_object(ev & COOP_OBJEV_ID_MASK);
        sy->dc[o != 0 ? 1 : 2]++;
        if (o == 0)
            coop_log(2, 255, ev & COOP_OBJEV_ID_MASK, -1);
        sy->dlast[1] = (s16)ev;
        if (o != 0 && g_players[1] != 0) {
            int b4 = *(s32 *)((u8 *)o + 1000);
            coop_mark_replay(o);
            coop_do_object_event(o, g_players[1], (ev >> 12) & 7);
            sy->dlast[2] = (s16)((b4 << 8) | (*(s32 *)((u8 *)o + 1000) & U8_MAX)); /* debug: block state */
            sy->dc[5] = (u16)o->actor_id_value;
            coop_log(2, (ev >> COOP_OBJEV_KIND_SHIFT) & 7, ev & COOP_OBJEV_ID_MASK, sy->dlast[2]);
        }
    }
    sy->seenObj = cnt;
    for (i = 0; i < 2; i++)
        coop_apply_spawn(&r->sp[i]);
    if ((r->flags & 1) && !is_cannon_open_in_cur_level()) {
        open_cannon_in_cur_level();
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if (a->actor_id_value == PROFILE_CANNON_SHUTTER)
                ((daObjCannonShutter_c *)a)->m_opening = 1;
    }
    for (i = 0; i < r->count && i < COOP_ENEMIES; i++) {
        const CoopEnemy *e = &r->e[i];
        for (h = 0; h < 6 && sy->hidden[h] != e->id; h++)
            ;
        if (e->aux & COOP_ENEMY_AUX_HIDDEN) { /* in their player's mouth: hold ours hidden */
            if (h == 6)
                for (h = 0; h < 6 && sy->hidden[h] >= 0; h++)
                    ;
            if (h < 6)
                sy->hidden[h] = e->id;
        } else if (h < 6)
            sy->hidden[h] = -1; /* back out (spat): follow it again */
        {   /* keep it: coop_skip_actor puts ours on it every frame */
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
static void coop_sync_enemies(void) {}
#endif

/* id | 0x4000: gone only (eaten, removed), not a death-table kill. */
static void coop_apply_death(int id) {
    dActor_c *a;
    int hid, h;
    CoopSync *sy = coop_get_sync();
    if (id <= COOP_SPAWN_ID_TOP) /* something spawned: gone over there */
        sy->goneF[sy->goneNext & 7] = sy->logFrame, sy->gone[sy->goneNext++ & 7] = (s16)id;
    else if (id < 0)
        return;
    else {
        if (!(id & COOP_DEATH_FROM_PAGE))
            death_table_set_bit(id);
        id &= COOP_DEATH_ID_MASK;
    }
    a = coop_find_object(id);
    if (a == 0)
        return;
    coop_log(4, coop_is_bg(a), id, a->actor_id_value);
    hid = coop_is_held_hidden(a);
    for (h = 0; h < 6; h++)
        if (sy->hidden[h] == id)
            sy->hidden[h] = -1;
    if (a->actor_id_value == PROFILE_RED_COIN && g_players[0] != 0) {
        /* a red coin: count it here too (popup, star at 8); its 2 coins
           already came through coinGain */
        ((daCoin_c *)a)->collect_red_coin(g_players[0]);
        g_num_coins[0] -= 2;
    }
    if (a->actor_id_value == 179) /* a silver star: counted here too */
        g_num_stage_stars[0]++;
    (void)hid; /* what it dropped comes as its console's spawns */
    if (id <= COOP_SPAWN_ID_TOP) {
        a->m_death_table_id = -1; /* gone over there already: no echo */
        a->mark_for_destruction();
        return;
    }
    if (coop_is_bg(a) && g_players[1] != 0) {
        /* a block or box: break it as the other player did (its animation,
           what it holds); removed for good in 2 s if it is still there */
        int k;
        for (k = 0; k < 4; k++)
            if (sy->pendT[k] != 0 && sy->pendId[k] == a->m_death_table_id)
                return; /* already breaking */
        k = sy->pendNext++ & 3;
        sy->pendId[k] = a->m_death_table_id;
        sy->pendT[k] = 120;
        coop_mark_replay(a);
        coop_do_object_event(a, g_players[1], COOP_OBJ_UNDER);
        coop_do_object_event(a, g_players[1], COOP_OBJ_POUND);
        coop_do_object_event(a, g_players[1], COOP_OBJ_ATK1);
        return;
    }
    a->mark_for_destruction();
}
extern "C" void *s_entrance_objs;
extern "C" u8 g_current_entrance_id;
extern "C" u8 s_num_entrance_objs;

void coop_follow_to(int level);
extern "C" void coop_flags_recv(const CoopPlayerState *ps); /* the other's save word, ORed into ours */
void coop_sync_world(CoopFx *fx) {
    CoopSync *rt = coop_get_sync();
    int slot, i, mine = 0;
    s32 gain;
    if (rt->dc[6] != (u16)(u32)g_players[0]) { /* just spawned: our own entrance */
        /* load_entrance_objects puts player i at entrance entry (id + i) -- the
           scrapped 4-player story's spawns; alone, the game uses entry id */
        typedef struct { u16 raw; s16 x, y, z, rx, ry, rz; u16 param; } Ent;
        const Ent *e = (const Ent *)s_entrance_objs;
        int id = g_current_entrance_id, k = id + (coop_get_local_aid() & 3);
        rt->dc[6] = (u16)(u32)g_players[0];
        if (e != 0 && k < s_num_entrance_objs) {
            s32 dx = e[k].x - e[id].x, dz = e[k].z - e[id].z;
            coop_log(12, k, dx, dz);
            if (dx > -400 && dx < 400 && dz > -400 && dz < 400) { /* the same spot, not another door */
                g_players[0]->m_pos.x = (s32)e[k].x << 12;
                g_players[0]->m_pos.y = (s32)e[k].y << 12;
                g_players[0]->m_pos.z = (s32)e[k].z << 12;
                g_players[0]->m_angle.y = e[k].ry;
            }
        }
    }
    if (rt->syncLevel != g_current_sublevel) { /* new course: counters restart */
        rt->syncLevel = g_current_sublevel;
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
    gain = g_num_coins[0] - rt->coinRemote;
    if (gain < 0) {
        rt->coinRemote = 0;
        gain = g_num_coins[0];
    }
    fx->coinGain = (u16)gain;
    for (i = 0; i < 8; i++)
        if (is_star_collected_in_cur_level(i))
            mine |= 1 << i;
    fx->starMask = (u8)mine;
    /* switches pressed, keys and doors opened (save flags, high half):
       what one player did counts for both */
    {   /* and one word of the save file per frame (flags, cannons, stars):
           eventSeq/Type/Param carry it, deathPage's high nibble says which */
        CoopPlayerState *ls = coop_get_local_state();
        u32 v = ((u32 *)&g_save_block.file)[rt->logFrame & 15];
        ls->eventSeq = (u16)v;
        ls->eventType = (u8)(v >> 16);
        ls->eventParam = (u8)(v >> 24);
    }
    {   /* one page of our death table per frame */
        fx->deathPage = (u8)((rt->pageOut & 15) | (rt->logFrame & 15) << 4);
        fx->deathWord = coop_death_row()[rt->pageOut & 15] | rt->goneBits[rt->pageOut & 15];
        rt->pageOut++;
    }
    rt->logFrame++;
#if COOP_SWEEP /* DEBUG: the host visits every level, 10 s each, and logs the heap room (KB) */
    if (coop_is_host() && Memory::root_heap_ptr != 0 && (rt->logFrame & 511) == 450) {
        int lv = (u8)g_current_sublevel;
        coop_log(13, lv, (int)(Memory::root_heap_ptr->v_max_allocatable_size() >> 10),
                 (int)(Memory::root_heap_ptr->v_memory_left() >> 10));
        {
            int nx = lv + 1; /* the big courses only */
            while (nx < 29 && !((COOP_BIG_COURSES >> nx) & 1))
                nx++;
            if (nx < 29)
                coop_follow_to(nx);
        }
    }
#endif
    if (!coop_native()) /* native sync: the enemy block carries the inputs */
        coop_sync_enemies();
    for (i = 0; i < 4; i++)
        if (rt->repT[i] != 0)
            rt->repT[i]--;
    for (i = 0; i < 4; i++)
        if (rt->pendT[i] != 0 && --rt->pendT[i] == 0) {
            dActor_c *o = coop_find_object(rt->pendId[i]);
            if (o != 0) {
                coop_log(9, 0, rt->pendId[i], o->actor_id_value);
                o->mark_for_destruction();
            }
        }
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
        int aid = coop_puppet_to_aid(slot) & 3;
        const CoopPlayerState *pst = coop_get_peer_state(aid);
        const CoopFx *pf = &pst->fx;
        u8 n;
        s32 d;
        if (g_players[slot] != 0 && g_players[0]->m_eating_player == g_players[slot] && pst->levelId != (u8)g_current_sublevel)
            coop_follow_to(pst->levelId); /* it swallowed us and left */
        if (coop_native()) {
            /* native sync: each console's level is its own (a shared one runs
               in lockstep), only the save is merged, wherever each one is */
            if (coop_peer_linked())
                coop_flags_recv(pst); /* its trigger words (mods/extra/coop_flags.cpp) */
            rt->seenDeath[aid] = pf->deathCnt;
            rt->seenCoin[aid] = 0;
            continue;
        }
        if (!coop_is_peer_in_stage(slot, (u8)g_current_sublevel, 0)) {
            rt->seenDeath[aid] = pf->deathCnt; /* elsewhere: nothing to replay later */
            rt->seenCoin[aid] = 0;
            continue;
        }
        n = (u8)(pf->deathCnt - rt->seenDeath[aid]);
        if (n > 4)
            n = 4;
        for (i = n; i > 0; i--)
            coop_apply_death(pf->deaths[(u8)(pf->deathCnt - i) & 3]);
 rt->seenDeath[aid] = pf->deathCnt;
        {
            /* the other's page: whatever is gone there goes here (sent again
               and again: nothing is missed) */
            u32 nw = pf->deathWord & ~(coop_death_row()[pf->deathPage & 15] | rt->goneBits[pf->deathPage & 15]);
            rt->goneBits[pf->deathPage & 15] |= nw;
            for (i = 0; nw != 0; i++, nw >>= 1)
                if (nw & 1)
                    coop_apply_death(COOP_DEATH_FROM_PAGE | (((pf->deathPage & 15) << 5) + i));
        }
        d = (s32)pf->coinGain - rt->seenCoin[aid];
        if (d > 0 && d < 200) {
            g_num_coins[0] += (short)d;
            rt->coinRemote += (u16)d;
        }
        rt->seenCoin[aid] = pf->coinGain;
        if (rt->pinPad == 0) /* first frame together here: what it had before stays */
            rt->pad6 = pf->starMask, rt->pinPad = 1;
        rt->pad0 |= pf->starMask & ~rt->pad6; /* taken over there now: ours goes */
        rt->pad6 = pf->starMask;
        for (i = 0; i < 8; i++)
            if ((pf->starMask >> i) & 1 & ~(mine >> i))
                collect_star_in_cur_level(i);
        coop_flags_recv(pst);
    }
    if (rt->pad0 != 0) {
        dActor_c *a = 0;
        while ((a = dActor_c::find_with_actor_id(PROFILE_STAR, a)) != 0)
            if ((rt->pad0 >> (*((u8 *)a + 1181) & 7)) & 1)
                a->mark_for_destruction();
    }
}



/* Coins an enemy just dropped (spawn_coin: 120 units above it) get a shared
   tag, -2 - its death id, on every console: picking one up then removes the
   others' copy (never written to the death table: negative ids are skipped). */



/* coop_save_sync: mods/extra/coop_native.cpp (the mirror save waits for a
   moment with no lockstep frame to hold) */

/* coop_lobby_char: mods/extra/coop_four.cpp (issue #21) */

#if COOP_THUMB_RUNTIME
/* Thumb runtime helper: mwccarm Thumb code calls it, the ARM-only retail never did. */
extern "C" long long _ll_mul(long long a, long long b) { return a * b; }
#endif


