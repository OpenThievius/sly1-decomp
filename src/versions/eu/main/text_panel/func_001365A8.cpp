// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the value is at 0x58C (US 0x300).
struct PalPercentClampStore {
    static void Set(PalCaptionBox* self, f32 x, f32 lo, f32 hi) {
        if (x < lo) x = lo;
        else if (hi < x) x = hi;
        self->value = x;
    }
};

void SetTextPanelValuePercent(PalCaptionBox* self, f32 value)
{
    PalPercentClampStore::Set(self, value * 0.01f, 0.0f, 1.0f);
}
