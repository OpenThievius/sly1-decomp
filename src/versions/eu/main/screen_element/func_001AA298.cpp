// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the screen element's fields lie 0x310 later. The slide-in's clamp is written with ifs and
// the slide-out's as a ternary, as retail's two forms differ.
extern Quadratic16 D_eu_0027DAF0;   // PAL's g_slideEaseOutCoefficients
void PlaceAnchoredScreenElements(void* self);

// Clamps v to lo..hi, written as a ternary (the slide-out's form).
static inline f32 ClampTernary(f32 v, f32 lo, f32 hi)
{
    return v < lo ? lo : (hi < v ? hi : v);
}

// Clamps v to lo..hi, written with ifs (the slide-in's form).
static inline f32 ClampIfs(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Per-frame slide of a screen element between its hidden and shown positions. Mode 1 slides in
// (blend rising 0 to 1 over the time slot 17 gives), 2 holds (ends after the hold time of slot
// 18), 3 slides out (time of slot 19); the position follows an ease-out curve of the blend. It
// calls slot 22 with the new mode.
void UpdateScreenElementSlide(PalScreenElement* self)
{
    f32 now = *self->clock;
    s32 state = self->mode;
    switch (state) {
    // Shown: slide out once the hold time has passed (a time of 0 holds for ever)
    case 2: {
        f32 len = self->vt->holdTime((ScreenElement*)self);
        if (len != 0.0f) {
            if (len <= now - self->since) {
                state = 3;
            }
        }
        break;
    }
    // Sliding in
    case 1: {
        f32 len = self->vt->slideInTime((ScreenElement*)self);
        if (len != 0.0f) {
            f32 t = ((now - self->since) + self->offset) / len;
            t = ClampIfs(t, 0.0f, 1.0f);
            self->blend = t;
        }
        if (1.0f <= self->blend) {
            state = 2;
        }
        break;
    }
    // Sliding out
    case 3: {
        f32 len = self->vt->slideOutTime((ScreenElement*)self);
        if (len != 0.0f) {
            f32 t = ((now - self->since) + self->offset) / len;
            t = ClampTernary(t, 0.0f, 1.0f);
            self->blend = 1.0f - t;
        }
        if (self->blend <= 0.0f) {
            state = 0;
        }
        break;
    }
    }
    // Still in the same mode: move along the eased slide
    if (state == self->mode) {
        f32 e = self->blend;
        f32 s = D_eu_0027DAF0.x + e * (D_eu_0027DAF0.y + e * D_eu_0027DAF0.z);
        self->x = self->hiddenX + s * (self->shownX - self->hiddenX);
        self->y = self->hiddenY + s * (self->shownY - self->hiddenY);
        PlaceAnchoredScreenElements(self);
    }
    self->vt->setMode((ScreenElement*)self, state);
}
