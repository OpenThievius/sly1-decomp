/* SPDX-License-Identifier: CC0-1.0 */
/* The display's double buffer: for each of the two frame buffers, the registers that show it and the packet
 * that draws to it. The graphics library (src/sdk/graph.c) fills it (FillDisplayDoubleBuffer) and shows one
 * half of it (FlipDisplayDoubleBuffer); the game has one (g_displayDoubleBuffer, display.cpp). */
#ifndef GS_DOUBLE_BUFFER_H
#define GS_DOUBLE_BUFFER_H

#include "common.h"

/* The registers that show a frame buffer, as whole words. */
typedef struct DisplayRegisterWords {
    u64 pmode;
    u64 smode2;
    u64 dispfb;
    u64 display;
    u64 bgcolor;
} DisplayRegisterWords;

/* The same registers as bit-fields. */
typedef struct GsPmode { u32 en1 : 1; u32 en2 : 1; u32 crtmd : 3; u32 mmod : 1; u32 amod : 1; u32 slbg : 1; u32 alp : 8; u32 pad0 : 16; u32 hi : 32; } GsPmode;
typedef struct GsDispFb { u32 fbp : 9; u32 fbw : 6; u32 psm : 5; u32 pad0 : 12; u32 dbx : 11; u32 dby : 11; u32 pad1 : 10; } GsDispFb;
typedef struct GsDisplay { u32 dx : 12; u32 dy : 11; u32 magh : 4; u32 magv : 2; u32 pad0 : 3; u32 dw : 12; u32 dh : 11; u32 pad1 : 9; } GsDisplay;

/* DISPLAY's position alone, by 32-bit and by 64-bit fields, for the pause menu's screen position page. */
typedef struct GsDisplayPosition { u32 x : 12; u32 y : 11; u32 rest : 9; u32 hi; } __attribute__((aligned(8))) GsDisplayPosition;
typedef struct GsDisplayPosition64 { u64 x : 12; u64 y : 11; u64 rest : 41; } GsDisplayPosition64;

/* The base page of a frame buffer, which DISPFB and FRAME both begin with. */
typedef struct GsBasePage {
    u64 page : 9;
    u64 pad : 55;
} GsBasePage;

/* The registers that show a frame buffer, in each of these views. */
typedef union DisplayRegisterSet {
    DisplayRegisterWords words;
    struct { GsPmode pmode; u64 smode2; GsDispFb dispfb; GsDisplay display; u64 bgcolor; } regs;
    struct { u64 pad[2]; GsBasePage fbp; } dispfb;                         /* DISPFB's base page */
    struct { u64 pad[3]; GsDisplayPosition display; } position;
    struct { u64 pad[3]; GsDisplayPosition64 display; } position64;
} DisplayRegisterSet;

/* A GIF tag with one register descriptor. */
typedef struct GifTag {
    u64 nloop : 15;
    u64 eop : 1;
    u64 pad0 : 44;
    u64 nreg : 4;
    u64 reg0 : 4;
    u64 pad1 : 60;
} GifTag;

/* A GS register that is a switch: PRMODECONT, COLCLAMP, DTHE. */
typedef struct GsBit0 {
    u64 on : 1;
    u64 pad : 63;
} GsBit0;

/* The writes that turn drawing to a frame buffer, each a register's value and then its address. */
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

/* The writes that clear a frame buffer with a sprite (FillClearSpritePacket). */
#define GS_CLEAR_REGISTER_COUNT 6

typedef struct DisplayDoubleBuffer {
    DisplayRegisterSet display[2];
    GifTag drawTag0;
    union {
        DrawRegisterWrites writes;
        GsBasePage fbp;                                         /* its FRAME's base page */
    } draw0;
    u64 clear0[GS_CLEAR_REGISTER_COUNT][2];
    GifTag drawTag1;
    DrawRegisterWrites draw1;
    u64 clear1[GS_CLEAR_REGISTER_COUNT][2];
} DisplayDoubleBuffer;
typedef char check_DisplayRegisterSet[sizeof(DisplayRegisterSet) == 0x28 ? 1 : -1];
typedef char check_DisplayDoubleBuffer[sizeof(DisplayDoubleBuffer) == 0x230 ? 1 : -1];

#endif
