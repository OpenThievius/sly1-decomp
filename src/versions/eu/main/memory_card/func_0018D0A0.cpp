// SPDX-License-Identifier: CC0-1.0
// PAL adds a check after the switch: for 0 or 12, a state other than 2 forces 11 and f14 = 1.
s32 PollMemoryCard(MemoryCard* self)
{
    s32 r = FinishMemoryCardCall(GetCardInfo(self->port, self->slot, &self->cardType, &self->freeBlocks, &self->formatted), 1, 0);
    switch (r) {
    case 9:
    case 11:
        self->targetState = 1;
        r = 11;
        break;
    case 10:
    case 12:
        self->targetState = 2;
        r = 12;
        break;
    case 0:
        if (self->formatted != 0) {
            if (self->targetState < 3)
                self->targetState = 3;
            else
                break;
        } else
            self->targetState = 2;
        break;
    }
    if ((r == 0 || r == 12) && self->cardType != 2) {
        self->targetState = 1;
        r = 11;
    }
    self->nextPollTime = g_gameClock.elapsed + 0.3f;
    return r;
}
