// SPDX-License-Identifier: CC0-1.0
// The languages PAL plays in: the ones its menus offer and the one being played. Only PAL's own
// definitions use it. Written for this project from what PAL's code does and from the strings of
// PAL's text tables (pal_text.h), read on PAL's own disc.
#ifndef PAL_LANGUAGE_H
#define PAL_LANGUAGE_H

#include "common.h"

// The languages PAL plays in: a level has a world key for each, the first being English's, then
// French, German, Spanish and Italian (the text table each key's world holds is in that language).
#define PAL_LANGUAGE_COUNT 5

// The game's language ids. The language page's choice for an id is PAUSE_MENU_CHOICE_COUNT + id
// (BuildPauseMenuPage, SelectLanguage), whose label, text PAL_TEXT_LANGUAGE_NAMES + id, is the
// language's name in that language in every text table (it reads "English", then the French,
// Italian, German and Spanish words for those languages, then "Japanese" and "Korean"). PAL offers
// the first five (g_languageIds); no PAL world has a Japanese or Korean text table.
enum PalLanguageId {
    PAL_LANGUAGE_ID_ENGLISH = 0,
    PAL_LANGUAGE_ID_FRENCH = 1,
    PAL_LANGUAGE_ID_ITALIAN = 2,
    PAL_LANGUAGE_ID_GERMAN = 3,
    PAL_LANGUAGE_ID_SPANISH = 4,
    PAL_LANGUAGE_ID_JAPANESE = 5,
    PAL_LANGUAGE_ID_KOREAN = 6,
    PAL_LANGUAGE_ID_COUNT = 7       // the language choices after US's (ActivatePauseMenuSelection)
};

// The console's language setting as GetSystemLanguage returns it, named by the language id
// g_systemLanguageCodes pairs each value with. SelectLanguageFromSystem compares the setting only
// with the values of the languages offered (g_languageIds), so Japanese's and Korean's are never
// compared; SYSTEM_LANGUAGE_NONE, Korean's, is no value of the 5-bit setting.
enum SystemLanguage {
    SYSTEM_LANGUAGE_JAPANESE = 0,
    SYSTEM_LANGUAGE_ENGLISH = 1,
    SYSTEM_LANGUAGE_FRENCH = 2,
    SYSTEM_LANGUAGE_SPANISH = 3,
    SYSTEM_LANGUAGE_GERMAN = 4,
    SYSTEM_LANGUAGE_ITALIAN = 5,
    SYSTEM_LANGUAGE_NONE = 100
};

extern s32 g_languageIds[PAL_LANGUAGE_COUNT];  // the game's language id of each language offered
extern s32 g_languageCount;     // how many languages are offered
extern s32 g_languageIndex;     // the language being played: its index in g_languageIds

#endif
