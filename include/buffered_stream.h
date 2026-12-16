// SPDX-License-Identifier: CC0-1.0
// A reader over a buffer, whose constructor takes the buffer's size, the buffer (its start rounded
// up to 64 bytes) and the flags, and whose destructor closes it: OpenBufferedMemoryStream,
// OpenBufferedSectorStreamRange, CloseBufferedStream,
// RefillBufferedStream, UnpackBufferedStream, ReadBufferedStreamBytes and the readers
// ReadBufferedU8 .. ReadBufferedFloat (buffered_stream.cpp) work on it.
//
// No code shows its size: three of its callers (ApplyObjectClassDefaults, WriteMemoryCardKeyedFile, RunPendingWorldLoad)
// give it 0x60 bytes of their frames, RunPendingWorldLoad with fields up to 0x60, so the record runs
// to 0x60 without a size check.
//
// Three sources (BufferedStream::mode): a block in memory, read in place; whole disc sectors,
// read ahead into a ring of chunks of the buffer, one disc read in flight at a time (the world
// load, WriteMemoryCardKeyedFile); and an IOP file, read at most 0x8000 bytes at a time, which
// only CloseBufferedStream and RefillBufferedStreamFromFile handle: no code opens one (US has no
// file open at all). The refills hand the reader a block (next, nextCount); a packed stream
// unpacks that into the scratchpad window first (UnpackBufferedStream), and the readers then take
// bytes from cur.
#ifndef BUFFERED_STREAM_H
#define BUFFERED_STREAM_H

#include "common.h"

struct LoadProgress;    // load_progress.h

// What a stream reads from (BufferedStream::mode).
enum BufferedStreamMode {
    BUFFERED_STREAM_MODE_CLOSED = -1,
    BUFFERED_STREAM_MODE_FILE = 0,      // a file opened through the IOP
    BUFFERED_STREAM_MODE_SECTORS = 1,   // whole disc sectors into a ring of chunks
    BUFFERED_STREAM_MODE_MEMORY = 2,    // a block already in memory
};

// BufferedStream::flags.
enum BufferedStreamFlag {
    BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC = 2,    // read the disc through the low-level reader
    BUFFERED_STREAM_FLAG_PACKED = 4,            // the data is packed (UnpackBufferedStream)
};

struct BufferedStream {
    s32 flags;              // BufferedStreamFlag bits (the constructor's last argument)
    s32 mode;               // BufferedStreamMode; -1 while closed (the constructor, CloseBufferedStream)
    union {
        sptr buffer;        // the buffer's start, rounded up to 64 (the constructor)
        u8* bufferBytes;    // the same, as the ring of chunks a sector stream fills and the
                            //       block a file stream reads into (the refills)
    };
    s32 bufferSize;         // the usable size of the buffer: the size given less the bytes the 64-byte alignment of buffer skips (the constructor); its megabytes set the chunk count
    s32 totalSize;          // the size of the whole sector range (OpenBufferedSectorStream); WriteMemoryCardKeyedFile copies that many bytes
    s32 bytesToRead;        // the bytes not yet handed to the reader: RefillBufferedStream counts it down and gives it to the load progress; ReadLevelFileHeader and ReadLevelImageData adjust it
    union {
        u8* cur;            // the readers (ReadBufferedU8 .. ReadBufferedFloat), UnpackBufferedStream
        sptr ptr;           // the constructor, OpenBufferedMemoryStream, ReadBufferedStreamBytes
    };
    s32 remaining;          // the bytes left at cur; -1 once a read found the stream at its end
    union {
        u8* next;           // the block the last refill handed over (UnpackBufferedStream's input)
        sptr nextPtr;       // the constructor, ReadBufferedStreamBytes
    };
    s32 nextCount;          // that block's bytes not yet taken
    s32 unpackFlags;        // the unpacker's flag byte, with the count of its items left above it
    s32 unpackCarry;        // the bytes a full window wrote past its end, moved to the next window's start
    LoadProgress* progress; // the load progress RefillBufferedStream reports to, 0 for none (the
                            //       constructor clears it; RunPendingWorldLoad sets its own)
    s32 fileHandle;         // a file stream's IOP file (CloseBufferedStream closes it when >= 0)
    s32 readDone;           // the bytes of the disc read in flight that have arrived
    s32 readSize;           // the bytes of the disc read in flight (0: none; CloseBufferedStream stops the disc read while one is)
    s32 bytesLeft;          // the bytes left of a sector stream (OpenBufferedSectorStream; ReduceBufferedStreamBytesLeft counts it down)
    s32 readStart;          // where in its chunk the last disc request began
    s32 sector;             // the first sector of the read in flight, or of the next read when none is (OpenBufferedSectorStream sets the first)
    s32 chunkCount;         // the chunks of its ring, two or more
    s32 filledChunks;       // the chunks requested and not yet consumed
    s32 readChunk;          // the chunk the reader is in
    s32 writeChunk;         // the chunk being filled; chunkCount - 1 at the start, so the first read fills chunk 0
    u8 reserved[4];

    BufferedStream(s32 size, u8* buffer, s32 flags);
    ~BufferedStream();
    void SetProgress(LoadProgress* p) { progress = p; }
};

#endif
