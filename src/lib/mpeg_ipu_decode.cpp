// SPDX-License-Identifier: CC0-1.0 The rest of the MPEG library's decoder, from 0x20DEE8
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
#include "mpeg_decoder.h"
#include "system.h"
#include "functions/mpeg_decoder.h"
#include "functions/mpeg_macroblock.h"
#include "functions/system_calls.h"
#include "functions/text_format.h"

// Sets or clears bit 23 of the IPU's control register 0x10002010, the MPEG-1 mode, as the sequence
// header says.
void SetIpuMpeg1Mode(u32 value)
{
    u32* setting = (u32*)0x10002010;
    u32 result = (*setting & 0xFF7FFFFFu) | (value << 23);
    *setting = result;
}

void WaitIpuCommandDone(MpegDecoder* self); // stays void: retail returns a value, but declared so WaitIpuDecodeDone and FindNextStartCode differs in registers
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);

// Waits for the IPU's block decode, running the decoder's callback of kind 1 while its input runs
// dry, refreshes the bit window and reports "Error code detected(BDEC)" and resets the IPU on an
// error.
s32 WaitIpuDecodeDone(MpegDecoder* self)
{
    MpegSignal stall;
    MpegSignal signal;
    s32 result = 1;
    WaitIpuCommandDone(self);
    while (*(volatile u32*)0x1000B020 != 0 && (*(volatile u32*)0x10002010 & 0x4000) == 0) {
        if (*(volatile u32*)0x1000B420 == 0 && (*(volatile u32*)0x1000B400 & 0x100) == 0) {
            stall.kind = 1;
            RunMpegCallback(self->handle, &stall);
        }
    }
    u32 bp = *(volatile u32*)0x10002020;
    s64 top = *(s64*)0x10002030;
    self->window = (s32)top;
    if (top < 0) {
        u32 frac = bp & 0x1F;
        self->windowBits = frac != 0 ? 0x20 - frac : 0;
    } else {
        self->windowBits = 0x20;
    }
    if ((*(volatile u32*)0x10002010 & 0x4000) != 0) {
        result = 0;
        ReportMpegError(self, "Error code detected(BDEC)");
        signal.kind = 2;
        RunMpegCallback(self->handle, &signal);
        *(volatile u32*)0x10002010 = 0x40000000;
        signal.kind = 3;
        RunMpegCallback(self->handle, &signal);
        DisableInterrupts();
        *(volatile u32*)0x1000F590 = *(volatile u32*)0x1000F520 | 0x10000;
        *(volatile u32*)0x1000B000 = 0;
        *(u32*)0x1000F590 = *(volatile u32*)0x1000F520 & 0xFFFEFFFF;
        EnableInterrupts();
        *(volatile u32*)0x1000B020 = 0;
    }
    return result;
}

s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table);

// Decodes one value with the IPU's variable-length table 3 (the motion vector's dmvector code,
// which ReadMotionVector reads after each component).
s32 DecodeIpuMotionCode(MpegDecoder* self)
{
    return DecodeIpuVariableLength(self, 3);
}

// For a frame picture (mode 3) or a field, turns a vector and a signed difference into two or four
// derived vectors by half and three halves of the difference, rounded toward zero, plus the vector.
void ComputeDualPrimeVectors(MpegDecoder* self, s32* derived, s32* vector, s32 deltaX, s32 deltaY)
{
    if (self->pictureStructure == 3) {
        if (self->topFieldFirst != 0) {
            derived[0] = ((deltaX > 0 ? deltaX + 1 : deltaX) >> 1) + vector[0];
            derived[1] = ((deltaY > 0 ? deltaY + 1 : deltaY) >> 1) + vector[1] - 1;
            { s32 tripleX = deltaX * 3;
            derived[2] = ((deltaX > 0 ? tripleX + 1 : tripleX) >> 1) + vector[0]; }
            { s32 tripleY = deltaY * 3;
            derived[3] = ((deltaY > 0 ? tripleY + 1 : tripleY) >> 1) + vector[1] + 1; }
        } else {
            { s32 tripleX = deltaX * 3;
            derived[0] = ((deltaX > 0 ? tripleX + 1 : tripleX) >> 1) + vector[0]; }
            { s32 tripleY = deltaY * 3;
            derived[1] = ((deltaY > 0 ? tripleY + 1 : tripleY) >> 1) + vector[1] - 1; }
            derived[2] = ((deltaX > 0 ? deltaX + 1 : deltaX) >> 1) + vector[0];
            derived[3] = ((deltaY > 0 ? deltaY + 1 : deltaY) >> 1) + vector[1] + 1;
        }
        return;
    }
    derived[0] = ((deltaX > 0 ? deltaX + 1 : deltaX) >> 1) + vector[0];
    s32 derivedY = ((deltaY > 0 ? deltaY + 1 : deltaY) >> 1) + vector[1];
    derived[1] = derivedY;
    if (self->pictureStructure == 1) {
        derived[1] = derivedY - 1;
    } else {
        derived[1] = derivedY + 1;
    }
}

s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table);
s32 PeekIpuBits(MpegDecoder* self, s32 count);
void SkipIpuBits(MpegDecoder* self, u32 count);

