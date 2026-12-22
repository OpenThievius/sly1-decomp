/* SPDX-License-Identifier: CC0-1.0 */
/* The graphics library: resets the GS and the paths to it, and builds and sends the display and
 * drawing registers of a double buffer. */
#include "common.h"
#include "system.h"
#include "ee_registers.h"
#include "gs_registers.h"
#include "gs_double_buffer.h"
#include "functions/graph.h"
#include "functions/text_format.h"
#include "functions/system_calls.h"
#include "kernel_calls.h"

/* The video mode, as ResetGs set it. */
typedef struct VideoModeSettings {
    s16 interlace;
    s16 mode;           /* a GS_VIDEO_MODE_* */
    s16 field;          /* 1 for frame mode, where each field shows every line, 0 for field mode */
    s16 version;        /* the GS's revision */
    s32 handler;        /* the vertical blank's interrupt handler, 0 for none */
    s32 handlerId;
} VideoModeSettings;

typedef unsigned int u128 __attribute__((mode(TI)));

/* The registers a double buffer's half sets before it is drawn to. */
#define GS_DRAW_ENV_REGISTER_COUNT 8

/* The codes that reset VIF1's unpacking, and its double buffer and PATH3's mask. */
u32 g_vif1ResetCodes[4] __attribute__((aligned(16))) = {
    VIF_CODE_STCYCL | (4 << 8) | 4,
    VIF_CODE_STMASK,
    0,
    VIF_CODE_STMOD,
};
u32 g_vif1ResetPathCodes[4] __attribute__((aligned(16))) = {
    VIF_CODE_MSKPATH3,
    VIF_CODE_BASE,
    VIF_CODE_OFFSET,
    VIF_CODE_ITOP,
};
char g_graphLibraryVersion[16] = "PsIIlibgraph2400";
VideoModeSettings g_videoModeSettings = { 1, GS_VIDEO_MODE_NTSC, 1, 3, 0, 0 };

/* The registers of the paths to the GS. */
#define VIF1_STAT 0x10003C00        /* VIF1's status: bits 0-1 (VPS) are 0 while it is idle */
#define VIF1_ERR 0x10003C20         /* VIF1's error mask */
#define VIF1_FIFO 0x10005000        /* VIF1's input FIFO: a 128-bit write queues a quadword */
#define GIF_CTRL 0x10003000         /* the GIF's control register */
#define GIF_STAT 0x10003020         /* the GIF's status: bits 10-11 (APATH), the active path */
#define VIF_FBRST_RST 0x1           /* resets the VIF */
#define VIF_ERR_ME0 0x2             /* masks the DMAtag mismatch error */
#define VIF_STAT_VPS 0x3
#define GIF_CTRL_RST 0x1            /* resets the GIF */
#define GIF_STAT_APATH 0xC00
#define VPU_STAT_VBS1 0x100         /* VPU-STAT: VU1 is running a microprogram */

/* Resets the paths that carry data to the GS: VIF1, VU1 and the GIF. */
void ResetGsPaths(void)
{
    EE_REGISTER(VIF1_FBRST) = VIF_FBRST_RST;
    EE_REGISTER(VIF1_ERR) = VIF_ERR_ME0;
    ResetVu1();
    *(volatile u128*)VIF1_FIFO = *(u128*)g_vif1ResetCodes;
    *(volatile u128*)VIF1_FIFO = *(u128*)g_vif1ResetPathCodes;
    EE_REGISTER(GIF_CTRL) = GIF_CTRL_RST;
}

/* What WaitGsPaths waits for. */
#define PATH_BUSY_DMA_VIF1 0x1
#define PATH_BUSY_DMA_GIF 0x2
#define PATH_BUSY_VIF1 0x4
#define PATH_BUSY_VU1 0x8
#define PATH_BUSY_GIF 0x10

