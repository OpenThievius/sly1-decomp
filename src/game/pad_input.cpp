// SPDX-License-Identifier: CC0-1.0
// The file from 0x16E0B8 to 0x16F608: the pads (set-up, connection, polling, repeat steps and
// analog values, include/pad_record.h) and the button codes (include/button_code.h). Its name
// is ours, after the pad input it reads.
#include "common.h"
#include "button_code.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
#include "pad_library.h"
#include "game_progress.h"
#include "screen_element.h"
#include "asm_func.h"
#include "fpu.h"
#include "libm.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/object_gatherer.h"
#include "functions/on_off_object.h"
#include "functions/pair_controller.h"
#include "functions/text_format.h"
#include "functions/sound_system.h"
#include "functions/screen_element.h"

// The pad library's buffer for a pad (InitPadRecord): its size and the alignment it needs.
#define PAD_BUFFER_SIZE 0x100
#define PAD_BUFFER_ALIGN 0x40
// The bytes of a vibration pattern player (pair_controller.cpp).
#define PAD_PATTERN_PLAYER_SIZE 0x20
// How long a set-up step may take before the connection starts over, in seconds; and how long no
// read may work before the pad counts as lost.
#define PAD_SETUP_TIMEOUT 2.0f
#define PAD_READ_TIMEOUT 2.0f

// The pad library's answers and arguments, by its public documentation's meaning.
// (The slot and request states: pad_library.h.)
enum PadInfoKind {
    PAD_INFO_ID = 1,          // ReadPadModeTable: the controller's id
    PAD_INFO_EXTENDED_ID = 2, // and its extended id (0 without one)
};
enum PadControllerId {
    PAD_ID_DIGITAL = 4, // a digital pad
    PAD_ID_ANALOG = 7,  // an analog pad (DualShock)
};
enum PadMainMode {
    PAD_MAIN_MODE_ANALOG = 1, // SendPadSetModeCommand's mode: analog
    PAD_MAIN_MODE_LOCK = 3,   // and its lock: the pad's own mode button is ignored
};
enum PadActuatorInfo {
    PAD_ACTUATOR_COUNT = 0,    // ReadPadActuatorTable with index -1: how many actuators
    PAD_ACTUATOR_FUNCTION = 1, // an actuator's function (1: vibration)
    PAD_ACTUATOR_SUB = 2,      // its kind of control
    PAD_ACTUATOR_SIZE = 3,     // the bytes of data it takes
};

// The bytes of a pad's report (ReadPadFrame, public DualShock 2 documentation).
enum PadReportByte {
    PAD_REPORT_TYPE = 1,         // the controller type and report length
    PAD_REPORT_BUTTONS_HIGH = 2, // the first button byte (active-low)
    PAD_REPORT_BUTTONS_LOW = 3,  // the second
    PAD_REPORT_RIGHT_X = 4,      // the right stick
    PAD_REPORT_RIGHT_Y = 5,
    PAD_REPORT_LEFT_X = 6,       // the left stick
    PAD_REPORT_LEFT_Y = 7,
    PAD_REPORT_PRESSURE = 8,     // the twelve pressure bytes (PadPressure order)
    PAD_REPORT_SIZE = 0x40,      // the buffer PollPadInput reads into
};
#define PAD_BUTTONS_DPAD (PAD_BUTTON_UP | PAD_BUTTON_RIGHT | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT)
// A d-pad diagonal standing in for the stick reaches this far along each axis.
#define DPAD_DIAGONAL_SCALE 0.8f

// The analog sticks (ReadAnalogStick): the raw band around the center a resting stick reads in,
// the directions whose widest reaches it tracks, the reach each starts at, and the dead zone.
#define STICK_RAW_CENTER_LO 0x60
#define STICK_RAW_CENTER_HI 0xA0
#define STICK_DIRECTION_COUNT 4
#define STICK_START_REACH 0.75f
#define STICK_DEAD_ZONE 0.35f

extern const char g_scrambledPassword[24];

// The button codes: how long after the last button change they are judged, in seconds, and the
// sound a code that took plays.
#define BUTTON_CODE_JUDGE_DELAY 1.0f
#define BUTTON_CODE_SOUND 0x79

// ShowPasswordMessage: the level it works in (episode 4, level 0, as episodeIndex << 8 |
// levelIndex), the goals it needs, the coins and lives it needs, the byte the password is
// scrambled with, and how long the message stays.
#define PASSWORD_LEVEL 0x400
#define PASSWORD_GOALS (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT)
#define PASSWORD_COINS 99
#define PASSWORD_LIVES 0
#define PASSWORD_SCRAMBLE 0x23
#define PASSWORD_MESSAGE_TIME 10.0f
// The password's letters as ShowPasswordMessage decodes them: PAL reads them unsigned.
#ifdef VERSION_EU
typedef u8 PasswordLetter;
#else
typedef char PasswordLetter;
#endif

