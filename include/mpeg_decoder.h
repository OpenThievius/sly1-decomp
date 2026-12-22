// SPDX-License-Identifier: CC0-1.0
// The MPEG library's decoder: the handle its callers hold, and the decoder state behind it.
#ifndef MPEG_DECODER_H
#define MPEG_DECODER_H

#include "common.h"
#include "mpeg_block_part.h"

struct MpegHandle;
struct MpegDecoder;
struct MpegMessage;

// The modes of SyncIpu (src/sdk/ipu_transfer.cpp).
enum IpuSyncMode {
    IPU_SYNC_WAIT = 0,  // wait until the IPU is idle
    IPU_SYNC_QUERY = 1, // return 1 while it is busy
};

// The registers of the IPU and its two DMA channels, saved while the IPU is stopped
// (SaveIpuDmaChannels, RestoreIpuDmaChannels).
struct IpuDmaState {
    u32 inAddress;          // the input channel's MADR, TADR, QWC and CHCR
    u32 inTagAddress;
    u32 inCount;
    u32 inControl;
    u32 outAddress;         // the output channel's MADR, QWC and CHCR
    u32 outCount;
    u32 outControl;
    u32 bitPosition;        // IPU_BP
    u32 control;            // IPU_CTRL
};

// The memory the decoder allocates from.
struct MpegRing {
    u32 start;
    u32 size;
    u32 cursor;             // where the next allocation starts
    u32 mark;               // where RewindMpegRingToMark returns the cursor to
};

// What the decoder calls for a kind of message, with the argument registered for it.
typedef s32 (*MpegCallbackFn)(MpegHandle* handle, MpegMessage* message, void* arg);
struct MpegCallback {
    MpegCallbackFn fn;
    void* arg;
};

