// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Per-frame slide of a screen element (PAL: the fields 0x310 later): steps the mode (sliding in,
// shown, sliding out) and eases the position between the hidden and shown places on the same mode.
// The slide-in's clamp is written with ifs and the slide-out's as a ternary, as retail's two forms
// differ.
extern Quadratic16 D_eu_0027DAF0;   // PAL's g_slideEaseOutCoefficients
void PlaceAnchoredScreenElements(void* self);

static inline f32 ClampTernary(f32 v, f32 lo, f32 hi)
{
    return v < lo ? lo : (hi < v ? hi : v);
}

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

void UpdateScreenElementSlide(PalScreenElement* self)
{
    f32 now = *self->clock;
    s32 state = self->mode;
    switch (state) {
    case 2: {
        f32 len = self->vt->holdTime((ScreenElement*)self);
        if (len != 0.0f) {
            if (len <= now - self->since) {
                state = 3;
            }
        }
        break;
    }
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
    if (state == self->mode) {
        f32 e = self->blend;
        f32 s = D_eu_0027DAF0.x + e * (D_eu_0027DAF0.y + e * D_eu_0027DAF0.z);
        self->x = self->hiddenX + s * (self->shownX - self->hiddenX);
        self->y = self->hiddenY + s * (self->shownY - self->hiddenY);
        PlaceAnchoredScreenElements(self);
    }
    self->vt->setMode((ScreenElement*)self, state);
}
