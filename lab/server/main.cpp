// Coop Lab: 1-4 Nintendo DS consoles on melonDS 1.1's core, in one process
// (their local wireless joined as melonDS's own instances are), driven and
// watched from a browser page (web/) or a script (the /api endpoints).
//
//   cooplab [--rom ROM] [--n 4] [--port 8100] [--bios DIR] [--save SAV]
//
// Every console runs its own thread at the DS rate (one clock for all: no
// two limiters out of phase). Its screens, its debug prints (the mod's COOP
// lines), its memory and VRAM are served; its keys and touch screen are
// taken from the page or from /api/press. The mod's debug builds keep a
// mailbox in RAM ("COOPLAB1", mods/extra/coop_native/lab.inc): its state each
// frame and commands (go to a level).
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <cmath>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <atomic>
#include <thread>
#include <pthread.h>
#include <condition_variable>
#include <memory>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <png.h>
#include "httplib.h"
#include "NDS.h"
#include "NDSCart.h"
#include "GPU.h"
#include "GPU3D_Soft.h"
#include "GPU2D_Soft.h"
#include "SPI_Firmware.h"
#include "Savestate.h"
#include "Args.h"
#include "lab.h"
#include "ws.h"

using namespace melonDS;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

static std::string gRom = "/home/yohan/Projets/sm64ds-coop/build/sm64ds-mod.nds";
static std::string gBios = "/home/yohan/Nintendo DS Bios and Firmware";
static std::string gSaveTpl = "/home/yohan/Projets/sm64ds-coop/test/user/test.sav";
static std::string gRoot; // cooplab/
static std::string gRepo = "/home/yohan/Projets/sm64ds-coop";
static int gPort = 8100;

struct LogLine {
    u64 n;
    u32 frame;
    double t;
    std::string s;
};

struct Script {
    u32 keys;
    int frames;
    int tx, ty; // touch (-1 none)
    bool recd = false; // (its start written to the recording)
};
// a recorded input or mailbox command, replayed at the same emulated frame
// of the same console (/api/rec, /api/replay): a run made again exactly
static bool ResetOne(int i);
struct Sched {
    u64 at;
    char kind; // 'P' press, 'C' mailbox command
    u32 a, b;  // P: keys, frames; C: cmd, arg
    s32 x, y, z; // P: tx, ty; C: position
};

// "DS réelle" counters (emulated time: the host PC's load never shows in them)
struct HwAcc {
    u64 fr = 0, vb = 0;          // game frames, their vblanks
    u64 busy = 0, tot = 0;       // ARM9 time: the game's (not halted, not in an idle loop), all of it
    u32 worst = 0;               // the worst frame's CPU, in tenths of % of a 30 fps frame (2 vblanks)
    u32 heavy = 0;               // frames whose CPU alone took more than 2 vblanks
    u32 lost = 0, lostCpu = 0;   // vblanks over 2 a frame; those the CPU explains (the rest: waits)
    u32 slow = 0;                // frames over 2 vblanks
    u32 holdN = 0, holdMs = 0, holdMax = 0, hold40 = 0, holdWhy = 0; // lockstep holds (mailbox, log 184)
    u32 div = 0, spikes = 0;     // log 20 (fingerprints apart), log 100 (COOP_PERF spike)
};
struct TrS {
    u64 fr;        // emulated frame (vblank) of this console
    u32 vbl, tick, keys, cmd; // the game's vblank count, tick; the keys fed; a lab command's number (0: none)
    s32 F;
    s8 level, area;
    u8 phase, nm, on, conn;
    u16 hN;
    u32 hMs;
    s32 p[4][3];   // each slot's player position (fx32)
    u8 aid[4], son; // ...its aid, on bits
};
struct LabInst {
    int id = 0;
    NDS *nds = nullptr;
    std::thread th;
    std::atomic<bool> alive{false};
    std::atomic<bool> stop{false};
    // screens
    std::mutex fbLock;
    std::condition_variable fbCv;
    std::vector<u32> fb = std::vector<u32>(256 * 384);
    std::vector<u16> fb565 = std::vector<u16>(256 * 384); // (as sent)
    u64 fbSeq = 0;
    // input (1 = pressed: A B Sel Start Right Left Up Down R L X Y)
    std::atomic<u32> uiKeys{0};
    std::atomic<int> touchX{-1}, touchY{-1};
    std::mutex scLock;
    std::deque<Script> script;
    // logs
    std::mutex logLock;
    std::deque<LogLine> log;
    u64 logN = 0;
    std::string part;
    FILE *logf = nullptr;
    // save
    std::string savePath;
    // stats
    std::atomic<u64> frames{0};
    double fps = 0, frameMs = 0, waitMs = 0;
    // lab mailbox
    u32 lab = 0;
    u32 arcTab = 0; // the game's archive table (FileLoader g_archive_table: 13 x 20 bytes)
    // commands run between frames
    std::mutex cmdLock;
    std::vector<std::function<void(LabInst &)>> cmds;
    // pause handshake (states are read/written only while every console is parked)
    std::atomic<bool> parked{false};
    // the shared clock: frames since the last rebase, and whether it holds the others back
    std::atomic<u64> stepBase{0};
    std::atomic<bool> stepOut{false};
    // log spam folded ("wifi: RX buffer full" x N)
    std::string lastLine;
    int lastRep = 0;
    // the game's health: the mailbox's tick, watched
    u32 hTick = 0;
    u64 hFrame = 0;
    bool hStalled = false;
    std::string crash; // JSON of the last crash/stall, "" none
    std::mutex crashMx;
    // cost: watched (a page shows its screens) until this time (ms); CPU per frame
    std::atomic<s64> watchUntil{0};
    std::atomic<s64> fullUntil{0}; // (every frame wanted: the selected console, /api/frame, a shot)
    bool drew3d = false;           // the last RunFrame rasterized its 3D (shown by the next one)
    double cpuMs = 0;
    u64 fbHash = 0;
    bool skipping = false;
    u64 lateN = 0, stepWaitN = 0;
    double stepWaitMs = 0;
    u64 sysBase = 0; // (a console started again alone: its emulated time goes on from the others')
    std::mutex recMx;
    std::vector<Sched> rec;    // since the boot
    std::deque<Sched> sched;   // a replay's, by frame
    // "DS réelle": what a real DS would show, in emulated time only (see HwFrame)
    std::mutex hwMx;
    HwAcc hw[66]; // by level (g_current_sublevel 0-63, session frames only), [64] all, [65] all session frames
    u64 hwTs = 0, hwIdle = 0, hwFBusy = 0;
    u32 hwTick = 0, hwVbl = 0, hwHoldN = 0, hwHoldMs = 0;
    s32 hwF = -1; // the session frame the last game frame ended on
    bool hwOn = false, hwSes = false;
    int hwLv = 64;
    // the timeline (/api/tr): one sample per game frame (the mailbox's tick moved), a lab
    // command or a change of the keys fed: for the transition and input-latency benches
    std::mutex trMx;
    std::vector<struct TrS> tr;
    u64 trN = 0;
    u32 trTick = 0, trKeys = 0, trCmd = 0;
    // sound (/api/audio): the SPU's output drained each frame; kept while on, with each
    // frame's end (samples so far) from frame auF0 on
    std::mutex auMx;
    bool auOn = false;
    u64 auF0 = 0;
    std::vector<s16> au;
    std::vector<u32> auEnd;
};

static LabInst gInst[8];
static int gN = 4;
static std::atomic<bool> gRunning{false};
static std::atomic<bool> gPaused{false};
static std::atomic<double> gSpeed{1.0};
static Clock::time_point gT0, gStart = Clock::now();
static std::atomic<u64> gClockFrames{0}; // frames of the shared clock at gT0
static std::mutex gAllLog;
static FILE *gAllLogF = nullptr;
static thread_local LabInst *tInst = nullptr;
static std::mutex gFrameMx; // any console's new frame (the WebSocket senders)
static std::condition_variable gFrameCv;
static std::string gRun; // run/ (saves, logs, states)
static int gWsPort = 0;
static const double kFrameUs = 1e6 * 560190.0 / 33513982.0; // 16715.4 us (59.8261 Hz)

int Lab_InstId(LabInst *inst) { return inst ? inst->id : 0; }
bool Lab_Paused() { return gPaused; }
bool Lab_WifiClock(int id, u64 *us, bool *mpClient, bool *mp) {
    if (id < 0 || id >= 8) return false;
    LabInst &o = gInst[id];
    NDS *n = o.nds;
    if (!o.alive || o.stop || n == nullptr) return false;
    *us = n->Wifi.LabUS();
    *mpClient = n->Wifi.LabMPClient();
    *mp = n->Wifi.LabMP();
    return true;
}

bool Lab_SysTime(int id, u64 *t) {
    if (id < 0 || id >= 8) return false;
    LabInst &o = gInst[id];
    NDS *n = o.nds;
    if (!o.alive || o.stop || n == nullptr) return false;
    *t = n->LabSysT() + o.sysBase;
    return true;
}
static void Inst_Put(LabInst &in, const std::string &s);
static void HwLine(LabInst &in, const std::string &s);
static void Inst_Line(LabInst &in, const std::string &s) {
    // the same line again (the wifi's "RX buffer full", 60 a second): counted, written once
    bool spam = s == in.lastLine || (s.rfind("wifi: RX buffer full", 0) == 0 && in.lastLine.rfind("wifi: RX buffer full", 0) == 0);
    if (spam) {
        in.lastRep++;
        if (in.lastRep % 600 == 0) Inst_Put(in, "  (x" + std::to_string(in.lastRep) + ") " + in.lastLine);
        return;
    }
    if (in.lastRep > 0 && in.lastRep % 600) Inst_Put(in, "  (x" + std::to_string(in.lastRep) + ") " + in.lastLine.substr(0, 60));
    in.lastLine = s;
    in.lastRep = 0;
    Inst_Put(in, s);
}
static FILE *gLabLogF = nullptr;
static std::mutex gLabLogMx;
// the bench's own journal: "LAB ..." in the console's log (and run/logs/lab.log)
static void Lab_Event(LabInst *in, const std::string &s) {
    double t = std::chrono::duration<double>(Clock::now() - gStart).count();
    {
        std::lock_guard<std::mutex> l(gLabLogMx);
        if (gLabLogF) {
            fprintf(gLabLogF, "%9.3f %s %s\n", t, in ? ("P" + std::to_string(in->id + 1)).c_str() : "--", s.c_str());
            fflush(gLabLogF);
        }
    }
    if (in) Inst_Put(*in, "LAB " + s);
}
static void Inst_Put(LabInst &in, const std::string &s) {
    double t = std::chrono::duration<double>(Clock::now() - gStart).count();
    {
        std::lock_guard<std::mutex> l(in.logLock);
        in.log.push_back({++in.logN, (u32)in.frames.load(), t, s});
        while (in.log.size() > 40000) in.log.pop_front();
    }
    if (in.logf) {
        fprintf(in.logf, "%s\n", s.c_str());
        fflush(in.logf);
    }
    if (s.rfind("COOP ", 0) == 0) {
        HwLine(in, s);
        std::lock_guard<std::mutex> l(gAllLog);
        if (gAllLogF) {
            fprintf(gAllLogF, "%s\n", s.c_str());
            fflush(gAllLogF);
        }
    }
}

void Lab_Log(int level, const char *s) {
    LabInst *in = tInst;
    if (!in) {
        fputs(s, stderr);
        return;
    }
    in->part += s;
    size_t p;
    while ((p = in->part.find('\n')) != std::string::npos) {
        std::string line = in->part.substr(0, p);
        in->part.erase(0, p + 1);
        if (!line.empty()) Inst_Line(*in, line);
    }
    if (in->part.size() > 8192) {
        Inst_Line(*in, in->part);
        in->part.clear();
    }
}

void Lab_WriteSave(LabInst *in, const u8 *data, u32 len, u32, u32) {
    if (!in || in->savePath.empty()) return;
    FILE *f = fopen(in->savePath.c_str(), "wb");
    if (!f) return;
    fwrite(data, 1, len, f);
    fclose(f);
}

