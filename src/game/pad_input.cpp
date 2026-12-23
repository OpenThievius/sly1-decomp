// SPDX-License-Identifier: CC0-1.0
// The pads (pad_record.h): connecting to a controller, reading its sticks and buttons, and stepping
// through menus with it. Then the button codes, the debug codes entered during play (button_code.h).
#include "common.h"
#include "pad_pattern.h"
#include "button_code.h"
#include "value_range.h"
#include "camera.h"
#include "game_clock.h"
#include "pad_record.h"
#include "pad_library.h"
#include "game_progress.h"
#include "screen_element.h"
#include "world_load_request.h"
#include "fpu.h"
#include "libm.h"
#include "scalar_math.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/collectible.h"
#include "functions/camera_zone.h"
#include "functions/chest_hunt.h"
#include "functions/text_format.h"
#include "functions/sound_system.h"
#include "functions/screen_element.h"
#include "functions/camera.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/pad.h"
#include "functions/pad_input.h"
#include "functions/screen_element_set.h"

// The pad library's buffer for a pad.
#define PAD_BUFFER_SIZE 256
#define PAD_BUFFER_ALIGN 64
// How long a set-up step may take before the connection starts over, in seconds; and how long no
// read may work before the pad counts as lost.
#define PAD_SETUP_TIMEOUT 2.0f
#define PAD_READ_TIMEOUT 2.0f

// RequestPadMode's lock argument that keeps the pad's Analog button from switching the mode, and the
// byte of the vibration map that drives no motor.
#define PAD_MODE_LOCK 3
#define PAD_ACTUATOR_UNMAPPED 0xFF

// The bytes of a pad's report (ReadPadReport).
enum PadReportByte {
    PAD_REPORT_TYPE = 1,         // the controller type and report length
    PAD_REPORT_BUTTONS_HIGH = 2, // the first button byte (active-low)
    PAD_REPORT_BUTTONS_LOW = 3,  // the second
    PAD_REPORT_RIGHT_X = 4,      // the right stick
    PAD_REPORT_RIGHT_Y = 5,
    PAD_REPORT_LEFT_X = 6,       // the left stick
    PAD_REPORT_LEFT_Y = 7,
    PAD_REPORT_PRESSURE = 8,     // the twelve pressure bytes (PadPressure order)
    PAD_REPORT_SIZE = 64,
};
#define PAD_BUTTONS_DPAD (PAD_BUTTON_UP | PAD_BUTTON_RIGHT | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT)
// A d-pad diagonal standing in for the stick reaches this far along each axis.
#define DPAD_DIAGONAL_SCALE 0.8f

// The analog sticks: the raw band around the center a resting stick reads in, the reach each
// direction starts with, and the dead zone.
#define STICK_RAW_CENTER_LO 0x60
#define STICK_RAW_CENTER_HI 0xA0
#define STICK_START_REACH 0.75f
#define STICK_DEAD_ZONE 0.35f

// How long after the last button change the button codes are judged, in seconds.
#define BUTTON_CODE_JUDGE_DELAY 1.0f

// ShowPasswordMessage: what it takes to see the password, the byte it is scrambled with, and how long
// it stays.
#define PASSWORD_LEVEL LEVEL_A_PERILOUS_ASCENT
#define PASSWORD_GOALS (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT)
#define PASSWORD_COINS 99
#define PASSWORD_LIVES 0
#define PASSWORD_SCRAMBLE 0x23
#define PASSWORD_MESSAGE_TIME 10.0f
#ifdef VERSION_EU
typedef u8 PasswordLetter;
#else
typedef char PasswordLetter;
#endif

extern const char g_passwordMessageFormat[] = "The password is: %s";

// The directions a stick's widest reach is tracked along.
f32 g_stickDirectionAxes[STICK_DIRECTION_COUNT][2] = {
    { 1.0f, 0.0f },
    { 0.0f, 1.0f },
    { 0.7f, 0.7f },
    { 0.7f, -0.7f },
};

// The button of each pressure byte (PadPressure).
u16 g_padButtonMasks[PAD_PRESSURE_COUNT] = {
    PAD_BUTTON_RIGHT, PAD_BUTTON_LEFT, PAD_BUTTON_UP, PAD_BUTTON_DOWN,
    PAD_BUTTON_TRIANGLE, PAD_BUTTON_CIRCLE, PAD_BUTTON_CROSS, PAD_BUTTON_SQUARE,
    PAD_BUTTON_L1, PAD_BUTTON_R1, PAD_BUTTON_L2, PAD_BUTTON_R2,
};

