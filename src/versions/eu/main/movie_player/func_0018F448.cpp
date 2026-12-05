// SPDX-License-Identifier: CC0-1.0
// Prepares the player to play from a stream reader (InitMoviePlayback in movie_player.cpp). PAL:
// other buffers, audio stream callbacks for both audio kinds of every channel up to
// D_eu_002636EC, and the decoder fed while it takes data.
extern s32 D_eu_002636EC;   // the last audio channel the movies carry
extern s32 D_eu_002639FC;   // PAL's g_fieldOffsetMode
extern u8 D_eu_002F52C0[];  // the decoder's work memory
extern u8 D_eu_00478240[];  // the picture buffer
extern u8 D_eu_00448240[];  // the video ring's memory
extern u8 D_eu_005C04C0[];  // the draw packet
extern u8 D_eu_005A4240[];  // the upload packet
extern u8 D_eu_005C05E0[];  // the CRC-32 table
extern u8 D_eu_0014B588[];  // the end of the checksummed code
void InitMoviePlayback(MoviePlayer* self, void* reader)
{
    s32 channel;

    // Buffers, rings and the audio stream.
    self->reader = (StreamReaderWindow*)reader;
    self->decoderWork = D_eu_002F52C0;
    self->picture = D_eu_00478240;
    InitRingBuffer(&self->videoRing, MOVIE_VIDEO_RING_SIZE, (u8*)UNCACHED_ADDRESS(D_eu_00448240));
    StartMovieStream(&self->stream);
    // The decoder and its callbacks, fed until it stops taking data.
    InitMpegLibrary();
    CreateMpegDecoder((MpegHandle*)&self->decoder, self->decoderWork, MOVIE_DECODER_WORK_SIZE);
    SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_VIDEO, 0, (MpegStreamFn)AcceptMovieDataIntoRing, self);
    for (channel = 0; D_eu_002636EC >= channel; channel++) {
        SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_AUDIO, channel, (MpegStreamFn)PassMovieDataToStream, self);
        SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_AUDIO + 1, channel, (MpegStreamFn)PassMovieDataToStream, self);
    }
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_STALL, (void*)FlushMovieToIpu, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_COLOUR_CONVERSION, (void*)FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_ERROR, (void*)AcceptMovieDecoderEvent, self);
    while (FeedMovieDecoder(self, 1) == PAL_MOVIE_FEED_TAKEN) {
    }
    // The two GS packets, and the CRC-32 table of the code checksum over the executable.
    self->uploadPacket = D_eu_005A4240;
    self->drawPacket = D_eu_005C04C0;
    D_eu_002639FC = 0;
    g_moviePlayer.cur = (u8*)MOVIE_CHECKSUM_START;
    g_moviePlayer.remain = (s32)D_eu_0014B588;
    g_moviePlayer.crc = CRC32_INITIAL;
    // Each entry: its index shifted through the polynomial bit by bit.
    u8* table = D_eu_005C05E0;
    s32 i = 0;
    s32 next;
    do {
        u32 crc = i;
        s32 offset = crc * 4;
        next = crc + 1;
        for (s32 bit = 7; bit >= 0; bit--) {
            if (crc & 1) crc = (crc >> 1) ^ CRC32_POLYNOMIAL; else crc = crc >> 1;
        }
        *(u32*)(table + offset) = crc;
        i = next;
    } while (next < 256);
}
