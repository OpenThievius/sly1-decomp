// SPDX-License-Identifier: CC0-1.0
// The game clock at g_gameClock (.data, game_clock.cpp defines it). Written for
// this project from what retail's code does (globals.tsv): AdvanceGameClock runs it (the tick
// count at 0x18, the accumulators), AdvanceGameClockElapsed and SetGameClockTime read parts of it, and the
// other readers take the time at 0x04, the step at 0x08 and the times at 0x10 and 0x14.
// No code shows its size: the views end at 0x20.
#ifndef GAME_CLOCK_H
#define GAME_CLOCK_H

#include "common.h"

// Two times run side by side: the game time, scaled and stopped by pause, and the elapsed time,
// which follows the real time (see elapsed).
// AdvanceGameClock measures the real step from the cycle counter each frame a world exists and
// limits it to one to two frames (1/60 to 1/30 s, PAL 1/50 to 1/25): a frame that takes longer
// than two slows the game down rather than letting it jump ahead.
struct GameClock {
    s32 running;            // 0x00: nonzero while the game time runs (SetGameClockScale: the time scale above 0); StepTimer
    f32 time;               // 0x04: the game time since the world loaded (RunPendingWorldLoad sets it to 0), the sum of dt; StepTimer (g_gameTime)
    f32 dt;                 // 0x08: the game step: the real step times g_stepScale and g_timeScale, 0 while stopped (paused); UpdateWorld, AddElapsedTime, StepTimer
    f32 previousDt;         // 0x0C: the last step's dt (AdvanceGameClock copies dt here; UpdateWorld)
    f32 elapsed;            // 0x10: the sum of every step, never reset: the real time, each frame's step clamped to one to two frames, except that a game step of a frame or more counts instead (1.5 times real time with the speed-up power-up); AdvanceGameClockElapsed adds the unclamped real step while a movie plays. The pad, the menus and the button codes time themselves by it
    f32 step;               // 0x14: the real step limited to one to two frames, or dt when that is at least one frame (AdvanceGameClockElapsed sets the real step unclamped): the step of what runs while paused (UpdateWorldStepLists, objects on the frame-step clock, the camera's ramps)
    s64 lastTick;           // 0x18: the cycle count of the last step (AdvanceGameClock, AdvanceGameClockElapsed)
};

extern GameClock g_gameClock;

// Retail's code also reaches three of the clock's fields through labels of their own, at the
// clock's 0x04, 0x08 and 0x10 (the same addresses as g_gameClock.time, .dt and .elapsed).
extern f32 g_gameTime;      // g_gameTime
extern f32 g_frameDt;       // g_frameDt
extern f32 g_elapsedTime;   // g_elapsedTime

#endif
