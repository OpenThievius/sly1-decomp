// SPDX-License-Identifier: CC0-1.0
// The screen in the GS's coordinates. The game lays the screen out in units, 640 across and 492.8
// down in US (468.6 in PAL); the GS draws it into a 640 by 224 field (PAL's 256 lines) whose top
// left corner is at (1728, 1936) of the GS's coordinate space (1920 in PAL: 2048, its center, less
// half the field), in 12.4 fixed point (16 to a pixel). AddScreenVertex draws at a point of it.
#ifndef SCREEN_TO_GS_H
#define SCREEN_TO_GS_H

#include "common.h"
#include "functions/gif_writer.h"

// The screen in layout units.
#define SCREEN_WIDTH 640.0f
#ifdef VERSION_EU
#define SCREEN_HEIGHT 468.61017f
#else
#define SCREEN_HEIGHT 492.80002f
#endif
#define SCREEN_CENTER_X 320.0f
#ifdef VERSION_EU
#define SCREEN_CENTER_Y 234.30508f
#else
#define SCREEN_CENTER_Y 246.40001f
#endif

// The height of a screen line in layout units: 448 lines down US's 492.8, 512 down PAL's 468.6.
#ifdef VERSION_EU
#define SCREEN_LINE_HEIGHT 0.91525424f
#define SCREEN_LINES_PER_UNIT 1.0925926f    // 1 / SCREEN_LINE_HEIGHT
#else
#define SCREEN_LINE_HEIGHT 1.1f
#define SCREEN_LINES_PER_UNIT 0.9090909f    // 1 / SCREEN_LINE_HEIGHT
#endif

// From layout units to the -1..1 of the projection: 640 units across, 492.8 down (PAL's 468.6).
#define SCREEN_TO_PROJECTION_X 0.003125f        // 2 / 640
#ifdef VERSION_EU
#define SCREEN_TO_PROJECTION_Y 0.00426794f      // 2 / 468.6
#else
#define SCREEN_TO_PROJECTION_Y 0.0040584416f   // 2 / 492.8
#endif

// The place on the screen, in layout units, of a projected point (-1 to 1, y up).
static inline f32 ProjectionToScreenX(f32 x) { return x * SCREEN_CENTER_X + SCREEN_CENTER_X; }
static inline f32 ProjectionToScreenY(f32 y) { return y * -SCREEN_CENTER_Y + SCREEN_CENTER_Y; }
// The projected point at a place on the screen.
static inline f32 ScreenToProjectionX(f32 x) { return x * SCREEN_TO_PROJECTION_X - 1.0f; }
static inline f32 ScreenToProjectionY(f32 y) { return 1.0f - y * SCREEN_TO_PROJECTION_Y; }

// The GS's field in pixels: US's 224 lines, PAL's 256.
#define GS_FIELD_WIDTH 640
#ifdef VERSION_EU
#define GS_FIELD_HEIGHT 256
#else
#define GS_FIELD_HEIGHT 224
#endif

// The scissor rectangle of the whole screen (GS_SCISSOR, gs_registers.h).
#define GS_SCISSOR_FULL_SCREEN GS_SCISSOR(0, GS_FIELD_WIDTH - 1, 0, GS_FIELD_HEIGHT - 1)

// The depth drawn in front of everything (the screen's sprites and lines, the Binocucom's lens
// mask, the portrait windows).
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

// A point of the screen in the GS's fixed-point coordinates.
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

// Adds a vertex at a point of the screen, in layout units, to the primitive being drawn. A larger depth is nearer
// (GS_DEPTH_NEAREST); 0 is the farthest.
static inline void AddScreenVertex(GifWriter* gs, f32 x, f32 y, u32 depth = 0)
{
    AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), depth, 0);
}

// The same, but drawing nothing: a strip's first two, or a sprite's first.
static inline void AddScreenVertexNoDraw(GifWriter* gs, f32 x, f32 y, u32 depth = 0)
{
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), depth, 0);
}

#endif
