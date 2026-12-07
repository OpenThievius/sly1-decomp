// SPDX-License-Identifier: CC0-1.0
// The game clock at g_gameClock (.data, game_clock.cpp defines it). Written for
// this project from what retail's code does (globals.tsv): AdvanceGameClock runs it (the tick
// count at 0x18, the accumulators), AdvanceGameClockElapsed and SetGameClockTime read parts of it, and the
// other readers take the time at 0x04, the step at 0x08 and the times at 0x10 and 0x14.
// No code shows its size: the views end at 0x20.
#ifndef GAME_CLOCK_H
#define GAME_CLOCK_H

#include "common.h"

struct GameClock {
    s32 running;            // 0x00: AdvanceGameClock, StepTimer
    f32 time;               // 0x04: AdvanceGameClock, SetGameClockTime, StepTimer (g_gameTime)
    f32 dt;                 // 0x08: AdvanceGameClock, StepTimer, UpdateWorld, main_loop.cpp
    f32 previousDt;         // 0x0C: the last step's dt (AdvanceGameClock copies dt here; UpdateWorld)
    f32 elapsed;            // 0x10: the sum of every step (AdvanceGameClock, AdvanceGameClockElapsed add to it); AdvanceGameClockElapsed, AdvanceButtonCodes, UpdateWorld, memory_card.cpp
    f32 step;               // 0x14: AdvanceGameClock, AdvanceGameClockElapsed (step), UpdateWorld (real)
    s64 lastTick;           // 0x18: the tick count of the last step (AdvanceGameClock, AdvanceGameClockElapsed)
};

extern GameClock g_gameClock;

// Retail's code also reaches three of the clock's fields through labels of their own, at the
// clock's 0x04, 0x08 and 0x10 (the same addresses as g_gameClock.time, .dt and .elapsed).
extern f32 g_gameTime;      // g_gameTime
extern f32 g_frameDt;       // g_frameDt
extern f32 g_elapsedTime;   // g_elapsedTime

#endif
