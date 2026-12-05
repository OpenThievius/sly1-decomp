// SPDX-License-Identifier: CC0-1.0
// The MPEG library's program stream demultiplexer, the whole object, 0x20A190-0x20ADA0
// (config/us/files.tsv): the table of stream ids (g_streamIds) and the lookup that turns a stream
// number into its id (GetStreamId), the registration of a callback for a stream
// (SetStreamCallback), the walk over a buffer of packs that hands each packet to its stream's callback
// (DemultiplexPacks, and DemultiplexBuffer over a whole buffer), and the parsers of a pack header
// (ParsePackHeader), a system header (ParseSystemHeader) and a packet header (ParsePacketHeader). Its
// .rodata is the packet header's table of field lengths and its one message, its .data the stream
// table. Written for this project from retail's code.
#include "common.h"
#include "asm_func.h"
#include "mpeg_bit_reader.h"
#include "mpeg_decoder.h"
#include "functions/mpeg_decoder.h"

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

extern StreamIdMask g_streamIds[10];

s32 ParsePackHeader(BitReader* reader, PackHeaderInfo* info);
s32 ParseSystemHeader(BitReader* self, PackHeaderInfo* info);
s32 ParsePacketHeader(MpegDecoder* decoder, BitReader* bs, PacketHeader* hdr);

// Turns a stream number into its id through the table g_streamIds (SetStreamCallback calls it).
u64 GetStreamId(u32 idx, s32 key)
{
    u64 id = 0;
    s32 shift = 0;
    if (idx < 10) {
        StreamIdMask entry;
        switch (g_streamIds[idx].mask) {
        case 0xFFFFFFFFFFULL:
            shift = 0;
            break;
        case 0xFFFF000000ULL:
            shift = 24;
            break;
        case 0xFF00000000ULL:
            shift = 32;
            break;
        }
        id = g_streamIds[idx].id | ((u64)key << shift);
    }
    return id;
}

LINKER_REMNANT(func_0020A218);

