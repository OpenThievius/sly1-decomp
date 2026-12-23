// SPDX-License-Identifier: CC0-1.0
// The sound system: the level music's bank and the stream voices, the sound levels, the playing
// sounds with their listener, attenuation and Doppler shift, the volume channels, the world's
// ambient sounds and the music's parameters. Then the caption speakers (CaptionSpeaker) and the
// spire points (SpirePoint).
//
// The game's side of the sound works as follows. The IOP's sound server, reached through
// iop_commands.cpp, does the mixing.
// - Sound effects are rows of g_soundEntries (a bank and the sound's index in it). Bank 0 stays
//   loaded; a level loads one more (World::soundBank), and StartSoundEffect drops a sound of any
//   other bank. A sound with no object, position or handle is a bare voice; any other gets a
//   PlayingSound that UpdateSoundSystem updates each frame: distance fade and pan from the
//   listener (GetSoundListenerPosition), Doppler pitch, silencing and restarting by range, ambient
//   repeats at random times and places, and the end-of-voice polls.
// - The level music is a bank of its own (World::levelMusicKey, named by a DiscFileKey):
//   requested while the level loads, started (sound 0 of the bank) once every object has started,
//   paused by the pause and warp menus in A Deadly Dance only (elsewhere it plays on, dimmed with
//   the slowing clock), and steered through its parameters (SetMusicParam: Mz. Ruby's
//   fight picks the section in parameter 0 and waits for parameter 1 to report it).
// - Spoken lines are stream voices read from the disc (StartStreamVoice), one at a time; a locked
//   one (StartLockedStreamVoice, the level's bonus commentary) is not interrupted by another and
//   ducks the other channels.
// - The IOP mixes four volume channels (sound_volume_channel.h: effects, music, voices and a
//   fourth), each at the product of eleven factors set by the game's states (the Music option, the
//   Binocucom, pauses, cutscenes, the world fades); channel 8 (PAL's 16) is the master.
// - The sound level (sound_level.h), the highest of the levels objects and scripts push (an
//   alerted guard squad the top one), goes to the IOP as a number 0 to 127. While it is below 0,
//   Sly's footsteps play the sneaking notes (PlaySneakNote).
#include "common.h"
#include "iop_callback.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "game_clock.h"
#include "sound_params.h"
#include "controllable.h"
#include "list_iter.h"
#include "world.h"
#include "placed_object.h"
#include "camera.h"
#include "disc_file_key.h"
#include "disc_file_range.h"
#include "base_object.h"
#include "point_object.h"
#include "caption_speaker.h"
#include "game_progress.h"
#include "shapes.h"
#include "vu0.h"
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
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/object_list.h"
#include "functions/camera.h"
#include "functions/cdvd.h"
#include "functions/cosine.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/sine.h"
#include "functions/sound_system.h"
#include "functions/world.h"
#include "sound_entry.h"
#include "sound_volume_channel.h"
#include "math_constants.h"
#include "kernel_calls.h"
#include "disc_sync.h"
#include "scalar_math.h"

// The states of the level music (LoadLevelMusic, StartLevelMusic).
enum LevelMusicState {
    LEVEL_MUSIC_NONE = 0,
    LEVEL_MUSIC_LOADING = 1,    // StartSoundBankLoad issued, StoreLevelMusicBank not yet called
    LEVEL_MUSIC_LOADED = 2,
    LEVEL_MUSIC_PLAYING = 3,    // its voice started
};

// What the IOP is sent is the sound level plus this, so 0 for SOUND_LEVEL_MIN.
#define SOUND_LEVEL_IOP_BIAS 20
#define SOUND_LEVEL_STEP_FRAMES 3   // frames between two one-notch steps of the IOP's level
// A playing sound asks the IOP whether its voice has finished once every this many frames,
// each sound on its own frame of the cycle (PlayingSound::pollTick).
#define SOUND_POLL_FRAMES 4
// A Doppler scale (PlayingSound::dopplerScale) at or below this counts as none.
#define DOPPLER_SCALE_EPSILON 0.0001f

// Voice volumes go to the IOP in 1/1024ths, pitches in 1524 units per octave (PlayingSound::pitch),
// fade times in 1/240ths of a second.
#define VOICE_VOLUME_SCALE 1024.0f
#define VOICE_FULL_VOLUME 0x400
#define VOICE_PITCH_SCALE 1524.0f
#define FADE_TICKS_PER_MILLISECOND 0.24000001f

#define SOUND_BANK_COUNT 7
#define SOUND_ENTRY_COUNT 771       // the entries the first load of a bank scans
#define MUSIC_PARAM_COUNT 8         // the parameters ClearMusicParams resets

// Returns how far the listener is from a position (ChooseListenerDistanceFunction picks one).
typedef f32 (*ListenerDistanceFn)(void* listener, void* position);

// The sneaking notes (StepSneakNotePitch): each note is a step in semitones from the last one,
// picked at random from the row of steps for the last one's pitch, which stays within an octave of
// the sound's own.
#define SNEAK_NOTE_RANGE 12
#define SNEAK_NOTE_STEP_ROWS 7
#define SNEAK_NOTE_STEP_CHOICES 6
struct SneakNoteSteps { s32 v[SNEAK_NOTE_STEP_ROWS][SNEAK_NOTE_STEP_CHOICES]; };
struct SneakNoteStepRows { s32 v[2 * SNEAK_NOTE_RANGE + 1]; };  // a row's index by pitch, from -12 up
typedef char check_SneakNoteSteps[sizeof(SneakNoteSteps) == 42 * 4 ? 1 : -1];

// The sound banks, the looping sound entries and the music.
s32 g_soundBankHandles[SOUND_BANK_COUNT];   // each bank's handle, 0 while not loaded
s32 g_soundBankLoaded[SOUND_BANK_COUNT];    // set by a bank's first load
s32 g_soundEntryLoops[772];                 // whether each entry loops (EnsureSoundBankLoaded)
s32 g_musicParams[24];                      // the level music's parameters as last set or read

extern SoundEntry g_soundEntries[];

