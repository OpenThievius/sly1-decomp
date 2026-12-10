// SPDX-License-Identifier: CC0-1.0
// Only in PAL: appends a byte string to a 16-bit string (each byte widened), returns the destination.
s32 GetWideStringLength(const u16* s);

u16* AppendStringToWide(u16* dst, const u8* src)
{
    u16* out = dst + GetWideStringLength(dst);
    if (*src != 0) {
        do {
            *out++ = *src++;
        } while (*src != 0);
    }
    *out = 0;
    return dst;
}
