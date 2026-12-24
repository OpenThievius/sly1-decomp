// SPDX-License-Identifier: CC0-1.0
// The buffered stream: opening and refilling it, unpacking it, and the readers that take values, strings
// and the level's collision data from it.
#include "common.h"
#include "buffered_stream.h"
#include "disc_file_range.h"
#include "vu0.h"
#include "placed_object.h"
#include "shapes.h"
#include "collider.h"
#include "mesh_collision.h"
#include "scalar_math.h"
#include "plane_node.h"
#include "disc_file_key.h"
#include "disc_sync.h"
#include "ee_registers.h"
#include "float_bits.h"
#include "functions/buffered_stream.h"
#include "functions/disc_access.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/iop_file_client.h"
#include "functions/load_progress.h"
#include "functions/cdvd.h"
#include "functions/memory_copy.h"

#define BUFFERED_STREAM_ALIGNMENT 64
#define BUFFERED_STREAM_CHUNK_UNIT 0x100000 // a sector stream has a chunk for each MiB of its buffer
#define BUFFERED_STREAM_MIN_CHUNKS 2
#define BUFFERED_STREAM_REFILL_MAX 0x8000   // the most bytes a refill hands over

// A packed stream is unpacked into this window on the scratchpad, one window full at a time.
#define UNPACK_WINDOW ((u8*)EE_SCRATCHPAD)
#define UNPACK_WINDOW_BYTES 0x2000
#define UNPACK_WINDOW_MASK (UNPACK_WINDOW_BYTES - 1)
// Its data is a flag byte, a bit for each of the eight items that follow it: a literal byte, or two
// bytes that name an earlier place in the window and how many bytes to copy from there. The flag byte
// is shifted out under eight 1 bits that count its items.
#define UNPACK_FLAG_BYTE_MARK 0xFF00
#define UNPACK_FLAG_BYTE_LIVE 0x100
#define UNPACK_FLAG_LITERAL 1
#define UNPACK_COPY_OFFSET_BITS 13      // the length, less the shortest, is in the bits above
#define UNPACK_COPY_MIN_LENGTH 3

#define FACE_TREE_NO_CHILD 0xFFFF       // a face tree node's missing child
#define PLANE_LINK_LEAF 0x80000000      // a plane tree's link that is a leaf's mask, not a node

// Returns how many sectors hold a number of bytes.
static inline s32 SectorsFor(s32 bytes)
{
    return ALIGN_UP(bytes, DISC_SECTOR_SIZE) / DISC_SECTOR_SIZE;
}

// Makes a closed stream that will use the aligned part of a buffer.
BufferedStream::BufferedStream(s32 size, u8* buffer, s32 flags)
{
    sptr aligned = ALIGN_UP((sptr)buffer, BUFFERED_STREAM_ALIGNMENT);
    mode = BUFFERED_STREAM_MODE_CLOSED;
    this->flags = flags;
    next = NULL;
    cur = NULL;
    nextCount = 0;
    remaining = 0;
    progress = NULL;
    unpackFlags = 0;
    unpackCarry = 0;
    this->buffer = (u8*)aligned;
    bufferSize = size - (aligned - (sptr)buffer);
}

BufferedStream::~BufferedStream()
{
    CloseBufferedStream(this);
}

// Opens the stream over size bytes of the disc from a sector on. The reads start with the first refill.
s32 OpenBufferedSectorStream(BufferedStream* self, s32 sector, s32 size)
{
    self->mode = BUFFERED_STREAM_MODE_SECTORS;
    self->sector = sector;
    self->totalSize = size;
    self->bytesToRead = size;
    self->bytesLeft = size;
    self->next = self->buffer;
    self->readDone = 0;
    self->readStart = 0;
    self->readSize = 0;
    s32 chunks = MaxInt(BUFFERED_STREAM_MIN_CHUNKS, self->bufferSize / BUFFERED_STREAM_CHUNK_UNIT);
    self->filledChunks = 0;
    self->readChunk = 0;
    self->chunkCount = chunks;
    self->writeChunk = chunks - 1;
    return 1;
}

// Opens the stream over a block in memory, read in place.
void OpenBufferedMemoryStream(BufferedStream* self, s32 size, u8* data)
{
    self->remaining = size;
    self->cur = data;
    self->mode = BUFFERED_STREAM_MODE_MEMORY;
}

// Opens the stream over a file of the disc, read by sectors.
s32 OpenBufferedDiscFileStream(BufferedStream* self, DiscFileRange* range)
{
    return OpenBufferedSectorStream(self, range->sector, range->size);
}

