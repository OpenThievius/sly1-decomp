// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the pause menu's open flag and first layer's page are at 0x56C and 0x578 (US 0x25C, 0x268).

void UpdateMemoryCard(MemoryCard* self)
{
    if (IsBackgroundJobRunning(&g_backgroundJob) != 0) return;
    if (self->state == self->targetState) {
        if (self->nextPollTime <= g_gameClock.elapsed)
            StartBackgroundJob(&g_backgroundJob, (void*)PollMemoryCard, self);
    } else {
        SetMemoryCardState(self, self->targetState);
    }
    if (IsBackgroundJobRunning(&g_backgroundJob) != 0) return;
    if (self->displayMode == 1 && g_gameClock.elapsed - self->stateTime >= 0.3f) {
        if (self->saveSlotBits != 0) {
            if (self->state != 5) SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_REMOVED);
        } else if (((PalPauseMenu*)&g_pauseMenuElement)->open != 0 && ((PalPauseMenu*)&g_pauseMenuElement)->want[0] == 0x11) {
            if (self->state != 5) SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE);
        } else {
            switch (self->state) {
            case 1: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NO_MEMORY_CARD); break;
            case 2: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_UNFORMATTED); break;
            case 3: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NO_SAVE_FILE); break;
            case 4: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_FULL); break;
            }
        }
    }
}
