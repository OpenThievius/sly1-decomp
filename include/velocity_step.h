// SPDX-License-Identifier: CC0-1.0
// How a velocity changes over a step (BuildVelocityStepMatrix): a drag, an acceleration, and a
// swirl that turns the velocity about an axis, so that what moves by it curls around the axis. An
// effect keeps one at +0xB0 (Effect::drag), a particle system one for all its moving particles
// (ParticleSystem::velocityStep); FillVelocityStep fills both from a spawn record. Written for this
// project from what the game's code does.
#ifndef VELOCITY_STEP_H
#define VELOCITY_STEP_H

#include "common.h"
#include "shapes.h"
#include "placed_object.h"  // Vec4

struct BaseObject;      // base_object.h

struct VelocityStep {
    f32 drag;           // 0x00: the velocity's change per second, as a share of it (negative slows it)
    u8 dragPadding[0xC]; // the rest of drag's quadword
    Vec4 acceleration;  // 0x10: added per second
    f32 swirlRate;      // 0x20: the turn of the velocity about swirlAxis, in radians a second
    u8 swirlRatePadding[0xC]; // the rest of swirlRate's quadword
    Vec4 swirlAxis;     // 0x30: unit length
    s32 swirlMode;      // 0x40: 1 takes swirlAxis in swirlFrame's axes
    BaseObject* swirlFrame; // 0x44: the object the axis is given in (LookSource::swirlFrame, the spawn record's
                        // target; FillVelocityStep); BuildVelocityStepMatrix turns the axis by its frame
};

typedef char check_VelocityStep[sizeof(VelocityStep) == 0x50 ? 1 : -1];

#endif
