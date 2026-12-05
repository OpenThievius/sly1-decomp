// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// Fades out after a goal over the whole game and queues its movie, then the credits. PAL: the
// hideout's key is the one of the language being played, among 32-byte keys from
// g_hideoutLevelKey.

void FadeOutToGoalMovie(s32 goal)
{
    s32 movie = MOVIE_NONE;

    switch (goal) {
    case LEVEL_FLAG_KEY: movie = MOVIE_TEN_SECONDS; break;
    case LEVEL_FLAG_VAULT: movie = MOVIE_THIEVIUS_RACCOONUS; break;
    case LEVEL_FLAG_SPRINT: break;  // every sprint: no movie here (UnlockGoalRewards unlocks two)
    }
    StartLevelFade((IdentityKey*)g_hideoutLevelKey + g_languageIndex, -1, SCREEN_FADE_STYLE_SLOW);
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}
