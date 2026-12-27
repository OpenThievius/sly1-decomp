// SPDX-License-Identifier: CC0-1.0
// What a collider tells the camera that follows it about itself each frame (its capturePose method).
#ifndef COLLIDER_POSE_H
#define COLLIDER_POSE_H

#include "common.h"
#include "placed_object.h"

// ColliderPose::flags.
enum ColliderPoseFlag {
    COLLIDER_POSE_FLAG_NO_CAMERA_TURN = 0x1,    // the follow camera does not swing round with the collider's motion
};

// The axis the follow camera turns about to keep its target in view.
enum CameraTurnAxis {
    CAMERA_TURN_AXIS_FROM_POSE = -1,    // CameraZone::turnAxisOverride only: as the pose has it
    CAMERA_TURN_AXIS_ACROSS = 0,        // across the view
    CAMERA_TURN_AXIS_ALONG = 1,         // along the view
};

struct ColliderPose {
    s32 flags;              // ColliderPoseFlag bits
    Vec4 position;          // where the camera looks
    Vec4 dir;               // the direction of the path it follows, times its speed along it
    f32 heading;            // where a camera behind it sits, as an angle about it
    f32 lookAheadDistance;  // how far in front of it the camera looks
    f32 stampTime;          // the clock when it was captured
    s32 turnAxis;           // a CameraTurnAxis
};

#endif
