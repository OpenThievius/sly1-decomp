// SPDX-License-Identifier: CC0-1.0
// The file from 0x1D7100 to 0x1D73A8 (its .rodata from 0x24DC90): the output buffer
// (output_buffer.h), a buffered writer into memory, a file or the debug print. Both edges are
// choices: retail shows no file edge from player_contact.cpp's start (0x1D62E0) to
// path_follower_helpers.cpp (0x1D8E40). The explosive hat's last data is read by
// StepExplosiveHat, which ends at 0x1D7018, and the path follower's first by InitPathFollower
// at 0x1D73A8; the buffer's one datum, the "%s" FlushOutputBuffer prints with (0x24DC90), comes
// before the path follower's .rodata (0x24DC94), so the buffer could belong to either neighbor's
// file. It is cut by role (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"), from
// InitOutputBuffer to FlushOutputBuffer. Its name is ours, after the type. Written for this
// project from what retail's code does.
#include "common.h"
#include "output_buffer.h"
#include "functions/formatted_output.h"
#include "functions/heap.h"
#include "functions/iop_file_client.h"
#include "functions/output_buffer.h"

// The output buffer's staging area (AppendToOutputBuffer flushes when it holds this many bytes;
// the struct declares only the first 0x80) and the most FlushOutputBuffer prints at once.
#define OUTPUT_BUFFER_STAGING_SIZE 0x400
#define OUTPUT_BUFFER_PRINT_PIECE 0x80

// Sets the buffer up to write through the given handle, with no target memory; gives the buffer
// back.
OutputBuffer* InitOutputBuffer(OutputBuffer* self, s32 handle)
{
    self->handle = handle;
    self->targetWord = 0;
    self->capacity = 0;
    self->used = 0;
    self->count = 0;
    self->pending = 0;
    return self;
}

// Sets the buffer up to write into a memory target of the given capacity (no file handle, handle
// -1); gives the buffer back.
OutputBuffer* InitStringOutputBuffer(OutputBuffer* self, u8* target, s32 capacity) { self->target = target; self->capacity = capacity; self->used = 0; self->handle = -1; self->count = 0; self->pending = 0; return self; }

// Flushes the buffer, and frees its memory when bit 0 of the flags is set (the delete form of the
// destructor).
void DestroyOutputBuffer(OutputBuffer* self, s32 flags)
{
    FlushOutputBuffer(self);
    if (flags & 1) FreeObjectMemory(self);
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
    if (self->target != 0 && self->capacity != 0 && length != 0) {
        s32 room = self->capacity - self->used;
        if (room < length) {
            length -= room;
        }
    }
    if (length == 0) {
        return 0;
    }
    if (self->target != 0) {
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
    if (self->targetWord != 0) {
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
