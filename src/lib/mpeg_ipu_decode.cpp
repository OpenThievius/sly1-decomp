// SPDX-License-Identifier: CC0-1.0
// The rest of the MPEG library's decoder, from 0x20DEE8
// to 0x2115C0, built whole (config/us/files.tsv): the IPU's control (SetIpuMpeg1Mode), the slice and
// macroblock layer that drives the IPU's decoding (WaitIpuDecodeDone to ReadMotionVector), the IPU's
// commands and its bit reading (SendIpuCommand to ReadIpuBits), the picture header and its
// extensions, dispatched through the table g_mpegExtensionHandlers (FindNextStartCode to DecodePictureData), the
// pictures' output and their buffers (OutputPictureIfDecoded to OutputFieldPicturePair), and the colour conversion by
// DMA and its interrupt handlers (StartBlockChainToScratchpad to ConvertPictureColours). Its start is exact: the
// hand-written prediction object ends at 0x20DEE8, and this file's .rodata starts at 0x250300 and
// its .data at 0x27B040, after src/lib/mpeg_macroblock.cpp's. Its end is chosen: the bit reader of
// src/lib/mpeg_bit_reader.cpp follows, which nothing here calls. Its .rodata is its messages and
// the extension table, its .data the IPU commands' table g_ipuCommandWindowInvalid and the table g_displayFieldCounts (which
// ends at 0x27B0A8, before the padding to the IPU library's .data), its .bss StartBlockChainToScratchpad's
// buffer. One file between those edges, with no evidence of a boundary inside it; it could be
// several. Written for this project from retail's code.
#include "common.h"
#include "asm_func.h"
#include "ee_registers.h"
#include "mpeg_decoder.h"
#include "system.h"
#include "functions/mpeg_decoder.h"
#include "functions/mpeg_macroblock.h"
#include "functions/system_calls.h"
#include "functions/text_format.h"

// The start codes (after the prefix 0x000001) the decoder looks for.
enum MpegStartCode {
    MPEG_START_CODE_PREFIX = 0x000001,  // the 24 bits every start code begins with
    MPEG_START_PICTURE = 0x100,
    MPEG_START_SLICE_FIRST = 0x101,     // the slices' codes: their vertical position
    MPEG_START_SLICE_LAST = 0x1AF,
    MPEG_START_USER_DATA = 0x1B2,
    MPEG_START_SEQUENCE = 0x1B3,
    MPEG_START_EXTENSION = 0x1B5,
    MPEG_START_SEQUENCE_END = 0x1B7,
    MPEG_START_GROUP = 0x1B8,
};

// The bits of a macroblock's type (macroblock_type, as the IPU's table decodes it).
enum MpegMacroblockType {
    MPEG_MB_INTRA = 0x1,                // intra coded
    MPEG_MB_PATTERN = 0x2,              // has a coded block pattern
    MPEG_MB_BACKWARD = 0x4,             // has backward motion vectors
    MPEG_MB_FORWARD = 0x8,              // has forward motion vectors
    MPEG_MB_QUANT = 0x10,               // carries a new quantiser scale
    MPEG_MB_CODED = MPEG_MB_INTRA | MPEG_MB_PATTERN,    // has blocks to decode
};

// A macroblock's motion type (frame_motion_type or field_motion_type).
enum MpegMotionType {
    MPEG_MOTION_FIELD = 1,              // field prediction
    MPEG_MOTION_FRAME = 2,              // frame prediction (16x8 in a field picture)
    MPEG_MOTION_DUAL_PRIME = 3,
};

// The special codes of the macroblock address increment's table.
#define MPEG_ADDRESS_STUFFING 0x22      // macroblock stuffing, skipped
#define MPEG_ADDRESS_ESCAPE 0x23        // macroblock escape: 33 more
#define MPEG_ADDRESS_ESCAPE_STEP 33

// How many polls of a busy IPU before the decoder runs its stall callback.
#define MPEG_STALL_POLLS 5000

// A macroblock's sizes: as BDEC decodes it (384 samples of 16 bits), as stored in a picture
// buffer for CSC (384 bytes, RAW8), and as CSC converts it (16x16 pixels of RGBA32).
#define MPEG_MACROBLOCK_DECODED_BYTES 0x300
#define MPEG_MACROBLOCK_RAW8_BYTES 0x180
#define MPEG_MACROBLOCK_RAW8_QWC (MPEG_MACROBLOCK_RAW8_BYTES / 16)
#define MPEG_MACROBLOCK_RGBA32_BYTES 0x400
#define MPEG_MACROBLOCK_RGBA32_QWC (MPEG_MACROBLOCK_RGBA32_BYTES / 16)

// The most macroblocks one CSC command converts (its count is 10 bits), and the most quadwords
// one DMA transfer moves.
#define IPU_CSC_CHUNK_MACROBLOCKS 0x3FF
#define DMA_MAX_QWC 0xFFFF

// The colour conversion's output in chunks of 0x3FF macroblocks, which ConvertLargePictureColours
// starts and its DMA handler ContinueColourConversionOutput carries on.
struct ColourOutputTransfer {
    volatile s32 done;      // 0x00: the chunks done
    s32 error;              // 0x04: set when the output channel was still busy after a chunk
    s32 size;               // 0x08: the picture's macroblocks, then those of the last chunk
    s32 addr;               // 0x0C: the next chunk's address
    s32 total;              // 0x10: the chunks in all
};

// What is left of the colour conversion's input to send (ContinueColourConversionInput): its
// quadwords and where it continues.
struct PendingInput { u32 size; u32 addr; };

// Other files' functions.
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" s64 MultiplySigned64(s64 u, s64 v);
s32 AddDmaHandlerAlt(s32 channel, s32 (*handler)(s32, void*), s32 next, void* arg);
s32 RemoveDmaHandler(s32 channel, s32 id);

// This file's functions, called before their definitions.
s32 DecodeSliceMacroblocks(MpegDecoder* self, s32 count);
s32 HandleSkippedMacroblock(MpegDecoder *self, MpegMotionVector *vectors, s32 *motionType, s32 *select, s32 *type);
s32 DecodeMacroblock(MpegDecoder* self, s32* type, s32* motionType, s32* dctType, MpegMotionVector* vectors, s32* select, s32* dualPrime);
void ReadFieldMotionVector(MpegDecoder* self, MpegMotionVector* vectors, s32* dualPrime, s32* select, s32 direction, s32 vectorCount, s32 frameMotion, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame);
void ReadMotionVector(MpegDecoder* self, MpegMotionVector* vector, s32* dualPrime, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame, s32 half);
void SendIpuCommand(MpegDecoder* self, u32 command);
void WaitIpuCommandDone(MpegDecoder* self);
s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table);
s32 PeekIpuBits(MpegDecoder* self, s32 count);
void SkipIpuBits(MpegDecoder* self, u32 count);
u32 ReadIpuBits(MpegDecoder* self, s32 count);
void FindNextStartCode(MpegDecoder* self);
s32 ReadSliceQuantiser(MpegDecoder* self);
void ReadPictureHeader(MpegDecoder* self);
void ReadExtensionsAndUserData(MpegDecoder* self);
void ReadPictureCodingExtension(MpegDecoder* self);
void SkipExtraInformation(MpegDecoder* self);
s32 UpdatePictureOrder(MpegDecoder* self, s32 temporalReference);
void ReadGroupOfPicturesHeader(MpegDecoder* self);
void ReadQuantiserMatrixExtension(MpegDecoder *self);
void ReadPictureDisplayExtension(MpegDecoder* self);
void ReadCopyrightExtension(MpegDecoder* self);
void OutputFramePicture(MpegDecoder* self, MpegPicture* picture, s32 count);
void OutputFieldPicturePair(MpegDecoder* self, MpegPicture* first, MpegPicture* second, s32 count);
void StartIpuOutputDma(u32 address, s32 size);
void ConvertPictureColours(MpegDecoder* self, MpegPicture* picture);

// Sets or clears the MPEG-1 mode bit of the IPU's control register, as the sequence header says.
void SetIpuMpeg1Mode(u32 value)
{
    u32* control = (u32*)IPU_CTRL;
    u32 result = (*control & ~(1u << IPU_CTRL_MP1_SHIFT)) | (value << IPU_CTRL_MP1_SHIFT);
    *control = result;
}

// Takes the IPU's next 32 bits as the decoder's window, of which those past the bit position
// within the word are still unread, or all 32 when IPU_TOP's bit 63 (BUSY in the public
// documentation) is clear.
static inline void RefreshIpuWindow(MpegDecoder* self)
{
    u32 bitPosition = EE_REGISTER(IPU_BP);
    s64 top = *(s64*)IPU_TOP;
    self->window = (s32)top;
    if (top < 0) {
        u32 bitInWord = bitPosition & 0x1F;
        self->windowBits = bitInWord != 0 ? 32 - bitInWord : 0;
    } else {
        self->windowBits = 32;
    }
}

// Waits for the IPU's block decode, running the decoder's stall callback while its input runs
// dry, refreshes the bit window and reports "Error code detected(BDEC)" and resets the IPU on an
// error.
s32 WaitIpuDecodeDone(MpegDecoder* self)
{
    MpegSignal stall;
    MpegSignal signal;
    s32 result = 1;
    WaitIpuCommandDone(self);
    // Wait while the IPU's output still runs, feeding it more stream when its input channel
    // has stopped with nothing left.
    while (EE_REGISTER(DMA_FROM_IPU_QWC) != 0 && (EE_REGISTER(IPU_CTRL) & IPU_CTRL_ECD) == 0) {
        if (EE_REGISTER(DMA_TO_IPU_QWC) == 0 && (EE_REGISTER(DMA_TO_IPU_CHCR) & DMA_CHCR_STR) == 0) {
            stall.kind = MPEG_MESSAGE_STALL;
            RunMpegCallback(self->handle, &stall);
        }
    }
    // Take back the IPU's bit position into the decoder's window.
    RefreshIpuWindow(self);
    // An error: report it, tell the callback, and reset the IPU and its output channel.
    if ((EE_REGISTER(IPU_CTRL) & IPU_CTRL_ECD) != 0) {
        result = 0;
        ReportMpegError(self, "Error code detected(BDEC)");
        signal.kind = MPEG_MESSAGE_DMA_START;
        RunMpegCallback(self->handle, &signal);
        EE_REGISTER(IPU_CTRL) = IPU_CTRL_RST;
        signal.kind = MPEG_MESSAGE_DMA_END;
        RunMpegCallback(self->handle, &signal);
        DisableInterrupts();
        EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
        EE_REGISTER(DMA_FROM_IPU_CHCR) = 0;
        *(u32*)DMA_ENABLEW = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
        EnableInterrupts();
        EE_REGISTER(DMA_FROM_IPU_QWC) = 0;
    }
    return result;
}

