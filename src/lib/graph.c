/* SPDX-License-Identifier: CC0-1.0 */
/* The graphics library, one object in retail from 0x2018E0 to 0x202768: the reset of the paths
 * to the GS and their wait (assembly: they drive VU0 and VIF1 with macro instructions), the
 * reset of the GS and its parameters, the display and drawing environments and their transfer
 * through DMA channel 2. Its .data holds the two VIF1 words the path reset sends, the library's
 * identification string and the GS parameters; its .rodata its two messages. The linker
 * stripped the function before the first and left a remnant of it. C, built by the cc1 of
 * 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's
 * code. */
#include "common.h"
#include "asm_func.h"
#include "system.h"

/* The GS parameters: interlacing, the video mode, the field or frame mode, the GS version. */
typedef struct GsParam {
    s16 interlace;
    s16 mode;
    s16 field;
    s16 version;
    s32 handler;
    s32 handler_id;
} GsParam;

/* The display environment: what the reset writes to the GS's privileged registers. */
typedef struct GsDispEnv {
    u64 pmode;
    u64 smode2;
    u64 dispfb;
    u64 display;
    u64 bgcolor;
} GsDispEnv;

/* A 16-byte record of two 64-bit words of bitfields. */
typedef struct GifTag {
    u64 count : 15;
    u64 last : 1;
    u64 pad0 : 44;
    u64 words : 4;
    u64 kind : 4;
    u64 pad1 : 60;
} GifTag;

typedef struct Low9 {
    u64 value : 9;
    u64 pad : 55;
} Low9;

typedef int V128 __attribute__((mode(TI)));

/* The double buffer of display and drawing environments: display 0 at 0, display 1 at 0x28,
 * drawing environment 0 at 0x60 behind its tag, drawing environment 1 at 0x150 behind its tag. */
typedef struct GsDBuff {
    u8 pad0[0x38];
    Low9 display1Base;    /* display 1's DISPFB: its frame buffer's base page */
    u8 pad40[0x50 - 0x40];
    GifTag tag50;
    Low9 draw0Base;       /* drawing environment 0's FRAME: its frame buffer's base page */
    u8 pad68[0x140 - 0x68];
    GifTag tag140;
} GsDBuff;

/* The words of a drawing environment SetFieldDrawOffset reads and writes. */
typedef struct GsOffset {
    u8 pad0[0x20];
    u64 xyoffset;
    u8 pad1[0x8];
    u64 scissor;
} GsOffset;

s32 PrintFormatted(const char* fmt, ...);
void SetVideoModeSyscall(s32 interlace, s32 mode, s32 field);
void RemoveInterruptHandler(s32 cause, s32 id);
s32 ReadGsInterruptMask(void);
s32 WriteGsInterruptMask(u64 mask);
s32 DisableInterruptCause(s32 cause);
GsParam* GetGsParams(void);
void DefineDisplayEnvironment(GsDispEnv* env, s16 psm, s16 w, s16 h, s16 dx, s16 dy);
s32 DefineDrawEnvironment(void* env, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm);
s32 DefineClearPacket(void* env, s32 ztest, s32 x, s32 y, s32 w, s32 h, s32 red, s32 green, s32 blue, s32 alpha,
                      s32 depth);
s32 CountFrameBufferPages(s16 psm, s16 w, s16 h);

/* The words the path reset writes to VIF1's FIFO, each 16 bytes. */
u32 D_00279300[4] __attribute__((aligned(16))) = { 0x01000404, 0x20000000, 0, 0x05000000 };
u32 D_00279310[4] __attribute__((aligned(16))) = { 0x06000000, 0x03000000, 0x02000000, 0x04000000 };
char g_graphLibraryVersion[16] = "PsIIlibgraph2400";
GsParam g_gsParams = { 1, 2, 1, 3, 0, 0 };

LINKER_REMNANT(func_002018E0);
ASM_FUNC(func_002018E8);
ASM_FUNC(func_00201988);

/* In mode 0 resets the GS, records the interlacing, video mode, field mode and GS version in
 * g_gsParams, removes its handler and sets the video mode; mode 1 only resets, mode 5 only
 * records and sets (InitDisplay calls it). */
