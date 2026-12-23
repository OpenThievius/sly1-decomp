// SPDX-License-Identifier: CC0-1.0
// CameraZone (descriptor g_cameraZoneClass): a volume that sets how the follow camera behaves
// while Sly, or whoever the player drives, is inside it. It pushes the camera's follow controller with itself
// as the argument, and the controller takes its settings and keeps to its rail: a curve along the level's
// path, a circle, or a fixed frame. Scripts and the player's states can also force one on, wherever Sly is: for a
// sneak that names no zone, his own (Player::ownCameraZone) with the way he sneaks, a curve or a circle, as the rail.
#ifndef CAMERA_ZONE_H
#define CAMERA_ZONE_H

#include "placed_object.h"
#include "path_curve.h"
#include "value_range.h"
#include "shapes.h"

struct Camera;          // camera.h
struct Controllable;    // controllable.h
struct FaceTreeNode;    // collider.h
struct FaceTreePlane;   // collider.h

// CameraZone::state, and forcedState, which is CAMERA_ZONE_NOT_FORCED for a zone that follows its watched
// collider.
enum CameraZoneState {
    CAMERA_ZONE_NOT_FORCED = -1,
    CAMERA_ZONE_STATE_OFF = 0,
    CAMERA_ZONE_STATE_ON = 1
};

// Where the follow camera is (FollowCameraController::mode), and the bits of where a zone lets it be
// (CameraZone::allowedModes): at the rail's place for a target that faces forward along the rail or for one
// that faces backward, or turned freely about the look point.
enum FollowCameraMode {
    FOLLOW_CAMERA_MODE_NONE = 0,
    FOLLOW_CAMERA_MODE_FORWARD = 1,
    FOLLOW_CAMERA_MODE_BACKWARD = 2,
    FOLLOW_CAMERA_MODE_RAIL = FOLLOW_CAMERA_MODE_FORWARD | FOLLOW_CAMERA_MODE_BACKWARD,
    FOLLOW_CAMERA_MODE_FREE = 4
};

// The follow camera's settings. On a rail the camera's place is worked out from the target's, both in the
// rail's frame there: x along the rail, y across it and z up, or with usesCylindricalFrame their angle,
// distance and height.
struct __attribute__((aligned(16))) FollowCameraSettings {
    f32 distance;           // from the target's place on the rail to the camera's, along it: negative behind a
                            // target that faces forward; without a rail, how far the camera stays from the target
    u8 reservedAfterDistance[12];
    PaddedQuadratic placementCurves[3]; // the camera's x, y and z, each a curve of the target's own; the
                            // constant of z is also the camera's height without a rail
    ValueRange placementRanges[3]; // what each is held within
    f32 screenOffsetX;      // where on the screen the look point sits, -1 to 1 from the center
    f32 screenOffsetY;
    f32 lookAheadBlend;     // the look point, from the target (0) to its look-ahead position (1)
    f32 turnRate;           // how fast the camera swings round with the target's motion
    f32 followSpeed;        // how fast it drifts to its place on the rail
    u8 reservedAfterFollowSpeed[4];
    f32 lookScaleX;         // the look point's own place in the rail's frame is scaled by these: 0 keeps it on the
    f32 lookScaleY;         // rail, 1 on the target
    f32 lookScaleZ;
    u8 reservedAfterLookScale[4];
    f32 springStiffness;    // scale the springs of the camera's distance and height
    f32 springDamping;
    u8 reservedTail[8];
};

typedef char check_FollowCameraSettings[sizeof(FollowCameraSettings) == 0x90 ? 1 : -1];

struct CameraZone : PlacedObject {
    Controllable* watchedControllable; // whose place switches the zone
    s32 planeCount;         // the volume: its planes and the tree of them
    FaceTreePlane* planes;
    s32 nodeCount;
    FaceTreeNode* volumeTree;
    PathCurve* curve;       // the rail when it is a curve
    FollowCameraSettings cameraSettings;
    s32 usesCylindricalFrame; // the rail frame's x and y are an angle and a distance
    s32 updatesInAir;       // it also switches while Sly is in the air
    s32 controllerPriority; // which of several zones wins, 0 to 3: added to CAMERA_PRIORITY_ZONE
    s32 hasCircularRail;    // without a curve: the rail is the circle below
    f32 frameAngleLagLimit; // how far the target's angle may lag behind in a cylindrical frame
    s32 state;              // a CameraZoneState
    s32 forcedState;        // a CameraZoneState it is held in, or CAMERA_ZONE_NOT_FORCED
    f32 stateChangeTime;
    f32 railPosition;       // where along the rail the target is, as a length
    Mat3 fixedFrame;        // the rail when there is neither curve nor circle: a frame that does not move
    Vec4 frameOrigin;
    f32 unusedRailLength;
    Vec4 railCenter;        // the circular rail
    f32 railRadius;
    s32 allowedModes;       // FollowCameraMode bits
    s32 enterDriftEnabled;  // on entering, the camera drifts to its place on the rail even while the target stands
    s32 returnDriftEnabled; // and again some time after the player last turned it
    f32 enterDriftRampTime; // the seconds each drift takes to reach its full speed
    f32 enterDriftSpeed;
    f32 returnDriftRampTime;
    f32 returnDriftSpeed;
    s32 turnAxisOverride;   // a CameraTurnAxis; CAMERA_TURN_AXIS_FROM_POSE leaves it to the target
    s32 snapsCamera;        // on entering, the camera jumps to its place
    f32 fieldOfViewOverride; // the camera's field of view in the zone, 0 for its own
    f32 savedFieldOfView;   // the one it had before
    s32 skipsGeometryPush;  // the camera is not pushed out of geometry
    PlacedObject* lookAtObject; // an object the camera turns toward, instead of where the target moves
    PaddedQuadratic leadCurve; // how strongly, by the target's distance from it
    ValueRange leadRange;
};

typedef char check_CameraZone[sizeof(CameraZone) == 0x470 ? 1 : -1];

#endif
