// SPDX-License-Identifier: CC0-1.0
// Copies a 7-word table to the stack and stores in D_eu_00263710 the index of the first of five entries (via D_eu_002636D8) matching the argument.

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
    for (u32 i = 0; i < 5; i++) {
        if (key == t.codes[D_eu_002636D8[i]]) {
            D_eu_00263710 = i;
            break;
        }
    }
}
