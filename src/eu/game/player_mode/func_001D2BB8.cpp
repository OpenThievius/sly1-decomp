// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's mode and state are at 0x560 and 0x570 (US 0x250 and 0x260).

void UpdatePowerUps(Player* self, PadRecord* pad)
{
    s32 idle;
    // Drop a selection the world no longer allows
    if (g_selectedPowerUp >= 0) {
        if ((g_powerUpRewards[g_selectedPowerUp] & GetUsableVaultRewards()) == 0) {
            SelectPowerUp(POWER_UP_NONE);
            g_saveData->lastPowerUp = POWER_UP_NONE;
        }
    }
    // Whether the selected power-up is idle, so that the selection may change
    switch (g_selectedPowerUp) {
    case POWER_UP_NONE:
        idle = 1;
        break;
    case POWER_UP_SLOW:
    case POWER_UP_FAST:
        // Idle once the game's speed is back to normal
        idle = AreFloatsNearlyEqual(g_stepScale, 1.0f, 0.0001f);
        break;
    case POWER_UP_ROLL:
        idle = 0;
        if (g_player == 0 || g_player->state != PLAYER_STATE_ROLL) {
            idle = 1;
        }
        break;
    case POWER_UP_DIVE:
        idle = 0;
        if (g_player == 0) {
            idle = 1;
            break;
        }
        {
            // Busy diving, on the ground or in the air to collect
            s32 state = g_player->state;
            if (state == PLAYER_STATE_DIVE) {
                break;
            }
            if (state == PLAYER_STATE_AIR && g_player->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                break;
            }
        }
        idle = 1;
        break;
    case POWER_UP_DECOY:
        idle = g_player->state != PLAYER_STATE_DECOY;
        break;
    case POWER_UP_STUN:
        idle = 0;
        if (g_player->state != PLAYER_STATE_STUN) {
            idle = g_player->stunActive == 0;
        }
        break;
    case POWER_UP_MINE:
        idle = g_player->state != PLAYER_STATE_MINE;
        break;
    }
    // Nothing changes while Sly is hurt or the binocucom screen is in use
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        idle = 0;
    }
    if (((PalBinocucomScreen*)&g_binocucomScreen)->mode != 0) {
        idle = 0;
    }
    // L2 and R2 step to the next usable power-up; clearing lastPowerUp first always shows its label
    if (idle && (pad->flags & (PAD_BUTTON_L2 | PAD_BUTTON_R2))) {
        s32 next = FindNextUsablePowerUp(pad, g_selectedPowerUp, POWER_UP_COUNT, g_powerUpRewards);
        g_saveData->lastPowerUp = POWER_UP_NONE;
        SelectPowerUp(next);
    }
    // Run the selected power-up on Triangle
    switch (g_selectedPowerUp) {
    // Held Triangle runs the game fast; let go, the speed eases back to normal
    case POWER_UP_FAST:
        if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_FRAMED_CAPTION) {
            self->speedUpAmount = 0.0f;
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            self->speedUpAmount = 1.0f;
        } else {
            self->speedUpAmount = ApproachValueWithRamp(self->speedUpAmount, 0.0f, g_frameStep, (RampProfile*)g_fastTimeRamp, 0);
        }
        g_stepScale = self->speedUpAmount * g_fastTimeScale + (1.0f - self->speedUpAmount);
        break;
    // A press in the air slows the game until Sly lands (SetPlayerState) or jumps again without
    // Triangle held (ControlPlayer); on the ground, holding Triangle slows it only with the
    // Perpetual Slow Motion page, and with it the slow lasts past the landing while Triangle is held
    case POWER_UP_SLOW:
        // Not while a menu or a scene has the pad
        if (g_padSelectFlags & (PAD_SELECT_MENU | PAD_SELECT_CONTROLS_ONLY)) {
            self->slowMotionOn = 0;
        } else if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_FRAMED_CAPTION) {
            self->slowMotionOn = 0;
        } else if (self->state == PLAYER_STATE_AIR) {
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                self->slowMotionOn = 1;
            }
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                self->slowMotionOn = 1;
            } else {
                self->slowMotionOn = 0;
            }
        } else {
            self->slowMotionOn = 0;
        }
        if (self->slowMotionOn != 0) {
            g_stepScale = g_slowTimeScale[0];
        } else {
            g_stepScale = 1.0f;
        }
        break;
    // Triangle rolls from standing, running or the air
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
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->decoy != 0) {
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
        // The stun wears off after 3 seconds
        if (self->stunActive != 0 && 3.0f < g_gameClock.time - self->stunTime) {
            SetStunActive(self, 0);
        }
        break;
    case POWER_UP_MINE:
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->mine != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            // With a mine out, Triangle turns Sly toward it and sets it off; else it drops one
            if (IsObjectAttached(self->mine)) {
                Vec4 offset;
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(self->mine->worldPos), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(offset.y, offset.x);
                TurnColliderTowardHeading(self);
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DETONATE);
            } else {
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DROP);
            }
        }
        break;
    }
}
