// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (not 0x324) and the count caption's target and limit
// at 0x574 and 0x578 (not 0x264 and 0x268).
// The intro's sequence is stored through a packed view (an unaligned swl/swr store), as US stores it
// through PtrP.
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; void* sequence; };

// ShowPairSequence with PAL's Binocucom screen.
static inline void ShowPalPairSequence(PairController* self, s32 sequenceId)
{
    void* sequence = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, sequenceId, 0);
    self->link = (StepSequence*)sequence;
    if (sequence) {
        ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

// Switches the controller's state (nothing if unchanged), noting when and dropping its link. The
// intro shows its sequence (entry variants 0 to 2, unless the level's f14 is set); play points the
// count caption at the finished count and the spawn limit and makes the controller the world's
// active follower; a success shows its sequence, sends every active paired object to its success
// graph and resets the assist level; a failure shows its sequence, sends the paired objects not
// holding their partner to their failure graph and raises the assist level; the try-again state
// opens the pause menu's try-again page; done makes the walker collider exit the level and hides
// the button hint.
void SetPairControllerState(PairController* self, s32 state)
{
    PairedObject* paired;
    ListFrame frame;  // never used: retail's frame has room for it
    if (self->state == state) return;
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    self->link = 0;
    switch (state) {
    case PAIR_STATE_WAIT_WALKER:
        break;
    case PAIR_STATE_INTRO: {
        if (self->entryVariant < 3) {
            if (self->entryVariant >= 0) {
                if (g_currentLevel->f14) {
                    self->link = 0;
                } else {
                    self->link = (StepSequence*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, PAIR_SEQUENCE_INTRO, 0);
                }
            }
        }
        void* sequence = self->link;
        if (sequence) {
            ((PalBinocucomScreenPacked*)&g_binocucomScreen)->sequence = sequence;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        break;
    }
    case PAIR_STATE_PLAYING: {
        ((PalCounterCaption*)&g_pairControllerCountCaption)->target = &self->finishedCount;
        ((PalCounterCaption*)&g_pairControllerCountCaption)->limit = &self->spawnLimit;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case PAIR_STATE_SUCCEEDED:
        ShowPalPairSequence(self, PAIR_SEQUENCE_SUCCESS);
        for (paired = self->activeSecondsHead; paired; paired = paired->nextActive) SetPairedState(paired, PAIRED_GRAPH_ALL);
        ResetAssist(&g_assistController);
        break;
    case PAIR_STATE_FAILED:
        ShowPalPairSequence(self, PAIR_SEQUENCE_FAILURE);
        for (paired = self->activeSecondsHead; paired; paired = paired->nextActive) {
            BaseObject* partner = (BaseObject*)paired->partner;
            if (partner == 0 || partner->parent != paired) SetPairedState(paired, PAIRED_GRAPH_UNPAIRED);
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case PAIR_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage((PauseMenu*)&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_TRY_AGAIN_2);
        break;
    case PAIR_STATE_DONE:
        SetWalkerColliderState((WalkerCollider*)self->watchedObject, WALKER_STATE_EXITING);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}
