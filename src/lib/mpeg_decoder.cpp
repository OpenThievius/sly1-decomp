// SPDX-License-Identifier: CC0-1.0
// The MPEG library's decoder front end, from 0x20ADA0 to 0x20C1A0, built whole
// (config/us/files.tsv): the library's initialisation (InitMpegLibrary), the decoder's creation,
// reset and deletion and the setters the game calls (CreateMpegDecoder to SetMpegCallback), its message
// queue, ring buffer and error reporting, the picture loop (RunMpegPictureLoop to OutputPendingPicture), the
// sequence header and the extensions it reads (ReadSequenceHeader to RejectTemporalScalableExtension), and the IPU's DMA
// stop and restart around a picture (SaveMpegDmaState, RestoreMpegDmaState). One file between two edges,
// with no evidence of a boundary inside it; it could be several. Its .rodata is its messages and
// the jump table of RunMpegPictureLoop, its .data the library's identification string and the default
// quantiser matrices. Written for this project from retail's code.
#include "common.h"
#include "asm_func.h"
#include "mpeg_decoder.h"
#include "ee_registers.h"
#include "functions/ipu_reset.h"
#include "functions/ipu_transfer.h"
#include "functions/mpeg_ipu_decode.h"
#include "functions/text_format.h"

// Other files' functions.
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" void* FillMemory(void* p, s32 value, s32 size);

// This file's functions, called before their definitions.
void ResetMpegDecoder(MpegHandle* self);
s32 ReleaseMpegPictures(MpegHandle* device);
void InitMpegRing(MpegRing* ring, u32 start, u32 size);
void MarkMpegRing(MpegRing* ring);
s32 AllocateFromMpegRing(MpegDecoder* owner, MpegRing* pool, u32 offset, u32 align);
s32 RunMpegPictureLoop(MpegHandle* self);
s32 DecodePictureByStructure(MpegHandle* self, s32 count, s32 limit);
s32 DecodeFieldPicture(MpegHandle* self, s32 count, s32 limit);
s32 FlushPendingPicture(MpegHandle* self);
void ResetMpegPictureMode(MpegDecoder* self);
void OutputPendingPicture(MpegDecoder* self);
void SetUpMpegScratchpadBuffers(MpegDecoder* self);
void ResetMpegDmaAndIpu(MpegDecoder* self);
void ReportMpegErrorFormat(MpegDecoder* self, const char* fmt, s32 value);
void ReportMpegError(MpegDecoder* self, const char* text);
void AllocatePictureBuffers(MpegHandle* handle);
void SetUpPictureBufferAddresses(u32* frame0, u32* frame1, u32* frame2, u32* firstField0, u32* firstField1, u32* firstField2, u32* secondField0, u32* secondField1, u32* secondField2, u32 buffer0, u32 buffer1, u32 buffer2, s32 width, s32 height);
void LoadIpuQuantiserMatrix(MpegDecoder* self, u32 command, u8* table);
void SaveMpegDmaState(MpegHandle* self);
void RestoreMpegDmaState(MpegHandle* self);

// The EE's scratchpad: the decoder's macroblock work buffers live in it.
#define MPEG_SCRATCHPAD 0x70000000
#define MPEG_SCRATCH_DESTINATION (MPEG_SCRATCHPAD + 0x3600)  // just past the two macroblock buffers
// The work area CreateMpegDecoder keeps for the decoder before its ring buffer starts.
#define MPEG_DECODER_AREA_SIZE 0x10C0
#define MPEG_STREAM_TABLE_SIZE 0x600       // the stream table taken from the ring
// The limits ReadSequenceHeader and ReadSequenceExtension check.
#define MPEG_MAX_HEIGHT 2800
#define MPEG_PROFILE_LEVEL_MAIN_MAIN 0x48      // main profile at main level
#define MPEG_PROFILE_LEVEL_SIMPLE_MAIN 0x58    // simple profile at main level
#define MPEG_PROFILE_LEVEL_MAIN_HIGH 0x44      // main profile at high level
#define MPEG_CHROMA_420 1
#define MPEG_PICTURE_ALIGN 0x40            // output and picture buffers start on 64 bytes
#define MPEG_MACROBLOCK_BYTES 0x180        // one decoded macroblock (16x16 pixels, 4:2:0, 8-bit)
#define MPEG_PICTURE_LOOP_END 0            // RunMpegPictureLoop's header: the stream ended
#define MPEG_PICTURE_D 4                   // a D picture (MPEG-1's DC-only pictures), decoded as a B

