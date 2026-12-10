// SPDX-License-Identifier: CC0-1.0
// The reader InitBufferedStream(rec, base, size, flags) sets up over a buffer (it aligns the end to
// 64 bytes and returns rec): DestroyBufferedStream, OpenBufferedMemoryStream, OpenBufferedSectorStreamRange, CloseBufferedStream,
// RefillBufferedStream, UnpackBufferedStream, ReadBufferedStreamBytes and the readers ReadBufferedU8 .. ReadBufferedFloat
// (buffered_stream.cpp) work on it. Written for this project from what retail's code does
// (matching/build/swarm/st3/groups.tsv, g828).
//
// No code shows its size: three of its callers (ApplyObjectClassDefaults, WriteMemoryCardKeyedFile, RunPendingWorldLoad)
// give it 0x60 bytes of their frames, RunPendingWorldLoad with fields up to 0x60, so the record runs
// to 0x60 without a size check.
#ifndef BUFFERED_STREAM_H
#define BUFFERED_STREAM_H

#include "common.h"

struct BufferedStream {
    s32 flags;              // 0x00: the fourth argument (InitBufferedStream, ReadBufferedStreamBytes)
    s32 mode;               // 0x04: -1 at set-up (OpenBufferedMemoryStream, CloseBufferedStream)
    sptr end;               // 0x08: the buffer's end, aligned to 64
    s32 bufferSize;         // 0x0C: the usable size of the buffer: the size given less the bytes the 64-byte alignment of end skips (InitBufferedStream); its megabytes set the read count
    s32 totalSize;          // 0x10: CloseBufferedStream
    s32 bytesToRead;        // 0x14: CloseBufferedStream
    union {
        u8* cur;            // 0x18: the readers (ReadBufferedU8 .. ReadBufferedFloat), UnpackBufferedStream
        sptr ptr;           // 0x18: InitBufferedStream, OpenBufferedMemoryStream, ReadBufferedStreamBytes
    };
    s32 remaining;          // 0x1C: the readers; ReadBufferedStreamBytes (count)
    union {
        u8* next;           // 0x20: UnpackBufferedStream
        sptr nextPtr;       // 0x20: InitBufferedStream, ReadBufferedStreamBytes
    };
    s32 nextCount;          // 0x24: InitBufferedStream, UnpackBufferedStream, ReadBufferedStreamBytes
    s32 unpackFlags;        // 0x28: InitBufferedStream, UnpackBufferedStream
    s32 unpackCarry;        // 0x2C: InitBufferedStream, UnpackBufferedStream
    union {
        s32 progress;       // 0x30: InitBufferedStream
        void* owner;        // 0x30: RunPendingWorldLoad sets it
    };
    s32 fileHandle;         // 0x34: CloseBufferedStream
    s32 readDone;           // 0x38: the bytes of the disc read in flight that have arrived
    s32 discOpen;           // 0x3C
    s32 bytesLeft;          // 0x40: the bytes left of a sector stream (OpenBufferedSectorStream; ReduceBufferedStreamBytesLeft counts it down)
    s32 readStart;          // 0x44: where in its chunk the last disc request began
    s32 sector;             // 0x48: the start sector of a sector stream (OpenBufferedSectorStream)
    s32 chunkCount;         // 0x4C: the chunks of its ring, two or more
    s32 filledChunks;       // 0x50: the chunks requested and not yet consumed
    s32 readChunk;          // 0x54: the chunk the reader is in
    s32 lastChunk;          // 0x58: chunkCount - 1
    u8 pad5C[0x60 - 0x5C];
};

#endif
