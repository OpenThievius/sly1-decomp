// SPDX-License-Identifier: CC0-1.0
// The camera controllers (CameraController), five sub-objects embedded in Camera
// (include/camera.h: baseController, targetController, frameController, valueController and
// followController), and the stack of the ones in action.
//
// InitCamera (Camera's init method) stores each table and calls the base set-up
// SetCameraControllerOwner (it keeps the owner) or a derived one. The camera keeps its controllers
// in a stack ordered by a key (PushCameraController pushes, RemoveCameraControllers removes;
// stackCount, entries in stack): the first entry is in action, and UpdateCamera gives it the frame
// (its update method).
//
// The tables are g_cameraControllerMethods, g_targetCameraControllerMethods, g_frameCameraControllerMethods, g_valueCameraControllerMethods and g_followCameraControllerMethods, defined in
// src/game/class_descriptors.cpp as arrays of function pointers; CameraControllerVt gives their slots types, and
// every object's first field points to its table (cast from the array where it is stored).
#ifndef CAMERA_CONTROLLER_H
#define CAMERA_CONTROLLER_H

#include "common.h"
#include "placed_object.h"   // Vec4

struct Collider;   // collider.h
struct Camera;     // the camera (include/camera.h), the owner of its controllers
struct CameraShot; // camera_shot.h
struct CameraZone; // camera_zone.h
struct CameraController;
struct CameraPlacement;    // the target's placement record (include/camera.h)
struct PadRecord;
struct PlayingSound;       // playing_sound.h

typedef void (*CameraControllerFn)(CameraController* self, void* arg);
typedef void (*CameraControllerUpdateFn)(CameraController* self, CameraPlacement* placement, PadRecord* pad, f32 dt);

// The slots of a controller's table (six, the last empty in all five).
struct CameraControllerVt {
    CameraControllerFn activate;    // it has become the top
    CameraControllerFn deactivate;  // it has stopped being the top
    CameraControllerFn pushed;      // it was pushed (PushCameraController)
    CameraControllerFn removed;     // it was removed (RemoveCameraControllers)
    CameraControllerUpdateFn update; // every frame, the top one
    void* reserved;                 // 0 in all five tables; no code calls it
};

// The base: the table, the camera, and a word that the value controller
// (g_valueCameraControllerMethods) and a controller of g_followCameraControllerMethods use as a
// pointer: the camera shot that pushed it, and its target, a CLASS_CAMERA_ZONE object.
struct CameraController {
    const CameraControllerVt* vt;
    Camera* owner;                      // SetCameraControllerOwner sets it; IsTopCameraController asks whether it is the top
    union {
        s32 value;          // SetCameraControllerValue, ActivateValueCameraController set it, DeactivateValueCameraController clears it
        f32 yaw;            // as a float: a TargetCameraController's yaw
        CameraShot* shot;   // g_valueCameraControllerMethods's: the camera shot that pushed it (ActivateValueCameraController), placing the camera (UpdateValueCameraController)
        CameraZone* zone;   // g_followCameraControllerMethods's target (DeactivateFollowCameraController clears it)
    };
};

// g_valueCameraControllerMethods's: the base with a word of padding to the next object.
struct ValueCameraController : CameraController {
    u8 reserved[4];
};

