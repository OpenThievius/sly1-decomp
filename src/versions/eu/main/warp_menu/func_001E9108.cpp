// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
#include "pal_language.h"
// PAL: calls SetMemoryCardDisplayMode(g, 1) before ApplyMemoryCardImage and handles a third button (Triangle), the language page, when more than one language is offered
extern void SetMemoryCardDisplayMode(MemoryCard* g, s32 a);

// Once a frame, from the main loop: the element stack reads the pad (the real one when routing bit
// 4 lets the menus have it) and reacts by its state, then hands the pad to the top element. On the
// title screen Start resumes the newest save (or starts a new game), Select opens the options and,
// when more than one language is on offer, Triangle the language page;
// in play Start (or a pulled-out pad) pauses and Select opens the map. The pause eases the game
// clock down and back up; a paused state with nothing left on the stack resumes play.
void UpdateElementStack(ElementStack* self)
{
    f32 sinceStateSet = g_gameClock.elapsed - self->stateTime;
    s32 nextState = self->state;
    PadRecord* pad;
    s32 resumeWhenEmpty;
    if (g_padRouting & PAD_ROUTING_CONTROLS) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    resumeWhenEmpty = 0;
    if (g_padSelectFlags & PAD_SELECT_LEVEL_LOAD) {
        if (0.1f < g_gameClock.time) {
            ClearPadSelectFlags(PAD_SELECT_LEVEL_LOAD);
        }
    }
    switch (self->state) {
    // Once the memory card dialogue comes up, the active object sub-group finishes.
    case ELEMENT_STACK_MEMORY_CARD: {
        s32 cardDialogShown = 0;
        if (g_pauseMenuMode == SCREEN_ELEMENT_MODE_HIDDEN) {
            s32 cardDisplay = g_memoryCard.displayMode;
            if (cardDisplay == 2 || (cardDisplay == 1 && g_memoryCard.state == 5)) {
                cardDialogShown = 1;
            }
        }
        if (cardDialogShown) {
            StartObjectSubGroupFinish((ObjectSubGroup*)FindActiveObjectSubGroup());
        }
        break;
    }
    // The title screen: Start resumes the newest save (or a new game), Select opens the options,
    // Triangle the language page.
    case ELEMENT_STACK_TITLE: {
        u32 pressed = pad->flags;
        if (pressed & PAD_BUTTON_START) {
            s32 newestSlots;
            ClearPadPressedBits(pad, PAD_BUTTON_START);
            newestSlots = g_memoryCard.newestSlotBits;
            g_memoryCard.saveSlotBits = newestSlots;
            if (newestSlots) {
                SetMemoryCardDisplayMode(&g_memoryCard, 1);
                ApplyMemoryCardImage(&g_memoryCard);
            } else {
                ResetGameProgress(g_saveData);
            }
            ResumeAtSavedLevel();
            nextState = self->state;
        } else if (pressed & PAD_BUTTON_SELECT) {
            ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
            nextState = self->state;
        } else if (g_languageCount >= 2 && (pressed & PAD_BUTTON_TRIANGLE)) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, 0x21);    // a page only PAL has; its title is on the disc
            nextState = self->state;
        }
        break;
    }
    // Play: Start (or a pad pulled out for 5 seconds of game time) pauses, Select opens the map
    // once there is one.
    case ELEMENT_STACK_PLAY: {
        if (g_padSelectFlags & PAD_SELECT_CONTROLS_ONLY) break;
        if (g_screenFade.mode) break;
        {
            u32 pressed = pad->flags;
            if ((pressed & PAD_BUTTON_START) || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_PAUSED);
                nextState = self->state;
                ClearPadPressedBits(pad, PAD_BUTTON_START);
            } else if ((pressed = pad->flags) & PAD_BUTTON_SELECT) {
                PalWarpPageList* map = (PalWarpPageList*)&g_mapScreenList;
                WarpPage* page = map->current;
                if (page == 0) break;
                if (page->mode) break;
                PushStackElement(self, (ScreenElement*)map);
                nextState = self->state;
                ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
            }
        }
        break;
    }
    // The game slows to a stop over 0.2 seconds, then stays paused.
    case ELEMENT_STACK_PAUSING:
        if (sinceStateSet <= 0.2f) {
            ApplyStackTimeScale(self, (0.2f - sinceStateSet) * 5.0f);
        } else {
            nextState = ELEMENT_STACK_PAUSED;
        }
        break;
    // The game speeds back up over 0.5 seconds after the pause menu closes.
    case ELEMENT_STACK_UNPAUSING:
        if (sinceStateSet <= 0.5f) {
            ApplyStackTimeScale(self, sinceStateSet + sinceStateSet);
        } else {
            nextState = ELEMENT_STACK_PLAY;
        }
        break;
    // Play resumes once every element is off the stack.
    case ELEMENT_STACK_SELECTION:
    case ELEMENT_STACK_PAUSED:
    case ELEMENT_STACK_WARP_MENU:
        resumeWhenEmpty = 1;
        break;
    case ELEMENT_STACK_SCREEN_FADE:
    default:
        break;
    }
    SetElementStackState(self, nextState);
    {
        ScreenElement* top = self->items[self->count - 1];
        if (top) {
            if (top->vt->handlePad) {
                top->vt->handlePad(top, pad);
            }
        } else if (resumeWhenEmpty) {
            SetElementStackState(self, ELEMENT_STACK_PLAY);
        }
    }
    StepDiscSectorCheck();
    UpdateScreenElements();
}
