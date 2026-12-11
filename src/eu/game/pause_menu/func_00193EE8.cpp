// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL keeps the sound at 0x598 and has a case for the autosave notice that calls
// GetLoadedKeyRecord(PAL_AUTOSAVE_VOICE_RECORD) and stores HasStreamVoice().
s32 HasStreamVoice(void);
void OpenKeyRecord(KeyRecord* self);
const char* GetLoadedKeyRecord(u32 i);
#define PAL_AUTOSAVE_VOICE_RECORD 6   // the loaded key record of the autosave notice's voice line

// Handles leaving page `from` for page `to`, as US's; PAL starts the autosave notice's voice
// line here, from loaded key record 6.
void ChangePauseMenuPage(PauseMenu* self, s32 from, s32 to)
{
    if (from == to) {
        return;
    }
    if (self->sound != 0) {
        StopStreamVoice();
        self->sound = 0;
    }
    // Leaving the save, new or load page.
    switch (from) {
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
    switch (to) {
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        SetScreenElementHoldTime(&g_buttonHintElement, 0.0f);
        SetScreenElementScale(&g_buttonHintElement, 0.6f);
        break;
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        if (HasStreamVoice() != 0) {
            return;
        }
        OpenKeyRecord((KeyRecord*)(GetLoadedKeyRecord(PAL_AUTOSAVE_VOICE_RECORD)));
        self->sound = HasStreamVoice();
        break;
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        // The picture's position now (DISPLAY's DX and DY), to move from and to go back to.
        g_screenAdjustX = g_screenAdjustSavedX = (f32)g_displayRegisters.displayRegA.x;
        g_screenAdjustY = g_screenAdjustSavedY = (f32)g_displayRegisters.displayRegA.y;
        break;
    }
    case PAUSE_MENU_PAGE_NONE:
        g_livesCaption.vt->hide(&g_livesCaption);
        g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
        g_keyCountCaption.vt->hide(&g_keyCountCaption);
        g_coinCountCaption.vt->hide(&g_coinCountCaption);
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
}
