// SPDX-License-Identifier: CC0-1.0
// PAL: also forgets the stream id.
void ResetMovieStream(MovieStream* self)
{
    if (self->state != 0) {
        ResetIopRing();
        self->state = 1;
        self->streamId = -1;
        ResetRingBuffer(&self->headerRing);
        ResetRingBuffer(&self->dataRing);
        ResetIopRingSink(&self->sink);
    }
}
