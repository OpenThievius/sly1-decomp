// SPDX-License-Identifier: CC0-1.0
// PAL adds a check after the switch: a card that answers but is not a PS2 card counts as no card.
// The poll job: asks the card for its info and sets the target state from the answer (no card,
// unformatted, or formatted, which never lowers a later state), then schedules the next poll.
s32 PollMemoryCard(MemoryCard* self)
{
    s32 result = FinishMemoryCardCall(GetCardInfo(self->port, self->slot, &self->cardType, &self->freeBlocks, &self->formatted), MEMORY_CARD_CALL_GET_INFO, 0);
    switch (result) {
    // No card (a card swapped in counts as none until the next poll)
    case MEMORY_CARD_CHANGED_FORMATTED:
    case MEMORY_CARD_NO_CARD:
        self->targetState = MEMORY_CARD_STATE_NO_CARD;
        result = MEMORY_CARD_NO_CARD;
        break;
    // An unformatted card
    case MEMORY_CARD_CHANGED_UNFORMATTED:
    case MEMORY_CARD_UNFORMATTED:
        self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
        result = MEMORY_CARD_UNFORMATTED;
        break;
    // The same card as before: formatted or not
    case MEMORY_CARD_OK:
        if (self->formatted != 0) {
            if (self->targetState < MEMORY_CARD_STATE_FORMATTED)
                self->targetState = MEMORY_CARD_STATE_FORMATTED;
        } else
            self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
        break;
    }
    // A card of another type (PS1 or PocketStation) is treated as no card
    if ((result == MEMORY_CARD_OK || result == MEMORY_CARD_UNFORMATTED) && self->cardType != CARD_TYPE_PS2) {
        self->targetState = MEMORY_CARD_STATE_NO_CARD;
        result = MEMORY_CARD_NO_CARD;
    }
    self->nextPollTime = g_gameClock.elapsed + MEMORY_CARD_POLL_INTERVAL;
    return result;
}
