// SPDX-License-Identifier: CC0-1.0
// The game's threads and their locks: the semaphores, the recursive lock and the render thread.
#include "common.h"
#include "semaphore_params.h"
#include "thread_params.h"
#include "functions/render_frame.h"
#include "functions/memory_set.h"
#include "functions/threads.h"
#include "recursive_lock.h"
#include "kernel_calls.h"
#include "link_symbols.h"

#define RENDER_THREAD_STACK_SIZE 0x20000
u8 g_renderThreadStack[RENDER_THREAD_STACK_SIZE] __attribute__((aligned(16)));

ThreadIds g_threadIds = { 0, 0, 0, 0 };

s32 CreateLockSemaphore(s32 initCount, s32 maxCount)
{
    SemaphoreParams params;

    FillMemory(&params, 0, sizeof(params));
    params.initCount = initCount;
    params.maxCount = maxCount;
    return NewSemaphore(&params);
}

void InitRecursiveLock(RecursiveLock* self)
{
    self->holder = RECURSIVE_LOCK_NO_HOLDER;
    self->sema = CreateLockSemaphore(1, 1);
}

// Takes the lock, or takes it once more when this thread already holds it.
void EnterRecursiveLock(RecursiveLock* self)
{
    s32 thread = GetCurrentThreadId();
    if (thread != self->holder) {
        AwaitSemaphore(self->sema);
        self->holder = thread;
        self->count = 1;
    } else {
        self->count++;
    }
}

// Releases the lock once. It is free when the thread has released it as often as it took it.
void LeaveRecursiveLock(RecursiveLock* self)
{
    if (--self->count == 0) {
        self->holder = RECURSIVE_LOCK_NO_HOLDER;
        PostSemaphore(self->sema);
    }
}

// The lower number runs first.
#define MAIN_THREAD_PRIORITY 4
#define RENDER_THREAD_PRIORITY 2

// Makes the calling thread the main one and creates the render thread, which InitRenderFrames starts.
void CreateRenderThread(void)
{
    ThreadParams params;

    g_threadIds.main = GetCurrentThreadId();
    SetThreadPriority(g_threadIds.main, MAIN_THREAD_PRIORITY);
    FillMemory(&params, 0, sizeof(params));
    params.stackSize = sizeof(g_renderThreadStack);
    params.stack = g_renderThreadStack;
    params.priority = RENDER_THREAD_PRIORITY;
    params.gp = g_globalPointer;
    params.entry = RunRenderThread;
    g_threadIds.render = MakeThread(&params);
}
