// SPDX-License-Identifier: CC0-1.0
// A block of a macroblock's prediction, for the motion compensation routines
// (src/sdk/mpeg_motion_compensation.cpp). C and C++.
#ifndef MPEG_BLOCK_PART_H
#define MPEG_BLOCK_PART_H

#include "common.h"

#define MPEG_MACROBLOCK_BYTES 384       // a macroblock in a picture: 16x16 luma and two 8x8 chroma bytes

typedef struct MpegBlockPart {
    u8* dst;                // the prediction's first row: halfword pixels
    s32 offset;             // the block's horizontal offset in src0's row, in pixels
    s32 rows;               // the rows from the macroblock the block starts in
    s32 rest;               // and those from the macroblock below it
    s32 stride;             // the source's row step in bytes
    u8* src0;               // the source's first row in the reference column
    u8* src1;               // the same row in the column to its right
} MpegBlockPart;

#endif
