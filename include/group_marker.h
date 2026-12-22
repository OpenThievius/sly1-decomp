// SPDX-License-Identifier: CC0-1.0
// The draw groups of a frame's deferred requests, and the queue they wait in. Each group has a
// marker (g_drawGroupMarkers), a request of its own whose callback sets VU1 up for the group:
// SortRequestsIntoDrawGroups puts it in front of the group's requests.
#ifndef GROUP_MARKER_H
#define GROUP_MARKER_H

#include "common.h"
#include "deferred_request.h"

// The draw groups, in the order they are drawn (DeferredRequest::group). A model part goes to the
// group of its kind (ModelPart::kind); one that is fading goes to DRAW_GROUP_TRANSLUCENT (kinds 3,
// 4, 7 and 8) or DRAW_GROUP_TRANSLUCENT_ALTERNATE (kinds 5 and 9). The groups without a name here
// hold only model parts of their kind.
enum DrawGroup {
    DRAW_GROUP_TEXTURE_TARGETS = 0, // what is drawn into textures (texture render objects), before any
                                    // clear, with projection constants of its own
    DRAW_GROUP_BACKGROUND = 1,      // drawn before the depth clear and in place of the color clear:
                                    // full-screen fills of mode SCREEN_FLASH_BACKGROUND
    DRAW_GROUP_PORTRAIT = 2,        // a portrait arc's packets and the parts it shows (ARC_DRAW_GROUP)
    DRAW_GROUP_SORTED_PARTS = 4,    // model parts of kind 4, farthest first
    DRAW_GROUP_SORTED_PARTS_LATE = 8, // model parts of kind 8, farthest first, after groups 5 to 7
    DRAW_GROUP_TRANSLUCENT = 13,    // fading model parts, the trail ribbons, the burn and shock
                                    // rings; farthest first
    DRAW_GROUP_TRANSLUCENT_ALTERNATE = 14, // fading model parts the alternate program draws
    DRAW_GROUP_PARTICLES = 15,      // the particle systems' sprites
    DRAW_GROUP_OVERLAY = 16,        // over the scene and the particles: full-screen fills of mode
                                    // SCREEN_FLASH_OVERLAY
    DRAW_GROUP_UNZOOMED = 17,       // drawn at a fixed zoom, whatever the camera's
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
