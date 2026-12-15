// SPDX-License-Identifier: CC0-1.0
// Class 0x45 (descriptor g_chestHuntKeyHolderClass, 0x570 bytes), a direct child of class 0x03:
// the holder of the chest hunt's treasure key (class 0x59, among its children). Once the chest
// hunt manager has every chest opened it opens, releases the key and flies it to the manager's
// submarine (chest_hunt.cpp). Written for this project from what the game's code does; its
// descriptor has class 0x03's slots (desc03()).
#ifndef CHEST_HUNT_KEY_HOLDER_H
#define CHEST_HUNT_KEY_HOLDER_H

#include "collider.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct MemberObject;      // transform_object.h

struct ChestHuntKeyHolder : Collider {
    s32 state;      // 0x550: -1 at set-up (InitChestHuntKeyHolder)
    f32 stateTime;  // 0x554: the time of the last state change (SetChestHuntKeyHolderState)
    ChestHuntManager* controller; // 0x558: the chest hunt manager whose watched object the key flies to (ResolveChestHuntManagerLinks); without one the start method takes it out of the world
    PlacedObject* key;      // 0x55C: the level's treasure key, found among its children by the start method (FindFirstObjectOfClass)
    Animation* startAnimation; // 0x560
    AnimationPlayer* activeHandle; // 0x564: the handle SetChestHuntKeyHolderState starts (CreateAnimationPlayerWithoutPresetTargets)
    MemberObject* notifyRecord; // 0x568: the member (class 0x77) or member group (0x78) the load method finds
                            //         (FindOrBuildMemberGroup); SetChestHuntKeyHolderState sends it a message
    u8 reserved[0x570 - 0x56C];
};

typedef char check_ChestHuntKeyHolder[sizeof(ChestHuntKeyHolder) == 0x570 ? 1 : -1];

#endif
