// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Opens or closes the movie selector, putting the cursor on the last movie unlocked. PAL: the
// selector's open flag and cursor are at 0x56C and 0x570 (US 0x25C, 0x260).

void SetMovieSelectorOpen(PalMovieSelector* self, s32 flag)
{
    if ((flag != 0) != (self->open == 0)) {
        return;
    }
    if (flag != 0) {
        s32 bit = MOVIE_COUNT - 1;
        SetPadSelectFlags(1);
        ResetPadStepRepeat(&g_padRecord);
        self->vt->show((ScreenElement*)self);
        s32 mask = IsMovieUnlocked(MOVIE_COUNT - 1);
        GameProgress* g = g_saveData;
        for (; bit > 0; bit--) {
            if (g->unlockedMovies & mask) {
                break;
            }
            mask >>= 1;
        }
        self->cursor = bit;
    } else {
        ClearPadSelectFlags(1);
        self->vt->hide((ScreenElement*)self);
    }
    self->open = flag;
}
