// SPDX-License-Identifier: CC0-1.0
// Where a leap of Sly's lands.
#ifndef LEAP_LANDING_H
#define LEAP_LANDING_H

#include "common.h"
#include "game_clock.h"
#include "player.h"
#include "pose_source.h"
#include "functions/game_clock.h"

// Aims the pose source of Sly's leap at its landing, leapTime from now: his feet on landPoint, moving at landVel.
inline void SetLeapLanding(Player* self, f32 leapTime, const Vec4& landPoint, const Vec4& landVel)
{
    self->landingPoseSource->endTime = g_gameClock.time + leapTime;
    self->landingPoseSource->pos = landPoint;
    self->landingPoseSource->pos.z += PLAYER_FOOT_DEPTH;
    self->landingPoseSource->velocity = landVel;
}

#endif
