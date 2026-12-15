// SPDX-License-Identifier: CC0-1.0
// Class 0x4A (descriptor g_clockwerkBossClass, 0x620 bytes), the flying Clockwerk of the last fight: the
// level's script sets its mode (ClockwerkBossMode, boss_stage.h; SetClockwerkBossMode makes it the
// world's active follower and starts that mode's blend animation), it shows its power meter
// (ShowClockwerkBossBar), turns its head to the jetpack (its look blend) and plays a hit animation
// when a shot hits the object the script sets (weakPoint) [inference: the spot Carmelita marks]. Written for this project from what the game's code does
// (src/game/clockwerk_boss.cpp).
//
// Its fields follow class 0x03's; its size is the one the descriptor gives.
#ifndef CLOCKWERK_BOSS_H
#define CLOCKWERK_BOSS_H

#include "collider.h"
#include "blend_item_slot.h"

struct AnimationPlayer;

struct ClockwerkBoss : Collider {
    s32 mode;               // its ClockwerkBossMode
    f32 modeTime;           // the clock when the mode was set; never read
    AnimationPlayer* modePlayer; // the player of the mode's animation (ReplaceAnimationPlayer)
    BlendItemSlot flightItems[4]; // the flight blend's clips and weights (StartClockwerkBoss, UpdateClockwerkBoss)
    BlendAnimation* flightBlend; // the blend mode 0 plays
    BlendItemSlot hoverItems[4]; // the hover blend's clips and weights
    BlendAnimation* hoverBlend; // the blend mode 1 plays
    BlendItemSlot lookItems[5]; // the look blend's clips and weights: ahead, pitch up and down, yaw toward +y and -y
    BlendAnimation* lookBlend; // the five-way blend that turns his head to the jetpack (SetClockwerkBossLookEnabled)
    AnimationPlayer* lookPlayer; // its player (ReplaceAnimationPlayer)
    PlacedObject* weakPoint; // set by the script (a pointer property, type 0x2003); a shot counts only when its event's target is this object (HandleClockwerkBossObjectEvent)
    Animation* hitAnimation; // the animation a hit plays (SetClockwerkBossHitAnimation finds it by id)
    AnimationPlayer* hitPlayer; // its player (PlayClockwerkBossHitAnimation), stopped once its speed has run to 0
};

typedef char check_ClockwerkBoss[sizeof(ClockwerkBoss) == 0x620 ? 1 : -1];

#endif
