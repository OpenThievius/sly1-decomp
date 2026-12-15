// SPDX-License-Identifier: CC0-1.0
// Class 0x7E (descriptor g_pointObjectClass, 0x50 bytes), an object with a point of its own, and the
// four classes under it: 0x7F (0x80), the target point; 0x80 (0x70), the leap target point; 0x81
// (0x60), the spire point; and 0x82 (0x60), the Binocucom label. Written for this project from
// what the game's code does.
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef POINT_OBJECT_H
#define POINT_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
struct PlacedObject;    // placed_object.h
struct PointObject;
struct BinocucomLabel;
struct CameraZone;    // class 0x63 (camera_zone.h)

// The link (next, previous) of a 0x7F, 0x80 or 0x81 in its list, at offset 0x50 (g_targetPointList,
// g_pointObjects, World::spirePoints), which a copy keeps (the copy method: saved, the parent's
// copy, restored); the copy moves it as one unaligned doubleword, and a walk of the list reads its
// first word as the next object (ChoosePlayerTargetByCost).
struct __attribute__((packed)) PointObjectLink { u64 bits; };

// 0x7E: a point, read from the level stream as three floats (LoadPointObject through
// ReadBufferedVector3) and moved into and out of another object's frame (ReparentPointObject,
// ConvertPointObjectPosition through TransformPointBetweenFrames).
struct PointObject : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 pos;               // 0x40
};

// 0x7F: registers itself in the table g_targetPointList (register and unregister methods); an
// object id (-1 for none) resolved after loading (the post-load method) into an object whose 0x398
// it clears.
struct TargetPoint : PointObject {
    PointObjectLink link;   // 0x50: the link in g_targetPointList
    s32 sneakMode;          // 0x58: the context mode the player takes on it, PLAYER_CONTEXT_MODE_SNEAK (0) or _SNEAK_REVERSED (1): how far the placement stands off and which way it faces (PlaceOnTargetPoint, ChooseNearbyPlayerTarget)
    f32 circleRadius;       // 0x5C: the radius of the circle round the point
    s32 targetId;           // 0x60: -1 for none (-1 at setup)
    CameraZone* target;     // 0x64: the object targetId names (its forcedState cleared after loading)
    s32 sneakUsesCameraZone; // 0x68: 1 at setup: sneaking round it, the player hands his camera zone to target, or to his own orbiting the point (SetPlayerState)
    s32 revealsPlayer;      // 0x6C: nonzero, the player sneaking round it is not hidden from agents on either
                            // side (IsPlayerHiddenFromAgent)
    f32 maxHeightAbove;     // 0x70: how far the player may be above it for it to be a landing
                            // target, no limit at setup (InitTargetPoint, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x74: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    u8 pad78[0x80 - 0x78];
};

// 0x80, a leap target point: a point Sly leaps to from the air. ControlPlayerInAir walks the list
// g_pointObjects (filled by the register and unregister methods) and, when Sly's path passes within
// radius of a point, leaps to it (Player::leapTarget, PLAYER_SUBSTATE_LEAP_TO_TARGET), the point
// competing with the barrels for the best target. Its target, an object id resolved by the start
// method (FindFirstObjectById with 0x104), is a collider given part mode 3 during the leap
// (SetPlayerState).
struct LeapTargetPoint : PointObject {
    PointObjectLink link;   // 0x50: the link in g_pointObjects
    f32 radius;             // 0x58: how close the player's flight must pass for him to leap to it (ControlPlayerInAir)
    s32 targetId;           // 0x5C: -1 for none
    BaseObject* target;     // 0x60: what FindFirstObjectById returns for targetId; read as a Collider whose partMode the leap sets to 3 and clears after
    u8 pad64[0x70 - 0x64];
};

// 0x81, a spire point: a narrow point the player leaps onto with Circle in the air and stands on
// (PLAYER_SUBSTATE_LEAP_TO_SPIRE, PLAYER_CONTEXT_MODE_SPIRE: the Ninja Spire Jump); registers itself
// in a table inside its level (World::spirePoints, register and unregister methods).
struct SpirePoint : PointObject {
    PointObjectLink link;   // 0x50: the link in World::spirePoints
    f32 maxHeightAbove;     // 0x58: how far the player may be above it for it to be a landing
                            // target, no limit at setup (InitSpirePoint, ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0x5C: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
};

// 0x82, a Binocucom label: a text read from the level stream after the point (LoadBinocucomLabel
// through ReadBufferedString, which allocates it). With the Binocucom raised and the Computer
// Hacking reward, DrawBinocucomPointLabels draws the labels within 4000 and in view, each one's
// text in a frame with a pointer line to its point, the nearest the focus larger and more opaque.
struct BinocucomLabel : PointObject {
    u8* text;               // 0x50: the label's text; underscores are drawn as spaces
    f32 labelAlpha;         // 0x54: the label's alpha, ramped each frame toward the camera-distance
                            // alpha (lower for all but the nearest point) by DrawBinocucomPointLabels; 0.5 when
                            // the Binocucom screen gathers the object (ResetBinocucomLabelToHalf, SetBinocucomScreenOpen);
                            // never read: the label's frame is drawn with the unramped target alpha
    f32 labelScale;         // 0x58: the label's font scale, ramped toward the nearest or the other
                            // label scale by DrawBinocucomPointLabels, which scales the label's width, offsets
                            // and padding by it; 0.5 at the same time as labelAlpha
    u8 pad5C[0x60 - 0x5C];
};

// Each class ends at its descriptor's size.
typedef char check_PointObject[sizeof(PointObject) == 0x50 ? 1 : -1];
typedef char check_TargetPoint[sizeof(TargetPoint) == 0x80 ? 1 : -1];
typedef char check_LeapTargetPoint[sizeof(LeapTargetPoint) == 0x70 ? 1 : -1];
typedef char check_SpirePoint[sizeof(SpirePoint) == 0x60 ? 1 : -1];
typedef char check_BinocucomLabel[sizeof(BinocucomLabel) == 0x60 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void LoadPointObject(PointObject* self, void* other);                      // class 0x7E's load method
void ReparentPointObject(PointObject* self, BaseObject* value);            // class 0x7E's reparent method
void ConvertPointObjectPosition(PointObject* self, PlacedObject* other);   // class 0x7E's reframe method
void InitTargetPoint(TargetPoint* self);                                   // class 0x7F's init method
void RegisterTargetPoint(TargetPoint* self);                               // class 0x7F's register method
void UnregisterTargetPoint(TargetPoint* self);                             // class 0x7F's unregister method
void CopyTargetPoint(TargetPoint* self, TargetPoint* src);                 // class 0x7F's copy method
void PostLoadTargetPoint(TargetPoint* self);                               // class 0x7F's post-load method
void RegisterPointObject(LeapTargetPoint* self);                        // class 0x80's register method
void UnregisterPointObject(LeapTargetPoint* self);                      // class 0x80's unregister method
void CopyPointObject(LeapTargetPoint* self, LeapTargetPoint* src);   // class 0x80's copy method
void StartPointObject(LeapTargetPoint* self);                           // class 0x80's start method
void InitSpirePoint(SpirePoint* self);                       // class 0x81's init method
void RegisterSpirePoint(SpirePoint* self);                   // class 0x81's register method
void UnregisterSpirePoint(SpirePoint* self);                 // class 0x81's unregister method
void CopySpirePoint(SpirePoint* self, SpirePoint* src); // class 0x81's copy method
void LoadBinocucomLabel(BinocucomLabel* self, void* other);              // class 0x82's load method

#endif
