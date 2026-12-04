// SPDX-License-Identifier: CC0-1.0
// A queued call: a function and three words, called once by RunQueuedCalls (func_001DBE48).
// The 0x14-byte entries of the lists at World+0x1EC8 and World+0x1ECC: func_001DBBD8 takes one from
// the world's pool at +0x1B14 (func_001B5EC0; func_001DB4C8 makes the pool of 0x400 entries of
// 0x14 bytes) and clears its 0x14 bytes; func_001DBC60, func_001DBCC8, func_001DBD40,
// func_001DBE48 (world.cpp) and func_0011AB58 (script_machine.cpp) walk them. Written for this
// project from what retail's code does (build/swarm/st3/groups.tsv, g3296).
#ifndef QUEUED_CALL_H
#define QUEUED_CALL_H

#include "common.h"

struct QueuedCall {
    union {
        void* code;         // 0x00: the function, as func_001DBCC8 stores it and func_001DBC60, func_001DBD40 compare it
        void (*fn)(void* arg, s32 b, s32 c);    // 0x00: func_001DBE48 calls it with arg, k2, k3; func_0011AB58 compares it
        void (*notify)(void* arg, s32 kind, void* payload); // 0x00: an animation player's callbacks, told a message and its object (func_0012F760)
    };
    void* arg;              // 0x04: the object the call is for
    s32 k2;                 // 0x08
    union {
        s32 k3;             // 0x0C
        void* eventArg;     // 0x0C: k3 as a pointer: the argument record of a queued RunScriptEventHandler
                            // call (func_0011AB58 compares its value, the script machine marks it)
    };
    QueuedCall* next;          // 0x10
};

typedef char check_QueuedCall[sizeof(QueuedCall) == 0x14 ? 1 : -1];

#endif
