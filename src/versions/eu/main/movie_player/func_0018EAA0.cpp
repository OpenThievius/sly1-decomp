// SPDX-License-Identifier: CC0-1.0
// Stops the movie audio stream and restores the saved volumes. PAL: the saved volumes sit at 0xA0
// and 0xA4 (not 0x8C and 0x90), and the second is channel 16 (not 8).
void StopMovieStream(MovieStream* self)
{
    self->state = 0;
    StopIopMovieStream();
    SetIopVolumeChannel(2, self->savedVolume2);
    SetIopVolumeChannel(16, self->savedVolume8);
    PopIopChannel2Setting(g_currentWorld);
    ResumeIopVoices(0xFFFFFFFF);
}
