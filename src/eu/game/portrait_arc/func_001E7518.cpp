// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets the arc's phase (0 to 3); 69 points, fields 0x310 further on, tail 0x520 further on.

#define PAL_ARC_POINT_COUNT 69

// Changes the arc's phase and notes when. Growing plays its sound and flares every point (full
// level, easing toward a faint random target at fixed speeds); shrinking plays its sound; full
// sets the size to 1; gone sets it to 0 and shows the target (ApplyArcTarget).
void SetArcPhase(PalPortraitArc* self, s32 phase)
{
    if (phase == self->phase) {
        return;
    }
    switch (phase) {
    case ARC_PHASE_GROWING: {
        StartSoundEffect(ARC_SOUND_GROW, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        for (s32 i = 0; i < PAL_ARC_POINT_COUNT; i++) {
            PortraitArcPoint* point = &self->pts[i];
            point->level = 1.0f;
            point->target = RandomFloatInRange(0.0f, 0.05f);
            point->rateA = 1.0f;
            point->rateB = 0.6f;
            point->rateC = 0.2f;
        }
        break;
    }
    case ARC_PHASE_SHRINKING:
        StartSoundEffect(ARC_SOUND_SHRINK, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case ARC_PHASE_FULL:
        self->size = 1.0f;
        break;
    case ARC_PHASE_GONE:
        self->size = 0.0f;
        ApplyArcTarget(self);
        break;
    }
    self->phase = phase;
    self->phaseSince = g_gameClock.elapsed;
}
