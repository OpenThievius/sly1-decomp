// SPDX-License-Identifier: CC0-1.0
// The conversion of ASCII text to Shift-JIS, which the title of a save on the memory card is written in.
#include "common.h"
#include "functions/shift_jis.h"
#include "functions/string_helpers.h"

// A Shift-JIS code and the ASCII character it stands for.
struct ShiftJisCharacter {
    u16 code;
    u16 ascii;
};

// The punctuation, in ASCII order, and the first digit, capital and small letter.
ShiftJisCharacter g_shiftJisPunctuation[] = {
    { 0x8140, ' ' }, { 0x8149, '!' }, { 0x8168, '"' }, { 0x8194, '#' },
    { 0x8190, '$' }, { 0x8193, '%' }, { 0x8195, '&' }, { 0x8166, '\'' },
    { 0x8169, '(' }, { 0x816A, ')' }, { 0x8196, '*' }, { 0x817B, '+' },
    { 0x8143, ',' }, { 0x817C, '-' }, { 0x8144, '.' }, { 0x815E, '/' },
    { 0x8146, ':' }, { 0x8147, ';' }, { 0x8171, '<' }, { 0x8181, '=' },
    { 0x8172, '>' }, { 0x8148, '?' }, { 0x8197, '@' }, { 0x816D, '[' },
    { 0x818F, '\\' }, { 0x816E, ']' }, { 0x814F, '^' }, { 0x8151, '_' },
    { 0x8165, '`' }, { 0x816F, '{' }, { 0x8162, '|' }, { 0x8170, '}' },
    { 0x8150, '~' }, { 0, 0 }
};
ShiftJisCharacter g_shiftJisRanges[] = {
    { 0x824F, '0' }, { 0x8260, 'A' }, { 0x8281, 'a' }, { 0, 0 }
};

extern const char g_unusedKanjiTag[] = ".Kanji.";

// Returns the Shift-JIS code of a printable ASCII character, or 0 for any other.
u16 MapAsciiToShiftJis(u8 ch)
{
    // For punctuation, 1 + the digits and letters that come before its run in ASCII (so
    // ch - ' ' - (punctuationSkip - 1) is its index in g_shiftJisPunctuation); 0 for a range.
    s32 punctuationSkip = 0;
    s32 rangeIndex;
    if (ch >= ' ' && ch < '0') {
        punctuationSkip = 1;
    } else if (ch >= '0' && ch <= '9') {
        rangeIndex = 0;
    } else if (ch >= ':' && ch < 'A') {
        punctuationSkip = 1 + 10;
    } else if (ch >= 'A' && ch <= 'Z') {
        rangeIndex = 1;
    } else if (ch >= '[' && ch < 'a') {
        punctuationSkip = 1 + 10 + 26;
    } else if (ch >= 'a' && ch <= 'z') {
        rangeIndex = 2;
    } else if (ch >= '{' && ch <= '~') {
        punctuationSkip = 1 + 10 + 26 + 26;
    } else {
        return 0;
    }
    // Punctuation from the table, digits and letters from their range's first code.
    u16 code;
    if (punctuationSkip != 0) {
        ShiftJisCharacter* entry = &g_shiftJisPunctuation[ch - (punctuationSkip + ' ' - 1)];
        code = entry->code;
    } else {
        code = g_shiftJisRanges[rangeIndex].code + ch - g_shiftJisRanges[rangeIndex].ascii;
    }
    return code;
}

// Converts a string to Shift-JIS, each code's high byte first, with a 0 at the end.
void ConvertStringToShiftJis(const char* src, u16* dst)
{
    s32 length = GetStringLength(src);
    s32 i;
    for (i = 0; i < length; i++) {
        u32 code = MapAsciiToShiftJis(src[i]);
        u32 lo = (code & 0xFF) << 8;
        u32 hi = (code >> 8) & 0xFF;
        dst[i] = hi | lo;
    }
    dst[i] = 0;
}