// The pad library's calls, and the memory fill.
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 InitPadLibrary(s32 mode);
extern "C" s32 OpenPadPort(s32 port, s32 slot, u8* buffer);
extern "C" s32 GetPadSlotState(s32 port, s32 slot);
extern "C" s32 ReadPadModeTable(s32 port, s32 slot, s32 kind, s32 index);
extern "C" s32 SendPadSetModeCommand(s32 port, s32 slot, s32 word0, s32 word1);
extern "C" s32 ReadPadActuatorTable(s32 port, s32 slot, s32 index, s32 kind);
extern "C" s32 SendPadActuatorTableCommand(s32 port, s32 slot, u8* src);
extern "C" s32 HasFullPadMask(s32 port, s32 slot);
extern "C" s32 SendFullPadMask(s32 port, s32 slot);
extern "C" s32 ReadPadCommandResult(s32 port, s32 slot);
extern "C" s32 ReadPadFrame(s32 port, s32 slot, u8* data);

// This file's functions, named before their definitions.
void DisableButtonCodes(void);
void SetButtonCodeFlags(s32 flags);
void ShowPasswordMessage(void);
void UpdatePadRouting(void);
void InitPadRecord(PadRecord* self, s32 port, s32 slot);
void SetPadConnectionState(PadRecord* self, s32 mode, s32 step);
s32 PollPadInput(PadRecord* self);
void AdvanceButtonCodes(PadRecord* self, s32 previousButtons);

// The pad and button-code file: the pad records g_padRecord and g_blankPadRecord, their connection
// state machine and input polling, the repeating step readers, and the cheat-code list with its
// nine slots. Its .rodata is the password message (0x24A848); its .data runs from 0x262A30 to
// 0x262E10, in this order: the stick-response floats ReadAnalogStick reads, the button masks,
// the code sequences with their slots, the flags, the two records, the list head and the timer.

extern const char g_passwordMessageFormat[24] = "The password is: %s";
f32 g_stickDirectionAxes[8] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.699999988f, 0.699999988f, 0.699999988f, -0.699999988f };

// The button of each of the pad's pressure bytes, in their order (GetPadButtonAnalog).
u16 g_padButtonMasks[12] = {
    PAD_BUTTON_RIGHT, PAD_BUTTON_LEFT, PAD_BUTTON_UP, PAD_BUTTON_DOWN,
    PAD_BUTTON_TRIANGLE, PAD_BUTTON_CIRCLE, PAD_BUTTON_CROSS, PAD_BUTTON_SQUARE,
    PAD_BUTTON_L1, PAD_BUTTON_R1, PAD_BUTTON_L2, PAD_BUTTON_R2,
};

// The debug button codes (include/button_code.h). Each is entered on the pad during play: the same
// ten buttons, then one or three more that pick the code. Zeros pad each sequence to a multiple of
// 8 bytes.
#define BUTTON_CODE_PREFIX \
    PAD_BUTTON_DOWN, PAD_BUTTON_L2, PAD_BUTTON_R2, PAD_BUTTON_CROSS, \
    PAD_BUTTON_DOWN, PAD_BUTTON_L2, PAD_BUTTON_R2, PAD_BUTTON_CROSS, \
    PAD_BUTTON_LEFT, PAD_BUTTON_CIRCLE
u16 g_reloadButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_SELECT };
ButtonCodeSlot g_reloadButtonCode = { { g_reloadButtonSequence, 0xB, (ButtonCodeFn)ReloadLevel, 0x0 } };
u16 g_disableCodesButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_START };
ButtonCodeSlot g_disableCodesButtonCode = { { g_disableCodesButtonSequence, 0xB, (ButtonCodeFn)DisableButtonCodes, 0x0 } };
u16 g_lowGravityButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_LEFT };
ButtonCodeSlot g_lowGravityButtonCode = { { g_lowGravityButtonSequence, 0xB, (ButtonCodeFn)SetButtonCodeFlags, BUTTON_CODE_FLAG_LOW_GRAVITY | BUTTON_CODE_FLAG_RELOAD } };
u16 g_slipperyObjectsButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_RIGHT };
ButtonCodeSlot g_slipperyObjectsButtonCode = { { g_slipperyObjectsButtonSequence, 0xB, (ButtonCodeFn)SetButtonCodeFlags, BUTTON_CODE_FLAG_SLIPPERY_OBJECTS } };
u16 g_infiniteCharmsButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_CIRCLE };
ButtonCodeSlot g_infiniteCharmsButtonCode = { { g_infiniteCharmsButtonSequence, 0xB, (ButtonCodeFn)SetButtonCodeFlags, BUTTON_CODE_FLAG_INFINITE_CHARMS } };
u16 g_allClueBottlesButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_UP };
ButtonCodeSlot g_allClueBottlesButtonCode = { { g_allClueBottlesButtonSequence, 0xB, (ButtonCodeFn)CollectAllClueBottles, 0x0 } };
u16 g_allPagesButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_DOWN };
ButtonCodeSlot g_allPagesButtonCode = { { g_allPagesButtonSequence, 0xB, (ButtonCodeFn)SetVaultRewards, VAULT_REWARD_ALL } };
u16 g_allLevelsButtonSequence[12] = { BUTTON_CODE_PREFIX, PAD_BUTTON_TRIANGLE };
ButtonCodeSlot g_allLevelsButtonCode = { { g_allLevelsButtonSequence, 0xB, (ButtonCodeFn)UnlockAllLevels, 0x0 } };
u16 g_passwordMessageButtonSequence[16] = { BUTTON_CODE_PREFIX, PAD_BUTTON_SQUARE, PAD_BUTTON_SQUARE, PAD_BUTTON_SQUARE };
ButtonCode g_passwordMessageButtonCode = { g_passwordMessageButtonSequence, 0xD, (ButtonCodeFn)ShowPasswordMessage, 0x0 };
// size: s32 flags, word accesses only
s32 g_buttonCodeFlags = 0;
// size: s32 flags, word accesses only
s32 g_padRouting = 0;
// size: s32 flags, word accesses only
s32 g_padSelectFlags = 0;
PadRecord g_padRecord = {};
// size: chosen with g_padRecord as the same pad pointer (conditional), 0xC4 to the next label
PadRecord g_blankPadRecord = {};

