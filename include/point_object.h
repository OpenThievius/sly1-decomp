// SPDX-License-Identifier: CC0-1.0
// PointObject (descriptor g_pointObjectClass), an object that is only a point, and the four
// classes under it: the sneak point, the leap target point, the spire point and the Binocucom label.
#ifndef POINT_OBJECT_H
#define POINT_OBJECT_H

#include "base_object.h"
#include "game_char.h"
#include "placed_object.h"

struct CameraZone;      // camera_zone.h
struct Collider;        // collider.h
struct PointObject;

// A point's link in the list of its class (g_sneakPointList, g_leapTargetPointList, World::spirePoints).
struct PointObjectLink {
    PointObject* next;
    PointObject* prev;
};

// CLASS_POINT_OBJECT: a point, in its parent's frame.
struct PointObject : BaseObject {
    Vec4 pos;
};

// CLASS_SNEAK_POINT: a point the player lands beside and sneaks around.
struct SneakPoint : PointObject {
    PointObjectLink link;   // in g_sneakPointList
    s32 sneakMode;          // the context mode the player takes on it: PLAYER_CONTEXT_MODE_SNEAK or
                            // PLAYER_CONTEXT_MODE_SNEAK_REVERSED
    f32 circleRadius;       // of the circle he sneaks along around it
    s32 cameraZoneId;       // OBJECT_ID_NONE for none
    CameraZone* cameraZone; // the camera zone that takes over while he sneaks around it
    s32 sneakUsesCameraZone; // whether one does: cameraZone or, without it, his own zone orbiting the point
    s32 revealsPlayer;      // agents see him there from either side (IsPlayerHiddenFromAgent)
    f32 maxHeightAbove;     // how far above it he may be to land on it
    s32 isUnsafePlace;      // not recorded among the places he has stood (RecordPlayerSafePlace), when he sneaks on
                            // it in PLAYER_CONTEXT_MODE_SNEAK
};

// CLASS_LEAP_TARGET_POINT: a point Sly leaps to when he passes near it in the air
// (PLAYER_SUBSTATE_LEAP_TO_TARGET).
struct LeapTargetPoint : PointObject {
    PointObjectLink link;   // in g_leapTargetPointList
    f32 radius;             // how close his path must pass
    s32 passThroughColliderId; // OBJECT_ID_NONE for none
    Collider* passThroughCollider; // makes no contact with the player while he leaps here
};

// CLASS_SPIRE_POINT: a narrow point Sly leaps onto and stands on, the Ninja Spire Jump
// (PLAYER_SUBSTATE_LEAP_TO_SPIRE, PLAYER_CONTEXT_MODE_SPIRE).
struct SpirePoint : PointObject {
    PointObjectLink link;   // in World::spirePoints
    f32 maxHeightAbove;     // how far above it he may be to land on it
    s32 isUnsafePlace;      // not recorded among the places he has stood (RecordPlayerSafePlace)
};

// CLASS_BINOCUCOM_LABEL: a text the Binocucom shows at a point, with Bentley's Computer Hacking reward
// (DrawBinocucomLabels). The label nearest the focus is larger and more opaque.
struct BinocucomLabel : PointObject {
    GameChar* text;         // the label's text; in US underscores are drawn as spaces
    f32 labelAlpha;         // ramped toward the alpha it should have; unused, as that one is drawn
    f32 labelScale;         // the text's scale, ramped toward the one it should have
};

typedef char check_PointObject[sizeof(PointObject) == 0x50 ? 1 : -1];
typedef char check_SneakPoint[sizeof(SneakPoint) == 0x80 ? 1 : -1];
typedef char check_LeapTargetPoint[sizeof(LeapTargetPoint) == 0x70 ? 1 : -1];
typedef char check_SpirePoint[sizeof(SpirePoint) == 0x60 ? 1 : -1];
typedef char check_BinocucomLabel[sizeof(BinocucomLabel) == 0x60 ? 1 : -1];

#endif
