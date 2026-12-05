// SPDX-License-Identifier: CC0-1.0
// Plays one movie to the end or until skipped (PlayMovie in movie_player.cpp). PAL: the same flow
// with a stop flag after the skip tests.
void PlayMovie(MoviePlayer* self, IdentityKey* key)
{
    StreamReader loc;
    KeyId pr;
    SetScreenOwner(4);
    self->movieIndex = FindKeyIndex(key);
    InitStreamReader(&loc, g_packetBufferMemory);
    if (KeyIdOfMovie::Of(&pr, key) && OpenSectorStreamRange(&loc, &pr)) {
        InitMoviePlayback(self, &loc);
        // Step the decoder a frame at a time; a movie watched before may be skipped.
        while (!GetMpegDecoderStatus((MpegHandle*)&self->decoder)) {
            AdvanceGameClockElapsed(&g_gameClock);
            UpdatePadConnection(&g_padRecord);
            s32 flag = 0;
            if (SameMovieKey::Of(key, &g_watchedMovieKey)) flag = g_keyedMovieWatched != 0;
            u32 m;
            if (self->movieIndex >= 16) m = 0;
            else m = 1u << self->movieIndex;
            if (g_saveData->watchedMovies & m) flag = 1;
            if (flag) {
                s32 stop = 0;
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) {
                    stop = 1;
                } else if (g_padRecord.flags & 0x91F) {
                    ClearPadPressedBits(&g_padRecord, 0x91F);
                    stop = 1;
                }
                if (stop) break;
            }
            StepDiscSectorCheck();
            if (g_discSectorCheckState != 3) break;
            StepMovieFrame(self);
        }
        if (SameMovieKey::Of(key, &g_watchedMovieKey)) g_keyedMovieWatched = 1;
        FinishMovie(self);
        CloseStreamReader(&loc);
    } else {
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    ClearScreenOwner(4);
    DestroyStreamReader(&loc, 2);
}
