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
    if (D_00272420 != 0) {
        return;
    }
    if (g_activeStepSequence != 0) {
        return;
    }
    // A pending step sequence starts first (saving to the memory card for the first one).
    CurrentPlacedObject* o = (CurrentPlacedObject*)self->node;
    StateWalker* p = o->walkers[0].walker;
    if (o->pendingSequence != 0) {
        if (o->pendingSequence == o->sequences[0]) {
            StartMemoryCardSave(&g_memoryCard);
        }
        ChooseStepSequenceState((StepSequence*)o->pendingSequence);
        o->pendingSequence = 0;
    }
    ShowCurrentObjectCaptions(o);
    // Confirmed and arrived (or 0.3 s on): the movie selector for choice 0, the episode's level
    // list otherwise.
    f32 delay = 0.3f;
    if (o->keyIndex == 1 && (p->currentEntry == p->index || delay <= g_gameClock.time - o->choiceTime)) {
        s32 idx = o->choice;
        if (idx == 0) {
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
        list->current = list->nodes[idx];
        PushStackElement(&g_elementStack, &g_mapScreenList);
        return;
    }
    // Arrived: the pause menu, confirming the choice, or moving it.
    if (p->currentEntry != p->index) {
        return;
    }
    if ((pad->flags & 0x800) || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
        ClearPadPressedBits(pad, 0x800);
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
        return;
    }
    if ((pad->flags & 0x140) != 0) {
        ClearPadPressedBits(pad, 0x140);
        ConfirmCurrentObjectChoice(o);
        return;
    }
    MoveCurrentObjectChoice(o, pad);
}
