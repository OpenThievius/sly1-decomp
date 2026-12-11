// SPDX-License-Identifier: CC0-1.0
// The pose record a collider's slot captures each frame (CaptureColliderPose, the path
// follower's and the player's captures), which the camera reads.
#ifndef COLLIDER_POSE_H
#define COLLIDER_POSE_H

#include "common.h"
#include "placed_object.h"

struct ColliderPose {
    s32 flags;              // 0x00: bit 0 set in the player's grounded states
    u8 pad04[0x10 - 0x04];
    Vec4 position;          // 0x10: where the camera looks
    Vec4 dir;               // 0x20: the path's direction times the speed along it
    f32 heading;            // 0x30: the heading pointing back from the collider's facing (the
                            //       negated first row of its upright matrix): where a camera behind
                            //       it sits (FillPlayerPushRecord gives the facing itself while the
                            //       player is pushed along an object); the follow camera snaps and
                            //       R3 turns it to this angle
    f32 lookAheadDistance;  // 0x34: 100.0, scaled down as the player turns standing, 0 while he dies,
                            //       climbs or rolls: the camera looks this far in front of the collider
                            //       (ComputeTargetLookAheadOffset)
    f32 stampTime;          // 0x38: the time it was last stamped
    s32 turnAxis;           // 0x3C: the follow camera's turn axis when its object gives none
                            //       (UpdateFollowCameraController: 0 across the view, 1 along it);
                            //       1 while the player sneaks (CapturePlayerPose)
};

#endif
