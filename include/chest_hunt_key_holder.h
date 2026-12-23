// SPDX-License-Identifier: CC0-1.0
// ChestHuntKeyHolder (g_chestHuntKeyHolderClass), what holds the treasure key of Treasure in the
// Depths: once every chest is opened it opens, lets the key go and flies it to the submarine
// (chest_hunt.cpp).
#ifndef CHEST_HUNT_KEY_HOLDER_H
#define CHEST_HUNT_KEY_HOLDER_H

#include "collider.h"

struct ChestHuntManager; // chest_hunt_manager.h
struct TriggeredEffect;  // triggered_effect.h
struct AnimationPlayer;  // pose_source.h

struct ChestHuntKeyHolder : Collider {
    s32 state;              // a ChestHuntKeyHolderState (chest_hunt.cpp), -1 at set-up
    f32 stateStartTime;     // when it was entered
    ChestHuntManager* chestHunt; // the manager that opens it; without one it leaves the level at start
    PlacedObject* key;      // the treasure key, found under its first child
    Animation* openAnimation;
    AnimationPlayer* animationPlayer; // the player of openAnimation
    TriggeredEffect* openEffect; // the effects of its opening
    u8 reserved[4];
};

typedef char check_ChestHuntKeyHolder[sizeof(ChestHuntKeyHolder) == 0x570 ? 1 : -1];

#endif
