// SPDX-License-Identifier: CC0-1.0
// The memory that loading a level, drawing the game and playing a movie take in turn (g_sharedBuffers,
// draw_requests.cpp): no two of them run at once.
#ifndef SHARED_BUFFERS_H
#define SHARED_BUFFERS_H

#include "common.h"
#include "crc32.h"
#include "deferred_request.h"

// The two render frames: the game builds one while the render thread draws the other.
#define RENDER_FRAME_COUNT 2
// The size of each frame's buffers (RenderFrame).
#define GS_PACKET_QUADWORDS 0x8000
#define VIF_PACKET_QUADWORDS 0x10000
#define GS_PACKET_BYTES (GS_PACKET_QUADWORDS * 16)
#define VIF_PACKET_BYTES (VIF_PACKET_QUADWORDS * 16)
#define LIGHT_CAPTURE_BYTES 0x10600

// The size of the movie player's buffers, in bytes but for the packets, which are in quadwords.
#define MOVIE_STREAM_BUFFER_SIZE 0x8040
#ifdef VERSION_EU
#define MOVIE_DATA_RING_SIZE 0x20000
#else
#define MOVIE_DATA_RING_SIZE 0xC000
#endif
#define MOVIE_DECODER_WORK_SIZE 0x152F68
#define MOVIE_VIDEO_RING_SIZE 0x30000
#define MOVIE_PICTURE_SIZE (640 * 480 * 4)
#define MOVIE_UPLOAD_PACKET_SIZE 0x1C28
#define MOVIE_DRAW_PACKET_SIZE 18

union SharedBuffers {
    // Loading a level: the buffer its file is read through (RunPendingWorldLoad)
    u8 levelStream[0x340C00];
    // Drawing the game: the render frames' buffers and the deferred requests. The first packet begins as the CRC
    // table of the code's checksum (VerifyCodeChecksum)
    struct {
        u8 gsPackets[RENDER_FRAME_COUNT][GS_PACKET_BYTES];
        u8 vifPackets[RENDER_FRAME_COUNT][VIF_PACKET_BYTES];
        u8 lightCaptures[RENDER_FRAME_COUNT][LIGHT_CAPTURE_BYTES];
        DeferredRequest deferredRequests[DEFERRED_REQUEST_CAPACITY];
    } render;
    // Playing a movie (MoviePlayer, movie_player.h)
    struct {
        u8 streamBuffer[MOVIE_STREAM_BUFFER_SIZE];
        u8 dataRing[MOVIE_DATA_RING_SIZE] __attribute__((aligned(64)));     // the sound
        u8 decoderWork[MOVIE_DECODER_WORK_SIZE] __attribute__((aligned(64)));
        u8 videoRing[MOVIE_VIDEO_RING_SIZE] __attribute__((aligned(64)));
        u8 picture[MOVIE_PICTURE_SIZE] __attribute__((aligned(64)));        // the decoded frame
        u8 uploadPacket[MOVIE_UPLOAD_PACKET_SIZE * 16] __attribute__((aligned(64)));
        u8 drawPacket[MOVIE_DRAW_PACKET_SIZE * 16] __attribute__((aligned(64)));
        u8 crcTable[CRC32_TABLE_COUNT * sizeof(u32)];     // of the code's checksum
    } movie;
};
typedef char check_SharedBuffers[sizeof(SharedBuffers) == 0x340C00 ? 1 : -1];
typedef char check_SharedBuffersRender[offsetof(SharedBuffers, render.deferredRequests) == 0x320C00 ? 1 : -1];
#ifdef VERSION_EU
typedef char check_SharedBuffersMovie[offsetof(SharedBuffers, movie.crcTable) == 0x2F3360 ? 1 : -1];
#else
typedef char check_SharedBuffersMovie[offsetof(SharedBuffers, movie.crcTable) == 0x2DF360 ? 1 : -1];
#endif

#endif
