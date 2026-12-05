// SPDX-License-Identifier: CC0-1.0
// Ends a movie: stops the streams and the decoder, waits for the decode thread, restores the
// resident images and marks the movie watched (FinishMovie in movie_player.cpp). PAL: the thread
// step sits at 0x148 (not 0x134).
void FinishMovie(MoviePlayer* self)
{
    s32 bit;

    self->reader = 0;
    ResetMovieStream(&self->stream);
    StopMovieStream(&self->stream);
    ResetMpegDecoder((MpegHandle*)&self->decoder);
    (void)DeleteMpegDecoder((MpegHandle*)&self->decoder);
    if (self->threadStep != MOVIE_THREAD_IDLE) {
        do {
        } while (self->threadStep != MOVIE_THREAD_IDLE);
    }
    g_fieldOffsetMode = 3;
    SendResidentImages();
    if (self->movieIndex >= MOVIE_COUNT) {
        bit = 0;
    } else {
        bit = MOVIE_BIT(self->movieIndex);
    }
    g_saveData->watchedMovies |= bit;
}
