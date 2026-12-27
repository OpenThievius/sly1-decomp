// SPDX-License-Identifier: CC0-1.0
// The MPEG library's demultiplexer: walks the packs of an MPEG-2 program stream and hands each packet
// to the handler registered for its stream.
#include "common.h"
#include "mpeg_bit_reader.h"
#include "mpeg_decoder.h"
#include "functions/mpeg_decoder.h"
#include "functions/mpeg_bit_reader.h"
#include "functions/mpeg_demultiplexer.h"

// Start codes of an MPEG program stream (ISO/IEC 13818-1): the 24-bit prefix, then a code byte.
#define MPEG_START_CODE_PREFIX 0x000001
#define MPEG_PROGRAM_END_CODE 0x1B9
#define MPEG_PACK_START_CODE 0x1BA
#define MPEG_SYSTEM_HEADER_START_CODE 0x1BB

// A packet's stream id: its code byte in bits 32-39, and a private stream's 32-bit sub-stream id below.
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

// The masks of g_streamIds: the whole id, the stream and the sub-stream's top byte, or the stream
// alone.
#define MPEG_STREAM_MASK_WHOLE 0xFFFFFFFFFFULL
#define MPEG_STREAM_MASK_SUBSTREAM_BYTE 0xFFFF000000ULL
#define MPEG_STREAM_MASK_STREAM 0xFF00000000ULL
// The id whose handler gets every packet no other handler takes.
#define MPEG_STREAM_ID_CATCH_ALL 0xBDFF000000ULL
#define MPEG_STREAM_ID_KINDS 10      // entries of g_streamIds

// A PES header's PTS_DTS_flags (ISO/IEC 13818-1): which time stamps follow.
#define MPEG_PTS_PRESENT 0x2        // a presentation time stamp
#define MPEG_PTS_AND_DTS 0x3        // a presentation and then a decoding time stamp

// A stream id and the mask of its significant bits.
struct StreamIdMask {
    u64 id;
    u64 mask;
};

// What is kept of a pack's header.
struct PackHeader {
    s32 clockExtension;     // the system clock: its extension, its low 32 bits and its top one
    s32 clockLow;
    s32 clockHigh;
    s32 hasSystemHeader;    // a system header follows
};

// What is kept of a packet's header.
struct PacketHeader {
    u64 id;                 // the stream's
    s32 length;             // in bytes, from after this field
    s32 scrambling;
    s64 pts;                // the time stamps, -1 for none
    s64 dts;
    s32 payloadPosition;    // where the payload is, in bits
    s32 payloadSize;        // in bytes
    s32 position;           // where the packet is, in bits
};

// The pack and the packet being read.
struct DemultiplexedHeaders {
    PackHeader pack;
    u8 unused[8];
    PacketHeader packet;
};

// The length in bits of the optional fields that a packet header's flags announce, by those flags.
struct FieldLengths {
    u8 bits[16];
};

extern StreamIdMask g_streamIds[MPEG_STREAM_ID_KINDS];

// Returns the id the packets of a stream carry, from its kind (an index of g_streamIds) and number, or
// 0 for an unknown kind.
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

