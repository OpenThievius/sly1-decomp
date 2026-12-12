// SPDX-License-Identifier: CC0-1.0
// 0x151A58 to 0x152438: the assist controller g_assistController (assist_controller.h): the
// level's assist level, raised after failures and lowered with progress, and the extra-life
// countdowns, lucky charms and coin drops that follow from it. It has no .rodata; its .data
// (0x261D40 to 0x261F14) is the extra-life intervals, the four tunings and the controller.
// Choice: cut by role out of pooled_object.cpp on 2026-12-10 (pooled_object.cpp says why no signal
// shows the cuts). Its start could be any function start from 0x1517C0 to 0x151A58; its end, and
// both ends of object_list.cpp after it, which has no data, any from 0x151D28 (after
// ResetAssistForLevel, the last reader of this file's .data) to 0x152810 (InitDmaChannels, the
// first reader of packet_writer.cpp's). It ends after SetAssistLevel, the controller's last method.
// Its name is ours, after the controller.
#include "common.h"
#include "screen_fade.h"
#include "pooled_object.h"
#include "assist_controller.h"
#include "signal_repeater.h"
#include "globals.h"
#include "game_progress.h"
#include "threshold_range.h"
#include "functions/pickup.h"
#include "functions/game_progress.h"
#include "functions/math_helpers.h"

// Draws a count between two bounds by the level's assist level (0 gives the first, 1 the second).
struct AssistLerp
{
    static s32 Get(s32 lo, s32 hi)
    {
        f32 s = g_currentLevel->assistLevel;
        if (lo == hi) return hi;
        if (lo < hi) return lo + (s32)(s * ((f32)hi + 0.999f - (f32)lo));
        return hi + (s32)((1.0f - s) * ((f32)lo + 0.999f - (f32)hi));
    }
};

// Other files' data, and this file's, defined at its end.
extern s32 g_worldLoadFlags;
extern AssistTuning g_assistTuningNormal[2];
extern AssistTuning g_assistTuningKeyFound;
extern AssistTuning g_assistTuningNoCarryOver;

// Other files' functions.
extern "C" void* FillMemory(void* p, s32 value, s32 size);

// This file's functions, called before their definitions.
void SetAssistLevel(AssistController* self, f32 level);

// The game's single assist controller.
void* GetAssistController(void)
{
    return &g_assistController;
}

// Zeroes the controller's 0x24 bytes.
void ClearAssistController(void* controller)
{
    FillMemory(controller, 0, sizeof(AssistController));
}

// Resets the assist controller for a new level (ApplyLevelEntryAssist's caller, on loading a
// level): the coin ranges to their defaults, the tuning by the level (no carry-over in the
// prologue, the last episode and the hubs, none once the treasure key is found, else the normal
// one), the assist level clamped to it, and the countdowns to the next bonus drop (by the assist
// level) and the next extra life (by the extra-life meter).
void ResetAssistForLevel(AssistController* self)
{
    self->bonusCoinsMin = 4;
    self->bonusCoinsMax = 6;
    self->coinsMin = 1;
    self->coinsMax = 3;
    GameProgress* progress = g_saveData;
    // The tuning for this level.
    if (progress->episodeIndex == EPISODE_PROLOGUE || progress->episodeIndex == EPISODE_LAST || progress->levelIndex == LEVEL_INDEX_HUB) self->tuning = &g_assistTuningNoCarryOver;
    else if (!(g_currentLevel->flags & LEVEL_FLAG_KEY)) self->tuning = g_assistTuningNormal;
    else self->tuning = &g_assistTuningKeyFound;
    SetAssistLevel(self, g_currentLevel->assistLevel);
    // Drops until the next coin bonus: a random count between bounds that move with the assist
    // level.
    s32 intervalMin = AssistLerp::Get(self->tuning->bonusIntervalMinAtZero, self->tuning->bonusIntervalMinAtFull);
    s32 intervalMax = AssistLerp::Get(self->tuning->bonusIntervalMaxAtZero, self->tuning->bonusIntervalMaxAtFull);
    s32 drops = RandomIntInRange(intervalMin, intervalMax);
    s32 i = 0;
    ThresholdRange* interval = 0;
    self->dropsUntilBonus = drops;
    // Drops until the next extra life: from the first interval the extra-life meter reaches (the
    // intervals go from the highest threshold down).
    for (; i < self->tuning->lifeIntervalCount; i++) {
        interval = &self->tuning->lifeIntervals[i];
        if (interval->threshold <= g_currentLevel->extraLifeMeter) break;
    }
    self->dropsUntilLife = RandomIntInRange(interval->low, interval->high);
    self->mercyCharmsGiven = 0;
}

