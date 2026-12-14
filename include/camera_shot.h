// SPDX-License-Identifier: CC0-1.0
// Class 0x4E (descriptor g_cameraShotClass, 0x320 bytes), the camera shot: a placed camera. While
// it holds the camera (PushObjectCameraController pushes the camera's value controller with it
// under CAMERA_KEY_SHOT, RemoveObjectCameraController pops it), UpdateValueCameraController puts
// the camera at its position and aims it at the object its id names (StartCameraShot finds it) or
// along its own forward and up hints. Animation events, scripts and the hideout view
// (RestoreHideoutCamera) push and pop it. Written for this project from what the game's code does.
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef CAMERA_SHOT_H
#define CAMERA_SHOT_H

#include "placed_object.h"

// 0x4E: the id of what it looks at (-1 for none), the object found by it, and the look vectors
// UpdateValueCameraController takes from it; the camera itself sits at its worldPos.
struct CameraShot : PlacedObject {
    s32 id;                 // 0x2D0: the id of the object to look at, -1 for none
    BaseObject* lookPoint;  // 0x2D4: the object found when it is of class 0x7E (a point); the camera looks at its position
    PlacedObject* lookObject; // 0x2D8: the object found when its descriptor has flag 0x1 (placed); the camera looks at it first
    u8 pad2DC[0x2E0 - 0x2DC];
    Vec4 anchor;            // 0x2E0: in this object's frame, where the look vector toward lookObject or lookPoint starts
    Vec4 forwardHint;       // 0x2F0: the look direction (in this object's frame) when nothing was found
    Vec4 upHint;            // 0x300: the up hint that goes with forwardHint
    s32 cameraPushed;       // 0x310: nonzero while it holds the camera (PushObjectCameraController, RemoveObjectCameraController)
    u8 pad314[0x320 - 0x314];
};

typedef char check_CameraShot[sizeof(CameraShot) == 0x320 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void InitCameraShot(CameraShot* self);                       // class 0x4E's init method
void StartCameraShot(CameraShot* self);                      // class 0x4E's start method

#endif