// Closes the stream, stopping a disc read in flight.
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
    }
    self->mode = BUFFERED_STREAM_MODE_CLOSED;
    self->next = NULL;
    self->cur = NULL;
    self->nextCount = 0;
    self->remaining = 0;
    self->unpackFlags = 0;
    self->unpackCarry = 0;
}

// Makes the disc reads stop count bytes earlier, and returns the bytes still to be read.
s32 ReduceBufferedStreamBytesLeft(BufferedStream* self, s32 count)
{
    return self->bytesLeft -= count;
}

// Starts reading sectors into dst.
static inline void IssueSectorRead(BufferedStream* self, s32 sector, s32 sectorCount, void* dst)
{
    if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) {
        StartLowLevelDiscReadUntilAccepted(sector, sectorCount, dst);
    } else {
        StartDiscReadUntilAccepted(sector, sectorCount, dst);
    }
}

// Whether the read IssueSectorRead started is still going on.
static inline s32 IsSectorReadBusy(BufferedStream* self)
{
    if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) {
        return SyncDiscNCommand(DISC_SYNC_POLL);
    }
    return SyncDiscRead(DISC_SYNC_POLL);
}

// Returns the error that read ended with, 0 for none.
static inline s32 GetSectorReadError(BufferedStream* self)
{
    if (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) {
        return GetDiscError();
    }
    return GetDiscReadError();
}

// Sees how far the read in flight has got. When it is done goes on to the next sector, or after an error reads the
// rest again.
static inline void PollSectorRead(BufferedStream* self, s32 chunkBytes)
{
    if (self->readSize > 0) {
        s32 arrived = (self->flags & BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC) ? GetDiscReadPosition() : 0;
        arrived = MinInt(arrived + self->readStart, self->readSize);
        if (self->readDone < arrived) {
            self->readDone = arrived;
        } else if (!IsSectorReadBusy(self)) {
            if (GetSectorReadError(self) == 0) {
                s32 readSize = self->readSize;
                self->readDone = readSize;
                self->sector += readSize / DISC_SECTOR_SIZE;
                self->bytesLeft -= readSize;
                self->readSize = 0;
                self->readStart = 0;
            } else {
                s32 readDone = self->readDone;
                u8* dst = self->buffer + self->writeChunk * chunkBytes + readDone;
                s32 sectorCount = SectorsFor(self->readSize - readDone);
                self->readStart = readDone;
                IssueSectorRead(self, self->sector + readDone / DISC_SECTOR_SIZE, sectorCount, dst);
            }
        }
    }
}

// Starts reading into the next chunk, if it is free, nothing is being read and there is more to read.
static inline void StartNextChunkRead(BufferedStream* self, s32 chunkBytes)
{
    if (self->filledChunks < self->chunkCount && self->readSize == 0 && self->bytesLeft > 0) {
        s32 readSize = MinInt(self->bytesLeft, chunkBytes);
        self->readDone = 0;
        self->readSize = readSize;
        s32 chunk = (self->writeChunk + 1) % self->chunkCount;
        self->filledChunks++;
        self->writeChunk = chunk;
        IssueSectorRead(self, self->sector, SectorsFor(readSize), self->buffer + chunk * chunkBytes);
    }
}

// Hands over the next block of the ring of chunks: frees the chunk the reader has finished, keeps a read
// going into the next free chunk, and waits until some of the reader's own chunk has arrived.
void RefillBufferedStreamFromSectors(BufferedStream* self)
{
    self->next += self->nextCount;
    self->nextCount = 0;
    s32 chunkBytes = (self->bufferSize / self->chunkCount) & -DISC_SECTOR_SIZE;
    if (self->filledChunks > 0) {
        s32 chunk = self->readChunk + 1;
        if (self->next == self->buffer + chunk * chunkBytes) {
            chunk %= self->chunkCount;
            self->filledChunks--;
            self->readChunk = chunk;
            self->next = self->buffer + chunk * chunkBytes;
        }
    }
    do {
        PollSectorRead(self, chunkBytes);
        StartNextChunkRead(self, chunkBytes);
        // Hand over the rest of the reader's chunk, or as much as has arrived of the one being read.
        if (self->filledChunks == 0) {
            self->nextCount = 0;
        } else {
            s32 chunksBeingRead = 1;    // at most
            s32 limit = chunkBytes;
            if (self->filledChunks == chunksBeingRead) {
                limit = self->readDone;
            }
            s32 unread = limit - (self->next - (self->buffer + self->readChunk * chunkBytes));
            self->nextCount = MinInt(unread, BUFFERED_STREAM_REFILL_MAX);
        }
    } while (self->nextCount == 0 && self->bytesLeft > 0);
}

