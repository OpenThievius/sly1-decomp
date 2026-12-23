// SPDX-License-Identifier: CC0-1.0
// The game clock. Two times run side by side: the game time, which can be scaled and stops while the
// game is paused, and the elapsed time, which follows the real time.
#ifndef GAME_CLOCK_H
#define GAME_CLOCK_H

#include "common.h"

struct GameClock {
    s32 running;            // whether the game time runs
    f32 time;               // the game time since the world loaded, the sum of dt
    f32 dt;                 // the game step: the real step scaled, 0 while paused
    f32 previousDt;         // the last frame's dt
    f32 elapsed;            // the elapsed time, the sum of step; never set back
    f32 step;               // the real step, one to two frames long, or dt when that is longer than a frame: the
                            // step of what goes on while the game is paused
    s64 lastTick;           // the cycle count at the last step
};

// Another name for g_gameClock.time (link/aliases.ld). Which of the two a line uses has no meaning.
extern f32 g_gameTime;

inline const f32& ClockDt(const GameClock* c) { return c->dt; }
inline f32 ClockTime(const GameClock* c) { return c->time; }

#endif
