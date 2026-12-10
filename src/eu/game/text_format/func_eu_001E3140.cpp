// SPDX-License-Identifier: CC0-1.0
// Copies the bytes of src into dst as halfwords up to its NUL, writes a 0 halfword after them and returns dst.
u16* CopyStringToWide(u16* dst, u8* src)
{
    u16* out = dst;
    if (*src != 0) {
        do {
            *out = *src;
            out++;
            src++;
        } while (*src != 0);
    }
    *out = 0;
    return dst;
}
