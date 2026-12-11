// SPDX-License-Identifier: CC0-1.0
// The buffered stream reader, 0x137290 to 0x1385A0 (no .rodata, .data or .bss of its own): the
// stream's set-up, refills from sectors or a file, its LZ-style unpacking and the typed readers
// (bytes, words, floats, vectors, matrices, meshes, face trees, strings, blocks). Its start is
// binocucom.cpp's proved end; its end is not proved by retail, only by the change of role to
// the world's contact pairs (world_contacts.cpp): no function on either side reads .rodata or
// .data of its own, so the cut could lie from 0x138550 to 0x1385A0. The name is ours, after its
// role.
#include "common.h"
#include "game_clock.h"
#include "asm_func.h"
#include "list_iter.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "world_listed_object.h"
#include "effect_spawner.h"
#include "world.h"
#include "child_group_object.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "owned_record.h"
#include "object_message.h"
#include "globals.h"
#include "anim_curve.h"
#include "attachment.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "vu0.h"
#include "placed_object.h"
#include "collider.h"
#include "object_finder.h"
#include "mesh_collision.h"
#include "min_of.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/disc_access.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/iop_file_client.h"
#include "functions/object_gatherer.h"
#include "functions/point_graph.h"
#include "functions/screen_element.h"
#include "functions/text_format.h"
#include "functions/warp_menu.h"
#include "functions/font.h"

// Types other files define, named by the parameters of their functions declared here.
struct LoadProgress;

// A BufferedStream as RefillBufferedStreamFromSectors reads it (its own names for the same words:
// readPos and available are the stream's nextPtr and nextCount).
struct SectorStreamState {
    s32 flags;          // 0x00: BufferedStreamFlag
    s32 mode;
    u8* buffer;         // 0x08: the ring of chunks
    s32 bufferSize;     // 0x0C
    u8 pad10[0x10];
    u8* readPos;        // 0x20: where the reader is
    s32 available;      // 0x24: the bytes handed to the reader by the last refill
    u8 pad28[0x10];
    s32 readDone;       // 0x38: the bytes of the read in flight that have arrived
    s32 readSize;       // 0x3C: the bytes of the read in flight (0: none)
    s32 bytesLeft;      // 0x40: the bytes still to request from the disc
    s32 readStart;      // 0x44: where in its chunk the last (re)issued request began
    s32 sector;         // 0x48: the next sector to request
    s32 chunkCount;     // 0x4C
    s32 filledChunks;   // 0x50: chunks requested and not yet consumed
    s32 readChunk;      // 0x54: the chunk the reader is in
    s32 writeChunk;     // 0x58: the chunk being filled
};
typedef char check_SectorStreamState[sizeof(SectorStreamState) == 0x5C ? 1 : -1];

// A BufferedStream as RefillBufferedStreamFromFile reads it (fileLeft is the stream's bytesToRead,
// fillPtr and fillCount its nextPtr and nextCount).
struct FileStreamState { u8 pad0[8]; void* buffer; s32 bufferSize; u8 pad10[4]; s32 fileLeft; u8 pad18[8]; void* fillPtr; s32 fillCount; u8 pad28[0xC]; s32 fileHandle; };

// A plane of a tree read from the stream (the value list's, PlaneNode in value_list_object.cpp): its
// normal, its offset and the two sides' links, each a node index or a leaf mask (bit 31).
struct LinkedItem {
    u8 pad0[0x10];
    f32 offset;             // 0x10: the plane's offset along its normal (PlaneNode::offset)
    s32 linkA;
    s32 linkB;
    u8 pad1[0x20 - 0x1C];
};

// The 0x20-byte block ReadOptionalBufferedBlock reads.
struct OptionalBlock {
    s32 w[8];
};

extern "C" s32 StopDiscRead();
extern "C" s32 GetDiscReadPosition();
extern "C" s32 SyncDiscNCommand(s32 mode);
extern "C" s32 GetDiscError();
extern "C" void* CopyBytes(void* dst, const void* src, s32 n);
void UpdateLoadProgress(LoadProgress* self, s32 value);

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

