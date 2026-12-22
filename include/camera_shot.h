// SPDX-License-Identifier: CC0-1.0
// CameraShot (descriptor g_cameraShotClass, 0x320 bytes), the camera shot: a placed camera. While
// it holds the camera (PushObjectCameraController pushes the camera's shot controller with it
// under CAMERA_PRIORITY_SHOT, RemoveObjectCameraController pops it), UpdateShotCameraController puts
// the camera at its position and aims it at the object its id names (StartCameraShot finds it) or
// along its own forward and up hints. Animation events, scripts and the hideout view
// (RestoreHideoutCamera) push and pop it.
//
// Its fields follow PlacedObject's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef CAMERA_SHOT_H
#define CAMERA_SHOT_H

#include "placed_object.h"

// 0x4E: the id of what it looks at (-1 for none), the object found by it, and the look vectors
// UpdateShotCameraController takes from it; the camera itself sits at its worldPos.
struct CameraShot : PlacedObject {
    s32 id;                 // the id of the object to look at, -1 for none
    BaseObject* lookPoint;  // the object found when it is of PointObject (a point); the camera looks at its position
    PlacedObject* lookObject; // the object found when its descriptor has flag 0x1 (placed); the camera looks at it first
    Vec4 anchor;            // in this object's frame, where the look vector toward lookObject or lookPoint starts
    Vec4 forwardHint;       // the look direction (in this object's frame) when nothing was found
    Vec4 upHint;            // the up hint that goes with forwardHint
    s32 cameraPushed;       // nonzero while it holds the camera (PushObjectCameraController, RemoveObjectCameraController)
};

typedef char check_CameraShot[sizeof(CameraShot) == 0x320 ? 1 : -1];

#endif
