// SPDX-License-Identifier: CC0-1.0
// The two 0xC4-byte records g_padRecord and g_blankPadRecord (pad_input.cpp defines both as zeros):
// one type, read by the functions of pad_input.cpp (InitPadRecord, UpdatePadConnection, SetPadConnectionState,
// PollPadInput, ClearPadPressedBits, StartPadRecordPattern, ResetPadStepRepeat, GetPadVerticalStep, GetPadButtonAnalog,
// AdvanceButtonCodes) and by twelve other files. Written for this project from what retail's code
// does (matching/build/swarm/st3/groups.tsv, g1917).
//
// The size is the labels': each runs 0xC4 bytes to the next one.
#ifndef PAD_RECORD_H
#define PAD_RECORD_H

#include "common.h"
#include "value_range.h"
struct PadPatternPlayer; // pair_controller.cpp

// The bits of a pad's button words (PadRecord::buttons, and pressed and released for the buttons
// just pressed and let go), as PollPadInput builds them: the first button byte of the pad's report
// in the high half, the second in the low half, inverted so that a bit is set while its button is
// down. The order is the pad's own (public DualShock 2 documentation), and g_padButtonMasks lists
// them in the order of the pad's pressure bytes.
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

// The pad's pressure bytes, in their order (PadRecord::pressure, g_padButtonMasks, GetPadButtonAnalog's idx).
enum PadPressure {
    PAD_PRESSURE_RIGHT = 0,
    PAD_PRESSURE_LEFT = 1,
    PAD_PRESSURE_UP = 2,
    PAD_PRESSURE_DOWN = 3,
    PAD_PRESSURE_TRIANGLE = 4,
    PAD_PRESSURE_CIRCLE = 5,
    PAD_PRESSURE_CROSS = 6,
    PAD_PRESSURE_SQUARE = 7,
    PAD_PRESSURE_L1 = 8,
    PAD_PRESSURE_R1 = 9,
    PAD_PRESSURE_L2 = 10,
    PAD_PRESSURE_R2 = 11,
};

// PadRecord::connectionMode: where the pad's connection state machine is (UpdatePadConnection).
enum PadConnectionMode {
    PAD_MODE_OFF = 0,       // the record is not run
    PAD_MODE_SEARCHING = 1, // identifying and setting up the controller, one step at a time
    PAD_MODE_WAITING = 2,   // a set-up request is in flight
    PAD_MODE_READY = 3,     // connected: the pad is read each frame
};

// PadRecord::connectionStep: how far the set-up has got, which is also what the pad can do.
enum PadConnectionStep {
    PAD_STEP_IDENTIFY = 0,  // the controller's id is still to be read
    PAD_STEP_DIGITAL = 1,   // identified; buttons only (the analog mode is locked next)
    PAD_STEP_ANALOG = 2,    // the analog mode is locked: the sticks are read
    PAD_STEP_VIBRATION = 3, // the vibration motors are set up
    PAD_STEP_PRESSURE = 4,  // the buttons report their pressure
};

