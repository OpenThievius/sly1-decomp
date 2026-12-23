// SPDX-License-Identifier: CC0-1.0
// The assist controller (assist_controller.h): the level's assist level and extra-life meter, and the
// lucky charms, coins and extra lives they give.
#include "common.h"
#include "world_load_request.h"
#include "screen_fade.h"
#include "class_id.h"
#include "assist_controller.h"
#include "signal_repeater.h"
#include "placed_object.h"
#include "world.h"
#include "game_progress.h"
#include "threshold_range.h"
#include "functions/pickup.h"
#include "functions/game_progress.h"
#include "functions/math_helpers.h"
#include "functions/assist_controller.h"
#include "functions/world_load.h"
#include "functions/memory_set.h"
#include "functions/world.h"
#include "rounded_lerp.h"
#include "scalar_math.h"

AssistController* GetAssistController()
{
    return &g_assistController;
}

void ClearAssistController(AssistController* self)
{
    FillMemory(self, 0, sizeof(AssistController));
}

// Draws the drops until the next bonus drop, fewer at a higher assist level.
static inline s32 DrawDropsUntilBonus(AssistController* self)
{
    s32 min = RoundedLerp(self->tuning->bonusIntervalMinAtZero, self->tuning->bonusIntervalMinAtFull,
                          g_currentLevel->assistLevel);
    s32 max = RoundedLerp(self->tuning->bonusIntervalMaxAtZero, self->tuning->bonusIntervalMaxAtFull,
                          g_currentLevel->assistLevel);
    return RandomIntInRange(min, max);
}

// Draws the drops until the next extra life, from the interval the extra-life meter reaches.
static inline s32 DrawDropsUntilLife(AssistController* self)
{
    ThresholdRange* interval = NULL;
    for (s32 i = 0; i < self->tuning->lifeIntervalCount; i++) {
        interval = &self->tuning->lifeIntervals[i];
        if (g_currentLevel->extraLifeMeter >= interval->threshold) {
            break;
        }
    }
    return RandomIntInRange(interval->low, interval->high);
}

// Sets the controller up for the level being loaded: its tuning, the assist level held to the
// tuning's bounds, and the countdowns to the next bonus drop and the next extra life.
void ResetAssistForLevel(AssistController* self)
{
    self->bonusCoinsMin = 4;
    self->bonusCoinsMax = 6;
    self->coinsMin = 1;
    self->coinsMax = 3;
    GameProgress* progress = g_saveData;
    if (progress->episodeIndex == EPISODE_PROLOGUE || progress->episodeIndex == EPISODE_LAST
        || progress->levelIndex == LEVEL_INDEX_HUB) {
        self->tuning = &g_assistTuningNoCarryOver;
    } else if (!(g_currentLevel->flags & LEVEL_FLAG_KEY)) {
        self->tuning = g_assistTuningNormal;
    } else {
        self->tuning = &g_assistTuningKeyFound;
    }
    SetAssistLevel(self, g_currentLevel->assistLevel);
    self->dropsUntilBonus = DrawDropsUntilBonus(self);
    self->dropsUntilLife = DrawDropsUntilLife(self);
    self->mercyCharmsGiven = 0;
}

