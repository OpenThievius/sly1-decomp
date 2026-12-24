// SPDX-License-Identifier: CC0-1.0
// The reticle the turret van and Sly's jetpack aim with (AimReticle: aim_reticle.cpp).
#ifndef AIM_RETICLE_H
#define AIM_RETICLE_H

#include "placed_object.h"
#include "screen_element.h"
#include "level_data_ids.h"
#include "unaligned_word.h"
#include "functions/material.h"

struct AimSpot;  // aim_spot.h
struct Material; // material.h

// The aim reticle (g_aimReticle): the spinning sprite the turret van and Sly's jetpack aim with.
struct AimReticle : ScreenElement {
    Vec4 aimRate;               // the stick's x and y, eased; aim moves g_turretVanAimRateScale times as fast
    Vec4 aim;                   // the point aimed at: x and y on the screen, -1 to 1, and its depth
    AimSpot* target;            // the spot under the reticle, or null (SteerTurretVanReticle)
    Material* icon;             // the sprite (RETICLE_ICON)
    f32 alphaScale;             // 0 to 1, eased as the menus and fades come and go (DrawAimReticle)
};

// Gives the reticle its icon, and has it fade in from nothing.
inline void ResetAimReticle(AimReticle* reticle)
{
    STORE_FLOAT(&reticle->alphaScale, 0.0f);
    reticle->icon = FindMaterial(RETICLE_ICON);
}

#endif
