// SPDX-License-Identifier: CC0-1.0
// The draws that wait for the end of the frame (SharedBuffers::render, QueueDeferredRequest).
#ifndef DEFERRED_REQUEST_H
#define DEFERRED_REQUEST_H

#include "shapes.h"
#include "faded_transform.h"

struct ShadowCaster;
struct Player;
struct MuggshotBoss;
struct MzRubyBoss;
struct ParticleSystem;
struct PortraitWindow;
struct TrailRing;

struct __attribute__((aligned(16))) DeferredRequest {
    void (*callback)(DeferredRequest* request); // draws it
    f32 depth;              // its distance ahead of the camera: a group's farthest are drawn first
    s32 group;              // a DrawGroup (draw_requests.h)
    FadedTransform transform; // where and how faded it is drawn; a particle system uses only its outerFade
    union {                 // what is drawn, by callback
        AlignedRgba color;  // of a screen fill
        ShadowCaster* shadowCaster;
        Player* player;
        MuggshotBoss* muggshot;
        MzRubyBoss* mzRuby;
        ParticleSystem* particles;
        PortraitWindow* portrait;
        TrailRing* trail;
    };
    u8 reserved[28];
};

typedef char check_DeferredRequest[sizeof(DeferredRequest) == 0x80 ? 1 : -1];

// How many wait at most; the rest are not drawn.
#define DEFERRED_REQUEST_CAPACITY 1024

#endif