static std::vector<u8> ReadFile(const std::string &p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<u8>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// ---- the lab mailbox (mods/extra/coop_native/lab.inc, struct CoopLab) ----
struct LabPl {
    s32 x, y, z;
    s16 ry;
    u8 ch, form, on, aid, inSes, pad;
};
struct LabAnm {
    u16 bca, bm; // bca: the handle table's index (mCharFileBase + character)
    u32 body;    // dExtAnm2Model_c *: frame 20.12 at +0x58, count at +0x54
};
struct LabBox {
    char magic[8];
    u32 cmd, arg, seq, ack;
    u32 vbl;
    s8 level, area;
    u8 aid, phase, nm, isHost, connected, star;
    s32 F;
    u32 hash;
    LabPl pl[4];
    u32 tick;
    u32 holdN, holdMs, holdMax;
    s16 stFps, stPing;
    u16 stLate, stLost;
    u32 rxN;
    s32 ax, ay, az;
    // v3 (ver == 3)
    u8 hold, ver;
    u16 pad;
    LabAnm anim[4];
    u32 actList; // &s_actor_list: {first, last}, nodes at actor+0x50 {prev, next, owner}
    u32 tabA, tabB; // SharedFilePtr *[196], [540]: u16 fileID at +0
    u32 heapMax, heapLeft; // the root heap (every 16 ticks)
};
static_assert(sizeof(LabPl) == 20, "LabPl");
static_assert(sizeof(LabAnm) == 8, "LabAnm");
static_assert(offsetof(LabBox, hold) == 164 && offsetof(LabBox, anim) == 168 && offsetof(LabBox, actList) == 200 &&
              sizeof(LabBox) == 220, "LabBox v3");

static u8 *Ram(LabInst &in, u32 addr) { return in.nds->MainRAM + (addr & in.nds->MainRAMMask); }
// what the ARM9 reads at addr: its DTCM first (SM64DS keeps it at 0x023c0000, over
// the main RAM: the thread stacks are there), else the main RAM
static u8 Mem9(LabInst &in, u32 addr) {
    melonDS::ARMv5 &c = in.nds->ARM9;
    if ((addr & c.DTCMMask) == c.DTCMBase) return c.DTCM[addr & (melonDS::DTCMPhysicalSize - 1)];
    return *Ram(in, addr);
}
static bool LabFind(LabInst &in) {
    if (in.lab && memcmp(Ram(in, in.lab), "COOPLAB1", 8) == 0) return true;
    in.lab = 0;
    const u8 *r = in.nds->MainRAM;
    for (u32 o = 0; o + 8 <= 0x400000; o += 4)
        if (r[o] == 'C' && memcmp(r + o, "COOPLAB1", 8) == 0) {
            in.lab = 0x02000000 + o;
            return true;
        }
    return false;
}
static bool LabRead(LabInst &in, LabBox &b) {
    if (!in.nds || !in.lab) return false;
    memcpy(&b, Ram(in, in.lab), sizeof b);
    return memcmp(b.magic, "COOPLAB1", 8) == 0;
}

// main RAM reads that never fault (0 outside 0x02000000-0x023fffff)
static bool InRam(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
static u32 R32(LabInst &in, u32 a) { u32 v = 0; if (InRam(a) && InRam(a + 3)) memcpy(&v, Ram(in, a), 4); return v; }
static u16 R16(LabInst &in, u32 a) { u16 v = 0; if (InRam(a) && InRam(a + 1)) memcpy(&v, Ram(in, a), 2); return v; }
// the archive table: found by its first name, "ar0" (ids from 0x8000 are files of /ARCHIVE/<name>.narc)
static u32 LabArcTab(LabInst &in) {
    auto ok = [&](u32 t) {
        for (int k = 0; k < 13; k++) {
            u32 e = t + k * 20;
            u16 f = R16(in, e + 8), n = R16(in, e + 10);
            u32 nm = R32(in, e + 12);
            if (f < 0x8000 || n <= f || !InRam(nm)) return false;
        }
        return true;
    };
    if (in.arcTab && ok(in.arcTab)) return in.arcTab;
    in.arcTab = 0;
    const u8 *r = in.nds->MainRAM;
    for (u32 o = 0; o + 4 <= 0x400000; o += 4) {
        if (memcmp(r + o, "ar0", 4) != 0) continue;
        u32 a = 0x02000000 + o;
        for (u32 q = 0; q + 4 <= 0x400000; q += 4)
            if (memcmp(r + q, &a, 4) == 0 && q >= 12 && ok(0x02000000 + q - 12)) return in.arcTab = 0x02000000 + q - 12;
    }
    return 0;
}
static std::string LabArcName(LabInst &in, u32 id, int &idx) {
    idx = -1;
    u32 t = LabArcTab(in);
    for (int k = 0; t && k < 13; k++) {
        u32 e = t + k * 20;
        u16 f = R16(in, e + 8), n = R16(in, e + 10);
        if (id < f || id >= n) continue;
        idx = (int)(id - f);
        std::string nm;
        for (u32 c = R32(in, e + 12); InRam(c) && nm.size() < 8; c++) {
            char ch = (char)Ram(in, c)[0];
            if (!ch) break;
            nm += ch;
        }
        return nm;
    }
    return "";
}
// the animation file of slot s: its ROM file id (0xffff: none) and frame
static void LabAnim(LabInst &in, const LabBox &b, int s, int &fid, double &fr, int &nfr) {
    fid = -1; fr = 0; nfr = 0;
    const LabAnm &m = b.anim[s];
    if (m.bca == 0xffff) return;
    u32 h = m.bca < 196 ? R32(in, b.tabA + m.bca * 4) : m.bca < 736 ? R32(in, b.tabB + (m.bca - 196) * 4) : 0;
    if (!InRam(h)) return;
    fid = R16(in, h);
    if (InRam(m.body)) {
        fr = (s32)R32(in, m.body + 0x58) / 4096.0;
        nfr = (int)(R32(in, m.body + 0x54) & 0x3fffffff);
    }
}
// the level's actors, walking s_actor_list (players 0xbf left out)
static void SymLoadOnce();
static u32 gPartCtl; // g_particle_control (the xMAP's): the scene's dPa_c
static u32 gViewMtxA; // g_view_mtx (the xMAP's): the live view matrix (Matrix4x3, fx32, world >> 3)
// the game's camera: [view 4x3 (fx32, rows), the GPU's projection 4x4 (fx32)], for the 3D World's
// "game camera" view (the same picture as the top screen, to compare the actors' placement)
static void LabCamera(LabInst &in, std::ostringstream &o) {
    SymLoadOnce();
    o << "[";
    for (int k = 0; k < 12; k++) o << (k ? "," : "") << (gViewMtxA ? (s32)R32(in, gViewMtxA + k * 4) : 0);
    const s32 *p = in.nds->GPU.GPU3D.ProjMatrix;
    for (int k = 0; k < 16; k++) o << "," << p[k];
    o << "]";
}
// the live particles: g_particle_control -> dPa_c -> +4 Particle::Manager; its
// active systems (+4 head, each +0 next, +8/+0x10 two particle lists, +0x18 its
// definition), each particle (+0 next) at basePosition (+8) + offset (+0x14),
// fx32 >> 3 of the world. Out: [[definition, x, y, z, rgb555], ...], at most 400.
static void LabParticles(LabInst &in, std::ostringstream &o) {
    SymLoadOnce();
    o << "[";
    u32 dpa = gPartCtl ? R32(in, gPartCtl) : 0, mg = InRam(dpa) ? R32(in, dpa + 4) : 0;
    if (InRam(mg)) {
        u32 defs = R32(in, mg + 0x1c), sys = R32(in, mg + 4);
        int n = 0;
        for (int g = 0; InRam(sys) && g < 64 && n < 400; g++) {
            u32 df = R32(in, sys + 0x18), dd = InRam(df) ? R32(in, df) : 0;
            int di = InRam(df) && df >= defs ? (int)((df - defs) / 0x20) : -1;
            u16 col = InRam(dd) ? R16(in, dd + 0x22) : 0x7fff;
            for (int l = 0; l < 2; l++) {
                u32 e = R32(in, sys + 8 + l * 8);
                for (int k = 0; InRam(e) && k < 256 && n < 400; k++) {
                    s32 x = (s32)(R32(in, e + 8) + R32(in, e + 0x14)), y = (s32)(R32(in, e + 12) + R32(in, e + 0x18)),
                        z = (s32)(R32(in, e + 16) + R32(in, e + 0x1c));
                    if (n++) o << ",";
                    o << "[" << di << "," << x / 512 << "," << y / 512 << "," << z / 512 << "," << col << "]";
                    e = R32(in, e);
                }
            }
            sys = R32(in, sys);
        }
    }
    o << "]";
}
static void LabActors(LabInst &in, const LabBox &b, std::ostringstream &o) {
    u32 node = R32(in, b.actList);
    int n = 0;
    o << "[";
    for (int guard = 0; InRam(node) && guard < 1200 && n < 400; guard++) {
        u32 a = R32(in, node + 8);
        node = R32(in, node + 4);
        if (!InRam(a)) continue;
        u16 id = R16(in, a + 0x0c);
        if (id == 0xbf || Ram(in, a + 0x0f)[0]) continue;
        if (n++) o << ",";
        o << "[" << R32(in, a + 4) << "," << id << "," << (s32)R32(in, a + 0x5c) / 4096 << "," << (s32)R32(in, a + 0x60) / 4096
          << "," << (s32)R32(in, a + 0x64) / 4096 << "," << (s16)R16(in, a + 0x8e) << "," << (s16)R16(in, a + 0xce) << ","
          << R32(in, a + 0x08); // param1 (the model variant)
        // then, only when not the default: angle x, z (s16), mScale x, y, z (fx32)
        s16 ax = (s16)R16(in, a + 0x8c), az = (s16)R16(in, a + 0x90);
        s32 sx = (s32)R32(in, a + 0x80), sy = (s32)R32(in, a + 0x84), sz = (s32)R32(in, a + 0x88);
        bool sc = sx != 4096 || sy != 4096 || sz != 4096;
        if (ax || az || sc) o << "," << ax << "," << az;
        if (sc) o << "," << sx << "," << sy << "," << sz;
        o << "]";
    }
    o << "]";
}

// ---- one console ----
// LAB_LOADER=1: a resident loader simulated (nds-bootstrap in DS mode, B4DS; issues #20 #32): its
// code where retail's ARM7 arena is free, from its card engine's lowest spot (DLDI) to the shared
// page. Filled with a pattern before the game's first instruction; tools/loader_check.py reads it
// back (each word still the pattern: nothing of the game's wrote there)
static constexpr u32 kLoaderLo = 0x023DA400, kLoaderHi = 0x023FF000, kLoaderWord = 0xE12FFF1E; // (bx lr)
static void Lab_LoaderFill(LabInst &in) {
    static const bool on = getenv("LAB_LOADER") && atoi(getenv("LAB_LOADER"));
    if (!on) return;
    for (u32 a = kLoaderLo; a < kLoaderHi; a += 4) memcpy(Ram(in, a), &kLoaderWord, 4);
}
static bool Inst_Boot(LabInst &in) {
    auto b9 = ReadFile(gBios + "/biosnds9.rom"), b7 = ReadFile(gBios + "/biosnds7.rom");
    auto fwd = ReadFile(gBios + "/firmware.bin");
    // LAB_ROM<n> (1-4): console n on its own ROM (another version of the game, its pairing)
    const char *own = getenv(("LAB_ROM" + std::to_string(in.id + 1)).c_str());
    auto rom = ReadFile(own && *own ? std::string(own) : gRom);
    if (b9.size() != ARM9BIOSSize || b7.size() != ARM7BIOSSize || fwd.empty() || rom.empty()) {
        fprintf(stderr, "cooplab: missing BIOS/firmware/ROM\n");
        return false;
    }
    NDSArgs args;
    args.ARM9BIOS = std::make_unique<ARM9BIOSImage>();
    args.ARM7BIOS = std::make_unique<ARM7BIOSImage>();
    memcpy(args.ARM9BIOS->data(), b9.data(), ARM9BIOSSize);
    memcpy(args.ARM7BIOS->data(), b7.data(), ARM7BIOSSize);
    Firmware fw(fwd.data(), (u32)fwd.size());
    { // each console its own MAC (melonDS's instance rule)
        auto &h = fw.GetHeader();
        MacAddress mac = h.MacAddr;
        if (in.id > 0) {
            mac[3] += in.id;
            mac[4] += in.id * 0x44;
            mac[5] += in.id * 0x10;
        }
        mac[0] &= 0xFC;
        h.MacAddr = mac;
        h.UpdateChecksum();
        auto &u = fw.GetEffectiveUserData();
        char16_t name[10];
        std::string nm = "LAB P" + std::to_string(in.id + 1);
        for (size_t k = 0; k < nm.size(); k++) name[k] = nm[k];
        memcpy(u.Nickname, name, nm.size() * 2);
        u.NameLength = (u8)nm.size();
        if (const char *lg = getenv("LAB_LANG")) u.Settings = (u16)((u.Settings & ~7) | (atoi(lg) & 7)); // (0 JP 1 EN 2 FR 3 DE 4 IT 5 ES)
        u.UpdateChecksum();
    }
    args.Firmware = std::move(fw);
    JITArgs jit;
    jit.FastMemory = getenv("LAB_NOFASTMEM") == nullptr; // (NDS::Current is per thread: one console per thread)
    if (getenv("LAB_CACHE") && atoi(getenv("LAB_CACHE"))) args.JIT = std::nullopt; // (the caches' timing: the interpreter only)
    else args.JIT = jit;
    args.Interpolation = AudioInterpolation::None;
    in.nds = new NDS(std::move(args), &in);
    in.nds->GPU.SetRenderer3D(std::make_unique<SoftRenderer>());
    // LAB_3DTHREAD=1: the 3D rasterized on a thread of its own (melonDS's default). Off: on the
    // console's own thread, no hand-over at each frame (it waited on the render thread)
    static const bool k3dThread = getenv("LAB_3DTHREAD") && atoi(getenv("LAB_3DTHREAD"));
    static_cast<SoftRenderer &>(in.nds->GPU.GetRenderer3D()).SetThreaded(k3dThread, in.nds->GPU);
    in.nds->Reset();

    // the save: each console its own copy (run/saves/pN.sav), from the template
    std::vector<u8> sav;
    if (fs::exists(in.savePath)) sav = ReadFile(in.savePath);
    else if (fs::exists(gSaveTpl)) {
        sav = ReadFile(gSaveTpl);
        Lab_WriteSave(&in, sav.data(), (u32)sav.size(), 0, (u32)sav.size());
    }
    NDSCart::NDSCartArgs ca;
    if (!sav.empty()) {
        ca.SRAM = std::make_unique<u8[]>(sav.size());
        memcpy(ca.SRAM.get(), sav.data(), sav.size());
        ca.SRAMLength = (u32)sav.size();
    }
    auto rd = std::make_unique<u8[]>(rom.size());
    memcpy(rd.get(), rom.data(), rom.size());
    auto cart = NDSCart::ParseROM(std::move(rd), (u32)rom.size(), &in, std::move(ca));
    if (!cart) {
        fprintf(stderr, "cooplab: bad ROM\n");
        return false;
    }
    in.nds->SetNDSCart(std::move(cart));
    in.nds->Reset();
    in.nds->SetupDirectBoot("sm64ds.nds");
    Lab_LoaderFill(in);
    in.nds->Start();
    in.lab = 0;
    return true;
}

static s64 NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
static std::atomic<bool> gSkipHidden{true}; // no 3D drawn, no image kept, for a console nobody looks at
static double ThreadCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}
// One emulated frame (a vblank) done: the ARM9's busy time added to the game
// frame under way; a game frame ends where the mailbox's tick moves (its vblank
// count says how many vblanks it took). Lost vblanks the frame's CPU time
// explains (ceil(busy / vblank) - 2) are the CPU's, the rest a wait (the
// lockstep's hold for the others' input, a load's).
static std::atomic<u32> gHwWin{0};
// /api/watch?did=N&f0=&f1=: after every emulated frame, the level object of death id N (its first 0x480
// bytes) appended to run/watch_<console>.bin with the session frame and the vblank count, read by the server
// alone (nothing runs on the DS: its timing stays the same). Record: u32 'WTCH', s32 F, u32 vbl, u32 len, bytes.
static std::atomic<int> gWatchDid{-1};
static std::atomic<int> gWatchF0{0}, gWatchF1{100000};
static std::atomic<u32> gWatchHot{0}, gWatchPly{0}; // + 0x100 bytes there (Mem9: DTCM too), + g_players[4] and their mPos
static FILE *gWatchF[8];
static void WatchFrame(LabInst &in);
// LAB_IOLOG=1: each frame's display registers in run/io_<console>.tsv (a fade, a blank screen, frame
// by frame): frame, DISPCNT, MASTER_BRIGHT, BLDCNT, BLDY (main, sub each), the backdrop colours
static void IoLogFrame(LabInst &in) {
    static const bool on = getenv("LAB_IOLOG") && atoi(getenv("LAB_IOLOG"));
    static FILE *f[8];
    if (!on) return;
    FILE *&o = f[in.id & 7];
    if (!o) o = fopen((gRun + "/io_" + std::to_string(in.id) + ".tsv").c_str(), "w");
    if (!o) return;
    GPU &g = in.nds->GPU;
    u16 bd[2];
    memcpy(&bd[0], &g.Palette[0], 2);     // (the backdrop: BG palette 0, main and sub)
    memcpy(&bd[1], &g.Palette[0x400], 2);
    fprintf(o, "%llu\t%08x\t%08x\t%04x\t%04x\t%04x\t%04x\t%d\t%d\t%04x\t%04x\n", (unsigned long long)in.frames.load(),
            g.GPU2D_A.DispCnt, g.GPU2D_B.DispCnt, g.GPU2D_A.MasterBrightness, g.GPU2D_B.MasterBrightness,
            g.GPU2D_A.BlendCnt, g.GPU2D_B.BlendCnt, g.GPU2D_A.EVY, g.GPU2D_B.EVY, bd[0], bd[1]);
}
static std::atomic<int> gWatchAct{-1}; // act=ID: every live object of that actorID, list order ('WTCA' records)
static std::atomic<u32> gWatchLen{0x480}; // len=: the bytes of each object act= writes (a player is 0x768)
static void WatchFrame(LabInst &in) {
    LabBox b;
    if (!LabRead(in, b) || b.F < gWatchF0 || b.F > gWatchF1) return;
    u32 node = R32(in, b.actList), hit = 0;
    if (gWatchAct >= 0) {
        if (!gWatchF[in.id & 7]) gWatchF[in.id & 7] = fopen((gRun + "/watch_" + std::to_string(in.id) + ".bin").c_str(), "wb");
        FILE *f = gWatchF[in.id & 7];
        if (!f) return;
        for (int guard = 0; InRam(node) && guard < 1200; guard++) {
            u32 a = R32(in, node + 8);
            node = R32(in, node + 4);
            u32 len = gWatchLen;
            if (InRam(a) && InRam(a + len) && R16(in, a + 0x0c) == (u32)gWatchAct && !Ram(in, a + 0x0f)[0]) {
                u32 h[4] = {0x41435457u, (u32)b.F, b.vbl, len};
                fwrite(h, 4, 4, f);
                fwrite(Ram(in, a), 1, len, f);
            }
        }
        return;
    }
    for (int guard = 0; InRam(node) && guard < 1200; guard++) {
        u32 a = R32(in, node + 8);
        node = R32(in, node + 4);
        if (InRam(a) && R16(in, a + 0x0c) != 0xbf && (s16)R16(in, a + 0xce) == gWatchDid && !Ram(in, a + 0x0f)[0]) { hit = a; break; }
    }
    if (!hit || !InRam(hit + 0x480)) return;
    if (!gWatchF[in.id & 7]) gWatchF[in.id & 7] = fopen((gRun + "/watch_" + std::to_string(in.id) + ".bin").c_str(), "wb");
    FILE *f = gWatchF[in.id & 7];
    if (!f) return;
    u32 extra = (gWatchHot ? 0x100 : 0) + (gWatchPly ? 64 : 0);
    u32 h[4] = {0x48435457u, (u32)b.F, b.vbl, 0x480 + extra};
    fwrite(h, 4, 4, f);
    fwrite(Ram(in, hit), 1, 0x480, f);
    if (gWatchHot) { u8 t[0x100]; for (u32 k = 0; k < 0x100; k++) t[k] = Mem9(in, gWatchHot + k); fwrite(t, 1, 0x100, f); }
    if (gWatchPly) {
        u32 t[16];
        for (int k = 0; k < 4; k++) { u32 q = R32(in, gWatchPly + 4 * k); t[4 * k] = q; t[4 * k + 1] = R32(in, q + 0x5c); t[4 * k + 2] = R32(in, q + 0x60); t[4 * k + 3] = R32(in, q + 0x64); }
        fwrite(t, 4, 16, f);
    }
}
static void HwFrame(LabInst &in) {
    NDS &n = *in.nds;
    u64 ts = n.ARM9Timestamp, id = n.LabIdle9;
    if (in.hwTs != 0 && ts >= in.hwTs && id >= in.hwIdle) {
        u64 d = ts - in.hwTs, di = id - in.hwIdle;
        in.hwFBusy += d > di ? d - di : 0;
    }
    in.hwTs = ts;
    in.hwIdle = id;
    if (!in.lab) return;
    LabBox b;
    if (!LabRead(in, b) || b.tick == in.hwTick) return;
    // in a session, a game frame ends where F moves: a loop pass on the same F
    // (a held frame, the link step waiting) is part of the frame under way
    if (b.F > 0 && (b.connected & (b.connected - 1)) && in.hwSes && b.F == in.hwF) { in.hwTick = b.tick; return; } // (F 0 or alone: no session running, every pass is a frame)
    const u64 vbc = 560190ull << n.ARM9ClockShift;
    std::lock_guard<std::mutex> l(in.hwMx);
    u32 nv = b.vbl - in.hwVbl;
    int lv = b.level >= 0 && b.level < 64 ? b.level : 64;
    bool full = gHwWin && in.hw[64].fr >= gHwWin; // (a window of so many game frames: then frozen)
    if (in.hwOn && nv >= 1 && nv < 600 && !full) {
        u64 busy = in.hwFBusy;
        u32 pm = (u32)std::min<u64>(busy * 1000 / (2 * vbc), 999999);
        u32 lost = nv > 2 ? nv - 2 : 0;
        u32 need = (u32)((busy + vbc - 1) / vbc);
        u32 cpu = std::min<u32>(lost, need > 2 ? need - 2 : 0);
        u32 dn = b.holdN >= in.hwHoldN ? b.holdN - in.hwHoldN : b.holdN;
        u32 dm = b.holdMs >= in.hwHoldMs ? b.holdMs - in.hwHoldMs : b.holdMs;
        bool ses = b.F >= 0; // (a session's frame: the game as played; menus, loads and the act screen out)
        for (HwAcc *a : {&in.hw[64], ses ? &in.hw[lv] : nullptr, ses ? &in.hw[65] : nullptr}) {
            if (!a) continue;
            a->fr++;
            a->vb += nv;
            a->busy += busy;
            a->tot += nv * vbc;
            a->worst = std::max(a->worst, pm);
            a->heavy += busy > 2 * vbc;
            a->slow += nv > 2;
            a->lost += lost;
            a->lostCpu += cpu;
            a->holdN += dn;
            a->holdMs += dm;
            a->holdMax = std::max(a->holdMax, dn ? b.holdMax : 0u);
        }
    }
    in.hwOn = true;
    in.hwSes = b.F >= 0;
    in.hwLv = lv;
    in.hwTick = b.tick;
    in.hwF = b.F;
    in.hwVbl = b.vbl;
    in.hwHoldN = b.holdN;
    in.hwHoldMs = b.holdMs;
    in.hwFBusy = 0;
}
// the game's journal lines the panel counts: 20 (fingerprints apart), 100 (a
// COOP_PERF spike), 184 (a hold of 40 ms or more: why bits)
static void HwLine(LabInst &in, const std::string &s) {
    int h, f, t, a, b, c;
    if (sscanf(s.c_str(), "COOP %d %d %d %d %d %d", &h, &f, &t, &a, &b, &c) != 6 || (t != 20 && t != 100 && t != 184)) return;
    std::lock_guard<std::mutex> l(in.hwMx);
    if (!in.hwOn || (gHwWin && in.hw[64].fr >= gHwWin)) return;
    for (HwAcc *x : {&in.hw[64], in.hwSes ? &in.hw[in.hwLv] : nullptr, in.hwSes ? &in.hw[65] : nullptr}) {
        if (!x) continue;
        if (t == 20) x->div++;
        else if (t == 100) x->spikes += b > 2;
        else { x->hold40++; x->holdWhy |= (u32)(b / 1000); }
    }
}
static void HwReset() {
    for (int i = 0; i < 8; i++) {
        std::lock_guard<std::mutex> l(gInst[i].hwMx);
        for (auto &a : gInst[i].hw) a = HwAcc{};
        gInst[i].hwOn = false;
        gInst[i].hwFBusy = 0;
    }
}
static void HwJson(std::ostringstream &o, const HwAcc &a) {
    o << "{\"fr\":" << a.fr << ",\"vb\":" << a.vb << ",\"busy\":" << (a.tot ? (double)a.busy / a.tot : 0) << ",\"worst\":" << a.worst
      << ",\"heavy\":" << a.heavy << ",\"slow\":" << a.slow << ",\"lost\":" << a.lost << ",\"lostCpu\":" << a.lostCpu
      << ",\"holdN\":" << a.holdN << ",\"holdMs\":" << a.holdMs << ",\"holdMax\":" << a.holdMax << ",\"hold40\":" << a.hold40
      << ",\"holdWhy\":" << a.holdWhy << ",\"div\":" << a.div << ",\"spikes\":" << a.spikes << "}";
}
static void LabCmd(LabInst &in, u32 cmd, u32 arg, const s32 pos[3]) {
    if (!LabFind(in)) return;
    in.trCmd = cmd | 0x100; // (the timeline's next sample says a command went in)
    {
        std::lock_guard<std::mutex> l(in.recMx);
        in.rec.push_back({in.frames.load(), 'C', cmd, arg, pos[0], pos[1], pos[2]});
    }
    u8 *b = Ram(in, in.lab);
    memcpy(b + 152, pos, 12);
    u32 ack;
    memcpy(&ack, b + 20, 4);
    memcpy(b + 12, &arg, 4);
    memcpy(b + 8, &cmd, 4);
    ack++;
    memcpy(b + 16, &ack, 4);
}
// one timeline sample (after the emulated frame): a game frame ran, the keys fed changed, a command
static void TrFrame(LabInst &in, u32 keys) {
    LabBox b;
    if (!in.lab || !LabRead(in, b)) return;
    if (b.tick == in.trTick && keys == in.trKeys && !in.trCmd) return;
    TrS t{};
    t.fr = in.frames.load();
    t.vbl = b.vbl; t.tick = b.tick; t.keys = keys; t.cmd = in.trCmd; t.F = b.F;
    t.level = b.level; t.area = b.area; t.phase = b.phase; t.nm = b.nm; t.on = b.pl[0].on; t.conn = b.connected;
    t.hN = (u16)b.holdN; t.hMs = b.holdMs;
    for (int k = 0; k < 4; k++) {
        t.p[k][0] = b.pl[k].x; t.p[k][1] = b.pl[k].y; t.p[k][2] = b.pl[k].z;
        t.aid[k] = b.pl[k].aid;
        t.son |= (u8)((b.pl[k].on ? 1 : 0) << k);
    }
    in.trTick = b.tick; in.trKeys = keys; in.trCmd = 0;
    std::lock_guard<std::mutex> l(in.trMx);
    if (in.tr.size() >= (1u << 18)) in.tr.erase(in.tr.begin(), in.tr.begin() + (1u << 16));
    in.tr.push_back(t);
    in.trN++;
}
static void Inst_Frame(LabInst &in) {
    {
        std::lock_guard<std::mutex> l(in.recMx);
        while (!in.sched.empty() && in.sched.front().at <= in.frames) {
            Sched e = in.sched.front();
            in.sched.pop_front();
            if (e.kind == 'C') {
                s32 pos[3] = {e.x, e.y, e.z};
                in.recMx.unlock();
                LabCmd(in, e.a, e.b, pos);
                in.recMx.lock();
            } else {
                std::lock_guard<std::mutex> sl(in.scLock);
                in.script.push_back({e.a, (int)e.b, e.x, e.y});
            }
        }
    }
    // commands
    std::vector<std::function<void(LabInst &)>> c;
    {
        std::lock_guard<std::mutex> l(in.cmdLock);
        c.swap(in.cmds);
    }
    for (auto &f : c) f(in);
    // input
    u32 keys = in.uiKeys.load();
    int tx = in.touchX.load(), ty = in.touchY.load();
    {
        std::lock_guard<std::mutex> l(in.scLock);
        if (!in.script.empty()) {
            Script &s = in.script.front();
            if (!s.recd) {
                s.recd = true;
                std::lock_guard<std::mutex> rl(in.recMx);
                in.rec.push_back({in.frames.load(), 'P', s.keys, (u32)s.frames, s.tx, s.ty, 0});
            }
            if (s.keys & (1u << 31)) {
                s.keys &= ~(1u << 31);
                ResetOne(in.id); // (at the next frame's start: the same frame every run)
            }
            keys |= s.keys;
            if (s.tx >= 0) {
                tx = s.tx;
                ty = s.ty;
            }
            if (--s.frames <= 0) in.script.pop_front();
        }
    }
    in.nds->SetKeyMask(~keys & 0xFFF);
    if (tx >= 0 && ty >= 0) in.nds->TouchScreen((u16)tx, (u16)ty);
    else in.nds->ReleaseScreen();

    // The 3D of frame N is rasterized during RunFrame N-1 (line 215). A console
    // shown every other frame (div 2) rasterizes on every other frame and shows
    // only the frames after one: the same pictures, half the 3D work.
    s64 nowMs = NowMs();
    bool watched = !gSkipHidden || nowMs < in.watchUntil;
    bool full = !gSkipHidden || nowMs < in.fullUntil;
    bool fresh = in.drew3d || full; // (this frame's 3D is this frame's)
    bool draw = watched && (full || !in.drew3d);
    in.skipping = !watched;
    static_cast<SoftRenderer &>(in.nds->GPU.GetRenderer3D()).LabSkip = !draw;
    // 2D, the costlier half: composed only for a frame that goes out (fresh, below), else nobody sees it
    static_cast<GPU2D::SoftRenderer &>(in.nds->GPU.GetRenderer2D()).LabSkip = !(watched && fresh);
    in.drew3d = draw;
    auto t0 = Clock::now();
    double c0 = ThreadCpuMs();
    in.nds->RunFrame();
    {
        s16 ab[2 * 1024];
        int an;
        std::lock_guard<std::mutex> al(in.auMx);
        while ((an = in.nds->SPU.ReadOutput(ab, 1024)) > 0)
            if (in.auOn) in.au.insert(in.au.end(), ab, ab + 2 * an);
        if (in.auOn) in.auEnd.push_back((u32)(in.au.size() / 2));
    }
    HwFrame(in);
    TrFrame(in, keys);
    IoLogFrame(in);
    if (gWatchDid >= 0 || gWatchAct >= 0) WatchFrame(in);
    in.cpuMs = in.cpuMs * 0.95 + 0.05 * (ThreadCpuMs() - c0);
    in.frameMs = in.frameMs * 0.95 + 0.05 * std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    in.frames++;
    if (!watched || !fresh) {
        if ((in.frames & 63) == 1) LabFind(in);
        return;
    }

    {
        std::lock_guard<std::mutex> l(in.fbLock);
        int fb = in.nds->GPU.FrontBuffer;
        memcpy(in.fb.data(), in.nds->GPU.Framebuffer[fb][0].get(), 256 * 192 * 4);
        memcpy(in.fb.data() + 256 * 192, in.nds->GPU.Framebuffer[fb][1].get(), 256 * 192 * 4);
        const u32 *sp = in.fb.data();
        u16 *d = in.fb565.data();
        u64 h = 1469598103934665603ull;
        for (int k = 0; k < 256 * 384; k++) {
            u32 v = sp[k];
            u16 q = (u16)(((v >> 19) & 31) << 11 | ((v >> 10) & 63) << 5 | ((v >> 3) & 31));
            d[k] = q;
            h = (h ^ q) * 1099511628211ull;
        }
        if (h != in.fbHash) { in.fbHash = h; in.fbSeq++; } // (an image like the last one is not sent again)
    }
    in.fbCv.notify_all();
    gFrameCv.notify_all();
    if ((in.frames & 63) == 1 || !in.lab) {
        if ((in.frames & 63) == 1) LabFind(in);
    }
}

static std::string J(const std::string &s);
// ---- symbols: the ROM's link map (mwldarm .xMAP), when there is one ----
// Its addresses are the final ones for arm9 and the overlays; overlays share
// address ranges, so a candidate counts only if its overlay's first bytes are
// the ones in RAM now (build/build/arm9_ovNNN.bin).
struct Sym { u32 a, n; int ov; std::string name; };
static std::vector<Sym> gSyms;
static std::vector<std::pair<u32, std::vector<u8>>> gOvHead(256); // start, first 32 bytes
static std::string gMapPath;
static std::once_flag gSymOnce;
static void SymLoad() {
    std::string map = gMapPath;
    if (map.empty()) {
        fs::path r = fs::path(gRom).parent_path();
        for (auto c : {r / "final_link.o.xMAP", r / "build" / "final_link.o.xMAP"})
            if (fs::exists(c)) { map = c.string(); break; }
    }
    if (map.empty() || !fs::exists(map)) return;
    std::ifstream f(map);
    std::string line;
    int ov = -1;
    while (std::getline(f, line)) {
        // a label: "#>ADDR name" (pinned by the lcf) or "  ADDR SIZE .bss name\t(obj)" (published by its unit)
        bool pin = line.rfind("#>", 0) == 0, bss = line.size() > 28 && line.compare(0, 2, "  ") == 0 && line.compare(20, 5, ".bss ") == 0;
        if ((pin && line.find(" g_particle_control ") != std::string::npos) || (bss && line.find(" g_particle_control\t") != std::string::npos))
            gPartCtl = (u32)strtoul(line.c_str() + 2, nullptr, 16);
        if ((pin && line.find(" g_view_mtx ") != std::string::npos) || (bss && line.find(" g_view_mtx\t") != std::string::npos))
            gViewMtxA = (u32)strtoul(line.c_str() + 2, nullptr, 16);
        if (line.rfind("#>", 0) == 0) {
            auto k = line.find("_TEXT_START");
            if (k != std::string::npos && line.find("OV") != std::string::npos) {
                size_t o = line.find("OV");
                ov = atoi(line.c_str() + o + 2);
                u32 a = (u32)strtoul(line.c_str() + 2, nullptr, 16);
                if (ov >= 0 && ov < 256) gOvHead[ov].first = a;
            }
            continue;
        }
        if (line.size() < 30 || line[0] != ' ' || line[1] != ' ' || !isxdigit((unsigned char)line[2])) continue;
        if (line.compare(20, 6, ".text ") != 0) continue;
        u32 a = (u32)strtoul(line.c_str() + 2, nullptr, 16), n = (u32)strtoul(line.c_str() + 11, nullptr, 16);
        if (n == 0) continue;
        std::string nm = line.substr(28);
        auto tab = nm.find('\t');
        std::string obj = tab != std::string::npos ? nm.substr(tab + 1) : "";
        while (!obj.empty() && (obj.back() == '\r' || obj.back() == '\n')) obj.pop_back();
        nm = nm.substr(0, tab);
        while (!nm.empty() && nm[0] == ' ') nm.erase(0, 1);
        gSyms.push_back({a, n, a >= 0x02000000 && ov >= 0 && a >= gOvHead[ov].first && gOvHead[ov].first ? ov : -1, nm + " " + obj});
    }
    fs::path bin = fs::path(map).parent_path() / "build";
    for (int k = 0; k < 256; k++) {
        if (!gOvHead[k].first) continue;
        char b[32];
        snprintf(b, sizeof b, "arm9_ov%03d.bin", k);
        auto v = ReadFile((bin / b).string());
        if (v.size() >= 32) gOvHead[k].second.assign(v.begin(), v.begin() + 32);
    }
    std::sort(gSyms.begin(), gSyms.end(), [](const Sym &x, const Sym &y) { return x.a < y.a; });
    fprintf(stderr, "cooplab: %zu symbols from %s\n", gSyms.size(), map.c_str());
}
static void SymLoadOnce() { std::call_once(gSymOnce, SymLoad); }
static std::string SymAt(LabInst &in, u32 pc) {
    std::call_once(gSymOnce, SymLoad);
    for (const Sym &s : gSyms) {
        if (pc < s.a || pc >= s.a + s.n) continue;
        if (s.ov >= 0) {
            auto &h = gOvHead[s.ov];
            if (h.second.size() == 32 && memcmp(Ram(in, h.first), h.second.data(), 32) != 0) continue; // (another overlay there)
        }
        char b[24];
        snprintf(b, sizeof b, "+0x%x", pc - s.a);
        return s.name + b;
    }
    return "";
}
static std::string Hex(u32 v) { char b[12]; snprintf(b, sizeof b, "0x%08x", v); return b; }

// ---- the game's health: an ARM9 exception, or the mailbox's tick stopped ----
static void Inst_Health(LabInst &in) {
    if (!in.lab) return;
    ARMv5 &c = in.nds->ARM9;
    u32 mode = c.CPSR & 0x1f;
    u32 tick;
    memcpy(&tick, Ram(in, in.lab + offsetof(LabBox, tick)), 4);
    u64 f = in.frames;
    if (tick != in.hTick) {
        if (in.hStalled) Lab_Event(&in, "game running again (tick " + std::to_string(tick) + ")");
        in.hTick = tick; in.hFrame = f; in.hStalled = false;
        return;
    }
    bool exc = mode == 0x17 || mode == 0x1b; // abort, undefined
    // a stall counts once the game has run a while (the title and its intro do not tick), after 10 s
    if (in.hStalled || (!exc && (tick < 120 || f - in.hFrame < 600))) return;
    in.hStalled = true;
    u32 pc = c.R[15], lr = c.R[14];
    u32 epc = exc ? (mode == 0x17 ? c.R_ABT[1] : c.R_UND[1]) : 0;
    std::ostringstream o;
    o << (exc ? (mode == 0x17 ? "CRASH data/prefetch abort" : "CRASH undefined instruction") : "STALL game stopped (no mailbox tick for 10 s)")
      << " pc " << Hex(pc) << " " << SymAt(in, pc) << " lr " << Hex(lr) << " " << SymAt(in, lr);
    if (exc) o << " | faulting lr_" << (mode == 0x17 ? "abt " : "und ") << Hex(epc) << " " << SymAt(in, epc - 8) ;
    o << " | r0-r3 " << Hex(c.R[0]) << " " << Hex(c.R[1]) << " " << Hex(c.R[2]) << " " << Hex(c.R[3]) << " sp " << Hex(c.R[13])
      << " cpsr " << Hex(c.CPSR) << " frame " << f;
    { // the calls under it: the code addresses on the stack, from sp up (a guess: a stale one shows too)
        u32 sp = c.R[13], m = 0;
        std::string last;
        o << " | stack";
        for (u32 k = 0; k < 512 && m < 12; k++) {
            u32 v = 0;
            for (int b = 0; b < 4; b++) v |= (u32)Mem9(in, sp + k * 4 + b) << (8 * b);
            if (v < 0x02000000 || v >= 0x02400000) continue;
            std::string nm = SymAt(in, v & ~1u);
            if (nm.empty() || nm == last) continue;
            last = nm;
            o << " " << Hex(v) << " " << nm << " ;";
            m++;
        }
    }
    // a capture to look at later: run/crash/pN_<frame>.mst
    std::string fn = gRun + "/crash/p" + std::to_string(in.id + 1) + "_" + std::to_string(f) + ".mst";
    {
        fs::create_directories(gRun + "/crash");
        Savestate st(32 << 20);
        if (in.nds->DoSavestate(&st) && !st.Error) {
            st.Finish();
            if (FILE *ff = fopen(fn.c_str(), "wb")) { fwrite(st.Buffer(), 1, st.Length(), ff); fclose(ff); o << " | state " << fn; }
        }
    }
    Lab_Event(&in, o.str());
    std::lock_guard<std::mutex> cl(in.crashMx);
    in.crash = "{\"kind\":" + J(exc ? "crash" : "stall") + ",\"frame\":" + std::to_string(f) + ",\"pc\":" + J(Hex(pc)) +
               ",\"sym\":" + J(SymAt(in, exc ? epc - 8 : pc)) + ",\"text\":" + J(o.str()) + "}";
}

// ---- the shared clock: no console runs more than kSlack frames ahead of
// another (a starved CPU slows them all down together instead of tearing the
// wifi link); one stuck for 400 ms is left out until it moves again ----
static std::mutex gStepMx;
static std::condition_variable gStepCv;
static std::atomic<bool> gLockstep{true};
static const u64 kSlack = 2;
static void StepRebase() {
    for (int i = 0; i < gN; i++) { gInst[i].stepBase = gInst[i].frames.load(); gInst[i].stepOut = false; }
}
static void StepWait(LabInst &in) {
    if (!gLockstep || gN < 2) return;
    auto t0 = Clock::now();
    bool waited = false;
    for (;;) {
        u64 me = in.frames - in.stepBase, mn = ~0ull;
        int who = -1;
        for (int k = 0; k < gN; k++) {
            LabInst &o = gInst[k];
            if (&o == &in || !o.alive || o.stepOut) continue;
            u64 v = o.frames - o.stepBase;
            if (v < mn) { mn = v; who = k; }
        }
        if (who < 0 || me <= mn + kSlack || in.stop || gPaused) break;
        waited = true;
        std::unique_lock<std::mutex> l(gStepMx);
        gStepCv.wait_for(l, std::chrono::milliseconds(10));
        if (Clock::now() - t0 > std::chrono::milliseconds(400)) {
            LabInst &o = gInst[who];
            if (!o.stepOut) {
                o.stepOut = true;
                Lab_Event(&o, "clock: left out of the shared clock (no frame for 400 ms; P" + std::to_string(in.id + 1) + " was waiting)");
            }
        }
    }
    if (waited) {
        double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        in.stepWaitN++;
        in.stepWaitMs = in.stepWaitMs * 0.9 + ms * 0.1;
    }
}

static void Inst_Thread(LabInst *inp) {
    LabInst &in = *inp;
    tInst = &in;
    auto tl = Clock::now(), next = Clock::now();
    u64 fl = 0;
    while (!in.stop) {
        if (gPaused) {
            in.parked = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            next = Clock::now();
            continue;
        }
        in.parked = false;
        StepWait(in);
        if (gPaused || in.stop) continue;
        if (in.stepOut) { // moving again: back in, level with the slowest of the others
            u64 mn = ~0ull;
            for (int k = 0; k < gN; k++)
                if (k != in.id && gInst[k].alive && !gInst[k].stepOut) mn = std::min<u64>(mn, gInst[k].frames - gInst[k].stepBase);
            in.stepBase = in.frames.load() - (mn == ~0ull ? 0 : mn);
            in.stepOut = false;
            Lab_Event(&in, "clock: back in the shared clock");
        }
        Inst_Frame(in);
        gStepCv.notify_all();
        if ((in.frames & 15) == 0) Inst_Health(in);
        // its own clock at the DS rate; more than 3 frames late (a load, the
        // host busy) it starts over from now instead of racing to catch up
        double sp = gSpeed.load();
        if (sp > 0) {
            next += std::chrono::microseconds((s64)(kFrameUs / sp));
            auto now = Clock::now();
            if (next > now) {
                in.waitMs = in.waitMs * 0.95 + 0.05 * std::chrono::duration<double, std::milli>(next - now).count();
                std::this_thread::sleep_until(next);
            } else {
                in.waitMs *= 0.95;
                if (now - next > std::chrono::microseconds((s64)(3 * kFrameUs))) { next = now; in.lateN++; }
            }
        } else
            next = Clock::now();
        auto now = Clock::now();
        double dt = std::chrono::duration<double>(now - tl).count();
        if (dt >= 0.5) {
            in.fps = (double)(in.frames - fl) / dt;
            fl = in.frames;
            tl = now;
        }
    }
    in.alive = false;
    in.parked = true;
    gStepCv.notify_all();
}

static std::mutex gNdsMx; // (held while the consoles are deleted, and by the telemetry that reads them)
static void StopAll() {
    std::lock_guard<std::mutex> nl(gNdsMx);
    gRunning = false;
    for (int i = 0; i < 8; i++) gInst[i].stop = true;
    for (int i = 0; i < 8; i++)
        if (gInst[i].th.joinable()) gInst[i].th.join(); // (all of them first: one still running reads the others' wifi clocks)
    for (int i = 0; i < 8; i++) {
        if (gInst[i].nds) {
            gInst[i].nds->Stop();
            delete gInst[i].nds;
            gInst[i].nds = nullptr;
        }
        if (gInst[i].logf) {
            fclose(gInst[i].logf);
            gInst[i].logf = nullptr;
        }
    }
    gRunning = false;
}

static bool BootAll(int n) {
    StopAll();
    HwReset();
    gN = n < 1 ? 1 : n > 8 ? 8 : n;
    fs::create_directories(gRun + "/saves");
    fs::create_directories(gRun + "/logs");
    fs::create_directories(gRun + "/states");
    {
        std::lock_guard<std::mutex> l(gAllLog);
        if (gAllLogF) fclose(gAllLogF);
        gAllLogF = fopen((gRun + "/logs/all.log").c_str(), "w");
    }
    {
        std::lock_guard<std::mutex> l(gLabLogMx);
        if (!gLabLogF) gLabLogF = fopen((gRun + "/logs/lab.log").c_str(), "a");
    }
    gT0 = gStart = Clock::now();
    gClockFrames = 0;
    for (int i = 0; i < gN; i++) {
        LabInst &in = gInst[i];
        in.id = i;
        in.stop = false;
        in.frames = 0;
        in.sysBase = 0;
        in.fbSeq = 0;
        in.script.clear();
        {
            std::lock_guard<std::mutex> rl(in.recMx);
            in.rec.clear();
        }
        in.uiKeys = 0;
        in.touchX = in.touchY = -1;
        {
            std::lock_guard<std::mutex> l(in.logLock);
            in.log.clear();
            in.logN = 0;
        }
        in.savePath = gRun + "/saves/p" + std::to_string(i + 1) + ".sav";
        in.logf = fopen((gRun + "/logs/p" + std::to_string(i + 1) + ".log").c_str(), "w");
        tInst = &in;
        if (!Inst_Boot(in)) {
            tInst = nullptr;
            StopAll();
            return false;
        }
        tInst = nullptr;
    }
    gT0 = Clock::now();
    StepRebase();
    Lab_Event(nullptr, "boot " + std::to_string(gN) + " console(s), " + gRom);
    for (int i = 0; i < gN; i++) {
        {
            std::lock_guard<std::mutex> cl(gInst[i].crashMx);
            gInst[i].crash.clear();
        }
        gInst[i].hStalled = false;
        gInst[i].hTick = 0;
        gInst[i].hFrame = 0;
        gInst[i].lateN = gInst[i].stepWaitN = 0;
        gInst[i].lastLine.clear();
        gInst[i].lastRep = 0;
        gInst[i].alive = true;
        gInst[i].th = std::thread(Inst_Thread, &gInst[i]);
        if (getenv("LAB_PIN") && atoi(getenv("LAB_PIN"))) { // one core each (the last ones: the desktop keeps core 0)
            cpu_set_t cs;
            CPU_ZERO(&cs);
            int nc = (int)std::thread::hardware_concurrency();
            CPU_SET((nc - 1 - i * 2 + nc) % nc, &cs);
            pthread_setaffinity_np(gInst[i].th.native_handle(), sizeof cs, &cs);
        }
    }
    gRunning = true;
    return true;
}

// one console started again from the cartridge (the others play on): a guest stuck
// at "Loading game data", a crash. Done in its own thread between two frames, the
// NDS kept (readers of its RAM, the telemetry, never see it go); its save stays.
static bool ResetOne(int i) {
    if (!gRunning || i < 0 || i >= gN || !gInst[i].nds) return false;
    LabInst &in = gInst[i];
    std::lock_guard<std::mutex> l(in.cmdLock);
    in.cmds.push_back([](LabInst &in) {
        u64 before = in.nds->LabSysT() + in.sysBase;
        in.nds->Reset();
        Lab_MpFlush(in.id); // (what the radio held for it came before the power cycle: a DS off and on hears none of it)
        in.sysBase = before - in.nds->LabSysT();
        in.nds->SetupDirectBoot("sm64ds.nds");
        Lab_LoaderFill(in);
        in.lab = 0;
        {
            std::lock_guard<std::mutex> sl(in.scLock);
            in.script.clear();
        }
        {
            std::lock_guard<std::mutex> cl(in.crashMx);
            in.crash.clear();
        }
        in.hStalled = false;
        in.hTick = 0;
        in.hFrame = in.frames;
        Lab_Event(&in, "console reset");
    });
    return true;
}

// ---- savestates: every console at once ----
static std::vector<std::vector<u8>> gStates[10];
static std::vector<u64> gStBase[10]; // (each console's sysBase with its state: emulated times between consoles as saved)
static bool StateAll(int slot, bool save) {
    if (!gRunning) return false;
    bool was = gPaused;
    gPaused = true;
    // every console parked between two frames (a state read during RunFrame breaks it)
    bool parked = false;
    for (int w = 0; w < 30000; w++) { // (paused: the radio waits give up at once, Lab_Paused; 30 s at most)
        bool all = true;
        for (int i = 0; i < gN; i++) if (gInst[i].alive && !gInst[i].parked) all = false;
        if (all) { parked = true; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    bool ok = parked; // (a state read or written during a frame breaks it: none then)
    if (!parked) {
        Lab_Event(nullptr, std::string("state ") + (save ? "save" : "load") + " slot " + std::to_string(slot) + " FAILED: a console still in its frame after 30 s");
        gPaused = was;
        return false;
    }
    if (save) {
        gStates[slot].assign(gN, {});
        for (int i = 0; i < gN; i++) {
            Savestate st(32 << 20);
            if (!gInst[i].nds->DoSavestate(&st) || st.Error) ok = false;
            st.Finish();
            gStates[slot][i].assign((u8 *)st.Buffer(), (u8 *)st.Buffer() + st.Length());
            std::string fn = gRun + "/states/s" + std::to_string(slot) + "_p" + std::to_string(i + 1) + ".mst";
            if (FILE *f = fopen(fn.c_str(), "wb")) {
                fwrite(gStates[slot][i].data(), 1, gStates[slot][i].size(), f);
                fclose(f);
            }
        }
        gStBase[slot].assign(gN, 0);
        for (int i = 0; i < gN; i++) gStBase[slot][i] = gInst[i].sysBase;
        if (FILE *f = fopen((gRun + "/states/s" + std::to_string(slot) + "_base.txt").c_str(), "w")) {
            for (int i = 0; i < gN; i++) fprintf(f, "%llu\n", (unsigned long long)gStBase[slot][i]);
            fclose(f);
        }
    } else {
        if ((int)gStates[slot].size() != gN) { // (from disk: a capture of an earlier run)
            gStates[slot].assign(gN, {});
            for (int i = 0; i < gN; i++)
                gStates[slot][i] = ReadFile(gRun + "/states/s" + std::to_string(slot) + "_p" + std::to_string(i + 1) + ".mst");
            for (auto &v : gStates[slot])
                if (v.empty()) { gStates[slot].clear(); break; }
            gStBase[slot].assign(gN, 0);
            if (FILE *f = fopen((gRun + "/states/s" + std::to_string(slot) + "_base.txt").c_str(), "r")) {
                for (int i = 0; i < gN; i++) {
                    unsigned long long b = 0;
                    if (fscanf(f, "%llu", &b) == 1) gStBase[slot][i] = b;
                }
                fclose(f);
            }
        }
    }
    if (!save && (int)gStates[slot].size() == gN) {
        for (int i = 0; i < gN; i++) {
            auto &v = gStates[slot][i];
            Savestate st(v.data(), (u32)v.size(), false);
            if (!gInst[i].nds->DoSavestate(&st) || st.Error) ok = false;
            gInst[i].nds->ARM9.LabCacheReset(); // (the cache tags are no savestate's: each load from the same empty caches)
            if ((int)gStBase[slot].size() == gN) gInst[i].sysBase = gStBase[slot][i];
        }
        Lab_MpFlush(); // (after the loads: each radio's power-on time is then the loaded one)
    } else if (!save)
        ok = false;
    StepRebase();
    for (int i = 0; i < gN; i++) {
        gInst[i].hStalled = false;
        gInst[i].hFrame = gInst[i].frames;
        std::lock_guard<std::mutex> cl(gInst[i].crashMx);
        gInst[i].crash.clear();
    }
    Lab_Event(nullptr, std::string(save ? "state saved" : "state loaded") + " slot " + std::to_string(slot) + (ok ? "" : " FAILED"));
    for (int i = 0; i < gN; i++) Lab_Event(&gInst[i], std::string(save ? "state saved" : "state loaded") + " slot " + std::to_string(slot));
    gPaused = was;
    return ok;
}

// ---- images ----
static void PngWrite(png_structp p, png_bytep d, png_size_t n) {
    ((std::string *)png_get_io_ptr(p))->append((const char *)d, n);
}
static std::string Png(const u32 *px, int w, int h) {
    std::string out;
    png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    png_infop info = png_create_info_struct(p);
    png_set_write_fn(p, &out, PngWrite, nullptr);
    png_set_IHDR(p, info, w, h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);
    png_write_info(p, info);
    std::vector<u8> row(w * 3);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            u32 v = px[y * w + x];
            row[x * 3] = (v >> 16) & 0xff;
            row[x * 3 + 1] = (v >> 8) & 0xff;
            row[x * 3 + 2] = v & 0xff;
        }
        png_write_row(p, row.data());
    }
    png_write_end(p, nullptr);
    png_destroy_write_struct(&p, &info);
    return out;
}

// ---- keys ----
static u32 KeyBit(const std::string &k) {
    static const char *names[] = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"};
    std::string u = k;
    for (auto &c : u) c = (char)toupper(c);
    for (int i = 0; i < 12; i++)
        if (u == names[i]) return 1u << i;
    if (u == "OFF") return 1u << 31; // (the console powered off and on there, in emulated time: a player leaving)
    return 0;
}
static u32 KeyMask(const std::string &list) {
    u32 m = 0;
    std::stringstream ss(list);
    std::string k;
    while (std::getline(ss, k, ',')) m |= KeyBit(k);
    return m;
}

static LabInst *Pick(const httplib::Request &r) {
    int i = r.has_param("i") ? atoi(r.get_param_value("i").c_str()) : 0;
    if (i < 0 || i >= gN || !gRunning || !gInst[i].nds) return nullptr;
    return &gInst[i];
}
static std::string J(const std::string &s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += (char)c;
        else if (c < 0x20) {
            char b[8];
            snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else
            o += (char)c;
    }
    return o + "\"";
}

// the process's CPU (% of one core), measured every 0.5 s
static double gCpuPct = 0;
static void CpuSample() {
    static double lastWall = 0, lastCpu = 0;
    timespec w, c;
    clock_gettime(CLOCK_MONOTONIC, &w);
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &c);
    double wall = w.tv_sec + w.tv_nsec / 1e9, cpu = c.tv_sec + c.tv_nsec / 1e9;
    if (wall - lastWall < 0.5) return;
    if (lastWall > 0) gCpuPct = 100.0 * (cpu - lastCpu) / (wall - lastWall);
    lastWall = wall; lastCpu = cpu;
}
static std::string TelemetryBuild(bool acts);
// built once per 30 ms and shared by every page (and with or without the actors)
static std::string Telemetry(bool acts = true) {
    static std::mutex mx;
    static std::string cache[2];
    static Clock::time_point at[2];
    std::lock_guard<std::mutex> l(mx);
    auto now = Clock::now();
    if (now - at[acts] > std::chrono::milliseconds(30) || cache[acts].empty()) {
        CpuSample();
        cache[acts] = TelemetryBuild(acts);
        at[acts] = now;
    }
    return cache[acts];
}
static std::string TelemetryBuild(bool acts) {
    std::lock_guard<std::mutex> nl(gNdsMx);
    std::ostringstream o;
    o << "{\"cpu\":" << (int)gCpuPct << ",\"cores\":" << std::thread::hardware_concurrency()
      << ",\"skipHidden\":" << (gSkipHidden ? "true" : "false") << ",\"hw\":" << (Lab_Hw() ? "true" : "false") << ",\"hwCap\":" << Lab_HwCapHits() << ",\"loss\":" << Lab_LossPpm() << ",\"lost\":" << Lab_Lost() << ",\"mpN\":" << Lab_ReplyN() << ",\"mpMiss\":" << Lab_ReplyMiss() << ",\"running\":" << (gRunning ? "true" : "false") << ",\"paused\":" << (gPaused ? "true" : "false")
      << ",\"speed\":" << gSpeed.load() << ",\"lockstep\":" << (gLockstep ? "true" : "false") << ",\"n\":" << gN << ",\"ws\":" << gWsPort << ",\"rom\":" << J(gRom) << ",\"inst\":[";
    for (int i = 0; i < gN && gRunning; i++) {
        LabInst &in = gInst[i];
        LabBox b{};
        bool ok = LabRead(in, b);
        if (i) o << ",";
        o << "{\"i\":" << i << ",\"frames\":" << in.frames.load() << ",\"fps\":" << in.fps << ",\"frameMs\":" << in.frameMs
          << ",\"waitMs\":" << in.waitMs << ",\"cpuMs\":" << in.cpuMs << ",\"drawn\":" << (in.skipping ? 0 : 1) << ",\"late\":" << in.lateN << ",\"stepWaitN\":" << in.stepWaitN
          << ",\"stepWaitMs\":" << in.stepWaitMs << ",\"stepOut\":" << (in.stepOut ? 1 : 0) << ",\"lab\":" << (ok ? "true" : "false");
        {
            std::lock_guard<std::mutex> hl(in.hwMx);
            if (in.nds) o << ",\"rxMp\":" << in.nds->Wifi.LabRxN << ",\"rxLate\":" << in.nds->Wifi.LabLateN << ",\"rxLateBig\":" << in.nds->Wifi.LabLateBigN << ",\"rxLateUs\":" << in.nds->Wifi.LabLateUs;
            o << ",\"ds\":{\"lv\":" << in.hwLv << ",\"all\":";
            HwJson(o, in.hw[64]);
            o << ",\"ses\":";
            HwJson(o, in.hw[65]);
            o << ",\"cur\":";
            HwJson(o, in.hw[in.hwLv]);
            o << "}";
        }
        {
            std::lock_guard<std::mutex> cl(in.crashMx);
            if (!in.crash.empty()) o << ",\"crash\":" << in.crash;
        }
        if (ok) {
            o << ",\"level\":" << (int)b.level << ",\"area\":" << (int)b.area << ",\"aid\":" << (int)b.aid
              << ",\"phase\":" << (int)b.phase << ",\"nm\":" << (int)b.nm << ",\"host\":" << (int)b.isHost
              << ",\"connected\":" << (int)b.connected << ",\"star\":" << (int)b.star << ",\"F\":" << b.F
              << ",\"hash\":" << b.hash << ",\"vbl\":" << b.vbl << ",\"tick\":" << b.tick
              << ",\"holdN\":" << b.holdN << ",\"holdMs\":" << b.holdMs << ",\"holdMax\":" << b.holdMax
              << ",\"stFps\":" << b.stFps << ",\"stPing\":" << b.stPing << ",\"stLate\":" << b.stLate
              << ",\"stLost\":" << b.stLost << ",\"rxN\":" << b.rxN << ",\"pl\":[";
            for (int s = 0; s < 4; s++) {
                const LabPl &p = b.pl[s];
                if (s) o << ",";
                o << "{\"on\":" << (int)p.on << ",\"x\":" << p.x / 4096.0 << ",\"y\":" << p.y / 4096.0 << ",\"z\":"
                  << p.z / 4096.0 << ",\"ry\":" << p.ry << ",\"ch\":" << (int)p.ch << ",\"form\":" << (int)p.form
                  << ",\"aid\":" << (int)p.aid << ",\"ses\":" << (int)p.inSes;
                if (b.ver >= 3) {
                    int fid, nfr;
                    double fr;
                    LabAnim(in, b, s, fid, fr, nfr);
                    if (fid >= 0) {
                        o << ",\"bca\":" << fid << ",\"fr\":" << fr << ",\"nfr\":" << nfr / 4096.0 << ",\"bm\":" << b.anim[s].bm;
                        int ai = -1; // (an id under 0x8000: a FAT file id, bca itself)
                        std::string an = fid >= 0x8000 ? LabArcName(in, (u32)fid, ai) : "";
                        if (ai >= 0) o << ",\"bcaPath\":" << J("/ARCHIVE/" + an + ".narc") << ",\"bcaIdx\":" << ai;
                    }
                }
                o << "}";
            }
            o << "]";
            if (b.ver >= 3) {
                o << ",\"hold\":" << (int)b.hold << ",\"heapMax\":" << b.heapMax << ",\"heapLeft\":" << b.heapLeft;
                if (acts) {
                    o << ",\"act\":";
                    LabActors(in, b, o);
                    o << ",\"pt\":";
                    LabParticles(in, o);
                    o << ",\"cam\":";
                    LabCamera(in, o);
                }
            }
        }
        o << "}";
    }
    o << "]}";
    return o.str();
}

