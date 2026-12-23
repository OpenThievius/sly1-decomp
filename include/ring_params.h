// SPDX-License-Identifier: CC0-1.0
// A ring drawn around a set of anchors (DrawRingAroundAnchors): a strip along the outline that encloses
// them, such as the shock around the player or a burning boss. Its parameters are function-local
// statics of the functions that draw one.
#ifndef RING_PARAMS_H
#define RING_PARAMS_H

#include "common.h"
#include "object_finder.h"
#include "functions/heap.h"
#include "functions/object_finder.h"
#include "shapes.h"
#include "point2.h"

struct Material;
struct PlacedObject;
struct DeferredRequest;
struct Vec4;

// An object the ring goes around.
struct RingAnchor {
    s32 objectId;           // the id of obj
    f32 scale;              // how far around it the ring runs
    PlacedObject* obj;
};

// A color built from its word (r | g << 8 | b << 16 | a << 24).
struct RingColor {
    u8 r, g, b, a;
    RingColor(u32 rgba) { *(u32*)this = rgba; }
};

// A row's radius, a quadratic of the outline's distance from the ring's center.
struct __attribute__((aligned(16))) RingRadius {
    union {
        f32 x;
        u32 bits;
    };
    f32 y;
    f32 z;
    f32 w;

    f32 Eval(f32 t) const { return x + t * (y + t * z); }
};

// A row of points along the ring.
struct RingRow {
    RingRadius shape;
    f32 v;                  // the texture's v
    f32 lift;               // how much farther from the camera it is, along the view
    RingColor color;
};

// The rows of a ring, and the strips between them, one per texture.
#define RING_ROW_COUNT 3
#define RING_STRIP_COUNT 2

// How a ring's textures run round it (RingParams::mode).
enum RingTextureMode {
    RING_TEXTURE_AROUND = 0,    // once round by the angle
    RING_TEXTURE_FROM_TOP = 1,  // from the top down either side
};

struct RingParams {
    s32 mode;               // a RingTextureMode
    f32 uScale;
    f32 rate;               // how fast u scrolls, per second
    RingRow rows[RING_ROW_COUNT];
    Material* textures[RING_STRIP_COUNT]; // a strip without one is not drawn
};

typedef char check_RingRow[sizeof(RingRow) == 0x20 ? 1 : -1];
typedef char check_RingParams[sizeof(RingParams) == 0x80 ? 1 : -1];

// The points of the two outlines around an anchor (g_ringSevenPoints, g_ringSeventeenPoints).
#define RING_SEVEN_POINT_COUNT 7
#define RING_SEVENTEEN_POINT_COUNT 17

// Copies an object's table of ring anchors to the object and finds the parts of it that they name.
template <class Owner> inline void CreateRingAnchors(Owner* self, s32 count, RingAnchor* table)
{
    self->ringAnchorCount = count;
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(count * sizeof(RingAnchor), table);
    for (s32 i = 0; i < self->ringAnchorCount; i++) {
        RingAnchor* anchor = &self->ringAnchors[i];
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

#endif
