// SPDX-License-Identifier: CC0-1.0
// The kernel library's request thread. The kernel's wake of a thread from an interrupt handler does
// not work on the thread that was running, so it is left to this thread, which makes the ordinary
// call.
#include "common.h"
#include "system.h"
#include "semaphore_params.h"
#include "thread_params.h"
#include "functions/formatted_output.h"
#include "functions/request_thread.h"
#include "kernel_calls.h"
#include "link_symbols.h"

enum ThreadRequestKind {
    THREAD_REQUEST_WAKE = 0,
    THREAD_REQUEST_ROTATE = 1,      // rotate the ready threads of a priority
    THREAD_REQUEST_PAUSE = 2
};

struct ThreadRequest {
    u8 kind;
    u8 operand;     // the thread, or the priority
};

#define REQUEST_OPERAND_LIMIT 256           // the first number an operand cannot hold
#define REQUEST_RING_SIZE 512               // a power of two, for the indices to wrap by a mask
#define REQUEST_SEMAPHORE_MAX_COUNT 255

struct RequestRing {
    u32 head;       // the next request to carry out
    u32 tail;       // the next free entry
    ThreadRequest entries[REQUEST_RING_SIZE];
};

static u8 g_requestThreadStack[1024];
static s32 g_requestSemaphore;              // counts the requests in the ring
static RequestRing g_requestRing;

extern const char g_requestThreadErrorText[] = "## internel error in libkernl.a!\n";

// The request thread: carries out the requests of the ring as they come.
void RunRequestThread(RequestRing* ring)
{
    for (;;) {
        AwaitSemaphore(g_requestSemaphore);
        u32 index = ring->head & (REQUEST_RING_SIZE - 1);
        ring->head = index + 1;
        switch (ring->entries[index].kind) {
        case THREAD_REQUEST_WAKE:
            WakeThread(ring->entries[index].operand);
            break;
        case THREAD_REQUEST_ROTATE:
            RotateReadyThreads(ring->entries[index].operand);
            break;
        case THREAD_REQUEST_PAUSE:
            PauseThread(ring->entries[index].operand);
            break;
        default:
            PrintToOutputHook(g_requestThreadErrorText);
            break;
        }
    }
}

s32 g_requestThreadId = 0;

// Starts the request thread at the highest priority, and lowers the calling thread below it. Returns
// its id, or -1 when it is already running or cannot be made.
s32 StartRequestThread(void)
{
    ThreadParams thread;
    SemaphoreParams semaphore;
    if (g_requestThreadId > 0) {
        return -1;
    }
    semaphore.initCount = 0;
    semaphore.maxCount = REQUEST_SEMAPHORE_MAX_COUNT;
    g_requestSemaphore = NewSemaphore(&semaphore);
    if (g_requestSemaphore < 0) {
        return -1;
    }
    thread.entry = (void (*)())RunRequestThread;
    thread.stack = g_requestThreadStack;
    thread.stackSize = sizeof(g_requestThreadStack);
    thread.gp = g_globalPointer;
    thread.priority = 0;
    g_requestThreadId = MakeThread(&thread);
    if (g_requestThreadId < 0) {
        FreeSemaphore(g_requestSemaphore);
        return -1;
    }
    g_requestRing.head = 0;
    g_requestRing.tail = 0;
    RunThread(g_requestThreadId, &g_requestRing);
    SetThreadPriority(GetCurrentThreadId(), 1);
    return g_requestThreadId;
}

// Wakes a thread from an interrupt handler, through the request thread when it is the thread that was
// running. Returns a negative number when it cannot.
s32 WakeThreadOrQueueWake(s32 thread)
{
    s32 current = CurrentThreadIdFromInterrupt();
    if (current != thread) {
        return WakeThreadFromInterrupt(thread);
    }
    if ((u32)current >= REQUEST_OPERAND_LIMIT || g_requestThreadId == 0) {
        return -1;
    }
    u32 index = g_requestRing.tail & (REQUEST_RING_SIZE - 1);
    g_requestRing.tail = index + 1;
    g_requestRing.entries[index].kind = THREAD_REQUEST_WAKE;
    g_requestRing.entries[index].operand = current;
    PostSemaphoreFromInterrupt(g_requestSemaphore);
    return current;
}
