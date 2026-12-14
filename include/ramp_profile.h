// SPDX-License-Identifier: CC0-1.0
// How ApproachValueWithRamp moves a value to a target: at most maxSpeed a
// second, slowing to endSpeed over the last rampTime seconds; ApproachValueClampingVelocity also limits the
// change of speed to maxAccel. The 16-byte records of .data (g_worldValueFallRamp, g_warpMarkRampFromMenu ...) are
// read as these. Written for this project from what the game's code does.
#ifndef RAMP_PROFILE_H
#define RAMP_PROFILE_H

#include "common.h"

struct RampProfile {
    f32 maxSpeed;           // 0x00
    f32 endSpeed;           // 0x04: the speed at the target
    f32 rampTime;           // 0x08: the seconds it takes to slow from maxSpeed to endSpeed
    f32 maxAccel;           // 0x0C: 0 for none (ApproachValueClampingVelocity)

    // The first three fields, as a caller fills a profile of its own on the stack
    // (UpdateChestHuntKeyHolder).
    void Set(f32 max, f32 end, f32 time)
    {
        maxSpeed = max;
        endSpeed = end;
        rampTime = time;
    }
};

// The first three fields of a RampProfile, all ApproachValueWithRamp reads: a ramp kept in 12
// bytes and copied whole (TurningCollider's sink, rest and turn ramps, and their defaults).
struct RampProfileHead {
    f32 maxSpeed;           // 0x00
    f32 endSpeed;           // 0x04
    f32 rampTime;           // 0x08
};

#endif
