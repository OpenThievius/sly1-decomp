// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the page is at +0x570, a case 33 (same as case 0) is added, and the two floats are PAL's own D_eu_0026BB38/3C.
extern f32 D_eu_0026BB38; // PAL's g_screenAdjustSavedX
extern f32 D_eu_0026BB3C; // PAL's g_screenAdjustSavedY
#define PAL_PAUSE_MENU_PAGE_LANGUAGE 0x21 // PAL's own page: the languages, then "Back"

// Backs out of the page on view, as US's; the language page closes the menu.
void CancelPauseMenuPage(PalPauseMenu* self)
{
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        break;
    case PAUSE_MENU_PAGE_OPTIONS:
        if (g_elementStack.resumeState == ELEMENT_STACK_TITLE || g_elementStack.resumeState == ELEMENT_STACK_SELECTION) {
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            break;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
        break;
    // Screen position: put the picture back where it was when the page opened (both DISPLAY
    // registers get the saved x, then the saved y).
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        DisplayPositionRegs* regs = &g_displayRegisters;
        s32 savedX = ConvertFloatToU32(D_eu_0026BB38);
        DisplayReg64 displayB = regs->displayRegB;
        DisplayReg32 displayA = regs->displayRegA;
        displayB.lo = savedX;
        displayA.lo = savedX;
        regs->displayRegB = displayB;
        regs->displayRegA = displayA;
        s32 savedY = ConvertFloatToU32(D_eu_0026BB3C);
        displayB.mid = savedY;
        displayA.mid = savedY;
        regs->displayRegB = displayB;
        regs->displayRegA = displayA;
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        break;
    }
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
        break;
    // The language page closes the menu.
    case PAL_PAUSE_MENU_PAGE_LANGUAGE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        break;
    case PAUSE_MENU_PAGE_GAME_SAVED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        break;
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
    case PAUSE_MENU_PAGE_CONTROLS:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        break;
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        break;
    }
}
