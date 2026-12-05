// SPDX-License-Identifier: CC0-1.0
// The file from 0x1BE1E8 to 0x1C1190 (its .rodata from 0x24D2A8, its .data from 0x274720): the
// sound system (the staged sound banks and stream voices, the sound levels, the sound records and
// their listener, attenuation and Doppler, the volume channels, the world's sound entries and the
// cached voice parameters, whose statics g_stagedBankState to g_soundLevelBelowZero only these functions
// read, apart from g_previousSoundLevel), then class 0x66 (an object linked by id) and class 0x81
// (a listed point object). Neither edge is proved by retail; both cuts follow the change of role,
// and retail's .rodata constrains them. This file's .rodata cannot hold a jump table: it starts at
// 0x24D2A8, off 16, where a file with one would be aligned to 16 (a build that put the script
// functions' jump tables here came out short), so the jump tables from 0x24D3C0 on begin another
// file and the cut after this file lies between InitListedPointObject (0x1C10A8, whose FLT_MAX at
// 0x24D3B4 is the last of this .rodata) and 0x1C15D8 (the first jump table's function); it is at
// 0x1C1190, where the script entries begin. The cut from collider.cpp at 0x1BE1E8 is the change
// from the collider to sound (collider.cpp says what range retail's data allows). The sound
// system alone cannot be a file: a cut at 0x1C0F30 would begin the next file's .rodata with that
// FLT_MAX, off 16, so classes 0x66 and 0x81 stay here unless they were a file of their own. Its
// name is ours, after the sound system, which holds most of its code.
#include "common.h"
#include "game_clock.h"
#include "sound_record.h"
#include "script_value.h"
#include "cursor_animator.h"
#include "switched_collider.h"
#include "list_iter.h"
#include "collider.h"
#include "state_graph.h"
#include "camera_positioned_object.h"
#include "world.h"
#include "attachment.h"
#include "state_walker.h"
#include "globals.h"
#include "buffered_stream.h"
#include "object_event.h"
#include "key_record.h"
#include "key_id.h"
#include "base_object.h"
#include "fpu.h"
#include "asm_func.h"
#include "point_object.h"
#include "id_linked_object.h"
#include "game_progress.h"
#include "shapes.h"
#include "property_descriptor.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "attached_set.h"
#include "active_set_solver.h"
#include "sound_level.h"
#include "object_finder.h"
#include "list_walk.h"
#include "playing_sound.h"
#include "point2.h"
#include "functions/base_object.h"
#include "functions/camera_controller.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/pooled_object.h"
#define VA_ARG_WORD(ap, T) (*(T*)((ap += 8) - 8))

extern "C" f32 Cosine(f32 x);
extern "C" f32 Sine(f32 x);
void ReleaseSoundLevel(SoundLevelEntry* self);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
#include "random_range_low.h"
extern s32 g_streamVoiceLocked;
void StopStreamVoice(void);
extern s32 g_stagedBankVoice;
void RequestStagedBank(KeyRecord* self);
extern "C" void SyncDataCache(s32 a);
extern u8 g_soundBankHandles[];
extern "C" void* FillMemory(void* p, s32 value, s32 size);
s32 EnsureSoundBankLoaded(s32 a);
void ResetVolumeChannelFactors(void);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void FreeSoundRecord(PlayingSound* self);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void ApplySoundRecordVolumePan(PlayingSound* self);
void SetVolumeChannelFactor(s32 row, s32 column, f32 value);
extern s32 g_soundLevelBelowZero;
extern s32 g_currentSoundLevel;
void RemoveSoundLevelEntry(void* self);
void RecomputeSoundLevel(SoundLevelEntry* entry);
typedef signed int s32;
typedef unsigned char u8;
extern s32 g_stagedBankState;
extern s32 g_stagedBankHandle;
void RemoveSoundLevelEntry(void* self);
void RecomputeSoundLevel(SoundLevelEntry* self);
extern s32 g_streamVoice;
// How far the listener is from a position (MeasureCameraWeightedDistance or MeasureListenerDistance, as ChooseSoundListenerFunction chooses).
typedef f32 (*ListenerDistanceFn)(void* listener, void* position);
f32 MeasureListenerDistance(void* listener, void* position);
f32 MeasureCameraWeightedDistance(Vec4* listener, Vec4* position);
extern s32 g_streamVoicePending;
s32 HasStreamVoice(void);
void ClearStreamVoicePending(s32 reply, s64 callbackArg);
typedef void (*IopCallbackFn)(s32 reply, s64 callbackArg);
void RequestStreamCallback(s32 stream, IopCallbackFn callback, u64 callbackArg);
f32 ComputeSoundListenerFactor(void* self);
void ComputeSoundVolumeAndPan(f32 distance, void* pos, f32* volume, f32* pan, f32 baseVolume, f32 farRange, f32 nearRange);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void ClearSoundRecordHandle(PlayingSound** slot);
void StopStagedBankVoice(void);
void UnloadStagedBank(void);
void StoreStagedBankHandle(s32 h, s64 callbackArg);
void StartSoundBankLoad(s32 location, s32 word1, IopCallbackFn callback, s64 callbackArg);
void* AllocateSoundLevelEntry(void);
// A row of g_soundEntries (global_tables.cpp defines it): the bank a sound is in, -1 for none, and
// its index in that bank.
#include "sound_entry.h"
extern SoundEntry g_soundEntries[];
extern u8 g_soundBankLoaded[];
extern u8 g_soundEntryLoops[];
s32 EnsureSoundEntryBankLoaded(s32 idx);

void ComputeSoundRecordDoppler(PlayingSound* self);
void SetSoundRecordPitch(PlayingSound* self, f32 x);

