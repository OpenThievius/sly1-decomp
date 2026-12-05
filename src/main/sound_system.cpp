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
#include "random_range_low.h"
#include "sound_entry.h"

// Sound ids StartSoundEffect takes besides the indexes into g_soundEntries.
enum SoundEffectId {
    SOUND_EFFECT_NONE = -1,         // plays nothing
    SOUND_EFFECT_STREAM_VOICE = -2, // the stream voice already playing (OpenKeyRecord)
    SOUND_EFFECT_LOW_LEVEL_DRONE = 0x77, // PlaySoundWithWanderingPitch's sound below level 0 [inference]
};

// The states of the staged sound bank (RequestStagedBank, PlayStagedBank).
enum StagedBankState {
    STAGED_BANK_NONE = 0,
    STAGED_BANK_LOADING = 1,    // StartSoundBankLoad issued, StoreStagedBankHandle not yet called
    STAGED_BANK_LOADED = 2,
    STAGED_BANK_PLAYING = 3,    // its voice started
};

// The sound level: entries hold -20..0x6B, the IOP is sent the level plus 20, and -100 in
// g_previousSoundLevel means the IOP's level has caught up with the wanted one.
#define SOUND_LEVEL_MIN (-20)
#define SOUND_LEVEL_MAX 0x6B
#define SOUND_LEVEL_IOP_BIAS 0x14
#define SOUND_LEVEL_SETTLED (-100)
#define SOUND_LEVEL_STEP_FRAMES 3   // frames between two one-notch steps of the IOP's level

// g_volumeChannelFactors: eleven rows of factors for the four IOP volume channels; a channel's
// volume is the product of its column. Rows by their users; the music is channel 1 (the Music
// option silences it).
#define VOLUME_CHANNEL_COUNT 4
#define VOLUME_ROW_COUNT 11
enum VolumeChannel { VOLUME_CHANNEL_MUSIC = 1 };
enum VolumeFactorRow {
    VOLUME_ROW_MUSIC_SILENCE = 2,   // SilenceVolumeChannel2 / RestoreVolumeChannel2
    VOLUME_ROW_MUSIC_OPTION = 3,    // the Music: Off option
    VOLUME_ROW_WORLD_FADE = 6,      // SetVolumeChannel6Factors (warp_menu's world load fade)
    VOLUME_ROW_SOUND_LEVEL = 7,     // music faded while the sound level is below 0
    VOLUME_ROW_STREAM_DUCK = 8,     // halved while a locked stream voice plays
};

// Voice volumes go to the IOP in 1/1024ths, pitches in 1524 units per octave (PlayingSound::pitch).
#define VOICE_VOLUME_SCALE 1024.0f
#define VOICE_FULL_VOLUME 0x400
#define VOICE_PITCH_SCALE 1524.0f

#define SOUND_BANK_COUNT 7
#define SOUND_ENTRY_COUNT 0x303     // the entries the first load of a bank scans
#define CACHED_VOICE_PARAM_COUNT 8
#define WORLD_SOUND_ENTRY_MAX 16
#define IOP_CHANNEL2_STACK_MAX 4
#define NOTIFY_SOUND_FINISHED 9     // the notification a one-off sound's object gets when it ends
#define DISC_READY 2                // WaitDiscReady's answer once the drive is free [inference]

// How far the listener is from a position (MeasureCameraWeightedDistance or MeasureListenerDistance, as ChooseSoundListenerFunction chooses).
typedef f32 (*ListenerDistanceFn)(void* listener, void* position);
typedef void (*IopCallbackFn)(s32 reply, s64 callbackArg);
// StepBiasedRandomWalk's random walk: six steps for each of seven rows, and the row for each position
// from -12 to 12, copied to the stack.
#define RANDOM_WALK_CENTRE 12
struct RandomWalkSteps { s32 v[7][6]; };
struct RandomWalkRows { s32 v[2 * RANDOM_WALK_CENTRE + 1]; };
typedef char check_RandomWalkSteps[sizeof(RandomWalkSteps) == 42 * 4 ? 1 : -1];
// The list walk of World::soundRecords, element by element.
struct PlayingSoundFrame : ListFrame {
    PlayingSound* Next() { PlayingSound* n = *(PlayingSound**)link; link = (u8*)n + offset; return n; }
};

// The data of other files.
extern s32 g_soundBankHandles[SOUND_BANK_COUNT];   // each bank's handle, 0 while not loaded
extern SoundEntry g_soundEntries[];
extern s32 g_soundBankLoaded[SOUND_BANK_COUNT];    // set by a bank's first load
extern s32 g_soundEntryLoops[];                    // whether each entry loops (EnsureSoundBankLoaded)
extern const KeyRecord g_soundBankKeys[SOUND_BANK_COUNT];
extern s32 g_cachedVoiceParams[];
extern const s32 g_soundEntryForcedLoops[772];

// The math library, the kernel and the disc library.
extern "C" f32 Cosine(f32 x);
extern "C" f32 Sine(f32 x);
extern "C" void SyncDataCache(s32 a);
extern "C" s32 WaitDiscReady(s32 mode);

// The IOP commands (iop_commands.cpp).
void RequestStreamCallback(s32 stream, IopCallbackFn callback, u64 callbackArg);
void StartSoundBankLoad(s32 location, s32 word1, IopCallbackFn callback, s64 callbackArg);
void RequestVoiceCallback(s32 voice, IopCallbackFn callback, u64 callbackArg);

// This file's functions, named before their definitions.
void StopStreamVoice(void);
void ResetVolumeChannelFactors(void);
void SetVolumeChannelFactor(s32 row, s32 column, f32 value);
f32 MeasureListenerDistance(void* listener, void* position);
s32 HasStreamVoice(void);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void ClearSoundRecordHandle(PlayingSound** slot);
void StopWorldSoundRecords(s32 item);
void ClearCachedVoiceParams(void);
void SilenceVolumeChannel3(s32 flag);
void ApplySoundOptionFlag(s32 value);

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
s32 g_soundLevelStepCountdown = SOUND_LEVEL_STEP_FRAMES;
// Every factor 1 but the music's in row 0, which plays it at half volume.
f32 g_defaultVolumeChannelFactors[VOLUME_ROW_COUNT][VOLUME_CHANNEL_COUNT] = {
    { 1.0f, 0.5f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
};
s32 g_iopChannel2Values[6] = { 0, 2, 3, 4, 9, 1 };
U64P g_defaultSoundRepeat = { 0x40C0000040800000ULL };    // the floats 4 and 6, seconds between repeats [inference]
U64P g_defaultSoundRange = { 0x45FA0000453B8000ULL };     // the floats 3000 and 8000
s32 g_randomWalkPosition = 0;
f32 g_volumeChannelFactors[VOLUME_ROW_COUNT][VOLUME_CHANNEL_COUNT] = { 0 };
u8 g_worldSoundHandle[4] = { 0 };
s32 g_soundLevelBelowZero = 0;

// Stops the staged bank's voice, unloads the bank, waits for the IOP commands to drain and
// resets the staged state. EnsureSoundBankLoaded and RequestStagedBank call it before loading.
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
    g_stagedBankState = STAGED_BANK_NONE;
    g_stagedBankVoice = 0;
}

