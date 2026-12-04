// SPDX-License-Identifier: CC0-1.0
// PAL: D_002708E0/D_00271558 Hld fields at 0x578 and 0x580 (US 0x268, 0x270); D_002701F8 Sc fields at 0x584 and 0x58C (US 0x2F8, 0x300).
struct Hld_151300_eu { u8 pad[0x578]; s32 f578; u8 pad2[4]; s32 f580; };
struct Sc_151300_eu { u8 pad[0x584]; u8 f584; u8 pad2[7]; f32 f58C; };

s32 TestStepWaitConditions(StepSequence* self)
{
    s32 flags = self->waitFlags;
    if (flags & 2) {
        SequenceStep* e = self->step2E4 < self->count2DC - 1 ? &((SequenceStep*)self->steps2E0)[self->step2E4 + 1] : 0;
        if (e != 0 && e->type == 2) {
            if (flags == 2) return 0;
        }
        if (((Hld_151300_eu*)&g_leftArcElement)->f580 == self->f2F0 && ((Hld_151300_eu*)&g_leftArcElement)->f578 == 1) flags &= 0xFFFFFFFD;
    }
    if (flags & 4) {
        SequenceStep* e = self->step2E4 < self->count2DC - 1 ? &((SequenceStep*)self->steps2E0)[self->step2E4 + 1] : 0;
        if (e != 0 && e->type == 1 && flags == 4) return 0;
        if (((Hld_151300_eu*)&g_rightArcElement)->f580 == self->f2F4 && ((Hld_151300_eu*)&g_rightArcElement)->f578 == 1) flags &= 0xFFFFFFFB;
    }
    if (flags & 1) {
        if (CheckStreamVoicePending() == 0) flags &= 0xFFFFFFFE;
    }
    if (flags & 8) {
        if (HasStreamVoice() == 0) flags &= 0xFFFFFFF7;
    }
    if (flags & 0x10) {
        if (self->player2F8 == 0) flags &= 0xFFFFFFEF;
    }
    if (flags & 0x20) {
        if (IsTextPanelTextTyped(&g_typedTextCaptionBox) != 0) flags &= 0xFFFFFFDF;
    }
    if (flags & 0x40) {
        if (g_camera->ctl460.zoomFraction == ((Sc_151300_eu*)&g_typedTextCaptionBox)->f58C) flags &= 0xFFFFFFBF;
    }
    if (flags & 0x80) {
        if (self->waitDeadline <= g_gameClock.time) flags &= 0xFFFFFF7F;
    }
    ((Sc_151300_eu*)&g_typedTextCaptionBox)->f584 = 0;
    if (flags == 0x100) {
        s32 r;
        PadRecord* in = (g_padRouting & 4) ? &g_padRecord : &g_blankPadRecord;
        s32 k = self->waitKey;
        r = 0;
        switch (k) {
        case 9:
            if (0.8f < in->stickMagnitude) r = 1;
            break;
        case 10:
            if (0.8f < in->secondStickMagnitude) r = 1;
            break;
        case 11:
            if (0.8f < __builtin_fabsf(in->stickX)) r = 1;
            break;
        case 12:
            if (0.8f < __builtin_fabsf(in->stickY)) r = 1;
            break;
        case 13:
            if (g_player != 0 && g_player->state == PLAYER_STATE_AIR) r = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
            break;
        case 14:
        {
            LevelRecord* fl = g_currentLevel;
            u32 t = fl->bits & 4;
            r = t != 0;
        }
            break;
        default:
            r = (in->flags & g_stepWaitButtonMasks[k]) != 0;
            break;
        }
        if (r != 0) {
            flags = 0;
        } else {
            ((Sc_151300_eu*)&g_typedTextCaptionBox)->f584 = g_stepWaitButtonGlyphs[k];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}

