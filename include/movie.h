// SPDX-License-Identifier: CC0-1.0
// The game's movies, in the order of the hideout's movie selector (g_movieKeys, g_movieTitles). Each is
// named after its title.
#ifndef MOVIE_H
#define MOVIE_H

enum Movie {
    MOVIE_NONE = -1,
    MOVIE_SECRET_POLICE_FILE = 0,
    MOVIE_TOKYO_POLICE_FILE = 1,        // for finishing the story
    MOVIE_MAKING_OF = 2,                // these two for every Master Thief Sprint
    MOVIE_COMMERCIALS_AND_OUTTAKES = 3, // "Tokyo Ending" in PAL
    MOVIE_TIDE_OF_TERROR = 4,           // each episode's, with its boss's after it
    MOVIE_RALEIGH_HUNG_OUT_TO_DRY = 5,
    MOVIE_SUNSET_SNAKE_EYES = 6,
    MOVIE_MUGGSHOT_BUSTED = 7,
    MOVIE_VICIOUS_VOODOO = 8,
    MOVIE_MZ_RUBY_VEXED = 9,
    MOVIE_FIRE_IN_THE_SKY = 10,
    MOVIE_PANDA_KING_ON_ICE = 11,
    MOVIE_COLD_HEART_OF_HATE = 12,
    MOVIE_TEN_SECONDS = 13,             // the end of the story
    MOVIE_THIEVIUS_RACCOONUS = 14,      // for opening every vault
    MOVIE_CREDITS = 15,
    MOVIE_COUNT = 16,
};

// A movie's bit in a set of movies (GameProgress::unlockedMovies).
#define MOVIE_BIT(movie) (1 << (movie))

#endif
