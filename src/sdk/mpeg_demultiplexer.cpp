// SPDX-License-Identifier: CC0-1.0
// The MPEG library's program stream demultiplexer, the whole object, 0x20A190-0x20ADA0
// (layout/us/files.tsv): the table of stream ids (g_streamIds) and the lookup that turns a stream
// number into its id (GetStreamId), the registration of a callback for a stream
// (SetStreamCallback), the walk over a buffer of packs that hands each packet to its stream's callback
// (DemultiplexPacks, and DemultiplexBuffer over a whole buffer), and the parsers of a pack header
// (ParsePackHeader), a system header (ParseSystemHeader) and a packet header (ParsePacketHeader). Its
// .rodata is the packet header's table of field lengths and its one message, its .data the stream
// table and, after it, the library's identification string (see the string's definition).
#include "common.h"
#include "asm_func.h"
#include "mpeg_bit_reader.h"
#include "mpeg_decoder.h"
#include "functions/mpeg_decoder.h"

// Start codes of an MPEG program stream (ISO/IEC 13818-1): the 24-bit prefix, then a code byte.
#define MPEG_START_CODE_PREFIX 0x000001
#define MPEG_PROGRAM_END_CODE 0x1B9
#define MPEG_PACK_START_CODE 0x1BA
#define MPEG_SYSTEM_HEADER_START_CODE 0x1BB

// Stream ids of a packet (its code byte), as the demultiplexer keeps them: in bits 32-39, below
// them a private stream's 32-bit sub-stream id.
#define MPEG_STREAM_ID(code) ((u64)(code) << 32)
#define MPEG_STREAM_PROGRAM_MAP 0xBC
#define MPEG_STREAM_PRIVATE_1 0xBD
#define MPEG_STREAM_PADDING 0xBE
#define MPEG_STREAM_PRIVATE_2 0xBF
#define MPEG_STREAM_ECM 0xF0
#define MPEG_STREAM_EMM 0xF1
#define MPEG_STREAM_DSMCC 0xF2
#define MPEG_STREAM_TYPE_E 0xF8
#define MPEG_STREAM_DIRECTORY 0xFF

// The masks of g_streamIds: the whole id with its sub-stream, the stream and the sub-stream's top
// byte, or the stream byte alone (the number GetStreamId adds goes just below the mask).
#define MPEG_STREAM_MASK_WHOLE 0xFFFFFFFFFFULL
#define MPEG_STREAM_MASK_SUBSTREAM_BYTE 0xFFFF000000ULL
#define MPEG_STREAM_MASK_STREAM 0xFF00000000ULL
// The id of the private stream 1 catch-all handler DemultiplexPacks looks for.
#define MPEG_STREAM_ID_CATCH_ALL 0xBDFF000000ULL
#define MPEG_STREAM_ID_KINDS 10      // entries of g_streamIds
#define MPEG_STREAM_TABLE_SIZE 0x40  // entries of the decoder's streamTable

// A stream id and the mask of its significant bits.
struct StreamIdMask { u64 id; u64 mask; };

// What the pack header yields: its clock's 9-bit extension, its low 32 bits and its top bit, and
// whether a system header follows.
struct PackHeaderInfo {
    s32 clockExtension;     // 0x00
    s32 clockLow;           // 0x04
    s32 clockHigh;          // 0x08
    s32 hasSystemHeader;    // 0x0C
};

// A packet's header: its stream id, its length, its scrambling, its time stamps (-1 when it has
// none), and the positions, in bits, of its payload and of the header itself.
struct PacketHeader
{
    u64 id;                 // 0x00
    s32 length;             // 0x08
    s32 scrambling;         // 0x0C
    s64 pts;                // 0x10
    s64 dts;                // 0x18
    s32 payloadPosition;    // 0x20
    s32 payloadSize;        // 0x24
    s32 position;           // 0x28
};

// What DemultiplexPacks keeps of the pack and the packet it is on.
struct DemuxRecord {
    PackHeaderInfo pack;    // 0x00
    u8 pad10[0x18 - 0x10];
    PacketHeader packet;    // 0x18
};

// The lengths of the optional fields.
struct FieldLengths
{
    u8 bits[16];
};

extern StreamIdMask g_streamIds[MPEG_STREAM_ID_KINDS];