// The button codes: the same ten buttons, then one or three more that pick the code.
#define BUTTON_CODE_PREFIX \
    PAD_BUTTON_DOWN, PAD_BUTTON_L2, PAD_BUTTON_R2, PAD_BUTTON_CROSS, \
    PAD_BUTTON_DOWN, PAD_BUTTON_L2, PAD_BUTTON_R2, PAD_BUTTON_CROSS, \
    PAD_BUTTON_LEFT, PAD_BUTTON_CIRCLE
u16 g_reloadButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_SELECT };
ButtonCode g_reloadButtonCode = {
    g_reloadButtonSequence,
    ARRAY_COUNT(g_reloadButtonSequence),
    ReloadLevel,
    RELOAD_LEVEL_KEEP_LIVES,
};
u16 g_disableCodesButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_START };
ButtonCode g_disableCodesButtonCode = {
    g_disableCodesButtonSequence,
    ARRAY_COUNT(g_disableCodesButtonSequence),
    DisableButtonCodes,
    0,
};
u16 g_lowGravityButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_LEFT };
ButtonCode g_lowGravityButtonCode = {
    g_lowGravityButtonSequence,
    ARRAY_COUNT(g_lowGravityButtonSequence),
    SetButtonCodeFlags,
    BUTTON_CODE_FLAG_LOW_GRAVITY | BUTTON_CODE_FLAG_RELOAD,
};
u16 g_slipperyObjectsButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_RIGHT };
ButtonCode g_slipperyObjectsButtonCode = {
    g_slipperyObjectsButtonSequence,
    ARRAY_COUNT(g_slipperyObjectsButtonSequence),
    SetButtonCodeFlags,
    BUTTON_CODE_FLAG_SLIPPERY_OBJECTS,
};
u16 g_infiniteCharmsButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_CIRCLE };
ButtonCode g_infiniteCharmsButtonCode = {
    g_infiniteCharmsButtonSequence,
    ARRAY_COUNT(g_infiniteCharmsButtonSequence),
    SetButtonCodeFlags,
    BUTTON_CODE_FLAG_INFINITE_CHARMS,
};
u16 g_allClueBottlesButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_UP };
ButtonCode g_allClueBottlesButtonCode = {
    g_allClueBottlesButtonSequence,
    ARRAY_COUNT(g_allClueBottlesButtonSequence),
    CollectAllClueBottles,
    0,
};
u16 g_allPagesButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_DOWN };
ButtonCode g_allPagesButtonCode = {
    g_allPagesButtonSequence,
    ARRAY_COUNT(g_allPagesButtonSequence),
    SetVaultRewards,
    VAULT_REWARD_ALL,
};
u16 g_allLevelsButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_TRIANGLE };
ButtonCode g_allLevelsButtonCode = {
    g_allLevelsButtonSequence,
    ARRAY_COUNT(g_allLevelsButtonSequence),
    UnlockAllLevels,
    0,
};
u16 g_passwordMessageButtonSequence[] = { BUTTON_CODE_PREFIX, PAD_BUTTON_SQUARE, PAD_BUTTON_SQUARE, PAD_BUTTON_SQUARE };
ButtonCode g_passwordMessageButtonCode = {
    g_passwordMessageButtonSequence,
    ARRAY_COUNT(g_passwordMessageButtonSequence),
    ShowPasswordMessage,
    0,
};

// The effects the button codes have turned on (ButtonCodeFlag).
s32 g_buttonCodeFlags = 0;
// Who reads the live pad (PadRouting); the others read g_blankPadRecord.
s32 g_padRouting = 0;
// What has taken the pad away from play (PadSelectFlag).
s32 g_padSelectFlags = 0;

PadRecord g_padRecord = {};
// A pad that never shows input, for whoever does not get the live one.
PadRecord g_blankPadRecord = {};

// The button codes the pad watches for.
ButtonCode* g_buttonCodes = NULL;
// When the buttons entered so far are judged, 0 when none are.
f32 g_buttonCodeTimer = 0.0f;

// Initializes the pad library and the pad in port 0.
void InitPadSystem(void)
{
    UpdatePadRouting();
    InitPadLibrary(0);
    InitPadRecord(&g_padRecord, 0, 0);
}

// Takes the pad away from play for the given reasons (PadSelectFlag).
void SetPadSelectFlags(s32 bits)
{
    g_padSelectFlags |= bits;
    UpdatePadRouting();
}

// Drops the given reasons for keeping the pad from play (PadSelectFlag).
void ClearPadSelectFlags(u32 mask)
{
    g_padSelectFlags &= ~mask;
    UpdatePadRouting();
}

