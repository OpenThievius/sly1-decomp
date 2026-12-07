// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// PAL: fades out to the title level, whose key is the one of the language being played (picked
// on the language page) among the 32-byte keys at g_titleLevelKey.
// Fades out to the title level, starting a new session (Quit Game, and Save and Quit once saved).
void StartPauseMenuExitFade(void)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = (IdentityKey*)&g_titleLevelKey + g_languageIndex;
    request.arrivalKeyA = -1;
    request.arrivalKeyB = -1;
    request.flags = WORLD_LOAD_FLAG_NEW_SESSION;
    StartScreenFade(&g_screenFade, &request, SCREEN_FADE_STYLE_QUICK);
}
