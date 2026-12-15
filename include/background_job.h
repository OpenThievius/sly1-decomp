// SPDX-License-Identifier: CC0-1.0
// The 0x14-byte record at g_backgroundJob (memory_card.cpp defines it as zeros), read by InitBackgroundJob,
// RunBackgroundJob (memory_card.cpp) and UpdatePauseMenu, ActivatePauseMenuSelection (pause_menu.cpp). Written for
// this project from what the game's code does.
//
// A job that runs on a thread of its own: StartBackgroundJob stores the job and its argument and
// starts a thread at RunBackgroundJob, which calls the job, keeps its result and clears the thread.
#ifndef BACKGROUND_JOB_H
#define BACKGROUND_JOB_H

#include "common.h"

struct MemoryCard;      // memory_card.h

struct BackgroundJob {
    s32 semaphore;          // InitBackgroundJob stores the semaphore it creates, RunBackgroundJob waits on it
    s32 thread;             // InitBackgroundJob, RunBackgroundJob (-1 when no thread runs)
    s32 (*job)(void* a);    // RunBackgroundJob calls it
    MemoryCard* arg;        // the job's argument (RunBackgroundJob passes it to the job): every job the game starts (StartBackgroundJob's callers in memory_card.cpp and pause_menu.cpp) is a memory card job given the MemoryCard
    s32 result;             // InitBackgroundJob, RunBackgroundJob, UpdatePauseMenu
};

typedef char check_BackgroundJob[sizeof(BackgroundJob) == 0x14 ? 1 : -1];

#endif
