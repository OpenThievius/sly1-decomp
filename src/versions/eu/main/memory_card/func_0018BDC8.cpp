// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the pause menu's open flag and first layer's page are at 0x56C and 0x578 (US 0x25C, 0x268).

// The memory card object's per-frame update: while no background job runs it moves to the target
// state (SetMemoryCardState) or, at the next poll time, starts a card poll job. In display mode 1,
// 0.3 s after the state was entered, it puts the pause menu on the page for that state (pages 3, 4,
// 7 and 10 for states 1 to 4, or 0x15 and 0x20 while saving or in an error).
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