// The library's identification string, 16 characters without a terminator.
char g_mpegLibraryVersion[16] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'm', 'p', 'e', 'g', ' ', '2', '4', '2', '0' };

// The default quantiser matrices: intra, and non-intra (all 16).
u8 g_defaultIntraQuantiser[64] = { 0x08, 0x10, 0x10, 0x13, 0x10, 0x13, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x1a, 0x18, 0x1a, 0x1b, 0x1b, 0x1b, 0x1a, 0x1a, 0x1a, 0x1a, 0x1b, 0x1b, 0x1b, 0x1d, 0x1d, 0x1d, 0x22, 0x22, 0x22, 0x1d, 0x1d, 0x1d, 0x1b, 0x1b, 0x1d, 0x1d, 0x20, 0x20, 0x22, 0x22, 0x25, 0x26, 0x25, 0x23, 0x23, 0x22, 0x23, 0x26, 0x26, 0x28, 0x28, 0x28, 0x30, 0x30, 0x2e, 0x2e, 0x38, 0x38, 0x3a, 0x45, 0x45, 0x53 };
u8 g_defaultNonIntraQuantiser[64] = { 16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16 };

// Initialises the MPEG library: resets the IPU (ResetIpu); InitMoviePlayback calls it once before
// it makes a decoder.
void InitMpegLibrary(void)
{
    // Stop the IPU's two DMA channels with every channel held, then clear their counts.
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

// Sets up a decoder in a work area, reporting "The size of work area is too small" when it is, with
// its ring buffer and DMA hooks (InitMoviePlayback calls it).
s32 CreateMpegDecoder(MpegHandle* handle, u8* mem, u32 size)
{
    // The decoder at the word-aligned start of the work area, the rest a ring for its buffers.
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
    // No picture yet, no output, no callbacks but the DMA state save and restore.
    handle->pictureWidth = 0;
    handle->pictureHeight = 0;
    handle->pictureIndex = 0;
    handle->info[0].pts = -1;
    handle->info[0].dts = -1;
    handle->info[0].flags = 0;
    handle->info[1].pts = -1;
    handle->info[1].dts = -1;
    handle->info[1].flags = 0;
    decoder->outputCentreHorizontal[0] = 0;
    decoder->outputCentreHorizontal[1] = 0;
    decoder->outputCentreHorizontal[2] = 0;
    decoder->outputCentreVertical[0] = 0;
    decoder->outputCentreVertical[1] = 0;
    decoder->outputCentreVertical[2] = 0;
    decoder->outputDisplayWidth = 0;
    decoder->outputDisplayHeight = 0;
    decoder->firstStructure = 0;
    decoder->outputBuffer = 0;
    decoder->outputWidth = 0;
    decoder->outputHeight = 0;
    decoder->outputMacroblocks = 0;
    decoder->fE8 = 0;
    decoder->overridePhase = 0;
    decoder->callbacks[MPEG_MESSAGE_ERROR].fn = 0;
    decoder->callbacks[MPEG_MESSAGE_STALL].fn = 0;
    decoder->callbacks[MPEG_MESSAGE_COLOUR_CONVERSION].fn = 0;
    decoder->callbacks[MPEG_MESSAGE_TIME_STAMPS].fn = 0;
    decoder->callbacks[6].fn = 0;
    decoder->overridePts = -1;
    decoder->callbacks[MPEG_MESSAGE_DMA_START].fn = (MpegCallbackFn)SaveMpegDmaState;
    decoder->callbacks[MPEG_MESSAGE_DMA_END].fn = (MpegCallbackFn)RestoreMpegDmaState;
    // The stream table and the timing state.
    u32 table = AllocateFromMpegRing(decoder, &decoder->ring, MPEG_STREAM_TABLE_SIZE, 8);
    decoder->streamCount = 0;
    decoder->frameBuffer[0] = 0;
    decoder->frameBuffer[1] = 0;
    decoder->frameBuffer[2] = 0;
    decoder->f70 = 0;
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
    decoder->convertColours = 1;
    // The scratchpad buffers, a clean decoder, and the picture records each slot points to
    // (slots 2, 6 and 10 are set per picture).
    SetUpMpegScratchpadBuffers(decoder);
    ResetMpegDecoder(handle);
    ReleaseMpegPictures(handle);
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
    decoder->scratchDestination = MPEG_SCRATCH_DESTINATION;
}

// Releases a decoder; it does nothing and always returns 1 (FinishMovie calls it).
s32 DeleteMpegDecoder(MpegHandle* self)
{
    return 1;
}

LINKER_REMNANT(func_0020B050);

// Sets the output address and size of a decoder and runs its picture loop (StepMovieFrame calls
// it).
s32 DecodeMpegPicture(MpegHandle* self, void* picture, s32 macroblocks)
{
    MpegDecoder* decoder = self->decoder;
    decoder->convertColours = 1;
    decoder->outputBuffer = ((u32)picture & EE_PHYSICAL_MASK) | EE_UNCACHED;
    decoder->outputMacroblocks = macroblocks;
    decoder->outputHeight = 0;
    decoder->outputWidth = 0;
    return RunMpegPictureLoop(self);
}

LINKER_REMNANT(func_0020B0A0);

// The first word of a decoder's state, its status (PlayMovie reads it).
s32 GetMpegDecoderStatus(MpegHandle* device)
{
    return device->decoder->ended;
}

// Clears a decoder's state words and its pictures' bookkeeping so the next stream starts clean
// (FinishMovie and CreateMpegDecoder call it).
void ResetMpegDecoder(MpegHandle* self)
{
    MpegDecoder* decoder = self->decoder;
    decoder->ended = 0;
    decoder->pending = 0;
    decoder->phase = 0;
    self->pictureIndex = 0;
    decoder->firstPictureNumber = 0;
    decoder->lastPts = -1;
    ResetMpegDmaAndIpu(decoder);
    decoder->pictureNumber = 0;
    ResetMpegPictureMode(decoder);
}

// Clears the decoded flag of the two reference pictures of each slot set (frame, top fields,
// bottom fields), so their buffers can be reused.
s32 ReleaseMpegPictures(MpegHandle* device)
{
    MpegDecoder* state = device->decoder;
    // Written out per slot: a loop over the three sets changes the order of the six tests.
    if (state->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]) state->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
    if (state->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]) state->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
    if (state->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]) state->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
    if (state->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE]) state->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE]->decoded = 0;
    if (state->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]) state->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded = 0;
    if (state->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]) state->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded = 0;
    return 1;
}

