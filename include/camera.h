// SPDX-License-Identifier: CC0-1.0
// Camera (descriptor g_cameraClass, 0x590 bytes), a direct child of BaseObject.
#ifndef CAMERA_H
#define CAMERA_H

#include "base_object.h"
#include "camera_controller.h"
#include "placed_object.h"   // Vec4
#include "shapes.h"          // Mat4
#include "collider_pose.h"
#include "ramp_profile.h"
#include "vertex_batch.h"     // FogTermBytes

struct Collider;   // collider.h

// The record of the target in action (Camera::placement, 0x50 bytes), which the top controller's
// update gets each frame: the target's capture-pose method (ColliderDescriptor::capturePose,
// TargetCaptureFn) captures the pose (UpdateCamera, GetCameraTargetPlacement), and
// UpdateCameraTargetTracking adds the camera's sprung look-ahead offset to its position.
// ComputeTargetLookAheadOffset reads pose.heading (the heading pointing back from the target's
// facing) and pose.lookAheadDistance.
struct CameraPlacement {
    ColliderPose pose;      // what the target's capture-pose method captures
    Vec4 lookAheadPosition; // pose.position plus the camera's look-ahead offset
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

// The stick ComputeCameraRelativeStickHeading reads.
enum CameraRelativeStick {
    CAMERA_RELATIVE_STICK_LEFT = 0,     // PadRecord::stickX and stickY
    CAMERA_RELATIVE_STICK_RIGHT = 1     // PadRecord::secondStickX and secondStickY
};

// UpdateOrbitCameraPlacement's flags.
enum CameraOrbitFlag {
    CAMERA_ORBIT_EASED = 1 << 0     // move toward the wanted orbit and view as damped springs (ignored while snapping)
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
    CAMERA_KEY_SHOT = 7    // a camera shot's value controller, a script's fixed camera
                                    // (PushObjectCameraController)
};

// InitCamera (the init method) fills the identity frame (rotationMatrix) and the settings from
// distanceScale to fogTerms, then five sub-objects: baseController, targetController,
// frameController, valueController and followController.
//
// The camera's frame: rotation's rows are its axes in world space, forward (the view
// direction), left and up. ProjectPointToCamera and UnprojectCameraPoint map between that frame and
// the screen: screen x is -left, screen y is up, depth is forward.
//
// The controllers are the kind t2173 (include/camera_controller.h). The camera keeps the ones in action in
// a stack ordered by key: PushCameraController pushes, RemoveCameraControllers removes, UpdateCamera runs the
// the first. The stack's size is the span up to the first controller (no code checks a limit).
#define CAMERA_OBJECT_CAPACITY 8            // Camera::objects: the objects it keeps in view
#define CAMERA_CONTROLLER_CAPACITY 8        // Camera::stack: the controllers in action
struct Camera : BaseObject {
    Vec4 position;          // the camera's position
    f32 planes[3][4];       // the rows of a 3x4 matrix whose columns are the normals of
                            //       the four side planes through position (IsSphereInCameraView)
    union {
        struct {
            union {
                Vec4 rotation;      // the camera's first rotation row, its forward axis
                Vec4 forward;       // the same row, the view direction (ComputeCameraRelativeStickHeading reads its x and y)
            };
            Vec4 rotationRow1;      // the camera's second rotation row, its left axis
            Vec4 rotationRow2;      // the camera's third rotation row, its up axis
        };
        Mat3 rotationMatrix;        // the three rows as a matrix
    };
    f32 rangeScale;         // distanceScale over fieldOfView, at least 1: zooming in (a narrower
                            //       view) pushes every draw and fade distance out by it
                            //       (ComputeCameraDistanceFade, UpdateEffectSpawner)
    Mat4A projection;       // the projection matrix (UpdateCameraProjection); m[0][0] and
                            //       m[1][1], its x and y scales, go to VU1 with a particle system's
                            //       draw (WriteParticlePacket)
    Mat4A viewProjection;   // the view and projection together (UpdateCameraMatrices)
    Mat4A inverseViewProjection;
    Vec4 frustum[4];        // the side normals of the view frustum (BuildFrustumSideNormals); planes copies them
    f32 distanceScale;      // scales the spawner range and the VU1 draw distance
    f32 fieldOfView;        // the vertical field of view in radians (1.0 at set-up), the
                            //       camera's zoom; UpdateCameraProjection takes the tangent of half of it
    f32 fieldOfViewGoal;    // the field of view UpdateCamera eases fieldOfView toward
    f32 fieldOfViewSpeed;   // the speed of that easing
    RampProfile fieldOfViewRamp; // the ramp profile of that easing
    f32 aspectRatio;        // the width over the height of the view (the screen's,
                            //       CAMERA_DEFAULT_ASPECT): the horizontal tangent is the vertical times it
    f32 nearDistance;       // the near clip distance
    f32 farDistance;        // the far clip distance
    f32 nearClearance;      // half the near plane's diagonal (its center to a corner)
                            //       plus 1: how far geometry must stay (ComputeCameraHitClearance)
    f32 projectionScaleX;   // the tangent of half the horizontal field of view;
                            //       ProjectPointToCamera divides the screen x by it
    f32 projectionScaleY;   // the tangent of half the vertical field of view, for screen y
    f32 fogNear;            // the view depth up to which nothing is fogged (ComputeCameraFogTerms)
    f32 fogFar;             // the depth at which the fog reaches fogStrength; it keeps
                            //       thickening past it
    f32 fogStrength;        // the fog color's share at fogFar (0: no fog, 1: the fog color
                            //       alone); a model part's fogStrength scales it
    Rgba fogColor;          // BuildAnimRecordGifPackets writes its word to GIF register 0x3D (FOGCOL)
    union {
        f32 fogTerms[4];    // ComputeCameraFogTerms' result for strength factor 1, the VU
                            //       programs' TOP+8 for a vertex batch (docs/VU_MICROCODE.md)
        FogTermBytes fogTermBytes; // the same, as a vertex batch copies them
    };

