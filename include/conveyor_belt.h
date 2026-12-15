// SPDX-License-Identifier: CC0-1.0
// Class 0x39 (descriptor g_conveyorBeltClass, 0x560 bytes), the conveyor belt: a collider that
// carries what touches it. Its resolve-contact method (ResolveConveyorBeltContact) gives its own
// touching point of each contact a surface velocity along the cross product of the belt's Y axis
// and the contact normal, at its speed, which enters the contact's relative velocity and so moves
// the other body; ApplyConveyorBeltScroll sets its first scroll animator (texture animator type 6)
// moving at -speed times its two factors, so the surface's texture moves with it.
// SetConveyorBeltSpeed (a level and script property) changes the speed and clears its root's
// settled state, so what rests on it is carried at the new speed. Written for this project from
// what the game's code does (src/game/pickup.cpp).
#ifndef CONVEYOR_BELT_H
#define CONVEYOR_BELT_H

#include "collider.h"
struct BufferedStream;  // buffered_stream.h
struct ConveyorBelt;

struct ConveyorBelt : Collider {
    f32 speed;              // 0x550: how fast it carries what touches it; 100.0 at set-up (the init method), SetConveyorBeltSpeed changes it
    f32 factorX;            // 0x554: the texture's U scroll per unit of speed, negated; read after the collision prefix (the load method)
    f32 factorY;            // 0x558: the texture's V scroll per unit of speed, negated; read after factorX
    u8 pad55C[0x560 - 0x55C];
};

typedef char check_ConveyorBelt[sizeof(ConveyorBelt) == 0x560 ? 1 : -1];

void InitConveyorBelt(ConveyorBelt* self);                  // init method
void LoadConveyorBelt(ConveyorBelt* self, BufferedStream* p); // load method
void StartConveyorBelt(ConveyorBelt* self);                 // start method

#endif
