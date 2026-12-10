// SPDX-License-Identifier: CC0-1.0
// Compares two zero-terminated u16 strings, returning the difference at the first unequal unit, or 0.
s32 CompareWideStrings(u16* a, u16* b)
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
