// SPDX-License-Identifier: CC0-1.0
// The game's sixteen movies, by their index in g_movieKeys and g_movieTitles (movie_player.cpp):
// the 4x4 grid of Bentley's movie selector in the hideout. Each name follows the title the game
// shows for it. GameProgress::unlockedMovies has a bit per movie the selector may play, and
// watchedMovies a bit per movie that may be skipped (MOVIE_BIT). The logo movie that plays at boot
// (g_logoMovieKey) is none of them. Each key gives the movie's sectors on the disc: an MPEG
// program stream, 640x480 video at 29.97 pictures a second with its audio (movie_player.cpp,
// MOVIE_STREAM_VIDEO).
#ifndef MOVIE_H
#define MOVIE_H

enum Movie {
    MOVIE_NONE = -1,
    MOVIE_SECRET_POLICE_FILE = 0,       // "The Secret Police File"
    MOVIE_TOKYO_POLICE_FILE = 1,        // "The Tokyo Police File": unlocked with the story's end
    MOVIE_MAKING_OF = 2,                // "The Making Of Sly Cooper": unlocked by every sprint
    MOVIE_COMMERCIALS_AND_OUTTAKES = 3, // "Commercials & Outtakes": unlocked by every sprint; PAL's
                                        // title for it is "Tokyo Ending" (pal_text.h)
    MOVIE_TIDE_OF_TERROR = 4,           // episode 1's movie, then its boss's: 5
    MOVIE_RALEIGH_HUNG_OUT_TO_DRY = 5,
    MOVIE_SUNSET_SNAKE_EYES = 6,        // episode 2
    MOVIE_MUGGSHOT_BUSTED = 7,
    MOVIE_VICIOUS_VOODOO = 8,           // episode 3
    MOVIE_MZ_RUBY_VEXED = 9,
    MOVIE_FIRE_IN_THE_SKY = 10,         // episode 4
    MOVIE_PANDA_KING_ON_ICE = 11,
    MOVIE_COLD_HEART_OF_HATE = 12,      // episode 5
    MOVIE_TEN_SECONDS = 13,             // "Ten Seconds": the story's end, after the last boss
    MOVIE_THIEVIUS_RACCOONUS = 14,      // "The Thievius Raccoonus": every vault opened
    MOVIE_CREDITS = 15,                 // played after the last two
    MOVIE_COUNT = 16,
};

// A movie's bit in GameProgress::unlockedMovies and watchedMovies.
#define MOVIE_BIT(movie) (1 << (movie))

#endif
