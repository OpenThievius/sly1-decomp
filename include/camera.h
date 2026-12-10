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

// The record of the target in action (Camera::placement, 0x50 bytes), which every controller's
// m04 gets each frame: the target's slot 69 (+0x124, ColliderDescriptor::capturePose) captures the pose (UpdateCamera,
// GetCameraTargetPlacement), and UpdateCameraTargetTracking adds the camera's tracking offset to
// its position. ComputeOffsetBehindTarget reads pose.heading and pose.weight as the heading the
// camera stays behind and its distance.
struct CameraPlacement {
    ColliderPose pose;      // 0x00: what the target's slot 69 captures
    Vec4 trackedPosition;   // 0x40: pose.position plus the camera's tracking offset
};

// Player::cameraSpringMode: which springs UpdateCameraTargetTracking runs for the player.
enum CameraSpringMode {
    CAMERA_SPRING_NORMAL = 0,       // tracking and look offsets at the normal rates
    CAMERA_SPRING_SLOW = 1,         // a weak tracking spring; the look offset only slows down
    CAMERA_SPRING_POSITION_ONLY = 2 // only the tracking offset moves
};

// RemoveCameraControllers' flags: which fields an entry must match to be removed.
enum CameraControllerMatch {
    CAMERA_MATCH_KEY = 1 << 0,
    CAMERA_MATCH_CONTROLLER = 1 << 1,
    CAMERA_MATCH_TARGET = 1 << 2,
    CAMERA_MATCH_ARGUMENT = 1 << 3
};

// InitCamera (slot 0) fills the identity frame at 0x80 and the settings at 0x1C0..0x208,
// then five sub-objects at 0x454, 0x460, 0x4C0, 0x510 and 0x520.
//
// The controllers are the kind t2173 (include/camera_controller.h). The camera keeps the ones in action in
// a stack ordered by key: PushCameraController pushes, RemoveCameraControllers removes, UpdateCamera runs the
// first. The stack's size is the span up to the first controller (no code checks a limit).
struct Camera : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 position;          // 0x40: the camera's position
    f32 planes[3][4];       // 0x50: the rows of a 3x4 matrix whose columns are the normals of
                            //       four planes through f40 (IsSphereInCameraView)
    union {
        struct {
            union {
                Vec4 rotation;      // 0x80: the camera's first rotation row
                Vec4 forward;       // 0x80: the same row, the view direction (ComputeCameraRelativeStickHeading reads its x and y)
            };
            Vec4 rotationRow1;      // 0x90: the camera's second rotation row
            Vec4 rotationRow2;      // 0xA0: the camera's third rotation row
        };
        Mat3 rotationMatrix;        // 0x80: the three rows as a matrix
    };
    f32 rangeScale;         // 0xB0: scales a spawner's range (UpdateEffectSpawner)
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
    f32 zoom;               // 0x1C4: the current zoom
    f32 zoomGoal;           // 0x1C8: the zoom UpdateCamera approaches
    f32 zoomSpeed;          // 0x1CC: the speed of the zoom approach
    RampProfile zoomProfile; // 0x1D0: the ramp profile of the zoom approach
    f32 aspectScale;        // 0x1E0: scales the yaw offset with f1C4 (UpdateOrbitCameraPlacement)
    f32 nearDistance;       // 0x1E4: the near clip distance
    f32 farDistance;        // 0x1E8: the far clip distance
    f32 nearClearance;      // 0x1EC: the radius the near plane's corners need
    f32 projectionScaleX;   // 0x1F0: ProjectPointToCamera divides the screen x by it
    f32 projectionScaleY;   // 0x1F4: and the screen y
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

    f32 swingStartTime;     // 0x218: the game time the view swing started
    s32 areaMask;           // 0x21C: the mask looked up at the camera's position
    s32 snapQueued;         // 0x220: set to ask for a snap on the next update
    s32 snapping;           // 0x224: a snap is in progress this frame
    s32 hasSnapValue;       // 0x228: set when the snap carries a value
    f32 snapValue;          // 0x22C: the value a snap with a source carries
    Vec4 aimOffset;         // 0x230: from p to the screen point's place on the view ray
                            //       (SetCameraAimOffsetFromScreenPoint); sprung toward zero and added to
                            //       the point aimed at (AimCameraAtPointWithSpring)
    Vec4 aimOffsetVelocity; // 0x240: its velocity in that spring; zeroed when the offset is set
    Vec4 trackingOffset;    // 0x250: the offset from the target's pose to the tracked position,
                            //       sprung toward the offset behind it (UpdateCameraTargetTracking)
    Vec4 trackingVelocity;  // 0x260: its velocity
    Vec4 lookOffset;        // 0x270: an offset sprung toward zero for a target (UpdateCameraTargetTracking)
                            //       and by the on-off controllers (func_001E3380); added to their point
    Vec4 lookVelocity;      // 0x280: its velocity
    u8 pad290[0x2B0 - 0x290];
    f32 headingRate;        // 0x2B0: the rate of the heading of the view around the focus
    f32 pitchRate;          // 0x2B4: the rate of the pitch of the view around the focus
    f32 distanceRate;       // 0x2B8: the rate of the distance to the focus
    f32 yawRate;            // 0x2BC: the rate of the camera's own yaw
    f32 tiltRate;           // 0x2C0: the rate of the camera's own tilt
    u8 pad2C4[0x2D0 - 0x2C4];
    Vec4 lookFocus;         // 0x2D0: the point the view was last looking at
    void* currentTarget;    // 0x2E0: the target object the camera last tracked
    void* f2E4;             // 0x2E4
    void* f2E8;             // 0x2E8
    BaseObject* f2EC;       // 0x2EC
    CameraPlacement placement; // 0x2F0: the record of the target in action (UpdateCamera)
    s32 objectCount;        // 0x340: how many objects are in the list at f344
    PlacedObject* objects[8]; // 0x344: up to eight objects the camera keeps in view
    f32 controllerSwitchTime; // 0x364: the game time the first controller last started
    u8 pad368[0x370 - 0x368];
    Mat3 groundFrame;       // 0x370: the forward axis flattened to the ground, the side axis and
                           //       the up axis (BuildCameraGroundFrame, which also fills negatedGroundFrame)
    Mat3 negatedGroundFrame; // 0x3A0: groundFrame's axes negated (BuildCameraGroundFrame); DrawPhasedEffect turns each piece of its strip by it
    s32 stackCount;         // 0x3D0: how many entries are in use
    CameraControllerEntry stack[8]; // 0x3D4: the first is in action
    CameraController baseController; // 0x454: g_cameraControllerMethods
    TargetCameraController targetController; // 0x460: g_targetCameraControllerMethods
    FrameCameraController frameController; // 0x4C0: g_frameCameraControllerMethods
    ValueCameraController valueController; // 0x510: g_valueCameraControllerMethods
    OnOffCameraController onOffController; // 0x520: g_onOffCameraControllerMethods
};

typedef char check_Camera[sizeof(Camera) == 0x590 ? 1 : -1];

// The camera, class 0x6D. camera.cpp defines it (= 0).
extern Camera* g_camera;

void InitCamera(Camera* self);   // slot 0

#endif
