// SPDX-License-Identifier: CC0-1.0
// PAL: the field is at 0x558 (US 0x248).
struct Obj_1AA8A8_eu { u8 pad[1368]; f32 value; };

f32 GetScreenElementSlideOutTime(Obj_1AA8A8_eu* self)
{
    return self->value;
}
