// SPDX-License-Identifier: CC0-1.0
// Only in PAL: copies the 16-bit zero-terminated string src to dst (its length and the terminator,
// two bytes each, by CopyMemory) and returns dst.
s32 GetWideStringLength(s32 src);
void CopyMemory(void* dst, s32 src, s32 count);

void* CopyWideString(void* dst, s32 src)
{
    s32 length = GetWideStringLength(src);

    CopyMemory(dst, src, (length + 1) << 1);
    return dst;
}
