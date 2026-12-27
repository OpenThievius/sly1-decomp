// SPDX-License-Identifier: CC0-1.0
// The GS's display registers and the game's display modes (display.cpp).
#ifndef GS_DISPLAY_H
#define GS_DISPLAY_H

#include "common.h"
#include "gs_double_buffer.h"

// The size of the packet BuildScreenClearPacket builds.
#define SCREEN_CLEAR_PACKET_QWORDS 44

// What the vertical blank does to the display (g_displayFieldMode).
enum DisplayFieldMode {
    DISPLAY_FIELD_MODE_OFF = 0,             // nothing
    DISPLAY_FIELD_MODE_REARM = 1,           // corrects the field of a late frame, and restarts g_evenFieldCountdown
    DISPLAY_FIELD_MODE_CORRECT = 2,         // corrects the field of the frame shown
    DISPLAY_FIELD_MODE_FLIP_IN_VBLANK = 3,  // shows the next buffer; ApplyPendingDisplayFlip finishes the flip
};

// The GS's privileged registers from GS_REG_PMODE on, 16 bytes apart; only those the game uses have a field.
struct GsPrivRegs {
    GsPmode pmode;
    u8 syncRegisters[0x70 - 8];         // PMODE's upper half, SMODE1, SMODE2, SRFSH, SYNCH1, SYNCH2, SYNCV
    GsDispFb dispfb1;
    u8 dispfb1Upper[8];
    GsDisplay display1;
    u8 outputRegisters[3960];   // DISPLAY1's upper half, DISPFB2, DISPLAY2, EXTBUF, EXTDATA, EXTWRITE, BGCOLOR
    u32 csr;
};

#endif
