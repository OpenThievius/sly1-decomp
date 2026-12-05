// SPDX-License-Identifier: CC0-1.0
// US's screen in the GS's coordinates. The game lays the screen out in units, 640 across and 492.8
// down; the GS draws it into a 640 by 224 field whose top left corner is at (1728, 1936) of the
// GS's coordinate space (2048, its centre, less half the field), in 12.4 fixed point (16 to a
// pixel). PAL's screen is other (pal_screen_element.h's PalScreenToGs). binocucom.cpp and
// screen_element.cpp still hold copies of their own.
#ifndef SCREEN_TO_GS_H
#define SCREEN_TO_GS_H

#include "common.h"

#define GS_FIELD_LEFT 1728.0f
#define GS_FIELD_TOP 1936.0f
#define GS_LINES_PER_UNIT 0.45454547f       // 224 lines / 492.8 units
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
