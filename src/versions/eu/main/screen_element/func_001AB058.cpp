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
    UpdateScreenElementSlide(self);
    s32* target = self->target;
    // Count the shown value toward the target at the rate, carrying the fraction between frames
    if (self->shown == *target) {
        return;
    }
    if (self->shown >= 0) {
        f32 counted = D_eu_00262B60 * self->rate + self->fraction;
        s32 whole = (s32)counted;
        self->fraction = counted - (f32)whole;
        s32 goal = *self->target;
        if (goal < self->shown) {
            s32 down = self->shown - whole;
            self->shown = goal < down ? down : goal;
        } else {
            s32 up = self->shown + whole;
            self->shown = up < goal ? up : goal;
        }
    } else {
        self->shown = *target;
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
        PalTextReader reader;
        InitWideTextReader(&reader, self->text, self->font, 0);
        f32 width = SumTextWidth(&reader);
        f32 height = (f32)self->font->height * self->font->sy;
        SetScreenElementSize(self, width, height);
        PopFontScale(self->font);
    } else {
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}
