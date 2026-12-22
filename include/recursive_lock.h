// SPDX-License-Identifier: CC0-1.0
// A lock that the thread holding it may take again (text_format.cpp).
#ifndef RECURSIVE_LOCK_H
#define RECURSIVE_LOCK_H

#include "common.h"

struct RecursiveLock {
    s32 count;              // how many times its holder has taken it
    s32 holder;             // the thread that holds it, or RECURSIVE_LOCK_NO_HOLDER
    s32 sema;               // the semaphore the other threads wait on
};

typedef char check_RecursiveLock[sizeof(RecursiveLock) == 0xC ? 1 : -1];

#define RECURSIVE_LOCK_NO_HOLDER -1

#endif
