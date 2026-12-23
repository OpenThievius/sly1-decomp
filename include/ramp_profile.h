// SPDX-License-Identifier: CC0-1.0
// How a value is moved to a target (ApproachValueWithRamp and the functions like it for points, angles and
// rotations): at a top speed, slowing down over the last stretch.
#ifndef RAMP_PROFILE_H
#define RAMP_PROFILE_H

#include "common.h"

// The ramp.
struct RampProfileHead {
    f32 maxSpeed;
    f32 endSpeed;           // the speed at the target
    f32 rampTime;           // the seconds it takes to slow from maxSpeed to endSpeed

    void Set(f32 max, f32 end, f32 time)
    {
        maxSpeed = max;
        endSpeed = end;
        rampTime = time;
    }
};

// A ramp whose speed takes time to change (ApproachValueLimitingAcceleration).
struct RampProfile {
    RampProfileHead ramp;
    f32 maxAccel;           // unused by the functions that take a ramp alone

    void Set(f32 max, f32 end, f32 time)
    {
        ramp.maxSpeed = max;
        ramp.endSpeed = end;
        ramp.rampTime = time;
    }
};

typedef char check_RampProfile[sizeof(RampProfile) == 0x10 ? 1 : -1];

#endif
