// SPDX-License-Identifier: CC0-1.0
// The vault (class 0x17): its three combination dials, worked from the pad, the reaction lines
// its trigger plays by the share of clue bottles found, and its opening, which gives the reward (a
// Thievius Raccoonus page, an episode's blueprints or the Police File), with the reward table and
// the link table below. Its name is ours, after the class.
#include "common.h"
#include "switched_collider.h"
#include "globals.h"
#include "world.h"
#include "step_sequence.h"
#include "object_link.h"
#include "screen_element.h"
#include "element_stack.h"
#include "pad_record.h"
#include "object_finder.h"
#include "memory_card.h"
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
#include "functions/switched_collider.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/effect_spawner.h"
#include "functions/screen_element_set.h"
#include "functions/world.h"
#include "power_up.h"
#include "player_state.h"

#define SEQUENCE_VAULT_FIRST 0x39A
#define SEQUENCE_VAULT_SECOND 0x39B

// The vault's state walker keys: at rest, each of the three dials selected and turned up or down,
// opening and open; a dial's own walker rests on VAULT_KEY_DIGIT0 plus its digit.
enum VaultWalkerKey {
    VAULT_KEY_REST = 0x384,
    VAULT_KEY_DIAL0 = 0x385,
    VAULT_KEY_DIAL0_UP = 0x386,
    VAULT_KEY_DIAL0_DOWN = 0x387,
    VAULT_KEY_DIAL1 = 0x388,
    VAULT_KEY_DIAL1_UP = 0x389,
    VAULT_KEY_DIAL1_DOWN = 0x38A,
    VAULT_KEY_DIAL2 = 0x38B,
    VAULT_KEY_DIAL2_UP = 0x38C,
    VAULT_KEY_DIAL2_DOWN = 0x38D,
    VAULT_KEY_OPENING = 0x38E,
    VAULT_KEY_OPEN = 0x38F,
    VAULT_KEY_DIGIT0 = 0x390,
};
#define VAULT_DIAL_COUNT 3
#define VAULT_DIAL_OBJECT_ID 0x37A
#define VAULT_REACTION_GROUP_COUNT 6
// VAULT_REWARD_ALL widened to a long, as StartVault tests the reward against it.
#define VAULT_REWARD_ALL_MASK ((long)(u32)VAULT_REWARD_ALL)

// What the pad asks of the vault's dials.
enum VaultDialMove {
    VAULT_MOVE_NONE = -1,
    VAULT_MOVE_NEXT_DIAL = 0,
    VAULT_MOVE_PREVIOUS_DIAL = 1,
    VAULT_MOVE_UP = 2,
    VAULT_MOVE_DOWN = 3,
};

