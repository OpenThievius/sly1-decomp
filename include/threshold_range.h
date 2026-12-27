// SPDX-License-Identifier: CC0-1.0
// An entry of a table that gives a range of counts by a value: the first entry whose threshold the
// value reaches applies, so the entries run from the highest threshold down.
#ifndef THRESHOLD_RANGE_H
#define THRESHOLD_RANGE_H

#include "common.h"

struct ThresholdRange {
    f32 threshold;
    s32 low;
    s32 high;
};

typedef char check_ThresholdRange[sizeof(ThresholdRange) == 0xC ? 1 : -1];

#endif
