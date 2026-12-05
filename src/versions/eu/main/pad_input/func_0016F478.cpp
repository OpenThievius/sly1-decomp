// SPDX-License-Identifier: CC0-1.0
// PAL: the decoded string is formatted with a PAL-only function and handed to func_eu_001AB238, then the object's size is set and its virtual at 0x38 called.
extern u8 D_eu_0024AFF8[];
void SetScreenElementByteText(void* self, const char* s);

// As US: the code ending in Square, Square, Square shows "The password is: chetkido" in A
// Perilous Ascent (PASSWORD_LEVEL) once the story is done and every vault opened, with 99 coins
// and no lives left. PAL keeps the scrambled word at D_eu_0024AFF8 and sets the text as bytes.
void ShowPasswordMessage(void)
{
    char text[0x40];
    u8 password[0x10];

    if ((g_saveData->episodeIndex << 8 | g_saveData->levelIndex) == PASSWORD_LEVEL) {
        if ((ComputeCompletedGoals() & PASSWORD_GOALS) == PASSWORD_GOALS) {
            if (g_saveData->coins == PASSWORD_COINS && g_saveData->lives == PASSWORD_LIVES) {
                u8* letter = password;
                CopyString((char*)letter, (const char*)D_eu_0024AFF8);
                while (*letter != 0) {
                    *letter ^= PASSWORD_SCRAMBLE;
                    letter++;
                }
                FormatToString(text, (const char*)g_passwordMessageFormat, password);
                SetScreenElementByteText(&g_buttonHintElement, text);
                SetScreenElementHoldTime(&g_buttonHintElement, PASSWORD_MESSAGE_TIME);
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            }
        }
    }
}
