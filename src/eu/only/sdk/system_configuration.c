/* SPDX-License-Identifier: CC0-1.0 */
/* The console's language, for the game's first choice of one: from the console's settings, or fixed
 * for the consoles of developers, which the version of the ROM tells. */
#include "common.h"
#include "functions/iop_file_client.h"
#include "functions/text_format.h"
#include "kernel_calls.h"

#define FILE_OPEN_READ 1
/* The bytes of the ROM version file: a version, a region letter, a console type letter, and a date. */
#define ROM_VERSION_LENGTH 14
#define ROM_VERSION_REGION_INDEX 4
#define ROM_REGION_TOOL 'T'             /* a developer's console */

/* The library's name and version. */
char g_systemConfigLibraryVersion[16] = "PsIIlibscf  2400";
s32 g_systemConfigUnusedWord = 0x21C;   /* unused; its meaning is not known */
/* The language of a developer's console. */
u8 g_developerConsoleLanguage = 0;
/* The ROM's version, read on first use: its first byte is 0 until then. */
char g_romVersion[16] = { 0 };

/* The version of the console's ROM. A file that did not open is read from and closed all the same, which only fails. */
char* ReadRomVersion(void)
{
    if (g_romVersion[0] == 0) {
        s32 file = OpenFile("rom0:ROMVER", FILE_OPEN_READ);
        if (file == -1) {
            PrintFormatted("Can't open rom0:ROMVER\n");
        }
        if (ReadFile(file, g_romVersion, ROM_VERSION_LENGTH) == -1) {
            PrintFormatted("Can't read rom error\n");
        }
        CloseFile(file);
    }
    return g_romVersion;
}

/* Whether this is a developer's console. */
s32 IsDeveloperConsole(void)
{
    if (g_romVersion[0] == 0) {
        ReadRomVersion();
    }
    return g_romVersion[ROM_VERSION_REGION_INDEX] == ROM_REGION_TOOL;
}

/* The console's language, as its settings number it. */
u32 GetSystemLanguage(void)
{
    SystemConfig config;
    u32 language;

    ReadSystemConfig(&config);  /* read again below where it is used */
    if (IsDeveloperConsole()) {
        language = g_developerConsoleLanguage;
    } else {
        ReadSystemConfig(&config);
        if (config.format == 0) {
            language = config.oldLanguage;
        } else {
            language = config.language;
        }
    }
    return language;
}

/* The days of each month of a common year; unused. */
const u8 g_daysPerMonth[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
