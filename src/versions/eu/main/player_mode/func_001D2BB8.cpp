// SPDX-License-Identifier: CC0-1.0
// PAL: D_002701F8's mode and state are at 0x560 and 0x570 (US 0x250 and 0x260).
struct CaptionBox_1D2BB8_eu { u8 pad0[0x560]; s32 mode; u8 pad564[0x570 - 0x564]; s32 state; };

void UpdatePowerUps(Player* self, PadRecord* pad)
{
    s32 ok;
    if (g_selectedPowerUp >= 0) {
        if ((g_powerUpRewards[g_selectedPowerUp] & GetUsableVaultRewards()) == 0) {
            SelectPowerUp(-1);
            g_saveData->lastPowerUp = -1;
        }
    }
    switch (g_selectedPowerUp) {
    case POWER_UP_NONE:
        ok = 1;
        break;
    case POWER_UP_SLOW:
    case POWER_UP_FAST:
        ok = AreFloatsNearlyEqual(g_stepScale, 1.0f, 0.0001f);
        break;
    case POWER_UP_ROLL:
        ok = 0;
        if (g_player == 0 || g_player->state != PLAYER_STATE_ROLL) {
            ok = 1;
        }
        break;
    case POWER_UP_DIVE:
        ok = 0;
        if (g_player == 0) {
            ok = 1;
            break;
        }
        {
            s32 state = g_player->state;
            if (state == 10) {
                break;
            }
            if (state == 2 && g_player->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                break;
            }
        }
        ok = 1;
        break;
    case POWER_UP_DECOY:
        ok = g_player->state != PLAYER_STATE_DECOY;
        break;
    case POWER_UP_STUN:
        ok = 0;
        if (g_player->state != PLAYER_STATE_STUN) {
            ok = g_player->stunActive == 0;
        }
        break;
    case POWER_UP_MINE:
        ok = g_player->state != PLAYER_STATE_MINE;
        break;
    }
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        ok = 0;
    }
    if (((CaptionBox_1D2BB8_eu*)&g_typedTextCaptionBox)->mode != 0) {
        ok = 0;
    }
    if (ok && (pad->flags & (PAD_BUTTON_L2 | PAD_BUTTON_R2))) {
        s32 m = FindNextUsablePowerUp(pad, g_selectedPowerUp, POWER_UP_COUNT, g_powerUpRewards);
        g_saveData->lastPowerUp = -1;
        SelectPowerUp(m);
    }
    switch (g_selectedPowerUp) {
    case POWER_UP_FAST:
        if (((CaptionBox_1D2BB8_eu*)&g_typedTextCaptionBox)->state == 3) {
            self->speedUpAmount = 0.0f;
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            self->speedUpAmount = 1.0f;
        } else {
            self->speedUpAmount = ApproachValueWithRamp(self->speedUpAmount, 0.0f, g_frameStep, (RampProfile*)g_fastTimeRamp, 0);
        }
        g_stepScale = self->speedUpAmount * g_fastTimeScale + (1.0f - self->speedUpAmount);
        break;
    case POWER_UP_SLOW:
        if (g_padSelectFlags & 3) {
            self->slowDownHeld = 0;
        } else if (((CaptionBox_1D2BB8_eu*)&g_typedTextCaptionBox)->state == 3) {
            self->slowDownHeld = 0;
        } else if (self->state == PLAYER_STATE_AIR) {
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                self->slowDownHeld = 1;
            }
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                self->slowDownHeld = 1;
            } else {
                self->slowDownHeld = 0;
            }
        } else {
            self->slowDownHeld = 0;
        }
        if (self->slowDownHeld != 0) {
            g_stepScale = g_slowTimeScale[0];
        } else {
            g_stepScale = 1.0f;
        }
        break;
    case POWER_UP_ROLL:
        switch (self->state) {
        case PLAYER_STATE_STAND:
        case PLAYER_STATE_RUN:
        case PLAYER_STATE_AIR:
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                if (self->groundContact != 0) {
                    SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL);
                } else {
                    SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL_AIRBORNE);
                }
            }
        }
        break;
    case POWER_UP_DECOY:
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->contactOwner != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPlayerState(self, PLAYER_STATE_DECOY, PLAYER_SUBSTATE_NONE);
        }
        break;
    case POWER_UP_STUN:
        if ((u32)self->state < PLAYER_STATE_AIR) {
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                SetPlayerState(self, PLAYER_STATE_STUN, PLAYER_SUBSTATE_NONE);
            }
        }
        if (self->stunActive != 0 && 3.0f < g_gameClock.time - self->stunTime) {
            SetStunActive(self, 0);
        }
        break;
    case POWER_UP_MINE:
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->f1518 != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            if (IsObjectAttached((BaseObject*)self->f1518)) {
                Vec4 d;
                Vu0::Q(d) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->f1518)->v140), Vu0::Q(self->v140));
                self->heading = ArctangentOfRatio(d.y, d.x);
                TurnColliderTowardHeading(self);
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DETONATE);
            } else {
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DROP);
            }
        }
        break;
    }
}
