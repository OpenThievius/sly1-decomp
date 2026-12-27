// SPDX-License-Identifier: CC0-1.0
// The movie player: the movie's audio, the two sinks its data goes to and the player itself.
#ifndef MOVIE_PLAYER_H
#define MOVIE_PLAYER_H

#include "common.h"
#include "mpeg_decoder.h"
#include "ring_buffer.h"
#include "stream_sink.h"

struct DiscFileKey;
struct StreamReader;

// The ring in the IOP's memory that the movie's audio plays from. PAL's audio comes in two formats.
class IopRingSink : public TransferSink {
public:
#ifdef VERSION_EU
    s32 format;             // as in the audio's header
    s32 sampleRate;
    s32 channels;
    s32 interleave;
#endif
    s32 iopBase;            // the ring's address in the IOP's memory
    s32 capacity;
    s32 writePosition;
    s32 readPosition;       // where the IOP plays; only PAL's code reads it
    s32 freeBytes;
    s32 usedBytes;
    s32 totalWritten;
    s32 Put(s32 size, u8* buf);
    s32 ReadsInPlace();
};

#ifdef VERSION_EU
// The start of the audio stream's header, which goes on with two unused words, then the tag "SSbd" and
// the size of the audio data. The movies with an audio stream per language have format
// MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS at 44100 Hz, the others format 1 at 48000 Hz, all in stereo.
struct PalMovieAudioHeader {
    char tag[4];            // "SShd"
    s32 headerSize;         // of what follows, up to the next tag
    s32 format;
    s32 sampleRate;
    s32 channels;
    s32 interleave;         // the bytes in a channel's run
};
#endif

// The IPU's input, which the movie's video goes to.
class IpuDmaSink : public TransferSink {
public:
    s32 Put(s32 size, u8* buf);
    s32 ReadsInPlace();
};

#define MOVIE_AUDIO_HEADER_SIZE 40

// A movie's audio: a header, which only PAL reads, and then the data, which drains into the IOP's
// ring.
struct MovieAudioStream {
    s32 state;              // a MovieAudioState
#ifdef VERSION_EU
    s32 audioTrack;         // the track played, MOVIE_AUDIO_TRACK_UNKNOWN before the first packet
#endif
    union {
        u8 header[MOVIE_AUDIO_HEADER_SIZE]; // the header ring's memory
#ifdef VERSION_EU
        PalMovieAudioHeader audioHeader;
#endif
    };
    RingBuffer headerRing;
    RingBuffer dataRing;
    IopRingSink sink;       // where the data ring drains
    s32 savedVoiceVolume;   // the volumes to restore after the movie
    s32 savedMasterVolume;
};

struct MoviePlayer {
    u32 movieIndex;         // the movie playing (Movie)
    const DiscFileKey* queued; // the movie to play next
    const DiscFileKey* queuedNext; // the movie to play after it
    StreamReader* reader;   // where the movie is read from
    MpegHandle decoder;
    u8* decoderWork;        // the decoder's work memory
    u8* picture;            // where a picture is decoded to
    RingBuffer videoRing;   // the video data on its way to the IPU
    MovieAudioStream audio;
    u8* uploadPacket;       // the GS packet that uploads a picture
    u8* drawPacket;         // the GS packet that draws it
    u8 unused[20];
    s32 frameSemaphore;     // signaled for each picture, which the display thread then shows
    volatile s32 threadStep; // what the display thread is doing (MovieThreadStep)
    u32 checksum;           // the code's running CRC-32 (AdvanceCodeChecksum)
    u8* checksumCursor;     // the next word to check
    s32 checksumRemaining;  // the bytes left to check
};

#endif
