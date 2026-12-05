// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's phase and target at 0x578/0x580 and the Binocucom screen's state at 0x570; calls PAL's func_eu_001AB238 where US calls vtable slot 8.
void SetScreenElementByteText(void* self, s32 v);

// Sets the object the arc points at. When the Binocucom screen shows a cutscene caption (state 4) the arc is retargeted at
// once: with a target it goes to phase 1 and fades up, without one it goes to phase 3 and clears
// its special object.
void SetArcTarget(PalHeldItemSparkle* self, void* value)
{
    if (value == self->target) return;
    if (self->target == 0) {
        SetScreenElementByteText(&g_binocucomScreen, 0);
    }
    self->target = value;
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        ApplyArcTarget(self);
        if (self->target != 0) {
            self->vt->setMode((ScreenElement*)self, 2);
            SetArcPhase(self, 1);
            SetArcFade(self, 0);
        } else {
            self->vt->setMode((ScreenElement*)self, 0);
            SetArcPhase(self, 3);
            SetArcFade(self, 0);
            SetArcSpecialObject(self, 0);
        }
    } else {
        s32 st = self->phase;
        if (st >= 2) return;
        if (st < 0) return;
        SetArcPhase(self, 2);
    }
}
