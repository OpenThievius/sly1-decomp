// SPDX-License-Identifier: CC0-1.0
// The MPEG library's front end: setting up a decoder and its callbacks, the loop that decodes the next
// picture, and the sequence header with its extensions.
#include "common.h"
#include "mpeg_decoder.h"
#include "ee_registers.h"
#include "functions/ipu_reset.h"
#include "functions/ipu_transfer.h"
#include "functions/mpeg_ipu_decode.h"
#include "functions/text_format.h"
#include "functions/memory_set.h"
#include "functions/mpeg_decoder.h"
#include "kernel_calls.h"
#include "functions/iop_reset.h"

// The scratchpad holds two macroblock buffers, each a work area and an output area, and after them the
// macroblock being predicted.
#define MPEG_SPR_WORK_BYTES 0x1800
#define MPEG_SPR_OUTPUT_BYTES 768
#define MPEG_SPR_BUFFER_BYTES (MPEG_SPR_WORK_BYTES + MPEG_SPR_OUTPUT_BYTES)
#define MPEG_SCRATCH_DESTINATION (EE_SCRATCHPAD + 2 * MPEG_SPR_BUFFER_BYTES)
// The work area kept for the decoder's state; the rest is its ring buffer.
#define MPEG_DECODER_AREA_SIZE 0x10C0
// What the library decodes.
#define MPEG_MAX_HEIGHT 2800
#define MPEG_PROFILE_LEVEL_MAIN_MAIN 0x48      // main profile at main level
#define MPEG_PROFILE_LEVEL_SIMPLE_MAIN 0x58    // simple profile at main level
#define MPEG_PROFILE_LEVEL_MAIN_HIGH 0x44      // main profile at high level
#define MPEG_CHROMA_420 1
#define MPEG_MATRIX_BT470_BG 5             // the matrix coefficients of ITU-R BT.470-2 System B, G
#define MPEG_PICTURE_ALIGN 64              // output and picture buffers start on 64 bytes
// What ParseMpegHeaders gives besides an MpegPictureType: the end of the stream, and MPEG-1's DC-only
// pictures.
#define MPEG_PICTURE_LOOP_END 0
#define MPEG_PICTURE_D 4

// The default quantizer matrices, in zigzag order; the IPU's DMA reads them.
u8 g_defaultIntraQuantizer[64] __attribute__((aligned(64))) = {
    8, 16, 16, 19, 16, 19, 22, 22,
    22, 22, 22, 22, 26, 24, 26, 27,
    27, 27, 26, 26, 26, 26, 27, 27,
    27, 29, 29, 29, 34, 34, 34, 29,
    29, 29, 27, 27, 29, 29, 32, 32,
    34, 34, 37, 38, 37, 35, 35, 34,
    35, 38, 38, 40, 40, 40, 48, 48,
    46, 46, 56, 56, 58, 69, 69, 83,
};
u8 g_defaultNonIntraQuantizer[] = {
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 16, 16, 16,
};

// Initializes the MPEG library: stops the IPU's DMA channels and resets the IPU.
void InitMpegLibrary(void)
{
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_FROM_IPU_CHCR) &= ~DMA_CHCR_STR;
    EE_REGISTER(DMA_TO_IPU_CHCR) &= ~DMA_CHCR_STR;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
    EE_REGISTER(DMA_FROM_IPU_QWC) = 0;
    EE_REGISTER(DMA_TO_IPU_QWC) = 0;
    ResetIpu();
}

