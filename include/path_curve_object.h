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
struct OnOffObject;    // class 0x63 (on_off_object.h)

// The link (next, previous) of a subclass in its list, at offset 0x38 (g_targetCurveList,
// g_targetVectors, World::rails, World::listedKeepObjects), which a copy keeps (slot 9: saved, the
// parent's copy, restored); retail moves it as one unaligned doubleword, and a walk of the list
// reads its first word as the next object (ChoosePlayerTargetByCost).
struct __attribute__((packed)) PathCurveObjectLink { u64 bits; };

// 0x6E: LoadPathCurveObject makes the curve of the kind the stream names and lets it read
// itself (slot 0 of its table); ReparentPathCurveObject tells it (slot 4) the frames of the
// old parent and of the new one.
struct PathCurveObject : BaseObject {
    PathCurve* curve;           // 0x34
};

// 0x6F, a target curve: registers itself in the list g_targetCurveList (g_targetCurveList, slots 6
// and 7); an object id (-1 for none) resolved after loading (slot 15) into an object whose
// 0x398 it clears.
struct TargetCurve : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in g_targetCurveList
    s32 sneakMode;          // 0x40: the context mode the player takes on it, PLAYER_CONTEXT_MODE_SNEAK (0) or _SNEAK_REVERSED (1): how far the placement stands off and which way it faces (PlaceOnTargetCurve, ChooseNearbyPlayerTarget)
    s32 targetId;           // 0x44: -1 for none
    OnOffObject* target;    // 0x48: the object targetId names (its forcedState cleared after loading)
    s32 sneakUsesOnOffObject; // 0x4C: 1 at setup: sneaking along it, the player hands his on-off object to target, or to his own following the curve (SetPlayerState)
    s32 openEnds;           // 0x50: bit 0, the player may go on past the curve's start, bit 1 past its end: the
                            // stick then leaves it there (ControlPlayerInContext) and the push point goes 100 beyond (FillPlayerPushRecord); 3 at setup
    s32 revealsPlayer;      // 0x54: nonzero, the player sneaking along it is not hidden from agents on either
                            // side (IsPlayerHiddenFromAgent)
    f32 maxHeightAbove;     // 0x58: how far the player may be above it for it to be a landing
                            // target, the largest float at setup (D_0024A794, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x5C: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
};

// 0x70, a target vector: a climbable the player takes hold of with the cane (PLAYER_STATE_CLIMB:
// pipes, ropes, poles [inference: the climb on public content's climbables]); registers itself in
// the list g_targetVectors (slots 6 and 7); a side axis, its grab and release sounds, the way it is
// climbed, a height limit and a steering guide's id resolved when it starts.
struct TargetVector : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in g_targetVectors
    Vec4 sideAxis;          // 0x40: unit X at setup (InitTargetVector); turned with the curve from its start, it is the x axis of the player's frame on it, the climbable's direction being z and their cross product y (ComputeClimbFrameAt)
    s32 grabSound;          // 0x50: 8 at setup, played as the player takes hold (SetPlayerState)
    s32 releaseSound;       // 0x54: 9 at setup, played as the player lets go (SetPlayerCaneMode)
    s32 climbFlip;          // 0x58: 0, the player climbs it as it runs; 1, flipped; otherwise (-1 at setup) chosen by its slope where he takes hold (SetPlayerState)
    f32 maxHeightAbove;     // 0x5C: how far the player may be above it for it to be a landing
                            // target, no limit at setup (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x60: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    s32 steerGuideId;       // 0x64: the id of steerGuide, -1 for none
    PathCurveObject* steerGuide; // 0x68: the curve whose direction on screen ControlPlayerClimbing reads the stick against in place of the climbable's own, when set (StartTargetVector resolves it)
    u8 pad6C[0x70 - 0x6C];
};

// 0x71, a rail: a curve the player leaps onto (PLAYER_SUBSTATE_LEAP_TO_RAIL) and rides in
// PLAYER_CONTEXT_MODE_RAIL, walking along it with the stick, or sliding along a slick one to its
// end; on the world's list World::rails (slots 6 and 7).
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

// 0x72: registers itself in the world's list at +0x1C9C (slots 6 and 7, RegisterListedKeepObject)
// and has only its link.
struct ListedKeepObject : PathCurveObject {
    PathCurveObjectLink link; // 0x38: the link in World::listedKeepObjects
};

// Each class ends at its descriptor's size.
typedef char check_PathCurveObject[sizeof(PathCurveObject) == 0x38 ? 1 : -1];
typedef char check_TargetCurve[sizeof(TargetCurve) == 0x60 ? 1 : -1];
typedef char check_TargetVector[sizeof(TargetVector) == 0x70 ? 1 : -1];
typedef char check_Rail[sizeof(Rail) == 0x5C ? 1 : -1];
typedef char check_ListedKeepObject[sizeof(ListedKeepObject) == 0x40 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void LoadPathCurveObject(PathCurveObject* self, BufferedStream* stream); // 0x6E slot 10
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* other); // 0x6E slot 21
void InitTargetCurve(TargetCurve* self);                          // 0x6F slot 0
void RegisterTargetCurve(TargetCurve* self);                      // 0x6F slot 6
void UnregisterTargetCurve(TargetCurve* self);                    // 0x6F slot 7
void CopyTargetCurve(TargetCurve* self, TargetCurve* src);        // 0x6F slot 9
void PostLoadTargetCurve(TargetCurve* self);                      // 0x6F slot 15
void InitTargetVector(TargetVector* self);                        // 0x70 slot 0
void RegisterTargetVector(TargetVector* self);                    // 0x70 slot 6
void UnregisterTargetVector(TargetVector* self);                  // 0x70 slot 7
void CopyTargetVector(TargetVector* self, TargetVector* src);     // 0x70 slot 9
void StartTargetVector(TargetVector* self);                       // 0x70 slot 16
void InitRail(Rail* self);                                        // 0x71 slot 0
void RegisterRail(Rail* self);                                    // 0x71 slot 6
void UnregisterRail(Rail* self);                                  // 0x71 slot 7
void CopyRail(Rail* self, Rail* src);                             // 0x71 slot 9
void StartRail(Rail* self);                                       // 0x71 slot 16
void RegisterListedKeepObject(ListedKeepObject* self);            // 0x72 slot 6
void UnregisterListedKeepObject(ListedKeepObject* self);          // 0x72 slot 7
void CopyListedKeepObject(ListedKeepObject* self, ListedKeepObject* src); // 0x72 slot 9

#endif
