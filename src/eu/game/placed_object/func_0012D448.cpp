// SPDX-License-Identifier: CC0-1.0
// PAL compares the state as an unsigned byte.
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 on)
{
    if (on == (u8)self->padSelect) {
        return;
    }
    if (on != 0) {
        AcquirePadSelectFlag(g_currentWorld);
    } else {
        ReleasePadSelectFlag(g_currentWorld);
    }
    self->padSelect = (s8)on;
}
