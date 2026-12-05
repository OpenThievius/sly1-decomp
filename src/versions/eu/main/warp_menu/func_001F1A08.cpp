// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the list's mode, page and scales are at 0x560, 0x570, 0x58C and 0x590 (US 0x250, 0x260, 0x27C, 0x280).

// Slot 4 (handlePad): the map's input while it is open on a page, as US's.
void HandleWarpMenuInput(PalWarpPageList* self, PadRecord* t)
{
    s32 loc[2];
    s32 available;
    s32 stepX;
    s32 stepY;

    if (self->current == 0) return;
    if (self->current->mode != 2) return;
    if (self->current->warpChosen != 0) return;
    if ((t->flags & 0x910) != 0 || t->connectionMode == 1) {
        PopStackElement(&g_elementStack);
        ClearPadPressedBits(&g_padRecord, 0x910);
        return;
    }
    if (self->mode != self->current->mode) return;

    available = IsWarpEntryAvailable(self->current, self->current->cursor, &loc[0], &loc[1]);
    stepX = GetPadHorizontalStep(t);
    stepY = GetPadVerticalStep(t);
    t->nextStepTimeX = g_gameClock.elapsed + t->stepDelayX;
    t->nextStepTimeY = g_gameClock.elapsed + t->stepDelayY;

    if (stepY < 0) {
        MoveWarpCursor(self->current, 0);
    } else if (stepY > 0) {
        MoveWarpCursor(self->current, 1);
    } else if (stepX < 0) {
        MoveWarpCursor(self->current, 2);
    } else if (stepX > 0) {
        MoveWarpCursor(self->current, 3);
    } else if ((t->flags & 0x40) != 0) {
        ClearPadPressedBits(&g_padRecord, 0x40);
        if (self->current->cursor != GetCurrentWarpEntry()) {
            if (available != 0) {
                IdentityKey* v = (IdentityKey*)LookupLevelInfo((loc[0] << 8) | loc[1]);
                self->current->warpChosen = 1;
                PopStackElement(&g_elementStack);
                StartLevelFade(v, -1, SCREEN_FADE_STYLE_MAP);
            } else {
                StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        } else {
            PopStackElement(&g_elementStack);
        }
    }

    if (available != 0) {
        self->scaleTarget = 1.0f;
    } else {
        self->scaleTarget = g_scaleTargetSmall;
    }
    self->scale = ApproachValueWithRamp(self->scale, self->scaleTarget, g_gameClock.step, (RampProfile*)g_warpLevelRampKind2, 0);
}
