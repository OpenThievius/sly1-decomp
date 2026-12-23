// SPDX-License-Identifier: CC0-1.0
// Clockwerk's head, which Sly breaks up on foot to end the last fight (ClockwerkHead).
#ifndef CLOCKWERK_HEAD_H
#define CLOCKWERK_HEAD_H

#include "collider.h"

struct AnimationPlayer;

struct ClockwerkHead : Collider {
    s32 state;              // ClockwerkHeadState (boss_stage.h)
    f32 stateStartTime;     // when the state began
    s32 hitsLeft;
    Animation* hitAnimation; // what it plays when hit: by a forehand swing of the cane, or anything not below
    Animation* backhandHitAnimation; // by a backhand swing
    Animation* jumpAttackHitAnimation; // by the jump attack
    AnimationPlayer* hitPlayer;
};

typedef char check_ClockwerkHead[sizeof(ClockwerkHead) == 0x570 ? 1 : -1];

#endif
