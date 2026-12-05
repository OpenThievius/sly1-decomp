// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: US's DrawBinocucomRewardOverlays with the screen's state and arrows at 0x570 and 0x5BC
// (US 0x260 and 0x330), on PAL's screen (the arrows around the point 391.6 down its middle).
void DrawBinocucomPointLabels(PalBinocucomScreen* self, PacketWriter* gs);

void DrawBinocucomRewardOverlays(PalBinocucomScreen* self, PacketWriter* gs)
{
    if (self->state == BINOCUCOM_STATE_LOOK)
    {
        if ((u32)GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING)
        {
            DrawBinocucomPointLabels(self, gs);
        }
        u32 mask;
        GetEpisodeBlueprintsReward(&mask);
        if ((u32)GetUsableVaultRewards() & mask)
        {
            u8 paleOlive[4];
            u8 darkOlive[4];
            u8 grey[4];
            u8 color[4];
            // Each arrow's colour runs from grey (glow 0) to a pulse between pale and dark olive
            // (glow 1), channel by channel, its alpha halved (0xFF to 0x80, opaque).
            *(u32*)paleOlive = 0xFF408080;
            *(u32*)darkOlive = 0xFF406060;
            *(u32*)grey = 0xFF404040;
            f32 pulse = Cosine(g_gameClock.time * g_binocucomArrowPulseRate[0]) * 0.5f + 0.5f;
            for (u32 i = 0; i < 4; i++)
            {
                f32 glow = ApproachValueWithRamp(self->arrowGlow[i], self->arrowWanted[i] ? 1.0f : 0.0f, g_gameClock.dt, (RampProfile*)&g_binocucomArrowPulseRate[2], 0);
                self->arrowGlow[i] = glow;
                for (s32 channel = 0; channel < 4; channel++)
                {
                    color[channel] = (s32)((1.0f - glow) * (f32)grey[channel] + glow * pulse * (f32)darkOlive[channel] + glow * (1.0f - pulse) * (f32)paleOlive[channel]);
                }
                color[3] = (color[3] + 1) >> 1;
                // The arrow, a quadrilateral fan of its four corners, around the point 391.6 down
                // the screen's middle.
                BeginGifTag(gs, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
                AddGifRgbaEntry(gs, *(u32*)color);
                for (s32 corner = 0; corner < 4; corner++)
                {
                    s32 gsX = PalScreenToGs::X(g_binocucomArrowCornersX[i][corner] + SCREEN_CENTER_X);
                    s32 gsY = PalScreenToGs::Y(g_binocucomArrowCornersY[i][corner] + 391.6101685f);
                    AddGifXyzfEntry(gs, gsX, gsY, 0, 0);
                }
            }
        }
    }
}
