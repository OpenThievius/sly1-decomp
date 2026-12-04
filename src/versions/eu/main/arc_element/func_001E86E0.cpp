// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's phase and target at 0x578/0x580 and the caption box's state at 0x570; calls PAL's func_eu_001AB238 where US calls vtable slot 8.
void SetScreenElementByteText(void* self, s32 v);

void SetArcTarget(PalHeldItemSparkle* self, void* value)
{
    if (value == self->target) return;
    if (self->target == 0) {
        SetScreenElementByteText(&g_typedTextCaptionBox, 0);
    }
    self->target = value;
    if (((PalCaptionBox*)&g_typedTextCaptionBox)->state == 4) {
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
