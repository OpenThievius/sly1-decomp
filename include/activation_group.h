// SPDX-License-Identifier: CC0-1.0
// Class 0x87 (descriptor g_activationGroupClass, 0x68 bytes), an activation group: a direct child
// of 0x01 that names up to eight objects by id and makes them one group, which is started or frozen
// as a whole. Its start method (ResolveLookupIds) looks the ids up under its parent and registers
// the hits (RegisterObjectGroup), merging the members' link lists into one; each frame
// UpdateGroupsNearCamera then makes the whole group active (unfrozen) when any member is near the
// camera, else freezes it. Written for this project from what the game's code does. Fields follow
// the parent's 0x34 bytes; pads keep each at its offset.
#ifndef ACTIVATION_GROUP_H
#define ACTIVATION_GROUP_H

#include "base_object.h"

struct PlacedObject;

// A list of object pointers allocated to size (ResolveLookupIds appends to it): an activation
// group's members as RegisterObjectGroup and UnregisterObjectGroup take them.
struct FoundList {
    u8 pad0[8];
    s32 count;              // 0x08
    union {
        BaseObject** items; // 0x0C
        PlacedObject** objects; // (MergeObjectGroupMembers, RegisterObjectGroup, UnregisterObjectGroup)
    };
};

// 0x87: up to eight member ids (count at 0x34); ResolveLookupIds (its start method) looks each up
// under its parent (FindDescendantById) and keeps the hits in found, the group it registers.
struct ActivationGroup : BaseObject {
    s32 idCount;            // 0x34
    s32 ids[8];             // 0x38
    FoundList found;        // 0x58..0x68
};

typedef char check_ActivationGroup[sizeof(ActivationGroup) == 0x68 ? 1 : -1];

void ResolveLookupIds(ActivationGroup* self);   // start method

#endif