// Reads the macroblock address increment with the IPU's variable-length table 0, adding 33 for
// each escape code and skipping the stuffing code; reports an invalid code.
s32 ReadMacroblockAddressIncrement(MpegDecoder *self)
{
    s32 total = 0;
    s32 again;
    do {
        s32 code = DecodeIpuVariableLength(self, 0);
        switch ((u32)code) {
        case 0x22:
            again = 1;
            break;
        case 0x23:
            again = 1;
            total += 0x21;
            break;
        case 0: {
            s32 peeked = PeekIpuBits(self, 0xB);
            if (self->mpeg2 != 0 && peeked == 0xF) {
                SkipIpuBits(self, 0xB);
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

s32 DecodeSliceMacroblocks(MpegDecoder* self, s32 count);
void WaitIpuCommandDone(MpegDecoder* self);
s32 WaitIpuDecodeDone(MpegDecoder* self);

// Decodes every macroblock of a picture (half of them for a field) with DecodeSliceMacroblocks,
// then adds the residuals, reporting "= Skip to the next picture =" on an error.
s32 DecodeAllMacroblocks(MpegDecoder* self)
{
    s32 status;
    s32 count;
    s32 succeeded;
    self->currentMacroblock = 0;
    self->f814 = 0;
    count = self->mbWidth * self->mbHeight;
    if (self->pictureStructure != 3) count = count >> 1;
    do {
        status = DecodeSliceMacroblocks(self, count);
    } while (status == 1 || status == 3);
    WaitIpuCommandDone(self);
    if (WaitIpuDecodeDone(self) == 0) status = 2;
    while ((*(volatile u32*)0x1000D400 >> 8) & 1) {}
    if (status == 0) AddMacroblockResiduals(self, self->currentMacroblock == 0);
    if ((u32)(status - 1) < 2) ReportMpegError(self, "= Skip to the next picture =");
    succeeded = (status == 0);
    return succeeded;
}

void FindNextStartCode(MpegDecoder* self);
s32 PeekIpuBits(MpegDecoder* self, s32 count);
void SkipIpuBits(MpegDecoder* self, u32 count);
s32 ReadSliceQuantiser(MpegDecoder* self);
s32 ReadMacroblockAddressIncrement(MpegDecoder *self);

// Finds the next start code, checks it is a slice code (0x101 to 0x1AF), reads the slice's
// quantiser and address increment, and gives the index of the slice's first macroblock.
s32 ReadSliceStart(MpegDecoder *self, s32 unusedCount, s32 *index, s32 *pending, MpegMotionVector *vectors)
{
    u32 startCode;
    s32 rowHigh;
    s32 increment;

    self->errored = 0;
    FindNextStartCode(self);
    startCode = (u32)PeekIpuBits(self, 0x20);
    if (startCode - 0x101 >= 0xAF) {
        ReportMpegErrorFormat(self, "slice_start_code(0x%08x) out of range", startCode);
        return 2;
    }
    SkipIpuBits(self, 0x20);
    rowHigh = ReadSliceQuantiser(self);
    increment = ReadMacroblockAddressIncrement(self);
    *pending = increment;
    if (self->errored != 0) {
        ReportMpegError(self, "_sliceA0(): error happens");
        return 1;
    }
    *index = ((rowHigh << 7) + (startCode & 0xFF) - 1) * self->mbWidth + increment - 1;
    *pending = 1;
    self->dcReset = 1;
    vectors[2].y = 0;
    vectors[2].x = 0;
    vectors[0].y = 0;
    vectors[0].x = 0;
    vectors[3].y = 0;
    vectors[3].x = 0;
    vectors[1].y = 0;
    vectors[1].x = 0;
    return 0;
}

s32 ReadSliceStart(MpegDecoder *self, s32 unusedCount, s32 *index, s32 *pending, MpegMotionVector *vectors);
s32 WaitIpuDecodeDone(MpegDecoder* self);
s32 PeekIpuBits(MpegDecoder* self, s32 count);
s32 ReadMacroblockAddressIncrement(MpegDecoder *self);
s32 DecodeMacroblock(MpegDecoder* self, s32* type, s32* motionType, s32* dctType, MpegMotionVector* vectors, s32* select, s32* dualPrime);
s32 HandleSkippedMacroblock(MpegDecoder *self, MpegMotionVector *vectors, s32 *motionType, s32 *select, s32 *type);
s32 PrepareMacroblockPrediction(MpegDecoder* decoder, s32 index, s32 mode, s32 flags, s32 code, MpegMotionVector* vec, s32* sel,
                                s32* base);

// Decodes macroblocks up to a count, reading each slice's start and each macroblock's address
// increment, and returns 1 to 3 when it has to stop.
s32 DecodeSliceMacroblocks(MpegDecoder* self, s32 count)
{
    MpegMotionVector vectors[4];
    s32 select[4];
    s32 dualPrime[4];
    s32 index, pending, type, motionType, dctType;
    index = 0;
    pending = 0;
    s32 status = ReadSliceStart(self, count, &index, &pending, vectors);
    if (status != 0) return status;
    self->errored = 0;
    for (;;) {
        if (!(index < count)) return 0;
        self->macroblock[self->currentMacroblock].skipped = 0;
        if (WaitIpuDecodeDone(self) == 0) return 2;
        if (pending == 0) {
            if (PeekIpuBits(self, 0x17) == 0) {
                self->errored = 0;
                return 3;
            }
            if (self->errored != 0) {
                self->errored = 0;
                return 3;
            }
            pending = ReadMacroblockAddressIncrement(self);
            if (self->errored != 0) {
                self->errored = 0;
                return 1;
            }
        }
        if (!(index < count)) {
            ReportMpegError(self, "Too many macroblocks in picture");
            return 2;
        }
        if (pending == 1) {
            if (DecodeMacroblock(self, &type, &motionType, &dctType, vectors, select, dualPrime) == 0) {
                self->errored = 0;
                return 1;
            }
        } else {
            if (HandleSkippedMacroblock(self, vectors, &motionType, select, &type) == 0) {
                self->errored = 0;
                return 2;
            }
        }
        if (PrepareMacroblockPrediction(self, index, pending, type, motionType, vectors, select, dualPrime) == 0) {
            self->errored = 0;
            return 2;
        }
        if (index != 0) AddMacroblockResiduals(self, self->currentMacroblock ^ 1);
        index = index + 1;
        self->currentMacroblock = self->currentMacroblock ^ 1;
        pending = pending - 1;
    }
}

// Sets up a skipped macroblock's motion fields by the picture structure and reports "skiped
// macroblock in I picure is not allowed" for an intra picture.
s32 HandleSkippedMacroblock(MpegDecoder *self, MpegMotionVector *vectors, s32 *motionType, s32 *select, s32 *type)
{
    s32 ok = 1;
    u32 bottomField;

    self->macroblock[self->currentMacroblock].skipped = 1;
    self->dcReset = 1;
    if (self->pictureType == 2) {
        vectors[2].y = 0;
        vectors[2].x = 0;
        vectors[0].y = 0;
        vectors[0].x = 0;
    }
    if (self->pictureStructure == 3) {
        *motionType = 2;
    } else {
        *motionType = 1;
        bottomField = (u32)(self->pictureStructure ^ 2) < 1;
        select[1] = bottomField;
        select[0] = bottomField;
    }
    if (self->pictureType == 1) {
        ReportMpegError(self, "skiped macroblock in I picure is not allowed");
        ok = 0;
    }
    *type &= -2;
    return ok;
}

s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table);
u32 ReadIpuBits(MpegDecoder* self, s32 count);
void SkipIpuBits(MpegDecoder* self, u32 count);
void WaitIpuCommandDone(MpegDecoder* self);
void SendIpuCommand(MpegDecoder* self, u32 command);
void StartIpuOutputDma(u32 address, s32 size);
void ReadFieldMotionVector(MpegDecoder* self, MpegMotionVector* vectors, s32* dualPrime, s32* select, s32 direction, s32 vectorCount, s32 frameMotion, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame);
void ReadMotionVector(MpegDecoder* self, MpegMotionVector* vector, s32* dualPrime, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame, s32 half);

// Reads a macroblock's type, motion type, quantiser and motion vectors by the picture's coding and
// sends the IPU the command that decodes its blocks (DecodeSliceMacroblocks calls it).
s32 DecodeMacroblock(MpegDecoder* self, s32* type, s32* motionType, s32* dctType, MpegMotionVector* vectors, s32* select, s32* dualPrime)
{
    s32 vectorCount, frameMotion, fieldInFrame, isDualPrime;
    s32 typeCode;

    *(volatile u32*)0x10002010 = (*(volatile u32*)0x10002010 & 0xF8FFFFFF) | (self->pictureType << 24);
    typeCode = DecodeIpuVariableLength(self, 1);
    *type = typeCode;
    if (typeCode == 0) {
        ReportMpegError(self, "Invalid macroblock_type code: 0");
        self->errored = 1;
        return 0;
    }
    if (typeCode & 0xC) {
        if (self->pictureStructure == 3 && self->framePredFrameDct != 0) {
            *motionType = 2;
        } else {
            *motionType = ReadIpuBits(self, 2);
        }
    } else if (typeCode & 1) {
        if (self->concealmentMotionVectors != 0) {
            *motionType = (self->pictureStructure == 3) ? 2 : 1;
        }
    }
    if (self->pictureStructure == 3) {
        vectorCount = (*motionType == 1) ? 2 : 1;
        frameMotion = (*motionType == 2);
    } else {
        frameMotion = 0;
        vectorCount = (*motionType == 2) ? 2 : 1;
    }
    isDualPrime = (*motionType == 3);
    fieldInFrame = 0;
    if (frameMotion == 0) {
        fieldInFrame = (self->pictureStructure == 3);
    }
    s32 dctBit;
    if (self->pictureStructure == 3 && self->framePredFrameDct == 0) {
        if ((*type & 3) != 0) {
            dctBit = ReadIpuBits(self, 1);
        } else {
            dctBit = 0;
        }
    } else {
        dctBit = 0;
    }
    *dctType = dctBit;
    if (*type & 0x10) {
        self->quantiserScale = ReadIpuBits(self, 5);
    }
    if ((*type & 8) || ((*type & 1) && self->concealmentMotionVectors)) {
        if (self->mpeg2) {
            ReadFieldMotionVector(self, vectors, dualPrime, select, 0, vectorCount, frameMotion, self->fCode[0] - 1, self->fCode[1] - 1, isDualPrime, fieldInFrame);
        } else {
            s32 rsize = self->forwardFCode - 1;
            ReadMotionVector(self, vectors, dualPrime, rsize, rsize, 0, 0, self->fullPelForward);
        }
    }
    if (self->errored) {
        return 0;
    }
    if (*type & 4) {
        if (self->mpeg2) {
            ReadFieldMotionVector(self, vectors, dualPrime, select, 1, vectorCount, frameMotion, self->fCode[2] - 1, self->fCode[3] - 1, 0, fieldInFrame);
        } else {
            s32 rsize = self->backwardFCode - 1;
            ReadMotionVector(self, vectors + 1, dualPrime, rsize, rsize, 0, 0, self->fullPelBackward);
        }
    }
    if (self->errored) {
        return 0;
    }
    if ((*type & 1) && self->concealmentMotionVectors) {
        SkipIpuBits(self, 1);
    }
    if (*type & 3) {
        StartIpuOutputDma(self->macroblock[self->currentMacroblock].output, 0x300);
        WaitIpuCommandDone(self);
        s32 intraAndScale = ((*type & 1) << 27) | (self->quantiserScale << 16);
        s32 commandBits = (self->dcReset << 26) | 0x20000000;
        s32 dctField = *dctType << 25;
        SendIpuCommand(self, intraAndScale | commandBits | dctField);
    } else {
        self->macroblock[self->currentMacroblock].skipped = 1;
    }
    self->dcReset = 0;
    if (self->errored) {
        return 0;
    }
    if ((*type & 1) == 0) {
        self->dcReset = 1;
    }
    if ((*type & 1) && self->concealmentMotionVectors == 0) {
        vectors[2].y = 0;
        vectors[2].x = 0;
        vectors[0].y = 0;
        vectors[0].x = 0;
        vectors[3].y = 0;
        vectors[3].x = 0;
        vectors[1].y = 0;
        vectors[1].x = 0;
    }
    s32 pictureType = self->pictureType;
    if (pictureType == 2 && (*type & 9) == 0) {
        vectors[2].y = 0;
        vectors[2].x = 0;
        vectors[0].y = 0;
        vectors[0].x = 0;
        if (self->pictureStructure == 3) {
            *motionType = pictureType;
        } else {
            *motionType = 1;
            *select = (self->pictureStructure == 2);
        }
    }
    return 1;
}

// Adds a decoded motion code and residual to a motion vector component, wrapping it into the range
// of the vector size and halving it first and doubling it after for half-resolution.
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

u32 ReadIpuBits(MpegDecoder* self, s32 count);
void ReadMotionVector(MpegDecoder* self, MpegMotionVector* vector, s32* dualPrime, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame, s32 half);

// Reads a motion vector of a macroblock in the MPEG-2 layout: a field select bit before each of the
// vector's two halves for field motion, copying the vector for the other half for frame motion.
void ReadFieldMotionVector(MpegDecoder* self, MpegMotionVector* vectors, s32* dualPrime, s32* select, s32 direction, s32 vectorCount, s32 frameMotion, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame)
{
    s32 fieldSelect;
    s32* selectAt;

    if (vectorCount == 1) {
        if (frameMotion == 0 && isDualPrime == 0) {
            fieldSelect = ReadIpuBits(self, 1);
            select[direction] = fieldSelect;
            select[direction + 2] = fieldSelect;
        }
        MpegMotionVector* vector = &vectors[direction];
        ReadMotionVector(self, vector, dualPrime, rsizeX, rsizeY, isDualPrime, fieldInFrame, 0);
        u32 vectorX = vector[0].x;
        u32 vectorY = vector[0].y;
        vector[2].x = vectorX;
        vector[2].y = vectorY;
    } else {
        fieldSelect = ReadIpuBits(self, 1);
        select[direction] = fieldSelect;
        selectAt = select + direction;
        ReadMotionVector(self, &vectors[direction], dualPrime, rsizeX, rsizeY, isDualPrime, fieldInFrame, 0);
        selectAt[2] = ReadIpuBits(self, 1);
        ReadMotionVector(self, &vectors[direction + 2], dualPrime, rsizeX, rsizeY, isDualPrime, fieldInFrame, 0);
    }
}

s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table);
s32 DecodeIpuMotionCode(MpegDecoder* self);

// Reads a motion vector's two components with the IPU's table 2 (with the residual bits when the
// size is non-zero), applies each with ApplyMotionVectorDelta and optionally a dmvector code.
void ReadMotionVector(MpegDecoder* self, MpegMotionVector* vector, s32* dualPrime, s32 rsizeX, s32 rsizeY, s32 isDualPrime, s32 fieldInFrame, s32 half)
{
    s32 code;
    s32 residual;

    code = DecodeIpuVariableLength(self, 2);
    if (rsizeX != 0 && code != 0) {
        residual = ReadIpuBits(self, rsizeX);
    } else {
        residual = 0;
    }
    ApplyMotionVectorDelta(&vector->x, rsizeX, code, residual, half);
    if (isDualPrime != 0) {
        dualPrime[0] = DecodeIpuMotionCode(self);
    }
    code = DecodeIpuVariableLength(self, 2);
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

u32 g_ipuCommandWindowInvalid[10] = { 0x1, 0x1, 0x0, 0x0, 0x0, 0x1, 0x1, 0x1, 0x1, 0x1 };

// Writes a command to the IPU's command register 0x10002000 and records what its kind leaves in the
// bit window (g_ipuCommandWindowInvalid).
void SendIpuCommand(MpegDecoder* self, u32 command)
{
    u32 index = command >> 28;
    volatile u32* setting = (volatile u32*)0x10002000;
    *setting = command;
    self->windowInvalid = g_ipuCommandWindowInvalid[index];
}

// Waits while the IPU is busy, running the stall callback every 5000 polls.
void WaitIpuCommandDone(MpegDecoder* self)
{
    s32 polls = 0;
    if ((s32)(*(volatile u32*)0x10002010 & 0x80004000) == (s32)0x80000000) {
        do {
            s32 previous = polls;
            polls = previous + 1;
            if (previous >= 0x1389) {
                RunMpegStallCallback(self->handle);
                polls = 0;
            }
        } while ((*(volatile u32*)0x10002010 & 0x80004000) == 0x80000000);
    }
}

// Waits while the IPU's command register (0x10002000) reads negative (busy) with no error set,
// running the stall callback every 5001 polls, and returns the register.
s64 WaitIpuCommandResult(MpegDecoder* self)
{
    s32 polls = 0;
    s64 result = *(volatile s64*)0x10002000;
    if (result < 0 && (*(volatile u32*)0x10002010 & 0x4000) == 0) {
        do {
            s32 old = polls;
            polls++;
            if (old >= 5001) {
                RunMpegStallCallback(self->handle);
                polls = 0;
            }
            result = *(volatile s64*)0x10002000;
        } while (result < 0 && (*(volatile u32*)0x10002010 & 0x4000) == 0);
    }
    return result;
}

extern u32 g_ipuCommandWindowInvalid[];

// Waits for the IPU, then sends it a variable-length decode command of a table and reads the
// decoded value.
s16 DecodeIpuVariableLength(MpegDecoder* self, s32 table)
{
    s32 readPolls = 0;
    s32 busyPolls = 0;
    s32 cmd;
    s64 result;
    s64 window;

    if ((*(volatile u32*)0x10002010 & 0x80004000) == 0x80000000) {
        do {
            if (busyPolls++ >= 5001) {
                RunMpegStallCallback(self->handle);
                busyPolls = 0;
            }
        } while ((*(volatile u32*)0x10002010 & 0x80004000) == 0x80000000);
    }
    cmd = (table << 26) | 0x30000000;
    *(volatile u32*)0x10002000 = cmd;
    self->windowInvalid = g_ipuCommandWindowInvalid[cmd >> 28];
    result = *(volatile s64*)0x10002000;
    if (result < 0) {
        do {
            if (readPolls++ >= 5001) {
                RunMpegStallCallback(self->handle);
                readPolls = 0;
            }
            result = *(volatile s64*)0x10002000;
        } while (result < 0);
    }
    u32 cnt = *(volatile u32*)0x10002020;
    window = *(s64*)0x10002030;
    self->window = (s32)window;
    if (window < 0) {
        self->windowBits = (-(cnt & 0x1F)) & 0x1F;
    } else {
        self->windowBits = 0x20;
    }
    self->errored = ((s32)result == 0);
    return (s16)result;
}

s64 WaitIpuCommandResult(MpegDecoder* self);

extern u32 g_ipuCommandWindowInvalid[];

// Returns the next n bits of the IPU's bit stream without consuming them.
s32 PeekIpuBits(MpegDecoder* self, s32 count)
{
    if (self->windowInvalid != 0 || self->windowBits < count) {
        s32 polls = 0;
        while ((*(volatile u32*)0x10002010 & 0x80004000) == 0x80000000) {
            if (polls++ > 0x1388) {
                RunMpegStallCallback(self->handle);
                polls = 0;
            }
        }
        *(volatile u32*)0x10002000 = 0x40000000;
        self->windowInvalid = g_ipuCommandWindowInvalid[4];
        self->window = WaitIpuCommandResult(self);
        self->windowBits = 0x20;
    }
    return (u32)self->window >> (32 - count);
}

extern u32 g_ipuCommandWindowInvalid[];

// Sends the IPU a command that consumes n bits and refreshes the bit window.
void SkipIpuBits(MpegDecoder* self, u32 count)
{
    s32 polls = 0;
    u32 command;
    u32* entry;

    while ((*(volatile u32*)0x10002010 & 0x80004000u) == 0x80000000u) {
        if (polls++ > 0x1388) {
            RunMpegStallCallback(self->handle);
            polls = 0;
        }
    }
    command = count | 0x40000000u;
    *(volatile u32*)0x10002000 = command;
    entry = &g_ipuCommandWindowInvalid[command >> 28];
    self->windowInvalid = *entry;
    self->window = WaitIpuCommandResult(self);
    self->windowBits = 0x20;
}

s64 WaitIpuCommandResult(MpegDecoder* self);

extern u32 g_ipuCommandWindowInvalid[];

struct IpuCommand {
    static void Send(MpegDecoder* self, u32 cmd)
    {
        *(volatile u32*)0x10002000 = cmd;
        self->windowInvalid = g_ipuCommandWindowInvalid[cmd >> 28];
        self->window = WaitIpuCommandResult(self);
    }
};

// Returns the next n bits of the IPU's bit stream and consumes them.
u32 ReadIpuBits(MpegDecoder* self, s32 count)
{
    s32 polls = 0;
    u32 bits;
    while ((*(volatile u32*)0x10002010 & 0x80004000) == 0x80000000) {
        if (polls++ > 0x1388) {
            RunMpegStallCallback(self->handle);
            polls = 0;
        }
    }
    if (self->windowInvalid != 0 || self->windowBits < count) {
        IpuCommand::Send(self, 0x40000000);
    }
    bits = (u32)self->window >> (32 - count);
    self->windowBits = 0x20;
    IpuCommand::Send(self, count | 0x40000000);
    return bits;
}

void WaitIpuCommandDone(MpegDecoder* self); // stays void: retail returns a value, but declared so WaitIpuDecodeDone and FindNextStartCode differs in registers
void SkipIpuBits(MpegDecoder* self, u32 count);
s32 PeekIpuBits(MpegDecoder* self, s32 count);
// Aligns the IPU's bit stream to a byte and skips to the next start code prefix 0x000001.
void FindNextStartCode(MpegDecoder* self)
{
    WaitIpuCommandDone(self);
    volatile u32* reg = (volatile u32*)0x10002020;
    s32 mask = -(*reg & 7) & 7;
    if (mask != 0) {
        SkipIpuBits(self, mask);
    }
    while (PeekIpuBits(self, 0x18) != 1) {
        SkipIpuBits(self, 8);
    }
}

u32 ReadIpuBits(MpegDecoder* self, s32 count);
void SkipIpuBits(MpegDecoder* self, u32 count);
void SkipExtraInformation(MpegDecoder* self);

// Reads a slice's 5-bit quantiser scale and skips the extra slice information bytes.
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

void FindNextStartCode(MpegDecoder* self);
u32 ReadIpuBits(MpegDecoder* self, s32 count);
void ReadGroupOfPicturesHeader(MpegDecoder* self);
void ReadPictureHeader(MpegDecoder* self);

// Reads start codes and their headers: a sequence header (0x1B3), a group of pictures (0x1B8), a
// picture (0x100), until the sequence's end (0x1B7).
s32 ParseMpegHeaders(MpegDecoder* self)
{
    u32 startCode;
    for (;;) {
        FindNextStartCode(self);
        startCode = ReadIpuBits(self, 0x20);
        if (startCode == 0x1B3) goto c1B3;
        if (startCode < 0x1B4) {
            if (startCode == 0x100) goto c100;
            continue;
        }
        if (startCode == 0x1B7) return 0;
        if (startCode == 0x1B8) goto c1B8;
        continue;
    c1B3:
        ReadSequenceHeader(self);
        continue;
    c1B8:
        ReadGroupOfPicturesHeader(self);
        continue;
    c100:
        {
            MpegPositionQuery position;
            ReadPictureHeader(self);
            position.kind = 5;
            position.pts = -1;
            position.dts = -1;
            RunMpegCallback(self->handle, &position);
            self->pts = position.pts;
            self->dts = position.dts;
            return self->pictureType;
        }
    }
}

u32 ReadIpuBits(MpegDecoder* self, s32 count);
void SkipExtraInformation(MpegDecoder* self);
void ReadExtensionsAndUserData(MpegDecoder* self);
s32 UpdatePictureOrder(MpegDecoder* self, s32 temporalReference);

// Reads a picture header: its temporal reference, coding type, delay and the forward and backward
// codes of P and B pictures.
void ReadPictureHeader(MpegDecoder* self)
{
    s32 first = ReadIpuBits(self, 10);
    self->pictureType = ReadIpuBits(self, 3);
    ReadIpuBits(self, 16);
    if ((u32)(self->pictureType - 2) < 2) {
        self->fullPelForward = ReadIpuBits(self, 1);
        self->forwardFCode = ReadIpuBits(self, 3);
    }
    if (self->pictureType == 3) {
        self->fullPelBackward = ReadIpuBits(self, 1);
        self->backwardFCode = ReadIpuBits(self, 3);
    }
    SkipExtraInformation(self);
    ReadExtensionsAndUserData(self);
    UpdatePictureOrder(self, first);
}

// The handlers of the extensions are copied out of their table as a packed head of five 8-byte
// words and the last one, as the original's struct copy was.
typedef void (*ExtensionHandlerFn)(MpegDecoder* self);

struct __attribute__((packed)) ExtensionHandlerHead {
    u64 words[5];
};

struct ExtensionHandlerCopy {
    struct ExtensionHandlerHead head;
    ExtensionHandlerFn last;
};

union ExtensionHandlerTable {
    struct ExtensionHandlerCopy copy;
    ExtensionHandlerFn fn[11];
};

void FindNextStartCode(MpegDecoder* self);
void SkipIpuBits(MpegDecoder* self, u32 count);
u32 ReadIpuBits(MpegDecoder* self, s32 count);
s32 PeekIpuBits(MpegDecoder* self, s32 count);

// An entry of the table of extension handlers below.
typedef void (*Fn_Table)();
void ReadPictureCodingExtension(MpegDecoder* self);
void ReadQuantiserMatrixExtension(MpegDecoder *self);
void ReadPictureDisplayExtension(MpegDecoder* self);
void ReadCopyrightExtension(MpegDecoder* self);
// The handlers of the extensions by their 4-bit id, the sequence's in src/lib/mpeg_decoder.cpp.
extern const Fn_Table g_mpegExtensionHandlers[12] = { (Fn_Table)RejectUnknownExtension, (Fn_Table)ReadSequenceExtension, (Fn_Table)ReadSequenceDisplayExtension, (Fn_Table)ReadQuantiserMatrixExtension, (Fn_Table)ReadCopyrightExtension, (Fn_Table)RejectSequenceScalableExtension, (Fn_Table)RejectUnknownExtension, (Fn_Table)ReadPictureDisplayExtension, (Fn_Table)ReadPictureCodingExtension, (Fn_Table)RejectSpatialScalableExtension, (Fn_Table)RejectTemporalScalableExtension, 0 };

// Reads the extensions and user data after a header, dispatching each extension through the table
// g_mpegExtensionHandlers.
void ReadExtensionsAndUserData(MpegDecoder* self)
{
    s32 userDataCode = 0x1B2;
    union ExtensionHandlerTable handlers;
    handlers.copy = *(struct ExtensionHandlerCopy*)((u8*)g_mpegExtensionHandlers);
    s32 extensionCode = 0x1B5;
    s32 startCode;

    FindNextStartCode(self);
    u32 limit = 10;
    while ((startCode = PeekIpuBits(self, 0x20)) == extensionCode || startCode == userDataCode) {
        if (startCode == extensionCode) {
            SkipIpuBits(self, 0x20);
            u32 id = (u32)ReadIpuBits(self, 4);
            if (limit < id) {
                id = 0;
            }
            handlers.fn[id](self);
            FindNextStartCode(self);
        } else {
            SkipIpuBits(self, 0x20);
            FindNextStartCode(self);
        }
    }
}

u32 ReadIpuBits(MpegDecoder* self, s32 count);

// Reads the picture coding extension's four 4-bit vector sizes, the intra DC precision, the picture
// structure and the flags of the picture's coding, setting the IPU's control register bits.
void ReadPictureCodingExtension(MpegDecoder* self)
{
    self->fCode[0] = ReadIpuBits(self, 4);
    self->fCode[1] = ReadIpuBits(self, 4);
    self->fCode[2] = ReadIpuBits(self, 4);
    self->fCode[3] = ReadIpuBits(self, 4);
    *(u32*)0x10002010 = (*(u32*)0x10002010 & 0xFFFCFFFF) | (ReadIpuBits(self, 2) << 16);
    s32 structure = ReadIpuBits(self, 2);
    self->pictureStructure = structure;
    if (self->firstStructure == 0) self->firstStructure = structure;
    self->topFieldFirst = ReadIpuBits(self, 1);
    self->framePredFrameDct = ReadIpuBits(self, 1);
    self->concealmentMotionVectors = ReadIpuBits(self, 1);
    *(volatile u32*)0x10002010 = (*(volatile u32*)0x10002010 & 0xFFBFFFFF) | (ReadIpuBits(self, 1) << 22);
    *(volatile u32*)0x10002010 = (*(volatile u32*)0x10002010 & 0xFFDFFFFF) | (ReadIpuBits(self, 1) << 21);
    *(volatile u32*)0x10002010 = (*(volatile u32*)0x10002010 & 0xFFEFFFFF) | (ReadIpuBits(self, 1) << 20);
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

u32 ReadIpuBits(MpegDecoder* self, s32 count);
void SkipIpuBits(MpegDecoder* self, u32 count);

// Skips bytes of extra information while the bit before each is set.
void SkipExtraInformation(MpegDecoder* self)
{
    while (ReadIpuBits(self, 1))
        SkipIpuBits(self, 8);
}

// Adds the picture header's temporal reference to the group of pictures' base to get the picture's
// order number, raised to the highest seen.
s32 UpdatePictureOrder(MpegDecoder* self, s32 temporalReference)
{
    s32 lim = 0;
    s32 neg = 0;
    if (self->pictureType != 3 && temporalReference != 0) {
        if (temporalReference < 0) {
            neg = (u32)self->gopStart < 1;
        }
        self->gopStart = 0;
        lim = temporalReference;
    }
    s32 order = self->orderBase + temporalReference;
    self->pictureOrder = order;
    if (neg && lim >= temporalReference) {
        self->pictureOrder = order + 0x400;
    }
    s32 highest = self->maxOrder;
    if (highest < self->pictureOrder) {
        highest = self->pictureOrder;
    }
    self->maxOrder = highest;
    return highest;
}

u32 ReadIpuBits(MpegDecoder* self, s32 count);
void ReadExtensionsAndUserData(MpegDecoder* self);

// Reads a group of pictures header: its time code, closed and broken flags.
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

u32 ReadIpuBits(MpegDecoder* self, s32 count);
void WaitIpuCommandDone(MpegDecoder *self);
void SendIpuCommand(MpegDecoder* self, u32 command);

// Reads the quantiser matrix extension's four load flags, loading the intra and non-intra matrices
// with the IPU's commands and reporting the chroma matrices as unsupported.
void ReadQuantiserMatrixExtension(MpegDecoder *self)
{
    s32 load;

    load = ReadIpuBits(self, 1);
    self->loadIntraMatrix = load;
    if (load != 0) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, 0x50000000);
        WaitIpuCommandDone(self);
    }
    load = ReadIpuBits(self, 1);
    self->loadNonIntraMatrix = load;
    if (load != 0) {
        WaitIpuCommandDone(self);
        SendIpuCommand(self, 0x58000000);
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

u32 ReadIpuBits(MpegDecoder* self, s32 count);

// Reads the picture display extension's offsets, one to three pairs of a 16-bit horizontal and
// vertical offset by the picture structure and flags.
void ReadPictureDisplayExtension(MpegDecoder* self)
{
    s32 offsetCount;
    s32 i;
    if (self->progressiveSequence != 0) {
        if (self->repeatFirstField != 0) offsetCount = (self->topFieldFirst != 0) ? 3 : 2;
        else offsetCount = 1;
    } else if (self->pictureStructure != 3) {
        offsetCount = 1;
    } else {
        offsetCount = (self->repeatFirstField != 0) ? 3 : 2;
    }
    for (i = 0; i < offsetCount; i++) {
        self->centreHorizontal[i] = ReadIpuBits(self, 0x10);
        ReadIpuBits(self, 1);
        self->centreVertical[i] = ReadIpuBits(self, 0x10);
        ReadIpuBits(self, 1);
    }
}

u32 ReadIpuBits(MpegDecoder* self, s32 count);

// Reads and discards the copyright extension: its flags, identifier and the three numbers of 20 and
// 22 bits.
void ReadCopyrightExtension(MpegDecoder* self)
{
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 8);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 7);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 0x14);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 0x16);
    ReadIpuBits(self, 1);
    ReadIpuBits(self, 0x16);
}

s32 DecodeAllMacroblocks(MpegDecoder* self);

// Picks the output picture by the picture structure (reporting "odd number of field pictures" or
// "unknown picture sutructure") and decodes its macroblocks with DecodeAllMacroblocks.
s32 DecodePictureData(MpegDecoder* self)
{
    MpegPicture* picture;
    s32 decoded;
    s32 structure = self->pictureStructure;
    if (structure == 3 && self->secondField != 0) {
        ReportMpegError(self, (const char*)((u8*)"odd number of field pictures"));
        self->secondField = 0;
        structure = self->pictureStructure;
    }
    switch (structure) {
    case 3:
        picture = self->pictures[2];
        break;
    case 1:
        picture = self->pictures[6];
        break;
    case 2:
        picture = self->pictures[10];
        break;
    default:
        picture = self->pictures[2];
        ReportMpegError(self, (const char*)((u8*)"unknown picture sutructure"));
        break;
    }
    decoded = DecodeAllMacroblocks(self);
    if (decoded != 0) {
        picture->decoded = 1;
    }
    return decoded;
}

void OutputFramePicture(MpegDecoder* self, MpegPicture* picture, s32 count);
void OutputFieldPicturePair(MpegDecoder* self, MpegPicture* first, MpegPicture* second, s32 count);

// When its flag is set, outputs the current picture by its structure with OutputFramePicture or
// OutputFieldPicturePair, then moves a pending state of 1 on to 2.
void OutputPictureIfDecoded(MpegDecoder* self, s32 count, s32 flag)
{
    s32 number = count;
    if (flag != 0) {
        if (self->pictureStructure == 3) {
            MpegPicture* first;
            if (self->pictureType == 3) {
                first = self->pictures[3];
            } else {
                first = self->pictures[0];
            }
            OutputFramePicture(self, first, number - 1);
        } else {
            MpegPicture* first;
            MpegPicture* second;
            if (self->pictureType == 3) {
                first = self->pictures[7];
                second = self->pictures[11];
            } else {
                first = self->pictures[4];
                second = self->pictures[8];
            }
            number = number - 1;
            OutputFieldPicturePair(self, first, second, number);
        }
    }
    if (self->overridePhase == 1) {
        self->overridePhase = 2;
    }
}

// Chooses and rotates the picture buffers for the current picture, fills the chosen buffer's record
// from the header's fields and returns whether the references it needs are decoded.
s32 SelectPictureBuffer(MpegDecoder* self, s32 flag)
{
    MpegPicture* current = 0;
    s32 ok = 0;
    s32 lim = self->pictureStructure == 3 ? 2 : 4;

    if (self->pictureType == 3) {
        self->pictures[2] = self->pictures[3];
        self->pictures[6] = self->pictures[7];
        self->pictures[10] = self->pictures[11];
        if (self->pictureCount[0] + self->pictureCount[1] >= lim) {
            self->fE8 = 0;
            self->brokenLink = 0;
            self->closedGop = 0;
        }
        if ((self->fE8 || self->brokenLink) && !self->closedGop) {
            self->pictures[0]->decoded = 0;
            self->pictures[4]->decoded = 0;
            self->pictures[8]->decoded = 0;
        }
        self->fE8 = 0;
        self->brokenLink = 0;
        if (self->pictureStructure == 3) {
            if ((self->pictures[0]->decoded == 1 || self->closedGop) && self->pictures[1]->decoded == 1) ok = 1;
        } else {
            if (((self->pictures[4]->decoded == 1 && self->pictures[8]->decoded == 1) || self->closedGop) && self->pictures[5]->decoded == 1 && self->pictures[9]->decoded == 1) ok = 1;
        }
    } else {
        if (flag == 0) {
            MpegPicture* swap;
            swap = self->pictures[0]; self->pictures[0] = self->pictures[1]; self->pictures[1] = swap;
            swap = self->pictures[4]; self->pictures[4] = self->pictures[5]; self->pictures[5] = swap;
            swap = self->pictures[8]; self->pictures[8] = self->pictures[9]; self->pictures[9] = swap;
        }
        self->pictures[2] = self->pictures[1];
        self->pictures[6] = self->pictures[5];
        self->pictures[10] = self->pictures[9];
        if (self->pictureStructure == 3) {
            if (self->pictureType != 2 || self->pictures[0]->decoded == 1) ok = 1;
        } else {
            MpegPicture* reference = self->pictureStructure == 1 ? self->pictures[9] : self->pictures[5];
            if (self->pictureType != 2) ok = 1;
            else if ((flag && reference->decoded == 1) || (self->pictures[4]->decoded == 1 && self->pictures[8]->decoded == 1)) ok = 1;
        }
    }

    switch (self->pictureStructure) {
    case 2: current = self->pictures[10]; break;
    case 1: current = self->pictures[6]; break;
    case 3: current = self->pictures[2]; break;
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

// Checks that the caller's output buffer is big enough for the picture, reporting "Too small
// buffer size for %dx%d picture" when it is not.
s32 CheckPictureBufferSize(MpegDecoder *self, MpegPicture *picture)
{
    char message[0x100];
    s32 flag;
    if (self->outputHeight != 0)
        flag = self->outputWidth >= picture->width && self->outputHeight >= picture->height;
    else
        flag = self->outputMacroblocks >= picture->mbWidth * picture->mbHeight;
    if (flag == 0) {
        FormatToString(message, "Too small buffer size for %dx%d picture\n", picture->width, picture->height);
        ReportMpegError(self, message);
    }
    return flag;
}

// Copies a picture to the output buffer row by row, each through DMA channel 8 into the scratchpad
// and channel 9 back out, one or two passes by the picture's structure.
void CopyPictureThroughScratchpad(MpegDecoder* self, MpegPicture* picture)
{
    s32 passes;
    u32 src = picture->address & 0x0FFFFFFF;
    u32 dst = self->outputBuffer & 0x0FFFFFFF;
    s32 srcStride;
    s32 dstStride;
    s32 qwc;
    s32 pass;
    s32 i;
    u32 to;

    if (self->pictureStructure == 3 || self->outputHeight == 0) {
        srcStride = picture->mbHeight * 0x180;
        qwc = srcStride >> 4;
        if (self->outputHeight != 0)
            dstStride = (self->outputHeight >> 4) * 0x180;
        else
            dstStride = srcStride;
        passes = 1;
    } else {
        dstStride = (self->outputHeight >> 4) * 0xC0;
        srcStride = (picture->mbHeight >> 1) * 0x180;
        passes = 2;
        qwc = srcStride >> 4;
    }
    for (pass = 0; pass < passes; pass++) {
        to = dst;
        for (i = 0; i < picture->mbWidth; i++) {
            DisableInterrupts();
            *(volatile u32*)0x1000D480 = 0;
            *(volatile u32*)0x1000D410 = src;
            *(volatile u32*)0x1000D420 = qwc;
            *(volatile u32*)0x1000D400 = 0x101;
            EnableInterrupts();
            while (*(volatile u32*)0x1000D400 & 0x100) {
            }
            DisableInterrupts();
            *(volatile u32*)0x1000D080 = 0;
            *(volatile u32*)0x1000D010 = to;
            *(volatile u32*)0x1000D020 = qwc;
            *(volatile u32*)0x1000D000 = 0x100;
            EnableInterrupts();
            while (*(volatile u32*)0x1000D000 & 0x100) {
            }
            while (*(volatile u32*)0x1000D020 != 0) {
            }
            to += dstStride;
            src += srcStride;
        }
        dst += self->outputMacroblocks * 0xC0;
    }
}

// Sets the state's mode word to 2, copies the current picture number to the output number and sets
// the flag at +0x820 that ends the picture loop.
s32 SignalPictureReady(MpegDecoder* self)
{
    s32 value;
    s32 result = 1;
    if (self->phase == 2) {
        goto done;
    }
    value = self->pictureNumber;
    self->phase = 2;
    self->firstPictureNumber = value;
done:
    self->pictureReady = result;
    return result;
}

extern "C" s64 MultiplySigned64(s64 u, s64 v);

// Works out an output picture's timestamp and flags from its record and the decoder's running
// timestamps.
void FillPictureOutputInfo(MpegDecoder* self, MpegPicture* picture, s64* pts, s64* dts, s64* flags)
{
    s32 units;
    s32 extraTick;
    s32 oddUnits;
    s32 halfTicks;
    s32 lastPts;
    s64 value;
    s64 lastUnits;

    if (self->f70 != 0) {
        value = picture->pts;
        if (value >= 0) {
            *pts = value;
        } else {
            lastPts = self->lastPts;
            if (lastPts < 0) {
                *pts = value;
            } else {
                lastUnits = self->lastFieldUnits;
                units = (s32)lastUnits;
                oddUnits = units & 1;
                value = MultiplySigned64(oddUnits, self->frameDuration & 1);
                halfTicks = self->halfTickCount;
                value = MultiplySigned64(value, halfTicks & 1);
                extraTick = (s32)value;
                *pts = (s64)(lastPts + ((s32)(MultiplySigned64(self->frameDuration, units) >> 1) + extraTick));
                if (MultiplySigned64(oddUnits, self->frameDuration & 1)) {
                    self->halfTickCount = halfTicks + 1;
                }
            }
        }
    } else {
        *pts = picture->pts;
    }
    if (self->overridePhase == 2) {
        if (self->overridePts >= 0) {
            *pts = self->overridePts;
            self->overridePhase = 0;
            self->overridePts = -1;
        }
    }
    *dts = picture->dts;
    *flags = ((s64)picture->progressiveSequence << 8) | (picture->pictureType | ((s64)picture->progressiveFrame << 7) | ((s64)picture->topFieldFirst << 6) | ((s64)picture->repeatFirstField << 5) | ((s64)picture->pictureStructure << 3));
}

// A picture's display length in fields by its output flags' bits 5 to 8 (repeat first field, top
// field first, progressive frame, progressive sequence), which OutputFramePicture reads.
u32 g_displayFieldCounts[16] = { 0x2, 0x0, 0x2, 0x0, 0x2, 0x3, 0x2, 0x3, 0x0, 0x0, 0x0, 0x0, 0x2, 0x4, 0x0, 0x6 };
u32 D_0027B0A8[2] = { 0 };

void FillPictureOutputInfo(MpegDecoder* self, MpegPicture* picture, s64* pts, s64* dts, s64* flags);
s32 CheckPictureBufferSize(MpegDecoder *self, MpegPicture *picture);
void ConvertPictureColours(MpegDecoder* self, MpegPicture* picture);
void CopyPictureThroughScratchpad(MpegDecoder* self, MpegPicture* picture);
s32 SignalPictureReady(MpegDecoder* self);

// Outputs a frame picture: fills its timestamp and flags, checks the buffer size and, when the
// picture is decoded, copies or converts it to the output and signals it.
void OutputFramePicture(MpegDecoder* self, MpegPicture* picture, s32 count)
{
    FillPictureOutputInfo(self, picture, &self->handle->info[0].pts, &self->handle->info[0].dts, &self->handle->info[0].flags);
    MpegHandle* handle = self->handle;
    u32 idx = (u32)(handle->info[0].flags >> 5) & 0xF;
    self->lastPts = (s32)handle->info[0].pts;
    self->lastFieldUnits = g_displayFieldCounts[idx];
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

// Outputs a pair of field pictures in the order the picture structure gives, fills the timestamps
// and flags, and converts or copies the interleaved fields to the output.
void OutputFieldPicturePair(MpegDecoder* self, MpegPicture* first, MpegPicture* second, s32 count)
{
    MpegPicture* earlier;
    MpegPicture* later;
    s32 topFirstFlag = 0;
    if (self->pictureStructure == 2) {
        earlier = first;
        later = second;
        topFirstFlag = 0x40;
    } else {
        earlier = second;
        later = first;
    }
    (void)FillPictureOutputInfo(self, earlier, &self->handle->info[0].pts, &self->handle->info[0].dts, &self->handle->info[0].flags);
    self->lastPts = (s32)self->handle->info[0].pts;
    self->lastFieldUnits = 1;
    (void)FillPictureOutputInfo(self, later, &self->handle->info[1].pts, &self->handle->info[1].dts, &self->handle->info[1].flags);
    self->lastPts = (s32)self->handle->info[1].pts;
    self->lastFieldUnits = 1;
    MpegHandle* handle = self->handle;
    u64 flags0 = handle->info[0].flags | (s64)topFirstFlag;
    s32 displayWidth = earlier->displayWidth;
    u64 flags1 = handle->info[1].flags | (s64)topFirstFlag;
    self->outputDisplayWidth = displayWidth;
    handle->info[0].flags = flags0;
    s32 displayHeight = earlier->displayHeight;
    handle->info[1].flags = flags1;
    self->outputDisplayHeight = displayHeight;
    self->outputCentreHorizontal[0] = earlier->centreHorizontal[0];
    self->outputCentreHorizontal[1] = later->centreHorizontal[1];
    self->outputCentreVertical[0] = earlier->centreVertical[0];
    self->outputCentreVertical[1] = later->centreVertical[1];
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

extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);

// The decoder's two macroblocks as the DMA chain reads them: the addresses their predictions fetch
// from as numbers, where MpegMacroblock holds them as pointers (a pointer is what the prediction's
// code wants, and a number what the chain's).
struct MacroblockAddresses {
    u32 work;               // 0x00
    u8 pad04[4];
    u32 src0[4];            // 0x08
    u32 src1[4];            // 0x18
    u8 pad28[0x12C - 0x28];
    s32 count;              // 0x12C
    u8 pad130[0x140 - 0x130];
};

struct ChainView {
    u8 pad000[0x590];
    MacroblockAddresses macroblock[2];  // 0x590
    u8 pad810[0x810 - 0x590 - 2 * 0x140];
    s32 current;            // 0x810
};

// Builds the DMA chain of the current picture's blocks in uncached memory (two REF tags a
// block, the last REFE) and starts it on channel 9 (to the scratchpad): its address, its tag
// and the channel's control word, with interrupts disabled.
void StartBlockChainToScratchpad(MpegDecoder* decoder)
{
    ChainView* self = (ChainView*)decoder;
    u64* tag = (u64*)(((u32)g_blockChainTags & 0x0FFFFFFF) | 0x20000000);
    s32 blockCount = self->macroblock[self->current].count;
    for (s32 i = 0; i < blockCount; i++) {
        u64 first = (u64)(self->macroblock[self->current].src0[i] & 0x0FFFFFFF) << 32;
        u64 second = (u64)(self->macroblock[self->current].src1[i] & 0x0FFFFFFF) << 32;
        u64 id = (i == blockCount - 1) ? 0 : 3;
        tag[0] = first | 0x30000030;
        tag[2] = second | (id << 28) | 0x30;
        tag += 4;
    }
    DisableInterrupts();
    Sync();
    *(volatile u32*)0x1000D480 = self->macroblock[self->current].work;
    *(volatile u32*)0x1000D430 = (u32)g_blockChainTags;
    *(volatile u32*)0x1000D420 = 0;
    *(volatile u32*)0x1000D400 = 0x105;
    EnableInterrupts();
}

// With interrupts disabled, starts the IPU's output DMA channel 3 towards an address for a number
// of bytes.
void StartIpuOutputDma(u32 address, s32 size)
{
    DisableInterrupts();
    *(volatile u32*)0x1000B010 = (address & 0xFFFFFFF) | 0x80000000;
    *(volatile u32*)0x1000B020 = size >> 4;
    *(volatile u32*)0x1000B000 = 0x100;
    EnableInterrupts();
}

void SendIpuCommand(MpegDecoder* self, u32 command);

// Converts a small picture's colours: starts the IPU's output DMA, sends the convert command and
// runs the callback of kind 4, then waits for both to end.
void ConvertSmallPictureColours(MpegDecoder* self, u32 output, u32 macroblocks)
{
    MpegSignal signal;
    while (*(volatile s32*)0x10002010 < 0) { }
    (void)DisableInterrupts();
    *(volatile u32*)0x1000B010 = output & 0x0FFFFFFF;
    *(volatile u32*)0x1000B020 = macroblocks << 6;
    *(volatile u32*)0x1000B000 = 0x100;
    (void)EnableInterrupts();
    SendIpuCommand(self, macroblocks | 0x70000000);
    signal.kind = 4;
    RunMpegCallback(self->handle, &signal);
    while ((*(volatile u32*)0x1000B000 >> 8) & 1) { }
    while (*(volatile s32*)0x10002010 < 0) { }
}

// The record of a decode's input transfer in chunks of 0x3FF quadwords (ConvertLargePictureColours fills it).
struct ColourOutputTransfer {
    volatile s32 done;      // 0x00: the chunks done
    s32 error;              // 0x04: set when the IPU was still busy
    s32 size;               // 0x08: the quadwords left
    s32 addr;               // 0x0C: the next chunk's address
    s32 total;              // 0x10: the chunks in all
};

// The DMA handler of the IPU's input channel: after each chunk, starts the next one (the last
// with what is left), or marks an error when the channel was still busy; then ends the handler.
s32 ContinueColourConversionOutput(s32 channel, void* context)
{
    ColourOutputTransfer* transfer = (ColourOutputTransfer*)context;
    *(volatile u32*)0x1000E010 = 8;
    transfer->done++;
    if (*(volatile u32*)0x1000B020 != 0 || (*(volatile u32*)0x1000B000 & 0x100)) {
        transfer->error = 1;
        return 0;
    }
    s32 last = transfer->total - 1;
    if (transfer->done < last) {
        DisableInterrupts();
        *(volatile u32*)0x1000B010 = transfer->addr;
        *(volatile u32*)0x1000B020 = 0xFFC0;
        *(volatile u32*)0x1000B000 = 0x100;
        EnableInterrupts();
        *(volatile u32*)0x10002000 = 0x700003FF;
        transfer->addr = (transfer->addr + 0xFFC00) & 0xFFFFFFF;
    } else if (transfer->done == last) {
        transfer->size = transfer->size - transfer->done * 0x3FF;
        DisableInterrupts();
        *(volatile u32*)0x1000B010 = transfer->addr;
        *(volatile u32*)0x1000B020 = transfer->size << 6;
        *(volatile u32*)0x1000B000 = 0x100;
        EnableInterrupts();
        *(volatile u32*)0x10002000 = transfer->size | 0x70000000;
    }
    SyncAndEnableInterrupts();
    return 0;
}

s32 AddDmaHandlerAlt(s32 channel, s32 (*handler)(s32, void*), s32 next, void* arg);
s32 RemoveDmaHandler(s32 channel, s32 id);
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
s32 ContinueColourConversionOutput(s32 channel, void* context);

// Converts a large picture's colours in chunks: installs ContinueColourConversionOutput on channel
// 3, starts the first chunk, runs the callback of kind 4 and waits for the chunks, reporting "CSC
// handler error" on failure.
void ConvertLargePictureColours(MpegDecoder* self, s32 addr, s32 size)
{
    s32 chunk = 0x3FF;
    MpegSignal msg;
    ColourOutputTransfer xfer;
    xfer.total = size / chunk + 1;
    xfer.addr = (addr + 0xFFC00) & 0xFFFFFFF;
    xfer.size = size;
    xfer.error = 0;
    xfer.done = 0;
    while (*(volatile s32*)0x10002010 < 0) {
    }
    s32 id = AddDmaHandlerAlt(3, ContinueColourConversionOutput, 0, &xfer);
    *(volatile u32*)0x1000E010 = 8;
    EnableDmaInterrupt(3);
    DisableInterrupts();
    *(volatile u32*)0x1000B010 = addr & 0xFFFFFFF;
    *(volatile u32*)0x1000B020 = chunk << 6;
    *(volatile u32*)0x1000B000 = 0x100;
    EnableInterrupts();
    *(volatile u32*)0x10002000 = chunk | 0x70000000;
    msg.kind = 4;
    RunMpegCallback(self->handle, &msg);
    while (xfer.done < xfer.total) {
    }
    if (xfer.error != 0) {
        ReportMpegError(self, (const char*)((u8*)"CSC handler error\n"));
    }
    while (*(volatile s32*)0x10002010 < 0) {
    }
    DisableDmaInterrupt(3);
    RemoveDmaHandler(3, id);
}

// What is left of the colour conversion's input to send: its size and where it continues.
struct PendingInput { u32 size; u32 addr; };

extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);

// The DMA handler of the colour conversion's input channel: starts the next chunk of up to 0xFFFF
// quadwords to the IPU and ends with 1 when none is left.
s32 ContinueColourConversionInput(s32 unusedChannel, PendingInput* pending)
{
    *(volatile u32*)0x1000E010 = 0x10;
    if (pending->size == 0) {
        return 1;
    }
    u32 max = 0xFFFF;
    if (pending->size > max) {
        (void)DisableInterrupts();
        *(volatile u32*)0x1000B410 = pending->addr;
        *(volatile u32*)0x1000B420 = max;
        *(volatile u32*)0x1000B400 = 0x101;
        (void)EnableInterrupts();
        pending->size = pending->size - max;
        pending->addr = (pending->addr + 0xFFFF0) & 0xFFFFFFF;
    } else {
        (void)DisableInterrupts();
        *(volatile u32*)0x1000B410 = pending->addr;
        *(volatile u32*)0x1000B420 = pending->size;
        *(volatile u32*)0x1000B400 = 0x101;
        (void)EnableInterrupts();
        pending->size = 0;
    }
    return 0;
}

extern u8 g_frameInfoObject0[], g_frameInfoObject1[], g_frameInfoObject2[], g_frameInfoObject3[], g_frameInfoObject4[], g_frameInfoObject5[];

s32 AddDmaHandlerAlt(s32 channel, s32 (*handler)(s32, void*), s32 next, void* arg);
s32 RemoveDmaHandler(s32 channel, s32 id);
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
s32 ContinueColourConversionInput(s32 unusedChannel, PendingInput* pending);
void SendIpuCommand(MpegDecoder* self, u32 command);
void ConvertSmallPictureColours(MpegDecoder* self, u32 output, u32 macroblocks);
void ConvertLargePictureColours(MpegDecoder* self, s32 addr, s32 size);

// Converts a decoded picture's colours with the IPU by DMA, through interrupt handlers for large
// pictures.
void ConvertPictureColours(MpegDecoder* self, MpegPicture* picture)
{
    MpegSignal msg;
    PendingInput xfer;
    s32 count = picture->mbWidth * picture->mbHeight;
    msg.kind = 2;
    RunMpegCallback(self->handle, &msg);
    if ((*(volatile u32*)0x10002010 & 0x4000) != 0) {
        *(volatile u32*)0x10002010 = 0x40000000;
    }
    s32 small = count < 0x400;
    while (*(volatile s32*)0x10002010 < 0) {
    }
    SendIpuCommand(self, 0);
    u32 addr = picture->address;
    while (*(volatile s32*)0x10002010 < 0) {
    }
    u32 chunk = 0xFFFF;
    xfer.size = count * 0x18;
    xfer.addr = addr & 0xFFFFFFF;
    if (xfer.size > chunk) {
        s32 id = AddDmaHandlerAlt(4, (s32 (*)(s32, void*))ContinueColourConversionInput, 0, &xfer);
        *(volatile u32*)0x1000E010 = 0x10;
        EnableDmaInterrupt(4);
        (void)DisableInterrupts();
        *(volatile u32*)0x1000B410 = xfer.addr;
        *(volatile u32*)0x1000B420 = chunk;
        *(volatile u32*)0x1000B400 = 0x101;
        (void)EnableInterrupts();
        xfer.addr = (xfer.addr + 0xFFFF0) & 0xFFFFFFF;
        xfer.size = xfer.size - chunk;
        if (small) {
            ConvertSmallPictureColours(self, self->outputBuffer, count);
        } else {
            ConvertLargePictureColours(self, self->outputBuffer, count);
        }
        DisableDmaInterrupt(4);
        RemoveDmaHandler(4, id);
    } else {
        (void)DisableInterrupts();
        *(volatile u32*)0x1000B410 = picture->address & 0xFFFFFFF;
        *(volatile u32*)0x1000B420 = xfer.size;
        *(volatile u32*)0x1000B400 = 0x101;
        (void)EnableInterrupts();
        xfer.size = 0;
        if (small) {
            ConvertSmallPictureColours(self, self->outputBuffer, count);
        } else {
            ConvertLargePictureColours(self, self->outputBuffer, count);
        }
    }
    msg.kind = 3;
    RunMpegCallback(self->handle, &msg);
}
