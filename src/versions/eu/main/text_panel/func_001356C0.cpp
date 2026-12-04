// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the state and its time are at 0x570 and 0x574 (US 0x260), and the copied caption's
// announce word at 0x974 (US 0x464), written through a packed view of the caption as US's
// CaptionAnnounceTail writes it.
struct __attribute__((packed)) PalCaptionAnnounceTail { u8 pad0[0x974]; s32 announce; };

void ClearTextPanel(PalCaptionBox* self);

void SetTextPanelState(PalCaptionBox* self, s32 mode)
{
    if (mode != self->state) {
        if (self->state != 1) {
            if (self->state < 2) {
                if (self->state == 0) {
                    ClearTextPanel(self);
                }
            }
        } else {
            StartSoundEffect(0x8F, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        switch (mode) {
        case 1:
            StartSoundEffect(0x8E, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            self->state = mode;
            break;
        case 4:
            ((PalCaptionAnnounceTail*)&g_copiedTextCaption)->announce = 0;
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            self->state = mode;
            break;
        default:
            self->state = mode;
            break;
        }
        self->stateSince = g_gameTime;
    }
}
