// SPDX-License-Identifier: CC0-1.0
// Opens the movie's audio stream: silences the game's sounds and saves two channel volumes.
// PAL: no IOP ring is opened here (InitIopRingSinkByKind opens it once the header is in), the
// stream id is reset, channel 0x10 is saved where US saves 8, the data ring is 0x20000 bytes, and
// nothing is returned.
s32 StartMovieStream(MovieStream* self)
{
    SuspendIopVoices(IOP_ALL_VOICES);
    PushIopChannel2Setting(g_currentWorld, 0, 0);
    StopAllIopSounds();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(0);
    self->savedVolume2 = GetIopVolumeChannel(MOVIE_SOUND_CHANNEL);
    self->savedVolume8 = GetIopVolumeChannel(PAL_MOVIE_OTHER_CHANNEL);
    SetIopVolumeChannel(MOVIE_SOUND_CHANNEL, MOVIE_SOUND_VOLUME);
    SetIopVolumeChannel(PAL_MOVIE_OTHER_CHANNEL, MOVIE_OTHER_VOLUME);
    self->state = MOVIE_STREAM_HEADER;
    self->streamId = MOVIE_STREAM_ID_UNKNOWN;
    InitRingBuffer(&self->headerRing, MOVIE_HEADER_SIZE, self->header);
    InitRingBuffer(&self->dataRing, PAL_MOVIE_DATA_RING_SIZE, g_movieDataRingBuffer);
}
