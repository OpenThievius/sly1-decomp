// SPDX-License-Identifier: CC0-1.0
// A double-buffered stream reader, set up by InitStreamReader(rec, buffer): it aligns
// the buffer address to 64 at 0x14, sets 0x04 to -1, clears the rest and returns rec: DestroyStreamReader, OpenSectorStreamRange, CloseStreamReader, StartChunkRead,
// IsReadPending, PollChunkRead and CommitChunk (placed_object.cpp) work on it, PlayMovie keeps one
// on its stack. Written for this project from what the game's code does. No code shows its size: the
// set-up and the views end at 0x2C.
#ifndef STREAM_READER_H
#define STREAM_READER_H

#include "common.h"

// StreamReader::sourceKind.
enum StreamSourceKind {
    STREAM_SOURCE_CLOSED = -1,
    STREAM_SOURCE_FILE = 0,  // through a file handle
    STREAM_SOURCE_DISC = 1,  // through a sector stream
};

struct StreamReader {
    s32 sourceKind;         // 0x00: StreamSourceKind: how the reader reads
    s32 fileHandle;         // 0x04: the file handle of kind 0 (ReadFile's); -1 at set-up and when closed
    s32 sector;             // 0x08: the next sector of kind 1 (StartLowLevelDiscReadUntilAccepted's), advanced by 1
                            //       per 2048 bytes read
    s32 pendingLength;      // 0x0C: bytes of the read in flight (at most 0x4000), 0 when none
    sptr pendingDest;       // 0x10: where that read lands: one of the buffer's two 0x4000-byte halves
    sptr buffer;            // 0x14: the buffer's address (the set-up argument aligned to 64)
    s32 readyLength;        // 0x18: bytes the last finished read delivered
    sptr readyStart;        // 0x1C: where they are (the buffer's first half, or the second)
    s32 usedLength;         // 0x20: how many of them have been consumed
    s32 remaining;          // 0x24: bytes still to read
    s32 total;              // 0x28: bytes to read in all (InitStreamReader, OpenSectorStream); never read
};

#endif