// On entering a level (after ResetAssistForLevel): when it is the level just played being
// reloaded (WORLD_LOAD_FLAG_SAME_LEVEL), tops Sly's lucky charms up to what his assist level has
// earned (mercyCharms1 from mercyCharmLevel1, mercyCharms2 from mercyCharmLevel2); on a fresh entry
// clamps the assist level to the tuning's entry range. Then removes the lucky charm pickups.
void ApplyLevelEntryAssist(AssistController* self)
{
    if (g_worldLoadFlags & WORLD_LOAD_FLAG_SAME_LEVEL) {
        if (self->tuning->mercyCharmLevel1 <= g_currentLevel->assistLevel && g_currentLevel->assistLevel < self->tuning->mercyCharmLevel2) {
            if (g_saveData->luckyCharms < self->tuning->mercyCharms1) {
                SetLuckyCharms(self->tuning->mercyCharms1);
                self->mercyCharmsGiven = 1;
            }
        } else if (self->tuning->mercyCharmLevel2 <= g_currentLevel->assistLevel) {
            if (g_saveData->luckyCharms < self->tuning->mercyCharms2) {
                SetLuckyCharms(self->tuning->mercyCharms2);
                self->mercyCharmsGiven = 1;
            }
        }
    } else {
        SetAssistLevel(self, ClampToRange(&self->tuning->entryLevelRange, g_currentLevel->assistLevel));
    }
    RemoveLuckyCharmPickups(g_currentWorld);
}

// The assist controller's load notification: nothing to do.
void NotifyAssistControllerLoaded(void* self)
{
}

// A failure (a life lost, a race or minigame lost; amount 1 or less for a minigame done in part):
// raises the assist level by amount times the tuning's failure step, and the extra-life meter by
// amount times a step that grows with few lives left or after a game over, clamped to 0..1.
void RaiseAssistForFailure(AssistController* self, f32 amount)
{
    SetAssistLevel(self, g_currentLevel->assistLevel + amount * self->tuning->failureStep);
    s32 lives = g_saveData->lives;
    f32 lifeStep;
    if (lives < 0) {
        lifeStep = self->tuning->lifeMeterStepGameOver;
    } else {
        lifeStep = self->tuning->lifeMeterStep;
        if (lives <= self->tuning->lowLives) {
            lifeStep += self->tuning->lifeMeterStepLowLives;
        }
    }
    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + amount * lifeStep);
}

// Whether the checkpoint with this ordinal is marked as reached in the level's record.
static inline s32 IsProgressMarked(LevelRecord* level, s32 ordinal)
{
    return level->progressMarks[ordinal / 8] & (1 << (ordinal & 7));
}

// Progress (a checkpoint, or a boss phase hit): changes the assist level by the tuning's step for
// a checkpoint reached for the first time (newProgressStep) or again (repeatProgressStep; no
// checkpoint counts as new), then marks the checkpoint as reached.
void LowerAssistForProgress(AssistController* self, SignalRepeater* checkpoint)
{
    f32 step;
    if (checkpoint != 0 && IsProgressMarked(g_currentLevel, checkpoint->ordinal)) {
        step = self->tuning->repeatProgressStep;
    } else {
        step = self->tuning->newProgressStep;
    }
    SetAssistLevel(self, g_currentLevel->assistLevel + step);
    if (checkpoint != 0) {
        LevelRecord* level = g_currentLevel;
        s32 ordinal = checkpoint->ordinal;
        if (IsProgressMarked(level, ordinal)) return;
        level->progressMarks[ordinal / 8] |= 1 << (ordinal & 7);
        level->progressMarkCount++;
    }
}

// Success (the treasure key, a race or a pair job won): the assist level and the extra-life meter
// back to 0, and the progress marks cleared.
void ResetAssist(AssistController* self)
{
    SetAssistLevel(self, 0.0f);
    LevelRecord* level = g_currentLevel;
    level->extraLifeMeter = 0.0f;
    level->progressMarkCount = 0;
    FillMemory(level->progressMarks, 0, 1);
}

