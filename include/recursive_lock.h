// SPDX-License-Identifier: CC0-1.0
// A lock one thread may take again (InitRecursiveLock, EnterRecursiveLock, LeaveRecursiveLock,
// text_format.cpp): how many times its holder took it, the holder's thread id and the semaphore.
// The heap's lock (g_heapLock, heap.cpp) is one. Written for this project from what the game's code
// does.
#ifndef RECURSIVE_LOCK_H
#define RECURSIVE_LOCK_H

#include "common.h"

struct RecursiveLock {
    s32 count;              // 0x00: how many times the holder took it
    s32 holder;             // 0x04: the holder's thread id, or RECURSIVE_LOCK_NO_HOLDER
    s32 sema;               // 0x08: the semaphore a thread that is not the holder waits on
};

typedef char check_RecursiveLock[sizeof(RecursiveLock) == 0xC ? 1 : -1];

// RecursiveLock::holder when no thread holds the lock.
#define RECURSIVE_LOCK_NO_HOLDER -1

#endif