// DestroyBufferedStream's flags: free the stream's own memory too.
#define BUFFERED_STREAM_DESTROY_FREE 1

#define BUFFERED_STREAM_ALIGN 0x40          // the buffer's start alignment
#define BUFFERED_STREAM_CHUNK_UNIT 0x100000 // a sector stream gets one ring chunk per MiB of buffer
#define BUFFERED_STREAM_MIN_CHUNKS 2
#define DISC_SECTOR_BYTES 0x800
#define BUFFERED_STREAM_REFILL_MAX 0x8000   // the most bytes one refill hands over

// The unpacker's window: 8 KiB of the scratchpad, with the overflow of a full window written past
// it and carried to the start of the next one.
#define UNPACK_WINDOW ((u8*)0x70000000)
#define UNPACK_WINDOW_OVERFLOW ((u8*)0x70002000)
#define UNPACK_WINDOW_BYTES 0x2000
#define UNPACK_WINDOW_MASK (UNPACK_WINDOW_BYTES - 1)
#define UNPACK_FLAG_BYTE_MARK 0xFF00    // eight 1 bits above a fresh flag byte count its items
#define UNPACK_FLAG_BYTE_LIVE 0x100     // still set while the flag byte has items left
#define UNPACK_FLAG_LITERAL 1
#define UNPACK_COPY_OFFSET_BITS 13      // a copy: 13 bits of window offset, 3 bits of length - 3
#define UNPACK_COPY_MIN_LENGTH 3

// A missing child of a face tree node, and a link of a plane tree that is a leaf mask.
#define FACE_TREE_NO_CHILD 0xFFFF
#define PLANE_LINK_LEAF 0x80000000

// The sectors that hold the given bytes.
static inline s32 SectorsFor(s32 bytes)
{
    return ((bytes + DISC_SECTOR_BYTES - 1) & -DISC_SECTOR_BYTES) / DISC_SECTOR_BYTES;
}

// Initializes a stream over a buffer of size bytes rounded up to a 0x40 boundary, with no
// mode, no data and the given flags.
BufferedStream* InitBufferedStream(BufferedStream* self, s32 size, u8* buffer, s32 flags)
{
    sptr align = ((sptr)buffer + BUFFERED_STREAM_ALIGN - 1) & -BUFFERED_STREAM_ALIGN;
    self->mode = BUFFERED_STREAM_MODE_CLOSED;
    self->flags = flags;
    self->nextPtr = 0;
    self->ptr = 0;
    self->nextCount = 0;
    self->remaining = 0;
    self->progress = 0;
    self->unpackFlags = 0;
    self->unpackCarry = 0;
    self->buffer = align;
    self->bufferSize = size - (align - (sptr)buffer);
    return self;
}

// Closes the stream and frees it when bit 0 of flags is set.
void DestroyBufferedStream(BufferedStream* self, s32 flags)
{
    CloseBufferedStream(self);
    if (flags & BUFFERED_STREAM_DESTROY_FREE) FreeObjectMemory(self);
}

// Sets the stream up to read size bytes from a disc sector: mode 1, nothing read yet, the reader at
// the buffer's start, and a ring of one chunk per MiB of buffer (at least 2). Always gives 1.
s32 OpenBufferedSectorStream(BufferedStream* stream, s32 sector, s32 size)
{
    stream->mode = BUFFERED_STREAM_MODE_SECTORS;
    stream->sector = sector;
    stream->totalSize = size;
    stream->bytesToRead = size;
    stream->bytesLeft = size;
    stream->nextPtr = stream->buffer;
    stream->readDone = 0;
    stream->readStart = 0;
    stream->readSize = 0;
    s32 megabytes = stream->bufferSize / BUFFERED_STREAM_CHUNK_UNIT;
    s32 chunks = BUFFERED_STREAM_MIN_CHUNKS;
    if (chunks < megabytes) chunks = megabytes;
    stream->filledChunks = 0;
    stream->readChunk = 0;
    stream->chunkCount = chunks;
    stream->writeChunk = chunks - 1;
    return 1;
}