// Chooses who sees the live pad from what has taken it (g_padSelectFlags).
void UpdatePadRouting()
{
    s32 flags = g_padSelectFlags;
    if ((flags & PAD_SELECT_NONE_MASK) != 0) {
        g_padRouting = 0;
        return;
    }
    if ((flags & PAD_SELECT_MENU) != 0) {
        g_padRouting = PAD_ROUTING_CAMERA | PAD_ROUTING_SCREENS;
        return;
    }
    if ((flags & PAD_SELECT_SCENE) != 0) {
        g_padRouting = PAD_ROUTING_SCREENS;
        return;
    }
    g_padRouting = PAD_ROUTING_ALL;
}

// Sets up the pad of a port and slot, with its library buffer and vibration player, and starts
// looking for a controller.
void InitPadRecord(PadRecord* self, s32 port, s32 slot)
{
    FillMemory(self, 0, sizeof(PadRecord));
    SetPadConnectionState(self, PAD_MODE_SEARCHING, PAD_STEP_IDENTIFY);
    self->port = port;
    self->slot = slot;
    u8* buffer = (u8*)(((sptr)ReservePermanentMemory(PAD_BUFFER_SIZE + PAD_BUFFER_ALIGN) + (PAD_BUFFER_ALIGN - 1))
                       & -PAD_BUFFER_ALIGN);
    self->buffer = buffer;
    OpenPadPort(self->port, self->slot, buffer);
    self->patternPlayer = (PadPatternPlayer*)ReservePermanentMemory(sizeof(PadPatternPlayer));
    self->patternsEnabled = 1;
}