s32 ParsePackHeader(BitReader* reader, PackHeaderInfo* info);
s32 ParseSystemHeader(BitReader* self, PackHeaderInfo* info);
s32 ParsePacketHeader(MpegDecoder* decoder, BitReader* bs, PacketHeader* hdr);

// Turns a stream kind (an index of g_streamIds) and a stream number into the id its packets
// carry: the number is added at the lowest bit the kind's mask covers (the stream byte for a
// video or audio stream, the sub-stream byte for most private ones). An unknown kind gives 0.
// SetStreamCallback calls it.
u64 GetStreamId(u32 kind, s32 number)
{
    u64 id = 0;
    s32 shift = 0;
    if (kind < MPEG_STREAM_ID_KINDS) {
        StreamIdMask entry;
        switch (g_streamIds[kind].mask) {
        case MPEG_STREAM_MASK_WHOLE:
            shift = 0;
            break;
        case MPEG_STREAM_MASK_SUBSTREAM_BYTE:
            shift = 24;
            break;
        case MPEG_STREAM_MASK_STREAM:
            shift = 32;
            break;
        }
        id = g_streamIds[kind].id | ((u64)number << shift);
    }
    return id;
}

LINKER_REMNANT(func_0020A218);

// Walks a buffer of packs (a ring buffer from ringStart, ringSize bytes long, read from data on)
// and hands each packet to the handler registered for its stream (SetStreamCallback), or else to
// the catch-all handler, until a handler returns 0 or count bytes are read. Returns the bytes read
// up to the last packet a handler accepted. DemultiplexBuffer calls it.
s32 DemultiplexPacks(MpegHandle* ctx, s32 data, s32 count, s32 ringStart, s32 ringSize)
{
    BitReader bits;
    DemuxRecord rec;
    MpegStreamPacket args;
    BitReader* reader;
    DemuxRecord* record;
    MpegStreamFn catchAll;
    void* catchAllArg;
    MpegStreamEntry* table;
    s32 result;
    MpegDecoder* decoder;
    s32 keepGoing;
    MpegStreamEvent kind;
    s32 i;

    // The catch-all handler: the one registered for MPEG_STREAM_ID_CATCH_ALL.
    record = &rec;
    decoder = ctx->decoder;
    catchAll = NULL;
    catchAllArg = NULL;
    keepGoing = 1;
    i = 0;
    table = decoder->streamTable;
    InitBitReader(&bits, data, ringStart, ringSize);
    reader = &bits;
    result = 0;
    for (; catchAll == NULL && i < decoder->streamCount; i++) {
        if (table[i].id == MPEG_STREAM_ID_CATCH_ALL) {
            catchAll = table[i].handler;
            catchAllArg = table[i].arg;
        }
    }
    // One pack per pass: its header, then every packet up to the next pack or end code
    for (;;) {
        if (PeekBits(reader, 32) == MPEG_PACK_START_CODE) {
            ParsePackHeader(reader, &record->pack);
        }
        kind = MPEG_STREAM_PACKET;
        while (PeekBits(reader, 24) == MPEG_START_CODE_PREFIX && PeekBits(reader, 32) != MPEG_PACK_START_CODE &&
               PeekBits(reader, 32) != MPEG_PROGRAM_END_CODE && reader->consumed < count * 8 && keepGoing != 0) {
            ParsePacketHeader(decoder, reader, &record->packet);
            if (reader->consumed > count * 8) {
                continue;
            }
            // Hand the packet to the first stream whose masked id it carries, else to the
            // catch-all; a handler's 0 stops the walk.
            for (i = 0; i < decoder->streamCount; i++) {
                MpegStreamEntry* entry = &table[i];
                if (entry->id == (record->packet.id & entry->mask)) {
                    args.kind = kind;
                    args.packet = (u8*)GetPositionAhead(reader, record->packet.position);
                    args.payload = (u8*)GetPositionAhead(reader, record->packet.payloadPosition);
                    args.pts = record->packet.pts;
                    args.payloadSize = record->packet.payloadSize;
                    args.dts = record->packet.dts;
                    keepGoing = entry->handler(ctx, &args, entry->arg);
                    break;
                }
            }
            if (i == decoder->streamCount && catchAll != NULL) {
                args.kind = kind;
                args.packet = (u8*)GetPositionAhead(reader, record->packet.position);
                args.payload = (u8*)GetPositionAhead(reader, record->packet.payloadPosition);
                args.pts = record->packet.pts;
                args.payloadSize = record->packet.payloadSize;
                args.dts = record->packet.dts;
                keepGoing = catchAll(ctx, &args, catchAllArg);
            }
            // The bytes consumed up to the last packet a handler accepted
            if (keepGoing != 0) {
                result = (s32)(reader->consumed >> 3);
            }
        }
        if (reader->consumed > count * 8 || PeekBits(reader, 32) != MPEG_PACK_START_CODE) {
            break;
        }
    }
    return result;
}

