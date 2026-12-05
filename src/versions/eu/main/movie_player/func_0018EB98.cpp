// SPDX-License-Identifier: CC0-1.0
// Per-frame movie audio step (UpdateMovieStream in movie_player.cpp). PAL: a column sink starts
// the IOP stream with its parameters, and the playing state refreshes the sink with a PAL-only
// call.
void UpdateIopRingSinkByKind(IopRingSink* self);

void UpdateMovieStream(MovieStream* self)
{
    switch (self->state) {
    case MOVIE_STREAM_FILLING:
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, &self->sink);
        if (self->sink.freeBytes != 0) {
            break;
        }
        if (self->sink.kind == IOP_RING_KIND_COLUMNS) {
            UpdateIopMovieStream(self->sink.iopBase, 0x1000, 0, self->sink.kindParam, self->sink.columns);
        } else {
            UpdateIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
        }
        self->state = MOVIE_STREAM_PLAYING;
        break;
    case MOVIE_STREAM_PLAYING: {
        IopRingSink* sink = &self->sink;
        UpdateIopRingSinkByKind(sink);
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, sink);
        break;
    }
    }
}
