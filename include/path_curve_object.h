// SPDX-License-Identifier: CC0-1.0
// PathCurveObject: a curve placed in the level, which moves with its parent's frame, and the classes
// under it that the player climbs, sneaks and rides along.
#ifndef PATH_CURVE_OBJECT_H
#define PATH_CURVE_OBJECT_H

#include "base_object.h"
#include "path_curve.h"
#include "placed_object.h"
struct CameraZone;    // CLASS_CAMERA_ZONE (camera_zone.h)

// The link of a subclass in the list of its class; a copy of the object keeps its own.
struct PathCurveObject;
struct PathCurveObjectLink {
    PathCurveObject* next;
    PathCurveObject* prev;
};

struct PathCurveObject : BaseObject {
    PathCurve* curve;
};

// TargetCurve::openEnds: the ends the player may go on past. The stick leaves the curve there.
enum TargetCurveOpenEnds {
    TARGET_CURVE_OPEN_START = 0x1,
    TARGET_CURVE_OPEN_END = 0x2,
    TARGET_CURVE_BOTH_ENDS_OPEN = 0x3,
};

// A wall or ledge the player sneaks along with his back to it.
struct TargetCurve : PathCurveObject {
    PathCurveObjectLink link; // in g_targetCurveList
    s32 sneakMode;          // PLAYER_CONTEXT_MODE_SNEAK or _SNEAK_REVERSED: his side and facing
    s32 targetId;           // the camera zone's id, -1 for none
    CameraZone* target;     // the camera zone of the curve, forced off after loading
    s32 sneakUsesCameraZone; // set (at set-up), sneaking along the curve gives the camera to target, or to a zone of
                            // the player's own that follows the curve
    s32 openEnds;           // TargetCurveOpenEnds, both at set-up
    s32 revealsPlayer;      // set, the player is not hidden from agents while he sneaks along it
    f32 maxHeightAbove;     // how far above it the player may be to land on it; no limit at set-up
    s32 skipsTargetMemo;    // set, the player's memo of places does not record it (RecordPlayerTargetMemo)
};

// Climbable::climbFlip: which way the player climbs it.
enum ClimbFlip {
    CLIMB_FLIP_BY_SLOPE = -1,   // chosen by its slope where he takes hold
    CLIMB_FLIP_NONE = 0,        // climbed as it runs
    CLIMB_FLIP_FLIPPED = 1,     // climbed against its direction
};

// A pipe, rope or pole that the player takes hold of with the cane and climbs.
struct Climbable : PathCurveObject {
    PathCurveObjectLink link; // in g_climbables
    Vec4 sideAxis;          // the player's side at the start of the curve, x at set-up; the curve's direction is his
                            // up and the cross product of the two his front
    s32 grabSound;          // played as the player takes hold
    s32 releaseSound;       // and as he lets go
    s32 climbFlip;          // a ClimbFlip; CLIMB_FLIP_BY_SLOPE at set-up
    f32 maxHeightAbove;     // how far above it the player may be to land on it; no limit at set-up
    s32 skipsTargetMemo;    // set, the player's memo of places does not record it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // the curve whose direction on the screen the stick follows, when set
};

// A rail the player leaps onto and walks along, or slides down when it is slick.
struct Rail : PathCurveObject {
    PathCurveObjectLink link; // in World::rails
    s32 slides;             // set on a slick rail: the player slides to its end, whatever the stick does
    f32 slideSpeedLimit;
    f32 slideGravityScale;  // scales gravity's pull along a slick rail
    f32 maxHeightAbove;     // how far above it the player may be to land on it; no limit at set-up
    s32 skipsTargetMemo;    // set, the player's memo of places does not record it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // the curve whose direction on the screen the stick follows, when set
};

// A curve that a bee in perch mode lands on (FindBeeLandingPoint).
struct PerchCurve : PathCurveObject {
    PathCurveObjectLink link; // in World::perchCurves
};

typedef char check_PathCurveObject[sizeof(PathCurveObject) == 0x38 ? 1 : -1];
typedef char check_TargetCurve[sizeof(TargetCurve) == 0x60 ? 1 : -1];
typedef char check_Climbable[sizeof(Climbable) == 0x70 ? 1 : -1];
typedef char check_Rail[sizeof(Rail) == 0x5C ? 1 : -1];
typedef char check_PerchCurve[sizeof(PerchCurve) == 0x40 ? 1 : -1];

#endif