// Decodes a motion vector's dmvector code with the IPU (ReadMotionVector reads one after each
// component of a dual prime vector).
s32 DecodeIpuMotionCode(MpegDecoder* self)
{
    return DecodeIpuVariableLength(self, IPU_VDEC_DMVECTOR);
}

// A dual prime difference scaled by half (DUAL_PRIME_HALF) or three halves, rounded as the
// standard's (scaled + (delta > 0)) >> 1. Three halves takes the tripled difference from a local
// computed before the branch, as retail does (the product written inside the macro is computed
// on both sides of it).
#define DUAL_PRIME_SCALED(delta, scaled) (((delta) > 0 ? (scaled) + 1 : (scaled)) >> 1)
#define DUAL_PRIME_HALF(delta) DUAL_PRIME_SCALED(delta, delta)

// Works out a dual prime macroblock's derived vectors from its vector and the decoded difference:
// for a frame picture, the two vectors toward the opposite fields (scaled by 1/2 and 3/2 of the
// distance in the order the top field first flag gives, one line up and one down); for a field
// picture, the one toward the opposite field.
void ComputeDualPrimeVectors(MpegDecoder* self, s32* derived, s32* vector, s32 deltaX, s32 deltaY)
{
    if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
        if (self->topFieldFirst != 0) {
            derived[0] = DUAL_PRIME_HALF(deltaX) + vector[0];
            derived[1] = DUAL_PRIME_HALF(deltaY) + vector[1] - 1;
            s32 tripleX = deltaX * 3;
            derived[2] = DUAL_PRIME_SCALED(deltaX, tripleX) + vector[0];
            s32 tripleY = deltaY * 3;
            derived[3] = DUAL_PRIME_SCALED(deltaY, tripleY) + vector[1] + 1;
        } else {
            s32 tripleX = deltaX * 3;
            derived[0] = DUAL_PRIME_SCALED(deltaX, tripleX) + vector[0];
            s32 tripleY = deltaY * 3;
            derived[1] = DUAL_PRIME_SCALED(deltaY, tripleY) + vector[1] - 1;
            derived[2] = DUAL_PRIME_HALF(deltaX) + vector[0];
            derived[3] = DUAL_PRIME_HALF(deltaY) + vector[1] + 1;
        }
        return;
    }
    // A field picture: one line up from the bottom field, down from the top.
    derived[0] = DUAL_PRIME_HALF(deltaX) + vector[0];
    s32 derivedY = DUAL_PRIME_HALF(deltaY) + vector[1];
    derived[1] = derivedY;
    if (self->pictureStructure == MPEG_STRUCTURE_TOP_FIELD) {
        derived[1] = derivedY - 1;
    } else {
        derived[1] = derivedY + 1;
    }
}

// Reads the macroblock address increment with the IPU's table, adding 33 for each escape code and
// skipping the stuffing code; reports an invalid code.
s32 ReadMacroblockAddressIncrement(MpegDecoder *self)
{
    s32 total = 0;
    s32 again;
    do {
        s32 code = DecodeIpuVariableLength(self, IPU_VDEC_ADDRESS_INCREMENT);
        switch ((u32)code) {
        case MPEG_ADDRESS_STUFFING:
            again = 1;
            break;
        case MPEG_ADDRESS_ESCAPE:
            again = 1;
            total += MPEG_ADDRESS_ESCAPE_STEP;
            break;
        case 0: {
            // No code the table knows: MPEG-2's stuffing (eleven bits 00000001111) or an error.
            s32 peeked = PeekIpuBits(self, 11);
            if (self->mpeg2 != 0 && peeked == 0xF) {
                SkipIpuBits(self, 11);
                again = 1;
            } else {
                ReportMpegErrorFormat(self, "Invalid macroblock_address_increment code(0x%08x)", code);
                self->errored = 1;
                return 1;
            }
            break;
        }
        default:
            total += code;
            again = 0;
            break;
        }
    } while (again);
    return total;
}

// What DecodeSliceMacroblocks (and ReadSliceStart) returns.
enum SliceStatus {
    SLICE_STATUS_DONE = 0,              // the picture's macroblocks are done
    SLICE_STATUS_ERROR = 1,             // a slice's error: go on with the next slice
    SLICE_STATUS_ABORT = 2,             // the picture cannot be decoded
    SLICE_STATUS_SLICE_END = 3,         // the slice ended: go on with the next one
};

// Decodes every macroblock of a picture (half of them for a field) with DecodeSliceMacroblocks,
// then adds the residuals, reporting "= Skip to the next picture =" on an error.
s32 DecodeAllMacroblocks(MpegDecoder* self)
{
    s32 status;
    s32 count;
    s32 succeeded;
    // Decode slices until the picture's macroblocks are done or the picture fails.
    self->currentMacroblock = 0;
    self->f814 = 0;
    count = self->mbWidth * self->mbHeight;
    if (self->pictureStructure != MPEG_STRUCTURE_FRAME) count = count >> 1;
    do {
        status = DecodeSliceMacroblocks(self, count);
    } while (status == SLICE_STATUS_ERROR || status == SLICE_STATUS_SLICE_END);
    // Let the IPU and the prediction's scratchpad transfer finish, then add the last
    // macroblock's residual. (The busy test as a shifted bit: & DMA_CHCR_STR tests differently.)
    WaitIpuCommandDone(self);
    if (WaitIpuDecodeDone(self) == 0) status = SLICE_STATUS_ABORT;
    while ((EE_REGISTER(DMA_TO_SPR_CHCR) >> DMA_CHCR_STR_SHIFT) & 1) {}
    if (status == SLICE_STATUS_DONE) AddMacroblockResiduals(self, self->currentMacroblock == 0);
    if (status == SLICE_STATUS_ERROR || status == SLICE_STATUS_ABORT) ReportMpegError(self, "= Skip to the next picture =");
    succeeded = (status == SLICE_STATUS_DONE);
    return succeeded;
}

// The motion vector predictors of a macroblock: vectors[direction] is the first vector of a
// direction and vectors[direction + 2] the second (a field macroblock's other field).
enum MotionDirection {
    MOTION_FORWARD = 0,
    MOTION_BACKWARD = 1,
};
#define MOTION_SECOND 2

// Resets a direction's two motion vector predictors to zero.
static inline void ResetMotionPredictors(MpegMotionVector* vectors, s32 direction)
{
    vectors[direction + MOTION_SECOND].y = 0;
    vectors[direction + MOTION_SECOND].x = 0;
    vectors[direction].y = 0;
    vectors[direction].x = 0;
}

// Finds the next start code, checks it is a slice code (0x101 to 0x1AF), reads the slice's
// quantiser and address increment, and gives the index of the slice's first macroblock.
s32 ReadSliceStart(MpegDecoder *self, s32 unusedCount, s32 *index, s32 *pending, MpegMotionVector *vectors)
{
    u32 startCode;
    s32 verticalExtension;
    s32 increment;

    self->errored = 0;
    FindNextStartCode(self);
    startCode = (u32)PeekIpuBits(self, 32);
    if (startCode - MPEG_START_SLICE_FIRST >= MPEG_START_SLICE_LAST - MPEG_START_SLICE_FIRST + 1) {
        ReportMpegErrorFormat(self, "slice_start_code(0x%08x) out of range", startCode);
        return SLICE_STATUS_ABORT;
    }
    SkipIpuBits(self, 32);
    verticalExtension = ReadSliceQuantiser(self);
    increment = ReadMacroblockAddressIncrement(self);
    *pending = increment;
    if (self->errored != 0) {
        ReportMpegError(self, "_sliceA0(): error happens");
        return SLICE_STATUS_ERROR;
    }
    // The first macroblock from the slice's row (the start code's low byte, counted from 1, plus
    // 128 rows per vertical position extension, always 0 here) and its increment; the
    // predictors reset.
    *index = ((verticalExtension << 7) + (startCode & 0xFF) - 1) * self->mbWidth + increment - 1;
    *pending = 1;
    self->dcReset = 1;
    ResetMotionPredictors(vectors, MOTION_FORWARD);
    ResetMotionPredictors(vectors, MOTION_BACKWARD);
    return SLICE_STATUS_DONE;
}