    f32 shakeStartTime;     // the game time the camera shake started (StartCameraShake)
    s32 areaMask;           // the visibility area tree's mask at the camera's position (UpdateCameraLocation); objects that cull by area are drawn only when their mask holds all of it
    s32 snapQueued;         // set to ask for a snap on the next update
    s32 snapping;           // a snap is in progress this frame: springs jump to their goals
    s32 hasSnapValue;       // set when the snap carries a value
    f32 snapValue;          // the value a snap with a source carries (the follow camera's
                            //       angle around the look point)
    Vec4 aimOffset;         // from p to the screen point's place on the view ray
                            //       (SetCameraAimOffsetFromScreenPoint); sprung toward zero and added to
                            //       the point aimed at (AimCameraAtPointWithSpring)
    Vec4 aimOffsetVelocity; // its velocity in that spring; zeroed when the offset is set
    Vec4 lookAheadOffset;   // the offset from the target's pose to the look-ahead position,
                            //       sprung toward the look-ahead in front of the target
                            //       (UpdateCameraTargetTracking)
    Vec4 lookAheadVelocity; // its velocity
    Vec4 lookOffset;        // an offset sprung toward zero for a target (UpdateCameraTargetTracking)
                            //       and by the follow controller toward the player's look point; added to its look point
    Vec4 lookVelocity;      // its velocity
    u8 reserved[32];
    // The orbit's velocities (UpdateOrbitCameraPlacement's springs; SetCameraPlacement zeroes them).
    f32 headingRate;        // the rate of the heading of the camera around orbitFocus
    f32 pitchRate;          // the rate of its elevation above orbitFocus
    f32 distanceRate;       // the rate of its distance from orbitFocus
    f32 yawRate;            // the rate of the camera's own yaw
    f32 tiltRate;           // the rate of the camera's own pitch
    Vec4 orbitFocus;        // the point the orbit was last placed around (UpdateOrbitCameraPlacement,
                            //       SetCameraLookAnchor)
    Collider* currentTarget; // the target object the camera last tracked (the top entry's target, UpdateCamera;
                            //       SetColliderPosition clears it when the object jumps)
    CameraPlacement placement; // the record of the target in action (UpdateCamera)
    s32 objectCount;        // how many objects are in objects
    PlacedObject* objects[CAMERA_OBJECT_CAPACITY]; // up to eight objects the camera keeps in view
    f32 controllerSwitchTime; // the game time the first controller last started
    Mat3 groundFrame;       // the backward axis flattened to the ground, the side axis and
                            //       the up axis (BuildCameraGroundFrame, which also fills billboardFrame)
    Mat3 billboardFrame;    // the camera's frame turned half a turn about its up axis (forward
                            //       and left negated): DrawPhasedEffect turns each piece of its strip
                            //       by it, so the piece faces the camera
    s32 stackCount;         // how many entries are in use
    CameraControllerEntry stack[CAMERA_CONTROLLER_CAPACITY]; // the first is in action
    CameraController baseController; // g_cameraControllerMethods
    TargetCameraController targetController; // g_targetCameraControllerMethods
    FrameCameraController frameController; // g_frameCameraControllerMethods
    ValueCameraController valueController; // g_valueCameraControllerMethods
    FollowCameraController followController; // g_followCameraControllerMethods
};

typedef char check_Camera[sizeof(Camera) == 0x590 ? 1 : -1];

#endif
