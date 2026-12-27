// SPDX-License-Identifier: CC0-1.0
// The background job: a job of the memory card, whose calls take long, run on a thread of its own so
// that the game goes on meanwhile (StartBackgroundJob).
#ifndef BACKGROUND_JOB_H
#define BACKGROUND_JOB_H

#include "common.h"

struct MemoryCard;      // memory_card.h

typedef s32 (*MemoryCardJob)(MemoryCard* card);

struct BackgroundJob {
    s32 semaphore;          // taken while a job runs
    s32 thread;             // the thread's id, or -1 when no job runs
    MemoryCardJob run;
    MemoryCard* card;
    s32 result;             // what the last job returned, a MemoryCardResult
};

typedef char check_BackgroundJob[sizeof(BackgroundJob) == 0x14 ? 1 : -1];

#endif