// Decodes the macroblocks of one slice, up to the picture's count, reading each macroblock's
// address increment; returns a SliceStatus when it has to stop.
s32 DecodeSliceMacroblocks(MpegDecoder* self, s32 count)
{
    MpegMotionVector vectors[4];
    s32 select[4];
    s32 dualPrime[4];
    s32 index, pending, type, motionType, dctType;
    index = 0;
    pending = 0;
    s32 status = ReadSliceStart(self, count, &index, &pending, vectors);
    if (status != SLICE_STATUS_DONE) return status;
    self->errored = 0;
    for (;;) {
        // Stop at the count; otherwise wait for the last block decode, and at a slice end (23
        // zero bits) or after an error go back for the next slice. pending counts the
        // macroblocks the last address increment covers: the skipped ones, then a coded one.
        if (!(index < count)) return SLICE_STATUS_DONE;
        self->macroblock[self->currentMacroblock].skipped = 0;
        if (WaitIpuDecodeDone(self) == 0) return SLICE_STATUS_ABORT;
        if (pending == 0) {
            if (PeekIpuBits(self, 23) == 0) {
                self->errored = 0;
                return SLICE_STATUS_SLICE_END;
            }
            if (self->errored != 0) {
                self->errored = 0;
                return SLICE_STATUS_SLICE_END;
            }
            pending = ReadMacroblockAddressIncrement(self);
            if (self->errored != 0) {
                self->errored = 0;
                return SLICE_STATUS_ERROR;
            }
        }
        if (!(index < count)) {
            ReportMpegError(self, "Too many macroblocks in picture");
            return SLICE_STATUS_ABORT;
        }
        // A coded macroblock, or one of a run of skipped ones.
        if (pending == 1) {
            if (DecodeMacroblock(self, &type, &motionType, &dctType, vectors, select, dualPrime) == 0) {
                self->errored = 0;
                return SLICE_STATUS_ERROR;
            }
        } else {
            if (HandleSkippedMacroblock(self, vectors, &motionType, select, &type) == 0) {
                self->errored = 0;
                return SLICE_STATUS_ABORT;
            }
        }
        // Predict it, add the previous macroblock's residual (double-buffered), and move on.
        if (PrepareMacroblockPrediction(self, index, pending, type, motionType, vectors, select, dualPrime) == 0) {
            self->errored = 0;
            return SLICE_STATUS_ABORT;
        }
        if (index != 0) AddMacroblockResiduals(self, self->currentMacroblock ^ 1);
        index = index + 1;
        self->currentMacroblock = self->currentMacroblock ^ 1;
        pending = pending - 1;
    }
}

// Sets up a skipped macroblock: no blocks, the DC predictors reset, and in a P picture zero
// forward motion (frame motion, or field motion from the field's own parity); reports "skiped
// macroblock in I picure is not allowed" for an intra picture.
s32 HandleSkippedMacroblock(MpegDecoder *self, MpegMotionVector *vectors, s32 *motionType, s32 *select, s32 *type)
{
    s32 ok = 1;
    u32 bottomField;

    self->macroblock[self->currentMacroblock].skipped = 1;
    self->dcReset = 1;
    if (self->pictureType == MPEG_PICTURE_P) {
        ResetMotionPredictors(vectors, MOTION_FORWARD);
    }
    if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
        *motionType = MPEG_MOTION_FRAME;
    } else {
        *motionType = MPEG_MOTION_FIELD;
        bottomField = self->pictureStructure == MPEG_STRUCTURE_BOTTOM_FIELD;
        select[MOTION_BACKWARD] = bottomField;
        select[MOTION_FORWARD] = bottomField;
    }
    if (self->pictureType == MPEG_PICTURE_I) {
        ReportMpegError(self, "skiped macroblock in I picure is not allowed");
        ok = 0;
    }
    *type &= ~MPEG_MB_INTRA;
    return ok;
}

// Reads a macroblock's type, motion type, quantiser and motion vectors by the picture's coding and
// sends the IPU the command that decodes its blocks (DecodeSliceMacroblocks calls it).
s32 DecodeMacroblock(MpegDecoder* self, s32* type, s32* motionType, s32* dctType, MpegMotionVector* vectors, s32* select, s32* dualPrime)
{
    s32 vectorCount, frameMotion, fieldInFrame, isDualPrime;
    s32 typeCode;

    // The macroblock type, by the table of the picture's coding type.
    EE_REGISTER(IPU_CTRL) = (EE_REGISTER(IPU_CTRL) & ~(7u << IPU_CTRL_PCT_SHIFT)) | (self->pictureType << IPU_CTRL_PCT_SHIFT);
    typeCode = DecodeIpuVariableLength(self, IPU_VDEC_MACROBLOCK_TYPE);
    *type = typeCode;
    if (typeCode == 0) {
        ReportMpegError(self, "Invalid macroblock_type code: 0");
        self->errored = 1;
        return 0;
    }
    // The motion type: read, or implied for frame-only prediction and concealment vectors.
    if (typeCode & (MPEG_MB_FORWARD | MPEG_MB_BACKWARD)) {
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME && self->framePredFrameDct != 0) {
            *motionType = MPEG_MOTION_FRAME;
        } else {
            *motionType = ReadIpuBits(self, 2);
        }
    } else if (typeCode & MPEG_MB_INTRA) {
        if (self->concealmentMotionVectors != 0) {
            *motionType = (self->pictureStructure == MPEG_STRUCTURE_FRAME) ? MPEG_MOTION_FRAME : MPEG_MOTION_FIELD;
        }
    }
    // How many vectors, and whether they are frame or field vectors.
    if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
        vectorCount = (*motionType == MPEG_MOTION_FIELD) ? 2 : 1;
        frameMotion = (*motionType == MPEG_MOTION_FRAME);
    } else {
        frameMotion = 0;
        vectorCount = (*motionType == MPEG_MOTION_FRAME) ? 2 : 1;
    }
    isDualPrime = (*motionType == MPEG_MOTION_DUAL_PRIME);
    fieldInFrame = 0;
    if (frameMotion == 0) {
        fieldInFrame = (self->pictureStructure == MPEG_STRUCTURE_FRAME);
    }
    // Field or frame DCT, and a new quantiser scale.
    s32 dctBit;
    if (self->pictureStructure == MPEG_STRUCTURE_FRAME && self->framePredFrameDct == 0) {
        if ((*type & MPEG_MB_CODED) != 0) {
            dctBit = ReadIpuBits(self, 1);
        } else {
            dctBit = 0;
        }
    } else {
        dctBit = 0;
    }
    *dctType = dctBit;
    if (*type & MPEG_MB_QUANT) {
        self->quantiserScale = ReadIpuBits(self, 5);
    }
    // The forward vectors (or an intra macroblock's concealment vectors), then the backward ones.
    if ((*type & MPEG_MB_FORWARD) || ((*type & MPEG_MB_INTRA) && self->concealmentMotionVectors)) {
        if (self->mpeg2) {
            ReadFieldMotionVector(self, vectors, dualPrime, select, MOTION_FORWARD, vectorCount, frameMotion, self->fCode[0] - 1, self->fCode[1] - 1, isDualPrime, fieldInFrame);
        } else {
            s32 rsize = self->forwardFCode - 1;
            ReadMotionVector(self, vectors, dualPrime, rsize, rsize, 0, 0, self->fullPelForward);
        }
    }
    if (self->errored) {
        return 0;
    }
    if (*type & MPEG_MB_BACKWARD) {
        if (self->mpeg2) {
            ReadFieldMotionVector(self, vectors, dualPrime, select, MOTION_BACKWARD, vectorCount, frameMotion, self->fCode[2] - 1, self->fCode[3] - 1, 0, fieldInFrame);
        } else {
            s32 rsize = self->backwardFCode - 1;
            ReadMotionVector(self, vectors + MOTION_BACKWARD, dualPrime, rsize, rsize, 0, 0, self->fullPelBackward);
        }
    }
    if (self->errored) {
        return 0;
    }
    // The marker bit after concealment vectors.
    if ((*type & MPEG_MB_INTRA) && self->concealmentMotionVectors) {
        SkipIpuBits(self, 1);
    }
    // Coded blocks: have the IPU decode them into the macroblock's output (BDEC).
    if (*type & MPEG_MB_CODED) {
        StartIpuOutputDma(self->macroblock[self->currentMacroblock].output, MPEG_MACROBLOCK_DECODED_BYTES);
        WaitIpuCommandDone(self);
        s32 intraAndScale = ((*type & MPEG_MB_INTRA) << IPU_BDEC_INTRA_SHIFT) | (self->quantiserScale << IPU_BDEC_QUANTISER_SHIFT);
        s32 commandBits = (self->dcReset << IPU_BDEC_DC_RESET_SHIFT) | IPU_COMMAND_BDEC;
        s32 dctField = *dctType << IPU_BDEC_FIELD_DCT_SHIFT;
        SendIpuCommand(self, intraAndScale | commandBits | dctField);
    } else {
        self->macroblock[self->currentMacroblock].skipped = 1;
    }
    // Reset the DC and motion predictors where the standard requires: the DC after a
    // non-intra macroblock, the vectors after an intra one without concealment vectors and the
    // forward ones after a P picture's macroblock without motion (which predicts with zero
    // motion from the same parity).
    self->dcReset = 0;
    if (self->errored) {
        return 0;
    }
    if ((*type & MPEG_MB_INTRA) == 0) {
        self->dcReset = 1;
    }
    if ((*type & MPEG_MB_INTRA) && self->concealmentMotionVectors == 0) {
        ResetMotionPredictors(vectors, MOTION_FORWARD);
        ResetMotionPredictors(vectors, MOTION_BACKWARD);
    }
    s32 pictureType = self->pictureType;
    if (pictureType == MPEG_PICTURE_P && (*type & (MPEG_MB_INTRA | MPEG_MB_FORWARD)) == 0) {
        ResetMotionPredictors(vectors, MOTION_FORWARD);
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            *motionType = MPEG_MOTION_FRAME;
        } else {
            *motionType = MPEG_MOTION_FIELD;
            *select = (self->pictureStructure == MPEG_STRUCTURE_BOTTOM_FIELD);
        }
    }
    return 1;
}

// Adds a decoded motion code and residual to a motion vector component, wrapping it into the
// range of the vector size (f_code - 1 as rsize: a range of 16 << rsize either way), halving it
// first and doubling it after for a full-pel vector.
void ApplyMotionVectorDelta(s32* component, s32 rsize, s32 code, s32 residual, s32 half)
{
    s32 range = 16 << rsize;
    s32 value = *component;
    if (half) {
        value >>= 1;
    }
    if (code > 0) {
        value += ((code - 1) << rsize) + residual + 1;
        if (value >= range) {
            value -= range * 2;
        }
    } else if (code < 0) {
        value -= ((-code - 1) << rsize) + residual + 1;
        if (value < -range) {
            value += range * 2;
        }
    }
    *component = half ? value << 1 : value;
}

