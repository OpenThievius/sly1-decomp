// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_func.h"
#include "system.h"
#include "game_clock.h"

void SetGameClockRunning(GameClock* clock, s32 running);
s64 ReadCycleCounter(void);
extern "C" f32 ConvertS64ToFloat(s64 x);

// The file's .data, in retail's order: the two scale factors, the clock, and the tick count
// ResetGameClockTick and the assembly ReadCycleCounter keep.
f32 g_timeScale = 1.0f;
f32 g_stepScale = 1.0f;
GameClock g_gameClock = { 0 };
u64 g_lastCycleCount = 0;

// Sets the time scale and turns the game clock on when it is above 0, off otherwise.
void SetGameClockScale(f32 x)
{
    g_timeScale = x;
    SetGameClockRunning(&g_gameClock, x > 0.0f ? 1 : 0);
}

// Advances the game clock by the time since the last call, read from the cycle counter (at
// 294.912 MHz, converted to seconds), limited to between 1/60 and 1/30 s; the game time moves by
// that step scaled by the step and time scales and only while the clock runs, and the previous
// step is kept.
void AdvanceGameClock(GameClock* self)
{
    // The ticks since the last call as an unsigned count (a negative difference converted by
    // halves), in seconds.
    s64 now = ReadCycleCounter();
    s64 delta = now - self->lastTick;
    u64 half = (u64)delta >> 1;
    f32 t;
    if (delta >= 0) {
        t = ConvertS64ToFloat(delta);
    } else {
        t = ConvertS64ToFloat((delta & 1) | half);
        t = t + t;
    }
    f32 dt = t * 0.0000000033908420f;
    // The real step, limited to one to two frames.
    f32 lo = 0.016666668f;
    f32 hi = 0.033333335f;
    if (dt < lo) {
        dt = lo;
    } else if (hi < dt) {
        dt = hi;
    }
    // The game step: the real one scaled, and none while the clock is stopped; a scaled step of a
    // frame or more replaces the real one.
    self->step = dt;
    f32 s = 0.0f;
    if (self->running) {
        s = dt;
    }
    s = s * (g_stepScale * g_timeScale);
    if (0.016666668f <= s) {
        self->step = s;
    }
    // Advance the game time and the elapsed time, keeping the previous step.
    f32 new_a = self->time + s;
    f32 old_b = self->dt;
    f32 new_d = self->elapsed + self->step;
    self->time = new_a;
    self->previousDt = old_b;
    self->dt = s;
    self->elapsed = new_d;
    self->lastTick = now;
}

// Adds the cycle counter's ticks since the last call, converted to seconds, to the clock's elapsed
// time; the scaled time is not touched.
void AdvanceGameClockElapsed(GameClock* self)
{
    s64 now = ReadCycleCounter();
    s64 delta = now - self->lastTick;
    u64 half = (u64)delta >> 1;
    f32 t;
    if (delta >= 0) {
        t = ConvertS64ToFloat(delta);
    } else {
        t = ConvertS64ToFloat((delta & 1) | half);
        t = t + t;
    }
    f32 dt = t * 0.0000000033908420f;
    self->lastTick = now;
    self->step = dt;
    self->elapsed = self->elapsed + dt;
}

// Sets the clock's game time.
void SetGameClockTime(GameClock* self, f32 value)
{
    self->time = value;
}

// Starts (running set) or stops the game time; a stopped clock steps by 0.
void SetGameClockRunning(GameClock* clock, s32 running)
{
    clock->running = running;
}

// Starts the tick count over: the cycle counter now, and the clock's last tick.
void ResetGameClockTick(void)
{
    g_lastCycleCount = ReadCop0Count();
    g_gameClock.lastTick = ReadCycleCounter();
}

ASM_FUNC(func_001430F8);
