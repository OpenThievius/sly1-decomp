// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_func.h"
#include "system.h"
#include "game_clock.h"

void SetGameClockRunning(GameClock* clock, s32 running);
s64 ReadCycleCounter(void);
extern "C" f32 ConvertS64ToFloat(s64 x);

// The cycle counter runs at 294.912 MHz: one tick in seconds.
#define SECONDS_PER_CYCLE 0.0000000033908420f
// The game step is limited to one to two frames: NTSC's 60 Hz, PAL's 50 Hz.
#ifdef VERSION_EU
#define GAME_CLOCK_MIN_STEP 0.02f
#define GAME_CLOCK_MAX_STEP 0.04f
#else
#define GAME_CLOCK_MIN_STEP 0.016666668f
#define GAME_CLOCK_MAX_STEP 0.033333335f
#endif

// The file's .data: the two scale factors, the clock, and the tick count
// ResetGameClockTick and ReadCycleCounter keep. The time scale is the pause's and the scripts':
// the element stack eases it to 0 and back (ApplyStackTimeScale), an entry queue's clock-scale
// entry sets it, and a world load puts it back to 1 (SetGameClockScale, which stops the clock at
// 0). The step scale is the game speed the power-ups set (0.25 slowed, up to 1.5 sped up,
// UpdatePowerUps) and a hit count collider's curve, put back to 1 when a world is torn down
// (ResetWorldSubsystems).
f32 g_timeScale = 1.0f;
f32 g_stepScale = 1.0f;
GameClock g_gameClock = { 0 };
u64 g_lastCycleCount = 0;
// The file's .bss: how many times the cycle counter has wrapped (ReadCycleCounter).
static s64 g_cycleCounterWraps;

// Sets the time scale and turns the game clock on when it is above 0, off otherwise.
void SetGameClockScale(f32 scale)
{
    g_timeScale = scale;
    SetGameClockRunning(&g_gameClock, scale > 0.0f ? 1 : 0);
}

// Advances the game clock by the time since the last call, read from the cycle counter (at
// 294.912 MHz, converted to seconds), limited to between 1/60 and 1/30 s (PAL's 1/50 and 1/25);
// the game time moves by that step scaled by the step and time scales and only while the clock
// runs, and the previous step is kept.
void AdvanceGameClock(GameClock* self)
{
    // The ticks since the last call as an unsigned count (a negative difference converted by
    // halves), in seconds.
    s64 now = ReadCycleCounter();
    s64 delta = now - self->lastTick;
    u64 halfDelta = (u64)delta >> 1;
    f32 ticks;
    if (delta >= 0) {
        ticks = ConvertS64ToFloat(delta);
    } else {
        ticks = ConvertS64ToFloat((delta & 1) | halfDelta);
        ticks = ticks + ticks;
    }
    f32 realStep = ticks * SECONDS_PER_CYCLE;
    // The real step, limited to one to two frames.
    f32 minStep = GAME_CLOCK_MIN_STEP;
    f32 maxStep = GAME_CLOCK_MAX_STEP;
    if (realStep < minStep) {
        realStep = minStep;
    } else if (maxStep < realStep) {
        realStep = maxStep;
    }
    // The game step: the real one scaled, and none while the clock is stopped; a scaled step of a
    // frame or more replaces the real one.
    self->step = realStep;
    f32 gameStep = 0.0f;
    if (self->running) {
        gameStep = realStep;
    }
    gameStep = gameStep * (g_stepScale * g_timeScale);
    if (GAME_CLOCK_MIN_STEP <= gameStep) {
        self->step = gameStep;
    }
    // Advance the game time and the elapsed time, keeping the previous step.
    self->time += gameStep;
    self->previousDt = self->dt;
    self->dt = gameStep;
    self->elapsed += self->step;
    self->lastTick = now;
}

// Adds the cycle counter's ticks since the last call, converted to seconds, to the clock's elapsed
// time; the scaled time is not touched.
void AdvanceGameClockElapsed(GameClock* self)
{
    s64 now = ReadCycleCounter();
    s64 delta = now - self->lastTick;
    u64 halfDelta = (u64)delta >> 1;
    f32 ticks;
    if (delta >= 0) {
        ticks = ConvertS64ToFloat(delta);
    } else {
        ticks = ConvertS64ToFloat((delta & 1) | halfDelta);
        ticks = ticks + ticks;
    }
    f32 realStep = ticks * SECONDS_PER_CYCLE;
    self->lastTick = now;
    self->step = realStep;
    self->elapsed = self->elapsed + realStep;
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

// The cycle counter extended to 64 bits: the count register's 32 bits, and above them the number
// of times it has wrapped, counted whenever a reading is below the last one.
s64 ReadCycleCounter(void)
{
    u64 count = ReadCop0Count() & 0xFFFFFFFF;
    if (count < g_lastCycleCount) {
        g_cycleCounterWraps++;
    }
    g_lastCycleCount = count;
    return (g_cycleCounterWraps << 32) | count;
}
