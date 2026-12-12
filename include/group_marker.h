// SPDX-License-Identifier: CC0-1.0
// The 18 rows of 0x80 bytes at g_groupMarkers (group_marker.cpp defines them): a function, a word
// and the rest, which BucketDeferredRequests and InitGroupMarkers fill and call.
// Written for this project from what retail's code does (globals.tsv). The label runs 0x900
// bytes to g_defaultEffectAlphaCurve.
//
// One row per group of the deferred requests: BucketDeferredRequests puts a group's row in front of its
// requests in the sorted list when the row has a handler, and SubmitDeferredRequests calls the row
// as it calls a request: a row has a request's size and its handler at the callback's place.
#ifndef GROUP_MARKER_H
#define GROUP_MARKER_H

#include "common.h"

// The draw groups, in the order SubmitDeferredRequests draws them (DeferredRequest::group): a
// model part goes to the group of its kind (ModelPart::kind), a fading one of kinds 3, 4, 7 and 8
// to 13 and of kinds 5 and 9 to 14; a color fade's full-screen fill goes to 1 (mode 0) or 16
// (mode 1). Each group's row says what is sent before it (InitGroupMarkers); groups 1, 4, 8 and
// 13 are sorted farthest first (BucketDeferredRequests). The groups named here are those other
// code names or whose row is their own.
enum DrawGroup {
    DRAW_GROUP_TEXTURE_TARGETS = 0, // texture render objects (QueuePlacedObjectDraw), drawn before any
                                    // clear, with their own projection constants
    DRAW_GROUP_BACKGROUND = 1,      // drawn before the depth clear and standing for the color clear
                                    // (PrepareBackgroundGroup): color fades' full-screen fills of mode 0
    DRAW_GROUP_PORTRAIT = 2,        // a portrait arc's packets and the parts it shows (ARC_DRAW_GROUP)
    DRAW_GROUP_TRANSLUCENT = 13,    // model parts fading out of kinds 3, 4, 7 and 8, the trail
                                    // ribbons, the burn and shock rings
    DRAW_GROUP_TRANSLUCENT_ALTERNATE = 14, // model parts fading out of kinds 5 and 9 (alternate program)
    DRAW_GROUP_PARTICLES = 15,      // the particle systems' sprites (alternate program)
    DRAW_GROUP_UNZOOMED = 17,       // the camera at a fixed zoom (PrepareUnzoomedGroup)
};

struct GroupMarker {
    union {
        void (*handler)(void);  // 0x00: InitGroupMarkers sets it per group
        s32 handlerWord;        // 0x00: BucketDeferredRequests tests it for zero
    };
    s32 f04;                // 0x04: at DeferredRequest::depth's place; nothing reads or writes it
    s32 f08;                // 0x08: at DeferredRequest::group's place; InitGroupMarkers sets it to -1
    u8 pad0C[0x80 - 0x0C];
};

typedef char check_GroupMarker[sizeof(GroupMarker) == 0x80 ? 1 : -1];

// The deferred request queue's cursor, a quadword of its own: the next free entry of
// g_deferredRequests, or null while the queue is closed.
struct DeferredRequest;
struct DeferredQueue {
    DeferredRequest* next;  // 0x00
    u8 pad04[0x10 - 0x04];
};

typedef char check_DeferredQueue[sizeof(DeferredQueue) == 0x10 ? 1 : -1];

// The globals of group_marker.cpp's .data that have no initializer, declared in their order
// (GCC writes such globals in the order they are first declared): the deferred request queue,
// a GIF tag, the markers.
extern DeferredQueue g_deferredQueue;
extern s32 g_projectionExtraConstants[4];
extern GroupMarker g_groupMarkers[18];

#endif
