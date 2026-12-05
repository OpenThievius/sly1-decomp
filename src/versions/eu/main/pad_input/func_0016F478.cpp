// SPDX-License-Identifier: CC0-1.0
// PAL: the scrambled word is its own copy (D_eu_0024AFF8), and the message is set on the button
// hint as 8-bit text (SetScreenElementByteText) where US calls the element's setText.
extern const char D_eu_0024AFF8[];
void SetScreenElementByteText(void* self, const char* s);

// As US: the code ending in Square, Square, Square shows "The password is: chetkido" in A
// Perilous Ascent (PASSWORD_LEVEL) once the story is done and every vault opened, with 99 coins
// and no lives left.
void ShowPasswordMessage(void)
{
    char text[0x40];
    u8 password[0x10];

    if ((g_saveData->episodeIndex << 8 | g_saveData->levelIndex) == PASSWORD_LEVEL) {
        if ((ComputeCompletedGoals() & PASSWORD_GOALS) == PASSWORD_GOALS) {
            if (g_saveData->coins == PASSWORD_COINS && g_saveData->lives == PASSWORD_LIVES) {
                u8* letter = password;
                CopyString((char*)letter, D_eu_0024AFF8);
                while (*letter != 0) {
                    *letter ^= PASSWORD_SCRAMBLE;
                    letter++;
                }
                FormatToString(text, g_passwordMessageFormat, password);
                SetScreenElementByteText(&g_buttonHintElement, text);
                SetScreenElementHoldTime(&g_buttonHintElement, PASSWORD_MESSAGE_TIME);
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            }
        }
    }
}
