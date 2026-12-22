// SPDX-License-Identifier: CC0-1.0
// ConveyorBelt (0x560 bytes): a collider that carries what touches it. Its contact points move with
// the belt's surface (ResolveConveyorBeltContact), and its texture scrolls along
// (ApplyConveyorBeltScroll).
#ifndef CONVEYOR_BELT_H
#define CONVEYOR_BELT_H

#include "collider.h"

struct ConveyorBelt : Collider {
    f32 speed;              // of the surface; 100 at set-up
    f32 scrollScaleU;       // the texture's scroll speed for a belt speed of 1, against the belt
    f32 scrollScaleV;
};

typedef char check_ConveyorBelt[sizeof(ConveyorBelt) == 0x560 ? 1 : -1];

#endif
