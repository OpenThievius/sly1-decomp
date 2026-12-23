// SPDX-License-Identifier: CC0-1.0
// A stream read in chunks into a double buffer: while the reader's owner uses one half, the next chunk is
// read into the other. PlayMovie reads its movies through one.
#ifndef STREAM_READER_H
#define STREAM_READER_H

#include "common.h"

// Where the stream comes from.
enum StreamSourceKind {
    STREAM_SOURCE_CLOSED = -1,
    STREAM_SOURCE_FILE = 0,  // a file handle; no stream is opened over one
    STREAM_SOURCE_DISC = 1,  // sectors of the disc
};

struct StreamReader {
    s32 sourceKind;         // a StreamSourceKind, not set until a stream is opened
    s32 fileHandle;         // of a file; -1 for none
    s32 sector;             // the next sector to read from the disc
    s32 pendingLength;      // the bytes of the read under way; 0 for none
    u8* pendingDest;        // the half of the buffer it reads into
    u8* buffer;             // the buffer: two chunks, 64-aligned
    s32 readyLength;        // the bytes of the chunk ready for use
    u8* readyStart;         // the half it is in
    s32 usedLength;         // how many of its bytes have been used
    s32 remaining;          // the bytes still to read
    s32 total;              // the stream's length; unused

    StreamReader(u8* memory);
    ~StreamReader();
};

#endif