// The vault rewards in the order of Vault::rewardSequences (g_vaultLinks gives each row's sequence
// link from 0x3A2 on). Rows 4 (Invisibility, a boss's) and 17 to 22 have no link; row 10 is
// VAULT_REWARD_CLUE_BOTTLE_MAGNET, which no vault gives (it is outside VAULT_REWARD_ALL), with
// a link of its own (0x3AD).
s32 g_vaultRewardTable[28] = {
    VAULT_REWARD_DIVE, VAULT_REWARD_ROLL, VAULT_REWARD_SLOW_MOTION, VAULT_REWARD_DIVE_COLLECTION,
    VAULT_REWARD_INVISIBILITY, VAULT_REWARD_COIN_MAGNET, VAULT_REWARD_MINE, VAULT_REWARD_FAST,
    VAULT_REWARD_WATER_SAFETY, VAULT_REWARD_DECOY, VAULT_REWARD_CLUE_BOTTLE_MAGNET, VAULT_REWARD_ELECTRIC_ROLL,
    VAULT_REWARD_COMPUTER_HACKING, VAULT_REWARD_INVISIBLE_MOVE, VAULT_REWARD_PERPETUAL_SLOW, VAULT_REWARD_DEFY_GRAVITY,
    VAULT_REWARD_STUN, 0, 0, 0, 0, 0, 0,
    VAULT_REWARD_BLUEPRINTS_4, VAULT_REWARD_BLUEPRINTS_1, VAULT_REWARD_BLUEPRINTS_2, VAULT_REWARD_BLUEPRINTS_3,
    VAULT_REWARD_POLICE_FILE,
};
// The links StartVault resolves for a Vault, and two zero words after them that nothing reads.
struct VaultLinkTable { ObjectLink e[26]; s32 end[2]; };
VaultLinkTable g_vaultLinks = { {
    { 0, 0x376, offsetof(Vault, stateGraph) }, { 0, 0x37C, offsetof(Vault, useObject) }, { 4, 0x377, offsetof(Vault, dials[0]) }, { 4, 0x378, offsetof(Vault, dials[1]) }, { 4, 0x379, offsetof(Vault, dials[2]) }, { 6, 0x3A2, offsetof(Vault, rewardSequences[0]) }, { 6, 0x3A4, offsetof(Vault, rewardSequences[1]) }, { 6, 0x3A5, offsetof(Vault, rewardSequences[2]) }, { 6, 0x3A6, offsetof(Vault, rewardSequences[3]) }, { 6, 0x3A7, offsetof(Vault, rewardSequences[5]) }, { 6, 0x3A8, offsetof(Vault, rewardSequences[6]) }, { 6, 0x3A9, offsetof(Vault, rewardSequences[7]) }, { 6, 0x3AB, offsetof(Vault, rewardSequences[8]) }, { 6, 0x3AC, offsetof(Vault, rewardSequences[9]) }, { 6, 0x3AD, offsetof(Vault, rewardSequences[10]) }, { 6, 0x3AE, offsetof(Vault, rewardSequences[11]) }, { 6, 0x3AF, offsetof(Vault, rewardSequences[12]) }, { 6, 0x3B0, offsetof(Vault, rewardSequences[13]) }, { 6, 0x3B1, offsetof(Vault, rewardSequences[14]) }, { 6, 0x3B2, offsetof(Vault, rewardSequences[15]) }, { 6, 0x3B3, offsetof(Vault, rewardSequences[16]) }, { 6, 0x3B4, offsetof(Vault, rewardSequences[23]) }, { 6, 0x3B5, offsetof(Vault, rewardSequences[24]) }, { 6, 0x3B6, offsetof(Vault, rewardSequences[25]) }, { 6, 0x3B7, offsetof(Vault, rewardSequences[26]) }, { 6, 0x3D8, offsetof(Vault, rewardSequences[27]) } }, { 0, 0 } };

// Initializes a vault: the switched collider, with its trigger and extra ids unset (-1).
void InitVault(Vault* self)
{
    InitSwitchedCollider(self);
    self->triggerId = -1;
    self->extraId = -1;
}

// Starts one of the vault's dials: finds its digit wheel (VAULT_DIAL_OBJECT_ID) under the vault,
// starts it, and starts its walker on the given key (VAULT_KEY_DIGIT0, the digit 0).
void StartVaultDial(VaultDial* self, s32 startKey)
{
    self->object = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, VAULT_DIAL_OBJECT_ID, (void*)self->owner);
    StartAndDetachObject(self->object);
    self->walker = CreateStateWalker((StateGraph*)self->object, (void*)self->owner, startKey, 0);
}

