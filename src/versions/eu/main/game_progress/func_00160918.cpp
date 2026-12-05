// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// Resets the whole game session and fades to the title level. PAL: the title level's key is the
// one of the language being played, 32 bytes each from g_titleLevelKey.
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
    StartLevelFade((IdentityKey*)&g_titleLevelKey + g_languageIndex, -1, SCREEN_FADE_STYLE_QUICK);
}
