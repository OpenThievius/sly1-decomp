// SPDX-License-Identifier: CC0-1.0
// The file from 0x16E0B8 to 0x16F608: the pads (set-up, connection, polling, repeat steps and
// analog values, include/pad_record.h) and the button codes (include/button_code.h). Its name
// is ours, after the pad input it reads.
#include "common.h"
#include "button_code.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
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

// The timer of the button codes: when the sequence in progress times out.
struct ButtonCodeTimer { f32 time; f32 pad[3]; };

extern u16 D_00262D18;
extern const char g_scrambledPassword[24];

// The pad library's calls, and the memory fill.
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 InitPadLibrary(s32 mode);
extern "C" s32 OpenPadPort(s32 port, s32 slot, u8* buffer);
extern "C" s32 GetPadSlotState(s32 port, s32 slot);
extern "C" s32 GetPadReplyListValue(s32 port, s32 slot, s32 kind, s32 index);
extern "C" s32 SendPadTwoWordRequest(s32 port, s32 slot, s32 word0, s32 word1);
extern "C" s32 GetPadReplyTableByte(s32 port, s32 slot, s32 index, s32 kind);
extern "C" s32 SendPadSixByteRequest(s32 port, s32 slot, u8* src);
extern "C" s32 HasFullPadMask(s32 port, s32 slot);
extern "C" s32 SendFullPadMask(s32 port, s32 slot);
extern "C" s32 GetPadRequestMode(s32 port, s32 slot);
extern "C" s32 ReadPadFrame(s32 port, s32 slot, u8* data);

// This file's functions, named before their definitions.
void DisableButtonCodes(void);
void SetButtonCodeFlags(s32 flags);
void ShowPasswordMessage(void);
void UpdatePadRouting(void);
void InitPadRecord(PadRecord* self, s32 a, s32 b);
void SetPadConnectionState(PadRecord* self, s32 mode, s32 n);
s32 PollPadInput(PadRecord* self);
void AdvanceButtonCodes(PadRecord* p, s32 old);

// The pad and button-code file: the pad records g_padRecord and g_blankPadRecord, their connection
// state machine and input polling, the repeating step readers, and the cheat-code list with its
// nine slots. Its .rodata is the password message (0x24A848); its .data runs from 0x262A30 to
// 0x262E10, in retail's order: the stick-response floats ReadAnalogStick reads, the button masks,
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

ButtonCodeTimer g_buttonCodeTimer = { 0.0f, { 0.0f, 0.0f, 0.0f } };

// Sets the pad routing, initialises the pad library and the main pad record (port 0, slot 0).
void InitPadSystem(void)
{
    UpdatePadRouting();
    InitPadLibrary(0);
    InitPadRecord(&g_padRecord, 0, 0);
}

// Sets the given pad-select flags and updates the routing.
s32 SetPadSelectFlags(s32 bits)
{
    g_padSelectFlags |= bits;
    return ((s32 (*)())UpdatePadRouting)();
}

// Clears the given pad-select flags and updates the routing.
void ClearPadSelectFlags(u32 mask)
{
    mask = ~mask;
    g_padSelectFlags = g_padSelectFlags & mask;
    UpdatePadRouting();
}

// Chooses the pad routing from the pad-select flags: 0 when bit 0x84 is set, else 5 for bit 1,
// 4 for bit 2, otherwise 7.
void UpdatePadRouting()
{
    s32 flags = g_padSelectFlags;
    if ((flags & 0x84) != 0)
    {
        g_padRouting = 0;
        return;
    }
    if ((flags & 1) != 0)
    {
        g_padRouting = 5;
        return;
    }
    if ((flags & 2) != 0)
    {
        g_padRouting = 4;
        return;
    }
    g_padRouting = 7;
}

