// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's per-frame step of a counter caption (the fields 0x310 later): moves the shown value toward
// its target, fires the callback on arrival, refreshes the text and its size, measured through
// PAL's reader of the 16-bit text.
extern f32 D_eu_00262B60;

void UpdateScreenElementSlide(PalScreenElement* self);
void FormatCounterCaption(PalCounterCaption* self);
void InitWideTextReader(PalTextReader* out, u16* text, Font* font, s32 zero);
f32 SumTextWidth(PalTextReader* reader);
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);

void UpdateCounterCaption(PalCounterCaption* self)
{
    PalTextReader loc;
    f32 frac;
    s32 n;
    s32 first;
    s32* p;

    UpdateScreenElementSlide(self);
    p = self->target;
    // Count the shown value toward the target at the rate, carrying the fraction between frames
    if (self->shown == *p) {
        return;
    }
    if (self->shown >= 0) {
        frac = D_eu_00262B60 * self->rate + self->fraction;
        n = (s32)frac;
        self->fraction = frac - (f32)n;
        first = *self->target;
        if (first < self->shown) {
            s32 lo = self->shown - n;
            self->shown = first < lo ? lo : first;
        } else {
            s32 hi = self->shown + n;
            self->shown = hi < first ? hi : first;
        }
    } else {
        self->shown = *p;
    }
    // Arrived: call the done callback once, then rebuild the text and size
    if (self->shown == *self->target && self->onDone != 0) {
        self->onDone(self->doneArg);
        self->onDone = 0;
        self->doneArg = 0;
    }
    FormatCounterCaption(self);
    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        InitWideTextReader(&loc, &self->text[0], self->font, 0);
        f32 x = SumTextWidth(&loc);
        f32 y = (f32)self->font->height * self->font->sy;
        SetScreenElementSize(self, x, y);
        PopFontScale(self->font);
    } else {
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}
