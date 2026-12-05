// SPDX-License-Identifier: CC0-1.0
// Prepares the player to play from reader v (InitMoviePlayback in movie_player.cpp). PAL: other
// buffers, stream callbacks for every channel up to D_eu_002636EC, and the decoder fed while it
// returns 0.
extern s32 D_eu_002636EC;
extern s32 D_eu_002639FC;
extern u8 D_eu_002F52C0[];
extern u8 D_eu_00478240[];
extern u8 D_eu_00448240[];
extern u8 D_eu_005C04C0[];
extern u8 D_eu_005A4240[];
extern u8 D_eu_005C05E0[];
extern u8 D_eu_0014B588[];
void InitMoviePlayback(MoviePlayer* self, void* v)
{
    s32 i;
    s32 n;

    // Buffers, rings and the audio stream.
    self->reader = (StreamReaderWindow*)v;
    self->decoderWork = D_eu_002F52C0;
    self->picture = D_eu_00478240;
    InitRingBuffer(&self->videoRing, 0x30000, (u8*)((s32)D_eu_00448240 | 0x20000000));
    StartMovieStream(&self->stream);
    // The decoder and its callbacks, fed until it stops asking for data.
    InitMpegLibrary();
    CreateMpegDecoder((MpegHandle*)&self->decoder, self->decoderWork, 0x152F68);
    SetStreamCallback((MpegHandle*)&self->decoder, 0, 0, (MpegStreamFn)AcceptMovieDataIntoRing, self);
    for (n = 0; D_eu_002636EC >= n; n++) {
        SetStreamCallback((MpegHandle*)&self->decoder, 2, n, (MpegStreamFn)PassMovieDataToStream, self);
        SetStreamCallback((MpegHandle*)&self->decoder, 3, n, (MpegStreamFn)PassMovieDataToStream, self);
    }
    SetMpegCallback((MpegHandle*)&self->decoder, 1, (void*)FlushMovieToIpu, self);
    SetMpegCallback((MpegHandle*)&self->decoder, 4, (void*)FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback((MpegHandle*)&self->decoder, 0, (void*)AcceptMovieDecoderEvent, self);
    while (FeedMovieDecoder(self, 1) == 0) {
    }
    // The two GS packets, and the CRC-32 table of the code checksum over the executable.
    self->uploadPacket = D_eu_005A4240;
    self->drawPacket = D_eu_005C04C0;
    D_eu_002639FC = 0;
    g_moviePlayer.cur = (u8*)0x100010;
    g_moviePlayer.remain = (s32)D_eu_0014B588;
    g_moviePlayer.crc = 0xFFFFFFFF;
    u8* tb = D_eu_005C05E0;
    i = 0;
    s32 j;
    do {
        u32 c = i;
        s32 k;
        s32 off = c * 4;
        j = c + 1;
        for (k = 7; k >= 0; k--) {
            if (c & 1) c = (c >> 1) ^ 0xEDB88320; else c = c >> 1;
        }
        *(u32*)(tb + off) = c;
        i = j;
    } while (j < 256);
}