// Initialises a pad record for port a, slot b: clears it, allocates its 64-byte-aligned buffer
// and its pattern player, and opens the pad port.
void InitPadRecord(PadRecord* self, s32 a, s32 b)
{
    FillMemory(self, 0, 0xC4);
    SetPadConnectionState(self, 1, 0);
    self->port = a;
    self->slot = b;
    u8* buffer = (u8*)(((sptr)ReservePermanentMemory(0x140) + 0x3F) & -0x40);
    self->buffer = buffer;
    OpenPadPort(self->port, self->slot, buffer);
    self->patternPlayer = ReservePermanentMemory(0x20);
    self->patternsEnabled = 1;
}

// Runs the pad's connection state machine each frame (mode and step; nothing in mode 0). Modes 1
// and 2 negotiate the controller (reply list, request the full mode, send the six-byte request and
// the full mask); mode 3 is connected and polls the input (and the vibration pattern from step 3).
// It falls back to mode 1 when the slot stops answering or a step takes two seconds.
void UpdatePadConnection(PadRecord* self)
{
    u8 buf[16];
    if (self->connectionMode == 0)
    {
        return;
    }
    // Act only on a ready slot (state 6 or 2); a slot that reports no pad (0), or a negotiation
    // step that has taken two seconds, starts over at step 0.
    s32 ready = 0;
    s32 r = GetPadSlotState(self->port, self->slot);
    if (r == 6 || r == 2)
    {
        ready = 1;
    }
    s32 cur = self->connectionStep;
    if (self->connectionMode != 3 && cur != 0 && 2.0f <= g_gameClock.elapsed - self->connectionChangeTime)
    {
        r = 0;
    }
    if (cur != 0 && r == 0)
    {
        SetPadConnectionState(self, 1, 0);
    }
    if (!ready)
    {
        return;
    }
    s32 two = 2;
    s32 mode = self->connectionMode;
    s32 n = self->connectionStep;
    switch (mode)
    {
    case 1:
        switch (n)
        {
        // Step 0: the controller's id. A digital (4) or analog (7) pad is used at once (mode 3);
        // one with an extended id is negotiated first.
        case 0:
        {
            s32 a = GetPadReplyListValue(self->port, self->slot, 1, 0);
            if (a != 0)
            {
                s32 b = GetPadReplyListValue(self->port, self->slot, 2, 0);
                if (b > 0)
                {
                    a = b;
                }
                if (a == 4 || a == 7)
                {
                    n = 1;
                    mode = 3;
                    if (b != 0)
                    {
                        mode = n;
                    }
                }
            }
            break;
        }
        // Step 1: lock the pad in its analog mode, then wait for the request (mode 2).
        case 1:
            mode = (SendPadTwoWordRequest(self->port, self->slot, 1, 3) == 1) ? two : n;
            break;
        // Step 2: the pad must describe the expected two actuators (the vibration motors)
        // [inference]; then they are set up with the six-byte request.
        case 2:
        {
            s32 count = GetPadReplyTableByte(self->port, self->slot, -1, 0);
            if (count != n
                || GetPadReplyTableByte(self->port, self->slot, 0, 1) != mode
                || GetPadReplyTableByte(self->port, self->slot, 0, 2) != n
                || GetPadReplyTableByte(self->port, self->slot, 0, 3) != 0
                || GetPadReplyTableByte(self->port, self->slot, 1, 1) != mode
                || GetPadReplyTableByte(self->port, self->slot, 1, 2) != mode
                || GetPadReplyTableByte(self->port, self->slot, 1, 3) != mode)
            {
                mode = 3;
                break;
            }
            FillMemory(buf, 0xFF, 6);
            for (s32 i = 0; i < count; i++)
            {
                buf[i] = i;
            }
            if (SendPadSixByteRequest(self->port, self->slot, buf) == 1)
            {
                mode = 2;
            }
            break;
        }
        // Step 3: a pad with pressure-sensitive buttons is asked to report them.
        case 3:
            if (HasFullPadMask(self->port, self->slot) != mode)
            {
                mode = 3;
                break;
            }
            if (SendFullPadMask(self->port, self->slot) == 1)
            {
                mode = two;
            }
            break;
        }
        break;
    // Mode 2, a request in flight: once done the next step follows, on failure the step is tried
    // again.
    case 2:
        switch (GetPadRequestMode(self->port, self->slot))
        {
        case 0:
            switch (self->connectionStep)
            {
            case 1:
                n = 2;
                mode = 1;
                break;
            case 2:
                n = 3;
                mode = 1;
                break;
            case 3:
                n = 4;
                mode = 3;
                break;
            default:
                n = 0;
                break;
            }
            break;
        case 1:
            mode = 1;
            break;
        case 2:
            break;
        default:
            n = 0;
            break;
        }
        break;
    // Mode 3, connected: read the pad each frame and play vibration from step 3 on; a lost pad
    // starts over.
    case 3:
        if (PollPadInput(self) != 0)
        {
            if (self->patternsEnabled != 0 && self->connectionStep >= 3)
            {
                UpdatePadPattern((PadPatternPlayer*)self->patternPlayer);
            }
        }
        else
        {
            mode = 1;
            n = 0;
        }
        break;
    }
    SetPadConnectionState(self, mode, n);
}