// The modes of the target camera controller, the value on top of its stack (PeekStackValue).
enum TargetCameraMode {
    TARGET_CAMERA_MODE_FREE_LOOK = 0,   // the sticks turn the view and the right stick's y zooms
    TARGET_CAMERA_MODE_KEEP_IN_VIEW = 1, // the sticks turn the view, Up by the Turrets option; the zoom keeps the kept object in view (a turret's camera mode at set-up)
    TARGET_CAMERA_MODE_AIM = 2,         // aim from the active collider (a turret) within its ranges, Up by the Turrets option, zoom as TARGET_CAMERA_MODE_KEEP_IN_VIEW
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
#define TARGET_CAMERA_MODE_CAPACITY 4       // TargetCameraController::items: the stack of modes
struct TargetCameraController : CameraController {
    f32 yawSpeed;           // the yaw speed (UpdateTargetCameraController), 0 at activation
    f32 pitch;              // the view's pitch, g_cameraStartPitch at activation
    f32 pitchSpeed;         // the pitch speed (UpdateTargetCameraController), 0 at activation
    f32 zoomFraction;       // 0 (fieldOfViewMax) to 1 (fieldOfViewMin), the Binocucom's zoom;
                            // TestStepWaitConditions waits until it equals the Binocucom screen's targetZoom,
                            // DrawBinocucomReticle scales text by it (Camera::targetController)
    f32 zoomSpeed;          // zoomFraction's speed (UpdateTargetCameraController)
    f32 maxMagnification;   // the greatest magnification: the narrowest field of view is the
                            // widest over it (10.0 at set-up, 100.0 while a turret is manned)
    f32 fieldOfViewMin;     // the camera's fieldOfViewGoal divided by maxMagnification, fully zoomed in
    f32 fieldOfViewMax;     // the camera's fieldOfViewGoal at activation, not zoomed;
                            // DeactivateTargetCameraController gives it back
    f32 savedNearDistance;  // the camera's nearDistance; DeactivateTargetCameraController gives it back
    s32 items[TARGET_CAMERA_MODE_CAPACITY]; // the stack of numbers: TargetCameraMode values
    s32 count;              // how many
    s32 soundPaused;        // set while zoomSound's voice is paused (UpdateTargetCameraController)
    PlayingSound* zoomSound; // the zoom's looping sound (effect 0x71, StartCameraSounds), heard while the zoom moves;
                            // stopped at deactivation (DeactivateTargetCameraController)
    PlayingSound* secondSound; // the second looping sound StartCameraSounds starts (effect 0x70), stopped with
                            // a 500 fade at deactivation (DeactivateTargetCameraController)
    PlacedObject* keptObject; // an object kept in view (UpdateTargetCameraController); cleared at
                            // set-up, set by a script (SetCameraControllerSettings)
    f32 distanceFactor;     // 0.5
    f32 sizeOverride;       // -1.0
    BaseObject* anchorObject; // the object whose place GetCameraControllerTargetPoint reads, or 0
};
typedef char check_TargetCameraController[sizeof(TargetCameraController) == 0x60 ? 1 : -1];

// g_frameCameraControllerMethods's, 0x50 bytes: InitFrameCameraController copies g_identityMatrix to frame.
struct FrameCameraController : CameraController {
    Vec4 mountOffset;       // rotated by the target's frame and added to the eye and the
                            //       point looked at (UpdateFrameCameraController); no code writes it
    Mat3 frame;             // a rotation InitFrameCameraController sets to the identity
};
typedef char check_FrameCameraController[sizeof(FrameCameraController) == 0x50 ? 1 : -1];

// g_followCameraControllerMethods's, 0x70 bytes (up to the end of Camera): its value word is a
// pointer (CameraController::zone). ActivateFollowCameraController sets it up and
// UpdateFollowCameraController (camera_zone.cpp) moves the camera with it.
struct FollowCameraController : CameraController {
    f32 angle;              // the camera's angle around the point it looks at
    f32 distance;           // its distance from that point, across
    f32 height;             // and its height above it
    s32 turningToGoal;      // set while the angle turns to goalAngle
    f32 goalAngle;
    s32 mode;               // the view's mode, a FollowCameraMode (camera_zone.h); set to
                            // FOLLOW_CAMERA_MODE_FREE when no free span is found
    s32 active;             // ActivateFollowCameraController sets it to 1
    s32 userTurned;         // set when the stick turned the camera
    f32 angleVelocity;
    f32 lastTurnTime;       // the game time the stick last turned it
    f32 frameAngle;
    f32 lastAngle1;         // the angle of orbit side FOLLOW_CAMERA_MODE_SIDE_1 last frame
    f32 lastAngle2;         // and of FOLLOW_CAMERA_MODE_SIDE_2
    f32 holdStartTime;      // the latest of the start, a snap and the target pose's stamp time;
                            // the limit branch ramps in from 0.75 s after it
    f32 turnScale;          // the free turn's scale, eased toward the settings' turnRate, or 0
                            // while the target's pose sets COLLIDER_POSE_FLAG_NO_CAMERA_TURN
    f32 distanceVelocity;
    f32 heightVelocity;
    Vec4 placedPosition;    // where the camera was placed last, from which it is pushed out
                            // of geometry
    f32 lastMoveTime;       // the game time the camera last moved or was held
};

// One entry of the camera's stack (Camera::stack), sorted by key.
struct CameraControllerEntry {
    s32 key;                // the entries are ordered by it (PushCameraController)
    CameraController* ctl;  // the controller
    Collider* target;       // an object it works on (UpdateCamera calls its capture-pose method)
    void* arg;              // passed to the controller's slots (CameraControllerFn), its kind the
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
