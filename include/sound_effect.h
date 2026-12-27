// SPDX-License-Identifier: CC0-1.0
// Playing a sound effect (StartSoundEffect): the default range, and the short forms for a sound at full volume and
// its own pitch over that range.
#ifndef SOUND_EFFECT_H
#define SOUND_EFFECT_H

#include "common.h"
#include "functions/sound_system.h"

// How far a sound is heard, and up to where at full volume, unless its place asks for something else.
#define SOUND_DEFAULT_FAR_RANGE 3000.0f
#define SOUND_DEFAULT_NEAR_RANGE 300.0f

// Plays a sound that comes from nowhere in the world, as those of the menus and the screen do.
inline void PlaySoundEffect(s32 sound)
{
    StartSoundEffect(sound, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL,
                     NULL);
}

// The same, but keeps the playing sound in *handle, unless null; it is cleared when the sound ends.
inline void PlaySoundEffectWithHandle(s32 sound, PlayingSound** handle)
{
    StartSoundEffect(sound, handle, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL,
                     NULL);
}

// Plays a sound at a place in the world.
inline void PlaySoundEffectAt(s32 sound, Vec4* position)
{
    StartSoundEffect(sound, NULL, NULL, position, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL,
                     NULL);
}

// Plays a sound that follows an object.
inline void PlaySoundEffectOn(s32 sound, PlacedObject* object)
{
    StartSoundEffect(sound, NULL, object, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL,
                     NULL);
}

#endif
