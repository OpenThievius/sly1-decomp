// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// Prepares the player to play from a stream reader (InitMoviePlayback in movie_player.cpp). PAL:
// audio stream callbacks for both audio kinds of the common channel and of every language's, and
// the decoder fed while it takes data.
void InitMoviePlayback(MoviePlayer* self, void* reader)
{
    s32 channel;

    // Buffers, rings and the audio stream.
    self->reader = (StreamReaderWindow*)reader;
    self->decoderWork = g_movieDecoderWork;
    self->picture = g_moviePictureBuffer;
    InitRingBuffer(&self->videoRing, MOVIE_VIDEO_RING_SIZE, (u8*)UNCACHED_ADDRESS(g_movieVideoRingBuffer));
    StartMovieStream(&self->stream);
    // The decoder and its callbacks, fed until it stops taking data.
    InitMpegLibrary();
    CreateMpegDecoder((MpegHandle*)&self->decoder, self->decoderWork, MOVIE_DECODER_WORK_SIZE);
    SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_VIDEO, 0, (MpegStreamFn)AcceptMovieDataIntoRing, self);
    for (channel = 0; g_languageCount >= channel; channel++) {
        SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_AUDIO, channel, (MpegStreamFn)PassMovieDataToStream, self);
        SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_AUDIO + 1, channel, (MpegStreamFn)PassMovieDataToStream, self);
    }
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_STALL, (void*)FlushMovieToIpu, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_COLOUR_CONVERSION, (void*)FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_ERROR, (void*)AcceptMovieDecoderEvent, self);
    while (FeedMovieDecoder(self, 1) == PAL_MOVIE_FEED_TAKEN) {
    }
    // The two GS packets, and the CRC-32 table of the code checksum over the executable.
    self->uploadPacket = g_movieUploadPacket;
    self->drawPacket = g_movieDrawPacket;
    g_fieldOffsetMode = 0;
    g_moviePlayer.cur = (u8*)MOVIE_CHECKSUM_START;
    g_moviePlayer.remain = (s32)g_moviePlayerChecksumEnd;
    g_moviePlayer.crc = CRC32_INITIAL;
    // Each entry: its index shifted through the polynomial bit by bit.
    u8* table = g_movieCrcTable;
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
