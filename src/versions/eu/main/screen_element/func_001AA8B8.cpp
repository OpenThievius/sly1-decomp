// SPDX-License-Identifier: CC0-1.0
// PAL: the field is at 0x554 (US 0x244).
struct Obj_1AA8B8_eu { u8 pad[1364]; f32 value; };

void SetScreenElementHoldTime(Obj_1AA8B8_eu* self, f32 v)
{
    self->value = v;
}