struct PadRecord {
    u8 pad00[0x04];
    s32 port;               // 0x04: InitPadRecord, UpdatePadConnection, PollPadInput
    s32 slot;               // 0x08: InitPadRecord, UpdatePadConnection, PollPadInput
    u8* buffer;             // 0x0C: the 64-byte aligned buffer InitPadRecord gives the pad library
    s32 deviceType;         // 0x10: the report's controller-type byte at the last read (PollPadInput), 0 when the connection starts over (SetPadConnectionState)
    s32 connectionMode;     // 0x14: PadConnectionMode; PAD_MODE_SEARCHING while no usable pad is set up, which HandleHideoutCaptionInput, HandleMovieSelectorInput, UpdateElementStack and HandleWarpMenuInput test; StartPadRecordPattern
    s32 connectionStep;     // 0x18: PadConnectionStep; PollPadInput, StartPadRecordPattern, GetPadButtonAnalog
    f32 connectionChangeTime; // 0x1C: the elapsed time of the last change of mode or step (SetPadConnectionState; UpdatePadConnection's two-second limit)
    union {
        s32 lastReadTimeBits; // 0x20: the same, cleared as an integer when the pad becomes ready (SetPadConnectionState)
        f32 lastReadTime;   // 0x20: the elapsed time of the last read that worked (PollPadInput); 0 until then, which keeps the sticks centered (ReadAnalogStick)
    };
    f32 lastActiveTime;     // 0x24: the elapsed time of the last read with a button down or a stick pushed (PollPadInput)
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
    s32 stickActive;        // 0x50: set once the left stick has read off center or moved (ReadAnalogStick), cleared when the pad becomes ready
    ValueRange stickRanges[4]; // 0x54: the left stick's widest reach seen each way along four directions (ReadAnalogStick), reset to -0.75 and 0.75 when the pad becomes ready
    f32 secondStickX;       // 0x74: PollPadInput
    f32 secondStickY;       // 0x78: DrawBinocucomReticle, PollPadInput
    f32 secondStickMagnitude; // 0x7C: TestStepWaitConditions, PollPadInput
    u8 secondStickPrevRawX; // 0x80: PollPadInput
    u8 secondStickPrevRawY; // 0x81
    u8 pad82[0x84 - 0x82];
    s32 secondStickActive;  // 0x84: the same for the right stick
    ValueRange secondStickRanges[4]; // 0x88: the same for the right stick
    union {
        s16 buttonsSigned;  // 0xA8: the same, cleared as a signed half when the pad becomes ready (SetPadConnectionState)
        u16 buttons;        // 0xA8: PollPadInput, GetPadVerticalStep, GetPadButtonAnalog, AdvanceButtonCodes
    };
    u16 pressed;            // 0xAA: the buttons newly down at the last read (PollPadInput); a reader that takes a press clears its bit (ClearPadPressedBits)
    u16 released;           // 0xAC: PollPadInput
    u8 pressure[0xBA - 0xAE]; // 0xAE: PollPadInput, GetPadButtonAnalog
    u8 padBA[0xBC - 0xBA];
    PadPatternPlayer* patternPlayer; // 0xBC: InitPadRecord, UpdatePadConnection, StartPadRecordPattern
    union {
        s32 patternsEnabled; // 0xC0: set by InitPadRecord and cleared by no code: UpdatePadConnection plays the vibration pattern while it is set
        void* patternsEnabledPtr; // 0xC0: the same, tested as a pointer (StartPadRecordPattern)
    };
};

typedef char check_PadRecord[sizeof(PadRecord) == 0xC4 ? 1 : -1];

extern PadRecord g_padRecord;      // pad_input.cpp
extern PadRecord g_blankPadRecord; // pad_input.cpp
// Which readers see g_padRecord rather than g_blankPadRecord (PadRouting bits), and the flags it
// is chosen from (PadSelectFlag; UpdatePadRouting sets it from them; SetPadSelectFlags and
// ClearPadSelectFlags set and clear them). pad_input.cpp defines both.
extern s32 g_padRouting;
extern s32 g_padSelectFlags;

// g_padRouting's bits, by the readers that test them.
enum PadRouting {
    PAD_ROUTING_CAMERA = 1,   // the camera's own controls (camera.cpp)
    PAD_ROUTING_PLAYER = 2,   // the controlled object's control slot (UpdateWorldDeltaLists: Sly or what he drives), the
                              // Binocucom's stick labels (binocucom.cpp) and the timer element's count, which stops without it
    PAD_ROUTING_SCREENS = 4,  // the element stack (UpdateElementStack: pause, map, menus), the screen fade, and the step
                              // sequences' skip and key waits (HandleStepSequenceSkipButtons, ControlPlayer, TestStepWaitConditions)
    PAD_ROUTING_ALL = PAD_ROUTING_CAMERA | PAD_ROUTING_PLAYER | PAD_ROUTING_SCREENS,
};

// g_padSelectFlags: who has taken the pad away from the ordinary routing [inference from the
// setters].
enum PadSelectFlag {
    PAD_SELECT_MENU = 0x1,        // a menu is open (pause, selection and warp menus): the camera and the screens read the pad
    PAD_SELECT_SCENE = 0x2,       // a scene holds the player (AcquirePadSelectFlag: an in-engine cutscene, a scripted path or
                                  // animation): only the screens read the pad, and play is not paused from it (UpdateElementStack)
    PAD_SELECT_ENTRY_QUEUE = 0x4, // an entry queue that takes the pad holds the player
    PAD_SELECT_LEVEL_LOAD = 0x80, // a level is loading (cleared 0.1 s into it, element_stack.cpp)
    PAD_SELECT_NONE_MASK = PAD_SELECT_ENTRY_QUEUE | PAD_SELECT_LEVEL_LOAD, // no reader sees the pad
};

#endif
