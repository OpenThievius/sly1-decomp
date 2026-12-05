// SPDX-License-Identifier: CC0-1.0
// PAL runs at 50 Hz: the frame step is clamped to 1/50 to 1/25 of a second.
#define PAL_GAME_CLOCK_MIN_STEP 0.02f
#define PAL_GAME_CLOCK_MAX_STEP 0.04f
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
    f32 minStep = PAL_GAME_CLOCK_MIN_STEP;
    f32 maxStep = PAL_GAME_CLOCK_MAX_STEP;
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
    if (PAL_GAME_CLOCK_MIN_STEP <= gameStep) {
        self->step = gameStep;
    }
    // Advance the game time and the elapsed time, keeping the previous step.
    f32 newTime = self->time + gameStep;
    f32 previousDt = self->dt;
    f32 newElapsed = self->elapsed + self->step;
    self->time = newTime;
    self->previousDt = previousDt;
    self->dt = gameStep;
    self->elapsed = newElapsed;
    self->lastTick = now;
}
