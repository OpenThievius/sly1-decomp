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
    s32 mode = self->mode;
    switch (mode) {
    // Shown: slide out once the hold time has passed (a time of 0 holds for ever)
    case SCREEN_ELEMENT_MODE_SHOWN: {
        f32 hold = self->vt->holdTime((ScreenElement*)self);
        if (hold != 0.0f) {
            if (hold <= now - self->since) {
                mode = SCREEN_ELEMENT_MODE_SLIDING_OUT;
            }
        }
        break;
    }
    // Sliding in
    case SCREEN_ELEMENT_MODE_SLIDING_IN: {
        f32 length = self->vt->slideInTime((ScreenElement*)self);
        if (length != 0.0f) {
            self->blend = ClampIfs(((now - self->since) + self->offset) / length, 0.0f, 1.0f);
        }
        if (1.0f <= self->blend) {
            mode = SCREEN_ELEMENT_MODE_SHOWN;
        }
        break;
    }
    // Sliding out
    case SCREEN_ELEMENT_MODE_SLIDING_OUT: {
        f32 length = self->vt->slideOutTime((ScreenElement*)self);
        if (length != 0.0f) {
            f32 gone = ClampTernary(((now - self->since) + self->offset) / length, 0.0f, 1.0f);
            self->blend = 1.0f - gone;
        }
        if (self->blend <= 0.0f) {
            mode = SCREEN_ELEMENT_MODE_HIDDEN;
        }
        break;
    }
    }
    // Still in the same mode: move along the eased slide
    if (mode == self->mode) {
        f32 blend = self->blend;
        f32 eased = D_eu_0027DAF0.x + blend * (D_eu_0027DAF0.y + blend * D_eu_0027DAF0.z);
        self->x = self->hiddenX + eased * (self->shownX - self->hiddenX);
        self->y = self->hiddenY + eased * (self->shownY - self->hiddenY);
        PlaceAnchoredScreenElements(self);
    }
    self->vt->setMode((ScreenElement*)self, mode);
}