// Hands the packets in count bytes of packs, from data on in a ring buffer, to the handlers of their
// streams (SetStreamCallback), or else to the catch-all handler, until a handler returns 0. Returns the
// bytes read up to the last packet a handler accepted.
s32 DemultiplexPacks(MpegHandle* handle, u8* data, s32 count, u8* ringStart, s32 ringSize)
{
    BitReader bits;
    DemultiplexedHeaders headerStorage;
    MpegStreamPacket packet;

    DemultiplexedHeaders* headers = &headerStorage;
    MpegDecoder* decoder = handle->decoder;
    MpegStreamFn catchAll = NULL;
    void* catchAllArg = NULL;
    s32 keepGoing = 1;
    s32 i = 0;
    MpegStreamEntry* table = decoder->streamTable;
    InitBitReader(&bits, data, ringStart, ringSize);
    BitReader* reader = &bits;
    s32 result = 0;
    for (; !catchAll && i < decoder->streamCount; i++) {
        if (table[i].id == MPEG_STREAM_ID_CATCH_ALL) {
            catchAll = table[i].handler;
            catchAllArg = table[i].arg;
        }
    }
    // One pack at a time.
    for (;;) {
        if (PeekBits(reader, 32) == MPEG_PACK_START_CODE) {
            ParsePackHeader(reader, &headers->pack);
        }
        while (PeekBits(reader, 24) == MPEG_START_CODE_PREFIX && PeekBits(reader, 32) != MPEG_PACK_START_CODE &&
               PeekBits(reader, 32) != MPEG_PROGRAM_END_CODE && reader->consumed < count * 8 && keepGoing != 0) {
            ParsePacketHeader(decoder, reader, &headers->packet);
            if (reader->consumed > count * 8) {
                continue;
            }
            for (i = 0; i < decoder->streamCount; i++) {
                MpegStreamEntry* entry = &table[i];
                if (entry->id == (headers->packet.id & entry->mask)) {
                    packet.kind = MPEG_STREAM_PACKET;
                    packet.packet = GetPositionAhead(reader, headers->packet.position);
                    packet.payload = GetPositionAhead(reader, headers->packet.payloadPosition);
                    packet.pts = headers->packet.pts;
                    packet.payloadSize = headers->packet.payloadSize;
                    packet.dts = headers->packet.dts;
                    keepGoing = entry->handler(handle, &packet, entry->arg);
                    break;
                }
            }
            if (i == decoder->streamCount && catchAll) {
                packet.kind = MPEG_STREAM_PACKET;
                packet.packet = GetPositionAhead(reader, headers->packet.position);
                packet.payload = GetPositionAhead(reader, headers->packet.payloadPosition);
                packet.pts = headers->packet.pts;
                packet.payloadSize = headers->packet.payloadSize;
                packet.dts = headers->packet.dts;
                keepGoing = catchAll(handle, &packet, catchAllArg);
            }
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

// Hands the packets of a buffer that is not a ring to the handlers of their streams.
s32 DemultiplexBuffer(MpegHandle* handle, u8* data, s32 size)
{
    return DemultiplexPacks(handle, data, size, NULL, -1);
}

// The kinds of stream (GetStreamId).
StreamIdMask g_streamIds[MPEG_STREAM_ID_KINDS] = {
    { 0xE000000000ULL, MPEG_STREAM_MASK_STREAM },           // 0: a video stream
    { 0xBDFFC00000ULL, MPEG_STREAM_MASK_WHOLE },            // 1-4: private stream 1 sub-streams by their whole id
    { 0xBDFFA00000ULL, MPEG_STREAM_MASK_WHOLE },
    { 0xBDFFA10000ULL, MPEG_STREAM_MASK_WHOLE },
    { 0xBDFF900000ULL, MPEG_STREAM_MASK_WHOLE },
    { 0xC000000000ULL, MPEG_STREAM_MASK_STREAM },           // 5: an audio stream
    { 0xBD80000000ULL, MPEG_STREAM_MASK_SUBSTREAM_BYTE },   // 6-9: private stream 1 sub-streams by their top byte
    { 0xBDA0000000ULL, MPEG_STREAM_MASK_SUBSTREAM_BYTE },
    { 0xBD88000000ULL, MPEG_STREAM_MASK_SUBSTREAM_BYTE },
    { 0xBD90000000ULL, MPEG_STREAM_MASK_SUBSTREAM_BYTE },
};

// The library's identification string, 16 characters without a terminator.
char g_mpegLibraryVersion[] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'm', 'p', 'e', 'g', ' ', '2', '4', '2', '0' };

// Sets the handler of a stream, given by kind and number (GetStreamId), with its argument, and returns
// the one it replaces.
// Bug: the count of streams grows even when the stream already has a handler.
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
    if (i < MPEG_STREAM_CAPACITY) {
        MpegStreamEntry* entry = &entries[i];
        decoder->streamCount = count + 1;
        entry->id = id;
        entry->arg = arg;
        entry->handler = handler;
        entry->mask = g_streamIds[kind].mask;
    }
    return previous;
}

// Reads an MPEG-2 pack header, with the system header that may follow.
s32 ParsePackHeader(BitReader* reader, PackHeader* info)
{
    u32 i;
    u32 stuffing;
    u32 clockTop;
    u32 clockMiddle;
    u32 clockBottom;
    // The start code and the '01' of MPEG-2, then the 33-bit system clock in three pieces with marker
    // bits between them, and its extension.
    ReadBits(reader, 32 + 2);
    clockTop = ReadBits(reader, 3);
    ReadBit(reader);
    clockMiddle = ReadBits(reader, 15);
    ReadBit(reader);
    clockBottom = ReadBits(reader, 15);
    ReadBit(reader);
    info->clockExtension = ReadBits(reader, 9);
    // A marker, the multiplex rate, two markers and 5 reserved bits; then the stuffing's length.
    ReadBits(reader, 1 + 22 + 2 + 5);
    stuffing = ReadBits(reader, 3);
    info->clockHigh = (clockTop >> 2) & 1;
    info->clockLow = (clockTop << 30) | (clockMiddle << 15) | clockBottom;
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

// Skips a system header.
s32 ParseSystemHeader(BitReader* reader, PackHeader*)
{
    // The start code, the header's length and its fixed fields.
    ReadBits(reader, 32 + 16 + 8);
    ReadBits(reader, 40);
    // An entry for each stream.
    while (PeekBits(reader, 1) == 1) {
        ReadBits(reader, 24);
    }
    return 1;
}

// The flags: elementary stream rate (24 bits), trick mode (8), additional copy info (8) and CRC (16).
extern const FieldLengths g_packetOptionalFieldLengths = {
    { 0, 16, 8, 24, 8, 24, 16, 32, 24, 40, 32, 48, 32, 48, 40, 56 },
};

// Reads a time stamp of a packet header: a 4-bit prefix, then its 33 bits in three pieces, each
// followed by a marker bit.
static inline s64 ReadTimeStamp(BitReader* reader)
{
    u32 top, middle, bottom;
    ReadBits(reader, 4);
    top = ReadBits(reader, 3);
    ReadBit(reader);
    middle = ReadBits(reader, 15);
    ReadBit(reader);
    bottom = ReadBits(reader, 15);
    ReadBit(reader);
    u32 low = (top << 30) | (middle << 15) | bottom;
    return ((u64)((top >> 2) & 1) << 32) | low;
}

// Reads a packet's header and skips the packet. Returns 0 on a header a program stream may not have.
s32 ParsePacketHeader(MpegDecoder* decoder, BitReader* reader, PacketHeader* header)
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

    header->position = reader->consumed;
    optionalBits = g_packetOptionalFieldLengths;
    ReadBits(reader, 24);
    header->id = MPEG_STREAM_ID(ReadBits(reader, 8));
    header->length = ReadBits(reader, 16);
    header->dts = -1;
    header->pts = -1;
    // Every stream but padding, private stream 2 and the system streams has flags here, and the fields
    // they announce.
    if (header->id != MPEG_STREAM_ID(MPEG_STREAM_PROGRAM_MAP) && header->id != MPEG_STREAM_ID(MPEG_STREAM_PADDING)
        && header->id != MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_2) && header->id != MPEG_STREAM_ID(MPEG_STREAM_ECM)
        && header->id != MPEG_STREAM_ID(MPEG_STREAM_EMM) && header->id != MPEG_STREAM_ID(MPEG_STREAM_DIRECTORY)
        && header->id != MPEG_STREAM_ID(MPEG_STREAM_DSMCC) && header->id != MPEG_STREAM_ID(MPEG_STREAM_TYPE_E)) {
        // '10', the scrambling, then priority, alignment, copyright and original.
        ReadBits(reader, 2);
        header->scrambling = ReadBits(reader, 2);
        ReadBits(reader, 4);
        timeStampFlags = ReadBits(reader, 2);
        hasEscr = ReadBits(reader, 1);
        optionalFlags = ReadBits(reader, 4);
        hasExtension = ReadBits(reader, 1);
        headerDataLength = ReadBits(reader, 8);
        headerDataStart = reader->consumed;
        if (timeStampFlags & MPEG_PTS_PRESENT) {
            header->pts = ReadTimeStamp(reader);
        }
        if (timeStampFlags == MPEG_PTS_AND_DTS) {
            header->dts = ReadTimeStamp(reader);
        }
        // The other fields are skipped.
        if (hasEscr == 1) {
            ReadBits(reader, 48);
        }
        if (optionalFlags != 0) {
            ReadBits(reader, optionalBits.bits[optionalFlags]);
        }
        if (hasExtension == 1) {
            s32 hasPrivateData = ReadBits(reader, 1);
            s32 hasPackHeader = ReadBits(reader, 1);
            s32 hasSequenceCounter = ReadBits(reader, 1);
            s32 hasStdBuffer = ReadBits(reader, 1);
            ReadBits(reader, 3);
            s32 hasExtension2 = ReadBits(reader, 1);
            if (hasPrivateData == 1) {
                // 128 bits of private data
                ReadBits(reader, 48);
                ReadBits(reader, 48);
                ReadBits(reader, 32);
            }
            if (hasPackHeader == 1) {
                ReportMpegError(decoder, "pack_header_field_flag needs to be '0' in PS\n");
                return 0;
            }
            if (hasSequenceCounter == 1) {
                ReadBits(reader, 16);
            }
            if (hasStdBuffer == 1) {
                ReadBits(reader, 16);
            }
            if (hasExtension2 == 1) {
                ReadBit(reader);
                u32 count = ReadBits(reader, 7);
                for (u32 i = 0; i < count; i++) {
                    ReadBits(reader, 8);
                }
            }
        }
        // Skip the rest of the header, then the payload. The packet's length counts the three bytes of
        // flags and header length too. Private stream 1's payload starts with the sub-stream id.
        skip = headerDataLength - (s32)((reader->consumed - headerDataStart) >> 3);
        if (skip != 0) {
            SkipBytes(reader, skip);
        }
        rest = header->length - headerDataLength;
        payload = rest - 3;
        header->payloadSize = payload;
        header->payloadPosition = reader->consumed;
        if (header->id == MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_1)) {
            header->id |= ReadBits(reader, 32);
            payload = rest - 3 - 4;
        }
        if (payload != 0) {
            SkipBytes(reader, payload);
        }
    } else {
        // Private stream 2 also starts with a sub-stream id.
        if (header->id == MPEG_STREAM_ID(MPEG_STREAM_PROGRAM_MAP) || header->id == MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_2)
            || header->id == MPEG_STREAM_ID(MPEG_STREAM_ECM) || header->id == MPEG_STREAM_ID(MPEG_STREAM_EMM)
            || header->id == MPEG_STREAM_ID(MPEG_STREAM_DIRECTORY) || header->id == MPEG_STREAM_ID(MPEG_STREAM_DSMCC)
            || header->id == MPEG_STREAM_ID(MPEG_STREAM_TYPE_E)) {
            s32 remaining = header->length;
            if (header->id == MPEG_STREAM_ID(MPEG_STREAM_PRIVATE_2)) {
                header->id |= ReadBits(reader, 32);
                remaining -= 4;
            }
            if (remaining != 0) {
                SkipBytes(reader, remaining);
            }
        } else if (header->id == MPEG_STREAM_ID(MPEG_STREAM_PADDING)) {
            if (header->length != 0) {
                SkipBytes(reader, header->length);
            }
        }
    }
    return 1;
}
