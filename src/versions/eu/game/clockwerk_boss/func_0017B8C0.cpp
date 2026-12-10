// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the gauge bar's fields from segmentCount to changedAt are at 0x570 to 0x58C (US 0x260 to 0x27C).

void SetClockwerkHeadState(ClockwerkHead* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    switch (state) {
    case CLOCKWERK_HEAD_STATE_FIGHT: {
        PalGaugeBar* bar = (PalGaugeBar*)&g_gaugeBarElement;
        bar->segmentsLeft = bar->segmentCount = CLOCKWERK_HEAD_METER_SEGMENTS;
        bar->cellsLeft = bar->cellsPerSegment = CLOCKWERK_HEAD_METER_CELLS_PER_SEGMENT;
        bar->cellCount = CLOCKWERK_HEAD_HITS;
        bar->fillTarget = 1.0f;
        bar->fill = 0.0f;
        bar->changedAt = -1.0f;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case CLOCKWERK_HEAD_STATE_DEFEATED:
        MarkBossBeaten(CLOCKWERK_EPISODE);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    self->state = state;
    self->startTime = g_gameClock.time;
}
