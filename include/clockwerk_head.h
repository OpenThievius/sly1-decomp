// SPDX-License-Identifier: CC0-1.0
// ClockwerkHead (descriptor g_clockwerkHeadClass, 0x570 bytes), Clockwerk's head at the end of the fight:
// 16 hits on its power meter (4 segments of 4) beat the boss and start the ending movie
// (ClockwerkHeadState, boss_stage.h).
#ifndef CLOCKWERK_HEAD_H
#define CLOCKWERK_HEAD_H

#include "collider.h"

struct AnimationPlayer;

struct ClockwerkHead : Collider {
    s32 state;              // a ClockwerkHeadState
    f32 startTime;          // the clock when the state was set
    s32 hitsLeft;           // 16 unless the level sets another number; at 0 he is defeated
    Animation* hitAnimation; // what a hit plays: a cane swing's, or one with no animation of its own
    Animation* altHitAnimation; // the other cane swing's
    Animation* thirdHitAnimation; // the jump attack's
    AnimationPlayer* hitPlayer; // the player of the last hit's animation, until it has run to its end
};

typedef char check_ClockwerkHead[sizeof(ClockwerkHead) == 0x570 ? 1 : -1];

#endif
