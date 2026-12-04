// SPDX-License-Identifier: CC0-1.0
// PAL: pulls data from the reader into the decoder and reports 0 (wait), 1 (more) or 2 (done).
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    s32 count = self->reader->readyLength - self->reader->usedLength;
    while (count == 0) {
        if (self->reader->remaining == 0) return 2;
        PumpStreamReader(self->reader);
        count = self->reader->readyLength - self->reader->usedLength;
        if (count == 0 && !wait) return 0;
    }
    SyncDataCache(0);
    StreamReaderWindow* buffer = self->reader;
    s32 result = DemultiplexBuffer((MpegHandle*)&self->decoder, buffer->readyStart + buffer->usedLength, count);
    ConsumeStreamBytes(self->reader, result);
    if (result != 0) return 0;
    if (self->videoRing.space >= count) {
        if (self->stream.dataRing.space >= count) return 2;
    }
    return 1;
}
