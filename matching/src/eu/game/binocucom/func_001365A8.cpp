// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: targetZoom is at 0x58C (US 0x300).
struct PalTargetZoomStore {
    static void Set(PalBinocucomScreen* self, f32 x, f32 lo, f32 hi) {
        if (x < lo) x = lo;
        else if (hi < x) x = hi;
        self->targetZoom = x;
    }
};

void SetBinocucomTargetZoomPercent(PalBinocucomScreen* self, f32 percent)
{
    PalTargetZoomStore::Set(self, percent * 0.01f, 0.0f, 1.0f);
}
