// SPDX-License-Identifier: CC0-1.0
// PAL: the field is at 0x554 (US 0x244).
struct Obj_1AA8A0_eu { u8 pad[1364]; f32 value; };

f32 GetScreenElementHoldTime(Obj_1AA8A0_eu* self)
{
    return self->value;
}
