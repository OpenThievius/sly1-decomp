// SPDX-License-Identifier: CC0-1.0
// The title of a movie (GetMovieTitle in movie_player.cpp). PAL: an index under 16 gives the text
// of its id in a table; anything else gives one fallback string. D_eu_0026AC20 is US
// g_movieTitles, at an address the tools do not pair.

extern s32 D_eu_0026AC20[];
extern u8 D_eu_0027F0B0[];
const char* GetTextTableEntry(s32 id);

const char* GetMovieTitle(s32 index)
{
    if ((u32)index < 16) {
        return GetTextTableEntry(D_eu_0026AC20[index]);
    }
    return (const char*)D_eu_0027F0B0;
}
