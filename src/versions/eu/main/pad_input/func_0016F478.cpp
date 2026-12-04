// SPDX-License-Identifier: CC0-1.0
// PAL: the decoded string is formatted with a PAL-only function and handed to func_eu_001AB238, then the object's size is set and its virtual at 0x38 called.
extern u8 D_eu_0024AFF8[];
void SetScreenElementByteText(void* self, const char* s);

void ShowPasswordMessage(void)
{
    char text[0x40];
    u8 buf[0x10];

    if ((g_saveData->episodeIndex << 8 | g_saveData->levelIndex) == 0x400) {
        if ((ComputeCompletedGoals() & 6) == 6) {
            if (g_saveData->coins == 99 && g_saveData->lives == 0) {
                u8* p = buf;
                CopyString((char*)p, (const char*)D_eu_0024AFF8);
                while (*p != 0) {
                    *p ^= 0x23;
                    p++;
                }
                FormatToString(text, (const char*)g_passwordMessageFormat, buf);
                SetScreenElementByteText(&g_buttonHintElement, text);
                SetScreenElementHoldTime(&g_buttonHintElement, 10.0f);
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            }
        }
    }
}
