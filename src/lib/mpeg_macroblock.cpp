// SPDX-License-Identifier: CC0-1.0
// The MPEG library's macroblock layer, from 0x20C1A0 to
// 0x20D138, built whole (config/us/files.tsv): the decoding of a macroblock's modes and motion
// vectors (PrepareMacroblockPrediction, ComputeMotionVectors, ComputeDualPrimeVectors's prediction set-up), the prediction that
// calls the hand-written routines of src/lib/mpeg_motion_compensation.cpp through the two tables of
// this file's .data (PredictMacroblock), and the residual's addition (AddMacroblockResiduals). Its start is the
// 16-byte boundary after RestoreMpegDmaState's padding (two more words of nops than 8-byte alignment
// explains), its end the hand-written object. Its .rodata is its messages. Written for this project
// from retail's code.
#include "common.h"
#include "asm_func.h"
#include "ee_registers.h"
#include "mpeg_decoder.h"
#include "functions/mpeg_decoder.h"
#include "functions/mpeg_ipu_decode.h"

// The hand-written prediction routines (src/lib/mpeg_motion_compensation.cpp), by kind of motion:
// whole pixel and half pixel.
void FetchLumaBlock(MpegBlockPart*);
void FetchChromaBlock(MpegBlockPart*);
void FetchLumaBlockHalfVertical(MpegBlockPart*);
void FetchChromaBlockHalfVertical(MpegBlockPart*);
void FetchLumaBlockHalfHorizontal(MpegBlockPart*);
void FetchChromaBlockHalfHorizontal(MpegBlockPart*);
void FetchLumaBlockHalfBoth(MpegBlockPart*);
void FetchChromaBlockHalfBoth(MpegBlockPart*);
void BlendLumaBlock(MpegBlockPart*);
void BlendChromaBlock(MpegBlockPart*);
void BlendLumaBlockHalfVertical(MpegBlockPart*);
void BlendChromaBlockHalfVertical(MpegBlockPart*);
void BlendLumaBlockHalfHorizontal(MpegBlockPart*);
void BlendChromaBlockHalfHorizontal(MpegBlockPart*);
void BlendLumaBlockHalfBoth(MpegBlockPart*);
void BlendChromaBlockHalfBoth(MpegBlockPart*);
// The hand-written residual routines of the same file.
void ClampMacroblock(s32 destination, u32 buffer);
void AddAndClampMacroblock(s32 destination, u32 scratch, u32 output);

// This file's functions, called before their definitions.
void ComputeMotionVectors(MpegDecoder* self, s32 x, s32 y, s32 flags, s32 type, MpegMotionVector* vec, s32* sel, s32* base);
void PredictMacroblock(MpegDecoder* self, MpegPicture* src, s32 srcField, s32 dstField, s32 dstY, s32 height, s32 x, s32 y, s32 dx, s32 dy, s32 half, s32 average);

MpegBlockFn g_lumaBlockFunctions[8] = { FetchLumaBlock, FetchLumaBlockHalfVertical, FetchLumaBlockHalfHorizontal, FetchLumaBlockHalfBoth, BlendLumaBlock, BlendLumaBlockHalfVertical, BlendLumaBlockHalfHorizontal, BlendLumaBlockHalfBoth };
MpegBlockFn g_chromaBlockFunctions[8] = { FetchChromaBlock, FetchChromaBlockHalfVertical, FetchChromaBlockHalfHorizontal, FetchChromaBlockHalfBoth, BlendChromaBlock, BlendChromaBlockHalfVertical, BlendChromaBlockHalfHorizontal, BlendChromaBlockHalfBoth };

// A macroblock's type bits (the MPEG-2 macroblock_type, as the IPU decodes it).
#define MPEG_MB_INTRA 0x1               // no prediction
#define MPEG_MB_PATTERN 0x2             // a coded block pattern follows
#define MPEG_MB_MOTION_BACKWARD 0x4     // predicted from the newer reference
#define MPEG_MB_MOTION_FORWARD 0x8      // predicted from the older reference

// A macroblock's motion type (MPEG-2 frame_motion_type / field_motion_type).
enum MpegMotionType {
    MPEG_MOTION_FIELD = 1,              // field prediction
    MPEG_MOTION_FRAME_OR_16X8 = 2,      // frame prediction (frame pictures), 16x8 (field pictures)
    MPEG_MOTION_DUAL_PRIME = 3
};