// Reads the next piece of the file into the buffer.
void RefillBufferedStreamFromFile(BufferedStream* self)
{
    s32 blockSize = self->bufferSize;
    s32 limit = self->bytesToRead;
    self->next = self->buffer;
    s32 size = (blockSize > BUFFERED_STREAM_REFILL_MAX) ? MinInt(BUFFERED_STREAM_REFILL_MAX, limit) : MinInt(blockSize, limit);
    self->nextCount = ReadFile(self->fileHandle, self->next, size);
}

// Hands over the next block of the stream's data, and takes it off the bytes left to read.
void RefillBufferedStream(BufferedStream* self)
{
    switch (self->mode) {
    case BUFFERED_STREAM_MODE_FILE:
        RefillBufferedStreamFromFile(self);
        break;
    case BUFFERED_STREAM_MODE_SECTORS:
        RefillBufferedStreamFromSectors(self);
        break;
    }
    self->bytesToRead = MaxInt(0, self->bytesToRead - self->nextCount);
    if (self->progress) {
        UpdateLoadProgress(self->progress, self->bytesToRead);
    }
}

// Unpacks the stream's data until the window is full or the data ends. The last copy may run past the end of
// the window; the next call begins with those bytes.
void UnpackBufferedStream(BufferedStream* self)
{
    u8* window = UNPACK_WINDOW;
    u8* input = self->next;
    s32 inputLeft = self->nextCount;
    s32 pos = 0;
    s32 flags = self->unpackFlags;
    if (self->unpackCarry > 0) {
        CopyBytes(window, window + UNPACK_WINDOW_BYTES, self->unpackCarry);
        pos = self->unpackCarry;
    }
    while (pos < UNPACK_WINDOW_BYTES) {
        flags >>= 1;
        if (!(flags & UNPACK_FLAG_BYTE_LIVE)) {
            if (--inputLeft < 0) {
                RefillBufferedStream(self);
                if (self->nextCount <= 0) {
                    break;
                }
                input = self->next;
                inputLeft = self->nextCount - 1;
            }
            flags = *input++ + UNPACK_FLAG_BYTE_MARK;
        }
        if (--inputLeft < 0) {
            RefillBufferedStream(self);
            if (self->nextCount <= 0) {
                break;
            }
            input = self->next;
            inputLeft = self->nextCount - 1;
        }
        s32 low = *input++;
        if (flags & UNPACK_FLAG_LITERAL) {
            window[pos++] = low;
        } else {
            // The data is taken not to end in the middle of a copy.
            if (--inputLeft < 0) {
                RefillBufferedStream(self);
                input = self->next;
                inputLeft = self->nextCount - 1;
            }
            s32 copy = low + (*input++ << 8);
            s32 length = (copy >> UNPACK_COPY_OFFSET_BITS) + UNPACK_COPY_MIN_LENGTH;
            s32 src = copy & UNPACK_WINDOW_MASK;
            while (--length >= 0) {
                window[pos++] = window[src++ & UNPACK_WINDOW_MASK];
            }
        }
    }
    self->cur = window;
    if (pos >= UNPACK_WINDOW_BYTES) {
        self->remaining = UNPACK_WINDOW_BYTES;
        self->unpackCarry = pos - UNPACK_WINDOW_BYTES;
    } else {
        self->remaining = pos;
        self->unpackCarry = 0;
    }
    self->next = input;
    // Bug: at the end of the data this is -1, so a read past it can get the last byte again.
    self->nextCount = inputLeft;
    self->unpackFlags = flags;
}

// Reads bytes into out, or skips them when out is null. Once a read has gone past the
// end of a stream that is not packed, later ones read nothing.
void ReadStreamBytes(BufferedStream* self, s32 bytes, void* out)
{
    u8* dst = (u8*)out;
    if (self->remaining < 0) {
        return;
    }
    while (bytes > 0) {
        s32 buffered = self->remaining;
        if (buffered == 0) {
            if (self->flags & BUFFERED_STREAM_FLAG_PACKED) {
                UnpackBufferedStream(self);
            } else {
                RefillBufferedStream(self);
                self->remaining = self->nextCount;
                self->cur = self->next;
                self->next += self->nextCount;
                self->nextCount = 0;
            }
            buffered = self->remaining;
            if (buffered == 0) {
                self->remaining = -1;
                return;
            }
        }
        s32 chunk = MinInt(bytes, buffered);
        if (dst) {
            CopyMemory(dst, self->cur, chunk);
            dst += chunk;
        }
        bytes -= chunk;
        self->cur += chunk;
        self->remaining -= chunk;
    }
}

