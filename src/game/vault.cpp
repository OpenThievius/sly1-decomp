// SPDX-License-Identifier: CC0-1.0
// The vaults: the three dials of the combination lock, Bentley's lines about the lock and the clue
// bottles, and the reward a vault gives: the Police File, an episode's blueprints or a page of the
// Thievius Raccoonus.
#include "common.h"
#include "player.h"
#include "vault.h"
#include "current_level.h"
#include "world.h"
#include "switch.h"
#include "step_sequence.h"
#include "object_link.h"
#include "binocucom.h"
#include "screen_element.h"
#include "pad_record.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/memory_card.h"
#include "functions/collectible.h"
#include "functions/vault.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/power_up.h"
#include "functions/step_sequence.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/object_finder.h"
#include "functions/screen_element.h"
#include "functions/world.h"
#include "power_up.h"
#include "player_state.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "state_graph.h"

// What the pad asks of the dials.
enum VaultMove {
    VAULT_MOVE_NONE = -1,
    VAULT_MOVE_NEXT_DIAL = 0,
    VAULT_MOVE_PREVIOUS_DIAL = 1,
    VAULT_MOVE_UP = 2,
    VAULT_MOVE_DOWN = 3,
};

// The rewards in the order of Vault::rewardSequences. Invisibility comes from a boss and has no
// sequence; the clue bottle magnet has one, though no vault gives it.
s32 g_vaultRewardTable[VAULT_REWARD_COUNT] = {
    VAULT_REWARD_DIVE,
    VAULT_REWARD_ROLL,
    VAULT_REWARD_SLOW_MOTION,
    VAULT_REWARD_DIVE_COLLECTION,
    VAULT_REWARD_INVISIBILITY,
    VAULT_REWARD_COIN_MAGNET,
    VAULT_REWARD_MINE,
    VAULT_REWARD_FAST,
    VAULT_REWARD_WATER_SAFETY,
    VAULT_REWARD_DECOY,
    VAULT_REWARD_CLUE_BOTTLE_MAGNET,
    VAULT_REWARD_ELECTRIC_ROLL,
    VAULT_REWARD_COMPUTER_HACKING,
    VAULT_REWARD_INVISIBLE_MOVE,
    VAULT_REWARD_PERPETUAL_SLOW,
    VAULT_REWARD_DEFY_GRAVITY,
    VAULT_REWARD_STUN,
    0,
    0,
    0,
    0,
    0,
    0,
    VAULT_REWARD_BLUEPRINTS_4,
    VAULT_REWARD_BLUEPRINTS_1,
    VAULT_REWARD_BLUEPRINTS_2,
    VAULT_REWARD_BLUEPRINTS_3,
    VAULT_REWARD_POLICE_FILE,
};
// The vault's links. The two words after them are not used.
struct VaultLinkTable {
    ObjectLink links[26];
    s32 unused[2];
};
VaultLinkTable g_vaultLinks = {
    {
        { 0, VAULT_GRAPH_ID, offsetof(Vault, stateGraph) },
        { 0, VAULT_USE_POINT_ID, offsetof(Vault, usePoint) },
        { OBJECT_LINK_NO_START, VAULT_DIAL0_WHEEL_ID, offsetof(Vault, dials[0].wheel) },
        { OBJECT_LINK_NO_START, VAULT_DIAL1_WHEEL_ID, offsetof(Vault, dials[1].wheel) },
        { OBJECT_LINK_NO_START, VAULT_DIAL2_WHEEL_ID, offsetof(Vault, dials[2].wheel) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_DIVE, offsetof(Vault, rewardSequences[0]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_ROLL, offsetof(Vault, rewardSequences[1]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_SLOW_MOTION, offsetof(Vault, rewardSequences[2]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_DIVE_COLLECTION, offsetof(Vault, rewardSequences[3]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_COIN_MAGNET, offsetof(Vault, rewardSequences[5]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_MINE, offsetof(Vault, rewardSequences[6]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_FAST, offsetof(Vault, rewardSequences[7]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_WATER_SAFETY, offsetof(Vault, rewardSequences[8]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_DECOY, offsetof(Vault, rewardSequences[9]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_CLUE_BOTTLE_MAGNET, offsetof(Vault, rewardSequences[10]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_ELECTRIC_ROLL, offsetof(Vault, rewardSequences[11]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_COMPUTER_HACKING, offsetof(Vault, rewardSequences[12]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_INVISIBLE_MOVE, offsetof(Vault, rewardSequences[13]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_PERPETUAL_SLOW, offsetof(Vault, rewardSequences[14]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_DEFY_GRAVITY, offsetof(Vault, rewardSequences[15]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_STUN, offsetof(Vault, rewardSequences[16]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_BLUEPRINTS_4, offsetof(Vault, rewardSequences[23]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_BLUEPRINTS_1, offsetof(Vault, rewardSequences[24]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_BLUEPRINTS_2, offsetof(Vault, rewardSequences[25]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_BLUEPRINTS_3, offsetof(Vault, rewardSequences[26]) },
        { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, SEQUENCE_REWARD_POLICE_FILE, offsetof(Vault, rewardSequences[27]) },
    },
    { 0, 0 },
};

void InitVault(Vault* self)
{
    InitControllable(self);
    self->approachZoneId = OBJECT_ID_NONE;
    self->combinationLineId = OBJECT_ID_NONE;
}

void StartVaultDial(VaultDial* self, s32 startKey)
{
    self->stateGraph = (StateGraph*)FindFirstObjectById(
        g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, VAULT_DIAL_GRAPH_ID, self->wheel);
    StartAndDetachObject(self->stateGraph);
    self->walker = CreateStateWalker(self->stateGraph, self->wheel, startKey, 0);
}

// Finds the lines of each reaction by their ids and picks the one to start with at random.
static inline void FindVaultReactionLines(Vault* self)
{
    for (s32 i = 0; i < VAULT_REACTION_COUNT; i++) {
        VaultReactionGroup* group = &self->reactionGroups[i];
        for (s32 j = 0; j < group->lineIdCount; j++) {
            StepSequence* line = (StepSequence*)FindNearestObjectById(self->world, group->lineIds[j], self);
            if (line) {
                group->lines[group->lineCount++] = line;
            }
        }
        if (group->lineCount > 0) {
            group->nextLine = RandomIntInRange(0, group->lineCount - 1);
        }
    }
}

// Returns how many of the episode's vaults are open.
static inline s32 CountOpenVaults()
{
    s32 openVaults = 0;
    for (u32 i = 0; i < ARRAY_COUNT(g_currentEpisode->levels); i++) {
        if (g_currentEpisode->levels[i].flags & LEVEL_FLAG_VAULT) {
            openVaults++;
        }
    }
    return openVaults;
}

// Sets up the dials and the lines and picks the reward: in Paris the Police File; in an episode with two
// vaults open its blueprints; else the first page Sly lacks. A vault opened before stands open.
void StartVault(Vault* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_vaultLinks.links), g_vaultLinks.links);
    for (u32 i = 0; i < VAULT_DIAL_COUNT; i++) {
        StartVaultDial(&self->dials[i], VAULT_DIAL_KEY_DIGIT0);
    }
    self->stateWalker = CreateStateWalker(self->stateGraph, self, WALKER_KEY_REST, ANIMATION_PLAYER_FOLLOW_CURVES);
    self->rewardIndex = -1;

    if (g_currentLevel->flags & LEVEL_FLAG_VAULT) {
        SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPEN);
        return;
    }
    self->world->vault = self;
    FindVaultReactionLines(self);
    self->combinationLine = (StepSequence*)FindNearestObjectById(self->world, self->combinationLineId, self);
    self->approachZone = FindNearestObjectById(self->world, self->approachZoneId, self);
    if (self->approachZone) {
        self->approachZone->desc->addListener(self->approachZone, self);
    }
    if (GetCurrentLevelId() == LEVEL_PARIS_FRANCE) {
        self->reward = VAULT_REWARD_POLICE_FILE;
    } else {
        GetEpisodeBlueprintsReward(&self->reward);
        // The third vault opened in an episode holds its blueprints
        if ((self->reward & VAULT_REWARD_ALL) && CountOpenVaults() != 2) {
            self->reward = 0;
        }
        if ((self->reward & VAULT_REWARD_ALL) == 0) {
            self->reward = VAULT_REWARD_DIVE;
            while ((self->reward & VAULT_REWARD_ALL) && (g_saveData->vaultRewards & self->reward)) {
                self->reward <<= 1;
            }
            self->reward &= VAULT_REWARD_ALL;
        }
    }
    if ((self->reward & VAULT_REWARD_ALL) == 0) {
        return;
    }
    for (self->rewardIndex = 0; self->rewardIndex < VAULT_REWARD_COUNT; self->rewardIndex++) {
        if (g_vaultRewardTable[self->rewardIndex] == self->reward) {
            break;
        }
    }
    if (self->rewardIndex >= VAULT_REWARD_COUNT) {
        self->rewardIndex = -1;
    }
}

// Queues a line for ControlVaultDials, which plays them one after the other.
static inline void QueueVaultLine(Vault* self, BaseObject* line)
{
    if (line) {
        self->queue[self->queueCount++] = (StepSequence*)line;
    }
}

// Sly turns to the vault or away from it. Until he has opened two vaults Bentley explains the lock; once every
// vault is open, turning away plays the movie of the whole Thievius Raccoonus.
void HandleVaultActivation(Vault* self, s32 active)
{
    s32 key;
    GetStateWalkerTargetKey(self->stateWalker, &key);
    if (key == STATE_WALKER_KEY_NONE) {
        GetStateWalkerCurrentKey(self->stateWalker, &key);
    }
    if (active) {
        if (key != VAULT_KEY_OPEN) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0);
        }
        ResetPadStepRepeat(&g_padRecord);
        s32 flags = g_saveData->flags;
        if ((flags & GAME_FLAG_VAULT_FIRST_SCENE_PLAYED) == 0) {
            QueueVaultLine(self, FindNearestObjectById(g_currentWorld, SEQUENCE_VAULT_FIRST, self));
        } else if ((flags & GAME_FLAG_VAULT_SECOND_SCENE_PLAYED) == 0) {
            QueueVaultLine(self, FindNearestObjectById(g_currentWorld, SEQUENCE_VAULT_SECOND, self));
        }
        QueueVaultLine(self, self->combinationLine);
        if (g_player) {
            self->collector = g_player->collector;
            self->charmLossObject = g_player->charmLossObject;
        }
    } else {
        if (key != VAULT_KEY_OPEN) {
            SetStateWalkerTarget(self->stateWalker, WALKER_KEY_REST);
        }
        self->queueCount = 0;
        if ((ComputeCompletedGoals() & LEVEL_FLAG_VAULT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_VAULT);
        }
    }
}

// Selects the power-up a vault's reward gives, if it gives one.
static inline void SelectRewardPowerUp(s32 reward)
{
    switch (reward) {
    case VAULT_REWARD_DIVE:
    case VAULT_REWARD_DIVE_COLLECTION:
        SelectPowerUp(POWER_UP_DIVE);
        break;
    case VAULT_REWARD_FAST:
        SelectPowerUp(POWER_UP_FAST);
        break;
    case VAULT_REWARD_SLOW_MOTION:
    case VAULT_REWARD_PERPETUAL_SLOW:
        SelectPowerUp(POWER_UP_SLOW);
        break;
    case VAULT_REWARD_ROLL:
    case VAULT_REWARD_ELECTRIC_ROLL:
        SelectPowerUp(POWER_UP_ROLL);
        break;
    case VAULT_REWARD_DECOY:
        SelectPowerUp(POWER_UP_DECOY);
        break;
    case VAULT_REWARD_STUN:
        SelectPowerUp(POWER_UP_STUN);
        break;
    case VAULT_REWARD_MINE:
        SelectPowerUp(POWER_UP_MINE);
        break;
    }
}

// Reads what the pad asks of the dials, by its directions or by its buttons, and takes the buttons.
static inline s32 ReadVaultMove(PadRecord* pad)
{
    s32 move = VAULT_MOVE_NONE;
    s32 stepX = GetPadHorizontalStep(pad);
    s32 stepY = GetPadVerticalStep(pad);
    if (stepX < 0) {
        move = VAULT_MOVE_PREVIOUS_DIAL;
    } else if (stepX > 0) {
        move = VAULT_MOVE_NEXT_DIAL;
    } else if (stepY < 0) {
        move = VAULT_MOVE_UP;
    } else if (stepY > 0) {
        move = VAULT_MOVE_DOWN;
    } else if (pad->pressed & PAD_BUTTON_CIRCLE) {
        move = VAULT_MOVE_NEXT_DIAL;
    } else if (pad->pressed & PAD_BUTTON_SQUARE) {
        move = VAULT_MOVE_PREVIOUS_DIAL;
    } else if (pad->pressed & PAD_BUTTON_TRIANGLE) {
        move = VAULT_MOVE_UP;
    } else if (pad->pressed & PAD_BUTTON_CROSS) {
        move = VAULT_MOVE_DOWN;
    }
    ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE);
    return move;
}

// Turns the picked dial (key tells which) one way: firstKey, secondKey and thirdKey are the walker keys that turn
// dials 0, 1 and 2 that way.
static inline void TurnVaultDial(Vault* self, s32 key, s32 firstKey, s32 secondKey, s32 thirdKey)
{
    switch (key) {
    case VAULT_KEY_DIAL0:
    case VAULT_KEY_DIAL0_UP:
    case VAULT_KEY_DIAL0_DOWN:
        SetStateWalkerTarget(self->stateWalker, firstKey);
        break;
    case VAULT_KEY_DIAL1:
    case VAULT_KEY_DIAL1_UP:
    case VAULT_KEY_DIAL1_DOWN:
        SetStateWalkerTarget(self->stateWalker, secondKey);
        break;
    case VAULT_KEY_DIAL2:
    case VAULT_KEY_DIAL2_UP:
    case VAULT_KEY_DIAL2_DOWN:
        SetStateWalkerTarget(self->stateWalker, thirdKey);
        break;
    }
}

// Picks another dial or turns the picked one; key, the vault's walker key, tells which is picked.
static inline void ApplyVaultMove(Vault* self, s32 key, s32 move)
{
    switch (move) {
    case VAULT_MOVE_NEXT_DIAL:
        if (key < VAULT_KEY_DIAL0) {
            break;
        }
        if (key < VAULT_KEY_DIAL1) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1);
        } else if (key < VAULT_KEY_DIAL2) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2);
        }
        break;
    case VAULT_MOVE_PREVIOUS_DIAL:
        if (key < VAULT_KEY_DIAL1) {
            break;
        }
        if (key < VAULT_KEY_DIAL2) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0);
        } else if (key < VAULT_KEY_OPENING) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1);
        }
        break;
    case VAULT_MOVE_UP:
        TurnVaultDial(self, key, VAULT_KEY_DIAL0_UP, VAULT_KEY_DIAL1_UP, VAULT_KEY_DIAL2_UP);
        break;
    case VAULT_MOVE_DOWN:
        TurnVaultDial(self, key, VAULT_KEY_DIAL0_DOWN, VAULT_KEY_DIAL1_DOWN, VAULT_KEY_DIAL2_DOWN);
        break;
    }
}

// Plays the next of the queued lines once Bentley is silent.
static inline void PlayNextVaultLine(Vault* self)
{
    if (self->queueCount > 0 && !g_binocucomScreen.sequence) {
        TriggerStepSequence(self->queue[0]);
        self->queueCount--;
        CopyMemory(&self->queue[0], &self->queue[1], self->queueCount * sizeof(self->queue[0]));
    }
}

// Works the lock: left and right pick a dial, up and down turn it. With the three dials at rest on the
// combination's digits, hundreds first, the vault opens; once its lines are over, the move it gave is
// selected and Sly walks again.
void ControlVaultDials(Vault* self, PadRecord* pad, f32 dt)
{
    s32 current;
    s32 target;

    GetStateWalkerCurrentKey(self->stateWalker, &current);
    GetStateWalkerTargetKey(self->stateWalker, &target);
    s32 key = target != STATE_WALKER_KEY_NONE ? target : current;
    if (current == VAULT_KEY_OPEN) {
        ActivateControllable(g_player);
        return;
    }
    if (current == VAULT_KEY_OPENING && target == current) {
        if (self->queueCount == 0 && !g_binocucomScreen.sequence) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPEN);
            SelectRewardPowerUp(self->reward);
        }
    } else if (target != VAULT_KEY_OPEN) {
        if (target == VAULT_KEY_OPENING) {
            return;
        }
        ApplyVaultMove(self, key, ReadVaultMove(pad));
        // Compare each dial with its digit, up to one that is still turning or wrong
        s32 i = 0;
        s32 code = self->combination;
        for (; i < VAULT_DIAL_COUNT; i++, code *= 10) {
            VaultDial* dial = &self->dials[i];
            s32 dialTarget;
            s32 dialKey;
            GetStateWalkerTargetKey(dial->walker, &dialTarget);
            if (dialTarget != STATE_WALKER_KEY_NONE) {
                break;
            }
            GetStateWalkerCurrentKey(dial->walker, &dialKey);
            if (dialKey - VAULT_DIAL_KEY_DIGIT0 != code / 100 % 10) {
                break;
            }
        }
        if (i >= VAULT_DIAL_COUNT && (g_currentLevel->flags & LEVEL_FLAG_VAULT) == 0) {
            OpenVault(self);
            return;
        }
    }
    PlayNextVaultLine(self);
}

// Sly comes near the vault. In Paris he turns to it at once. Elsewhere Bentley comments on the clue bottles: when
// all are found, and before that on how many are left, but only until Sly has an episode's blueprints.
void HandleVaultNotification(Vault* self, s32 kind, Trigger* trigger)
{
    HandleControllableNotification(self, kind, trigger);
    if (kind != OBJECT_NOTIFY_TRIGGER_ON || trigger->owner != self->approachZone) {
        return;
    }
    if (self->startsOnApproach != 0 && g_player) {
        g_player->vault = self;
        g_player->contextMode = PLAYER_CONTEXT_MODE_VAULT;
        SetPlayerState(g_player, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
        return;
    }
    g_clueBottleCaption.vt->show(&g_clueBottleCaption);
    s32 found = g_currentLevel->clueBottlesFound;
    s32 total = g_currentWorld->clueBottleCount;
    s32 reaction = VAULT_REACTION_NONE;
    if (found == total) {
        reaction = IsLastVaultLocked(self->reward) ? VAULT_REACTION_LAST_VAULT_LOCKED : VAULT_REACTION_ALL_FOUND;
    } else if ((g_saveData->vaultRewards & VAULT_REWARD_BLUEPRINTS_ANY) == 0) {
        if (found == total - 1) {
            reaction = VAULT_REACTION_ONE_LEFT;
        } else {
            f32 share = (f32)found / (f32)total;
            if (share < 0.5f) {
                reaction = VAULT_REACTION_UNDER_HALF;
            } else if (share < 0.8f) {
                reaction = VAULT_REACTION_UNDER_80_PERCENT;
            } else {
                reaction = VAULT_REACTION_MOST;
            }
        }
    }
    // Clear the line's played mark, so that it can play again.
    if (reaction != VAULT_REACTION_NONE) {
        VaultReactionGroup* group = &self->reactionGroups[reaction];
        *group->lines[group->nextLine]->playedSlot = 0;
        TriggerStepSequence(group->lines[group->nextLine]);
        group->nextLine = (group->nextLine + 1) % group->lineCount;
    }
}

void AddVaultReactionLine(Vault* self, u32 reaction, s32 lineId)
{
    VaultReactionGroup* group = &self->reactionGroups[reaction];
    if (group->lineIdCount < ARRAY_COUNT(group->lineIds)) {
        group->lineIds[group->lineIdCount++] = lineId;
    }
}

// Opens the vault: gives its reward, saves the game (not for the Police File) and queues the lines that
// present the reward.
void OpenVault(Vault* self)
{
    SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPENING);
    if (self->approachZone) {
        self->approachZone->desc->removeListener(self->approachZone, self);
        self->approachZone = NULL;
    }
    self->queueCount = 0;

    if (g_binocucomScreen.open != 0) {
        PopStackElement(&g_elementStack);
    }
    if ((self->reward & VAULT_REWARD_ALL) == 0) {
        return;
    }
    g_currentEpisode->vaultsOpened++;
    g_saveData->vaultRewards |= self->reward;
    self->world->vault = NULL;
    g_currentLevel->flags |= LEVEL_FLAG_VAULT;

    if ((g_saveData->flags & GAME_FLAG_VAULT_FIRST_SCENE_PLAYED) == 0) {
        g_saveData->flags |= GAME_FLAG_VAULT_FIRST_SCENE_PLAYED;
    } else if ((g_saveData->flags & GAME_FLAG_VAULT_SECOND_SCENE_PLAYED) == 0) {
        g_saveData->flags |= GAME_FLAG_VAULT_SECOND_SCENE_PLAYED;
    }

    if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
        UnlockGoalRewards(LEVEL_FLAG_VAULT);
    }

    s32 sequenceId;
    if (self->reward == VAULT_REWARD_POLICE_FILE) {
        sequenceId = VAULT_OPENED_SEQUENCE_POLICE_FILE;
    } else {
        sequenceId = VAULT_OPENED_SEQUENCE_PAGE;
        StartMemoryCardSave(&g_memoryCard);
    }

    BaseObject* sequence = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                               sequenceId, self);
    if (sequence) {
        sequence->desc->addToParent(sequence);
    }

    if (self->rewardIndex >= 0) {
        QueueVaultLine(self, self->rewardSequences[self->rewardIndex]);
    }
}
