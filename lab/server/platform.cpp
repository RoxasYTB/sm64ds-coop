// Coop Lab: melonDS core Platform layer (files, threads, logs, local MP).
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <chrono>
#include <functional>
#include <filesystem>
#include "Platform.h"
#include "SPI_Firmware.h"
#include "net/LocalMP.h"
#include "lab.h"

namespace melonDS {
// MPInterface's statics (MPInterface.cpp drags LAN/Netplay in: not built)
MPInterfaceType MPInterface::CurrentType = MPInterface_Dummy;
std::unique_ptr<MPInterface> MPInterface::Current;
}

using namespace melonDS;

namespace melonDS::Platform {

struct FileHandle { FILE *f; };
struct Thread { std::thread t; };
struct Semaphore {
    std::mutex m;
    std::condition_variable cv;
    int count = 0;
};
struct Mutex { std::mutex m; };

void SignalStop(StopReason, void *) {}

std::string GetLocalFilePath(const std::string &filename) { return filename; }

static const char *ModeStr(FileMode mode, bool exists) {
    bool r = mode & FileMode::Read, w = mode & FileMode::Write;
    if (mode & FileMode::Append) return r ? "a+b" : "ab";
    if (r && w) {
        if ((mode & FileMode::Preserve) && exists) return "r+b";
        return (mode & FileMode::NoCreate) ? "r+b" : "w+b";
    }
    if (w) return (mode & FileMode::Preserve) && exists ? "r+b" : "wb";
    return "rb";
}

FileHandle *OpenFile(const std::string &path, FileMode mode) {
    bool exists = std::filesystem::exists(path);
    if ((mode & FileMode::NoCreate) && !exists) return nullptr;
    if (!(mode & FileMode::Write) && !exists) return nullptr;
    FILE *f = fopen(path.c_str(), ModeStr(mode, exists));
    if (!f) return nullptr;
    return new FileHandle{f};
}
FileHandle *OpenLocalFile(const std::string &path, FileMode mode) { return OpenFile(path, mode); }
bool FileExists(const std::string &name) { return std::filesystem::exists(name); }
bool LocalFileExists(const std::string &name) { return FileExists(name); }
bool CheckFileWritable(const std::string &filepath) {
    FILE *f = fopen(filepath.c_str(), "ab");
    if (!f) return false;
    fclose(f);
    return true;
}
bool CheckLocalFileWritable(const std::string &filepath) { return CheckFileWritable(filepath); }
bool CloseFile(FileHandle *file) {
    if (!file) return false;
    fclose(file->f);
    delete file;
    return true;
}
bool IsEndOfFile(FileHandle *file) { return feof(file->f) != 0; }
bool FileReadLine(char *str, int count, FileHandle *file) { return fgets(str, count, file->f) != nullptr; }
u64 FilePosition(FileHandle *file) { return (u64)ftell(file->f); }
bool FileSeek(FileHandle *file, s64 offset, FileSeekOrigin origin) {
    int o = origin == FileSeekOrigin::Start ? SEEK_SET : origin == FileSeekOrigin::Current ? SEEK_CUR : SEEK_END;
    return fseek(file->f, offset, o) == 0;
}
void FileRewind(FileHandle *file) { rewind(file->f); }
u64 FileRead(void *data, u64 size, u64 count, FileHandle *file) { return fread(data, size, count, file->f); }
bool FileFlush(FileHandle *file) { return fflush(file->f) == 0; }
u64 FileWrite(const void *data, u64 size, u64 count, FileHandle *file) { return fwrite(data, size, count, file->f); }
u64 FileWriteFormatted(FileHandle *file, const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int n = vfprintf(file->f, fmt, a);
    va_end(a);
    return n < 0 ? 0 : (u64)n;
}
u64 FileLength(FileHandle *file) {
    long p = ftell(file->f);
    fseek(file->f, 0, SEEK_END);
    long n = ftell(file->f);
    fseek(file->f, p, SEEK_SET);
    return (u64)n;
}

void Log(LogLevel level, const char *fmt, ...) {
    char buf[4096];
    va_list a;
    va_start(a, fmt);
    vsnprintf(buf, sizeof buf, fmt, a);
    va_end(a);
    Lab_Log(level, buf);
}

Thread *Thread_Create(std::function<void()> func) { return new Thread{std::thread(func)}; }
void Thread_Free(Thread *thread) {
    if (thread->t.joinable()) thread->t.detach();
    delete thread;
}
void Thread_Wait(Thread *thread) {
    if (thread->t.joinable()) thread->t.join();
}

Semaphore *Semaphore_Create() { return new Semaphore; }
void Semaphore_Free(Semaphore *s) { delete s; }
void Semaphore_Reset(Semaphore *s) {
    std::lock_guard<std::mutex> l(s->m);
    s->count = 0;
}
void Semaphore_Wait(Semaphore *s) {
    std::unique_lock<std::mutex> l(s->m);
    s->cv.wait(l, [s] { return s->count > 0; });
    s->count--;
}
bool Semaphore_TryWait(Semaphore *s, int timeout_ms) {
    std::unique_lock<std::mutex> l(s->m);
    if (timeout_ms == 0) {
        if (s->count == 0) return false;
    } else if (!s->cv.wait_for(l, std::chrono::milliseconds(timeout_ms), [s] { return s->count > 0; }))
        return false;
    s->count--;
    return true;
}
void Semaphore_Post(Semaphore *s, int count) {
    {
        std::lock_guard<std::mutex> l(s->m);
        s->count += count;
    }
    for (int i = 0; i < count; i++) s->cv.notify_one();
}

Mutex *Mutex_Create() { return new Mutex; }
void Mutex_Free(Mutex *m) { delete m; }
void Mutex_Lock(Mutex *m) { m->m.lock(); }
void Mutex_Unlock(Mutex *m) { m->m.unlock(); }
bool Mutex_TryLock(Mutex *m) { return m->m.try_lock(); }

void Sleep(u64 usecs) { std::this_thread::sleep_for(std::chrono::microseconds(usecs)); }
static const auto kT0 = std::chrono::steady_clock::now();
u64 GetMSCount() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kT0).count();
}
u64 GetUSCount() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - kT0).count();
}