// Walks a buffer of packs and hands each packet to its stream's callback (DemultiplexBuffer calls
// it).
s32 DemultiplexPacks(MpegHandle* ctx, s32 data, s32 count, s32 ringStart, s32 ringSize)
{
    BitReader bits;
    DemuxRecord rec;
    MpegStreamPacket args;
    BitReader* reader;
    DemuxRecord* record;
    MpegStreamFn handler;
    void* handlerArg;
    MpegStreamEntry* table;
    s32 result;
    MpegDecoder* decoder;
    s32 ok;
    MpegStreamEvent kind;
    s32 i;

    // The catch-all handler: the one registered for the private stream 0xBDFF000000
    record = &rec;
    decoder = ctx->decoder;
    handler = 0;
    handlerArg = 0;
    ok = 1;
    i = 0;
    table = decoder->streamTable;
    InitBitReader(&bits, data, ringStart, ringSize);
    reader = &bits;
    result = 0;
    for (; handler == 0 && i < decoder->streamCount; i++) {
        if (table[i].id == 0xBDFF000000ULL) {
            handler = table[i].handler;
            handlerArg = table[i].arg;
        }
    }
    // One pack per pass: its header, then every packet up to the next pack or end code
    for (;;) {
        if (PeekBits(reader, 0x20) == 0x1BA) {
            ParsePackHeader(reader, &record->pack);
        }
        kind = MPEG_STREAM_PACKET;
        while (PeekBits(reader, 0x18) == 1 && PeekBits(reader, 0x20) != 0x1BA &&
               PeekBits(reader, 0x20) != 0x1B9 && reader->consumed < count * 8 && ok != 0) {
            (void)ParsePacketHeader(decoder, reader, &record->packet);
            if (reader->consumed > count * 8) {
                continue;
            }
            // Hand the packet to the first stream whose masked id it carries, else to the
            // catch-all; a handler's 0 stops the walk
            for (i = 0; i < decoder->streamCount; i++) {
                MpegStreamEntry* entry = &table[i];
                if (entry->id == (record->packet.id & entry->mask)) {
                    args.kind = kind;
                    args.packet = (u8*)GetPositionAhead(reader, record->packet.position);
                    args.payload = (u8*)GetPositionAhead(reader, record->packet.payloadPosition);
                    args.pts = record->packet.pts;
                    args.payloadSize = record->packet.payloadSize;
                    args.dts = record->packet.dts;
                    ok = entry->handler(ctx, &args, entry->arg);
                    break;
                }
            }
            if (i == decoder->streamCount && handler != 0) {
                args.kind = kind;
                args.packet = (u8*)GetPositionAhead(reader, record->packet.position);
                args.payload = (u8*)GetPositionAhead(reader, record->packet.payloadPosition);
                args.pts = record->packet.pts;
                args.payloadSize = record->packet.payloadSize;
                args.dts = record->packet.dts;
                ok = handler(ctx, &args, handlerArg);
            }
            // The bytes consumed up to the last packet a handler accepted
            if (ok != 0) {
                result = (s32)(reader->consumed >> 3);
            }
        }
        if (reader->consumed > count * 8 || PeekBits(reader, 0x20) != 0x1BA) {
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

// The stream ids the demultiplexer knows, each with the mask of its significant bits.
StreamIdMask g_streamIds[10] = {
    { 0xE000000000ULL, 0xFF00000000ULL },
    { 0xBDFFC00000ULL, 0xFFFFFFFFFFULL },
    { 0xBDFFA00000ULL, 0xFFFFFFFFFFULL },
    { 0xBDFFA10000ULL, 0xFFFFFFFFFFULL },
    { 0xBDFF900000ULL, 0xFFFFFFFFFFULL },
    { 0xC000000000ULL, 0xFF00000000ULL },
    { 0xBD80000000ULL, 0xFFFF000000ULL },
    { 0xBDA0000000ULL, 0xFFFF000000ULL },
    { 0xBD88000000ULL, 0xFFFF000000ULL },
    { 0xBD90000000ULL, 0xFFFF000000ULL },
};

// Registers a handler and its argument for the stream's id in the table the demultiplexer looks
// packets up in (the entries DemultiplexPacks runs), and returns the handler it replaces.
MpegStreamFn SetStreamCallback(MpegHandle* self, s32 idx, s32 key, MpegStreamFn handler, void* arg)
{
    MpegStreamFn result = 0;
    MpegDecoder* decoder = self->decoder;
    MpegStreamEntry* entries = decoder->streamTable;
    u64 id = GetStreamId(idx, key);
    s32 count = decoder->streamCount;
    s32 i;
    for (i = 0; i < count; i++) {
        if (id == entries[i].id) {
            result = entries[i].handler;
            break;
        }
    }
    if (i < 0x40) {
        MpegStreamEntry* entry = &entries[i];
        decoder->streamCount = count + 1;
        entry->id = id;
        entry->arg = arg;
        entry->handler = handler;
        entry->mask = g_streamIds[idx].mask;
    }
    return result;
}

// Parses a pack header with the bit reader (DemultiplexPacks calls it).
s32 ParsePackHeader(BitReader* reader, PackHeaderInfo* info)
{
    u32 i; u32 stuffing; u32 clockTop; u32 clockMiddle; u32 clockBottom;
    // The 33-bit system clock, in three pieces between marker bits, and its extension
    i = 0;
    (void)ReadBits(reader, 0x22);
    clockTop = ReadBits(reader, 3);
    ReadBit(reader);
    clockMiddle = ReadBits(reader, 0xF);
    ReadBit(reader);
    clockBottom = ReadBits(reader, 0xF);
    ReadBit(reader);
    info->clockExtension = ReadBits(reader, 9);
    (void)ReadBits(reader, 0x1E);
    stuffing = ReadBits(reader, 3);
    info->clockHigh = (clockTop >> 2) & 1;
    info->clockLow = (clockTop << 30) | (clockMiddle << 15) | clockBottom;
    // Skip the stuffing bytes; a system header may follow
    for (i = 0; i < stuffing; i++) {
        (void)ReadBits(reader, 8);
    }
    if (PeekBits(reader, 0x20) == 0x1BB) {
        info->hasSystemHeader = 1;
        ParseSystemHeader(reader, info);
    } else {
        info->hasSystemHeader = 0;
    }
    return 1;
}

// Parses a system header with the bit reader (ParsePackHeader calls it).
s32 ParseSystemHeader(BitReader* self, PackHeaderInfo* info)
{
    ReadBits(self, 0x38);
    ReadBits(self, 0x28);
    while (PeekBits(self, 1) == 1) {
        ReadBits(self, 0x18);
    }
    return 1;
}

// The length of each optional field the header's flags announce.
extern const FieldLengths g_packetOptionalFieldLengths = { { 0x00, 0x10, 0x08, 0x18, 0x08, 0x18, 0x10, 0x20, 0x18, 0x28, 0x20, 0x30, 0x20, 0x30, 0x28, 0x38 } };

// Parses a packet header with its table of field lengths (DemultiplexPacks calls it).
s32 ParsePacketHeader(MpegDecoder* decoder, BitReader* bs, PacketHeader* hdr)
{
    FieldLengths tbl;
    s32 flags;
    s32 escr;
    s32 opt;
    s32 ext;
    s32 hdrlen;
    s32 start;
    s32 payload;
    s32 skip;
    s32 rest;

    // Start code, stream id (in the id's top byte) and packet length
    hdr->position = bs->consumed;
    tbl = g_packetOptionalFieldLengths;
    ReadBits(bs, 0x18);
    hdr->id = (u64)ReadBits(bs, 8) << 32;
    hdr->length = ReadBits(bs, 16);
    hdr->dts = -1;
    hdr->pts = -1;
    // Every stream but padding, private stream 2 and the system streams has the MPEG-2
    // extension: flags, then the optional fields they announce
    if (hdr->id != (u64)0xBC << 32 && hdr->id != (u64)0xBE << 32 && hdr->id != (u64)0xBF << 32
        && hdr->id != (u64)0xF0 << 32 && hdr->id != (u64)0xF1 << 32 && hdr->id != (u64)0xFF << 32
        && hdr->id != (u64)0xF2 << 32 && hdr->id != (u64)0xF8 << 32)
    {
        ReadBits(bs, 2);
        hdr->scrambling = ReadBits(bs, 2);
        ReadBits(bs, 4);
        flags = ReadBits(bs, 2);
        escr = ReadBits(bs, 1);
        opt = ReadBits(bs, 4);
        ext = ReadBits(bs, 1);
        hdrlen = ReadBits(bs, 8);
        start = bs->consumed;
        // The presentation time stamp, then the decoding time stamp, 33 bits each
        if (flags & 2)
        {
            u32 top, middle, bottom;
            ReadBits(bs, 4);
            top = ReadBits(bs, 3);
            ReadBit(bs);
            middle = ReadBits(bs, 15);
            ReadBit(bs);
            bottom = ReadBits(bs, 15);
            ReadBit(bs);
            u32 lo = (top << 30) | (middle << 15) | bottom;
            hdr->pts = ((u64)((top >> 2) & 1) << 32) | lo;
        }
        if (flags == 3)
        {
            u32 top, middle, bottom;
            ReadBits(bs, 4);
            top = ReadBits(bs, 3);
            ReadBit(bs);
            middle = ReadBits(bs, 15);
            ReadBit(bs);
            bottom = ReadBits(bs, 15);
            ReadBit(bs);
            u32 lo = (top << 30) | (middle << 15) | bottom;
            hdr->dts = ((u64)((top >> 2) & 1) << 32) | lo;
        }
        // The optional fields the game does not use are skipped
        if (escr == 1)
        {
            ReadBits(bs, 0x30);
        }
        if (opt != 0)
        {
            ReadBits(bs, tbl.bits[opt]);
        }
        if (ext == 1)
        {
            s32 priv = ReadBits(bs, 1);
            s32 pack = ReadBits(bs, 1);
            s32 seq = ReadBits(bs, 1);
            s32 pstd = ReadBits(bs, 1);
            s32 ext2;
            ReadBits(bs, 3);
            ext2 = ReadBits(bs, 1);
            if (priv == 1)
            {
                ReadBits(bs, 0x30);
                ReadBits(bs, 0x30);
                ReadBits(bs, 0x20);
            }
            if (pack == 1)
            {
                ReportMpegError(decoder, "pack_header_field_flag needs to be '0' in PS\n");
                return 0;
            }
            if (seq == 1)
            {
                ReadBits(bs, 0x10);
            }
            if (pstd == 1)
            {
                ReadBits(bs, 0x10);
            }
            if (ext2 == 1)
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
        // Skip the rest of the header; a private stream 1 packet carries a 32-bit sub-stream
        // id, which joins the stream id
        skip = hdrlen - (s32)((bs->consumed - start) >> 3);
        if (skip != 0)
        {
            SkipBytes(bs, skip);
        }
        rest = hdr->length - hdrlen;
        payload = rest - 3;
        hdr->payloadSize = payload;
        hdr->payloadPosition = bs->consumed;
        if (hdr->id == (u64)0xBD << 32)
        {
            hdr->id |= ReadBits(bs, 32);
            payload = rest - 7;
        }
        if (payload != 0)
        {
            SkipBytes(bs, payload);
        }
    } else {
    // Streams without the extension: skip their bytes (a private stream 2 id is read first)
    if (hdr->id == (u64)0xBC << 32 || hdr->id == (u64)0xBF << 32 || hdr->id == (u64)0xF0 << 32
        || hdr->id == (u64)0xF1 << 32 || hdr->id == (u64)0xFF << 32 || hdr->id == (u64)0xF2 << 32
        || hdr->id == (u64)0xF8 << 32)
    {
        s32 remaining = hdr->length;
        if (hdr->id == (u64)0xBF << 32)
        {
            hdr->id |= ReadBits(bs, 32);
            remaining -= 4;
        }
        if (remaining != 0)
        {
            SkipBytes(bs, remaining);
        }
    }
    else if (hdr->id == (u64)0xBE << 32)
    {
        if (hdr->length != 0)
        {
            SkipBytes(bs, hdr->length);
        }
    }
    }
    return 1;
}
