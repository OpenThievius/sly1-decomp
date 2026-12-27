// SPDX-License-Identifier: CC0-1.0
// The parameters of the level music, by which the game steers it and hears back from it (SetMusicParam,
// GetMusicParam, ReadBackMusicParam).
#ifndef MUSIC_PARAM_H
#define MUSIC_PARAM_H

enum MusicParam {
    MUSIC_PARAM_WANTED_SECTION = 0,     // the section of Mz. Ruby's music to play
    MUSIC_PARAM_PLAYING_SECTION = 1,    // the section it plays, read back
    MUSIC_PARAM_SONG_STOPPED = 2,       // set to 1 as a missed note ends her song
};

#endif