extern const KeyRecord g_soundBankKeys[7];
extern "C" s32 WaitDiscReady(s32 mode);
s32 IsSoundEntryLooping(s32 id);
void InitSoundRecord(PlayingSound* self, PlayingSound** owner, s32 keepWhenFar, BaseObject* object, Quad16* position, f32 farRange, f32 nearRange, f32 baseVolume, f32 pitch, f32 dopplerScale, U64P* interval, U64P* ambientDistance);
void ScheduleAmbientSoundRecord(PlayingSound* self);
void StartSoundRecordVoice(PlayingSound* self, s32 id);
// The list walk of list_iter.h over a ObjectList: push the frame, take each element, pop the frame.
void ComputeSoundAttenuation(void* position, f32* volume, s32* pan, f32 baseVolume, f32 farRange, f32 nearRange);
// The list walk of World::soundRecords, element by element.
struct PlayingSoundFrame : ListFrame {
    PlayingSound* Next() { PlayingSound* n = *(PlayingSound**)link; link = (u8*)n + offset; return n; }
};
s32 IsSoundEmitterUpdateDisabled(void);
void* GetSoundListenerPosition(void);
void RequestVoiceCallback(s32 voice, IopCallbackFn callback, u64 callbackArg);
void MarkSoundRecordIfIdMatches(s32 reply, s64 key);
void ComputeSoundVolumeAndPan(f32 distance, void* pos, f32* volume, f32* pan, f32 baseVolume, f32 farRange, f32 nearRange);
void StopSoundRecord(PlayingSound* self, s32 n);
extern U64P g_defaultSoundRepeat;
extern U64P g_defaultSoundRange;
extern s32 g_cachedVoiceParams[];
void SetCachedVoiceParam(s32 index, s32 value);
extern s32 g_iopChannel2Values[6];
extern f32 g_volumeChannelFactors[11][4];
void ApplyVolumeChannelFactors(s32 column);
extern u8 g_worldSoundHandle[4];
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void StopWorldSoundRecords(s32 item);
void ClearSoundLevels(void);
void ClearCachedVoiceParams(void);

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern f32 g_defaultVolumeChannelFactors[11][4];
extern s32 g_iopChannel2Values[];
extern "C" void* FillMemory(void* p, s32 value, s32 size);
s32 StepBiasedRandomWalk(void);
// StepBiasedRandomWalk's random walk: six steps for each of seven rows, and the row for each position
// from -12 to 12, copied to the stack.
struct RandomWalkSteps { s32 v[42]; };
struct RandomWalkRows { s32 v[25]; };
extern const RandomWalkSteps g_randomWalkSteps;
extern const RandomWalkRows g_randomWalkRows;
extern s32 g_randomWalkPosition;
void StopSoundRecord(PlayingSound* self, s32 n);
void SetIopVolumeChannel8(f32 x);
void SetVolumeChannelFactor(s32 row, s32 column, f32 value);
void SilenceVolumeChannel3(s32 flag);
void ApplySoundOptionFlag(s32 value);
void StopAllSoundsAndWait(void);
void StopWorldSoundRecords(s32 item);
void PushIopChannel2Setting(World* self, s32 index, s32 value);
void PopIopChannel2Setting(World* self);
void SetIopChannel2Setting(World* self, s32 index, s32 value);
void AddWorldSoundEntry(World* self, s32 key);
void SetLastWorldSoundEntryFromPoint(World* self, Point2* p);
void SetLastWorldSoundEntryValues(World* self, U64P* item);
void StartWorldSoundEntries(World* self);
void SetCachedVoiceParam(s32 index, s32 value);
s32 GetCachedVoiceParam(s32 index);
void RefreshCachedVoiceParam(s32 i, s32 ignored);
s32 StepBiasedRandomWalk();
void PlaySoundWithWanderingPitch(void);
extern const s32 g_soundEntryForcedLoops[772];
s32 g_stagedBankState = 0;
s32 g_stagedBankRecord = 0;
s32 g_stagedBankVoice = 0;
s32 g_streamVoice = 0;
s32 g_streamVoicePending = 0;
s32 g_currentSoundLevel = 0;
s32 g_previousSoundLevel = 0;
s32 g_stagedBankHandle = 0;
s32 g_loadedSoundBank = -1;
s32 g_streamVoiceLocked = 0;
s32 g_soundEmitterUpdateDisabled = 0;
s32 g_nextSoundRecordId = 0;
f32 g_lastSilentSoundTime = -2.0f;
s32 g_soundLevelStepCountdown = 3;
f32 g_defaultVolumeChannelFactors[11][4] = { 1.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
s32 g_iopChannel2Values[6] = { 0, 2, 3, 4, 9, 1 };
U64P g_defaultSoundRepeat = { 0x40C0000040800000ULL };
U64P g_defaultSoundRange = { 0x45FA0000453B8000ULL };
s32 g_randomWalkPosition = 0;
f32 g_volumeChannelFactors[11][4] = { 0 };
u8 g_worldSoundHandle[4] = { 0 };
s32 g_soundLevelBelowZero = 0;

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// Stops the staged bank's voice, unloads the bank, waits for the IOP commands to drain and
// resets the staged state.
void UnloadStagedBank(void)
{
    if (g_stagedBankHandle != 0) {
        if (g_stagedBankVoice != 0) {
            StopSoundVoice(g_stagedBankVoice);
        }
        UnloadSoundBank(g_stagedBankHandle);
        while (PollIopCommands() != 0) {
        }
        g_stagedBankHandle = 0;
    }
    g_stagedBankState = 0;
    g_stagedBankVoice = 0;
}

// Makes sound bank n the loaded one and gives its handle: bank 0 stays loaded; for another bank the
// staged bank and the previous one are unloaded first, then the bank is read from its disc location
// (named by its key record), and the first time that works the availability of every sound entry of
// the bank is recorded.
s32 EnsureSoundBankLoaded(s32 n)
{
    KeyId l;
    s32 h;
    if (n == g_loadedSoundBank) {
        return ((s32*)&g_soundBankHandles)[n];
    }
    if (n == 0) {
        h = ((s32*)&g_soundBankHandles)[0];
        if (h != 0) {
            return h;
        }
    } else {
        UnloadStagedBank();
        if (g_loadedSoundBank >= 0 && (h = ((s32*)&g_soundBankHandles)[g_loadedSoundBank]) != 0) {
            UnloadSoundBank(h);
            while (PollIopCommands() != 0) {
            }
            ((s32*)&g_soundBankHandles)[g_loadedSoundBank] = 0;
            NotifyIopBanksChanged();
        }
        g_loadedSoundBank = n;
    }
    ClearKeyId(&l);
    const KeyRecord* e = &g_soundBankKeys[n];
    s32 ok;
    if (e == 0) {
        ok = 0;
    } else {
        l.second = e->wordB ^ e->maskB;
        l.first = e->wordA ^ e->maskA;
        ok = l.second != 0;
    }
    if (ok) {
        while (WaitDiscReady(0) != 2) {
        }
        SyncDiscRead(0);
        s32 r = LoadSoundBankAtLocation(l.first, 0);
        ((s32*)&g_soundBankHandles)[n] = r;
        if (r != 0) {
            NotifyIopBanksChanged();
            if (((s32*)&g_soundBankLoaded)[n] == 0) {
                ((s32*)&g_soundBankLoaded)[n] = 1;
                for (s32 i = 0; i < 0x303; i++) {
                    if (g_soundEntries[i].bank == n) {
                        ((s32*)&g_soundEntryLoops)[i] = TestSoundLoops(((s32*)&g_soundBankHandles)[n], g_soundEntries[i].index) != 0 || g_soundEntryForcedLoops[i] != 0;
                    }
                }
            }
        }
    }
    return ((s32*)&g_soundBankHandles)[n];
}

// Loads the bank that sound entry idx belongs to (if needed).
s32 EnsureSoundEntryBankLoaded(s32 idx)
{
    return EnsureSoundBankLoaded(g_soundEntries[idx].bank);
}

// Allocates a sound record's parameter block (0x24 bytes) with the defaults: no sound, far range
// 3000, near range 300, volume 1.
void InitSoundParams(SoundRecord** self)
{
    *self = (SoundRecord*)AllocateZeroedFrontMemory(0x24);
    (*self)->soundId = -1;
    (*self)->outerRange = 3000.0f;
    (*self)->innerRange = 300.0f;
    (*self)->baseVolume = 1.0f;
    (*self)->pitch = 0;
    (*self)->soundWord = 0;
    (*self)->intervalMin = -1.0f;
    (*self)->startParam = 0;
}

// Whether the sound entry idx loops (goes on until stopped), loading its bank first if it is not loaded.
// StartSoundEffect passes the answer to InitSoundRecord as keepWhenFar.
s32 IsSoundEntryLooping(s32 idx)
{
    const SoundEntry* p = g_soundEntries + idx;

    if (((s32*)g_soundBankLoaded)[p->bank] == 0) {
        EnsureSoundEntryBankLoaded(idx);
    }
    return ((s32*)g_soundEntryLoops)[idx];
}

// IOP reply callback: the stream voice's pending request is done.
void ClearStreamVoicePending(s32 reply, s64 callbackArg)
{
    g_streamVoicePending = 0;
}

s32 IsStreamVoiceLocked(void) { return g_streamVoiceLocked; }

// Starts the streamed voice of a key record and locks it: stops any current stream voice, starts
// the stream, remembers it as g_streamVoice with its lock set and lowers channel 8's volume factors
// to one half. Does nothing when the voice is already locked or the key is empty.
void StartLockedStreamVoice(KeyRecord* self)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    if (self == 0) {
        return;
    }
    KeyId l;
    KeyId* p;
    if (HasStreamVoice() != 0) {
        StopStreamVoice();
    }
    p = &l;
    ClearKeyId(p);
    s32 b = self->wordB ^ self->maskB;
    p->second = b;
    p->first = self->wordA ^ self->maskA;
    if (b == 0) {
        return;
    }
    s32 h = StartStreamedVoice(p->first, 0, 0, 0, 0x400, 0, 2, 0, 0);
    if (h == 0) {
        return;
    }
    g_streamVoice = h;
    g_streamVoiceLocked = 1;
    g_streamVoicePending = 0;
    SetVolumeChannelFactor(8, 1, 0.5f);
    SetVolumeChannelFactor(8, 0, 0.5f);
    SetVolumeChannelFactor(8, 3, 0.5f);
}