// Sets the callback of an index (RunMpegCallback runs it) and returns the one it replaces. Retail
// addresses the function and its argument from two bases (the table's start, and its start moved
// by the function's offset), which the words of the table's entries give where one
// MpegCallback pointer would be a single base: the table is walked as words, as the original did.
void* SetMpegCallback(MpegHandle* self, s32 index, void* fn, void* context)
{
    void** array = (void**)self->decoder;
    void** current = array + 3;
    u32 offset = index * 2;
    current += offset;
    array += offset;
    array[4] = context;
    void* old = *current;
    *current = fn;
    return old;
}

// Runs the decoder's callback for the kind a message names (kinds 0 to 4: error text, stall,
// quantiser matrix load, colour conversion start and end as the callers use them) with the
// message's argument.
s32 RunMpegCallback(MpegHandle* self, MpegMessage* message)
{
    s32 result = 0;
    if (self != 0) {
        MpegDecoder* decoder = self->decoder;
        if (decoder != 0) {
            MpegCallbackFn fn = decoder->callbacks[message->kind].fn;
            if (fn != 0) {
                result = fn(self, message, decoder->callbacks[message->kind].arg);
            }
        }
    }
    return result;
}

// Runs the decoder's callback of kind 1; the IPU waits call it each time the IPU stays busy too
// long.
s32 RunMpegStallCallback(MpegHandle* self)
{
    MpegSignal signal;
    signal.kind = MPEG_MESSAGE_STALL;
    return RunMpegCallback(self, &signal);
}

LINKER_REMNANT(func_0020B208);

// Sets a ring buffer's start, size, read and write positions.
void InitMpegRing(MpegRing* ring, u32 start, u32 size)
{
    ring->start = start;
    ring->size = size;
    ring->cursor = start;
    ring->mark = start;
}

// Copies a ring buffer's allocation position (+8) into its mark (+0xC), which RewindMpegRingToMark
// returns to; CreateMpegDecoder sets it once the ring is made. Retail's leaves the mark in $v0, but
// it is void: CreateMpegDecoder's registers show that its caller takes no result.
void MarkMpegRing(MpegRing* ring)
{
    ring->mark = ring->cursor;
}

