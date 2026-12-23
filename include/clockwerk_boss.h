// SPDX-License-Identifier: CC0-1.0
// Clockwerk in the air, the first two parts of the last fight (ClockwerkBoss). The level's script moves
// him and picks what he does (ClockwerkBossMode, boss_stage.h) and which of his parts a rocket can
// hurt: the one Carmelita's shot has stunned.
#ifndef CLOCKWERK_BOSS_H
#define CLOCKWERK_BOSS_H

#include "collider.h"
#include "blend_item_slot.h"

struct AnimationPlayer;

// The clips of his blends, picked by the way he moves and by where Sly is.
enum ClockwerkFlightClip {
    CLOCKWERK_FLIGHT_FORWARD = 0,
    CLOCKWERK_FLIGHT_LEVEL = 1,
    CLOCKWERK_FLIGHT_BACKWARD = 2,
    CLOCKWERK_FLIGHT_REST = 3,
    CLOCKWERK_FLIGHT_CLIP_COUNT
};
enum ClockwerkHoverClip {
    CLOCKWERK_HOVER_REST = 0,
    CLOCKWERK_HOVER_FORWARD = 1,
    CLOCKWERK_HOVER_LEFT = 2,
    CLOCKWERK_HOVER_RIGHT = 3,
    CLOCKWERK_HOVER_CLIP_COUNT
};
enum ClockwerkLookClip {
    CLOCKWERK_LOOK_AHEAD = 0,
    CLOCKWERK_LOOK_UP = 1,
    CLOCKWERK_LOOK_DOWN = 2,
    CLOCKWERK_LOOK_LEFT = 3,
    CLOCKWERK_LOOK_RIGHT = 4,
    CLOCKWERK_LOOK_CLIP_COUNT
};

struct ClockwerkBoss : Collider {
    s32 mode;               // ClockwerkBossMode
    f32 modeStartTime;      // the clock when the mode was set; unused
    AnimationPlayer* modePlayer; // plays the mode's blend
    BlendItemSlot flightItems[CLOCKWERK_FLIGHT_CLIP_COUNT];
    BlendAnimation* flightBlend;
    BlendItemSlot hoverItems[CLOCKWERK_HOVER_CLIP_COUNT];
    BlendAnimation* hoverBlend;
    BlendItemSlot lookItems[CLOCKWERK_LOOK_CLIP_COUNT];
    BlendAnimation* lookBlend; // turns his head to Sly, over the mode's blend
    AnimationPlayer* lookPlayer;
    PlacedObject* weakPoint; // the part a rocket hurts, set by the level's script
    Animation* hitAnimation; // what he plays when hurt, set by the script
    AnimationPlayer* hitPlayer;
};

typedef char check_ClockwerkBoss[sizeof(ClockwerkBoss) == 0x620 ? 1 : -1];

#endif
