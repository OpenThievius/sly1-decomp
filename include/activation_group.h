// SPDX-License-Identifier: CC0-1.0
// ActivationGroup (descriptor g_activationGroupClass, 0x68 bytes), an activation group: a direct
// child of BaseObject that names up to eight objects by id and makes them one group, which is
// started or frozen as a whole. Its start method (ResolveLookupIds) looks the ids up under its
// parent and registers the hits (RegisterObjectGroup), merging the members' link lists into one;
// each frame UpdateGroupsNearCamera then makes the whole group active (unfrozen) when any member is
// near the camera, else freezes it. Fields follow the parent's 0x34 bytes; pads keep each at its
// offset.
#ifndef ACTIVATION_GROUP_H
#define ACTIVATION_GROUP_H

#include "base_object.h"

struct PlacedObject;

// A list of object pointers allocated to size (ResolveLookupIds appends to it): an activation
// group's members as RegisterObjectGroup and UnregisterObjectGroup take them.
struct FoundList {
    u8 reserved[8];
    s32 count;
    union {
        BaseObject** items;
        PlacedObject** objects; // (MergeObjectGroupMembers, RegisterObjectGroup, UnregisterObjectGroup)
    };
};

// How many member ids an activation group has room for (ActivationGroup::ids).
#define ACTIVATION_GROUP_ID_CAPACITY 8

// 0x87: up to eight member ids (count idCount); ResolveLookupIds (its start method) looks each up
// under its parent (FindDescendantById) and keeps the hits in found, the group it registers.
struct ActivationGroup : BaseObject {
    s32 idCount;
    s32 ids[ACTIVATION_GROUP_ID_CAPACITY];
    FoundList found;
};

typedef char check_ActivationGroup[sizeof(ActivationGroup) == 0x68 ? 1 : -1];

#endif
