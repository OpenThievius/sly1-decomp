// SPDX-License-Identifier: CC0-1.0
// Ends a movie: stops the streams and the decoder, waits for the decode thread, restores the
// resident images and marks the movie watched. PAL: the thread step sits at 0x148 (not 0x134).
void FinishMovie(MoviePlayer* self)
{
    s32 mask;

    self->reader = 0;
    ResetMovieStream(&self->stream);
    StopMovieStream(&self->stream);
    ResetMpegDecoder((MpegHandle*)&self->decoder);
    (void)DeleteMpegDecoder((MpegHandle*)&self->decoder);
    if (self->threadStep != 0) {
        do {
        } while (self->threadStep != 0);
    }
    g_fieldOffsetMode = 3;
    SendResidentImages();
    if (self->movieIndex >= 16) {
        mask = 0;
    } else {
        mask = 1 << self->movieIndex;
    }
    g_saveData->watchedMovies |= mask;
}
