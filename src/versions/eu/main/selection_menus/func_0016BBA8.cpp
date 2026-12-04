// SPDX-License-Identifier: CC0-1.0
// PAL definition: same code as US, PAL data addresses.
struct Ctx_eu_16BBA8 { u8 pad0[0x570]; s32 f570; };
void HandleMovieSelectorInput(Ctx_eu_16BBA8* ctx, PadRecord* o)
{
    s32 s1;
    s32 r2;

    if ((o->flags & 0x9B0) != 0 || (o->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
        ClearPadPressedBits(o, 0x9B0);
        PopStackElement(&g_elementStack);
        return;
    }
    if ((o->flags & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(o, PAD_BUTTON_CROSS);
        if (IsMovieUnlocked(ctx->f570) != 0) {
            QueueMovieByIndex(ctx->f570);
            return;
        }
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    s1 = GetPadHorizontalStep(o);
    r2 = GetPadVerticalStep(o);
    if (s1 == 0 && r2 == 0) {
        return;
    }
    o->nextStepTimeX = g_gameClock.elapsed + o->stepDelayX;
    o->nextStepTimeY = g_gameClock.elapsed + o->stepDelayY;

    {
        s32 n = ctx->f570;
        s32 q = n / 4;
        s32 r = n % 4;
        if (s1 < 0 && r == 0)
            r2 = -1;
        if (s1 > 0 && r == 3)
            r2 = 1;
        s32 dy = r2 + 4;
        s32 dx = s1 + 4;
        q = (q + dy) % 4;
        r = (r + dx) % 4;
        ctx->f570 = q * 4 + r;
    }
    StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}
