// SPDX-License-Identifier: CC0-1.0
// When the state at 0x560 is 3 and the flag at 0x570 is set, clears the flag; otherwise calls func_001AA958.
void HideScreenElement(u8* a0);
void HideElementOrDropCopiedText(u8* a0)
{
    if (*(s32*)(a0 + 0x560) == 3) {
        if (*(s32*)(a0 + 0x570) != 0) {
            *(s32*)(a0 + 0x570) = 0;
            return;
        }
    }
    HideScreenElement(a0);
}