// A macroblock's size in the picture buffers: 16x16 luma and two 8x8 chroma bytes.
#define MPEG_MACROBLOCK_BYTES 0x180
// A prediction's room in the macroblock's work buffer: the reference macroblock and the one below
// it (PREDICTION_COLUMN_BYTES), from its column and then the next.
#define PREDICTION_COLUMN_BYTES (2 * MPEG_MACROBLOCK_BYTES)
#define PREDICTION_WORK_BYTES (2 * PREDICTION_COLUMN_BYTES)
// Where a macroblock's chroma starts: after its 16x16 luma bytes in a picture macroblock, after
// its 16x16 16-bit luma samples in the scratchpad destination.
#define MACROBLOCK_CHROMA_OFFSET 0x100
#define SCRATCH_CHROMA_OFFSET 0x200

// For macroblock index, checks its motion type (reporting "Invalid modion type -- ignored" outside
// 1 to 3), computes its motion vectors and prediction and waits for the DMA channel to the
// scratchpad before starting the next block chain there; then records the macroblock's kind and
// where its decoded pixels go.
// (A local pointer to the current macroblock was tried and changes the code.)
s32 PrepareMacroblockPrediction(MpegDecoder* self, s32 index, s32 mode, s32 flags, s32 motionType, MpegMotionVector* vec,
                                s32* sel, s32* base)
{
    s32 intra = flags & MPEG_MB_INTRA;
    s32 row = index / self->mbWidth;
    s32 column = index % self->mbWidth;
    s32 pixelX = column << 4;
    s32 pixelY = row << 4;

    // An intra macroblock has no prediction; any other sets up its prediction and starts the
    // reference blocks' transfer to the scratchpad.
    if (intra) {
        while ((EE_REGISTER(DMA_TO_SPR_CHCR) >> DMA_CHCR_STR_SHIFT) & 1) {
        }
        self->macroblock[self->currentMacroblock].coded = 0;
    } else {
        if ((u32)(motionType - MPEG_MOTION_FIELD) >= 3) {
            ReportMpegErrorFormat(self, "Invalid modion type -- ignored(%d)", motionType);
            self->errored = 1;
            return 0;
        }
        ComputeMotionVectors(self, pixelX, pixelY, flags, motionType, vec, sel, base);
        while ((EE_REGISTER(DMA_TO_SPR_CHCR) >> DMA_CHCR_STR_SHIFT) & 1) {
        }
        StartBlockChainToScratchpad(self);
        self->macroblock[self->currentMacroblock].coded = 1;
    }
    if (mode == 1 && (flags & MPEG_MB_PATTERN)) {
        self->macroblock[self->currentMacroblock].f134 = mode;
    } else {
        self->macroblock[self->currentMacroblock].f134 = 0;
    }
    self->macroblock[self->currentMacroblock].intra = intra;
    // The destination: the macroblock's bytes in the frame picture or the field being decoded,
    // macroblocks stored column by column.
    if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
        MpegPicture* frame = self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_CURRENT];
        self->macroblock[self->currentMacroblock].destination = frame->address + (column * frame->mbHeight + row) * MPEG_MACROBLOCK_BYTES;
    } else {
        MpegPicture* field = self->pictureStructure == MPEG_STRUCTURE_BOTTOM_FIELD
                                 ? self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_CURRENT]
                                 : self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_CURRENT];
        self->macroblock[self->currentMacroblock].destination = field->address + (column * field->mbHeight + row) * MPEG_MACROBLOCK_BYTES;
    }
    return 1;
}