// Moves the pad's connection to mode and step n and stamps the time; does nothing if neither
// changed. Step 0 forces mode 1 and clears the device type; reaching step 3 asks for the vibration
// pattern; mode 3 resets the stick state and the stick ranges to -0.75..0.75.
void SetPadConnectionState(PadRecord* self, s32 mode, s32 n)
{
    s32 next = mode;
    if (mode == self->connectionMode)
    {
        if (n == self->connectionStep)
        {
            return;
        }
    }
    if (n == 0)
    {
        self->deviceType = 0;
        next = 1;
    }
    // Vibration becomes possible from step 3; on connecting, the sticks start centred with modest
    // reaches.
    if (self->connectionStep < 3 && n >= 3)
    {
        RequestPadPattern((PadPatternPlayer*)self->patternPlayer, self->port, self->slot);
    }
    if (next == 3)
    {
        self->lastReadTimeBits = 0;
        self->secondStickActive = 0;
        self->stickActive = 0;
        self->buttonsSigned = 0;
        for (u32 i = 0; i < 4; i++)
        {
            self->secondStickRanges[i].lo = -0.75f;
            self->stickRanges[i].lo = -0.75f;
            self->secondStickRanges[i].hi = 0.75f;
            self->stickRanges[i].hi = 0.75f;
        }
    }
    self->connectionMode = next;
    self->connectionStep = n;
    self->connectionChangeTime = g_gameClock.elapsed;
}

// The stick's response clamp, 0 to 1.
static inline f32 ClampStick(f32 v, f32 lo, f32 hi)
{
    if (v < lo) return lo;
    if (hi < v) return hi;
    return v;
}