s32 g_levelMusicPlayState = LEVEL_MUSIC_NONE;
DiscFileKey* g_levelMusicKey = NULL;
s32 g_levelMusicVoice = 0;
s32 g_streamVoice = 0;
s32 g_streamVoicePending = 0;
s32 g_currentSoundLevel = 0;
s32 g_previousSoundLevel = 0;
s32 g_levelMusicBank = 0;
s32 g_loadedSoundBank = -1;
s32 g_streamVoiceLocked = 0;
s32 g_soundUpdateDisabled = 0;
s32 g_nextPlayingSoundSerial = 0;
f32 g_lastSilentSoundTime = -2.0f;
s32 g_soundLevelStepCountdown = SOUND_LEVEL_STEP_FRAMES;
// Every factor 1 but the music's in row 0, which plays it at half volume.
f32 g_defaultVolumeChannelFactors[VOLUME_ROW_COUNT][VOLUME_CHANNEL_COUNT] = {
    { 1.0f, 0.5f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
};
// What a setting of IOP channel 2 can select (PushIopChannel2Setting). A level sets one with a second value
// beside it, and scripts change it; new worlds start with 0 and 0, and so do movies. What it changes in the
// sound is up to the IOP's sound server: the game only passes it on.
s32 g_iopChannel2Values[] = { 0, 2, 3, 4, 9, 1 };
ValueRange g_defaultSoundInterval = { 4.0f, 6.0f };      // 4 to 6 seconds between plays
ValueRange g_defaultSoundDistance = { 3000.0f, 8000.0f }; // low and high distance from the listener
s32 g_sneakNoteSemitones = 0;
f32 g_volumeChannelFactors[VOLUME_ROW_COUNT][VOLUME_CHANNEL_COUNT] = { 0 };
PlayingSound* g_worldSoundHandle = NULL;
s32 g_soundLevelBelowZero = 0;

// Returns v clamped between lo and hi.
static inline s32 ClampInt(s32 v, s32 lo, s32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Stops the level music and unloads its bank.
void UnloadLevelMusic(void)
{
    if (g_levelMusicBank != 0) {
        if (g_levelMusicVoice != 0) {
            StopSoundVoice(g_levelMusicVoice);
        }
        UnloadSoundBank(g_levelMusicBank);
        while (PollIopCommands() != 0) {
        }
        g_levelMusicBank = 0;
    }
    g_levelMusicPlayState = LEVEL_MUSIC_NONE;
    g_levelMusicVoice = 0;
}

// Unmasks a key's place on the disc into location and returns the file's size, 0 when the key names no
// file.
static inline s32 LocateDiscFile(DiscFileRange* location, const DiscFileKey* key)
{
    s32 size = key->maskedSize ^ key->sizeMask;
    location->size = size;
    location->sector = key->maskedSector ^ key->sectorMask;
    return size;
}

// Loads a sound bank unless it is loaded and returns its handle, 0 on failure. Bank 0 stays loaded for
// good; any other replaces the one loaded before it, and the level music's. The first load of a bank
// records which of its sounds loop.
s32 EnsureSoundBankLoaded(s32 bank)
{
    DiscFileRange location;
    s32 handle;
    if (bank == g_loadedSoundBank) {
        return g_soundBankHandles[bank];
    }
    if (bank == 0) {
        handle = g_soundBankHandles[0];
        if (handle != 0) {
            return handle;
        }
    } else {
        UnloadLevelMusic();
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
    ClearDiscFileRange(&location);
    const DiscFileKey* key = &g_soundBankKeys[bank];
    s32 hasLocation;
    if (!key) {
        hasLocation = 0;
    } else {
        hasLocation = LocateDiscFile(&location, key) != 0;
    }
    if (hasLocation) {
        while (WaitDiscReady(0) != DISC_READY) {
        }
        SyncDiscRead(DISC_SYNC_WAIT);
        s32 loaded = LoadSoundBankAtLocation(location.sector, 0);
        g_soundBankHandles[bank] = loaded;
        if (loaded != 0) {
            NotifyIopBanksChanged();
            if (g_soundBankLoaded[bank] == 0) {
                g_soundBankLoaded[bank] = 1;
                for (s32 i = 0; i < SOUND_ENTRY_COUNT; i++) {
                    if (g_soundEntries[i].bank == bank) {
                        g_soundEntryLoops[i] = TestSoundLoops(g_soundBankHandles[bank], g_soundEntries[i].index) != 0
                                               || g_soundEntryForcedLoops[i] != 0;
                    }
                }
            }
        }
    }
    return g_soundBankHandles[bank];
}

// Loads the bank a sound entry belongs to, if needed, and returns its handle.
s32 EnsureSoundEntryBankLoaded(s32 entry)
{
    return EnsureSoundBankLoaded(g_soundEntries[entry].bank);
}

// Makes an object's sound parameters, stored in *out, with their defaults: no sound, the default range,
// played once.
void InitSoundParams(SoundParams** out)
{
    *out = (SoundParams*)AllocateZeroedFrontMemory(sizeof(SoundParams));
    (*out)->soundId = SOUND_EFFECT_NONE;
    (*out)->farRange = SOUND_DEFAULT_FAR_RANGE;
    (*out)->nearRange = SOUND_DEFAULT_NEAR_RANGE;
    (*out)->baseVolume = 1.0f;
    (*out)->pitch = 0;
    (*out)->sound = NULL;
    (*out)->interval.lo = -1.0f;
    (*out)->dopplerScale = 0;
}

// Returns whether a sound entry loops (goes on until stopped), loading its bank first if it was never
// loaded.
s32 IsSoundEntryLooping(s32 entry)
{
    const SoundEntry* sound = g_soundEntries + entry;

    if (g_soundBankLoaded[sound->bank] == 0) {
        EnsureSoundEntryBankLoaded(entry);
    }
    return g_soundEntryLoops[entry];
}

// IOP reply callback (StartStreamVoice): the stream voice has started, its request is no longer pending.
void ClearStreamVoicePending(s32 reply, s64 callbackArg)
{
    g_streamVoicePending = 0;
}

// Returns whether the stream voice is locked (StartLockedStreamVoice).
s32 IsStreamVoiceLocked(void) { return g_streamVoiceLocked; }

// Starts the streamed voice a disc file key names in place of the one playing and locks it, with the
// other channels turned down to half. Does nothing when the voice is locked already or there is no key; a
// key that names no file only stops the one playing.
void StartLockedStreamVoice(DiscFileKey* key)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    if (!key) {
        return;
    }
    if (HasStreamVoice()) {
        StopStreamVoice();
    }
    DiscFileRange range;
    DiscFileRange* location = &range;
    ClearDiscFileRange(location);
    if (LocateDiscFile(location, key) == 0) {
        return;
    }
#ifdef VERSION_EU
    s32 voice = StartStreamedVoice(location->sector, 0, 0, 0, VOICE_FULL_VOLUME, 0, VOLUME_CHANNEL_VOICE, 0, 0, 0);
#else
    s32 voice = StartStreamedVoice(location->sector, 0, 0, 0, VOICE_FULL_VOLUME, 0, VOLUME_CHANNEL_VOICE, 0, 0);
#endif
    if (voice == 0) {
        return;
    }
    g_streamVoice = voice;
    g_streamVoiceLocked = 1;
    g_streamVoicePending = 0;
    // Duck every channel but the voices' to one half (UpdateSoundSystem restores them).
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_MUSIC, 0.5f);
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_EFFECTS, 0.5f);
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 3, 0.5f);
}

// Unlocks the stream voice and stops it. The other channels stay turned down until the next world load
// (ResetVolumeChannelFactors).
void StopLockedStreamVoice(void)
{
    g_streamVoiceLocked = 0;
    StopStreamVoice();
}

// Starts a spoken line, the stream a disc file key names, in place of the one playing. Without a file to
// play it only stops the one playing. Does nothing while a locked stream voice plays.
void StartStreamVoice(const DiscFileKey* key)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    if (HasStreamVoice()) {
        StopStreamVoice();
    }
    DiscFileRange range;
    DiscFileRange* location = &range;
    ClearDiscFileRange(location);
    s32 hasLocation = 0;
    if (key) {
        hasLocation = LocateDiscFile(location, key) != 0;
    }
    if (hasLocation == 0) {
        return;
    }
#ifdef VERSION_EU
    s32 voice = StartStreamedVoice(range.sector, 0, 0, 0, VOICE_FULL_VOLUME, 0, VOLUME_CHANNEL_VOICE, 0, 0, 1);
#else
    s32 voice = StartStreamedVoice(range.sector, 0, 0, 0, VOICE_FULL_VOLUME, 0, VOLUME_CHANNEL_VOICE, 0, 1);
#endif
    if (voice == 0) {
        return;
    }
    g_streamVoice = voice;
    g_streamVoicePending = 1;
    RequestStreamCallback(voice, ClearStreamVoicePending, (u32)voice);
}

