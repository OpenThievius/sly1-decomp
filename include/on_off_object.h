// SPDX-License-Identifier: CC0-1.0
// Class 0x63 (descriptor g_onOffObjectClass, 0x470 bytes), a placed object (under 0x02) that is either
// on or off (a state at 0x394, set by SetOnOffObjectState) and draws a shape from a stream-loaded
// record. Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Its methods also use class 0x02's fields (include/placed_object.h): the flags word at 0x2C8, and the
// placement matrix and position the loader reads at 0xD0 and 0x100.
#ifndef ON_OFF_OBJECT_H
#define ON_OFF_OBJECT_H

#include "placed_object.h"
#include "path_curve.h"
struct SwitchedCollider; // switched_collider.h

// The 0x90 bytes at 0x2F0, copied from the table at g_onOffObjectBlockDefaults at construction:
// the camera parameters the on/off camera controller (on_off_object.cpp) reads.
struct __attribute__((aligned(16))) OnOffCameraBlock {
    f32 distance;           // 0x00: how far along the rail each side's camera is from the rail
                            // angle (side 1 ahead, side 2 behind); its magnitude is the camera's
                            // distance when it turns freely without a rail
    u8 d4[0xC];
    f32 orbitPoly[12];      // 0x10: the orbit's polynomial rows, one of four floats per coordinate
                            // (PlaceOnOffCameraOrbit); orbitPoly[8], the z row's constant term, is
                            // also the free camera's height without a rail
    f32 orbitRange[6];      // 0x40: the orbit's range, a low and a high bound per coordinate
    f32 screenOffsetX;      // 0x58: the screen point the camera aims the look point at, handed to
    f32 screenOffsetY;      // 0x5C  SetCameraAimOffsetFromScreenPoint when the controller starts
    f32 trackedBlend;       // 0x60: 0 to 1, from the target's pose position to its tracked position,
                            // for the look point (BlendOnOffCameraPoint)
    f32 turnRate;           // 0x64: the free turn's scale while the placement allows it
    f32 followSpeed;        // 0x68: scales how fast the camera drifts toward a side
    u8 d6C[0x4];
    f32 lookScaleX;         // 0x70: the look point's offset along the rail frame's x, y and z, as a
    f32 lookScaleY;         // 0x74  scale of the target's frame coordinates (BlendOnOffCameraPoint's
    f32 lookScaleZ;         // 0x78  linear terms); SetOnOffObjectBlockValue sets x and y to a value
                            // and z to 1
    u8 d7C[0x4];
    f32 springStiffness;    // 0x80: the distance and height springs' stiffness and damping, times
    f32 springDamping;      // 0x84  the camera's (g_cameraAimSpringStiffness, ...Damping)
    u8 d88[0x8];
};

typedef char check_OnOffCameraBlock[sizeof(OnOffCameraBlock) == 0x90 ? 1 : -1];

// A quadratic's coefficients (constant, linear, square) and an unused fourth float.
struct __attribute__((aligned(16))) OnOffQuad {
    f32 coef[4];
};

struct __attribute__((packed)) OnOffPackedPair {
    u64 v;
};

struct OnOffObject : PlacedObject {
    SwitchedCollider* switchedCollider; // 0x2D0: the switched collider the object last saw active
    s32 meshPointCount;     // 0x2D4: the mesh tables ReadMeshTables reads at load: the points' count,
    void* meshPoints;       // 0x2D8  the points (MeshPoint, on_off_object.cpp),
    s32 meshLinkCount;      // 0x2DC  and the links' count; the links are faceTree
    void* faceTree;         // 0x2E0: the face tree the active collider is tested against
    PathCurve* curve;       // 0x2E4: the rail curve the stream names (CreatePathCurve), or 0; also the target curve's while the player sneaks along it (SetPlayerState)
    u8 pad2E8[0x2F0 - 0x2E8];
    OnOffCameraBlock cameraBlock; // 0x2F0
    s32 usesCylindricalFrame; // 0x380: nonzero: the camera frame is tracked as an angle
    s32 updatesInAir;       // 0x384: nonzero: the state is updated while the player is in the air
                            // (PLAYER_STATE_AIR); else it stays as it is then, unless forced or the
                            // camera snaps (UpdateOnOffObjectState)
    s32 controllerKindBase; // 0x388: camera controller kind, plus 2
    s32 orbitsPoint;        // 0x38C: nonzero: orbit the point orbitCenter when there is no list
    f32 frameAngleStepLimit; // 0x390: largest angle step per update
    s32 onOffState;         // 0x394: the current state (0 off, 1 on)
    s32 forcedState;        // 0x398: -1 at construction
    f32 stateChangeTime;    // 0x39C: the game time of the last state change
    union {
        s32 angleBits;      // 0x3A0: the same, cleared as an integer (ResetPlayerOnOffObject)
        f32 orbitAngle;     // 0x3A0: the angle round the object the camera is at (ComputeOnOffCameraHeading)
    };
    u8 pad3A4[0x3B0 - 0x3A4];
    Mat3 fixedFrame;        // 0x3B0: the fixed camera frame a stream without a list gives
    Vec4 frameOrigin;       // 0x3E0: and its origin
    f32 lastCurveValue;     // 0x3F0: the list's last value, or 0
    u8 pad3F4[0x400 - 0x3F4];
    Vec4 orbitCenter;       // 0x400: the point the angle is measured from: the center of the circle
                            // of orbitRadius the rail is when orbitsPoint is set
    f32 orbitRadius;        // 0x410: scales the angle
    s32 orbitFlags;         // 0x414: 7 with a list, 5 without
    s32 holdEnabled;        // 0x418: passed on as the hold branch flag
    s32 limitEnabled;       // 0x41C: passed on as the limit branch flag
    f32 holdRampTime;       // 0x420: seconds the hold weight takes to reach full
    f32 holdSpeed;          // 0x424: the speed the hold branch asks for
    f32 limitRampTime;      // 0x428: ramp of the limit branch
    f32 limitSpeed;         // 0x42C: the speed the limit branch asks for
    s32 axisMode;           // 0x430: -1 at construction
    s32 snapsCamera;        // 0x434: nonzero: its camera controller snaps the camera when it starts
    f32 zoomOverride;       // 0x438: the camera's zoom goal while its controller runs (0 for none)
    f32 savedZoom;          // 0x43C: the zoom goal it replaced, given back when the controller stops
    s32 skipsGeometryPush;  // 0x440: nonzero: the camera is not pushed out of geometry
    PlacedObject* lookAtObject; // 0x444: an object the camera keeps its view toward
    u8 pad448[0x450 - 0x448];
    OnOffQuad lookOffsetCurve;         // 0x450
    OnOffPackedPair lookOffsetRange;   // 0x460
    u8 pad468[0x470 - 0x468];
};

typedef char check_OnOffObject[sizeof(OnOffObject) == 0x470 ? 1 : -1];

void InitOnOffObject(OnOffObject* self);                  // 0x63 slot 0
void UnregisterOnOffObject(OnOffObject* self);            // 0x63 slot 7
void LoadOnOffObject(OnOffObject* self, BufferedStream* stream); // 0x63 slot 10
void StartOnOffObject(OnOffObject* self);                 // 0x63 slot 16
void UpdateOnOffObject(OnOffObject* self, f32 dt);        // 0x63 slot 17
void SetOnOffObjectFrozen(OnOffObject* self, s32 frozen); // 0x63 slot 20
void DrawOnOffObject(OnOffObject* self, void* arg1, void* arg2); // 0x63 slot 37 (calls the common slot)

#endif