// Decodes a key record's disc location (each word is kept XORed with a mask) into location and
// gives its second word, which is 0 when the record names nothing.
static inline s32 DecodeKeyLocation(KeyId* location, const KeyRecord* key)
{
    s32 second = key->wordB ^ key->maskB;
    location->second = second;
    location->first = key->wordA ^ key->maskA;
    return second;
}

// Makes sound bank bank the loaded one and gives its handle: bank 0 stays loaded; for another bank
// the staged bank and the previous one are unloaded first, then the bank is read from its disc
// location (named by its key record), and the first time that works the sound entries of the bank
// record whether they loop.
s32 EnsureSoundBankLoaded(s32 bank)
{
    KeyId location;
    s32 handle;
    // Bank 0 stays loaded for good; any other bank replaces the one loaded before it (and the
    // staged bank).
    if (bank == g_loadedSoundBank) {
        return g_soundBankHandles[bank];
    }
    if (bank == 0) {
        handle = g_soundBankHandles[0];
        if (handle != 0) {
            return handle;
        }
    } else {
        UnloadStagedBank();
        if (g_loadedSoundBank >= 0 && (handle = g_soundBankHandles[g_loadedSoundBank]) != 0) {
            UnloadSoundBank(handle);
            while (PollIopCommands() != 0) {
            }
            g_soundBankHandles[g_loadedSoundBank] = 0;
            NotifyIopBanksChanged();
        }
        g_loadedSoundBank = bank;
    }
    // The bank's disc location; read it once the disc is free.
    ClearKeyId(&location);
    const KeyRecord* key = &g_soundBankKeys[bank];
    s32 hasLocation;
    if (key == 0) {
        hasLocation = 0;
    } else {
        hasLocation = DecodeKeyLocation(&location, key) != 0;
    }
    if (hasLocation) {
        while (WaitDiscReady(0) != DISC_READY) {
        }
        SyncDiscRead(0);
        s32 loaded = LoadSoundBankAtLocation(location.first, 0);
        g_soundBankHandles[bank] = loaded;
        // The first load of a bank records which of its sounds loop.
        if (loaded != 0) {
            NotifyIopBanksChanged();
            if (g_soundBankLoaded[bank] == 0) {
                g_soundBankLoaded[bank] = 1;
                for (s32 i = 0; i < SOUND_ENTRY_COUNT; i++) {
                    if (g_soundEntries[i].bank == bank) {
                        g_soundEntryLoops[i] = TestSoundLoops(g_soundBankHandles[bank], g_soundEntries[i].index) != 0 || g_soundEntryForcedLoops[i] != 0;
                    }
                }
            }
        }
    }
    return g_soundBankHandles[bank];
}

// Loads the bank that sound entry entry belongs to (if needed) and gives its handle.
s32 EnsureSoundEntryBankLoaded(s32 entry)
{
    return EnsureSoundBankLoaded(g_soundEntries[entry].bank);
}

// Allocates a sound record's parameter block with the defaults: no sound, far range 3000, near
// range 300, volume 1, no repeat interval.
void InitSoundParams(SoundRecord** self)
{
    *self = (SoundRecord*)AllocateZeroedFrontMemory(sizeof(SoundRecord));
    (*self)->soundId = SOUND_EFFECT_NONE;
    (*self)->outerRange = 3000.0f;
    (*self)->innerRange = 300.0f;
    (*self)->baseVolume = 1.0f;
    (*self)->pitch = 0;
    (*self)->soundWord = 0;
    (*self)->intervalMin = -1.0f;
    (*self)->startParam = 0;
}

// Whether sound entry entry loops (goes on until stopped), loading its bank first if it was never
// loaded. StartSoundEffect passes the answer to InitSoundRecord as keepWhenFar.
s32 IsSoundEntryLooping(s32 entry)
{
    const SoundEntry* sound = g_soundEntries + entry;

    if (g_soundBankLoaded[sound->bank] == 0) {
        EnsureSoundEntryBankLoaded(entry);
    }
    return g_soundEntryLoops[entry];
}

// IOP reply callback (OpenKeyRecord): the stream voice has started, its request is no longer pending.
void ClearStreamVoicePending(s32 reply, s64 callbackArg)
{
    g_streamVoicePending = 0;
}

// Whether the stream voice is locked (StartLockedStreamVoice).
s32 IsStreamVoiceLocked(void) { return g_streamVoiceLocked; }

// Starts the streamed voice of a key record and locks it: stops any current stream voice, starts
// the stream, remembers it as g_streamVoice with its lock set and ducks the other channels to one
// half. Does nothing when the voice is already locked or the key is empty.
void StartLockedStreamVoice(KeyRecord* self)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    if (self == 0) {
        return;
    }
    // The stream's disc location; none, no stream. (Reached through a pointer, as retail keeps
    // its address in a register; naming the local directly changes the code.)
    KeyId location;
    KeyId* key;
    if (HasStreamVoice() != 0) {
        StopStreamVoice();
    }
    key = &location;
    ClearKeyId(key);
    if (DecodeKeyLocation(key, self) == 0) {
        return;
    }
    s32 voice = StartStreamedVoice(key->first, 0, 0, 0, VOICE_FULL_VOLUME, 0, 2, 0, 0);
    if (voice == 0) {
        return;
    }
    g_streamVoice = voice;
    g_streamVoiceLocked = 1;
    g_streamVoicePending = 0;
    // Duck every channel but channel 2 to one half (UpdateSoundEmitters restores them). Three
    // calls: a shared helper taking the factor stops GCC keeping 0.5 in one register.
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_MUSIC, 0.5f);
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 0, 0.5f);
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 3, 0.5f);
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
    // The stream's disc location; none, no stream. (Reached through a pointer, as retail keeps
    // its address in a register; naming the local directly changes the code.)
    KeyId location;
    KeyId* key;
    if (HasStreamVoice() != 0) {
        StopStreamVoice();
    }
    key = &location;
    ClearKeyId(key);
    s32 hasLocation = 0;
    if (self != 0) {
        hasLocation = DecodeKeyLocation(key, self) != 0;
    }
    if (hasLocation == 0) {
        return;
    }
    s32 voice = StartStreamedVoice(location.first, 0, 0, 0, VOICE_FULL_VOLUME, 0, 2, 0, 1);
    if (voice == 0) {
        return;
    }
    g_streamVoice = voice;
    g_streamVoicePending = 1;
    RequestStreamCallback(voice, ClearStreamVoicePending, (u32)voice);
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

// Sends a sound record's volume and pan to its voice. The pan (-1 left .. 1 right) goes as an
// angle in degrees, 0 straight ahead [inference]: (pan + 2) * 179.5 gives 359 at the centre down
// to 179.5 at the left, and a pan to the right wraps round by 359 to run 0 .. 179.5.
void ApplySoundRecordVolumePan(PlayingSound* self)
{
    s32 volume = (s32)(self->volume * VOICE_VOLUME_SCALE);
    s32 panAngle;
    if (0.0f < self->pan) {
        panAngle = (s32)((self->pan + 2.0f) * 179.5f) - 359;
    } else {
        panAngle = (s32)((self->pan + 2.0f) * 179.5f);
    }
    SetVoiceVolumePan(self->voice, volume, panAngle);
}