/* Waits until everything bound for the GS has reached it. The mode and timeout are not used. */
s32 WaitGsPaths(s32 mode, s32 timeout)
{
    s32 busy;

    do {
        busy = 0;
        if (EE_REGISTER(DMA_VIF1_CHCR) & DMA_CHCR_STR) {
            busy = PATH_BUSY_DMA_VIF1;
        }
        if (EE_REGISTER(DMA_GIF_CHCR) & DMA_CHCR_STR) {
            busy |= PATH_BUSY_DMA_GIF;
        }
        if (EE_REGISTER(VIF1_STAT) & VIF_STAT_VPS) {
            busy |= PATH_BUSY_VIF1;
        }
        if (ReadVpuStat() & VPU_STAT_VBS1) {
            busy |= PATH_BUSY_VU1;
        }
        if (EE_REGISTER(GIF_STAT) & GIF_STAT_APATH) {
            busy |= PATH_BUSY_GIF;
        }
    } while (busy != 0);
    return 0;
}

/* A privileged register of the GS. */
#define GS_PRIV_REGISTER(address) (*(volatile u64*)(address))
/* The GS revision in CSR's id byte. */
#define GS_CSR_REVISION() ((u16)((GS_PRIV_REGISTER(GS_REG_CSR) >> GS_CSR_ID_SHIFT) & 0xFF))
/* IMR: every GS interrupt masked. */
#define GS_IMR_ALL_MASKED 0xFF00

/* The interlace and field settings tested together, in VideoModeSettings' first doubleword. */
#define VIDEO_SETTINGS_INTERLACE_FIELD_MASK 0x0000FFFF0000FFFFULL
#define VIDEO_SETTINGS_INTERLACED_FRAME 0x100000001ULL  /* interlaced, frame mode */
#define VIDEO_SETTINGS_INTERLACED_FIELD 1               /* interlaced, field mode */

/* Fields of the GS's registers. */
#define GS_DISPFB_FBW_SHIFT 9           /* DISPFB: the width in 64 pixels */
#define GS_DISPFB_PSM_SHIFT 15          /* DISPFB: the pixel format */
#define GS_FRAME_FBW_SHIFT 16           /* FRAME: the width in 64 pixels */
#define GS_FRAME_PSM_SHIFT 24           /* FRAME: the pixel format */
#define GS_SCISSOR_X1_SHIFT 16          /* SCISSOR: the last column */
#define GS_SCISSOR_Y1_SHIFT 48          /* SCISSOR: the last row */
#define GS_SCISSOR_COORD_MASK 0x7FF     /* SCISSOR: each coordinate's 11 bits */
#define GS_TEST_ZTE 0x10000             /* TEST: the depth test on */
#define GS_TEST_ZTST_SHIFT 17           /* TEST: the depth test's method */
/* The bit that tells the 16-bit pixel formats. */
#define GS_PSM_16BIT_FLAG 0x2

/* The visible screen's origin in each video mode, in the GS's units. */
#define GS_NTSC_DISPLAY_X 0x27C
#define GS_NTSC_DISPLAY_Y_INTERLACED 0x32
#define GS_NTSC_DISPLAY_Y 0x19
#define GS_PAL_DISPLAY_X 0x290
#define GS_PAL_DISPLAY_Y_INTERLACED 0x48
#define GS_PAL_DISPLAY_Y 0x24

/* What ResetGs does, besides GS_RESET_FULL (gs_registers.h). */
#define GS_RESET_FLUSH 1
#define GS_RESET_SET_MODE 5

/* Resets the GS and sets the video mode (GS_RESET_FULL), only empties its FIFO (GS_RESET_FLUSH) or
 * only sets the video mode (GS_RESET_SET_MODE). */
