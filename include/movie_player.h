// SPDX-License-Identifier: CC0-1.0
// The movie player (g_moviePlayer): the movie's audio stream, the two sinks a transfer goes to (a
// ring buffer in the IOP, and the IPU's DMA channel) and the player itself.
// src/game/movie_player.cpp defines the sinks' methods and the player; main_loop.cpp reads whether
// movies are queued.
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
struct StreamReader;

// A ring buffer in the IOP's memory, read through the SIF, which the movie's audio plays from.
// PAL's sink also keeps the audio's format and its parameters, copied from the audio stream's
// header (InitIopRingSinkFromHeader): audio of format 0x10 goes to the IOP a 1 KiB block of one
// channel at a time (MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS, movie_player.cpp).
class IopRingSink : public TransferSink {
public:
#ifdef VERSION_EU
    s32 format;             // PAL only: the audio's format (0x10: in blocks per channel)
    s32 sampleRate;         // PAL only: sent to the IOP with the channel count for format 0x10 (UpdateMovieStream)
    s32 channels;           // PAL only: the audio's channel count
    s32 interleave;         // PAL only: the bytes of one channel's run in the interleaved data (SplitMovieAudioChannels)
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
    char tag[4];            // "SShd"
    s32 headerSize;         // 0x18
    s32 format;
    s32 sampleRate;
    s32 channels;
    s32 interleave;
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
    s32 state;              // a MovieStreamState (movie_player.cpp)
#ifdef VERSION_EU
    s32 streamId;           // PAL only: the audio track the data must carry (-1 until known)
#endif
    union {
        u8 header[0x28];    // the header ring's memory
#ifdef VERSION_EU
        PalMovieStreamHeader audioHeader; // PAL: what InitIopRingSinkFromHeader reads of it
#endif
    };
    RingBuffer headerRing;
    RingBuffer dataRing;
    IopRingSink sink;       // where the data ring drains
    s32 savedMovieVolume;   // IOP volume channel 2 before the movie [inference: the movie's audio
                            // channel, MOVIE_SOUND_CHANNEL]
    s32 savedMasterVolume;  // IOP volume channel 8 (the master, PAL's 16) before the movie
};

// The offsets are US's; PAL's stream is 0x14 bytes longer, so the fields after it sit 0x14 later
// (uploadPacket at 0x128, threadStep at 0x148, checksum at 0x14C), and PAL's player, without the
// tail padding, is 0x158 bytes (US 0x148), as PAL's labels show (g_movieChecksumFailed at +0x158).
struct MoviePlayer {
    u32 movieIndex;             // the playing movie's index in g_movieKeys (PlayMovie)
    const IdentityKey* queued;  // the movie to play next; main_loop.cpp plays it when set
    const IdentityKey* queuedNext; // the movie to play after it (QueueMovieWithSuccessor)
    StreamReader* reader;   // the stream the movie is read from (InitMoviePlayback)
    MpegHandle decoder;         // the MPEG decoder (CreateMpegDecoder); its picture size and
                                //       index tell StepMovieFrame what to build
    u8* decoderWork;            // the decoder's work memory
    u8* picture;                // where a picture is decoded to
    RingBuffer videoRing;       // the video data on its way to the IPU
    MovieStream stream;
    u8* uploadPacket;           // the GS packet that uploads a picture (UploadMovieFrame)
    u8* drawPacket;             // the GS packet that draws it (DrawMovieFrame)
    u8 reserved[0x14];
    s32 frameSemaphore;         // posted for each picture, which the decode thread sends
    volatile s32 threadStep;    // the decode thread's step (0, 1, 2); FinishMovie waits for 0
    u32 checksum;               // AdvanceCodeChecksum's running CRC-32
    u8* checksumCursor;         // the next word it checks
    s32 checksumRemaining;      // the bytes left to check
};

#endif