// Gives the stream voice a playing-sound record placed at an object with the given ranges and
// applies its volume and pan at once; the record is detached again (left to play out) when the
// caller gave no slot for its handle.
void PlaySoundAndApplyVolumePan(BaseObject* object, PlayingSound** handle, f32 farRange, f32 nearRange)
{
    s32 releaseHandle = 0;
    PlayingSound* ownHandle;
    PlayingSound** slot = handle;
    if (slot == 0) {
        releaseHandle = 1;
        slot = &ownHandle;
    }
    StartSoundEffect(SOUND_EFFECT_STREAM_VOICE, slot, object, 0, farRange, nearRange, 1.0f, 0.0f, 0.0f, 0, 0);
    if (*slot != 0) {
        ApplySoundRecordVolumePan(*slot);
        if (releaseHandle != 0) {
            ClearSoundRecordHandle(slot);
        }
    }
}

// Whether a stream voice is playing.
s32 HasStreamVoice(void)
{
    return g_streamVoice != 0;
}

LINKER_REMNANT(func_001BE990);

// Stops the stream voice (unless it is locked), waits until the IOP reports it stopped, spinning
// a short delay between queries, and forgets it.
void StopStreamVoice(void)
{
    s32 spin;
    if (g_streamVoiceLocked != 0) return;
    if (g_streamVoice == 0) return;
    StopSoundVoice(g_streamVoice);
    while ((spin = IsVoiceBusy(g_streamVoice)) != 0) {
        spin = 0x4E20;
        while (--spin >= 0) {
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

// Resumes the stream voice PauseStreamVoice paused, if there is one.
void ResumeStreamVoice(void)
{
    if (g_streamVoice != 0) {
        ResumeIopVoice(g_streamVoice);
    }
}

// Stops the staged bank's voice if it plays and leaves the bank loaded. RequestStagedBank calls
// it for a null record.
void StopStagedBankVoice(void)
{
    if (g_stagedBankState == STAGED_BANK_PLAYING) {
        StopSoundVoice(g_stagedBankVoice);
        g_stagedBankVoice = 0;
        g_stagedBankState = STAGED_BANK_LOADED;
    }
}

// IOP reply callback of the staged bank's load (RequestStagedBank): keeps the bank handle and marks
// the bank loaded, or forgets the record when the load failed (handle 0).
void StoreStagedBankHandle(s32 handle, s64 callbackArg)
{
    g_stagedBankHandle = handle;
    if (handle != 0) {
        NotifyIopBanksChanged();
        g_stagedBankState = STAGED_BANK_LOADED;
    } else {
        g_stagedBankRecord = 0;
        g_stagedBankState = STAGED_BANK_NONE;
    }
}

// Waits while the staged bank is loading and IOP commands are still pending.
static inline void WaitForStagedBankLoad(void)
{
    while (PollIopCommands() != 0 && g_stagedBankState == STAGED_BANK_LOADING) {
        SyncDataCache(0);
    }
}

// Asks for the staged sound bank of a key record to be loaded in the background (nothing when it is
// already staged): lets a load in flight finish, unloads the old staged bank and starts the load
// of the new one, with StoreStagedBankHandle taking the handle. A null record stops the staged
// bank's voice.
void RequestStagedBank(KeyRecord* self)
{
    KeyId location;
    s32 sameBank;
    s32 hasLocation;

    if (self == 0) {
        StopStagedBankVoice();
        return;
    }
    // The same bank (by the record's id words) already staged or loading: nothing to do.
    KeyRecord* staged = (KeyRecord*)g_stagedBankRecord;
    // (The null tests repeat the inline key comparison and decoding retail compiled in; without
    // them the code changes.)
    if (self == staged) {
        sameBank = 1;
    } else if (self == 0) {
        sameBank = 0;
    } else if (staged == 0) {
        sameBank = 0;
    } else {
        sameBank = ((self->idA ^ self->idB) ^ (staged->idA ^ staged->idB)) == 0;
    }
    if (sameBank != 0 && g_stagedBankState != STAGED_BANK_NONE) {
        return;
    }
    // Let a load in flight finish, drop the old bank and start loading the new one.
    WaitForStagedBankLoad();
    UnloadStagedBank();
    g_stagedBankRecord = (s32)self;
    ClearKeyId(&location);
    // The decoded words are stored first then second here (DecodeKeyLocation's order changes the code).
    if (self == 0) {
        hasLocation = 0;
    } else {
        s32 second = self->wordB ^ self->maskB;
        location.first = self->wordA ^ self->maskA;
        location.second = second;
        hasLocation = second != 0;
    }
    if (hasLocation != 0) {
        g_stagedBankState = STAGED_BANK_LOADING;
        SyncDiscRead(0);
        StartSoundBankLoad(location.first, 0, StoreStagedBankHandle, 0);
    }
}

// Requests the staged sound bank of a key record, waits for it to finish loading and starts its
// voice at full volume.
void PlayStagedBank(void* self)
{
    RequestStagedBank((KeyRecord*)self);
    if (self == 0) return;
    WaitForStagedBankLoad();
    if (g_stagedBankState == STAGED_BANK_LOADED) {
        s32 voice = StartSoundVoice(g_stagedBankHandle, 0, VOICE_FULL_VOLUME, -1, 0, 0);
        g_stagedBankVoice = voice;
        if (voice == 0) return;
        g_stagedBankState = STAGED_BANK_PLAYING;
    }
}

// Silences the music through its own row of factors (placed_object.cpp's caller);
// RestoreVolumeChannel2 brings it back.
void SilenceVolumeChannel2(void)
{
    SetVolumeChannelFactor(VOLUME_ROW_MUSIC_SILENCE, VOLUME_CHANNEL_MUSIC, 0.0f);
}

// Gives the music back the volume SilenceVolumeChannel2 took away.
void RestoreVolumeChannel2(void)
{
    SetVolumeChannelFactor(VOLUME_ROW_MUSIC_SILENCE, VOLUME_CHANNEL_MUSIC, 1.0f);
}

// Pauses the staged bank's voice; ResumeStagedBankVoice resumes it.
void PauseStagedBankVoice(void)
{
    PauseIopVoice(g_stagedBankVoice);
}

// Resumes the staged bank's voice PauseStagedBankVoice paused.
void ResumeStagedBankVoice(void)
{
    ResumeIopVoice(g_stagedBankVoice);
}

// Takes a sound level entry from the world's pool, clears it and links it into the level list.
void* AllocateSoundLevelEntry(void)
{
    void* entry = PopFreeSlot(&g_currentWorld->soundLevelEntryPool);
    if (entry != 0) {
        FillMemory((u8*)entry, 0, sizeof(SoundLevelEntry));
        AppendToList(&g_currentWorld->soundLevelEntries, entry);
    }
    return entry;
}

// Unlinks a sound level entry and gives it back to the world's pool.
void RemoveSoundLevelEntry(void* self)
{
    RemoveFromList(&g_currentWorld->soundLevelEntries, self);
    PushFreeSlot(&g_currentWorld->soundLevelEntryPool, self);
}

// Removes every sound level entry of the world, sends the IOP level 0 and resets the current and
// previous levels. StopAllSoundsAndWait calls it.
void ClearSoundLevels(void)
{
    ListFrame it;
    ListWalkSteps::Begin(&it, &g_currentWorld->soundLevelEntries);
    SoundLevelEntry* entry;
    for (entry = (SoundLevelEntry*)ListWalkSteps::Next(&it); entry != 0; entry = (SoundLevelEntry*)ListWalkSteps::Next(&it)) {
        RemoveSoundLevelEntry(entry);
    }
    SendIopSoundLevel(SOUND_LEVEL_IOP_BIAS);
    g_soundLevelBelowZero = 0;
    ListWalkSteps::End(&it);
    g_previousSoundLevel = 0;
    g_currentSoundLevel = 0;
}

// Adds a sound level entry holding level (clamped to SOUND_LEVEL_MIN..SOUND_LEVEL_MAX); when it is
// higher than the current level (or the list was empty) it becomes the current level, and
// UpdateSoundEmitters steps the IOP from the old one (g_previousSoundLevel) toward it.
SoundLevelEntry* PushSoundLevel(s32 level)
{
    s32 wasEmpty = IsListEmpty(&g_currentWorld->soundLevelEntries);
    SoundLevelEntry* entry = (SoundLevelEntry*)AllocateSoundLevelEntry();
    s32 highest = SOUND_LEVEL_MAX;
    s32 clamped = SOUND_LEVEL_MIN;
    if (level >= SOUND_LEVEL_MIN) {
        if (highest < level) clamped = highest; else clamped = level;
    }
    if (entry != 0) {
        entry->level = clamped;
        s32 current = g_currentSoundLevel;
        if (current < clamped || wasEmpty != 0) {
            g_currentSoundLevel = clamped;
            g_previousSoundLevel = current;
        }
    }
    return entry;
}

// Sets g_currentSoundLevel to the highest level among the world's sound level entries, or to 0
// when there are none (the floor for a non-empty list is SOUND_LEVEL_MIN). ReleaseSoundLevel and
// RemoveSoundLevelAndRecompute call it after removing an entry that held the current level.
void RecomputeSoundLevel(SoundLevelEntry* removed)
{
    ListFrame it;
    ObjectList* entries = &g_currentWorld->soundLevelEntries;
    ListWalkSteps::Begin(&it, entries);
    if (IsListEmpty(entries) != 0) {
        g_currentSoundLevel = 0;
    } else {
        g_currentSoundLevel = SOUND_LEVEL_MIN;
        SoundLevelEntry* entry;
        for (entry = (SoundLevelEntry*)ListWalkSteps::Next(&it); entry != 0; entry = (SoundLevelEntry*)ListWalkSteps::Next(&it)) {
            s32 level = entry->level;
            if (g_currentSoundLevel < level) {
                g_currentSoundLevel = level;
            }
        }
    }
    ListWalkSteps::End(&it);
}

// Removes a sound level entry; if it held the current level, recomputes the level and sends it to
// the IOP at once, gives the music its full volume back and marks the level settled.
void ReleaseSoundLevel(SoundLevelEntry* self)
{
    if (self != 0) {
        s32 level = self->level;
        RemoveSoundLevelEntry(self);
        if (level == g_currentSoundLevel) {
            RecomputeSoundLevel(self);
            s32 current = g_currentSoundLevel;
            if (current >= 0) {
                g_soundLevelBelowZero = 0;
            }
            g_previousSoundLevel = current;
            SendIopSoundLevel(current + SOUND_LEVEL_IOP_BIAS);
            SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, 1.0f);
            g_previousSoundLevel = SOUND_LEVEL_SETTLED;
        }
    }
}

// Removes a sound level entry and, when it held the current level, recomputes the level, which
// UpdateSoundEmitters then steps the IOP toward.
void RemoveSoundLevelAndRecompute(SoundLevelEntry* self)
{
    if (self == 0) {
        return;
    }
    s32 level = self->level;
    RemoveSoundLevelEntry(self);
    if (level == g_currentSoundLevel) {
        g_previousSoundLevel = level;
        RecomputeSoundLevel(self);
    }
}

// Brings the sound system up at start: clears the bank handles, starts the IOP command channels,
// loads bank 0, resets the sound level and the volume factors and sends the IOP its channel set-up.
void InitSoundSystem(void)
{
    FillMemory(g_soundBankHandles, 0, sizeof(g_soundBankHandles));
    InitIopCommandChannels();
    EnsureSoundBankLoaded(0);
    EnableIopDiscAccess(1, 0x2000, 1, 1);
    SendIopSoundLevel(SOUND_LEVEL_IOP_BIAS);
    ResetVolumeChannelFactors();
    QueueIopCommandD(0, 1);
    QueueIopChannelConfig(0, 0, 0x2F);
    QueueIopChannelConfig(1, 0x18, 0x2F);
    QueueIopChannelConfig(3, 0x18, 0x2F);
    QueueIopChannelConfig(2, 0x18, 0x2F);
    QueueIopCommand51(2, 4);
}

LINKER_REMNANT(func_001BF1E8);

// Whether UpdateSoundEmitters is switched off (it then leaves every playing sound as it is).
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
            // fade = how far the sound still is inside the far range, as a fraction of the fade band.
            Camera* camera = g_camera;
            Vec4 toSound;
            f32 fadeBand = farRange - nearRange;
            f32 insideFar = farRange - distance;
            Vu0::Q(toSound) = Vu0::Sub(Vu0::Q(*(Vec4*)pos), Vu0::Q(*(Vec4*)camera->position));
            Vu0::Q(toSound) = Vu0::DivX(Vu0::Q(toSound), Vu0::Length(Vu0::Q(toSound)));
            f32 across = Vu0::ToFloat(Vu0::Dot(Vu0::Q(toSound), Vu0::Q(*(Vec4*)camera->rotationRow1)));
            f32 fade = insideFar / fadeBand;
            *pan = -across * 0.7f * (1.0f - fade);
            *volume = baseVolume * fade;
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
    Vec4 offset;
    Vec4 weighted;
    Vec4 alongScale;
    Camera* camera = g_camera;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*position), Vu0::Q(*listener));
    f32 zoom = camera->targetController.zoomFraction;
    u128 side = Vu0::Sub(Vu0::Q(offset), Vu0::MulX(Vu0::Q(camera->forward), Vu0::Dot(Vu0::Q(offset), Vu0::Q(camera->forward))));
    Vu0::Q(alongScale) = Vu0::FromFloat(1.0f / ((1.0f - zoom) + zoom * 10.0f));
    u128 along = Vu0::MulX(Vu0::Q(camera->forward), Vu0::Dot(Vu0::Q(offset), Vu0::Q(camera->forward)));
    Vu0::Q(weighted) = Vu0::Add(side, Vu0::MulX(along, Vu0::Q(alongScale)));
    return Vu0::ToFloat(Vu0::Length(Vu0::Q(weighted)));
}

