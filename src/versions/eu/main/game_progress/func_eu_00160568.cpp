// SPDX-License-Identifier: CC0-1.0
// PAL only: picks the language that matches the system's language setting key, storing its index
// among the five languages (D_eu_002636D8) in D_eu_00263710; the table of codes is copied to the
// stack first.

// The system's language setting (GetSystemLanguage) of each of the game's language ids.
struct PalSystemLanguageCodes {
    s32 codes[7];
};
extern PalSystemLanguageCodes D_eu_0024CB00;
extern s32 D_eu_002636D8[];
extern s32 D_eu_00263710;

void SelectLanguageFromSystem(s32 key)
{
    PalSystemLanguageCodes t = D_eu_0024CB00;
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (key == t.codes[D_eu_002636D8[i]]) {
            D_eu_00263710 = i;
            break;
        }
    }
}