// Unlocks the stream voice and stops it.
void StopLockedStreamVoice(void)
{
    g_streamVoiceLocked = 0;
    StopStreamVoice();
}

// Opens the streamed voice of a key record: unless one is locked, stops the current stream voice
// and starts the record's stream, marking it pending until the stream reports its start
// (ClearStreamVoicePending). Does nothing for an empty key.
void OpenKeyRecord(KeyRecord* self)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    KeyId l;
    KeyId* p;
    if (HasStreamVoice() != 0) {
        StopStreamVoice();
    }
    p = &l;
    ClearKeyId(p);
    s32 r = 0;
    if (self != 0) {
        s32 b = self->wordB ^ self->maskB;
        p->second = b;
        l.first = self->wordA ^ self->maskA;
        r = b != 0;
    }
    if (r == 0) {
        return;
    }
    s32 h = StartStreamedVoice(l.first, 0, 0, 0, 0x400, 0, 2, 0, 1);
    if (h == 0) {
        return;
    }
    g_streamVoice = h;
    g_streamVoicePending = 1;
    RequestStreamCallback(h, ClearStreamVoicePending, (u32)h);
}

// Gives 1 while an unlocked stream voice has a pending request; otherwise queries the IOP about
// the voice and gives 0.
s32 CheckStreamVoicePending(void)
{
    if (g_streamVoiceLocked != 0)
        return 0;
    if (g_streamVoice != 0) {
        if (g_streamVoicePending != 0)
            return 1;
        QueryIopStreamVoice(g_streamVoice);
    }
    return 0;
}

// Sends a sound record's volume (x 1024) and its pan, mapped by (pan + 2) * 179.5 (less 359 for a
// positive pan), to its voice.
void ApplySoundRecordVolumePan(PlayingSound* self)
{
    s32 volume = (s32)(self->volume * 1024.0f);
    s32 pan;
    if (0.0f < self->pan) {
        pan = (s32)((self->pan + 2.0f) * 179.5f) - 359;
    } else {
        pan = (s32)((self->pan + 2.0f) * 179.5f);
    }
    SetVoiceVolumePan(self->voice, volume, pan);
}

// Plays sound -2 for an object with the given ranges and applies its volume and pan at once; the
// handle is released again when the caller gave no slot for it.
void PlaySoundAndApplyVolumePan(BaseObject* object, PlayingSound** handle, f32 farRange, f32 nearRange)
{
    s32 releaseHandle = 0;
    PlayingSound* ownHandle;
    PlayingSound** slot = handle;
    if (slot == 0) {
        releaseHandle = 1;
        slot = &ownHandle;
    }
    StartSoundEffect(-2, slot, object, 0, farRange, nearRange, 1.0f, 0.0f, 0.0f, 0, 0);
    if (*slot != 0) {
        ApplySoundRecordVolumePan(*slot);
        if (releaseHandle != 0) {
            ClearSoundRecordHandle(slot);
        }
    }
}

s32 HasStreamVoice(void)
{
    return g_streamVoice != 0;
}

LINKER_REMNANT(func_001BE990);

// Stops the stream voice (unless it is locked), busy-waits until the IOP reports it stopped and
// forgets it.
void StopStreamVoice(void)
{
    s32 r;
    if (g_streamVoiceLocked != 0) return;
    if (g_streamVoice == 0) return;
    StopSoundVoice(g_streamVoice);
    while ((r = IsVoiceBusy(g_streamVoice)) != 0) {
        r = 0x4E20;
        while (--r >= 0) {
        }
    }
    g_streamVoice = 0;
    g_streamVoicePending = 0;
}

// Pauses the stream voice, if there is one. ResumeStreamVoice undoes it.
void PauseStreamVoice(void)
{
    if (g_streamVoice != 0) {
        PauseIopVoice(g_streamVoice);
    }
}

void ResumeStreamVoice(void)
{
    if (g_streamVoice != 0) {
        ResumeIopVoice(g_streamVoice);
    }
}

// Stops the staged bank's voice (state 3) and goes back to state 2, loaded but not playing.
void StopStagedBankVoice(void)
{
    if (g_stagedBankState == 3) {
        StopSoundVoice(g_stagedBankVoice);
        g_stagedBankVoice = 0;
        g_stagedBankState = 2;
    }
}

// Callback of the staged bank's load: keeps the bank handle and goes to state 2 (loaded), or
// clears the record and the state when the load failed (handle 0).
void StoreStagedBankHandle(s32 handle, s64 callbackArg)
{
    g_stagedBankHandle = handle;
    if (handle != 0) {
        NotifyIopBanksChanged();
        g_stagedBankState = 2;
    } else {
        g_stagedBankRecord = 0;
        g_stagedBankState = 0;
    }
}

// Asks for the staged sound bank of a key record to be loaded in the background (nothing when it is
// already staged): waits for pending IOP commands, unloads the old staged bank and starts the load
// of the new one, with StoreStagedBankHandle taking the handle. A null record stops the staged
// bank's voice.
void RequestStagedBank(KeyRecord* self)
{
    KeyId bankKey;
    s32 same;
    s32 hasBank;

    if (self == 0) {
        StopStagedBankVoice();
        return;
    }
    KeyRecord* old = (KeyRecord*)g_stagedBankRecord;
    if (self == old) {
        same = 1;
    } else if (self == 0) {
        same = 0;
    } else if (old == 0) {
        same = 0;
    } else {
        same = ((self->idA ^ self->idB) ^ (old->idA ^ old->idB)) == 0;
    }
    if (same != 0 && g_stagedBankState != 0) {
        return;
    }
    while (PollIopCommands() != 0 && g_stagedBankState == 1) {
        SyncDataCache(0);
    }
    UnloadStagedBank();
    g_stagedBankRecord = (s32)self;
    ClearKeyId(&bankKey);
    if (self == 0) {
        hasBank = 0;
    } else {
        s32 keyWord = self->wordB ^ self->maskB;
        bankKey.first = self->wordA ^ self->maskA;
        bankKey.second = keyWord;
        hasBank = keyWord != 0;
    }
    if (hasBank != 0) {
        g_stagedBankState = 1;
        SyncDiscRead(0);
        StartSoundBankLoad(bankKey.first, 0, StoreStagedBankHandle, 0);
    }
}

// Requests the staged sound bank of a key record, waits for it to finish loading (state 2) and
// starts its voice (state 3).
void PlayStagedBank(void* self)
{
    RequestStagedBank((KeyRecord*)self);
    if (self == 0) return;
    while (PollIopCommands() != 0 && g_stagedBankState == 1) {
        SyncDataCache(0);
    }
    if (g_stagedBankState == 2) {
        s32 h = StartSoundVoice(g_stagedBankHandle, 0, 0x400, -1, 0, 0);
        g_stagedBankVoice = h;
        if (h == 0) return;
        g_stagedBankState = 3;
    }
}

// Sets row 2's factor of channel 1 to 0; RestoreVolumeChannel2 sets it back to 1.
void SilenceVolumeChannel2(void)
{
    SetVolumeChannelFactor(2, 1, 0.0f);
}

