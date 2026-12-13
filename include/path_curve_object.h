// SPDX-License-Identifier: CC0-1.0
// Class 0x6E (descriptor g_pathCurveObjectClass, 0x38 bytes), a path curve object: an object that keeps a
// key-frame curve (include/path_curve.h) read from the level stream and moves it with its frame,
// and the four classes under it: 0x6F (0x60), 0x70, 0x71 (0x5C) and 0x72 (0x40).
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its retail offset. Fields are named for what the code does with
// them.
#ifndef PATH_CURVE_OBJECT_H
#define PATH_CURVE_OBJECT_H

#include "base_object.h"
#include "path_curve.h"
#include "placed_object.h"
struct CameraZone;    // class 0x63 (on_off_object.h)

// The link (next, previous) of a subclass in its list, at offset 0x38 (g_targetCurveList,
// g_climbables, World::rails, World::perchCurves), which a copy keeps (the copy method: saved, the
// parent's copy, restored); retail moves it as one unaligned doubleword, and a walk of the list
// reads its first word as the next object (ChoosePlayerTargetByCost).
struct __attribute__((packed)) PathCurveObjectLink { u64 bits; };

// 0x6E: LoadPathCurveObject makes the curve of the kind the stream names and lets it read itself
// (the curve's read method); ReparentPathCurveObject tells it (transformPoints) the frames of the
// old parent and of the new one.
struct PathCurveObject : BaseObject {
    PathCurve* curve;           // 0x34
};

// 0x6F, a target curve: registers itself in the list g_targetCurveList (register and unregister
// methods); an object id (-1 for none) resolved after loading (post-load method) into an object
// whose 0x398 it clears.
struct TargetCurve : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in g_targetCurveList
    s32 sneakMode;          // 0x40: the context mode the player takes on it, PLAYER_CONTEXT_MODE_SNEAK (0) or _SNEAK_REVERSED (1): how far the placement stands off and which way it faces (PlaceOnTargetCurve, ChooseNearbyPlayerTarget)
    s32 targetId;           // 0x44: -1 for none
    CameraZone* target;     // 0x48: the object targetId names (its forcedState cleared after loading)
    s32 sneakUsesCameraZone; // 0x4C: 1 at setup: sneaking along it, the player hands his camera zone to target, or to his own following the curve (SetPlayerState)
    s32 openEnds;           // 0x50: bit 0, the player may go on past the curve's start, bit 1 past its end: the
                            // stick then leaves it there (ControlPlayerInContext) and the push point goes 100 beyond (FillPlayerPushRecord); 3 at setup
    s32 revealsPlayer;      // 0x54: nonzero, the player sneaking along it is not hidden from agents on either
                            // side (IsPlayerHiddenFromAgent)
    f32 maxHeightAbove;     // 0x58: how far the player may be above it for it to be a landing
                            // target, the largest float at setup (D_0024A794, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x5C: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
};

// 0x70, a climbable: a curve the player takes hold of with the cane (PLAYER_STATE_CLIMB: pipes,
// ropes, poles [inference: the climb on public content's climbables]); registers itself in the list
// g_climbables (register and unregister methods); a side axis, its grab and release sounds, the way
// it is climbed, a height limit and a steering guide's id resolved when it starts.
struct Climbable : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in g_climbables
    Vec4 sideAxis;          // 0x40: unit X at setup (InitClimbable); turned with the curve from its start, it is the x axis of the player's frame on it, the climbable's direction being z and their cross product y (ComputeClimbFrameAt)
    s32 grabSound;          // 0x50: 8 at setup, played as the player takes hold (SetPlayerState)
    s32 releaseSound;       // 0x54: 9 at setup, played as the player lets go (SetPlayerCaneMode)
    s32 climbFlip;          // 0x58: 0, the player climbs it as it runs; 1, flipped; otherwise (-1 at setup) chosen by its slope where he takes hold (SetPlayerState)
    f32 maxHeightAbove;     // 0x5C: how far the player may be above it for it to be a landing
                            // target, no limit at setup (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x60: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // 0x64: the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // 0x68: the curve whose direction on screen ControlPlayerClimbing reads the stick against in place of the climbable's own, when set (StartClimbable resolves it)
    u8 pad6C[0x70 - 0x6C];
};

// 0x71, a rail: a curve the player leaps onto (PLAYER_SUBSTATE_LEAP_TO_RAIL) and rides in
// PLAYER_CONTEXT_MODE_RAIL, walking along it with the stick, or sliding along a slick one to its
// end; on the world's list World::rails (register and unregister methods).
struct Rail : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in World::rails
    s32 slides;             // 0x40: nonzero on a slick rail: the player slides, the stick is ignored and he runs off the end
    f32 slideSpeedLimit;    // 0x44: the largest speed along a slick rail (StepPlayerInContext)
    f32 slideGravityScale;  // 0x48: the slide's push along a slick rail is gravity's pull along it times this (StepPlayerInContext)
    f32 maxHeightAbove;     // 0x4C: how far the player may be above it for it to be a landing
                            // target, no limit at setup (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x50: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // 0x54: the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // 0x58: the curve whose direction the stick is compared with to choose the way along the rail in place of the rail's own, when set (ControlPlayerInContext)
};

// 0x72: a perch curve, a curve an object cycler in perch mode lands on: it registers itself in
// World::perchCurves (register and unregister methods, RegisterPerchCurve), which
// FindObjectCyclerLandingPoint walks for the nearest point, and has only its link.
struct PerchCurve : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in World::perchCurves
};

// Each class ends at its descriptor's size.
typedef char check_PathCurveObject[sizeof(PathCurveObject) == 0x38 ? 1 : -1];
typedef char check_TargetCurve[sizeof(TargetCurve) == 0x60 ? 1 : -1];
typedef char check_Climbable[sizeof(Climbable) == 0x70 ? 1 : -1];
typedef char check_Rail[sizeof(Rail) == 0x5C ? 1 : -1];
typedef char check_PerchCurve[sizeof(PerchCurve) == 0x40 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void LoadPathCurveObject(PathCurveObject* self, BufferedStream* stream); // class 0x6E's load method
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* other); // class 0x6E's reparent method
void InitTargetCurve(TargetCurve* self);                          // class 0x6F's init method
void RegisterTargetCurve(TargetCurve* self);                      // class 0x6F's register method
void UnregisterTargetCurve(TargetCurve* self);                    // class 0x6F's unregister method
void CopyTargetCurve(TargetCurve* self, TargetCurve* src);        // class 0x6F's copy method
void PostLoadTargetCurve(TargetCurve* self);                      // class 0x6F's post-load method
void InitClimbable(Climbable* self);                        // class 0x70's init method
void RegisterClimbable(Climbable* self);                    // class 0x70's register method
void UnregisterClimbable(Climbable* self);                  // class 0x70's unregister method
void CopyClimbable(Climbable* self, Climbable* src);     // class 0x70's copy method
void StartClimbable(Climbable* self);                       // class 0x70's start method
void InitRail(Rail* self);                                        // class 0x71's init method
void RegisterRail(Rail* self);                                    // class 0x71's register method
void UnregisterRail(Rail* self);                                  // class 0x71's unregister method
void CopyRail(Rail* self, Rail* src);                             // class 0x71's copy method
void StartRail(Rail* self);                                       // class 0x71's start method
void RegisterPerchCurve(PerchCurve* self);            // class 0x72's register method
void UnregisterPerchCurve(PerchCurve* self);          // class 0x72's unregister method
void CopyPerchCurve(PerchCurve* self, PerchCurve* src); // class 0x72's copy method

#endif
