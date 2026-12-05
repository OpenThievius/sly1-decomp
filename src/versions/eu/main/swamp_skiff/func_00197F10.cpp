// SPDX-License-Identifier: CC0-1.0
// PAL: the two slots written in g_minigameCountCaption on code 0x3F3 are at 0x574 and 0x578 (not 0x264 and 0x268).
// Handles notifications after the base handler: 0xB clears the notice value, 0xA sets it, and 0x14
// from the stage walker reacts to its key. At SWAMP_SKIFF_STAGE_PLAYING the game starts (caption
// targets, the world's active follower and the timer with its limit, calling
// EndSwampSkiffOnTimeout); its end (won or timed out) stops the timer, hides the captions and the
// timer and releases the active follower.
void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, void* rec)
{
    s32 code;
    HandleSwitchedColliderNotification(self, kind, rec);
    switch (kind) {
    case 0xB:
        self->noticeValue = 0;
        return;
    case 0xA:
        self->noticeValue = *(s32*)rec;
        return;
    case 0x14:
        if (rec != self->stageWalker) {
            return;
        }
        GetStateWalkerCurrentKey((StateWalker*)rec, &code);
        if (code == SWAMP_SKIFF_STAGE_PLAYING) {
            u8* tbl;
            *(void**)g_swampSkiffFuelCaptionTarget = (u8*)self + 0x67C;
            tbl = (u8*)&g_minigameCountCaption;
            *(void**)(tbl + 0x574) = (u8*)self + 0x680;
            *(void**)(tbl + 0x578) = (u8*)self + 0x684;
            SetWorldActiveFollower(self->world, self);
            StartTimer(&g_timerElement, self->timeLimit);
            SetTimerLimit(&g_timerElement, 0.0f, (TimerElementFn)EndSwampSkiffOnTimeout);
            StartTimerCounting(&g_timerElement);
        } else {
            if (code < SWAMP_SKIFF_STAGE_PLAYING) {
                return;
            }
            if (code < SWAMP_SKIFF_STAGE_TIMED_OUT + 1) {
                StopTimer(&g_timerElement);
                g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
                g_swampSkiffFuelCaption.vt->hide(&g_swampSkiffFuelCaption);
                g_timerElement.vt->hide(&g_timerElement);
                SetWorldActiveFollower(self->world, 0);
            }
        }
        return;
    }
}
