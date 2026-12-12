/* SPDX-License-Identifier: CC0-1.0 */
/* Only in PAL: a library object US does not link, which reads the console's configuration: the
 * ROM version string (ReadRomVersion, from the file "rom0:ROMVER"), whether that ROM is a tool's
 * (IsRomVersionRegionT) and the console's language setting (GetSystemLanguage, which PAL's
 * reset of the game session passes to SelectLanguageFromSystem). The whole object
 * (matching/config/eu/files_only.tsv, matching/docs/VERSIONS.md "Files only one version links"):
 *   .text   0x20A730-0x20A8B8: the three functions, then func_eu_0020A870, the last words a
 *           stripped function left (matching/config/eu/original_asm.tsv: remnant);
 *   .rodata 0x251270-0x2512BC: the three strings ReadRomVersion reads (its code loads them at
 *           0x20A758, 0x20A778 and 0x20A798), then a table of the days of each month no code of
 *           PAL reads; the 4 zero bytes to 0x2512C0 are the alignment of memory_card_client's .rodata;
 *   .data   0x284638-0x284660: the library's identification string, a word no code of PAL reads,
 *           the byte GetSystemLanguage returns for a tool's ROM (read at 0x20A834) and the ROM
 *           version buffer (read at 0x20A740, 0x20A7DC and returned at 0x20A7AC).
 * It lies between the math library's copy_sign.c and memory_card_client.cpp in every section.
 * C, built by the cc1 of 2.9-ee-991111 like Sony's other C libraries (config/cflags.tsv,
 * docs/TOOLCHAIN.md): its identification string fills its 16 bytes with no terminator, which
 * only C accepts. Written for this project from PAL's code and bytes. */
#include "common.h"
#include "asm_func.h"

/* The bytes of the ROM version file read. */
#define ROM_VERSION_LENGTH 14
/* Where the ROM version string keeps its region letter, and the letter of the consoles this asks
 * about (the development tools [inference]). */
#define ROM_VERSION_REGION_INDEX 4
#define ROM_REGION_TOOL 'T'

/* The fields of the configuration word GetSystemLanguage reads, named by position and by use:
 * when the 3-bit field at bit 13 is zero the language is the single bit at bit 4, otherwise the
 * 5-bit field at bit 16 (SelectLanguageFromSystem maps the value to the game's language). */
#define SYSTEM_CONFIG_BIT4_SHIFT 4
#define SYSTEM_CONFIG_BIT4_MASK 1
#define SYSTEM_CONFIG_SELECTOR_SHIFT 13
#define SYSTEM_CONFIG_SELECTOR_MASK 7
#define SYSTEM_CONFIG_LANGUAGE_SHIFT 16
#define SYSTEM_CONFIG_LANGUAGE_MASK 0x1F

/* What ReadSystemConfig fills: four words, the first holds the fields read here (US and PAL's
 * second kernel patch installer reads that word alone: ConfigWord, src/sdk/patch_installer_2.cpp). */
typedef struct SystemConfig {
    u32 word;
    u32 rest[3];
} SystemConfig;

s32 OpenFile(const char* name, u32 flags, ...);
s32 ReadFile(s32 fd, void* buf, s32 size);
s32 CloseFile(s32 handle);
s32 PrintFormatted(const char* fmt, ...);
void ReadSystemConfig(SystemConfig* out);

/* The library's identification string. */
char g_systemConfigLibraryVersion[16] = "PsIIlibscf  2400";
/* A word no code of PAL reads (a stripped function's [inference]). */
s32 D_eu_00284648 = 0x21C;
/* The language GetSystemLanguage returns for a tool's ROM. */
u8 g_toolRomLanguage = 0;
/* The ROM version, read on first use: its first byte stays 0 until then. Its 16 bytes reach
 * memory_card_client's .data. */
char g_romVersion[16] = { 0 };

/* On first use reads the ROM version file into g_romVersion (printing a message when it cannot
 * open or read it) and returns the buffer. */
char* ReadRomVersion(void)
{
    if (g_romVersion[0] == 0) {
        s32 fd = OpenFile("rom0:ROMVER", 1);
        if (fd == -1) {
            PrintFormatted("Can't open rom0:ROMVER\n");
        }
        if (ReadFile(fd, g_romVersion, ROM_VERSION_LENGTH) == -1) {
            PrintFormatted("Can't read rom error\n");
        }
        CloseFile(fd);
    }
    return g_romVersion;
}

/* Reads the ROM version on first use, then tells whether its fifth byte (the region letter) is
 * 'T'. */
s32 IsRomVersionRegionT(void)
{
    if (g_romVersion[0] == 0) {
        ReadRomVersion();
    }
    return g_romVersion[ROM_VERSION_REGION_INDEX] == ROM_REGION_TOOL;
}

/* The console's language from the system configuration word, or for a console whose ROM version
 * is a tool's the byte g_toolRomLanguage. */
u32 GetSystemLanguage(void)
{
    SystemConfig config;
    u32 language;
    ReadSystemConfig(&config);
    if (IsRomVersionRegionT() != 0) {
        language = g_toolRomLanguage;
    } else {
        u32 word;
        ReadSystemConfig(&config);
        word = config.word;
        if (((word >> SYSTEM_CONFIG_SELECTOR_SHIFT) & SYSTEM_CONFIG_SELECTOR_MASK) == 0) {
            language = (word >> SYSTEM_CONFIG_BIT4_SHIFT) & SYSTEM_CONFIG_BIT4_MASK;
        } else {
            language = (word >> SYSTEM_CONFIG_LANGUAGE_SHIFT) & SYSTEM_CONFIG_LANGUAGE_MASK;
        }
    }
    return language;
}

LINKER_REMNANT(func_eu_0020A870);

/* The days of each month of a common year. No code of PAL reads it (a stripped function's
 * [inference]). */
const u8 g_daysPerMonth[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
