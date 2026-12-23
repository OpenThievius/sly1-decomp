// SPDX-License-Identifier: CC0-1.0
// The IOP's volume channels the game sets by number (SetIopVolumeChannel, iop_commands.cpp), and
// the rows of factors whose product makes the volume of each of the first four
// (g_volumeChannelFactors, SetVolumeChannelFactor in sound_system.cpp).
#ifndef SOUND_VOLUME_CHANNEL_H
#define SOUND_VOLUME_CHANNEL_H

// The master volume channel, over all the others: a level's reload mutes it, and a movie turns it
// down to half.
#ifdef VERSION_EU
#define IOP_VOLUME_CHANNEL_MASTER 16
#else
#define IOP_VOLUME_CHANNEL_MASTER 8
#endif

// The four channels g_volumeChannelFactors has a column for.
#define VOLUME_CHANNEL_COUNT 4
enum VolumeChannel {
    VOLUME_CHANNEL_EFFECTS = 0,
    VOLUME_CHANNEL_MUSIC = 1,
    VOLUME_CHANNEL_VOICE = 2,       // the streamed voices, and a movie's audio
    VOLUME_CHANNEL_OTHER = 3,       // dimmed only by the world fade and by a locked stream voice
};

// The rows of g_volumeChannelFactors, each set by one user; every factor is 1 but those below.
#define VOLUME_ROW_COUNT 11
enum VolumeFactorRow {
    VOLUME_ROW_DEFAULT_MIX = 0,     // the defaults: the music at 0.5 (g_defaultVolumeChannelFactors)
    VOLUME_ROW_LEVEL_MUSIC = 1,     // the music's volume in the level (World::musicVolume)
    VOLUME_ROW_MUSIC_SILENCE = 2,   // SilenceLevelMusic / RestoreLevelMusic (animation events 3 and 2)
    VOLUME_ROW_MUSIC_OPTION = 3,    // the Music: Off option (ApplyMusicOption)
    VOLUME_ROW_TIME_SCALE = 4,      // effects and music dim to 60% as the game clock slows to a pause (ApplyStackTimeScale)
    VOLUME_ROW_BINOCUCOM = 5,       // effects and music at 0.6 while Sly looks through the Binocucom
    VOLUME_ROW_WORLD_FADE = 6,      // SetWorldFadeVolume: every channel, as the screen fades between levels
    VOLUME_ROW_SOUND_LEVEL = 7,     // music faded while the sound level is below 0
    VOLUME_ROW_STREAM_DUCK = 8,     // every channel but the voices' halved while a locked stream voice plays
    VOLUME_ROW_SEQUENCE_DIM = 9,    // effects and music at 0.6 during a cutscene that dims them (step_sequence.cpp)
    VOLUME_ROW_WORLD_LOAD = 10,     // effects muted while a world loads (camera_zone.cpp)
};

#endif