// Returns whether a spoken line has been asked for and has not started yet; once it has, sends the IOP the
// stream voice's query.
s32 CheckStreamVoicePending(void)
{
    if (g_streamVoiceLocked != 0) {
        return 0;
    }
    if (g_streamVoice != 0) {
        if (g_streamVoicePending != 0) {
            return 1;
        }
        QueryIopStreamVoice(g_streamVoice);
    }
    return 0;
}

// Sends a playing sound's volume and pan to its voice. The pan, -1 on the left to 1 on the right,
// goes as an angle in degrees, 0 straight ahead: 359 in the center down to 179.5 on the left, and
// 0 up to 179.5 on the right.
void ApplyPlayingSoundVolumePan(PlayingSound* self)
{
    s32 volume = (s32)(self->volume * VOICE_VOLUME_SCALE);
    s32 panAngle;
    if (self->pan > 0.0f) {
        panAngle = (s32)((self->pan + 2.0f) * 179.5f) - 359;
    } else {
        panAngle = (s32)((self->pan + 2.0f) * 179.5f);
    }
    SetVoiceVolumePan(self->voice, volume, panAngle);
}

// Has the stream voice heard from an object, within the given ranges (Carmelita's shouts). Without
// a handle for the caller the sound is left to play out by itself.
void PlaceStreamVoiceAtObject(PlacedObject* object, PlayingSound** handle, f32 farRange, f32 nearRange)
{
    s32 detach = 0;
    PlayingSound* ownHandle;
    PlayingSound** slot = handle;
    if (!slot) {
        detach = 1;
        slot = &ownHandle;
    }
    StartSoundEffect(SOUND_EFFECT_STREAM_VOICE, slot, object, NULL, farRange, nearRange, 1.0f, 0.0f, 0.0f, NULL,
                     NULL);
    if (*slot) {
        ApplyPlayingSoundVolumePan(*slot);
        if (detach != 0) {
            DetachPlayingSoundHandle(slot);
        }
    }
}

// Returns whether a stream voice is playing.
s32 HasStreamVoice(void)
{
    return g_streamVoice != 0;
}

