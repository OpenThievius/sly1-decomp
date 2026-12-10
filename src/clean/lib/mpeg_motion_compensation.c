// SPDX-License-Identifier: CC0-1.0
// The clean build's motion compensation for the MPEG library: the eighteen routines that retail
// wrote in the EE's 128-bit multimedia instructions (src/lib/mpeg_motion_compensation.cpp), here
// in C over 128-bit values. Written for this project from what retail's code does.
//
// Sixteen of them predict one block of a macroblock from the reference picture. PredictMacroblock
// (src/lib/mpeg_macroblock.cpp) picks one from g_lumaBlockFunctions or g_chromaBlockFunctions by
// the motion vector's half-pixel bits and by whether the prediction is the first (Fetch...) or a
// second one averaged with it (Blend...), and fills in the MpegBlockPart they read. The other two
// write a finished macroblock to the picture as bytes clamped to 0..255.
//
// The reference macroblocks sit in the decoder's work area column by column, one under the other,
// 0x180 bytes each: 16 rows of 16 luma bytes, then 8 rows of 8 Cb bytes and 8 rows of 8 Cr bytes.
// src0 points into one column and src1 to the same place in the column to its right, so a row of
// source pixels at a horizontal offset is the tail of src0's row followed by the head of src1's.
// The first `rows` rows come from the macroblock the block starts in, the `rest` after them from
// the one below. The prediction is written as halfwords, 16 to a luma row and 8 to a chroma row,
// with a row step of twice the source's stride (field predictions write every other row).
//
// Why assembly: the routines run for every macroblock of every movie frame, and C's arithmetic
// one pixel at a time is several times too slow for the movies to keep up. The EE's multimedia
// instructions work on a row of 8 or 16 pixels at once, and C cannot express them, so each one
// used here is a static inline helper of one instruction (FunnelShift, two: the shift amount and
// the shift; FunnelShiftBoth, three) on u128 values, which the compiler keeps in its 128-bit
// registers. Loads and stores of 16 bytes are plain C on u128, which the compiler makes lq and sq.
//
// For speed (none of it changes a result): a routine that shifts every row by one amount sets
// the shift once (SetShift); the chroma pairs take the pixels to the right from the shifted row
// with 64-bit shifts instead of a second shift amount; the chroma routines do their two blocks
// one after the other in straight code; the rounding of AveragePositiveH subtracts a comparison's
// -1 instead of adding its shifted 1; and the clamps do four rows a pass, all read before any is
// written (their destination is the picture, never one of their sources).
//
// The code keeps every detail of retail's results, including those no caller exercises:
// - The 16-byte loads and stores (lq, sq) ignore an address's low four bits, and the shift its
//   amount's high bits. The chroma sources are read as two 8-byte words (ld), which fault on an
//   address that is not a multiple of 8; the callers' addresses are aligned in any case.
// - A chroma row's 16 source bytes are rotated by the offset, so a chroma offset over 8 wraps to
//   the row's start (the callers' are below 8).
// - The row loops test their count after a row, so a count of zero or less still makes one row,
//   except where the first count is tested before the loop (the vertical half-pixel routines).
// - The chroma routines with a vertical half pixel take the rows from the macroblock below only
//   if the low 16 bits of `rest` are not zero; the others if `rest` is not zero.
// - Blending averages with the halfwords already there in 16-bit arithmetic. Most halves of a row
//   round the average up; the chroma rows and the right half of the luma rows that have a half
//   pixel in only one direction round up only when the 16-bit sum is positive as a signed
//   halfword. For the pixels a Fetch routine leaves there (sums 0..510) both are (a + b + 1) / 2.
// - BlendLumaBlockHalfBoth rounds its first row's mean of four pixels with + 2, then every later
//   row with + 1: retail sets its rounding register to 1 for the blend inside the loop.
#include "common.h"

// A 128-bit value in one of the EE's general-purpose registers.
typedef unsigned int u128 __attribute__((mode(TI)));

// A block of the macroblock being predicted, as PredictMacroblock fills it in. This is
// MpegBlockPart of include/mpeg_decoder.h, which is C++ and so cannot be included here.
typedef struct MpegBlockPart {
    u8* dst;                // the prediction's first row: halfword pixels
    s32 offset;             // the horizontal offset of the block in src0's row, in pixels
    s32 rows;               // the rows from the macroblock the block starts in
    s32 rest;               // and those from the macroblock below it
    s32 stride;             // the source's row step in bytes
    const u8* src0;         // the source's first row in the reference column
    const u8* src1;         // and the same row in the column to its right
} MpegBlockPart;

