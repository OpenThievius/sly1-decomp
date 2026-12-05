// SPDX-License-Identifier: CC0-1.0
// Class 0x4A (descriptor g_clockwerkBossClass, 0x620 bytes), the flying Clockwerk of the last fight: the
// level's script sets its mode (ClockwerkBossMode, boss_stage.h; SetClockwerkBossMode makes it the
// world's active follower and starts that mode's blend animation), it shows its power meter
// (ShowClockwerkBossBar), turns its head to the jetpack (its look blend) and plays a hit animation
// when a shot hits the object the script sets (weakPoint) [inference: the spot Carmelita marks]. Written for this project from what retail's code does
// (config/us/classes.tsv; src/main/clockwerk_boss.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef CLOCKWERK_BOSS_H
#define CLOCKWERK_BOSS_H

#include "collider.h"

struct AnimationPlayer;

// One weight of a group BuildCombinedBlendAnimation combines: 12 bytes each.
struct BlendWeight3 {
    f32 w;                  // 0x00
    u8 pad04[8];
};

struct ClockwerkBoss : Collider {
    s32 mode;               // 0x550: its ClockwerkBossMode
    f32 modeTime;           // 0x554: the clock when the mode was set
    AnimationPlayer* modePlayer; // 0x558: the player of the mode's animation (ReplaceAnimationPlayer)
    union {
        struct {
            u8 grpA[0x24];  // 0x55C: the first group of BuildCombinedBlendAnimation (StartClockwerkBoss)
            f32 fA;         // 0x580: 1.0
            u8 pad584[0x58C - 0x584];
        };
        BlendWeight3 flightWeights[4]; // 0x55C: its four weights (UpdateClockwerkBoss)
    };
    void* flightBlend;      // 0x58C: the blend mode 0 plays
    union {
        struct {
            f32 fB;         // 0x590: 1.0, the second group
            u8 padB[0x5C0 - 0x594];
        };
        BlendWeight3 hoverWeights[4]; // 0x590: its four weights
    };
    void* hoverBlend;       // 0x5C0: the blend mode 1 plays
    union {
        struct {
            f32 fC;         // 0x5C4: 1.0, the third group
            u8 padC[0x600 - 0x5C8];
        };
        BlendWeight3 lookWeights[5]; // 0x5C4: its five weights
    };
    void* lookBlend;        // 0x600: the five-way blend that turns his head to the jetpack (SetClockwerkBossLookEnabled)
    AnimationPlayer* lookPlayer; // 0x604: its player (ReplaceAnimationPlayer)
    PlacedObject* weakPoint; // 0x608: set by the script (a pointer property, type 0x2003); a shot counts only when its event's target is this object (HandleClockwerkBossObjectEvent)
    void* hitAnimation;     // 0x60C: the animation a hit plays (SetClockwerkBossHitAnimation finds it by id)
    AnimationPlayer* hitPlayer; // 0x610: its player (PlayClockwerkBossHitAnimation), stopped once its speed has run to 0
    u8 pad614[0x620 - 0x614];
};

typedef char check_ClockwerkBoss[sizeof(ClockwerkBoss) == 0x620 ? 1 : -1];

#endif
