// SPDX-License-Identifier: CC0-1.0
// A block of the macroblock the MPEG decoder is predicting, which the prediction and the
// residual's addition work on (PredictMacroblock fills it in, src/sdk/mpeg_macroblock.cpp): where
// it goes, its sub-position, the rows before and after the source block's edge, the source's row
// stride and its two source rows. The motion compensation routines take it
// (src/sdk/mpeg_motion_compensation.cpp, and the build's own src/asm/mpeg_motion_compensation.c,
// which is C). C and C++. Written for this project from what the game's code does.
#ifndef MPEG_BLOCK_PART_H
#define MPEG_BLOCK_PART_H

#include "common.h"

typedef struct MpegBlockPart {
    u8* dst;                // 0x00: the prediction's first row: halfword pixels
    s32 offset;             // 0x04: the block's horizontal offset in src0's row, in pixels
    s32 rows;               // 0x08: the rows from the macroblock the block starts in
    s32 rest;               // 0x0C: and those from the macroblock below it
    s32 stride;             // 0x10: the source's row step in bytes
    u8* src0;               // 0x14: the source's first row in the reference column
    u8* src1;               // 0x18: the same row in the column to its right
} MpegBlockPart;

#endif