// Starts a vault: resolves its links, starts its three dials on the digit 0 and its walker at
// rest. An opened vault (LEVEL_FLAG_VAULT) goes straight to open and stays. Otherwise it becomes
// the world's vault, finds its reaction groups' lines (a random start in each) and its extra and
// trigger objects (listening to the trigger), and picks its reward: the police file in Paris
// (level 0x003); the episode's blueprints when two of its vaults are open already; else the
// first page Sly lacks, from Dive on. Last it finds the reward's row of g_vaultRewardTable.
void StartVault(Vault* self)
{
    u32 i;
    StartPlacedObject(self);
    ResolveObjectLinks(self, sizeof(g_vaultLinks.e) / sizeof(g_vaultLinks.e[0]), g_vaultLinks.e);
    for (i = 0; i < VAULT_DIAL_COUNT; i++)
        StartVaultDial(&self->dials[i], VAULT_KEY_DIGIT0);
    StateWalker* walker = CreateStateWalker((StateGraph*)self->stateGraph, self, VAULT_KEY_REST, 1);
    self->rewardIndex = -1;
    self->stateWalker = walker;

    if (g_currentLevel->bits & LEVEL_FLAG_VAULT) {
        SetStateWalkerTarget(walker, VAULT_KEY_OPEN);
        return;
    }
    self->world->vault = self;
    for (s32 g = 0; g < VAULT_REACTION_GROUP_COUNT; g++) {
        VaultReactionGroup* group = &self->reactionGroups[g];
        for (s32 k = 0; k < group->count; k++) {
            StepSequence* line = (StepSequence*)FindNearestObjectById(self->world, group->keys[k], self);
            if (line) {
                group->list[group->n++] = line;
            }
        }
        if (group->n > 0)
            group->pick = RandomIntInRange(0, group->n - 1);
    }
    self->extraObject = (StepSequence*)FindNearestObjectById(self->world, self->extraId, self);
    self->triggerObject = FindNearestObjectById(self->world, self->triggerId, self);
    BaseObject* trigger = self->triggerObject;
    if (trigger)
        trigger->desc->addListener(trigger, self);
    if (LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex) == 3) {
        self->reward = VAULT_REWARD_POLICE_FILE;
    } else {
        GetEpisodeBlueprintsReward((u32*)&self->reward);
        if (self->reward & VAULT_REWARD_ALL_MASK) {
            // The blueprints only from the episode's third vault.
            s32 openVaults = 0;
            LevelRecord* level = g_currentEpisode->levels;
            LevelRecord* end = level + sizeof(g_currentEpisode->levels) / sizeof(g_currentEpisode->levels[0]);
            do {
                if (level->flags & LEVEL_FLAG_VAULT)
                    openVaults++;
                level++;
            } while (level < end);
            if (openVaults != 2)
                self->reward = 0;
        }
        if ((self->reward & VAULT_REWARD_ALL_MASK) == 0) {
            // The first page Sly lacks, Dive upward.
            self->reward = VAULT_REWARD_DIVE;
            if (g_saveData->vaultRewards & VAULT_REWARD_DIVE) {
                do {
                    self->reward = self->reward << 1;
                } while ((self->reward & VAULT_REWARD_ALL_MASK) && (g_saveData->vaultRewards & self->reward));
            }
            self->reward &= VAULT_REWARD_ALL;
        }
    }
    if ((self->reward & VAULT_REWARD_ALL_MASK) == 0)
        return;
    // The reward's row in g_vaultRewardTable (its label and sequence), -1 when none.
    self->rewardIndex = 0;
    if (g_vaultRewardTable[0] != (s32)self->reward) {
        do {
            self->rewardIndex++;
            if (self->rewardIndex >= (s32)(sizeof(g_vaultRewardTable) / sizeof(g_vaultRewardTable[0]))) {
                self->rewardIndex = -1;
                return;
            }
        } while (g_vaultRewardTable[self->rewardIndex] != (s32)self->reward);
    }
    if (self->rewardIndex >= (s32)(sizeof(g_vaultRewardTable) / sizeof(g_vaultRewardTable[0])))
        self->rewardIndex = -1;
}

// Appends a line (a step sequence) to the vault's queue when there is one; ControlVaultDials
// plays the queue one line at a time.
static inline void QueueVaultLine(Vault* self, void* line)
{
    if (line != NULL) {
        s32 count = self->queueCount;
        self->queue[count] = (StepSequence*)line;
        self->queueCount = count + 1;
    }
}

