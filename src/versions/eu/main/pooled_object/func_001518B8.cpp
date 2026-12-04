// SPDX-License-Identifier: CC0-1.0
// PAL: D_0026E9F8.f260 and f26C are at 0x570 and 0x57C (US 0x260, 0x26C).
struct PalTimerCaption { u8 pad0[0x570]; s32 f570; u8 pad1[8]; s32 f57C; };

void ChooseStepSequenceState(StepSequence* self)
{
    PalTimerCaption* g = (PalTimerCaption*)&g_timerCaption;
    if (g->f570 >= 2 || g->f57C != 0)
        return;
    if (IsStreamVoiceLocked() != 0)
        return;
    if (g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT)
        return;
    if (self == g_activeStepSequence)
        return;
    s32 mode = 1;
    if (*(s32*)self->target304 != 0) {
        mode = (self->mode2D0 == 2) ? self->state2D4 : 5;
    } else {
        s32 n = self->extraTargetCount;
        if (n > 0) {
            for (s32 i = 0; i < n; i++) {
                if (*(s32*)self->extraTargets[i] != 0) {
                    mode = 5;
                    break;
                }
            }
        }
    }
    SetStepSequenceState(self, mode);
}

