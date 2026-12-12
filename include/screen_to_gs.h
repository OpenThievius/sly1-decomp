// SPDX-License-Identifier: CC0-1.0
// The screen in the GS's coordinates. The game lays the screen out in units, 640 across and 492.8
// down in US (468.6 in PAL); the GS draws it into a 640 by 224 field (PAL's 256 lines) whose top
// left corner is at (1728, 1936) of the GS's coordinate space (1920 in PAL: 2048, its center, less
// half the field), in 12.4 fixed point (16 to a pixel).
#ifndef SCREEN_TO_GS_H
#define SCREEN_TO_GS_H

#include "common.h"

// The screen in layout units.
#define SCREEN_WIDTH 640.0f
#ifdef VERSION_EU
#define SCREEN_HEIGHT 468.610168f
#else
#define SCREEN_HEIGHT 492.800018f
#endif
#define SCREEN_CENTER_X 320.0f
#ifdef VERSION_EU
#define SCREEN_CENTER_Y 234.305084f
#else
#define SCREEN_CENTER_Y 246.400009f
#endif

// From layout units to the -1..1 of the projection: 640 units across, 492.8 down (PAL's 468.6).
#define SCREEN_TO_PROJECTION_X 0.003125f        // 2 / 640
#ifdef VERSION_EU
#define SCREEN_TO_PROJECTION_Y 0.00426794f      // 2 / 468.6
#else
#define SCREEN_TO_PROJECTION_Y 0.00405844161f   // 2 / 492.8
#endif

// The GS's field in pixels: US's 224 lines, PAL's 256.
#define GS_FIELD_WIDTH 640
#ifdef VERSION_EU
#define GS_FIELD_HEIGHT 256
#else
#define GS_FIELD_HEIGHT 224
#endif

// The depth drawn in front of everything (the screen's sprites and lines, the Binocucom's lens
// mask, the portrait arcs).
#define GS_DEPTH_NEAREST 0x0FFFFFF0

#define GS_FIELD_LEFT 1728.0f
#ifdef VERSION_EU
#define GS_FIELD_TOP 1920.0f
#define GS_LINES_PER_UNIT 0.5462963f        // 256 lines / 468.6 units
#else
#define GS_FIELD_TOP 1936.0f
#define GS_LINES_PER_UNIT 0.45454547f       // 224 lines / 492.8 units
#endif
#define GS_SUBPIXELS 16.0f

// A point of the screen in the GS's fixed-point coordinates (a constant point folds to its integer).
struct ScreenToGs {
    static s32 X(f32 x)
    {
        return (s32)((x + GS_FIELD_LEFT) * GS_SUBPIXELS);
    }

    static s32 Y(f32 y)
    {
        return (s32)((y * GS_LINES_PER_UNIT + GS_FIELD_TOP) * GS_SUBPIXELS);
    }
};

#endif
