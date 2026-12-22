// SPDX-License-Identifier: CC0-1.0
// Debris (0x570 bytes): the pieces a breakable flings out when it breaks open (BreakOpen) or an
// explosive scatters when it blows (DetonateExplosive). A piece flies and tumbles once released, then
// fades out when it has been at rest for two frames or its time is up.
#ifndef DEBRIS_H
#define DEBRIS_H

#include "collider.h"

struct Breakable;       // masked_collider.h

enum DebrisState {
    DEBRIS_STATE_HELD = 0,      // not released yet
    DEBRIS_STATE_FLYING = 1,
    DEBRIS_STATE_FADING = 2,
};

struct Debris : Collider {
    s32 state;              // a DebrisState
    f32 stateSince;         // the clock when the state was set
    f32 maxFlightTime;      // it fades after flying this long; 10 seconds by default
    f32 fadeTime;           // 1.5 seconds by default
    Breakable* holder;      // the breakable that held it, or none
    s32 ignoresDebris;      // set, it passes through other debris
    u8 reserved[8];
};

typedef char check_Debris[sizeof(Debris) == 0x570 ? 1 : -1];

#endif
