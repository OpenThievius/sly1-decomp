// SPDX-License-Identifier: CC0-1.0
// Class 0x6D (descriptor g_cameraClass, 0x590 bytes), a direct child of 0x01. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
#ifndef CAMERA_H
#define CAMERA_H

#include "base_object.h"
#include "camera_controller.h"
#include "placed_object.h"   // Vec4
#include "shapes.h"          // Mat4
#include "collider_pose.h"
#include "ramp_profile.h"

// The record of the target in action (Camera::placement, 0x50 bytes), which the top controller's
// update gets each frame: the target's slot 73 (+0x124, TargetCaptureFn) captures the pose
// (UpdateCamera, GetCameraTargetPlacement), and UpdateCameraTargetTracking adds the camera's
// sprung look-ahead offset to its position. ComputeTargetLookAheadOffset reads pose.heading (the
// heading pointing back from the target's facing) and pose.lookAheadDistance.
struct CameraPlacement {
    ColliderPose pose;      // 0x00: what the target's slot 73 captures
    Vec4 lookAheadPosition; // 0x40: pose.position plus the camera's look-ahead offset
};

// Player::cameraSpringMode: which springs UpdateCameraTargetTracking runs for the player.
enum CameraSpringMode {
    CAMERA_SPRING_NORMAL = 0,       // look-ahead and look offsets at the normal rates
    CAMERA_SPRING_SLOW = 1,         // a weak look-ahead spring; the look offset only slows down
    CAMERA_SPRING_POSITION_ONLY = 2 // only the look-ahead offset moves
};

// RemoveCameraControllers' flags: which fields an entry must match to be removed.
enum CameraControllerMatch {
    CAMERA_MATCH_KEY = 1 << 0,
    CAMERA_MATCH_CONTROLLER = 1 << 1,
    CAMERA_MATCH_TARGET = 1 << 2,
    CAMERA_MATCH_ARGUMENT = 1 << 3,
    CAMERA_MATCH_ALL = CAMERA_MATCH_KEY | CAMERA_MATCH_CONTROLLER | CAMERA_MATCH_TARGET | CAMERA_MATCH_ARGUMENT
};

// The keys the camera's controller stack is ordered by (PushCameraController): the entry with the
// highest key is the top, the one UpdateCamera runs.
enum CameraControllerKey {
    CAMERA_KEY_IDLE = 0,            // the base controller, which never moves the camera (ResetCamera)
    CAMERA_KEY_FOLLOW = 1,          // the follow controller with no zone, for the active switched
                                    // collider (HandleSwitchedColliderActivation)
    CAMERA_KEY_ZONE = 2,            // a camera zone's follow controller: the zone's
                                    // controllerKindBase plus this (the player's own zone: 3 + 2)
    CAMERA_KEY_TARGET = 6,          // the target controller: the Binocucom, a turret, a cutscene
    CAMERA_KEY_LOOKUP_OBJECT = 7    // a lookup object's value controller, a script's fixed camera
                                    // (PushObjectCameraController)
};

