// SPDX-License-Identifier: CC0-1.0
// The trail an object leaves behind it: a ribbon between two edges that fades with age
// (trail_ribbon.cpp). The swoosh of the player's cane is one (Player::trail).
#ifndef TRAIL_RING_H
#define TRAIL_RING_H

#include "placed_object.h"
#include "quadratic_curve.h"

struct Material;

// The points a trail's ring holds (a power of two: the index wraps by masking).
#define TRAIL_RING_SIZE 64

struct TrailPoint {
    f32 time;               // the clock when it was added
    f32 alpha;
    Vec4 outerEdge;
    Vec4 innerEdge;
};

// Each alpha curve shares its storage with a whole vector, which it is set as.
struct TrailRing {
    PlacedObject* target;   // the object that leaves the trail (the cane)
    Material* material;     // what the ribbon is drawn with; no trail without one
    s32 oldest;             // the oldest point
    s32 next;               // the next free one; the trail is empty when they are equal
    f32 edgeAlphaScale;     // the inner edge's alpha, as a share of the outer's
    f32 edgeSpread;         // when above 0, pushes the edges apart along the camera's up
    s32 edgeCount;          // 2, or 1 for a ribbon made of edgeSpread alone
    Vec4 edgeOffsets[2];    // the outer and inner edge in the target's frame (just past the cane's tip, and its origin)
    union {
        QuadraticCurve speedAlpha;  // a new point's alpha over the trail's speed
        Vec4 speedAlphaCurve;
    };
    union {
        QuadraticCurve ageAlpha;    // a point's fade over its age
        Vec4 ageAlphaCurve;
    };
    TrailPoint points[TRAIL_RING_SIZE];
    Vec4 lastPos;           // the target's position at the last AddTrailPoint
    Mat3 lastRot;           // and its rotation
};
typedef char check_TrailRing[sizeof(TrailRing) == 0xCA0 ? 1 : -1];

#endif
