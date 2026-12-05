// SPDX-License-Identifier: CC0-1.0
// The two 0xC4-byte records g_padRecord and g_blankPadRecord (pad_input.cpp defines both as zeros):
// one type, read by the functions of pad_input.cpp (InitPadRecord, UpdatePadConnection, SetPadConnectionState,
// PollPadInput, ClearPadPressedBits, StartPadRecordPattern, ResetPadStepRepeat, GetPadVerticalStep, GetPadButtonAnalog,
// AdvanceButtonCodes) and by twelve other files. Written for this project from what retail's code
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
    s32 port;               // 0x04: InitPadRecord, UpdatePadConnection, PollPadInput
    s32 slot;               // 0x08: InitPadRecord, UpdatePadConnection, PollPadInput
    u8* buffer;             // 0x0C: the 64-byte aligned buffer InitPadRecord gives the pad library
    s32 deviceType;         // 0x10: InitPadRecord, PollPadInput
    s32 connectionMode;     // 0x14: HandleSelectionCaptionInput, HandleMovieSelectorInput, StartPadRecordPattern, UpdateElementStack, HandleWarpMenuInput
    s32 connectionStep;     // 0x18: PollPadInput, StartPadRecordPattern, GetPadButtonAnalog
    f32 connectionChangeTime; // 0x1C: InitPadRecord, UpdatePadConnection
    union {
        s32 lastReadTimeBits; // 0x20: the same, cleared as an integer (InitPadRecord)
        f32 lastReadTime;   // 0x20: PollPadInput
    };
    f32 lastActiveTime;     // 0x24: PollPadInput
    s32 stepX;              // 0x28: ResetPadStepRepeat
    s32 stepY;              // 0x2C: ResetPadStepRepeat, GetPadVerticalStep
    f32 nextStepTimeX;      // 0x30: HandleMovieSelectorInput, HandleWarpMenuInput
    f32 stepDelayX;         // 0x34
    f32 nextStepTimeY;      // 0x38: HandleMovieSelectorInput, GetPadVerticalStep, HandleWarpMenuInput
    f32 stepDelayY;         // 0x3C
    f32 stickX;             // 0x40: TestStepWaitConditions, PollPadInput, GetPadVerticalStep
    f32 stickY;             // 0x44
    f32 stickMagnitude;     // 0x48
    u8 stickPrevRawX;       // 0x4C: PollPadInput
    u8 stickPrevRawY;       // 0x4D
    u8 pad4E[0x50 - 0x4E];
    union {
        s32 stickActive;    // 0x50: InitPadRecord, ReadAnalogStick's latch
        f32 x50;            // 0x50: PollPadInput
    };
    ValueRange stickRanges[4]; // 0x54: InitPadRecord, ReadAnalogStick (from PollPadInput)
    f32 secondStickX;       // 0x74: PollPadInput
    f32 secondStickY;       // 0x78: DrawTextPanelCenterFrame, PollPadInput
    f32 secondStickMagnitude; // 0x7C: TestStepWaitConditions, PollPadInput
    u8 secondStickPrevRawX; // 0x80: PollPadInput
    u8 secondStickPrevRawY; // 0x81
    u8 pad82[0x84 - 0x82];
    union {
        s32 secondStickActive; // 0x84: InitPadRecord, ReadAnalogStick's latch
        f32 x84;            // 0x84: PollPadInput
    };
    ValueRange secondStickRanges[4]; // 0x88: InitPadRecord, ReadAnalogStick (from PollPadInput)
    union {
        s16 buttonsSigned;  // 0xA8: the same, cleared as a signed half (InitPadRecord)
        u16 buttons;        // 0xA8: PollPadInput, GetPadVerticalStep, GetPadButtonAnalog, AdvanceButtonCodes
    };
    u16 flags;              // 0xAA: ClearPadPressedBits and nine other files' views
    u16 released;           // 0xAC: PollPadInput
    u8 pressure[0xBA - 0xAE]; // 0xAE: PollPadInput, GetPadButtonAnalog
    u8 padBA[0xBC - 0xBA];
    void* patternPlayer;    // 0xBC: InitPadRecord, UpdatePadConnection, StartPadRecordPattern
    union {
        s32 patternsEnabled; // 0xC0: InitPadRecord, UpdatePadConnection
        void* patternsEnabledPtr; // 0xC0: the same, tested as a pointer (StartPadRecordPattern)
    };
};

typedef char check_PadRecord[sizeof(PadRecord) == 0xC4 ? 1 : -1];

extern PadRecord g_padRecord;      // pad_input.cpp
extern PadRecord g_blankPadRecord;      // pad_input.cpp
// Which readers see g_padRecord rather than g_blankPadRecord (bits 1, 2 and 4), and the flags it
// is chosen from (UpdatePadRouting sets it from them; SetPadSelectFlags and ClearPadSelectFlags set and clear
// them). pad_input.cpp defines both.
extern s32 g_padRouting;
extern s32 g_padSelectFlags;

#endif
