// SPDX-License-Identifier: CC0-1.0
// The assist controller, the 0x24-byte record at g_assistController (g_assistController; pooled_object.cpp
// defines it as zeros), and its tunings. Each level keeps in the save an assist level (0 to 1,
// LevelRecord::assistLevel): failures raise it (RaiseAssistForFailure: a life lost, a race or a
// minigame lost), each checkpoint reached for the first time lowers it (LowerAssistForProgress),
// and success sets it back to 0 (ResetAssist). On reloading the level just played it gives Sly
// lucky charms (ApplyLevelEntryAssist); bosses, minigames and races blend their difficulty by it;
// and it makes the controller's bigger coin drops come more often. A second meter,
// LevelRecord::extraLifeMeter, rises with failures too and lets a drop now and then be an extra
// life instead of coins (DropRewardPickups). Written for this project from what retail's code
// does. The size is the label's (0x24).
#ifndef ASSIST_CONTROLLER_H
#define ASSIST_CONTROLLER_H

#include "common.h"

struct ThresholdRange;      // threshold_range.h

// The count a dropper hands DropRewardPickups: N > 0 drops exactly N coins.
enum CoinDropCount {
    COIN_DROP_ASSISTED = -1,    // a few coins drawn by the controller, or an extra life
    COIN_DROP_NONE = 0,
};

// A tuning AssistController::tuning points at (0x60 bytes): ResetAssistForLevel picks one by the
// level (g_assistTuningNormal, g_assistTuningKeyFound, g_assistTuningNoCarryOver).
struct AssistTuning {
    f32 levelMin;           // 0x00: the assist level's bounds (SetAssistLevel reads them as a ValueRange)
    f32 levelMax;           // 0x04
    f32 entryLevelRange[2]; // 0x08: the bounds it is clamped to on a fresh entry (ApplyLevelEntryAssist)
    f32 failureStep;        // 0x10: added to the level per failure (RaiseAssistForFailure)
    f32 newProgressStep;    // 0x14: added for a checkpoint reached for the first time (LowerAssistForProgress)
    f32 repeatProgressStep; // 0x18: added for one reached before
    s32 bonusIntervalMinAtZero; // 0x1C: the drops before a bonus drop of coins, at level 0
    s32 bonusIntervalMaxAtZero; // 0x20
    s32 bonusIntervalMinAtFull; // 0x24: the same at level 1
    s32 bonusIntervalMaxAtFull; // 0x28
    f32 mercyCharmLevel1;   // 0x2C: from this level a reload gives at least mercyCharms1 lucky charms
    s32 mercyCharms1;       // 0x30
    f32 mercyCharmLevel2;   // 0x34: from this level, at least mercyCharms2
    s32 mercyCharms2;       // 0x38
    f32 lifeMeterStep;      // 0x3C: added to the extra-life meter per failure
    f32 lifeMeterStepGameOver; // 0x40: in its place after a game over (lives below 0)
    f32 lifeMeterCostPerLife; // 0x44: added to the meter when a drop is an extra life
    f32 lifeMeterDecayPerDrop; // 0x48: added to the meter per counted drop
    s32 lowLives;           // 0x4C: with this many lives or fewer, a failure adds lifeMeterStepLowLives too
    f32 lifeMeterStepLowLives; // 0x50
    s32 lifeIntervalCount;  // 0x54: the entries of lifeIntervals
    ThresholdRange* lifeIntervals; // 0x58: the drops between two extra lives, by the meter (g_extraLifeIntervals)
    s32 f5C;                // 0x5C
};

typedef char check_AssistTuning[sizeof(AssistTuning) == 0x60 ? 1 : -1];

struct AssistController {
    u8 pad00[0x04];
    s32 bonusCoinsMin;      // 0x04: 4: the coins of a bonus drop
    s32 bonusCoinsMax;      // 0x08: 6
    s32 coinsMin;           // 0x0C: 1: the coins of a plain drop
    s32 coinsMax;           // 0x10: 3
    s32 dropsUntilBonus;    // 0x14: counted down per drop; the drop after it runs out is a bonus
    s32 dropsUntilLife;     // 0x18: the same for an extra life (lifeIntervals)
    AssistTuning* tuning;   // 0x1C: the level's tuning (ResetAssistForLevel)
    s32 mercyCharmsGiven;   // 0x20: set when a reload gave lucky charms; no reader
};

typedef char check_AssistController[sizeof(AssistController) == 0x24 ? 1 : -1];

extern AssistController g_assistController;      // pooled_object.cpp

#endif
