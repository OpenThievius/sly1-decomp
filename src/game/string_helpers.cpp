// SPDX-License-Identifier: CC0-1.0
// The string functions: length, copy, append, search and case, and PAL's for 16-bit characters.
#include "common.h"
#include "glyph_char.h"
#include "functions/heap.h"
#include "functions/char_class_table.h"
#include "functions/string_helpers.h"
#include "char_class.h"

// Returns a character in upper case.
static inline s32 ToUpperChar(s32 ch) { return (g_charClassTable + 1)[ch] & CHAR_CLASS_LOWER ? ch - CHAR_CASE_OFFSET : ch; }

extern "C" s32 GetStringLength(const char* s)
{
    s32 length = 0;
    while (*(const GlyphChar*)s) {
        s++;
        length++;
    }
    return length;
}

void* CopyString(void* dst, const char* src)
{
    s32 length = GetStringLength(src);
    CopyMemory(dst, src, length + 1);
    return dst;
}

void* AppendString(char* dst, const char* src)
{
    s32 dstLength = GetStringLength(dst);
    s32 srcLength = GetStringLength(src);
    CopyMemory(dst + dstLength, src, srcLength + 1);
    return dst;
}

// Returns where a character first is in a string, or null.
char* FindCharInString(const char* s, s32 ch)
{
    while (*(const GlyphChar*)s != 0) {
        if (*(const GlyphChar*)s == ch) {
            return (char*)s;
        }
        s++;
    }
    return NULL;
}

#ifdef VERSION_EU
// The string functions for 16-bit characters.

u32 GetWideStringLength(const u16* s)
{
    s32 length = 0;
    while (*s != 0) {
        s++;
        length++;
    }
    return length;
}

void* CopyWideString(void* dst, const u16* src)
{
    CopyMemory(dst, src, (GetWideStringLength(src) + 1) * sizeof(u16));
    return dst;
}

u16* AppendWideString(u16* dst, const u16* src)
{
    s32 dstLength = GetWideStringLength(dst);
    s32 srcLength = GetWideStringLength(src);
    CopyMemory(dst + dstLength, src, (srcLength + 1) * sizeof(u16));
    return dst;
}

// Returns the difference between the first characters that differ in two strings; 0 for equal ones.
s32 CompareWideStrings(const u16* a, const u16* b)
{
    while (*a != 0 || *b != 0) {
        s32 difference = *a - *b;
        if (difference != 0) {
            return difference;
        }
        a++;
        b++;
    }
    return 0;
}

u16* CopyStringToWide(u16* dst, const char* src)
{
    const u8* in = (const u8*)src;
    u16* out = dst;
    while (*in != 0) {
        *out++ = *in++;
    }
    *out = 0;
    return dst;
}

u16* AppendStringToWide(u16* dst, const char* src)
{
    const u8* in = (const u8*)src;
    u16* out = dst + GetWideStringLength(dst);
    while (*in != 0) {
        *out++ = *in++;
    }
    *out = 0;
    return dst;
}

// The full-width space.
#define WIDE_IDEOGRAPHIC_SPACE 0x3000

// Returns whether a character is white space or the full-width space.
s32 IsWideCharSpace(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return (g_charClassTable + 1)[c] & CHAR_CLASS_SPACE;
    }
    return c == WIDE_IDEOGRAPHIC_SPACE;
}

// Returns whether a character is a digit, plain or full-width (0xFF10 to 0xFF19).
u32 IsWideCharDigit(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return (g_charClassTable + 1)[c] & CHAR_CLASS_DIGIT;
    }
    return (u16)(c - 0xFF10) < 10;
}

void UppercaseByteString(char* text)
{
    u8* s = (u8*)text;
    while (*s != 0) {
        *s = ToUpperChar(*s);
        s++;
    }
}
#else
void UppercaseString(char* text)
{
    while (*text != 0) {
        *text = ToUpperChar(*text);
        text++;
    }
}
#endif
