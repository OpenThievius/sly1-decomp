// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// Resets the whole game session and fades to the front end's level. PAL: the front end's level's key is the
// one of the language being played, 32 bytes each from g_frontEndLevelKey.
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
    StartLevelFade((IdentityKey*)&g_frontEndLevelKey + g_languageIndex, -1, SCREEN_FADE_STYLE_QUICK);
}
