// SPDX-License-Identifier: CC0-1.0
// Only in PAL: sets the vertical alignment of PAL's text layout, the word it adds at 0x1C
// (text_box_layout.h).
struct Layout_eu_1374E0 {
    u8 pad0[0x1C];
    s32 palVerticalAlign;   // 0x1C
};

void SetTextLayoutVerticalPlacement(Layout_eu_1374E0* self, s32 v)
{
    self->palVerticalAlign = v;
}