// Runs DemultiplexPacks over a whole buffer (FeedMovieDecoder calls it).
s32 DemultiplexBuffer(MpegHandle* ctx, s32 data, s32 size)
{
    return DemultiplexPacks(ctx, data, size, 0, -1);
}

// The stream kinds GetStreamId knows (by index), each a stream id with the mask of its
// significant bits.
StreamIdMask g_streamIds[MPEG_STREAM_ID_KINDS] = {
    { 0xE000000000ULL, 0xFF00000000ULL },   // 0: a video stream (0xE0 + its number)
    { 0xBDFFC00000ULL, 0xFFFFFFFFFFULL },   // 1-4: whole private stream 1 sub-stream ids
    { 0xBDFFA00000ULL, 0xFFFFFFFFFFULL },
    { 0xBDFFA10000ULL, 0xFFFFFFFFFFULL },
    { 0xBDFF900000ULL, 0xFFFFFFFFFFULL },
    { 0xC000000000ULL, 0xFF00000000ULL },   // 5: an audio stream (0xC0 + its number)
    { 0xBD80000000ULL, 0xFFFF000000ULL },   // 6-9: private stream 1 sub-streams by their top byte
    { 0xBDA0000000ULL, 0xFFFF000000ULL },
    { 0xBD88000000ULL, 0xFFFF000000ULL },
    { 0xBD90000000ULL, 0xFFFF000000ULL },
};

// The library's identification string, 16 characters without a terminator. It ends this file's
// .data, before the 64-byte aligned quantizer matrices that start mpeg_decoder.cpp's: in US the
// string ends on 64 bytes (0x27AF80), in PAL, with the same code, it ends 24 bytes short of them
// (0x284728, matrices at 0x284740). Were it the first datum of the decoder's .data, that section
// would start on 64 bytes in both, or (unaligned) have the matrices 16 bytes after the string in both.
char g_mpegLibraryVersion[16] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'm', 'p', 'e', 'g', ' ', '2', '4', '2', '0' };

// Registers a handler and its argument for the stream of a kind and number (GetStreamId) in the
// table DemultiplexPacks looks packets up in, and returns the handler registered before for the
// same id. The entry goes at the found place, or at the end, and the count grows either way.
MpegStreamFn SetStreamCallback(MpegHandle* self, s32 kind, s32 number, MpegStreamFn handler, void* arg)
{
    MpegStreamFn previous = NULL;
    MpegDecoder* decoder = self->decoder;
    MpegStreamEntry* entries = decoder->streamTable;
    u64 id = GetStreamId(kind, number);
    s32 count = decoder->streamCount;
    s32 i;
    for (i = 0; i < count; i++) {
        if (id == entries[i].id) {
            previous = entries[i].handler;
            break;
        }
    }
    if (i < MPEG_STREAM_TABLE_SIZE) {
        MpegStreamEntry* entry = &entries[i];
        decoder->streamCount = count + 1;
        entry->id = id;
        entry->arg = arg;
        entry->handler = handler;
        entry->mask = g_streamIds[kind].mask;
    }
    return previous;
}

