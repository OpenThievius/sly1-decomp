// SPDX-License-Identifier: CC0-1.0
// ChestHuntKeyHolder (descriptor g_chestHuntKeyHolderClass, 0x570 bytes), a direct child of
// Collider: the holder of the chest hunt's treasure key (among its children). Once the chest hunt
// manager has every chest opened it opens, releases the key and flies it to the manager's submarine
// (chest_hunt.cpp). Its descriptor has Collider's slots (ColliderDescriptor).
#ifndef CHEST_HUNT_KEY_HOLDER_H
#define CHEST_HUNT_KEY_HOLDER_H

#include "collider.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct TriggeredEffect;      // transform_object.h

struct ChestHuntKeyHolder : Collider {
    s32 state;      // -1 at set-up (InitChestHuntKeyHolder)
    f32 stateTime;  // the time of the last state change (SetChestHuntKeyHolderState)
    ChestHuntManager* controller; // the chest hunt manager whose watched object the key flies to (ResolveChestHuntManagerLinks); without one the start method takes it out of the world
    PlacedObject* key;      // the level's treasure key, found among its children by the start method (FindFirstObjectOfClass)
    Animation* startAnimation;
    AnimationPlayer* activeHandle; // the handle SetChestHuntKeyHolderState starts (CreateAnimationPlayerForObject)
    TriggeredEffect* notifyRecord; // the member (TriggeredEffect) or member group (0x78) the load method finds
                            //         (FindOrGroupTriggeredEffects); SetChestHuntKeyHolderState sends it a message
    u8 reserved[4];
};

typedef char check_ChestHuntKeyHolder[sizeof(ChestHuntKeyHolder) == 0x570 ? 1 : -1];

#endif
