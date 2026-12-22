// SPDX-License-Identifier: CC0-1.0
// The two 0xC4-byte records g_padRecord and g_blankPadRecord (pad_input.cpp defines both as zeros):
// one type, read by the functions of pad_input.cpp (InitPadRecord, UpdatePadConnection,
// SetPadConnectionState, PollPadInput, ClearPadPressedBits, StartPadRecordPattern,
// ResetPadStepRepeat, GetPadVerticalStep, GetPadButtonAnalog, AdvanceButtonCodes) and by twelve
// other files.
//
// The size is the labels': each runs 0xC4 bytes to the next one.
#ifndef PAD_RECORD_H
#define PAD_RECORD_H

#include "common.h"
#include "value_range.h"
struct PadPatternPlayer; // pad_pattern.h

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
    PAD_PRESSURE_COUNT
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

// The directions along which ReadAnalogStick tracks each stick's widest reach (PadRecord::stickRanges).
#define STICK_DIRECTION_COUNT 4

struct PadRecord {
    u8 reserved[4];
    s32 port;               // InitPadRecord, UpdatePadConnection, PollPadInput
    s32 slot;               // InitPadRecord, UpdatePadConnection, PollPadInput
    u8* buffer;             // the 64-byte aligned buffer InitPadRecord gives the pad library
    s32 deviceType;         // the report's controller-type byte at the last read (PollPadInput), 0 when the connection starts over (SetPadConnectionState)
    s32 connectionMode;     // PadConnectionMode; PAD_MODE_SEARCHING while no usable pad is set up, which HandleHideoutCaptionInput, HandleMovieSelectorInput, UpdateElementStack and HandleWarpMenuInput test; StartPadRecordPattern
    s32 connectionStep;     // PadConnectionStep; PollPadInput, StartPadRecordPattern, GetPadButtonAnalog
    f32 connectionChangeTime; // the elapsed time of the last change of mode or step (SetPadConnectionState; UpdatePadConnection's two-second limit)
    f32 lastReadTime;       // the elapsed time of the last read that worked (PollPadInput); 0 until then, which keeps the sticks centered (ReadAnalogStick)
    f32 lastActiveTime;     // the elapsed time of the last read with a button down or a stick pushed (PollPadInput)
    s32 stepX;              // ResetPadStepRepeat
    s32 stepY;              // ResetPadStepRepeat, GetPadVerticalStep
    f32 nextStepTimeX;      // HandleMovieSelectorInput, HandleWarpMenuInput
    f32 stepDelayX;
    f32 nextStepTimeY;      // HandleMovieSelectorInput, GetPadVerticalStep, HandleWarpMenuInput
    f32 stepDelayY;
    f32 stickX;             // TestStepWaitConditions, PollPadInput, GetPadVerticalStep
    f32 stickY;
    f32 stickMagnitude;
    u8 stickPrevRawX;       // PollPadInput
    u8 stickPrevRawY;
    s32 stickActive;        // set once the left stick has read off center or moved (ReadAnalogStick), cleared when the pad becomes ready
    ValueRange stickRanges[STICK_DIRECTION_COUNT]; // the left stick's widest reach seen each way along four directions (ReadAnalogStick), reset to -0.75 and 0.75 when the pad becomes ready
    f32 secondStickX;       // PollPadInput
    f32 secondStickY;       // DrawBinocucomReticle, PollPadInput
    f32 secondStickMagnitude; // TestStepWaitConditions, PollPadInput
    u8 secondStickPrevRawX; // PollPadInput
    u8 secondStickPrevRawY;
    s32 secondStickActive;  // the same for the right stick
    ValueRange secondStickRanges[STICK_DIRECTION_COUNT]; // the same for the right stick
    u16 buttons;            // PollPadInput, GetPadVerticalStep, GetPadButtonAnalog, AdvanceButtonCodes
    u16 pressed;            // the buttons newly down at the last read (PollPadInput); a reader that takes a press clears its bit (ClearPadPressedBits)
    u16 released;           // PollPadInput
    u8 pressure[PAD_PRESSURE_COUNT]; // PollPadInput, GetPadButtonAnalog
    PadPatternPlayer* patternPlayer; // InitPadRecord, UpdatePadConnection, StartPadRecordPattern
    s32 patternsEnabled;    // set by InitPadRecord and cleared by no code: UpdatePadConnection plays the vibration
                            // pattern while it is set, StartPadRecordPattern starts one only then
};

typedef char check_PadRecord[sizeof(PadRecord) == 0xC4 ? 1 : -1];

// g_padRouting's bits, by the readers that test them.
enum PadRouting {
    PAD_ROUTING_CAMERA = 1,   // the camera's own controls (camera.cpp)
    PAD_ROUTING_PLAYER = 2,   // the controlled object's control slot (UpdateWorldGameTime: Sly or what he drives), the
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
    PAD_SELECT_PLAYER_COMMANDS = 0x4, // an entry queue that takes the pad holds the player
    PAD_SELECT_LEVEL_LOAD = 0x80, // a level is loading (cleared 0.1 s into it, element_stack.cpp)
    PAD_SELECT_NONE_MASK = PAD_SELECT_PLAYER_COMMANDS | PAD_SELECT_LEVEL_LOAD, // no reader sees the pad
};

// The pad record's connection mode (g_padRecord.connectionMode) read as a variable of its own, a
// name the linker script gives (link/aliases.ld): InitTitlePromptElement reads it so.
extern s32 g_padConnectionMode;

#endif
