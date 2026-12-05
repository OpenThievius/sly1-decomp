// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL runs at 50 fields a second (50.0f) and uses a 468.61017f sprite height.
void FadeScreenToBlack(f32 seconds)
{
    FadePacket packet;
    s32 i = 0;
    s32 steps;

    InitGifPacket(&packet);
    steps = (s32)(seconds * 50.0f);
    SignalDisplaySync();
    g_fieldOffsetMode = DISPLAY_FIELD_MODE_OFF;
    // Each step draws a black sprite over the screen, more opaque each time, and shows it
    if (steps > 0) {
        do {
            f32 fraction = ((f32)i + 1.0f) / (f32)steps;
            f32 scaled = fraction * 255.0f;
            s32 alpha = (s32)(fraction * scaled);
            i++;
            UsePacketBufferMemory(&packet, 0x40, &packet.value);
            BeginDmaTag(&packet);
            // The height is retail's constant: more than the screen, so the sprite covers it
            WriteColoredSpritePacket(0, 0, 0, alpha, 0.0f, 0.0f, SCREEN_WIDTH, PAL_SCREEN_HEIGHT, &packet);
            BeginGifTag(&packet, 0, 1, GIF_REG_AD);
            AddGifRegisterWrite(&packet, GS_FINISH, 0);
            EndGifPacket(&packet);
            AddDmaEndTag(&packet);
            DetachPacketBuffer(&packet, 0, 0);
            SendGsPacketAndWait(g_gifChannel, &packet.value);
            FlipDisplayFrame();
        } while (i < steps);
    }
}
