// SPDX-License-Identifier: CC0-1.0
// The MPEG library's decoder: the slices and macroblocks, the IPU's commands and bit stream, the picture
// header and its extensions, the picture buffers and their output, and the color conversion.
#include "common.h"
#include "ee_registers.h"
#include "mpeg_decoder.h"
#include "system.h"
#include "functions/mpeg_decoder.h"
#include "functions/mpeg_macroblock.h"
#include "functions/system_calls.h"
#include "functions/text_format.h"
#include "functions/mpeg_ipu_decode.h"
#include "functions/multiply.h"
#include "kernel_calls.h"
#include "functions/iop_reset.h"

// The start codes.
enum MpegStartCode {
    MPEG_START_CODE_PREFIX = 0x000001,  // the 24 bits every start code begins with
    MPEG_START_PICTURE = 0x100,
    MPEG_START_SLICE_FIRST = 0x101,     // a slice's code gives its row, from 1
    MPEG_START_SLICE_LAST = 0x1AF,
    MPEG_START_USER_DATA = 0x1B2,
    MPEG_START_SEQUENCE = 0x1B3,
    MPEG_START_EXTENSION = 0x1B5,
    MPEG_START_SEQUENCE_END = 0x1B7,
    MPEG_START_GROUP = 0x1B8,
};

// The special values of the macroblock address increment, and MPEG-2's stuffing code, which the IPU's
// table does not hold.
#define MPEG_ADDRESS_UNKNOWN 0
#define MPEG_ADDRESS_STUFFING 0x22
#define MPEG_ADDRESS_ESCAPE 0x23        // MPEG_ADDRESS_ESCAPE_STEP more
#define MPEG_ADDRESS_ESCAPE_STEP 33
#define MPEG2_ADDRESS_STUFFING_BITS 11
#define MPEG2_ADDRESS_STUFFING 0xF

// How often a busy IPU is polled before the stall callback runs.
#define MPEG_STALL_POLLS 5000

// A picture's temporal reference: its bits in the picture header, and the count it wraps at.
#define MPEG_TEMPORAL_REFERENCE_BITS 10
#define MPEG_TEMPORAL_REFERENCE_RANGE 1024

// A macroblock's sizes: as the IPU decodes it (16-bit samples), in a picture buffer, and as the IPU
// converts it (RGBA32 pixels).
#define MPEG_MACROBLOCK_DECODED_BYTES 768
#define MPEG_MACROBLOCK_QWC (MPEG_MACROBLOCK_BYTES / 16)
#define MPEG_MACROBLOCK_RGBA32_BYTES 1024
#define MPEG_MACROBLOCK_RGBA32_QWC (MPEG_MACROBLOCK_RGBA32_BYTES / 16)

// The most macroblocks one color conversion command takes, and the most quadwords one DMA transfer
// moves.
#define IPU_CSC_CHUNK_MACROBLOCKS 0x3FF
#define DMA_MAX_QWC 0xFFFF

// A color conversion's output, in chunks of IPU_CSC_CHUNK_MACROBLOCKS (ConvertLargePictureColors).
struct ColorOutputTransfer {
    volatile s32 done;      // the chunks done
    s32 error;              // set when the output channel was still busy after a chunk
    s32 size;               // the picture's macroblocks, then those of the last chunk
    s32 addr;               // the next chunk's address
    s32 total;              // the chunks in all
};

// What is left to send of a color conversion's input.
struct PendingInput {
    u32 size;               // in quadwords
    u32 addr;
};

// Sets a field of the IPU's control register, of the bits in mask from shift on.
#define SET_IPU_CTRL_FIELD(shift, mask, value) \
    EE_REGISTER(IPU_CTRL) = (EE_REGISTER(IPU_CTRL) & ~((u32)(mask) << (shift))) | ((value) << (shift))

// Has the IPU read MPEG-1 (value 1) or MPEG-2 streams.
void SetIpuMpeg1Mode(u32 value)
{
    SET_IPU_CTRL_FIELD(IPU_CTRL_MP1_SHIFT, 1, value);
}

// Takes the IPU's next 32 bits as the decoder's window. Only those left in the current word are there
// while IPU_TOP says it is busy.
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

// Waits for the IPU to decode a macroblock's blocks, giving it more of the stream when it runs dry.
// Returns 0 on an error, after resetting the IPU.
s32 WaitIpuDecodeDone(MpegDecoder* self)
{
    MpegSignal stall;
    MpegSignal signal;
    s32 result = 1;
    WaitIpuCommandDone(self);
    while (EE_REGISTER(DMA_FROM_IPU_QWC) != 0 && (EE_REGISTER(IPU_CTRL) & IPU_CTRL_ECD) == 0) {
        if (EE_REGISTER(DMA_TO_IPU_QWC) == 0 && (EE_REGISTER(DMA_TO_IPU_CHCR) & DMA_CHCR_STR) == 0) {
            stall.kind = MPEG_MESSAGE_STALL;
            RunMpegCallback(self->handle, &stall);
        }
    }
    RefreshIpuWindow(self);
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
        EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
        EnableInterrupts();
        EE_REGISTER(DMA_FROM_IPU_QWC) = 0;
    }
    return result;
}

// Reads a dual prime vector's difference (dmvector) for one component.
s32 DecodeIpuDmvector(MpegDecoder* self)
{
    return DecodeIpuVariableLength(self, IPU_VDEC_DMVECTOR);
}

// Half of a scaled vector component, rounded away from zero for a positive one.
#define DUAL_PRIME_SCALED(component, scaled) (((component) > 0 ? (scaled) + 1 : (scaled)) >> 1)
#define DUAL_PRIME_HALF(component) DUAL_PRIME_SCALED(component, component)