// Reads one analog stick into a direction and a response from 0 to 1. The stick counts once it
// has left the centre or moved; the response is how far it reaches toward the widest reach seen so
// far along four directions, past a dead zone of 0.35 and doubled. (len is the stick's projection
// on each direction, then its length; frac is the projection's fraction of that direction's
// widest reach, then the response.)
void ReadAnalogStick(PadRecord* p, u8 x, u8 y, f32* outX, f32* outY, f32* outMag,
                     u8* prevX, u8* prevY, s32* latch, ValueRange* range)
{
    f32 nx, ny;
    // The stick counts once a read finds it off centre or moved; until then it reads as centred.
    if (*latch == 0) {
        s32 moved = 0;
        if (p->lastReadTime != 0.0f
            && (x != *prevX || y != *prevY || x < 0x60 || x > 0xA0 || y < 0x60 || y > 0xA0)) {
            moved = 1;
        }
        *latch = moved;
    }
    if (*latch != 0) {
        nx = ((f32)(s32)x + (f32)(s32)x) * 0.003921569f + -1.0f;
        ny = 1.0f - ((f32)(s32)y + (f32)(s32)y) * 0.003921569f;
    } else {
        nx = 0.0f;
        ny = 0.0f;
    }
    // The response: the furthest reach along the four directions as a fraction of the widest reach
    // seen along each.
    f32 sx = nx * nx;
    f32 sy = ny * ny;
    f32 best = 0.0f;
    f32 len;
    f32 frac;
    for (u32 i = 0; i < 4; i++) {
        len = nx * g_stickDirectionAxes[i * 2] + ny * g_stickDirectionAxes[i * 2 + 1];
        if (0.0f <= len) {
            if (range[i].hi < len) range[i].hi = len;
            frac = len / range[i].hi;
        } else {
            if (len < range[i].lo) range[i].lo = len;
            frac = len / range[i].lo;
        }
        if (best < frac) best = frac;
    }
    f32 t = best - 0.35f;
    t = t + t;
    frac = ClampStick(t, 0.0f, 1.0f);
    *outMag = frac;
    len = Fpu::Sqrt(sx + sy);
    if (0.0001f < len) {
        *outX = frac * nx / len;
        *outY = frac * ny / len;
    } else {
        *outX = *outY = 0.0f;
    }
    *prevX = x;
    *prevY = y;
}

// Reads one frame of the pad into the record: buttons (inverted, with newly pressed and released
// sets), device type (0 returned if it changed), pressure bytes at step 4 and both sticks (from
// step 2). Unless the camera uses its own controller, a held d-pad overrides the left stick
// (diagonals 0.8). Updates button codes and times. Gives 0 when no read worked for 2 s.
s32 PollPadInput(PadRecord* self)
{
    u8 buf[0x40];
    s32 res;
    u16 old;
    u16 cur;

    u8* b = buf;
    FillMemory(b, 0, 0x40);
    res = 1;
    if (ReadPadFrame(self->port, self->slot, b) > 0) {
        // The buttons read active-low, with the sets newly pressed and released; a change of
        // controller type reports a failed read.
        old = self->buttons;
        self->buttons = ~((buf[2] << 8) | buf[3]);
        if (self->deviceType != 0) {
            if (self->deviceType != buf[1]) res = 0;
        }
        self->deviceType = buf[1];
        if (self->connectionStep == 4) {
            CopyMemory(self->pressure, buf + 8, 0xC);
        }
        cur = self->buttons;
        self->flags = cur & ~old;
        self->released = old & ~cur;
        // The sticks, once the pad is in analog mode.
        if (self->connectionStep >= 2) {
            ReadAnalogStick(self, buf[6], buf[7], &self->stickX, &self->stickY, &self->stickMagnitude, &self->stickPrevRawX, &self->stickPrevRawY, &self->stickActive, self->stickRanges);
            ReadAnalogStick(self, buf[4], buf[5], &self->secondStickX, &self->secondStickY, &self->secondStickMagnitude, &self->secondStickPrevRawX, &self->secondStickPrevRawY, &self->secondStickActive, self->secondStickRanges);
        } else {
            self->secondStickX = self->secondStickY = self->secondStickMagnitude = self->stickX = self->stickY = self->stickMagnitude = 0.0f;
        }
        // The d-pad stands in for the left stick, unless the camera's base controller is in charge.
        if (g_camera == 0 || g_camera->stackCount == 0 || g_camera->stack[0].ctl != &g_camera->baseController) {
            if ((self->buttons & 0xF000) != 0) {
                self->stickX = self->stickY = self->stickMagnitude = 0.0f;
                if ((self->buttons & 0x8000) != 0) {
                    self->stickX = -1.0f;
                } else if ((self->buttons & 0x2000) != 0) {
                    self->stickX = 1.0f;
                }
                if ((self->buttons & 0x1000) != 0) {
                    self->stickY = 1.0f;
                } else if ((self->buttons & 0x4000) != 0) {
                    self->stickY = -1.0f;
                }
                if (self->stickX * self->stickY != 0.0f) {
                    self->stickX = self->stickX * 0.8f;
                    self->stickY = self->stickY * 0.8f;
                }
                self->stickMagnitude = 1.0f;
            }
        }
        AdvanceButtonCodes(self, old);
        self->lastReadTime = g_gameClock.elapsed;
        if (self->buttons != 0 || self->stickMagnitude != 0.0f || self->secondStickMagnitude != 0.0f) {
            self->lastActiveTime = g_gameClock.elapsed;
        }
    } else {
        if (g_gameClock.elapsed - self->lastReadTime >= 2.0f) res = 0;
    }
    return res;
}

