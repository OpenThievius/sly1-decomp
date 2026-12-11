// SPDX-License-Identifier: CC0-1.0
// A 32-byte key: eight words, of which two (the third and the seventh) identify it. Two keys
// are the same when they are one, or when both exist and (w[2] ^ w[6]) of each agree: the test
// FindLevelInfoByKey runs over g_levelInfos and that PlayMovie, StartFadeSkip and
// SessionKey::Same inline. Written for this project from what retail's code does
// (matching/build/swarm/st3/groups.tsv, g2307 and g4680).
//
// FindKeyIndex, QueueMovie and PlayMovie (movie_player.cpp) take one as a parameter;
// g_logoMovieKey is one (global_tables.cpp defines it), g_loadedLevelKey another (its label is 0x1C bytes: its
// readers stop at the seventh word), and every entry of g_levelInfos begins with one (level_info.h).
// The same-key test stays with its views: their forms differ (SessionKey also tests this).
#ifndef IDENTITY_KEY_H
#define IDENTITY_KEY_H

#include "common.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

struct IdentityKey {
    union {
        u32 words[8];           // 0x00: PlayMovie, g_levelInfos's entries (u32)
        s32 signedWords[8];     // 0x00: FindKeyIndex, StartFadeSkip, SessionKey, FindLevelInfoByKey (s32 words 2 and 6)
    };
};

typedef char check_IdentityKey[sizeof(IdentityKey) == 0x20 ? 1 : -1];

extern const IdentityKey g_logoMovieKey;    // global_tables.cpp
#ifdef VERSION_EU
// PAL: a key per language; PAL's readers (0x160F64, 0x160FD4, 0x194FB4) add the language index << 5.
extern const IdentityKey g_frontEndLevelKey[PAL_LANGUAGE_COUNT];
#else
extern const IdentityKey g_frontEndLevelKey;      // global_tables.cpp (PAL reads a table of keys from it, by its language)
#endif
extern IdentityKey g_loadedLevelKey;           // screen_fade.cpp, oscillator.cpp, game_progress.cpp (label of 0x1C bytes)

#endif