// Sets the stream to read size bytes from memory at data (mode 2).
void OpenBufferedMemoryStream(BufferedStream* self, s32 size, u8* data) { self->remaining = size; self->cur = data; self->mode = BUFFERED_STREAM_MODE_MEMORY; }

// Opens a sector stream from a (sector, size) pair.
s32 OpenBufferedSectorStreamRange(BufferedStream* stream, KeyId* pair)
{
    return OpenBufferedSectorStream(stream, pair->first, pair->second);
}

// Closes the stream's file (mode 0) or stops the disc read it has in flight (mode 1), and clears
// its mode, pointers, counts and unpack state.
void CloseBufferedStream(BufferedStream* self)
{
    switch (self->mode) {
    case BUFFERED_STREAM_MODE_FILE:
        if (self->fileHandle >= 0) {
            CloseFile(self->fileHandle);
        }
        break;
    case BUFFERED_STREAM_MODE_SECTORS:
        if (self->readSize != 0) {
            if ((self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) != 0) {
                StopDiscRead();
            } else {
                CloseDiscStream();
            }
        }
        break;
    default:
        break;
    }
    self->mode = BUFFERED_STREAM_MODE_CLOSED;
    self->nextPtr = 0;
    self->ptr = 0;
    self->nextCount = 0;
    self->remaining = 0;
    self->unpackFlags = 0;
    self->unpackCarry = 0;
}

// Takes n off the bytes a sector stream still has to request, and gives what is left: the world
// load (ReadBufferedBlockHeader) stops the reads short of the level's image data this way when
// the same level loads again and that data is still in memory.
s32 ReduceBufferedStreamBytesLeft(BufferedStream* self, s32 n)
{
    return self->bytesLeft -= n;
}

// Starts reading len sectors from sector into dst, through the low-level or the stream reader as
// the stream's flag 2 says, retrying until the request is accepted.
struct SectorReadIssue {
    static void Read(SectorStreamState* self, s32 sector, s32 sectorCount, void* dst)
    {
        if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) StartLowLevelDiscReadUntilAccepted(sector, sectorCount, dst);
        else StartDiscReadUntilAccepted(sector, sectorCount, dst);
    }
};

