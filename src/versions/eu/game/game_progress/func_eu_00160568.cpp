// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// PAL only: picks the language that matches the system's language setting key, storing its index
// among the languages offered in g_languageIndex; the table of codes is copied to the stack first.

// The table of codes (PalSystemLanguageCodes) is defined in game_progress.cpp, at the start of the
// file's .rodata, where US has its level names.
extern const PalSystemLanguageCodes g_systemLanguageCodes;

void SelectLanguageFromSystem(s32 key)
{
    PalSystemLanguageCodes t = g_systemLanguageCodes;
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (key == t.codes[g_languageIds[i]]) {
            g_languageIndex = i;
            break;
        }
    }
}
