// SPDX-License-Identifier: CC0-1.0
// The MPEG library's decoder (src/sdk/mpeg_decoder.cpp, mpeg_ipu_decode.cpp): the handle the game's
// code calls it by, and the decoder state that handle keeps (decoder). The fields are the ones the
// library's functions read; the state's first words are also the table of callbacks
// (SetMpegCallback sets one, RunMpegCallback runs one), and its last pointer leads back to the
// handle.
#ifndef MPEG_DECODER_H
#define MPEG_DECODER_H

#include "common.h"
#include "mpeg_block_part.h"

struct MpegHandle;
struct MpegDecoder;
struct MpegMessage;

// What SyncIpu (src/sdk/ipu_transfer.cpp) does: wait until the IPU is idle, or tell whether it is
// busy. The MPEG decoder waits (ResetMpegDmaAndIpu, mpeg_decoder.cpp).
enum IpuSyncMode {
    IPU_SYNC_WAIT = 0,  // wait until the IPU is idle
    IPU_SYNC_QUERY = 1, // return 1 while it is busy
};

// The IPU and its DMA channels as SaveIpuDmaChannels saves them (and RestoreIpuDmaChannels restores them): the
// input channel's address, tag address, quadword count and control, the output channel's
// address, count and control, then the IPU's bit position and control registers.
struct IpuDmaState {
    u32 inAddress;
    u32 inTagAddress;
    u32 inCount;
    u32 inControl;
    u32 outAddress;
    u32 outCount;
    u32 outControl;
    u32 bitPosition;
    u32 control;
};

// The ring the decoder allocates its work memory from: the area, how big it is, where the next
// allocation starts and the mark MarkMpegRing sets and RewindMpegRingToMark returns to.
struct MpegRing {
    u32 start;
    u32 size;
    u32 cursor;
    u32 mark;
};

// A callback of the decoder's table: RunMpegCallback runs the one at an index with its argument.
typedef s32 (*MpegCallbackFn)(MpegHandle*, MpegMessage*, s32);
struct MpegCallback {
    MpegCallbackFn fn;
    s32 arg;
};

// The kinds of MpegMessage, below.
enum MpegMessageKind {
    MPEG_MESSAGE_ERROR = 0,             // an error, with its text
    MPEG_MESSAGE_STALL = 1,             // the decoder waits for the IPU's input
    MPEG_MESSAGE_DMA_START = 2,         // a stretch of the decoder's DMA starts
    MPEG_MESSAGE_DMA_END = 3,           // and ends
    MPEG_MESSAGE_COLOR_CONVERSION = 4, // a color conversion is under way
    MPEG_MESSAGE_TIME_STAMPS = 5,       // asks for the time stamps of the picture just read
};

// A picture's coding type (pictureType) and structure (pictureStructure), as the stream codes them.
enum MpegPictureType {
    MPEG_PICTURE_I = 1,                 // intra
    MPEG_PICTURE_P = 2,                 // predicted
    MPEG_PICTURE_B = 3,                 // bidirectional
};
enum MpegPictureStructure {
    MPEG_STRUCTURE_TOP_FIELD = 1,
    MPEG_STRUCTURE_BOTTOM_FIELD = 2,
    MPEG_STRUCTURE_FRAME = 3,
};

// The slots of MpegDecoder::pictures: a set of four for the frame, one for the top fields and one
// for the bottom fields, each with the older and newer reference pictures (in display order),
// the picture being decoded (one of the others) and the spare that B pictures decode into.
enum MpegPictureSlot {
    MPEG_SLOT_OLDER_REFERENCE = 0,
    MPEG_SLOT_NEWER_REFERENCE = 1,
    MPEG_SLOT_CURRENT = 2,
    MPEG_SLOT_SPARE = 3,
    MPEG_SLOT_FRAME = 0,                // the sets' first slots
    MPEG_SLOT_TOP_FIELD = 4,
    MPEG_SLOT_BOTTOM_FIELD = 8,
};

// A message the decoder passes to the callback of its kind (RunMpegCallback runs it): the kind
// first, then whatever that kind carries. 0 is an error (its text), 1 the decoder waiting on the
// IPU, 2 and 3 the start and the end of a stretch of its DMA, 4 a color conversion under way,
// 5 a request for the time stamps of the picture just read.
struct MpegMessage {
    s32 kind;
};

// The kinds that carry nothing (the rest of the record is unused).
struct MpegSignal : MpegMessage {
    s32 reserved[7];
};

struct MpegErrorMessage : MpegMessage {
    const char* text;
};