ASM_FUNC(func_001BF398);

// Where sounds are heard from: the active switched collider's position (worldPos) when it has
// one and its camera is free, otherwise the camera's position.
void* GetSoundListenerPosition(void)
{
    SwitchedCollider* collider = (SwitchedCollider*)GetActiveSwitchedCollider();
    u8* listener;
    if (collider != 0 && collider->desc05()->isCameraFree(collider) != 0) {
        listener = (u8*)&collider->worldPos;
    } else {
        listener = (u8*)g_camera->position;
    }
    return listener;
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
        Vec4 relativeVel;
        Vec4 toListener;
        Vec4 sourceVel;
        Vec4 listenerVel;
        ComputeObjectMotionInFrame(source, 0, &source->worldPos, &sourceVel, 0, 0, 0);
        ComputeObjectMotionInFrame(listener, 0, &listener->worldPos, &listenerVel, 0, 0, 0);
        Vu0::Q(relativeVel) = Vu0::Sub(Vu0::Q(sourceVel), Vu0::Q(listenerVel));
        // The closing speed times 3600 * 6.25e-6 (= 0.0225) times the scale goes to the pitch table.
        f32 scale = self->dopplerScale * 3600.0f;
        Vu0::Q(toListener) = Vu0::Sub(Vu0::Q(listener->worldPos), Vu0::Q(source->worldPos));
        u128 unit = Vu0::DivX(Vu0::Q(toListener), Vu0::Length(Vu0::Q(toListener)));
        self->pitchOffset = ConvertSpeedToPitchOffset((s32)(Vu0::ToFloat(Vu0::Dot(unit, Vu0::Q(relativeVel))) * scale * 6.24999984e-06f));
    } else {
        self->pitchOffset = 0;
    }
}

