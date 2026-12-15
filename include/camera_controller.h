// SPDX-License-Identifier: CC0-1.0
// The camera controllers (CameraController), five sub-objects embedded in class 0x6D (include/camera.h)
// at +0x454, +0x460, +0x4C0, +0x510 and +0x520, and the stack of the ones in action. Written for
// this project from what the game's code does (src/game/pickup.cpp,
// camera.cpp, camera_zone.cpp).
//
// InitCamera (class 0x6D's init method) stores each table and calls the base set-up SetCameraControllerOwner
// (it keeps the owner) or a derived one. The camera keeps its controllers in a stack ordered by a key
// (PushCameraController pushes, RemoveCameraControllers removes; count at +0x3D0, entries from +0x3D4): the
// first entry is in action, and UpdateCamera gives it the frame (its update method).
//
// The tables are g_cameraControllerMethods, g_targetCameraControllerMethods, g_frameCameraControllerMethods, g_valueCameraControllerMethods and g_followCameraControllerMethods, defined in
// src/game/class_descriptors.cpp as arrays of function pointers; CameraControllerVt gives their slots types, and
// every object's first field points to its table (cast from the array where it is stored).
#ifndef CAMERA_CONTROLLER_H
#define CAMERA_CONTROLLER_H

#include "common.h"
#include "placed_object.h"   // Vec4

struct Collider;   // collider.h
struct Camera;     // the camera, class 0x6D (include/camera.h), the owner of its controllers
struct CameraController;
struct CameraPlacement;    // the target's placement record (include/camera.h)
struct PadRecord;
struct PlayingSound;       // playing_sound.h

typedef void (*CameraControllerFn)(CameraController* self, void* arg);

// The slots of a controller's table (6 slots, slot 5 empty in all five).
struct CameraControllerVt {
    CameraControllerFn activate;    // 0x00: it has become the top
    CameraControllerFn deactivate;  // 0x04: it has stopped being the top
    CameraControllerFn pushed;      // 0x08: it was pushed (PushCameraController)
    CameraControllerFn removed;     // 0x0C: it was removed (RemoveCameraControllers)
    void (*update)(CameraController* self, CameraPlacement* placement, PadRecord* pad, f32 dt); // 0x10: every frame, the top one
    void* m05;                      // 0x14: 0 in all five tables; no code calls it
};

// The base: the table, the camera, and a word that ActivateValueCameraController sets (g_valueCameraControllerMethods) and a
// controller of g_followCameraControllerMethods uses as a pointer (its target, a class 0x63 object).
struct CameraController {
    const CameraControllerVt* vt;       // 0x00
    Camera* owner;                      // 0x04: SetCameraControllerOwner sets it; IsTopCameraController asks whether it is the top
    union {
        s32 value;          // 0x08: SetCameraControllerValue, ActivateValueCameraController set it, DeactivateValueCameraController clears it
        f32 yaw;            // 0x08 as a float: a TargetCameraController's yaw
        PlacedObject* ptr;  // 0x08: g_followCameraControllerMethods's target (DeactivateFollowCameraController clears it)
    };
};

// g_valueCameraControllerMethods's: the base with a word of padding to the next object.
struct ValueCameraController : CameraController {
    u8 pad0C[0x10 - 0x0C];  // 0x0C
};

// The modes of the target camera controller, the value on top of its stack (PeekStackValue).
enum TargetCameraMode {
    TARGET_CAMERA_MODE_FREE_LOOK = 0,   // the sticks turn the view and the right stick's y zooms
    TARGET_CAMERA_MODE_KEEP_IN_VIEW = 1, // the sticks turn the view, Up by the Turrets option; the zoom keeps the kept object in view (a turret's camera mode at set-up)
    TARGET_CAMERA_MODE_AIM = 2,         // aim from the active collider (a turret) within its ranges, Up by the Turrets option, zoom as mode 1
    TARGET_CAMERA_MODE_LOOK_AT = 3,     // look at g_binocucomScreen.subject, zoom to g_binocucomScreen.targetZoom (a step sequence's subject and zoom)
    TARGET_CAMERA_MODE_CLOSE_UP = 4,    // a close-up of the line's subject, else the talking arc's partner, placed by the talking speaker's close-up settings (an in-engine cutscene, SEQUENCE_MODE_CUTSCENE)
};

