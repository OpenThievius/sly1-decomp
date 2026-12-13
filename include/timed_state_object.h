// SPDX-License-Identifier: CC0-1.0
// Class 0x27 (descriptor g_timedStateClass, 0x570 bytes): a collision object with three states that
// moves on to the next after a time or when it is hit (SetTimedState sets the state, its update
// method UpdateTimedState runs it). Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
#ifndef TIMED_STATE_OBJECT_H
#define TIMED_STATE_OBJECT_H

#include "collider.h"

// The masked collider at +0x560 that held the object (AttachMaskedColliderChildren), as
// TestTimedStateIgnoresContact reads it.
struct TimedStateFilterObject {
    u8 pad0[0x694];
    s32 allowsTimedStateContacts; // 0x694: set, the timed state objects it held ignore every other timed state object (TestTimedStateIgnoresContact)
};

struct TimedStateObject : Collider {
    s32 state;              // 0x550: SetTimedState sets it
    f32 stamp;              // 0x554: the clock when the state changed (g_gameTime)
    f32 limit;              // 0x558: how long state 1 lasts
    f32 param;              // 0x55C: handed to FadeOutPlacedObject when the state becomes 2
    TimedStateFilterObject* child; // 0x560
    s32 acceptAll;          // 0x564: set, it ignores even other timed state objects (TestTimedStateIgnoresContact)
    u8 pad568[0x570 - 0x568];
};

typedef char check_TimedStateObject[sizeof(TimedStateObject) == 0x570 ? 1 : -1];

void HandleTimedStateNotification(TimedStateObject* self, s32 kind, void* msg);     // notification handler
void UpdateTimedState(TimedStateObject* self, f32 dt);                              // update
s32 TestTimedStateIgnoresContact(TimedStateObject* self, Collider* other);          // contact-ignore test
void SetTimedState(TimedStateObject* self, s32 state);                              // sets the state

#endif
