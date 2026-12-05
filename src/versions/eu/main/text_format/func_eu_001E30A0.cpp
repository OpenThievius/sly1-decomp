// SPDX-License-Identifier: CC0-1.0
// Only in PAL: appends the second zero-terminated u16 string to the first (strcat) and returns the
// first.
s32 GetWideStringLength(u16* p);
u16* AppendWideString(u16* dst, u16* src)
{
    s32 n = GetWideStringLength(dst);
    s32 m = GetWideStringLength(src);
    CopyMemory(dst + n, src, (m + 1) * 2);
    return dst;
}
