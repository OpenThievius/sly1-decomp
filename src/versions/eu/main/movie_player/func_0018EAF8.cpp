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

extern s32 D_eu_00263710;
s32 InitIopRingSinkByKind(IopRingSink* self, PalMovieStreamHeader* header);

s32 FeedMovieStream(MovieStream* self, s32 left, u8* right)
{
    s32 n;
    s32 b;

    if (self->state == 0) {
        return 0;
    }
    // Keep only the blocks of one stream: the first block seen of stream 0 or of the language
    // being played (D_eu_00263710 + 1) chooses it.
    b = right[3];
    if (self->streamId == -1) {
        if (b == 0 || b == D_eu_00263710 + 1) {
            self->streamId = b;
        }
    }
    if (self->streamId != b) {
        return 1;
    }
    // The header first, then the sink is opened from it; the rest goes to the data ring.
    left -= 4;
    right += 4;
    if (self->state == 1) {
        n = FillRingBufferFromMemory(&self->headerRing, left, right);
        left -= n;
        right += n;
        if (self->headerRing.space > 0) {
            return 1;
        }
        if (InitIopRingSinkByKind(&self->sink, (PalMovieStreamHeader*)self->header) != 0) {
            self->state = 2;
        } else {
            self->state = 0;
        }
    }
    if (self->dataRing.space >= left) {
        FillRingBufferFromMemory(&self->dataRing, left, right);
        return 1;
    }
    return 0;
}
