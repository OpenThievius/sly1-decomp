// SPDX-License-Identifier: CC0-1.0
// PAL: field_26C sits 784 (0x310) bytes further on than in US.
struct PalTimerRate { u8 pad[0x26C + 0x310]; f32 field_26C; };

void SetTimerRate(PalTimerRate* self, f32 value)
{
    self->field_26C = value;
}