void ResetGs(s16 mode, s16 interlace, s16 videoMode, s16 fieldMode)
{
    GsParam* params;
    u16 ext;

    switch (mode) {
    /* Full reset: reset the GS through CSR, then read its revision from CSR's ID byte */
    case 0:
        params = GetGsParams();
        *(volatile u64*)0x12001000 = 0x200;
        params->interlace = interlace;
        ext = (u16)((*(volatile u64*)0x12001000 >> 16) & 0xFF);
        params->mode = videoMode;
        params->version = ext;
        WriteGsInterruptMask(0xFF00);
        params->field = (fieldMode != 0);
        if (params->handler != 0) {
            DisableInterruptCause(2);
            RemoveInterruptHandler(2, params->handler_id);
            params->handler = 0;
            params->handler_id = 0;
        }
        SetVideoModeSyscall(interlace & 1, (u8)videoMode, fieldMode & 1);
        return;
    /* Reset only */
    case 1:
        *(volatile u64*)0x12001000 = 0x100;
        return;
    /* Record the mode and set it without resetting */
    case 5:
        params = GetGsParams();
        params->field = (fieldMode != 0);
        params->interlace = interlace;
        params->mode = videoMode;
        params->version = (u16)((*(volatile u64*)0x12001000 >> 16) & 0xFF);
        SetVideoModeSyscall(interlace & 1, (u8)videoMode, fieldMode & 1);
        return;
    default:
        return;
    }
}

/* Returns g_gsParams. */
GsParam* GetGsParams(void)
{
    return &g_gsParams;
}

/* Writes a display environment's words to the GS's privileged registers (0x12000000 on), by the
 * layout of the GS version in g_gsParams. */
void WriteDisplayRegisters(void* self)
{
    s16 kind = GetGsParams()->version;
    if (kind == 1) {
        *(volatile u64*)0x12000000 = *(u64*)self;
        *(volatile u64*)0x12000070 = *(u64*)((u8*)self + 0x10);
        *(volatile u64*)0x12000080 = *(u64*)((u8*)self + 0x18);
        *(volatile u64*)0x120000C0 = *(u64*)((u8*)self + 0x20);
    } else {
        *(volatile u64*)0x12000000 = *(u64*)self;
        *(volatile u64*)0x12000020 = *(u64*)((u8*)self + 8);
        *(volatile u64*)0x12000090 = *(u64*)((u8*)self + 0x10);
        *(volatile u64*)0x120000A0 = *(u64*)((u8*)self + 0x18);
        *(volatile u64*)0x120000E0 = *(u64*)((u8*)self + 0x20);
    }
}

/* Waits for DMA channel 2 to finish and sends a drawing environment's packet through it. */
s32 SendDrawEnvironment(void* self)
{
    u32 n = 0;
    if (*(volatile u32*)0x1000A000 & 0x100) {
        do {
            if (n++ > 0x1000000) {
                PrintFormatted("sceGsPutDrawEnv: DMA Ch.2 does not terminate\r\n");
                return -1;
            }
        } while (*(volatile u32*)0x1000A000 & 0x100);
    }
    *(volatile u32*)0x1000A020 = (s32)(*(s64*)self & 0x7FFF) + 1;
    if (((u32)self & 0x70000000) == 0x70000000) {
        *(volatile u32*)0x1000A010 = ((u32)self & 0x0FFFFFFF) | 0x80000000;
    } else {
        *(volatile u32*)0x1000A010 = (u32)self & 0x0FFFFFFF;
    }
    *(volatile u32*)0x1000A000 = 0x101;
    return 0;
}

/* Defines the two display and drawing environments of a double buffer for a pixel format, width
 * and height, with an optional clear (InitDisplay calls it). */
void SetUpDoubleBuffer(GsDBuff* self, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm, s16 clear)
{
    u8* base = (u8*)self;
    u64* mode = (u64*)GetGsParams();
    s32 pages;

    DefineDisplayEnvironment((GsDispEnv*)self, psm, w, h, 0, 0);
    DefineDisplayEnvironment((GsDispEnv*)(base + 0x28), psm, w, h, 0, 0);
    DefineDrawEnvironment(base + 0x60, psm, w, h, ztest, zpsm);
    DefineDrawEnvironment(base + 0x150, psm, w, h, ztest, zpsm);
    /* The clear packets draw a black rectangle over the frame, centred at 2048, 2048 */
    if (clear) {
        s32 left = 0x800 - (w >> 1);
        s32 top = 0x800 - (h >> 1);
        DefineClearPacket(base + 0xE0, ztest, left, top, w, h, 0, 0, 0, 0, 0);
        DefineClearPacket(base + 0x1D0, ztest, left, top, w, h, 0, 0, 0, 0, 0);
    }
    /* Each half's GIF tag covers its 8 environment registers, or 14 with the clear packet */
    *(V128*)&self->tag50 = 0;
    *(V128*)&self->tag140 = 0;
    self->tag50.count = clear ? 14 : 8;
    self->tag50.last = 1;
    self->tag50.words = 1;
    self->tag50.kind = 14;
    self->tag140.count = clear ? 14 : 8;
    self->tag140.last = 1;
    self->tag140.words = 1;
    self->tag140.kind = 14;
    /* Interlaced frame mode, or no interlacing: the second display buffer and the first drawing
     * buffer start half the counted pages in */
    pages = CountFrameBufferPages(psm, w, h);
    if ((*mode & 0xFFFF0000FFFFULL) == 0x100000001ULL || *(s16*)mode == 0) {
        s16 half = pages >> 1;
        self->display1Base.value = half;
        self->draw0Base.value = pages >> 1;
    }
}

