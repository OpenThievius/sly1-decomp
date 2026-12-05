// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the gauge bar's fields from segmentCount to fillTarget are at 0x570 to 0x588 (US 0x260 to 0x278).

void SetClockwerkBossMode(ClockwerkBoss* self, s32 mode)
{
    void* animation;
    if (mode == self->mode) {
        return;
    }
    animation = 0;
    if (mode != CLOCKWERK_BOSS_MODE_FLY) {
        if (mode == CLOCKWERK_BOSS_MODE_HOVER) {
            animation = self->hoverBlend;
        }
    } else {
        animation = self->flightBlend;
    }
    if (mode >= CLOCKWERK_BOSS_MODE_FLY) {
        if (mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
            PalGaugeBar* bar = (PalGaugeBar*)&g_gaugeBarElement;
            bar->fillTarget = 1.0f;
            bar->segmentsLeft = bar->segmentCount;
            bar->cellsLeft = bar->cellsPerSegment;
            bar->fill = 0.0f;
            SetWorldActiveFollower(self->world, self);
        } else if (mode < 4) {
            PalGaugeBar* bar = (PalGaugeBar*)&g_gaugeBarElement;
            bar->vt->hide((ScreenElement*)bar);
            SetWorldActiveFollower(self->world, 0);
        }
    }
    (void)ReplaceAnimationPlayer((Animation*)animation, self, 1, &self->modePlayer, 0.0f, 1.0f);
    // through the field's address, as in US (docs/toolchain/alias-classes.md)
    *&self->mode = mode;
    self->modeTime = g_gameTime;
}
