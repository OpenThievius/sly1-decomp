// SPDX-License-Identifier: CC0-1.0
// The two 0xC4-byte records D_00262C70 and D_00262D38 (pad_input.cpp defines both as zeros):
// one type, read by the functions of pad_input.cpp (func_0016E1A0, func_0016E238, func_0016E630,
// func_0016E940, func_0016EC20, func_0016EC38, func_0016EC88, func_0016EED0, func_0016F108,
// func_0016F238) and by twelve other files. Written for this project from what retail's code
// does (build/swarm/st3/groups.tsv, g1917).
//
// The size is the labels': each runs 0xC4 bytes to the next one.
#ifndef PAD_RECORD_H
#define PAD_RECORD_H

#include "common.h"
#include "value_range.h"

// The bits of a pad's button words (PadRecord::buttons, and flags and released for the buttons just
// pressed and let go), as PollPadInput builds them: the first button byte of the pad's report in
// the high half, the second in the low half, inverted so that a bit is set while its button is
// down. The order is the pad's own (public DualShock 2
// documentation), and g_padButtonMasks lists them in the order of the pad's pressure bytes.
enum PadButton {
    PAD_BUTTON_L2 = 0x0001,
    PAD_BUTTON_R2 = 0x0002,
    PAD_BUTTON_L1 = 0x0004,
    PAD_BUTTON_R1 = 0x0008,
    PAD_BUTTON_TRIANGLE = 0x0010,
    PAD_BUTTON_CIRCLE = 0x0020,
    PAD_BUTTON_CROSS = 0x0040,
    PAD_BUTTON_SQUARE = 0x0080,
    PAD_BUTTON_SELECT = 0x0100,
    PAD_BUTTON_L3 = 0x0200,
    PAD_BUTTON_R3 = 0x0400,
    PAD_BUTTON_START = 0x0800,
    PAD_BUTTON_UP = 0x1000,
    PAD_BUTTON_RIGHT = 0x2000,
    PAD_BUTTON_DOWN = 0x4000,
    PAD_BUTTON_LEFT = 0x8000,
};

struct PadRecord {
    u8 pad00[0x04];
    s32 port;               // 0x04: func_0016E1A0, func_0016E238, func_0016E940
    s32 slot;               // 0x08: func_0016E1A0, func_0016E238, func_0016E940
    u8* buffer;             // 0x0C: the 64-byte aligned buffer func_0016E1A0 gives the pad library
    s32 deviceType;         // 0x10: func_0016E1A0, func_0016E940
    s32 connectionMode;     // 0x14: func_0016B580, func_0016BBA8, func_0016EC38, func_001E9108, func_001F1A08
    s32 connectionStep;     // 0x18: func_0016E940, func_0016EC38, func_0016F108
    f32 connectionChangeTime; // 0x1C: func_0016E1A0, func_0016E238
    union {
        s32 lastReadTimeBits; // 0x20: the same, cleared as an integer (func_0016E1A0)
        f32 lastReadTime;   // 0x20: func_0016E940
    };
    f32 lastActiveTime;     // 0x24: func_0016E940
    s32 stepX;              // 0x28: func_0016EC88
    s32 stepY;              // 0x2C: func_0016EC88, func_0016EED0
    f32 nextStepTimeX;      // 0x30: func_0016BBA8, func_001F1A08
    f32 stepDelayX;         // 0x34
    f32 nextStepTimeY;      // 0x38: func_0016BBA8, func_0016EED0, func_001F1A08
    f32 stepDelayY;         // 0x3C
    f32 stickX;             // 0x40: func_00151300, func_0016E940, func_0016EED0
    f32 stickY;             // 0x44
    f32 stickMagnitude;     // 0x48
    u8 stickPrevRawX;       // 0x4C: func_0016E940
    u8 stickPrevRawY;       // 0x4D
    u8 pad4E[0x50 - 0x4E];
    union {
        s32 stickActive;    // 0x50: func_0016E1A0, func_0016E738's latch
        f32 x50;            // 0x50: func_0016E940
    };
    ValueRange stickRanges[4]; // 0x54: func_0016E1A0, func_0016E738 (from func_0016E940)
    f32 secondStickX;       // 0x74: func_0016E940
    f32 secondStickY;       // 0x78: func_00132500, func_0016E940
    f32 secondStickMagnitude; // 0x7C: func_00151300, func_0016E940
    u8 secondStickPrevRawX; // 0x80: func_0016E940
    u8 secondStickPrevRawY; // 0x81
    u8 pad82[0x84 - 0x82];
    union {
        s32 secondStickActive; // 0x84: func_0016E1A0, func_0016E738's latch
        f32 x84;            // 0x84: func_0016E940
    };
    ValueRange secondStickRanges[4]; // 0x88: func_0016E1A0, func_0016E738 (from func_0016E940)
    union {
        s16 buttonsSigned;  // 0xA8: the same, cleared as a signed half (func_0016E1A0)
        u16 buttons;        // 0xA8: func_0016E940, func_0016EED0, func_0016F108, func_0016F238
    };
    u16 flags;              // 0xAA: func_0016EC20 and nine other files' views
    u16 released;           // 0xAC: func_0016E940
    u8 pressure[0xBA - 0xAE]; // 0xAE: func_0016E940, func_0016F108
    u8 padBA[0xBC - 0xBA];
    void* patternPlayer;    // 0xBC: func_0016E1A0, func_0016E238, func_0016EC38
    union {
        s32 patternsEnabled; // 0xC0: func_0016E1A0, func_0016E238
        void* patternsEnabledPtr; // 0xC0: the same, tested as a pointer (StartPadRecordPattern)
    };
};

typedef char check_PadRecord[sizeof(PadRecord) == 0xC4 ? 1 : -1];

extern PadRecord g_padRecord;      // pad_input.cpp
extern PadRecord g_blankPadRecord;      // pad_input.cpp
// Which readers see g_padRecord rather than g_blankPadRecord (bits 1, 2 and 4), and the flags it
// is chosen from (func_0016E148 sets it from them; func_0016E0F0 and func_0016E118 set and clear
// them). pad_input.cpp defines both.
extern s32 g_padRouting;
extern s32 g_padSelectFlags;

#endif