// Clears the given bits of the pad record's pressed flags.
void ClearPadPressedBits(PadRecord* self, u32 mask)
{
    u16 m = (u16)mask;
    self->flags &= (u16)~m;
}

// Starts a rumble pattern of the given duration on the pad, when the pad is connected and in
// the right mode.
void StartPadRecordPattern(PadRecord* self, s32 pattern, f32 duration)
{
    if (self->patternsEnabledPtr == 0) return;
    if (self->connectionStep < 3) return;
    if (self->connectionMode != 3) return;
    StartPadPatternFromTable((PadPatternPlayer*)self->patternPlayer, pattern, duration);
}

LINKER_REMNANT(func_0016EC80);

// Zeroes the pad record's two step-repeat counters.
void ResetPadStepRepeat(PadRecord* p) { p->stepX = 0; p->stepY = 0; }

// Gives -1, 0 or 1: a left or right step from the d-pad or the stick, with auto-repeat. The first
// press steps at once; while it is held the next step comes after a delay that starts at 1/3 s and
// shrinks by a third each repeat down to 0.1 s. The stick must be at full range (0.8) to start and
// 0.25 to repeat, and mostly horizontal.
s32 GetPadHorizontalStep(PadRecord* self)
{
    f32 c;
    f32 base;
    // Not stepping: a fresh d-pad press, or the stick pushed fully and mostly sideways, steps at
    // once.
    if (self->stepX == 0) {
        u16 fl = self->flags;
        if (fl & 0x8000) {
            ClearPadPressedBits(self, 0x8000);
            self->stepX = -1;
        } else if (fl & 0x2000) {
            ClearPadPressedBits(self, 0x2000);
            self->stepX = 1;
        } else if (0.8f <= self->stickMagnitude) {
            f32 a = fabsf(self->stickX);
            f32 b = fabsf(self->stickY);
            if (b < a) {
                if (self->stickX < 0.0f) {
                    self->stepX = -1;
                } else {
                    self->stepX = 1;
                }
            }
        }
        if (self->stepX == 0) {
            goto done;
        }
        c = 0.33329999446868896f;
        self->stepDelayX = c;
        base = g_gameClock.elapsed;
    } else {
        // Stepping: carry on while held the same way; each repeat comes sooner, from 1/3 s down to
        // 0.1 s.
        s32 held = 0;
        if (self->stepX < 0) {
            if (self->buttons & 0x8000) {
                held = 1;
            } else if (0.25f <= self->stickMagnitude) {
                f32 absX = fabsf(self->stickX);
                f32 absY = fabsf(self->stickY);
                if (absY < absX) {
                    if (self->stickX < 0.0f) held = 1;
                }
            }
        } else {
            if (self->buttons & 0x2000) {
                held = 1;
            } else if (0.25f <= self->stickMagnitude) {
                f32 absX = fabsf(self->stickX);
                f32 absY = fabsf(self->stickY);
                if (absY < absX) {
                    if (0.0f < self->stickX) held = 1;
                }
            }
        }
        if (held == 0) {
            self->stepX = 0;
            goto done;
        }
        if (self->nextStepTimeX <= g_gameClock.elapsed) {
            f32 lo = 0.1f;
            f32 hi = 0.33329999446868896f;
            f32 t = (self->stepDelayX + self->stepDelayX) * 0.33333334f;
            if (t < lo) {
                c = lo;
            } else if (hi < t) {
                c = hi;
            } else {
                c = t;
            }
            self->stepDelayX = c;
            base = g_gameClock.elapsed;
        } else {
            return 0;
        }
    }
    self->nextStepTimeX = base + c;
done:
    return self->stepX;
}