// Stops the stream voice (unless it is locked), waits until the IOP reports it stopped, spinning
// a short delay between queries, and forgets it.
void StopStreamVoice(void)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    if (g_streamVoice == 0) {
        return;
    }
    StopSoundVoice(g_streamVoice);
    while (IsVoiceBusy(g_streamVoice)) {
        s32 delay = 20000;
        while (--delay >= 0) {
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

// Stops the level music's voice if it plays and leaves its bank loaded. LoadLevelMusic calls
// it when there is no key.
void StopLevelMusic(void)
{
    if (g_levelMusicPlayState == LEVEL_MUSIC_PLAYING) {
        StopSoundVoice(g_levelMusicVoice);
        g_levelMusicVoice = 0;
        g_levelMusicPlayState = LEVEL_MUSIC_LOADED;
    }
}

// IOP reply callback of the level music's bank load (LoadLevelMusic): keeps the bank handle and
// marks the music loaded, or forgets the key when the load failed (handle 0).
void StoreLevelMusicBank(s32 handle, s64 callbackArg)
{
    g_levelMusicBank = handle;
    if (handle != 0) {
        NotifyIopBanksChanged();
        g_levelMusicPlayState = LEVEL_MUSIC_LOADED;
    } else {
        g_levelMusicKey = NULL;
        g_levelMusicPlayState = LEVEL_MUSIC_NONE;
    }
}

// Waits while the level music's bank is loading and IOP commands are still pending.
static inline void WaitForLevelMusicLoad(void)
{
    while (PollIopCommands() != 0 && g_levelMusicPlayState == LEVEL_MUSIC_LOADING) {
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
}

// Starts loading a level's music (World::levelMusicKey) in the background, unless it is loaded or
// loading already. Null stops the music.
void LoadLevelMusic(DiscFileKey* key)
{
    s32 hasLocation;

    if (!key) {
        StopLevelMusic();
        return;
    }
    if (IsSameDiscFile(key, g_levelMusicKey) && g_levelMusicPlayState != LEVEL_MUSIC_NONE) {
        return;
    }
    WaitForLevelMusicLoad();
    UnloadLevelMusic();
    g_levelMusicKey = key;
    DiscFileRange location;
    ClearDiscFileRange(&location);
    if (!key) {
        hasLocation = 0;
    } else {
        hasLocation = LocateDiscFile(&location, key) != 0;
    }
    if (hasLocation != 0) {
        g_levelMusicPlayState = LEVEL_MUSIC_LOADING;
        SyncDiscRead(DISC_SYNC_WAIT);
        StartSoundBankLoad(location.sector, 0, StoreLevelMusicBank, 0);
    }
}

// Loads a level's music and starts it at full volume.
void StartLevelMusic(DiscFileKey* key)
{
    LoadLevelMusic(key);
    if (!key) {
        return;
    }
    WaitForLevelMusicLoad();
    if (g_levelMusicPlayState == LEVEL_MUSIC_LOADED) {
        s32 voice = StartSoundVoice(g_levelMusicBank, 0, VOICE_FULL_VOLUME, -1, 0, 0);
        g_levelMusicVoice = voice;
        if (voice == 0) {
            return;
        }
        g_levelMusicPlayState = LEVEL_MUSIC_PLAYING;
    }
}

// Silences the level music until RestoreLevelMusic.
void SilenceLevelMusic(void)
{
    SetVolumeChannelFactor(VOLUME_ROW_MUSIC_SILENCE, VOLUME_CHANNEL_MUSIC, 0.0f);
}

// Restores the music's volume after SilenceLevelMusic.
void RestoreLevelMusic(void)
{
    SetVolumeChannelFactor(VOLUME_ROW_MUSIC_SILENCE, VOLUME_CHANNEL_MUSIC, 1.0f);
}

// Pauses the level music (the pause and warp menus as they open); ResumeLevelMusic resumes it.
void PauseLevelMusic(void)
{
    PauseIopVoice(g_levelMusicVoice);
}

// Resumes the level music PauseLevelMusic paused.
void ResumeLevelMusic(void)
{
    ResumeIopVoice(g_levelMusicVoice);
}

// Takes a sound level entry from the world's pool, clears it and links it into the list of levels pushed.
// Returns null when the pool is empty.
SoundLevelEntry* AllocateSoundLevelEntry(void)
{
    SoundLevelEntry* entry = (SoundLevelEntry*)PopFreeSlot(&g_currentWorld->soundLevelEntryPool);
    if (entry) {
        FillMemory(entry, 0, sizeof(SoundLevelEntry));
        AppendToList(&g_currentWorld->soundLevelEntries, entry);
    }
    return entry;
}

// Unlinks a sound level entry and puts it back in the world's pool.
void RemoveSoundLevelEntry(SoundLevelEntry* self)
{
    RemoveFromList(&g_currentWorld->soundLevelEntries, self);
    PushFreeSlot(&g_currentWorld->soundLevelEntryPool, self);
}

// Forgets every sound level pushed and goes back to level 0 at once.
void ClearSoundLevels(void)
{
    ListFrame it;
    BeginListWalk(&it, &g_currentWorld->soundLevelEntries);
    SoundLevelEntry* entry;
    for (entry = NextInList<SoundLevelEntry>(&it); entry; entry = NextInList<SoundLevelEntry>(&it)) {
        RemoveSoundLevelEntry(entry);
    }
    SendIopSoundLevel(SOUND_LEVEL_IOP_BIAS);
    g_soundLevelBelowZero = 0;
    EndListWalk(&it);
    g_previousSoundLevel = 0;
    g_currentSoundLevel = 0;
}

// Adds a sound level entry holding level (clamped to SOUND_LEVEL_MIN..SOUND_LEVEL_MAX); when it is
// higher than the current level (or the list was empty) it becomes the current level, and
// UpdateSoundSystem steps the IOP from the old one (g_previousSoundLevel) toward it.
SoundLevelEntry* PushSoundLevel(s32 level)
{
    s32 wasEmpty = IsListEmpty(&g_currentWorld->soundLevelEntries);
    SoundLevelEntry* entry = AllocateSoundLevelEntry();
    s32 clamped = ClampInt(level, SOUND_LEVEL_MIN, SOUND_LEVEL_MAX);
    if (entry) {
        entry->level = clamped;
        s32 current = g_currentSoundLevel;
        if (current < clamped || wasEmpty != 0) {
            g_currentSoundLevel = clamped;
            g_previousSoundLevel = current;
        }
    }
    return entry;
}

// Sets the current sound level to the highest one still pushed, or to 0 when there is none, after one was
// released.
void RecomputeSoundLevel(SoundLevelEntry* removed)
{
    ListFrame it;
    ObjectList* entries = &g_currentWorld->soundLevelEntries;
    BeginListWalk(&it, entries);
    if (IsListEmpty(entries)) {
        g_currentSoundLevel = 0;
    } else {
        g_currentSoundLevel = SOUND_LEVEL_MIN;
        SoundLevelEntry* entry;
        for (entry = NextInList<SoundLevelEntry>(&it); entry; entry = NextInList<SoundLevelEntry>(&it)) {
            s32 level = entry->level;
            if (g_currentSoundLevel < level) {
                g_currentSoundLevel = level;
            }
        }
    }
    EndListWalk(&it);
}

// Removes a sound level entry; if it held the current level, recomputes the level, sends it to the IOP at
// once, restores the music's full volume and marks the level settled.
void ReleaseSoundLevel(SoundLevelEntry* self)
{
    if (self) {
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
// UpdateSoundSystem then steps the IOP toward.
void ReleaseSoundLevelGradually(SoundLevelEntry* self)
{
    if (!self) {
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
#ifdef VERSION_EU
    InitIopCommandChannels(IOP_CHANNELS_DEBUG_PRINTS_OFF);
#else
    InitIopCommandChannels();
#endif
    EnsureSoundBankLoaded(0);
    EnableIopDiscAccess(1, 0x2000, 1, 1);
    SendIopSoundLevel(SOUND_LEVEL_IOP_BIAS);
    ResetVolumeChannelFactors();
    QueueIopStartupCommandD(0, 1);
    QueueIopChannelConfig(0, 0, 0x2F);
    QueueIopChannelConfig(1, 0x18, 0x2F);
    QueueIopChannelConfig(3, 0x18, 0x2F);
    QueueIopChannelConfig(2, 0x18, 0x2F);
    QueueIopStartupCommand51(2, 4);
}

// Returns whether the sound system's update is switched off (every playing sound then stays as it is).
s32 IsSoundUpdateDisabled(void) { return g_soundUpdateDisabled; }

// Works out the volume and pan of a sound at a distance: the full base volume up to the near range, fading
// linearly to 0 at the far range with the pan following the direction to the camera's side (0.7 at
// most), and 0 beyond the far range. Without a position it is the base volume with no pan.
void ComputeSoundVolumeAndPan(f32 distance, void* pos, f32* volume, f32* pan, f32 baseVolume, f32 farRange,
                              f32 nearRange)
{
    if (pos) {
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
            Vu0::Q(toSound) = Vu0::Sub(Vu0::Q(*(Vec4*)pos), Vu0::Q(camera->position));
            Vu0::Q(toSound) = Vu0::DivX(Vu0::Q(toSound), Vu0::Length(Vu0::Q(toSound)));
            f32 across = Vu0::ToFloat(Vu0::Dot(Vu0::Q(toSound), Vu0::Q(camera->left)));
            f32 fade = insideFar / fadeBand;
            *pan = -across * 0.7f * (1.0f - fade);
            *volume = baseVolume * fade;
            return;
        }
    }
    *volume = baseVolume;
    *pan = 0.0f;
}

// Returns the distance from the listener to a position as heard through the camera: the part along the
// camera's axis is divided by 1 at no zoom up to 10 at full zoom, so that a zoomed-in view hears things
// along its axis as nearer.
f32 MeasureCameraWeightedDistance(void* listener, void* position)
{
    Vec4 offset;
    Vec4 weighted;
    Vec4 alongScale;
    Camera* camera = g_camera;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*(Vec4*)position), Vu0::Q(*(Vec4*)listener));
    f32 zoom = camera->targetController.zoomFraction;
    u128 side = Vu0::Sub(Vu0::Q(offset),
                         Vu0::MulX(Vu0::Q(camera->forward), Vu0::Dot(Vu0::Q(offset), Vu0::Q(camera->forward))));
    Vu0::Q(alongScale) = Vu0::FromFloat(1.0f / ((1.0f - zoom) + zoom * 10.0f));
    u128 along = Vu0::MulX(Vu0::Q(camera->forward), Vu0::Dot(Vu0::Q(offset), Vu0::Q(camera->forward)));
    Vu0::Q(weighted) = Vu0::Add(side, Vu0::MulX(along, Vu0::Q(alongScale)));
    return Vu0::ToFloat(Vu0::Length(Vu0::Q(weighted)));
}

// Returns the plain distance from the listener to a position.
f32 MeasureListenerDistance(void* listener, void* position)
{
    return Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*(Vec4*)listener), Vu0::Q(*(Vec4*)position))));
}

// Returns where sounds are heard from: the active controllable while the camera is free, otherwise the
// camera.
Vec4* GetSoundListenerPosition(void)
{
    Controllable* controlled = GetActiveControllable();
    Vec4* listener;
    if (controlled && controlled->descriptor()->isCameraFree(controlled) != 0) {
        listener = &controlled->worldPos;
    } else {
        listener = &g_camera->position;
    }
    return listener;
}

// Sets a playing sound's pitch offset for the Doppler shift: from the speed at which its object
// closes in on the active controllable, scaled by the sound's Doppler scale; 0 without either of
// them, or with a scale near 0.
void UpdatePlayingSoundDoppler(PlayingSound* self)
{
    PlacedObject* source = self->object;
    if (!source || self->dopplerScale <= DOPPLER_SCALE_EPSILON) {
        self->pitchOffset = 0;
        return;
    }
    PlacedObject* listener = GetActiveControllable();
    if (listener) {
        Vec4 relativeVel;
        Vec4 toListener;
        Vec4 sourceVel;
        Vec4 listenerVel;
        ComputeObjectMotionInFrame(source, NULL, &source->worldPos, &sourceVel, NULL, NULL, NULL);
        ComputeObjectMotionInFrame(listener, NULL, &listener->worldPos, &listenerVel, NULL, NULL, NULL);
        Vu0::Q(relativeVel) = Vu0::Sub(Vu0::Q(sourceVel), Vu0::Q(listenerVel));
        // The closing speed in miles an hour (a unit is a centimeter, 160,000 to the mile).
        f32 scale = self->dopplerScale * 3600.0f;
        Vu0::Q(toListener) = Vu0::Sub(Vu0::Q(listener->worldPos), Vu0::Q(source->worldPos));
        u128 unit = Vu0::DivX(Vu0::Q(toListener), Vu0::Length(Vu0::Q(toListener)));
        f32 closingSpeed = Vu0::ToFloat(Vu0::Dot(unit, Vu0::Q(relativeVel)));
        self->pitchOffset = ConvertSpeedToPitchOffset((s32)(closingSpeed * scale * 6.25e-6f));
    } else {
        self->pitchOffset = 0;
    }
}

