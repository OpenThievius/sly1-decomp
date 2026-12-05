// SPDX-License-Identifier: CC0-1.0
// PAL's FeedMovieDecoder: pumps the reader until data is there, gives the decoder's demultiplexer
// the unused bytes and consumes what it took, and reports a PalMovieFeedResult: taken (or no data
// yet when not waiting), rings full (it took nothing and a ring lacks room for the data), or the
// end (the reader is at its end, or it took nothing though both rings have room).
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    s32 count = self->reader->readyLength - self->reader->usedLength;
    while (count == 0) {
        if (self->reader->remaining == 0) return PAL_MOVIE_FEED_END;
        PumpStreamReader(self->reader);
        count = self->reader->readyLength - self->reader->usedLength;
        if (count == 0 && !wait) return PAL_MOVIE_FEED_TAKEN;
    }
    SyncDataCache(0);
    StreamReaderWindow* window = self->reader;
    s32 taken = DemultiplexBuffer((MpegHandle*)&self->decoder, window->readyStart + window->usedLength, count);
    ConsumeStreamBytes(self->reader, taken);
    if (taken != 0) return PAL_MOVIE_FEED_TAKEN;
    if (self->videoRing.space >= count) {
        if (self->stream.dataRing.space >= count) return PAL_MOVIE_FEED_END;
    }
    return PAL_MOVIE_FEED_RINGS_FULL;
}