// Reads a direction's motion vectors in the MPEG-2 layout: one vector (with its field select
// bit for field motion, and copied as the second vector), or two field vectors, each after its
// field select bit.
void ReadFieldMotionVector(MpegDecoder* self, MpegMotionVector* vectors, s32* dualPrime, s32* select, s32 direction, s32 vectorCount, s32 frameMotion, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame)
{
    s32 fieldSelect;

    if (vectorCount == 1) {
        if (frameMotion == 0 && isDualPrime == 0) {
            fieldSelect = ReadIpuBits(self, 1);
            select[direction] = fieldSelect;
            select[direction + MOTION_SECOND] = fieldSelect;
        }
        MpegMotionVector* vector = &vectors[direction];
        ReadMotionVector(self, vector, dualPrime, rsizeX, rsizeY, isDualPrime, fieldInFrame, 0);
        vector[MOTION_SECOND].x = vector[0].x;
        vector[MOTION_SECOND].y = vector[0].y;
    } else {
        select[direction] = ReadIpuBits(self, 1);
        ReadMotionVector(self, &vectors[direction], dualPrime, rsizeX, rsizeY, isDualPrime, fieldInFrame, 0);
        select[direction + MOTION_SECOND] = ReadIpuBits(self, 1);
        ReadMotionVector(self, &vectors[direction + MOTION_SECOND], dualPrime, rsizeX, rsizeY, isDualPrime, fieldInFrame, 0);
    }
}

// Reads a motion vector's two components (each a motion code from the IPU's table, then rsize
// residual bits when both are non-zero) and applies them with ApplyMotionVectorDelta; a dual
// prime vector has a dmvector code after each, and a field vector of a frame picture keeps its
// vertical component in field lines (halved, then doubled back).
void ReadMotionVector(MpegDecoder* self, MpegMotionVector* vector, s32* dualPrime, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame, s32 half)
{
    s32 code;
    s32 residual;

    code = DecodeIpuVariableLength(self, IPU_VDEC_MOTION_CODE);
    if (rsizeX != 0 && code != 0) {
        residual = ReadIpuBits(self, rsizeX);
    } else {
        residual = 0;
    }
    ApplyMotionVectorDelta(&vector->x, rsizeX, code, residual, half);
    if (isDualPrime != 0) {
        dualPrime[0] = DecodeIpuMotionCode(self);
    }
    code = DecodeIpuVariableLength(self, IPU_VDEC_MOTION_CODE);
    if (rsizeY != 0 && code != 0) {
        residual = ReadIpuBits(self, rsizeY);
    } else {
        residual = 0;
    }
    if (fieldInFrame != 0) {
        vector->y = vector->y >> 1;
    }
    ApplyMotionVectorDelta(&vector->y, rsizeY, code, residual, half);
    if (fieldInFrame != 0) {
        vector->y = vector->y << 1;
    }
    if (isDualPrime != 0) {
        dualPrime[1] = DecodeIpuMotionCode(self);
    }
}

// By command code (IPU_COMMAND_SHIFT): whether the command leaves the decoder's copy of the bit
// window stale, so the next peek must read IPU_TOP again (BCLR, IDEC, SETIQ, SETVQ, CSC, PACK and
// SETTH; not BDEC, VDEC or FDEC, after which the decoder refreshes it itself).
u32 g_ipuCommandWindowInvalid[10] = { 0x1, 0x1, 0x0, 0x0, 0x0, 0x1, 0x1, 0x1, 0x1, 0x1 };

// Writes a command to the IPU's command register and records whether it leaves the bit window
// stale (g_ipuCommandWindowInvalid).
void SendIpuCommand(MpegDecoder* self, u32 command)
{
    u32 index = command >> IPU_COMMAND_SHIFT;
    volatile u32* commandRegister = (volatile u32*)IPU_CMD;
    *commandRegister = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[index];
}

// Whether the IPU runs a command without having hit an error.
#define IPU_BUSY_WITHOUT_ERROR() ((EE_REGISTER(IPU_CTRL) & (IPU_CTRL_BUSY | IPU_CTRL_ECD)) == IPU_CTRL_BUSY)

// Waits while the IPU runs a command (and has hit no error), running the stall callback after
// every 5000 polls.
static inline void WaitWhileIpuBusy(MpegDecoder* self)
{
    s32 polls = 0;
    while (IPU_BUSY_WITHOUT_ERROR()) {
        if (polls++ > MPEG_STALL_POLLS) {
            RunMpegStallCallback(self->handle);
            polls = 0;
        }
    }
}

// Waits while the IPU is busy, as WaitWhileIpuBusy. Retail's leaves a value in $v0, but the
// function is void: WaitIpuDecodeDone's and FindNextStartCode's registers show that their calls
// take no result.
void WaitIpuCommandDone(MpegDecoder* self)
{
    WaitWhileIpuBusy(self);
}

// Waits while the IPU's command register reads negative (busy) with no error set, running the
// stall callback after every 5000 polls, and returns the register.
s64 WaitIpuCommandResult(MpegDecoder* self)
{
    s32 polls = 0;
    s64 result = *(volatile s64*)IPU_CMD;
    while (result < 0 && (EE_REGISTER(IPU_CTRL) & IPU_CTRL_ECD) == 0) {
        if (polls++ > MPEG_STALL_POLLS) {
            RunMpegStallCallback(self->handle);
            polls = 0;
        }
        result = *(volatile s64*)IPU_CMD;
    }
    return result;
}

// Waits for the IPU, then sends it a variable-length decode of a table (IpuVdecTable), waits for
// the decoded value, refreshes the bit window and flags an invalid code (a result of 0).
s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table)
{
    s32 readPolls = 0;
    s64 result;

    WaitWhileIpuBusy(self);
    s32 command = (table << IPU_VDEC_TABLE_SHIFT) | IPU_COMMAND_VDEC;
    EE_REGISTER(IPU_CMD) = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[command >> IPU_COMMAND_SHIFT];
    result = *(volatile s64*)IPU_CMD;
    while (result < 0) {
        if (readPolls++ > MPEG_STALL_POLLS) {
            RunMpegStallCallback(self->handle);
            readPolls = 0;
        }
        result = *(volatile s64*)IPU_CMD;
    }
    // RefreshIpuWindow, with the unread bits as a masked negation (the helper's test of a zero
    // position compiles to a branch retail's code does not have here).
    u32 bitPosition = EE_REGISTER(IPU_BP);
    s64 window = *(s64*)IPU_TOP;
    self->window = (s32)window;
    if (window < 0) {
        self->windowBits = (-(bitPosition & 0x1F)) & 0x1F;
    } else {
        self->windowBits = 32;
    }
    self->errored = ((s32)result == 0);
    return (s16)result;
}

// Sends a fixed-length read (FDEC) that consumes a count of bits (none to just look), and takes the next 32 bits as
// the decoder's window.
static inline void SendIpuBitRead(MpegDecoder* self, u32 command)
{
    EE_REGISTER(IPU_CMD) = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[command >> IPU_COMMAND_SHIFT];
    self->window = WaitIpuCommandResult(self);
}

// Returns the next bits of the IPU's bit stream without consuming them, reading the window
// again when it is stale or too short.
s32 PeekIpuBits(MpegDecoder* self, s32 count)
{
    if (self->windowInvalid != 0 || self->windowBits < count) {
        WaitWhileIpuBusy(self);
        SendIpuBitRead(self, IPU_COMMAND_FDEC);
        self->windowBits = 32;
    }
    return (u32)self->window >> (32 - count);
}

// Consumes a count of bits of the IPU's bit stream and refreshes the bit window.
void SkipIpuBits(MpegDecoder* self, u32 count)
{
    WaitWhileIpuBusy(self);
    SendIpuBitRead(self, count | IPU_COMMAND_FDEC);
    self->windowBits = 32;
}

// Returns the next bits of the IPU's bit stream and consumes them.
u32 ReadIpuBits(MpegDecoder* self, s32 count)
{
    u32 bits;
    WaitWhileIpuBusy(self);
    if (self->windowInvalid != 0 || self->windowBits < count) {
        SendIpuBitRead(self, IPU_COMMAND_FDEC);
    }
    bits = (u32)self->window >> (32 - count);
    self->windowBits = 32;
    SendIpuBitRead(self, count | IPU_COMMAND_FDEC);
    return bits;
}

// Aligns the IPU's bit stream to a byte and skips to the next start code prefix 0x000001.
void FindNextStartCode(MpegDecoder* self)
{
    WaitIpuCommandDone(self);
    volatile u32* bitPosition = (volatile u32*)IPU_BP;
    s32 bitsToByte = -(*bitPosition & 7) & 7;
    if (bitsToByte != 0) {
        SkipIpuBits(self, bitsToByte);
    }
    while (PeekIpuBits(self, 24) != MPEG_START_CODE_PREFIX) {
        SkipIpuBits(self, 8);
    }
}

// Reads a slice's 5-bit quantiser scale and skips its extra information (the intra slice flag,
// reserved bits and extra bytes); returns the vertical position extension, 0 here.
s32 ReadSliceQuantiser(MpegDecoder* self)
{
    self->quantiserScale = ReadIpuBits(self, 5);
    if (ReadIpuBits(self, 1) != 0) {
        ReadIpuBits(self, 1);
        SkipIpuBits(self, 7);
        SkipExtraInformation(self);
    }
    return 0;
}