// Runs the pad's connection once a frame. Searching, it identifies the controller and, one step at a
// time, locks its analog mode, sets up its vibration motors and turns on its pressure-sensitive
// buttons, waiting on each request; ready, it reads the pad and plays the vibration pattern. It starts
// over when the pad is gone, a set-up step takes too long, or reading the pad fails.
void UpdatePadConnection(PadRecord* self)
{
    u8 actuators[16];
    if (self->connectionMode == PAD_MODE_OFF) {
        return;
    }
    s32 ready = 0;
    s32 slotState = GetPadSlotState(self->port, self->slot);
    if (slotState == PAD_SLOT_STATE_STABLE || slotState == PAD_SLOT_STATE_FINDCTP1) {
        ready = 1;
    }
    s32 step = self->connectionStep;
    if (self->connectionMode != PAD_MODE_READY && step != PAD_STEP_IDENTIFY
        && g_gameClock.elapsed - self->connectionChangeTime >= PAD_SETUP_TIMEOUT) {
        slotState = PAD_SLOT_STATE_DISCONNECT;
    }
    if (step != PAD_STEP_IDENTIFY && slotState == PAD_SLOT_STATE_DISCONNECT) {
        SetPadConnectionState(self, PAD_MODE_SEARCHING, PAD_STEP_IDENTIFY);
    }
    // Bug: while the pad is away the record keeps its last buttons, presses and sticks as if they were still held.
    if (!ready) {
        return;
    }
    s32 mode = self->connectionMode;
    s32 nextStep = self->connectionStep;
    switch (mode) {
    case PAD_MODE_SEARCHING:
        switch (nextStep) {
        // A pad with no modes to choose from is used at once, for its buttons only; one with modes
        // goes on to have its analog mode locked.
        case PAD_STEP_IDENTIFY: {
            s32 id = GetPadModeInfo(self->port, self->slot, PAD_MODE_INFO_TYPE, 0);
            if (id != 0) {
                s32 currentModeId = GetPadModeInfo(self->port, self->slot, PAD_MODE_INFO_CURRENT_ID, 0);
                if (currentModeId > 0) {
                    id = currentModeId;
                }
                if (id == PAD_ID_DIGITAL || id == PAD_ID_ANALOG) {
                    nextStep = PAD_STEP_DIGITAL;
                    mode = PAD_MODE_READY;
                    if (currentModeId != 0) {
                        mode = PAD_MODE_SEARCHING;
                    }
                }
            }
            break;
        }
        case PAD_STEP_DIGITAL:
            if (RequestPadMode(self->port, self->slot, PAD_MAIN_MODE_ANALOG, PAD_MODE_LOCK) == 1) {
                mode = PAD_MODE_WAITING;
            }
            break;
        // Map the DualShock's two motors, the small one that is on or off and the large one with a
        // speed, to the first two vibration bytes. A pad without them is used as it is.
        case PAD_STEP_ANALOG: {
            s32 count = GetPadActuatorInfo(self->port, self->slot, -1, PAD_ACTUATOR_COUNT);
            if (count != 2
                || GetPadActuatorInfo(self->port, self->slot, 0, PAD_ACTUATOR_FUNCTION) != 1
                || GetPadActuatorInfo(self->port, self->slot, 0, PAD_ACTUATOR_SUBFUNCTION) != 2
                || GetPadActuatorInfo(self->port, self->slot, 0, PAD_ACTUATOR_DATA_SIZE) != 0
                || GetPadActuatorInfo(self->port, self->slot, 1, PAD_ACTUATOR_FUNCTION) != 1
                || GetPadActuatorInfo(self->port, self->slot, 1, PAD_ACTUATOR_SUBFUNCTION) != 1
                || GetPadActuatorInfo(self->port, self->slot, 1, PAD_ACTUATOR_DATA_SIZE) != 1) {
                mode = PAD_MODE_READY;
                break;
            }
            FillMemory(actuators, PAD_ACTUATOR_UNMAPPED, PAD_ACTUATOR_BYTES);
            for (s32 i = 0; i < count; i++) {
                actuators[i] = i;
            }
            if (RequestPadActuatorMap(self->port, self->slot, actuators) == 1) {
                mode = PAD_MODE_WAITING;
            }
            break;
        }
        // Have the buttons report their pressure, on a pad that can.
        case PAD_STEP_VIBRATION:
            if (SupportsPadPressure(self->port, self->slot) != 1) {
                mode = PAD_MODE_READY;
                break;
            }
            if (RequestPadPressure(self->port, self->slot) == 1) {
                mode = PAD_MODE_WAITING;
            }
            break;
        }
        break;
    // Once the request is done the next step follows; if it failed the step is tried again.
    case PAD_MODE_WAITING:
        switch (GetPadRequestState(self->port, self->slot)) {
        case PAD_REQUEST_COMPLETE:
            switch (self->connectionStep) {
            case PAD_STEP_DIGITAL:
                nextStep = PAD_STEP_ANALOG;
                mode = PAD_MODE_SEARCHING;
                break;
            case PAD_STEP_ANALOG:
                nextStep = PAD_STEP_VIBRATION;
                mode = PAD_MODE_SEARCHING;
                break;
            case PAD_STEP_VIBRATION:
                nextStep = PAD_STEP_PRESSURE;
                mode = PAD_MODE_READY;
                break;
            default:
                nextStep = PAD_STEP_IDENTIFY;
                break;
            }
            break;
        case PAD_REQUEST_FAILED:
            mode = PAD_MODE_SEARCHING;
            break;
        case PAD_REQUEST_BUSY:
            break;
        default:
            nextStep = PAD_STEP_IDENTIFY;
            break;
        }
        break;
    case PAD_MODE_READY:
        if (PollPadInput(self) != 0) {
            if (self->patternsEnabled != 0 && self->connectionStep >= PAD_STEP_VIBRATION) {
                UpdatePadPatternPlayer(self->patternPlayer);
            }
        } else {
            mode = PAD_MODE_SEARCHING;
            nextStep = PAD_STEP_IDENTIFY;
        }
        break;
    }
    SetPadConnectionState(self, mode, nextStep);
}

// Moves the pad's connection to a mode and step, if either changes. Going back to identifying the
// controller forgets its type; setting up its motors claims the vibration player; becoming ready
// forgets the buttons and sticks.
void SetPadConnectionState(PadRecord* self, s32 mode, s32 step)
{
    s32 newMode = mode;
    if (mode == self->connectionMode && step == self->connectionStep) {
        return;
    }
    if (step == PAD_STEP_IDENTIFY) {
        self->deviceType = 0;
        newMode = PAD_MODE_SEARCHING;
    }
    if (self->connectionStep < PAD_STEP_VIBRATION && step >= PAD_STEP_VIBRATION) {
        ClaimPadPatternPlayer(self->patternPlayer, self->port, self->slot);
    }
    if (newMode == PAD_MODE_READY) {
        self->lastReadTime = 0.0f;
        self->secondStickActive = 0;
        self->stickActive = 0;
        self->buttons = 0;
        for (u32 i = 0; i < STICK_DIRECTION_COUNT; i++) {
            self->secondStickRanges[i].lo = -STICK_START_REACH;
            self->stickRanges[i].lo = -STICK_START_REACH;
            self->secondStickRanges[i].hi = STICK_START_REACH;
            self->stickRanges[i].hi = STICK_START_REACH;
        }
    }
    self->connectionMode = newMode;
    self->connectionStep = step;
    self->connectionChangeTime = g_gameClock.elapsed;
}