// Works out a macroblock's predictions from its position, type bits, motion type, vectors (vec[0]
// and vec[2] forward for the first and second field or half, vec[1] and vec[3] backward) and field
// selections (sel, laid out the same) and queues each through PredictMacroblock;
// PrepareMacroblockPrediction calls it.
void ComputeMotionVectors(MpegDecoder* self, s32 x, s32 y, s32 flags, s32 type, MpegMotionVector* vec,
                   s32* sel, s32* base)
{
    s32 dual[4];
    MpegPicture* refs[2][2];  // [older or newer reference slot][top or bottom field]
    s32 bottom;
    // Two roles, as in retail's one register (passing a literal 1 for the first was tried and
    // changes the code): in frame pictures 1 means field rows (PredictMacroblock's half); in field
    // pictures 1 takes the newer slot, which holds the frame's own first field.
    s32 fieldSelect = 1;
    s32 average = 0;
    s32 forward;

    self->macroblock[self->currentMacroblock].count = 0;
    forward = flags & MPEG_MB_MOTION_FORWARD;
    // Forward prediction; a P picture's macroblock without a forward vector predicts from the
    // same place in the reference.
    if (forward || self->pictureType == MPEG_PICTURE_P) {
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            // Frame picture: frame motion, field motion (each field from the reference field it
            // selects) or dual prime (each field averaged with its opposite-parity prediction).
            if (type == MPEG_MOTION_FRAME_OR_16X8 || !forward) {
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], 0, 0, 0, 16, x, y, vec[0].x, vec[0].y, 0, 0);
            } else if (type == MPEG_MOTION_FIELD) {
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], sel[0], 0, 0, 8, x, y, vec[0].x, vec[0].y >> 1,
                              type, 0);
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], sel[2], 1, 0, 8, x, y, vec[2].x, vec[2].y >> 1,
                              type, 0);
            } else if (type == MPEG_MOTION_DUAL_PRIME) {
                ComputeDualPrimeVectors(self, dual, base, vec[0].x, vec[0].y >> 1);
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], 0, 0, 0, 8, x, y, vec[0].x, vec[0].y >> 1, fieldSelect, 0);
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], 1, 0, 0, 8, x, y, dual[0], dual[1], fieldSelect, 1);
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], 1, 1, 0, 8, x, y, vec[0].x, vec[0].y >> 1, fieldSelect, 0);
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_OLDER_REFERENCE], 0, 1, 0, 8, x, y, dual[2], dual[3], fieldSelect, 1);
            } else {
                ReportMpegErrorFormat(self, "(a) invalid motion_type(%d)-0", type);
            }
        } else {
            // Field picture: a P picture's second field may predict from the first field of its
            // own frame, the reference of opposite parity.
            bottom = self->pictureStructure == MPEG_STRUCTURE_BOTTOM_FIELD;
            refs[0][0] = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_OLDER_REFERENCE];
            refs[0][1] = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_OLDER_REFERENCE];
            refs[1][0] = self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE];
            refs[1][1] = self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE];
            if (self->pictureType == MPEG_PICTURE_P && self->secondField != 0 && bottom != sel[0])
                fieldSelect = 1;
            else
                fieldSelect = 0;
            if (type == MPEG_MOTION_FIELD || !forward) {
                PredictMacroblock(self, refs[fieldSelect][sel[0]], 0, 0, 0, 16, x, y, vec[0].x, vec[0].y, 0,
                              0);
            } else if (type == MPEG_MOTION_FRAME_OR_16X8) {
                PredictMacroblock(self, refs[fieldSelect][sel[0]], 0, 0, 0, 8, x, y, vec[0].x, vec[0].y, 0,
                              0);
                fieldSelect = 0;
                if (self->pictureType == MPEG_PICTURE_P && self->secondField != 0 && bottom != sel[2])
                    fieldSelect = 1;
                PredictMacroblock(self, refs[fieldSelect][sel[2]], 0, 0, 8, 8, x, y, vec[2].x, vec[2].y, 0,
                              0);
            } else if (type == MPEG_MOTION_DUAL_PRIME) {
                fieldSelect = 0;
                if (self->secondField != 0)
                    fieldSelect = 1;
                ComputeDualPrimeVectors(self, dual, base, vec[0].x, vec[0].y);
                PredictMacroblock(self, refs[0][bottom], 0, 0, 0, 16, x, y, vec[0].x, vec[0].y, 0, 0);
                PredictMacroblock(self, refs[fieldSelect][!bottom], 0, 0, 0, 16, x, y, dual[0], dual[1],
                              0, 1);
            } else {
                ReportMpegErrorFormat(self, "(b) invalid motion_type(%d)-1", type);
            }
        }
        average = 1;
    }

    // Backward prediction, averaged with the forward one when both are present.
    if (flags & MPEG_MB_MOTION_BACKWARD) {
        if (self->pictureStructure == MPEG_STRUCTURE_FRAME) {
            fieldSelect = 1;
            if (type == MPEG_MOTION_FRAME_OR_16X8) {
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE], 0, 0, 0, 16, x, y, vec[1].x, vec[1].y, 0, average);
            } else {
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE], sel[1], 0, 0, 8, x, y, vec[1].x, vec[1].y >> 1,
                              fieldSelect, average);
                PredictMacroblock(self, self->pictures[MPEG_SLOT_FRAME + MPEG_SLOT_NEWER_REFERENCE], sel[3], 1, 0, 8, x, y, vec[3].x, vec[3].y >> 1,
                              fieldSelect, average);
            }
        } else if (type == MPEG_MOTION_FIELD) {
            PredictMacroblock(self, (sel[1] ? self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE] : self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]), 0, 0, 0, 16, x, y,
                          vec[1].x, vec[1].y, 0, average);
        } else if (type == MPEG_MOTION_FRAME_OR_16X8) {
            PredictMacroblock(self, (sel[1] ? self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE] : self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]), 0, 0, 0, 8, x, y,
                          vec[1].x, vec[1].y, 0, average);
            PredictMacroblock(self, (sel[3] ? self->pictures[MPEG_SLOT_BOTTOM_FIELD + MPEG_SLOT_NEWER_REFERENCE] : self->pictures[MPEG_SLOT_TOP_FIELD + MPEG_SLOT_NEWER_REFERENCE]), 0, 0, 8, 8, x, y,
                          vec[3].x, vec[3].y, 0, average);
        } else {
            ReportMpegErrorFormat(self, "(c) invalid motion_type(%d)-2", type);
        }
    }
}