// Runs on entering a level, after ResetAssistForLevel. Reloading the level just played tops Sly's lucky
// charms up to what his assist level has earned; a fresh entry holds the assist level to the tuning's
// entry bounds. Then takes the lucky charm pickups out of the level if Sly cannot use them.
void ApplyLevelEntryAssist(AssistController* self)
{
    if (g_worldLoadRequest.flags & WORLD_LOAD_FLAG_SAME_LEVEL) {
        if (self->tuning->mercyCharmLevel1 <= g_currentLevel->assistLevel
            && g_currentLevel->assistLevel < self->tuning->mercyCharmLevel2) {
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

// Called once the level is loaded; does nothing.
void NotifyAssistControllerLoaded(AssistController* self)
{
}

// A failure (a life lost, a race or minigame lost; amount below 1 for a minigame or a race done in part)
// raises the assist level and the extra-life meter, the meter more with few lives left or after a
// game over.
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

// Whether the checkpoint with this ordinal is marked as reached in the level's progress.
static inline s32 IsProgressMarked(LevelProgress* level, s32 ordinal)
{
    return level->progressMarks[ordinal / 8] & (1 << (ordinal & 7));
}

// Progress (a checkpoint, or null for a boss hit for the first time) lowers the assist level, a
// checkpoint reached before by its own step, then marks the checkpoint as reached.
void LowerAssistForProgress(AssistController* self, SignalRepeater* checkpoint)
{
    f32 step;
    if (checkpoint && IsProgressMarked(g_currentLevel, checkpoint->ordinal)) {
        step = self->tuning->repeatProgressStep;
    } else {
        step = self->tuning->newProgressStep;
    }
    SetAssistLevel(self, g_currentLevel->assistLevel + step);
    if (checkpoint) {
        LevelProgress* level = g_currentLevel;
        s32 ordinal = checkpoint->ordinal;
        if (!IsProgressMarked(level, ordinal)) {
            level->progressMarks[ordinal / 8] |= 1 << (ordinal & 7);
            level->progressMarkCount++;
        }
    }
}

// Success (the treasure key, a race or the treasure chest hunt won): the assist level and the extra-life meter
// back to 0, and the progress marks cleared.
// Bug: clears only the first eight marks.
void ResetAssist(AssistController* self)
{
    SetAssistLevel(self, 0.0f);
    LevelProgress* level = g_currentLevel;
    level->extraLifeMeter = 0.0f;
    level->progressMarkCount = 0;
    FillMemory(level->progressMarks, 0, 1);
}

// Drops what a defeated guard or a broken object leaves at a point, while the world's coins are
// enabled: coinCount coins when it is above 0, or for COIN_DROP_ASSISTED an extra life when one is due and the
// extra-life meter is not empty (this takes some off the meter), else a bonus of coins when one is due, else
// a few. Unless keepCountdowns is set the drop counts toward both and wears the meter down a little, the meter
// even when nothing is dropped.
void DropRewardPickups(AssistController* self, Vec4* point, s32 coinCount, s32 keepCountdowns)
{
    s32 dropLife = 0;
    if (g_currentWorld->coinsEnabled != 0 && coinCount != COIN_DROP_NONE) {
        if (!keepCountdowns) {
            self->dropsUntilLife--;
            self->dropsUntilBonus--;
        }
        if (coinCount > 0) {
            ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, point, coinCount, NULL);
        } else {
            if (self->dropsUntilLife < 0) {
                if (g_currentLevel->extraLifeMeter != 0.0f) {
                    dropLife = 1;
                    g_currentLevel->extraLifeMeter = ClampToRange(
                        &g_unitRange, g_currentLevel->extraLifeMeter + self->tuning->lifeMeterCostPerLife);
                }
                self->dropsUntilLife = DrawDropsUntilLife(self);
            }
            // A fuller meter shortens the countdown to the next life; the last interval never does.
            if (!keepCountdowns) {
                for (s32 i = 0; i < self->tuning->lifeIntervalCount - 1; i++) {
                    if (self->tuning->lifeIntervals[i].threshold <= g_currentLevel->extraLifeMeter) {
                        s32 drops = RandomIntInRange(self->tuning->lifeIntervals[i].low, self->tuning->lifeIntervals[i].high);
                        self->dropsUntilLife = MinInt(self->dropsUntilLife, drops);
                        break;
                    }
                }
            }
            if (dropLife) {
                ScatterPickups(g_currentWorld, CLASS_EXTRA_LIFE_PICKUP, point, 1, NULL);
            } else {
                s32 minCoins, maxCoins;
                if (self->dropsUntilBonus < 0) {
                    minCoins = self->bonusCoinsMin;
                    maxCoins = self->bonusCoinsMax;
                    self->dropsUntilBonus = DrawDropsUntilBonus(self);
                } else {
                    minCoins = self->coinsMin;
                    maxCoins = self->coinsMax;
                }
                coinCount = RandomIntInRange(minCoins, maxCoins);
                if (coinCount) {
                    ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, point, coinCount, NULL);
                }
            }
        }
    }
    if (!keepCountdowns) {
        g_currentLevel->extraLifeMeter = ClampToRange(
            &g_unitRange, g_currentLevel->extraLifeMeter + self->tuning->lifeMeterDecayPerDrop);
    }
}

// Sets the level's assist level, held to the tuning's bounds.
void SetAssistLevel(AssistController* self, f32 level)
{
    g_currentLevel->assistLevel = ClampToRange(&self->tuning->levelRange, level);
}

ThresholdRange g_extraLifeIntervals[] = {
    { 0.8f, 2, 5 }, { 0.4f, 6, 10 }, { 0.2f, 15, 25 }, { 0.0f, 50, 100 }
};
// The tuning of a job whose key is still to be won; the second, weaker one is unused.
AssistTuning g_assistTuningNormal[] = {
    {
        { 0.0f, 1.0f }, { 0.0f, 0.6f },     // levelRange, entryLevelRange
        0.1f, -0.8f, 0.0f,                  // failureStep, newProgressStep, repeatProgressStep
        4, 6, 0, 2,                         // the bonus intervals
        0.399f, 1, 0.799f, 2,               // the mercy charms
        0.075f, 0.25f, -0.2f, -0.003f,      // the extra-life meter's steps
        2, 0.075f,                          // lowLives, lifeMeterStepLowLives
        ARRAY_COUNT(g_extraLifeIntervals), g_extraLifeIntervals
    },
    {
        { 0.0f, 0.5f }, { 0.0f, 0.2f },
        0.1f, -0.4f, -0.4f,
        4, 6, 0, 2,
        0.399f, 0, 0.799f, 0,
        0.075f, 0.25f, -0.2f, -0.003f,
        2, 0.075f,
        ARRAY_COUNT(g_extraLifeIntervals), g_extraLifeIntervals
    },
};
AssistTuning g_assistTuningKeyFound = {
    { 0.0f, 0.0f }, { 0.0f, 0.2f },
    0.0f, 0.0f, 0.0f,
    4, 6, 0, 2,
    0.399f, 0, 0.799f, 0,
    0.075f, 0.25f, -0.2f, -0.003f,
    2, 0.075f,
    ARRAY_COUNT(g_extraLifeIntervals), g_extraLifeIntervals
};
AssistTuning g_assistTuningNoCarryOver = {
    { 0.0f, 1.0f }, { 0.0f, 0.0f },
    0.1f, -0.8f, 0.0f,
    4, 6, 0, 2,
    0.399f, 1, 0.799f, 2,
    0.075f, 0.25f, -0.2f, -0.003f,
    2, 0.075f,
    ARRAY_COUNT(g_extraLifeIntervals), g_extraLifeIntervals
};
AssistController g_assistController = {};