// Reads an analog stick (raw bytes 0 to 255, 128 centered, y down) into a direction and a response
// from 0 to 1. The response is how far it reaches toward the widest reach seen so far along four
// directions: 0 up to 35% of that reach, 1 from 85% on. A worn or miscentered stick reads as
// centered until it has left the center or moved.
void ReadAnalogStick(PadRecord* pad, u8 rawX, u8 rawY, f32* outX, f32* outY, f32* outMagnitude,
                     u8* prevRawX, u8* prevRawY, s32* active, ValueRange* ranges)
{
    f32 stickX, stickY;
    if (*active == 0) {
        s32 moved = 0;
        if (pad->lastReadTime != 0.0f
            && (rawX != *prevRawX || rawY != *prevRawY
                || rawX < STICK_RAW_CENTER_LO || rawX > STICK_RAW_CENTER_HI
                || rawY < STICK_RAW_CENTER_LO || rawY > STICK_RAW_CENTER_HI)) {
            moved = 1;
        }
        *active = moved;
    }
    // From -1 to 1, y up.
    if (*active != 0) {
        stickX = 2.0f * (f32)rawX * (1.0f / 255.0f) + -1.0f;
        stickY = 1.0f - 2.0f * (f32)rawY * (1.0f / 255.0f);
    } else {
        stickX = 0.0f;
        stickY = 0.0f;
    }
    // The furthest reach along the four directions, as a fraction of the widest seen each way.
    f32 xSq = stickX * stickX;
    f32 ySq = stickY * stickY;
    f32 furthest = 0.0f;
    f32 length;   // the projection on each direction, then the stick's length
    f32 response; // the projection's fraction of its widest reach, then the response
    for (u32 i = 0; i < STICK_DIRECTION_COUNT; i++) {
        length = stickX * g_stickDirectionAxes[i][0] + stickY * g_stickDirectionAxes[i][1];
        if (length >= 0.0f) {
            if (ranges[i].hi < length) {
                ranges[i].hi = length;
            }
            response = length / ranges[i].hi;
        } else {
            if (length < ranges[i].lo) {
                ranges[i].lo = length;
            }
            response = length / ranges[i].lo;
        }
        if (furthest < response) {
            furthest = response;
        }
    }
    response = ClampBetween((furthest - STICK_DEAD_ZONE) * 2.0f, 0.0f, 1.0f);
    *outMagnitude = response;
    length = Fpu::Sqrt(xSq + ySq);
    if (length > 0.0001f) {
        *outX = response * stickX / length;
        *outY = response * stickY / length;
    } else {
        *outX = *outY = 0.0f;
    }
    *prevRawX = rawX;
    *prevRawY = rawY;
}

// Reads the pad: its buttons, sticks and button pressures, as far as it is set up for them. The d-pad
// stands in for the left stick, unless the player steers the camera itself. Returns 0 when the controller
// is another type than before or has not answered for PAD_READ_TIMEOUT.
s32 PollPadInput(PadRecord* self)
{
    u8 report[PAD_REPORT_SIZE];
    u8* reportBytes = report;
    u16 previous;
    u16 current;

    FillMemory(reportBytes, 0, PAD_REPORT_SIZE);
    s32 result = 1;
    if (ReadPadReport(self->port, self->slot, reportBytes) > 0) {
        // A button's bit is clear while it is down.
        previous = self->buttons;
        self->buttons = ~((report[PAD_REPORT_BUTTONS_HIGH] << 8) | report[PAD_REPORT_BUTTONS_LOW]);
        if (self->deviceType != 0) {
            if (self->deviceType != report[PAD_REPORT_TYPE]) {
                result = 0;
            }
        }
        self->deviceType = report[PAD_REPORT_TYPE];
        if (self->connectionStep == PAD_STEP_PRESSURE) {
            CopyMemory(self->pressure, report + PAD_REPORT_PRESSURE, sizeof(self->pressure));
        }
        current = self->buttons;
        self->pressed = current & ~previous;
        self->released = previous & ~current;
        if (self->connectionStep >= PAD_STEP_ANALOG) {
            ReadAnalogStick(self, report[PAD_REPORT_LEFT_X], report[PAD_REPORT_LEFT_Y],
                            &self->stickX, &self->stickY, &self->stickMagnitude,
                            &self->stickPrevRawX, &self->stickPrevRawY,
                            &self->stickActive, self->stickRanges);
            ReadAnalogStick(self, report[PAD_REPORT_RIGHT_X], report[PAD_REPORT_RIGHT_Y],
                            &self->secondStickX, &self->secondStickY, &self->secondStickMagnitude,
                            &self->secondStickPrevRawX, &self->secondStickPrevRawY,
                            &self->secondStickActive, self->secondStickRanges);
        } else {
            self->secondStickX = self->secondStickY = self->secondStickMagnitude =
                self->stickX = self->stickY = self->stickMagnitude = 0.0f;
        }
        if (!g_camera || g_camera->controllerCount == 0 || g_camera->controllers[0].controller != &g_camera->idleController) {
            if ((self->buttons & PAD_BUTTONS_DPAD) != 0) {
                self->stickX = self->stickY = self->stickMagnitude = 0.0f;
                if ((self->buttons & PAD_BUTTON_LEFT) != 0) {
                    self->stickX = -1.0f;
                } else if ((self->buttons & PAD_BUTTON_RIGHT) != 0) {
                    self->stickX = 1.0f;
                }
                if ((self->buttons & PAD_BUTTON_UP) != 0) {
                    self->stickY = 1.0f;
                } else if ((self->buttons & PAD_BUTTON_DOWN) != 0) {
                    self->stickY = -1.0f;
                }
                if (self->stickX * self->stickY != 0.0f) {
                    self->stickX *= DPAD_DIAGONAL_SCALE;
                    self->stickY *= DPAD_DIAGONAL_SCALE;
                }
                self->stickMagnitude = 1.0f;
            }
        }
        AdvanceButtonCodes(self, previous);
        self->lastReadTime = g_gameClock.elapsed;
        if (self->buttons != 0 || self->stickMagnitude != 0.0f || self->secondStickMagnitude != 0.0f) {
            self->lastActiveTime = g_gameClock.elapsed;
        }
    } else {
        if (g_gameClock.elapsed - self->lastReadTime >= PAD_READ_TIMEOUT) {
            result = 0;
        }
    }
    return result;
}