// ---- the page's live link (WebSocket, port+1) ----
// in (text): "sub <mask> <div0> <div1> <div2> <div3>" the screens wanted, each
//   every div frames; "in <i> <keys>"; "tc <i> <x> <y>" (x -1: released)
// out: binary [1, i, 0, 0, seq u32] + RGB565 256x384; text: the state (JSON), 30/s
//   "opt acts <0|1>" the actors in the state (the 3D view), "opt tele <ms>" its period
static void WsSession(ws::Conn &c) {
    Lab_Event(nullptr, "page connected (live link)");
    std::atomic<u32> mask{0};
    std::atomic<int> div[8] = {1, 2, 2, 2, 2, 2, 2, 2};
    std::atomic<bool> live{true};
    std::atomic<bool> acts{true};
    std::atomic<int> teleMs{33};
    std::thread rd([&] {
        std::string m;
        while (c.Recv(m)) {
            std::istringstream ss(m);
            std::string op;
            ss >> op;
            if (op == "opt") {
                std::string k;
                int v = 0;
                ss >> k >> v;
                if (k == "acts") acts = v != 0;
                else if (k == "tele") teleMs = v < 15 ? 15 : v > 2000 ? 2000 : v;
            } else if (op == "sub") {
                u32 k;
                ss >> k;
                mask = k;
                for (int i = 0; i < 8; i++) { int d = 1; if (ss >> d) div[i] = d < 1 ? 1 : d; }
            } else if (op == "hold" || op == "unhold") {
                // live drag: "hold <i> <x> <y> <z>" (game units) pins the player each frame
                int i;
                double x = 0, y = 0, z = 0;
                ss >> i >> x >> y >> z;
                if (i < 0 || i >= gN || !gRunning) continue;
                s32 pos[3] = {(s32)lround(x * 4096), (s32)lround(y * 4096), (s32)lround(z * 4096)};
                u8 on = op == "hold";
                LabInst &in = gInst[i];
                {
                    static bool held[8];
                    char b[96];
                    snprintf(b, sizeof b, "%s %.0f %.0f %.0f", on ? "hold (drag) at" : "unhold", x, y, z);
                    if (!on || !held[i]) Lab_Event(&in, on ? b : "unhold (drag released)");
                    held[i] = on;
                }
                std::lock_guard<std::mutex> l(in.cmdLock);
                in.cmds.push_back([pos, on](LabInst &in) {
                    if (!LabFind(in)) return;
                    u8 *b = Ram(in, in.lab);
                    if (b[165] != 3) return; // (a ROM before v3: nothing there)
                    if (on) memcpy(b + 152, pos, 12);
                    b[164] = on;
                });
            } else if (op == "in" || op == "tc") {
                int i;
                ss >> i;
                if (i < 0 || i >= gN || !gRunning) continue;
                if (op == "in") { u32 k; ss >> k; gInst[i].uiKeys = k; }
                else { int x, y; ss >> x >> y; gInst[i].touchX = x; gInst[i].touchY = x < 0 ? -1 : y; }
            }
        }
        live = false;
        gFrameCv.notify_all();
    });
    u64 sent[8] = {}, sentF[8] = {};
    auto lastT = Clock::now();
    while (live && c.open) {
        {
            std::unique_lock<std::mutex> l(gFrameMx);
            gFrameCv.wait_for(l, std::chrono::milliseconds(20));
        }
        if (!live) break;
        s64 nowMs = NowMs();
        for (int i = 0; i < gN && gRunning; i++) {
            LabInst &in = gInst[i];
            if (!(mask & (1u << i))) continue;
            in.watchUntil = nowMs + 1500;
            if (div[i] <= 1) in.fullUntil = nowMs + 1500;
            u64 sq = in.fbSeq;
            // a new image, and div frames since the last one sent (a still screen sends nothing)
            if (sq <= sent[i] || (in.frames - sentF[i] < (u64)div[i] && sent[i])) continue;
            u8 h[8] = {1, (u8)i, 0, 0};
            std::vector<u16> px;
            {
                std::lock_guard<std::mutex> l(in.fbLock);
                sq = in.fbSeq;
                px = in.fb565;
            }
            u32 s32v = (u32)sq;
            memcpy(h + 4, &s32v, 4);
            if (!c.Send(2, h, 8, px.data(), px.size() * 2)) break;
            sent[i] = sq;
            sentF[i] = in.frames;
        }
        auto now = Clock::now();
        if (now - lastT >= std::chrono::milliseconds(teleMs.load())) {
            lastT = now;
            if (!c.Text(Telemetry(acts))) break;
        }
    }
    c.open = false;
    ::shutdown(c.fd, SHUT_RDWR);
    rd.join();
    Lab_Event(nullptr, "page disconnected (live link)");
}
static void WsStart() { ws::Serve(gWsPort, WsSession); }

