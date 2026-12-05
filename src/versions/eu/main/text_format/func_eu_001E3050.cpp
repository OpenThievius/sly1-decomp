// SPDX-License-Identifier: CC0-1.0
// Only in PAL: copies the 16-bit zero-terminated string src to dst (its length and the terminator,
// two bytes each, by CopyMemory) and returns dst.
s32 GetWideStringLength(const u16* s);

void* CopyWideString(void* dst, const u16* src)
{
    CopyMemory(dst, (void*)src, (GetWideStringLength(src) + 1) * sizeof(u16));
    return dst;
}