struct MpegPositionQuery : MpegMessage {
    s64 pts;                // the callback sets them, -1 when it has none
    s64 dts;
};

// A packet the demultiplexer hands to its stream's handler (src/sdk/mpeg_demultiplexer.cpp): what
// kind of event it is, where the packet and its payload start in the ring buffer, the payload's
// size and the packet's two time stamps.
enum MpegStreamEvent { MPEG_STREAM_PACKET = 6 };

struct MpegStreamPacket {
    MpegStreamEvent kind;   // always MPEG_STREAM_PACKET here
    u8* packet;
    u8* payload;
    s32 payloadSize;
    u64 pts;
    u64 dts;
};

// A stream's handler: the handle, the packet and the argument registered with the handler.
typedef s32 (*MpegStreamFn)(MpegHandle*, MpegStreamPacket*, void*);

// One entry of the table the demultiplexer looks packets up in: the stream id, the mask of its
// significant bits, and the handler with its argument.
struct MpegStreamEntry {
    u64 id;
    u64 mask;
    MpegStreamFn handler;
    void* arg;              // the argument registered with the handler (SetStreamCallback), handed back to it
                            // by DemultiplexPacks: the caller's own, which the library never reads (the game's
                            // one caller, movie_player.cpp, registers its MoviePlayer for every stream)
};

// The two words the decoder keeps for one picture it outputs: its time stamps and the flags of
// its structure (OutputPictureIfDecoded's FillPictureOutputInfo writes them).
struct MpegPictureInfo {
    s64 pts;
    s64 dts;
    s64 flags;
};

// MpegPictureInfo::flags: the picture's coding type in bits 0-2, then these.
#define MPEG_INFO_STRUCTURE_SHIFT 3             // bits 3-4: the picture structure
#define MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT 5
#define MPEG_INFO_TOP_FIELD_FIRST_SHIFT 6
#define MPEG_INFO_PROGRESSIVE_FRAME_SHIFT 7
#define MPEG_INFO_PROGRESSIVE_SEQUENCE_SHIFT 8

// The pictures (or fields) a handle reports for one output (MpegHandle::info).
#define MPEG_OUTPUT_FIELD_COUNT 2

// What the library hands out: the decoder state (decoder) and the information about the last
// pictures output.
struct MpegHandle {
    s32 pictureWidth;       // the size the picture buffers were laid out for (AllocatePictureBuffers);
    s32 pictureHeight;      // the movie player sizes its GS packets by them
    s32 pictureIndex;       // the output picture's number counted from the first one output (0 for
                            // it), cleared by ResetMpegDecoder; StepMovieFrame builds its packets at 0
    MpegPictureInfo info[MPEG_OUTPUT_FIELD_COUNT]; // the first picture (or field) and the second field
    MpegDecoder* decoder;
};

// The picture display extension's center offsets (one per field displayed, up to three).
#define MPEG_CENTER_OFFSET_CAPACITY 3

// A picture buffer of the decoder, in three views of each of its three frames (the frame, its
// top field, its bottom field): its address, its size in pixels and in macroblocks, its time
// stamps, whether it has been decoded, and the sequence's and picture's parameters that were in
// force when it was (SelectPictureBuffer, where SelectPictureBuffer fills them in).
struct MpegPicture {
    u32 address;
    s32 width;
    s32 height;
    s32 mbWidth;
    s32 mbHeight;
    s64 pts;
    s64 dts;
    s32 decoded;            // cleared when the pictures are released (ReleaseMpegPictures)
    s32 pictureType;
    s32 pictureStructure;
    s32 progressiveSequence;
    s32 progressiveFrame;
    s32 topFieldFirst;
    s32 repeatFirstField;
    s32 centerHorizontal[MPEG_CENTER_OFFSET_CAPACITY];
    s32 centerVertical[MPEG_CENTER_OFFSET_CAPACITY];
    s32 displayWidth;
    s32 displayHeight;
};

// A motion vector: its horizontal and vertical components, in half pixels.
struct MpegMotionVector {
    s32 x;
    s32 y;
};

// The bits of a macroblock's type (MPEG-2 macroblock_type, as the IPU's table decodes it), which
// the decoder reads and the prediction is chosen by (mpeg_ipu_decode.cpp, mpeg_macroblock.cpp).
enum MpegMacroblockType {
    MPEG_MB_INTRA = 0x1,                // intra coded: no prediction
    MPEG_MB_PATTERN = 0x2,              // has a coded block pattern
    MPEG_MB_BACKWARD = 0x4,             // has backward motion vectors: predicted from the newer reference
    MPEG_MB_FORWARD = 0x8,              // has forward motion vectors: predicted from the older reference
    MPEG_MB_QUANT = 0x10,               // carries a new quantizer scale
    MPEG_MB_CODED = MPEG_MB_INTRA | MPEG_MB_PATTERN,    // has blocks to decode
};

