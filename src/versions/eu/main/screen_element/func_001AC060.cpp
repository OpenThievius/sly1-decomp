// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Takes one cell off the gauge (moving to the next segment when a segment is used up), then
// stores the fill target as a fraction of all cells and the time of the change (D_eu_00262B5C,
// PAL's g_gameClock.time); the fields sit 0x310 later than in US.
extern f32 D_eu_00262B5C[];
void DecrementGaugeCount(PalGaugeBar* self)
{
    self->cellsLeft = self->cellsLeft - 1;
    if (self->cellsLeft <= 0) {
        s32 t = self->segmentsLeft - 1;
        self->segmentsLeft = t;
        if (t <= 0) {
            self->cellsLeft = 0;
            self->segmentsLeft = 0;
        } else {
            self->cellsLeft = self->cellsPerSegment;
        }
    }
    f32 total = (f32)self->cellCount;
    s32 stage = self->segmentsLeft - 1;
    if (stage < 0) {
        stage = 0;
    }
    f32 done = (f32)(stage * self->cellsPerSegment + self->cellsLeft);
    self->fillTarget = done / total;
    self->changedAt = D_eu_00262B5C[0];
}
