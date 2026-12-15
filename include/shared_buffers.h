// SPDX-License-Identifier: CC0-1.0
// The memory that loading a level, drawing the game and playing a movie take in turn
// (g_sharedBuffers, group_marker.cpp): no two of them run at once, so they share one block of
// 0x340C00 bytes. Loading streams the level file through all of it (camera_zone.cpp); while the
// game runs it holds each render frame's GS and VIF packets and light captures and the deferred
// requests (render_frame.cpp, group_marker.cpp); while a movie plays, the movie player's stream,
// rings, decoder work area, picture and packets (movie_player.cpp). Written for this project from
// what the game's code does.
#ifndef SHARED_BUFFERS_H
#define SHARED_BUFFERS_H

#include "common.h"
#include "deferred_request.h"

// The two render frames: the game builds one while the render thread draws the other.
#define RENDER_FRAME_COUNT 2
// Each frame's buffers: the GS packet (in quadwords and in bytes), the VIF packet and the light
// capture records (0x10600 bytes, 4,192 records of LightCaptureRecord).
#define GS_PACKET_QUADWORDS 0x8000
#define VIF_PACKET_QUADWORDS 0x10000
#define GS_PACKET_BYTES (GS_PACKET_QUADWORDS * 16)
#define VIF_PACKET_BYTES (VIF_PACKET_QUADWORDS * 16)
#define LIGHT_CAPTURE_BYTES 0x10600

// The movie player's buffers: the stream reader's buffer, the audio stream's data ring, the
// decoder's work area (CreateMpegDecoder), the video ring the IPU reads, the decoded 640 x 480
// picture (32-bit pixels) and the GS packets that upload and draw it (in quadwords,
// UsePacketBufferMemory).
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
#define MOVIE_DRAW_PACKET_SIZE 0x12

union SharedBuffers {
    // Loading a level: the buffered stream's buffer for the level file (camera_zone.cpp).
    u8 levelStream[0x340C00];
    // The game running: what the render frames and the deferred requests use.
    struct {
        u8 gsPackets[RENDER_FRAME_COUNT][GS_PACKET_BYTES];      // RenderFrame::gsPacket; the first
                                                                // holds the code checksum's CRC table
        u8 vifPackets[RENDER_FRAME_COUNT][VIF_PACKET_BYTES];    // RenderFrame::vifPacket
        u8 lightCaptures[RENDER_FRAME_COUNT][LIGHT_CAPTURE_BYTES]; // RenderFrame::lightCaptures
        DeferredRequest deferredRequests[DEFERRED_REQUEST_CAPACITY];
    } render;
    // A movie playing: what the movie player uses (MoviePlayer, movie_player.h).
    struct {
        u8 streamBuffer[MOVIE_STREAM_BUFFER_SIZE];
        u8 dataRing[MOVIE_DATA_RING_SIZE] __attribute__((aligned(64)));
        u8 decoderWork[MOVIE_DECODER_WORK_SIZE] __attribute__((aligned(64)));
        u8 videoRing[MOVIE_VIDEO_RING_SIZE] __attribute__((aligned(64)));
        u8 picture[MOVIE_PICTURE_SIZE] __attribute__((aligned(64)));
        u8 uploadPacket[MOVIE_UPLOAD_PACKET_SIZE * 16] __attribute__((aligned(64)));
        u8 drawPacket[MOVIE_DRAW_PACKET_SIZE * 16] __attribute__((aligned(64)));
        u8 crcTable[256 * sizeof(u32)] __attribute__((aligned(32))); // the movie's code checksum's
    } movie;
};
typedef char check_SharedBuffers[sizeof(SharedBuffers) == 0x340C00 ? 1 : -1];
typedef char check_SharedBuffersRender[offsetof(SharedBuffers, render.deferredRequests) == 0x320C00 ? 1 : -1];
#ifdef VERSION_EU
typedef char check_SharedBuffersMovie[offsetof(SharedBuffers, movie.crcTable) == 0x2F3360 ? 1 : -1];
#else
typedef char check_SharedBuffersMovie[offsetof(SharedBuffers, movie.crcTable) == 0x2DF360 ? 1 : -1];
#endif

extern SharedBuffers g_sharedBuffers;

#endif