// Returns the distance function used for sounds: the camera-weighted one while the camera keeps a target
// in view or aims (TARGET_CAMERA_MODE_KEEP_IN_VIEW, TARGET_CAMERA_MODE_AIM), otherwise the plain distance.
ListenerDistanceFn ChooseListenerDistanceFunction(void)
{
    if (!IsTopCameraController(&g_camera->targetController)) {
        return MeasureListenerDistance;
    }
    s32 mode = GetTargetCameraMode(&g_camera->targetController);
    if (mode >= TARGET_CAMERA_MODE_LOOK_AT) {
        return MeasureListenerDistance;
    }
    if (mode <= TARGET_CAMERA_MODE_FREE_LOOK) {
        return MeasureListenerDistance;
    }
    return MeasureCameraWeightedDistance;
}

// Returns the distance from the listener to a position, by the function ChooseListenerDistanceFunction
// picks.
f32 MeasureSoundListenerDistance(void* position)
{
    void* listener = GetSoundListenerPosition();
    return ChooseListenerDistanceFunction()(listener, position);
}

// Works out the volume and pan of a sound at a position for the listener of the moment: the base volume
// and no pan when there is no position, otherwise ComputeSoundVolumeAndPan on the distance.
void ComputeSoundAttenuation(void* position, f32* volume, f32* pan, f32 baseVolume, f32 farRange, f32 nearRange)
{
    if (position) {
        f32 distance = MeasureSoundListenerDistance(position);
        ComputeSoundVolumeAndPan(distance, position, volume, pan, baseVolume, farRange, nearRange);
    } else {
        *volume = baseVolume;
        *pan = 0.0f;
    }
}

// Takes a playing sound from the world's pool, clears it and links it into the world's list. Returns null
// when the pool is empty.
PlayingSound* AllocatePlayingSound(void)
{
    PlayingSound* sound = (PlayingSound*)PopFreeSlot(&g_currentWorld->playingSoundPool);
    if (sound) {
        FillMemory(sound, 0, sizeof(PlayingSound));
        AppendToList(&g_currentWorld->playingSounds, sound);
    }
    return sound;
}

// Lets go of a playing sound: clears the caller's handle and leaves the sound to play out.
void DetachPlayingSoundHandle(PlayingSound** handle)
{
    PlayingSound* sound = *handle;
    sound->owner = NULL;
    *handle = NULL;
}

// Puts a playing sound back in the pool: clears the owner's handle and the serial, so that a late IOP reply
// no longer matches it.
void FreePlayingSound(PlayingSound* self)
{
    if (self->owner) {
        *self->owner = NULL;
    }
    self->serial = -1;
    RemoveFromList(&g_currentWorld->playingSounds, self);
    PushFreeSlot(&g_currentWorld->playingSoundPool, self);
}

// Stops a playing sound, at once or with a fade out over fadeMilliseconds when it is not 0, and
// frees it.
void EndPlayingSound(PlayingSound* self, s32 fadeMilliseconds)
{
    if (self) {
        if (fadeMilliseconds == 0) {
            StopSoundVoice(self->voice);
        } else {
            FadeOutSoundVoice(self->voice, -4, (s32)((f32)fadeMilliseconds * FADE_TICKS_PER_MILLISECOND), 2);
        }
        FreePlayingSound(self);
    }
}

// Sets the pitch of a playing sound, in octaves above the sound's own, and sends it with the Doppler
// offset. Does nothing when the pitch is unchanged and no Doppler effect applies.
void SetSoundPitch(PlayingSound* self, f32 pitch)
{
    if (!self) {
        return;
    }
    if (pitch == self->pitch) {
        if (!self->object) {
            return;
        }
        if (!(self->dopplerScale > DOPPLER_SCALE_EPSILON)) {
            return;
        }
    }
    self->pitch = pitch;
    if (self->pitchBaseValid == 0) {
        self->pitchBase = GetSoundPitchBase(self->bank, g_soundEntries[self->entry].index);
        self->pitchBaseValid = 1;
    }
    s32 voicePitch = self->pitchBase + (s32)(self->pitch * VOICE_PITCH_SCALE) + self->pitchOffset;
    SetVoicePitch(self->voice, ClampInt(voicePitch, -0x8000, 0x7FFF));
}

// Changes a playing sound's base volume, scaling its current (distance-faded) volume by the same
// ratio, and sends it.
void SetSoundVolume(PlayingSound* self, f32 volume)
{
    if (self) {
        self->volume *= (volume / self->baseVolume);
        self->baseVolume = volume;
        ApplyPlayingSoundVolumePan(self);
    }
}

// Fills a playing sound: the caller's handle, the object it follows or the position it plays at,
// its ranges, volume, pitch and Doppler scale, and, for a repeating one, its interval and distance
// range; then works out its first volume, pan and Doppler offset.
void InitPlayingSound(PlayingSound* self, PlayingSound** owner, s32 keepWhenFar, PlacedObject* object, Vec4* position,
                      f32 farRange, f32 nearRange, f32 baseVolume, f32 pitch, f32 dopplerScale,
                      ValueRange* interval, ValueRange* ambientDistance)
{
    // Clear the sound but keep its list link; an object's position overrides the one given.
    ListLink keep = self->link;
    FillMemory(self, 0, sizeof(PlayingSound));
    self->link = keep;
    if (object) {
        position = &object->worldPos;
    }
    self->owner = owner;
    if (owner) {
        *owner = self;
    }
    self->pitch = pitch;
    self->dopplerScale = dopplerScale;
    s32 serial = g_nextPlayingSoundSerial;
    self->serial = serial++;
    self->keepWhenFar = keepWhenFar;
    self->object = object;
    self->farRange = farRange;
    self->nearRange = nearRange;
    self->baseVolume = baseVolume;
    self->finished = 0;
    g_nextPlayingSoundSerial = serial;
    // A random tick spreads the sounds' voice polls over the frames.
    self->pollTick = RandomIntInRange(0, SOUND_POLL_FRAMES - 1);
    if (interval) {
        self->interval = *interval;
    } else {
        self->interval.lo = -1.0f;
    }
    if (ambientDistance) {
        self->ambientDistance = *ambientDistance;
    } else {
        self->ambientDistance.lo = -1.0f;
    }
    if (position) {
        self->position = *position;
    }
    // Positional when it has a place or repeats; then its first volume, pan and Doppler offset.
    self->positional = position || self->interval.lo >= 0.0f;
    ComputeSoundAttenuation(position, &self->volume, &self->pan, baseVolume, farRange, nearRange);
    UpdatePlayingSoundDoppler(self);
}

