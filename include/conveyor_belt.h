// SPDX-License-Identifier: CC0-1.0
// ConveyorBelt: a collider that carries what touches it. Each contact gets a surface velocity along
// the cross product of the belt's y axis and the contact normal (ResolveConveyorBeltContact), and
// the surface's texture scrolls to match (ApplyConveyorBeltScroll).
#ifndef CONVEYOR_BELT_H
#define CONVEYOR_BELT_H

#include "collider.h"

struct ConveyorBelt : Collider {
    f32 speed;              // 100 at set-up; SetConveyorBeltSpeed changes it
    f32 scrollPerSpeedU;    // the texture's scroll rate per unit of speed, negated
    f32 scrollPerSpeedV;
};

typedef char check_ConveyorBelt[sizeof(ConveyorBelt) == 0x560 ? 1 : -1];

#endif
