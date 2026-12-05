// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Input of the selection caption (HandleSelectionCaptionInput in selection_menus.cpp). PAL: the
// caption's mode, object and sound sit 0x310 further on than in US (PalObjectScreenCaption), as do
// the movie selector's and the map screen list's; the object's own fields do not move.

void HandleSelectionCaptionInput(PalObjectScreenCaption* self, PadRecord* pad)
{
    if (self->node == 0) {
        return;
    }
    if (((CurrentPlacedObject*)self->node)->walkers[0].walker == 0) {
        return;
    }
    // Keep the voice stream fed while it plays.
    if (self->sound != 0) {
        if (CheckStreamVoicePending() != 0) {
            PollIopCommands();
        }
        self->sound = HasStreamVoice();
    }
    if (g_letterboxMode != 0) {
        return;
    }
    if (g_activeStepSequence != 0) {
        return;
    }
    // A pending step sequence starts first (saving to the memory card for the first one).
    CurrentPlacedObject* hideout = (CurrentPlacedObject*)self->node;
    StateWalker* walker = hideout->walkers[0].walker;
    if (hideout->pendingSequence != 0) {
        if (hideout->pendingSequence == hideout->sequences[0]) {
            StartMemoryCardSave(&g_memoryCard);
        }
        ChooseStepSequenceState((StepSequence*)hideout->pendingSequence);
        hideout->pendingSequence = 0;
    }
    ShowCurrentObjectCaptions(hideout);
    // Confirmed and arrived (or 0.3 s on): the movie selector for Bentley, the episode's level
    // list otherwise.
    f32 arriveTimeout = 0.3f;
    if (hideout->keyIndex == CHOICE_KEY_CONFIRMED
        && (walker->currentEntry == walker->index || arriveTimeout <= g_gameClock.time - hideout->choiceTime)) {
        s32 choice = hideout->choice;
        if (choice == CHOICE_MOVIES) {
            if (((PalMovieSelector*)&g_movieSelector)->mode != 0) {
                return;
            }
            PushStackElement(&g_elementStack, &g_movieSelector);
            return;
        }
        PalWarpPageList* list = (PalWarpPageList*)&g_mapScreenList;
        if (list->mode != 0) {
            return;
        }
        list->current = list->nodes[choice];
        PushStackElement(&g_elementStack, &g_mapScreenList);
        return;
    }
    // Arrived: the pause menu, confirming the choice, or moving it.
    if (walker->currentEntry != walker->index) {
        return;
    }
    if ((pad->flags & PAD_BUTTON_START)
        || (pad->connectionMode == PAD_CONNECTION_NONE && PAD_IDLE_CLOSE_TIME <= g_gameClock.time)) {
        ClearPadPressedBits(pad, PAD_BUTTON_START);
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
        return;
    }
    if ((pad->flags & SELECTION_CONFIRM_BUTTONS) != 0) {
        ClearPadPressedBits(pad, SELECTION_CONFIRM_BUTTONS);
        ConfirmCurrentObjectChoice(hideout);
        return;
    }
    MoveCurrentObjectChoice(hideout, pad);
}
