// SPDX-License-Identifier: CC0-1.0
// PAL only: selects the language with the game's language id p, storing its index among the five
// (D_eu_002636D8) in D_eu_00263710.
extern s32 D_eu_002636D8[];
extern s32 D_eu_00263710;

void SelectLanguage(s32 p)
{
    s32 key = p;
    u32 i = 0;
    while (i < 5) {
        if (p == D_eu_002636D8[i]) {
            D_eu_00263710 = i;
            break;
        }
        i++;
    }
}
