// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the state is at 0x570 (US 0x260).
f32 GetScreenElementSlideInTime(PalScreenElement* self);

f32 GetBinocucomSlideInTime(PalBinocucomScreen* self)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
    case BINOCUCOM_STATE_TURRET_SIGHT:
        return 0.0f;
    case BINOCUCOM_STATE_FRAMED_CAPTION:
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
    default:
        return GetScreenElementSlideInTime(self);
    }
}
