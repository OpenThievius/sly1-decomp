// SPDX-License-Identifier: CC0-1.0
// Where the animation of the player's state is.
#ifndef PLAYER_ANIMATION_H
#define PLAYER_ANIMATION_H

#include "common.h"
#include "animation.h"
#include "controllable.h"
#include "functions/character.h"
#include "functions/math_helpers.h"

// Returns how far through its clip the animation of the player's state is, 0 to 1, read g_phaseTimeOffset ahead.
inline f32 GetStateAnimationPhase(Player* self)
{
    AnimationPlayer* animPlayer = self->stateAnimPlayer;
    return WrapModulo((animPlayer->time + g_phaseTimeOffset * animPlayer->speed) / animPlayer->anim->length, 1.0f);
}

#endif
