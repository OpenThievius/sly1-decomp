// SPDX-License-Identifier: CC0-1.0
// The record a new semaphore is made from (NewSemaphore, system call 0x40), as the libraries fill
// it: its count, maximum and initial count, the threads waiting on it, its attributes and an
// option word. Written for this project from the game's code.
#ifndef SEMAPHORE_PARAMS_H
#define SEMAPHORE_PARAMS_H

#include "common.h"

typedef struct SemaphoreParams {
    s32 count;
    s32 maxCount;
    s32 initCount;
    s32 waitThreads;
    u32 attr;
    u32 option;
} SemaphoreParams;

#endif
