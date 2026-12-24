// SPDX-License-Identifier: CC0-1.0
// The camera's controllers (CameraController), five sub-objects of Camera (camera.h) that each move it in
// one way: the idle controller leaves it alone, the target controller looks and zooms from a target's place,
// the mounted controller rides on one, the shot controller holds a placed camera's view, and the follow
// controller keeps behind the target. The camera keeps the ones pushed by priority (PushCameraController,
// RemoveCameraControllers) and UpdateCamera runs the first.
#ifndef CAMERA_CONTROLLER_H
#define CAMERA_CONTROLLER_H

#include "common.h"
#include "placed_object.h"   // Vec4
#include "value_range.h"

struct Collider;   // collider.h
struct Camera;     // camera.h
struct CameraShot; // camera_shot.h
struct CameraZone; // camera_zone.h
struct CameraController;
struct CameraTargetPose;   // camera.h
struct PadRecord;
struct PlayingSound;       // playing_sound.h

typedef void (*CameraControllerFn)(CameraController* self, void* arg);
typedef void (*CameraControllerUpdateFn)(CameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt);

// A controller's methods, each null where it has none. All but update get the argument it was pushed with.
struct CameraControllerVt {
    CameraControllerFn activate;    // it now moves the camera
    CameraControllerFn deactivate;  // it no longer does
    CameraControllerFn pushed;
    CameraControllerFn removed;
    CameraControllerUpdateFn update; // each frame while it moves the camera
    void* reserved;
};

struct CameraController {
    const CameraControllerVt* vt;
    Camera* owner;
};

// Leaves the camera where it is.
struct IdleCameraController : CameraController {
    s32 unusedValue;
};

// The target controller's modes. The sticks' up is the pause menu's choice for the Binocucom or for turrets.
enum TargetCameraMode {
    TARGET_CAMERA_MODE_FREE_LOOK = 0,   // the sticks turn the view and the right stick's y zooms (the Binocucom)
    TARGET_CAMERA_MODE_KEEP_IN_VIEW = 1, // the sticks turn the view; the zoom keeps the framed object in it (a turret)
    TARGET_CAMERA_MODE_AIM = 2,         // the same zoom; the left stick aims, within the turret's aiming range
    TARGET_CAMERA_MODE_LOOK_AT = 3,     // looks and zooms at the Binocucom screen's subject (a conversation)
    TARGET_CAMERA_MODE_CLOSE_UP = 4,    // a close-up of whoever talks in an in-engine cutscene
};

// Looks from behind an anchor point: a point above the active controllable, or another object's place. It
// is the camera of the Binocucom, the turrets, conversations and in-engine cutscenes. It runs in the mode
// pushed last, a free look when nothing pushed one.
#define TARGET_CAMERA_MODE_CAPACITY 4
#define TARGET_CAMERA_MAX_MAGNIFICATION 10.0f // a turret allows more while it is active
struct TargetCameraController : CameraController {
    f32 yaw;                // the view's direction
    f32 yawSpeed;
    f32 pitch;
    f32 pitchSpeed;
    f32 zoomFraction;       // 0 not zoomed (fieldOfViewRange.hi), 1 fully zoomed in (its lo)
    f32 zoomSpeed;
    f32 maxMagnification;   // fieldOfViewRange.hi over its lo
    ValueRange fieldOfViewRange; // its hi is the camera's own field of view, restored at the end
    f32 savedNearDistance;  // the camera's own near distance, restored at the end
    s32 modes[TARGET_CAMERA_MODE_CAPACITY]; // a stack of TargetCameraMode; the last one runs
    s32 modeCount;
    s32 zoomSoundPaused;
    PlayingSound* zoomSound; // a loop heard while the zoom moves
    PlayingSound* ambientSound; // a loop heard all the while Sly looks through the Binocucom
    PlacedObject* framedObject; // the object the zoom keeps in view, or null
    f32 frameFraction;      // the share of the view's height it fills
    f32 framedRadius;       // its size when positive, instead of its bounding radius
    BaseObject* anchorObject; // the object to look from, or null
};
typedef char check_TargetCameraController[sizeof(TargetCameraController) == 0x60 ? 1 : -1];

// Rides on the target, looking along its frame.
struct MountedCameraController : CameraController {
    Vec4 mountOffset;       // the camera's place in the target's frame
    Mat3 frame;             // turns the view in the target's frame
};
typedef char check_MountedCameraController[sizeof(MountedCameraController) == 0x50 ? 1 : -1];

// Holds a camera shot's view.
struct ShotCameraController : CameraController {
    CameraShot* shot;
    u8 reserved[4];
};

// The third-person camera: keeps at a distance and height around the target's look point, turned by the right
// stick and by the target's own motion, on the rail and with the settings of its camera zone, if any
// (camera_zone.h).
struct FollowCameraController : CameraController {
    CameraZone* zone;       // the zone that pushed it, or null for the default settings
    f32 angle;              // the camera's place around the look point: its angle, its distance on the ground
    f32 distance;           // and its height
    f32 height;
    s32 recentering;        // turning to recenterAngle, behind the target
    f32 recenterAngle;
    s32 mode;               // a FollowCameraMode: where on the zone's rail it is
    s32 justActivated;      // set until the first update is done
    s32 enterDriftDone;     // the zone's enter drift is over: the player turned the camera, or it got to its side
    f32 angleVelocity;
    f32 lastTurnTime;       // the game time the player last turned the camera
    f32 frameAngle;         // the target's angle in the zone's cylindrical frame
    f32 lastForwardAngle;   // the angles of the rail's two sides last frame
    f32 lastBackwardAngle;
    f32 returnDelayStart;   // the zone's return drift waits from here: the start, a snap, or the pose's own stamp
    f32 turnScale;          // eased share of the free turn: 0 while the target's pose forbids it
    f32 distanceVelocity;
    f32 heightVelocity;
    Vec4 placedPosition;    // where the camera was placed last, from which it is pushed out of geometry
    f32 lastSeenTime;       // the game time the target was last in sight
};

// A controller pushed on the camera (Camera::controllers).
struct CameraControllerEntry {
    s32 priority;           // a CameraControllerPriority
    CameraController* controller;
    Collider* target;       // whose pose it gets, or null
    void* argument;         // passed to its methods: the shot controller's CameraShot, a zone's CameraZone
};

typedef char check_CameraController[sizeof(CameraController) == 0x8 ? 1 : -1];
typedef char check_ShotCameraController[sizeof(ShotCameraController) == 0x10 ? 1 : -1];
typedef char check_FollowCameraController[sizeof(FollowCameraController) == 0x70 ? 1 : -1];
typedef char check_CameraControllerEntry[sizeof(CameraControllerEntry) == 0x10 ? 1 : -1];

#endif
