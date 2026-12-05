// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arcs' phase and target at 0x578 and 0x580 (US 0x268, 0x270); the Binocucom screen's button
// glyph and target zoom at 0x584 and 0x58C (US 0x2F8, 0x300).

// The arcs and the Binocucom screen in their PAL layouts.
#define g_palBinocucomScreen (*(PalBinocucomScreen*)&g_binocucomScreen)
#define g_palLeftArcElement (*(PalHeldItemSparkle*)&g_leftArcElement)
#define g_palRightArcElement (*(PalHeldItemSparkle*)&g_rightArcElement)

// Tests what the current step still waits for; see the US definition.
s32 TestStepWaitConditions(StepSequence* self)
{
    // The masks are unsigned (~(u32)): retail clears the bits with a 32-bit mask built by
    // lui/ori, which a signed ~ (li -3) does not give.
    s32 flags = self->waitFlags;
    if (flags & STEP_WAIT_LEFT_PORTRAIT) {
        SequenceStep* nextStep = NextStep(self);
        if (nextStep != 0 && nextStep->type == STEP_RIGHT_SPEAKER) {
            if (flags == STEP_WAIT_LEFT_PORTRAIT) return 0;
        }
        if (g_palLeftArcElement.target == self->leftSpeaker && g_palLeftArcElement.phase == ARC_PHASE_FULL) flags &= ~(u32)STEP_WAIT_LEFT_PORTRAIT;
    }
    if (flags & STEP_WAIT_RIGHT_PORTRAIT) {
        SequenceStep* nextStep = NextStep(self);
        if (nextStep != 0 && nextStep->type == STEP_LEFT_SPEAKER && flags == STEP_WAIT_RIGHT_PORTRAIT) return 0;
        if (g_palRightArcElement.target == self->rightSpeaker && g_palRightArcElement.phase == ARC_PHASE_FULL) flags &= ~(u32)STEP_WAIT_RIGHT_PORTRAIT;
    }
    if (flags & STEP_WAIT_VOICE_PENDING) {
        if (CheckStreamVoicePending() == 0) flags &= ~(u32)STEP_WAIT_VOICE_PENDING;
    }
    if (flags & STEP_WAIT_VOICE) {
        if (HasStreamVoice() == 0) flags &= ~(u32)STEP_WAIT_VOICE;
    }
    if (flags & STEP_WAIT_CLIP) {
        if (self->animationPlayer == 0) flags &= ~(u32)STEP_WAIT_CLIP;
    }
    if (flags & STEP_WAIT_TEXT) {
        if (IsBinocucomTextTyped(&g_binocucomScreen) != 0) flags &= ~(u32)STEP_WAIT_TEXT;
    }
    if (flags & STEP_WAIT_ZOOM) {
        if (g_camera->targetController.zoomFraction == g_palBinocucomScreen.targetZoom) flags &= ~(u32)STEP_WAIT_ZOOM;
    }
    if (flags & STEP_WAIT_DEADLINE) {
        if (self->waitDeadline <= g_gameClock.time) flags &= ~(u32)STEP_WAIT_DEADLINE;
    }
    // The key wait, once it is all that is left.
    g_palBinocucomScreen.buttonGlyph = 0;
    if (flags == STEP_WAIT_KEY) {
        s32 done;
        PadRecord* pad = (g_padRouting & PAD_ROUTING_CONTROLS) ? &g_padRecord : &g_blankPadRecord;
        s32 key = self->waitKey;
        done = 0;
        switch (key) {
        case STEP_KEY_LEFT_STICK:
            if (STEP_KEY_STICK_THRESHOLD < pad->stickMagnitude) done = 1;
            break;
        case STEP_KEY_RIGHT_STICK:
            if (STEP_KEY_STICK_THRESHOLD < pad->secondStickMagnitude) done = 1;
            break;
        case STEP_KEY_STICK_X:
            if (STEP_KEY_STICK_THRESHOLD < __builtin_fabsf(pad->stickX)) done = 1;
            break;
        case STEP_KEY_STICK_Y:
            if (STEP_KEY_STICK_THRESHOLD < __builtin_fabsf(pad->stickY)) done = 1;
            break;
        case STEP_KEY_DOUBLE_JUMP:
            if (g_player != 0 && g_player->state == PLAYER_STATE_AIR) done = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
            break;
        case STEP_KEY_VAULT_OPENED:
        {
            // The vault bit read through a local of its own, unsigned: read in place, or signed,
            // GCC builds the test differently.
            LevelRecord* level = g_currentLevel;
            u32 vaultBit = level->bits & LEVEL_FLAG_VAULT;
            done = vaultBit != 0;
        }
            break;
        default:
            done = (pad->flags & g_stepWaitButtonMasks[key]) != 0;
            break;
        }
        if (done != 0) {
            flags = 0;
        } else {
            g_palBinocucomScreen.buttonGlyph = g_stepWaitButtonGlyphs[key];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}
