// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL uses its own floats at 0x26BB30..3C, keeps the sound at 0x598 and has a case for the autosave notice that calls
// GetLoadedKeyRecord(PAL_AUTOSAVE_VOICE_RECORD) and stores HasStreamVoice().
extern f32 D_eu_0026BB30;   // PAL's g_screenAdjustX
extern f32 D_eu_0026BB34;   // PAL's g_screenAdjustY
extern f32 D_eu_0026BB38;   // PAL's g_screenAdjustSavedX
extern f32 D_eu_0026BB3C;   // PAL's g_screenAdjustSavedY
s32 HasStreamVoice(void);
void OpenKeyRecord(KeyRecord* self);
void* GetLoadedKeyRecord(s32 n);
#define PAL_AUTOSAVE_VOICE_RECORD 6   // the loaded key record of the autosave notice's voice line

// Handles leaving page `from` for page `to`, as US's; PAL starts the autosave notice's voice
// line here, from loaded key record 6.
void ChangePauseMenuPage(PalPauseMenu* self, s32 from, s32 to)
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
    case PAUSE_MENU_PAGE_LOAD_GAME: {
        ButtonHintElement* hint = &g_buttonHintElement;
        SetScreenElementHoldTime(hint, 0.0f);
        SetScreenElementScale(hint, 0.6f);
        break;
    }
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        if (HasStreamVoice() != 0) {
            return;
        }
        OpenKeyRecord((KeyRecord*)(GetLoadedKeyRecord(PAL_AUTOSAVE_VOICE_RECORD)));
        self->sound = HasStreamVoice();
        break;
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        // The picture's position now (DISPLAY's DX and DY), to move from and to go back to.
        D_eu_0026BB30 = D_eu_0026BB38 = (f32)(u32)((DisplayRegRead*)&g_displayRegisters)->position.x;
        D_eu_0026BB34 = D_eu_0026BB3C = (f32)((u32)(((DisplayRegRead*)&g_displayRegisters)->word >> 12) & 0x7FF);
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
