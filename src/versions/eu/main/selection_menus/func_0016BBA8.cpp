// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Input of the movie selector: close, play the cursor's movie, or move the cursor around the 4x4
// grid. PAL definition: same code as US, the cursor at 0x570 (PalMovieSelector).
void HandleMovieSelectorInput(PalMovieSelector* self, PadRecord* pad)
{
    s32 stepX;
    s32 stepY;

    // Close, or play the cursor's movie.
    if ((pad->flags & MOVIE_SELECTOR_CLOSE_BUTTONS) != 0
        || (pad->connectionMode == PAD_CONNECTION_NONE && PAD_IDLE_CLOSE_TIME <= g_gameClock.time)) {
        ClearPadPressedBits(pad, MOVIE_SELECTOR_CLOSE_BUTTONS);
        PopStackElement(&g_elementStack);
        return;
    }
    if ((pad->flags & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        if (IsMovieUnlocked(self->cursor) != 0) {
            QueueMovieByIndex(self->cursor);
            return;
        }
        StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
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
        s32 cursor = self->cursor;
        s32 row = cursor / MOVIE_GRID_SIDE;
        s32 column = cursor % MOVIE_GRID_SIDE;
        if (stepX < 0 && column == 0)
            stepY = -1;
        if (stepX > 0 && column == MOVIE_GRID_SIDE - 1)
            stepY = 1;
        // Add a whole side first so that a step of -1 stays positive before the modulo.
        s32 rowStep = stepY + MOVIE_GRID_SIDE;
        s32 columnStep = stepX + MOVIE_GRID_SIDE;
        row = (row + rowStep) % MOVIE_GRID_SIDE;
        column = (column + columnStep) % MOVIE_GRID_SIDE;
        self->cursor = row * MOVIE_GRID_SIDE + column;
    }
    StartSoundEffect(SOUND_EFFECT_MENU_MOVE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}