// Refills a stream that reads the disc in whole sectors from a ring of chunks: moves the position
// past what was consumed, wraps it to the next chunk of the ring when it reaches the end of one,
// and requests the next sectors (the chunk size is the total divided by the chunk count, in
// 0x800-byte sectors).
void RefillBufferedStreamFromSectors(SectorStreamState* self)
{
    // Consume what was read; at the end of a chunk move on to the next chunk of the ring.
    self->readPos += self->available;
    self->available = 0;
    s32 chunkBytes = (self->bufferSize / self->chunkCount) & -DISC_SECTOR_BYTES;
    if (self->filledChunks > 0) {
        s32 chunk = self->readChunk + 1;
        if (self->readPos == self->buffer + chunk * chunkBytes) {
            chunk = chunk % self->chunkCount;
            self->filledChunks--;
            self->readChunk = chunk;
            self->readPos = chunk * chunkBytes + self->buffer;
        }
    }
    do {
        // The read in flight: note how far it got; once done, advance the sector, or reissue
        // the rest after an error.
        if (self->readSize > 0) {
            s32 arrived;
            if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) arrived = GetDiscReadPosition();
            else arrived = 0;
            arrived = MinOf::Of(arrived + self->readStart, self->readSize);
            if (self->readDone < arrived) {
                self->readDone = arrived;
            } else {
                s32 busy;
                if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) busy = SyncDiscNCommand(1);
                else busy = SyncDiscRead(1);
                if (busy == 0) {
                    s32 error;
                    if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) error = GetDiscError();
                    else error = GetDiscReadError();
                    if (error == 0) {
                        s32 readSize = self->readSize;
                        self->readDone = readSize;
                        self->sector += readSize / DISC_SECTOR_BYTES;
                        self->bytesLeft -= readSize;
                        self->readSize = 0;
                        self->readStart = 0;
                    } else {
                        s32 readDone = self->readDone;
                        u8* dst = self->buffer + self->writeChunk * chunkBytes + readDone;
                        s32 sectorCount = SectorsFor(self->readSize - readDone);
                        self->readStart = readDone;
                        s32 sector = self->sector + readDone / DISC_SECTOR_BYTES;
                        SectorReadIssue::Read(self, sector, sectorCount, dst);
                    }
                }
            }
        }
        s32 filledChunks = self->filledChunks;
        // A free chunk and data left: start reading into it.
        if (filledChunks < self->chunkCount && self->readSize == 0 && self->bytesLeft > 0) {
            s32 readSize = MinOf::Of(self->bytesLeft, chunkBytes);
            self->readDone = 0;
            self->readSize = readSize;
            s32 chunk = (self->writeChunk + 1) % self->chunkCount;
            self->filledChunks = filledChunks + 1;
            s32 sectorCount = SectorsFor(readSize);
            u8* dst = self->buffer + chunk * chunkBytes;
            s32 sector = self->sector;
            self->writeChunk = chunk;
            SectorReadIssue::Read(self, sector, sectorCount, dst);
        }
        // What can be consumed now: the rest of the current chunk (only what has arrived while it
        // is the one being read), at most BUFFERED_STREAM_REFILL_MAX bytes.
        if (self->filledChunks == 0) {
            self->available = 0;
        } else {
            s32 singleBuffer = 1; // only the chunk being read is queued: it may still be loading
            s32 limit = chunkBytes;
            if (self->filledChunks == singleBuffer) limit = self->readDone;
            s32 unread = limit - (self->readPos - (self->buffer + self->readChunk * chunkBytes));
            self->available = MinOf::Of(unread, BUFFERED_STREAM_REFILL_MAX);
        }
    } while (self->available == 0 && self->bytesLeft > 0);
}

// Reads the next piece of the file (at most 0x8000 bytes, and no more than is left) into the
// stream's buffer.
void RefillBufferedStreamFromFile(FileStreamState* self)
{
    s32 size = self->bufferSize;
    s32 limit = self->fileLeft;
    self->fillPtr = self->buffer;
    size = (size > BUFFERED_STREAM_REFILL_MAX) ? MinOf::Of(BUFFERED_STREAM_REFILL_MAX, limit) : MinOf::Of(size, limit);
    self->fillCount = ReadFile(self->fileHandle, self->fillPtr, size);
}

// The larger of two counts.
struct MaxOf { static s32 Of(s32 a, s32 b) { return a < b ? b : a; } };

// Refills the stream's buffer from its file or from its sectors (by mode), lowers the count of
// bytes still to read and reports the load progress.
void RefillBufferedStream(BufferedStream* self)
{
    switch (self->mode) {
    case BUFFERED_STREAM_MODE_FILE: RefillBufferedStreamFromFile((FileStreamState*)self); break;
    case BUFFERED_STREAM_MODE_SECTORS: RefillBufferedStreamFromSectors((SectorStreamState*)self); break;
    }
    s32 toRead = self->bytesToRead - self->nextCount;
    toRead = MaxOf::Of(0, toRead);
    self->bytesToRead = toRead;
    if (self->progress) UpdateLoadProgress((LoadProgress*)self->progress, toRead);
}

