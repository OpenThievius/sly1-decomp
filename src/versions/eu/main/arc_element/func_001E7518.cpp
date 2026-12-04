// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets the arc's phase (0 to 3); 69 points, fields 0x310 further on, tail 0x520 further on.

void SetArcPhase(PalHeldItemSparkle* self, s32 mode)
{
    if (mode == self->phase) {
        return;
    }
    switch (mode) {
    case 0: {
        StartSoundEffect(0x8C, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        for (s32 i = 0; i < 69; i++) {
            SparklePoint* e = &self->pts[i];
            e->level = 1.0f;
            e->target = RandomFloatInRange(0.0f, 0.05f);
            e->rateA = 1.0f;
            e->rateB = 0.6f;
            e->rateC = 0.2f;
        }
        break;
    }
    case 2:
        StartSoundEffect(0x8D, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case 1:
        self->size = 1.0f;
        break;
    case 3:
        self->size = 0.0f;
        ApplyArcTarget(self);
        break;
    }
    self->phase = mode;
    self->phaseSince = g_gameClock.elapsed;
}
