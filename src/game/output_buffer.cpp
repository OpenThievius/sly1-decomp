// SPDX-License-Identifier: CC0-1.0
// The output buffer (output_buffer.h), a buffered writer into memory, a file or the debug print,
// from its constructors to FlushOutputBuffer.
#include "common.h"
#include "output_buffer.h"
#include "functions/formatted_output.h"
#include "functions/heap.h"
#include "functions/iop_file_client.h"
#include "functions/output_buffer.h"

// The size of the output buffer's staging area (AppendToOutputBuffer flushes when it holds this
// many bytes) and the most FlushOutputBuffer prints at once.
#define OUTPUT_BUFFER_STAGING_SIZE 0x400
#define OUTPUT_BUFFER_PRINT_PIECE 0x80

// A buffer that writes through the given handle, with no target memory.
OutputBuffer::OutputBuffer(s32 handle)
{
    this->handle = handle;
    target = NULL;
    capacity = 0;
    used = 0;
    count = 0;
    pending = 0;
}

// A buffer that writes into a memory target of the given capacity (no file handle, handle -1).
OutputBuffer::OutputBuffer(u8* target, s32 capacity)
{
    this->target = target;
    this->capacity = capacity;
    used = 0;
    handle = -1;
    count = 0;
    pending = 0;
}

OutputBuffer::~OutputBuffer()
{
    FlushOutputBuffer(this);
}

// Appends size bytes to an output buffer: straight into its target memory when it has one (up to
// its capacity), otherwise into its 0x400-byte staging area, flushing each time that fills. Gives
// back the count taken.
s32 AppendToOutputBuffer(OutputBuffer* self, void* src, s32 size)
{
    s32 length = size;
    s32 done = 0;

    // Into target memory: only what still fits. (A bug: the room left is subtracted from the
    // length where clamping the length to it was meant.)
    if (self->target != NULL && self->capacity != 0 && length != 0) {
        s32 room = self->capacity - self->used;
        if (room < length) {
            length -= room;
        }
    }
    if (length == 0) {
        return 0;
    }
    if (self->target != NULL) {
        CopyMemory(self->target + self->used, src, length);
        self->used += length;
        done = length;
    } else if (length > 0) {
        // Into the staging area, written out each time it fills.
        do {
            s32 room = OUTPUT_BUFFER_STAGING_SIZE - self->pending;
            s32 left = length - done;
            s32 take = (room < left) ? room : left;
            if (take != 0) {
                CopyMemory(self->buf + self->pending, (u8*)src + done, take);
                done += take;
                self->pending += take;
            }
            if (self->pending == OUTPUT_BUFFER_STAGING_SIZE) {
                FlushOutputBuffer(self);
            }
        } while (done < length);
    }
    self->count += done;
    return length;
}

// Writes the pending staged bytes out: to the debug print in 0x80-byte pieces when the buffer has
// no file handle, otherwise to its file; does nothing when it writes to a target memory.
void FlushOutputBuffer(OutputBuffer* self)
{
    u8 piece[0x90];
    s32 done;
    u8* read;
    s32 chunk;
    s32 left;

    if (self->pending == 0) {
        return;
    }
    if (self->target != NULL) {
        return;
    }
    // With no file, print in pieces of at most 0x80 bytes, each made a string.
    if (self->handle < 0) {
        read = self->buf;
        for (done = 0; done < self->pending; done += chunk) {
            left = self->pending - done;
            chunk = OUTPUT_BUFFER_PRINT_PIECE;
            if (left < OUTPUT_BUFFER_PRINT_PIECE) {
                chunk = left;
            }
            CopyMemory(piece, read, chunk);
            read += chunk;
            piece[chunk] = 0;
            PrintBuffered("%s", piece);
        }
    } else {
        WriteFile(self->handle, self->buf, self->pending);
    }
    self->pending = 0;
}