// Gives -1, 0 or 1: an up or down step from the d-pad or the stick, with the same auto-repeat as
// GetPadHorizontalStep (1/3 s first, shrinking to 0.1 s). Up is -1.
s32 GetPadVerticalStep(PadRecord* self)
{
    f32 c;
    f32 base;
    // Not stepping: a fresh d-pad press, or the stick pushed fully and mostly up or down, steps at
    // once.
    if (self->stepY == 0) {
        u16 fl = self->flags;
        if (fl & 0x1000) {
            ClearPadPressedBits(self, 0x1000);
            self->stepY = -1;
        } else if (fl & 0x4000) {
            ClearPadPressedBits(self, 0x4000);
            self->stepY = 1;
        } else if (0.8f <= self->stickMagnitude) {
            f32 a = fabsf(self->stickY);
            f32 b = fabsf(self->stickX);
            if (b < a) {
                if (0.0f < self->stickY) {
                    self->stepY = -1;
                } else {
                    self->stepY = 1;
                }
            }
        }
        if (self->stepY == 0) {
            goto done;
        }
        c = 0.33329999446868896f;
        self->stepDelayY = c;
        base = g_gameClock.elapsed;
    } else {
        // Stepping: carry on while held the same way; each repeat comes sooner, from 1/3 s down to
        // 0.1 s.
        s32 held = 0;
        if (self->stepY < 0) {
            if (self->buttons & 0x1000) {
                held = 1;
            } else if (0.25f <= self->stickMagnitude) {
                f32 absY = fabsf(self->stickY);
                f32 absX = fabsf(self->stickX);
                if (absX < absY) {
                    if (0.0f < self->stickY) held = 1;
                }
            }
        } else {
            if (self->buttons & 0x4000) {
                held = 1;
            } else if (0.25f <= self->stickMagnitude) {
                f32 absY = fabsf(self->stickY);
                f32 absX = fabsf(self->stickX);
                if (absX < absY) {
                    if (self->stickY < 0.0f) held = 1;
                }
            }
        }
        if (held == 0) {
            self->stepY = 0;
            goto done;
        }
        if (self->nextStepTimeY <= g_gameClock.elapsed) {
            f32 lo = 0.1f;
            f32 hi = 0.33329999446868896f;
            f32 t = (self->stepDelayY + self->stepDelayY) * 0.33333334f;
            if (t < lo) {
                c = lo;
            } else if (hi < t) {
                c = hi;
            } else {
                c = t;
            }
            self->stepDelayY = c;
            base = g_gameClock.elapsed;
        } else {
            return 0;
        }
    }
    self->nextStepTimeY = base + c;
done:
    return self->stepY;
}

// How far button idx is pressed, from 0 to 1: 0 when it is up, 1 for a pad without pressure
// data, otherwise the pressure byte (at least 1) divided by 255.
f32 GetPadButtonAnalog(PadRecord* self, s32 idx)
{
    if (self->buttons & g_padButtonMasks[idx]) {
        if (self->connectionStep >= 4) {
            s32 v = 1;
            s32 b = self->pressure[idx];
            if (v < b) {
                v = b;
            }
            return (f32)v * 0.00392156886f;
        }
        return 1.0f;
    }
    return 0.0f;
}

