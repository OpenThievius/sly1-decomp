// SPDX-License-Identifier: CC0-1.0
// Fades out after a goal over the whole game and queues its movie, then the credits. PAL: the
// hideout's key is the one of the language being played, from a table of 32-byte keys.
extern IdentityKey D_eu_00249050[];  // the hideout's key in each language
extern s32 D_eu_00263710;

void FadeOutToGoalMovie(s32 goal)
{
    s32 movie = MOVIE_NONE;

    switch (goal) {
    case LEVEL_FLAG_KEY: movie = MOVIE_TEN_SECONDS; break;
    case LEVEL_FLAG_VAULT: movie = MOVIE_THIEVIUS_RACCOONUS; break;
    case LEVEL_FLAG_SPRINT: break;  // every sprint: no movie here (UnlockGoalRewards unlocks two)
    }
    StartLevelFade(&D_eu_00249050[D_eu_00263710], -1, SCREEN_FADE_STYLE_SLOW);
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}
