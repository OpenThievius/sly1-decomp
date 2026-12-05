// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arcs' phase and target at 0x578 and 0x580 (US 0x268, 0x270); the Binocucom screen's button
// glyph and value at 0x584 and 0x58C (US 0x2F8, 0x300).

s32 TestStepWaitConditions(StepSequence* self)
{
    s32 flags = self->waitFlags;
    if (flags & 2) {
        SequenceStep* nextStep = self->stepIndex < self->stepCount - 1 ? &((SequenceStep*)self->steps)[self->stepIndex + 1] : 0;
        if (nextStep != 0 && nextStep->type == 2) {
            if (flags == 2) return 0;
        }
        if (((PalHeldItemSparkle*)&g_leftArcElement)->target == self->leftSpeaker && ((PalHeldItemSparkle*)&g_leftArcElement)->phase == 1) flags &= 0xFFFFFFFD;
    }
    if (flags & 4) {
        SequenceStep* nextStep = self->stepIndex < self->stepCount - 1 ? &((SequenceStep*)self->steps)[self->stepIndex + 1] : 0;
        if (nextStep != 0 && nextStep->type == 1 && flags == 4) return 0;
        if (((PalHeldItemSparkle*)&g_rightArcElement)->target == self->rightSpeaker && ((PalHeldItemSparkle*)&g_rightArcElement)->phase == 1) flags &= 0xFFFFFFFB;
    }
    if (flags & 1) {
        if (CheckStreamVoicePending() == 0) flags &= 0xFFFFFFFE;
    }
    if (flags & 8) {
        if (HasStreamVoice() == 0) flags &= 0xFFFFFFF7;
    }
    if (flags & 0x10) {
        if (self->animationPlayer == 0) flags &= 0xFFFFFFEF;
    }
    if (flags & 0x20) {
        if (IsBinocucomTextTyped(&g_binocucomScreen) != 0) flags &= 0xFFFFFFDF;
    }
    if (flags & 0x40) {
        if (g_camera->targetController.zoomFraction == ((PalBinocucomScreen*)&g_binocucomScreen)->targetZoom) flags &= 0xFFFFFFBF;
    }
    if (flags & 0x80) {
        if (self->waitDeadline <= g_gameClock.time) flags &= 0xFFFFFF7F;
    }
    ((PalBinocucomScreen*)&g_binocucomScreen)->buttonGlyph = 0;
    if (flags == 0x100) {
        s32 met;
        PadRecord* pad = (g_padRouting & 4) ? &g_padRecord : &g_blankPadRecord;
        s32 k = self->waitKey;
        met = 0;
        switch (k) {
        case 9:
            if (0.8f < pad->stickMagnitude) met = 1;
            break;
        case 10:
            if (0.8f < pad->secondStickMagnitude) met = 1;
            break;
        case 11:
            if (0.8f < __builtin_fabsf(pad->stickX)) met = 1;
            break;
        case 12:
            if (0.8f < __builtin_fabsf(pad->stickY)) met = 1;
            break;
        case 13:
            if (g_player != 0 && g_player->state == PLAYER_STATE_AIR) met = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
            break;
        case 14:
        {
            LevelRecord* fl = g_currentLevel;
            u32 keyBit = fl->bits & 4;
            met = keyBit != 0;
        }
            break;
        default:
            met = (pad->flags & g_stepWaitButtonMasks[k]) != 0;
            break;
        }
        if (met != 0) {
            flags = 0;
        } else {
            ((PalBinocucomScreen*)&g_binocucomScreen)->buttonGlyph = g_stepWaitButtonGlyphs[k];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}
