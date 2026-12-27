// SPDX-License-Identifier: CC0-1.0
// The languages of PAL's game. The menus offer five, and each level has a world file, with its texts and
// voices, for each of them.
#ifndef PAL_LANGUAGE_H
#define PAL_LANGUAGE_H

#include "common.h"

#define PAL_LANGUAGE_COUNT 5

enum PalLanguageId {
    PAL_LANGUAGE_ID_ENGLISH = 0,
    PAL_LANGUAGE_ID_FRENCH = 1,
    PAL_LANGUAGE_ID_ITALIAN = 2,
    PAL_LANGUAGE_ID_GERMAN = 3,
    PAL_LANGUAGE_ID_SPANISH = 4,
    PAL_LANGUAGE_ID_JAPANESE = 5,
    PAL_LANGUAGE_ID_KOREAN = 6,
    PAL_LANGUAGE_ID_COUNT = 7
};

// What GetSystemLanguage returns: the language setting of the console.
enum SystemLanguage {
    SYSTEM_LANGUAGE_JAPANESE = 0,
    SYSTEM_LANGUAGE_ENGLISH = 1,
    SYSTEM_LANGUAGE_FRENCH = 2,
    SYSTEM_LANGUAGE_SPANISH = 3,
    SYSTEM_LANGUAGE_GERMAN = 4,
    SYSTEM_LANGUAGE_ITALIAN = 5,
    SYSTEM_LANGUAGE_NONE = 100      // no setting: the console has no Korean
};

#ifdef __cplusplus
extern "C"
#endif
u32 GetSystemLanguage(void);

#endif