// The distance function used for sounds: the camera-weighted one while the target camera
// controller is on top with 1 or 2 on its stack, otherwise the plain distance.
ListenerDistanceFn ChooseSoundListenerFunction(void)
{
    s32 mode;
    if (IsTopCameraController(&g_camera->targetController) == 0) return MeasureListenerDistance;
    mode = PeekStackValue(&g_camera->targetController);
    if (mode >= 3) return MeasureListenerDistance;
    if (mode <= 0) return MeasureListenerDistance;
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
// (pan is a float; its s32* type is part of the function's symbol, so it stays.)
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

// Takes a playing-sound record from the world's pool, clears it and links it into the record list.
void* AllocateSoundRecord(void)
{
    void* record = PopFreeSlot(&g_currentWorld->soundRecordPool);
    if (record) {
        FillMemory(record, 0, sizeof(PlayingSound));
        AppendToList(&g_currentWorld->soundRecords, record);
    }
    return record;
}

// Detaches a record from the caller's handle slot: the record's owner is cleared and the slot
// set to null (the sound goes on playing).
void ClearSoundRecordHandle(PlayingSound** slot)
{
    PlayingSound* record = *slot;
    record->owner = 0;
    *slot = 0;
}

// Clears the owner's handle, invalidates the record's serial (so a late IOP reply no longer
// matches it) and returns it to the pool.
void FreeSoundRecord(PlayingSound* self)
{
    if (self->owner != 0) {
        *self->owner = 0;
    }
    self->serial = -1;
    RemoveFromList(&g_currentWorld->soundRecords, self);
    PushFreeSlot(&g_currentWorld->soundRecordPool, self);
}

// Stops a sound record's voice, at once for a fadeTime of 0 or with a fade of fadeTime * 0.24
// units, and frees the record.
void StopSoundRecord(PlayingSound* self, s32 fadeTime)
{
    if (self != 0) {
        if (fadeTime == 0) {
            StopSoundVoice(self->voice);
        } else {
            s32 fadeUnits = (s32)((f32)fadeTime * 0.24000001f);
            FadeOutSoundVoice(self->voice, -4, fadeUnits, 2);
        }
        FreeSoundRecord(self);
    }
}

// Sets the pitch of a sound record's voice: the sound's own base pitch plus the pitch (1524 units
// per octave) and the Doppler offset, clamped to the 16-bit range. It does nothing when the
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
    s32 voicePitch = self->pitchBase + (s32)(self->pitch * VOICE_PITCH_SCALE) + self->pitchOffset;
    SetVoicePitch(self->voice, self->Clamp(voicePitch, -0x8000, 0x7FFF));
}

// Changes a sound record's base volume, scaling its current (distance-faded) volume by the same
// ratio, and sends it.
void SetSoundRecordVolume(PlayingSound* self, f32 volume)
{
    if (self != 0) {
        f32 ratio = volume / self->baseVolume;
        f32 current = self->volume;
        self->baseVolume = volume;
        self->volume = current * ratio;
        ApplySoundRecordVolumePan(self);
    }
}

// Fills a playing-sound record (the link kept): its owner slot, the object it follows or position,
// far and near range, base volume, pitch and Doppler scale, a serial number, a random poll tick,
// the optional repeat interval and range (-1 when none), and whether it is positional; then its
// first volume, pan and Doppler offset.
void InitSoundRecord(PlayingSound* self, PlayingSound** owner, s32 keepWhenFar, BaseObject* object, Quad16* position, f32 farRange, f32 nearRange, f32 baseVolume, f32 pitch, f32 dopplerScale, U64P* interval, U64P* ambientDistance)
{
    // Clear the record but keep its list link; an object's position overrides the one given.
    U64P keep = self->link;
    FillMemory(self, 0, sizeof(PlayingSound));
    self->link = keep;
    if (object) position = (Quad16*)&((PlacedObject*)object)->worldPos;
    self->owner = owner;
    if (owner) *owner = self;
    self->pitch = pitch;
    self->dopplerScale = dopplerScale;
    s32 serial = g_nextSoundRecordId;
    self->serial = serial++;
    self->keepWhenFar = keepWhenFar;
    self->object = object;
    self->farRange = farRange;
    self->nearRange = nearRange;
    self->baseVolume = baseVolume;
    self->finished = 0;
    g_nextSoundRecordId = serial;
    // A random poll tick spreads the records' voice polls over four frames.
    self->pollTick = RandomIntInRange(0, 3);
    if (interval) self->interval.bytes = *interval; else self->interval.value = -1.0f;
    if (ambientDistance) self->ambientDistance.bytes = *ambientDistance; else self->ambientDistance.value = -1.0f;
    if (position) self->position = *position;
    // Positional when it has a place or repeats; then its first volume, pan and Doppler offset.
    s32 positional = 0;
    if (position || self->interval.value >= 0.0f) positional = 1;
    self->positional = positional;
    ComputeSoundAttenuation(position, &self->volume, (s32*)&self->pan, baseVolume, farRange, nearRange);
    ComputeSoundRecordDoppler(self);
}

