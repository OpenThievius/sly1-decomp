// SPDX-License-Identifier: CC0-1.0
// PAL: the read loop also handles status 1 (UpdateMovieStream on the object at +0x80) and stops on status 2.

s32 FlushMovieToIpu(void* decoder, void* message, MoviePlayer* self)
{
    while (self->videoRing.filled < 0x1000) {
        s32 r = FeedMovieDecoder(self, 1);
        if (r == 2) {
            u8 zero[0x40];
            FillMemory(zero, 0, 0x40);
            s32 k = self->videoRing.filled;
            FillRingBufferFromMemory(&self->videoRing, 0x40 - (k % 32), zero);
            break;
        }
        if (r == 1) {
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
