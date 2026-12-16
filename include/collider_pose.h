// SPDX-License-Identifier: CC0-1.0
// The pose record a collider's slot captures each frame (CaptureColliderPose, the path
// follower's and the player's captures), which the camera reads.
#ifndef COLLIDER_POSE_H
#define COLLIDER_POSE_H

#include "common.h"
#include "placed_object.h"

// ColliderPose::flags.
enum ColliderPoseFlag {
    COLLIDER_POSE_FLAG_NO_CAMERA_TURN = 0x1,    // the follow camera's free turn fades out (set in some of the player's states)
};

// The axis the follow camera turns about to keep its target in view (ColliderPose::turnAxis,
// CameraZone::axisMode; UpdateFollowCameraController).
enum CameraTurnAxis {
    CAMERA_TURN_AXIS_FROM_POSE = -1,    // CameraZone::axisMode only: the pose's turnAxis is taken
    CAMERA_TURN_AXIS_ACROSS = 0,        // across the view
    CAMERA_TURN_AXIS_ALONG = 1,         // along the view
};

struct ColliderPose {
    s32 flags;              // ColliderPoseFlag bits
    Vec4 position;          // where the camera looks
    Vec4 dir;               // the path's direction times the speed along it
    f32 heading;            // the heading pointing back from the collider's facing (the
                            //       negated first row of its upright matrix): where a camera behind
                            //       it sits (FillPlayerPushRecord gives the facing itself while the
                            //       player is pushed along an object); the follow camera snaps and
                            //       R3 turns it to this angle
    f32 lookAheadDistance;  // 100.0, scaled down as the player turns standing, 0 while he dies,
                            //       climbs or rolls: the camera looks this far in front of the collider
                            //       (ComputeTargetLookAheadOffset)
    f32 stampTime;          // the time it was last stamped
    s32 turnAxis;           // a CameraTurnAxis, the follow camera's when its object gives none
                            //       (UpdateFollowCameraController); CAMERA_TURN_AXIS_ALONG while
                            //       the player sneaks (CapturePlayerPose)
};

#endif
