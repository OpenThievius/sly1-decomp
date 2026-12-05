// SPDX-License-Identifier: CC0-1.0
// PAL: the field is at 0x558 (US 0x248).
struct Obj_1AA8C0_eu { u8 pad[1368]; f32 value; };

void SetScreenElementSlideOutTime(Obj_1AA8C0_eu* self, f32 v)
{
    self->value = v;
}