// Decompresses the next block of the stream into the scratchpad window (UNPACK_WINDOW_BYTES at a
// time): a flag byte per eight items says whether each is a literal byte or a back-reference copy,
// in the manner of an LZ scheme; the bytes left over at the end are carried to the next call.
void UnpackBufferedStream(BufferedStream* stream)
{
    u8* window = UNPACK_WINDOW;
    s32 pos = 0;
    s32 inputLeft = stream->nextCount;
    u8* input = stream->next;
    s32 flags = stream->unpackFlags;
    s32 windowOpen;
    s32 carry = stream->unpackCarry;
    // The bytes carried over from the last call open the window.
    if (carry > 0) {
        CopyBytes(UNPACK_WINDOW, UNPACK_WINDOW_OVERFLOW, carry);
        pos = stream->unpackCarry;
    }
    while ((windowOpen = pos < UNPACK_WINDOW_BYTES) != 0) {
        // A new flag byte every eight items (the high bits count them).
        flags >>= 1;
        if (!(flags & UNPACK_FLAG_BYTE_LIVE)) {
            if (--inputLeft < 0) {
                RefillBufferedStream(stream);
                if (stream->nextCount <= 0) break;
                input = stream->next;
                inputLeft = stream->nextCount - 1;
            }
            flags = *input++ + UNPACK_FLAG_BYTE_MARK;
        }
        // Each input byte is counted off, refilling the buffer when it is used up.
        if (--inputLeft < 0) {
            RefillBufferedStream(stream);
            if (stream->nextCount <= 0) break;
            input = stream->next;
            inputLeft = stream->nextCount - 1;
        }
        s32 low = *input++;
        // A literal byte, or a copy of 3 to 10 bytes from earlier in the 8 KiB window.
        if (flags & UNPACK_FLAG_LITERAL) {
            window[pos++] = low;
        } else {
            // (The copy's second byte is taken without checking for the end of the stream.)
            if (--inputLeft < 0) {
                RefillBufferedStream(stream);
                input = stream->next;
                inputLeft = stream->nextCount - 1;
            }
            u32 copy = low + (*input++ << 8);
            s32 copiesLeft = ((s32)copy >> UNPACK_COPY_OFFSET_BITS) + UNPACK_COPY_MIN_LENGTH - 1;
            s32 src = copy & UNPACK_WINDOW_MASK;
            for (; copiesLeft >= 0; copiesLeft--) {
                window[pos++] = window[src++ & UNPACK_WINDOW_MASK];
            }
        }
    }
    stream->cur = window;
    // A full window leaves its overflow to carry into the next call.
    if (windowOpen == 0) {
        stream->remaining = UNPACK_WINDOW_BYTES;
        stream->unpackCarry = pos - UNPACK_WINDOW_BYTES;
    } else {
        stream->remaining = pos;
        stream->unpackCarry = 0;
    }
    stream->next = input;
    stream->nextCount = inputLeft;
    stream->unpackFlags = flags;
}

// Reads the given number of bytes from the stream into out, refilling the buffer (by unpacking or
// reading the next block) whenever it runs dry. Does nothing for a stream in an error state.
void ReadBufferedStreamBytes(BufferedStream* self, s32 bytes, void* out)
{
    u8* dst = (u8*)out;
    if (self->remaining < 0) {
        return;
    }
    if (bytes <= 0) {
        return;
    }
    do {
        s32 buffered = self->remaining;
        // Buffer empty: unpack or read the next block; nothing more ends the stream.
        if (buffered == 0) {
            if (self->flags & BUFFERED_STREAM_FLAG_PACKED) {
                UnpackBufferedStream(self);
            } else {
                RefillBufferedStream(self);
                s32 arrived = self->nextCount;
                sptr start = self->nextPtr;
                self->remaining = arrived;
                self->ptr = start;
                self->nextPtr = start + arrived;
                self->nextCount = 0;
            }
            buffered = self->remaining;
            if (buffered == 0) {
                self->remaining = -1;
                return;
            }
        }
        s32 chunk;
        if (bytes < buffered) {
            chunk = bytes;
        } else {
            chunk = buffered;
        }
        if (dst != 0) {
            CopyMemory(dst, (void*)self->ptr, chunk);
            dst += chunk;
        }
        bytes -= chunk;
        self->ptr += chunk;
        self->remaining -= chunk;
    } while (bytes > 0);
}

// Skips ahead to the next multiple of alignment in the stream's position, reducing the bytes
// remaining by the same amount.
void AlignBufferedStreamPosition(BufferedStream* self, s32 alignment)
{
    sptr head = self->ptr;
    // (head + alignment - 1) & -alignment, from the byte before head.
    sptr lastByte = head - 1;
    sptr aligned = (lastByte + alignment) & -alignment;
    s32 skipped = aligned - head;
    self->ptr = aligned;
    self->remaining -= skipped;
}

