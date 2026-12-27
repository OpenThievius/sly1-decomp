// SPDX-License-Identifier: CC0-1.0
// What the kernel makes a semaphore from (NewSemaphore). C and C++.
#ifndef SEMAPHORE_PARAMS_H
#define SEMAPHORE_PARAMS_H

#include "common.h"

typedef struct SemaphoreParams {
    s32 count;          // the kernel's
    s32 maxCount;
    s32 initCount;
    s32 waitThreads;    // the kernel's
    u32 attr;
    u32 option;
} SemaphoreParams;

#endif