// Copies a ring buffer's word at +0xC into its word at +8, going back to the mark MarkMpegRing took
// (the picture buffer allocation calls it).
s32 RewindMpegRingToMark(MpegRing* ring)
{
    s32 value = ring->mark;
    ring->cursor = value;
    return value;
}

// Takes an aligned block of a size from a decoder's ring buffer, reporting an error when it does
// not fit.
s32 AllocateFromMpegRing(MpegDecoder* owner, MpegRing* pool, u32 offset, u32 align)
{
    u32 base;
    u32 end;

    base = (pool->cursor + align - 1) / align;
    base = base * align;
    end = base + offset;
    if (pool->start + pool->size >= end) {
        pool->cursor = end;
        return base;
    }
    (void)ReportMpegError(owner, "work area size is too small");
    return 0;
}

// The decoder's picture loop: parses headers and decodes pictures until a picture is out or the
// stream ends (DecodeMpegPicture calls it).
s32 RunMpegPictureLoop(MpegHandle* self)
{
    s32 header = 1;
    s32 step = 0;
    MpegDecoder* decoder = self->decoder;
    decoder->ended = 0;
    if ((decoder->outputBuffer & (MPEG_PICTURE_ALIGN - 1)) != 0) {
        ReportMpegErrorFormat(decoder, "image buffer needs to be aligned to 64byte boundary(0x%08x)", decoder->outputBuffer);
        return -1;
    }
    decoder->pictureReady = 0;
    for (;;) {
        // The next picture header (in MPEG-2, the next one starting a frame).
        if (step != -1) {
            do {
                header = ParseMpegHeaders(decoder);
                if (header == 0) break;
                if (decoder->pictureStructure == decoder->firstStructure) break;
            } while (decoder->mpeg2 != 0);
        }
        // By the picture type: the end of the stream, I (which restarts the counts), P, or B.
        switch (header) {
        case MPEG_PICTURE_LOOP_END:
            (void)FlushPendingPicture(self);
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
            step = DecodePictureByStructure(self, decoder->pictureCount[MPEG_PICTURE_P - 1], decoder->pictureLimit[MPEG_PICTURE_P - 1]);
            decoder->pictureCount[MPEG_PICTURE_P - 1]++;
            break;
        case MPEG_PICTURE_B:
        case MPEG_PICTURE_D:
            step = DecodePictureByStructure(self, decoder->pictureCount[MPEG_PICTURE_B - 1], decoder->pictureLimit[MPEG_PICTURE_B - 1]);
            decoder->pictureCount[MPEG_PICTURE_B - 1]++;
            break;
        }
        if (decoder->pictureReady != 0 || decoder->ended != 0) break;
    }
    return 1;
}

// Selects the frame's picture buffer and decodes the picture into it; whether it was decoded.
static inline s8 SelectAndDecodeFrame(MpegDecoder* decoder)
{
    s32 selected = SelectPictureBuffer(decoder, 0);
    s8 decoded = 0;
    if (selected != 0) {
        decoded = DecodePictureData(decoder) != 0;
    }
    return decoded;
}

// The picture loop's step for a frame picture (MPEG_STRUCTURE_FRAME): selects the output picture, decodes
// its data when its number is below the limit, runs the stall callback when it is not, and advances
// the picture counters.
s32 DecodeFramePicture(MpegHandle* self, s32 count, s32 limit)
{
    s32 result;
    MpegDecoder* decoder = self->decoder;
    s32 stalled = 0;

    if (limit == -1 || count < limit) {
        if (decoder->phase == 0) {
            self->pictureIndex = 0;
            decoder->phase = 1;
        }
        result = SelectAndDecodeFrame(decoder);
    } else {
        result = SelectPictureBuffer(decoder, 0);
        stalled = 1;
        (void)RunMpegStallCallback(self);
    }
    OutputPictureIfDecoded(decoder, decoder->pictureNumber, decoder->pending);
    if (decoder->pictureStructure != MPEG_STRUCTURE_FRAME && stalled == 0) {
        decoder->secondField = (decoder->secondField == 0);
    }
    self->pictureIndex = decoder->pictureNumber - decoder->firstPictureNumber;
    if (decoder->secondField == 0) {
        decoder->pictureNumber = decoder->pictureNumber + 1;
        decoder->pending = decoder->pending + 1;
    }
    return result;
}

// Runs DecodeFieldPicture for a field picture and DecodeFramePicture for a frame picture.
s32 DecodePictureByStructure(MpegHandle* self, s32 count, s32 limit)
{
    if (self->decoder->pictureStructure != MPEG_STRUCTURE_FRAME) {
        return DecodeFieldPicture(self, count, limit);
    }
    return DecodeFramePicture(self, count, limit);
}