// Starts the voice of a playing-sound record for sound entry entry (or the stream voice): loads
// the entry's bank and starts its voice when the record is audible and not a repeating one, with
// its Doppler, pitch and volume set; otherwise the record starts silent.
void StartSoundRecordVoice(PlayingSound* self, s32 entry)
{
    s32 bank;
    s32 index;
    // The stream voice is already playing; another sound's bank is loaded first.
    if (entry != SOUND_EFFECT_STREAM_VOICE) {
        bank = EnsureSoundEntryBankLoaded(entry);
        index = g_soundEntries[entry].index;
        self->bank = bank;
    }
    self->entry = entry;
    self->startTime = g_gameClock.time;
    if (entry == SOUND_EFFECT_STREAM_VOICE) {
        // (Passed through index: storing g_streamVoice directly changes the register use.)
        index = g_streamVoice;
        self->silent = 0;
        self->voice = index;
        return;
    }
    // Only an audible, non-repeating sound starts now; the others wait silent for
    // UpdateSoundEmitters.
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
// range, on the ground plane. Each range is a pair of floats, low then high.
void ScheduleAmbientSoundRecord(PlayingSound* self)
{
    self->nextTime = g_gameClock.time + RandomFloatInRange(self->interval.value, (&self->interval.value)[1]);
    if (self->object == 0) {
        f32 angle = RandomFloatInRange(0.0f, 6.2831855f); // a full turn, 2 pi
        f32 distance = RandomFloatInRange(self->ambientDistance.value, (&self->ambientDistance.value)[1]);
        u128 offset = Vu0::FromFloats(Cosine(angle) * distance, Sine(angle) * distance, 0.0f);
        Vu0::Q(self->position) = offset;
        Vu0::Q(self->position) = Vu0::Add(offset, Vu0::Q(*(Vec4*)GetSoundListenerPosition()));
    }
}

// Plays a sound (an index into g_soundEntries, or SOUND_EFFECT_NONE / SOUND_EFFECT_STREAM_VOICE).
// With an object, a position or an out slot it makes a playing-sound record (far and near range,
// base volume, pitch, Doppler scale, and a repeat interval and distance range for an ambient
// sound), with *out set to it; otherwise it is a one-shot voice at that volume and pitch.
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance) {
    PlayingSound* record;
    s32 loops;
    if (id == SOUND_EFFECT_NONE) return;
    // A sound of a bank other than bank 0 plays only in the world that uses that bank.
    if (id != SOUND_EFFECT_STREAM_VOICE) {
        s32 bank = g_soundEntries[id].bank;
        if (bank > 0 && bank != g_currentWorld->soundBank) return;
        loops = IsSoundEntryLooping(id);
    } else {
        loops = 0;
    }
    record = 0;
    if (position || object || out) {
        // A one-off sound gets a record only while it is audible now (a probe record measures it);
        // a looping or repeating one always does.
        if (loops == 0 && (interval == 0 || *interval < 0.0f)) {
            PlayingSound probe;
            InitSoundRecord(&probe, out, 0, object, (Quad16*)position, farRange, nearRange, volume, pitch, dopplerScale, 0, 0);
            if (probe.volume != 0.0f) {
                record = (PlayingSound*)AllocateSoundRecord();
                if (record) {
                    probe.link = record->link;
                    *record = probe;
                }
            } else if (id == SOUND_EFFECT_STREAM_VOICE) {
                SetVoiceVolumePan(g_streamVoice, 0, 0);
            }
            if (out) *out = record;
        } else {
            record = (PlayingSound*)AllocateSoundRecord();
            if (!record) return;
            InitSoundRecord(record, out, loops, object, (Quad16*)position, farRange, nearRange, volume, pitch, dopplerScale, (U64P*)interval, ambientDistance);
        }
        // A repeating sound starts at a random time within its first interval.
        if (record) {
            if (0.0f <= record->interval.value) {
                ScheduleAmbientSoundRecord(record);
                record->nextTime = g_gameTime + RandomFloatInRange(0.0f, record->interval.value);
            }
            StartSoundRecordVoice(record, id);
        }
    } else {
        // No place and no handle: a plain voice.
        s32 bankHandle = EnsureSoundEntryBankLoaded(id);
        StartSoundVoice(bankHandle, g_soundEntries[id].index, (s32)(volume * VOICE_VOLUME_SCALE), 0, (s32)(pitch * VOICE_PITCH_SCALE), 0);
    }
}

// IOP reply callback (UpdateSoundEmitters' voice poll): on reply 0, the voice has ended, marks
// the record finished if its serial still equals the one in the argument's high word (the low
// word is the record's address).
void MarkSoundRecordIfIdMatches(s32 reply, s64 callbackArg)
{
    if (reply == 0) {
        s32 serial = (s32)(callbackArg >> 32);
        PlayingSound* record = (PlayingSound*)(s32)(callbackArg & 0xFFFFFFFFu);
        if (record->serial == serial) {
            record->finished = 1;
        }
    }
}

// Sets the world-fade row of the volume factors to factor for channels 0, 2 and 3, and for the
// music too when includeMusic is set (warp_menu.cpp fades the sound out while a world loads).
void SetVolumeChannel6Factors(s32 includeMusic, f32 factor)
{
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, 0, factor);
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, 2, factor);
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, 3, factor);
    if (includeMusic) {
        SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, VOLUME_CHANNEL_MUSIC, factor);
    }
}

