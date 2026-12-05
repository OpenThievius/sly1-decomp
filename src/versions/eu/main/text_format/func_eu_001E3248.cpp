// SPDX-License-Identifier: CC0-1.0
// Only in PAL: upper-cases a zero-terminated byte string in place: a character the class table
// flags as lower case (CHAR_CLASS_LOWER) loses CHAR_CASE_OFFSET.
extern u8 D_eu_0024FB49[];

void UppercaseByteString(u8* s)
{
    u8* p = s;
    while (*p != 0) {
        u8 c = *p;
        s32 upper = c - CHAR_CASE_OFFSET;
        if ((D_eu_0024FB49[c] & CHAR_CLASS_LOWER) == 0) {
            upper = c;
        }
        *p = upper;
        p++;
    }
}