// Reads one unsigned byte from the stream.
s32 ReadBufferedU8(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 1) {
        u8* bytes = self->cur;
        s32 value = bytes[0];
        self->cur = bytes + 1;
        self->remaining = count - 1;
        return value;
    }
    u8 value;
    ReadBufferedStreamBytes(self, 1, &value);
    return value;
}

// Reads a little-endian 16-bit unsigned value from the stream.
u16 ReadBufferedU16(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 2) {
        u8* bytes = self->cur;
        s32 value = bytes[0] | (bytes[1] << 8);
        self->cur = bytes + 2;
        self->remaining = count - 2;
        return value;
    }
    u16 value;
    ReadBufferedStreamBytes(self, 2, &value);
    return value;
}

// Reads a little-endian 32-bit unsigned value from the stream.
u32 ReadBufferedU32(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 4) {
        u8* bytes = self->cur;
        u32 value = bytes[0] + (bytes[1] << 8) + (bytes[2] << 16) + (bytes[3] << 24);
        self->cur = bytes + 4;
        self->remaining = count - 4;
        return value;
    }
    u32 value;
    ReadBufferedStreamBytes(self, 4, &value);
    return value;
}

LINKER_REMNANT(func_00137CB8);

// Reads one signed byte from the stream.
s32 ReadBufferedS8(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 1) {
        u8* bytes = self->cur;
        s32 value = (s8)bytes[0];
        self->cur = bytes + 1;
        self->remaining = count - 1;
        return value;
    }
    s8 value;
    ReadBufferedStreamBytes(self, 1, &value);
    return value;
}

// Reads a little-endian 16-bit signed value from the stream.
s32 ReadBufferedS16(BufferedStream* self)
{
    if (self->remaining >= 2) {
        u8* bytes = self->cur;
        u8 low = bytes[0];
        s32 high = bytes[1];
        self->cur = bytes + 2;
        self->remaining -= 2;
        return low | ((s16)(high << 8));
    }
    s16 value;
    ReadBufferedStreamBytes(self, 2, &value);
    return value;
}

// Reads a little-endian 32-bit signed value from the stream.
s32 ReadBufferedS32(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 4) {
        u8* bytes = self->cur;
        s32 value = bytes[0] + (bytes[1] << 8) + (bytes[2] << 16) + ((s8)bytes[3] << 24);
        self->cur = bytes + 4;
        self->remaining = count - 4;
        return value;
    }
    s32 value;
    ReadBufferedStreamBytes(self, 4, &value);
    return value;
}

LINKER_REMNANT(func_00137DF0);

// Reads a little-endian float from the stream.
f32 ReadBufferedFloat(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 4) {
        u8* bytes = self->cur;
        u32 bits = bytes[0] + (bytes[1] << 8) + (bytes[2] << 16) + (bytes[3] << 24);
        self->cur = bytes + 4;
        self->remaining = count - 4;
        return *(f32*)&bits;
    }
    f32 value;
    ReadBufferedStreamBytes(self, 4, &value);
    return value;
}

// Reads a vector of three floats (12 bytes) from the stream.
void ReadBufferedVector3(BufferedStream* self, void* out)
{
    ReadBufferedStreamBytes(self, 12, out);
}

// Reads a vector of four floats (16 bytes) from the stream.
void ReadBufferedVector4(BufferedStream* self, void* out) { ReadBufferedStreamBytes(self, 0x10, out); }

// Reads a 3x3 rotation stored as three 12-byte rows into rows of 16 bytes.
void ReadBufferedRotation3(BufferedStream* self, void* out)
{
    Vec4* rows = (Vec4*)out;
    ReadBufferedStreamBytes(self, 12, &rows[0]);
    ReadBufferedStreamBytes(self, 12, &rows[1]);
    ReadBufferedStreamBytes(self, 12, &rows[2]);
}

