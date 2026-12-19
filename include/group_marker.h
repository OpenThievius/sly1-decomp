// SPDX-License-Identifier: CC0-1.0
// The 18 group markers at g_groupMarkers (group_marker.cpp defines them), one per draw group: each
// is a DeferredRequest whose callback prepares its group (InitGroupMarkers). BucketDeferredRequests
// puts a group's marker in front of the group's requests in the sorted list when the marker has a
// callback, and SubmitDeferredRequests calls it as it calls a request.
#ifndef GROUP_MARKER_H
#define GROUP_MARKER_H

#include "common.h"
#include "deferred_request.h"

// The draw groups, in the order SubmitDeferredRequests draws them (DeferredRequest::group): a
// model part goes to the group of its kind (ModelPart::kind), a fading one of kinds 3, 4, 7 and 8
// to 13 and of kinds 5 and 9 to 14; a screen flash's full-screen fill goes to DRAW_GROUP_BACKGROUND
// or DRAW_GROUP_OVERLAY by its mode (ScreenFlashMode). Each group's row says what is sent before it (InitGroupMarkers); groups 1, 4, 8 and
// 13 are sorted farthest first (BucketDeferredRequests). The groups named here are those other
// code names or whose row is their own.
enum DrawGroup {
    DRAW_GROUP_TEXTURE_TARGETS = 0, // texture render objects (QueuePlacedObjectDraw), drawn before any
                                    // clear, with their own projection constants
    DRAW_GROUP_BACKGROUND = 1,      // drawn before the depth clear and standing for the color clear
                                    // (PrepareBackgroundGroup): screen flashes' full-screen fills of mode SCREEN_FLASH_BACKGROUND
    DRAW_GROUP_PORTRAIT = 2,        // a portrait arc's packets and the parts it shows (ARC_DRAW_GROUP)
    DRAW_GROUP_SORTED_PARTS = 4,    // model parts of kind 4, drawn farthest first (BucketDeferredRequests)
    DRAW_GROUP_SORTED_PARTS_LATE = 8, // model parts of kind 8, drawn farthest first after groups 5 to 7
    DRAW_GROUP_TRANSLUCENT = 13,    // model parts fading out of kinds 3, 4, 7 and 8, the trail
                                    // ribbons, the burn and shock rings
    DRAW_GROUP_TRANSLUCENT_ALTERNATE = 14, // model parts fading out of kinds 5 and 9 (alternate program)
    DRAW_GROUP_PARTICLES = 15,      // the particle systems' sprites (alternate program)
    DRAW_GROUP_OVERLAY = 16,        // drawn over the scene, after the particles: screen flashes'
                                    // full-screen fills of mode SCREEN_FLASH_OVERLAY
    DRAW_GROUP_UNZOOMED = 17,       // the camera at a fixed zoom (PrepareUnzoomedGroup)
};

// The deferred request queue's cursor, a quadword of its own: the next free entry of
// g_sharedBuffers.render.deferredRequests, or null while the queue is closed.
struct DeferredQueue {
    DeferredRequest* next;
    u8 reserved[12];  // the rest of its quadword
};

typedef char check_DeferredQueue[sizeof(DeferredQueue) == 0x10 ? 1 : -1];

#endif
