// SPDX-License-Identifier: CC0-1.0
// VelocityStep: how the velocity of an effect or of a system's particles changes over time
// (BuildVelocityStepMatrix): a drag, an acceleration, and a swirl that turns the velocity about an
// axis, so that what moves by it curls around the axis. FillVelocityStep fills one from a spawn
// record.
#ifndef VELOCITY_STEP_H
#define VELOCITY_STEP_H

#include "common.h"
#include "shapes.h"
#include "placed_object.h"

// Whose axes a swirl's axis is given in.
enum SwirlMode {
    SWIRL_AXIS_IN_WORLD = 0,
    SWIRL_AXIS_IN_TARGET = 1,   // those of the spawn's target (VelocityStep::swirlFrame), or the world's without one
};

struct VelocityStep {
    f32 drag;           // the velocity's change per second, as a share of it (negative slows it)
    Vec4 acceleration;  // added per second
    f32 swirlRate;      // the turn of the velocity about swirlAxis, in radians a second
    Vec4 swirlAxis;     // unit length
    s32 swirlMode;      // SwirlMode
    PlacedObject* swirlFrame; // the object the axis is given in
};

typedef char check_VelocityStep[sizeof(VelocityStep) == 0x50 ? 1 : -1];

#endif