// Adds a button-code sequence to the list (once); it starts at position 1 when its first button
// is what is pressed now, else at 0.
void AddButtonCode(ButtonCode* node)
{
    ButtonCode* p = g_buttonCodes;
    if (p != 0) {
        do {
            if (node == p) {
                return;
            }
            p = p->next;
        } while (p != 0);
    }
    node->next = g_buttonCodes;
    g_buttonCodes = node;
    if (D_00262D18 == *(u16*)node->buttons) {
        node->pos = 1;
    } else {
        node->pos = 0;
    }
}

LINKER_REMNANT(func_0016F1F0);

// Puts every button-code sequence back to its start.
void ResetButtonCodes(void)
{
    ButtonCode* p = g_buttonCodes;
    if (p != 0) {
        do {
            p->pos = 0;
            p = p->next;
        } while (p != 0);
    }
}

// Steps each code from node on: the next button of its sequence moves it on, any other starts it
// over.
struct ButtonCodeAdvance {
    static void Of(ButtonCode* node)
    {
        do {
            s32 index = node->pos;
            if (index < node->length) {
                if (g_padRecord.buttons == node->buttons[index])
                    node->pos = index + 1;
                else
                    node->pos = 0;
            }
            node = node->next;
        } while (node);
    }
};

// When the main pad's buttons change to a new nonzero value, steps the first registered button-
// code sequence and notes the time (a second later) for the sequence timeout.
void AdvanceButtonCodes(PadRecord* self, s32 value)
{
    u16 id = (u16)value;
    ButtonCode* head = g_buttonCodes;
    if (head == 0) return;
    if (self != &g_padRecord) return;
    u16 previous = self->buttons;
    if (id == previous || previous == 0) return;
    ButtonCodeAdvance::Of(head);
    GameClock* clock = &g_gameClock;
    g_buttonCodeTimer.time = clock->elapsed + 1.0f;
}

// Once the button-code timer has expired, drops the codes marked for removal and, among the codes
// that have been completely entered, takes the longest one, plays sound 0x79 and calls its
// function; then it resets all the codes and the timer.
void RunCompletedButtonCode(void)
{
    if (g_buttonCodeTimer.time == 0.0f) {
        return;
    }
    if (!(g_buttonCodeTimer.time <= g_gameClock.elapsed)) {
        return;
    }
    // Unlink the codes marked for removal and keep the longest code entered in full.
    ButtonCode* best = 0;
    ButtonCode** link = &g_buttonCodes;
    ButtonCode* p = g_buttonCodes;
    while (p != 0) {
        if (p->drop != 0) {
            *link = p->next;
            p->pos = 0;
            p->drop = 0;
            p->next = 0;
        } else if (p->pos < p->length) {
            link = &p->next;
        } else {
            if (best == 0 || best->length < p->length) {
                best = p;
            }
            link = &p->next;
        }
        p = *link;
    }
    if (best != 0) {
        StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        best->fn(best->arg);
    }
    ResetButtonCodes();
    g_buttonCodeTimer.time = 0.0f;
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

// The code ending in Square, Square, Square: a test left in the game. In A Perilous Ascent (level
// 0x400) with completion mask bits 2 and 4 (ComputeCompletedGoals), 99 coins and no lives left, it
// shows "The password is: chetkido" for 10 seconds. The word is kept scrambled (each byte xor 0x23)
// and decoded into a buffer here.
void ShowPasswordMessage(void)
{
    char text[0x40];
    char buf[0x10];

    if ((g_saveData->episodeIndex << 8 | g_saveData->levelIndex) == 0x400) {
        if ((ComputeCompletedGoals() & 6) == 6) {
            if (g_saveData->coins == 99 && g_saveData->lives == 0) {
                char* p = buf;
                CopyString(p, (const char*)g_scrambledPassword);
                while (*p != 0) {
                    *p ^= 0x23;
                    p++;
                }
                FormatToString(text, (const char*)g_passwordMessageFormat, buf);
                g_buttonHintElement.vt->setText(&g_buttonHintElement, text);
                SetScreenElementHoldTime(&g_buttonHintElement, 10.0f);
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
