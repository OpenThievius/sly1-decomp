// SPDX-License-Identifier: CC0-1.0
// What a thread is made from, and the ids of the game's threads.
#ifndef THREAD_PARAMS_H
#define THREAD_PARAMS_H

#include "common.h"

// The kernel's record (MakeThread).
struct ThreadParams {
    s32 reserved;
    void (*entry)();        // the thread's function
    u8* stack;
    s32 stackSize;
    u8* gp;                 // the global pointer it runs with
    s32 priority;           // a lower number runs first
    u8 kernelReserved[24];
};

typedef char check_ThreadParams[sizeof(ThreadParams) == 0x30 ? 1 : -1];

// The ids of the game's threads.
struct ThreadIds {
    s32 main;
    s32 render;             // CreateRenderThread
    s32 backgroundJob;      // StartBackgroundJob, for the memory card
    s32 movieDecode;        // the movie player's
};

#endif
