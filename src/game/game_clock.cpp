// SPDX-License-Identifier: CC0-1.0
// The game clock: the time of a frame and of the game, and the cycle counter they are measured by.
#include "common.h"
#include "system.h"
#include "game_clock.h"
#include "functions/game_clock.h"
#include "scalar_math.h"

#define SECONDS_PER_CYCLE 0.0000000033908420f   // the cycle counter runs at 294.912 MHz

// A step is one to two frames long, at 60 Hz or PAL's 50 Hz.
#ifdef VERSION_EU
#define GAME_CLOCK_MIN_STEP 0.02f
#define GAME_CLOCK_MAX_STEP 0.04f
#else
#define GAME_CLOCK_MIN_STEP 0.016666668f
#define GAME_CLOCK_MAX_STEP 0.033333335f
#endif

// The game time's two scales. The first eases to 0 and back for a pause, and a step of the player's command queue can
// set it (PLAYER_COMMAND_CLOCK_SCALE); the second is set by the power-ups Fast and Slow, and slows the game while a hit
// swells the hacking avatar.
f32 g_timeScale = 1.0f;
f32 g_stepScale = 1.0f;

GameClock g_gameClock = { 0 };

// The last value of the count register, and how many times it has wrapped.
u64 g_lastCycleCount = 0;
static s64 g_cycleCounterWraps;

// Sets the time scale; at 0 the game time stops.
void SetGameClockScale(f32 scale)
{
    g_timeScale = scale;
    SetGameClockRunning(&g_gameClock, scale > 0.0f);
}

// Returns the time since the clock's last tick, in seconds.
static inline f32 SecondsSinceLastTick(GameClock* self, s64 now)
{
    return (u64)(now - self->lastTick) * SECONDS_PER_CYCLE;
}

// Begins a frame: measures the real time since the last one, limited to one to two frames, so a long
// frame slows the game down rather than letting it jump ahead, and scales it into the game's step.
void AdvanceGameClock(GameClock* self)
{
    s64 now = ReadCycleCounter();
    f32 realStep = ClampBetween(SecondsSinceLastTick(self, now), GAME_CLOCK_MIN_STEP, GAME_CLOCK_MAX_STEP);
    self->step = realStep;
    f32 gameStep = self->running ? realStep : 0.0f;
    gameStep *= g_stepScale * g_timeScale;
    // A game step of a frame or more counts as the real one too.
    if (gameStep >= GAME_CLOCK_MIN_STEP) {
        self->step = gameStep;
    }
    self->time += gameStep;
    self->previousDt = self->dt;
    self->dt = gameStep;
    self->elapsed += self->step;
    self->lastTick = now;
}

// Advances the elapsed time alone, by the whole real step. The movie player does so while a movie plays.
void AdvanceGameClockElapsed(GameClock* self)
{
    s64 now = ReadCycleCounter();
    f32 realStep = SecondsSinceLastTick(self, now);
    self->lastTick = now;
    self->step = realStep;
    self->elapsed += realStep;
}

// Sets the game time.
void SetGameClockTime(GameClock* self, f32 time)
{
    self->time = time;
}

// Starts or stops the game time.
void SetGameClockRunning(GameClock* self, s32 running)
{
    self->running = running;
}

// Restarts the measuring of the frame's time from now.
void ResetGameClockTick(void)
{
    // Bug: the count is not cut to 32 bits, so with its top bit set the read below counts a wrap too many. It does no
    // harm, since only differences between counts are used.
    g_lastCycleCount = ReadCop0Count();
    g_gameClock.lastTick = ReadCycleCounter();
}

// Returns the count register extended to 64 bits by the times it has wrapped. It has to be called at least
// once per wrap to count them all.
s64 ReadCycleCounter(void)
{
    u64 count = ReadCop0Count() & 0xFFFFFFFF;
    if (count < g_lastCycleCount) {
        g_cycleCounterWraps++;
    }
    g_lastCycleCount = count;
    return (g_cycleCounterWraps << 32) | count;
}