// Reads start codes and their headers (sequence, group of pictures) up to the next picture's
// header, whose time stamps it asks the callback for; returns the picture's coding type, or 0 at
// the sequence's end.
s32 ParseMpegHeaders(MpegDecoder* self)
{
    u32 startCode;
    for (;;) {
        FindNextStartCode(self);
        startCode = ReadIpuBits(self, 32);
        switch (startCode) {
        case MPEG_START_SEQUENCE:
            ReadSequenceHeader(self);
            break;
        case MPEG_START_GROUP:
            ReadGroupOfPicturesHeader(self);
            break;
        case MPEG_START_SEQUENCE_END:
            return 0;
        case MPEG_START_PICTURE: {
            MpegPositionQuery position;
            ReadPictureHeader(self);
            position.kind = MPEG_MESSAGE_TIME_STAMPS;
            position.pts = -1;
            position.dts = -1;
            RunMpegCallback(self->handle, &position);
            self->pts = position.pts;
            self->dts = position.dts;
            return self->pictureType;
        }
        }
    }
}

// Reads a picture header: its temporal reference, coding type and VBV delay, the forward vector's
// code of P and B pictures and the backward one's of B pictures, then the extensions.
void ReadPictureHeader(MpegDecoder* self)
{
    s32 temporalReference = ReadIpuBits(self, 10);
    self->pictureType = ReadIpuBits(self, 3);
    ReadIpuBits(self, 16);
    if (self->pictureType == MPEG_PICTURE_P || self->pictureType == MPEG_PICTURE_B) {
        self->fullPelForward = ReadIpuBits(self, 1);
        self->forwardFCode = ReadIpuBits(self, 3);
    }
    if (self->pictureType == MPEG_PICTURE_B) {
        self->fullPelBackward = ReadIpuBits(self, 1);
        self->backwardFCode = ReadIpuBits(self, 3);
    }
    SkipExtraInformation(self);
    ReadExtensionsAndUserData(self);
    UpdatePictureOrder(self, temporalReference);
}

// An extension's handler: reads the extension's fields after its id.
typedef void (*ExtensionHandlerFn)(MpegDecoder* self);

// The handlers of the extensions by their 4-bit id (the sequence's in src/lib/mpeg_decoder.cpp);
// ReadExtensionsAndUserData copies the first 11.
extern const ExtensionHandlerFn g_mpegExtensionHandlers[12] = { RejectUnknownExtension, ReadSequenceExtension, ReadSequenceDisplayExtension, ReadQuantiserMatrixExtension, ReadCopyrightExtension, RejectSequenceScalableExtension, RejectUnknownExtension, ReadPictureDisplayExtension, ReadPictureCodingExtension, RejectSpatialScalableExtension, RejectTemporalScalableExtension, 0 };

// The highest extension id the table handles.
#define MPEG_EXTENSION_ID_LAST 10

// Reads the extensions and user data after a header, dispatching each extension by its id
// through a copy of g_mpegExtensionHandlers (an unknown id to the first) and skipping user data.
void ReadExtensionsAndUserData(MpegDecoder* self)
{
    s32 userDataCode = MPEG_START_USER_DATA;
    struct ExtensionHandlerSet { ExtensionHandlerFn fn[MPEG_EXTENSION_ID_LAST + 1]; };
    ExtensionHandlerSet handlers = *(const ExtensionHandlerSet*)g_mpegExtensionHandlers;
    s32 extensionCode = MPEG_START_EXTENSION;
    s32 startCode;

    // The codes and the id limit are held in registers through the loop, as retail does (each
    // written as a constant in place compiles differently).
    FindNextStartCode(self);
    u32 lastId = MPEG_EXTENSION_ID_LAST;
    while ((startCode = PeekIpuBits(self, 32)) == extensionCode || startCode == userDataCode) {
        if (startCode == extensionCode) {
            SkipIpuBits(self, 32);
            u32 id = (u32)ReadIpuBits(self, 4);
            if (lastId < id) {
                id = 0;
            }
            handlers.fn[id](self);
            FindNextStartCode(self);
        } else {
            SkipIpuBits(self, 32);
            FindNextStartCode(self);
        }
    }
}

// Reads the picture coding extension: the four vector sizes (f_code), the intra DC precision,
// the picture structure and the coding flags, setting the IPU's control register's fields for
// those it decodes with; skips the composite display fields.
void ReadPictureCodingExtension(MpegDecoder* self)
{
    self->fCode[0] = ReadIpuBits(self, 4);
    self->fCode[1] = ReadIpuBits(self, 4);
    self->fCode[2] = ReadIpuBits(self, 4);
    self->fCode[3] = ReadIpuBits(self, 4);
    *(u32*)IPU_CTRL = (*(u32*)IPU_CTRL & ~(3u << IPU_CTRL_IDP_SHIFT)) | (ReadIpuBits(self, 2) << IPU_CTRL_IDP_SHIFT);
    s32 structure = ReadIpuBits(self, 2);
    self->pictureStructure = structure;
    if (self->firstStructure == 0) self->firstStructure = structure;
    self->topFieldFirst = ReadIpuBits(self, 1);
    self->framePredFrameDct = ReadIpuBits(self, 1);
    self->concealmentMotionVectors = ReadIpuBits(self, 1);
    EE_REGISTER(IPU_CTRL) = (EE_REGISTER(IPU_CTRL) & ~(1u << IPU_CTRL_QST_SHIFT)) | (ReadIpuBits(self, 1) << IPU_CTRL_QST_SHIFT);
    EE_REGISTER(IPU_CTRL) = (EE_REGISTER(IPU_CTRL) & ~(1u << IPU_CTRL_AS_SHIFT)) | (ReadIpuBits(self, 1) << IPU_CTRL_AS_SHIFT);
    EE_REGISTER(IPU_CTRL) = (EE_REGISTER(IPU_CTRL) & ~(1u << IPU_CTRL_IVF_SHIFT)) | (ReadIpuBits(self, 1) << IPU_CTRL_IVF_SHIFT);
    self->repeatFirstField = ReadIpuBits(self, 1);
    ReadIpuBits(self, 1);
    self->progressiveFrame = ReadIpuBits(self, 1);
    if (ReadIpuBits(self, 1) == 0) return;
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 3);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 7);
    ReadIpuBits(self, 8);
}

// Skips bytes of extra information while the bit before each is set.
void SkipExtraInformation(MpegDecoder* self)
{
    while (ReadIpuBits(self, 1))
        SkipIpuBits(self, 8);
}

// Works out the picture's order number: the group of pictures' base plus the temporal reference,
// a lap of 1024 later when an I or P picture right after the group's header wraps [inference:
// the negative test never holds for a 10-bit field], and raises the highest order seen.
s32 UpdatePictureOrder(MpegDecoder* self, s32 temporalReference)
{
    s32 referenceOfFirst = 0;
    s32 wrapped = 0;
    if (self->pictureType != MPEG_PICTURE_B && temporalReference != 0) {
        if (temporalReference < 0) {
            wrapped = self->gopStart == 0;
        }
        self->gopStart = 0;
        referenceOfFirst = temporalReference;
    }
    s32 order = self->orderBase + temporalReference;
    self->pictureOrder = order;
    if (wrapped && referenceOfFirst >= temporalReference) {
        self->pictureOrder = order + 1024;
    }
    s32 highest = self->maxOrder;
    if (highest < self->pictureOrder) {
        highest = self->pictureOrder;
    }
    self->maxOrder = highest;
    return highest;
}

// Reads a group of pictures header: the time code (drop frame flag, hours, minutes, marker,
// seconds, pictures), the closed and broken link flags; the next pictures' order counts on from
// the highest so far.
void ReadGroupOfPicturesHeader(MpegDecoder* self)
{
    self->fE8 = 0;
    self->orderBase = self->maxOrder + 1;
    self->gopStart = 1;
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 5);
    ReadIpuBits(self, 6);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 6);
    ReadIpuBits(self, 6);
    self->closedGop = ReadIpuBits(self, 1);
    self->brokenLink = ReadIpuBits(self, 1);
    ReadExtensionsAndUserData(self);
}

// Reads the quantiser matrix extension's four load flags, having the IPU load the intra and
// non-intra matrices from the stream (SETIQ) and reporting the chroma matrices as unsupported.
void ReadQuantiserMatrixExtension(MpegDecoder *self)
{
    s32 load;

    load = ReadIpuBits(self, 1);
    self->loadIntraMatrix = load;
    if (load != 0) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, IPU_COMMAND_SETIQ);
        WaitIpuCommandDone(self);
    }
    load = ReadIpuBits(self, 1);
    self->loadNonIntraMatrix = load;
    if (load != 0) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, IPU_COMMAND_SETIQ | IPU_SETIQ_NON_INTRA);
        WaitIpuCommandDone(self);
    }
    load = ReadIpuBits(self, 1);
    if (load != 0) {
        ReportMpegError(self, "load_chroma_intra_quantizer_matrix == 1");
    }
    load = ReadIpuBits(self, 1);
    if (load == 0) {
        return;
    }
    ReportMpegError(self, "load_chroma_non_intra_quantizer_matrix == 1");
}

// Reads the picture display extension's centre offsets: one to three pairs of a 16-bit
// horizontal and vertical offset (each followed by a marker bit), as many as the fields the
// picture displays for.
void ReadPictureDisplayExtension(MpegDecoder* self)
{
    s32 offsetCount;
    s32 i;
    if (self->progressiveSequence != 0) {
        if (self->repeatFirstField != 0) offsetCount = (self->topFieldFirst != 0) ? 3 : 2;
        else offsetCount = 1;
    } else if (self->pictureStructure != MPEG_STRUCTURE_FRAME) {
        offsetCount = 1;
    } else {
        offsetCount = (self->repeatFirstField != 0) ? 3 : 2;
    }
    for (i = 0; i < offsetCount; i++) {
        self->centreHorizontal[i] = ReadIpuBits(self, 16);
        ReadIpuBits(self, 1);
        self->centreVertical[i] = ReadIpuBits(self, 16);
        ReadIpuBits(self, 1);
    }
}

// Reads and discards the copyright extension: its flag, identifier, original flag, reserved
// bits and the copyright number in three parts of 20, 22 and 22 bits, each after a marker bit.
void ReadCopyrightExtension(MpegDecoder* self)
{
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 8);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 7);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 20);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 22);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 22);
}

