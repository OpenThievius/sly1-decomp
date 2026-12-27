// SPDX-License-Identifier: CC0-1.0
// A call put off until the end of the world's update: a function and its three arguments, in the
// list from World::queuedCallHead (AppendQueuedCall adds one, RunQueuedCalls runs them).
// Its records come from the same pool as the callback lists' ObjectCallbacks (TakeCallRecord).
#ifndef QUEUED_CALL_H
#define QUEUED_CALL_H

#include "common.h"

struct ScriptCell; // script_value.h

// A queued function takes an object of its own type first, and leaves out the arguments it has no use for.
typedef void (*QueuedCallFn)(void* arg, s32 secondArg, s32 thirdArg);

struct QueuedCall {
    QueuedCallFn fn;
    void* arg;              // the object the function runs on
    s32 secondArg;
    union {
        s32 thirdArg;
        ScriptCell* eventArgs; // RunScriptEventHandler's: the event's argument list, or null
    };
    QueuedCall* next;
};

typedef char check_QueuedCall[sizeof(QueuedCall) == 0x14 ? 1 : -1];

// RemoveQueuedCalls' mask: which fields of a queued call must equal the arguments for the call to be removed.
enum QueuedCallMatch {
    QUEUED_CALL_MATCH_FN = 1,
    QUEUED_CALL_MATCH_ARG = 2,
    QUEUED_CALL_MATCH_SECOND_ARG = 4,
    QUEUED_CALL_MATCH_THIRD_ARG = 8,
};

#endif
