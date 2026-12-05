// SPDX-License-Identifier: CC0-1.0
// PAL: the two slots written in g_minigameCountCaption on code 0x3F3 are at 0x574 and 0x578 (not 0x264 and 0x268).
#define PAL_COUNT_CAPTION_TARGET 0x574  // US: MinigameCountCaption::target (0x264)
#define PAL_COUNT_CAPTION_LIMIT 0x578   // US: MinigameCountCaption::limit (0x268)

// Handles notifications after the base handler: a contact's end clears the notice value, its
// beginning sets it, and an edge of the stage walker reacts to its key. At
// SWAMP_SKIFF_STAGE_PLAYING the game starts (caption targets, the world's active follower and the
// timer with its limit, calling EndSwampSkiffOnTimeout); its end (won or timed out) stops the
// timer, hides the captions and the timer and releases the active follower.
void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, void* rec)
{
    s32 stageKey;
    HandleSwitchedColliderNotification(self, kind, rec);
    switch (kind) {
    case SWAMP_SKIFF_NOTICE_CONTACT_ENDED:
        self->noticeValue = 0;
        return;
    case SWAMP_SKIFF_NOTICE_CONTACT_BEGAN:
        self->noticeValue = *(s32*)rec;
        return;
    case SWAMP_SKIFF_NOTICE_WALKER_EDGE:
        if (rec != self->stageWalker) {
            return;
        }
        GetStateWalkerCurrentKey((StateWalker*)rec, &stageKey);
        if (stageKey == SWAMP_SKIFF_STAGE_PLAYING) {
            // The game starts: the captions count the fuel and the torches, the timer runs
            u8* countCaption;
            *(void**)g_swampSkiffFuelCaptionTarget = &self->fuelShots;
            countCaption = (u8*)&g_minigameCountCaption;
            *(void**)(countCaption + PAL_COUNT_CAPTION_TARGET) = &self->litTorchCount;
            *(void**)(countCaption + PAL_COUNT_CAPTION_LIMIT) = &self->torchCount;
            SetWorldActiveFollower(self->world, self);
            StartTimer(&g_timerElement, self->timeLimit);
            SetTimerLimit(&g_timerElement, 0.0f, (TimerElementFn)EndSwampSkiffOnTimeout);
            StartTimerCounting(&g_timerElement);
        } else {
            // Won or timed out: the game ends (a single else-if on the range, or on the two
            // keys, compiles differently)
            if (stageKey < SWAMP_SKIFF_STAGE_PLAYING) {
                return;
            }
            if (stageKey <= SWAMP_SKIFF_STAGE_TIMED_OUT) {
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