// Sets up a decoder in a work area. Returns 0 when the area is too small; the result is never set otherwise, and the
// caller does not use it.
s32 CreateMpegDecoder(MpegHandle* handle, u8* mem, u32 size)
{
    FillMemory(mem, 0, size);
    u32 base = ((u32)(mem + 3) >> 2) << 2;
    MpegDecoder* decoder = (MpegDecoder*)base;
    s32 alignBytes = base - (u32)mem;
    u32 rest = size - alignBytes;
    if (rest < MPEG_DECODER_AREA_SIZE) {
        ReportMpegError(decoder, "The size of work area is too small");
        return 0;
    }
    handle->decoder = decoder;
    rest -= MPEG_DECODER_AREA_SIZE;
    InitMpegRing(&decoder->ring, base + MPEG_DECODER_AREA_SIZE, rest);
    handle->pictureWidth = 0;
    handle->pictureHeight = 0;
    handle->pictureIndex = 0;
    handle->info[0].pts = -1;
    handle->info[0].dts = -1;
    handle->info[0].flags = 0;
    handle->info[1].pts = -1;
    handle->info[1].dts = -1;
    handle->info[1].flags = 0;
    decoder->outputCenterHorizontal[0] = 0;
    decoder->outputCenterHorizontal[1] = 0;
    decoder->outputCenterHorizontal[2] = 0;
    decoder->outputCenterVertical[0] = 0;
    decoder->outputCenterVertical[1] = 0;
    decoder->outputCenterVertical[2] = 0;
    decoder->outputDisplayWidth = 0;
    decoder->outputDisplayHeight = 0;
    decoder->firstStructure = 0;
    decoder->outputBuffer = 0;
    decoder->outputWidth = 0;
    decoder->outputHeight = 0;
    decoder->outputMacroblocks = 0;
    decoder->olderReferenceLost = 0;
    decoder->overridePhase = MPEG_OVERRIDE_NONE;
    decoder->callbacks[MPEG_MESSAGE_ERROR].fn = NULL;
    decoder->callbacks[MPEG_MESSAGE_STALL].fn = NULL;
    decoder->callbacks[MPEG_MESSAGE_COLOR_CONVERSION].fn = NULL;
    decoder->callbacks[MPEG_MESSAGE_TIME_STAMPS].fn = NULL;
    decoder->callbacks[MPEG_STREAM_PACKET].fn = NULL;
    decoder->overridePts = -1;
    decoder->callbacks[MPEG_MESSAGE_DMA_START].fn = (MpegCallbackFn)SaveMpegDmaState;
    decoder->callbacks[MPEG_MESSAGE_DMA_END].fn = (MpegCallbackFn)RestoreMpegDmaState;
    u32 table = AllocateFromMpegRing(decoder, &decoder->ring, MPEG_STREAM_CAPACITY * sizeof(MpegStreamEntry), 8);
    decoder->streamCount = 0;
    decoder->frameBuffer[0] = 0;
    decoder->frameBuffer[1] = 0;
    decoder->frameBuffer[2] = 0;
    decoder->runningTimeStamps = 0;
    decoder->frameDuration = 0;
    decoder->lastPts = -1;
    decoder->lastFieldUnits = 0;
    decoder->halfTickCount = 0;
    decoder->firstPictureNumber = 0;
    decoder->pictureLimit[0] = -1;
    decoder->pictureLimit[1] = -1;
    decoder->pictureLimit[2] = -1;
    decoder->handle = handle;
    decoder->streamTable = (MpegStreamEntry*)table;
    decoder->convertColors = 1;
    SetUpMpegScratchpadBuffers(decoder);
    ResetMpegDecoder(handle);
    ReleaseMpegPictures(handle);
    // The current slots are set for each picture.
    decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE] = &decoder->views[0];
    decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE] = &decoder->views[1];
    decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_SPARE] = &decoder->views[2];
    decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE] = &decoder->views[3];
    decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE] = &decoder->views[4];
    decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_SPARE] = &decoder->views[5];
    decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE] = &decoder->views[6];
    decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE] = &decoder->views[7];
    decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_SPARE] = &decoder->views[8];
    MarkMpegRing(&decoder->ring);
    decoder->maxOrder = -1;
    decoder->gopStart = 0;
    decoder->orderBase = 0;
    decoder->scratchDestination = (u8*)MPEG_SCRATCH_DESTINATION;
}

// Releases a decoder, which has nothing to release.
s32 DeleteMpegDecoder(MpegHandle*)
{
    return 1;
}