// Takes the given buttons' presses, so that no other reader reacts to them this frame.
void ClearPadPressedBits(PadRecord* self, u32 buttons)
{
    u16 mask = buttons;
    self->pressed &= ~mask;
}

// Plays a vibration pattern (g_padPatterns) for the given seconds, if the pad can vibrate.
void StartPadRecordPattern(PadRecord* self, s32 pattern, f32 duration)
{
    if (self->patternsEnabled == 0) {
        return;
    }
    if (self->connectionStep < PAD_STEP_VIBRATION) {
        return;
    }
    if (self->connectionMode != PAD_MODE_READY) {
        return;
    }
    StartPadPatternFromTable(self->patternPlayer, pattern, duration);
}

// Forgets the direction being held (GetPadHorizontalStep, GetPadVerticalStep), so the next press
// steps at once.
void ResetPadStepRepeat(PadRecord* self)
{
    self->stepX = 0;
    self->stepY = 0;
}

// Stepping through a menu: the delay before the first repeat, the shortest delay, and how far the
// stick must reach to start and to keep stepping.
#define STEP_FIRST_DELAY 0.3333f
#define STEP_MIN_DELAY 0.1f
#define STEP_START_REACH 0.8f
#define STEP_HOLD_REACH 0.25f

// What stepping along one axis reads and keeps. Up is -1 on the vertical axis, where the stick reads
// 1.
static inline s32& AxisStep(PadRecord* pad, s32 vertical)
{
    return vertical ? pad->stepY : pad->stepX;
}

static inline f32& AxisNextStepTime(PadRecord* pad, s32 vertical)
{
    return vertical ? pad->nextStepTimeY : pad->nextStepTimeX;
}

static inline f32& AxisStepDelay(PadRecord* pad, s32 vertical)
{
    return vertical ? pad->stepDelayY : pad->stepDelayX;
}

static inline f32 AxisAlong(PadRecord* pad, s32 vertical)
{
    return vertical ? pad->stickY : pad->stickX;
}

static inline f32 AxisAcross(PadRecord* pad, s32 vertical)
{
    return vertical ? pad->stickX : pad->stickY;
}

static inline u16 AxisNegativeButton(s32 vertical)
{
    return vertical ? PAD_BUTTON_UP : PAD_BUTTON_LEFT;
}

static inline u16 AxisPositiveButton(s32 vertical)
{
    return vertical ? PAD_BUTTON_DOWN : PAD_BUTTON_RIGHT;
}