// A macroblock's motion type (MPEG-2 frame_motion_type or field_motion_type).
enum MpegMotionType {
    MPEG_MOTION_FIELD = 1,              // field prediction
    MPEG_MOTION_FRAME = 2,              // frame prediction (frame pictures), 16x8 (field pictures)
    MPEG_MOTION_DUAL_PRIME = 3,
};

typedef void (*MpegBlockFn)(MpegBlockPart*);

// The predictions of one macroblock (MpegMacroblock::src0 and the rest).
#define MPEG_PREDICTION_CAPACITY 4

// One of the two macroblocks the decoder works on, one being predicted while the other has its
// residual added (the decoder's currentMacroblock): its two scratchpad buffers, the sources
// of its predictions, the routines that predict (and add) and their luma and chroma blocks, then
// the picture's address it goes to and the flags of what was decoded.
struct MpegMacroblock {
    u8* work;               // the scratchpad buffer the predictions are fetched to
    u8* output;             // the scratchpad buffer the IPU's output goes to
    u8* src0[MPEG_PREDICTION_CAPACITY]; // the source of each prediction's first transfer
    u8* src1[MPEG_PREDICTION_CAPACITY]; // and of its second
    MpegBlockFn luma[MPEG_PREDICTION_CAPACITY];
    MpegBlockFn chroma[MPEG_PREDICTION_CAPACITY];
    MpegBlockPart lumaPart[MPEG_PREDICTION_CAPACITY];
    MpegBlockPart chromaPart[MPEG_PREDICTION_CAPACITY];
    u8* destination;        // where the macroblock goes in the picture
    s32 count;              // the predictions
    s32 intra;
    s32 codedPattern;       // 1 for a decoded (not skipped) macroblock with a coded block pattern; never read
    s32 predicted;          // 1 for a non-intra macroblock: AddMacroblockResiduals runs its predictions
    s32 skipped;
};

// MpegDecoder::phase: how far the decoder has got with its pictures.
enum MpegDecoderPhase {
    MPEG_PHASE_IDLE = 0,        // no picture decoded yet
    MPEG_PHASE_DECODING = 1,    // a picture decoded (the handle's picture index is reset then)
    MPEG_PHASE_OUTPUT = 2,      // a picture output (SignalPictureReady keeps its number)
};

// MpegDecoder::overridePhase: the state of the override of the next time stamp (overridePts).
enum MpegOverridePhase {
    MPEG_OVERRIDE_NONE = 0,
    MPEG_OVERRIDE_ARMED = 1,    // due once the next picture is decoded; no code arms it
    MPEG_OVERRIDE_DUE = 2,      // FillPictureOutputInfo gives the next output picture overridePts
};

// The message kinds the decoder has a callback for (MpegDecoder::callbacks), the picture coding
// types it counts (pictureLimit, pictureCount, by type - 1), its frame buffers, the views of
// them (a frame, its top field and its bottom field each), the slots that point at those views
// (MpegPictureSlot), and the macroblocks it alternates between.
#define MPEG_CALLBACK_COUNT 7
#define MPEG_PICTURE_TYPE_COUNT 3
#define MPEG_FRAME_BUFFER_COUNT 3
#define MPEG_PICTURE_VIEW_COUNT 9
#define MPEG_PICTURE_SLOT_COUNT 12
#define MPEG_MACROBLOCK_COUNT 2