// What a defeated guard or a broken object drops at a point (while the world's coins are enabled):
// n coins for n above 0, nothing for 0, and for COIN_DROP_ASSISTED an extra life when its
// countdown has run out and the extra-life meter allows (which costs the meter), else a bonus of
// 4 to 6 coins when its countdown has run out, else 1 to 3. Unless keepCountdowns is set the drop
// counts down both countdowns and wears the meter down a little.
void DropRewardPickups(AssistController* self, void* point, s32 n, s32 keepCountdowns)
{
    s32 dropLife = 0;
    if (g_currentWorld->coinsEnabled != 0 && n != COIN_DROP_NONE) {
        if (!keepCountdowns) {
            self->dropsUntilLife--;
            self->dropsUntilBonus--;
        }
        if (n > 0) {
            ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, (Vec4*)point, n, 0);
        } else {
            // An extra life is due: spend the meter on it and draw the next countdown.
            if (self->dropsUntilLife < 0) {
                if (g_currentLevel->extraLifeMeter != 0.0f) {
                    dropLife = 1;
                    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + self->tuning->lifeMeterCostPerLife);
                }
                s32 i = 0;
                ThresholdRange* interval = 0;
                while (i < self->tuning->lifeIntervalCount) {
                    interval = &self->tuning->lifeIntervals[i];
                    if (g_currentLevel->extraLifeMeter >= interval->threshold) break;
                    i++;
                }
                self->dropsUntilLife = RandomIntInRange(interval->low, interval->high);
            }
            // A fuller meter shortens the countdown to the next life (to a draw from the first
            // interval it reaches, the last one left out).
            if (!keepCountdowns) {
                for (s32 i = 0; i < self->tuning->lifeIntervalCount - 1; i++) {
                    if (self->tuning->lifeIntervals[i].threshold <= g_currentLevel->extraLifeMeter) {
                        s32 drops = RandomIntInRange(self->tuning->lifeIntervals[i].low, self->tuning->lifeIntervals[i].high);
                        self->dropsUntilLife = (self->dropsUntilLife < drops) ? self->dropsUntilLife : drops;
                        break;
                    }
                }
            }
            // Drop the life, else the bonus coins (and draw the next bonus countdown), else a
            // few coins.
            if (dropLife) {
                ScatterPickups(g_currentWorld, CLASS_EXTRA_LIFE_PICKUP, (Vec4*)point, 1, 0);
            } else {
                s32 minCoins, maxCoins;
                if (self->dropsUntilBonus < 0) {
                    minCoins = self->bonusCoinsMin;
                    maxCoins = self->bonusCoinsMax;
                    s32 intervalMin = AssistLerp::Get(self->tuning->bonusIntervalMinAtZero, self->tuning->bonusIntervalMinAtFull);
                    s32 intervalMax = AssistLerp::Get(self->tuning->bonusIntervalMaxAtZero, self->tuning->bonusIntervalMaxAtFull);
                    self->dropsUntilBonus = RandomIntInRange(intervalMin, intervalMax);
                } else {
                    minCoins = self->coinsMin;
                    maxCoins = self->coinsMax;
                }
                n = RandomIntInRange(minCoins, maxCoins);
                if (n) ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, (Vec4*)point, n, 0);
            }
        }
    }
    if (!keepCountdowns) {
        g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + self->tuning->lifeMeterDecayPerDrop);
    }
}

// Stores the level's assist level, clamped to the tuning's bounds (levelRange).
void SetAssistLevel(AssistController* self, f32 level)
{
    g_currentLevel->assistLevel = ClampToRange(&self->tuning->levelRange, level);
}

// The file's .data, 0x261D40 to 0x261F14: the globals its functions read
// (g_assistController is read by many files, which keep it extern).
ThresholdRange g_extraLifeIntervals[4] = {
    { 0.8f, 2, 5 }, { 0.4f, 6, 10 }, { 0.2f, 15, 25 }, { 0.0f, 50, 100 }
};
AssistTuning g_assistTuningNormal[2] = {
    { 0, 1.0f, 0.0f, 0.6f, 0.1f, -0.8f, 0.0f, 4, 6, 0, 2, 0.399f, 1, 0.799f, 2, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 },
    { 0, 0.5f, 0.0f, 0.2f, 0.1f, -0.4f, -0.4f, 4, 6, 0, 2, 0.399f, 0, 0.799f, 0, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 },
};
AssistTuning g_assistTuningKeyFound = { 0, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 4, 6, 0, 2, 0.399f, 0, 0.799f, 0, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 };
AssistTuning g_assistTuningNoCarryOver = { 0, 1.0f, 0.0f, 0.0f, 0.1f, -0.8f, 0.0f, 4, 6, 0, 2, 0.399f, 1, 0.799f, 2, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 };
// ClearAssistController clears its 0x24 bytes.
AssistController g_assistController = {};
