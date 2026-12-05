// SPDX-License-Identifier: CC0-1.0
// PAL's hideout has a level key per language: the 32-byte keys from g_hideoutLevelKey + 0x80, the
// language index D_eu_00263710 picking one.
extern s32 D_eu_00263710;
// Leaves the level, as US's BeginLevelExit; the hideout's key is the language's.
void BeginLevelExit(s32 skipAnimations, s32 fadeStyle)
{
    GameProgress* progress = g_saveData;
    if (progress->episodeIndex == EPISODE_LAST
        || (progress->levelIndex == LEVEL_INDEX_INTRO && (g_currentEpisode->levels[LEVEL_INDEX_HUB].flags & LEVEL_FLAG_VISITED) == 0)) {
        StartLevelFade((IdentityKey*)(g_hideoutLevelKey + 0x80 + D_eu_00263710 * 32), -1, fadeStyle);
    } else if (progress->levelIndex == LEVEL_INDEX_INTRO) {
        IdentityKey* hubKey = (IdentityKey*)LookupLevelInfo(LEVEL_KEY(progress->episodeIndex, LEVEL_INDEX_HUB));
        StartLevelFade(hubKey, HUB_ARRIVAL_FROM_INTRO, fadeStyle);
    } else {
        ObjectSubGroup* activeExit = FindActiveObjectSubGroup();
        if (activeExit != 0) {
            if (skipAnimations != 0) {
                activeExit->count = 0;
            }
            StartObjectSubGroupFinish(activeExit);
        } else {
            FadeRequest reload;
            reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            reload.key = &g_loadedLevelKey;
            reload.arrivalKeyA = -1;
            reload.arrivalKeyB = -1;
            reload.flags = 0;
            StartScreenFade(&g_screenFade, &reload, fadeStyle);
        }
    }
}