// Parses a pack header (MPEG-2 layout): keeps its 33-bit system clock and extension, skips its
// stuffing and parses the system header that may follow. DemultiplexPacks calls it.
s32 ParsePackHeader(BitReader* reader, PackHeaderInfo* info)
{
    u32 i; u32 stuffing; u32 clockTop; u32 clockMiddle; u32 clockBottom;
    // The start code and the '01' of MPEG-2, then the 33-bit system clock in three pieces
    // between marker bits, and its extension
    ReadBits(reader, 32 + 2);
    clockTop = ReadBits(reader, 3);
    ReadBit(reader);
    clockMiddle = ReadBits(reader, 15);
    ReadBit(reader);
    clockBottom = ReadBits(reader, 15);
    ReadBit(reader);
    info->clockExtension = ReadBits(reader, 9);
    // A marker, the 22-bit multiplex rate, two markers and 5 reserved bits; the stuffing length
    ReadBits(reader, 1 + 22 + 2 + 5);
    stuffing = ReadBits(reader, 3);
    info->clockHigh = (clockTop >> 2) & 1;
    info->clockLow = (clockTop << 30) | (clockMiddle << 15) | clockBottom;
    // Skip the stuffing bytes; a system header may follow
    for (i = 0; i < stuffing; i++) {
        ReadBits(reader, 8);
    }
    if (PeekBits(reader, 32) == MPEG_SYSTEM_HEADER_START_CODE) {
        info->hasSystemHeader = 1;
        ParseSystemHeader(reader, info);
    } else {
        info->hasSystemHeader = 0;
    }
    return 1;
}

// Skips a system header: nothing of it is kept. ParsePackHeader calls it.
s32 ParseSystemHeader(BitReader* self, PackHeaderInfo* info)
{
    // The start code, the header length and the first 8 bits of the fixed fields
    ReadBits(self, 32 + 16 + 8);
    // The other 40 bits of the fixed fields (rate bound, stream counts, flags)
    ReadBits(self, 40);
    // A 24-bit entry for each stream, while the next bit is 1
    while (PeekBits(self, 1) == 1) {
        ReadBits(self, 24);
    }
    return 1;
}

// The total length in bits of the optional fields a packet header's four flags announce (an
// index of its bits: elementary stream rate 24, trick mode 8, additional copy info 8, CRC 16).
extern const FieldLengths g_packetOptionalFieldLengths = { { 0x00, 0x10, 0x08, 0x18, 0x08, 0x18, 0x10, 0x20, 0x18, 0x28, 0x20, 0x30, 0x20, 0x30, 0x28, 0x38 } };

// Reads a time stamp of a packet header: a 4-bit prefix, then 33 bits in three pieces (3, 15 and
// 15 bits), each followed by a marker bit.
static inline s64 ReadTimeStamp(BitReader* bs)
{
    u32 top, middle, bottom;
    ReadBits(bs, 4);
    top = ReadBits(bs, 3);
    ReadBit(bs);
    middle = ReadBits(bs, 15);
    ReadBit(bs);
    bottom = ReadBits(bs, 15);
    ReadBit(bs);
    u32 low = (top << 30) | (middle << 15) | bottom;
    return ((u64)((top >> 2) & 1) << 32) | low;
}