// Decodes the next picture into a buffer of the given size in macroblocks.
s32 DecodeMpegPicture(MpegHandle* self, void* picture, s32 macroblocks)
{
    MpegDecoder* decoder = self->decoder;
    decoder->convertColors = 1;
    decoder->outputBuffer = ((u32)picture & EE_PHYSICAL_MASK) | EE_UNCACHED;
    decoder->outputMacroblocks = macroblocks;
    decoder->outputHeight = 0;
    decoder->outputWidth = 0;
    return RunMpegPictureLoop(self);
}

// Whether the decoder has reached the end of the stream.
s32 IsMpegStreamEnded(MpegHandle* self)
{
    return self->decoder->ended;
}

// Readies a decoder for another stream.
void ResetMpegDecoder(MpegHandle* self)
{
    MpegDecoder* decoder = self->decoder;
    decoder->ended = 0;
    decoder->pending = 0;
    decoder->phase = MPEG_PHASE_IDLE;
    self->pictureIndex = 0;
    decoder->firstPictureNumber = 0;
    decoder->lastPts = -1;
    ResetMpegDmaAndIpu(decoder);
    decoder->pictureNumber = 0;
    ResetMpegPictureMode(decoder);
}

// Forgets the reference pictures, so their buffers can be reused.
s32 ReleaseMpegPictures(MpegHandle* self)
{
    MpegDecoder* decoder = self->decoder;
    if (decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]) {
        decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
    }
    if (decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]) {
        decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
    }
    if (decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]) {
        decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
    }
    if (decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE]) {
        decoder->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE]->decoded = 0;
    }
    if (decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]) {
        decoder->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded = 0;
    }
    if (decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]) {
        decoder->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded = 0;
    }
    return 1;
}

// Sets the callback for a kind of message (MpegMessageKind) with its argument and returns the one it
// replaces.
MpegCallbackFn SetMpegCallback(MpegHandle* self, s32 kind, MpegCallbackFn fn, void* arg)
{
    MpegDecoder* decoder = self->decoder;
    MpegCallbackFn previous = decoder->callbacks[kind].fn;
    decoder->callbacks[kind].arg = arg;
    decoder->callbacks[kind].fn = fn;
    return previous;
}

// Runs the callback for a message, if there is one.
s32 RunMpegCallback(MpegHandle* self, MpegMessage* message)
{
    s32 result = 0;
    if (self) {
        MpegDecoder* decoder = self->decoder;
        if (decoder) {
            MpegCallbackFn fn = decoder->callbacks[message->kind].fn;
            if (fn) {
                result = fn(self, message, decoder->callbacks[message->kind].arg);
            }
        }
    }
    return result;
}

// Tells the callback that the decoder waits for the IPU.
s32 RunMpegStallCallback(MpegHandle* self)
{
    MpegSignal signal;
    signal.kind = MPEG_MESSAGE_STALL;
    return RunMpegCallback(self, &signal);
}

// Sets up a ring in the given memory.
void InitMpegRing(MpegRing* ring, u32 start, u32 size)
{
    ring->start = start;
    ring->size = size;
    ring->cursor = start;
    ring->mark = start;
}

// Marks a ring's position for RewindMpegRingToMark.
void MarkMpegRing(MpegRing* ring)
{
    ring->mark = ring->cursor;
}

// Frees all that was allocated from a ring since MarkMpegRing.
s32 RewindMpegRingToMark(MpegRing* ring)
{
    s32 value = ring->mark;
    ring->cursor = value;
    return value;
}

// Allocates an aligned block from a decoder's ring.
s32 AllocateFromMpegRing(MpegDecoder* owner, MpegRing* ring, u32 size, u32 align)
{
    u32 base = (ring->cursor + align - 1) / align * align;
    u32 end = base + size;
    if (ring->start + ring->size >= end) {
        ring->cursor = end;
        return base;
    }
    ReportMpegError(owner, "work area size is too small");
    return 0;
}