void RestoreVolumeChannel2(void)
{
    SetVolumeChannelFactor(2, 1, 1.0f);
}

// Pauses the staged bank's voice; ResumeStagedBankVoice resumes it.
void PauseStagedBankVoice(void)
{
    PauseIopVoice(g_stagedBankVoice);
}

void ResumeStagedBankVoice(void)
{
    ResumeIopVoice(g_stagedBankVoice);
}

// Takes a sound level entry (12 bytes) from the world's pool and links it into the level list.
void* AllocateSoundLevelEntry(void)
{
    void* p = PopFreeSlot(&g_currentWorld->soundLevelEntryPool);
    if (p != 0) {
        FillMemory((u8*)p, 0, 12);
        AppendToList(&g_currentWorld->soundLevelEntries, p);
    }
    return p;
}

void RemoveSoundLevelEntry(void* self)
{
    RemoveFromList(&g_currentWorld->soundLevelEntries, self);
    PushFreeSlot(&g_currentWorld->soundLevelEntryPool, self);
}

// Removes every sound level entry of the world, sends the IOP level 0x14 (the lowest) and resets
// the current and previous levels.
void ClearSoundLevels(void)
{
    ListFrame it;
    ListWalkSteps::Begin(&it, &g_currentWorld->soundLevelEntries);
    SoundLevelEntry* node;
    for (node = (SoundLevelEntry*)ListWalkSteps::Next(&it); node != 0; node = (SoundLevelEntry*)ListWalkSteps::Next(&it)) {
        RemoveSoundLevelEntry(node);
    }
    SendIopSoundLevel(0x14);
    g_soundLevelBelowZero = 0;
    g_activeListFrames = it.prev;
    g_previousSoundLevel = 0;
    g_currentSoundLevel = 0;
}

// Adds a sound level entry holding x (clamped to -20..0x6B); when it is higher than the current
// level (or the list was empty) it becomes the current level and the old one the previous level.
SoundLevelEntry* PushSoundLevel(s32 x)
{
    s32 flag = IsListEmpty(&g_currentWorld->soundLevelEntries);
    SoundLevelEntry* p = (SoundLevelEntry*)AllocateSoundLevelEntry();
    s32 hi = 0x6B;
    s32 v = -20;
    if (x >= -20) {
        if (hi < x) v = hi; else v = x;
    }
    if (p != 0) {
        p->level = v;
        s32 cur = g_currentSoundLevel;
        if (cur < v || flag != 0) {
            g_currentSoundLevel = v;
            g_previousSoundLevel = cur;
        }
    }
    return p;
}

// Sets g_currentSoundLevel to the highest level among the world's sound level entries, or to 0
// when there are none (the floor for a non-empty list is -20).
void RecomputeSoundLevel(SoundLevelEntry* removed)
{
    ListFrame f;
    u8* list = (u8*)&g_currentWorld->soundLevelEntries;
    SoundLevelEntry* entry;
    f.list = list;
    f.link = list;
    f.offset = ((ObjectList*)list)->offset;
    f.prev = g_activeListFrames;
    g_activeListFrames = &f;
    if (IsListEmpty((ObjectList*)list) != 0) {
        g_currentSoundLevel = 0;
    } else {
        g_currentSoundLevel = -20;
        SoundLevelEntry* first = *(SoundLevelEntry**)f.link;
        f.link = (u8*)first + f.offset;
        entry = first;
        if (entry != 0) {
            do {
                s32 level = entry->level;
                if (g_currentSoundLevel < level) {
                    g_currentSoundLevel = level;
                }
                SoundLevelEntry* next = *(SoundLevelEntry**)f.link;
                f.link = (u8*)next + f.offset;
                entry = next;
            } while (entry != 0);
        }
    }
    g_activeListFrames = f.prev;
}

// Removes a sound level entry; if it was the current level, recomputes the level, sends the new
// one to the IOP (plus 0x14) and restores channel 7's factor.
void ReleaseSoundLevel(SoundLevelEntry* self)
{
    if (self != 0) {
        s32 key = self->level;
        RemoveSoundLevelEntry(self);
        if (key == g_currentSoundLevel) {
            RecomputeSoundLevel(self);
            s32 cur = g_currentSoundLevel;
            if (cur >= 0) {
                g_soundLevelBelowZero = 0;
            }
            g_previousSoundLevel = cur;
            SendIopSoundLevel(cur + 0x14);
            SetVolumeChannelFactor(7, 1, 1.0f);
            g_previousSoundLevel = -0x64;
        }
    }
}

// Removes a sound level entry and, when it was the current level, recomputes the level.
void RemoveSoundLevelAndRecompute(SoundLevelEntry* self)
{
    if (self == 0) {
        return;
    }
    s32 k = self->level;
    RemoveSoundLevelEntry(self);
    if (k == g_currentSoundLevel) {
        g_previousSoundLevel = k;
        RecomputeSoundLevel(self);
    }
}

// Brings the sound system up at start: clears the bank handles, starts the IOP command channels,
// loads bank 0, resets the sound level and the volume factors and sends the IOP its channel set-up.
void InitSoundSystem(void)
{
    FillMemory(g_soundBankHandles, 0, 0x1C);
    InitIopCommandChannels();
    EnsureSoundBankLoaded(0);
    EnableIopDiscAccess(1, 0x2000, 1, 1);
    SendIopSoundLevel(0x14);
    ResetVolumeChannelFactors();
    QueueIopCommandD(0, 1);
    QueueIopChannelConfig(0, 0, 0x2F);
    QueueIopChannelConfig(1, 0x18, 0x2F);
    QueueIopChannelConfig(3, 0x18, 0x2F);
    QueueIopChannelConfig(2, 0x18, 0x2F);
    QueueIopCommand51(2, 4);
}

LINKER_REMNANT(func_001BF1E8);

s32 IsSoundEmitterUpdateDisabled(void) { return g_soundEmitterUpdateDisabled; }

// The volume and pan of a positional sound at a distance: the full base volume up to the near
// range, fading linearly to 0 at the far range with the pan following the direction to the
// camera's side (0.7 at most), and 0 beyond the far range. Without a position it is the base
// volume with no pan.
void ComputeSoundVolumeAndPan(f32 distance, void* pos, f32* volume, f32* pan, f32 baseVolume, f32 farRange, f32 nearRange)
{
    if (pos != 0) {
        if (farRange < distance) {
            *volume = *pan = 0.0f;
            return;
        }
        if (nearRange < distance) {
            Camera* cam = g_camera;
            Vec4 d;
            f32 range = farRange - nearRange;
            f32 away = farRange - distance;
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(*(Vec4*)pos), Vu0::Q(*(Vec4*)cam->position));
            Vu0::Q(d) = Vu0::DivX(Vu0::Q(d), Vu0::Length(Vu0::Q(d)));
            f32 across = Vu0::ToFloat(Vu0::Dot(Vu0::Q(d), Vu0::Q(*(Vec4*)cam->rotationRow1)));
            f32 ratio = away / range;
            *pan = -across * 0.7f * (1.0f - ratio);
            *volume = baseVolume * ratio;
            return;
        }
    }
    *volume = baseVolume;
    *pan = 0.0f;
}

