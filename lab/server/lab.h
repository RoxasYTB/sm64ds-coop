// Coop Lab: glue between the Platform layer and the instances.
#pragma once
#include "types.h"

struct LabInst;
void Lab_Log(int level, const char *s);
void Lab_WriteSave(LabInst *inst, const melonDS::u8 *data, melonDS::u32 len, melonDS::u32 off, melonDS::u32 wlen);
int Lab_InstId(LabInst *inst);
// the emulated wifi clock of instance id (its Wifi's microseconds), its MP role; false: not running
bool Lab_WifiClock(int id, melonDS::u64 *us, bool *mpClient, bool *mp);
// instance id's emulated time since its boot (system clock cycles; a console started again alone
// goes on from the others' time); false: not running
bool Lab_SysTime(int id, melonDS::u64 *t);
// hardware time (LAB_HW, /api/hw): the wifi waits follow the other consoles' emulated time, not the wall clock
bool Lab_Hw();
bool Lab_Paused(); // (the lab paused: no console waits for another, each parks at its frame's end)
void Lab_SetHw(bool on);
melonDS::u32 Lab_HwCapHits();
// radio loss (ppm of packets, the same ones every run for a seed); packets lost so far
void Lab_SetLoss(melonDS::u32 ppm, melonDS::u64 seed);
void Lab_MpFlush(int inst = -1); // (a savestate loaded: every radio queue emptied; a console reset: its own)
melonDS::u32 Lab_LossPpm();
melonDS::u64 Lab_Lost();
// MP exchanges (host side), and those that ended without every reply
melonDS::u64 Lab_ReplyMiss();
melonDS::u64 Lab_ReplyN();
