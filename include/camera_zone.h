// SPDX-License-Identifier: CC0-1.0
// Class 0x63 (descriptor g_cameraZoneClass, 0x470 bytes), a camera zone: a placed object with a
// volume (the face tree its stream's mesh tables give) that is on while the active switched
// collider stands inside it (UpdateCameraZoneState; a state at 0x394, set by SetCameraZoneState).
// Switched on, it pushes the camera's follow controller (Camera::followController) at key
// CAMERA_KEY_ZONE plus controllerKindBase, with itself as the argument, so the follow camera takes
// its settings and rail; switched off, it removes it. SetPlayerState also forces zones on: while
// sneaking along a target curve or round a target point, the zone the target names or, when it
// names none, the player's own zone (Player::ownCameraZone, given the curve or circle); and on
// collecting a key, the zone the player's link names (Player::keyCollectedCameraZone). Written
// for this project from what the game's code does (src/game/camera_zone.cpp).
//
// Its methods also use class 0x02's fields (include/placed_object.h): the flags word at 0x2C8, and the
// placement matrix and position the loader reads at 0xD0 and 0x100.
#ifndef CAMERA_ZONE_H
#define CAMERA_ZONE_H

#include "placed_object.h"
#include "path_curve.h"
#include "value_range.h"
struct Camera;          // camera.h
struct SwitchedCollider; // switched_collider.h
struct FaceTreePlane;   // collider.h

// The camera zone's states (CameraZone::onOffState).
enum CameraZoneState {
    CAMERA_ZONE_STATE_OFF = 0,
    CAMERA_ZONE_STATE_ON = 1
};

// The ways the camera controller may place the camera (CameraZone::orbitFlags bits, and the
// values of FollowCameraController::mode): one of the rail's two sides, or turning freely round
// the look point.
enum FollowCameraMode {
    FOLLOW_CAMERA_MODE_START = 0,
    FOLLOW_CAMERA_MODE_SIDE_1 = 1,
    FOLLOW_CAMERA_MODE_SIDE_2 = 2,
    FOLLOW_CAMERA_MODE_SIDES = 3,
    FOLLOW_CAMERA_MODE_FREE = 4
};

// The 0x90 bytes at 0x2F0, copied from g_cameraZoneSettingsDefaults at construction:
// the camera settings the follow camera controller (camera_zone.cpp) reads. With no zone (the
// follow controller CAMERA_KEY_FOLLOW pushes) GetCameraZoneSettings gives those defaults: the
// camera 450 back and 125 up from the look point.
struct __attribute__((aligned(16))) FollowCameraSettings {
    f32 distance;           // how far along the rail each side's camera is from the rail
                            // angle (side 1 ahead, side 2 behind); its magnitude is the camera's
                            // distance when it turns freely without a rail
    u8 reservedAfterDistance[0xC];
    f32 orbitPoly[12];      // the orbit's polynomial rows, one of four floats per coordinate
                            // (PlaceFollowCameraOnRail); orbitPoly[8], the z row's constant term, is
                            // also the free camera's height without a rail
    f32 orbitRange[6];      // the orbit's range, a low and a high bound per coordinate
    f32 screenOffsetX;      // the screen point the camera aims the look point at, handed to
    f32 screenOffsetY;      // SetCameraAimOffsetFromScreenPoint when the controller starts
    f32 lookAheadBlend;     // 0 to 1, from the target's pose position to its look-ahead position,
                            // for the look point (BlendFollowCameraLookPoint)
    f32 turnRate;           // the free turn's scale while the placement allows it
    f32 followSpeed;        // scales how fast the camera drifts toward a side
    u8 reservedAfterFollowSpeed[0x4];
    f32 lookScaleX;         // the look point's offset along the rail frame's x, y and z, as a
    f32 lookScaleY;         // scale of the target's frame coordinates (BlendFollowCameraLookPoint's
    f32 lookScaleZ;         // linear terms); SetCameraZoneLookScale sets x and y to a value
                            // and z to 1
    u8 reservedAfterLookScale[0x4];
    f32 springStiffness;    // the distance and height springs' stiffness and damping, times
    f32 springDamping;      // the camera's (g_cameraAimSpringStiffness, ...Damping)
    u8 reservedTail[0x8];
};

