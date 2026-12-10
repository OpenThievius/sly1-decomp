// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the list's mode, page and scales are at 0x560, 0x570, 0x58C and 0x590 (US 0x250, 0x260, 0x27C, 0x280).

// Slot 4 (handlePad): the map's input while it is open on a page, as US's.
void HandleWarpMenuInput(PalWarpPageList* self, PadRecord* pad)
{
    s32 place[2];   // the cursor entry's episode and level
    s32 available;
    s32 stepX;
    s32 stepY;

    if (self->current == 0) return;
    if (self->current->mode != WARP_PAGE_BROWSING) return;
    if (self->current->warpChosen != 0) return;
    if ((pad->flags & WARP_MENU_BACK_BUTTONS) != 0 || pad->connectionMode == 1) {
        PopStackElement(&g_elementStack);
        ClearPadPressedBits(&g_padRecord, WARP_MENU_BACK_BUTTONS);
        return;
    }
    if (self->mode != self->current->mode) return;

    available = IsWarpEntryAvailable(self->current, self->current->cursor, &place[0], &place[1]);
    stepX = GetPadHorizontalStep(pad);
    stepY = GetPadVerticalStep(pad);
    pad->nextStepTimeX = g_gameClock.elapsed + pad->stepDelayX;
    pad->nextStepTimeY = g_gameClock.elapsed + pad->stepDelayY;

    if (stepY < 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_UP);
    } else if (stepY > 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_DOWN);
    } else if (stepX < 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_LEFT);
    } else if (stepX > 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_RIGHT);
    } else if ((pad->flags & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_CROSS);
        if (self->current->cursor != GetCurrentWarpEntry()) {
            if (available != 0) {
                IdentityKey* levelKey = (IdentityKey*)LookupLevelInfo((place[0] << 8) | place[1]);
                self->current->warpChosen = 1;
                PopStackElement(&g_elementStack);
                StartLevelFade(levelKey, -1, SCREEN_FADE_STYLE_MAP);
            } else {
                StartSoundEffect(WARP_SOUND_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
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
