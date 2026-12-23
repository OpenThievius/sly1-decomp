// SPDX-License-Identifier: CC0-1.0
// The output buffer, a buffered writer into memory, a file or the debug print.
#include "common.h"
#include "output_buffer.h"
#include "functions/formatted_output.h"
#include "functions/heap.h"
#include "functions/iop_file_client.h"
#include "functions/output_buffer.h"

// The most FlushOutputBuffer prints at once.
#define OUTPUT_BUFFER_PRINT_PIECE 0x80

// A buffer that writes to a file, or to the debug print when file is negative.
OutputBuffer::OutputBuffer(s32 file)
{
    this->file = file;
    target = NULL;
    capacity = 0;
    used = 0;
    count = 0;
    pending = 0;
}

// A buffer that writes into memory of the given capacity.
OutputBuffer::OutputBuffer(u8* target, s32 capacity)
{
    this->target = target;
    this->capacity = capacity;
    used = 0;
    file = -1;
    count = 0;
    pending = 0;
}

OutputBuffer::~OutputBuffer()
{
    FlushOutputBuffer(this);
}

// Appends size bytes to an output buffer: straight into its target memory when it has one,
// otherwise into its staging area, flushing each time that fills. Returns how many bytes it took.
s32 AppendToOutputBuffer(OutputBuffer* self, void* src, s32 size)
{
    s32 length = size;
    s32 done = 0;

    // Bug: this takes the room left off the length, instead of limiting the length to it.
    if (self->target && self->capacity != 0 && length != 0) {
        s32 room = self->capacity - self->used;
        if (room < length) {
            length -= room;
        }
    }
    if (length == 0) {
        return 0;
    }
    if (self->target) {
        CopyMemory(self->target + self->used, src, length);
        self->used += length;
        done = length;
    } else if (length > 0) {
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

// Writes the staged bytes out to the file, or to the debug print a piece at a time when there is
// none; does nothing for a buffer that writes into memory.
void FlushOutputBuffer(OutputBuffer* self)
{
    u8 piece[OUTPUT_BUFFER_PRINT_PIECE + 16];
    u8* read;
    s32 chunk;
    s32 left;

    if (self->pending == 0) {
        return;
    }
    if (self->target) {
        return;
    }
    if (self->file < 0) {
        read = self->buf;
        for (s32 done = 0; done < self->pending; done += chunk) {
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
        WriteFile(self->file, self->buf, self->pending);
    }
    self->pending = 0;
}
