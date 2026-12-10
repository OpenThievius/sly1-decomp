// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's phase and target at 0x578/0x580 and the Binocucom screen's state at 0x570; calls PAL's func_eu_001AB238 where US calls vtable slot 8.
void SetScreenElementByteText(void* self, s32 v);

// Sets the object the arc points at (a first target clears the Binocucom screen's text). In a
// cutscene caption the arc takes hold of it at once: shown and full with a target, hidden and
// gone without one (its special object let go too), fading in either way. Otherwise a growing or
// full arc shrinks, and takes hold once gone (SetArcPhase).
void SetArcTarget(PalHeldItemSparkle* self, void* target)
{
    if (target == self->target) return;
    if (self->target == 0) {
        SetScreenElementByteText(&g_binocucomScreen, 0);
    }
    self->target = (IdLinkedObject*)target;
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        ApplyArcTarget(self);
        if (self->target != 0) {
            self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SHOWN);
            SetArcPhase(self, ARC_PHASE_FULL);
            SetArcFade(self, ARC_FADE_IN);
        } else {
            self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_HIDDEN);
            SetArcPhase(self, ARC_PHASE_GONE);
            SetArcFade(self, ARC_FADE_IN);
            SetArcSpecialObject(self, 0);
        }
    } else {
        s32 phase = self->phase;
        // Only a growing or full arc shrinks (one condition, or a ==/|| test, reorders the branches)
        if (phase >= ARC_PHASE_SHRINKING) return;
        if (phase < ARC_PHASE_GROWING) return;
        SetArcPhase(self, ARC_PHASE_SHRINKING);
    }
}
