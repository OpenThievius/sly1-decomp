// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's own definition: draws the four fading corner marks; the box's state and blocks sit at
// 0x570 and 0x5BC (US 0x260 and 0x330).
void DrawTextPanelMarkers(PalCaptionBox* self, PacketWriter* gs);

void DrawTextPanelBlocks(PalCaptionBox* self, PacketWriter* gs)
{
    if (self->state == 1)
    {
        if ((u32)GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING)
        {
            DrawTextPanelMarkers(self, gs);
        }
        u32 mask;
        GetEpisodeBlueprintsReward(&mask);
        if ((u32)GetUsableVaultRewards() & mask)
        {
            u8 c0[4];
            u8 c1[4];
            u8 c2[4];
            u8 out[4];
            // Each block ramps toward full while something wanted lies off screen that way; its
            // colour runs from dark grey to a pulse between two olive tones, at half alpha.
            *(u32*)c0 = 0xFF408080;
            *(u32*)c1 = 0xFF406060;
            *(u32*)c2 = 0xFF404040;
            f32 t = Cosine(g_gameClock.time * g_panelBlockPulseRate[0]) * 0.5f + 0.5f;
            for (u32 i = 0; i < 4; i++)
            {
                f32 r = ApproachValueWithRamp(self->blockB[i], self->blockA[i] ? 1.0f : 0.0f, g_gameClock.dt, (RampProfile*)&g_panelBlockPulseRate[2], 0);
                self->blockB[i] = r;
                for (s32 j = 0; j < 4; j++)
                {
                    out[j] = (s32)((1.0f - r) * (f32)c2[j] + r * t * (f32)c1[j] + r * (1.0f - t) * (f32)c0[j]);
                }
                out[3] = (out[3] + 1) >> 1;
                BeginGifTag(gs, 0x4D, 5, 0x44441);
                AddGifRgbaEntry(gs, *(u32*)out);
                for (s32 k = 0; k < 4; k++)
                {
                    s32 xi = (s32)(((g_panelBlockCornersX[i][k] + 320.0f) + 1728.0f) * 16.0f);
                    s32 yi = (s32)(((g_panelBlockCornersY[i][k] + 391.6101685f) * 0.5462963f + 1920.0f) * 16.0f);
                    AddGifXyzfEntry(gs, xi, yi, 0, 0);
                }
            }
        }
    }
}
