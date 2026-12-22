// SPDX-License-Identifier: CC0-1.0
// TeleportVolume (descriptor g_teleportVolumeClass, 0x5B0 bytes): whatever touches it is put, at rest, at a
// set place. The hot coals of Fire Down Below probably go back to the top through one.
#ifndef TELEPORT_VOLUME_H
#define TELEPORT_VOLUME_H

#include "collider.h"
#include "point_object.h"

struct TeleportVolume : Collider {
    s32 ignoresListed;      // 1: the objects of the lists pass through it; 0: only they are moved
    ObjectIdList objectIds;
    ObjectIdList classIds;
    u8 reserved[4];
    s32 mode;               // a TeleportVolumeMode: which member below holds the place
    union {
        s32 id;             // before its start: the id of found, or -1
        PointObject* found; // TELEPORT_AT_FOUND: the place is this point
        Vec4 pos;           // TELEPORT_AT_POINT: the place
    };
    Collider* pendingTarget; // the object that touched it, moved at the next update
    Collider* placedTarget; // the last one moved: nothing else is until it is twice its radius away
    u8 reservedTail[8];
};

typedef char check_TeleportVolume[sizeof(TeleportVolume) == 0x5B0 ? 1 : -1];

// TeleportVolume::mode: where the volume puts what touches it.
enum TeleportVolumeMode {
    TELEPORT_INACTIVE = 0,
    TELEPORT_AT_POINT = 1,  // where its only child was at the start
    TELEPORT_AT_FOUND = 2,  // at the point object its id names
};

#endif
