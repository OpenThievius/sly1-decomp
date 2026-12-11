// SPDX-License-Identifier: CC0-1.0
// The four entries of g_extraLifeIntervals (assist_controller.cpp defines them: { 0.8, 2, 5 } ... { 0, 50, 100 }):
// a threshold and the two ends of a range of counts, which ResetAssistForLevel (assist_controller.cpp) takes by the first that the
// value reaches. Written for this project from what retail's code does (globals.tsv). The
// label runs 0x30 bytes: four entries.
#ifndef THRESHOLD_RANGE_H
#define THRESHOLD_RANGE_H

#include "common.h"

struct ThresholdRange {
    f32 threshold;         // 0x00: the first entry whose threshold is <= the value is taken
    s32 low;               // 0x04: the lower bound of the count range
    s32 high;              // 0x08: the upper bound
};

typedef char check_ThresholdRange[sizeof(ThresholdRange) == 0xC ? 1 : -1];

extern ThresholdRange g_extraLifeIntervals[4];   // assist_controller.cpp

#endif
