// SPDX-License-Identifier: CC0-1.0
// Class 0x7E (descriptor g_pointObjectClass, 0x50 bytes), an object with a point of its own, and the
// four classes under it: 0x7F (0x80), 0x80 (0x70), 0x81 (0x60) and 0x82 (0x60). Written for
// this project from what retail's code does (matching/config/us/classes.tsv).
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its retail offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef POINT_OBJECT_H
#define POINT_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
struct PointObject;
struct TextPointObject;
struct OnOffObject;    // class 0x63 (on_off_object.h)

// The link (next, previous) of a 0x7F, 0x80 or 0x81 in its list, at offset 0x50
// (g_targetPointList, g_pointObjects, World::spirePoints), which a copy keeps (slot 9: saved, the
// parent's copy, restored); retail moves it as one unaligned doubleword, and a walk of the list
// reads its first word as the next object (ChoosePlayerTargetByCost).
struct __attribute__((packed)) PointObjectLink { u64 bits; };

// 0x7E: a point, read from the level stream as three floats (LoadPointObject through
// ReadBufferedVector3) and moved into and out of another object's frame (ReparentPointObject,
// ConvertPointObjectPosition through TransformPointBetweenFrames).
struct PointObject : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 pos;               // 0x40
};

// 0x7F: registers itself in the table g_targetPointList (slots 6, 7); an object id (-1 for none)
// resolved after loading (slot 15) into an object whose 0x398 it clears.
struct TargetPoint : PointObject {
    PointObjectLink link;   // 0x50: the link in g_targetPointList
    s32 sneakMode;          // 0x58: the context mode the player takes on it, PLAYER_CONTEXT_MODE_SNEAK (0) or _SNEAK_REVERSED (1): how far the placement stands off and which way it faces (PlaceOnTargetPoint, ChooseNearbyPlayerTarget)
    f32 circleRadius;       // 0x5C: the radius of the circle round the point
    s32 targetId;           // 0x60: -1 for none (-1 at setup)
    OnOffObject* target;    // 0x64: the object targetId names (its forcedState cleared after loading)
    s32 sneakUsesOnOffObject; // 0x68: 1 at setup: sneaking round it, the player hands his on-off object to target, or to his own orbiting the point (SetPlayerState)
    s32 revealsPlayer;      // 0x6C: nonzero, the player sneaking round it is not hidden from agents on either
                            // side (IsPlayerHiddenFromAgent)
    f32 maxHeightAbove;     // 0x70: how far the player may be above it for it to be a landing
                            // target, no limit at setup (InitTargetPoint, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x74: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    u8 pad78[0x80 - 0x78];
};

// 0x80: registers itself in the table g_pointObjects (slots 6, 7); an object id resolved after
// loading (slot 16, FindFirstObjectById with 0x104).
struct TargetFindingPoint : PointObject {
    PointObjectLink link;   // 0x50: the link in g_pointObjects
    f32 radius;             // 0x58: how close the player's flight must pass for him to leap to it (ControlPlayerInAir)
    s32 targetId;           // 0x5C: -1 for none
    BaseObject* target;     // 0x60: what FindFirstObjectById returns for targetId
    u8 pad64[0x70 - 0x64];
};

// 0x81, a spire point: a narrow point the player leaps onto with Circle in the air and stands on
// (PLAYER_SUBSTATE_LEAP_TO_SPIRE, PLAYER_CONTEXT_MODE_SPIRE: the Ninja Spire Jump); registers itself
// in a table inside its level (World::spirePoints, slots 6, 7).
struct SpirePoint : PointObject {
    PointObjectLink link;   // 0x50: the link in World::spirePoints
    f32 maxHeightAbove;     // 0x58: how far the player may be above it for it to be a landing
                            // target, no limit at setup (InitSpirePoint, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x5C: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
};

// 0x82: a string read from the level stream after the point (LoadTextPointObject through
// ReadBufferedString, which allocates it).
struct TextPointObject : PointObject {
    u8* text;               // 0x50
    f32 labelAlpha;         // 0x54: the label's alpha, ramped each frame toward the camera-distance
                            // alpha (lower for all but the nearest point) by DrawBinocucomPointLabels; 0.5 when
                            // the Binocucom screen gathers the object (ResetTextPointToHalf, SetBinocucomScreenOpen)
    f32 labelScale;         // 0x58: the label's font scale, ramped toward the nearest or the other
                            // label scale by DrawBinocucomPointLabels, which scales the label's width, offsets
                            // and padding by it; 0.5 at the same time as labelAlpha
    u8 pad5C[0x60 - 0x5C];
};

// Each class ends at its descriptor's size.
typedef char check_PointObject[sizeof(PointObject) == 0x50 ? 1 : -1];
typedef char check_TargetPoint[sizeof(TargetPoint) == 0x80 ? 1 : -1];
typedef char check_TargetFindingPoint[sizeof(TargetFindingPoint) == 0x70 ? 1 : -1];
typedef char check_SpirePoint[sizeof(SpirePoint) == 0x60 ? 1 : -1];
typedef char check_TextPointObject[sizeof(TextPointObject) == 0x60 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void LoadPointObject(PointObject* self, void* other);                      // 0x7E slot 10
void ReparentPointObject(PointObject* self, BaseObject* value);            // 0x7E slot 21
void ConvertPointObjectPosition(PointObject* self, void* other);           // 0x7E slot 22
void InitTargetPoint(TargetPoint* self);                                   // 0x7F slot 0
void RegisterTargetPoint(TargetPoint* self);                               // 0x7F slot 6
void UnregisterTargetPoint(TargetPoint* self);                             // 0x7F slot 7
void CopyTargetPoint(TargetPoint* self, TargetPoint* src);                 // 0x7F slot 9
void PostLoadTargetPoint(TargetPoint* self);                               // 0x7F slot 15
void RegisterPointObject(TargetFindingPoint* self);                        // 0x80 slot 6
void UnregisterPointObject(TargetFindingPoint* self);                      // 0x80 slot 7
void CopyPointObject(TargetFindingPoint* self, TargetFindingPoint* src);   // 0x80 slot 9
void StartPointObject(TargetFindingPoint* self);                           // 0x80 slot 16
void InitSpirePoint(SpirePoint* self);                       // 0x81 slot 0
void RegisterSpirePoint(SpirePoint* self);                   // 0x81 slot 6
void UnregisterSpirePoint(SpirePoint* self);                 // 0x81 slot 7
void CopySpirePoint(SpirePoint* self, SpirePoint* src); // 0x81 slot 9
void LoadTextPointObject(TextPointObject* self, void* other);              // 0x82 slot 10

#endif
