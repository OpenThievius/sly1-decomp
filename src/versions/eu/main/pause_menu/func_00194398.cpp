// SPDX-License-Identifier: CC0-1.0
// PAL: fades out to the title level, whose key is entry D_eu_00263710 (the language picked on
// the language page) of the 32-byte keys at g_titleLevelKey.
extern s32 D_eu_00263710;
void StartPauseMenuExitFade(void)
{
    FadeRequest args;
    args.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    args.key = (IdentityKey*)&g_titleLevelKey + D_eu_00263710;
    args.arrivalKeyA = -1;
    args.arrivalKeyB = -1;
    args.flags = 4;
    StartScreenFade(&g_screenFade, &args, SCREEN_FADE_STYLE_QUICK);
}
