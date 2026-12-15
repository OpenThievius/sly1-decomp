// SPDX-License-Identifier: CC0-1.0
// The GS display registers.
#ifndef GS_DISPLAY_H
#define GS_DISPLAY_H

#include "common.h"
#include "gs_double_buffer.h"

// What the vertical blank does to the display (g_fieldOffsetMode, HandleVblankStart).
enum DisplayFieldMode {
    DISPLAY_FIELD_MODE_OFF = 0,             // nothing
    DISPLAY_FIELD_MODE_REARM = 1,           // corrects the shown field and re-arms the field countdown
    DISPLAY_FIELD_MODE_CORRECT = 2,         // corrects the shown field
    DISPLAY_FIELD_MODE_FLIP_IN_VBLANK = 3,  // shows the next buffer; ApplyPendingDisplayFlip finishes the flip
};

// The GS privileged registers from 0x12000000, one every 16 bytes; only those the game writes are
// named, the others are kept as the register blocks they are.
struct GsPrivRegs {
    GsPmode pmode;
    u8 syncRegisters[0x70 - 8];         // PMODE's upper half, SMODE1, SMODE2, SRFSH, SYNCH1, SYNCH2, SYNCV
    GsDispFb dispfb1;
    u8 dispfb1Upper[8];
    GsDisplay display1;
    u8 outputRegisters[0x1000 - 0x88];  // DISPLAY1's upper half, DISPFB2, DISPLAY2, EXTBUF, EXTDATA, EXTWRITE, BGCOLOR
    u32 csr;
};

#endif
