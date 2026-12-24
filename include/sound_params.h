// SPDX-License-Identifier: CC0-1.0
// How an object's sound is played: made by InitSoundParams when the object first needs one.
#ifndef SOUND_PARAMS_H
#define SOUND_PARAMS_H

#include "common.h"
#include "sound_effect.h"
#include "value_range.h"
struct PlayingSound;    // playing_sound.h

struct SoundParams {
    s32 soundId;            // the row of g_soundEntries, or SOUND_EFFECT_NONE
    f32 farRange;           // not heard beyond it
    f32 nearRange;          // at full volume up to it
    f32 baseVolume;
    f32 pitch;              // in octaves above the sound's own
    ValueRange interval;    // the seconds between a repeating sound's plays, its low below 0 for none
    PlayingSound* sound;    // the sound while it plays
    f32 dopplerScale;       // how strongly the object's motion shifts the pitch
};

typedef char check_SoundParams[sizeof(SoundParams) == 0x24 ? 1 : -1];

// Plays an object's sound once at a place, with its ranges and volume but not its pitch; or a default sound when params is
// null.
static inline void PlaySoundParamsAt(SoundParams* params, s32 defaultSound, Vec4* position)
{
    if (params) {
        StartSoundEffect(params->soundId, NULL, NULL, position, params->farRange, params->nearRange, params->baseVolume, 0.0f,
                         0.0f, NULL, NULL);
    } else {
        PlaySoundEffectAt(defaultSound, position);
    }
}

#endif