// The distance from the listener to a position as heard through the camera: the part along the camera's axis is
// scaled down by 1 / ((1 - z) + z * 10), z being the camera controller's zoom fraction, so a
// zoomed-in view hears things along the view axis as nearer.
f32 MeasureCameraWeightedDistance(Vec4* listener, Vec4* position)
{
    Vec4 d;
    Vec4 r;
    Vec4 k;
    Camera* cam = g_camera;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(*position), Vu0::Q(*listener));
    f32 zoom = cam->targetController.zoomFraction;
    u128 side = Vu0::Sub(Vu0::Q(d), Vu0::MulX(Vu0::Q(cam->forward), Vu0::Dot(Vu0::Q(d), Vu0::Q(cam->forward))));
    Vu0::Q(k) = Vu0::FromFloat(1.0f / ((1.0f - zoom) + zoom * 10.0f));
    u128 along = Vu0::MulX(Vu0::Q(cam->forward), Vu0::Dot(Vu0::Q(d), Vu0::Q(cam->forward)));
    Vu0::Q(r) = Vu0::Add(side, Vu0::MulX(along, Vu0::Q(k)));
    return Vu0::ToFloat(Vu0::Length(Vu0::Q(r)));
}

ASM_FUNC(func_001BF398);

// Where sounds are heard from: the active switched collider's position (+0x140) when it has
// one, otherwise the camera's position.
void* GetSoundListenerPosition(void)
{
    SwitchedCollider* p = (SwitchedCollider*)GetActiveSwitchedCollider();
    u8* r;
    if (p != 0 && p->desc05()->isCameraFree(p) != 0) {
        r = (u8*)&p->worldPos;
    } else {
        r = (u8*)g_camera->position;
    }
    return r;
}

// Sets the pitch offset of a playing sound for the Doppler shift: from the speed of the source
// relative to the listener (the active switched collider) along the line between them, scaled by
// the sound's Doppler scale; 0 without a source object or listener, or with a scale near 0.
void ComputeSoundRecordDoppler(PlayingSound* self)
{
    PlacedObject* source = (PlacedObject*)self->object;
    if (source == 0 || self->dopplerScale <= 0.0001f) {
        self->pitchOffset = 0;
        return;
    }
    PlacedObject* listener = (PlacedObject*)GetActiveSwitchedCollider();
    if (listener != 0) {
        Vec4 rel;
        Vec4 away;
        Vec4 sourceVel;
        Vec4 listenerVel;
        ComputeObjectMotionInFrame(source, 0, &source->worldPos, &sourceVel, 0, 0, 0);
        ComputeObjectMotionInFrame(listener, 0, &listener->worldPos, &listenerVel, 0, 0, 0);
        Vu0::Q(rel) = Vu0::Sub(Vu0::Q(sourceVel), Vu0::Q(listenerVel));
        f32 scale = self->dopplerScale * 3600.0f;
        Vu0::Q(away) = Vu0::Sub(Vu0::Q(listener->worldPos), Vu0::Q(source->worldPos));
        u128 unit = Vu0::DivX(Vu0::Q(away), Vu0::Length(Vu0::Q(away)));
        self->pitchOffset = ConvertSpeedToPitchOffset((s32)(Vu0::ToFloat(Vu0::Dot(unit, Vu0::Q(rel))) * scale * 6.24999984e-06f));
    } else {
        self->pitchOffset = 0;
    }
}

// The distance function used for sounds: the camera-weighted one while the top camera controller
// is one of the first two kinds, otherwise the plain distance.
ListenerDistanceFn ChooseSoundListenerFunction(void)
{
    s32 n;
    if (IsTopCameraController(&g_camera->targetController) == 0) return MeasureListenerDistance;
    n = PeekStackValue(&g_camera->targetController);
    if (n >= 3) return MeasureListenerDistance;
    if (n <= 0) return MeasureListenerDistance;
    // the function takes Vec4 pointers; callers see it as taking the listener and position
    return (ListenerDistanceFn)MeasureCameraWeightedDistance;
}

// The distance from the listener to position, by the function ChooseSoundListenerFunction picks.
f32 ComputeSoundListenerFactor(void* position)
{
    void* listener = GetSoundListenerPosition();
    return ChooseSoundListenerFunction()(listener, position);
}

// The volume and pan of a sound at a position for the listener of the moment: the base volume
// and no pan when there is no position, otherwise ComputeSoundVolumeAndPan on the distance.
void ComputeSoundAttenuation(void* position, f32* volume, s32* pan, f32 baseVolume, f32 farRange, f32 nearRange)
{
    if (position != 0) {
        f32 distance = ComputeSoundListenerFactor(position);
        ComputeSoundVolumeAndPan(distance, position, volume, (f32*)pan, baseVolume, farRange, nearRange);
    } else {
        *volume = baseVolume;
        *pan = 0;
    }
}

// Takes a sound record (0x90 bytes) from the world's pool, clears it and links it into the
// record list.
void* AllocateSoundRecord(void)
{
    void* s = PopFreeSlot(&g_currentWorld->soundRecordPool);
    if (s) {
        FillMemory(s, 0, 0x90);
        AppendToList(&g_currentWorld->soundRecords, s);
    }
    return s;
}

// Detaches a record from the caller's handle slot: the record's owner is cleared and the slot
// set to null (the sound goes on playing).
void ClearSoundRecordHandle(PlayingSound** slot)
{
    PlayingSound* e = *slot;
    e->owner = 0;
    *slot = 0;
}

// Clears the owner's handle, invalidates the record's serial and returns it to the pool.
void FreeSoundRecord(PlayingSound* self)
{
    if (self->owner != 0) {
        *self->owner = 0;
    }
    self->serial = -1;
    RemoveFromList(&g_currentWorld->soundRecords, self);
    PushFreeSlot(&g_currentWorld->soundRecordPool, self);
}

// Stops a sound record's voice, at once for a fadeTime of 0 or with a fade of fadeTime * 0.24 units, and frees
// the record.
void StopSoundRecord(PlayingSound* self, s32 fadeTime)
{
    if (self != 0) {
        if (fadeTime == 0) {
            StopSoundVoice(self->voice);
        } else {
            f32 scaled = (f32)fadeTime * 0.24000001f;
            s32 fadeUnits = (s32)scaled;
            FadeOutSoundVoice(self->voice, -4, fadeUnits, 2);
        }
        FreeSoundRecord(self);
    }
}

// Sets the pitch of a sound record's voice: the sound's own base pitch plus the pitch (1524 units
// per octave step) and the Doppler offset, clamped to the 16-bit range. It does nothing when the
// pitch is unchanged and no Doppler effect applies.
void SetSoundRecordPitch(PlayingSound* self, f32 pitch)
{
    if (self == 0) {
        return;
    }
    if (pitch == self->pitch) {
        if (self->object == 0) {
            return;
        }
        if (!(0.0001f < self->dopplerScale)) {
            return;
        }
    }
    s32 hasBase = self->pitchBaseValid;
    self->pitch = pitch;
    if (hasBase == 0) {
        self->pitchBase = GetSoundPitchBase(self->bank, g_soundEntries[self->entry].index);
        self->pitchBaseValid = 1;
    }
    s32 value = self->pitchBase + (s32)(self->pitch * 1524.0f) + self->pitchOffset;
    SetVoicePitch(self->voice, self->Clamp(value, -0x8000, 0x7FFF));
}

// Changes a sound record's base volume, scaling its current volume by the same ratio, and
// sends it.
void SetSoundRecordVolume(PlayingSound* self, f32 volume)
{
    if (self != 0) {
        f32 scale = volume / self->baseVolume;
        f32 base = self->volume;
        self->baseVolume = volume;
        self->volume = base * scale;
        ApplySoundRecordVolumePan(self);
    }
}