typedef char check_FollowCameraSettings[sizeof(FollowCameraSettings) == 0x90 ? 1 : -1];

// A quadratic's coefficients (constant, linear, square) and an unused fourth float.
struct __attribute__((aligned(16))) CameraZoneQuadratic {
    f32 coef[4];
};

struct CameraZone : PlacedObject {
    SwitchedCollider* switchedCollider; // the switched collider the object last saw active
    s32 meshPointCount;     // the mesh tables ReadMeshTables reads at load: the points' count,
    FaceTreePlane* meshPoints; // the planes (ReadMeshTables), which no code reads but through the links,
    s32 meshLinkCount;      // and the links' count; the links are faceTree
    FaceTreeNode* faceTree; // the face tree the active collider is tested against
    PathCurve* curve;       // the rail curve the stream names (CreatePathCurve), or 0; also the target curve's while the player sneaks along it (SetPlayerState)
    u8 reservedAfterCurve[8];
    FollowCameraSettings cameraSettings;
    s32 usesCylindricalFrame; // nonzero: the camera frame is tracked as an angle
    s32 updatesInAir;       // nonzero: the state is updated while the player is in the air
                            // (PLAYER_STATE_AIR); else it stays as it is then, unless forced or the
                            // camera snaps (UpdateCameraZoneState)
    s32 controllerKindBase; // camera controller kind, plus 2
    s32 orbitsPoint;        // nonzero: orbit the point orbitCenter when there is no list
    f32 frameAngleStepLimit; // largest angle step per update
    s32 onOffState;         // the current state (CameraZoneState)
    s32 forcedState;        // -1 at construction
    f32 stateChangeTime;    // the game time of the last state change
    f32 orbitAngle;         // the angle round the object the camera is at (UpdateCameraZoneRailPosition)
    u8 reservedAfterOrbitAngle[12];
    Mat3 fixedFrame;        // the fixed camera frame a stream without a list gives
    Vec4 frameOrigin;       // and its origin
    f32 lastCurveValue;     // the rail curve's last length, or 0 without one (LoadCameraZone); never read
    u8 reservedAfterLastCurveValue[12];
    Vec4 orbitCenter;       // the point the angle is measured from: the center of the circle
                            // of orbitRadius the rail is when orbitsPoint is set
    f32 orbitRadius;        // scales the angle
    s32 orbitFlags;         // FollowCameraMode bits: 7 with a curve, 5 without
    s32 holdEnabled;        // passed on as the hold branch flag
    s32 limitEnabled;       // passed on as the limit branch flag
    f32 holdRampTime;       // seconds the hold weight takes to reach full
    f32 holdSpeed;          // the speed the hold branch asks for
    f32 limitRampTime;      // ramp of the limit branch
    f32 limitSpeed;         // the speed the limit branch asks for
    s32 axisMode;           // a CameraTurnAxis (collider_pose.h); CAMERA_TURN_AXIS_FROM_POSE at construction
    s32 snapsCamera;        // nonzero: its camera controller snaps the camera when it starts
    f32 zoomOverride;       // the camera's zoom goal while its controller runs (0 for none)
    f32 savedZoom;          // the zoom goal it replaced, given back when the controller stops
    s32 skipsGeometryPush;  // nonzero: the camera is not pushed out of geometry
    PlacedObject* lookAtObject; // an object the camera keeps its view toward
    u8 reservedAfterLookAtObject[8];
    CameraZoneQuadratic leadCurve;      // the length of the lead toward lookAtObject, a quadratic of
                                        //       the flat distance to it (UpdateFollowCameraController)
    ValueRange leadRange;               // the clamp of that length
    u8 reservedTail[8];
};

typedef char check_CameraZone[sizeof(CameraZone) == 0x470 ? 1 : -1];

#endif