// Reads a 4x4 matrix stored as four 12-byte rows into rows of 16 bytes, setting the fourth
// column to (0, 0, 0, 1).
void ReadBufferedMatrix4(BufferedStream* self, void* out)
{
    Vec4* rows = (Vec4*)out;
    Vec4* row1 = rows + 1;
    Vec4* row2 = rows + 2;
    Vec4* row3 = rows + 3;

    ReadBufferedStreamBytes(self, 12, rows);
    ReadBufferedStreamBytes(self, 12, row1);
    ReadBufferedStreamBytes(self, 12, row2);
    ReadBufferedStreamBytes(self, 12, row3);
    rows->w = 0.0f;
    row1->w = 0.0f;
    row2->w = 0.0f;
    row3->w = 1.0f;
}

// Reads a collision mesh from the stream: the radius, the vertices (16 bytes each), then the faces
// (32 bytes each) with their points and words, and the edge data.
void ReadMeshFromStream(BufferedStream* in, CollisionMesh* mesh)
{
    // The vertices.
    s32 vert = 0;
    mesh->radius = ReadBufferedFloat(in);
    s32 vertCount = ReadBufferedU16(in);
    mesh->vertCount = vertCount;
    mesh->verts = (Vec4*)AllocateFrontMemory(vertCount * sizeof(Vec4));
    while (vert < mesh->vertCount) {
        ReadBufferedVector3(in, mesh->verts + vert);
        vert++;
    }
    // The faces: three vertex indices give each its plane; then its bounding sphere's radius and
    // center and its edges, each edge also linked into the list of the face across it.
    s32 face = 0;
    s32 faceCount = ReadBufferedU16(in);
    mesh->faceCount = faceCount;
    mesh->faces = (MeshFace*)AllocateZeroedFrontMemory(faceCount * sizeof(MeshFace));
    mesh->faceCenters = (Vec4*)AllocateFrontMemory(mesh->faceCount * sizeof(Vec4));
    mesh->faceRadii = (f32*)AllocateFrontMemory(mesh->faceCount * sizeof(f32));
    s32 edgeCount = ReadBufferedU16(in);
    mesh->edgeCount = edgeCount;
    void* edges = AllocateZeroedFrontMemory(edgeCount * sizeof(MeshEdge));
    mesh->edges = (MeshEdge*)edges;
    MeshEdge* nextEdge = (MeshEdge*)edges;
    while (face < mesh->faceCount) {
        MeshFace* thisFace = mesh->faces + face;
        s32 edge = 0;
        s32 corner[3];
        corner[0] = ReadBufferedU16(in);
        corner[1] = ReadBufferedU16(in);
        corner[2] = ReadBufferedU16(in);
        // The plane: the unit normal of the two sides from the first corner, and its distance.
        Vec4 side1;
        Vec4 side2;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(mesh->verts[corner[1]]), Vu0::Q(mesh->verts[corner[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(mesh->verts[corner[2]]), Vu0::Q(mesh->verts[corner[0]]));
        u128 normal = Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2));
        u128 unit = Vu0::DivX(normal, Vu0::Length(normal));
        Vu0::Q(thisFace->normal) = unit;
        thisFace->ref = corner[0];
        Vu0::StoreX(thisFace->dist, Vu0::Dot(unit, Vu0::Q(mesh->verts[thisFace->ref])));
        mesh->faceRadii[face] = ReadBufferedFloat(in);
        ReadBufferedVector3(in, mesh->faceCenters + face);
        s32 faceEdges = ReadBufferedU8(in);
        while (edge < faceEdges) {
            MeshEdge* e = nextEdge;
            nextEdge = e + 1;
            e->v[0] = ReadBufferedU16(in);
            e->v[1] = ReadBufferedU16(in);
            e->face[0] = face;
            e->face[1] = ReadBufferedU16(in);
            if (edge == 0) {
                thisFace->edges = e;
            } else {
                e[-1].next = e;
            }
            MeshFace* across = mesh->faces + e->face[1];
            edge++;
            e->link = across->acrossEdges;
            across->acrossEdges = e;
        }
        face++;
    }
}

