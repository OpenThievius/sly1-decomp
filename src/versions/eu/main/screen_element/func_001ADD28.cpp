// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawTitleElement: a textured sprite of the icon's first texture, with the size of the
// element, when it has one; otherwise plain text. The screen is PAL's 512 lines high.
extern u8 D_eu_00263590[];
void DrawScreenElementText(PalScreenElement* self);

void DrawTitleElement(PalTitleElement* self)
{
    Quad4 tmp;
    if (self->icon != 0) {
        TextureTable* sub = ((AnimRecord*)self->icon)->elems;
        ImageRecord* r = (ImageRecord*)*sub->p0c;
        u64 id = GetTextureRegisterBits(sub, 0, 0);
        PacketWriter* ctx = (PacketWriter*)D_eu_00263590;
        BeginGifTag(ctx, 0x156, 10, 0x43431EEEEEULL);
        AddGifRegisterWrite(ctx, 0x47, 0x33001);
        AddGifRegisterWrite(ctx, 0x42, 0x44);
        AddGifRegisterWrite(ctx, 6, id);
        AddGifRegisterWrite(ctx, 0x14, 0x60);
        AddGifRegisterWrite(ctx, 8, 5);
        tmp.w[0] = (s32)0x80808080;
        AddGifRgbaEntry(ctx, tmp.w[0]);
        AddGifUvEntry(ctx, 0, r->height << 4);
        AddGifXyzfEntry(ctx, PalScreenToGs::X(self->x), PalScreenToGs::Y(self->y), 0, 0);
        AddGifUvEntry(ctx, r->width << 4, 0);
        AddGifXyzfEntry(ctx, PalScreenToGs::X(self->x + self->w), PalScreenToGs::Y(self->y + self->h), 0, 0);
    } else {
        DrawScreenElementText(self);
    }
}