void ResetGs(s16 mode, s16 interlace, s16 videoMode, s16 fieldMode)
{
    VideoModeSettings* params;
    u16 revision;

    switch (mode) {
    case GS_RESET_FULL:
        params = GetVideoModeSettings();
        GS_PRIV_REGISTER(GS_REG_CSR) = GS_CSR_RESET;
        params->interlace = interlace;
        revision = GS_CSR_REVISION();
        params->mode = videoMode;
        params->version = revision;
        WriteGsInterruptMask(GS_IMR_ALL_MASKED);
        params->field = (fieldMode != 0);
        if (params->handler != 0) {
            DisableInterruptCause(INTC_CAUSE_VBLANK_START);
            RemoveInterruptHandler(INTC_CAUSE_VBLANK_START, params->handlerId);
            params->handler = 0;
            params->handlerId = 0;
        }
        SetVideoModeSyscall(interlace & 1, (u8)videoMode, fieldMode & 1);
        return;
    case GS_RESET_FLUSH:
        GS_PRIV_REGISTER(GS_REG_CSR) = GS_CSR_FLUSH;
        return;
    case GS_RESET_SET_MODE:
        params = GetVideoModeSettings();
        params->field = (fieldMode != 0);
        params->interlace = interlace;
        params->mode = videoMode;
        params->version = GS_CSR_REVISION();
        SetVideoModeSyscall(interlace & 1, (u8)videoMode, fieldMode & 1);
        return;
    default:
        return;
    }
}

/* Returns the video mode's settings. */
VideoModeSettings* GetVideoModeSettings(void)
{
    return &g_videoModeSettings;
}

/* Writes a set of display registers to the GS. Its first revision shows the picture through read
 * circuit 1, later ones through circuit 2. */
void WriteDisplayRegisters(DisplayRegisterWords* env)
{
    s16 version = GetVideoModeSettings()->version;
    if (version == 1) {
        GS_PRIV_REGISTER(GS_REG_PMODE) = env->pmode;
        GS_PRIV_REGISTER(GS_REG_DISPFB1) = env->dispfb;
        GS_PRIV_REGISTER(GS_REG_DISPLAY1) = env->display;
        GS_PRIV_REGISTER(GS_REG_EXTDATA) = env->bgcolor;
    } else {
        GS_PRIV_REGISTER(GS_REG_PMODE) = env->pmode;
        GS_PRIV_REGISTER(GS_REG_SMODE2) = env->smode2;
        GS_PRIV_REGISTER(GS_REG_DISPFB2) = env->dispfb;
        GS_PRIV_REGISTER(GS_REG_DISPLAY2) = env->display;
        GS_PRIV_REGISTER(GS_REG_BGCOLOR) = env->bgcolor;
    }
}

/* How often SendDrawRegisterWrites polls a busy DMA channel before it gives up. */
#define GIF_DMA_WAIT_LIMIT 0x1000000

