// SPDX-License-Identifier: CC0-1.0
// CLASS_CLOCKWERK_BOSS (descriptor g_clockwerkBossClass, 0x620 bytes), the flying Clockwerk of the
// last fight: the level's script sets its mode (ClockwerkBossMode, boss_stage.h;
// SetClockwerkBossMode makes it the world's active follower and starts that mode's blend
// animation), it shows its power meter (ShowClockwerkBossBar), turns its head to the jetpack (its
// look blend) and plays a hit animation when a shot hits the object the script sets (weakPoint)
// [inference: the spot Carmelita marks].
//
// Its fields follow Collider's; its size is the one the descriptor gives.
#ifndef CLOCKWERK_BOSS_H
#define CLOCKWERK_BOSS_H

#include "collider.h"
#include "blend_item_slot.h"

struct AnimationPlayer;

// Clockwerk's blend clips: four for flight (items 0 and 2 by his velocity along his x axis, plus or
// minus, item 1 the rest, and a fourth held at g_clockwerkFourthBlendWeight), four for hovering
// (rest, along x, and either way along y) and five for his look (ahead, then two by pitch and two
// by yaw).
#define CLOCKWERK_FLIGHT_CLIP_COUNT 4
#define CLOCKWERK_HOVER_CLIP_COUNT 4
#define CLOCKWERK_LOOK_CLIP_COUNT 5

struct ClockwerkBoss : Collider {
    s32 mode;               // its ClockwerkBossMode
    f32 modeTime;           // the clock when the mode was set; never read
    AnimationPlayer* modePlayer; // the player of the mode's animation (ReplaceAnimationPlayer)
    BlendItemSlot flightItems[CLOCKWERK_FLIGHT_CLIP_COUNT]; // the flight blend's clips and weights (StartClockwerkBoss, UpdateClockwerkBoss)
    BlendAnimation* flightBlend; // the blend mode 0 plays
    BlendItemSlot hoverItems[CLOCKWERK_HOVER_CLIP_COUNT]; // the hover blend's clips and weights
    BlendAnimation* hoverBlend; // the blend mode 1 plays
    BlendItemSlot lookItems[CLOCKWERK_LOOK_CLIP_COUNT]; // the look blend's clips and weights: ahead, pitch up and down, yaw toward +y and -y
    BlendAnimation* lookBlend; // the five-way blend that turns his head to the jetpack (SetClockwerkBossLookEnabled)
    AnimationPlayer* lookPlayer; // its player (ReplaceAnimationPlayer)
    PlacedObject* weakPoint; // set by the script (a pointer property, type 0x2003); a shot counts only when its event's target is this object (HandleClockwerkBossObjectEvent)
    Animation* hitAnimation; // the animation a hit plays (SetClockwerkBossHitAnimation finds it by id)
    AnimationPlayer* hitPlayer; // its player (PlayClockwerkBossHitAnimation), stopped once its speed has run to 0
};

typedef char check_ClockwerkBoss[sizeof(ClockwerkBoss) == 0x620 ? 1 : -1];

#endif