// The state of one decoder: the sequence and picture headers it has read, its pictures, and the
// IPU's registers as it last left them.
struct MpegDecoder {
    s32 ended;              // the sequence's end code was read
    s32 pending;            // pictures decoded and not yet output
    s32 phase;              // an MpegDecoderPhase
    MpegCallback callbacks[MPEG_CALLBACK_COUNT]; // the table SetMpegCallback fills in and RunMpegCallback runs
    MpegStreamEntry* streamTable; // the demultiplexer's table (0x40 entries)
    s32 streamCount;
    IpuDmaState dmaState;   // saved and restored around the IPU's use (SaveMpegDmaState, RestoreMpegDmaState)
    s32 runningTimeStamps;  // set, a picture without a time stamp gets one from the last (FillPictureOutputInfo); always 0
    s64 frameDuration;      // a frame's time in time-stamp units [inference]: FillPictureOutputInfo
                            // makes a missing time stamp lastPts + frameDuration * lastFieldUnits / 2
    s32 lastPts;            // -1 when none
    s64 lastFieldUnits;
    s32 halfTickCount;      // counts the odd halves FillPictureOutputInfo's time stamps drop;
                            // its parity rounds every other one up [inference]
    s32 pictureLimit[MPEG_PICTURE_TYPE_COUNT]; // how many I, P and B pictures to decode (-1: all), by type - 1
    s32 pictureCount[MPEG_PICTURE_TYPE_COUNT]; // how many of each have been decoded
    s32 firstPictureNumber;
    s32 convertColors;     // set by DecodeMpegPicture before it runs the picture loop
    s32 outputCenterHorizontal[MPEG_CENTER_OFFSET_CAPACITY]; // the output picture's display extension
    s32 outputCenterVertical[MPEG_CENTER_OFFSET_CAPACITY];
    s32 outputDisplayWidth;
    s32 outputDisplayHeight;
    s32 firstStructure;     // the first picture's structure
    u32 outputBuffer;       // where the picture is written (DecodeMpegPicture sets it)
    s32 outputWidth;
    s32 outputHeight;
    s32 outputMacroblocks;
    s32 olderReferenceLost; // like brokenLink, makes a B picture of an open group drop the older reference; only ever cleared
    s64 overridePts;        // -1 when none
    s32 overridePhase;      // an MpegOverridePhase
    u32 frameBuffer[MPEG_FRAME_BUFFER_COUNT]; // the three frames' addresses
    MpegRing ring;
    s32 pictureNumber;
    s32 errored;
    s32 secondField;        // a first field was decoded and its second has not been
    s32 width;
    s32 height;
    s32 mbWidth;
    s32 mbHeight;
    u32 bitRate;
    u32 vbvBufferSize;
    s32 progressiveSequence;
    s32 chromaFormat;
    s32 matrixCoefficients; // the sequence display extension's matrix coefficients (its third
                            // color byte, ReadSequenceDisplayExtension); 5 for an MPEG-1 stream
    s32 displayWidth;
    s32 displayHeight;
    s32 pictureType;        // 1 intra, 2 predicted, 3 bidirectional
    s32 fullPelForward;
    s32 forwardFCode;
    s32 fullPelBackward;
    s32 backwardFCode;
    s32 fCode[4];
    s32 pictureStructure;   // 1 top field, 2 bottom field, 3 frame
    s32 topFieldFirst;
    s32 framePredFrameDct;
    s32 concealmentMotionVectors;
    s32 repeatFirstField;
    s32 progressiveFrame;
    s32 centerHorizontal[MPEG_CENTER_OFFSET_CAPACITY]; // the picture display extension's offsets (ReadPictureDisplayExtension)
    s32 centerVertical[MPEG_CENTER_OFFSET_CAPACITY];
    s32 closedGop;
    s32 brokenLink;
    s32 pictureOrder;
    s32 dcReset;
    s32 quantizerScale;
    MpegPicture* pictures[MPEG_PICTURE_SLOT_COUNT];
    MpegPicture views[MPEG_PICTURE_VIEW_COUNT];
    MpegMacroblock macroblock[MPEG_MACROBLOCK_COUNT];
    s32 currentMacroblock;
    s32 pictureStartFlag;   // cleared with currentMacroblock at each picture's start; never read
    u32 windowInvalid;      // the IPU's setting, as SendIpuCommand last wrote it
    u8* scratchDestination; // the scratchpad buffer the macroblock is assembled in
    s32 pictureReady;
    s64 pts;                // the picture's time stamps, as the callback of kind 5 gave them (-1: none)
    s64 dts;
    s32 window;
    s32 windowBits;         // how many bits of window are still unread (32 when it is full)
    s32 loadIntraMatrix;
    s32 loadNonIntraMatrix;
    s32 mpeg2;
    s32 orderBase;          // the first picture order of the group of pictures
    s32 maxOrder;           // the highest picture order so far
    s32 gopStart;           // set by a group of pictures header, cleared by the first picture after it
    MpegHandle* handle;     // the handle the decoder belongs to
};

typedef char check_MpegPicture[sizeof(MpegPicture) == 0x68 ? 1 : -1];
typedef char check_MpegBlockPart[sizeof(MpegBlockPart) == 0x1C ? 1 : -1];
typedef char check_MpegMacroblock[sizeof(MpegMacroblock) == 0x140 ? 1 : -1];
typedef char check_MpegHandle[sizeof(MpegHandle) == 0x48 ? 1 : -1];
typedef char check_MpegDecoder[sizeof(MpegDecoder) == 0x860 ? 1 : -1];

#endif