// Starts the voice of a playing sound for a sound entry, or takes the stream voice for it. A voice starts
// only for an audible sound that does not repeat; otherwise the sound starts silent.
void StartPlayingSoundVoice(PlayingSound* self, s32 entry)
{
    s32 bank;
    s32 index;
    // The stream voice is already playing; for any other sound its bank is loaded first.
    if (entry != SOUND_EFFECT_STREAM_VOICE) {
        bank = EnsureSoundEntryBankLoaded(entry);
        index = g_soundEntries[entry].index;
        self->bank = bank;
    }
    self->entry = entry;
    self->startTime = g_gameClock.time;
    if (entry == SOUND_EFFECT_STREAM_VOICE) {
        self->voice = g_streamVoice;
        self->silent = 0;
        return;
    }
    // Only an audible, non-repeating sound starts now; the others wait silent for
    // UpdateSoundSystem.
    if (self->volume != 0.0f && self->interval.lo < 0.0f) {
        s32 voice = StartSoundVoice(bank, index, 0, 0, 0, 0);
        self->silent = 0;
        self->voice = voice;
        UpdatePlayingSoundDoppler(self);
        SetSoundPitch(self, self->pitch);
        ApplyPlayingSoundVolumePan(self);
    } else {
        self->voice = 0;
        self->silent = 1;
    }
}

// Sets when a repeating sound plays next (a random time in its interval from now) and, for one
// without an object, picks a random place around the listener at a random distance within its
// range, on the ground plane.
void ScheduleNextAmbientPlay(PlayingSound* self)
{
    self->nextTime = g_gameClock.time + RandomFloatInRange(self->interval.lo, self->interval.hi);
    if (!self->object) {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 distance = RandomFloatInRange(self->ambientDistance.lo, self->ambientDistance.hi);
        u128 offset = Vu0::FromFloats(Cosine(angle) * distance, Sine(angle) * distance, 0.0f);
        Vu0::Q(self->position) = offset;
        Vu0::Q(self->position) = Vu0::Add(offset, Vu0::Q(*GetSoundListenerPosition()));
    }
}

// Plays a sound (an index into g_soundEntries, SOUND_EFFECT_NONE or SOUND_EFFECT_STREAM_VOICE).
// With an object, a position or an out handle it makes a playing sound, with *out set to it, heard
// at full volume up to nearRange and not beyond farRange; an interval (and a distance range around
// the listener) makes it an ambient sound that repeats. Without any it is a one-shot voice at that
// volume and pitch.
void StartSoundEffect(s32 id, PlayingSound** out, PlacedObject* object, Vec4* position,
                      f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale,
                      ValueRange* interval, ValueRange* ambientDistance)
{
    s32 loops;
    if (id == SOUND_EFFECT_NONE) {
        return;
    }
    // A sound of a bank other than bank 0 plays only in the world that uses that bank.
    if (id != SOUND_EFFECT_STREAM_VOICE) {
        s32 bank = g_soundEntries[id].bank;
        if (bank > 0 && bank != g_currentWorld->soundBank) {
            return;
        }
        loops = IsSoundEntryLooping(id);
    } else {
        loops = 0;
    }
    PlayingSound* sound = NULL;
    if (position || object || out) {
        // A one-off sound is kept only when it is audible now, which a probe measures; a looping or
        // repeating one always is.
        if (loops == 0 && (!interval || interval->lo < 0.0f)) {
            PlayingSound probe;
            InitPlayingSound(&probe, out, 0, object, position, farRange, nearRange, volume, pitch, dopplerScale,
                             NULL, NULL);
            if (probe.volume != 0.0f) {
                sound = AllocatePlayingSound();
                if (sound) {
                    probe.link = sound->link;
                    *sound = probe;
                }
            } else if (id == SOUND_EFFECT_STREAM_VOICE) {
                SetVoiceVolumePan(g_streamVoice, 0, 0);
            }
            if (out) {
                *out = sound;
            }
        } else {
            sound = AllocatePlayingSound();
            if (!sound) {
                return;
            }
            InitPlayingSound(sound, out, loops, object, position, farRange, nearRange, volume, pitch,
                             dopplerScale, interval, ambientDistance);
        }
        // A repeating sound starts at a random time within its first interval.
        if (sound) {
            if (sound->interval.lo >= 0.0f) {
                ScheduleNextAmbientPlay(sound);
                sound->nextTime = g_gameTime + RandomFloatInRange(0.0f, sound->interval.lo);
            }
            StartPlayingSoundVoice(sound, id);
        }
    } else {
        // No place and no handle: a plain voice.
        s32 bankHandle = EnsureSoundEntryBankLoaded(id);
        StartSoundVoice(bankHandle, g_soundEntries[id].index, (s32)(volume * VOICE_VOLUME_SCALE), 0,
                        (s32)(pitch * VOICE_PITCH_SCALE), 0);
    }
}

// IOP reply callback of a playing sound's voice poll (UpdateSoundSystem): on reply 0, when the voice
// has ended, marks the sound finished. The argument holds the sound's address in its low word and
// its serial in its high one, which no longer matches once the sound has been freed.
void MarkPlayingSoundFinished(s32 reply, s64 callbackArg)
{
    if (reply == 0) {
        s32 serial = (s32)(callbackArg >> 32);
        PlayingSound* sound = (PlayingSound*)(s32)(callbackArg & 0xFFFFFFFFu);
        if (sound->serial == serial) {
            sound->finished = 1;
        }
    }
}

// Fades every volume channel to a factor as the screen fades (screen_fade.cpp), the music only when
// includeMusic is set.
void SetWorldFadeVolume(s32 includeMusic, f32 factor)
{
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, VOLUME_CHANNEL_EFFECTS, factor);
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, VOLUME_CHANNEL_VOICE, factor);
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, 3, factor);
    if (includeMusic) {
        SetVolumeChannelFactor(VOLUME_ROW_WORLD_FADE, VOLUME_CHANNEL_MUSIC, factor);
    }
}

