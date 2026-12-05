// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// PAL: the default and current colours sit at 0xAC and 0xA4 (US 0xA4, 0x9C); copied as whole
// words, the layout's colour may be unaligned.
void SetTextDefaultColor(PalTextReader* self, LayoutRgba* color)
{
    *(U32P*)&self->defaultColor = *(U32P*)color;
    *(U32P*)&self->color = *(U32P*)&self->defaultColor;
}
