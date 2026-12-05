// SPDX-License-Identifier: CC0-1.0
// Per-frame movie audio step (UpdateMovieStream in movie_player.cpp). PAL: a kind 0x10 sink starts
// the IOP stream with its parameters, and state 3 refreshes the sink with a PAL-only call.
void UpdateIopRingSinkByKind(IopRingSink* self);

void UpdateMovieStream(MovieStream* self)
{
    switch (self->state) {
    case 2:
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, &self->sink);
        if (self->sink.freeBytes != 0) {
            break;
        }
        if (self->sink.kind == 0x10) {
            UpdateIopMovieStream(self->sink.iopBase, 0x1000, 0, self->sink.kindParam, self->sink.columns);
        } else {
            UpdateIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
        }
        self->state = 3;
        break;
    case 3: {
        IopRingSink* sink = &self->sink;
        UpdateIopRingSinkByKind(sink);
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, sink);
        break;
    }
    }
}
