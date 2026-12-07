// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the pause menu's stage is at 0x58C (not 0x27C) and the cycling glyph's flag at 0x570 (not 0x260).

// When a save slot is in use: the first time, opens the pause menu's autosave notice; once the
// player has seen it, starts SaveGameToMemoryCardSlot as a background job and shows the cycling
// saving glyph. (Layer 1 is the pause menu's card dialog layer.)
void StartMemoryCardSave(MemoryCard* self)
{
    if (self->saveSlotBits != 0) {
        if ((g_saveData->optionFlags & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) == 0) {
            ((PalPauseMenu*)&g_pauseMenuElement)->stage = -1;
            SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
        } else {
            StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, self);
            PalCyclingGlyphElement* glyph = (PalCyclingGlyphElement*)&g_cyclingGlyphElement;
            ((S32P*)&glyph->flag)->v = 0;
            glyph->vt->show((ScreenElement*)glyph);
        }
    }
}
