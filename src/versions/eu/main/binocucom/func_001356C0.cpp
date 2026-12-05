// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the state and its time are at 0x570 and 0x574 (US 0x260), and the copied caption's
// announce word at 0x974 (US 0x464), written through a packed view of the caption as US's
// CaptionAnnounceTail writes it.
struct __attribute__((packed)) PalCaptionAnnounceTail { u8 pad0[0x974]; s32 announce; };

void ClearBinocucomScreen(PalBinocucomScreen* self);

void SetBinocucomState(PalBinocucomScreen* self, s32 state)
{
    if (state != self->state) {
        if (self->state != BINOCUCOM_STATE_LOOK) {
            if (self->state < BINOCUCOM_STATE_CONVERSATION) {
                if (self->state == BINOCUCOM_STATE_OFF) {
                    ClearBinocucomScreen(self);
                }
            }
        } else {
            StartSoundEffect(0x8F, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        switch (state) {
        case BINOCUCOM_STATE_LOOK:
            StartSoundEffect(0x8E, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            self->state = state;
            break;
        case BINOCUCOM_STATE_CUTSCENE_CAPTION:
            ((PalCaptionAnnounceTail*)&g_copiedTextCaption)->announce = 0;
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            self->state = state;
            break;
        default:
            self->state = state;
            break;
        }
        self->stateSince = g_gameTime;
    }
}