void WriteNDSSave(const u8 *savedata, u32 savelen, u32 writeoffset, u32 writelen, void *userdata) {
    Lab_WriteSave((LabInst *)userdata, savedata, savelen, writeoffset, writelen);
}
void WriteGBASave(const u8 *, u32, u32, u32, void *) {}
void WriteFirmware(const Firmware &, u32, u32, void *) {}
void WriteDateTime(int, int, int, int, int, int, void *) {}

// local multiplayer: every instance of this process on one LocalMP
// The wait for a host's frame / the clients' replies (wall time): past it the
// packet is lost on the emulated air. melonDS's 25 ms; LAB_MPTO (ms) overrides it
// (measured: 100 or 250 ms lose no fewer frames in a 4P session, and slow the
// consoles where a reply never comes).
static int MpTimeout() {
    static const int t = getenv("LAB_MPTO") && atoi(getenv("LAB_MPTO")) > 0 ? atoi(getenv("LAB_MPTO")) : 25;
    return t;
}
// Hardware time (default on; LAB_HW=0 or /api/hw?on=0: melonDS's wall-clock waits).
// On a DS the other console is there in time; here its thread may be late on
// a loaded PC, and a wait cut by the wall clock loses frames a DS never
// loses (the game then holds: numbers that say more about the PC than the
// game). So a wait goes on, 1 ms at a time, while the one waited for is still
// before this point in emulated time (its Wifi microseconds, which an MP
// client takes from its host): a client for its host's frame while the host
// has not reached our time; a host for its clients' replies while one has not
// passed the reply window. Past it the frame is lost, as on the air. 1.5 s of
// wall time at most (a console stopped, paused or stuck).
static std::atomic<int> sHw{-1};
bool LabHwOn() {
    if (sHw < 0) sHw = !(getenv("LAB_HW") && atoi(getenv("LAB_HW")) == 0);
    return sHw > 0;
}
static std::atomic<u32> sHwCap{0};
u32 LabHwCap() { return sHwCap; }
static thread_local int64_t tWaitT0;
static int64_t NowMs();
// a console blocked waiting for its host's frame (kind 0 below): a host waiting for its reply
// stops there (what it sent came before, or the host's frame was lost: no reply will come)
static std::atomic<bool> sOnHost[16];
static LocalMP &MP();
static bool LabWaitMore(int inst, int kind, int other, u64 ts) {
    constexpr u64 kSlackUs = 500, kReplyUs = 2000;
    u64 me, u;
    bool cl, mp, c, m;
    if (!LabHwOn() || Lab_Paused()) return false;
    if (NowMs() - tWaitT0 > 5000) { sHwCap++; return false; } // (5 s: a thread descheduled on a loaded PC is no lost frame; det_L8 1.5 s: runs differed)
    if (!Lab_WifiClock(inst, &me, &cl, &mp)) return false;
    if (kind == 0) {
        bool w = other >= 0 && other != inst && Lab_WifiClock(other, &u, &c, &m) && m && !c && u < me + kSlackUs;
        sOnHost[inst & 15] = w;
        return w;
    }
    bool done = false; // (a client that took this frame, or lost it, and waits for our next: no reply more)
    for (int k = 0; k < 8; k++)
        if (k != inst && Lab_WifiClock(k, &u, &c, &m) && c && m && u < ts + kReplyUs) { // (up to 8 consoles)
            if (!(sOnHost[k] && MP().LabSeen[k] >= MP().LabCmdTs[inst & 15])) return true;
            done = true;
        }
    if (done) { // one more look at the queue: its reply came before it waited
        static thread_local u64 tLast = ~0ull;
        if (tLast != ts) { tLast = ts; return true; }
    }
    return false;
}
static bool LabNowHook(int inst, u64 *t) { return Lab_SysTime(inst, t); }
static bool LabSyncedHook(int a, int b) {
    u64 u;
    bool c, m1, m2;
    return Lab_WifiClock(a, &u, &c, &m1) && Lab_WifiClock(b, &u, &c, &m2) && m1 && m2;
}
static bool LabStallHook(int) {
    if (Lab_Paused()) return false;
    if (NowMs() - tWaitT0 > 1500) { sHwCap++; tWaitT0 = NowMs(); return false; }
    std::this_thread::sleep_for(std::chrono::microseconds(50));
    return true;
}
static LocalMP &MP() {
    static LocalMP mp;
    static bool set = (mp.SetRecvTimeout(LabHwOn() ? 1 : MpTimeout()), mp.LabWaitMore = LabWaitMore, mp.LabNow = LabNowHook,
                       mp.LabSynced = LabSyncedHook, mp.LabStall = LabStallHook, mp.LabGate = LabHwOn() && getenv("LAB_GATE") && atoi(getenv("LAB_GATE")),
                       mp.LabLatency = (u64)(getenv("LAB_LAT_US") ? atoi(getenv("LAB_LAT_US")) : 4000) * 33513982ull / 1000000ull,
                       mp.LabJitter = (u64)(getenv("LAB_JIT_US") ? atoi(getenv("LAB_JIT_US")) : 0) * 33513982ull / 1000000ull, true);
    (void)set;
    return mp;
}
LocalMP &LabMP() {
    static bool init = [] {
        if (getenv("LAB_LOSS")) MP().LabLossPpm = (u32)atoi(getenv("LAB_LOSS"));
        return true;
    }();
    (void)init;
    return MP();
}
void LabSetHw(bool on) {
    sHw = on ? 1 : 0;
    MP().SetRecvTimeout(on ? 1 : MpTimeout());
    MP().LabGate = on && getenv("LAB_GATE") && atoi(getenv("LAB_GATE"));
}
static int Id(void *ud) { return Lab_InstId((LabInst *)ud); }
void MP_Begin(void *ud) { MP().Begin(Id(ud)); }
void MP_End(void *ud) { MP().End(Id(ud)); }
int MP_SendPacket(u8 *data, int len, u64 ts, void *ud) { return MP().SendPacket(Id(ud), data, len, ts); }
int MP_RecvPacket(u8 *data, u64 *ts, void *ud) { tWaitT0 = NowMs(); int r = MP().RecvPacket(Id(ud), data, ts); sOnHost[Id(ud) & 15] = false; return r; }
int MP_SendCmd(u8 *data, int len, u64 ts, void *ud) { return MP().SendCmd(Id(ud), data, len, ts); }
int MP_SendReply(u8 *data, int len, u64 ts, u16 aid, void *ud) { return MP().SendReply(Id(ud), data, len, ts, aid); }
int MP_SendAck(u8 *data, int len, u64 ts, void *ud) { return MP().SendAck(Id(ud), data, len, ts); }
// A client waits for its host's frame (MpTimeout at most) at every wifi tick
// past NextSync: a silent host (loading a level, a menu, a state loaded)
// would stop it (melonDS's own TODO, Wifi::USTimer). After a wait for
// nothing, this console only polls for 100 ms, then waits again once.
static std::atomic<int64_t> sMpQuiet[16];
static int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
int MP_RecvHostPacket(u8 *data, u64 *ts, void *ud) {
    int i = Id(ud) & 15;
    tWaitT0 = NowMs();
    if (LabHwOn()) { int r = MP().RecvHostPacket(Id(ud), data, ts); sOnHost[i] = false; return r; } // (emulated time decides: no quiet spell)
    if (NowMs() < sMpQuiet[i]) return MP().RecvPacket(Id(ud), data, ts);
    int r = MP().RecvHostPacket(Id(ud), data, ts);
    if (r == 0) {
        static std::atomic<int64_t> sNoteT[16];
        static std::atomic<int> sNoteN[16];
        int64_t now = NowMs();
        sMpQuiet[i] = now + 100;
        sNoteN[i]++;
        if (now - sNoteT[i] >= 2000) { // (at most every 2 s, with the count)
            char b[120];
            snprintf(b, sizeof b, "LAB mp: host silent, waited %d ms for its frame (x%d in %.1f s)\n", MpTimeout(), sNoteN[i].load(), sNoteT[i] ? (now - sNoteT[i]) / 1000.0 : 0.0);
            Lab_Log(LogLevel::Info, b);
            sNoteT[i] = now;
            sNoteN[i] = 0;
        }
    }
    return r;
}
u16 MP_RecvReplies(u8 *data, u64 ts, u16 aidmask, void *ud) { tWaitT0 = NowMs(); return MP().RecvReplies(Id(ud), data, ts, aidmask); }

