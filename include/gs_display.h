// SPDX-License-Identifier: CC0-1.0
// The GS display registers and the fade packet.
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

struct PacketWriter;
struct FadePacket : PacketWriter { s32 value; u8 pad[0x3F0]; };
struct GsPrivRegs {
    GsPmode pmode; u8 pad0[0x70 - 8];
    GsDispFb dispfb1; u8 pad1[8];
    GsDisplay display1; u8 pad2[0x1000 - 0x88];
    u32 csr;
};

#endif