ButtonCode* g_buttonCodes = 0;

// The time the button code sequence in progress is judged at, 0 when none is in progress; the
// zeros after it, up to player.cpp's 16-aligned .data, are the linker's padding.
f32 g_buttonCodeTimer = 0.0f;

// Sets the pad routing, initializes the pad library and the main pad record (port 0, slot 0).
void InitPadSystem(void)
{
    UpdatePadRouting();
    InitPadLibrary(0);
    InitPadRecord(&g_padRecord, 0, 0);
}

// Takes the pad for the given PadSelectFlag bits and updates the routing.
void SetPadSelectFlags(s32 bits)
{
    g_padSelectFlags |= bits;
    UpdatePadRouting();
}

// Gives back the pad for the given PadSelectFlag bits and updates the routing.
void ClearPadSelectFlags(u32 mask)
{
    g_padSelectFlags &= ~mask;
    UpdatePadRouting();
}

// Chooses which readers see the live pad (g_padRouting) from the pad-select flags: none while an
// entry queue holds it or a level loads, the camera and the screens while a menu is open, only the
// screens (the element stack, the fade, a sequence's skip) while a scene holds the player,
// otherwise everyone.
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

// Initializes a pad record for the given port and slot: clears it, allocates its 64-byte-aligned
// buffer for the pad library and its vibration pattern player, and opens the pad port. The
// connection starts searching (PAD_MODE_SEARCHING, PAD_STEP_IDENTIFY). InitPadSystem runs it.
void InitPadRecord(PadRecord* self, s32 port, s32 slot)
{
    FillMemory(self, 0, sizeof(PadRecord));
    SetPadConnectionState(self, PAD_MODE_SEARCHING, PAD_STEP_IDENTIFY);
    self->port = port;
    self->slot = slot;
    u8* buffer = (u8*)(((sptr)ReservePermanentMemory(PAD_BUFFER_SIZE + PAD_BUFFER_ALIGN) + (PAD_BUFFER_ALIGN - 1)) & -PAD_BUFFER_ALIGN);
    self->buffer = buffer;
    OpenPadPort(self->port, self->slot, buffer);
    self->patternPlayer = (PadPatternPlayer*)ReservePermanentMemory(PAD_PATTERN_PLAYER_SIZE);
    self->patternsEnabled = 1;
}

