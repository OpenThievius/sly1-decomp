// SPDX-License-Identifier: CC0-1.0
// The state of a pad: its connection, sticks and buttons (pad_input.cpp).
#ifndef PAD_RECORD_H
#define PAD_RECORD_H

#include "common.h"
#include "value_range.h"
struct PadPatternPlayer; // pad_pattern.h

// The bits of a pad's button words: the two button bytes of its report, inverted so that a bit is set
// while its button is down.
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

// The pad's pressure bytes, in the order of its report.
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

// PadRecord::connectionMode: what the connection is doing (UpdatePadConnection).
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

// The directions a stick's widest reach is tracked along (g_stickDirectionAxes).
#define STICK_DIRECTION_COUNT 4

struct PadRecord {
    u8 unused[4];
    s32 port;
    s32 slot;
    u8* buffer;             // the pad library's
    s32 deviceType;         // the controller type of the last report, 0 when the connection starts over
    s32 connectionMode;     // a PadConnectionMode; PAD_MODE_SEARCHING while no usable pad is set up
    s32 connectionStep;     // a PadConnectionStep
    f32 connectionChangeTime; // the time of the last change of mode or step
    f32 lastReadTime;       // the time of the last read that worked, 0 until then
    f32 lastActiveTime;     // the time of the last read with a button down or a stick pushed
    s32 stepX;              // the direction being held in a menu, -1, 0 or 1, and when it repeats
    s32 stepY;
    f32 nextStepTimeX;
    f32 stepDelayX;
    f32 nextStepTimeY;
    f32 stepDelayY;
    f32 stickX;             // the left stick, or the d-pad, -1 to 1
    f32 stickY;
    f32 stickMagnitude;
    u8 stickPrevRawX;
    u8 stickPrevRawY;
    s32 stickActive;        // it has read off center or moved since the pad was set up
    ValueRange stickRanges[STICK_DIRECTION_COUNT]; // its widest reach yet along each direction
    f32 secondStickX;       // the same for the right stick
    f32 secondStickY;
    f32 secondStickMagnitude;
    u8 secondStickPrevRawX;
    u8 secondStickPrevRawY;
    s32 secondStickActive;
    ValueRange secondStickRanges[STICK_DIRECTION_COUNT];
    u16 buttons;            // the buttons down (PadButton)
    u16 pressed;            // the buttons newly down; a reader that takes a press clears its bit
    u16 released;           // the buttons newly let go
    u8 pressure[PAD_PRESSURE_COUNT];
    PadPatternPlayer* patternPlayer; // the vibration pattern's player
    s32 patternsEnabled;    // vibration is allowed: always set
};

typedef char check_PadRecord[sizeof(PadRecord) == 0xC4 ? 1 : -1];

// Seconds into a level from which a missing pad (PAD_MODE_SEARCHING) counts as a press of Start.
#define PAD_MISSING_CHECK_START 5.0f

// g_padRouting's bits: who reads the live pad.
enum PadRouting {
    PAD_ROUTING_CAMERA = 1,   // the camera's own controls
    PAD_ROUTING_PLAYER = 2,   // Sly, or what he drives; a level timer runs only with it
    PAD_ROUTING_SCREENS = 4,  // the pause screen, map and menus, the screen fade, and skipping a scene
    PAD_ROUTING_ALL = PAD_ROUTING_CAMERA | PAD_ROUTING_PLAYER | PAD_ROUTING_SCREENS,
};

// g_padSelectFlags' bits: who has taken the pad away from play (UpdatePadRouting).
enum PadSelectFlag {
    PAD_SELECT_MENU = 0x1,              // an open menu: the camera and the screens read the pad
    PAD_SELECT_SCENE = 0x2,             // a cutscene, scripted path or animation: only the screens read it,
                                        // and play cannot be paused
    PAD_SELECT_PLAYER_COMMANDS = 0x4,   // a command queue that holds the player
    PAD_SELECT_LEVEL_LOAD = 0x80,       // a level that is loading
    PAD_SELECT_NONE_MASK = PAD_SELECT_PLAYER_COMMANDS | PAD_SELECT_LEVEL_LOAD, // no reader sees the pad
};

#endif
