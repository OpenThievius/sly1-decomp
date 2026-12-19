// SPDX-License-Identifier: CC0-1.0
// The parameter block of a ring drawn around a set of anchors by DrawAngleSortedRing
// (DrawAngleSortedRing, player_hurt.cpp), and the anchors it is given. The reader's offsets give
// the layout, and the functions that build a block (DrawPlayerShockRing, DrawPlayerBurnRing,
// DrawPlayerElectricRollRing, DrawMuggshotBossBurnRing, DrawMzRubyBossBurnRing) give the form of
// its members, since each builds it once as a function-local static with a brace initializer:
//  - a color is stored as one word even when it is zero, so it is a member with a constructor
//    (a constructor call is never skipped as a zero, and it makes the initializer run at run
//    time behind a guard); the reader copies it as four unaligned bytes;
//  - a row's radius terms are a Quadratic16 (include/shapes.h).
#ifndef RING_PARAMS_H
#define RING_PARAMS_H

#include "common.h"
#include "shapes.h"
#include "point2.h"

struct AnimRecord;
struct PlacedObject;
struct DeferredRequest;
struct Vec4;

// A point the ring goes around: an object's position (PlacedObject::worldPos) and how far its
// offsets reach.
struct RingAnchor {
    s32 objectId;           // the id the object is found by (FindFirstObjectById)
    f32 scale;
    PlacedObject* obj;
};

// A row's color: four bytes, set as one word.
struct RingColor {
    u8 r, g, b, a;
    RingColor(u32 rgba) { *(u32*)this = rgba; }
};

// A row of the ring's strip.
struct RingRow {
    Quadratic16 shape;      // the radius, x over the depth plus y and z times the length
    f32 v;                  // the texture's v
    f32 lift;               // along +z
    RingColor color;
};

// The rows of a ring's strip, and the strips drawn between consecutive rows, one per texture.
#define RING_ROW_COUNT 3
#define RING_STRIP_COUNT 2

struct RingParams {
    s32 mode;               // 1, u from the angle's distance to pi/2; otherwise from the angle
    f32 uScale;
    f32 rate;               // u's scroll per second
    RingRow rows[RING_ROW_COUNT];
    AnimRecord* textures[RING_STRIP_COUNT]; // one strip drawn for each that is set
};

typedef char check_RingRow[sizeof(RingRow) == 0x20 ? 1 : -1];
typedef char check_RingParams[sizeof(RingParams) == 0x80 ? 1 : -1];

// Point2 (point2.h) is a point of the ring's outline around an anchor, before the anchor's scale.

// The points of the two outlines (player_hurt.cpp's g_ringSevenPoints and g_ringSeventeenPoints,
// unit circle points).
#define RING_SEVEN_POINT_COUNT 7
#define RING_SEVENTEEN_POINT_COUNT 17

#endif