// The sound system's per-frame update: lets go of a finished stream voice, steps the IOP's sound
// level toward the wanted one, and walks the world's playing sounds: stops those whose object is
// gone, schedules repeating ones, silences or stops those past their far range, and updates volume,
// pan and Doppler pitch for the rest.
void UpdateSoundSystem(void)
{
    ListFrame it;
    if (IsSoundUpdateDisabled()) {
        return;
    }
    void* listener = GetSoundListenerPosition();
    ListenerDistanceFn measureDistance = ChooseListenerDistanceFunction();
    BeginListWalk(&it, &g_currentWorld->playingSounds);
    // A stream voice that has ended: let it go, and undo a locked one's ducking.
    if (g_streamVoice != 0 && !IsVoiceBusy(g_streamVoice)) {
        if (g_streamVoiceLocked != 0) {
            SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_MUSIC, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_EFFECTS, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 3, 1.0f);
        }
        g_streamVoice = 0;
        g_streamVoiceLocked = 0;
        g_streamVoicePending = 0;
    }
    // Move the IOP's sound level (g_previousSoundLevel) toward the wanted one: straight up when it
    // rises above 0, otherwise one notch every three frames, the music fading to two thirds as the
    // level goes down to SOUND_LEVEL_MIN.
    if (g_previousSoundLevel != SOUND_LEVEL_SETTLED) {
        s32 rising = g_previousSoundLevel < g_currentSoundLevel;
        if (g_currentSoundLevel > 0 && rising) {
            SendIopSoundLevel(g_currentSoundLevel + SOUND_LEVEL_IOP_BIAS);
            g_previousSoundLevel = g_currentSoundLevel;
            SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, 1.0f);
            g_soundLevelBelowZero = 0;
        } else {
            g_soundLevelStepCountdown--;
            if (g_soundLevelStepCountdown < 0) {
                s32 iopLevel = g_previousSoundLevel;
                s32 stepped = (g_currentSoundLevel < iopLevel) ? iopLevel - 1 : iopLevel + 1;
                g_soundLevelBelowZero = stepped < 0;
                g_previousSoundLevel = stepped;
                SendIopSoundLevel(stepped + SOUND_LEVEL_IOP_BIAS);
                if (g_previousSoundLevel < 0) {
                    // depth: 0 at level 0 to 1 at the lowest; the music keeps 1 - depth / 3.
                    f32 depth = ClampBetween((f32)g_previousSoundLevel * -0.05f, 0.0f, 1.0f);
                    f32 kept = depth * 0.6666667f;
                    SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, (1.0f - depth) + kept);
                }
                g_soundLevelStepCountdown += SOUND_LEVEL_STEP_FRAMES;
            }
        }
        // Reached (or passed) the wanted level: send it exactly and settle.
        if (rising ? g_previousSoundLevel >= g_currentSoundLevel : g_previousSoundLevel <= g_currentSoundLevel) {
            g_soundLevelBelowZero = g_previousSoundLevel < 0;
            SendIopSoundLevel(g_currentSoundLevel + SOUND_LEVEL_IOP_BIAS);
            g_previousSoundLevel = SOUND_LEVEL_SETTLED;
        }
    }
    PlayingSound* sound;
    while ((sound = NextInList<PlayingSound>(&it))) {
        void* soundPos;
        f32 distance;
        // A sound whose object has left the world stops.
        if (sound->object && !IsObjectAttached(sound->object)) {
            EndPlayingSound(sound, 0);
            continue;
        }
        // A voice the IOP reported finished: a repeating sound waits for its next time, a
        // one-off (no interval) tells its object and ends unless it is kept; every fourth frame
        // the voice is polled.
        if (sound->silent == 0) {
            if (sound->finished != 0) {
                if (!(sound->interval.lo >= 0.0f)) {
                    if (sound->object) {
                        sound->object->desc->sendNotification(sound->object, OBJECT_NOTIFY_SOUND_FINISHED, sound);
                    }
                    if (sound->keepWhenFar == 0) {
                        EndPlayingSound(sound, 0);
                        continue;
                    }
                    StopSoundVoice(sound->voice);
                }
                sound->silent = 1;
                sound->finished = 0;
                sound->voice = 0;
                continue;
            }
            sound->pollTick = (sound->pollTick + 1) % SOUND_POLL_FRAMES;
            if (sound->pollTick == 0) {
                RequestVoiceCallback(sound->voice, MarkPlayingSoundFinished,
                                     ((s64)sound->serial << 32) | (s64)(s32)sound);
            }
        }
        // A repeating sound plays again at its next time (silent ones at most one a second).
        if (sound->interval.lo >= 0.0f) {
            GameClock* clock = &g_gameClock;
            if (clock->time < sound->nextTime) {
                if (sound->silent != 0) {
                    continue;
                }
            } else {
                ScheduleNextAmbientPlay(sound);
                if (sound->silent != 0) {
                    if (clock->time - g_lastSilentSoundTime < 1.0f) {
                        continue;
                    }
                    g_lastSilentSoundTime = clock->time;
                }
            }
        }
        // Beyond the far range a sound goes silent (if kept or repeating) or stops; within it,
        // its volume and pan follow the distance.
        if (sound->positional == 0) {
            continue;
        }
        soundPos = &sound->position;
        if (sound->object) {
            soundPos = &sound->object->worldPos;
        }
        distance = measureDistance(listener, soundPos);
        if (sound->farRange < distance) {
            if (sound->interval.lo >= 0.0f) {
                continue;
            }
            if (sound->silent != 0) {
                continue;
            }
            if (sound->keepWhenFar != 0 || sound->nextTime > 0.0f) {
                StopSoundVoice(sound->voice);
                sound->voice = 0;
                sound->silent = 1;
                continue;
            }
            EndPlayingSound(sound, 0);
            continue;
        }
        ComputeSoundVolumeAndPan(distance, soundPos, &sound->volume, &sound->pan, sound->baseVolume,
                                 sound->farRange, sound->nearRange);
        // A silent sound back in range starts its voice again; then pitch, Doppler, volume and
        // pan.
        if (sound->silent != 0 && sound->entry != SOUND_EFFECT_STREAM_VOICE) {
            sound->voice = StartSoundVoice(sound->bank, g_soundEntries[sound->entry].index, 0, 0, 0, 0);
            sound->silent = 0;
        }
        UpdatePlayingSoundDoppler(sound);
        SetSoundPitch(sound, sound->pitch);
        ApplyPlayingSoundVolumePan(sound);
    }
    PollIopCommands();
    EndListWalk(&it);
}

// Sets the volume of everything (IOP_VOLUME_CHANNEL_MASTER), 0 to 1.
void SetMasterVolume(f32 volume)
{
    SetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER, (s32)(volume * VOICE_VOLUME_SCALE));
}

// Sets a volume channel to the product of its factors.
void ApplyVolumeChannelFactors(s32 channel)
{
    f32 product = 1.0f;
    for (s32 row = 0; row < VOLUME_ROW_COUNT; row++) {
        product *= g_volumeChannelFactors[row][channel];
    }
    SetIopVolumeChannel(channel, (s32)(ClampBetween(product, 0.0f, 1.0f) * VOICE_VOLUME_SCALE));
}

// Sets one of a volume channel's factors (VolumeFactorRow) and applies it.
void SetVolumeChannelFactor(s32 row, s32 channel, f32 factor)
{
    g_volumeChannelFactors[row][channel] = factor;
    ApplyVolumeChannelFactors(channel);
}

// Restores the default factors of the volume channels, then applies the save data's sound options
// (Music: Off, Speakers: Mono).
void ResetVolumeChannelFactors(void)
{
    CopyMemory(g_volumeChannelFactors, g_defaultVolumeChannelFactors, sizeof(g_volumeChannelFactors));
    SetMasterVolume(1.0f);
    for (s32 channel = 0; channel < VOLUME_CHANNEL_COUNT; channel++) {
        ApplyVolumeChannelFactors(channel);
    }
    ApplyMusicOption(g_saveData->flags & GAME_FLAG_MUSIC_OFF);
    ApplySpeakersOption(g_saveData->flags & GAME_FLAG_SPEAKERS_MONO);
}

// Applies the Music option: silences the music when musicOff is set, else restores it.
void ApplyMusicOption(s32 musicOff)
{
    SetVolumeChannelFactor(VOLUME_ROW_MUSIC_OPTION, VOLUME_CHANNEL_MUSIC, musicOff ? 0.0f : 1.0f);
}

// Applies the Speakers option: has the IOP play in mono when it is set, else in stereo.
void ApplySpeakersOption(s32 mono)
{
    SetIopMonoOutput(mono != 0);
}

// Stops every sound, clears the sound levels and the music's parameters and waits until the IOP has
// finished.
void StopAllSoundsAndWait(void)
{
    StopAllIopSounds();
    StopWorldSounds(0);
    ClearSoundLevels();
    ClearMusicParams();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(DISC_SYNC_WAIT);
}

// Stops every playing sound of the current world, fading them out over fadeMilliseconds when it is
// not 0.
void StopWorldSounds(s32 fadeMilliseconds)
{
    if (g_currentWorld) {
        ListFrame it;
        PlayingSound* sound;
        BeginListWalk(&it, &g_currentWorld->playingSounds);
        for (sound = NextInList<PlayingSound>(&it); sound; sound = NextInList<PlayingSound>(&it)) {
            EndPlayingSound(sound, fadeMilliseconds);
        }
        EndListWalk(&it);
    }
    PollIopCommands();
}