// Queues one prediction of the current macroblock: height rows (of field rows when half is set)
// from picture src, moved by the vector (dx, dy) in half pixels, into the scratchpad destination's
// rows from dstY (field dstField). Works out, for luma and then chroma, which reference
// macroblocks the rows come from and how many come from the first before the one below, and picks
// the hand-written routines of mpeg_motion_compensation.cpp from g_lumaBlockFunctions and
// g_chromaBlockFunctions by blending (average) and the vector's half-pixel bits.
void PredictMacroblock(MpegDecoder* self, MpegPicture* src, s32 srcField, s32 dstField, s32 dstY, s32 height,
                       s32 x, s32 y, s32 dx, s32 dy, s32 half, s32 average)
{
    u8* dst;
    s32 part;
    MpegBlockPart* luma;
    MpegBlockPart* chroma;
    s32 sourceX, sourceY, blockColumn, blockRow, offsetX, offsetY, firstRows;
    s32 lumaSel, lumaBlock, chromaSel;
    s32 chromaBlockColumn, chromaBlockRow, chromaOffsetX;
    u8* work;
    u8* chromaWork;
    s32 chromaDx, chromaDy, chromaHeight, chromaDstY;
    s32 halfX, halfY;

    dst = (u8*)self->scratchDestination;
    part = self->macroblock[self->currentMacroblock].count;
    luma = &self->macroblock[self->currentMacroblock].lumaPart[part];
    chroma = &self->macroblock[self->currentMacroblock].chromaPart[part];

    // Luma: the source position in whole pixels, the reference macroblock it falls in, and how
    // many rows come from it before the rest come from the macroblock below.
    sourceX = (dx >> 1) + x;
    if (half)
        sourceY = ((dy >> 1) << 1) + srcField + dstY + y;
    else
        sourceY = (dy >> 1) + srcField + dstY + y;
    blockColumn = sourceX >> 4;
    blockRow = sourceY >> 4;
    lumaBlock = blockColumn * src->mbHeight + blockRow;
    offsetX = sourceX - (blockColumn << 4);
    offsetY = sourceY - (blockRow << 4);
    luma->offset = offsetX;
    luma->dst = dst + ((dstField + dstY) << 5);
    halfX = dx & 1;
    halfY = dy & 1;
    if (halfY) {
        if (offsetY + (height << half) >= 16) {
            firstRows = (16 >> half) - (offsetY >> half) - 1;
            luma->rows = firstRows;
            luma->rest = height - firstRows;
        } else {
            luma->rows = height;
            luma->rest = 0;
        }
    } else {
        if (offsetY + (height << half) > 16) {
            firstRows = (16 >> half) - (offsetY >> half);
            luma->rows = firstRows;
            luma->rest = height - firstRows;
        } else {
            luma->rows = height;
            luma->rest = 0;
        }
    }
    // The rows are read from the macroblock's work area; the routine is chosen by blending
    // (average) and the vector's half-pixel bits.
    work = (u8*)self->macroblock[self->currentMacroblock].work + part * PREDICTION_WORK_BYTES;
    luma->src0 = work + (offsetY << 4);
    luma->src1 = work + ((offsetY << 4) + PREDICTION_COLUMN_BYTES);
    luma->stride = 16 << half;
    lumaSel = (average << 2) | (halfX << 1) | halfY;

    // Chroma: the same at half resolution, in 8x8 blocks, with the vector halved.
    chromaDx = dx / 2;
    chromaDy = dy / 2;
    chromaHeight = height >> 1;
    chromaDstY = dstY >> 1;
    sourceX = (chromaDx >> 1) + (x >> 1);
    if (half)
        sourceY = ((chromaDy >> 1) << 1) + srcField + chromaDstY + (y >> 1);
    else
        sourceY = (chromaDy >> 1) + srcField + chromaDstY + (y >> 1);
    chromaBlockRow = sourceY >> 3;
    offsetY = sourceY - (chromaBlockRow << 3);
    halfX = chromaDx & 1;
    chromaBlockColumn = sourceX >> 3;
    chromaOffsetX = sourceX - (chromaBlockColumn << 3);
    halfY = chromaDy & 1;
    chroma->offset = chromaOffsetX;
    chroma->dst = dst + (((dstField + chromaDstY) << 4) + SCRATCH_CHROMA_OFFSET);
    if (halfY) {
        if (offsetY + (chromaHeight << half) >= 8) {
            firstRows = (8 >> half) - (offsetY >> half) - 1;
            chroma->rows = firstRows;
            chroma->rest = chromaHeight - firstRows;
        } else {
            chroma->rows = chromaHeight;
            chroma->rest = 0;
        }
    } else {
        if (offsetY + (chromaHeight << half) > 8) {
            firstRows = (8 >> half) - (offsetY >> half);
            chroma->rows = firstRows;
            chroma->rest = chromaHeight - firstRows;
        } else {
            chroma->rows = chromaHeight;
            chroma->rest = 0;
        }
    }
    chromaWork = work + ((chromaBlockColumn - blockColumn) * 2 + (chromaBlockRow - blockRow)) * MPEG_MACROBLOCK_BYTES;
    chroma->src0 = chromaWork + ((offsetY << 3) + MACROBLOCK_CHROMA_OFFSET);
    chroma->src1 = chromaWork + ((offsetY << 3) + PREDICTION_COLUMN_BYTES + MACROBLOCK_CHROMA_OFFSET);
    chroma->stride = 8 << half;
    // Record the two routines and the reference macroblocks to fetch (this column and the next)
    // for AddMacroblockResiduals and the block chain.
    self->macroblock[self->currentMacroblock].luma[part] = g_lumaBlockFunctions[lumaSel];
    chromaSel = (average << 2) | (halfX << 1) | halfY;
    self->macroblock[self->currentMacroblock].src0[part] = (u8*)(src->address + lumaBlock * MPEG_MACROBLOCK_BYTES);
    self->macroblock[self->currentMacroblock].src1[part] = (u8*)(src->address + (lumaBlock + src->mbHeight) * MPEG_MACROBLOCK_BYTES);
    self->macroblock[self->currentMacroblock].chroma[part] = g_chromaBlockFunctions[chromaSel];
    self->macroblock[self->currentMacroblock].count++;
}

