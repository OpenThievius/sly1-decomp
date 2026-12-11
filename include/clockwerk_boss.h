// SPDX-License-Identifier: CC0-1.0
// Class 0x4A (descriptor g_clockwerkBossClass, 0x620 bytes), the flying Clockwerk of the last fight: the
// level's script sets its mode (ClockwerkBossMode, boss_stage.h; SetClockwerkBossMode makes it the
// world's active follower and starts that mode's blend animation), it shows its power meter
// (ShowClockwerkBossBar), turns its head to the jetpack (its look blend) and plays a hit animation
// when a shot hits the object the script sets (weakPoint) [inference: the spot Carmelita marks]. Written for this project from what retail's code does
// (matching/config/us/classes.tsv; src/game/clockwerk_boss.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef CLOCKWERK_BOSS_H
#define CLOCKWERK_BOSS_H

#include "collider.h"

struct AnimationPlayer;

// One item of a blend BuildCombinedBlendAnimation combines, in a 12-byte slot (its stride): the
// item's weight (SetBlendItemWeights) and its clip, which the object's link table fills
// (g_clockwerkBossLinks).
struct BlendItemSlot {
    f32 weight;             // 0x00
    Animation* clip;        // 0x04
    u8 pad08[4];
};

struct ClockwerkBoss : Collider {
    s32 mode;               // 0x550: its ClockwerkBossMode
    f32 modeTime;           // 0x554: the clock when the mode was set
    AnimationPlayer* modePlayer; // 0x558: the player of the mode's animation (ReplaceAnimationPlayer)
    BlendItemSlot flightItems[4]; // 0x55C: the flight blend's clips and weights (StartClockwerkBoss, UpdateClockwerkBoss)
    RuntimeAnimation* flightBlend; // 0x58C: the blend mode 0 plays
    BlendItemSlot hoverItems[4]; // 0x590: the hover blend's clips and weights
    RuntimeAnimation* hoverBlend; // 0x5C0: the blend mode 1 plays
    BlendItemSlot lookItems[5]; // 0x5C4: the look blend's clips and weights: ahead, pitch up and down, yaw toward +y and -y
    RuntimeAnimation* lookBlend; // 0x600: the five-way blend that turns his head to the jetpack (SetClockwerkBossLookEnabled)
    AnimationPlayer* lookPlayer; // 0x604: its player (ReplaceAnimationPlayer)
    PlacedObject* weakPoint; // 0x608: set by the script (a pointer property, type 0x2003); a shot counts only when its event's target is this object (HandleClockwerkBossObjectEvent)
    Animation* hitAnimation; // 0x60C: the animation a hit plays (SetClockwerkBossHitAnimation finds it by id)
    AnimationPlayer* hitPlayer; // 0x610: its player (PlayClockwerkBossHitAnimation), stopped once its speed has run to 0
    u8 pad614[0x620 - 0x614];
};

typedef char check_ClockwerkBoss[sizeof(ClockwerkBoss) == 0x620 ? 1 : -1];

#endif