// Picks the picture being decoded by the picture structure (reporting "odd number of field
// pictures" for a frame after a lone field, or "unknown picture sutructure"), decodes its
// macroblocks with DecodeAllMacroblocks and marks it decoded.
s32 DecodePictureData(MpegDecoder* self)
{
    MpegPicture* picture;
    s32 decoded;
    s32 structure = self->pictureStructure;
    if (structure == MPEG_STRUCTURE_FRAME && self->secondField != 0) {
        ReportMpegError(self, "odd number of field pictures");
        self->secondField = 0;
        structure = self->pictureStructure;
    }
    switch (structure) {
    case MPEG_STRUCTURE_FRAME:
        picture = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_CURRENT];
        break;
    case MPEG_STRUCTURE_TOP_FIELD:
        picture = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_CURRENT];
        break;
    case MPEG_STRUCTURE_BOTTOM_FIELD:
        picture = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_CURRENT];
        break;
    default:
        picture = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_CURRENT];
        ReportMpegError(self, "unknown picture sutructure");
        break;
    }
    decoded = DecodeAllMacroblocks(self);
    if (decoded != 0) {
        picture->decoded = 1;
    }
    return decoded;
}

// When a decoded picture waits to be output, outputs the one due in display order (a B picture
// itself, otherwise the older reference) with OutputFramePicture or, for fields,
// OutputFieldPicturePair; then moves a pending timestamp override from phase 1 on to 2.
void OutputPictureIfDecoded(MpegDecoder* self, s32 pictureNumber, s32 pending)
{
    s32 number = pictureNumber;
    if (pending != 0) {
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            MpegPicture* first;
            if (self->pictureType == MPEG_PICTURE_B) {
                first = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_SPARE];
            } else {
                first = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE];
            }
            OutputFramePicture(self, first, number - 1);
        } else {
            MpegPicture* first;
            MpegPicture* second;
            if (self->pictureType == MPEG_PICTURE_B) {
                first = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_SPARE];
                second = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_SPARE];
            } else {
                first = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE];
                second = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE];
            }
            number = number - 1;
            OutputFieldPicturePair(self, first, second, number);
        }
    }
    if (self->overridePhase == 1) {
        self->overridePhase = 2;
    }
}

// Points a slot of each set (frame, top field, bottom field) at the picture of another slot.
#define MPEG_SET_SLOT_IN_EACH_SET(self, slot, from) \
    ((self)->pictures[MPEG_SLOT_FRAME + (slot)] = (self)->pictures[MPEG_SLOT_FRAME + (from)], \
     (self)->pictures[MPEG_SLOT_TOP_FIELD + (slot)] = (self)->pictures[MPEG_SLOT_TOP_FIELD + (from)], \
     (self)->pictures[MPEG_SLOT_BOTTOM_FIELD + (slot)] = (self)->pictures[MPEG_SLOT_BOTTOM_FIELD + (from)])

// Swaps a set's older and newer reference pictures through the caller's temporary (an inline
// function with a temporary of its own compiles differently).
#define SWAP_REFERENCES(self, swap, set) \
    (swap = (self)->pictures[(set) + MPEG_SLOT_OLDER_REFERENCE], \
     (self)->pictures[(set) + MPEG_SLOT_OLDER_REFERENCE] = (self)->pictures[(set) + MPEG_SLOT_NEWER_REFERENCE], \
     (self)->pictures[(set) + MPEG_SLOT_NEWER_REFERENCE] = swap)

// Chooses the picture buffer the current picture decodes into (rotating the references for an I
// or P picture, not for a second field), fills its record from the header's fields and returns
// whether the reference pictures it predicts from are decoded.
s32 SelectPictureBuffer(MpegDecoder* self, s32 secondField)
{
    MpegPicture* current = 0;
    s32 ok = 0;
    s32 referencesForGroup = self->pictureStructure == MPEG_STRUCTURE_FRAME ? 2 : 4;

    // A B picture decodes into the spare buffer and needs both references; once the group has
    // its own two references the broken link no longer matters, and before that, in an open
    // group after a broken link, the older reference is unusable.
    if (self->pictureType == MPEG_PICTURE_B) {
        MPEG_SET_SLOT_IN_EACH_SET(self, MPEG_SLOT_CURRENT, MPEG_SLOT_SPARE);
        if (self->pictureCount[0] + self->pictureCount[1] >= referencesForGroup) {
            self->fE8 = 0;
            self->brokenLink = 0;
            self->closedGop = 0;
        }
        if ((self->fE8 || self->brokenLink) && !self->closedGop) {
            self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
            self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
            self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
        }
        self->fE8 = 0;
        self->brokenLink = 0;
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            if ((self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1 || self->closedGop)
                && self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE]->decoded == 1) ok = 1;
        } else {
            if (((self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1
                  && self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1) || self->closedGop)
                && self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded == 1
                && self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded == 1) ok = 1;
        }
    } else {
        // An I or P picture becomes the newer reference (the references swap, except for a
        // second field, which joins its first) and a P picture needs the older one, or a
        // second field the first field it can predict from.
        if (secondField == 0) {
            MpegPicture* swap;
            SWAP_REFERENCES(self, swap, MPEG_SLOT_FRAME);
            SWAP_REFERENCES(self, swap, MPEG_SLOT_TOP_FIELD);
            SWAP_REFERENCES(self, swap, MPEG_SLOT_BOTTOM_FIELD);
        }
        MPEG_SET_SLOT_IN_EACH_SET(self, MPEG_SLOT_CURRENT, MPEG_SLOT_NEWER_REFERENCE);
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            if (self->pictureType != MPEG_PICTURE_P || self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1) ok = 1;
        } else {
            MpegPicture* firstField = self->pictureStructure == MPEG_STRUCTURE_TOP_FIELD
                ? self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]
                : self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE];
            if (self->pictureType != MPEG_PICTURE_P) ok = 1;
            else if ((secondField && firstField->decoded == 1)
                     || (self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1
                         && self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1)) ok = 1;
        }
    }

    // Copy the header's fields into the record of the buffer it decodes into.
    switch (self->pictureStructure) {
    case MPEG_STRUCTURE_BOTTOM_FIELD: current = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_CURRENT]; break;
    case MPEG_STRUCTURE_TOP_FIELD: current = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_CURRENT]; break;
    case MPEG_STRUCTURE_FRAME: current = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_CURRENT]; break;
    }
    current->decoded = 0;
    current->pts = self->pts;
    current->pictureType = self->pictureType;
    current->dts = self->dts;
    current->pictureStructure = self->pictureStructure;
    current->progressiveSequence = self->progressiveSequence;
    current->progressiveFrame = self->progressiveFrame;
    current->topFieldFirst = self->topFieldFirst;
    current->repeatFirstField = self->repeatFirstField;
    current->centreHorizontal[0] = self->centreHorizontal[0];
    current->centreHorizontal[1] = self->centreHorizontal[1];
    current->centreHorizontal[2] = self->centreHorizontal[2];
    current->centreVertical[0] = self->centreVertical[0];
    current->centreVertical[1] = self->centreVertical[1];
    current->centreVertical[2] = self->centreVertical[2];
    current->displayWidth = self->displayWidth;
    current->displayHeight = self->displayHeight;
    return ok;
}

// Checks that the caller's output buffer is big enough for the picture (in pixels, or in
// macroblocks when it gave no height), reporting "Too small buffer size for %dx%d picture" when
// it is not.
s32 CheckPictureBufferSize(MpegDecoder *self, MpegPicture *picture)
{
    char message[0x100];
    s32 fits;
    if (self->outputHeight != 0)
        fits = self->outputWidth >= picture->width && self->outputHeight >= picture->height;
    else
        fits = self->outputMacroblocks >= picture->mbWidth * picture->mbHeight;
    if (fits == 0) {
        FormatToString(message, "Too small buffer size for %dx%d picture\n", picture->width, picture->height);
        ReportMpegError(self, message);
    }
    return fits;
}