// The picture loop's step for a field picture: decodes the first field, parses the headers up to
// the second field's and decodes it, and returns -1 when the second field's structure is wrong.
s32 DecodeFieldPicture(MpegHandle* self, s32 count, s32 limit)
{
    s32 belowLimit = 0;
    MpegDecoder* decoder;
    s32 one;
    s32 result;
    s32 expected;
    s32 selected;

    // The first field.
    decoder = self->decoder;
    decoder->secondField = 0;
    if (limit == -1 || count < limit) {
        belowLimit = 1;
    }
    if (decoder->phase == 0) {
        self->pictureIndex = 0;
        decoder->phase = 1;
    }
    if (SelectPictureBuffer(decoder, 0) != 0) {
        if (belowLimit != 0) {
            (void)DecodePictureData(decoder);
        }
    }
    // The second field: its header, of the other parity, then its data.
    // One register holds the 1 for every use below: literal 1s load it again each time.
    one = 1;
    decoder->secondField = one;
    if (ParseMpegHeaders(decoder) == 0) {
        (void)FlushPendingPicture(self);
        decoder->ended = one;
        return 0;
    }
    // The other field: top (1) after a bottom first field, bottom (2) after a top one.
    expected = (decoder->firstStructure ^ MPEG_STRUCTURE_TOP_FIELD) != 0 ? one : MPEG_STRUCTURE_BOTTOM_FIELD;
    if (decoder->pictureStructure != expected) {
        return -1;
    }
    selected = SelectPictureBuffer(decoder, 1);
    s32 haveBuffer = 0;
    if (selected != 0) {
        haveBuffer = one;
    }
    result = 0;
    if (haveBuffer != 0) {
        if (belowLimit != 0) {
            result = (DecodePictureData(decoder) != 0) ? one : 0;
        }
    }
    // Output the pair and count the picture.
    OutputPictureIfDecoded(decoder, decoder->pictureNumber, decoder->pending);
    decoder->secondField = 0;
    self->pictureIndex = decoder->pictureNumber - decoder->firstPictureNumber;
    decoder->pictureNumber = decoder->pictureNumber + 1;
    decoder->pending = decoder->pending + 1;
    if (belowLimit == 0) {
        RunMpegStallCallback(self);
    }
    return result;
}

// When a picture has been decoded and is waiting, outputs it with OutputPendingPicture, records its
// size in the owner and clears the waiting flag, returning 1.
s32 FlushPendingPicture(MpegHandle* self)
{
    s32 flushed = 0;
    MpegDecoder* decoder = self->decoder;

    if (decoder->pending != 0) {
        if (decoder->phase != 0) {
            OutputPendingPicture(decoder);
            self->pictureIndex = decoder->pictureNumber - decoder->firstPictureNumber;
            decoder->pending = 0;
            flushed = 1;
        }
    }
    return flushed;
}

// Marks the stream as MPEG-1 until a sequence extension says otherwise and puts the IPU in MPEG-1 mode (SetIpuMpeg1Mode(1));
// ResetMpegDecoder calls it.
void ResetMpegPictureMode(MpegDecoder* self)
{
    self->mpeg2 = 0;
    SetIpuMpeg1Mode(1);
}

// Outputs the decoded picture by its structure, with OutputFramePicture for a frame and
// OutputFieldPicturePair otherwise, reporting "the second field is missing" when a second field is
// still expected.
void OutputPendingPicture(MpegDecoder *self)
{
    s32 number = self->pictureNumber;
    if (self->secondField != 0)
        ReportMpegError(self, "the second field is missing");
    else if (self->pictureStructure == MPEG_STRUCTURE_FRAME)
        OutputFramePicture(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE], number - 1);
    else
        OutputFieldPicturePair(self, self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE], self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE], number - 1);
    self->secondField = 0;
}

// Sets the IPU to MPEG-1 mode and lays out the decoder's two macroblock buffers in the scratchpad,
// each a work area and an output area (CreateMpegDecoder calls it).
void SetUpMpegScratchpadBuffers(MpegDecoder* self)
{
    u32 spr = MPEG_SCRATCHPAD;
    SetIpuMpeg1Mode(1);
    self->macroblock[0].work = spr;
    self->macroblock[0].output = spr + 0x1800;
    self->macroblock[1].work = spr + 0x1B00;
    self->macroblock[1].output = spr + 0x3300;
    self->currentMacroblock = 0;
}

