// SPDX-License-Identifier: CC0-1.0
// Class 0x6E (descriptor g_pathCurveObjectClass, 0x38 bytes), a path curve object: an object that keeps a
// key-frame curve (include/path_curve.h) read from the level stream and moves it with its frame,
// and the four classes under it: 0x6F (0x60), 0x70, 0x71 (0x5C) and 0x72 (0x40).
// Written for this project from what the game's code does.
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its offset. Fields are named for what the code does with
// them.
#ifndef PATH_CURVE_OBJECT_H
#define PATH_CURVE_OBJECT_H

#include "base_object.h"
#include "path_curve.h"
#include "placed_object.h"
struct CameraZone;    // class 0x63 (camera_zone.h)

// The link (next, previous) of a subclass in its list, at offset 0x38 (g_targetCurveList,
// g_climbables, World::rails, World::perchCurves), which a copy keeps (the copy method: saved, the
// parent's copy, restored); the copy moves it as one unaligned doubleword, and a walk of the list
// reads its first word as the next object (ChoosePlayerTargetByCost).
struct PathCurveObject;
struct __attribute__((packed)) PathCurveObjectLink {
    PathCurveObject* next;
    PathCurveObject* prev;
};

// 0x6E: LoadPathCurveObject makes the curve of the kind the stream names and lets it read itself
// (the curve's read method); ReparentPathCurveObject tells it (transformPoints) the frames of the
// old parent and of the new one.
struct PathCurveObject : BaseObject {
    PathCurve* curve;
};

// TargetCurve::openEnds: the ends the player may leave the curve by.
enum TargetCurveOpenEnds {
    TARGET_CURVE_OPEN_START = 0x1,
    TARGET_CURVE_OPEN_END = 0x2,
    TARGET_CURVE_BOTH_ENDS_OPEN = 0x3,
};

// 0x6F, a target curve: registers itself in the list g_targetCurveList (register and unregister
// methods); an object id (-1 for none) resolved after loading (post-load method) into an object
// whose 0x398 it clears.
struct TargetCurve : PathCurveObject {
    PathCurveObjectLink link; // the link in g_targetCurveList
    s32 sneakMode;          // the context mode the player takes on it, PLAYER_CONTEXT_MODE_SNEAK (0) or _SNEAK_REVERSED (1): how far the placement stands off and which way it faces (PlaceOnTargetCurve, ChooseNearbyPlayerTarget)
    s32 targetId;           // -1 for none
    CameraZone* target;     // the object targetId names (forced off after loading)
    s32 sneakUsesCameraZone; // 1 at setup: sneaking along it, the player hands his camera zone to target, or to his own following the curve (SetPlayerState)
    s32 openEnds;           // TargetCurveOpenEnds: the player may go on past the curve's start, or its end: the
                            // stick then leaves it there (ControlPlayerInContext) and the push point goes 100 beyond (FillPlayerPushRecord); 3 at setup
    s32 revealsPlayer;      // nonzero, the player sneaking along it is not hidden from agents on either
                            // side (IsPlayerHiddenFromAgent)
    f32 maxHeightAbove;     // how far the player may be above it for it to be a landing
                            // target, the largest float at setup (a constant of target_lists.cpp, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
};

// Climbable::climbFlip: which way the player climbs it.
enum ClimbFlip {
    CLIMB_FLIP_BY_SLOPE = -1,   // chosen by its slope where he takes hold (the set-up value)
    CLIMB_FLIP_NONE = 0,        // climbed as it runs
    CLIMB_FLIP_FLIPPED = 1,     // climbed against its direction
};

// 0x70, a climbable: a curve the player takes hold of with the cane (PLAYER_STATE_CLIMB: pipes,
// ropes, poles [inference: the climb on public content's climbables]); registers itself in the list
// g_climbables (register and unregister methods); a side axis, its grab and release sounds, the way
// it is climbed, a height limit and a steering guide's id resolved when it starts.
struct Climbable : PathCurveObject {
    PathCurveObjectLink link; // the link in g_climbables
    Vec4 sideAxis;          // unit X at setup (InitClimbable); turned with the curve from its start, it is the x axis of the player's frame on it, the climbable's direction being z and their cross product y (ComputeClimbFrameAt)
    s32 grabSound;          // 8 at setup, played as the player takes hold (SetPlayerState)
    s32 releaseSound;       // 9 at setup, played as the player lets go (SetPlayerCaneMode)
    s32 climbFlip;          // a ClimbFlip (SetPlayerState)
    f32 maxHeightAbove;     // how far the player may be above it for it to be a landing
                            // target, no limit at setup (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // the curve whose direction on screen ControlPlayerClimbing reads the stick against in place of the climbable's own, when set (StartClimbable resolves it)
    u8 reservedTail[4];
};

// 0x71, a rail: a curve the player leaps onto (PLAYER_SUBSTATE_LEAP_TO_RAIL) and rides in
// PLAYER_CONTEXT_MODE_RAIL, walking along it with the stick, or sliding along a slick one to its
// end; on the world's list World::rails (register and unregister methods).
struct Rail : PathCurveObject {
    PathCurveObjectLink link; // the link in World::rails
    s32 slides;             // nonzero on a slick rail: the player slides, the stick is ignored and he runs off the end
    f32 slideSpeedLimit;    // the largest speed along a slick rail (StepPlayerInContext)
    f32 slideGravityScale;  // the slide's push along a slick rail is gravity's pull along it times this (StepPlayerInContext)
    f32 maxHeightAbove;     // how far the player may be above it for it to be a landing
                            // target, no limit at setup (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // the curve whose direction the stick is compared with to choose the way along the rail in place of the rail's own, when set (ControlPlayerInContext)
};

// 0x72: a perch curve, a curve a bee (class 0x40) in perch mode lands on: it registers
// itself in World::perchCurves (register and unregister methods, RegisterPerchCurve), which
// FindBeeLandingPoint walks for the nearest point, and has only its link.
struct PerchCurve : PathCurveObject {
    PathCurveObjectLink link; // the link in World::perchCurves
};

// Each class ends at its descriptor's size.
typedef char check_PathCurveObject[sizeof(PathCurveObject) == 0x38 ? 1 : -1];
typedef char check_TargetCurve[sizeof(TargetCurve) == 0x60 ? 1 : -1];
typedef char check_Climbable[sizeof(Climbable) == 0x70 ? 1 : -1];
typedef char check_Rail[sizeof(Rail) == 0x5C ? 1 : -1];
typedef char check_PerchCurve[sizeof(PerchCurve) == 0x40 ? 1 : -1];

#endif