/* Sends a packet of register writes, its GIF tag and the tag's nloop quadwords, to the GS. */
s32 SendDrawRegisterWrites(GifTag* packet)
{
    u32 polls = 0;
    while (EE_REGISTER(DMA_GIF_CHCR) & DMA_CHCR_STR) {
        if (polls++ > GIF_DMA_WAIT_LIMIT) {
            PrintFormatted("sceGsPutDrawEnv: DMA Ch.2 does not terminate\r\n");
            return -1;
        }
    }
    EE_REGISTER(DMA_GIF_QWC) = packet->nloop + 1;
    if (((u32)packet & EE_SCRATCHPAD) == EE_SCRATCHPAD) {
        EE_REGISTER(DMA_GIF_MADR) = ((u32)packet & EE_PHYSICAL_MASK) | DMA_MADR_SPR;
    } else {
        EE_REGISTER(DMA_GIF_MADR) = (u32)packet & EE_PHYSICAL_MASK;
    }
    EE_REGISTER(DMA_GIF_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY;
    return 0;
}

/* Fills in the display and drawing registers of a double buffer, for a frame of a pixel format and size
 * and a z buffer of a format, with an optional clear of the frame before it is drawn. */
void FillDisplayDoubleBuffer(DisplayDoubleBuffer* self, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm, s16 clear)
{
    VideoModeSettings* settings = GetVideoModeSettings();
    s32 pages;

    FillDisplayRegisterWords(&self->display[0].words, psm, w, h, 0, 0);
    FillDisplayRegisterWords(&self->display[1].words, psm, w, h, 0, 0);
    FillDrawRegisterWrites(&self->draw0.writes, psm, w, h, ztest, zpsm);
    FillDrawRegisterWrites(&self->draw1, psm, w, h, ztest, zpsm);
    if (clear) {
        s32 left = GS_DRAW_CENTER - (w >> 1);
        s32 top = GS_DRAW_CENTER - (h >> 1);
        FillClearSpritePacket(self->clear0, ztest, left, top, w, h, 0, 0, 0, 0, 0);
        FillClearSpritePacket(self->clear1, ztest, left, top, w, h, 0, 0, 0, 0, 0);
    }
    *(u128*)&self->drawTag0 = 0;
    *(u128*)&self->drawTag1 = 0;
    self->drawTag0.nloop = clear ? GS_DRAW_ENV_REGISTER_COUNT + GS_CLEAR_REGISTER_COUNT : GS_DRAW_ENV_REGISTER_COUNT;
    self->drawTag0.eop = 1;
    self->drawTag0.nreg = 1;
    self->drawTag0.reg0 = GIF_REG_AD;
    self->drawTag1.nloop = clear ? GS_DRAW_ENV_REGISTER_COUNT + GS_CLEAR_REGISTER_COUNT : GS_DRAW_ENV_REGISTER_COUNT;
    self->drawTag1.eop = 1;
    self->drawTag1.nreg = 1;
    self->drawTag1.reg0 = GIF_REG_AD;
    /* Two whole frames: one half shows the second while it draws the first, and the other way around.
     * In field mode both halves share one frame. */
    pages = CountFrameBufferPages(psm, w, h);
    if ((*(u64*)settings & VIDEO_SETTINGS_INTERLACE_FIELD_MASK) == VIDEO_SETTINGS_INTERLACED_FRAME
        || settings->interlace == 0) {
        s16 halfPages = pages >> 1;
        self->display[1].dispfb.fbp.page = halfPages;
        self->draw0.fbp.page = pages >> 1;
    }
}

/* Shows one half of a double buffer and sets up the GS to draw to the other. */
s32 FlipDisplayDoubleBuffer(DisplayDoubleBuffer* self, s32 field)
{
    s32 half = field & 1;
    s32 result;

    WriteDisplayRegisters(&self->display[half].words);
    if (half != 0) {
        result = SendDrawRegisterWrites(&self->drawTag1);
    } else {
        result = SendDrawRegisterWrites(&self->drawTag0);
    }
    return result;
}

/* Sets the GS's interrupt mask and returns the old one. */
s32 SwapGsInterruptMask(s32 mask)
{
    s32 old = ReadGsInterruptMask();
    WriteGsInterruptMask(mask);
    return old;
}

/* Centers the drawing on a point of the GS's space, half a line lower for the odd field. */
void SetFieldDrawOffset(DrawRegisterWrites* self, s16 centerX, s16 centerY, s16 oddField)
{
    u64 scissor = self->scissor;
    s64 halfHeight = (u64)((s32)((scissor >> GS_SCISSOR_Y1_SHIFT) & GS_SCISSOR_COORD_MASK) + 1) >> 1;
    s64 top = centerY;
    s64 left = centerX;
    s64 halfWidth = (u64)((s32)((scissor >> GS_SCISSOR_X1_SHIFT) & GS_SCISSOR_COORD_MASK) + 1) >> 1;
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

/* Returns the GS's interrupt mask. */
s32 GetGsInterruptMask(void)
{
    return ReadGsInterruptMask();
}

/* DISPLAY: the picture's position, magnification and size. */
#define GS_DISPLAY(dx, dy, magh, dw, dh) \
    (((u64)(magh) << 23) | ((u64)(dh) << 44) | (u64)(dx) | ((u64)(dy) << 12) | ((u64)(dw) << 32))

/* The horizontal magnification of a width: how many times it fits in 2560 GS units, rounded
 * up. */
#define MAGH(w) (((w) + 0x9FF) / (w))

/* DISPLAY for a frame of width w at (dx, dy) of a screen whose origin is given. */
#define SCREEN_DISPLAY(originX, originY, lastLine) \
    GS_DISPLAY(((u64)(dx * MAGH(w)) + (originX)) & 0xFFF, (dy + (originY)) & 0xFFF, \
               MAGH(w) - 1, MAGH(w) * w - 1, lastLine)

/* PMODE: read circuit 2 alone, over the background color. */
#define GS_PMODE_CIRCUIT2 0x66
/* SMODE2: interlaced, and frame mode, where each field shows every line. */
#define GS_SMODE2_INT 0x1
#define GS_SMODE2_FFMD 0x2

/* Fills in the display registers that show a frame of a pixel format and size at (dx, dy). */
void FillDisplayRegisterWords(DisplayRegisterWords* env, s16 psm, s16 w, s16 h, s16 dx, s16 dy)
{
    VideoModeSettings* params = GetVideoModeSettings();

    env->pmode = GS_PMODE_CIRCUIT2;
    if (params->interlace != 0) {
        if (params->field != 0) {
            env->smode2 = GS_SMODE2_INT | GS_SMODE2_FFMD;
        } else {
            env->smode2 = GS_SMODE2_INT;
        }
    } else {
        env->smode2 = GS_SMODE2_FFMD;
    }
    env->dispfb = ((u64)(psm & 0xF) << GS_DISPFB_PSM_SHIFT) | ((u64)(((w + 63) >> 6) & 0x3F) << GS_DISPFB_FBW_SHIFT);
    /* An interlaced frame mode shows each line in both fields, so it covers twice the lines. */
    if (params->mode == GS_VIDEO_MODE_NTSC) {
        if (params->interlace == 1) {
            env->display = SCREEN_DISPLAY(GS_NTSC_DISPLAY_X, GS_NTSC_DISPLAY_Y_INTERLACED,
                                          params->field != 0 ? h * 2 - 1 : h - 1);
        } else {
            env->display = SCREEN_DISPLAY(GS_NTSC_DISPLAY_X, GS_NTSC_DISPLAY_Y, h - 1);
        }
    } else if (params->mode == GS_VIDEO_MODE_PAL) {
        if (params->interlace == 1) {
            env->display = SCREEN_DISPLAY(GS_PAL_DISPLAY_X, GS_PAL_DISPLAY_Y_INTERLACED,
                                          params->field != 0 ? h * 2 - 1 : h - 1);
        } else {
            env->display = SCREEN_DISPLAY(GS_PAL_DISPLAY_X, GS_PAL_DISPLAY_Y, h - 1);
        }
    } else {
        PrintFormatted("sceGsDefDispEnv:Not support displaymode for %d!!\n", params->mode);
    }
    env->bgcolor = 0;
}

/* Returns the GS pages the frame buffers of a pixel format and size take: two frames, or a single one in
 * an interlaced field mode. */
s32 CountFrameBufferPages(s16 psm, s16 w, s16 h)
{
    u64* bits = (u64*)GetVideoModeSettings();
    s32 columns = (w + 63) / 64;
    s32 rows;
    if (psm & GS_PSM_16BIT_FLAG) {
        rows = (h + 63) / 64;
    } else {
        rows = (h + 31) / 32;
    }
    if ((*bits & VIDEO_SETTINGS_INTERLACE_FIELD_MASK) == VIDEO_SETTINGS_INTERLACED_FIELD) {
        return ((columns * rows) << 16) >> 16;
    }
    return ((columns * rows) << 17) >> 16;
}

/* Fills in the registers for drawing to a w by h frame buffer of format psm, with a z buffer of format
 * zpsm after it, which is not written when ztest is 0. Returns how many registers it wrote. */
s32 FillDrawRegisterWrites(DrawRegisterWrites* env, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm)
{
    env->frameAddr = GS_FRAME_1;
    env->frame = ((u64)(((w + 63) >> 6) & 0x3F) << GS_FRAME_FBW_SHIFT) | ((u64)(psm & 0xF) << GS_FRAME_PSM_SHIFT);
    env->zbufAddr = GS_ZBUF_1;
    if (ztest == 0) {
        env->zbuf = GS_ZBUF((s16)CountFrameBufferPages(psm, w, h), zpsm & 0xF, 1);
    } else {
        env->zbuf = GS_ZBUF((s16)CountFrameBufferPages(psm, w, h), zpsm & 0xF, 0);
    }
    env->xyoffsetAddr = GS_XYOFFSET_1;
    env->xyoffset = (((u64)GS_DRAW_CENTER - (w >> 1)) << 4) | ((((u64)GS_DRAW_CENTER - (h >> 1)) << 4) << 32);
    env->scissorAddr = GS_SCISSOR_1;
    env->scissor = ((u64)(w - 1) << GS_SCISSOR_X1_SHIFT) | ((u64)(h - 1) << GS_SCISSOR_Y1_SHIFT);
    env->prmodecontAddr = GS_PRMODECONT;
    env->prmodecont.on = 1;
    env->colclampAddr = GS_COLCLAMP;
    env->colclamp.on = 1;
    env->dtheAddr = GS_DTHE;
    if (psm & GS_PSM_16BIT_FLAG) {
        env->dthe.on = 1;
    } else {
        env->dthe.on = 0;
    }
    env->testAddr = GS_TEST_1;
    if (ztest != 0) {
        env->test = ((u64)(ztest & 3) << GS_TEST_ZTST_SHIFT) | GS_TEST_ZTE;
    } else {
        env->test = GS_TEST_ZTE | (GS_ZTEST_ALWAYS << GS_TEST_ZTST_SHIFT);
    }
    Sync();
    return GS_DRAW_ENV_REGISTER_COUNT;
}

/* RGBAQ's Q, 1.0f, in its high word. */
#define RGBAQ_Q_ONE ((u64)0x3F800000 << 32)
/* XYZ2 of a corner whose x and y are in 12.4 fixed point and not negative. */
#define CLEAR_XYZ(x, y, z) ((u64)(s64)(x) | (u64)(s64)(y) << 16 | (u64)(z) << 32)

/* Fills in the register writes that clear a rectangle to a color and depth, and then set the depth test
 * to ztest (0 for always). Returns how many there are. */
s32 FillClearSpritePacket(u64 (*packet)[2], s32 ztest, s32 x, s32 y, s32 w, s32 h, s32 red, s32 green, s32 blue,
                          s32 alpha, s32 depth)
{
    s32 x0 = (s16)x << 4;
    s32 y0 = (s16)y << 4;
    s32 x1 = ((s16)x + (s16)w) << 4;
    s32 y1 = ((s16)y + (s16)h) << 4;
    s16 test = (s16)ztest;

    packet[0][1] = GS_TEST_1;
    packet[0][0] = GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS);
    packet[1][1] = GS_PRIM;
    packet[1][0] = GS_PRIM_SPRITE;
    packet[2][1] = GS_RGBAQ;
    packet[2][0] = (u64)(u8)red | (u64)(u8)green << 8 | (u64)(u8)blue << 16 | (u64)(u8)alpha << 24 | RGBAQ_Q_ONE;
    packet[3][0] = CLEAR_XYZ(x0, y0, (u32)depth);
    packet[3][1] = GS_XYZ2;
    packet[4][1] = GS_XYZ2;
    packet[4][0] = CLEAR_XYZ(x1, y1, (u32)depth);
    packet[5][1] = GS_TEST_1;
    if (test != 0) {
        packet[5][0] = ((u64)(test & 3) << GS_TEST_ZTST_SHIFT) | GS_TEST_ZTE;
    } else {
        packet[5][0] = GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS);
    }
    Sync();
    return GS_CLEAR_REGISTER_COUNT;
}
