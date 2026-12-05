// SPDX-License-Identifier: CC0-1.0
// PAL: the first argument of SetIopVolumeChannel is 16 (US 8).
void SetIopVolumeChannel8(f32 x)
{
    SetIopVolumeChannel(16, (s32)(x * 1024.0f));
}
