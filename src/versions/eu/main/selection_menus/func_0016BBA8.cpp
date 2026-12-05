// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Input of the movie selector: close, play the cursor's movie, or move the cursor around the 4x4
// grid. PAL definition: same code as US, the cursor at 0x570 (PalMovieSelector).
void HandleMovieSelectorInput(PalMovieSelector* self, PadRecord* pad)
{
    s32 stepX;
    s32 stepY;

    // Close, or play the cursor's movie.
    if ((pad->flags & 0x9B0) != 0 || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
        ClearPadPressedBits(pad, 0x9B0);
        PopStackElement(&g_elementStack);
        return;
    }
    if ((pad->flags & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        if (IsMovieUnlocked(self->cursor) != 0) {
            QueueMovieByIndex(self->cursor);
            return;
        }
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    // Move the cursor; stepping off a row's end moves to the next or previous row.
    stepX = GetPadHorizontalStep(pad);
    stepY = GetPadVerticalStep(pad);
    if (stepX == 0 && stepY == 0) {
        return;
    }
    pad->nextStepTimeX = g_gameClock.elapsed + pad->stepDelayX;
    pad->nextStepTimeY = g_gameClock.elapsed + pad->stepDelayY;

    {
        s32 n = self->cursor;
        s32 q = n / 4;
        s32 r = n % 4;
        if (stepX < 0 && r == 0)
            stepY = -1;
        if (stepX > 0 && r == 3)
            stepY = 1;
        s32 dy = stepY + 4;
        s32 dx = stepX + 4;
        q = (q + dy) % 4;
        r = (r + dx) % 4;
        self->cursor = q * 4 + r;
    }
    StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}