// Reads headers and decodes pictures until one is ready to show or the stream ends.
s32 RunMpegPictureLoop(MpegHandle* self)
{
    s32 header = 1;
    s32 step = 0;
    MpegDecoder* decoder = self->decoder;
    decoder->ended = 0;
    if ((decoder->outputBuffer & (MPEG_PICTURE_ALIGN - 1)) != 0) {
        ReportMpegErrorFormat(decoder, "image buffer needs to be aligned to 64byte boundary(0x%08x)",
                              decoder->outputBuffer);
        return -1;
    }
    decoder->pictureReady = 0;
    for (;;) {
        // The next picture header (in MPEG-2, the next one starting a frame).
        if (step != -1) {
            do {
                header = ParseMpegHeaders(decoder);
                if (header == MPEG_PICTURE_LOOP_END) {
                    break;
                }
                if (decoder->pictureStructure == decoder->firstStructure) {
                    break;
                }
            } while (decoder->mpeg2 != 0);
        }
        switch (header) {
        case MPEG_PICTURE_LOOP_END:
            FlushPendingPicture(self);
            decoder->ended = 1;
            break;
        case MPEG_PICTURE_I:
            decoder->pictureCount[MPEG_PICTURE_B - 1] = 0;
            decoder->pictureCount[MPEG_PICTURE_P - 1] = 0;
            decoder->pictureCount[MPEG_PICTURE_I - 1] = 0;
            step = DecodePictureByStructure(self, 0, decoder->pictureLimit[MPEG_PICTURE_I - 1]);
            decoder->pictureCount[MPEG_PICTURE_I - 1]++;
            break;
        case MPEG_PICTURE_P:
            step = DecodePictureByStructure(self, decoder->pictureCount[MPEG_PICTURE_P - 1],
                                            decoder->pictureLimit[MPEG_PICTURE_P - 1]);
            decoder->pictureCount[MPEG_PICTURE_P - 1]++;
            break;
        case MPEG_PICTURE_B:
        case MPEG_PICTURE_D:
            step = DecodePictureByStructure(self, decoder->pictureCount[MPEG_PICTURE_B - 1],
                                            decoder->pictureLimit[MPEG_PICTURE_B - 1]);
            decoder->pictureCount[MPEG_PICTURE_B - 1]++;
            break;
        }
        if (decoder->pictureReady != 0 || decoder->ended != 0) {
            break;
        }
    }
    return 1;
}

// Decodes a picture into the buffer chosen for it; whether it was decoded.
static inline s8 SelectAndDecodeFrame(MpegDecoder* decoder)
{
    s32 selected = SelectPictureBuffer(decoder, 0);
    s8 decoded = 0;
    if (selected != 0) {
        decoded = DecodePictureData(decoder) != 0;
    }
    return decoded;
}

// Decodes a frame picture, unless as many of its type as the limit allows have been already.
s32 DecodeFramePicture(MpegHandle* self, s32 count, s32 limit)
{
    s32 result;
    MpegDecoder* decoder = self->decoder;
    s32 stalled = 0;

    if (limit == -1 || count < limit) {
        if (decoder->phase == MPEG_PHASE_IDLE) {
            self->pictureIndex = 0;
            decoder->phase = MPEG_PHASE_DECODING;
        }
        result = SelectAndDecodeFrame(decoder);
    } else {
        result = SelectPictureBuffer(decoder, 0);
        stalled = 1;
        RunMpegStallCallback(self);
    }
    OutputPictureIfDecoded(decoder, decoder->pictureNumber, decoder->pending);
    if (decoder->pictureStructure != MPEG_STRUCTURE_FRAME && stalled == 0) {
        decoder->secondField = (decoder->secondField == 0);
    }
    self->pictureIndex = decoder->pictureNumber - decoder->firstPictureNumber;
    if (decoder->secondField == 0) {
        decoder->pictureNumber++;
        decoder->pending++;
    }
    return result;
}

// Decodes a frame picture, or a pair of field pictures.
s32 DecodePictureByStructure(MpegHandle* self, s32 count, s32 limit)
{
    if (self->decoder->pictureStructure != MPEG_STRUCTURE_FRAME) {
        return DecodeFieldPicture(self, count, limit);
    }
    return DecodeFramePicture(self, count, limit);
}

