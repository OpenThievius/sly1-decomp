// SPDX-License-Identifier: CC0-1.0
// PAL: the object is element D_eu_00263710 (32 bytes each) of the table at g_titleLevelKey
extern s32 D_eu_00263710;
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
    StartLevelFade((IdentityKey*)&g_titleLevelKey + D_eu_00263710, -1, SCREEN_FADE_STYLE_QUICK);
}
