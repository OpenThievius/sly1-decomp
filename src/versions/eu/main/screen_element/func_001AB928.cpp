// SPDX-License-Identifier: CC0-1.0
// PAL: f288 and f28c sit 784 (0x310) bytes further on than in US.
struct Obj_1AB928_eu { u8 pad[0x288 + 0x310]; f32 f288; TimerElementFn f28c; };

void SetTimerLimit(Obj_1AB928_eu* self, f32 f, TimerElementFn v)
{
    self->f288 = f;
    self->f28c = v;
}