// Skips to the next address that is a multiple of alignment, a power of two.
void AlignStreamPosition(BufferedStream* self, s32 alignment)
{
    sptr aligned = ALIGN_UP((sptr)self->cur, alignment);
    s32 skipped = aligned - (sptr)self->cur;
    self->cur = (u8*)aligned;
    self->remaining -= skipped;
}

// The readers of one value take it from the bytes at hand when all of it is there.
s32 ReadStreamU8(BufferedStream* self)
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
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

s32 ReadStreamU16(BufferedStream* self)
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
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

u32 ReadStreamU32(BufferedStream* self)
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
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

s32 ReadStreamS8(BufferedStream* self)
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
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

s32 ReadStreamS16(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 2) {
        u8* bytes = self->cur;
        s32 value = bytes[0] | (s16)(bytes[1] << 8);
        self->cur = bytes + 2;
        self->remaining = count - 2;
        return value;
    }
    s16 value;
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

s32 ReadStreamS32(BufferedStream* self)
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
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

// Returns the float that has these bits.
static inline f32 MakeFloatFromBits(s32 bits)
{
    FloatBits value;
    value.i = bits;
    return value.f;
}

f32 ReadStreamFloat(BufferedStream* self)
{
    s32 count = self->remaining;
    if (count >= 4) {
        u8* bytes = self->cur;
        u32 bits = bytes[0] + (bytes[1] << 8) + (bytes[2] << 16) + (bytes[3] << 24);
        self->cur = bytes + 4;
        self->remaining = count - 4;
        return MakeFloatFromBits(bits);
    }
    f32 value;
    ReadStreamBytes(self, sizeof(value), &value);
    return value;
}

// Reads a vector's x, y and z.
void ReadStreamVector3(BufferedStream* self, void* out)
{
    ReadStreamBytes(self, sizeof(Vec3), out);
}

// Reads a vector's four floats.
void ReadStreamVector4(BufferedStream* self, void* out)
{
    ReadStreamBytes(self, sizeof(Vec4), out);
}

// Reads a rotation, stored as rows of three floats.
void ReadStreamRotation(BufferedStream* self, Mat3* out)
{
    ReadStreamBytes(self, sizeof(Vec3), &out->r[0]);
    ReadStreamBytes(self, sizeof(Vec3), &out->r[1]);
    ReadStreamBytes(self, sizeof(Vec3), &out->r[2]);
}

// Reads a matrix, stored as rows of three floats without the last column.
void ReadStreamMatrix4(BufferedStream* self, Mat4A* out)
{
    f32* row0 = out->m[0];
    f32* row1 = out->m[1];
    f32* row2 = out->m[2];
    f32* row3 = out->m[3];

    ReadStreamBytes(self, sizeof(Vec3), row0);
    ReadStreamBytes(self, sizeof(Vec3), row1);
    ReadStreamBytes(self, sizeof(Vec3), row2);
    ReadStreamBytes(self, sizeof(Vec3), row3);
    row0[3] = 0.0f;
    row1[3] = 0.0f;
    row2[3] = 0.0f;
    row3[3] = 1.0f;
}

// Reads a collision mesh and works out its faces' planes.
void ReadCollisionMesh(BufferedStream* self, CollisionMesh* mesh)
{
    mesh->radius = ReadStreamFloat(self);
    mesh->vertCount = ReadStreamU16(self);
    mesh->verts = (Vec4*)AllocateFrontMemory(mesh->vertCount * sizeof(Vec4));
    for (s32 vert = 0; vert < mesh->vertCount; vert++) {
        ReadStreamVector3(self, mesh->verts + vert);
    }

    mesh->faceCount = ReadStreamU16(self);
    mesh->faces = (MeshFace*)AllocateZeroedFrontMemory(mesh->faceCount * sizeof(MeshFace));
    mesh->faceCenters = (Vec4*)AllocateFrontMemory(mesh->faceCount * sizeof(Vec4));
    mesh->faceRadii = (f32*)AllocateFrontMemory(mesh->faceCount * sizeof(f32));
    mesh->edgeCount = ReadStreamU16(self);
    mesh->edges = (MeshEdge*)AllocateZeroedFrontMemory(mesh->edgeCount * sizeof(MeshEdge));
    MeshEdge* nextEdge = mesh->edges;

    for (s32 face = 0; face < mesh->faceCount; face++) {
        MeshFace* thisFace = mesh->faces + face;
        s32 corner[3];
        corner[0] = ReadStreamU16(self);
        corner[1] = ReadStreamU16(self);
        corner[2] = ReadStreamU16(self);

        // The face's plane, from two of its sides.
        Vec4 side1;
        Vec4 side2;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(mesh->verts[corner[1]]), Vu0::Q(mesh->verts[corner[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(mesh->verts[corner[2]]), Vu0::Q(mesh->verts[corner[0]]));
        Vu0::Q(thisFace->normal) = Vu0::Normalize(Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2)));
        thisFace->ref = corner[0];
        Vu0::StoreX(thisFace->dist, Vu0::Dot(Vu0::Q(thisFace->normal), Vu0::Q(mesh->verts[thisFace->ref])));

        // Its bounding sphere.
        mesh->faceRadii[face] = ReadStreamFloat(self);
        ReadStreamVector3(self, mesh->faceCenters + face);
        s32 faceEdges = ReadStreamU8(self);

        // Each edge is also in the list of the face across it.
        for (s32 edge = 0; edge < faceEdges; edge++) {
            MeshEdge* e = nextEdge++;
            e->v[0] = ReadStreamU16(self);
            e->v[1] = ReadStreamU16(self);
            e->face[0] = face;
            e->face[1] = ReadStreamU16(self);
            if (edge == 0) {
                thisFace->edges = e;
            } else {
                e[-1].next = e;
            }
            MeshFace* across = mesh->faces + e->face[1];
            e->link = across->acrossEdges;
            across->acrossEdges = e;
        }
    }
}

