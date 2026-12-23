// SPDX-License-Identifier: CC0-1.0
// The cone guard, an agent that sees in a cone (cone_guard.cpp).
#ifndef CONE_GUARD_H
#define CONE_GUARD_H

#include "agent.h"

struct ZoneShape;       // transform_object.h

// A guard without a flashlight (also the ghosts, the fire slugs and Sir Raleigh): it sees all around up
// close and in a narrowing cone further out, through anything in the way, but only a target on its
// leash: inside leashZone, or within leashDistance and leashHeight of where the guard started. Once it
// has seen the target it keeps seeing it until the target leaves the leash. It never searches.
struct ConeGuard : Agent {
    f32 leashDistance;
    f32 leashHeight;
    s32 leashZoneId;
    ZoneShape* leashZone;   // replaces the two distances
    f32 nearRange;          // up to this distance it sees to nearAngle either side
    f32 farRange;           // up to this one the angle narrows to farAngle; it sees no further
    f32 farAngle;
    f32 nearAngle;
    s32 sightZoneId;
    ZoneShape* sightZone;   // a target in it is seen whatever its distance and bearing
    union {
        struct {
            s32 engaged;    // it has seen the target
            s32 launched;   // an object pool launched it: it sees its target anywhere on its leash
        };
        s64 engagedOrLaunched; // both, tested at once
    };
    s32 disabled;           // it sees nothing
    u8 reserved[12];
};

typedef char check_ConeGuard[sizeof(ConeGuard) == 0xC50 ? 1 : -1];

#endif
