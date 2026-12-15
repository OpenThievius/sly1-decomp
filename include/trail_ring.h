// SPDX-License-Identifier: CC0-1.0
// The ring of points a trail ribbon keeps (trail_ribbon.cpp): the player's cane trail is one, at
// 0x1520 of class 0x07 (switched_collider.h). Written for this project from what the game's code
// does.
#ifndef TRAIL_RING_H
#define TRAIL_RING_H

#include "placed_object.h"
#include "time_polynomial.h"

struct AnimRecord;

// The points a trail's ring holds (a power of two: the index wraps by masking).
#define TRAIL_RING_SIZE 0x40

// A point of the ring: the time it was added (0x00), its alpha (0x04), and the ribbon's two edges:
// firstEdge (0x10) and secondEdge (0x20), the points AddTrailPoint stores and DrawTrailRibbon draws.
struct TrailPoint { f32 time; f32 alpha; u8 reserved[8]; f32 firstEdge[4]; f32 secondEdge[4]; };

// The ring of up to 0x40 points a trail keeps: the placed object it follows (its 0x2A8 is read),
// the oldest live one at +0x08, the next free at +0x0C (ResetTrailRing empties it), and the
// curves of a new point's alpha over the trail's speed and of a point's alpha over its age.
// StartPlayer copies each curve as 16 bytes (sq): the polynomial and the 4 bytes after it, so
// each is a TimePolynomial together with the whole vector it is set as.
struct TrailRing {
    PlacedObject* target;   // 0x00: the object the trail follows (the player's cane)
    AnimRecord* batchMode;  // 0x04: the batch mode SetVertexBatchMode takes (the player's is FindAnimRecord(0x15A))
    s32 oldest;             // 0x08
    s32 next;               // 0x0C
    f32 edgeAlphaScale;     // 0x10: the alpha of a point's second edge, as a share of the first's (0.5 for the player)
    f32 edgeSpread;         // 0x14: when above 0, the two edges are pushed apart along the camera's 0xA0
    s32 edgeCount;          // 0x18: the edges in use (1 or 2)
    u8 edgeCountPadding[4]; // to the 16-aligned offsets
    Vec4 edgeOffsets[2];   // 0x20: the edges' offsets in the object's frame (the player's first is the cane tip, pushed out by boundsRadius)
    union {
        TimePolynomial speedAlpha; // 0x40: a new point's alpha over the trail's speed (AddTrailPoint)
        Vec4 speedAlphaCurve;      // 0x40: the same as StartPlayer sets it (g_caneTrailSpeedAlphaCurve)
    };
    union {
        TimePolynomial ageAlpha;   // 0x50: a point's alpha over its age (DrawTrailRibbon)
        Vec4 ageAlphaCurve;        // 0x50: the same as StartPlayer sets it (g_caneTrailAgeAlphaCurve)
    };
    TrailPoint elems[TRAIL_RING_SIZE]; // 0x60
    Vec4 lastPos;          // 0xC60: the position of the last update (AddTrailPoint)
    Mat3 lastRot;          // 0xC70: and its rotation
};
typedef char check_TrailRing[sizeof(TrailRing) == 0xCA0 ? 1 : -1];

#endif
