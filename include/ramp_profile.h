// SPDX-License-Identifier: CC0-1.0
// How ApproachValueWithRamp moves a value to a target: at most maxSpeed a second, slowing to
// endSpeed over the last rampTime seconds; ApproachValueClampingVelocity also limits the change of
// speed to maxAccel. The 16-byte records of .data (g_worldValueFallRamp, g_warpMarkRampFromMenu
// ...) are read as these.
#ifndef RAMP_PROFILE_H
#define RAMP_PROFILE_H

#include "common.h"

// The ramp itself, all ApproachValueWithRamp reads, and so what it, ApproachAngleWithRamp,
// ApproachPointWithRamp and ApproachRotationWithRamp take (a RampProfile passes its `ramp`): kept
// in 12 bytes by the three-float ramps of .data, and copied whole where a caller keeps a ramp of its
// own (TurningCollider's sink, rest and turn ramps and their defaults, the Binocucom's aim ramps,
// the submarine's turn).
struct RampProfileHead {
    f32 maxSpeed;
    f32 endSpeed;           // the speed at the target
    f32 rampTime;           // the seconds it takes to slow from maxSpeed to endSpeed
};

struct RampProfile {
    RampProfileHead ramp;
    f32 maxAccel;           // 0 for none (ApproachValueClampingVelocity)

    // The ramp, as a caller fills a profile of its own on the stack (UpdateChestHuntKeyHolder).
    void Set(f32 max, f32 end, f32 time)
    {
        ramp.maxSpeed = max;
        ramp.endSpeed = end;
        ramp.rampTime = time;
    }
};

typedef char check_RampProfile[sizeof(RampProfile) == 0x10 ? 1 : -1];

#endif
