// SPDX-License-Identifier: CC0-1.0
// Only in PAL: reads the ROM version on first use, then tells whether its fifth byte (the region
// letter) is 'T'.
extern char g_romVersion[];
char* ReadRomVersion(void);

// Where the ROM version string keeps its region letter, and the letter of the consoles this asks
// about (the development tools [inference]).
#define ROM_VERSION_REGION_INDEX 4
#define ROM_REGION_TOOL 'T'

s32 IsRomVersionRegionT(void)
{
    if (g_romVersion[0] == 0) {
        ReadRomVersion();
    }
    return g_romVersion[ROM_VERSION_REGION_INDEX] == ROM_REGION_TOOL;
}