// Reads a binary tree over the faces of a mesh.
void ReadFaceTree(BufferedStream* self, CollisionMesh* mesh, MeshTree* out)
{
    out->count = ReadStreamU16(self);
    out->cutNodeCapacity = ReadStreamU16(self);
    out->nodes = (FaceTreeNode*)AllocateZeroedFrontMemory(sizeof(FaceTreeNode) * out->count);
    for (s32 i = 0; i < out->count; i++) {
        FaceTreeNode* node = out->nodes + i;
        node->face = mesh->faces + ReadStreamU16(self);
        s32 back = ReadStreamU16(self);
        if ((u16)back != FACE_TREE_NO_CHILD) {
            node->back = out->nodes + back;
        }
        s32 front = ReadStreamU16(self);
        if ((u16)front != FACE_TREE_NO_CHILD) {
            node->front = out->nodes + front;
        }
    }
}

// Reads a link of a plane node of the tree *nodes: a leaf's mask as it is, or a node's index, made the node's address.
static inline void ReadPlaneLink(BufferedStream* self, PlaneNode** nodes, sptr* out)
{
    s32 link = ReadStreamU32(self);
    if (link & PLANE_LINK_LEAF) {
        *out = link;
    } else {
        *out = (sptr)&(*nodes)[link];
    }
}

// Reads the tree of planes that divides a level into visibility areas.
void ReadPlaneTree(BufferedStream* self, s32* count, PlaneNode** out)
{
    *count = ReadStreamU16(self);
    *out = (PlaneNode*)AllocateZeroedFrontMemory(*count * sizeof(PlaneNode));
    for (s32 i = 0; i < *count; i++) {
        PlaneNode* node = &(*out)[i];
        ReadStreamVector3(self, &node->normal);
        node->offset = ReadStreamFloat(self);
        ReadPlaneLink(self, out, &node->below);
        ReadPlaneLink(self, out, &node->above);
    }
}

// Reads a string, stored behind its length, into front memory.
void ReadStreamString(BufferedStream* self, char** out)
{
    s32 size = ReadStreamU16(self);
    char* buffer = (char*)AllocateFrontMemory(size + 1);
    ReadStreamBytes(self, size, buffer);
    buffer[size] = 0;
    *out = buffer;
}

// Skips a string.
void SkipStreamString(BufferedStream* self)
{
    s32 length = ReadStreamU16(self);
    ReadStreamBytes(self, length, NULL);
}

#ifdef VERSION_EU
// Reads a string of 16-bit characters, stored behind its length, into front memory.
void ReadStreamWideString(BufferedStream* self, u16** out)
{
    s32 count = ReadStreamU16(self);
    u16* text = (u16*)AllocateFrontMemory((count + 1) * sizeof(u16));
    ReadStreamBytes(self, count * sizeof(u16), text);
    text[count] = 0;
    *out = text;
}

#endif

// Reads the key of a file the level names (its commentary, its music, an event's voice).
// *out receives a copy of it in front memory, or null when the key names no file.
void ReadOptionalDiscFileKey(BufferedStream* self, DiscFileKey** out)
{
    DiscFileKey key;
    ReadStreamBytes(self, sizeof(key), &key);
    if (HasDiscFile(&key)) {
        *out = (DiscFileKey*)CopyToFrontMemory(sizeof(key), &key);
    } else {
        *out = NULL;
    }
}
