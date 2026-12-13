// SPDX-License-Identifier: CC0-1.0
// The movie player (g_moviePlayer): the movie's audio stream, the two sinks a transfer goes to (a
// ring buffer in the IOP, and the IPU's DMA channel) and the player itself.
// src/game/movie_player.cpp defines the sinks' methods and the player; main_loop.cpp reads
// whether movies are queued. Written for this project from what the game's code does.
//
// TransferSink and its two classes have real virtual functions: their vtables and methods are
// compiler-generated in movie_player.cpp, so their names stay.
#ifndef MOVIE_PLAYER_H
#define MOVIE_PLAYER_H

#include "common.h"
#include "mpeg_decoder.h"
#include "ring_buffer.h"
#include "stream_sink.h"

struct IdentityKey;
struct StreamReaderWindow;

// A ring buffer in the IOP's memory, read through the SIF, which the movie's audio plays from.
// PAL's sink also keeps the audio's format and its parameters, copied from the audio stream's
// header (InitIopRingSinkFromHeader): audio of format 0x10 goes to the IOP a 1 KiB block of one
// channel at a time (MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS, movie_player.cpp).
class IopRingSink : public TransferSink {
public:
#ifdef VERSION_EU
    s32 format;             // 0x04: PAL only: the audio's format (0x10: in blocks per channel)
    s32 sampleRate;         // 0x08: PAL only: sent to the IOP with the channel count for format 0x10 (UpdateMovieStream)
    s32 channels;           // 0x0C: PAL only: the audio's channel count
    s32 interleave;         // 0x10: PAL only: the bytes of one channel's run in the interleaved data (SplitMovieAudioChannels)
#endif
    s32 iopBase;
    s32 capacity;
    s32 writePosition;
    s32 readPosition;       // set by the reset and recomputed each update; never read (the checks use a local)
    s32 freeBytes;
    s32 usedBytes;
    s32 totalWritten;
    s32 Put(s32 size, u8* buf);
    s32 ReadsInPlace();
};

#ifdef VERSION_EU
// PAL's audio stream header, as InitIopRingSinkFromHeader reads it. On the disc it is the first
// 0x28 bytes of the audio stream: the tag "SShd" and the size of what follows it (0x18), these four
// words, two words of -1, then the tag "SSbd" and the size of the audio data. PAL's per-language
// audio carries format 0x10 at 44100 Hz, the rest format 1 at 48000 Hz; all are 2 channels.
struct PalMovieStreamHeader {
    u8 pad00[8];
    s32 format;             // 0x08
    s32 sampleRate;         // 0x0C
    s32 channels;           // 0x10
    s32 interleave;         // 0x14
};
#endif

// The IPU's input DMA channel.
class IpuDmaSink : public TransferSink {
public:
    s32 Put(s32 size, u8* buf);
    s32 ReadsInPlace();
};

// The movie's audio stream (StartMovieStream opens it): its first 0x28 bytes, the audio header,
// come through the header ring (US reads nothing of it, PAL sets the sink up from it), the rest
// through the data ring, which drains into the IOP's ring. The offsets are US's; PAL's header
// starts at 0x08, its rings at 0x30 and 0x50, its sink (0x30 bytes) at 0x70 and the saved volumes
// at 0xA0 and 0xA4.
struct MovieStream {
    s32 state;              // 0x00: a MovieStreamState (movie_player.cpp)
#ifdef VERSION_EU
    s32 streamId;           // 0x04: PAL only: the audio track the data must carry (-1 until known)
#endif
    u8 header[0x28];        // 0x04: the header ring's memory
    RingBuffer headerRing;  // 0x2C
    RingBuffer dataRing;    // 0x4C
    IopRingSink sink;       // 0x6C: where the data ring drains
    s32 savedMovieVolume;   // 0x8C: IOP volume channel 2 before the movie [inference: the movie's audio
                            // channel, MOVIE_SOUND_CHANNEL]
    s32 savedMasterVolume;  // 0x90: IOP volume channel 8 (the master, PAL's 16) before the movie
};

// The offsets are US's; PAL's stream is 0x14 bytes longer, so the fields after it sit 0x14 later
// (uploadPacket at 0x128, threadStep at 0x148, checksum at 0x14C), and PAL's player, without the
// tail padding, is 0x158 bytes (US 0x148), as PAL's labels show (g_movieChecksumFailed at +0x158).
struct MoviePlayer {
    u32 movieIndex;             // 0x00: the playing movie's index in g_movieKeys (PlayMovie)
    IdentityKey* queued;        // 0x04: the movie to play next; main_loop.cpp plays it when set
    IdentityKey* queuedNext;    // 0x08: the movie to play after it (QueueMovieWithSuccessor)
    StreamReaderWindow* reader; // 0x0C: the stream the movie is read from (InitMoviePlayback)
    MpegHandle decoder;         // 0x10: the MPEG decoder (CreateMpegDecoder); its picture size and
                                //       index tell StepMovieFrame what to build
    u8* decoderWork;            // 0x58: the decoder's work memory
    u8* picture;                // 0x5C: where a picture is decoded to
    RingBuffer videoRing;       // 0x60: the video data on its way to the IPU
    MovieStream stream;         // 0x80
    u8* uploadPacket;           // 0x114: the GS packet that uploads a picture (UploadMovieFrame)
    u8* drawPacket;             // 0x118: the GS packet that draws it (DrawMovieFrame)
    u8 pad11C[0x14];
    s32 frameSemaphore;         // 0x130: posted for each picture, which the decode thread sends
    volatile s32 threadStep;    // 0x134: the decode thread's step (0, 1, 2); FinishMovie waits for 0
    u32 checksum;               // 0x138: AdvanceCodeChecksum's running CRC-32
    u8* checksumCursor;         // 0x13C: the next word it checks
    s32 checksumRemaining;      // 0x140: the bytes left to check
#ifndef VERSION_EU
    u8 pad144[4];  // to the label after it, g_movieChecksumFailed (PAL's label follows checksumRemaining at 0x154)
#endif
};

extern MoviePlayer g_moviePlayer;

#endif
