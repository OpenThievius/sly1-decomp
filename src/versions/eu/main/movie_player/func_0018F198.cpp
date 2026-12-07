// SPDX-License-Identifier: CC0-1.0
// Plays one movie to the end or until skipped (PlayMovie in movie_player.cpp). PAL: the same flow
// with a stop flag after the skip tests.
void PlayMovie(MoviePlayer* self, IdentityKey* key)
{
    StreamReader reader;
    KeyId fileId;
    SetScreenOwner(MOVIE_SCREEN_OWNER);
    self->movieIndex = FindKeyIndex(key);
    InitStreamReader(&reader, g_packetBufferMemory);
    if (KeyIdOfMovie::Of(&fileId, key) && OpenSectorStreamRange(&reader, &fileId)) {
        InitMoviePlayback(self, &reader);
        // Step the decoder a frame at a time; a movie watched before may be skipped.
        while (!GetMpegDecoderStatus((MpegHandle*)&self->decoder)) {
            AdvanceGameClockElapsed(&g_gameClock);
            UpdatePadConnection(&g_padRecord);
            s32 maySkip = 0;
            if (SameMovieKey::Of(key, &g_watchedMovieKey)) maySkip = g_keyedMovieWatched != 0;
            u32 watchedBit;
            if (self->movieIndex >= MOVIE_COUNT) watchedBit = 0;
            else watchedBit = 1u << self->movieIndex;
            if (g_saveData->watchedMovies & watchedBit) maySkip = 1;
            if (maySkip) {
                s32 stop = 0;
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) {
                    stop = 1;
                } else if (g_padRecord.flags & MOVIE_SKIP_BUTTONS) {
                    ClearPadPressedBits(&g_padRecord, MOVIE_SKIP_BUTTONS);
                    stop = 1;
                }
                if (stop) break;
            }
            // Stop when the disc check finds a problem.
            StepDiscSectorCheck();
            if (g_discSectorCheckState != DISC_SECTOR_CHECK_READY) break;
            StepMovieFrame(self);
        }
        if (SameMovieKey::Of(key, &g_watchedMovieKey)) g_keyedMovieWatched = 1;
        FinishMovie(self);
        CloseStreamReader(&reader);
    } else {
        StartSoundEffect(MOVIE_ERROR_SOUND, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    ClearScreenOwner(MOVIE_SCREEN_OWNER);
    DestroyStreamReader(&reader, 2);
}
