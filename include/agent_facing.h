// SPDX-License-Identifier: CC0-1.0
// Turning an agent toward something.
#ifndef AGENT_FACING_H
#define AGENT_FACING_H

#include "common.h"
#include "agent.h"
#include "heading_direction.h"
#include "functions/agent.h"
#include "functions/transform_object.h"

// Turns an agent toward a point of the world.
inline void FaceAgentTowardPoint(Agent* self, const Vec4& point)
{
    SetAgentFacingAngles(self, GetHeadingBetween(self->worldPos, point), 0.0f);
}

// Turns an agent the way an object faces.
inline void FaceAgentAlongObject(Agent* self, BaseObject* object)
{
    Mat3 facing;
    GetObjectWorldRotation(object, &facing);
    SetAgentFacingAngles(self, GetRotationHeading(facing), 0.0f);
}

#endif
