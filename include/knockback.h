// SPDX-License-Identifier: CC0-1.0
// How a hit throws what it strikes.
#ifndef KNOCKBACK_H
#define KNOCKBACK_H

#include "common.h"
#include "class_id.h"
#include "heading_direction.h"
#include "math_constants.h"
#include "player.h"
#include "player_state.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/object_class.h"
#include "functions/player.h"

// Throws an object with a velocity; if it is Sly, he is knocked back.
inline void KnockBackObject(PlacedObject* object, Vec4* velocity)
{
    object->descriptor()->setVelocity(object, velocity);
    if (IsObjectOfKind(object, CLASS_PLAYER)) {
        SetPlayerState((Player*)object, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// Throws Sly backward with a velocity: he is knocked back and turns to face the way he came from.
inline void ThrowPlayerBackward(Player* player, Vec4* velocity)
{
    player->descriptor()->setVelocity(player, velocity);
    player->heading = WrapAngle(ArctangentOfRatio(velocity->y, velocity->x) + PI);
    TurnCharacterTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

#endif