// What a message tells or asks (MpegMessage::kind).
enum MpegMessageKind {
    MPEG_MESSAGE_ERROR = 0,             // an error, with its text
    MPEG_MESSAGE_STALL = 1,             // the decoder waits for the IPU's input
    MPEG_MESSAGE_DMA_START = 2,         // a stretch of the decoder's DMA starts
    MPEG_MESSAGE_DMA_END = 3,           // and ends
    MPEG_MESSAGE_COLOR_CONVERSION = 4,  // a color conversion is under way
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

// A message to the callback of its kind (RunMpegCallback), followed by what the kind carries.
struct MpegMessage {
    s32 kind;               // an MpegMessageKind
};

// A message that carries nothing.
struct MpegSignal : MpegMessage {
    s32 unused[7];
};

// MPEG_MESSAGE_ERROR.
struct MpegErrorMessage : MpegMessage {
    const char* text;
};

// MPEG_MESSAGE_TIME_STAMPS: the callback fills in the time stamps, or leaves -1.
struct MpegPositionQuery : MpegMessage {
    s64 pts;
    s64 dts;
};

// What the demultiplexer calls a stream's handler for.
enum MpegStreamEvent { MPEG_STREAM_PACKET = 6 };

// A packet the demultiplexer hands to its stream's handler (src/sdk/mpeg_demultiplexer.cpp).
struct MpegStreamPacket {
    MpegStreamEvent kind;
    u8* packet;             // the packet and its payload, in the demultiplexer's input
    u8* payload;
    s32 payloadSize;
    u64 pts;                // the packet's time stamps
    u64 dts;
};

// A stream's handler: the handle, the packet and the argument registered with the handler.
typedef s32 (*MpegStreamFn)(MpegHandle* handle, MpegStreamPacket* packet, void* arg);

// A stream the demultiplexer has a handler for (SetStreamCallback).
struct MpegStreamEntry {
    u64 id;
    u64 mask;               // the bits of id a packet's must match
    MpegStreamFn handler;
    void* arg;
};

// What the decoder tells of a picture it outputs.
struct MpegPictureInfo {
    s64 pts;
    s64 dts;
    s64 flags;              // MPEG_INFO_*
};

// MpegPictureInfo::flags: the picture's coding type in bits 0-2, then these.
#define MPEG_INFO_STRUCTURE_SHIFT 3             // bits 3-4: the picture structure
#define MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT 5
#define MPEG_INFO_TOP_FIELD_FIRST_SHIFT 6
#define MPEG_INFO_PROGRESSIVE_FRAME_SHIFT 7
#define MPEG_INFO_PROGRESSIVE_SEQUENCE_SHIFT 8

// The pictures (or fields) a handle reports for one output (MpegHandle::info).
#define MPEG_OUTPUT_FIELD_COUNT 2

// What a caller of the library holds.
struct MpegHandle {
    s32 pictureWidth;       // the movie's size
    s32 pictureHeight;
    s32 pictureIndex;       // the number of the last picture output, from 0
    MpegPictureInfo info[MPEG_OUTPUT_FIELD_COUNT]; // the first picture (or field) and the second field
    MpegDecoder* decoder;
};

// The picture display extension's center offsets (one per field displayed, up to three).
#define MPEG_CENTER_OFFSET_CAPACITY 3

// One view of a frame buffer: the whole frame, its top field or its bottom field.
struct MpegPicture {
    u32 address;
    s32 width;              // in pixels
    s32 height;
    s32 mbWidth;            // in macroblocks
    s32 mbHeight;
    s64 pts;
    s64 dts;
    s32 decoded;            // it holds a picture
    s32 pictureType;        // the headers' values when it was decoded (SelectPictureBuffer)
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

// The bits of a macroblock's type (MPEG-2 macroblock_type, as the IPU's table decodes it).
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

// One of the two macroblocks the decoder works on: one is predicted while the other has its residual
// added.
struct MpegMacroblock {
    u8* work;               // the scratchpad buffer the predictions are fetched to
    u8* output;             // the scratchpad buffer the IPU's output goes to
    u8* src0[MPEG_PREDICTION_CAPACITY]; // the source of each prediction's first transfer
    u8* src1[MPEG_PREDICTION_CAPACITY]; // and of its second
    MpegBlockFn luma[MPEG_PREDICTION_CAPACITY]; // the routines that predict or average each one's blocks
    MpegBlockFn chroma[MPEG_PREDICTION_CAPACITY];
    MpegBlockPart lumaPart[MPEG_PREDICTION_CAPACITY];
    MpegBlockPart chromaPart[MPEG_PREDICTION_CAPACITY];
    u8* destination;        // where the macroblock goes in the picture
    s32 count;              // the predictions
    s32 intra;
    s32 codedPattern;       // it has a residual; unused
    s32 predicted;          // it is not an intra macroblock, so FinishMacroblock runs its predictions
    s32 skipped;
};

// MpegDecoder::phase: how far the decoder has got with its pictures.
enum MpegDecoderPhase {
    MPEG_PHASE_IDLE = 0,        // no picture decoded yet
    MPEG_PHASE_DECODING = 1,    // a picture decoded, none output yet
    MPEG_PHASE_OUTPUT = 2,      // a picture output
};

// MpegDecoder::overridePhase: when overridePts replaces a picture's own time stamp.
enum MpegOverridePhase {
    MPEG_OVERRIDE_NONE = 0,
    MPEG_OVERRIDE_ARMED = 1,    // due once the next picture is decoded; no code arms it
    MPEG_OVERRIDE_DUE = 2,      // the next picture output gets it
};

#define MPEG_CALLBACK_COUNT 7           // one for each kind of message
#define MPEG_PICTURE_TYPE_COUNT 3
#define MPEG_FRAME_BUFFER_COUNT 3
#define MPEG_PICTURE_VIEW_COUNT 9       // three of each frame buffer
#define MPEG_PICTURE_SLOT_COUNT 12      // four of each kind of view (MpegPictureSlot)
#define MPEG_MACROBLOCK_COUNT 2
#define MPEG_STREAM_CAPACITY 64         // the streams that can have a handler
#define MPEG_MACROBLOCK_BYTES 384       // a macroblock in a picture: 16x16 luma and two 8x8 chroma bytes

// The state of a decoder.
struct MpegDecoder {
    s32 ended;              // the sequence's end code was read
    s32 pending;            // pictures decoded and not yet output
    s32 phase;              // an MpegDecoderPhase
    MpegCallback callbacks[MPEG_CALLBACK_COUNT]; // by MpegMessageKind
    MpegStreamEntry* streamTable; // the streams with a handler
    s32 streamCount;
    IpuDmaState dmaState;   // the IPU's registers while the decoder does not run
    s32 runningTimeStamps;  // a picture without a time stamp gets one from the last; no code sets it
    s64 frameDuration;      // a frame's time in time-stamp units, for runningTimeStamps
    s32 lastPts;            // the last picture's time stamp, -1 for none
    s64 lastFieldUnits;     // how many fields the last picture shows for
    s32 halfTickCount;      // the odd halves runningTimeStamps has dropped: every other one rounds up
    s32 pictureLimit[MPEG_PICTURE_TYPE_COUNT]; // how many I, P and B pictures to decode (-1: all), by type - 1
    s32 pictureCount[MPEG_PICTURE_TYPE_COUNT]; // how many of each have been decoded
    s32 firstPictureNumber;
    s32 convertColors;      // the output pictures are converted to RGB
    s32 outputCenterHorizontal[MPEG_CENTER_OFFSET_CAPACITY]; // the output picture's display extension
    s32 outputCenterVertical[MPEG_CENTER_OFFSET_CAPACITY];
    s32 outputDisplayWidth;
    s32 outputDisplayHeight;
    s32 firstStructure;     // the first picture's structure
    u32 outputBuffer;       // where the picture is written
    s32 outputWidth;
    s32 outputHeight;
    s32 outputMacroblocks;
    s32 olderReferenceLost; // like brokenLink, a B picture of an open group drops the older reference; no code sets it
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
    s32 matrixCoefficients; // the sequence display extension's; 5 for an MPEG-1 stream
    s32 displayWidth;
    s32 displayHeight;
    s32 pictureType;        // an MpegPictureType
    s32 fullPelForward;
    s32 forwardFCode;
    s32 fullPelBackward;
    s32 backwardFCode;
    s32 fCode[4];
    s32 pictureStructure;   // an MpegPictureStructure
    s32 topFieldFirst;
    s32 framePredFrameDct;
    s32 concealmentMotionVectors;
    s32 repeatFirstField;
    s32 progressiveFrame;
    s32 centerHorizontal[MPEG_CENTER_OFFSET_CAPACITY]; // the picture display extension's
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
    s32 pictureStartFlag;   // cleared at each picture's start; unused
    u32 windowInvalid;      // the IPU's setting, as SendIpuCommand last wrote it
    u8* scratchDestination; // the scratchpad buffer the macroblock is assembled in
    s32 pictureReady;
    s64 pts;                // the picture's time stamps, -1 for none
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