// Returns a step along one axis, -1 or 1, or 0 for none: at once when the d-pad is pressed or the stick is
// pushed far enough and mostly along the axis, then again and again while it is held, each repeat
// after two thirds of the last delay.
static inline s32 StepPadAxis(PadRecord* self, s32 vertical)
{
    f32 delay;
    if (AxisStep(self, vertical) == 0) {
        u16 pressed = self->pressed;
        if (pressed & AxisNegativeButton(vertical)) {
            ClearPadPressedBits(self, AxisNegativeButton(vertical));
            AxisStep(self, vertical) = -1;
        } else if (pressed & AxisPositiveButton(vertical)) {
            ClearPadPressedBits(self, AxisPositiveButton(vertical));
            AxisStep(self, vertical) = 1;
        } else if (self->stickMagnitude >= STEP_START_REACH) {
            f32 alongReach = fabsf(AxisAlong(self, vertical));
            f32 acrossReach = fabsf(AxisAcross(self, vertical));
            if (acrossReach < alongReach) {
                if (vertical ? (self->stickY > 0.0f) : (self->stickX < 0.0f)) {
                    AxisStep(self, vertical) = -1;
                } else {
                    AxisStep(self, vertical) = 1;
                }
            }
        }
        if (AxisStep(self, vertical) != 0) {
            delay = STEP_FIRST_DELAY;
            AxisStepDelay(self, vertical) = delay;
            AxisNextStepTime(self, vertical) = g_gameClock.elapsed + delay;
        }
    } else {
        s32 held = 0;
        if (AxisStep(self, vertical) < 0) {
            if (self->buttons & AxisNegativeButton(vertical)) {
                held = 1;
            } else if (self->stickMagnitude >= STEP_HOLD_REACH) {
                f32 alongReach = fabsf(AxisAlong(self, vertical));
                f32 acrossReach = fabsf(AxisAcross(self, vertical));
                if (acrossReach < alongReach) {
                    if (vertical ? (self->stickY > 0.0f) : (self->stickX < 0.0f)) {
                        held = 1;
                    }
                }
            }
        } else if (self->buttons & AxisPositiveButton(vertical)) {
            held = 1;
        } else if (self->stickMagnitude >= STEP_HOLD_REACH) {
            f32 alongReach = fabsf(AxisAlong(self, vertical));
            f32 acrossReach = fabsf(AxisAcross(self, vertical));
            if (acrossReach < alongReach) {
                if (vertical ? (self->stickY < 0.0f) : (self->stickX > 0.0f)) {
                    held = 1;
                }
            }
        }
        if (held == 0) {
            AxisStep(self, vertical) = 0;
        } else if (AxisNextStepTime(self, vertical) <= g_gameClock.elapsed) {
            f32 shorter = 2.0f * AxisStepDelay(self, vertical) * (1.0f / 3.0f);
            delay = ClampBetween(shorter, STEP_MIN_DELAY, STEP_FIRST_DELAY);
            AxisStepDelay(self, vertical) = delay;
            AxisNextStepTime(self, vertical) = g_gameClock.elapsed + delay;
        } else {
            return 0;
        }
    }
    return AxisStep(self, vertical);
}

// Returns the step to take through a menu's choices from left to right: -1, 0 or 1.
s32 GetPadHorizontalStep(PadRecord* self)
{
    return StepPadAxis(self, 0);
}

// Returns the step to take through a menu's choices from top to bottom: -1, 0 or 1.
s32 GetPadVerticalStep(PadRecord* self)
{
    return StepPadAxis(self, 1);
}

// Returns how hard a button (PadPressure) is pressed, from 0 to 1. On a pad that does not report pressures it
// is always 1 while down.
f32 GetPadButtonPressure(PadRecord* self, s32 pressureIndex)
{
    if (self->buttons & g_padButtonMasks[pressureIndex]) {
        if (self->connectionStep >= PAD_STEP_PRESSURE) {
            s32 pressure = 1;
            if (pressure < self->pressure[pressureIndex]) {
                pressure = self->pressure[pressureIndex];
            }
            return (f32)pressure * (1.0f / 255.0f);
        }
        return 1.0f;
    }
    return 0.0f;
}

// Adds a button code to those the pad watches for, unless it is there already.
void AddButtonCode(ButtonCode* code)
{
    ButtonCode* listed = g_buttonCodes;
    while (listed) {
        if (code == listed) {
            return;
        }
        listed = listed->next;
    }
    code->next = g_buttonCodes;
    g_buttonCodes = code;
    if (g_padRecord.buttons == code->buttons[0]) {
        code->pos = 1;
    } else {
        code->pos = 0;
    }
}

// Puts every button code back to its start.
void ResetButtonCodes(void)
{
    ButtonCode* code = g_buttonCodes;
    while (code) {
        code->pos = 0;
        code = code->next;
    }
}

