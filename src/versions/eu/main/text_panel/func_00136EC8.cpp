// SPDX-License-Identifier: CC0-1.0
// PAL: fields at 0x590/0x594 and y offset 168.305f
struct PalTextPanelCenter { u8 pad[0x590]; f32 x; f32 y; };
void GetTextPanelCenter(PalTextPanelCenter* self, f32* x, f32* y)
{
    *x = self->x + 320.0f;
    *y = self->y + 168.30508422851562f;
}
