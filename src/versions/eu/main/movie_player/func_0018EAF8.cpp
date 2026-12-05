// SPDX-License-Identifier: CC0-1.0
// Takes one block of movie audio data (FeedMovieStream in movie_player.cpp). PAL checks the
// block's stream id first and, when the header is in, sets the sink up from it with a PAL-only
// call.

// PAL's movie stream header, as InitIopRingSinkByKind reads it: the sink's kind and parameters
// (include/movie_player.h, IopRingSink).
struct PalMovieStreamHeader {
    u8 pad00[8];
    s32 kind;               // 0x08
    s32 kindParam;          // 0x0C
    s32 columns;            // 0x10
    s32 stride;             // 0x14
};

extern s32 D_eu_00263710;   // the language being played (0 first)
s32 InitIopRingSinkByKind(IopRingSink* self, PalMovieStreamHeader* header);

s32 FeedMovieStream(MovieStream* self, s32 size, u8* data)
{
    s32 taken;
    s32 blockStream;

    if (self->state == MOVIE_STREAM_CLOSED) {
        return 0;
    }
    // Keep only the blocks of one stream: the first block seen of stream 0 or of the language
    // being played (D_eu_00263710 + 1) chooses it; the others are taken and dropped.
    blockStream = data[3];
    if (self->streamId == MOVIE_STREAM_ID_UNKNOWN) {
        if (blockStream == 0 || blockStream == D_eu_00263710 + 1) {
            self->streamId = blockStream;
        }
    }
    if (self->streamId != blockStream) {
        return 1;
    }
    // The header first, then the sink is opened from it; the rest goes to the data ring.
    size -= 4;
    data += 4;
    if (self->state == MOVIE_STREAM_HEADER) {
        taken = FillRingBufferFromMemory(&self->headerRing, size, data);
        size -= taken;
        data += taken;
        if (self->headerRing.space > 0) {
            return 1;
        }
        if (InitIopRingSinkByKind(&self->sink, (PalMovieStreamHeader*)self->header) != 0) {
            self->state = MOVIE_STREAM_FILLING;
        } else {
            self->state = MOVIE_STREAM_CLOSED;
        }
    }
    if (self->dataRing.space >= size) {
        FillRingBufferFromMemory(&self->dataRing, size, data);
        return 1;
    }
    return 0;
}