// Decodes a pair of field pictures, unless as many of their type as the limit allows have been already.
// Returns -1 when the second is not the other field.
s32 DecodeFieldPicture(MpegHandle* self, s32 count, s32 limit)
{
    s32 belowLimit = 0;

    MpegDecoder* decoder = self->decoder;
    decoder->secondField = 0;
    if (limit == -1 || count < limit) {
        belowLimit = 1;
    }
    if (decoder->phase == MPEG_PHASE_IDLE) {
        self->pictureIndex = 0;
        decoder->phase = MPEG_PHASE_DECODING;
    }
    if (SelectPictureBuffer(decoder, 0) != 0 && belowLimit != 0) {
        DecodePictureData(decoder);
    }
    // The second field.
    decoder->secondField = 1;
    if (ParseMpegHeaders(decoder) == 0) {
        FlushPendingPicture(self);
        decoder->ended = 1;
        return 0;
    }
    s32 expected = decoder->firstStructure != MPEG_STRUCTURE_TOP_FIELD ? MPEG_STRUCTURE_TOP_FIELD
                                                                         : MPEG_STRUCTURE_BOTTOM_FIELD;
    if (decoder->pictureStructure != expected) {
        return -1;
    }
    s32 selected = SelectPictureBuffer(decoder, 1);
    s32 haveBuffer = 0;
    if (selected != 0) {
        haveBuffer = 1;
    }
    s32 result = 0;
    if (haveBuffer != 0 && belowLimit != 0) {
        if (DecodePictureData(decoder) != 0) {
            result = 1;
        }
    }
    OutputPictureIfDecoded(decoder, decoder->pictureNumber, decoder->pending);
    decoder->secondField = 0;
    self->pictureIndex = decoder->pictureNumber - decoder->firstPictureNumber;
    decoder->pictureNumber++;
    decoder->pending++;
    if (belowLimit == 0) {
        RunMpegStallCallback(self);
    }
    return result;
}

// Outputs the picture that is still waiting for its turn, if any; whether there was one.
s32 FlushPendingPicture(MpegHandle* self)
{
    s32 flushed = 0;
    MpegDecoder* decoder = self->decoder;

    if (decoder->pending != 0 && decoder->phase != MPEG_PHASE_IDLE) {
        OutputPendingPicture(decoder);
        self->pictureIndex = decoder->pictureNumber - decoder->firstPictureNumber;
        decoder->pending = 0;
        flushed = 1;
    }
    return flushed;
}

// Takes the stream for MPEG-1 until a sequence extension says otherwise.
void ResetMpegPictureMode(MpegDecoder* self)
{
    self->mpeg2 = 0;
    SetIpuMpeg1Mode(1);
}

// Outputs the newest reference picture.
void OutputPendingPicture(MpegDecoder* self)
{
    s32 number = self->pictureNumber;
    if (self->secondField != 0) {
        ReportMpegError(self, "the second field is missing");
    } else if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
        OutputFramePicture(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE], number - 1);
    } else {
        OutputFieldPicturePair(self, self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE],
                               self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE], number - 1);
    }
    self->secondField = 0;
}

// Lays out the decoder's two macroblock buffers in the scratchpad.
void SetUpMpegScratchpadBuffers(MpegDecoder* self)
{
    u8* spr = (u8*)EE_SCRATCHPAD;
    SetIpuMpeg1Mode(1);
    self->macroblock[0].work = spr;
    self->macroblock[0].output = spr + MPEG_SPR_WORK_BYTES;
    self->macroblock[1].work = spr + MPEG_SPR_BUFFER_BYTES;
    self->macroblock[1].output = spr + (MPEG_SPR_BUFFER_BYTES + MPEG_SPR_WORK_BYTES);
    self->currentMacroblock = 0;
}

