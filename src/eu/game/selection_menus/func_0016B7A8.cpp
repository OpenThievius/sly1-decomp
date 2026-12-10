// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Opens or closes the hideout caption (SetHideoutCaptionOpen in selection_menus.cpp). PAL: the
// caption's open flag, object and sound are at 0x56C, 0x570 and 0x574 (US 0x25C, 0x260, 0x264).

void SetHideoutCaptionOpen(PalObjectScreenCaption* self, s32 open)
{
    s32 opening = (open != 0);
    if (opening != (self->open == 0)) {
        return;
    }
    if (open != 0) {
        SetHideoutChoice(self->node, self->node->choice, CHOICE_KEY_WALK);
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        if (self->sound != 0) {
            StopStreamVoice();
            self->sound = 0;
        }
        ClearPadSelectFlags(PAD_SELECT_MENU);
        self->vt->hide((ScreenElement*)self);
        g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
    }
    self->open = open;
}
