// SPDX-License-Identifier: CC0-1.0
// A hit one object hands another through its slot 76 (ApplyHitToPlayer, ApplyHitToAgent, ...):
// its kind, its sender and a callback the receiver may call. InitHitRequest (path_follower.cpp)
// fills it; its senders build it on their stacks. Written for this project from what retail's
// code does.
#ifndef HIT_REQUEST_H
#define HIT_REQUEST_H

#include "common.h"

struct HitRequest {
    s32 mode;               // 0x00: the HitKind (hit_kind.h)
    void* owner;            // 0x04: the sender
    void* c;                // 0x08: the sender again, what the callback is called with
    union {
        void (*fn)(void);   // 0x0C: func_001EB748
        void (*reply)(void* c, void* receiver);  // 0x0C: called with c by the receiver (func_001C3D60)
        s32 d;              // 0x0C: func_001DE910
    };
};

#endif