// The sound system's per-frame update: lets go of a finished stream voice, steps the IOP sound
// level one notch toward the wanted level, and walks the world's playing sounds: stops those whose
// object is gone, schedules repeating ones, silences or stops those past their far range, and
// updates volume, pan and Doppler pitch for the rest.
void UpdateSoundEmitters(void)
{
    PlayingSoundFrame it;
    if (IsSoundEmitterUpdateDisabled() != 0) return;
    void* listener = GetSoundListenerPosition();
    ListenerDistanceFn measureDistance = ChooseSoundListenerFunction();
    u8* records = (u8*)&g_currentWorld->soundRecords;
    ListFrame* outer = g_activeListFrames;
    it.list = records;
    it.link = records;
    it.offset = ((ObjectList*)records)->offset;
    it.prev = outer;
    g_activeListFrames = &it;
    // A stream voice that has ended: let it go, and undo a locked one's ducking.
    if (g_streamVoice != 0 && IsVoiceBusy(g_streamVoice) == 0) {
        if (g_streamVoiceLocked != 0) {
            SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_MUSIC, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 0, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 3, 1.0f);
        }
        g_streamVoice = 0;
        g_streamVoiceLocked = 0;
        g_streamVoicePending = 0;
    }
    // Move the IOP's sound level (g_previousSoundLevel) toward the wanted one: straight up when it
    // rises above 0, otherwise one notch every three frames, the music fading to two thirds as the
    // level goes down to -20.
    if (g_previousSoundLevel != SOUND_LEVEL_SETTLED) {
        s32 rising = g_previousSoundLevel < g_currentSoundLevel;
        if (g_currentSoundLevel > 0 && rising) {
            SendIopSoundLevel(g_currentSoundLevel + SOUND_LEVEL_IOP_BIAS);
            g_previousSoundLevel = g_currentSoundLevel;
            SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, 1.0f);
            g_soundLevelBelowZero = 0;
        } else {
            g_soundLevelStepCountdown = g_soundLevelStepCountdown - 1;
            if (g_soundLevelStepCountdown < 0) {
                s32 iopLevel = g_previousSoundLevel;
                s32 stepped = (g_currentSoundLevel < iopLevel) ? iopLevel - 1 : iopLevel + 1;
                g_soundLevelBelowZero = (u32)stepped >> 31;
                g_previousSoundLevel = stepped;
                SendIopSoundLevel(stepped + SOUND_LEVEL_IOP_BIAS);
                if (g_previousSoundLevel < 0) {
                    // depth: 0 at level 0 to 1 at level -20; the music keeps 1 - depth / 3. (The
                    // constants sit in locals: written inline, in a clamp with or without a
                    // separate result, GCC orders the loads differently.)
                    f32 level = (f32)g_previousSoundLevel;
                    f32 depthPerLevel = -0.05f;
                    f32 zero = 0.0f;
                    f32 one = 1.0f;
                    f32 rawDepth = level * depthPerLevel;
                    f32 depth;
                    if (rawDepth < zero) depth = zero;
                    else if (one < rawDepth) depth = one;
                    else depth = rawDepth;
                    f32 kept = depth * 0.6666667f;
                    SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, (1.0f - depth) + kept);
                }
                g_soundLevelStepCountdown = g_soundLevelStepCountdown + SOUND_LEVEL_STEP_FRAMES;
            }
        }
        // Reached (or passed) the wanted level: send it exactly and settle.
        if (rising ? !(g_previousSoundLevel < g_currentSoundLevel) : !(g_previousSoundLevel > g_currentSoundLevel)) {
            g_soundLevelBelowZero = (u32)g_previousSoundLevel >> 31;
            SendIopSoundLevel(g_currentSoundLevel + SOUND_LEVEL_IOP_BIAS);
            g_previousSoundLevel = SOUND_LEVEL_SETTLED;
        }
    }
    PlayingSound* sound;
    while ((sound = it.Next()) != 0) {
        u8* soundPos;
        f32 distance;
        // A sound whose object has left the world stops.
        if (sound->object != 0 && IsObjectAttached(sound->object) == 0) {
            StopSoundRecord(sound, 0);
            continue;
        }
        // A voice the IOP reported finished: a repeating sound waits for its next time, a
        // one-off tells its object and ends unless it is kept; every fourth frame the voice is
        // polled.
        if (sound->silent == 0) {
            if (sound->finished != 0) {
                if (0.0f <= sound->interval.value) {
                    sound->voice = 0;
                } else {
                    if (sound->object != 0) sound->object->desc->sendNotification(sound->object, NOTIFY_SOUND_FINISHED, sound);
                    // (A jump to the far-range stop below: a StopSoundRecord + continue of its
                    // own here, or a brace block round the far-range test, swaps two registers.)
                    if (sound->keepWhenFar == 0) goto stopRecord;
                    StopSoundVoice(sound->voice);
                    sound->voice = 0;
                }
                sound->finished = 0;
                sound->silent = 1;
                continue;
            }
            sound->pollTick = (sound->pollTick + 1) % 4;
            if (sound->pollTick == 0) {
                RequestVoiceCallback(sound->voice, MarkSoundRecordIfIdMatches, ((s64)sound->serial << 32) | (s64)(s32)sound);
            }
        }
        // A repeating sound plays again at its next time (silent ones at most one a second).
        if (0.0f <= sound->interval.value) {
            GameClock* clock = &g_gameClock;
            if (clock->time < sound->nextTime) {
                if (sound->silent != 0) continue;
            } else {
                ScheduleAmbientSoundRecord(sound);
                if (sound->silent != 0) {
                    if (clock->time - g_lastSilentSoundTime < 1.0f) continue;
                    g_lastSilentSoundTime = clock->time;
                }
            }
        }
        // Beyond the far range a sound goes silent (if kept or repeating) or stops; within it,
        // its volume and pan follow the distance.
        if (sound->positional == 0) continue;
        soundPos = (u8*)&sound->position;
        if (sound->object != 0) soundPos = (u8*)&((PlacedObject*)sound->object)->worldPos;
        distance = measureDistance(listener, soundPos);
        if (sound->farRange < distance) {
            if (0.0f <= sound->interval.value) continue;
            if (sound->silent != 0) continue;
            if (sound->keepWhenFar != 0 || 0.0f < sound->nextTime) {
                StopSoundVoice(sound->voice);
                sound->voice = 0;
                sound->silent = 1;
                continue;
            }
        stopRecord:
            StopSoundRecord(sound, 0);
            continue;
        }
        ComputeSoundVolumeAndPan(distance, soundPos, &sound->volume, &sound->pan, sound->baseVolume, sound->farRange, sound->nearRange);
        // A silent sound back in range starts its voice again; then pitch, Doppler, volume and
        // pan.
        if (sound->silent != 0 && sound->entry != SOUND_EFFECT_STREAM_VOICE) {
            sound->voice = StartSoundVoice(sound->bank, g_soundEntries[sound->entry].index, 0, 0, 0, 0);
            sound->silent = 0;
        }
        ComputeSoundRecordDoppler(sound);
        SetSoundRecordPitch(sound, sound->pitch);
        ApplySoundRecordVolumePan(sound);
    }
    PollIopCommands();
    g_activeListFrames = it.prev;
}

// Sets IOP volume channel 8 (16 in PAL) to volume, scaled by 1024; on_off_object.cpp turns it
// down to 0, ResetVolumeChannelFactors back to 1.
void SetIopVolumeChannel8(f32 volume)
{
    SetIopVolumeChannel(8, (s32)(volume * VOICE_VOLUME_SCALE));
}

// Sets the IOP volume of a channel to the product of that channel's column of every row of
// g_volumeChannelFactors, clamped to 0..1 and scaled by 1024.
void ApplyVolumeChannelFactors(s32 column)
{
    f32 product = 1.0f;
    for (s32 row = 0; row < VOLUME_ROW_COUNT; row++) {
        product = product * g_volumeChannelFactors[row][column];
    }

    f32 one = 1.0f;

    if (product < 0.0f) {
        product = 0.0f;
    } else if (one < product) {
        product = one;
    }

    SetIopVolumeChannel(column, (s32)(product * VOICE_VOLUME_SCALE));
}

// Sets one factor and re-applies the channel it belongs to.
void SetVolumeChannelFactor(s32 row, s32 column, f32 value)
{
    g_volumeChannelFactors[row][column] = value;
    ApplyVolumeChannelFactors(column);
}

// Restores the default volume channel factors and re-applies the four channels, then applies the
// save data's sound options (Music: Off, Speakers: Mono). InitSoundSystem calls it.
void ResetVolumeChannelFactors(void)
{
    CopyMemory(g_volumeChannelFactors, g_defaultVolumeChannelFactors, sizeof(g_volumeChannelFactors));
    SetIopVolumeChannel8(1.0f);
    for (s32 channel = 0; channel < VOLUME_CHANNEL_COUNT; channel++) {
        ApplyVolumeChannelFactors(channel);
    }
    SilenceVolumeChannel3(g_saveData->optionFlags & GAME_OPTION_MUSIC_OFF);
    ApplySoundOptionFlag(g_saveData->optionFlags & GAME_OPTION_SPEAKERS_MONO);
}

