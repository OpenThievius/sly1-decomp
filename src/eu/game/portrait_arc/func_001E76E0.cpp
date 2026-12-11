// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's object has its fields at 0x528, 0x560 and 0x578, and the height is 126.30508 where US has 125.4.

// Sets the arc's screen element mode. Coming out of hidden it takes its place and size: 640 by
// 360 in a cutscene caption (between the letterbox bars [inference]), otherwise 160 by 126.3
// raised by 20. Shown outside a cutscene caption it starts gone (the phase reset first so the
// change takes).
void SetArcMode(PalPortraitArc* self, s32 mode)
{
    s32 oldMode = self->mode;
    SetScreenElementMode((ScreenElement*)self, mode);
    if (oldMode == mode) return;
    if (oldMode == SCREEN_ELEMENT_MODE_HIDDEN) {
        if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            self->place->dy = 0.0f;
            SetScreenElementSize((ScreenElement*)self, 640.0f, 360.0f);
        } else {
            self->place->dy = -20.0f;
            SetScreenElementSize((ScreenElement*)self, 160.0f, 126.305086f);
        }
    }
    if (mode != SCREEN_ELEMENT_MODE_SHOWN) return;
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) return;
    self->phase = -1;
    SetArcPhase(self, ARC_PHASE_GONE);
}
