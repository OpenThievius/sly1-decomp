// SPDX-License-Identifier: CC0-1.0
// Decoder callback 1: feeds the decoder until the video ring holds MOVIE_IPU_CHUNK bytes, then
// drains it to the IPU (FlushMovieToIpu in movie_player.cpp). PAL: full rings make it top up the
// audio stream, and the zeros end the data when the reader is at its end.

s32 FlushMovieToIpu(void* decoder, void* message, MoviePlayer* self)
{
    while (self->videoRing.filled < MOVIE_IPU_CHUNK) {
        s32 result = FeedMovieDecoder(self, 1);
        if (result == PAL_MOVIE_FEED_END) {
            u8 zero[MOVIE_IPU_PADDING];
            FillMemory(zero, 0, MOVIE_IPU_PADDING);
            s32 filled = self->videoRing.filled;
            FillRingBufferFromMemory(&self->videoRing, MOVIE_IPU_PADDING - (filled % 32), zero);
            break;
        }
        if (result == PAL_MOVIE_FEED_RINGS_FULL) {
            UpdateMovieStream(&self->stream);
        }
    }
    {
        IpuDmaSink dma;
        ConsumeSpan(&self->videoRing, 0);
        DrainRingBuffer(&self->videoRing, 0, &dma);
    }
    return 1;
}
