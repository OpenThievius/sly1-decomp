// SPDX-License-Identifier: CC0-1.0
// SkyDome: the sky, in most levels. Each update moves it to where the camera is, but at its own height unless
// followHeight is set (UpdateSkyDome), and its start keeps its group active, so that it is never frozen.
#ifndef SKY_DOME_H
#define SKY_DOME_H

#include "placed_object.h"

struct SkyDome : PlacedObject {
    s32 followHeight;       // set, it takes the camera's height too, not only its place
    u8 reserved[12];
};

typedef char check_SkyDome[sizeof(SkyDome) == 0x2E0 ? 1 : -1];

#endif
