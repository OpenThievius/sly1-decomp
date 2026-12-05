// SPDX-License-Identifier: CC0-1.0
// PAL picks the element D_eu_00263710 (32 bytes each) of the table at g_hideoutLevelKey + 0x80
// for the first call.
extern s32 D_eu_00263710;
// Starts leaving the level, as US's BeginLevelExit; the hideout's key is the language's.
void BeginLevelExit(s32 flag, s32 fadeStyle)
{
    GameProgress* ctx = g_saveData;
    LevelRecord* hub;
    ObjectSubGroup* v;
    IdentityKey* levelKey;
    FadeRequest args;
    // The final episode, and the first level of an episode whose second level is not visited
    // yet, lead back to the hideout; the first level otherwise leads to the second.
    if (ctx->episodeIndex == 5) {
        goto lm1;
    }
    if (ctx->levelIndex != 0) {
        goto l4490;
    }
    hub = &g_currentEpisode->levels[1];
    if ((hub->flags & LEVEL_FLAG_VISITED) != 0) {
        goto l4470;
    }
lm1:
    StartLevelFade((IdentityKey*)(g_hideoutLevelKey + 0x80 + D_eu_00263710 * 32), -1, fadeStyle);
    return;
l4470:
    levelKey = (IdentityKey*)LookupLevelInfo((ctx->episodeIndex << 8) | 1);
    StartLevelFade(levelKey, 0x1BD, fadeStyle);
    return;
    // Elsewhere the player leaves through the active sub-group (its exit), or the level reloads.
l4490:
    v = (ObjectSubGroup*)FindActiveObjectSubGroup();
    if (v == 0) {
        goto larg;
    }
    if (flag != 0) {
        v->count = 0;
    }
    StartObjectSubGroupFinish(v);
    return;
larg:
    args.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    args.key = &g_loadedLevelKey;
    args.arrivalKeyA = -1;
    args.arrivalKeyB = -1;
    args.flags = 0;
    StartScreenFade(&g_screenFade, &args, fadeStyle);
}