// Turning to the vault (active set) or away from it. On: the walker goes to the first dial
// (unless already open), and the first two vaults ever queue their instructions (remembered in
// GameProgress::optionFlags) before the extra object's line. Off: the walker rests, the queue is
// cleared, and once every vault is opened the screen fades out to "The Thievius Raccoonus" movie
// and the credits (FadeOutToGoalMovie).
void HandleVaultActivation(Vault* self, void* active)
{
    s32 key;
    s32 flags;

    GetStateWalkerTargetKey(self->stateWalker, &key);
    if (key == -1) {
        GetStateWalkerCurrentKey(self->stateWalker, &key);
    }
    if (active != NULL) {
        if (key != VAULT_KEY_OPEN) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0);
        }
        ResetPadStepRepeat(&g_padRecord);
        flags = g_saveData->optionFlags;
        if ((flags & GAME_OPTION_VAULT_FIRST_SCENE_PLAYED) == 0) {
            QueueVaultLine(self, FindNearestObjectById(g_currentWorld, SEQUENCE_VAULT_FIRST, self));
        } else if ((flags & GAME_OPTION_VAULT_SECOND_SCENE_PLAYED) == 0) {
            QueueVaultLine(self, FindNearestObjectById(g_currentWorld, SEQUENCE_VAULT_SECOND, self));
        }
        QueueVaultLine(self, self->extraObject);
        if (g_player != NULL) {
            self->data = g_player->data;
            self->charmLossObject = g_player->charmLossObject;
        }
    } else {
        if (key != VAULT_KEY_OPEN) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_REST);
        }
        self->queueCount = 0;
        if ((ComputeCompletedGoals() & LEVEL_FLAG_VAULT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_VAULT);
        }
    }
}