// Reads a face tree (a binary tree over a mesh's faces) from the stream: the counts, then for each
// node the face and the two child indexes (FACE_TREE_NO_CHILD for none), linked to the nodes and
// faces by pointer.
void ReadFaceTree(BufferedStream* self, CollisionMesh* mesh, MeshTree* out)
{
    s32 count = ReadBufferedU16(self);
    out->count = count;
    s32 count2 = ReadBufferedU16(self);
    out->cutNodeCapacity = count2;
    out->nodes = (FaceTreeNode*)AllocateZeroedFrontMemory(sizeof(FaceTreeNode) * out->count);
    for (s32 i = 0; i < out->count; i++) {
        FaceTreeNode* node = out->nodes + i;
        s32 face = ReadBufferedU16(self);
        node->face = mesh->faces + face;
        s32 back = ReadBufferedU16(self);
        if ((back & 0xFFFF) != FACE_TREE_NO_CHILD) {
            node->back = out->nodes + back;
        }
        s32 front = ReadBufferedU16(self);
        if ((front & 0xFFFF) != FACE_TREE_NO_CHILD) {
            node->front = out->nodes + front;
        }
    }
}

// Reads an array of plane nodes (32 bytes each) from the stream: a count, then each one's normal,
// offset and two link words; a link with PLANE_LINK_LEAF set is kept as a leaf mask, otherwise it
// is an index turned into a pointer into the same array.
void ReadLinkedItemArray(BufferedStream* src, s32* count, LinkedItem** out)
{
    s32 itemCount = ReadBufferedU16(src);
    *count = itemCount;
    *out = (LinkedItem*)AllocateZeroedFrontMemory(itemCount * sizeof(LinkedItem));

    for (s32 i = 0; i < *count; i++) {
        LinkedItem* item = &(*out)[i];
        ReadBufferedVector3(src, item);
        item->offset = ReadBufferedFloat(src);

        s32 link = ReadBufferedU32(src);
        if ((link & PLANE_LINK_LEAF) != 0) {
            item->linkA = link;
        } else {
            item->linkA = (s32)((*out) + link);
        }
        link = ReadBufferedU32(src);
        if ((link & PLANE_LINK_LEAF) != 0) {
            item->linkB = link;
        } else {
            item->linkB = (s32)((*out) + link);
        }
    }
}

// Reads a 16-bit length and that many bytes into freshly allocated front memory, zero-
// terminated, and gives its address through *out.
void ReadBufferedString(BufferedStream* self, u8** out)
{
    s32 size = ReadBufferedU16(self);
    u8* buffer = (u8*)AllocateFrontMemory(size + 1);
    ReadBufferedStreamBytes(self, size, buffer);
    buffer[size] = 0;
    *out = buffer;
}

LINKER_REMNANT(func_00138510);

// Skips a block stored as a 16-bit length followed by that many bytes.
void SkipBufferedBlock(BufferedStream* self)
{
    s32 length = ReadBufferedU16(self);
    ReadBufferedStreamBytes(self, length, 0);
}

#ifdef VERSION_EU
// Only in PAL: reads a 16-bit count and that many halfwords into freshly allocated front memory,
// zero-terminated, and gives its address through *out.
void ReadBufferedWideString(BufferedStream* self, void** out)
{
    s32 count = ReadBufferedU16(self);
    u16* text = (u16*)AllocateFrontMemory((count + 1) * sizeof(u16));
    ReadBufferedStreamBytes(self, count * sizeof(u16), text);
    text[count] = 0;
    *out = text;
}

LINKER_REMNANT(func_eu_00138840);
#endif

// Reads a 0x20-byte block and gives a copy of it in front memory through *out, or 0 when its
// two key words (1 and 7) are equal, which marks it as absent.
void ReadOptionalBufferedBlock(BufferedStream* self, u8** out)
{
    OptionalBlock block;
    ReadBufferedStreamBytes(self, sizeof(block), &block);
    if (block.w[1] != block.w[7]) {
        *out = (u8*)CopyToFrontMemory(sizeof(block), &block);
    } else {
        *out = 0;
    }
}
