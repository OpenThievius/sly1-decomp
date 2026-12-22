// SPDX-License-Identifier: CC0-1.0
// The 0x80-byte requests QueueDeferredRequest (group_marker.cpp) queues in the table of the game's
// shared buffers (SharedBuffers::render.deferredRequests, shared_buffers.h), 16-aligned;
// UpdateScreenFlash fills one.
#ifndef DEFERRED_REQUEST_H
#define DEFERRED_REQUEST_H

#include "shapes.h"
#include "scaled_transform.h"

struct TextureRenderObject; // texture_render_object.h
struct Player;              // player.h
struct MuggshotBoss;        // muggshot_boss.h
struct MzRubyBoss;          // mz_ruby_boss.h
struct ParticleSystem;      // particle_system.h
struct PortraitWindow;      // screen_element.h
struct TrailRing;           // trail_ring.h

struct __attribute__((aligned(16))) DeferredRequest {
    void (*callback)(DeferredRequest* request); // the request's draw function, called with the request (SubmitDeferredRequests):
                            // DrawPlacedObjectParts, DrawScreenFill (UpdateScreenFlash), DrawTrailRibbon, the bosses' and
                            // Sly's ring draws; DrawModelPart takes it through its own type (ModelPartRequest);
                            // a group marker's prepares its group (InitDrawGroupMarkers)
    f32 depth;              // the object's distance along the camera's view direction, set by
                            // each queuer; its group's requests are drawn farthest first
                            // (CompareRequestsByDepthDescending)
    s32 group;
    ScaledTransform block;  // the transform QueuePlacedObjectDraw builds for DrawPlacedObjectParts;
                            // a particle system's request keeps only its fade in block.outerFade
                            // (QueueParticleSystemDraw, WriteParticlePacket)
    union {                 // 0x60: what the callback works on, the one its queuer stores:
        AlignedRgba col;    //       the fill's color (UpdateScreenFlash, DrawScreenFill)
        TextureRenderObject* textureObject; // QueuePlacedObjectDraw, DrawPlacedObjectParts
        Player* player;     //       QueuePlayerEffectRingDraw: DrawPlayerShockRing, DrawPlayerBurnRing,
                            //       DrawPlayerElectricRollRing
        MuggshotBoss* muggshot; //   DrawMuggshotBoss, DrawMuggshotBossBurnRing
        MzRubyBoss* mzRuby; //       DrawMzRubyBoss, DrawMzRubyBossBurnRing
        ParticleSystem* particles; // QueueParticleSystemDraw, WriteParticlePacket
        PortraitWindow* portrait; //  QueuePortraitDraw: BeginPortraitMask, EndPortraitMask
        TrailRing* trail;   //       QueueTrailRibbonDraw, DrawTrailRibbon
    };
    u8 reserved[28];
};

typedef char check_DeferredRequest[sizeof(DeferredRequest) == 0x80 ? 1 : -1];

// The deferred request table holds this many entries; requests beyond it are dropped.
#define DEFERRED_REQUEST_CAPACITY 1024

#endif