// Finishes macroblock index (DecodeAllMacroblocks calls it): runs its queued predictions into the
// scratchpad destination, then writes it to its place in the picture through the hand-written
// routines: an intra macroblock's decoded output clamped alone, a skipped one's prediction
// clamped alone, any other's prediction plus decoded residual, clamped.
// (A local pointer to the macroblock was tried and changes the code.)
void AddMacroblockResiduals(MpegDecoder* self, s32 index)
{
    s32 i;

    if (self->macroblock[index].coded != 0) {
        for (i = 0; i < self->macroblock[index].count; i++) {
            self->macroblock[index].luma[i](&self->macroblock[index].lumaPart[i]);
            self->macroblock[index].chroma[i](&self->macroblock[index].chromaPart[i]);
        }
    }
    if (self->macroblock[index].intra != 0 && self->macroblock[index].skipped != 0) {
        ReportMpegError(self, "intra && skip MB");
    }
    if (self->macroblock[index].intra != 0) {
        ClampMacroblock(self->macroblock[index].destination, self->macroblock[index].output);
    } else if (self->macroblock[index].skipped != 0) {
        ClampMacroblock(self->macroblock[index].destination, self->scratchDestination);
    } else {
        AddAndClampMacroblock(self->macroblock[index].destination, self->scratchDestination, self->macroblock[index].output);
    }
}
