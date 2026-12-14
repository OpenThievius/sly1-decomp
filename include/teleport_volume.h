// SPDX-License-Identifier: CC0-1.0
// Class 0x34 (descriptor g_teleportVolumeClass, 0x5B0 bytes), the teleport volume: whatever
// touches it is moved, stopped, to a set place. Two lists of ids (object ids, then class ids) say
// which objects it ignores, or which are all it does not (its ignores-contact test,
// TestTeleportVolumeIgnoresContact). At set-up it takes the place from its one point child
// (StartTeleportVolume, its start method) or finds an object by id whose position is the place. A
// contact (HandleTeleportVolumeContact) makes the other party pendingTarget, unless the last object
// it placed is still within twice that object's outer radius of the place; its update method
// (UpdateTeleportVolume) then zeroes that object's velocity and spin and sets its position to the
// place. [inference: Fire Down Below's hot coals, which the developer commentary says are
// teleported back to the top]
// Written for this project from what the game's code does (src/game/placed_object.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its offset. The class adds no slot to 0x03's descriptor.
#ifndef TELEPORT_VOLUME_H
#define TELEPORT_VOLUME_H

#include "collider.h"

struct TeleportVolume : Collider {
    s32 acceptsListed;      // 0x550: 1 when the lists name what it ignores (TestTeleportVolumeIgnoresContact), 0 when it ignores all but them
    ObjectIdList objectIds; // 0x554: object ids (AddTeleportVolumeId)
    ObjectIdList classIds;  // 0x568: class ids (AddTeleportVolumeClassId)
    u8 pad57C[0x580 - 0x57C];
    s32 mode;               // 0x580: TeleportVolumeMode: TELEPORT_AT_POINT when pos holds the place, taken from
                            // the one point child, TELEPORT_AT_FOUND when found holds the object found by id
    u8 pad584[0x590 - 0x584];
    union {
        s32 id;             // 0x590: -1 at set-up, then the id to find
        PlacedObject* found; // 0x590: the object found by that id (mode 2): the place is its position
        Vec4 pos;           // 0x590: the point child's position (mode 1): the place
    };
    PlacedObject* pendingTarget;     // 0x5A0: the object that touched it, which the update method moves to the place, then keeps in placedTarget
    PlacedObject* placedTarget;      // 0x5A4: the last object it moved; while that is within twice its own outer radius of the place, no contact takes another
    u8 pad5A8[0x5B0 - 0x5A8];
};

typedef char check_TeleportVolume[sizeof(TeleportVolume) == 0x5B0 ? 1 : -1];

// TeleportVolume::mode: where the volume puts the objects that touch it.
enum TeleportVolumeMode {
    TELEPORT_INACTIVE = 0,
    TELEPORT_AT_POINT = 1,  // at the position of its point child, taken at set-up
    TELEPORT_AT_FOUND = 2,  // at the position of the object its id names
};

// The methods; a slot's function takes its class's object.
void InitTeleportVolume(TeleportVolume* self);                      // class 0x34's init method
void CopyTeleportVolume(TeleportVolume* self, TeleportVolume* src); // class 0x34's copy method
void StartTeleportVolume(TeleportVolume* self);                     // class 0x34's start method
void UpdateTeleportVolume(TeleportVolume* self, f32 dt);            // class 0x34's update method
s32 TestTeleportVolumeIgnoresContact(TeleportVolume* self, Collider* key); // class 0x34's ignores-contact test
void AddTeleportVolumeId(TeleportVolume* self, s32 id);             // the first list's add
void AddTeleportVolumeClassId(TeleportVolume* self, s32 id);              // the second list's add

#endif
