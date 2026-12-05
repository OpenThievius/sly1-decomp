// SPDX-License-Identifier: CC0-1.0
// Plays one movie frame (StepMovieFrame in movie_player.cpp). PAL: the player's fields after the
// stream sit 0x14 later (thread step at 0x148, semaphore at 0x144).
void StepMovieFrame(MoviePlayer* self)
{
    MovieStream* stream;
    if (self->threadStep == MOVIE_THREAD_UPLOADING) {
        do {
            (void)FeedMovieDecoder(self, 0);
        } while (self->threadStep == MOVIE_THREAD_UPLOADING);
    }
    if (DecodeMpegPicture((MpegHandle*)&self->decoder, self->picture, MOVIE_MAX_MACROBLOCKS) < 0) {
        return;
    }
    if (self->decoder.skipPicture == 0) {
        UploadMovieFrame(self->uploadPacket, self->picture, self->decoder.width, self->decoder.height);
        DrawMovieFrame(self->drawPacket, self->decoder.width, self->decoder.height);
        SyncDataCache(0);
    }
    stream = &self->stream;
    if (self->threadStep != MOVIE_THREAD_IDLE) {
        do {
            (void)FeedMovieDecoder(self, 0);
            AdvanceCodeChecksum(self);
        } while (self->threadStep != MOVIE_THREAD_IDLE);
    }
    PostSemaphore(self->frameSemaphore);
    UpdateMovieStream(stream);
}
