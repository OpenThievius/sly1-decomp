// SPDX-License-Identifier: CC0-1.0
// Decodes and shows the next movie picture. PAL: the player's fields after the stream sit 0x14
// later (thread step at 0x148, semaphore at 0x144).
void StepMovieFrame(MoviePlayer* self)
{
    MovieStream* stream;
    if (self->threadStep == 1) {
        do {
            (void)FeedMovieDecoder(self, 0);
        } while (self->threadStep == 1);
    }
    if (DecodeMpegPicture((MpegHandle*)&self->decoder, self->picture, 0x4B0) < 0) {
        return;
    }
    if (self->decoder.skipPicture == 0) {
        UploadMovieFrame(self->uploadPacket, self->picture, self->decoder.width, self->decoder.height);
        DrawMovieFrame(self->drawPacket, self->decoder.width, self->decoder.height);
        SyncDataCache(0);
    }
    stream = &self->stream;
    if (self->threadStep != 0) {
        do {
            (void)FeedMovieDecoder(self, 0);
            AdvanceCodeChecksum(self);
        } while (self->threadStep != 0);
    }
    PostSemaphore(self->frameSemaphore);
    UpdateMovieStream(stream);
}
