// SPDX-License-Identifier: CC0-1.0
// PAL picks the object from a table of 32-byte entries indexed by a global, not a fixed one.
extern u8 D_eu_00249050[];
extern s32 D_eu_00263710;

void FadeOutToGoalMovie(s32 goal)
{
    s32 movie = MOVIE_NONE;

    if (goal != LEVEL_FLAG_VAULT) { if (goal < 5) { if (goal == LEVEL_FLAG_KEY) { movie = MOVIE_TEN_SECONDS; } } } else { movie = MOVIE_THIEVIUS_RACCOONUS; }
    StartLevelFade((IdentityKey*)(D_eu_00249050 + D_eu_00263710 * 32), -1, SCREEN_FADE_STYLE_SLOW);
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}
