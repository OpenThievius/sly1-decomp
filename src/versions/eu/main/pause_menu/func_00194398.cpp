// SPDX-License-Identifier: CC0-1.0
// PAL: fades out to the title level, whose key is entry D_eu_00263710 (the language picked on
// the language page) of the 32-byte keys at g_titleLevelKey.
extern s32 D_eu_00263710;
// Fades out to the title level, starting a new session (Quit Game, and Save and Quit once saved).
void StartPauseMenuExitFade(void)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = (IdentityKey*)&g_titleLevelKey + D_eu_00263710;
    request.arrivalKeyA = -1;
    request.arrivalKeyB = -1;
    request.flags = WORLD_LOAD_FLAG_NEW_SESSION;
    StartScreenFade(&g_screenFade, &request, SCREEN_FADE_STYLE_QUICK);
}
