// SPDX-License-Identifier: CC0-1.0
// Plays a sound that comes from nowhere in the world: those of the menus and the screen.
#ifndef SOUND_EFFECT_H
#define SOUND_EFFECT_H

#include "common.h"
#include "functions/sound_system.h"

inline void PlaySoundEffect(s32 sound)
{
    StartSoundEffect(sound, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

#endif
