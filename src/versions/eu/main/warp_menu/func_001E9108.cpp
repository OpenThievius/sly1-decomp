// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: calls SetMemoryCardDisplayMode(g, 1) before ApplyMemoryCardImage and handles a third button (0x10) when D_eu_002636EC >= 2
extern s32 D_eu_002636EC;
extern void SetMemoryCardDisplayMode(MemoryCard* g, s32 a);

// Per-frame input of the screen element stack, as US's; on PAL's title screen Triangle opens the
// language page when more than one language is on offer.
void UpdateElementStack(ElementStack* obj)
{
    f32 d = g_gameClock.elapsed - obj->stateTime;
    s32 nextState = obj->state;
    PadRecord* pad;
    s32 resumeWhenEmpty;
    if (g_padRouting & 4) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    resumeWhenEmpty = 0;
    if (g_padSelectFlags & 0x80) {
        if (0.1f < g_gameClock.time) {
            ClearPadSelectFlags(0x80);
        }
    }
    switch (obj->state) {
    // State 0: once the memory card dialogue comes up, the active object sub-group finishes.
    case 0: {
        s32 cardDialogShown = 0;
        if (D_002701B8 == 0) {
            s32 m = g_memoryCard.displayMode;
            if (m == 2 || (m == 1 && g_memoryCard.state == 5)) {
                cardDialogShown = 1;
            }
        }
        if (cardDialogShown) {
            StartObjectSubGroupFinish((ObjectSubGroup*)FindActiveObjectSubGroup());
        }
        break;
    }
    // State 1, the title screen: Start resumes the newest save (or a new game), Select opens the
    // options, Triangle the language page.
    case 1: {
        u32 v = pad->flags;
        if (v & 0x800) {
            s32 t;
            ClearPadPressedBits(pad, 0x800);
            t = g_memoryCard.newestSlotBits;
            g_memoryCard.saveSlotBits = t;
            if (t) {
                SetMemoryCardDisplayMode(&g_memoryCard, 1);
                ApplyMemoryCardImage(&g_memoryCard);
            } else {
                ResetGameProgress(g_saveData);
            }
            ResumeAtSavedLevel();
            nextState = obj->state;
        } else if (v & 0x100) {
            ClearPadPressedBits(pad, 0x100);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
            nextState = obj->state;
        } else if (D_eu_002636EC >= 2 && (v & 0x10)) {
            ClearPadPressedBits(pad, 0x10);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, 0x21);    // a page only PAL has; its title is on the disc
            nextState = obj->state;
        }
        break;
    }
    // State 3, play: Start (or a pad pulled out) pauses, Select opens the map once there is one.
    case 3: {
        if (g_padSelectFlags & 2) break;
        if (g_screenFade.mode) break;
        {
            u32 v = pad->flags;
            if ((v & 0x800) || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_PAUSED);
                nextState = obj->state;
                ClearPadPressedBits(pad, 0x800);
            } else if ((v = pad->flags) & 0x100) {
                PalWarpPageList* g2 = (PalWarpPageList*)&g_mapScreenList;
                WarpPage* x = g2->current;
                if (x == 0) break;
                if (x->mode) break;
                PushStackElement(obj, (ScreenElement*)g2);
                nextState = obj->state;
                ClearPadPressedBits(pad, 0x100);
            }
        }
        break;
    }
    // State 4: the game slows to a stop over 0.2 seconds, then stays paused (5).
    case 4:
        if (d <= 0.2f) {
            ApplyStackTimeScale(obj, (0.2f - d) * 5.0f);
        } else {
            nextState = 5;
        }
        break;
    // State 6: the game speeds back up over 0.5 seconds after the pause menu closes.
    case 6:
        if (d <= 0.5f) {
            ApplyStackTimeScale(obj, d + d);
        } else {
            nextState = 3;
        }
        break;
    // Paused states: play resumes once every element is off the stack.
    case 2:
    case 5:
    case 7:
        resumeWhenEmpty = 1;
        break;
    case 8:
    default:
        break;
    }
    SetElementStackState(obj, nextState);
    {
        ScreenElement* e = obj->items[obj->count - 1];
        if (e) {
            if (e->vt->handlePad) {
                e->vt->handlePad(e, pad);
            }
        } else if (resumeWhenEmpty) {
            SetElementStackState(obj, 3);
        }
    }
    StepDiscSectorCheck();
    UpdateScreenElements();
}
