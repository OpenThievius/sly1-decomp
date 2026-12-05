// SPDX-License-Identifier: CC0-1.0
// Resets the game session from the title: PAL first clears the language index D_eu_00263710 and
// sets it from the system's language setting (GetSystemLanguage, SelectLanguageFromSystem), then
// calls ResetGameSessionAndFade.
extern s32 D_eu_00263710;
u32 GetSystemLanguage(void);
void SelectLanguageFromSystem(s32 key);

void RunResetGameSession(void)
{
    D_eu_00263710 = 0;
    SelectLanguageFromSystem(GetSystemLanguage());
    ResetGameSessionAndFade();
}
