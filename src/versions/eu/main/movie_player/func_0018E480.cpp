// SPDX-License-Identifier: CC0-1.0
// The title of a movie (GetMovieTitle in movie_player.cpp). PAL: a movie's title is the text of
// its string id in the text table; anything else gives PAL's empty string.

extern char g_emptyText[];
const char* GetTextTableEntry(s32 id);

const char* GetMovieTitle(s32 index)
{
    if ((u32)index < MOVIE_COUNT) {
        return GetTextTableEntry((s32)g_movieTitles[index]);
    }
    return g_emptyText;
}
