// SPDX-License-Identifier: CC0-1.0
// Playing a sound effect (StartSoundEffect): the default range, and the short form for a sound that comes from
// nowhere in the world, those of the menus and the screen.
#ifndef SOUND_EFFECT_H
#define SOUND_EFFECT_H

#include "common.h"
#include "functions/sound_system.h"

// How far a sound is heard, and up to where at full volume, unless its place asks for something else.
#define SOUND_DEFAULT_FAR_RANGE 3000.0f
#define SOUND_DEFAULT_NEAR_RANGE 300.0f

inline void PlaySoundEffect(s32 sound)
{
    StartSoundEffect(sound, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL,
                     NULL);
}

#endif
