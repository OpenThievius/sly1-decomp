// SPDX-License-Identifier: CC0-1.0
// PAL: GaugeBar fields f260 to f27C are at 0x570 to 0x58C (US 0x260 to 0x27C).
struct Bar_17B8C0_eu { u8 pad0[0x570]; s32 f570; s32 f574; s32 f578; s32 f57C; s32 f580; f32 f584; f32 f588; f32 f58C; };

void SetClockwerkHeadState(ClockwerkHead* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    switch (state) {
    case CLOCKWERK_HEAD_STATE_FIGHT:
        {
            Bar_17B8C0_eu* bar = (Bar_17B8C0_eu*)&g_gaugeBarElement;
            bar->f57C = bar->f570 = 4;
            bar->f580 = bar->f574 = 4;
            bar->f578 = 0x10;
            bar->f588 = 1.0f;
            bar->f584 = 0.0f;
            bar->f58C = -1.0f;
        }
        SetWorldActiveFollower(self->world, self);
        break;
    case CLOCKWERK_HEAD_STATE_DEFEATED:
        MarkBossBeaten(5);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    self->state = state;
    self->startTime = g_gameClock.time;
}
