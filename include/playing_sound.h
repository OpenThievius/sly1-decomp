// SPDX-License-Identifier: CC0-1.0
#ifndef PLAYING_SOUND_H
#define PLAYING_SOUND_H

#include "common.h"
#include "value_range.h"
#include "base_object.h"
#include "placed_object.h"  // Vec4

// A sound playing in the world, taken from World::playingSoundPool and kept on World::playingSounds
// (sound_system.cpp).
struct PlayingSound {
    s32 entry;              // its row of g_soundEntries, or SOUND_EFFECT_STREAM_VOICE
    s32 serial;             // tells the sound from a later one in the same place of the pool
    s32 bank;               // the handle of the bank its voice starts from
    PlayingSound** owner;   // the caller's pointer to it, cleared when it ends
    f32 startTime;          // the game time it started at; unused
    f32 baseVolume;         // the volume before distance
    s32 voice;              // the IOP voice's handle, 0 while silent
    Vec4 position;          // where it plays when it follows no object
    PlacedObject* object;   // the object it follows
    f32 farRange;           // beyond it the sound is silenced or ended
    f32 nearRange;          // up to it the sound keeps its base volume
    s32 keepWhenFar;        // silenced instead of ended out of range
    s32 silent;             // no voice is playing
    s32 positional;         // volume and pan follow the listener
    s32 finished;           // its voice has ended
    u8 pollTick;            // frames since the last end-of-voice query, modulo SOUND_POLL_FRAMES
    f32 volume;             // the volume and pan last sent
    f32 pan;                // -1 on the left to 1 on the right
    f32 pitch;              // in octaves above the sound's own
    f32 dopplerScale;       // how strongly the object's motion shifts the sound's pitch
    s32 pitchOffset;        // the Doppler shift, in 1524ths of an octave
    ListLink link;          // on World::playingSounds
    s32 pitchBaseValid;     // pitchBase has been asked for
    s32 pitchBase;          // the sound's own pitch
    f32 nextTime;           // when an ambient sound plays next
    ValueRange interval;    // the seconds between an ambient sound's plays, its low below 0 for none
    ValueRange ambientDistance; // how far from the listener an ambient sound without an object plays
};

#endif