// Works out a dual prime macroblock's vectors toward the fields of opposite parity from its vector and
// the difference read with it: in a frame picture one for each field, half and one and a half times
// the vector by which field comes first; in a field picture one, half the vector. Each is then moved
// a line up from the bottom field or down from the top one.
void ComputeDualPrimeVectors(MpegDecoder* self, s32* derived, s32* difference, s32 vectorX, s32 vectorY)
{
    if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
        if (self->topFieldFirst != 0) {
            derived[0] = DUAL_PRIME_HALF(vectorX) + difference[0];
            derived[1] = DUAL_PRIME_HALF(vectorY) + difference[1] - 1;
            s32 tripleX = vectorX * 3;
            derived[2] = DUAL_PRIME_SCALED(vectorX, tripleX) + difference[0];
            s32 tripleY = vectorY * 3;
            derived[3] = DUAL_PRIME_SCALED(vectorY, tripleY) + difference[1] + 1;
        } else {
            s32 tripleX = vectorX * 3;
            derived[0] = DUAL_PRIME_SCALED(vectorX, tripleX) + difference[0];
            s32 tripleY = vectorY * 3;
            derived[1] = DUAL_PRIME_SCALED(vectorY, tripleY) + difference[1] - 1;
            derived[2] = DUAL_PRIME_HALF(vectorX) + difference[0];
            derived[3] = DUAL_PRIME_HALF(vectorY) + difference[1] + 1;
        }
        return;
    }
    derived[0] = DUAL_PRIME_HALF(vectorX) + difference[0];
    s32 derivedY = DUAL_PRIME_HALF(vectorY) + difference[1];
    derived[1] = derivedY;
    if (self->pictureStructure == MPEG_STRUCTURE_TOP_FIELD) {
        derived[1] = derivedY - 1;
    } else {
        derived[1] = derivedY + 1;
    }
}

