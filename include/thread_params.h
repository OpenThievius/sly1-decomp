// SPDX-License-Identifier: CC0-1.0
// The parameters a thread is made from (MakeThread): its entry, stack, stack size,
// global pointer and priority. memory_card.cpp's background job (StartBackgroundJob), movie_player.cpp's
// decode thread and the render thread (CreateRenderThread) clear 0x30 bytes of one on the stack and fill
// these; the kernel library's request thread (StartRequestThread, src/sdk/request_thread.cpp) fills
// them without the clear. Written for this project from what the game's code does.
#ifndef THREAD_PARAMS_H
#define THREAD_PARAMS_H

#include "common.h"

struct ThreadParams {
    s32 status;             // 0x00: never set (0 from the clear, where there is one); only the kernel reads the record
    void (*entry)();        // 0x04: the thread's function
    u8* stack;              // 0x08: its stack
    s32 stackSize;          // 0x0C
    u8* gp;                 // 0x10: the global pointer it runs with
    s32 priority;           // 0x14
    u8 pad18[0x18];         // 0x18
};

typedef char check_ThreadParams[sizeof(ThreadParams) == 0x30 ? 1 : -1];

// The ids of the main thread and of the render thread CreateRenderThread makes (text_format.cpp
// defines it; InitRenderFrames starts the render thread).
struct ThreadIds { s32 main; s32 render; };
extern ThreadIds g_mainAndRenderThreads;

#endif