// g_targetCameraControllerMethods's, 0x60 bytes: the aimed camera of the Binocucom, the turrets and the step
// sequences' look-at and close-up shots (keyed 6 on the stack), with a stack of four mode numbers
// (PushStackValue pushes, PopStackValue pops, PeekStackValue reads the top). ActivateTargetCameraController
// (its activate method) sets it up from the camera's rotation and fieldOfViewGoal,
// DeactivateTargetCameraController (its deactivate method) hands the camera its place back. The eye sits
// behind the target point (g_cameraEyeOffset, 150 units; g_binocucomEyeOffset, 25, while Sly looks through
// the Binocucom) along the view the controller's yaw and pitch give.
struct TargetCameraController : CameraController {
    f32 yawSpeed;           // 0x0C: the yaw speed (UpdateTargetCameraController), 0 at activation
    f32 pitch;              // 0x10: the view's pitch, g_cameraStartPitch at activation
    f32 pitchSpeed;         // 0x14: the pitch speed (UpdateTargetCameraController), 0 at activation
    f32 zoomFraction;       // 0x18: 0 (fieldOfViewMax) to 1 (fieldOfViewMin), the Binocucom's zoom;
                            // TestStepWaitConditions waits until it equals the Binocucom screen's targetZoom,
                            // DrawBinocucomReticle scales text by it (the camera's +0x478)
    f32 zoomSpeed;          // 0x1C: zoomFraction's speed (UpdateTargetCameraController)
    f32 maxMagnification;   // 0x20: the greatest magnification: the narrowest field of view is the
                            // widest over it (10.0 at set-up, 100.0 while a turret is manned)
    f32 fieldOfViewMin;     // 0x24: the camera's fieldOfViewGoal divided by maxMagnification, fully zoomed in
    f32 fieldOfViewMax;     // 0x28: the camera's fieldOfViewGoal at activation, not zoomed;
                            // DeactivateTargetCameraController gives it back
    f32 savedNearDistance;  // 0x2C: the camera's nearDistance; DeactivateTargetCameraController gives it back
    s32 items[4];           // 0x30: the stack of numbers: TargetCameraMode values
    s32 count;              // 0x40: how many
    s32 soundPaused;        // 0x44: set while zoomSound's voice is paused (UpdateTargetCameraController)
    PlayingSound* zoomSound; // 0x48: the zoom's looping sound (effect 0x71, StartCameraSounds), heard while the zoom moves;
                            // stopped at deactivation (DeactivateTargetCameraController)
    PlayingSound* secondSound; // 0x4C: the second looping sound StartCameraSounds starts (effect 0x70), stopped with
                            // a 500 fade at deactivation (DeactivateTargetCameraController)
    union {
        s32 keptObjectBits; // 0x50: the same as an integer: cleared at set-up, set from a script's
                            // value (SetCameraControllerSettings)
        u8* keptObject;     // 0x50: an object kept in view, its position at +0x140 (UpdateTargetCameraController)
    };
    f32 distanceFactor;     // 0x54: 0.5
    f32 sizeOverride;       // 0x58: -1.0
    BaseObject* anchorObject; // 0x5C: the object whose place GetCameraControllerTargetPoint reads, or 0
};
typedef char check_TargetCameraController[sizeof(TargetCameraController) == 0x60 ? 1 : -1];

// g_frameCameraControllerMethods's, 0x50 bytes: InitFrameCameraController copies g_identityMatrix to +0x20.
struct FrameCameraController : CameraController {
    u8 pad0C[0x10 - 0x0C];  // 0x0C
    Vec4 mountOffset;       // 0x10: rotated by the target's frame and added to the eye and the
                            //       point looked at (UpdateFrameCameraController); no code writes it
    Mat3 frame;             // 0x20: a rotation InitFrameCameraController sets to the identity
};
typedef char check_FrameCameraController[sizeof(FrameCameraController) == 0x50 ? 1 : -1];

// g_followCameraControllerMethods's, 0x70 bytes (up to the end of class 0x6D): +0x08 is a pointer (CameraController::ptr).
// ActivateFollowCameraController sets it up and UpdateFollowCameraController (camera_zone.cpp)
// moves the camera with it.
struct FollowCameraController : CameraController {
    f32 angle;              // 0x0C: the camera's angle around the point it looks at
    f32 distance;           // 0x10: its distance from that point, across
    f32 height;             // 0x14: and its height above it
    s32 turningToGoal;      // 0x18: set while the angle turns to goalAngle
    f32 goalAngle;          // 0x1C
    s32 mode;               // 0x20: the view's mode: 0 at start, 1 or 2 the orbit side, 4 free;
                            // set to 4 when no free span is found
    s32 active;             // 0x24: ActivateFollowCameraController sets it to 1
    s32 userTurned;         // 0x28: set when the stick turned the camera
    f32 angleVelocity;      // 0x2C
    f32 lastTurnTime;       // 0x30: the game time the stick last turned it
    f32 frameAngle;         // 0x34
    f32 lastAngle1;         // 0x38
    f32 lastAngle2;         // 0x3C
    f32 holdStartTime;      // 0x40: the latest of the start, a snap and the target pose's stamp time;
                            // the limit branch ramps in from 0.75 s after it
    f32 turnScale;          // 0x44: the free turn's scale, eased toward the settings' turnRate, or 0
                            // while the target's pose sets flag 1
    f32 distanceVelocity;   // 0x48
    f32 heightVelocity;     // 0x4C
    Vec4 placedPosition;    // 0x50: where the camera was placed last, from which it is pushed out
                            // of geometry
    f32 lastMoveTime;       // 0x60: the game time the camera last moved or was held
    u8 pad64[0x70 - 0x64];  // 0x64
};

// One entry of the camera's stack (Camera::stack), sorted by key.
struct CameraControllerEntry {
    s32 key;                // 0x00: the entries are ordered by it (PushCameraController)
    CameraController* ctl;  // 0x04: the controller
    Collider* target;       // 0x08: an object it works on (UpdateCamera calls its capture-pose method)
    void* arg;              // 0x0C: passed to the controller's slots (CameraControllerFn), its kind the
                            //       controller's: the CameraShot PushObjectCameraController pushes the value
                            //       controller with (ActivateValueCameraController keeps it), the CameraZone
                            //       SetCameraZoneState pushes the follow controller with
                            //       (ActivateFollowCameraController reads it); 0 from the other pushers
                            //       (ResetCamera's idle controller, the target controller's pushers,
                            //       HandleSwitchedColliderActivation's follow controller)
};

typedef char check_CameraController[sizeof(CameraController) == 0xC ? 1 : -1];
typedef char check_ValueCameraController[sizeof(ValueCameraController) == 0x10 ? 1 : -1];
typedef char check_TargetCameraController[sizeof(TargetCameraController) == 0x60 ? 1 : -1];
typedef char check_FrameCameraController[sizeof(FrameCameraController) == 0x50 ? 1 : -1];
typedef char check_FollowCameraController[sizeof(FollowCameraController) == 0x70 ? 1 : -1];
typedef char check_CameraControllerEntry[sizeof(CameraControllerEntry) == 0x10 ? 1 : -1];

#endif
