// SPDX-License-Identifier: CC0-1.0
// PAL: the first argument of SetIopVolumeChannel is 16 (US 8).
void SetIopVolumeChannel8(f32 volume)
{
    SetIopVolumeChannel(16, (s32)(volume * VOICE_VOLUME_SCALE));
}
