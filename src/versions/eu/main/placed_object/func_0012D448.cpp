// SPDX-License-Identifier: CC0-1.0
// PAL reads the state byte unsigned (lbu).
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 v)
{
    if (v == (u8)self->state24) {
        return;
    }
    if (v != 0) {
        AcquirePadSelectFlag((World*)(*(void**)&g_currentWorld));
    } else {
        ReleasePadSelectFlag((World*)(*(void**)&g_currentWorld));
    }
    self->state24 = (s8)v;
}
