// SPDX-License-Identifier: CC0-1.0
// Resets the whole game session and fades to the title level. PAL: the title level's key is
// element D_eu_00263710 (the language being played, 32 bytes each) of the table at
// g_titleLevelKey.
extern s32 D_eu_00263710;
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
    StartLevelFade((IdentityKey*)&g_titleLevelKey + D_eu_00263710, -1, SCREEN_FADE_STYLE_QUICK);
}