// Sends IOP channel 2 a setting: the value of g_iopChannel2Values at index, then `value` as both of the
// channel's pair of values.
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
        SetIopChannelValuePair(2, self->channel2[self->channel2Count - 1].value,
                               self->channel2[self->channel2Count - 1].value);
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

// Adds an ambient sound to the world (WORLD_SOUND_ENTRY_MAX at most), with the default interval and
// distance range.
void AddWorldSoundEntry(World* self, s32 sound)
{
    if (self->soundCount < WORLD_SOUND_ENTRY_MAX) {
        WorldSoundEntry* entry = &self->soundEntries[self->soundCount];
        entry->sound = sound;
        entry->interval = g_defaultSoundInterval;
        entry->distance = g_defaultSoundDistance;
        self->soundCount++;
    }
}

// Sets the distance range of the world's last ambient sound from the level's pair, given as how
// close it comes: 0 plays it 8000 units away, 100 plays it 3000 units away.
void SetLastWorldSoundEntryDistance(World* self, Point2* point)
{
    s32 count = self->soundCount;
    if (count != 0) {
        WorldSoundEntry* entry = &self->soundEntries[count - 1];
        entry->distance.lo = 8000.0f - point->y * 50.0f;
        entry->distance.hi = 8000.0f - point->x * 50.0f;
    }
}

// Sets the interval between plays of the world's last ambient sound, in seconds.
void SetLastWorldSoundEntryInterval(World* self, ValueRange* interval)
{
    if (!self->soundCount) {
        return;
    }
    WorldSoundEntry* entry = &self->soundEntries[self->soundCount - 1];
    entry->interval = *interval;
}

// Starts the world's ambient sounds, each repeating at random times within its interval and at
// random places within its distance range around the listener.
void StartWorldSoundEntries(World* self)
{
    for (s32 i = 0; i < self->soundCount; i++) {
        WorldSoundEntry* entry = &self->soundEntries[i];
        StartSoundEffect(entry->sound, &g_worldSoundHandle, NULL, NULL, 8000.0f, 3000.0f, 1.0f, 0.0f, 0.0f,
                         &entry->interval, &entry->distance);
    }
}

// Sets one of the level music's parameters. Mz. Ruby's fight sets parameter 0 to the section it
// wants the music to play; level scripts set any.
void SetMusicParam(s32 index, s32 value)
{
    if (value != g_musicParams[index]) {
        g_musicParams[index] = value;
        SetVoiceParam(g_levelMusicVoice, index, value);
    }
}

// Returns one of the level music's parameters, as last set or read back.
s32 GetMusicParam(s32 index)
{
    return g_musicParams[index];
}

// Reads one of the level music's parameters back from its voice: Mz. Ruby's fight reads parameter 1
// each frame until it reports the section asked for in parameter 0.
void ReadBackMusicParam(s32 index, s32)
{
    g_musicParams[index] = GetVoiceParam(g_levelMusicVoice, index);
}

// Sets the music's first MUSIC_PARAM_COUNT parameters to 0.
void ClearMusicParams(void)
{
    for (s32 i = 0; i < MUSIC_PARAM_COUNT; i++) {
        SetMusicParam(i, 0);
    }
}

// Each row's steps: down a fourth or up a semitone, ever more often up.
extern const SneakNoteSteps g_sneakNoteSteps = { {
    { -5, -5, -5, -5, -5, -5 },
    { -5, -5, -5, -5, -5, 1 },
    { -5, -5, -5, -5, 1, 1 },
    { -5, -5, -5, 1, 1, 1 },
    { -5, -5, 1, 1, 1, 1 },
    { -5, 1, 1, 1, 1, 1 },
    { 1, 1, 1, 1, 1, 1 },
} };
// Low notes always go up, high ones ever more often down.
extern const SneakNoteStepRows g_sneakNoteStepRows = { {
    6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5,
    5,
    5, 5, 5, 5, 5, 5, 5, 4, 3, 2, 1, 0,
} };

// Picks the next sneaking note and returns its pitch in semitones from the sound's own.
s32 StepSneakNotePitch()
{
    SneakNoteSteps steps = g_sneakNoteSteps;
    SneakNoteStepRows rows = g_sneakNoteStepRows;
    s32 choice = RandomIntInRange(0, SNEAK_NOTE_STEP_CHOICES - 1);
    g_sneakNoteSemitones += steps.v[rows.v[g_sneakNoteSemitones + SNEAK_NOTE_RANGE]][choice];
    return g_sneakNoteSemitones;
}

// Plays the next sneaking note with a footstep, while the sound level is below 0 (Sly sneaks, or a
// guard is close).
void PlaySneakNote(void)
{
    if (g_soundLevelBelowZero != 0) {
        f32 semitones = (f32)StepSneakNotePitch();
        StartSoundEffect(SOUND_EFFECT_SNEAK_NOTE, NULL, NULL, NULL, 0.0f, 0.0f, 0.5f,
                         semitones * (1.0f / 12.0f), 0.0f, NULL, NULL);
    }
}

// CaptionSpeaker's init method: a white caption, the defaults of its portrait window and close-up, and
// no state graph yet.
void InitCaptionSpeaker(CaptionSpeaker* self)
{
    InitPlacedObject(self);
    self->color.word = 0x80808080;
    self->portraitFieldOfView = 0.5f;
    self->portraitDistance = 400.0f;
    self->portraitPlace.x = 0.5f;
    self->portraitPlace.y = 0.5f;
    self->closeUpScreenX = 0.3f;
    self->closeUpScreenY = 0.5f;
    Vu0::Q(self->portraitLightOffset) = Vu0::FromFloats(0.0f, 0.0f, 50.0f);
    Vu0::Q(self->closeUpLightOffset) = Vu0::FromFloats(100.0f, 80.0f, 50.0f);
    self->stateGraphId = OBJECT_ID_NONE;
}

// CaptionSpeaker's start method: starts its state graph and takes it out of the drawn world.
void StartCaptionSpeaker(CaptionSpeaker* self)
{
    StartPlacedObject(self);
    SetCaptionSpeakerStateGraph(self, self->stateGraphId);
    self->desc->removeFromParent(self);
}

// Sets the state graph the speaker walks, by the id of one of its descendants, and starts walking
// it; an id that names none leaves it without.
void SetCaptionSpeakerStateGraph(CaptionSpeaker* self, s32 id)
{
    if (self->stateWalker) {
        DestroyStateWalker(self->stateWalker);
        self->stateWalker = NULL;
    }
    BaseObject* target = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                             id, self);
    self->unusedStateGraph = target;
    if (target) {
        self->stateWalker = CreateStateWalker((StateGraph*)target, self, -1, 1);
    }
    self->stateGraphId = id;
}

// SpirePoint's init method: no height limit.
void InitSpirePoint(SpirePoint* self)
{
    InitObject(self);
    self->maxHeightAbove = F32_MAX;
}

// Registers a spire point and adds it to the world's list of them.
void RegisterSpirePoint(SpirePoint* self)
{
    RegisterObject(self);
    AppendToList(&self->world->spirePoints, self);
}

// Undoes RegisterSpirePoint.
void UnregisterSpirePoint(SpirePoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->spirePoints, self);
}

// SpirePoint's copy method: copies the object's data but keeps its own list link.
void CopySpirePoint(SpirePoint* self, SpirePoint* src)
{
    PointObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}
