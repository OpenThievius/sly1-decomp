// SPDX-License-Identifier: CC0-1.0
// Only in PAL: stores a float argument at 0x51C of its object.
struct Obj_eu_1AB550 {
    u8 pad0[0x51C];
    f32 f51C;
};

void SetScreenElementScale(Obj_eu_1AB550* self, f32 v)
{
    self->f51C = v;
}
