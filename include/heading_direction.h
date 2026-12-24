// SPDX-License-Identifier: CC0-1.0
// Headings, angles around z from the x axis: the horizontal unit vector at one (SetHeadingDirection), and the one a
// rotation faces.
#ifndef HEADING_DIRECTION_H
#define HEADING_DIRECTION_H

#include "common.h"
#include "placed_object.h"
#include "functions/arctangent_of_ratio.h"

struct HeadingDirection {
    f32 x;
    f32 y;
    f32 z;
};

// The heading of a rotation's x axis, the way an object turned by it faces.
inline f32 GetRotationHeading(const Mat3& rot)
{
    return ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
}

#endif
