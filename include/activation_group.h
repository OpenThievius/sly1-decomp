// SPDX-License-Identifier: CC0-1.0
// ActivationGroup: up to eight placed objects of the level that are active or frozen together. The first member that
// decides settles it: one near the camera or forced on makes the group active, one forced off makes it inactive
// (UpdateGroupsNearCamera).
#ifndef ACTIVATION_GROUP_H
#define ACTIVATION_GROUP_H

#include "base_object.h"

struct PlacedObject;

// The objects of an activation group, a liquid volume and its floaters, or the roots an animation player drives,
// as RegisterActivationGroup and UnregisterActivationGroup take them.
struct ObjectSet {
    u8 reserved[8];         // unused
    s32 count;
    union {
        BaseObject** items;
        PlacedObject** objects;
    };
};

#define ACTIVATION_GROUP_ID_CAPACITY 8

struct ActivationGroup : BaseObject {
    s32 idCount;            // the ids of its members
    s32 ids[ACTIVATION_GROUP_ID_CAPACITY];
    ObjectSet members;      // the objects found with those ids
};

typedef char check_ActivationGroup[sizeof(ActivationGroup) == 0x68 ? 1 : -1];

#endif