// Stops the DMA channels the decoder uses and resets the IPU.
void ResetMpegDmaAndIpu(MpegDecoder* self)
{
    self->windowInvalid = 1;
    self->dcReset = 0;
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_FROM_IPU_CHCR) = 0;
    EE_REGISTER(DMA_TO_IPU_CHCR) = 0;
    EE_REGISTER(DMA_TO_SPR_CHCR) = 0;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
    EE_REGISTER(DMA_FROM_IPU_QWC) = 0;
    EE_REGISTER(DMA_TO_IPU_QWC) = 0;
    EE_REGISTER(DMA_TO_SPR_QWC) = 0;
    EE_REGISTER(IPU_CTRL) = IPU_CTRL_RST;
    SyncIpu(IPU_SYNC_WAIT, 0);
}

// Prints an error, for a decoder without a callback for them.
void PrintMpegError(const char* msg)
{
    PrintFormatted("[MPEG ERROR]%s\n", msg);
}

// Reports an error with a value in its text.
void ReportMpegErrorFormat(MpegDecoder* self, const char* fmt, s32 value)
{
    char message[256];
    FormatToString(message, fmt, value);
    ReportMpegError(self, message);
}

// Hands an error to the decoder's callback, or prints it when there is none.
// Bug: self is used before it is tested.
void ReportMpegError(MpegDecoder* self, const char* text)
{
    MpegErrorMessage message;

    if (self->handle && self && self->callbacks[MPEG_MESSAGE_ERROR].fn) {
        message.kind = MPEG_MESSAGE_ERROR;
        message.text = text;
        RunMpegCallback(self->handle, &message);
        return;
    }
    PrintMpegError(text);
}

// Sets a picture's size.
s32 SetPictureDimensions(MpegPicture* picture, s32 width, s32 height)
{
    picture->width = width;
    picture->height = height;
    picture->mbWidth = width >> 4;
    picture->mbHeight = height >> 4;
    return 1;
}

// Reads a sequence header and its extensions: the picture's size, the bit rate, and the quantizer
// matrices when they are not the default ones.
void ReadSequenceHeader(MpegDecoder* self)
{
    self->firstStructure = 0;
    u32 bits = ReadIpuBits(self, 32);
    self->width = bits >> 20;
    self->height = (bits >> 8) & 0xFFF;
    if (self->height > MPEG_MAX_HEIGHT) {
        ReportMpegError(self, "vertical size > 2800");
    }
    bits = ReadIpuBits(self, 30);
    self->bitRate = bits >> 12;
    self->vbvBufferSize = (bits >> 1) & 0x3FF;
    self->loadIntraMatrix = ReadIpuBits(self, 1);
    if (self->loadIntraMatrix) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, IPU_COMMAND_SETIQ);
        WaitIpuCommandDone(self);
    } else {
        LoadIpuQuantizerMatrix(self, IPU_COMMAND_SETIQ, g_defaultIntraQuantizer);
    }
    self->loadNonIntraMatrix = ReadIpuBits(self, 1);
    if (self->loadNonIntraMatrix) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, IPU_COMMAND_SETIQ | IPU_SETIQ_NON_INTRA);
        WaitIpuCommandDone(self);
    } else {
        LoadIpuQuantizerMatrix(self, IPU_COMMAND_SETIQ | IPU_SETIQ_NON_INTRA, g_defaultNonIntraQuantizer);
    }
    ReadExtensionsAndUserData(self);
    AllocatePictureBuffers(self->handle);
}