int main(int argc, char **argv) {
    gRoot = fs::canonical(fs::path(argv[0])).parent_path().parent_path().string();
    int n = 4;
    bool autoboot = false;
    for (int i = 1; i + 1 < argc + 1; i++) {
        std::string a = argv[i];
        auto nx = [&](void) { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--rom") gRom = nx();
        else if (a == "--n") n = atoi(nx().c_str());
        else if (a == "--port") gPort = atoi(nx().c_str());
        else if (a == "--bios") gBios = nx();
        else if (a == "--save") gSaveTpl = nx();
        else if (a == "--boot") autoboot = true;
        else if (a == "--run") gRun = nx();
        else if (a == "--ws") gWsPort = atoi(nx().c_str());
    }
    if (gRun.empty()) gRun = gRoot + "/run";
    if (!gWsPort) gWsPort = gPort + 1;
    std::thread(WsStart).detach();
    gN = n;
    if (autoboot) BootAll(n);

    httplib::Server sv;
    // (8 threads by default, each one a browser keep-alive held for 5 s: a tool's call
    // waited behind them, ~5 s a press)
    sv.new_task_queue = [] { return new httplib::ThreadPool(24); };
    sv.set_keep_alive_timeout(1);
    sv.set_mount_point("/", gRoot + "/web");
    sv.set_mount_point("/repo-docs", gRepo + "/docs");

    // every tool's request in the journal (not the polls)
    sv.set_logger([](const httplib::Request &r, const httplib::Response &res) {
        if (r.method != "POST" || r.path == "/api/clientlog") return;
        std::string q;
        for (auto &kv : r.params) q += " " + kv.first + "=" + kv.second;
        std::string line = "tool " + r.path.substr(r.path.rfind('/') + 1) + q + " -> " + std::to_string(res.status) +
                           (res.body.size() < 80 ? " " + res.body : "");
        bool all = r.has_param("all") && r.get_param_value("all") == "1";
        if (r.has_param("i") && !all) {
            int i = atoi(r.get_param_value("i").c_str());
            if (i >= 0 && i < gN && gRunning) { Lab_Event(&gInst[i], line); return; }
        }
        if (gRunning && (all || r.path == "/api/pause" || r.path == "/api/speed" || r.path == "/api/lockstep"))
            for (int i = 0; i < gN; i++) Lab_Event(&gInst[i], line);
        else
            Lab_Event(nullptr, line);
    });
    // the page's own errors and notes: "LAB page: ..." (i: the console it is about)
    sv.Post("/api/clientlog", [](const httplib::Request &r, httplib::Response &res) {
        std::string m = r.has_param("msg") ? r.get_param_value("msg") : r.body;
        if (m.size() > 600) m = m.substr(0, 600) + "...";
        for (auto &ch : m) if (ch == '\n' || ch == '\r') ch = ' ';
        int i = r.has_param("i") ? atoi(r.get_param_value("i").c_str()) : -1;
        Lab_Event(i >= 0 && i < gN && gRunning ? &gInst[i] : nullptr, "page: " + m);
        res.set_content("{}", "application/json");
    });
    // the shared clock on (1) or off (0)
    sv.Post("/api/lockstep", [](const httplib::Request &r, httplib::Response &res) {
        if (r.has_param("on")) { gLockstep = r.get_param_value("on") == "1"; StepRebase(); }
        res.set_content(std::string("{\"lockstep\":") + (gLockstep ? "true" : "false") + "}", "application/json");
    });
    sv.Get("/api/state", [](const httplib::Request &r, httplib::Response &res) {
        res.set_content(Telemetry(!(r.has_param("acts") && r.get_param_value("acts") == "0")), "application/json");
    });
    // cost switches: skip=1 draws nothing for a console no page shows
    sv.Post("/api/perf", [](const httplib::Request &r, httplib::Response &res) {
        if (r.has_param("skip")) gSkipHidden = r.get_param_value("skip") == "1";
        res.set_content(std::string("{\"skipHidden\":") + (gSkipHidden ? "true" : "false") + "}", "application/json");
    });
    // "DS réelle": every console's counters by level (GET), all of them set to 0 (POST)
    sv.Get("/api/ds", [](const httplib::Request &, httplib::Response &res) {
        std::ostringstream o;
        o << "{\"hw\":" << (Lab_Hw() ? "true" : "false") << ",\"hwCap\":" << Lab_HwCapHits() << ",\"inst\":[";
        for (int i = 0; i < gN; i++) {
            LabInst &in = gInst[i];
            std::lock_guard<std::mutex> l(in.hwMx);
            o << (i ? "," : "") << "{\"i\":" << i << ",\"lv\":" << in.hwLv << ",\"all\":";
            HwJson(o, in.hw[64]);
            o << ",\"ses\":";
            HwJson(o, in.hw[65]);
            o << ",\"levels\":{";
            bool first = true;
            for (int k = 0; k < 64; k++)
                if (in.hw[k].fr) {
                    o << (first ? "" : ",") << "\"" << k << "\":";
                    HwJson(o, in.hw[k]);
                    first = false;
                }
            o << "}}";
        }
        o << "]}";
        res.set_content(o.str(), "application/json");
    });
    // ARM9 profile (interpreter only, LAB_CACHE=1): on=1 clears and starts, off=1 stops,
    // dump=1 writes run/prof_<i>.txt "addr cycles" (nonzero words) and returns the total
    sv.Post("/api/prof", [](const httplib::Request &r, httplib::Response &res) {
        int i = r.has_param("i") ? atoi(r.get_param_value("i").c_str()) : 0;
        if (i < 0 || i >= gN || i >= 8) { res.set_content("{\"err\":\"i\"}", "application/json"); return; }
        LabInst &in = gInst[i];
        std::lock_guard<std::mutex> l(gNdsMx);
        NDS *n = in.nds;
        static u32 *buf[8], *bufI[8], *bufD[8], *bufC[8];
        const size_t N = 0x102001;
        std::ostringstream o;
        static u64 t0[8], id0[8], ic0[8], dc0[8], wb0[8];
        if (r.has_param("on")) {
            if (n) { t0[i] = n->ARM9Timestamp; id0[i] = n->LabIdle9; ic0[i] = n->ARM9.LabICMiss; dc0[i] = n->ARM9.LabDCMiss; wb0[i] = n->ARM9.LabDCWb; }
            if (!buf[i]) { buf[i] = new u32[N]; bufI[i] = new u32[N]; bufD[i] = new u32[N]; bufC[i] = new u32[N]; }
            memset(buf[i], 0, N * 4);
            memset(bufI[i], 0, N * 4);
            memset(bufD[i], 0, N * 4);
            memset(bufC[i], 0, N * 4);
            if (n) { n->LabProf = buf[i]; n->LabProfI = bufI[i]; n->LabProfD = bufD[i]; n->LabProfC = bufC[i];
                     n->LabCallee = r.has_param("callee") ? (u32)strtoul(r.get_param_value("callee").c_str(), nullptr, 0) : 0;
                     static u64 *act[8];
                     if (!act[i]) act[i] = new u64[0x410];
                     memset(act[i], 0, 0x410 * 8);
                     n->LabProfAct = nullptr;
                     if (r.has_param("act")) { // act=cur,loop,players (hex addresses)
                         unsigned a0 = 0, a1 = 0, a2 = 0, a3 = 0; // (a 4th: the bucket the per-address profile keeps)
                         if (sscanf(r.get_param_value("act").c_str(), "%x,%x,%x,%x", &a0, &a1, &a2, &a3) >= 3) {
                             n->LabProfActCfg[0] = a0; n->LabProfActCfg[1] = a1; n->LabProfActCfg[2] = a2; n->LabProfActCfg[3] = a3; n->LabProfAct = act[i];
                         }
                     } }
        }
        static u64 *actKeep[8];
        if (n && n->LabProfAct) actKeep[i] = n->LabProfAct;
        if (r.has_param("off") && n) { n->LabProf = n->LabProfI = n->LabProfD = n->LabProfC = nullptr; n->LabProfAct = nullptr; }
        u64 tot = 0;
        if (r.has_param("dump") && buf[i]) {
            std::string fn = gRun + "/prof_" + std::to_string(i) + ".txt";
            FILE *f = fopen(fn.c_str(), "w");
            for (size_t k = 0; k < N; k++) {
                u32 c = buf[i][k];
                if (!c) continue;
                tot += c;
                u32 a = k < 0x100000 ? 0x02000000 + (u32)k * 4 : k < 0x102000 ? 0x01FF8000 + (u32)(k - 0x100000) * 4 : 0;
                if (f) fprintf(f, "%08x %u\n", a, c);
            }
            for (size_t k = 0; k < N && f; k++) { // (misses: "I addr n" line fills of that code word, "D addr n" by the instruction)
                u32 a = k < 0x100000 ? 0x02000000 + (u32)k * 4 : k < 0x102000 ? 0x01FF8000 + (u32)(k - 0x100000) * 4 : 0;
                if (bufI[i][k]) fprintf(f, "I %08x %u\n", a, bufI[i][k]);
                if (bufD[i][k]) fprintf(f, "D %08x %u\n", a, bufD[i][k]);
                if (bufC[i][k]) fprintf(f, "R %08x %u\n", a, bufC[i][k]); // (a return address into the callee)
            }
            if (f && actKeep[i]) for (int k = 0; k < 0x410; k++) if (actKeep[i][k]) fprintf(f, "A %03x %llu\n", k, (unsigned long long)actKeep[i][k]);
            if (f && n) fprintf(f, "elapsed %llu idle %llu icmiss %llu dcmiss %llu dcwb %llu\n", (unsigned long long)(n->ARM9Timestamp - t0[i]), (unsigned long long)(n->LabIdle9 - id0[i]),
                                (unsigned long long)(n->ARM9.LabICMiss - ic0[i]), (unsigned long long)(n->ARM9.LabDCMiss - dc0[i]), (unsigned long long)(n->ARM9.LabDCWb - wb0[i]));
            SymLoadOnce();
            for (int k = 0; k < 256 && f; k++) { // (the overlays in RAM now: which of the symbols sharing an address)
                auto &h = gOvHead[k];
                if (h.first && h.second.size() == 32 && memcmp(Ram(in, h.first), h.second.data(), 32) == 0) fprintf(f, "ov %d\n", k);
            }
            if (f) fclose(f);
        }
        o << "{\"tot\":" << tot << "}";
        res.set_content(o.str(), "application/json");
    });
    // the timeline: /api/tr?i=I&from=FRAME: one line per sample,
    // "fr vbl tick keys cmd F level area phase nm on conn holdN holdMs son aid0..3 x0 y0 z0 .. x3 y3 z3"
    sv.Get("/api/tr", [](const httplib::Request &r, httplib::Response &res) {
        int i = r.has_param("i") ? atoi(r.get_param_value("i").c_str()) : 0;
        u64 from = r.has_param("from") ? strtoull(r.get_param_value("from").c_str(), nullptr, 10) : 0;
        if (i < 0 || i >= gN) { res.set_content("", "text/plain"); return; }
        LabInst &in = gInst[i];
        std::ostringstream o;
        std::lock_guard<std::mutex> l(in.trMx);
        auto it = std::lower_bound(in.tr.begin(), in.tr.end(), from, [](const TrS &a, u64 f) { return a.fr < f; });
        for (; it != in.tr.end(); ++it) {
            const TrS &t = *it;
            o << t.fr << ' ' << t.vbl << ' ' << t.tick << ' ' << t.keys << ' ' << t.cmd << ' ' << t.F << ' ' << (int)t.level << ' '
              << (int)t.area << ' ' << (int)t.phase << ' ' << (int)t.nm << ' ' << (int)t.on << ' ' << (int)t.conn << ' ' << t.hN << ' '
              << t.hMs << ' ' << (int)t.son;
            for (int k = 0; k < 4; k++) o << ' ' << (int)t.aid[k];
            for (int k = 0; k < 4; k++) o << ' ' << t.p[k][0] << ' ' << t.p[k][1] << ' ' << t.p[k][2];
            o << '\n';
        }
        res.set_content(o.str(), "text/plain");
    });
    // sound: POST /api/audio/start (every console: kept from the next frame on),
    // GET /api/audio?i=I: u64 f0 (frames done at the start), u32 n, u32 end[n]
    // (samples after each frame), then the samples (s16 stereo), POST /api/audio/stop
    sv.Post("/api/audio/start", [](const httplib::Request &, httplib::Response &res) {
        for (int i = 0; i < gN; i++) {
            std::lock_guard<std::mutex> l(gInst[i].auMx);
            gInst[i].au.clear();
            gInst[i].auEnd.clear();
            gInst[i].auF0 = gInst[i].frames.load();
            gInst[i].auOn = true;
        }
        res.set_content("{}", "application/json");
    });
    sv.Post("/api/audio/stop", [](const httplib::Request &, httplib::Response &res) {
        for (int i = 0; i < gN; i++) {
            std::lock_guard<std::mutex> l(gInst[i].auMx);
            gInst[i].auOn = false;
        }
        res.set_content("{}", "application/json");
    });
    sv.Get("/api/audio", [](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.status = 404;
            return;
        }
        std::string out;
        {
            std::lock_guard<std::mutex> l(in->auMx);
            u64 f0 = in->auF0;
            u32 n = (u32)in->auEnd.size();
            out.append((const char *)&f0, 8);
            out.append((const char *)&n, 4);
            out.append((const char *)in->auEnd.data(), n * 4);
            out.append((const char *)in->au.data(), in->au.size() * 2);
        }
        res.set_content(out, "application/octet-stream");
    });
    sv.Get("/api/trnow", [](const httplib::Request &, httplib::Response &res) { // each console's emulated frame now
        std::ostringstream o;
        o << "[";
        for (int i = 0; i < gN; i++) o << (i ? "," : "") << gInst[i].frames.load();
        o << "]";
        res.set_content(o.str(), "application/json");
    });
    sv.Post("/api/ds/reset", [](const httplib::Request &r, httplib::Response &res) {
        gHwWin = r.has_param("win") ? (u32)atoi(r.get_param_value("win").c_str()) : 0; // win=N: the first N game frames only
        HwReset();
        res.set_content("{\"ok\":true}", "application/json");
    });
    // the recording since the boot: "i P frame keys frames tx ty" / "i C frame cmd arg x y z"
    sv.Get("/api/rec", [](const httplib::Request &, httplib::Response &res) {
        std::ostringstream o;
        for (int i = 0; i < gN; i++) {
            std::lock_guard<std::mutex> l(gInst[i].recMx);
            for (auto &e : gInst[i].rec)
                o << i << " " << e.kind << " " << e.at << " " << e.a << " " << (s64)(s32)e.b << " " << e.x << " " << e.y << " " << e.z << "\n";
        }
        res.set_content(o.str(), "text/plain");
    });
    // a fresh boot (saves from the template) that plays a recording (body) again, frame for frame
    sv.Post("/api/replay", [](const httplib::Request &r, httplib::Response &res) {
        std::vector<Sched> q[8];
        std::istringstream is(r.body);
        std::string line;
        while (std::getline(is, line)) {
            int i;
            char k;
            unsigned long long at;
            long long a, b, x, y, z;
            if (sscanf(line.c_str(), "%d %c %llu %lld %lld %lld %lld %lld", &i, &k, &at, &a, &b, &x, &y, &z) == 8 && i >= 0 && i < 8)
                q[i].push_back({at, k, (u32)a, (u32)b, (s32)x, (s32)y, (s32)z});
        }
        int n = r.has_param("n") ? atoi(r.get_param_value("n").c_str()) : gN;
        for (int i = 0; i < 8; i++) fs::remove(gRun + "/saves/p" + std::to_string(i + 1) + ".sav");
        StopAll();
        for (int i = 0; i < 8; i++) {
            std::lock_guard<std::mutex> l(gInst[i].recMx);
            std::stable_sort(q[i].begin(), q[i].end(), [](const Sched &a, const Sched &b) { return a.at < b.at; });
            gInst[i].sched.assign(q[i].begin(), q[i].end());
        }
        bool ok = BootAll(n);
        size_t tot = 0;
        for (int i = 0; i < 8; i++) tot += q[i].size();
        res.set_content(std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"events\":" + std::to_string(tot) + "}", "application/json");
    });
    sv.Post("/api/hw", [](const httplib::Request &r, httplib::Response &res) {
        if (r.has_param("on")) Lab_SetHw(r.get_param_value("on") == "1");
        if (r.has_param("loss")) Lab_SetLoss((u32)atoi(r.get_param_value("loss").c_str()), r.has_param("seed") ? strtoull(r.get_param_value("seed").c_str(), nullptr, 0) : 0x5eed);
        res.set_content(std::string("{\"hw\":") + (Lab_Hw() ? "true" : "false") + ",\"hwCap\":" + std::to_string(Lab_HwCapHits()) + ",\"loss\":" + std::to_string(Lab_LossPpm()) + ",\"lost\":" + std::to_string(Lab_Lost()) + "}", "application/json");
    });
    sv.Post("/api/boot", [](const httplib::Request &r, httplib::Response &res) {
        int n = r.has_param("n") ? atoi(r.get_param_value("n").c_str()) : gN;
        if (r.has_param("rom")) gRom = r.get_param_value("rom");
        if (r.has_param("fresh") && r.get_param_value("fresh") == "1")
            for (int i = 0; i < 8; i++) fs::remove(gRun + "/saves/p" + std::to_string(i + 1) + ".sav");
        for (int i = 0; i < 8; i++) {
            std::lock_guard<std::mutex> l(gInst[i].recMx);
            gInst[i].sched.clear();
        }
        bool ok = BootAll(n);
        res.set_content(ok ? "{\"ok\":true}" : "{\"ok\":false}", "application/json");
    });
    sv.Post("/api/reset", [](const httplib::Request &r, httplib::Response &res) {
        int i = r.has_param("i") ? atoi(r.get_param_value("i").c_str()) : -1;
        res.set_content(ResetOne(i) ? "{\"ok\":true}" : "{\"ok\":false}", "application/json");
    });
    sv.Post("/api/stop", [](const httplib::Request &, httplib::Response &res) {
        StopAll();
        res.set_content("{\"ok\":true}", "application/json");
    });
    sv.Post("/api/pause", [](const httplib::Request &r, httplib::Response &res) {
        gPaused = r.has_param("on") ? r.get_param_value("on") == "1" : !gPaused;
        res.set_content(std::string("{\"paused\":") + (gPaused ? "true" : "false") + "}", "application/json");
    });
    sv.Post("/api/speed", [](const httplib::Request &r, httplib::Response &res) {
        double s = r.has_param("x") ? atof(r.get_param_value("x").c_str()) : 1.0;
        gSpeed = s;
        gT0 = Clock::now();
        u64 mn = ~0ull;
        for (int i = 0; i < gN; i++) mn = std::min(mn, (u64)gInst[i].frames.load());
        gClockFrames = mn == ~0ull ? 0 : mn;
        res.set_content("{\"ok\":true}", "application/json");
    });
    sv.Post("/api/state/save", [](const httplib::Request &r, httplib::Response &res) {
        int s = r.has_param("slot") ? atoi(r.get_param_value("slot").c_str()) % 10 : 0;
        res.set_content(StateAll(s, true) ? "{\"ok\":true}" : "{\"ok\":false}", "application/json");
    });
    sv.Post("/api/state/load", [](const httplib::Request &r, httplib::Response &res) {
        int s = r.has_param("slot") ? atoi(r.get_param_value("slot").c_str()) % 10 : 0;
        res.set_content(StateAll(s, false) ? "{\"ok\":true}" : "{\"ok\":false}", "application/json");
    });
    // the screens: RGB565, top then bottom (256x384), after frame `since`
    sv.Get("/api/frame", [](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.status = 404;
            return;
        }
        u64 since = r.has_param("since") ? strtoull(r.get_param_value("since").c_str(), nullptr, 10) : 0;
        in->watchUntil = NowMs() + 1500;
        in->fullUntil = NowMs() + 1500;
        std::string out(256 * 384 * 2, '\0');
        u64 seq;
        {
            std::unique_lock<std::mutex> l(in->fbLock);
            in->fbCv.wait_for(l, std::chrono::milliseconds(200), [&] { return in->fbSeq > since; });
            seq = in->fbSeq;
            u16 *d = (u16 *)out.data();
            for (int k = 0; k < 256 * 384; k++) {
                u32 v = in->fb[k];
                d[k] = (u16)(((v >> 19) & 31) << 11 | ((v >> 10) & 63) << 5 | ((v >> 3) & 31));
            }
        }
        res.set_header("X-Seq", std::to_string(seq));
        res.set_header("Access-Control-Expose-Headers", "X-Seq");
        res.set_content(out, "application/octet-stream");
    });
    // every console's screens on one connection (a browser keeps 6 per host):
    // since=s0,s1,s2,s3 want=mask. Out: u32 seq[4], u32 mask, then the
    // frames in the mask (RGB565, 256x384 each), consoles in order.
    sv.Get("/api/frames", [](const httplib::Request &r, httplib::Response &res) {
        u64 since[8] = {};
        if (r.has_param("since")) {
            std::stringstream ss(r.get_param_value("since"));
            std::string t;
            for (int k = 0; k < 8 && std::getline(ss, t, ','); k++) since[k] = strtoull(t.c_str(), nullptr, 10);
        }
        u32 want = r.has_param("want") ? (u32)atoi(r.get_param_value("want").c_str()) : 15;
        for (int i = 0; i < gN; i++) if (want & (1u << i)) gInst[i].watchUntil = gInst[i].fullUntil = NowMs() + 1500;
        if (!gRunning) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            res.set_content(std::string(20, '\0'), "application/octet-stream");
            return;
        }
        // wait for the first wanted console to have a new one
        for (int i = 0; i < gN; i++)
            if (want & (1u << i)) {
                std::unique_lock<std::mutex> l(gInst[i].fbLock);
                gInst[i].fbCv.wait_for(l, std::chrono::milliseconds(100), [&] { return gInst[i].fbSeq > since[i]; });
                break;
            }
        std::string out(20, '\0');
        u32 hdr[5] = {0, 0, 0, 0, 0};
        for (int i = 0; i < gN && i < 4; i++) {
            LabInst &in = gInst[i];
            std::lock_guard<std::mutex> l(in.fbLock);
            hdr[i] = (u32)in.fbSeq;
            if (!(want & (1u << i)) || in.fbSeq <= since[i]) continue;
            hdr[4] |= 1u << i;
            size_t o = out.size();
            out.resize(o + 256 * 384 * 2);
            memcpy(out.data() + o, in.fb565.data(), 256 * 384 * 2);
        }
        memcpy(out.data(), hdr, 20);
        res.set_content(out, "application/octet-stream");
    });
    sv.Get("/api/shot",[](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.status = 404;
            return;
        }
        if (NowMs() >= in->fullUntil) { // (not drawn lately: 4 frames drawn first)
            in->watchUntil = in->fullUntil = NowMs() + 1000;
            u64 f = in->frames;
            for (int w = 0; w < 200 && in->frames < f + 4; w++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        std::vector<u32> px;
        {
            std::lock_guard<std::mutex> l(in->fbLock);
            px = in->fb;
        }
        res.set_content(Png(px.data(), 256, 384), "image/png");
    });
    sv.Post("/api/input", [](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.status = 404;
            return;
        }
        if (r.has_param("keys")) in->uiKeys = (u32)strtoul(r.get_param_value("keys").c_str(), nullptr, 10);
        if (r.has_param("tx")) {
            in->touchX = atoi(r.get_param_value("tx").c_str());
            in->touchY = atoi(r.get_param_value("ty").c_str());
        }
        res.set_content("{}", "application/json");
    });
    // scripted: keys=A,B frames=N [tx ty] [then=more]: queued after the ones before
    sv.Post("/api/press", [](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.status = 404;
            return;
        }
        Script s{KeyMask(r.has_param("keys") ? r.get_param_value("keys") : ""),
                 r.has_param("frames") ? atoi(r.get_param_value("frames").c_str()) : 6,
                 r.has_param("tx") ? atoi(r.get_param_value("tx").c_str()) : -1,
                 r.has_param("ty") ? atoi(r.get_param_value("ty").c_str()) : -1};
        int gap = r.has_param("gap") ? atoi(r.get_param_value("gap").c_str()) : 0;
        std::lock_guard<std::mutex> l(in->scLock);
        if (r.has_param("clear") && r.get_param_value("clear") == "1") in->script.clear(); // (the queue dropped first)
        in->script.push_back(s);
        if (gap > 0) in->script.push_back({0, gap, -1, -1});
        res.set_content("{\"queued\":" + std::to_string(in->script.size()) + "}", "application/json");
    });
    sv.Get("/api/log", [](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.set_content("[]", "application/json");
            return;
        }
        u64 after = r.has_param("after") ? strtoull(r.get_param_value("after").c_str(), nullptr, 10) : 0;
        size_t max = r.has_param("max") ? strtoul(r.get_param_value("max").c_str(), nullptr, 10) : 2000;
        bool coop = r.has_param("coop") && r.get_param_value("coop") == "1";
        std::ostringstream o;
        o << "[";
        bool first = true;
        std::lock_guard<std::mutex> l(in->logLock);
        size_t cnt = 0;
        for (auto it = in->log.begin(); it != in->log.end(); ++it) {
            if (it->n <= after) continue;
            if (coop && it->s.rfind("COOP ", 0) != 0) continue;
            if (++cnt > max) break;
            if (!first) o << ",";
            first = false;
            o << "[" << it->n << "," << it->frame << "," << it->t << "," << J(it->s) << "]";
        }
        o << "]";
        res.set_content(o.str(), "application/json");
    });
    // the mailbox's commands: cmd=1 arg=level|entrance<<8
    sv.Post("/api/lab", [](const httplib::Request &r, httplib::Response &res) {
        u32 cmd = r.has_param("cmd") ? (u32)atoi(r.get_param_value("cmd").c_str()) : 0;
        u32 arg = r.has_param("arg") ? (u32)atoi(r.get_param_value("arg").c_str()) : (cmd == 2 ? 0x10000 : 0);
        s32 pos[3] = {0, 0, 0}; // cmd 2: game units -> fx32
        const char *pk[3] = {"x", "y", "z"};
        for (int k = 0; k < 3; k++)
            if (r.has_param(pk[k])) pos[k] = (s32)lround(atof(r.get_param_value(pk[k]).c_str()) * 4096.0);
        bool all = r.has_param("all") && r.get_param_value("all") == "1";
        int done = 0;
        for (int i = 0; i < gN && gRunning; i++) {
            if (!all && (!r.has_param("i") || atoi(r.get_param_value("i").c_str()) != i)) continue;
            LabInst &in = gInst[i];
            std::lock_guard<std::mutex> l(in.cmdLock);
            in.cmds.push_back([cmd, arg, pos](LabInst &in) { LabCmd(in, cmd, arg, pos); });
            done++;
        }
        res.set_content("{\"sent\":" + std::to_string(done) + "}", "application/json");
    });
    // memory and video memory, raw: kind=ram addr len | pal | oam | aobj | bobj | tex | texpal
    sv.Post("/api/watch", [](const httplib::Request &r, httplib::Response &res) {
        if (r.has_param("f0")) gWatchF0 = atoi(r.get_param_value("f0").c_str());
        if (r.has_param("f1")) gWatchF1 = atoi(r.get_param_value("f1").c_str());
        if (r.has_param("did")) {
            for (auto &f : gWatchF) if (f) { fclose(f); f = nullptr; }
            gWatchDid = atoi(r.get_param_value("did").c_str());
        }
        if (r.has_param("act")) {
            for (auto &f : gWatchF) if (f) { fclose(f); f = nullptr; }
            gWatchAct = (int)strtol(r.get_param_value("act").c_str(), nullptr, 0);
        }
        if (r.has_param("len")) gWatchLen = std::min<u32>(std::max<u32>((u32)strtoul(r.get_param_value("len").c_str(), nullptr, 0) & ~3u, 0x100), 0x2000);
        if (r.has_param("hot")) gWatchHot = (u32)strtoul(r.get_param_value("hot").c_str(), nullptr, 0);
        if (r.has_param("ply")) gWatchPly = (u32)strtoul(r.get_param_value("ply").c_str(), nullptr, 0);
        if (r.has_param("flush")) for (auto &f : gWatchF) if (f) fflush(f);
        res.set_content("{\"did\":" + std::to_string(gWatchDid.load()) + "}", "application/json");
    });
    sv.Get("/api/mem", [](const httplib::Request &r, httplib::Response &res) {
        LabInst *in = Pick(r);
        if (!in) {
            res.status = 404;
            return;
        }
        std::string kind = r.has_param("kind") ? r.get_param_value("kind") : "ram";
        u32 addr = r.has_param("addr") ? (u32)strtoul(r.get_param_value("addr").c_str(), nullptr, 0) : 0;
        u32 len = r.has_param("len") ? (u32)strtoul(r.get_param_value("len").c_str(), nullptr, 0) : 256;
        std::string out;
        GPU &g = in->nds->GPU;
        if (kind == "ram") {
            len = std::min<u32>(len, 0x400000);
            out.resize(len);
            for (u32 k = 0; k < len; k++) out[k] = (char)Mem9(*in, addr + k);
        } else if (kind == "io") { // DISPCNT main, sub
            u32 v[2] = {g.GPU2D_A.DispCnt, g.GPU2D_B.DispCnt};
            out.assign((const char *)v, 8);
        } else if (kind == "io2") { // per engine: DispCnt, BGCnt[4], BGXPos[4], BGYPos[4], BlendCnt (A then B)
            for (int e = 0; e < 2; e++) {
                auto &u = e ? g.GPU2D_B : g.GPU2D_A;
                u32 v[14] = {u.DispCnt, u.BGCnt[0], u.BGCnt[1], u.BGCnt[2], u.BGCnt[3],
                             u.BGXPos[0], u.BGXPos[1], u.BGXPos[2], u.BGXPos[3],
                             u.BGYPos[0], u.BGYPos[1], u.BGYPos[2], u.BGYPos[3], u.BlendCnt};
                out.append((const char *)v, sizeof v);
            }
            u8 vc[9];
            for (int k = 0; k < 9; k++) vc[k] = g.VRAMCNT[k];
            out.append((const char *)vc, 9);
        } else if (kind == "bbg") { // sub BG VRAM (128 KB)
            out.resize(0x20000);
            for (u32 k = 0; k < 0x20000; k += 2) {
                u16 v = g.ReadVRAM_BBG<u16>(k);
                memcpy(&out[k], &v, 2);
            }
        } else if (kind == "pal") {
            out.assign((const char *)g.Palette, sizeof g.Palette);
        } else if (kind == "oam") {
            out.assign((const char *)g.OAM, sizeof g.OAM);
        } else if (kind == "aobj") {
            out.resize(0x40000);
            for (u32 k = 0; k < 0x40000; k += 2) {
                u16 v = g.ReadVRAM_AOBJ<u16>(k);
                memcpy(&out[k], &v, 2);
            }
        } else if (kind == "bobj") {
            out.resize(0x20000);
            for (u32 k = 0; k < 0x20000; k += 2) {
                u16 v = g.ReadVRAM_BOBJ<u16>(k);
                memcpy(&out[k], &v, 2);
            }
        } else if (kind == "tex") {
            out.resize(0x80000);
            for (u32 k = 0; k < 0x80000; k += 2) {
                u16 v = g.ReadVRAMFlat_Texture<u16>(k);
                memcpy(&out[k], &v, 2);
            }
        } else if (kind == "texpal") {
            out.resize(0x18000);
            for (u32 k = 0; k < 0x18000; k += 2) {
                u16 v = g.ReadVRAMFlat_TexPal<u16>(k);
                memcpy(&out[k], &v, 2);
            }
        }
        res.set_content(out, "application/octet-stream");
    });
    sv.Get("/api/rom", [](const httplib::Request &, httplib::Response &res) {
        auto v = ReadFile(gRom);
        res.set_content(std::string(v.begin(), v.end()), "application/octet-stream");
    });

    printf("Coop Lab: http://127.0.0.1:%d/ (live link :%d, run %s)\n", gPort, gWsPort, gRun.c_str());
    fflush(stdout);
    sv.listen("127.0.0.1", gPort);
    StopAll();
    return 0;
}
