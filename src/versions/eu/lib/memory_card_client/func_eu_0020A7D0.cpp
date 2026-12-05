// SPDX-License-Identifier: CC0-1.0
// Only in PAL: reads the ROM version on first use, then tells whether its fifth byte (the region
// letter) is 'T'.
extern char D_eu_00284650[];
char* ReadRomVersion(void);

s32 IsRomVersionRegionT(void)
{
    if (D_eu_00284650[0] == 0) {
        ReadRomVersion();
    }
    return D_eu_00284650[4] == 0x54;
}
