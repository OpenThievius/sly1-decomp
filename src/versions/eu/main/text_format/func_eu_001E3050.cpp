// SPDX-License-Identifier: CC0-1.0
// Only in PAL: copies the 16-bit zero-terminated string n to self (its length and the terminator,
// two bytes each, by CopyMemory) and returns self.
s32 GetWideStringLength(s32 n);
void CopyMemory(void* self, s32 n, s32 count);

void* CopyWideString(void* self, s32 n)
{
    s32 r = GetWideStringLength(n);

    CopyMemory(self, n, (r + 1) << 1);
    return self;
}
