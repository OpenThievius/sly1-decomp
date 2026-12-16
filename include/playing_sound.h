// SPDX-License-Identifier: CC0-1.0
// A sound playing in the world (PlayingSound), as the sound system, the colliders and the
// surface-contact effects share it.
#ifndef PLAYING_SOUND_H
#define PLAYING_SOUND_H

#include "common.h"
#include "shapes.h"
#include "base_object.h"

// A sound playing in the world: a 0x90-byte record of World::soundRecordPool, kept on
// World::soundRecords. AllocateSoundRecord takes one, InitSoundRecord fills it, StartSoundRecordVoice starts its
// voice, UpdateSoundEmitters updates each one every frame and FreeSoundRecord gives it back.
struct PlayingSound {
    s32 entry;              // its row of g_soundEntries, -2 for the stream voice
    s32 serial;             // g_nextSoundRecordId when filled, checked by MarkSoundRecordFinished
    s32 bank;               // the bank handle its voice starts from (StartSoundRecordVoice)
    PlayingSound** owner;   // the caller's pointer to it, cleared when it ends
    f32 startTime;          // g_gameTime when its voice started; never read
    f32 baseVolume;         // the volume before distance; SetSoundRecordVolume rescales by it
    s32 voice;              // the IOP voice handle, 0 while silent
    u8 voicePadding[4]; // to the 16-aligned position
    Quad16 position;        // where it plays when it follows no object
    PlacedObject* object;     // the object it follows (its PlacedObject::worldPos)
    f32 farRange;           // beyond it the sound is silenced or ended (UpdateSoundEmitters)
    f32 nearRange;
    s32 keepWhenFar;        // silenced instead of ended out of range
    s32 silent;             // no voice is playing
    s32 positional;         // volume and pan follow the listener
    s32 finished;           // its voice has ended (MarkSoundRecordFinished sets it)
    u8 pollTick;            // frames to the next end-of-voice query, modulo 4
    f32 volume;
    f32 pan;
    f32 pitch;              // in octaves, 1524 units each (SetSoundRecordPitch)
    f32 dopplerScale;       // how strongly the object's motion shifts the sound's pitch
    s32 pitchOffset;        // added to the pitch (SetSoundRecordPitch)
    U64P link;              // kept when InitSoundRecord clears the record
    s32 pitchBaseValid;
    s32 pitchBase;          // the entry's pitch from GetSoundPitchBase, cached
    f32 nextTime;           // when an ambient repeat plays next
    union { U64P bytes; f32 value; struct { f32 low; f32 high; } range; } interval; // the ambient repeat interval, < 0 for none
    union { U64P bytes; f32 value; struct { f32 low; f32 high; } range; } ambientDistance; // the low and high distance from the listener
                            // a repeat without an object is placed at (ScheduleAmbientSoundRecord)
    u8 reserved[8];
    s32 Clamp(s32 v, s32 lo, s32 hi)
    {
        if (v < lo) {
            return lo;
        }
        if (hi < v) {
            return hi;
        }
        return v;
    }
};

#endif