// InitCamera (slot 0) fills the identity frame at 0x80 and the settings at 0x1C0..0x208,
// then five sub-objects at 0x454, 0x460, 0x4C0, 0x510 and 0x520.
//
// The camera's frame: rotation's rows are its axes in world space, forward (the view
// direction), left and up. ProjectPointToCamera and UnprojectCameraPoint map between that frame and
// the screen: screen x is -left, screen y is up, depth is forward.
//
// The controllers are the kind t2173 (include/camera_controller.h). The camera keeps the ones in action in
// a stack ordered by key: PushCameraController pushes, RemoveCameraControllers removes, UpdateCamera runs the
// first. The stack's size is the span up to the first controller (no code checks a limit).
struct Camera : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 position;          // 0x40: the camera's position
    f32 planes[3][4];       // 0x50: the rows of a 3x4 matrix whose columns are the normals of
                            //       the four side planes through position (IsSphereInCameraView)
    union {
        struct {
            union {
                Vec4 rotation;      // 0x80: the camera's first rotation row, its forward axis
                Vec4 forward;       // 0x80: the same row, the view direction (ComputeCameraRelativeStickHeading reads its x and y)
            };
            Vec4 rotationRow1;      // 0x90: the camera's second rotation row, its left axis
            Vec4 rotationRow2;      // 0xA0: the camera's third rotation row, its up axis
        };
        Mat3 rotationMatrix;        // 0x80: the three rows as a matrix
    };
    f32 rangeScale;         // 0xB0: distanceScale over fieldOfView, at least 1: zooming in (a narrower
                            //       view) pushes every draw and fade distance out by it
                            //       (ComputeCameraDistanceFade, UpdateEffectSpawner)
    u8 padB4[0xC0 - 0xB4];
    Mat4 projection;        // 0xC0: the projection matrix (UpdateCameraProjection); m[0][0] and
                            //       m[1][1], its x and y scales, go to VU1 with a listed object's
                            //       draw (WriteListedObjectParticlePacket)
    union {
        struct {
            Vec4 f100;             // 0x100
            Mat3 m110;             // 0x110
        };
        Mat4 viewProjection;    // 0x100: the view and projection together (UpdateCameraMatrices)
    };
    union {
        struct {
            Vec4 f140; // 0x140
            Vec4 f150; // 0x150
            u8 pad160[0x180 - 0x160];
        };
        Mat4 inverseViewProjection; // 0x140
    };
    Vec4 frustum[4];        // 0x180: the side normals of the view frustum (BuildFrustumSideNormals); planes copies them
    f32 distanceScale;      // 0x1C0: scales the spawner range and the VU1 draw distance
    f32 fieldOfView;        // 0x1C4: the vertical field of view in radians (1.0 at set-up), the
                            //       camera's zoom; UpdateCameraProjection takes the tangent of half of it
    f32 fieldOfViewGoal;    // 0x1C8: the field of view UpdateCamera eases fieldOfView toward
    f32 fieldOfViewSpeed;   // 0x1CC: the speed of that easing
    RampProfile fieldOfViewRamp; // 0x1D0: the ramp profile of that easing
    f32 aspectRatio;        // 0x1E0: the width over the height of the view (the screen's,
                            //       CAMERA_DEFAULT_ASPECT): the horizontal tangent is the vertical times it
    f32 nearDistance;       // 0x1E4: the near clip distance
    f32 farDistance;        // 0x1E8: the far clip distance
    f32 nearClearance;      // 0x1EC: half the near plane's diagonal (its center to a corner)
                            //       plus 1: how far geometry must stay (ComputeCameraHitClearance)
    f32 projectionScaleX;   // 0x1F0: the tangent of half the horizontal field of view;
                            //       ProjectPointToCamera divides the screen x by it
    f32 projectionScaleY;   // 0x1F4: the tangent of half the vertical field of view, for screen y
    f32 fogNear;            // 0x1F8: the view depth up to which nothing is fogged (ComputeCameraFogTerms)
    f32 fogFar;             // 0x1FC: the depth at which the fog reaches fogStrength; it keeps
                            //       thickening past it
    f32 fogStrength;        // 0x200: the fog color's share at fogFar (0: no fog, 1: the fog color
                            //       alone); a model part's fogStrength scales it
    union {
        u32 fogColorBits;   // 0x204: the word BuildAnimRecordGifPackets writes to GIF register 0x3D (FOGCOL)
        Rgba4 fogColor;     // 0x204
    };
    f32 fogTerms[4];        // 0x208: ComputeCameraFogTerms' result for strength factor 1, the VU
                            //       programs' TOP+8 for a vertex batch (docs/VU_MICROCODE.md)

    f32 shakeStartTime;     // 0x218: the game time the camera shake started (StartCameraShake)
    s32 areaMask;           // 0x21C: the mask looked up at the camera's position
    s32 snapQueued;         // 0x220: set to ask for a snap on the next update
    s32 snapping;           // 0x224: a snap is in progress this frame: springs jump to their goals
    s32 hasSnapValue;       // 0x228: set when the snap carries a value
    f32 snapValue;          // 0x22C: the value a snap with a source carries (the follow camera's
                            //       angle around the look point)
    Vec4 aimOffset;         // 0x230: from p to the screen point's place on the view ray
                            //       (SetCameraAimOffsetFromScreenPoint); sprung toward zero and added to
                            //       the point aimed at (AimCameraAtPointWithSpring)
    Vec4 aimOffsetVelocity; // 0x240: its velocity in that spring; zeroed when the offset is set
    Vec4 lookAheadOffset;   // 0x250: the offset from the target's pose to the look-ahead position,
                            //       sprung toward the look-ahead in front of the target
                            //       (UpdateCameraTargetTracking)
    Vec4 lookAheadVelocity; // 0x260: its velocity
    Vec4 lookOffset;        // 0x270: an offset sprung toward zero for a target (UpdateCameraTargetTracking)
                            //       and by the follow controller toward the player's look point; added to its look point
    Vec4 lookVelocity;      // 0x280: its velocity
    u8 pad290[0x2B0 - 0x290];
    // The orbit's velocities (UpdateOrbitCameraPlacement's springs; SetCameraPlacement zeroes them).
    f32 headingRate;        // 0x2B0: the rate of the heading of the camera around orbitFocus
    f32 pitchRate;          // 0x2B4: the rate of its elevation above orbitFocus
    f32 distanceRate;       // 0x2B8: the rate of its distance from orbitFocus
    f32 yawRate;            // 0x2BC: the rate of the camera's own yaw
    f32 tiltRate;           // 0x2C0: the rate of the camera's own pitch
    u8 pad2C4[0x2D0 - 0x2C4];
    Vec4 orbitFocus;        // 0x2D0: the point the orbit was last placed around (UpdateOrbitCameraPlacement,
                            //       SetCameraLookAnchor)
    void* currentTarget;    // 0x2E0: the target object the camera last tracked
    void* f2E4;             // 0x2E4
    void* f2E8;             // 0x2E8
    BaseObject* f2EC;       // 0x2EC
    CameraPlacement placement; // 0x2F0: the record of the target in action (UpdateCamera)
    s32 objectCount;        // 0x340: how many objects are in the list at f344
    PlacedObject* objects[8]; // 0x344: up to eight objects the camera keeps in view
    f32 controllerSwitchTime; // 0x364: the game time the first controller last started
    u8 pad368[0x370 - 0x368];
    Mat3 groundFrame;       // 0x370: the backward axis flattened to the ground, the side axis and
                            //       the up axis (BuildCameraGroundFrame, which also fills billboardFrame)
    Mat3 billboardFrame;    // 0x3A0: the camera's frame turned half a turn about its up axis (forward
                            //       and left negated): DrawPhasedEffect turns each piece of its strip
                            //       by it, so the piece faces the camera
    s32 stackCount;         // 0x3D0: how many entries are in use
    CameraControllerEntry stack[8]; // 0x3D4: the first is in action
    CameraController baseController; // 0x454: g_cameraControllerMethods
    TargetCameraController targetController; // 0x460: g_targetCameraControllerMethods
    FrameCameraController frameController; // 0x4C0: g_frameCameraControllerMethods
    ValueCameraController valueController; // 0x510: g_valueCameraControllerMethods
    FollowCameraController followController; // 0x520: g_followCameraControllerMethods
};

typedef char check_Camera[sizeof(Camera) == 0x590 ? 1 : -1];

// The camera, class 0x6D. camera.cpp defines it (= 0).
extern Camera* g_camera;

void InitCamera(Camera* self);   // slot 0

#endif