// The reference macroblocks' layout in the work area.
#define MACROBLOCK_BYTES 0x180
#define LUMA_BYTES 0x100
#define CHROMA_BLOCK_BYTES 0x40
// What a luma source skips after the rows of one macroblock: its chroma, up to the luma of the
// macroblock below. A chroma source skips the rest of that macroblock after its Cb or Cr rows.
#define LUMA_TO_NEXT_MACROBLOCK (MACROBLOCK_BYTES - LUMA_BYTES)
#define CHROMA_TO_NEXT_MACROBLOCK (MACROBLOCK_BYTES - CHROMA_BLOCK_BYTES)
// The Cr block's place in the prediction, after the Cb block's 8 rows of 8 halfwords.
#define CR_PREDICTION_OFFSET 0x80
// A macroblock in the scratchpad buffers: 16x16 luma and two 8x8 chroma halfwords, in rows of 16.
#define MACROBLOCK_ROWS 24

// The 16 bytes at p (lq, sq).
#define QUAD(p) (*(u128*)(p))
#define CONST_QUAD(p) (*(const u128*)(p))

// The multimedia instructions. Halfword lanes are 16-bit, bytes 8-bit; ($0) is zero.

// The 16 bytes starting `bytes` bytes into the 32 of low then high: mtsab, qfsrv.
static __inline__ u128 FunnelShift(u128 high, u128 low, s32 bytes)
{
    u128 r;
    __asm__("mtsab %3, 0\n\tqfsrv %0, %1, %2" : "=r"(r) : "r"(high), "r"(low), "r"(bytes));
    return r;
}

// The same for the 32 bytes both ways round, with one mtsab: the 16 bytes `bytes` into low then
// high, and into high then low.
static __inline__ void FunnelShiftBoth(u128 high, u128 low, s32 bytes, u128* forward, u128* backward)
{
    u128 f, b;
    __asm__("mtsab %4, 0\n\tqfsrv %0, %2, %3\n\tqfsrv %1, %3, %2"
            : "=&r"(f), "=&r"(b) : "r"(high), "r"(low), "r"(bytes));
    *forward = f;
    *backward = b;
}

// A routine that shifts every row by the same amount sets the shift amount register (SA) once,
// as retail's do: SetShift is mtsab alone, and Funnel qfsrv alone. C does not see SA, so SetShift
// returns a value that stands for it and Funnel takes that value as an input it does not read:
// a qfsrv then cannot be placed before the mtsab whose amount it uses. Only routines with one
// amount use them (no other mtsab can come between).
typedef s32 Shift;

static __inline__ Shift SetShift(s32 bytes)
{
    Shift sa;
    __asm__("mtsab %1, 0" : "=r"(sa) : "r"(bytes));
    return sa;
}

static __inline__ u128 Funnel(u128 high, u128 low, Shift sa)
{
    u128 r;
    __asm__("qfsrv %0, %1, %2" : "=r"(r) : "r"(high), "r"(low), "r"(sa));
    return r;
}

// The 8 bytes at p in the low half (ld); the high half is undefined.
static __inline__ u128 LoadDouble(const u8* p)
{
    u128 r;
    __asm__("ld %0, %1" : "=r"(r) : "m"(*(const u64*)p));
    return r;
}

// low's low 8 bytes, then high's: pcpyld.
static __inline__ u128 CombineLow(u128 high, u128 low)
{
    u128 r;
    __asm__("pcpyld %0, %1, %2" : "=r"(r) : "r"(high), "r"(low));
    return r;
}

// The low 8 bytes as halfwords: pextlb with zero.
static __inline__ u128 BytesLow(u128 v)
{
    u128 r;
    __asm__("pextlb %0, $0, %1" : "=r"(r) : "r"(v));
    return r;
}

// The high 8 bytes as halfwords: pextub with zero.
static __inline__ u128 BytesHigh(u128 v)
{
    u128 r;
    __asm__("pextub %0, $0, %1" : "=r"(r) : "r"(v));
    return r;
}

