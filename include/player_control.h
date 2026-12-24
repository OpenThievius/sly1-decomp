// SPDX-License-Identifier: CC0-1.0
// What several files share about the player: a hit on him, the sounds that answer a button, the row of his contacts
// with a body, and the way along a climbable or a rail that the stick holds.
#ifndef PLAYER_CONTROL_H
#define PLAYER_CONTROL_H

#include "common.h"
#include "player.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "functions/player.h"

// Hits Sly, who must exist. Returns whether the hit, or the one he is still hurt by, costs him a Lucky Charm or a life.
inline s32 HitPlayer(s32 kind, PlacedObject* source)
{
    HitRequest hit;
    InitHitRequest(&hit, kind, source);
    return g_player->descriptor()->applyHit(g_player, &hit);
}

// Plays a sound where the player is.
static inline void PlaySoundAtPlayer(Player* self, s32 effect, f32 volume, const f32& pitch = 0.0f)
{
    StartSoundEffect(effect, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, volume, pitch,
                     0.0f, NULL, NULL);
}

// Sounds that there is nothing near for Circle to work on.
static inline void PlayCircleRefusedSound(Player* self)
{
    PlaySoundAtPlayer(self, SOUND_EFFECT_COUNTDOWN_TICK, g_circleRefusedSoundVolume);
}

// FindContactRow for the player and a body (Collider::body), not just any collider of it. Null when there is none.
static inline ContactRow* FindPlayerContactRow(Player* self, Collider* body)
{
    ContactRow* row = self->contacts->head;
    while (row && row->other != body) {
        row = row->next;
    }
    return row;
}

// Updates the way along a climbable or a rail that the stick holds (pathStickSide). along is the stick's part along it,
// negative for backward. engageLevel is how far the stick is pushed when it picks a way, level when it keeps one.
static inline void UpdatePathStickSide(Player* self, f32 along, const f32& level, const f32& engageLevel)
{
    switch (self->pathStickSide) {
    case PATH_STICK_FORWARD:
        if (level < PATH_STICK_RELEASE) {
            self->pathStickSide = PATH_STICK_NONE;
        } else if (along < -PATH_STICK_REVERSE) {
            self->pathStickSide = PATH_STICK_BACKWARD;
        }
        break;
    case PATH_STICK_BACKWARD:
        if (level < PATH_STICK_RELEASE) {
            self->pathStickSide = PATH_STICK_NONE;
        } else if (along > PATH_STICK_REVERSE) {
            self->pathStickSide = PATH_STICK_FORWARD;
        }
        break;
    case PATH_STICK_NONE:
        if (engageLevel > PATH_STICK_ENGAGE) {
            if (along >= 0.0f) {
                self->pathStickSide = PATH_STICK_FORWARD;
            } else {
                self->pathStickSide = PATH_STICK_BACKWARD;
            }
        }
        break;
    }
}

#endif