// Copies a decoded picture (RAW8 macroblocks, column by column) to the output buffer, each
// column into the scratchpad by DMA channel 9 and out by channel 8: one pass for a frame or an
// output given in macroblocks, two (one per field, of half columns) for a field pair.
void CopyPictureThroughScratchpad(MpegDecoder* self, MpegPicture* picture)
{
    s32 passes;
    u32 source = picture->address & EE_PHYSICAL_MASK;
    u32 destination = self->outputBuffer & EE_PHYSICAL_MASK;
    s32 sourceStride;
    s32 destinationStride;
    s32 qwc;
    s32 pass;
    s32 column;
    u32 to;

    if (self->pictureStructure == MPEG_STRUCTURE_FRAME || self->outputHeight == 0) {
        sourceStride = picture->mbHeight * MPEG_MACROBLOCK_RAW8_BYTES;
        qwc = sourceStride >> 4;
        if (self->outputHeight != 0)
            destinationStride = (self->outputHeight >> 4) * MPEG_MACROBLOCK_RAW8_BYTES;
        else
            destinationStride = sourceStride;
        passes = 1;
    } else {
        destinationStride = (self->outputHeight >> 4) * (MPEG_MACROBLOCK_RAW8_BYTES / 2);
        sourceStride = (picture->mbHeight >> 1) * MPEG_MACROBLOCK_RAW8_BYTES;
        passes = 2;
        qwc = sourceStride >> 4;
    }
    for (pass = 0; pass < passes; pass++) {
        to = destination;
        // Each column of macroblocks: into the scratchpad at 0, wait, then out to the output.
        for (column = 0; column < picture->mbWidth; column++) {
            DisableInterrupts();
            EE_REGISTER(DMA_TO_SPR_SADR) = 0;
            EE_REGISTER(DMA_TO_SPR_MADR) = source;
            EE_REGISTER(DMA_TO_SPR_QWC) = qwc;
            EE_REGISTER(DMA_TO_SPR_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY;
            EnableInterrupts();
            while (EE_REGISTER(DMA_TO_SPR_CHCR) & DMA_CHCR_STR) {
            }
            DisableInterrupts();
            EE_REGISTER(DMA_FROM_SPR_SADR) = 0;
            EE_REGISTER(DMA_FROM_SPR_MADR) = to;
            EE_REGISTER(DMA_FROM_SPR_QWC) = qwc;
            EE_REGISTER(DMA_FROM_SPR_CHCR) = DMA_CHCR_STR;
            EnableInterrupts();
            while (EE_REGISTER(DMA_FROM_SPR_CHCR) & DMA_CHCR_STR) {
            }
            while (EE_REGISTER(DMA_FROM_SPR_QWC) != 0) {
            }
            to += destinationStride;
            source += sourceStride;
        }
        destination += self->outputMacroblocks * (MPEG_MACROBLOCK_RAW8_BYTES / 2);
    }
}

// Marks a picture output: the first time, the decoder's phase becomes 2 and the picture number
// is kept as the first output's; every time, the flag that ends the decoding loop is set.
s32 SignalPictureReady(MpegDecoder* self)
{
    s32 result = 1;
    if (self->phase != 2) {
        s32 number = self->pictureNumber;
        self->phase = 2;
        self->firstPictureNumber = number;
    }
    self->pictureReady = result;
    return result;
}

// Works out an output picture's time stamps and flags (MpegPictureInfo) from its record, the
// decoder's running time stamp and a pending override.
void FillPictureOutputInfo(MpegDecoder* self, MpegPicture* picture, s64* pts, s64* dts, s64* flags)
{
    s32 fields;
    s32 roundingTick;
    s32 oddFields;
    s32 roundingCount;
    s32 lastPts;
    s64 value;
    s64 lastFields;

    // With running time stamps, a picture without one gets the last one plus the last
    // picture's display length: its fields times half a frame, an odd half frame of an odd
    // frame duration rounded up every other time. (The products go through the runtime's
    // 64-bit multiply, which retail calls by its address.)
    if (self->f70 != 0) {
        value = picture->pts;
        if (value >= 0) {
            *pts = value;
        } else {
            lastPts = self->lastPts;
            if (lastPts < 0) {
                *pts = value;
            } else {
                lastFields = self->lastFieldUnits;
                fields = (s32)lastFields;
                oddFields = fields & 1;
                value = MultiplySigned64(oddFields, self->frameDuration & 1);
                roundingCount = self->halfTickCount;
                value = MultiplySigned64(value, roundingCount & 1);
                roundingTick = (s32)value;
                *pts = (s64)(lastPts + ((s32)(MultiplySigned64(self->frameDuration, fields) >> 1) + roundingTick));
                if (MultiplySigned64(oddFields, self->frameDuration & 1)) {
                    self->halfTickCount = roundingCount + 1;
                }
            }
        }
    } else {
        *pts = picture->pts;
    }
    // A pending override of the time stamp.
    if (self->overridePhase == 2) {
        if (self->overridePts >= 0) {
            *pts = self->overridePts;
            self->overridePhase = 0;
            self->overridePts = -1;
        }
    }
    *dts = picture->dts;
    *flags = ((s64)picture->progressiveSequence << MPEG_INFO_PROGRESSIVE_SEQUENCE_SHIFT)
        | (picture->pictureType
           | ((s64)picture->progressiveFrame << MPEG_INFO_PROGRESSIVE_FRAME_SHIFT)
           | ((s64)picture->topFieldFirst << MPEG_INFO_TOP_FIELD_FIRST_SHIFT)
           | ((s64)picture->repeatFirstField << MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT)
           | ((s64)picture->pictureStructure << MPEG_INFO_STRUCTURE_SHIFT));
}

// A picture's display length in fields by its output flags' bits 5 to 8 (repeat first field, top
// field first, progressive frame, progressive sequence), which OutputFramePicture reads.
u32 g_displayFieldCounts[16] = { 0x2, 0x0, 0x2, 0x0, 0x2, 0x3, 0x2, 0x3, 0x0, 0x0, 0x0, 0x0, 0x2, 0x4, 0x0, 0x6 };
u32 D_0027B0A8[2] = { 0 };

// Outputs a frame picture: fills its time stamps and flags, keeps its display length and display
// extension for the caller, checks the buffer size and, when the picture is decoded, converts or
// copies it to the output and signals it.
void OutputFramePicture(MpegDecoder* self, MpegPicture* picture, s32 pictureNumber)
{
    FillPictureOutputInfo(self, picture, &self->handle->info[0].pts, &self->handle->info[0].dts, &self->handle->info[0].flags);
    MpegHandle* handle = self->handle;
    u32 displayKind = (u32)(handle->info[0].flags >> MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT) & 0xF;
    self->lastPts = (s32)handle->info[0].pts;
    self->lastFieldUnits = g_displayFieldCounts[displayKind];
    self->outputDisplayWidth = picture->displayWidth;
    self->outputDisplayHeight = picture->displayHeight;
    self->outputCentreHorizontal[0] = picture->centreHorizontal[0];
    self->outputCentreHorizontal[1] = picture->centreHorizontal[1];
    self->outputCentreHorizontal[2] = picture->centreHorizontal[2];
    self->outputCentreVertical[0] = picture->centreVertical[0];
    self->outputCentreVertical[1] = picture->centreVertical[1];
    self->outputCentreVertical[2] = picture->centreVertical[2];
    if (CheckPictureBufferSize(self, picture)) {
        if (picture->decoded == 1) {
            if (self->convertColours) {
                ConvertPictureColours(self, picture);
            } else {
                CopyPictureThroughScratchpad(self, picture);
            }
            SignalPictureReady(self);
        }
    }
}

// Outputs a pair of field pictures (first the top field's, second the bottom field's) as one
// picture of twice the height: fills each field's time stamps and flags in the order they were
// coded (the top field first, with its flag set, when the pair ends with a bottom field), and
// converts or copies the interleaved fields to the output when both are decoded.
void OutputFieldPicturePair(MpegDecoder* self, MpegPicture* first, MpegPicture* second, s32 pictureNumber)
{
    MpegPicture* earlier;
    MpegPicture* later;
    s32 topFirstFlag = 0;
    // Each field lasts one field's time.
    if (self->pictureStructure == MPEG_STRUCTURE_BOTTOM_FIELD) {
        earlier = first;
        later = second;
        topFirstFlag = 1 << MPEG_INFO_TOP_FIELD_FIRST_SHIFT;
    } else {
        earlier = second;
        later = first;
    }
    FillPictureOutputInfo(self, earlier, &self->handle->info[0].pts, &self->handle->info[0].dts, &self->handle->info[0].flags);
    self->lastPts = (s32)self->handle->info[0].pts;
    self->lastFieldUnits = 1;
    FillPictureOutputInfo(self, later, &self->handle->info[1].pts, &self->handle->info[1].dts, &self->handle->info[1].flags);
    self->lastPts = (s32)self->handle->info[1].pts;
    self->lastFieldUnits = 1;
    MpegHandle* handle = self->handle;
    handle->info[0].flags |= topFirstFlag;
    handle->info[1].flags |= topFirstFlag;
    self->outputDisplayWidth = earlier->displayWidth;
    self->outputDisplayHeight = earlier->displayHeight;
    self->outputCentreHorizontal[0] = earlier->centreHorizontal[0];
    self->outputCentreHorizontal[1] = later->centreHorizontal[1];
    self->outputCentreVertical[0] = earlier->centreVertical[0];
    self->outputCentreVertical[1] = later->centreVertical[1];
    // Both fields decoded: output them as one picture of twice the height.
    if (CheckPictureBufferSize(self, first)) {
        if (first->decoded == 1 && second->decoded == 1) {
            first->mbHeight <<= 1;
            if (self->convertColours) {
                ConvertPictureColours(self, first);
            } else {
                CopyPictureThroughScratchpad(self, first);
            }
            first->mbHeight >>= 1;
            SignalPictureReady(self);
        }
    }
}

// The DMA chain StartBlockChainToScratchpad builds, which only it reads.
static u8 g_blockChainTags[0x200];

// A source chain tag: its first doubleword (the quadword count, the id and the address in bits
// 32-63), and a second the chain leaves alone.
struct SourceChainTag {
    u64 word;
    u64 unused;
};

// Builds the DMA chain of the current macroblock's prediction blocks in uncached memory (two
// REF tags a block, the last one REFE) and starts it on channel 9 into the macroblock's work
// area in the scratchpad.
void StartBlockChainToScratchpad(MpegDecoder* self)
{
    SourceChainTag* tag = (SourceChainTag*)(((u32)g_blockChainTags & EE_PHYSICAL_MASK) | EE_UNCACHED);
    s32 blockCount = self->macroblock[self->currentMacroblock].count;
    // Each tag: the block's address, its id and one decoded macroblock's quadwords. (Both
    // addresses are taken before the tags are built, as retail does; one expression per tag
    // compiles differently.)
    for (s32 i = 0; i < blockCount; i++) {
        u64 first = (u64)((uptr)self->macroblock[self->currentMacroblock].src0[i] & EE_PHYSICAL_MASK) << 32;
        u64 second = (u64)((uptr)self->macroblock[self->currentMacroblock].src1[i] & EE_PHYSICAL_MASK) << 32;
        u64 id = (i == blockCount - 1) ? DMA_TAG_REFE : DMA_TAG_REF;
        tag[0].word = first | ((u64)DMA_TAG_REF << DMA_TAG_ID_SHIFT) | (MPEG_MACROBLOCK_DECODED_BYTES / 16);
        tag[1].word = second | (id << DMA_TAG_ID_SHIFT) | (MPEG_MACROBLOCK_DECODED_BYTES / 16);
        tag += 2;
    }
    DisableInterrupts();
    Sync();
    EE_REGISTER(DMA_TO_SPR_SADR) = self->macroblock[self->currentMacroblock].work;
    EE_REGISTER(DMA_TO_SPR_TADR) = (u32)g_blockChainTags;
    EE_REGISTER(DMA_TO_SPR_QWC) = 0;
    EE_REGISTER(DMA_TO_SPR_CHCR) = DMA_CHCR_STR | DMA_CHCR_CHAIN | DMA_CHCR_FROM_MEMORY;
    EnableInterrupts();
}

// With interrupts disabled, starts the IPU's output DMA channel 3 towards an address in the
// scratchpad for a number of bytes.
void StartIpuOutputDma(u32 address, s32 size)
{
    DisableInterrupts();
    EE_REGISTER(DMA_FROM_IPU_MADR) = (address & EE_PHYSICAL_MASK) | DMA_MADR_SPR;
    EE_REGISTER(DMA_FROM_IPU_QWC) = size >> 4;
    EE_REGISTER(DMA_FROM_IPU_CHCR) = DMA_CHCR_STR;
    EnableInterrupts();
}

// Waits while the IPU runs a command.
static inline void WaitIpuIdle()
{
    while (*(volatile s32*)IPU_CTRL < 0) {
    }
}

// With interrupts disabled, starts DMA channel 3 out of the IPU towards an address for a number
// of quadwords. (A block macro: as an inline function GCC 2.95 calls it rather than inlining
// it, and do { } while (0) changes the register allocation.)
#define START_DMA_FROM_IPU(address, qwc) \
    { \
        DisableInterrupts(); \
        EE_REGISTER(DMA_FROM_IPU_MADR) = (address); \
        EE_REGISTER(DMA_FROM_IPU_QWC) = (qwc); \
        EE_REGISTER(DMA_FROM_IPU_CHCR) = DMA_CHCR_STR; \
        EnableInterrupts(); \
    }

// With interrupts disabled, starts DMA channel 4 into the IPU from an address for a number of
// quadwords.
#define START_DMA_TO_IPU(address, qwc) \
    { \
        DisableInterrupts(); \
        EE_REGISTER(DMA_TO_IPU_MADR) = (address); \
        EE_REGISTER(DMA_TO_IPU_QWC) = (qwc); \
        EE_REGISTER(DMA_TO_IPU_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY; \
        EnableInterrupts(); \
    }

// Converts the colours of a picture of up to 0x3FF macroblocks in one CSC command: starts
// the IPU's output DMA to the output buffer, sends the command and tells the callback, then waits
// for both to end.
void ConvertSmallPictureColours(MpegDecoder* self, u32 output, u32 macroblocks)
{
    MpegSignal signal;
    WaitIpuIdle();
    START_DMA_FROM_IPU(output & EE_PHYSICAL_MASK, macroblocks * MPEG_MACROBLOCK_RGBA32_QWC);
    SendIpuCommand(self, macroblocks | IPU_COMMAND_CSC);
    signal.kind = MPEG_MESSAGE_COLOUR_CONVERSION;
    RunMpegCallback(self->handle, &signal);
    while ((EE_REGISTER(DMA_FROM_IPU_CHCR) >> DMA_CHCR_STR_SHIFT) & 1) { }
    WaitIpuIdle();
}

// The DMA handler of the colour conversion's output channel (3): after each chunk, starts the
// next chunk of 0x3FF macroblocks (or the last, with what is left) and its CSC command, or flags
// an error when the channel was still busy.
s32 ContinueColourConversionOutput(s32 channel, void* context)
{
    ColourOutputTransfer* transfer = (ColourOutputTransfer*)context;
    EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_FROM_IPU;
    transfer->done++;
    if (EE_REGISTER(DMA_FROM_IPU_QWC) != 0 || (EE_REGISTER(DMA_FROM_IPU_CHCR) & DMA_CHCR_STR)) {
        transfer->error = 1;
        return 0;
    }
    s32 last = transfer->total - 1;
    if (transfer->done < last) {
        START_DMA_FROM_IPU(transfer->addr, IPU_CSC_CHUNK_MACROBLOCKS * MPEG_MACROBLOCK_RGBA32_QWC);
        EE_REGISTER(IPU_CMD) = IPU_COMMAND_CSC | IPU_CSC_CHUNK_MACROBLOCKS;
        transfer->addr = (transfer->addr + IPU_CSC_CHUNK_MACROBLOCKS * MPEG_MACROBLOCK_RGBA32_BYTES) & EE_PHYSICAL_MASK;
    } else if (transfer->done == last) {
        transfer->size = transfer->size - transfer->done * IPU_CSC_CHUNK_MACROBLOCKS;
        START_DMA_FROM_IPU(transfer->addr, transfer->size * MPEG_MACROBLOCK_RGBA32_QWC);
        EE_REGISTER(IPU_CMD) = transfer->size | IPU_COMMAND_CSC;
    }
    SyncAndEnableInterrupts();
    return 0;
}

// Converts the colours of a larger picture in chunks of 0x3FF macroblocks: installs
// ContinueColourConversionOutput on channel 3, starts the first chunk, tells the callback and
// waits for the chunks, reporting "CSC handler error" on failure.
void ConvertLargePictureColours(MpegDecoder* self, s32 output, s32 macroblocks)
{
    s32 chunk = IPU_CSC_CHUNK_MACROBLOCKS;
    MpegSignal signal;
    ColourOutputTransfer transfer;
    transfer.total = macroblocks / chunk + 1;
    transfer.addr = (output + IPU_CSC_CHUNK_MACROBLOCKS * MPEG_MACROBLOCK_RGBA32_BYTES) & EE_PHYSICAL_MASK;
    transfer.size = macroblocks;
    transfer.error = 0;
    transfer.done = 0;
    WaitIpuIdle();
    s32 handlerId = AddDmaHandlerAlt(DMA_CHANNEL_FROM_IPU, ContinueColourConversionOutput, 0, &transfer);
    EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_FROM_IPU;
    EnableDmaInterrupt(DMA_CHANNEL_FROM_IPU);
    START_DMA_FROM_IPU(output & EE_PHYSICAL_MASK, chunk * MPEG_MACROBLOCK_RGBA32_QWC);
    EE_REGISTER(IPU_CMD) = chunk | IPU_COMMAND_CSC;
    signal.kind = MPEG_MESSAGE_COLOUR_CONVERSION;
    RunMpegCallback(self->handle, &signal);
    while (transfer.done < transfer.total) {
    }
    if (transfer.error != 0) {
        ReportMpegError(self, "CSC handler error\n");
    }
    WaitIpuIdle();
    DisableDmaInterrupt(DMA_CHANNEL_FROM_IPU);
    RemoveDmaHandler(DMA_CHANNEL_FROM_IPU, handlerId);
}

// The DMA handler of the colour conversion's input channel (4): starts the next chunk of up to
// 0xFFFF quadwords into the IPU, and ends the handler with 1 once none is left.
s32 ContinueColourConversionInput(s32 unusedChannel, void* context)
{
    PendingInput* pending = (PendingInput*)context;
    EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_TO_IPU;
    if (pending->size == 0) {
        return 1;
    }
    u32 max = DMA_MAX_QWC;
    if (pending->size > max) {
        START_DMA_TO_IPU(pending->addr, max);
        pending->size = pending->size - max;
        pending->addr = (pending->addr + DMA_MAX_QWC * 16) & EE_PHYSICAL_MASK;
    } else {
        START_DMA_TO_IPU(pending->addr, pending->size);
        pending->size = 0;
    }
    return 0;
}

// Converts a decoded picture's colours to RGBA32 in the output buffer with the IPU: resets it
// after an error and clears its input, then feeds it the picture (in chunks through a DMA handler
// when it is larger than one transfer) while converting, all between the callback's start and
// end of DMA messages.
void ConvertPictureColours(MpegDecoder* self, MpegPicture* picture)
{
    MpegSignal signal;
    PendingInput input;
    s32 macroblocks = picture->mbWidth * picture->mbHeight;
    signal.kind = MPEG_MESSAGE_DMA_START;
    RunMpegCallback(self->handle, &signal);
    if ((EE_REGISTER(IPU_CTRL) & IPU_CTRL_ECD) != 0) {
        EE_REGISTER(IPU_CTRL) = IPU_CTRL_RST;
    }
    s32 small = macroblocks <= IPU_CSC_CHUNK_MACROBLOCKS;
    WaitIpuIdle();
    SendIpuCommand(self, IPU_COMMAND_BCLR);
    u32 address = picture->address;
    WaitIpuIdle();
    u32 chunk = DMA_MAX_QWC;
    input.size = macroblocks * MPEG_MACROBLOCK_RAW8_QWC;
    input.addr = address & EE_PHYSICAL_MASK;
    if (input.size > chunk) {
        s32 handlerId = AddDmaHandlerAlt(DMA_CHANNEL_TO_IPU, ContinueColourConversionInput, 0, &input);
        EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_TO_IPU;
        EnableDmaInterrupt(DMA_CHANNEL_TO_IPU);
        START_DMA_TO_IPU(input.addr, chunk);
        input.addr = (input.addr + DMA_MAX_QWC * 16) & EE_PHYSICAL_MASK;
        input.size = input.size - chunk;
        if (small) {
            ConvertSmallPictureColours(self, self->outputBuffer, macroblocks);
        } else {
            ConvertLargePictureColours(self, self->outputBuffer, macroblocks);
        }
        DisableDmaInterrupt(DMA_CHANNEL_TO_IPU);
        RemoveDmaHandler(DMA_CHANNEL_TO_IPU, handlerId);
    } else {
        START_DMA_TO_IPU(picture->address & EE_PHYSICAL_MASK, input.size);
        input.size = 0;
        if (small) {
            ConvertSmallPictureColours(self, self->outputBuffer, macroblocks);
        } else {
            ConvertLargePictureColours(self, self->outputBuffer, macroblocks);
        }
    }
    signal.kind = MPEG_MESSAGE_DMA_END;
    RunMpegCallback(self->handle, &signal);
}
