// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL uses its own floats at 0x26BB30..3C, keeps the sound at 0x598 and has a case 20 that calls
// GetLoadedKeyRecord(6) and stores HasStreamVoice().
extern f32 D_eu_0026BB30;
extern f32 D_eu_0026BB34;
extern f32 D_eu_0026BB38;
extern f32 D_eu_0026BB3C;
s32 HasStreamVoice(void);
void OpenKeyRecord(KeyRecord* self);
void* GetLoadedKeyRecord(s32 n);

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
    if (from == 11) {
        goto call;
    }
    if (from > 10) {
        if (from < 18) {
            if (from > 15) {
            call:
                g_buttonHintElement.vt->hide(&g_buttonHintElement);
            }
        }
    }
    switch (to) {
    case 11:
    case 16:
    case 17: {
        ButtonHintElement* o = &g_buttonHintElement;
        SetScreenElementHoldTime(o, 0.0f);
        SetScreenElementScale(o, 0.6f);
        break;
    }
    case 20:
        if (HasStreamVoice() != 0) {
            return;
        }
        OpenKeyRecord((KeyRecord*)(GetLoadedKeyRecord(6)));
        self->sound = HasStreamVoice();
        break;
    case 24: {
        D_eu_0026BB30 = D_eu_0026BB38 = (f32)(u32)((DisplayRegRead*)&g_displayRegisters)->position.x;
        D_eu_0026BB34 = D_eu_0026BB3C = (f32)((u32)(((DisplayRegRead*)&g_displayRegisters)->word >> 12) & 0x7FF);
        break;
    }
    case -1:
        g_livesCaption.vt->hide(&g_livesCaption);
        g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
        g_keyCountCaption.vt->hide(&g_keyCountCaption);
        g_coinCountCaption.vt->hide(&g_coinCountCaption);
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
}