// With interrupts disabled, stops the IPU's DMA channels 3 and 4 and the scratchpad's channel 9,
// clears their counts, resets the IPU and waits for it with SyncIpu.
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
    SyncIpu(0, 0);
}

// Prints a message after the prefix "[MPEG ERROR]"; the default when the decoder has no error
// callback.
void PrintMpegError(const char* msg)
{
    PrintFormatted("[MPEG ERROR]%s\n", msg);
}

// Formats a message into a buffer and reports it with ReportMpegError.
void ReportMpegErrorFormat(MpegDecoder* self, const char* fmt, s32 value)
{
    char message[0x100];
    FormatToString(message, fmt, value);
    ReportMpegError(self, message);
}

// Hands a message to the decoder's error callback, or prints it with PrintMpegError when there
// is none.
void ReportMpegError(MpegDecoder* self, const char* text)
{
    MpegErrorMessage message;

    if (self->handle != 0 && self != 0 && self->callbacks[MPEG_MESSAGE_ERROR].fn != 0) {
        message.kind = MPEG_MESSAGE_ERROR;
        message.text = text;
        RunMpegCallback(self->handle, &message);
        return;
    }
    PrintMpegError(text);
}

// Stores a width and height and the same divided by 16, the dimensions in macroblocks
// (AllocatePictureBuffers calls it for each picture buffer).
s32 SetPictureDimensions(MpegPicture* picture, s32 width, s32 height)
{
    picture->width = width;
    picture->height = height;
    picture->mbWidth = width >> 4;
    picture->mbHeight = height >> 4;
    return 1;
}

// Reads a sequence header (start code 0x1B3) and the extensions after it: the picture size, rate
// and aspect, an optional intra and non-intra quantiser matrix (else the defaults, loaded with
// LoadIpuQuantiserMatrix); ParseMpegHeaders calls it.
void ReadSequenceHeader(MpegDecoder* self)
{
    self->firstStructure = 0;
    u32 bits = ReadIpuBits(self, 0x20);
    self->width = bits >> 20;
    self->height = (bits >> 8) & 0xFFF;
    if (self->height > MPEG_MAX_HEIGHT) {
        ReportMpegError(self, "vertical size > 2800");
    }
    bits = ReadIpuBits(self, 0x1E);
    self->bitRate = bits >> 12;
    self->vbvBufferSize = (bits >> 1) & 0x3FF;
    self->loadIntraMatrix = ReadIpuBits(self, 1);
    if (self->loadIntraMatrix) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, IPU_COMMAND_SETIQ);
        WaitIpuCommandDone(self);
    } else {
        LoadIpuQuantiserMatrix(self, IPU_COMMAND_SETIQ, g_defaultIntraQuantiser);
    }
    self->loadNonIntraMatrix = ReadIpuBits(self, 1);
    if (self->loadNonIntraMatrix) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, IPU_COMMAND_SETIQ | IPU_SETIQ_NON_INTRA);
        WaitIpuCommandDone(self);
    } else {
        LoadIpuQuantiserMatrix(self, IPU_COMMAND_SETIQ | IPU_SETIQ_NON_INTRA, g_defaultNonIntraQuantiser);
    }
    ReadExtensionsAndUserData(self);
    AllocatePictureBuffers(self->handle);
}

