// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// Resets the game session from the title: PAL first clears the language being played and sets it
// from the system's language setting (GetSystemLanguage, SelectLanguageFromSystem), then calls
// ResetGameSessionAndFade.
u32 GetSystemLanguage(void);
void SelectLanguageFromSystem(s32 key);

void RunResetGameSession(void)
{
    g_languageIndex = 0;
    SelectLanguageFromSystem(GetSystemLanguage());
    ResetGameSessionAndFade();
}
