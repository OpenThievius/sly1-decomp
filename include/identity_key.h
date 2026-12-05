// SPDX-License-Identifier: CC0-1.0
// A 32-byte key: eight words, of which two (the third and the seventh) identify it. Two keys
// are the same when they are one, or when both exist and (w[2] ^ w[6]) of each agree: the test
// FindLevelInfoByKey runs over g_levelInfos and that PlayMovie, StartFadeSkip and
// SessionKey::Same inline. Written for this project from what retail's code does
// (build/swarm/st3/groups.tsv, g2307 and g4680).
//
// FindKeyIndex, QueueMovie and PlayMovie (movie_player.cpp) take one as a parameter;
// g_watchedMovieKey is one (global_tables.cpp defines it), g_loadedLevelKey another (its label is 0x1C bytes: its
// readers stop at the seventh word), and every entry of g_levelInfos begins with one (level_info.h).
// The same-key test stays with its views: their forms differ (SessionKey also tests this).
#ifndef IDENTITY_KEY_H
#define IDENTITY_KEY_H

#include "common.h"

struct IdentityKey {
    union {
        u32 words[8];           // 0x00: PlayMovie, g_levelInfos's entries (u32)
        s32 signedWords[8];           // 0x00: FindKeyIndex, StartFadeSkip, SessionKey, FindLevelInfoByKey (s32 words 2 and 6)
    };
};

typedef char check_IdentityKey[sizeof(IdentityKey) == 0x20 ? 1 : -1];

extern const IdentityKey g_watchedMovieKey;    // global_tables.cpp
extern const IdentityKey g_titleLevelKey;      // global_tables.cpp (PAL reads a table of keys from it, by D_eu_00263710)
extern IdentityKey g_loadedLevelKey;      // warp_menu.cpp, oscillator.cpp, game_progress.cpp (label of 0x1C bytes)

#endif