// After a sequence header, when the width or height in macroblocks changed,
// rewinds the ring, allocates three 64-byte aligned picture buffers from it, fills the pictures'
// plane addresses with SetUpPictureBufferAddresses and sets each plane's dimensions.
void AllocatePictureBuffers(MpegHandle* handle)
{
    MpegDecoder* st = handle->decoder;
    s32 w;
    s32 h;
    u32 size;
    s32 rows;
    u32* p3;

    if (st->mpeg2 == 0) {
        st->pictureStructure = 3;
        st->progressiveSequence = 1;
        st->chromaFormat = 1;
        st->progressiveFrame = 1;
        st->framePredFrameDct = 1;
        st->matrixCoefficients = 5;
    }
    st->mbWidth = (st->width + 15) >> 4;
    if (st->mpeg2 != 0 && st->progressiveSequence == 0)
        rows = ((st->height + 31) >> 5) << 1;
    else
        rows = (st->height + 15) >> 4;
    st->mbHeight = rows;
    h = rows << 4;
    w = st->mbWidth << 4;
    if (w == handle->pictureWidth && h == handle->pictureHeight)
        return;
    // NOT THE ORIGINAL'S STATEMENT: a stand-in for it. This test reads p3 before it has a
    // value and is never true (w is a multiple of 16), and it leaves no instruction. Retail's
    // code shows that the original had, at this point, a test only combine could fold whose
    // condition held the last reference to a variable that later lives on the stack: combine
    // then leaves a USE of that variable at the body's head, which the two picture stores
    // must wait for, so the last plane's address issues alone in the body's first cycle
    // (docs/toolchain/sched1.md, "A block whose first cycle holds one insn"). Eight passes,
    // an independent re-decompilation and a sweep of 2,247 build settings found no other
    // form; what the original's statement was is not known. Allowed for this one function
    // (AGENTS.md's named exceptions).
    if ((u32)p3 & (w & 15))
        handle->pictureWidth = 0;
    handle->pictureWidth = w;
    handle->pictureHeight = h;
    size = (u32)(w * 0x180 * h) >> 8;
    p3 = &st->views[3].address;
    RewindMpegRingToMark(&st->ring);
    st->frameBuffer[0] = AllocateFromMpegRing(st, &st->ring, size, 0x40);
    st->frameBuffer[1] = AllocateFromMpegRing(st, &st->ring, size, 0x40);
    st->frameBuffer[2] = AllocateFromMpegRing(st, &st->ring, size, 0x40);
    SetUpPictureBufferAddresses(&st->views[0].address, &st->views[1].address, &st->views[2].address, p3,
                  &st->views[4].address, &st->views[5].address, &st->views[6].address, &st->views[7].address,
                  &st->views[8].address, st->frameBuffer[0], st->frameBuffer[1], st->frameBuffer[2], w, h);
    SetPictureDimensions(&st->views[0], w, h);
    SetPictureDimensions(&st->views[1], w, h);
    SetPictureDimensions(&st->views[2], w, h);
    SetPictureDimensions(&st->views[3], w, h >> 1);
    SetPictureDimensions(&st->views[4], w, h >> 1);
    SetPictureDimensions(&st->views[5], w, h >> 1);
    SetPictureDimensions(&st->views[6], w, h >> 1);
    SetPictureDimensions(&st->views[7], w, h >> 1);
    SetPictureDimensions(&st->views[8], w, h >> 1);
}

// Fills the addresses of the nine picture views from three buffer addresses, as uncached addresses:
// each buffer's whole frame, its first field at the same address and its second field half the
// macroblocks times 0x180 into it (AllocatePictureBuffers gives the frames the full height and the
// fields half of it).
void SetUpPictureBufferAddresses(u32* frame0, u32* frame1, u32* frame2, u32* firstField0, u32* firstField1, u32* firstField2, u32* secondField0, u32* secondField1, u32* secondField2, u32 buffer0, u32 buffer1, u32 buffer2, s32 width, s32 height)
{
    u32 mask = EE_PHYSICAL_MASK;
    u32 bits = EE_UNCACHED;
    // A field's macroblocks: half the frame's (16x16 pixels each).
    s32 halfMacroblocks = (width * height) / (2 * 16 * 16);
    *frame0 = (buffer0 & mask) | bits;
    *frame1 = (buffer1 & mask) | bits;
    *frame2 = (buffer2 & mask) | bits;
    *firstField0 = (buffer0 & mask) | bits;
    *firstField1 = (buffer1 & mask) | bits;
    *firstField2 = (buffer2 & mask) | bits;
    u32 second0 = halfMacroblocks * MPEG_MACROBLOCK_BYTES;
    second0 = ((second0 + buffer0) & mask) | bits;
    u32 second1 = halfMacroblocks * MPEG_MACROBLOCK_BYTES;
    second1 = ((second1 + buffer1) & mask) | bits;
    u32 second2 = halfMacroblocks * MPEG_MACROBLOCK_BYTES;
    second2 = ((second2 + buffer2) & mask) | bits;
    *secondField0 = second0;
    *secondField1 = second1;
    *secondField2 = second2;
}

