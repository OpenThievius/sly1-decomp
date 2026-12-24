// SPDX-License-Identifier: CC0-1.0
// A stream read front to back through a buffer: the level files and the memory card's files. It
// reads from one of three sources (BufferedStreamMode): a block in memory, read in place; whole
// disc sectors, read ahead into a ring of chunks with one disc read in flight at a time; or a file
// open through the IOP, which the game never uses. A refill hands the reader a block (next, nextCount); a packed stream
// unpacks it into a window on the scratchpad first (UnpackBufferedStream). The readers
// (ReadStreamU8 .. ReadStreamFloat, ReadStreamBytes) take their bytes from cur.
#ifndef BUFFERED_STREAM_H
#define BUFFERED_STREAM_H

#include "common.h"
#include "functions/load_progress.h"

struct LoadProgress;    // load_progress.h

// What a stream reads from (BufferedStream::mode).
enum BufferedStreamMode {
    BUFFERED_STREAM_MODE_CLOSED = -1,
    BUFFERED_STREAM_MODE_FILE = 0,      // a file open through the IOP (fileHandle); unused
    BUFFERED_STREAM_MODE_SECTORS = 1,   // whole disc sectors into a ring of chunks
    BUFFERED_STREAM_MODE_MEMORY = 2,    // a block already in memory
};

// BufferedStream::flags.
enum BufferedStreamFlag {
    BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC = 2,    // read the disc through the low-level reader
    BUFFERED_STREAM_FLAG_PACKED = 4,            // the data is packed (UnpackBufferedStream)
};

struct BufferedStream {
    s32 flags;              // BufferedStreamFlag bits
    s32 mode;               // BufferedStreamMode
    u8* buffer;             // the ring of chunks, or the block a file is read into; aligned
    s32 bufferSize;         // the bytes from there to the buffer's end
    s32 totalSize;          // the size of the whole sector range
    s32 bytesToRead;        // the bytes not yet handed to the reader (RefillBufferedStream counts them down)
    u8* cur;                // the next byte to read
    s32 remaining;          // the bytes left at cur; -1 once a read found the stream at its end
    u8* next;               // the next byte to take of the block the last refill handed over
    s32 nextCount;          // the bytes of it not yet taken
    s32 unpackFlags;        // the unpacker's flag byte, with the count of its items left above it
    s32 unpackCarry;        // the bytes a full window wrote past its end, moved to the next window's start
    LoadProgress* progress; // the loading bar RefillBufferedStream reports to, or null
    s32 fileHandle;         // a file stream's IOP file
    s32 readDone;           // the bytes of the disc read in flight that have arrived
    s32 readSize;           // the bytes of the disc read in flight, 0 for none
    s32 bytesLeft;          // the bytes of a sector stream not yet read from the disc
    s32 readStart;          // where in its chunk the disc read in flight began (past 0 after an error)
    s32 sector;             // the first sector of the read in flight, or of the next read when none is
    s32 chunkCount;         // the chunks of the ring, two or more
    s32 filledChunks;       // the chunks requested and not yet consumed
    s32 readChunk;          // the chunk the reader is in
    s32 writeChunk;         // the chunk being filled
    u8 reserved[4];

    BufferedStream(s32 size, u8* buffer, s32 flags);
    ~BufferedStream();
    void SetProgress(LoadProgress* p) { progress = p; }

    void BeginProgress()
    {
        if (progress) {
            BeginLoadProgress(progress);
        }
    }

    void EndProgress()
    {
        if (progress) {
            EndLoadProgress(progress);
        }
    }
};

#endif