/* Writes the display registers of one half of a double buffer and sends the other half's drawing
 * environment (FlipDisplayFrame calls it). */
s32 SwapDoubleBuffer(void* self, s32 field)
{
    u8* base = (u8*)self;
    s32 idx = field & 1;
    s32 result;

    WriteDisplayRegisters(base + idx * 0x28);
    if (idx != 0) {
        result = SendDrawEnvironment(base + 0x140);
    } else {
        result = SendDrawEnvironment(base + 0x50);
    }
    return result;
}

/* Reads the GS interrupt mask, writes a new one and returns the old. */
s32 SwapGsInterruptMask(s32 mask)
{
    s32 old = ReadGsInterruptMask();
    WriteGsInterruptMask(mask);
    return old;
}

/* Sets a drawing environment's offset from its centre, half a line lower on the odd field
 * (FlipDisplayFrame calls it). */
void SetFieldDrawOffset(GsOffset* self, s16 centreX, s16 centreY, s16 oddField)
{
    u64 scissor = self->scissor;
    s64 halfHeight = (u64)((s32)((scissor >> 48) & 0x7FF) + 1) >> 1;
    s64 top = centreY;
    s64 left = centreX;
    s64 halfWidth = (u64)((s32)((scissor >> 16) & 0x7FF) + 1) >> 1;
    s64 topFixed;
    u64 lo;
    u64 hi;

    top -= halfHeight;
    left -= halfWidth;
    topFixed = top << 4;
    lo = left << 4;
    if (oddField != 0) {
        hi = (u64)(topFixed + 8) << 32;
    } else {
        hi = (u64)topFixed << 32;
    }
    self->xyoffset = lo | hi;
}

/* Returns the GS interrupt mask (ReadGsInterruptMask). */
s32 GetGsInterruptMask(void)
{
    return ReadGsInterruptMask();
}

/* The display register of a mode: position, magnification, size. */
#define GS_DISPLAY(dx, dy, magh, dw, dh) \
    (((u64)(magh) << 23) | ((u64)(dh) << 44) | (u64)(dx) | ((u64)(dy) << 12) | ((u64)(dw) << 32))

/* The horizontal magnification of a width: how many times it fits in 2560 GS units, rounded
 * up. It is written out at each use, not kept in a local: each use expands its own division
 * and zero trap, cse folds the quotients into one, and the traps left over order the block
 * as retail's is (docs/toolchain/sched1.md, "The zero trap of DefineDisplayEnvironment"). */
#define MAGH(w) (((w) + 0x9FF) / (w))

/* Fills a display environment for a pixel format and size, printing its message for an
 * unsupported display mode (SetUpDoubleBuffer calls it). */
