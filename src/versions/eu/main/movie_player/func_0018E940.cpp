// SPDX-License-Identifier: CC0-1.0
// Sets up the movie's audio stream: silences the game's sounds and saves two channel volumes.
// PAL: no IOP ring is opened here (InitIopRingSinkByKind opens it once the header is in), the
// stream id is reset, channel 0x10 is saved where US saves 8, the data ring is 0x20000 bytes, and
// nothing is returned.
s32 StartMovieStream(MovieStream* self)
{
    SuspendIopVoices(0xFFFFFFFF);
    PushIopChannel2Setting(g_currentWorld, 0, 0);
    StopAllIopSounds();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(0);
    self->savedVolume2 = GetIopVolumeChannel(2);
    self->savedVolume8 = GetIopVolumeChannel(0x10);
    SetIopVolumeChannel(2, 0x400);
    SetIopVolumeChannel(0x10, 0x200);
    self->state = 1;
    self->streamId = -1;
    InitRingBuffer(&self->headerRing, 0x28, self->header);
    InitRingBuffer(&self->dataRing, 0x20000, g_movieDataRingBuffer);
}