// Each frame Sly works the vault: the combination lock. Left and right (or Square and Circle)
// pick a dial, up and down (or Triangle and Cross) turn it; when the three dials rest on the
// combination's digits, hundreds first, the vault opens (OpenVault). Once opening is done and its
// lines have played it settles open and selects the move just earned in the power-up menu, and
// once open Sly is the active collider again. The queued lines play one at a time.
void ControlVaultDials(Vault* self, PadRecord* pad, f32 dt)
{
    s32 current;
    s32 target;

    GetStateWalkerCurrentKey(self->stateWalker, &current);
    GetStateWalkerTargetKey(self->stateWalker, &target);
    s32 key = target == -1 ? current : target;
    if (current == VAULT_KEY_OPEN) {
        ActivateSwitchedCollider(g_player);
        return;
    }
    if (current == VAULT_KEY_OPENING && target == current) {
        if (self->queueCount == 0 && g_binocucomScreen.sequence == NULL) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPEN);
            switch (self->reward) {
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
    } else if (target != VAULT_KEY_OPEN) {
        if (target == VAULT_KEY_OPENING)
            return;
        s32 move = VAULT_MOVE_NONE;
        s32 stepX = GetPadHorizontalStep(pad);
        s32 stepY = GetPadVerticalStep(pad);
        if (stepX < 0)
            move = VAULT_MOVE_PREVIOUS_DIAL;
        else if (stepX > 0)
            move = VAULT_MOVE_NEXT_DIAL;
        else if (stepY < 0)
            move = VAULT_MOVE_UP;
        else if (stepY > 0)
            move = VAULT_MOVE_DOWN;
        else if (pad->pressed & PAD_BUTTON_CIRCLE)
            move = VAULT_MOVE_NEXT_DIAL;
        else if (pad->pressed & PAD_BUTTON_SQUARE)
            move = VAULT_MOVE_PREVIOUS_DIAL;
        else if (pad->pressed & PAD_BUTTON_TRIANGLE)
            move = VAULT_MOVE_UP;
        else if (pad->pressed & PAD_BUTTON_CROSS)
            move = VAULT_MOVE_DOWN;
        ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE);
        // Each dial's three keys: selected, turning up, turning down.
        switch (move) {
        case VAULT_MOVE_NEXT_DIAL:
            if (key < VAULT_KEY_DIAL0)
                break;
            if (key < VAULT_KEY_DIAL1)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1);
            else if (key < VAULT_KEY_DIAL2)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2);
            break;
        case VAULT_MOVE_PREVIOUS_DIAL:
            if (key < VAULT_KEY_DIAL1)
                break;
            if (key < VAULT_KEY_DIAL2)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0);
            else if (key < VAULT_KEY_OPENING)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1);
            break;
        case VAULT_MOVE_UP:
            switch (key) {
            case VAULT_KEY_DIAL0:
            case VAULT_KEY_DIAL0_UP:
            case VAULT_KEY_DIAL0_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0_UP);
                break;
            case VAULT_KEY_DIAL1:
            case VAULT_KEY_DIAL1_UP:
            case VAULT_KEY_DIAL1_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1_UP);
                break;
            case VAULT_KEY_DIAL2:
            case VAULT_KEY_DIAL2_UP:
            case VAULT_KEY_DIAL2_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2_UP);
                break;
            }
            break;
        case VAULT_MOVE_DOWN:
            switch (key) {
            case VAULT_KEY_DIAL0:
            case VAULT_KEY_DIAL0_UP:
            case VAULT_KEY_DIAL0_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0_DOWN);
                break;
            case VAULT_KEY_DIAL1:
            case VAULT_KEY_DIAL1_UP:
            case VAULT_KEY_DIAL1_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1_DOWN);
                break;
            case VAULT_KEY_DIAL2:
            case VAULT_KEY_DIAL2_UP:
            case VAULT_KEY_DIAL2_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2_DOWN);
                break;
            }
            break;
        }
        // Each dial at rest on its digit of the combination, the first dial the hundreds.
        s32 i = 0;
        s32 code = self->combination;
        for (; i < VAULT_DIAL_COUNT; i++, code *= 10) {
            VaultDial* dial = &self->dials[i];
            s32 dialTarget;
            s32 dialKey;
            GetStateWalkerTargetKey(dial->walker, &dialTarget);
            if (dialTarget != -1)
                break;
            GetStateWalkerCurrentKey(dial->walker, &dialKey);
            if (dialKey - VAULT_KEY_DIGIT0 != code / 100 % 10)
                break;
        }
        if (i >= VAULT_DIAL_COUNT && (g_currentLevel->flags & LEVEL_FLAG_VAULT) == 0) {
            OpenVault(self);
            return;
        }
    }
    if (self->queueCount > 0 && g_binocucomScreen.sequence == NULL) {
        TriggerStepSequence(self->queue[0]);
        self->queueCount--;
        CopyMemory(&self->queue[0], &self->queue[1], self->queueCount * sizeof(self->queue[0]));
    }
}

// Any episode's blueprints (VAULT_REWARD_BLUEPRINTS_1..4).
#define VAULT_REWARD_BLUEPRINTS_ANY 0xF0000000