// Fills a playing-sound record (the link kept): its owner slot, the object it follows or position,
// far and near range, base volume, pitch and Doppler scale, a serial number, a random poll tick,
// the optional repeat interval and range (-1 when none), and whether it is positional; then its
// first volume, pan and Doppler offset.
void InitSoundRecord(PlayingSound* self, PlayingSound** owner, s32 keepWhenFar, BaseObject* object, Quad16* position, f32 farRange, f32 nearRange, f32 baseVolume, f32 pitch, f32 dopplerScale, U64P* interval, U64P* ambientDistance)
{
    U64P keep = self->link;
    FillMemory(self, 0, 0x90);
    self->link = keep;
    if (object) position = (Quad16*)&((PlacedObject*)object)->worldPos;
    self->owner = owner;
    if (owner) *owner = self;
    self->pitch = pitch;
    self->dopplerScale = dopplerScale;
    s32 id = g_nextSoundRecordId;
    self->serial = id++;
    self->keepWhenFar = keepWhenFar;
    self->object = object;
    self->farRange = farRange;
    self->nearRange = nearRange;
    self->baseVolume = baseVolume;
    self->finished = 0;
    g_nextSoundRecordId = id;
    self->pollTick = RandomIntInRange(0, 3);
    if (interval) self->interval.bytes = *interval; else self->interval.value = -1.0f;
    if (ambientDistance) self->ambientDistance.bytes = *ambientDistance; else self->ambientDistance.value = -1.0f;
    if (position) self->position = *position;
    s32 positional = 0;
    if (position || self->interval.value >= 0.0f) positional = 1;
    self->positional = positional;
    ComputeSoundAttenuation(position, &self->volume, (int*)&self->pan, baseVolume, farRange, nearRange);
    ComputeSoundRecordDoppler(self);
}

// Starts the voice of a playing-sound record for sound entry idx (-2 being the stream voice): loads
// the entry's bank and starts its voice when the record is audible and not a repeating one, with
// its Doppler, pitch and volume set; otherwise the record starts silent.
void StartSoundRecordVoice(PlayingSound* self, s32 idx)
{
    s32 bank;
    s32 index;
    if (idx != -2) {
        bank = EnsureSoundEntryBankLoaded(idx);
        index = g_soundEntries[idx].index;
        self->bank = bank;
    }
    self->entry = idx;
    self->startTime = g_gameClock.time;
    if (idx == -2) {
        index = g_streamVoice;
        self->silent = 0;
        self->voice = index;
        return;
    }
    if (self->volume != 0.0f && self->interval.value < 0.0f) {
        s32 voice = StartSoundVoice(bank, index, 0, 0, 0, 0);
        self->silent = 0;
        self->voice = voice;
        ComputeSoundRecordDoppler(self);
        SetSoundRecordPitch(self, self->pitch);
        ApplySoundRecordVolumePan(self);
    } else {
        self->voice = 0;
        self->silent = 1;
    }
}

// Sets when a repeating sound plays next (a random time in its interval from now) and, for one
// without an object, picks a random place around the listener at a random distance within its
// range, on the ground plane.
void ScheduleAmbientSoundRecord(PlayingSound* self)
{
    self->nextTime = g_gameClock.time + RandomFloatInRange(self->interval.value, (&self->interval.value)[1]);
    if (self->object == 0) {
        f32 angle = RandomFloatInRange(0.0f, 6.2831855f);
        f32 r = RandomFloatInRange(self->ambientDistance.value, (&self->ambientDistance.value)[1]);
        u128 off = Vu0::FromFloats(Cosine(angle) * r, Sine(angle) * r, 0.0f);
        Vu0::Q(self->position) = off;
        Vu0::Q(self->position) = Vu0::Add(off, Vu0::Q(*(Vec4*)GetSoundListenerPosition()));
    }
}

// Plays sound entry id (-1 none, -2 the stream voice). With an object, a position or an out slot
// it makes a playing-sound record (far and near range, base volume, pitch, Doppler scale, and a
// repeat interval and distance range for an ambient sound), with *out set to it; otherwise it is
// a one-shot voice at that volume and pitch.
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance) {
    PlayingSound* record;
    s32 loops;
    if (id == -1) return;
    if (id != -2) {
        s32 bank = g_soundEntries[id].bank;
        if (bank > 0 && bank != g_currentWorld->soundBank) return;
        loops = IsSoundEntryLooping(id);
    } else {
        loops = 0;
    }
    record = 0;
    if (position || object || out) {
        if (loops == 0 && (interval == 0 || *interval < 0.0f)) {
            PlayingSound probe;
            InitSoundRecord(&probe, out, 0, object, (Quad16*)position, farRange, nearRange, volume, pitch, dopplerScale, 0, 0);
            if (probe.volume != 0.0f) {
                record = (PlayingSound*)AllocateSoundRecord();
                if (record) {
                    probe.link = record->link;
                    *record = probe;
                }
            } else if (id == -2) {
                SetVoiceVolumePan(g_streamVoice, 0, 0);
            }
            if (out) *out = record;
        } else {
            record = (PlayingSound*)AllocateSoundRecord();
            if (!record) return;
            InitSoundRecord(record, out, loops, object, (Quad16*)position, farRange, nearRange, volume, pitch, dopplerScale, (U64P*)interval, ambientDistance);
        }
        if (record) {
            if (0.0f <= record->interval.value) {
                ScheduleAmbientSoundRecord(record);
                record->nextTime = g_gameTime + RandomFloatInRange(0.0f, record->interval.value);
            }
            StartSoundRecordVoice(record, id);
        }
    } else {
        s32 bankHandle = EnsureSoundEntryBankLoaded(id);
        StartSoundVoice(bankHandle, g_soundEntries[id].index, (s32)(volume * 1024.0f), 0, (s32)(pitch * 1524.0f), 0);
    }
}

// IOP reply callback: on success (reply 0) marks the record finished if its serial still equals
// the one in the key's high word.
void MarkSoundRecordIfIdMatches(s32 reply, s64 key)
{
    if (reply == 0) {
        s32 tag = (s32)(key >> 32);
        PlayingSound* r = (PlayingSound*)(s32)(key & 0xFFFFFFFFu);
        if (r->serial == tag) {
            r->finished = 1;
        }
    }
}

// Sets row 6 of the volume factors to factor for channels 0, 2 and 3, and for channel 1 when flag is
// set.
void SetVolumeChannel6Factors(s32 flag, f32 factor)
{
    SetVolumeChannelFactor(6, 0, factor);
    SetVolumeChannelFactor(6, 2, factor);
    SetVolumeChannelFactor(6, 3, factor);
    if (flag) {
        SetVolumeChannelFactor(6, 1, factor);
    }
}

