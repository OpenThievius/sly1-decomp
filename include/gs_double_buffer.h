/* SPDX-License-Identifier: CC0-1.0 */
/* The display's double buffer (DisplayDoubleBuffer, 0x230 bytes): the two display register sets,
 * then each drawing register packet behind its GIF tag and followed by its clear packet. The
 * graphics library (src/sdk/graph.c) fills it (FillDisplayDoubleBuffer) and shows one half of it
 * (FlipDisplayDoubleBuffer); the game's display code holds the one there is (g_displayDoubleBuffer,
 * display.cpp) and reads its registers as bit-fields. C and C++ both include this header.
 * Written for this project from what the game's code does. */
#ifndef GS_DOUBLE_BUFFER_H
#define GS_DOUBLE_BUFFER_H

#include "common.h"

/* The display register set as whole words: what the reset writes to the GS's privileged
 * registers. */
typedef struct DisplayRegisterWords {
    u64 pmode;
    u64 smode2;
    u64 dispfb;
    u64 display;
    u64 bgcolor;
} DisplayRegisterWords;

/* The same registers as 32-bit bit-fields (ApplyFieldDisplayOffset). */
typedef struct GsPmode { u32 en1 : 1; u32 rest : 31; u32 hi : 32; } GsPmode;
typedef struct GsDispFb { u32 fbp : 9; u32 fbw : 6; u32 psm : 5; u32 pad0 : 12; u32 dbx : 11; u32 dby : 11; u32 pad1 : 10; } GsDispFb;
typedef struct GsDisplay { u32 dx : 12; u32 dy : 11; u32 magh : 4; u32 magv : 2; u32 pad0 : 3; u32 dw : 12; u32 dh : 11; u32 pad1 : 9; } GsDisplay;

/* DISPLAY's position (DX, 12 bits, and DY, 11 bits), by 32-bit and by 64-bit bit-fields: the pause
 * menu's screen position page moves the picture through one view per set. */
typedef struct GsDisplayPosition { u32 x : 12; u32 y : 11; u32 rest : 9; u32 hi; } __attribute__((aligned(8))) GsDisplayPosition;
typedef struct GsDisplayPosition64 { u64 x : 12; u64 y : 11; u64 rest : 41; } GsDisplayPosition64;

/* A GS register word whose low 9 bits are a frame buffer's base page (DISPFB's and FRAME's FBP). */
typedef struct GsBasePage {
    u64 page : 9;
    u64 pad : 55;
} GsBasePage;

/* One display register set, in the views its users take. */
typedef union DisplayRegisterSet {
    DisplayRegisterWords words;                                             /* graph.c */
    struct { GsPmode pmode; u64 smode2; GsDispFb dispfb; GsDisplay display; u64 bgcolor; } regs;
    struct { u64 pad[2]; GsBasePage fbp; } dispfb;                         /* DISPFB's base page */
    struct { u64 pad[3]; GsDisplayPosition display; } position;
    struct { u64 pad[3]; GsDisplayPosition64 display; } position64;
} DisplayRegisterSet;

/* A GIF tag: the loop count, the end-of-packet flag, the count of register descriptors and the
 * first descriptor (the second word's low nibble). */
typedef struct GifTag {
    u64 nloop : 15;
    u64 eop : 1;
    u64 pad0 : 44;
    u64 nreg : 4;
    u64 reg0 : 4;
    u64 pad1 : 60;
} GifTag;

/* A GS register of one bit at bit 0 (PRMODECONT's AC, COLCLAMP's CLAMP, DTHE's DTHE). */
typedef struct GsBit0 {
    u64 on : 1;
    u64 pad : 63;
} GsBit0;

/* The drawing register packet: eight GS registers as A+D words, each its data then its address. */
typedef struct DrawRegisterWrites {
    u64 frame;
    u64 frameAddr;
    u64 zbuf;
    u64 zbufAddr;
    u64 xyoffset;
    u64 xyoffsetAddr;
    u64 scissor;
    u64 scissorAddr;
    GsBit0 prmodecont;
    u64 prmodecontAddr;
    GsBit0 colclamp;
    u64 colclampAddr;
    GsBit0 dthe;
    u64 dtheAddr;
    u64 test;
    u64 testAddr;
} DrawRegisterWrites;

/* The A+D words of a clear: six register writes that draw one sprite (FillClearSpritePacket). */
#define GS_CLEAR_REGISTER_COUNT 6

typedef struct DisplayDoubleBuffer {
    DisplayRegisterSet display[2];                              /* 0x000 */
    GifTag drawTag0;                                            /* 0x050 */
    union {
        DrawRegisterWrites writes;
        GsBasePage fbp;                                         /* its FRAME's base page */
    } draw0;                                                    /* 0x060 */
    u64 clear0[GS_CLEAR_REGISTER_COUNT][2];                     /* 0x0E0 */
    GifTag drawTag1;                                            /* 0x140 */
    DrawRegisterWrites draw1;                                   /* 0x150 */
    u64 clear1[GS_CLEAR_REGISTER_COUNT][2];                     /* 0x1D0 */
} DisplayDoubleBuffer;
typedef char check_DisplayRegisterSet[sizeof(DisplayRegisterSet) == 0x28 ? 1 : -1];
typedef char check_DisplayDoubleBuffer[sizeof(DisplayDoubleBuffer) == 0x230 ? 1 : -1];

#endif