// a + b in each halfword, wrapping: paddh.
static __inline__ u128 AddH(u128 a, u128 b)
{
    u128 r;
    __asm__("paddh %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
    return r;
}

// a - b in each halfword, wrapping: psubh.
static __inline__ u128 SubH(u128 a, u128 b)
{
    u128 r;
    __asm__("psubh %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
    return r;
}

// Each halfword shifted right by 1, 2, 8 or 15: psrlh.
static __inline__ u128 ShiftRightH1(u128 v)
{
    u128 r;
    __asm__("psrlh %0, %1, 1" : "=r"(r) : "r"(v));
    return r;
}

static __inline__ u128 ShiftRightH2(u128 v)
{
    u128 r;
    __asm__("psrlh %0, %1, 2" : "=r"(r) : "r"(v));
    return r;
}

static __inline__ u128 ShiftRightH8(u128 v)
{
    u128 r;
    __asm__("psrlh %0, %1, 8" : "=r"(r) : "r"(v));
    return r;
}

static __inline__ u128 ShiftRightH15(u128 v)
{
    u128 r;
    __asm__("psrlh %0, %1, 15" : "=r"(r) : "r"(v));
    return r;
}

// All 128 bits set: pnor of zero with zero.
static __inline__ u128 AllBits(void)
{
    u128 r;
    __asm__("pnor %0, $0, $0" : "=r"(r));
    return r;
}

// 0xFFFF in each halfword that is positive as a signed halfword, else 0: pcgth with zero.
static __inline__ u128 PositiveH(u128 v)
{
    u128 r;
    __asm__("pcgth %0, %1, $0" : "=r"(r) : "r"(v));
    return r;
}

// The signed minimum of each halfword pair: pminh.
static __inline__ u128 MinH(u128 a, u128 b)
{
    u128 r;
    __asm__("pminh %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
    return r;
}

// Each halfword, or 0 where it is negative: pmaxh with zero.
static __inline__ u128 NonNegativeH(u128 v)
{
    u128 r;
    __asm__("pmaxh %0, %1, $0" : "=r"(r) : "r"(v));
    return r;
}

// The low byte of each halfword, low's 8 then high's: ppacb.
static __inline__ u128 PackBytes(u128 high, u128 low)
{
    u128 r;
    __asm__("ppacb %0, %1, %2" : "=r"(r) : "r"(high), "r"(low));
    return r;
}

// The low doubleword shifted down by a byte: dsrl, which reads only the low 64 bits.
static __inline__ u64 LowDwordDownByte(u128 v)
{
    u64 r;
    __asm__("dsrl %0, %1, 8" : "=r"(r) : "r"(v));
    return r;
}

// The high doubleword: pcpyud (into the low doubleword; the high one is not used).
static __inline__ u64 HighDword(u128 v)
{
    u64 r;
    __asm__("pcpyud %0, %1, %1" : "=r"(r) : "r"(v));
    return r;
}

// A doubleword's 8 bytes as halfwords: pextlb with zero.
static __inline__ u128 BytesLowOf(u64 v)
{
    u128 r;
    __asm__("pextlb %0, $0, %1" : "=r"(r) : "r"(v));
    return r;
}

// Built from those.

// 1 in each halfword.
static __inline__ u128 OnesH(void)
{
    return ShiftRightH15(AllBits());
}

// (a + b + 1) >> 1 in each halfword, the sum wrapping at 16 bits.
static __inline__ u128 AverageH(u128 a, u128 b, u128 ones)
{
    return ShiftRightH1(AddH(AddH(a, b), ones));
}

// The same, adding the 1 only where the 16-bit sum is positive as a signed halfword: subtracting
// the comparison's 0xFFFF (-1) there.
static __inline__ u128 AveragePositiveH(u128 a, u128 b)
{
    u128 sum = AddH(a, b);

    return ShiftRightH1(SubH(sum, PositiveH(sum)));
}

// A luma row's 16 source pixels: the 32 bytes of the two columns' rows from the offset (set by
// SetShift).
static __inline__ u128 LumaRow(const u8* src0, const u8* src1, Shift sa)
{
    return Funnel(CONST_QUAD(src1), CONST_QUAD(src0), sa);
}

// A luma row's 16 source pixels and the 16 one to the right of each, as halfwords.
static __inline__ void LumaRowPairs(const u8* src0, const u8* src1, s32 shift, u128* lo, u128* hi, u128* rightLo, u128* rightHi)
{
    u128 pixels, swapped, next;

    // The same 32 bytes the other way round, whose first byte is the pixel after the 16th.
    FunnelShiftBoth(CONST_QUAD(src1), CONST_QUAD(src0), shift, &pixels, &swapped);
    next = FunnelShift(swapped, pixels, 1);

    *lo = BytesLow(pixels);
    *hi = BytesHigh(pixels);
    *rightLo = BytesLow(next);
    *rightHi = BytesHigh(next);
}

// A chroma row's 16 source bytes: the 8 bytes of each column's row.
static __inline__ u128 ChromaRowBytes(const u8* src0, const u8* src1)
{
    return CombineLow(LoadDouble(src1), LoadDouble(src0));
}

// A chroma row's 8 source pixels in the low half: its 16 bytes rotated by the offset (set by
// SetShift).
static __inline__ u128 ChromaRow(const u8* src0, const u8* src1, Shift sa)
{
    u128 row = ChromaRowBytes(src0, src1);

    return Funnel(row, row, sa);
}

// A chroma row's 8 source pixels as halfwords and the 8 one to the right of each. The pixels
// are the rotated row's low 8 bytes, those to their right its bytes 1 to 8: the low doubleword
// shifted down a byte, with the high doubleword's first byte put on top.
static __inline__ void ChromaRowPairs(const u8* src0, const u8* src1, Shift sa, u128* pixels, u128* right)
{
    u128 row = ChromaRow(src0, src1, sa);

    *pixels = BytesLow(row);
    *right = BytesLowOf(LowDwordDownByte(row) | HighDword(row) << 56);
}

void FetchLumaBlock(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    Shift sa = SetShift(part->offset);
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;

    for (;;) {
        do {
            u128 row = LumaRow(src0, src1, sa);

            QUAD(dst) = BytesLow(row);
            QUAD(dst + 16) = BytesHigh(row);
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of FetchChromaBlock.
static __inline__ void FetchChromaComponent(MpegBlockPart* part, s32 component, Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;

    for (;;) {
        do {
            QUAD(dst) = BytesLow(ChromaRow(src0, src1, sa));
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

void FetchChromaBlock(MpegBlockPart* part)
{
    Shift sa = SetShift(part->offset);

    FetchChromaComponent(part, 0, sa);
    FetchChromaComponent(part, 1, sa);
}

void FetchLumaBlockHalfVertical(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    Shift sa = SetShift(part->offset);
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();
    u128 row = LumaRow(src0, src1, sa);
    u128 aboveLo = BytesLow(row);
    u128 aboveHi = BytesHigh(row);

    for (;;) {
        if (rows != 0) {
            do {
                u128 lo, hi;

                src0 += stride;
                src1 += stride;
                row = LumaRow(src0, src1, sa);
                lo = BytesLow(row);
                hi = BytesHigh(row);
                QUAD(dst) = AverageH(aboveLo, lo, ones);
                QUAD(dst + 16) = AverageH(aboveHi, hi, ones);
                aboveLo = lo;
                aboveHi = hi;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of FetchChromaBlockHalfVertical.
static __inline__ void FetchChromaComponentHalfVertical(MpegBlockPart* part, s32 component,
                                                        u128 ones, Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest & 0xFFFF;
    u128 above = BytesLow(ChromaRow(src0, src1, sa));

    for (;;) {
        if (rows != 0) {
            do {
                u128 pixels;

                src0 += stride;
                src1 += stride;
                pixels = BytesLow(ChromaRow(src0, src1, sa));
                QUAD(dst) = AverageH(above, pixels, ones);
                above = pixels;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = part->rest;
        rest = 0;
    }
}

void FetchChromaBlockHalfVertical(MpegBlockPart* part)
{
    u128 ones = OnesH();
    Shift sa = SetShift(part->offset);

    FetchChromaComponentHalfVertical(part, 0, ones, sa);
    FetchChromaComponentHalfVertical(part, 1, ones, sa);
}

void FetchLumaBlockHalfHorizontal(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    s32 shift = part->offset;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();

    for (;;) {
        do {
            u128 lo, hi, rightLo, rightHi;

            LumaRowPairs(src0, src1, shift, &lo, &hi, &rightLo, &rightHi);
            QUAD(dst) = AverageH(lo, rightLo, ones);
            QUAD(dst + 16) = AverageH(hi, rightHi, ones);
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of FetchChromaBlockHalfHorizontal.
static __inline__ void FetchChromaComponentHalfHorizontal(MpegBlockPart* part, s32 component,
                                                          u128 ones, Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;

    for (;;) {
        do {
            u128 pixels, right;

            ChromaRowPairs(src0, src1, sa, &pixels, &right);
            QUAD(dst) = AverageH(pixels, right, ones);
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

void FetchChromaBlockHalfHorizontal(MpegBlockPart* part)
{
    u128 ones = OnesH();
    Shift sa = SetShift(part->offset);

    FetchChromaComponentHalfHorizontal(part, 0, ones, sa);
    FetchChromaComponentHalfHorizontal(part, 1, ones, sa);
}

void FetchLumaBlockHalfBoth(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    s32 shift = part->offset;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();
    u128 twos = AddH(ones, ones);
    u128 lo, hi, rightLo, rightHi, aboveLo, aboveHi;

    LumaRowPairs(src0, src1, shift, &lo, &hi, &rightLo, &rightHi);
    aboveLo = AddH(lo, rightLo);
    aboveHi = AddH(hi, rightHi);
    for (;;) {
        if (rows != 0) {
            do {
                src0 += stride;
                src1 += stride;
                LumaRowPairs(src0, src1, shift, &lo, &hi, &rightLo, &rightHi);
                lo = AddH(lo, rightLo);
                hi = AddH(hi, rightHi);
                QUAD(dst) = ShiftRightH2(AddH(AddH(aboveLo, lo), twos));
                QUAD(dst + 16) = ShiftRightH2(AddH(AddH(aboveHi, hi), twos));
                aboveLo = lo;
                aboveHi = hi;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of FetchChromaBlockHalfBoth.
static __inline__ void FetchChromaComponentHalfBoth(MpegBlockPart* part, s32 component, u128 twos,
                                                    Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest & 0xFFFF;
    u128 pixels, right, above;

    ChromaRowPairs(src0, src1, sa, &pixels, &right);
    above = AddH(pixels, right);
    for (;;) {
        if (rows != 0) {
            do {
                u128 sums;

                src0 += stride;
                src1 += stride;
                ChromaRowPairs(src0, src1, sa, &pixels, &right);
                sums = AddH(pixels, right);
                QUAD(dst) = ShiftRightH2(AddH(AddH(above, sums), twos));
                above = sums;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = part->rest;
        rest = 0;
    }
}

void FetchChromaBlockHalfBoth(MpegBlockPart* part)
{
    u128 twos = AddH(OnesH(), OnesH());
    Shift sa = SetShift(part->offset);

    FetchChromaComponentHalfBoth(part, 0, twos, sa);
    FetchChromaComponentHalfBoth(part, 1, twos, sa);
}

void BlendLumaBlock(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    Shift sa = SetShift(part->offset);
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();

    for (;;) {
        do {
            u128 row = LumaRow(src0, src1, sa);

            QUAD(dst) = AverageH(QUAD(dst), BytesLow(row), ones);
            QUAD(dst + 16) = AverageH(QUAD(dst + 16), BytesHigh(row), ones);
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of BlendChromaBlock.
static __inline__ void BlendChromaComponent(MpegBlockPart* part, s32 component, Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;

    for (;;) {
        do {
            QUAD(dst) = AveragePositiveH(QUAD(dst), BytesLow(ChromaRow(src0, src1, sa)));
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

void BlendChromaBlock(MpegBlockPart* part)
{
    Shift sa = SetShift(part->offset);

    BlendChromaComponent(part, 0, sa);
    BlendChromaComponent(part, 1, sa);
}

void BlendLumaBlockHalfVertical(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    Shift sa = SetShift(part->offset);
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();
    u128 row = LumaRow(src0, src1, sa);
    u128 aboveLo = BytesLow(row);
    u128 aboveHi = BytesHigh(row);

    for (;;) {
        if (rows != 0) {
            do {
                u128 lo, hi;

                src0 += stride;
                src1 += stride;
                row = LumaRow(src0, src1, sa);
                lo = BytesLow(row);
                hi = BytesHigh(row);
                QUAD(dst) = AverageH(QUAD(dst), AverageH(aboveLo, lo, ones), ones);
                QUAD(dst + 16) = AveragePositiveH(QUAD(dst + 16), AverageH(aboveHi, hi, ones));
                aboveLo = lo;
                aboveHi = hi;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of BlendChromaBlockHalfVertical.
static __inline__ void BlendChromaComponentHalfVertical(MpegBlockPart* part, s32 component,
                                                        u128 ones, Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest & 0xFFFF;
    u128 above = BytesLow(ChromaRow(src0, src1, sa));

    for (;;) {
        if (rows != 0) {
            do {
                u128 pixels;

                src0 += stride;
                src1 += stride;
                pixels = BytesLow(ChromaRow(src0, src1, sa));
                QUAD(dst) = AveragePositiveH(QUAD(dst), AverageH(above, pixels, ones));
                above = pixels;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = part->rest;
        rest = 0;
    }
}

void BlendChromaBlockHalfVertical(MpegBlockPart* part)
{
    u128 ones = OnesH();
    Shift sa = SetShift(part->offset);

    BlendChromaComponentHalfVertical(part, 0, ones, sa);
    BlendChromaComponentHalfVertical(part, 1, ones, sa);
}

void BlendLumaBlockHalfHorizontal(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    s32 shift = part->offset;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();

    for (;;) {
        do {
            u128 lo, hi, rightLo, rightHi;

            LumaRowPairs(src0, src1, shift, &lo, &hi, &rightLo, &rightHi);
            QUAD(dst) = AverageH(QUAD(dst), AverageH(lo, rightLo, ones), ones);
            QUAD(dst + 16) = AveragePositiveH(QUAD(dst + 16), AverageH(hi, rightHi, ones));
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of BlendChromaBlockHalfHorizontal.
static __inline__ void BlendChromaComponentHalfHorizontal(MpegBlockPart* part, s32 component,
                                                          u128 ones, Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;

    for (;;) {
        do {
            u128 pixels, right;

            ChromaRowPairs(src0, src1, sa, &pixels, &right);
            QUAD(dst) = AveragePositiveH(QUAD(dst), AverageH(pixels, right, ones));
            src0 += stride;
            src1 += stride;
            dst += 2 * stride;
        } while (--rows > 0);
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

void BlendChromaBlockHalfHorizontal(MpegBlockPart* part)
{
    u128 ones = OnesH();
    Shift sa = SetShift(part->offset);

    BlendChromaComponentHalfHorizontal(part, 0, ones, sa);
    BlendChromaComponentHalfHorizontal(part, 1, ones, sa);
}

void BlendLumaBlockHalfBoth(MpegBlockPart* part)
{
    const u8* src0 = part->src0;
    const u8* src1 = part->src1;
    u8* dst = part->dst;
    s32 shift = part->offset;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest;
    u128 ones = OnesH();
    // The first row computed rounds its mean of four with 2, every later one with 1.
    u128 rounding = AddH(ones, ones);
    u128 lo, hi, rightLo, rightHi, aboveLo, aboveHi;

    LumaRowPairs(src0, src1, shift, &lo, &hi, &rightLo, &rightHi);
    aboveLo = AddH(lo, rightLo);
    aboveHi = AddH(hi, rightHi);
    for (;;) {
        if (rows != 0) {
            do {
                src0 += stride;
                src1 += stride;
                LumaRowPairs(src0, src1, shift, &lo, &hi, &rightLo, &rightHi);
                lo = AddH(lo, rightLo);
                hi = AddH(hi, rightHi);
                QUAD(dst) = AverageH(QUAD(dst), ShiftRightH2(AddH(AddH(aboveLo, lo), rounding)), ones);
                QUAD(dst + 16) = AverageH(QUAD(dst + 16), ShiftRightH2(AddH(AddH(aboveHi, hi), rounding)), ones);
                rounding = ones;
                aboveLo = lo;
                aboveHi = hi;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += LUMA_TO_NEXT_MACROBLOCK;
        src1 += LUMA_TO_NEXT_MACROBLOCK;
        rows = rest;
        rest = 0;
    }
}

// One of the two chroma blocks (component 0, Cb, or 1, Cr) of BlendChromaBlockHalfBoth.
static __inline__ void BlendChromaComponentHalfBoth(MpegBlockPart* part, s32 component, u128 twos,
                                                    Shift sa)
{
    const u8* src0 = part->src0 + component * CHROMA_BLOCK_BYTES;
    const u8* src1 = part->src1 + component * CHROMA_BLOCK_BYTES;
    u8* dst = part->dst + component * CR_PREDICTION_OFFSET;
    s32 stride = part->stride;
    s32 rows = part->rows;
    s32 rest = part->rest & 0xFFFF;
    u128 pixels, right, above;

    ChromaRowPairs(src0, src1, sa, &pixels, &right);
    above = AddH(pixels, right);
    for (;;) {
        if (rows != 0) {
            do {
                u128 sums;

                src0 += stride;
                src1 += stride;
                ChromaRowPairs(src0, src1, sa, &pixels, &right);
                sums = AddH(pixels, right);
                QUAD(dst) = AveragePositiveH(QUAD(dst), ShiftRightH2(AddH(AddH(above, sums), twos)));
                above = sums;
                dst += 2 * stride;
            } while (--rows > 0);
        }
        if (rest == 0)
            break;
        src0 += CHROMA_TO_NEXT_MACROBLOCK;
        src1 += CHROMA_TO_NEXT_MACROBLOCK;
        rows = part->rest;
        rest = 0;
    }
}

void BlendChromaBlockHalfBoth(MpegBlockPart* part)
{
    u128 twos = AddH(OnesH(), OnesH());
    Shift sa = SetShift(part->offset);

    BlendChromaComponentHalfBoth(part, 0, twos, sa);
    BlendChromaComponentHalfBoth(part, 1, twos, sa);
}

// The low bytes of a row's 16 halfwords (lo, then hi) clamped to 0..255 as signed halfwords.
static __inline__ u128 ClampRow(u128 lo, u128 hi, u128 max)
{
    return PackBytes(NonNegativeH(MinH(hi, max)), NonNegativeH(MinH(lo, max)));
}

// Writes a predicted macroblock plus its decoded residual to the picture: each pair of halfwords
// summed in 16 bits and clamped to 0..255 as signed halfwords. Four rows a pass, all read before
// any is written (the compiler cannot move a load above a store that may write the same bytes),
// so that some rows' arithmetic runs while others' loads complete.
void AddAndClampMacroblock(u8* destination, const u8* prediction, const u8* residual)
{
    u128 max = ShiftRightH8(AllBits());     // 255 in each halfword
    s32 i;

    for (i = 0; i < MACROBLOCK_ROWS; i += 4) {
        u128 lo0 = AddH(CONST_QUAD(prediction), CONST_QUAD(residual));
        u128 hi0 = AddH(CONST_QUAD(prediction + 16), CONST_QUAD(residual + 16));
        u128 lo1 = AddH(CONST_QUAD(prediction + 32), CONST_QUAD(residual + 32));
        u128 hi1 = AddH(CONST_QUAD(prediction + 48), CONST_QUAD(residual + 48));
        u128 lo2 = AddH(CONST_QUAD(prediction + 64), CONST_QUAD(residual + 64));
        u128 hi2 = AddH(CONST_QUAD(prediction + 80), CONST_QUAD(residual + 80));
        u128 lo3 = AddH(CONST_QUAD(prediction + 96), CONST_QUAD(residual + 96));
        u128 hi3 = AddH(CONST_QUAD(prediction + 112), CONST_QUAD(residual + 112));

        QUAD(destination) = ClampRow(lo0, hi0, max);
        QUAD(destination + 16) = ClampRow(lo1, hi1, max);
        QUAD(destination + 32) = ClampRow(lo2, hi2, max);
        QUAD(destination + 48) = ClampRow(lo3, hi3, max);
        destination += 64;
        prediction += 128;
        residual += 128;
    }
}

// Writes a macroblock's halfwords (an intra macroblock's decoded output, or a skipped one's
// prediction) to the picture, clamped to 0..255 as signed halfwords. Four rows a pass, all read
// before any is written.
void ClampMacroblock(u8* destination, const u8* buffer)
{
    u128 max = ShiftRightH8(AllBits());     // 255 in each halfword
    s32 i;

    for (i = 0; i < MACROBLOCK_ROWS; i += 4) {
        u128 lo0 = CONST_QUAD(buffer);
        u128 hi0 = CONST_QUAD(buffer + 16);
        u128 lo1 = CONST_QUAD(buffer + 32);
        u128 hi1 = CONST_QUAD(buffer + 48);
        u128 lo2 = CONST_QUAD(buffer + 64);
        u128 hi2 = CONST_QUAD(buffer + 80);
        u128 lo3 = CONST_QUAD(buffer + 96);
        u128 hi3 = CONST_QUAD(buffer + 112);

        QUAD(destination) = ClampRow(lo0, hi0, max);
        QUAD(destination + 16) = ClampRow(lo1, hi1, max);
        QUAD(destination + 32) = ClampRow(lo2, hi2, max);
        QUAD(destination + 48) = ClampRow(lo3, hi3, max);
        destination += 64;
        buffer += 128;
    }
}