// The sound system's per-frame update: lets go of a finished stream voice, steps the IOP sound
// level one notch toward the wanted level, and walks the world's playing sounds: stops those whose
// object is gone, schedules repeating ones, silences or stops those past their far range, and
// updates volume, pan and Doppler pitch for the rest.
void UpdateSoundEmitters(void)
{
    PlayingSoundFrame f;
    if (IsSoundEmitterUpdateDisabled() != 0) return;
    void* listener = GetSoundListenerPosition();
    ListenerDistanceFn measureDistance = ChooseSoundListenerFunction();
    u8* P = (u8*)&g_currentWorld->soundRecords;
    ListFrame* saved = g_activeListFrames;
    f.list = P;
    f.link = P;
    f.offset = ((ObjectList*)P)->offset;
    f.prev = saved;
    g_activeListFrames = &f;
    if (g_streamVoice != 0 && IsVoiceBusy(g_streamVoice) == 0) {
        if (g_streamVoiceLocked != 0) {
            SetVolumeChannelFactor(8, 1, 1.0f);
            SetVolumeChannelFactor(8, 0, 1.0f);
            SetVolumeChannelFactor(8, 3, 1.0f);
        }
        g_streamVoice = 0;
        g_streamVoiceLocked = 0;
        g_streamVoicePending = 0;
    }
    if (g_previousSoundLevel != -100) {
        s32 up = g_previousSoundLevel < g_currentSoundLevel;
        if (g_currentSoundLevel > 0 && up) {
            SendIopSoundLevel(g_currentSoundLevel + 0x14);
            g_previousSoundLevel = g_currentSoundLevel;
            SetVolumeChannelFactor(7, 1, 1.0f);
            g_soundLevelBelowZero = 0;
        } else {
            g_soundLevelStepCountdown = g_soundLevelStepCountdown - 1;
            if (g_soundLevelStepCountdown < 0) {
                s32 a = g_previousSoundLevel;
                s32 v = (g_currentSoundLevel < a) ? a - 1 : a + 1;
                g_soundLevelBelowZero = (u32)v >> 31;
                g_previousSoundLevel = v;
                SendIopSoundLevel(v + 0x14);
                if (g_previousSoundLevel < 0) {
                    f32 cnv = (f32)g_previousSoundLevel;
                    f32 k = -0.05f;
                    f32 zero = 0.0f;
                    f32 one = 1.0f;
                    f32 x = cnv * k;
                    f32 y;
                    if (x < zero) y = zero;
                    else if (one < x) y = one;
                    else y = x;
                    f32 m = y * 0.6666667f;
                    SetVolumeChannelFactor(7, 1, (1.0f - y) + m);
                }
                g_soundLevelStepCountdown = g_soundLevelStepCountdown + 3;
            }
        }
        if (up ? !(g_previousSoundLevel < g_currentSoundLevel) : !(g_previousSoundLevel > g_currentSoundLevel)) {
            g_soundLevelBelowZero = (u32)g_previousSoundLevel >> 31;
            SendIopSoundLevel(g_currentSoundLevel + 0x14);
            g_previousSoundLevel = -100;
        }
    }
    PlayingSound* e;
    {
        while ((e = f.Next()) != 0) {
            u8* soundPos;
            f32 distance;
            if (e->object != 0 && IsObjectAttached(e->object) == 0) {
                StopSoundRecord(e, 0);
                goto next;
            }
            if (e->silent == 0) {
                if (e->finished != 0) {
                    if (0.0f <= e->interval.value) {
                        e->voice = 0;
                    } else {
                        if (e->object != 0) e->object->desc->sendNotification(e->object, 9, e);
                        if (e->keepWhenFar == 0) goto kill;
                        StopSoundVoice(e->voice);
                        e->voice = 0;
                    }
                    e->finished = 0;
                    e->silent = 1;
                    goto next;
                }
                e->pollTick = (e->pollTick + 1) % 4;
                if (e->pollTick == 0) {
                    RequestVoiceCallback(e->voice, MarkSoundRecordIfIdMatches, ((s64)e->serial << 32) | (s64)(s32)e);
                }
            }
            if (0.0f <= e->interval.value) {
                GameClock* clock = &g_gameClock;
                if (clock->time < e->nextTime) {
                    if (e->silent != 0) goto next;
                } else {
                    ScheduleAmbientSoundRecord(e);
                    if (e->silent != 0) {
                        if (clock->time - g_lastSilentSoundTime < 1.0f) goto next;
                        g_lastSilentSoundTime = clock->time;
                    }
                }
            }
            if (e->positional == 0) goto next;
            {
                soundPos = (u8*)&e->position;
                if (e->object != 0) soundPos = (u8*)&((PlacedObject*)e->object)->worldPos;
                distance = measureDistance(listener, soundPos);
                if (e->farRange < distance) {
                    if (0.0f <= e->interval.value) goto next;
                    if (e->silent != 0) goto next;
                    if (e->keepWhenFar != 0 || 0.0f < e->nextTime) {
                        StopSoundVoice(e->voice);
                        e->voice = 0;
                        e->silent = 1;
                        goto next;
                    }
                kill:
                    StopSoundRecord(e, 0);
                    goto next;
                }
                ComputeSoundVolumeAndPan(distance, soundPos, &e->volume, &e->pan, e->baseVolume, e->farRange, e->nearRange);
            }
            if (e->silent != 0 && e->entry != -2) {
                e->voice = StartSoundVoice(e->bank, g_soundEntries[e->entry].index, 0, 0, 0, 0);
                e->silent = 0;
            }
            ComputeSoundRecordDoppler(e);
            SetSoundRecordPitch(e, e->pitch);
            ApplySoundRecordVolumePan(e);
        next:;
        }
    }
    PollIopCommands();
    g_activeListFrames = f.prev;
}

// Sets IOP volume channel 8 to x (x 1024).
void SetIopVolumeChannel8(f32 x)
{
    SetIopVolumeChannel(8, (s32)(x * 1024.0f));
}

// Sets the IOP volume of channel column to the product of that column of every row of
// g_volumeChannelFactors, clamped to 0..1 and scaled by 1024.
void ApplyVolumeChannelFactors(s32 column)
{
    f32* p = &g_volumeChannelFactors[0][column];
    f32 prod = 1.0f;
    s32 n = 10;

    do {
        prod = prod * *p;
        p += 4;
        n--;
    } while (n >= 0);

    f32 one = 1.0f;

    if (prod < 0.0f) {
        prod = 0.0f;
    } else if (one < prod) {
        prod = one;
    }

    SetIopVolumeChannel(column, (s32)(prod * 1024.0f));
}

// Sets one factor and re-applies the channel it belongs to.
void SetVolumeChannelFactor(s32 row, s32 column, f32 value)
{
    g_volumeChannelFactors[row][column] = value;
    ApplyVolumeChannelFactors(column);
}

// Restores the default volume channel factors and re-applies the four channels, then applies two
// option flags (0x80 silences channel 3's factor, 0x40 goes to ApplySoundOptionFlag) from the
// save data.
void ResetVolumeChannelFactors(void)
{
    CopyMemory(g_volumeChannelFactors, g_defaultVolumeChannelFactors, 0xB0);
    SetIopVolumeChannel8(1.0f);
    for (s32 i = 0; i < 4; i++) {
        ApplyVolumeChannelFactors(i);
    }
    SilenceVolumeChannel3(g_saveData->optionFlags & 0x80);
    ApplySoundOptionFlag(g_saveData->optionFlags & 0x40);
}

// Channel 3's factor in row 3: 0 when flag is set, else 1.
void SilenceVolumeChannel3(s32 flag)
{
    SetVolumeChannelFactor(3, 1, flag ? 0.0f : 1.0f);
}

// Passes the sound option (a boolean) on to the IOP.
void ApplySoundOptionFlag(s32 value)
{
    SetIopSoundOptionFlag(value != 0);
}

// Stops every sound (IOP and world records), clears levels and cached parameters and waits
// until the IOP has finished.
void StopAllSoundsAndWait(void)
{
    StopAllIopSounds();
    StopWorldSoundRecords(0);
    ClearSoundLevels();
    ClearCachedVoiceParams();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(0);
}

// Stops every sound record of the current world (with a fade when fadeTime is not 0) and
// then polls the IOP commands.
void StopWorldSoundRecords(s32 fadeTime)
{
    if (g_currentWorld) {
        ListFrame it;
        u8* record;
        ListWalkSteps::Begin(&it, &g_currentWorld->soundRecords);
        for (record = ListWalkSteps::Next(&it); record; record = ListWalkSteps::Next(&it)) {
            StopSoundRecord((PlayingSound*)record, fadeTime);
        }
        ListWalkSteps::End(&it);
    }
    PollIopCommands();
}

// Pushes a setting (a value index and a pair value) for IOP channel 2 onto the world's stack of
// four and sends it; does nothing when the stack is full.
void PushIopChannel2Setting(World* self, s32 index, s32 value)
{
    if ((u32)self->channel2Count < 4) {
        SetIopChannelValue(2, g_iopChannel2Values[index]);
        SetIopChannelValuePair(2, value, value);
        self->channel2[self->channel2Count].index = index;
        self->channel2[self->channel2Count].value = value;
        self->channel2Count++;
    }
}

