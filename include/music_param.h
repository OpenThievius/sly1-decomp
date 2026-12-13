// SPDX-License-Identifier: CC0-1.0
// The parameters of the level music's voice that the game reads and writes by index (SetMusicParam,
// GetMusicParam, ReadBackMusicParam in sound_system.cpp; the level's scripts pass any index, and
// ClearMusicParams resets the first eight). Written for this project from what the game's code
// does.
#ifndef MUSIC_PARAM_H
#define MUSIC_PARAM_H

enum MusicParam {
    // The section the music is asked to play: Mz. Ruby's fight writes 0 to 10, one per stage of
    // hers (HandleMzRubyBossNotification).
    MUSIC_PARAM_WANTED_SECTION = 0,
    // The section the music plays, read back from the IOP: the fight restarts its beat clock once
    // it equals the one asked for (UpdateMzRubyBoss).
    MUSIC_PARAM_PLAYING_SECTION = 1,
};

#endif
