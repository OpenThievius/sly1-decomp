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
        s32 segmentsLeft = self->segmentsLeft - 1;
        self->segmentsLeft = segmentsLeft;
        if (segmentsLeft <= 0) {
            self->cellsLeft = 0;
            self->segmentsLeft = 0;
        } else {
            self->cellsLeft = self->cellsPerSegment;
        }
    }
    // The full segments still to go, then the cells of the current one
    f32 total = (f32)self->cellCount;
    s32 fullSegments = self->segmentsLeft - 1;
    if (fullSegments < 0) {
        fullSegments = 0;
    }
    f32 cellsLeft = (f32)(fullSegments * self->cellsPerSegment + self->cellsLeft);
    self->fillTarget = cellsLeft / total;
    self->changedAt = D_eu_00262B5C[0];
}
