// SPDX-License-Identifier: CC0-1.0
// The 18 rows of 0x80 bytes at g_groupMarkers (group_marker.cpp defines them): a function, a word
// and the rest, which BucketDeferredRequests and InitGroupMarkers fill and call.
// Written for this project from what retail's code does (globals.tsv). The label runs 0x900
// bytes to D_0026B530.
//
// One row per group of the deferred requests: BucketDeferredRequests puts a group's row in front of its
// requests in the sorted list when the row has a handler.
#ifndef GROUP_MARKER_H
#define GROUP_MARKER_H

#include "common.h"

struct GroupMarker {
    union {
        void (*handler)(void);  // 0x00: InitGroupMarkers sets it per group
        s32 handlerWord;        // 0x00: BucketDeferredRequests tests it for zero
    };
    s32 f04;                // 0x04: BucketDeferredRequests
    s32 f08;                // 0x08: BucketDeferredRequests, InitGroupMarkers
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
