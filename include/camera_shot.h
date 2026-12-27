// SPDX-License-Identifier: CC0-1.0
// A camera shot (CLASS_CAMERA_SHOT): a place the level looks at something from. While it is on
// (StartCameraShotView, StopCameraShotView) the camera stands at it (UpdateShotCameraController).
#ifndef CAMERA_SHOT_H
#define CAMERA_SHOT_H

#include "placed_object.h"

struct CameraShot : PlacedObject {
    s32 lookTargetId;           // the object looked at, -1 for none
    BaseObject* lookPoint;      // that object if it is a point (PointObject)
    PlacedObject* lookObject;   // that object if it is a placed one
    Vec4 anchor;                // where the look direction starts, in the shot's frame
    Vec4 forwardHint;           // the look direction when there is nothing to look at, in the shot's frame
    Vec4 upHint;
    s32 cameraPushed;           // whether it is on
};

typedef char check_CameraShot[sizeof(CameraShot) == 0x320 ? 1 : -1];

#endif
