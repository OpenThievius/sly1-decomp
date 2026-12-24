// SPDX-License-Identifier: CC0-1.0
// The stream reader (stream_reader.h), which reads a file or a part of the disc ahead of its use.
// No stream is opened over a file handle (STREAM_SOURCE_FILE).
#include "common.h"
#include "scalar_math.h"
#include "functions/disc_access.h"
#include "functions/iop_file_client.h"
#include "stream_reader.h"
#include "file_control.h"
#include "disc_file_range.h"
#include "functions/cdvd.h"
#include "functions/stream_reader.h"
#include "disc_sync.h"

#define STREAM_CHUNK_SIZE 0x4000        // one half of the reader's double buffer
#define STREAM_BUFFER_ALIGNMENT 64      // of the buffer, which the reads fill by DMA

// Sets up a reader over memory of two chunks, and STREAM_BUFFER_ALIGNMENT - 1 bytes to align them. sourceKind is not
// set before a stream is opened. Closing before that is harmless: there is no handle and no read under way.
StreamReader::StreamReader(u8* memory)
{
    sector = 0;
    buffer = (u8*)ALIGN_UP((sptr)memory, STREAM_BUFFER_ALIGNMENT);
    fileHandle = -1;
    pendingDest = NULL;
    readyStart = NULL;
    total = 0;
    remaining = 0;
    pendingLength = 0;
    usedLength = 0;
    readyLength = 0;
}

StreamReader::~StreamReader()
{
    CloseStreamReader(this);
}

// Opens a stream over a file of the disc.
s32 OpenSectorStreamRange(StreamReader* self, DiscFileRange* range)
{
    return OpenSectorStream(self, range->sector, range->size);
}

// Opens a stream of size bytes of disc data from a sector and starts reading; always true.
s32 OpenSectorStream(StreamReader* self, s32 sector, s32 size)
{
    self->sector = sector;
    self->total = size;
    self->remaining = size;
    self->sourceKind = STREAM_SOURCE_DISC;
    self->readyStart = self->buffer;
    self->readyLength = 0;
    self->usedLength = 0;
    StartChunkRead(self);
    return 1;
}

// Closes the stream, waiting for a disc read under way.
void CloseStreamReader(StreamReader* self)
{
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        if (self->fileHandle >= 0) {
            CloseFile(self->fileHandle);
        }
        self->fileHandle = -1;
        break;
    case STREAM_SOURCE_DISC:
        if (IsReadPending(self)) {
            SyncDiscNCommand(DISC_SYNC_WAIT); // wait for the read in flight
            CommitChunk(self);
        }
        self->sector = 0;
        break;
    }
    self->sourceKind = STREAM_SOURCE_CLOSED;
}

// Starts reading the next chunk into the half of the buffer that is not in use, unless a read is
// under way or nothing is left.
void StartChunkRead(StreamReader* self)
{
    if (IsReadPending(self) || !self->remaining) {
        return;
    }
    s32 length = MinInt(self->remaining, STREAM_CHUNK_SIZE);
    u8* dest = self->buffer;
    if (self->readyStart == dest) {
        dest += STREAM_CHUNK_SIZE;
    }
    self->pendingLength = length;
    self->pendingDest = dest;
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        ReadFile(self->fileHandle, dest, length);
        break;
    case STREAM_SOURCE_DISC:
        // Whole sectors
        StartLowLevelDiscReadUntilAccepted(self->sector, (u32)(length + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE, dest);
        break;
    }
}

// Whether a chunk is being read.
s32 IsReadPending(StreamReader* self)
{
    return self->pendingLength != 0;
}

// Whether the chunk being read has arrived, once the last one is used up. A read that failed is
// dropped, to be started again.
s32 PollChunkRead(StreamReader* self)
{
    s32 ready = 0;
    s32 failed = 0;
    if (self->readyLength == self->usedLength && IsReadPending(self)) {
        switch (self->sourceKind) {
        case STREAM_SOURCE_FILE: {
            u32 pending;
            failed = ControlFile(self->fileHandle, FILE_CONTROL_PENDING, &pending);
            ready = pending == 0;
            break;
        }
        case STREAM_SOURCE_DISC:
            ready = SyncDiscNCommand(DISC_SYNC_POLL) == 0;
            if (ready) {
                failed = GetDiscError();
            }
            break;
        }
    }
    if (failed) {
        self->pendingLength = 0;
        self->pendingDest = NULL;
        ready = 0;
    }
    return ready;
}

// Makes the chunk that has arrived the ready one.
void CommitChunk(StreamReader* self)
{
    if (!PollChunkRead(self)) {
        return;
    }
    if (self->sourceKind == STREAM_SOURCE_DISC) {
        self->sector += self->pendingLength / DISC_SECTOR_SIZE;
    }
    self->remaining -= self->pendingLength;
    self->readyLength = self->pendingLength;
    self->readyStart = self->pendingDest;
    self->pendingLength = 0;
    self->pendingDest = NULL;
    self->usedLength = 0;
}

// Keeps the stream going: takes the chunk that has arrived and starts the next one (for a file,
// starts first and then takes).
void PumpStreamReader(StreamReader* self)
{
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        StartChunkRead(self);
        CommitChunk(self);
        break;
    case STREAM_SOURCE_DISC:
        CommitChunk(self);
        StartChunkRead(self);
        break;
    }
}

// Marks count more bytes of the ready chunk as used.
void ConsumeStreamBytes(StreamReader* self, s32 count)
{
    self->usedLength += count;
}