// The Music option: silences the music through its option row when musicOff is set, else
// restores it.
void SilenceVolumeChannel3(s32 musicOff)
{
    SetVolumeChannelFactor(VOLUME_ROW_MUSIC_OPTION, VOLUME_CHANNEL_MUSIC, musicOff ? 0.0f : 1.0f);
}

// The Speakers option: passes mono (set) or stereo on to the IOP.
void ApplySoundOptionFlag(s32 mono)
{
    SetIopSoundOptionFlag(mono != 0);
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

// Sends IOP channel 2 a setting: the value g_iopChannel2Values gives for index, then value twice.
static inline void SendIopChannel2Setting(s32 index, s32 value)
{
    SetIopChannelValue(2, g_iopChannel2Values[index]);
    SetIopChannelValuePair(2, value, value);
}

// Pushes a setting (a value index and a pair value) for IOP channel 2 onto the world's stack of
// four and sends it; does nothing when the stack is full.
void PushIopChannel2Setting(World* self, s32 index, s32 value)
{
    if ((u32)self->channel2Count < IOP_CHANNEL2_STACK_MAX) {
        SendIopChannel2Setting(index, value);
        self->channel2[self->channel2Count].index = index;
        self->channel2[self->channel2Count].value = value;
        self->channel2Count++;
    }
}

// Drops the top setting of the world's IOP channel 2 stack and re-sends the one below it (the
// last one is never dropped).
void PopIopChannel2Setting(World* self)
{
    s32 count = self->channel2Count;
    if (count >= 2) {
        self->channel2Count = count - 1;
        SetIopChannelValue(2, g_iopChannel2Values[self->channel2[count - 2].index]);
        SetIopChannelValuePair(2, self->channel2[self->channel2Count - 1].value, self->channel2[self->channel2Count - 1].value);
    }
}

// Replaces the whole IOP channel 2 stack with a single setting and sends it.
void SetIopChannel2Setting(World* self, s32 index, s32 value)
{
    SendIopChannel2Setting(index, value);
    self->channel2[0].index = index;
    self->channel2[0].value = value;
    self->channel2Count = 1;
}

// Appends a sound entry (up to 16) with the default repeat and range to the world.
void AddWorldSoundEntry(World* self, s32 sound)
{
    if (self->soundCount < WORLD_SOUND_ENTRY_MAX) {
        WorldSoundEntry* entry = &self->soundEntries[self->soundCount];
        entry->sound = sound;
        entry->repeat = g_defaultSoundRepeat;
        entry->range = g_defaultSoundRange;
        self->soundCount++;
    }
}

// Sets the ranges of the world's last sound entry from a 2D point: 8000 minus 50 times its y
// and x.
void SetLastWorldSoundEntryFromPoint(World* self, Point2* point)
{
    s32 count = self->soundCount;
    if (count != 0) {
        WorldSoundEntry* entry = &self->soundEntries[count - 1];
        entry->range0 = 8000.0f - point->y * 50.0f;
        entry->range1 = 8000.0f - point->x * 50.0f;
    }
}

// Sets the repeat value of the world's last sound entry.
void SetLastWorldSoundEntryValues(World* self, U64P* repeat)
{
    if (!self->soundCount) return;
    WorldSoundEntry* entry = &self->soundEntries[self->soundCount - 1];
    entry->repeat = *repeat;
}

// Starts the sound of each of the world's sound entries (the looping ambience placed in the
// level), with the entry's own repeat and range values and the default 8000/3000 ranges.
void StartWorldSoundEntries(World* self)
{
    for (s32 i = 0; i < self->soundCount; i++) {
        WorldSoundEntry* entry = &self->soundEntries[i];
        StartSoundEffect(entry->sound, (PlayingSound**)g_worldSoundHandle, 0, 0, 8000.0f, 3000.0f, 1.0f, 0.0f, 0.0f, (f32*)&entry->repeat, &entry->range);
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

// The cached value of voice parameter index.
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
    for (s32 i = 0; i < CACHED_VOICE_PARAM_COUNT; i++) {
        SetCachedVoiceParam(i, 0);
    }
}

extern const RandomWalkSteps g_randomWalkSteps = { { { -5, -5, -5, -5, -5, -5 }, { -5, -5, -5, -5, -5, 1 }, { -5, -5, -5, -5, 1, 1 }, { -5, -5, -5, 1, 1, 1 }, { -5, -5, 1, 1, 1, 1 }, { -5, 1, 1, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1 } } };
extern const RandomWalkRows g_randomWalkRows = { { 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4, 3, 2, 1, 0 } };

// One step of a biased random walk: from the current position (-12 to 12) it adds one of six steps
// chosen at random from the row of that position, and gives the new position. Low positions use
// row 6 (all +1), high ones rows 4 to 0 (more and more -5s), so the walk keeps near the top.
// PlaySoundWithWanderingPitch uses it as the pitch of a sound.
s32 StepBiasedRandomWalk()
{
    RandomWalkSteps steps = g_randomWalkSteps;
    RandomWalkRows rows = g_randomWalkRows;
    s32 choice = RandomIntInRange(0, 5);
    g_randomWalkPosition += steps.v[rows.v[g_randomWalkPosition + RANDOM_WALK_CENTRE]][choice];
    return g_randomWalkPosition;
}

// While g_soundLevelBelowZero is set, plays its drone at half volume with a pitch that wanders by
// the biased random walk, in semitones (twelfths of an octave).
void PlaySoundWithWanderingPitch(void)
{
    if (g_soundLevelBelowZero != 0) {
        f32 semitones = (f32)StepBiasedRandomWalk();
        StartSoundEffect(SOUND_EFFECT_LOW_LEVEL_DRONE, 0, 0, 0, 0.0f, 0.0f, 0.5f, semitones * 0.083333336f, 0.0f, 0, 0);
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
// removeFromParent (slot 3).
void StartIdLinkedObject(IdLinkedObject* self)
{
    StartPlacedObject(self);
    SetObjectLinkId(self, self->linkId);
    self->desc->removeFromParent(self);
}

// Links the object to the object with id id in its own group (attached or not): drops the old
// link (a state walker), looks the target up and creates a new walker for it.
void SetObjectLinkId(IdLinkedObject* self, s32 id)
{
    if (self->link != 0) {
        DestroyStateWalker(self->link);
        self->link = 0;
    }
    BaseObject* target = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_GROUP, id, self);
    self->linkTarget = target;
    if (target != 0) {
        self->link = CreateStateWalker((StateGraph*)target, self, -1, 1);
    }
    self->linkId = id;
}

// Initialiser of class 0x81: the object's defaults, with no height limit (the largest float).
void InitListedPointObject(ListedPointObject* self)
{
    InitObject(self);
    self->maxHeightAbove = 3.4028235e38f;
}

// Registers a class 0x81 object and also adds it to the world's list of listed points.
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