int Net_SendPacket(u8 *, int, void *) { return 0; }
int Net_RecvPacket(u8 *, void *) { return 0; }

void Camera_Start(int, void *) {}
void Camera_Stop(int, void *) {}
void Camera_CaptureFrame(int, u32 *frame, int width, int height, bool, void *) {
    memset(frame, 0, (size_t)width * height * 4);
}
void Mic_Start(void *) {}
void Mic_Stop(void *) {}
int Mic_ReadInput(s16 *data, int maxlength, void *) {
    memset(data, 0, (size_t)maxlength * 2);
    return maxlength;
}
struct AACDecoder {};
AACDecoder *AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder *) {}
bool AAC_Configure(AACDecoder *, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder *, const void *, int, void *, int) { return false; }
bool Addon_KeyDown(KeyType, void *) { return false; }
void Addon_RumbleStart(u32, void *) {}
void Addon_RumbleStop(void *) {}
float Addon_MotionQuery(MotionQueryType, void *) { return 0; }
struct DynamicLibrary {};
DynamicLibrary *DynamicLibrary_Load(const char *) { return nullptr; }
void DynamicLibrary_Unload(DynamicLibrary *) {}
void *DynamicLibrary_LoadFunction(DynamicLibrary *, const char *) { return nullptr; }

} // namespace melonDS::Platform

bool Lab_Hw() { return melonDS::Platform::LabHwOn(); }
void Lab_SetLoss(melonDS::u32 ppm, melonDS::u64 seed) { auto &m = melonDS::Platform::LabMP(); m.LabLossPpm = ppm; m.LabLossSeed = seed; }
melonDS::u32 Lab_LossPpm() { return melonDS::Platform::LabMP().LabLossPpm; }
melonDS::u64 Lab_Lost() { return melonDS::Platform::LabMP().LabLost; }
melonDS::u64 Lab_ReplyMiss() { return melonDS::Platform::LabMP().LabReplyMiss; }
melonDS::u64 Lab_ReplyN() { return melonDS::Platform::LabMP().LabReplyN; }
void Lab_SetHw(bool on) { melonDS::Platform::LabSetHw(on); }
void Lab_MpFlush(int inst) { melonDS::Platform::LabMP().LabFlush(inst); }
melonDS::u32 Lab_HwCapHits() { return melonDS::Platform::LabHwCap(); }
