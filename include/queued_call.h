// SPDX-License-Identifier: CC0-1.0
// A queued call: a function and three words, called once by RunQueuedCalls.
// The entries of the world's queued call list (World::queuedCallHead and queuedCallTail):
// TakeCallRecord takes one from World::queuedCallPool (TakePoolSlot; InitWorldPools makes the
// pool of 0x400 entries) and clears its 0x14 bytes; AppendQueuedCallOnce, AppendQueuedCall, RemoveQueuedCalls,
// RunQueuedCalls (world.cpp) and CollectScriptPools (script_machine.cpp) walk them. Generic by
// design: twenty functions are queued, and each chooses the type of its argument
// (UpdatePatrolStopGroup a PatrolStopGroup, SpawnObjectPoolCopies an object pool,
// UpdateCameraZoneState a CameraZone, RunScriptEventHandler an object, ...), so `code` and `arg`
// stay untyped.
#ifndef QUEUED_CALL_H
#define QUEUED_CALL_H

#include "common.h"

struct ScriptValueNode; // script_value.h

struct QueuedCall {
    union {
        void* code;         // 0x00: the function, untyped, as AppendQueuedCall stores it and AppendQueuedCallOnce, RemoveQueuedCalls compare it (the queued functions' own types differ)
        void (*fn)(void* arg, s32 b, s32 c); // 0x00: RunQueuedCalls calls it with arg, secondArg, thirdArg; CollectScriptPools compares it
        void (*notify)(void* arg, s32 kind, void* payload); // 0x00: an animation player's callbacks, told a message and its object (NotifyAnimationPlayerCallbacks)
    };
    void* arg;              // 0x04: the call's first argument, of the kind its function takes: for most queued calls the object their function runs on (RunScriptEventHandler's object, among others); for an animation player's or state walker's callbacks, the listener
    s32 secondArg;          // 0x08: the call's second argument (RunQueuedCalls); SuppressScriptEvent and RemoveQueuedCalls match by it
    union {
        s32 thirdArg;       // 0x0C: the call's third argument (RunQueuedCalls)
        ScriptValueNode* eventArg; // 0x0C: thirdArg as a pointer: the argument list (TriggerScriptEvent's BuildScriptListFromValues)
                            // of a queued RunScriptEventHandler call (SuppressScriptEvent compares its first value, CollectScriptPools marks it)
    };
    QueuedCall* next;          // 0x10
};

typedef char check_QueuedCall[sizeof(QueuedCall) == 0x14 ? 1 : -1];

// RemoveQueuedCalls' mask: which fields of a queued call must equal the arguments for the call to be removed.
enum QueuedCallMatch {
    QUEUED_CALL_MATCH_CODE = 1,
    QUEUED_CALL_MATCH_ARG = 2,
    QUEUED_CALL_MATCH_SECOND_ARG = 4,
    QUEUED_CALL_MATCH_THIRD_ARG = 8,
};

#endif
