// SPDX-License-Identifier: CC0-1.0
// Resets an open movie stream to read its header again (ResetMovieStream in movie_player.cpp).
// PAL: also forgets the stream id.
void ResetMovieStream(MovieStream* self)
{
    if (self->state != MOVIE_STREAM_CLOSED) {
        ResetIopRing();
        self->state = MOVIE_STREAM_HEADER;
        self->streamId = MOVIE_STREAM_ID_UNKNOWN;
        ResetRingBuffer(&self->headerRing);
        ResetRingBuffer(&self->dataRing);
        ResetIopRingSink(&self->sink);
    }
}
