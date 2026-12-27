// SPDX-License-Identifier: CC0-1.0
// ScreenFlash: a color over the whole screen that fades in, holds and fades out, started by a script
// (StartScreenFlash) and drawn by UpdateScreenFlash. The levels use it for the photo flash of a
// checkpoint, the flash bang of the Stun power-up, explosions and lightning.
#ifndef SCREEN_FLASH_H
#define SCREEN_FLASH_H

#include "shapes.h"
#include "base_object.h"    // BaseObject, ListLink

// ScreenFlash::mode: where the fill is drawn.
enum ScreenFlashMode {
    SCREEN_FLASH_BACKGROUND = 0,    // behind the scene, in DRAW_GROUP_BACKGROUND
    SCREEN_FLASH_OVERLAY = 1,       // over the scene, in DRAW_GROUP_OVERLAY
};

struct ScreenFlash : BaseObject {
    ListLink link;          // in World::runningScreenFlashes
    Rgba startColor;
    Rgba holdColor;
    Rgba endColor;
    f32 fadeInTime;         // from startColor to holdColor
    f32 holdTime;
    f32 fadeOutTime;        // from holdColor to endColor
    f32 startTime;
    s32 mode;               // a ScreenFlashMode
    s32 running;
};

#endif
