// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the pause menu's stage is at 0x58C (not 0x27C) and the cycling glyph's flag at 0x570 (not 0x260).

// When a save is wanted (saveSlot), either opens the pause menu's page 0x14 when the save option bit
// 0x100 is not set, or starts SaveGameToMemoryCardSlot as a background job and shows the cycling
// glyph.
void StartMemoryCardSave(MemoryCard* self)
{
    if (self->saveSlotBits != 0) {
        if ((g_saveData->optionFlags & 0x100) == 0) {
            ((PalPauseMenu*)&g_pauseMenuElement)->stage = -1;
            SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
        } else {
            StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, self);
            PalCyclingGlyphElement* obj = (PalCyclingGlyphElement*)&g_cyclingGlyphElement;
            ((S32P*)&obj->flag)->v = 0;
            obj->vt->show((ScreenElement*)obj);
        }
    }
}
