// SPDX-License-Identifier: CC0-1.0
// A sound effect started with no source object or position, at the default distances (3000 and
// 300) and full volume, and no handle kept: the menus' and screen elements' sounds.
#ifndef SOUND_EFFECT_H
#define SOUND_EFFECT_H

#include "common.h"
#include "functions/sound_system.h"

inline void PlaySoundEffect(s32 sound)
{
    StartSoundEffect(sound, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

#endif
