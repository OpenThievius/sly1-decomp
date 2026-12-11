// SPDX-License-Identifier: CC0-1.0
// The IOP's volume channels the game sets by number (SetIopVolumeChannel, iop_commands.cpp), and
// the rows of factors whose product makes the volume of each of the first four
// (g_volumeChannelFactors, SetVolumeChannelFactor in sound_system.cpp). Written for this project
// from what retail's code does.
#ifndef SOUND_VOLUME_CHANNEL_H
#define SOUND_VOLUME_CHANNEL_H

// The master volume channel [inference: it covers all the game's sound]: SetIopVolumeChannel8
// sets it (ReloadLevel mutes it, ResetVolumeChannelFactors restores it), and a playing movie
// turns it down to half (StartMovieStream, StopMovieStream). Channel 8, PAL's 16.
#ifdef VERSION_EU
#define IOP_VOLUME_CHANNEL_MASTER 16
#else
#define IOP_VOLUME_CHANNEL_MASTER 8
#endif

// The four channels g_volumeChannelFactors has a column for (VOLUME_CHANNEL_COUNT).
// Channel 1 is the music: the Music option silences it (SilenceVolumeChannel3), and so do the level
// and its animations (SilenceVolumeChannel2). Channel 2 is the voices [inference]: the stream
// voices are started with 2 as their channel argument (StartStreamedVoice), a movie's audio sets
// its volume (StartMovieStream), and it is the one channel a locked stream voice does not duck and
// that the pause slowdown, the Binocucom and the cutscenes do not dim. Channel 0 is the sound
// effects [inference]: those rows dim it together with the music, and a world load mutes it alone.
// Channel 3 is dimmed only by the world fade and a locked stream voice; its role is not shown.
#define VOLUME_CHANNEL_COUNT 4
enum VolumeChannel {
    VOLUME_CHANNEL_EFFECTS = 0,
    VOLUME_CHANNEL_MUSIC = 1,
    VOLUME_CHANNEL_VOICE = 2,
};

// The rows of g_volumeChannelFactors, each set by one user; every factor is 1 but those below.
#define VOLUME_ROW_COUNT 11
enum VolumeFactorRow {
    VOLUME_ROW_DEFAULT_MIX = 0,     // the defaults: the music at 0.5 (g_defaultVolumeChannelFactors)
    VOLUME_ROW_LEVEL_MUSIC = 1,     // the music's volume the level gives (World::volumeChannel1Factor)
    VOLUME_ROW_MUSIC_SILENCE = 2,   // SilenceVolumeChannel2 / RestoreVolumeChannel2
    VOLUME_ROW_MUSIC_OPTION = 3,    // the Music: Off option (SilenceVolumeChannel3)
    VOLUME_ROW_TIME_SCALE = 4,      // effects and music dim to 60% as the game clock slows to a pause (ApplyStackTimeScale)
    VOLUME_ROW_BINOCUCOM = 5,       // effects and music at 0.6 while Sly looks through the Binocucom
    VOLUME_ROW_WORLD_FADE = 6,      // SetVolumeChannel6Factors (screen_fade's world load fade)
    VOLUME_ROW_SOUND_LEVEL = 7,     // music faded while the sound level is below 0
    VOLUME_ROW_STREAM_DUCK = 8,     // effects, music and channel 3 halved while a locked stream voice plays
    VOLUME_ROW_SEQUENCE_DIM = 9,    // effects and music at 0.6 during a cutscene that dims them (step_sequence.cpp)
    VOLUME_ROW_WORLD_LOAD = 10,     // effects muted while a world loads (on_off_object.cpp)
};

#endif
