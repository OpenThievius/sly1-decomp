// SPDX-License-Identifier: CC0-1.0
// The game clock at D_00261858 (.data, game_clock.cpp defines it). Written for
// this project from what retail's code does (globals.tsv): func_00142F10 runs it (the tick
// count at 0x18, the accumulators), func_00143030 and func_001430B8 read parts of it, and the
// other readers take the time at 0x04, the step at 0x08 and the times at 0x10 and 0x14.
// No code shows its size: the views end at 0x20.
#ifndef GAME_CLOCK_H
#define GAME_CLOCK_H

#include "common.h"

struct GameClock {
    s32 running;            // 0x00: func_00142F10, func_001AB980
    f32 time;               // 0x04: func_00142F10, func_001430B8, func_001AB980 (D_0026185C)
    f32 dt;                 // 0x08: func_00142F10, func_001AB980, func_001EA118, main_loop.cpp
    f32 previousDt;         // 0x0C: the last step's dt (func_00142F10 copies dt here; func_001EA118)
    f32 elapsed;            // 0x10: the sum of every step (func_00142F10, func_00143030 add to it); func_00143030, func_0016F238, func_001EA118, memory_card.cpp
    f32 step;               // 0x14: func_00142F10, func_00143030 (step), func_001EA118 (real)
    s64 lastTick;           // 0x18: the tick count of the last step (func_00142F10, func_00143030)
};

extern GameClock g_gameClock;

// Retail's code also reaches three of the clock's fields through labels of their own, at the
// clock's 0x04, 0x08 and 0x10 (the same addresses as g_gameClock.time, .dt and .elapsed).
extern f32 g_gameTime;      // D_0026185C
extern f32 g_frameDt;       // D_00261860
extern f32 g_elapsedTime;   // D_00261868

#endif
