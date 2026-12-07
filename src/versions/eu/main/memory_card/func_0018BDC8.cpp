// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the pause menu's open flag and first layer's page are at 0x56C and 0x578 (US 0x25C, 0x268).

// The memory card object's per-frame update: while no background job runs it moves to the target
// state (SetMemoryCardState) or, at the next poll time, starts a card poll job. While the pause menu
// wants card reports, a moment after the state was entered, it opens the card dialog page for the
// state: the card was removed while a save slot is in use, a card with the save is wanted for the
// Load Game page, or no card, unformatted, no save file or full. (Layer 1 is the pause menu's card
// dialog layer.)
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
    if (self->displayMode == MEMORY_CARD_DISPLAY_REPORT && g_gameClock.elapsed - self->stateTime >= MEMORY_CARD_PAGE_DELAY) {
        if (self->saveSlotBits != 0) {
            if (self->state != MEMORY_CARD_STATE_SLOTS_LOADED) SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_REMOVED);
        } else if (((PalPauseMenu*)&g_pauseMenuElement)->open != 0 && ((PalPauseMenu*)&g_pauseMenuElement)->want[0] == PAUSE_MENU_PAGE_LOAD_GAME) {
            if (self->state != MEMORY_CARD_STATE_SLOTS_LOADED) SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE);
        } else {
            switch (self->state) {
            case MEMORY_CARD_STATE_NO_CARD: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NO_MEMORY_CARD); break;
            case MEMORY_CARD_STATE_UNFORMATTED: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_UNFORMATTED); break;
            case MEMORY_CARD_STATE_FORMATTED: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NO_SAVE_FILE); break;
            case MEMORY_CARD_STATE_FULL: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_FULL); break;
            }
        }
    }
}
