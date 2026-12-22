// SPDX-License-Identifier: CC0-1.0
// ActivationGroup (descriptor g_activationGroupClass, 0x68 bytes): up to eight objects that start and
// freeze together. The group is active while any member is near the camera (UpdateGroupsNearCamera).
#ifndef ACTIVATION_GROUP_H
#define ACTIVATION_GROUP_H

#include "base_object.h"

struct PlacedObject;

// The objects of an activation group, or the roots an animation player drives, as RegisterObjectGroup and
// UnregisterObjectGroup take them.
struct ObjectSet {
    u8 reserved[8];
    s32 count;
    union {
        BaseObject** items;
        PlacedObject** objects;
    };
};

// The most members of an activation group.
#define ACTIVATION_GROUP_ID_CAPACITY 8

struct ActivationGroup : BaseObject {
    s32 idCount;
    s32 ids[ACTIVATION_GROUP_ID_CAPACITY]; // its members' ids, looked up under its parent at its start
    ObjectSet found;
};

typedef char check_ActivationGroup[sizeof(ActivationGroup) == 0x68 ? 1 : -1];

#endif
