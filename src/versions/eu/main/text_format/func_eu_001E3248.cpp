// SPDX-License-Identifier: CC0-1.0
// Only in PAL: upper-cases a zero-terminated byte string in place: a character the class table
// flags as lower case (2) loses 0x20.
extern u8 D_eu_0024FB49[];

void UppercaseByteString(u8* s)
{
    u8* p = s;
    while (*p != 0) {
        u8 c = *p;
        s32 v = c - 0x20;
        if ((D_eu_0024FB49[c] & 2) == 0) {
            v = c;
        }
        *p = v;
        p++;
    }
}