// Reads how far the next coded macroblock is from the last.
s32 ReadMacroblockAddressIncrement(MpegDecoder* self)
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
        case MPEG_ADDRESS_UNKNOWN: {
            s32 peeked = PeekIpuBits(self, MPEG2_ADDRESS_STUFFING_BITS);
            if (self->mpeg2 != 0 && peeked == MPEG2_ADDRESS_STUFFING) {
                SkipIpuBits(self, MPEG2_ADDRESS_STUFFING_BITS);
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

// How decoding a slice ended.
enum SliceStatus {
    SLICE_STATUS_DONE = 0,              // the picture's macroblocks are done
    SLICE_STATUS_ERROR = 1,             // a slice's error: go on with the next slice
    SLICE_STATUS_ABORT = 2,             // the picture cannot be decoded
    SLICE_STATUS_SLICE_END = 3,         // the slice ended: go on with the next one
};

// Decodes all the macroblocks of a picture; whether it could.
s32 DecodeAllMacroblocks(MpegDecoder* self)
{
    s32 status;
    self->currentMacroblock = 0;
    self->pictureStartFlag = 0;
    s32 count = self->mbWidth * self->mbHeight;
    if (self->pictureStructure != MPEG_STRUCTURE_FRAME) {
        count >>= 1;
    }
    do {
        status = DecodeSliceMacroblocks(self, count);
    } while (status == SLICE_STATUS_ERROR || status == SLICE_STATUS_SLICE_END);
    // Finish the last macroblock.
    WaitIpuCommandDone(self);
    if (WaitIpuDecodeDone(self) == 0) {
        status = SLICE_STATUS_ABORT;
    }
    while ((EE_REGISTER(DMA_TO_SPR_CHCR) >> DMA_CHCR_STR_SHIFT) & 1) {
    }
    if (status == SLICE_STATUS_DONE) {
        FinishMacroblock(self, self->currentMacroblock == 0);
    }
    if (status == SLICE_STATUS_ERROR || status == SLICE_STATUS_ABORT) {
        ReportMpegError(self, "= Skip to the next picture =");
    }
    return status == SLICE_STATUS_DONE;
}

// The four motion vectors of a macroblock: vectors[direction] is a direction's first vector and
// vectors[direction + MOTION_SECOND] its second one.
enum MotionDirection {
    MOTION_FORWARD = 0,
    MOTION_BACKWARD = 1,
};
#define MOTION_SECOND 2

// Resets a direction's two motion vectors, from which the next ones are predicted.
static inline void ResetMotionPredictors(MpegMotionVector* vectors, s32 direction)
{
    vectors[direction + MOTION_SECOND].y = 0;
    vectors[direction + MOTION_SECOND].x = 0;
    vectors[direction].y = 0;
    vectors[direction].x = 0;
}

// Reads the start of the next slice and gives the index of its first macroblock.
s32 ReadSliceStart(MpegDecoder* self, s32, s32* index, s32* pending, MpegMotionVector* vectors)
{
    self->errored = 0;
    FindNextStartCode(self);
    u32 startCode = (u32)PeekIpuBits(self, 32);
    if (startCode - MPEG_START_SLICE_FIRST >= MPEG_START_SLICE_LAST - MPEG_START_SLICE_FIRST + 1) {
        ReportMpegErrorFormat(self, "slice_start_code(0x%08x) out of range", startCode);
        return SLICE_STATUS_ABORT;
    }
    SkipIpuBits(self, 32);
    s32 verticalExtension = ReadSliceQuantizer(self);
    s32 increment = ReadMacroblockAddressIncrement(self);
    *pending = increment;
    if (self->errored != 0) {
        ReportMpegError(self, "_sliceA0(): error happens");
        return SLICE_STATUS_ERROR;
    }
    *index = ((verticalExtension << 7) + (startCode & 0xFF) - 1) * self->mbWidth + increment - 1;
    *pending = 1;
    self->dcReset = 1;
    ResetMotionPredictors(vectors, MOTION_FORWARD);
    ResetMotionPredictors(vectors, MOTION_BACKWARD);
    return SLICE_STATUS_DONE;
}

// Decodes the macroblocks of a slice, up to the picture's count; returns a SliceStatus.
s32 DecodeSliceMacroblocks(MpegDecoder* self, s32 count)
{
    MpegMotionVector vectors[4];
    s32 select[4];
    s32 dualPrime[4];
    s32 index, pending, type, motionType, dctType;
    index = 0;
    pending = 0;
    s32 status = ReadSliceStart(self, count, &index, &pending, vectors);
    if (status != SLICE_STATUS_DONE) {
        return status;
    }
    self->errored = 0;
    for (;;) {
        // pending counts the macroblocks of the last address increment: skipped ones, then a coded one.
        // 23 zero bits end the slice.
        if (index >= count) {
            return SLICE_STATUS_DONE;
        }
        self->macroblock[self->currentMacroblock].skipped = 0;
        if (WaitIpuDecodeDone(self) == 0) {
            return SLICE_STATUS_ABORT;
        }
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
        if (index >= count) {
            ReportMpegError(self, "Too many macroblocks in picture");
            return SLICE_STATUS_ABORT;
        }
        if (pending == 1) {
            if (DecodeMacroblock(self, &type, &motionType, &dctType, vectors, select, dualPrime) == 0) {
                self->errored = 0;
                return SLICE_STATUS_ERROR;
            }
        } else if (SetUpSkippedMacroblock(self, vectors, &motionType, select, &type) == 0) {
            self->errored = 0;
            return SLICE_STATUS_ABORT;
        }
        // Finish the other macroblock while this one's prediction and blocks are on their way.
        if (PrepareMacroblockPrediction(self, index, pending, type, motionType, vectors, select, dualPrime) == 0) {
            self->errored = 0;
            return SLICE_STATUS_ABORT;
        }
        if (index != 0) {
            FinishMacroblock(self, self->currentMacroblock ^ 1);
        }
        index++;
        self->currentMacroblock ^= 1;
        pending--;
    }
}

// Sets up a skipped macroblock, which is predicted alone: with the last vectors, or in a P picture from
// the same place in the reference.
s32 SetUpSkippedMacroblock(MpegDecoder* self, MpegMotionVector* vectors, s32* motionType, s32* select, s32* type)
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

// Reads a macroblock's type, quantizer and motion vectors and has the IPU decode its blocks.
s32 DecodeMacroblock(MpegDecoder* self, s32* type, s32* motionType, s32* dctType, MpegMotionVector* vectors,
                     s32* select, s32* dualPrime)
{
    s32 vectorCount, frameMotion, fieldInFrame, isDualPrime;

    // The type, whose codes depend on the picture's type.
    SET_IPU_CTRL_FIELD(IPU_CTRL_PCT_SHIFT, 7, self->pictureType);
    s32 typeCode = DecodeIpuVariableLength(self, IPU_VDEC_MACROBLOCK_TYPE);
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
    // Field or frame DCT, and a new quantizer scale.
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
        self->quantizerScale = ReadIpuBits(self, 5);
    }
    // The forward vectors (or an intra macroblock's concealment vectors), then the backward ones.
    if ((*type & MPEG_MB_FORWARD) || ((*type & MPEG_MB_INTRA) && self->concealmentMotionVectors)) {
        if (self->mpeg2) {
            ReadFieldMotionVector(self, vectors, dualPrime, select, MOTION_FORWARD, vectorCount, frameMotion,
                                  self->fCode[0] - 1, self->fCode[1] - 1, isDualPrime, fieldInFrame);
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
            ReadFieldMotionVector(self, vectors, dualPrime, select, MOTION_BACKWARD, vectorCount, frameMotion,
                                  self->fCode[2] - 1, self->fCode[3] - 1, 0, fieldInFrame);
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
    // The coded blocks.
    if (*type & MPEG_MB_CODED) {
        StartIpuOutputDma(self->macroblock[self->currentMacroblock].output, MPEG_MACROBLOCK_DECODED_BYTES);
        WaitIpuCommandDone(self);
        s32 intraAndScale = ((*type & MPEG_MB_INTRA) << IPU_BDEC_INTRA_SHIFT)
            | (self->quantizerScale << IPU_BDEC_QUANTIZER_SHIFT);
        s32 commandBits = (self->dcReset << IPU_BDEC_DC_RESET_SHIFT) | IPU_COMMAND_BDEC;
        s32 dctField = *dctType << IPU_BDEC_FIELD_DCT_SHIFT;
        SendIpuCommand(self, intraAndScale | commandBits | dctField);
    } else {
        self->macroblock[self->currentMacroblock].skipped = 1;
    }
    // Reset the DC predictors after a non-intra macroblock, the vectors after an intra one without
    // concealment vectors, and the forward ones after a P picture's macroblock without any, which is
    // predicted from the same place in the reference.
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
    if (self->pictureType == MPEG_PICTURE_P && (*type & (MPEG_MB_INTRA | MPEG_MB_FORWARD)) == 0) {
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

// Adds the difference a motion code and its residual give to a motion vector component, wrapping it into
// the range of the vector's size (rsize, f_code - 1). A full-pel vector counts in whole pixels.
void ApplyMotionVectorDelta(s32* component, s32 rsize, s32 code, s32 residual, s32 fullPel)
{
    s32 range = 16 << rsize;
    s32 value = *component;
    if (fullPel) {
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
    *component = fullPel ? value << 1 : value;
}

// Reads a direction's motion vectors in an MPEG-2 stream: one, which is also taken for the second, or
// two, with the field each is predicted from.
void ReadFieldMotionVector(MpegDecoder* self, MpegMotionVector* vectors, s32* dualPrime, s32* select,
                           s32 direction, s32 vectorCount, s32 frameMotion, s32 rsizeX, s32 rsizeY,
                           s32 isDualPrime, s32 fieldInFrame)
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
        ReadMotionVector(self, &vectors[direction + MOTION_SECOND], dualPrime, rsizeX, rsizeY, isDualPrime,
                         fieldInFrame, 0);
    }
}

// Reads a motion vector, coded as the difference from the last one, and a dual prime vector's own
// difference. A field vector of a frame picture (fieldInFrame) counts field lines, half the frame's.
void ReadMotionVector(MpegDecoder* self, MpegMotionVector* vector, s32* dualPrime, s32 rsizeX, s32 rsizeY,
                      s32 isDualPrime, s32 fieldInFrame, s32 fullPel)
{
    s32 residual;

    s32 code = DecodeIpuVariableLength(self, IPU_VDEC_MOTION_CODE);
    if (rsizeX != 0 && code != 0) {
        residual = ReadIpuBits(self, rsizeX);
    } else {
        residual = 0;
    }
    ApplyMotionVectorDelta(&vector->x, rsizeX, code, residual, fullPel);
    if (isDualPrime != 0) {
        dualPrime[0] = DecodeIpuDmvector(self);
    }
    code = DecodeIpuVariableLength(self, IPU_VDEC_MOTION_CODE);
    if (rsizeY != 0 && code != 0) {
        residual = ReadIpuBits(self, rsizeY);
    } else {
        residual = 0;
    }
    if (fieldInFrame != 0) {
        vector->y >>= 1;
    }
    ApplyMotionVectorDelta(&vector->y, rsizeY, code, residual, fullPel);
    if (fieldInFrame != 0) {
        vector->y <<= 1;
    }
    if (isDualPrime != 0) {
        dualPrime[1] = DecodeIpuDmvector(self);
    }
}

// Whether each IPU command leaves the decoder's bit window stale. After BDEC, VDEC and FDEC the decoder
// refreshes it.
u32 g_ipuCommandWindowInvalid[] = {
    1,  // BCLR
    1,  // IDEC
    0,  // BDEC
    0,  // VDEC
    0,  // FDEC
    1,  // SETIQ
    1,  // SETVQ
    1,  // CSC
    1,  // PACK
    1,  // SETTH
};

// Sends the IPU a command.
void SendIpuCommand(MpegDecoder* self, u32 command)
{
    EE_REGISTER(IPU_CMD) = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[command >> IPU_COMMAND_SHIFT];
}

// Whether the IPU runs a command without having hit an error.
#define IPU_BUSY_WITHOUT_ERROR() ((EE_REGISTER(IPU_CTRL) & (IPU_CTRL_BUSY | IPU_CTRL_ECD)) == IPU_CTRL_BUSY)

// Waits while the IPU runs a command, running the stall callback now and then.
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

// Waits while the IPU runs a command.
void WaitIpuCommandDone(MpegDecoder* self)
{
    WaitWhileIpuBusy(self);
}

// Waits for the result of the IPU's command, running the stall callback now and then, and returns it.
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

// Reads a variable-length code of a table (IpuVdecTable). An invalid one gives 0 and sets errored.
s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table)
{
    s32 readPolls = 0;

    WaitWhileIpuBusy(self);
    s32 command = (table << IPU_VDEC_TABLE_SHIFT) | IPU_COMMAND_VDEC;
    EE_REGISTER(IPU_CMD) = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[command >> IPU_COMMAND_SHIFT];
    s64 result = *(volatile s64*)IPU_CMD;
    while (result < 0) {
        if (readPolls++ > MPEG_STALL_POLLS) {
            RunMpegStallCallback(self->handle);
            readPolls = 0;
        }
        result = *(volatile s64*)IPU_CMD;
    }
    // Refresh the window as RefreshIpuWindow does.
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

// Sends a fixed-length read, which consumes the count of bits in it, and takes the next 32 bits as the
// decoder's window.
static inline void SendIpuBitRead(MpegDecoder* self, u32 command)
{
    EE_REGISTER(IPU_CMD) = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[command >> IPU_COMMAND_SHIFT];
    self->window = WaitIpuCommandResult(self);
}

// Returns the next bits of the stream without consuming them.
s32 PeekIpuBits(MpegDecoder* self, s32 count)
{
    if (self->windowInvalid != 0 || self->windowBits < count) {
        WaitWhileIpuBusy(self);
        SendIpuBitRead(self, IPU_COMMAND_FDEC);
        self->windowBits = 32;
    }
    return (u32)self->window >> (32 - count);
}

// Consumes the next bits of the stream.
void SkipIpuBits(MpegDecoder* self, u32 count)
{
    WaitWhileIpuBusy(self);
    SendIpuBitRead(self, count | IPU_COMMAND_FDEC);
    self->windowBits = 32;
}

// Returns the next bits of the stream and consumes them.
u32 ReadIpuBits(MpegDecoder* self, s32 count)
{
    WaitWhileIpuBusy(self);
    if (self->windowInvalid != 0 || self->windowBits < count) {
        SendIpuBitRead(self, IPU_COMMAND_FDEC);
    }
    u32 bits = (u32)self->window >> (32 - count);
    self->windowBits = 32;
    SendIpuBitRead(self, count | IPU_COMMAND_FDEC);
    return bits;
}

// Skips to the next start code.
void FindNextStartCode(MpegDecoder* self)
{
    WaitIpuCommandDone(self);
    s32 bitsToByte = -(EE_REGISTER(IPU_BP) & 7) & 7;
    if (bitsToByte != 0) {
        SkipIpuBits(self, bitsToByte);
    }
    while (PeekIpuBits(self, 24) != MPEG_START_CODE_PREFIX) {
        SkipIpuBits(self, 8);
    }
}

// Reads a slice's quantizer scale and skips its extra information. Returns the extension of its row
// number, which only pictures taller than the library decodes have.
s32 ReadSliceQuantizer(MpegDecoder* self)
{
    self->quantizerScale = ReadIpuBits(self, 5);
    if (ReadIpuBits(self, 1) != 0) {
        ReadIpuBits(self, 1);
        SkipIpuBits(self, 7);
        SkipExtraInformation(self);
    }
    return 0;
}

// Reads headers up to and with the next picture's; returns the picture's type, or 0 at the end of the
// sequence.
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

// Reads a picture header and its extensions.
void ReadPictureHeader(MpegDecoder* self)
{
    s32 temporalReference = ReadIpuBits(self, MPEG_TEMPORAL_REFERENCE_BITS);
    self->pictureType = ReadIpuBits(self, 3);
    ReadIpuBits(self, 16);  // the VBV delay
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

// The handlers of the extensions, by their id.
extern const ExtensionHandlerFn g_mpegExtensionHandlers[] = {
    RejectUnknownExtension,
    ReadSequenceExtension,
    ReadSequenceDisplayExtension,
    ReadQuantizerMatrixExtension,
    ReadCopyrightExtension,
    RejectSequenceScalableExtension,
    RejectUnknownExtension,
    ReadPictureDisplayExtension,
    ReadPictureCodingExtension,
    RejectSpatialScalableExtension,
    RejectTemporalScalableExtension,
    NULL,
};
#define MPEG_EXTENSION_ID_LAST 10

// Reads the extensions after a header and skips the user data.
void ReadExtensionsAndUserData(MpegDecoder* self)
{
    s32 userDataCode = MPEG_START_USER_DATA;
    struct ExtensionHandlerSet {
        ExtensionHandlerFn fn[MPEG_EXTENSION_ID_LAST + 1];
    };
    ExtensionHandlerSet handlers = *(const ExtensionHandlerSet*)g_mpegExtensionHandlers;
    s32 extensionCode = MPEG_START_EXTENSION;
    s32 startCode;

    FindNextStartCode(self);
    u32 lastId = MPEG_EXTENSION_ID_LAST;
    while ((startCode = PeekIpuBits(self, 32)) == extensionCode || startCode == userDataCode) {
        if (startCode == extensionCode) {
            SkipIpuBits(self, 32);
            u32 id = ReadIpuBits(self, 4);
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

// Reads the picture coding extension: the sizes of the motion vectors, the picture's structure and how
// its blocks are coded, which the IPU is told.
void ReadPictureCodingExtension(MpegDecoder* self)
{
    self->fCode[0] = ReadIpuBits(self, 4);
    self->fCode[1] = ReadIpuBits(self, 4);
    self->fCode[2] = ReadIpuBits(self, 4);
    self->fCode[3] = ReadIpuBits(self, 4);
    SET_IPU_CTRL_FIELD(IPU_CTRL_IDP_SHIFT, 3, ReadIpuBits(self, 2));
    s32 structure = ReadIpuBits(self, 2);
    self->pictureStructure = structure;
    if (self->firstStructure == 0) {
        self->firstStructure = structure;
    }
    self->topFieldFirst = ReadIpuBits(self, 1);
    self->framePredFrameDct = ReadIpuBits(self, 1);
    self->concealmentMotionVectors = ReadIpuBits(self, 1);
    SET_IPU_CTRL_FIELD(IPU_CTRL_QST_SHIFT, 1, ReadIpuBits(self, 1));
    SET_IPU_CTRL_FIELD(IPU_CTRL_AS_SHIFT, 1, ReadIpuBits(self, 1));
    SET_IPU_CTRL_FIELD(IPU_CTRL_IVF_SHIFT, 1, ReadIpuBits(self, 1));
    self->repeatFirstField = ReadIpuBits(self, 1);
    ReadIpuBits(self, 1);   // the chroma 4:2:0 type
    self->progressiveFrame = ReadIpuBits(self, 1);
    if (ReadIpuBits(self, 1) == 0) {
        return;
    }
    // The composite display fields.
    ReadIpuBits(self, 1);   // the V axis
    ReadIpuBits(self, 3);   // the field sequence
    ReadIpuBits(self, 1);   // the sub-carrier
    ReadIpuBits(self, 7);   // the burst amplitude
    ReadIpuBits(self, 8);   // the sub-carrier phase
}

// Skips the extra information a header may carry, a byte after each set bit.
void SkipExtraInformation(MpegDecoder* self)
{
    while (ReadIpuBits(self, 1)) {
        SkipIpuBits(self, 8);
    }
}

// Works out where a picture comes in display order from its temporal reference, which counts from the
// start of its group of pictures, and returns the highest place so far.
s32 UpdatePictureOrder(MpegDecoder* self, s32 temporalReference)
{
    s32 referenceOfFirst = 0;
    s32 wrapped = 0;
    if (self->pictureType != MPEG_PICTURE_B && temporalReference != 0) {
        // Never true: the reference is a field of 10 bits.
        if (temporalReference < 0) {
            wrapped = self->gopStart == 0;
        }
        self->gopStart = 0;
        referenceOfFirst = temporalReference;
    }
    s32 order = self->orderBase + temporalReference;
    self->pictureOrder = order;
    if (wrapped && referenceOfFirst >= temporalReference) {
        self->pictureOrder = order + MPEG_TEMPORAL_REFERENCE_RANGE;
    }
    s32 highest = self->maxOrder;
    if (highest < self->pictureOrder) {
        highest = self->pictureOrder;
    }
    self->maxOrder = highest;
    return highest;
}

// Reads a group of pictures header. The order of its pictures counts on from the highest so far.
void ReadGroupOfPicturesHeader(MpegDecoder* self)
{
    self->olderReferenceLost = 0;
    self->orderBase = self->maxOrder + 1;
    self->gopStart = 1;
    ReadIpuBits(self, 1);   // the time code: drop frame, hours, minutes, a marker, seconds, pictures
    ReadIpuBits(self, 5);
    ReadIpuBits(self, 6);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 6);
    ReadIpuBits(self, 6);
    self->closedGop = ReadIpuBits(self, 1);
    self->brokenLink = ReadIpuBits(self, 1);
    ReadExtensionsAndUserData(self);
}

// Reads the quantizer matrix extension: the IPU loads new matrices from the stream. Matrices for the
// chroma are not supported.
void ReadQuantizerMatrixExtension(MpegDecoder* self)
{
    s32 load = ReadIpuBits(self, 1);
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

// Reads the picture display extension: the offset of the display's center for each time the picture is
// shown.
void ReadPictureDisplayExtension(MpegDecoder* self)
{
    s32 offsetCount;
    if (self->progressiveSequence != 0) {
        if (self->repeatFirstField != 0) {
            offsetCount = (self->topFieldFirst != 0) ? 3 : 2;
        } else {
            offsetCount = 1;
        }
    } else if (self->pictureStructure != MPEG_STRUCTURE_FRAME) {
        offsetCount = 1;
    } else {
        offsetCount = (self->repeatFirstField != 0) ? 3 : 2;
    }
    for (s32 i = 0; i < offsetCount; i++) {
        self->centerHorizontal[i] = ReadIpuBits(self, 16);
        ReadIpuBits(self, 1);
        self->centerVertical[i] = ReadIpuBits(self, 16);
        ReadIpuBits(self, 1);
    }
}

// Skips the copyright extension.
void ReadCopyrightExtension(MpegDecoder* self)
{
    ReadIpuBits(self, 1);   // the copyright flag
    ReadIpuBits(self, 8);   // the identifier
    ReadIpuBits(self, 1);   // original or copy
    ReadIpuBits(self, 7);   // reserved
    ReadIpuBits(self, 1);   // the number, in three parts with a marker before each
    ReadIpuBits(self, 20);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 22);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 22);
}

// Decodes the current picture's macroblocks; whether it could.
s32 DecodePictureData(MpegDecoder* self)
{
    MpegPicture* picture;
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
    s32 decoded = DecodeAllMacroblocks(self);
    if (decoded != 0) {
        picture->decoded = 1;
    }
    return decoded;
}

// Outputs the picture that is next in display order: a B picture itself, or the older reference.
void OutputPictureIfDecoded(MpegDecoder* self, s32 pictureNumber, s32 pending)
{
    if (pending != 0) {
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            MpegPicture* first;
            if (self->pictureType == MPEG_PICTURE_B) {
                first = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_SPARE];
            } else {
                first = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE];
            }
            OutputFramePicture(self, first, pictureNumber - 1);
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
            OutputFieldPicturePair(self, first, second, pictureNumber - 1);
        }
    }
    if (self->overridePhase == MPEG_OVERRIDE_ARMED) {
        self->overridePhase = MPEG_OVERRIDE_DUE;
    }
}

// Points a slot of each set at the picture of another slot.
#define MPEG_SET_SLOT_IN_EACH_SET(self, slot, from) \
    ((self)->pictures[MPEG_SLOT_FRAME + (slot)] = (self)->pictures[MPEG_SLOT_FRAME + (from)], \
     (self)->pictures[MPEG_SLOT_TOP_FIELD + (slot)] = (self)->pictures[MPEG_SLOT_TOP_FIELD + (from)], \
     (self)->pictures[MPEG_SLOT_BOTTOM_FIELD + (slot)] = (self)->pictures[MPEG_SLOT_BOTTOM_FIELD + (from)])

// Swaps a set's reference pictures.
#define SWAP_REFERENCES(self, swap, set) \
    (swap = (self)->pictures[(set) + MPEG_SLOT_OLDER_REFERENCE], \
     (self)->pictures[(set) + MPEG_SLOT_OLDER_REFERENCE] = (self)->pictures[(set) + MPEG_SLOT_NEWER_REFERENCE], \
     (self)->pictures[(set) + MPEG_SLOT_NEWER_REFERENCE] = swap)

// Chooses the buffer the current picture is decoded into and describes the picture there; whether the
// pictures it is predicted from have been decoded.
s32 SelectPictureBuffer(MpegDecoder* self, s32 secondField)
{
    MpegPicture* current = NULL;
    s32 ok = 0;
    s32 referencesForGroup = self->pictureStructure == MPEG_STRUCTURE_FRAME ? 2 : 4;

    // A B picture goes into the spare buffer and needs both references. In an open group after a broken
    // link it cannot use the older one until the group has two references of its own.
    if (self->pictureType == MPEG_PICTURE_B) {
        MPEG_SET_SLOT_IN_EACH_SET(self, MPEG_SLOT_CURRENT, MPEG_SLOT_SPARE);
        if (self->pictureCount[0] + self->pictureCount[1] >= referencesForGroup) {
            self->olderReferenceLost = 0;
            self->brokenLink = 0;
            self->closedGop = 0;
        }
        if ((self->olderReferenceLost || self->brokenLink) && !self->closedGop) {
            self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
            self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
            self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded = 0;
        }
        self->olderReferenceLost = 0;
        self->brokenLink = 0;
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            if ((self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1 || self->closedGop)
                && self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE]->decoded == 1) {
                ok = 1;
            }
        } else {
            if (((self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1
                  && self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1) || self->closedGop)
                && self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded == 1
                && self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]->decoded == 1) {
                ok = 1;
            }
        }
    } else {
        // An I or P picture takes the older reference's place and becomes the newer one; a second field
        // joins its first. A P picture needs the older reference, or for a second field the first.
        if (secondField == 0) {
            MpegPicture* swap;
            SWAP_REFERENCES(self, swap, MPEG_SLOT_FRAME);
            SWAP_REFERENCES(self, swap, MPEG_SLOT_TOP_FIELD);
            SWAP_REFERENCES(self, swap, MPEG_SLOT_BOTTOM_FIELD);
        }
        MPEG_SET_SLOT_IN_EACH_SET(self, MPEG_SLOT_CURRENT, MPEG_SLOT_NEWER_REFERENCE);
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            if (self->pictureType != MPEG_PICTURE_P
                || self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1) {
                ok = 1;
            }
        } else {
            MpegPicture* firstField = self->pictureStructure == MPEG_STRUCTURE_TOP_FIELD
                ? self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE]
                : self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE];
            if (self->pictureType != MPEG_PICTURE_P) {
                ok = 1;
            } else if ((secondField && firstField->decoded == 1)
                     || (self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1
                         && self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE]->decoded == 1)) {
                ok = 1;
            }
        }
    }

    switch (self->pictureStructure) {
    case MPEG_STRUCTURE_BOTTOM_FIELD:
        current = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_CURRENT];
        break;
    case MPEG_STRUCTURE_TOP_FIELD:
        current = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_CURRENT];
        break;
    case MPEG_STRUCTURE_FRAME:
        current = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_CURRENT];
        break;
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
    current->centerHorizontal[0] = self->centerHorizontal[0];
    current->centerHorizontal[1] = self->centerHorizontal[1];
    current->centerHorizontal[2] = self->centerHorizontal[2];
    current->centerVertical[0] = self->centerVertical[0];
    current->centerVertical[1] = self->centerVertical[1];
    current->centerVertical[2] = self->centerVertical[2];
    current->displayWidth = self->displayWidth;
    current->displayHeight = self->displayHeight;
    return ok;
}