// Parses a packet header: its stream id (with a private stream's sub-stream id below it), its
// length, scrambling and time stamps, where its payload starts and how long it is, and skips the
// packet. Returns 0 on a header PS forbids (a pack header field), else 1. DemultiplexPacks calls it.
s32 ParsePacketHeader(MpegDecoder* decoder, BitReader* bs, PacketHeader* hdr)
{
    FieldLengths optionalBits;
    s32 timeStampFlags;
    s32 hasEscr;
    s32 optionalFlags;
    s32 hasExtension;
    s32 headerDataLength;
    s32 headerDataStart;
    s32 payload;
    s32 skip;
    s32 rest;

    // Start code, stream id (in the id's top byte) and packet length
    hdr->position = bs->consumed;
    optionalBits = g_packetOptionalFieldLengths;
    ReadBits(bs, 24);
    hdr->id = MPEG_STREAM_ID(ReadBits(bs, 8));
    hdr->length = ReadBits(bs, 16);
    hdr->dts = -1;
    hdr->pts = -1;
    // Every stream but padding, private stream 2 and the system streams has the MPEG-2
    // extension: flags, then the optional fields they announce
    if (hdr->id != MPEG_STREAM_ID(MPEG_STREAM_PROGRAM_MAP) && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_PADDING)
        && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_2) && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_ECM)
        && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_EMM) && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_DIRECTORY)
        && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_DSMCC) && hdr->id != MPEG_STREAM_ID(MPEG_STREAM_TYPE_E))
    {
        // '10', scrambling, priority/alignment/copyright/original, the PTS/DTS flags, the ESCR
        // flag, the four optional field flags, the extension flag and the header data length
        ReadBits(bs, 2);
        hdr->scrambling = ReadBits(bs, 2);
        ReadBits(bs, 4);
        timeStampFlags = ReadBits(bs, 2);
        hasEscr = ReadBits(bs, 1);
        optionalFlags = ReadBits(bs, 4);
        hasExtension = ReadBits(bs, 1);
        headerDataLength = ReadBits(bs, 8);
        headerDataStart = bs->consumed;
        // The presentation time stamp (flags 2), then the decoding time stamp (flags 3)
        if (timeStampFlags & 2)
        {
            hdr->pts = ReadTimeStamp(bs);
        }
        if (timeStampFlags == 3)
        {
            hdr->dts = ReadTimeStamp(bs);
        }
        // The optional fields the game does not use are skipped
        if (hasEscr == 1)
        {
            ReadBits(bs, 48);
        }
        if (optionalFlags != 0)
        {
            ReadBits(bs, optionalBits.bits[optionalFlags]);
        }
        if (hasExtension == 1)
        {
            s32 hasPrivateData = ReadBits(bs, 1);
            s32 hasPackHeader = ReadBits(bs, 1);
            s32 hasSequenceCounter = ReadBits(bs, 1);
            s32 hasStdBuffer = ReadBits(bs, 1);
            s32 hasExtension2;
            ReadBits(bs, 3);
            hasExtension2 = ReadBits(bs, 1);
            if (hasPrivateData == 1)
            {
                // 128 bits of private data
                ReadBits(bs, 48);
                ReadBits(bs, 48);
                ReadBits(bs, 32);
            }
            if (hasPackHeader == 1)
            {
                ReportMpegError(decoder, "pack_header_field_flag needs to be '0' in PS\n");
                return 0;
            }
            if (hasSequenceCounter == 1)
            {
                ReadBits(bs, 16);
            }
            if (hasStdBuffer == 1)
            {
                ReadBits(bs, 16);
            }
            if (hasExtension2 == 1)
            {
                u32 i;
                u32 count;
                ReadBit(bs);
                count = ReadBits(bs, 7);
                for (i = 0; i < count; i++)
                {
                    ReadBits(bs, 8);
                }
            }
        }
        // Skip the rest of the header data, then the payload; a private stream 1 payload starts
        // with a 32-bit sub-stream id, which joins the stream id. The packet length counts the
        // three bytes of flags and length after it
        skip = headerDataLength - (s32)((bs->consumed - headerDataStart) >> 3);
        if (skip != 0)
        {
            SkipBytes(bs, skip);
        }
        rest = hdr->length - headerDataLength;
        payload = rest - 3;
        hdr->payloadSize = payload;
        hdr->payloadPosition = bs->consumed;
        if (hdr->id == MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_1))
        {
            hdr->id |= ReadBits(bs, 32);
            payload = rest - 3 - 4;
        }
        if (payload != 0)
        {
            SkipBytes(bs, payload);
        }
    } else {
        // Streams without the extension: skip their bytes (a private stream 2 id is read first)
        if (hdr->id == MPEG_STREAM_ID(MPEG_STREAM_PROGRAM_MAP) || hdr->id == MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_2)
            || hdr->id == MPEG_STREAM_ID(MPEG_STREAM_ECM) || hdr->id == MPEG_STREAM_ID(MPEG_STREAM_EMM)
            || hdr->id == MPEG_STREAM_ID(MPEG_STREAM_DIRECTORY) || hdr->id == MPEG_STREAM_ID(MPEG_STREAM_DSMCC)
            || hdr->id == MPEG_STREAM_ID(MPEG_STREAM_TYPE_E))
        {
            s32 remaining = hdr->length;
            if (hdr->id == MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_2))
            {
                hdr->id |= ReadBits(bs, 32);
                remaining -= 4;
            }
            if (remaining != 0)
            {
                SkipBytes(bs, remaining);
            }
        }
        else if (hdr->id == MPEG_STREAM_ID(MPEG_STREAM_PADDING))
        {
            if (hdr->length != 0)
            {
                SkipBytes(bs, hdr->length);
            }
        }
    }
    return 1;
}
