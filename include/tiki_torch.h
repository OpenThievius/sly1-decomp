// SPDX-License-Identifier: CC0-1.0
// TikiTorch (descriptor g_tikiTorchClass, 0x560 bytes), one of the 25 tiki torches of Piranha Lake,
// which the swamp skiff's flamethrower lights (ControlSwampSkiff).
#ifndef TIKI_TORCH_H
#define TIKI_TORCH_H

#include "collider.h"

struct PointObject;     // point_object.h
struct EffectSource;    // transform_object.h

struct TikiTorch : Collider {
    s32 lit;
    PointObject* aimPoint;  // link 0x3E5; what the flamethrower aims at
    BaseObject* flame;      // link 0x3E4; its fire, in the level once it is lit
    EffectSource* flameEnd; // link 0x3E6; where flames aimed at it end
};

typedef char check_TikiTorch[sizeof(TikiTorch) == 0x560 ? 1 : -1];

#endif