// Allocates the three frame buffers anew when a sequence header has changed the picture's size.
void AllocatePictureBuffers(MpegHandle* handle)
{
    MpegDecoder* decoder = handle->decoder;
    s32 rows;
    u32* firstTopField;

    if (decoder->mpeg2 == 0) {
        decoder->pictureStructure = MPEG_STRUCTURE_FRAME;
        decoder->progressiveSequence = 1;
        decoder->chromaFormat = MPEG_CHROMA_420;
        decoder->progressiveFrame = 1;
        decoder->framePredFrameDct = 1;
        decoder->matrixCoefficients = MPEG_MATRIX_BT470_BG;
    }
    decoder->mbWidth = (decoder->width + 15) >> 4;
    if (decoder->mpeg2 != 0 && decoder->progressiveSequence == 0) {
        rows = ((decoder->height + 31) >> 5) << 1;
    } else {
        rows = (decoder->height + 15) >> 4;
    }
    decoder->mbHeight = rows;
    s32 h = rows << 4;
    s32 w = decoder->mbWidth << 4;
    if (w == handle->pictureWidth && h == handle->pictureHeight) {
        return;
    }
    // Never true: w is a multiple of 16.
    if ((u32)firstTopField & (w & 15)) {
        handle->pictureWidth = 0;
    }
    handle->pictureWidth = w;
    handle->pictureHeight = h;
    u32 size = (u32)(w * MPEG_MACROBLOCK_BYTES * h) >> 8;
    firstTopField = &decoder->views[3].address;
    RewindMpegRingToMark(&decoder->ring);
    decoder->frameBuffer[0] = AllocateFromMpegRing(decoder, &decoder->ring, size, MPEG_PICTURE_ALIGN);
    decoder->frameBuffer[1] = AllocateFromMpegRing(decoder, &decoder->ring, size, MPEG_PICTURE_ALIGN);
    decoder->frameBuffer[2] = AllocateFromMpegRing(decoder, &decoder->ring, size, MPEG_PICTURE_ALIGN);
    SetUpPictureBufferAddresses(&decoder->views[0].address, &decoder->views[1].address,
                                &decoder->views[2].address, firstTopField, &decoder->views[4].address,
                                &decoder->views[5].address, &decoder->views[6].address,
                                &decoder->views[7].address, &decoder->views[8].address,
                                decoder->frameBuffer[0], decoder->frameBuffer[1], decoder->frameBuffer[2], w, h);
    SetPictureDimensions(&decoder->views[0], w, h);
    SetPictureDimensions(&decoder->views[1], w, h);
    SetPictureDimensions(&decoder->views[2], w, h);
    SetPictureDimensions(&decoder->views[3], w, h >> 1);
    SetPictureDimensions(&decoder->views[4], w, h >> 1);
    SetPictureDimensions(&decoder->views[5], w, h >> 1);
    SetPictureDimensions(&decoder->views[6], w, h >> 1);
    SetPictureDimensions(&decoder->views[7], w, h >> 1);
    SetPictureDimensions(&decoder->views[8], w, h >> 1);
}

// Gives the uncached addresses of the three views of each of the three frame buffers: the frame and its
// top field at the buffer's start, the bottom field halfway into it.
void SetUpPictureBufferAddresses(u32* frame0, u32* frame1, u32* frame2, u32* topField0, u32* topField1,
                                 u32* topField2, u32* bottomField0, u32* bottomField1, u32* bottomField2,
                                 u32 buffer0, u32 buffer1, u32 buffer2, s32 width, s32 height)
{
    u32 mask = EE_PHYSICAL_MASK;
    u32 bits = EE_UNCACHED;
    s32 fieldMacroblocks = (width * height) / (2 * 16 * 16);
    *frame0 = (buffer0 & mask) | bits;
    *frame1 = (buffer1 & mask) | bits;
    *frame2 = (buffer2 & mask) | bits;
    *topField0 = (buffer0 & mask) | bits;
    *topField1 = (buffer1 & mask) | bits;
    *topField2 = (buffer2 & mask) | bits;
    u32 bottom0 = fieldMacroblocks * MPEG_MACROBLOCK_BYTES;
    bottom0 = ((bottom0 + buffer0) & mask) | bits;
    u32 bottom1 = fieldMacroblocks * MPEG_MACROBLOCK_BYTES;
    bottom1 = ((bottom1 + buffer1) & mask) | bits;
    u32 bottom2 = fieldMacroblocks * MPEG_MACROBLOCK_BYTES;
    bottom2 = ((bottom2 + buffer2) & mask) | bits;
    *bottomField0 = bottom0;
    *bottomField1 = bottom1;
    *bottomField2 = bottom2;
}

