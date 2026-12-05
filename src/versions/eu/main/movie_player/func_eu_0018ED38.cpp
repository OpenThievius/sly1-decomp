// SPDX-License-Identifier: CC0-1.0
// PAL only: copies the stream's kind and parameters from its header into the sink, opens the
// IOP's ring with the arguments of that kind (OpenIopRing, PAL; kind 16 has a block per column)
// and on success resets the sink.
s32 OpenIopRing(s32 word0, s32 word1, s32 word2, s32 word3, s32 word4, s32 word5);

s32 InitIopRingSinkByKind(IopRingSink* self, PalMovieStreamHeader* header)
{
    s32 kind = header->kind;
    self->kind = kind;
    self->kindParam = header->kindParam;
    s32 columns = header->columns;
    self->columns = columns;
    self->stride = header->stride;
    if (kind == 16) {
        self->capacity = columns << 12;
        self->iopBase = OpenIopRing(0x400, 0x1000, 0x400, 0, 2, 3);
    } else {
        self->capacity = 0x6000;
        self->iopBase = OpenIopRing(0x6000, 0, 0x400, 0, 2, 2);
    }
    if (self->iopBase >= 0) {
        ResetIopRingSink(self);
        return 1;
    }
    return 0;
}
