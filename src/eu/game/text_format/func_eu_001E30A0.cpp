// SPDX-License-Identifier: CC0-1.0
// Only in PAL: appends the second zero-terminated u16 string to the first (strcat) and returns the
// first.
s32 GetWideStringLength(const u16* s);
u16* AppendWideString(u16* dst, u16* src)
{
    s32 dstLength = GetWideStringLength(dst);
    s32 srcLength = GetWideStringLength(src);
    CopyMemory(dst + dstLength, src, (srcLength + 1) * 2);
    return dst;
}
