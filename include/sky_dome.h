// SPDX-License-Identifier: CC0-1.0
// Class 0x54 (descriptor g_skyDomeClass, 0x2E0 bytes), the sky: the levels place exactly one in
// each outdoor level (39 of 46) and none in the indoor or virtual ones (the Hideout, The Fire Down
// Below, Down Home Cooking, Burning Rubber, A Daring Rescue, Bentley Comes Through) or the splash
// screen, whose fixed camera looks at plain scenery. A placed object that each update moves itself
// to the camera's position (MoveObjectToCamera), keeping its own height unless its one field of its
// own, at 0x2D0, is set; its start forces its group active, so it is never culled. Written for
// this project from what the game's code does.
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef SKY_DOME_H
#define SKY_DOME_H

#include "placed_object.h"

struct SkyDome : PlacedObject {
    s32 followHeight;       // 0x2D0: nonzero takes the camera's height too (MoveObjectToCamera)
    u8 pad2D4[0x2E0 - 0x2D4];
};

typedef char check_SkyDome[sizeof(SkyDome) == 0x2E0 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void StartSkyDome(SkyDome* self);   // class 0x54's start method
void MoveObjectToCamera(SkyDome* self, f32 dt);    // class 0x54's update method

#endif