// Whether the caller's output buffer, given in pixels or in macroblocks, is big enough for a picture.
s32 CheckPictureBufferSize(MpegDecoder* self, MpegPicture* picture)
{
    char message[256];
    s32 fits;
    if (self->outputHeight != 0) {
        fits = self->outputWidth >= picture->width && self->outputHeight >= picture->height;
    } else {
        fits = self->outputMacroblocks >= picture->mbWidth * picture->mbHeight;
    }
    if (fits == 0) {
        FormatToString(message, "Too small buffer size for %dx%d picture\n", picture->width, picture->height);
        ReportMpegError(self, message);
    }
    return fits;
}

// Copies a decoded picture to the output buffer, a column of macroblocks at a time: in one pass, or one
// for each field when a pair of them goes to an output given in pixels.
void CopyPictureThroughScratchpad(MpegDecoder* self, MpegPicture* picture)
{
    s32 passes;
    u32 source = picture->address & EE_PHYSICAL_MASK;
    u32 destination = self->outputBuffer & EE_PHYSICAL_MASK;
    s32 sourceStride;
    s32 destinationStride;
    s32 qwc;
    s32 column;
    u32 to;

    if (self->pictureStructure == MPEG_STRUCTURE_FRAME || self->outputHeight == 0) {
        sourceStride = picture->mbHeight * MPEG_MACROBLOCK_BYTES;
        qwc = sourceStride >> 4;
        if (self->outputHeight != 0) {
            destinationStride = (self->outputHeight >> 4) * MPEG_MACROBLOCK_BYTES;
        } else {
            destinationStride = sourceStride;
        }
        passes = 1;
    } else {
        destinationStride = (self->outputHeight >> 4) * (MPEG_MACROBLOCK_BYTES / 2);
        sourceStride = (picture->mbHeight >> 1) * MPEG_MACROBLOCK_BYTES;
        passes = 2;
        qwc = sourceStride >> 4;
    }
    for (s32 pass = 0; pass < passes; pass++) {
        to = destination;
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
        destination += self->outputMacroblocks * (MPEG_MACROBLOCK_BYTES / 2);
    }
}