void DefineDisplayEnvironment(GsDispEnv* env, s16 psm, s16 w, s16 h, s16 dx, s16 dy)
{
    GsParam* params = GetGsParams();

    /* PMODE: read circuit 1 only; SMODE2: interlace and field or frame mode */
    env->pmode = 0x66;
    if (params->interlace != 0) {
        if (params->field != 0)
            env->smode2 = 3;
        else
            env->smode2 = 1;
    } else {
        env->smode2 = 2;
    }
    env->dispfb = ((u64)(psm & 0xF) << 15) | ((u64)(((w + 63) >> 6) & 0x3F) << 9);
    /* DISPLAY: the screen's origin for NTSC (mode 2) or PAL (mode 3), with the height doubled for
     * an interlaced frame mode */
    if (params->mode == 2) {
        if (params->interlace == 1) {
            env->display = GS_DISPLAY(((u64)(dx * MAGH(w)) + 0x27C) & 0xFFF, (dy + 0x32) & 0xFFF, MAGH(w) - 1,
                                      MAGH(w) * w - 1, params->field != 0 ? h * 2 - 1 : h - 1);
        } else {
            env->display = GS_DISPLAY(((u64)(dx * MAGH(w)) + 0x27C) & 0xFFF, (dy + 0x19) & 0xFFF, MAGH(w) - 1,
                                      MAGH(w) * w - 1, h - 1);
        }
    } else if (params->mode == 3) {
        if (params->interlace == 1) {
            env->display = GS_DISPLAY(((u64)(dx * MAGH(w)) + 0x290) & 0xFFF, (dy + 0x48) & 0xFFF, MAGH(w) - 1,
                                      MAGH(w) * w - 1, params->field != 0 ? h * 2 - 1 : h - 1);
        } else {
            env->display = GS_DISPLAY(((u64)(dx * MAGH(w)) + 0x290) & 0xFFF, (dy + 0x24) & 0xFFF, MAGH(w) - 1,
                                      MAGH(w) * w - 1, h - 1);
        }
    } else {
        PrintFormatted("sceGsDefDispEnv:Not support displaymode for %d!!\n", params->mode);
    }
    env->bgcolor = 0;
}

/* Returns the GS pages a frame buffer of a pixel format and size takes, doubled unless g_gsParams
 * says interlaced field mode. */
s32 CountFrameBufferPages(s16 psm, s16 w, s16 h)
{
    u64* bits = (u64*)GetGsParams();
    s32 columns = (w + 63) / 64;
    s32 rows;
    if (psm & 2) {
        rows = (h + 63) / 64;
    } else {
        rows = (h + 31) / 32;
    }
    if ((*bits & 0x0000FFFF0000FFFFULL) == 1) {
        return ((columns * rows) << 16) >> 16;
    }
    return ((columns * rows) << 17) >> 16;
}

/* A GS register of one bit at bit 0 (PRMODECONT's AC, COLCLAMP's CLAMP, DTHE's DTHE). */
typedef struct GsBit0 {
    u64 on : 1;
    u64 pad : 63;
} GsBit0;

/* The drawing environment: eight GS registers, each its data then its address. */
typedef struct GsDrawEnv {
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
} GsDrawEnv;

/* The drawing environment of a w by h frame buffer of format psm with a z buffer of format zpsm
 * (none written when ztest is 0), centred at the GS's 2048, 2048: the registers' values and
 * addresses (FRAME_1 to TEST_1); returns the count of registers, 8. */
s32 DefineDrawEnvironment(void* packet, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm)
{
    GsDrawEnv* env = (GsDrawEnv*)packet;
    /* Frame and z buffers: the z buffer follows the frame's pages; with ztest 0, ZMSK is set */
    env->frameAddr = 0x4C;
    env->frame = ((u64)(((w + 63) >> 6) & 0x3F) << 16) | ((u64)(psm & 0xF) << 24);
    env->zbufAddr = 0x4E;
    if (ztest == 0) {
        env->zbuf = (u64)(s16)CountFrameBufferPages(psm, w, h) | ((u64)(zpsm & 0xF) << 24) | ((u64)1 << 32);
    } else {
        env->zbuf = (u64)(s16)CountFrameBufferPages(psm, w, h) | ((u64)(zpsm & 0xF) << 24);
    }
    /* Centre the w by h frame on 2048, 2048 and scissor it to that frame */
    env->xyoffsetAddr = 0x18;
    env->xyoffset = (((u64)2048 - (w >> 1)) << 4) | ((((u64)2048 - (h >> 1)) << 4) << 32);
    env->scissorAddr = 0x40;
    env->scissor = ((u64)(w - 1) << 16) | ((u64)(h - 1) << 48);
    /* Primitive mode from PRIM, colour clamping, and dithering for a 16-bit format */
    env->prmodecontAddr = 0x1A;
    env->prmodecont.on = 1;
    env->colclampAddr = 0x46;
    env->colclamp.on = 1;
    env->dtheAddr = 0x45;
    if (psm & 2) {
        env->dthe.on = 1;
    } else {
        env->dthe.on = 0;
    }
    /* Depth test: ztest's method, or always pass */
    env->testAddr = 0x47;
    if (ztest != 0) {
        env->test = ((u64)(ztest & 3) << 17) | 0x10000;
    } else {
        env->test = 0x30000;
    }
    Sync();
    return 8;
}
ASM_FUNC(func_00202660);