// Notification handler of the vault: after the base handler, the trigger object's step either puts
// Sly at the vault (when seatsPlayer is set) or plays the next line of a reaction group chosen by
// the share of the level's clue bottles found: under half, under 80 percent, more, all but one
// (only before any blueprints), all, or all with the last vault still locked (IsLastVaultLocked).
void HandleVaultNotification(Vault* self, s32 kind, s32* message)
{
    HandleSwitchedColliderNotification(self, kind, message);
    if (kind == OBJECT_NOTIFY_ZONE_ACTIVATED && message[1] == (s32)self->triggerObject) {
        if (self->seatsPlayer != 0 && g_player != NULL) {
            g_player->vault = self;
            g_player->contextMode = PLAYER_CONTEXT_MODE_VAULT;
            SetPlayerState(g_player, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
        } else {
            s32 reaction;
            s32 found;
            s32 total;
            g_clueBottleCaption.vt->show(&g_clueBottleCaption);
            found = g_currentLevel->clueBottlesFound;
            total = g_currentWorld->clueBottleCount;
            reaction = VAULT_REACTION_NONE;
            if (found == total) {
                reaction = IsLastVaultLocked(self->reward) ? VAULT_REACTION_LAST_VAULT_LOCKED : VAULT_REACTION_ALL_FOUND;
            } else if ((g_saveData->vaultRewards & VAULT_REWARD_BLUEPRINTS_ANY) == 0) {
                // The progress lines play only until Sly has any episode's blueprints.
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
            // Replay the group's next line: clear its played mark first.
            if (reaction != VAULT_REACTION_NONE) {
                VaultReactionGroup* group = &self->reactionGroups[reaction];
                *group->list[group->pick]->playedSlot = 0;
                TriggerStepSequence(group->list[group->pick]);
                group->pick = (group->pick + 1) % group->n;
            }
        }
    }
}

// Adds a key to one of the vault's six reaction groups (at most 4 each).
void AddVaultReactionKey(Vault* self, u32 reaction, s32 key)
{
    VaultReactionGroup* group = &self->reactionGroups[reaction];
    u32 count = group->count;
    if (count < 4) {
        group->keys[count] = key;
        group->count = count + 1;
    }
}

// What OpenVault starts once a vault with a reward opens: the object (in its group, unattached
// ones included) with one of these ids, the Police File's own sequence or every other vault's.
#define VAULT_OPENED_SEQUENCE_POLICE_FILE 0x37E
#define VAULT_OPENED_SEQUENCE_PAGE 0x37F

// Opens the vault (when the combination is right): the walker goes to its opening key and the
// trigger is released. With a reward it counts the vault in the episode, adds the reward to
// GameProgress::vaultRewards, records the level's vault opened (LEVEL_FLAG_VAULT), marks the first
// or second vault opened, unlocks the every-vault goal reward when due, starts the opened sequence
// (the Police File's, or else the page's along with a save) and queues the reward's own sequence.
void OpenVault(Vault* self)
{
    // The vault is open; the trigger is no longer heard and the queue is dropped.
    SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPENING);
    if (self->triggerObject == NULL) {
        self->queueCount = 0;
    } else {
        BaseObject* trigger = self->triggerObject;
        trigger->desc->removeListener(trigger, self);
        self->triggerObject = NULL;
        self->queueCount = 0;
    }

    if (g_binocucomScreen.open != 0) {
        PopStackElement(&g_elementStack);
    }
    // Record the reward, count the vault, and queue the lines for it.
    if ((self->reward & VAULT_REWARD_ALL_MASK) != 0) {
        GameProgress* progress = g_saveData;
        g_currentEpisode->vaultsOpened++;
        progress->vaultRewards |= self->reward;
        self->world->vault = NULL;
        g_currentLevel->flags |= LEVEL_FLAG_VAULT;

        s32 options = progress->optionFlags;
        if ((options & GAME_OPTION_VAULT_FIRST_SCENE_PLAYED) == 0) {
            progress->optionFlags = options | GAME_OPTION_VAULT_FIRST_SCENE_PLAYED;
        } else if ((options & GAME_OPTION_VAULT_SECOND_SCENE_PLAYED) == 0) {
            progress->optionFlags = options | GAME_OPTION_VAULT_SECOND_SCENE_PLAYED;
        }

        if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
            UnlockGoalRewards(LEVEL_FLAG_VAULT);
        }

        s32 sequenceId = VAULT_OPENED_SEQUENCE_POLICE_FILE;
        if (self->reward != VAULT_REWARD_POLICE_FILE) {
            sequenceId = VAULT_OPENED_SEQUENCE_PAGE;
            StartMemoryCardSave(&g_memoryCard);
        }

        BaseObject* sequence = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, sequenceId, self);
        if (sequence != NULL) {
            sequence->desc->addToParent(sequence);
        }

        if (self->rewardIndex >= 0) {
            QueueVaultLine(self, self->rewardSequences[self->rewardIndex]);
        }
    }
}