// Notes that a picture is ready, which ends the decoding loop.
s32 SignalPictureReady(MpegDecoder* self)
{
    s32 result = 1;
    if (self->phase != MPEG_PHASE_OUTPUT) {
        self->firstPictureNumber = self->pictureNumber;
        self->phase = MPEG_PHASE_OUTPUT;
    }
    self->pictureReady = result;
    return result;
}

// Works out an output picture's time stamps and flags (MpegPictureInfo).
void FillPictureOutputInfo(MpegDecoder* self, MpegPicture* picture, s64* pts, s64* dts, s64* flags)
{
    s32 fields;
    s32 roundingTick;
    s32 oddFields;
    s32 roundingCount;
    s32 lastPts;
    s64 value;
    s64 lastFields;

    // With running time stamps, a picture without one gets the last one plus how long the last picture
    // is shown, half a frame a field.
    if (self->runningTimeStamps != 0) {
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
    if (self->overridePhase == MPEG_OVERRIDE_DUE && self->overridePts >= 0) {
        *pts = self->overridePts;
        self->overridePhase = MPEG_OVERRIDE_NONE;
        self->overridePts = -1;
    }
    *dts = picture->dts;
    *flags = ((s64)picture->progressiveSequence << MPEG_INFO_PROGRESSIVE_SEQUENCE_SHIFT)
        | (picture->pictureType
           | ((s64)picture->progressiveFrame << MPEG_INFO_PROGRESSIVE_FRAME_SHIFT)
           | ((s64)picture->topFieldFirst << MPEG_INFO_TOP_FIELD_FIRST_SHIFT)
           | ((s64)picture->repeatFirstField << MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT)
           | ((s64)picture->pictureStructure << MPEG_INFO_STRUCTURE_SHIFT));
}

// How many fields a frame picture is shown for, by its flags from MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT on.
u32 g_displayFieldCounts[] = { 2, 0, 2, 0, 2, 3, 2, 3, 0, 0, 0, 0, 2, 4, 0, 6 };

// Outputs a frame picture.
void OutputFramePicture(MpegDecoder* self, MpegPicture* picture, s32)
{
    FillPictureOutputInfo(self, picture, &self->handle->info[0].pts, &self->handle->info[0].dts,
                          &self->handle->info[0].flags);
    MpegHandle* handle = self->handle;
    u32 displayKind = (u32)(handle->info[0].flags >> MPEG_INFO_REPEAT_FIRST_FIELD_SHIFT) & 0xF;
    self->lastPts = (s32)handle->info[0].pts;
    self->lastFieldUnits = g_displayFieldCounts[displayKind];
    self->outputDisplayWidth = picture->displayWidth;
    self->outputDisplayHeight = picture->displayHeight;
    self->outputCenterHorizontal[0] = picture->centerHorizontal[0];
    self->outputCenterHorizontal[1] = picture->centerHorizontal[1];
    self->outputCenterHorizontal[2] = picture->centerHorizontal[2];
    self->outputCenterVertical[0] = picture->centerVertical[0];
    self->outputCenterVertical[1] = picture->centerVertical[1];
    self->outputCenterVertical[2] = picture->centerVertical[2];
    if (CheckPictureBufferSize(self, picture) && picture->decoded == 1) {
        if (self->convertColors) {
            ConvertPictureColors(self, picture);
        } else {
            CopyPictureThroughScratchpad(self, picture);
        }
        SignalPictureReady(self);
    }
}

// Outputs the pictures of a top and a bottom field as one of twice the height.
void OutputFieldPicturePair(MpegDecoder* self, MpegPicture* topField, MpegPicture* bottomField, s32)
{
    MpegPicture* earlier;
    MpegPicture* later;
    s32 topFirstFlag = 0;
    // The last field decoded is the later one.
    if (self->pictureStructure == MPEG_STRUCTURE_BOTTOM_FIELD) {
        earlier = topField;
        later = bottomField;
        topFirstFlag = 1 << MPEG_INFO_TOP_FIELD_FIRST_SHIFT;
    } else {
        earlier = bottomField;
        later = topField;
    }
    FillPictureOutputInfo(self, earlier, &self->handle->info[0].pts, &self->handle->info[0].dts,
                          &self->handle->info[0].flags);
    self->lastPts = (s32)self->handle->info[0].pts;
    self->lastFieldUnits = 1;
    FillPictureOutputInfo(self, later, &self->handle->info[1].pts, &self->handle->info[1].dts,
                          &self->handle->info[1].flags);
    self->lastPts = (s32)self->handle->info[1].pts;
    self->lastFieldUnits = 1;
    MpegHandle* handle = self->handle;
    handle->info[0].flags |= topFirstFlag;
    handle->info[1].flags |= topFirstFlag;
    self->outputDisplayWidth = earlier->displayWidth;
    self->outputDisplayHeight = earlier->displayHeight;
    self->outputCenterHorizontal[0] = earlier->centerHorizontal[0];
    self->outputCenterHorizontal[1] = later->centerHorizontal[1];
    self->outputCenterVertical[0] = earlier->centerVertical[0];
    self->outputCenterVertical[1] = later->centerVertical[1];
    if (CheckPictureBufferSize(self, topField) && topField->decoded == 1 && bottomField->decoded == 1) {
        topField->mbHeight <<= 1;
        if (self->convertColors) {
            ConvertPictureColors(self, topField);
        } else {
            CopyPictureThroughScratchpad(self, topField);
        }
        topField->mbHeight >>= 1;
        SignalPictureReady(self);
    }
}

// The DMA chain that fetches a macroblock's predictions.
static u8 g_blockChainTags[512];

// A tag of the chain: the quadword count, the id and the address.
struct SourceChainTag {
    u64 word;
    u64 unused;
};

// Starts fetching the current macroblock's predictions into its work area in the scratchpad, two
// transfers each.
void StartBlockChainToScratchpad(MpegDecoder* self)
{
    SourceChainTag* tag = (SourceChainTag*)(((u32)g_blockChainTags & EE_PHYSICAL_MASK) | EE_UNCACHED);
    s32 blockCount = self->macroblock[self->currentMacroblock].count;
    for (s32 i = 0; i < blockCount; i++) {
        u64 first = (u64)((uptr)self->macroblock[self->currentMacroblock].src0[i] & EE_PHYSICAL_MASK) << 32;
        u64 second = (u64)((uptr)self->macroblock[self->currentMacroblock].src1[i] & EE_PHYSICAL_MASK) << 32;
        u64 id = ((i == blockCount - 1) ? DMA_TAG_REFE : DMA_TAG_REF) >> DMA_TAG_ID_SHIFT;
        tag[0].word = first | (u64)DMA_TAG_REF | (MPEG_MACROBLOCK_DECODED_BYTES / 16);
        tag[1].word = second | (id << DMA_TAG_ID_SHIFT) | (MPEG_MACROBLOCK_DECODED_BYTES / 16);
        tag += 2;
    }
    DisableInterrupts();
    Sync();
    EE_REGISTER(DMA_TO_SPR_SADR) = (u32)self->macroblock[self->currentMacroblock].work;
    EE_REGISTER(DMA_TO_SPR_TADR) = (u32)g_blockChainTags;
    EE_REGISTER(DMA_TO_SPR_QWC) = 0;
    EE_REGISTER(DMA_TO_SPR_CHCR) = DMA_CHCR_STR | DMA_CHCR_CHAIN | DMA_CHCR_FROM_MEMORY;
    EnableInterrupts();
}

// Starts the IPU's output DMA to an address in the scratchpad.
void StartIpuOutputDma(u8* address, s32 size)
{
    DisableInterrupts();
    EE_REGISTER(DMA_FROM_IPU_MADR) = ((u32)address & EE_PHYSICAL_MASK) | DMA_MADR_SPR;
    EE_REGISTER(DMA_FROM_IPU_QWC) = size >> 4;
    EE_REGISTER(DMA_FROM_IPU_CHCR) = DMA_CHCR_STR;
    EnableInterrupts();
}

// Starts the IPU's output DMA to an address in memory.
#define START_DMA_FROM_IPU(address, qwc) \
    { \
        DisableInterrupts(); \
        EE_REGISTER(DMA_FROM_IPU_MADR) = (address); \
        EE_REGISTER(DMA_FROM_IPU_QWC) = (qwc); \
        EE_REGISTER(DMA_FROM_IPU_CHCR) = DMA_CHCR_STR; \
        EnableInterrupts(); \
    }

// Starts the IPU's input DMA from an address in memory.
#define START_DMA_TO_IPU(address, qwc) \
    { \
        DisableInterrupts(); \
        EE_REGISTER(DMA_TO_IPU_MADR) = (address); \
        EE_REGISTER(DMA_TO_IPU_QWC) = (qwc); \
        EE_REGISTER(DMA_TO_IPU_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY; \
        EnableInterrupts(); \
    }

// Converts the colors of a picture of up to IPU_CSC_CHUNK_MACROBLOCKS macroblocks.
void ConvertSmallPictureColors(MpegDecoder* self, u32 output, u32 macroblocks)
{
    MpegSignal signal;
    WaitIpuIdle();
    START_DMA_FROM_IPU(output & EE_PHYSICAL_MASK, macroblocks * MPEG_MACROBLOCK_RGBA32_QWC);
    SendIpuCommand(self, macroblocks | IPU_COMMAND_CSC);
    signal.kind = MPEG_MESSAGE_COLOR_CONVERSION;
    RunMpegCallback(self->handle, &signal);
    while ((EE_REGISTER(DMA_FROM_IPU_CHCR) >> DMA_CHCR_STR_SHIFT) & 1) {
    }
    WaitIpuIdle();
}

// The interrupt handler of a color conversion's output: starts the next chunk.
s32 ContinueColorConversionOutput(s32, void* context)
{
    ColorOutputTransfer* transfer = (ColorOutputTransfer*)context;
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
        transfer->size -= transfer->done * IPU_CSC_CHUNK_MACROBLOCKS;
        START_DMA_FROM_IPU(transfer->addr, transfer->size * MPEG_MACROBLOCK_RGBA32_QWC);
        EE_REGISTER(IPU_CMD) = transfer->size | IPU_COMMAND_CSC;
    }
    SyncAndEnableInterrupts();
    return 0;
}

// Converts the colors of a larger picture, in chunks that the output's interrupt handler carries on.
void ConvertLargePictureColors(MpegDecoder* self, s32 output, s32 macroblocks)
{
    s32 chunk = IPU_CSC_CHUNK_MACROBLOCKS;
    MpegSignal signal;
    ColorOutputTransfer transfer;
    transfer.total = macroblocks / chunk + 1;
    transfer.addr = (output + IPU_CSC_CHUNK_MACROBLOCKS * MPEG_MACROBLOCK_RGBA32_BYTES) & EE_PHYSICAL_MASK;
    transfer.size = macroblocks;
    transfer.error = 0;
    transfer.done = 0;
    WaitIpuIdle();
    s32 handlerId = AddDmaHandlerWithArgument(DMA_CHANNEL_FROM_IPU, ContinueColorConversionOutput, 0, &transfer);
    EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_FROM_IPU;
    EnableDmaInterrupt(DMA_CHANNEL_FROM_IPU);
    START_DMA_FROM_IPU(output & EE_PHYSICAL_MASK, chunk * MPEG_MACROBLOCK_RGBA32_QWC);
    EE_REGISTER(IPU_CMD) = chunk | IPU_COMMAND_CSC;
    signal.kind = MPEG_MESSAGE_COLOR_CONVERSION;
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

// The interrupt handler of a color conversion's input: starts the next transfer. Returns 1 once nothing
// is left.
s32 ContinueColorConversionInput(s32, void* context)
{
    PendingInput* pending = (PendingInput*)context;
    EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_TO_IPU;
    if (pending->size == 0) {
        return 1;
    }
    if (pending->size > DMA_MAX_QWC) {
        START_DMA_TO_IPU(pending->addr, DMA_MAX_QWC);
        pending->size -= DMA_MAX_QWC;
        pending->addr = (pending->addr + DMA_MAX_QWC * 16) & EE_PHYSICAL_MASK;
    } else {
        START_DMA_TO_IPU(pending->addr, pending->size);
        pending->size = 0;
    }
    return 0;
}

// Converts a decoded picture to RGBA32 in the output buffer. A picture larger than one DMA transfer is
// sent on by the input's interrupt handler.
void ConvertPictureColors(MpegDecoder* self, MpegPicture* picture)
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
    input.size = macroblocks * MPEG_MACROBLOCK_QWC;
    input.addr = address & EE_PHYSICAL_MASK;
    if (input.size > DMA_MAX_QWC) {
        s32 handlerId = AddDmaHandlerWithArgument(DMA_CHANNEL_TO_IPU, ContinueColorConversionInput, 0, &input);
        EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_TO_IPU;
        EnableDmaInterrupt(DMA_CHANNEL_TO_IPU);
        START_DMA_TO_IPU(input.addr, DMA_MAX_QWC);
        input.addr = (input.addr + DMA_MAX_QWC * 16) & EE_PHYSICAL_MASK;
        input.size -= DMA_MAX_QWC;
        if (small) {
            ConvertSmallPictureColors(self, self->outputBuffer, macroblocks);
        } else {
            ConvertLargePictureColors(self, self->outputBuffer, macroblocks);
        }
        DisableDmaInterrupt(DMA_CHANNEL_TO_IPU);
        RemoveDmaHandler(DMA_CHANNEL_TO_IPU, handlerId);
    } else {
        START_DMA_TO_IPU(picture->address & EE_PHYSICAL_MASK, input.size);
        input.size = 0;
        if (small) {
            ConvertSmallPictureColors(self, self->outputBuffer, macroblocks);
        } else {
            ConvertLargePictureColors(self, self->outputBuffer, macroblocks);
        }
    }
    signal.kind = MPEG_MESSAGE_DMA_END;
    RunMpegCallback(self->handle, &signal);
}