// Drops the top setting of the world's IOP channel 2 stack and re-sends the one below it (the
// last one is never dropped).
void PopIopChannel2Setting(World* self)
{
    s32 n = self->channel2Count;
    if (n >= 2) {
        self->channel2Count = n - 1;
        SetIopChannelValue(2, g_iopChannel2Values[self->channel2[n - 2].index]);
        SetIopChannelValuePair(2, self->channel2[self->channel2Count - 1].value, self->channel2[self->channel2Count - 1].value);
    }
}

// Replaces the whole IOP channel 2 stack with a single setting and sends it.
void SetIopChannel2Setting(World* self, s32 index, s32 value)
{
    SetIopChannelValue(2, g_iopChannel2Values[index]);
    SetIopChannelValuePair(2, value, value);
    self->channel2[0].index = index;
    self->channel2[0].value = value;
    self->channel2Count = 1;
}

// Appends a sound entry (up to 16) with the default repeat and range to the world.
void AddWorldSoundEntry(World* self, s32 key)
{
    if (self->soundCount < 16) {
        WorldSoundEntry* e = &self->soundEntries[self->soundCount];
        e->sound = key;
        e->repeat = g_defaultSoundRepeat;
        e->range = g_defaultSoundRange;
        self->soundCount++;
    }
}

// Sets the ranges of the world's last sound entry from a 2D point: 8000 minus 50 times its y
// and x.
void SetLastWorldSoundEntryFromPoint(World* self, Point2* p)
{
    s32 n = self->soundCount;
    if (n != 0) {
        WorldSoundEntry* e = &self->soundEntries[n - 1];
        e->range0 = 8000.0f - p->y * 50.0f;
        e->range1 = 8000.0f - p->x * 50.0f;
    }
}

// Sets the repeat value of the world's last sound entry.
void SetLastWorldSoundEntryValues(World* self, U64P* item)
{
    if (!self->soundCount) return;
    WorldSoundEntry* e = &self->soundEntries[self->soundCount - 1];
    e->repeat = *item;
}

// Starts the sound of each of the world's sound entries (the looping ambience placed in the
// level), with the entry's own repeat and range values and the default 8000/3000 ranges.
void StartWorldSoundEntries(World* self)
{
    for (s32 i = 0; i < self->soundCount; i++) {
        WorldSoundEntry* e = &self->soundEntries[i];
        StartSoundEffect(e->sound, (PlayingSound**)g_worldSoundHandle, 0, 0, 8000.0f, 3000.0f, 1.0f, 0.0f, 0.0f, (f32*)&e->repeat, &e->range);
    }
}

// Sets voice parameter index of the staged bank's voice, only when it differs from the cached
// value.
void SetCachedVoiceParam(s32 index, s32 value)
{
    if (value != g_cachedVoiceParams[index]) {
        g_cachedVoiceParams[index] = value;
        SetVoiceParam(g_stagedBankVoice, index, value);
    }
}

s32 GetCachedVoiceParam(s32 index)
{
    return g_cachedVoiceParams[index];
}

// Reads parameter index back from the staged bank's voice into the cache.
void RefreshCachedVoiceParam(s32 index, s32 ignored)
{
    g_cachedVoiceParams[index] = GetVoiceParam(g_stagedBankVoice, index);
}

// Sets the eight cached voice parameters to 0 (sending those that differ).
void ClearCachedVoiceParams(void)
{
    for (s32 i = 0; i < 8; i++) {
        SetCachedVoiceParam(i, 0);
    }
}

extern const RandomWalkSteps g_randomWalkSteps = { { -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, 1, -5, -5, -5, -5, 1, 1, -5, -5, -5, 1, 1, 1, -5, -5, 1, 1, 1, 1, -5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } };
extern const RandomWalkRows g_randomWalkRows = { { 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4, 3, 2, 1, 0 } };

// One step of a random walk with a bias: from the current position (-12 to 12) it adds one of six
// steps chosen at random from the row of that position (seven rows of six steps), and gives the new
// position. A sound's wandering pitch follows it.
// One step of a biased random walk: from the current position (-12 to 12) it adds one of six steps
// chosen at random from the row of that position (seven rows of six), and gives the new position.
// PlaySoundWithWanderingPitch uses it as the pitch of a sound.
s32 StepBiasedRandomWalk()
{
    RandomWalkSteps a = g_randomWalkSteps;
    RandomWalkRows b = g_randomWalkRows;
    s32 r = RandomIntInRange(0, 5);
    g_randomWalkPosition += *(s32*)((u8*)&a + (b.v[g_randomWalkPosition + 12] * 24 + r * 4));
    return g_randomWalkPosition;
}

// While g_soundLevelBelowZero is set, plays sound 0x77 at half volume with a pitch that wanders by a
// biased random walk step in twelfths.
void PlaySoundWithWanderingPitch(void)
{
    if (g_soundLevelBelowZero != 0) {
        f32 scale = (f32)StepBiasedRandomWalk();
        StartSoundEffect(0x77, 0, 0, 0, 0.0f, 0.0f, 0.5f, scale * 0.083333336f, 0.0f, 0, 0);
    }
}

// Initialiser of class 0x66, an object linked to another by id: sets the placed-object defaults,
// a grey colour (0x80808080), a few tuning floats and two vectors, and no link yet (id -1).
void InitIdLinkedObject(IdLinkedObject* self)
{
    InitPlacedObject(self);
    self->color = 0x80808080;
    self->f2D4 = 0.5f;
    self->closeUpDistance = 400.0f;
    self->f2DC = 0.5f;
    self->f2E0 = 0.5f;
    self->closeUpScreenX = 0.3f;
    self->closeUpScreenY = 0.5f;
    Vu0::Q(self->v2F0) = Vu0::FromFloats(0.0f, 0.0f, 50.0f);
    Vu0::Q(self->v300) = Vu0::FromFloats(100.0f, 80.0f, 50.0f);
    self->linkId = -1;
}

// Start of class 0x66: the placed object's start, then the link by id, then the descriptor's
// slot 3 method.
void StartIdLinkedObject(IdLinkedObject* self)
{
    StartPlacedObject(self);
    SetObjectLinkId(self, self->linkId);
    self->desc->removeFromParent(self);
}

// Links the object to the object found by id v: drops the old link (a state walker), looks the
// target up in the world and creates a new walker for it.
void SetObjectLinkId(IdLinkedObject* self, s32 v)
{
    if (self->link != 0) {
        DestroyStateWalker(self->link);
        self->link = 0;
    }
    BaseObject* r = FindFirstObjectById(self->world, 0x101, v, self);
    self->linkTarget = r;
    if (r != 0) {
        self->link = CreateStateWalker((StateGraph*)r, self, -1, 1);
    }
    self->linkId = v;
}

// Initialiser of class 0x81: the object's defaults, with no height limit (the largest float).
void InitListedPointObject(ListedPointObject* self)
{
    InitObject(self);
    self->maxHeightAbove = 3.4028235e38f;
}

// Registers a class 0x81 object and also adds it to the world's list at 0x1C84.
void RegisterListedPointObject(ListedPointObject* self)
{
    RegisterObject(self);
    AppendToList(&self->world->listedPoints, self);
}

// Undoes RegisterListedPointObject.
void UnregisterListedPointObject(ListedPointObject* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->listedPoints, self);
}

// Copy for class 0x81: copies the object's data but keeps the object's own list link.
void CopyListedPointObject(ListedPointObject* self, ListedPointObject* src)
{
    PointObjectLink saved;
    saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}