// Runs the pad's connection state machine for g_padRecord, once a frame from RunMainLoop and from
// PlayMovie while a movie plays (nothing while PAD_MODE_OFF). Searching, it identifies the
// controller and, one step at a time, locks its analog mode, sets up its vibration motors and turns
// on its pressure-sensitive buttons, waiting on each request (PAD_MODE_WAITING); ready, it reads the
// pad (and plays the vibration pattern from PAD_STEP_VIBRATION). It starts over, back to searching,
// when the slot reports the pad gone, a set-up step takes two seconds, the controller's type changes
// or no read has worked for two seconds. PAD_MODE_SEARCHING thus means no usable pad is set up: a
// pad pulled out, one partway through its set-up, or one of a kind it does not take.
void UpdatePadConnection(PadRecord* self)
{
    u8 actuators[16];
    if (self->connectionMode == PAD_MODE_OFF) {
        return;
    }
    // Act only on a slot the pad library reports stable; a slot that reports no pad, or a set-up
    // step that has taken two seconds, starts over.
    s32 ready = 0;
    s32 slotState = GetPadSlotState(self->port, self->slot);
    if (slotState == PAD_SLOT_STATE_STABLE || slotState == PAD_SLOT_STATE_FINDCTP1) {
        ready = 1;
    }
    s32 step = self->connectionStep;
    if (self->connectionMode != PAD_MODE_READY && step != PAD_STEP_IDENTIFY
        && PAD_SETUP_TIMEOUT <= g_gameClock.elapsed - self->connectionChangeTime) {
        slotState = PAD_SLOT_STATE_DISCONNECT;
    }
    if (step != PAD_STEP_IDENTIFY && slotState == PAD_SLOT_STATE_DISCONNECT) {
        SetPadConnectionState(self, PAD_MODE_SEARCHING, PAD_STEP_IDENTIFY);
    }
    if (!ready) {
        return;
    }
    s32 mode = self->connectionMode;
    s32 nextStep = self->connectionStep;
    switch (mode) {
    case PAD_MODE_SEARCHING:
        switch (nextStep) {
        // The controller's id. A digital or analog pad with no extended id is used at once, buttons
        // only; one with an extended id goes on to have its analog mode locked.
        case PAD_STEP_IDENTIFY: {
            s32 id = ReadPadModeTable(self->port, self->slot, PAD_INFO_ID, 0);
            if (id != 0) {
                s32 extendedId = ReadPadModeTable(self->port, self->slot, PAD_INFO_EXTENDED_ID, 0);
                if (extendedId > 0) {
                    id = extendedId;
                }
                if (id == PAD_ID_DIGITAL || id == PAD_ID_ANALOG) {
                    nextStep = PAD_STEP_DIGITAL;
                    mode = PAD_MODE_READY;
                    if (extendedId != 0) {
                        mode = PAD_MODE_SEARCHING;
                    }
                }
            }
            break;
        }
        // Lock the pad in its analog mode, then wait for the request.
        case PAD_STEP_DIGITAL:
            if (SendPadSetModeCommand(self->port, self->slot, PAD_MAIN_MODE_ANALOG, PAD_MAIN_MODE_LOCK) == 1) {
                mode = PAD_MODE_WAITING;
            }
            break;
        // The pad must describe the two vibration motors expected (a small one switched on and off,
        // a large one with a speed byte [inference: the DualShock's two motors]); they are then
        // mapped to the first bytes of the vibration data. A pad without them is used as it is.
        case PAD_STEP_ANALOG: {
            s32 count = ReadPadActuatorTable(self->port, self->slot, -1, PAD_ACTUATOR_COUNT);
            if (count != 2
                || ReadPadActuatorTable(self->port, self->slot, 0, PAD_ACTUATOR_FUNCTION) != 1
                || ReadPadActuatorTable(self->port, self->slot, 0, PAD_ACTUATOR_SUB) != 2
                || ReadPadActuatorTable(self->port, self->slot, 0, PAD_ACTUATOR_SIZE) != 0
                || ReadPadActuatorTable(self->port, self->slot, 1, PAD_ACTUATOR_FUNCTION) != 1
                || ReadPadActuatorTable(self->port, self->slot, 1, PAD_ACTUATOR_SUB) != 1
                || ReadPadActuatorTable(self->port, self->slot, 1, PAD_ACTUATOR_SIZE) != 1) {
                mode = PAD_MODE_READY;
                break;
            }
            FillMemory(actuators, 0xFF, 6);
            for (s32 i = 0; i < count; i++) {
                actuators[i] = i;
            }
            if (SendPadActuatorTableCommand(self->port, self->slot, actuators) == 1) {
                mode = PAD_MODE_WAITING;
            }
            break;
        }
        // A pad with pressure-sensitive buttons is asked to report them; one without is used as it
        // is.
        case PAD_STEP_VIBRATION:
            if (HasFullPadMask(self->port, self->slot) != 1) {
                mode = PAD_MODE_READY;
                break;
            }
            if (SendFullPadMask(self->port, self->slot) == 1) {
                mode = PAD_MODE_WAITING;
            }
            break;
        }
        break;
    // A request in flight: once done the next step follows, on failure the step is tried again.
    case PAD_MODE_WAITING:
        switch (ReadPadCommandResult(self->port, self->slot)) {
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
    // Connected: read the pad each frame and play vibration once it is set up; a lost pad starts
    // over.
    case PAD_MODE_READY:
        if (PollPadInput(self) != 0) {
            if (self->patternsEnabled != 0 && self->connectionStep >= PAD_STEP_VIBRATION) {
                UpdatePadPattern(self->patternPlayer);
            }
        } else {
            mode = PAD_MODE_SEARCHING;
            nextStep = PAD_STEP_IDENTIFY;
        }
        break;
    }
    SetPadConnectionState(self, mode, nextStep);
}

// Moves the pad's connection to the given mode and step and stamps the time; does nothing if
// neither changed. Going back to PAD_STEP_IDENTIFY always means searching and forgets the device
// type; reaching PAD_STEP_VIBRATION asks for the vibration pattern; becoming ready forgets the
// buttons and the sticks, whose reaches start at STICK_START_REACH.
void SetPadConnectionState(PadRecord* self, s32 mode, s32 step)
{
    s32 newMode = mode;
    if (mode == self->connectionMode) {
        if (step == self->connectionStep) {
            return;
        }
    }
    if (step == PAD_STEP_IDENTIFY) {
        self->deviceType = 0;
        newMode = PAD_MODE_SEARCHING;
    }
    if (self->connectionStep < PAD_STEP_VIBRATION && step >= PAD_STEP_VIBRATION) {
        RequestPadPattern(self->patternPlayer, self->port, self->slot);
    }
    if (newMode == PAD_MODE_READY) {
        self->lastReadTimeBits = 0;
        self->secondStickActive = 0;
        self->stickActive = 0;
        self->buttonsSigned = 0;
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

// The stick's response clamp, 0 to 1.
static inline f32 ClampStick(f32 v, f32 lo, f32 hi)
{
    if (v < lo) return lo;
    if (hi < v) return hi;
    return v;
}

// Reads one analog stick (raw bytes 0 to 255, 128 centered, y down) into a direction and a
// response from 0 to 1, for PollPadInput. The stick counts once it has left the center or moved;
// the response is how far it reaches toward the widest reach seen so far along four directions
// (g_stickDirectionAxes), past a dead zone of STICK_DEAD_ZONE and doubled: 0 up to 35% of that
// reach, 1 from 85% on.
void ReadAnalogStick(PadRecord* pad, u8 rawX, u8 rawY, f32* outX, f32* outY, f32* outMagnitude,
                     u8* prevRawX, u8* prevRawY, s32* active, ValueRange* ranges)
{
    f32 stickX, stickY;
    // The stick counts once a read finds it off center or moved; until then it reads as centered.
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
    // -1 to 1, y up.
    if (*active != 0) {
        stickX = ((f32)rawX + (f32)rawX) * (1.0f / 255.0f) + -1.0f;
        stickY = 1.0f - ((f32)rawY + (f32)rawY) * (1.0f / 255.0f);
    } else {
        stickX = 0.0f;
        stickY = 0.0f;
    }
    // The response: the furthest reach along the four directions as a fraction of the widest reach
    // seen along each (each direction keeps its widest reach either way, ranges[i].hi and .lo).
    f32 xSq = stickX * stickX;
    f32 ySq = stickY * stickY;
    f32 furthest = 0.0f;
    f32 length;   // the projection on each direction, then the stick's length
    f32 response; // the projection's fraction of its widest reach, then the response
    for (u32 i = 0; i < STICK_DIRECTION_COUNT; i++) {
        length = stickX * g_stickDirectionAxes[i * 2] + stickY * g_stickDirectionAxes[i * 2 + 1];
        if (0.0f <= length) {
            if (ranges[i].hi < length) ranges[i].hi = length;
            response = length / ranges[i].hi;
        } else {
            if (length < ranges[i].lo) ranges[i].lo = length;
            response = length / ranges[i].lo;
        }
        if (furthest < response) furthest = response;
    }
    // Past the dead zone, doubled.
    f32 scaled = furthest - STICK_DEAD_ZONE;
    scaled = scaled + scaled;
    response = ClampStick(scaled, 0.0f, 1.0f);
    *outMagnitude = response;
    // The direction at that response.
    length = Fpu::Sqrt(xSq + ySq);
    if (0.0001f < length) {
        *outX = response * stickX / length;
        *outY = response * stickY / length;
    } else {
        *outX = *outY = 0.0f;
    }
    *prevRawX = rawX;
    *prevRawY = rawY;
}

// Reads one frame of the pad into the record (UpdatePadConnection, while ready): the buttons with
// the sets newly pressed and released, the device type, the pressure bytes once they are on and
// both sticks once the analog mode is locked. Unless the camera's base controller is in charge, a
// held d-pad stands in for the left stick. Steps the button codes and stamps the read and activity
// times. Gives 0 when the controller changed type or no read has worked for PAD_READ_TIMEOUT.
s32 PollPadInput(PadRecord* self)
{
    u8 report[PAD_REPORT_SIZE];
    u8* reportBytes = report;
    u16 previous;
    u16 current;

    FillMemory(reportBytes, 0, PAD_REPORT_SIZE);
    s32 result = 1;
    if (ReadPadFrame(self->port, self->slot, reportBytes) > 0) {
        // The buttons read active-low; a change of controller type reports a failed read.
        previous = self->buttons;
        self->buttons = ~((report[PAD_REPORT_BUTTONS_HIGH] << 8) | report[PAD_REPORT_BUTTONS_LOW]);
        if (self->deviceType != 0) {
            if (self->deviceType != report[PAD_REPORT_TYPE]) result = 0;
        }
        self->deviceType = report[PAD_REPORT_TYPE];
        if (self->connectionStep == PAD_STEP_PRESSURE) {
            CopyMemory(self->pressure, report + PAD_REPORT_PRESSURE, sizeof(self->pressure));
        }
        current = self->buttons;
        self->pressed = current & ~previous;
        self->released = previous & ~current;
        // The sticks, once the pad is in analog mode.
        if (self->connectionStep >= PAD_STEP_ANALOG) {
            ReadAnalogStick(self, report[PAD_REPORT_LEFT_X], report[PAD_REPORT_LEFT_Y], &self->stickX, &self->stickY, &self->stickMagnitude, &self->stickPrevRawX, &self->stickPrevRawY, &self->stickActive, self->stickRanges);
            ReadAnalogStick(self, report[PAD_REPORT_RIGHT_X], report[PAD_REPORT_RIGHT_Y], &self->secondStickX, &self->secondStickY, &self->secondStickMagnitude, &self->secondStickPrevRawX, &self->secondStickPrevRawY, &self->secondStickActive, self->secondStickRanges);
        } else {
            self->secondStickX = self->secondStickY = self->secondStickMagnitude = self->stickX = self->stickY = self->stickMagnitude = 0.0f;
        }
        // The d-pad stands in for the left stick (diagonals shortened), unless the camera's base
        // controller is in charge.
        if (g_camera == 0 || g_camera->stackCount == 0 || g_camera->stack[0].ctl != &g_camera->baseController) {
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
                    self->stickX = self->stickX * DPAD_DIAGONAL_SCALE;
                    self->stickY = self->stickY * DPAD_DIAGONAL_SCALE;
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
        if (g_gameClock.elapsed - self->lastReadTime >= PAD_READ_TIMEOUT) result = 0;
    }
    return result;
}

// Marks the given buttons' fresh presses as used (PadRecord::pressed), so that no other reader
// takes them this frame.
void ClearPadPressedBits(PadRecord* self, u32 buttons)
{
    u16 mask = buttons;
    self->pressed &= ~mask;
}

// Starts the vibration pattern of the given duration on the pad, when vibration is on and the pad
// is connected with its motors set up.
void StartPadRecordPattern(PadRecord* self, s32 pattern, f32 duration)
{
    if (self->patternsEnabledPtr == 0) return;
    if (self->connectionStep < PAD_STEP_VIBRATION) return;
    if (self->connectionMode != PAD_MODE_READY) return;
    StartPadPatternFromTable(self->patternPlayer, pattern, duration);
}

LINKER_REMNANT(func_0016EC80);

// Stops both stepping readers (GetPadHorizontalStep, GetPadVerticalStep), so the next press steps
// at once.
void ResetPadStepRepeat(PadRecord* pad) { pad->stepX = 0; pad->stepY = 0; }

// The repeat of GetPadHorizontalStep and GetPadVerticalStep: the delay before the first repeat,
// the shortest delay, and how far the stick must reach to start and to keep stepping.
#define STEP_FIRST_DELAY 0.3333f
#define STEP_MIN_DELAY 0.1f
#define STEP_START_REACH 0.8f
#define STEP_HOLD_REACH 0.25f

// One axis of the stepping readers, the vertical one when vertical is set: its step (-1, 0 or 1),
// repeat time and delay in the record, its d-pad buttons for -1 and 1, and the stick's value along
// it and across it. On the vertical axis the stick's positive values (up) step -1.
static inline s32& AxisStep(PadRecord* pad, s32 vertical) { return vertical ? pad->stepY : pad->stepX; }
static inline f32& AxisNextStepTime(PadRecord* pad, s32 vertical) { return vertical ? pad->nextStepTimeY : pad->nextStepTimeX; }
static inline f32& AxisStepDelay(PadRecord* pad, s32 vertical) { return vertical ? pad->stepDelayY : pad->stepDelayX; }
static inline f32 AxisAlong(PadRecord* pad, s32 vertical) { return vertical ? pad->stickY : pad->stickX; }
static inline f32 AxisAcross(PadRecord* pad, s32 vertical) { return vertical ? pad->stickX : pad->stickY; }
static inline u16 AxisNegativeButton(s32 vertical) { return vertical ? PAD_BUTTON_UP : PAD_BUTTON_LEFT; }
static inline u16 AxisPositiveButton(s32 vertical) { return vertical ? PAD_BUTTON_DOWN : PAD_BUTTON_RIGHT; }

// A step along one axis with auto-repeat. Not stepping, a fresh d-pad press or the stick pushed
// fully (STEP_START_REACH) and mostly along the axis steps at once, and the next step waits
// STEP_FIRST_DELAY. Stepping, it carries on while held the same way (the stick needing only
// STEP_HOLD_REACH), each repeat coming after two thirds of the delay before, down to
// STEP_MIN_DELAY; between repeats it gives 0.
static inline s32 StepPadAxis(PadRecord* self, s32 vertical)
{
    f32 delay;
    f32 base;
    if (AxisStep(self, vertical) == 0) {
        // Not stepping: a fresh d-pad press, or the stick pushed fully and mostly along the axis.
        u16 pressed = self->pressed;
        if (pressed & AxisNegativeButton(vertical)) {
            ClearPadPressedBits(self, AxisNegativeButton(vertical));
            AxisStep(self, vertical) = -1;
        } else if (pressed & AxisPositiveButton(vertical)) {
            ClearPadPressedBits(self, AxisPositiveButton(vertical));
            AxisStep(self, vertical) = 1;
        } else if (STEP_START_REACH <= self->stickMagnitude) {
            f32 alongReach = fabsf(AxisAlong(self, vertical));
            f32 acrossReach = fabsf(AxisAcross(self, vertical));
            if (acrossReach < alongReach) {
                if (vertical ? (0.0f < self->stickY) : (self->stickX < 0.0f)) {
                    AxisStep(self, vertical) = -1;
                } else {
                    AxisStep(self, vertical) = 1;
                }
            }
        }
        if (AxisStep(self, vertical) == 0) {
            goto done;
        }
        delay = STEP_FIRST_DELAY;
        AxisStepDelay(self, vertical) = delay;
        base = g_gameClock.elapsed;
    } else {
        // Stepping: still held the same way?
        s32 held = 0;
        if (AxisStep(self, vertical) < 0) {
            if (self->buttons & AxisNegativeButton(vertical)) {
                held = 1;
            } else if (STEP_HOLD_REACH <= self->stickMagnitude) {
                f32 alongReach = fabsf(AxisAlong(self, vertical));
                f32 acrossReach = fabsf(AxisAcross(self, vertical));
                if (acrossReach < alongReach) {
                    if (vertical ? (0.0f < self->stickY) : (self->stickX < 0.0f)) held = 1;
                }
            }
        } else {
            if (self->buttons & AxisPositiveButton(vertical)) {
                held = 1;
            } else if (STEP_HOLD_REACH <= self->stickMagnitude) {
                f32 alongReach = fabsf(AxisAlong(self, vertical));
                f32 acrossReach = fabsf(AxisAcross(self, vertical));
                if (acrossReach < alongReach) {
                    if (vertical ? (self->stickY < 0.0f) : (0.0f < self->stickX)) held = 1;
                }
            }
        }
        if (held == 0) {
            AxisStep(self, vertical) = 0;
            goto done;
        }
        // Held: the next repeat, when its time has come, two thirds of the last delay later.
        if (AxisNextStepTime(self, vertical) <= g_gameClock.elapsed) {
            f32 shorter = (AxisStepDelay(self, vertical) + AxisStepDelay(self, vertical)) * (1.0f / 3.0f);
            f32 shortest = STEP_MIN_DELAY;
            f32 longest = STEP_FIRST_DELAY;
            if (shorter < shortest) {
                delay = shortest;
            } else if (longest < shorter) {
                delay = longest;
            } else {
                delay = shorter;
            }
            AxisStepDelay(self, vertical) = delay;
            base = g_gameClock.elapsed;
        } else {
            return 0;
        }
    }
    AxisNextStepTime(self, vertical) = base + delay;
done:
    return AxisStep(self, vertical);
}

// Gives -1, 0 or 1: a left or right step from the d-pad or the stick, with auto-repeat
// (StepPadAxis), for the menus that step through choices.
s32 GetPadHorizontalStep(PadRecord* self)
{
    return StepPadAxis(self, 0);
}

// Gives -1, 0 or 1: an up or down step from the d-pad or the stick, with the same auto-repeat
// (StepPadAxis). Up is -1.
s32 GetPadVerticalStep(PadRecord* self)
{
    return StepPadAxis(self, 1);
}

// How far the button with pressure index pressureIndex (PadPressure) is pressed, from 0 to 1: 0
// when it is up, 1 for a pad without pressure data, otherwise the pressure byte (at least 1) over
// 255.
f32 GetPadButtonAnalog(PadRecord* self, s32 pressureIndex)
{
    if (self->buttons & g_padButtonMasks[pressureIndex]) {
        if (self->connectionStep >= PAD_STEP_PRESSURE) {
            s32 pressure = 1;
            s32 reported = self->pressure[pressureIndex];
            if (pressure < reported) {
                pressure = reported;
            }
            return (f32)pressure * (1.0f / 255.0f);
        }
        return 1.0f;
    }
    return 0.0f;
}

// Adds a button code to the list (once); it starts one button in when its first button is what is
// held now, else at the start.
void AddButtonCode(ButtonCode* code)
{
    ButtonCode* listed = g_buttonCodes;
    if (listed != 0) {
        do {
            if (code == listed) {
                return;
            }
            listed = listed->next;
        } while (listed != 0);
    }
    code->next = g_buttonCodes;
    g_buttonCodes = code;
    if (g_padRecord.buttons == code->buttons[0]) {
        code->pos = 1;
    } else {
        code->pos = 0;
    }
}

LINKER_REMNANT(func_0016F1F0);

// Puts every button code back to its start.
void ResetButtonCodes(void)
{
    ButtonCode* code = g_buttonCodes;
    if (code != 0) {
        do {
            code->pos = 0;
            code = code->next;
        } while (code != 0);
    }
}

// Steps each button code from code on: one whose next button is the combination now held moves
// on, any other starts over.
static inline void StepButtonCodes(ButtonCode* code)
{
    do {
        s32 matched = code->pos;
        if (matched < code->length) {
            if (g_padRecord.buttons == code->buttons[matched])
                code->pos = matched + 1;
            else
                code->pos = 0;
        }
        code = code->next;
    } while (code);
}

// When the main pad's buttons change to a new nonzero combination (PollPadInput, with the buttons
// before the read), steps every listed button code (StepButtonCodes). The codes are judged a
// second after the last change (RunCompletedButtonCode).
void AdvanceButtonCodes(PadRecord* self, s32 previousButtons)
{
    u16 previous = (u16)previousButtons;
    ButtonCode* first = g_buttonCodes;
    if (first == 0) return;
    if (self != &g_padRecord) return;
    u16 held = self->buttons;
    if (previous == held || held == 0) return;
    StepButtonCodes(first);
    g_buttonCodeTimer = g_gameClock.elapsed + BUTTON_CODE_JUDGE_DELAY;
}

// Once the button-code timer has expired (each frame), drops the codes marked for removal and,
// among the codes entered in full, takes the longest, plays the code chime and calls its
// function; then it puts all the codes back to their start and stops the timer.
void RunCompletedButtonCode(void)
{
    if (g_buttonCodeTimer == 0.0f) {
        return;
    }
    if (!(g_buttonCodeTimer <= g_gameClock.elapsed)) {
        return;
    }
    // Unlink the codes marked for removal and keep the longest code entered in full.
    ButtonCode* longest = 0;
    ButtonCode** link = &g_buttonCodes;
    ButtonCode* code = g_buttonCodes;
    while (code != 0) {
        if (code->drop != 0) {
            *link = code->next;
            code->pos = 0;
            code->drop = 0;
            code->next = 0;
        } else if (code->pos < code->length) {
            link = &code->next;
        } else {
            if (longest == 0 || longest->length < code->length) {
                longest = code;
            }
            link = &code->next;
        }
        code = *link;
    }
    if (longest != 0) {
        StartSoundEffect(BUTTON_CODE_SOUND, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        longest->fn(longest->arg);
    }
    ResetButtonCodes();
    g_buttonCodeTimer = 0.0f;
}

// The code ending in Start: turns every code's effect off and reloads the level.
void DisableButtonCodes(void)
{
    g_buttonCodeFlags = 0;
    ReloadLevel(0);
}

// The codes that turn an effect on (Infinite Lucky Charms, Slippery Objects, low gravity): adds
// their ButtonCodeFlag bits. BUTTON_CODE_FLAG_RELOAD is not kept; it reloads the level instead.
void SetButtonCodeFlags(s32 flags)
{
    g_buttonCodeFlags = g_buttonCodeFlags | (flags & ~BUTTON_CODE_FLAG_RELOAD);
    if (flags & BUTTON_CODE_FLAG_RELOAD) {
        ReloadLevel(0);
    }
}

LINKER_REMNANT(func_0016F470);

// The code ending in Square, Square, Square: a test left in the game. In A Perilous Ascent
// (PASSWORD_LEVEL) once the story is done and every vault opened (ComputeCompletedGoals), with 99
// coins and no lives left, it shows "The password is: chetkido" in the button hint for 10
// seconds. The word is kept scrambled (each byte xor PASSWORD_SCRAMBLE) and decoded here.
void ShowPasswordMessage(void)
{
    char text[0x40];
    PasswordLetter password[0x10];

    if ((g_saveData->episodeIndex << 8 | g_saveData->levelIndex) == PASSWORD_LEVEL) {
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
                SetScreenElementByteText(&g_buttonHintElement, text);  // PAL's own (func_eu_001AB238), where US calls setText
#else
                g_buttonHintElement.vt->setText(&g_buttonHintElement, text);
#endif
                SetScreenElementHoldTime(&g_buttonHintElement, PASSWORD_MESSAGE_TIME);
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            }
        }
    }
}

// Adds the game's nine built-in button-code sequences to the list the pad watches.
void RegisterButtonCodes(void)
{
    AddButtonCode(&g_reloadButtonCode.rec);
    AddButtonCode(&g_disableCodesButtonCode.rec);
    AddButtonCode(&g_lowGravityButtonCode.rec);
    AddButtonCode(&g_slipperyObjectsButtonCode.rec);
    AddButtonCode(&g_infiniteCharmsButtonCode.rec);
    AddButtonCode(&g_allClueBottlesButtonCode.rec);
    AddButtonCode(&g_allPagesButtonCode.rec);
    AddButtonCode(&g_allLevelsButtonCode.rec);
    AddButtonCode(&g_passwordMessageButtonCode);
}
