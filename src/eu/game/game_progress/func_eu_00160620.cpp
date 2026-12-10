// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// PAL only: selects the language with the game's language id p, storing its index among the
// languages offered in g_languageIndex.

void SelectLanguage(s32 p)
{
    u32 i = 0;
    while (i < PAL_LANGUAGE_COUNT) {
        if (p == g_languageIds[i]) {
            g_languageIndex = i;
            break;
        }
        i++;
    }
}
