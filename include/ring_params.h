// SPDX-License-Identifier: CC0-1.0
// The parameter block of a ring drawn around a set of anchors by DrawAngleSortedRing
// (DrawAngleSortedRing, player_request.cpp), and the anchors it is given. Written for this project
// from what retail's code does: the reader's offsets give the layout, and the functions that
// build a block (DrawPlayerShockRing, DrawPlayerBurnRing, DrawPlayerElectricRollRing, DrawMuggshotBossMarkerRing, DrawMzRubyBossHurtRing)
// give the form of its members, since each builds it once as a function-local static with a
// brace initializer (matching/docs/toolchain/large-functions.md, "A brace initializer's union member is
// a CLOBBER"):
//  - the compiler clears the block with its own memset call and stores the non-zero members in
//    declaration order, which is the order retail's stores have before the scheduler;
//  - a color is stored as one word even when it is zero, so it is a member with a constructor
//    (a constructor call is never skipped as a zero, and it makes the initializer run at run
//    time behind a guard); the reader copies it as four unaligned bytes;
//  - a row's radius terms are a Quadratic16 (include/shapes.h), whose first float is a union's
//    member: its non-zero initializer (row 2 only) puts a CLOBBER of the member before its
//    store, which every earlier store must precede and every later one follow. That is retail's
//    order: the stores up to row 1's color, then row 2's.
#ifndef RING_PARAMS_H
#define RING_PARAMS_H

#include "common.h"
#include "shapes.h"
#include "point2.h"

struct AnimRecord;
struct PlacedObject;
struct DeferredRequest;
struct Vec4;

// A point the ring goes around: an object's position (+0x140) and how far its offsets reach.
struct RingAnchor {
    s32 objectId;           // 0x00: the id the object is found by (FindFirstObjectById)
    f32 scale;              // 0x04
    PlacedObject* obj;      // 0x08
};

// A row's color: four bytes, set as one word.
struct RingColor {
    u8 r, g, b, a;
    RingColor(u32 rgba) { *(u32*)this = rgba; }
};

// A row of the ring's strip.
struct RingRow {
    Quadratic16 shape;      // 0x00: the radius, x over the depth plus y and z times the length
    f32 v;                  // 0x10: the texture's v
    f32 lift;               // 0x14: along +z
    RingColor color;        // 0x18
};

struct RingParams {
    s32 mode;               // 0x00: 1, u from the angle's distance to pi/2; otherwise from the angle
    f32 uScale;             // 0x04
    f32 rate;               // 0x08: u's scroll per second
    RingRow rows[3];        // 0x10
    AnimRecord* textures[2]; // 0x70: one strip drawn for each that is set
};

typedef char check_RingRow[sizeof(RingRow) == 0x20 ? 1 : -1];
typedef char check_RingParams[sizeof(RingParams) == 0x80 ? 1 : -1];

// Point2 (point2.h) is a point of the ring's outline around an anchor, before the anchor's scale.

// DrawAngleSortedRing (player_request.cpp). Its callers pass the request they draw for, which it
// does not read.
void DrawAngleSortedRing(Vec4* at, s32 nOffsets, Point2* offsets, s32 nAnchors, RingAnchor* anchors, RingParams* params, DeferredRequest* request);

#endif
