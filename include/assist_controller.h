// SPDX-License-Identifier: CC0-1.0
// The assist controller, the 0x24-byte record at g_assistController (assist_controller.cpp
// defines it as zeros), and its tunings. Each level keeps in the save an assist level (0 to 1,
// LevelRecord::assistLevel): failures raise it (RaiseAssistForFailure: a life lost, a race or a
// minigame lost), each checkpoint reached for the first time lowers it (LowerAssistForProgress),
// and success sets it back to 0 (ResetAssist). On reloading the level just played it gives Sly
// lucky charms (ApplyLevelEntryAssist); bosses, minigames and races blend their difficulty by it;
// and it makes the controller's bigger coin drops come more often. A second meter,
// LevelRecord::extraLifeMeter, rises with failures too and lets a drop now and then be an extra
// life instead of coins (DropRewardPickups). Written for this project from what the game's code
// does. The record is 0x24 bytes.
#ifndef ASSIST_CONTROLLER_H
#define ASSIST_CONTROLLER_H

#include "common.h"
#include "value_range.h"

struct ThresholdRange;      // threshold_range.h

// The count a dropper hands DropRewardPickups: N > 0 drops exactly N coins.
enum CoinDropCount {
    COIN_DROP_ASSISTED = -1,    // a few coins drawn by the controller, or an extra life
    COIN_DROP_NONE = 0,
};

// A tuning AssistController::tuning points at (0x60 bytes): ResetAssistForLevel picks one by the
// level (g_assistTuningNormal, g_assistTuningKeyFound, g_assistTuningNoCarryOver).
struct AssistTuning {
    ValueRange levelRange;  // the assist level's bounds (SetAssistLevel)
    ValueRange entryLevelRange; // the bounds it is clamped to on a fresh entry (ApplyLevelEntryAssist)
    f32 failureStep;        // added to the level per failure (RaiseAssistForFailure)
    f32 newProgressStep;    // added for a checkpoint reached for the first time (LowerAssistForProgress)
    f32 repeatProgressStep; // added for one reached before
    s32 bonusIntervalMinAtZero; // the drops before a bonus drop of coins, at level 0
    s32 bonusIntervalMaxAtZero;
    s32 bonusIntervalMinAtFull; // the same at level 1
    s32 bonusIntervalMaxAtFull;
    f32 mercyCharmLevel1;   // from this level a reload gives at least mercyCharms1 lucky charms
    s32 mercyCharms1;
    f32 mercyCharmLevel2;   // from this level, at least mercyCharms2
    s32 mercyCharms2;
    f32 lifeMeterStep;      // added to the extra-life meter per failure
    f32 lifeMeterStepGameOver; // in its place after a game over (lives below 0)
    f32 lifeMeterCostPerLife; // added to the meter when a drop is an extra life
    f32 lifeMeterDecayPerDrop; // added to the meter per counted drop
    s32 lowLives;           // with this many lives or fewer, a failure adds lifeMeterStepLowLives too
    f32 lifeMeterStepLowLives;
    s32 lifeIntervalCount;  // the entries of lifeIntervals
    ThresholdRange* lifeIntervals; // the drops between two extra lives, by the meter (g_extraLifeIntervals)
    u8 reserved[4];         // no reader
};

typedef char check_AssistTuning[sizeof(AssistTuning) == 0x60 ? 1 : -1];

struct AssistController {
    u8 reserved[4];         // no reader (ClearAssistController zeroes it)
    s32 bonusCoinsMin;      // 4: the coins of a bonus drop
    s32 bonusCoinsMax;      // 6
    s32 coinsMin;           // 1: the coins of a plain drop
    s32 coinsMax;           // 3
    s32 dropsUntilBonus;    // counted down per drop; the drop after it runs out is a bonus
    s32 dropsUntilLife;     // the same for an extra life (lifeIntervals)
    AssistTuning* tuning;   // the level's tuning (ResetAssistForLevel)
    s32 mercyCharmsGiven;   // set when a reload gave lucky charms; no reader
};

typedef char check_AssistController[sizeof(AssistController) == 0x24 ? 1 : -1];

#endif