// Runs the DMA start and end callbacks around a DMA of a 64-byte matrix to the IPU through channel
// 4 followed by a SETIQ command (intra or non-intra, from the caller), waiting for the IPU each step
// (ReadSequenceHeader calls it for the default matrices).
void LoadIpuQuantiserMatrix(MpegDecoder* self, u32 command, u8* table)
{
    MpegSignal signal;
    signal.kind = MPEG_MESSAGE_DMA_START;

    RunMpegCallback(self->handle, &signal);
    // Empty the IPU's input FIFO, send the 64 matrix bytes (4 quadwords), then the command that
    // takes them.
    WaitIpuCommandDone(self);
    EE_REGISTER(IPU_CMD) = IPU_COMMAND_BCLR;
    WaitIpuCommandDone(self);
    (void)DisableInterrupts();
    EE_REGISTER(DMA_TO_IPU_MADR) = (u32)table & EE_PHYSICAL_MASK;
    EE_REGISTER(DMA_TO_IPU_QWC) = 64 / 16;
    EE_REGISTER(DMA_TO_IPU_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY;
    (void)EnableInterrupts();
    SendIpuCommand(self, command);
    WaitIpuCommandDone(self);
    signal.kind = MPEG_MESSAGE_DMA_END;
    RunMpegCallback(self->handle, &signal);
}

// Reads the sequence extension: the profile and level (reporting "Unsupported profile/level"), the
// chroma format (it must be 420) and the high bits of the width, height and bit rate.
void ReadSequenceExtension(MpegDecoder *self)
{
    u32 bits;
    u32 profileLevel;
    u32 widthHigh;
    u32 heightHigh;
    u32 bitRateHigh;

    self->mpeg2 = 1;
    SetIpuMpeg1Mode(0);
    bits = ReadIpuBits(self, 0x1C);
    bitRateHigh = (bits >> 1) & 0xFFF;
    self->chromaFormat = (bits >> 17) & 3;
    heightHigh = (bits >> 13) & 3;
    widthHigh = (bits >> 15) & 3;
    if (self->chromaFormat != MPEG_CHROMA_420) {
        ReportMpegError(self, "_chroma_format needs to be 1: 420");
    }
    self->progressiveSequence = (bits >> 19) & 1;
    profileLevel = bits >> 20;
    bits = ReadIpuBits(self, 0x10) >> 8;
    if (profileLevel != MPEG_PROFILE_LEVEL_MAIN_MAIN && profileLevel != MPEG_PROFILE_LEVEL_SIMPLE_MAIN && profileLevel != MPEG_PROFILE_LEVEL_MAIN_HIGH) {
        ReportMpegError(self, "Unsupported profile/level");
    }
    self->width = (widthHigh << 12) | (self->width & 0xFFF);
    self->height = (heightHigh << 12) | (self->height & 0xFFF);
    self->bitRate += bitRateHigh << 18;
    self->vbvBufferSize += bits << 10;
}

// Reads the sequence display extension: a 3-bit format, an optional colour description of three
// bytes, and two 14-bit display sizes.
void ReadSequenceDisplayExtension(MpegDecoder* self)
{
    ReadIpuBits(self, 3);
    if (ReadIpuBits(self, 1) != 0) {
        ReadIpuBits(self, 8);
        ReadIpuBits(self, 8);
        self->matrixCoefficients = ReadIpuBits(self, 8);
    }
    self->displayWidth = ReadIpuBits(self, 0xE);
    ReadIpuBits(self, 1);
    self->displayHeight = ReadIpuBits(self, 0xE);
}

// Reports "_sequenceScalableExtension() is not implemented".
void RejectSequenceScalableExtension(MpegDecoder* self)
{
    ReportMpegError(self, "_sequenceScalableExtension() is not implemented");
}

// Reports "Unknown Extension".
void RejectUnknownExtension(MpegDecoder* self)
{
    ReportMpegError(self, "Unknown Extension");
}

// Reports "_pictureSpatialScalableExtension is not supported".
void RejectSpatialScalableExtension(MpegDecoder* self)
{
    ReportMpegError(self, "_pictureSpatialScalableExtension is not supported");
}

// Reports "_pictureTemporalScalableExtension is not supported".
void RejectTemporalScalableExtension(MpegDecoder* self)
{
    ReportMpegError(self, "_pictureTemporalScalableExtension is not supported");
}

// Saves the IPU's two DMA channels before a picture (SaveIpuDmaChannels); a decoder's hook.
void SaveMpegDmaState(MpegHandle* self)
{
    SaveIpuDmaChannels(&self->decoder->dmaState);
}

// Restores the IPU's two DMA channels after a picture (RestoreIpuDmaChannels); a decoder's hook.
void RestoreMpegDmaState(MpegHandle* self)
{
    RestoreIpuDmaChannels(&self->decoder->dmaState);
}
