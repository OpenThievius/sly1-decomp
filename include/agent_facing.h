// SPDX-License-Identifier: CC0-1.0
// Turning an agent toward something.
#ifndef AGENT_FACING_H
#define AGENT_FACING_H

#include "common.h"
#include "agent.h"
#include "heading_direction.h"
#include "vu0.h"
#include "functions/agent.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/transform_object.h"

// Turns an agent toward a point of the world.
inline void FaceAgentTowardPoint(Agent* self, const Vec4& point)
{
    Vec4 toPoint;
    Vu0::Q(toPoint) = Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos));
    SetAgentFacingAngles(self, ArctangentOfRatio(toPoint.y, toPoint.x), 0.0f);
}

// Turns an agent the way an object faces.
inline void FaceAgentAlongObject(Agent* self, BaseObject* object)
{
    Mat3 facing;
    GetObjectWorldRotation(object, &facing);
    SetAgentFacingAngles(self, GetRotationHeading(facing), 0.0f);
}

#endif
