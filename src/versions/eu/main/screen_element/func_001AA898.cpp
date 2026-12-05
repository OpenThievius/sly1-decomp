// SPDX-License-Identifier: CC0-1.0
// PAL: the field is at 0x550 (US 0x240).
struct Obj_1AA898_eu { u8 pad[1360]; f32 value; };

f32 GetScreenElementSlideInTime(Obj_1AA898_eu* self)
{
    return self->value;
}
