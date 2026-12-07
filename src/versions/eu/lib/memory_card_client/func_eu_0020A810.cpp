// SPDX-License-Identifier: CC0-1.0
// Only in PAL: the console's language from the system configuration word, or for a console whose ROM version is a tool's the byte g_toolRomLanguage.
extern u8 g_toolRomLanguage;
s32 IsRomVersionRegionT(void);

// What ReadSystemConfig fills: four words, the first holds the fields read here.
struct SystemConfig_eu {
    u32 word;
    u32 rest[3];
};
void ReadSystemConfig(SystemConfig_eu* out);

// The fields of the configuration word this reads, named by position and by use: when the 3-bit
// field at bit 13 is zero the language is the single bit at bit 4, otherwise the 5-bit field at
// bit 16 (SelectLanguageFromSystem maps the value to the game's language).
#define SYSTEM_CONFIG_BIT4_SHIFT 4
#define SYSTEM_CONFIG_BIT4_MASK 1
#define SYSTEM_CONFIG_SELECTOR_SHIFT 13
#define SYSTEM_CONFIG_SELECTOR_MASK 7
#define SYSTEM_CONFIG_LANGUAGE_SHIFT 16
#define SYSTEM_CONFIG_LANGUAGE_MASK 0x1F

u32 GetSystemLanguage(void)
{
    SystemConfig_eu config;
    u32 language;
    ReadSystemConfig(&config);
    if (IsRomVersionRegionT() != 0) {
        language = g_toolRomLanguage;
    } else {
        ReadSystemConfig(&config);
        u32 word = config.word;
        if (((word >> SYSTEM_CONFIG_SELECTOR_SHIFT) & SYSTEM_CONFIG_SELECTOR_MASK) == 0) {
            language = (word >> SYSTEM_CONFIG_BIT4_SHIFT) & SYSTEM_CONFIG_BIT4_MASK;
        } else {
            language = (word >> SYSTEM_CONFIG_LANGUAGE_SHIFT) & SYSTEM_CONFIG_LANGUAGE_MASK;
        }
    }
    return language;
}
