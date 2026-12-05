// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Opens or closes the movie selector (SetMovieSelectorOpen in selection_menus.cpp). PAL: the
// selector's open flag and cursor are at 0x56C and 0x570 (US 0x25C, 0x260).

void SetMovieSelectorOpen(PalMovieSelector* self, s32 open)
{
    if ((open != 0) != (self->open == 0)) {
        return;
    }
    if (open != 0) {
        s32 movie = MOVIE_COUNT - 1;
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
        self->vt->show((ScreenElement*)self);
        // As US: the cursor lands on the last movie when it is unlocked, and on movie 0 otherwise.
        s32 mask = IsMovieUnlocked(MOVIE_COUNT - 1);
        GameProgress* progress = g_saveData;
        for (; movie > 0; movie--) {
            if (progress->unlockedMovies & mask) {
                break;
            }
            mask >>= 1;
        }
        self->cursor = movie;
    } else {
        ClearPadSelectFlags(PAD_SELECT_MENU);
        self->vt->hide((ScreenElement*)self);
    }
    self->open = open;
}
