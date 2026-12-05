// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawTitleElement: a textured sprite of the icon's first texture, with the size of the
// element, when it has one; otherwise plain text. The screen is PAL's 512 lines high.
extern u8 D_eu_00263590[];
void DrawScreenElementText(PalScreenElement* self);

void DrawTitleElement(PalTitleElement* self)
{
    Quad4 color;
    if (self->icon != 0) {
        TextureTable* textures = ((AnimRecord*)self->icon)->elems;
        ImageRecord* image = (ImageRecord*)*textures->p0c;
        u64 tex0 = GetTextureRegisterBits(textures, 0, 0);
        PacketWriter* gs = (PacketWriter*)D_eu_00263590;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_UV, 10,
                    GIF_REGS10(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD,
                               GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2));
        AddGifRegisterWrite(gs, GS_TEST_1, TITLE_LOGO_TEST);
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRegisterWrite(gs, GS_TEX0_1, tex0);
        AddGifRegisterWrite(gs, GS_TEX1_1, GS_TEX1_LINEAR);
        AddGifRegisterWrite(gs, GS_CLAMP_1, GS_CLAMP_BOTH);
        color.w[0] = (s32)0x80808080;      // untinted, opaque
        AddGifRgbaEntry(gs, color.w[0]);
        AddGifUvEntry(gs, 0, image->height << 4);
        AddGifXyzfEntry(gs, PalScreenToGs::X(self->x), PalScreenToGs::Y(self->y), 0, 0);
        AddGifUvEntry(gs, image->width << 4, 0);
        AddGifXyzfEntry(gs, PalScreenToGs::X(self->x + self->w), PalScreenToGs::Y(self->y + self->h), 0, 0);
    } else {
        DrawScreenElementText(self);
    }
}