// Moves on each button code of a list whose next button is the only one held; the others start over.
static inline void StepButtonCodes(ButtonCode* code)
{
    do {
        s32 matched = code->pos;
        if (matched < code->length) {
            if (g_padRecord.buttons == code->buttons[matched]) {
                code->pos = matched + 1;
            } else {
                code->pos = 0;
            }
        }
        code = code->next;
    } while (code);
}

// Moves the button codes on when the main pad's buttons change to others. They are judged once no
// button has changed for a while (RunCompletedButtonCode).
void AdvanceButtonCodes(PadRecord* self, s32 previousButtons)
{
    u16 previous = previousButtons;
    ButtonCode* first = g_buttonCodes;
    if (!first) {
        return;
    }
    if (self != &g_padRecord) {
        return;
    }
    u16 held = self->buttons;
    if (previous == held || held == 0) {
        return;
    }
    StepButtonCodes(first);
    g_buttonCodeTimer = g_gameClock.elapsed + BUTTON_CODE_JUDGE_DELAY;
}

// Judges the buttons entered, once their time has come: runs the longest code they complete, with a
// sound, and starts all the codes over. Also takes the codes marked for it off the list.
void RunCompletedButtonCode(void)
{
    if (g_buttonCodeTimer == 0.0f || !(g_buttonCodeTimer <= g_gameClock.elapsed)) {
        return;
    }
    ButtonCode* longest = NULL;
    ButtonCode** link = &g_buttonCodes;
    ButtonCode* code = g_buttonCodes;
    while (code) {
        if (code->drop != 0) {
            *link = code->next;
            code->pos = 0;
            code->drop = 0;
            code->next = NULL;
        } else {
            if (code->pos >= code->length && (!longest || longest->length < code->length)) {
                longest = code;
            }
            link = &code->next;
        }
        code = *link;
    }
    if (longest) {
        StartSoundEffect(SOUND_EFFECT_MENU_MOVE, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f,
                         0.0f, 0.0f, NULL, NULL);
        longest->fn(longest->arg);
    }
    ResetButtonCodes();
    g_buttonCodeTimer = 0.0f;
}

// A button code's effect: turns every code's effect off and reloads the level.
void DisableButtonCodes(s32)
{
    g_buttonCodeFlags = 0;
    ReloadLevel(RELOAD_LEVEL_KEEP_LIVES);
}

// A button code's effect: turns on the given ButtonCodeFlag bits. BUTTON_CODE_FLAG_RELOAD is not kept
// but reloads the level.
void SetButtonCodeFlags(s32 flags)
{
    g_buttonCodeFlags |= (flags & ~BUTTON_CODE_FLAG_RELOAD);
    if (flags & BUTTON_CODE_FLAG_RELOAD) {
        ReloadLevel(RELOAD_LEVEL_KEEP_LIVES);
    }
}

// A button code's effect: shows the password, "chetkido", as a button hint. It works
// only in A Perilous Ascent, with the story done, every vault opened, 99 coins and no lives left.
void ShowPasswordMessage(s32)
{
    char text[64];
    PasswordLetter password[16];

    if (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == PASSWORD_LEVEL) {
        if ((ComputeCompletedGoals() & PASSWORD_GOALS) == PASSWORD_GOALS) {
            if (g_saveData->coins == PASSWORD_COINS && g_saveData->lives == PASSWORD_LIVES) {
                PasswordLetter* letter = password;
                CopyString((char*)letter, g_scrambledPassword);
                while (*letter != 0) {
                    *letter ^= PASSWORD_SCRAMBLE;
                    letter++;
                }
                FormatToString(text, g_passwordMessageFormat, password);
#ifdef VERSION_EU
                SetScreenElementByteText(&g_buttonHintElement, text);
#else
                g_buttonHintElement.vt->setText(&g_buttonHintElement, text);
#endif
                SetScreenElementHoldTime(&g_buttonHintElement, PASSWORD_MESSAGE_TIME);
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            }
        }
    }
}

// Has the pad watch for all the game's button codes.
void RegisterButtonCodes(void)
{
    AddButtonCode(&g_reloadButtonCode);
    AddButtonCode(&g_disableCodesButtonCode);
    AddButtonCode(&g_lowGravityButtonCode);
    AddButtonCode(&g_slipperyObjectsButtonCode);
    AddButtonCode(&g_infiniteCharmsButtonCode);
    AddButtonCode(&g_allClueBottlesButtonCode);
    AddButtonCode(&g_allPagesButtonCode);
    AddButtonCode(&g_allLevelsButtonCode);
    AddButtonCode(&g_passwordMessageButtonCode);
}
