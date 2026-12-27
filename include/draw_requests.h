// SPDX-License-Identifier: CC0-1.0
// The draw groups of a frame's deferred requests, and the queue they wait in. Each group has a
// marker (g_drawGroupMarkers), a request of its own whose callback sets VU1 up for the group:
// SortRequestsIntoDrawGroups puts it in front of the group's requests.
#ifndef DRAW_REQUESTS_H
#define DRAW_REQUESTS_H

#include "common.h"
#include "deferred_request.h"

// The draw groups, in the order they are drawn (DeferredRequest::group). The level data gives each model
// part its group (ModelPart::drawGroup). While a part of one of the ordinary groups fades, it is drawn in
// DRAW_GROUP_TRANSLUCENT, or an outline in DRAW_GROUP_TRANSLUCENT_ALTERNATE.
enum DrawGroup {
    DRAW_GROUP_NONE = -1,           // a group's marker, which is not sorted into any
    DRAW_GROUP_TEXTURE_TARGETS = 0, // what is drawn into textures (texture render objects), before any
                                    // clear, with projection constants of its own
    DRAW_GROUP_BACKGROUND = 1,      // drawn before the depth clear and in place of the color clear, farthest
                                    // first: the sky, and full-screen fills of mode SCREEN_FLASH_BACKGROUND
    DRAW_GROUP_PORTRAIT = 2,        // a portrait window's mask and the talking head in it
    DRAW_GROUP_PARTS = 3,           // most model parts
    DRAW_GROUP_SORTED_PARTS = 4,    // farthest first
    DRAW_GROUP_OUTLINES = 5,        // the parts that are the outlines of those above
    DRAW_GROUP_VOLUMES = 6,         // light beams and shadow volumes, over all of the above
    DRAW_GROUP_PARTS_LATE = 7,      // parts the volumes leave alone, and their outlines
    DRAW_GROUP_SORTED_PARTS_LATE = 8, // farthest first
    DRAW_GROUP_OUTLINES_LATE = 9,
    DRAW_GROUP_DEST_ALPHA_MASKS = 10, // a level's water or floor surface, written to the frame's alpha alone
    DRAW_GROUP_BELOW_SURFACE_PARTS = 11, // the scenery below that surface
    DRAW_GROUP_DEST_ALPHA_SURFACES = 12, // the surface, mixed with the scenery by the frame's alpha
    DRAW_GROUP_TRANSLUCENT = 13,    // see-through parts and fading ones, the trail ribbons, the burn and
                                    // shock rings; farthest first
    DRAW_GROUP_TRANSLUCENT_ALTERNATE = 14, // fading model parts the particle and outline program draws
    DRAW_GROUP_PARTICLES = 15,      // the particle systems' sprites
    DRAW_GROUP_OVERLAY = 16,        // over the scene and the particles: the Binocucom's markers, and full-screen
                                    // fills of mode SCREEN_FLASH_OVERLAY
    DRAW_GROUP_UNZOOMED = 17,       // drawn at a fixed field of view, whatever the camera's: the warp pages
};

#define DRAW_GROUP_COUNT 18

// The deferred request queue's cursor, a quadword of its own: the next free entry of
// g_sharedBuffers.render.deferredRequests, or null while the queue is closed.
struct DeferredQueue {
    DeferredRequest* next;
    u8 reserved[12];
};

typedef char check_DeferredQueue[sizeof(DeferredQueue) == 0x10 ? 1 : -1];

#endif
