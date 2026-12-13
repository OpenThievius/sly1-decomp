// SPDX-License-Identifier: CC0-1.0
// Class 0x45 (descriptor g_objectCreatorClass, 0x570 bytes), a direct child of class 0x03: a state
// (0x550) with an object it creates (0x55C). Written for this project from what retail's code
// does (matching/config/us/classes.tsv); one struct. Its
// descriptor has class 0x03's slots (desc03()).
#ifndef OBJECT_CREATOR_H
#define OBJECT_CREATOR_H

#include "collider.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct MemberObject;      // transform_object.h

struct ObjectCreator : Collider {
    s32 state;      // 0x550: -1 at set-up (InitObjectCreator)
    f32 stateTime;  // 0x554: the time of the last state change (SetObjectCreatorState)
    ChestHuntManager* controller; // 0x558: the chest hunt manager whose watched object the key flies to (ResolveChestHuntManagerLinks); without one the start method takes it out of the world
    PlacedObject* created;  // 0x55C: the level's treasure key, found among its children by the start method (FindFirstObjectOfClass)
    Animation* startAnimation; // 0x560
    AnimationPlayer* activeHandle; // 0x564: the handle SetObjectCreatorState starts (CreateAnimationPlayerWithoutPresetTargets)
    MemberObject* notifyRecord; // 0x568: the member (class 0x77) or member group (0x78) the load method finds
                            //         (FindOrBuildMemberGroup); SetObjectCreatorState sends it a message
    u8 pad56C[0x570 - 0x56C];
};

typedef char check_ObjectCreator[sizeof(ObjectCreator) == 0x570 ? 1 : -1];

#endif
