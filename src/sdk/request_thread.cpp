// SPDX-License-Identifier: CC0-1.0
// The kernel library's request thread, its own object from 0x1F7020 to 0x1F7270, built whole
// (layout/us/files.tsv): the thread RunRequestThread, which waits on the semaphore g_requestSemaphore and
// carries out the requests of the ring g_requestRing (the system calls 0x33, 0x2B and 0x37 on
// their argument, a message for any other kind); the set-up StartRequestThread, which creates the
// semaphore and the thread on the stack g_requestThreadStack and starts it once; and WakeThreadOrQueueWake
// (C with the kernel's interrupt-time thread-id call: matching/docs/ASM_CLASSIFICATION.md), which
// wakes a thread from an interrupt handler, or, when that thread is the one running, queues the
// wake on the ring and signals the semaphore, with the word the linker left after it. Its
// .rodata is the message, its .data the thread id g_requestThreadId and its .bss the stack, the
// semaphore id and the ring, 0x625770 to 0x625F80.
#include "common.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "system.h"
#include "semaphore_params.h"
#include "functions/formatted_output.h"

// What a request asks for.
enum ThreadRequestKind {
    THREAD_REQUEST_WAKE = 0,            // wake a thread
    THREAD_REQUEST_ROTATE = 1,          // rotate the ready threads of a priority
    THREAD_REQUEST_PAUSE = 2,           // pause a thread
};
// One request of the ring: its kind and the thread (or priority) it is for.
struct RequestEntry { u8 kind; u8 operand; };
// The ring's size, a power of two: an index wraps by masking.
#define REQUEST_RING_SIZE 0x200
// The ring of requests: the index of the next to carry out, the index of the next free entry.
struct RequestRing { u32 head; u32 tail; RequestEntry entries[REQUEST_RING_SIZE]; };
// What MakeThread creates a thread from: the function it runs, its stack and the stack's size, the
// global pointer it runs with and its priority (thread_params.h's ThreadParams, without its tail).
struct ThreadParams { s32 f0; void* entry; void* stack; s32 stackSize; void* gp; s32 priority; };
// StartRequestThread's stack: the thread's and the semaphore's parameters.
struct StartFrame { ThreadParams ctx; u8 pad[0x18]; SemaphoreParams init; };

extern u8 g_globalPointer[];

extern "C" s32 AwaitSemaphore(s32 sema);
void RotateReadyThreads(s32 operand);
void WakeThread(s32 thread);
void PauseThread(s32 thread);
extern "C" s32 NewSemaphore(SemaphoreParams* params);
s32 MakeThread(ThreadParams* params);
extern "C" s32 FreeSemaphore(s32 sema);
extern "C" s32 GetCurrentThreadId(void);
void SetThreadPriority(s32 thread, s32 priority);
s32 WakeThreadFromInterrupt(s32 tid);
extern "C" s32 PostSemaphoreFromInterrupt(s32 sema);

static u8 g_requestThreadStack[0x400];
static s32 g_requestSemaphore;
static RequestRing g_requestRing;

extern const char g_requestThreadErrorText[40] = "## internel error in libkernl.a!\n";

// The request thread's loop: waits on g_requestSemaphore, takes the next entry of the ring and runs
// WakeThread, RotateReadyThreads or PauseThread on its argument, or prints the internal-error
// message.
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

// Once (g_requestThreadId), creates g_requestSemaphore and the thread RunRequestThread on the stack
// g_requestThreadStack, sets its priority and starts it (InitKernelLibrary calls it).
s32 StartRequestThread(void)
{
    StartFrame frame;
    if (g_requestThreadId > 0) {
        return -1;
    }
    // The semaphore the queued requests are counted on
    frame.init.initCount = 0;
    frame.init.maxCount = 0xFF;
    g_requestSemaphore = NewSemaphore(&frame.init);
    if (g_requestSemaphore < 0) {
        return -1;
    }
    // The thread, at the top priority, on its own 1 KiB stack
    frame.ctx.entry = (void*)RunRequestThread;
    frame.ctx.stack = g_requestThreadStack;
    frame.ctx.stackSize = sizeof(g_requestThreadStack);
    frame.ctx.gp = g_globalPointer;
    frame.ctx.priority = 0;
    g_requestThreadId = MakeThread(&frame.ctx);
    if (g_requestThreadId < 0) {
        FreeSemaphore(g_requestSemaphore);
        return -1;
    }
    // Start it on an empty ring, then drop the caller below it
    g_requestRing.head = 0;
    g_requestRing.tail = 0;
    RunThread(g_requestThreadId, &g_requestRing);
    SetThreadPriority(GetCurrentThreadId(), 1);
    return g_requestThreadId;
}

// From an interrupt handler: wakes thread tid unless it is the current one; for the current
// one (which cannot be woken from here), queues a wake request for it and signals the request
// semaphore. Returns the wake's result, -1 when there is no request thread, or the id.
s32 WakeThreadOrQueueWake(s32 tid)
{
    s32 current = CurrentThreadIdFromInterrupt();
    if (current != tid) {
        return WakeThreadFromInterrupt(tid);
    }
    // An entry holds a thread id in a byte.
    if ((u32)current >= 0x100 || g_requestThreadId == 0) {
        return -1;
    }
    u32 slot = g_requestRing.tail & (REQUEST_RING_SIZE - 1);
    g_requestRing.tail = slot + 1;
    g_requestRing.entries[slot].kind = THREAD_REQUEST_WAKE;
    g_requestRing.entries[slot].operand = current;
    PostSemaphoreFromInterrupt(g_requestSemaphore);
    return current;
}

LINKER_REMNANT(func_001F7268);