// Loads a quantizer matrix into the IPU with the given SETIQ command.
void LoadIpuQuantizerMatrix(MpegDecoder* self, u32 command, u8* table)
{
    MpegSignal signal;
    signal.kind = MPEG_MESSAGE_DMA_START;

    RunMpegCallback(self->handle, &signal);
    WaitIpuCommandDone(self);
    EE_REGISTER(IPU_CMD) = IPU_COMMAND_BCLR;
    WaitIpuCommandDone(self);
    DisableInterrupts();
    EE_REGISTER(DMA_TO_IPU_MADR) = (u32)table & EE_PHYSICAL_MASK;
    EE_REGISTER(DMA_TO_IPU_QWC) = 64 / 16;
    EE_REGISTER(DMA_TO_IPU_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY;
    EnableInterrupts();
    SendIpuCommand(self, command);
    WaitIpuCommandDone(self);
    signal.kind = MPEG_MESSAGE_DMA_END;
    RunMpegCallback(self->handle, &signal);
}

// Reads the sequence extension, which only MPEG-2 streams have: the profile and level, the chroma format
// and the high bits of the picture's size and bit rate.
void ReadSequenceExtension(MpegDecoder* self)
{
    self->mpeg2 = 1;
    SetIpuMpeg1Mode(0);
    u32 bits = ReadIpuBits(self, 28);
    u32 bitRateHigh = (bits >> 1) & 0xFFF;
    self->chromaFormat = (bits >> 17) & 3;
    u32 heightHigh = (bits >> 13) & 3;
    u32 widthHigh = (bits >> 15) & 3;
    if (self->chromaFormat != MPEG_CHROMA_420) {
        ReportMpegError(self, "_chroma_format needs to be 1: 420");
    }
    self->progressiveSequence = (bits >> 19) & 1;
    u32 profileLevel = bits >> 20;
    bits = ReadIpuBits(self, 16) >> 8;
    if (profileLevel != MPEG_PROFILE_LEVEL_MAIN_MAIN && profileLevel != MPEG_PROFILE_LEVEL_SIMPLE_MAIN
        && profileLevel != MPEG_PROFILE_LEVEL_MAIN_HIGH) {
        ReportMpegError(self, "Unsupported profile/level");
    }
    self->width = (widthHigh << 12) | (self->width & 0xFFF);
    self->height = (heightHigh << 12) | (self->height & 0xFFF);
    self->bitRate += bitRateHigh << 18;
    self->vbvBufferSize += bits << 10;
}

// Reads the sequence display extension: the matrix coefficients and the display's size.
void ReadSequenceDisplayExtension(MpegDecoder* self)
{
    ReadIpuBits(self, 3); // the video format
    if (ReadIpuBits(self, 1) != 0) {
        ReadIpuBits(self, 8); // the color primaries
        ReadIpuBits(self, 8); // the transfer characteristics
        self->matrixCoefficients = ReadIpuBits(self, 8);
    }
    self->displayWidth = ReadIpuBits(self, 14);
    ReadIpuBits(self, 1);
    self->displayHeight = ReadIpuBits(self, 14);
}

// Reports an extension the library does not read, as the next three do.
void RejectSequenceScalableExtension(MpegDecoder* self)
{
    ReportMpegError(self, "_sequenceScalableExtension() is not implemented");
}

void RejectUnknownExtension(MpegDecoder* self)
{
    ReportMpegError(self, "Unknown Extension");
}

void RejectSpatialScalableExtension(MpegDecoder* self)
{
    ReportMpegError(self, "_pictureSpatialScalableExtension is not supported");
}

void RejectTemporalScalableExtension(MpegDecoder* self)
{
    ReportMpegError(self, "_pictureTemporalScalableExtension is not supported");
}

// The default callback for MPEG_MESSAGE_DMA_START: stops the IPU's transfers.
void SaveMpegDmaState(MpegHandle* self)
{
    SaveIpuDmaChannels(&self->decoder->dmaState);
}

// The default callback for MPEG_MESSAGE_DMA_END: restarts the IPU's transfers.
void RestoreMpegDmaState(MpegHandle* self)
{
    RestoreIpuDmaChannels(&self->decoder->dmaState);
}
