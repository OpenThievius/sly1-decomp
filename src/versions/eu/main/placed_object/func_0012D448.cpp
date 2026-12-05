// SPDX-License-Identifier: CC0-1.0
// PAL reads the state byte unsigned (lbu).
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 on)
{
    if (on == (u8)self->padSelect) {
        return;
    }
    if (on != 0) {
        AcquirePadSelectFlag((World*)(*(void**)&g_currentWorld));
    } else {
        ReleasePadSelectFlag((World*)(*(void**)&g_currentWorld));
    }
    self->padSelect = (s8)on;
}
