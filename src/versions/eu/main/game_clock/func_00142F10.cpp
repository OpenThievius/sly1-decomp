// SPDX-License-Identifier: CC0-1.0
// PAL runs at 50 Hz: the frame step is clamped to 1/50 to 1/25 of a second.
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
    f32 lo = 0.02f;
    f32 hi = 0.04f;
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
    if (0.02f <= s) {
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
