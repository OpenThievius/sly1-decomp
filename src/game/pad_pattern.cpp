// SPDX-License-Identifier: CC0-1.0
// The pad's vibration: the table of its patterns, the pattern player each pad has, and the setting that
// turns vibration on or off.
#include "common.h"
#include "game_progress.h"
#include "functions/pad_pattern.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/pad.h"
#include "pad_library.h"
#include "pad_pattern.h"

// How long the motors are held off after a pattern, in frames.
#define PAD_PATTERN_RELEASE_FRAMES 4.0f

// Where the vibration setting comes from (g_vibrationSetting): the saved game's option until the
// player changes it, then the player's choice, which holds whatever game is loaded.
enum VibrationSetting {
    VIBRATION_SETTING_UNSET = 0,
    VIBRATION_SETTING_FOLLOW_OPTION = 1,
    VIBRATION_SETTING_ON = 2,
    VIBRATION_SETTING_OFF = 3,
};

PadPattern g_padPatterns[] = {
    { 1, { { { 1, 0 }, 0.05f } } },
    { 2, { { { 0, 150 }, 0.05f }, { { 0, 0 }, 0.05f } } },
    { 2, { { { 0, 210 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 2, { { { 0, 255 }, 0.1f }, { { 0, 0 }, 0.1f } } },
    { 7, { { { 0, 210 }, 0.1f }, { { 0, 190 }, 0.01f }, { { 0, 170 }, 0.01f }, { { 0, 150 }, 0.01f },
           { { 0, 130 }, 0.01f }, { { 0, 110 }, 0.01f }, { { 0, 0 }, 0.25f } } },
    { 2, { { { 1, 255 }, 0.1f }, { { 1, 0 }, 0.05f } } },
    { 2, { { { 0, 170 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 2, { { { 0, 170 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 2, { { { 0, 170 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 3, { { { 0, 160 }, 0.15f }, { { 0, 0 }, 0.1f }, { { 0, 90 }, 0.05f } } },
    { 5, { { { 0, 255 }, 0.2f }, { { 0, 0 }, 0.08f }, { { 0, 200 }, 0.13f }, { { 0, 0 }, 0.06f },
           { { 0, 150 }, 0.11f } } },
};

s32 g_vibrationSetting = VIBRATION_SETTING_UNSET;

// Sends a step of the pattern being played to the pad. The bytes after the first two drive no motor and are left unset.
static inline void SendPadPatternStep(PadPatternPlayer* self, s32 step)
{
    u8 motors[PAD_ACTUATOR_BYTES];
    motors[0] = self->pattern->steps[step].motors[0];
    motors[1] = self->pattern->steps[step].motors[1];
    SetPadActuatorBytes(self->port, self->slot, motors);
}

// Assigns the pattern player to a pad. One that had a pad stops what it plays there first.
void ClaimPadPatternPlayer(PadPatternPlayer* self, s32 port, s32 slot)
{
    if (self->state == PAD_PATTERN_UNCLAIMED) {
        SetPadPatternState(self, PAD_PATTERN_IDLE);
    } else {
        SetPadPatternState(self, PAD_PATTERN_RELEASING);
    }
    self->port = port;
    self->slot = slot;
}

// Steps a pad's vibration, once a frame: the pattern's steps in a loop until its time is up or the
// game pauses, then the motors held off for a few frames.
void UpdatePadPatternPlayer(PadPatternPlayer* self)
{
    f32 dt = g_gameClock.step;
    switch (self->state) {
    case PAD_PATTERN_PLAYING:
        if (g_gameClock.running != 0 && self->timeLeft > 0.0f) {
            self->stepTime -= dt;
            if (self->stepTime <= 0.0f) {
                self->step++;
                if (self->step >= self->pattern->count) {
                    self->step = 0;
                }
                SendPadPatternStep(self, self->step);
                self->stepTime = self->pattern->steps[self->step].duration;
            }
            self->timeLeft -= dt;
        } else {
            SetPadPatternState(self, PAD_PATTERN_RELEASING);
        }
        break;
    case PAD_PATTERN_RELEASING:
    case PAD_PATTERN_STOPPING:
        if (self->stepTime > 0.0f) {
            StopPadPatternOutput(self);
            self->stepTime -= dt;
        } else {
            SetPadPatternState(self, self->state == PAD_PATTERN_RELEASING ? PAD_PATTERN_IDLE : PAD_PATTERN_UNCLAIMED);
        }
        break;
    }
}

void StartPadPatternFromTable(PadPatternPlayer* self, s32 index, f32 duration)
{
    StartPadPattern(self, &g_padPatterns[index], duration);
}

// Vibrates the pad with a pattern for `duration` seconds, from the pattern's start even when it is
// already playing.
void StartPadPattern(PadPatternPlayer* self, PadPattern* pattern, f32 duration)
{
    if (self->state != PAD_PATTERN_UNCLAIMED && pattern->count > 0 && IsVibrationEnabled(g_saveData)) {
        self->timeLeft = duration;
        self->pattern = pattern;
        self->step = 0;
        self->stepTime = pattern->steps[0].duration;
        self->state = PAD_PATTERN_NONE;
        SetPadPatternState(self, PAD_PATTERN_PLAYING);
    }
}

void SetPadPatternState(PadPatternPlayer* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    switch (state) {
    case PAD_PATTERN_PLAYING:
        SendPadPatternStep(self, 0);
        break;
    case PAD_PATTERN_RELEASING:
    case PAD_PATTERN_STOPPING:
        StopPadPatternOutput(self);
        self->stepTime = g_gameClock.step * PAD_PATTERN_RELEASE_FRAMES;
        break;
    case PAD_PATTERN_UNCLAIMED:
    case PAD_PATTERN_IDLE:
        break;
    }
    self->state = state;
}

// Turns both motors off, leaving the other bytes unset as SendPadPatternStep does.
void StopPadPatternOutput(PadPatternPlayer* self)
{
    u8 motors[PAD_ACTUATOR_BYTES];
    motors[0] = 0;
    motors[1] = 0;
    SetPadActuatorBytes(self->port, self->slot, motors);
}

void InitVibrationSetting(void)
{
    if (g_vibrationSetting == VIBRATION_SETTING_UNSET) {
        g_vibrationSetting = VIBRATION_SETTING_FOLLOW_OPTION;
    }
}

// Writes the player's choice, if there is one, into the options of a game that is started, loaded or saved.
void ApplyVibrationSetting(GameProgress* progress)
{
    switch (g_vibrationSetting) {
    case VIBRATION_SETTING_FOLLOW_OPTION:
        break;
    case VIBRATION_SETTING_ON:
        progress->flags &= ~GAME_FLAG_VIBRATION_OFF;
        break;
    case VIBRATION_SETTING_OFF:
        progress->flags |= GAME_FLAG_VIBRATION_OFF;
        break;
    }
}

s32 IsVibrationEnabled(GameProgress* progress)
{
    switch (g_vibrationSetting) {
    case VIBRATION_SETTING_FOLLOW_OPTION:
        break;
    case VIBRATION_SETTING_ON:
        return 1;
    case VIBRATION_SETTING_UNSET:
    case VIBRATION_SETTING_OFF:
        return 0;
    }
    return (progress->flags & GAME_FLAG_VIBRATION_OFF) == 0;
}

// Turns vibration on or off, in the game's options and as the player's choice.
void ToggleVibration(GameProgress* progress)
{
    switch (g_vibrationSetting) {
    case VIBRATION_SETTING_FOLLOW_OPTION:
        progress->flags ^= GAME_FLAG_VIBRATION_OFF;
        break;
    case VIBRATION_SETTING_ON:
        progress->flags |= GAME_FLAG_VIBRATION_OFF;
        break;
    case VIBRATION_SETTING_OFF:
        progress->flags &= ~GAME_FLAG_VIBRATION_OFF;
        break;
    }
    if (progress->flags & GAME_FLAG_VIBRATION_OFF) {
        g_vibrationSetting = VIBRATION_SETTING_OFF;
    } else {
        g_vibrationSetting = VIBRATION_SETTING_ON;
    }
}
