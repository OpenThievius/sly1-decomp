// SPDX-License-Identifier: CC0-1.0
// A level's vault, its dials and the lines played at it (vault.cpp).
#ifndef VAULT_H
#define VAULT_H

#include "controllable.h"

struct StateGraph;   // state_graph.h
struct StateWalker;  // state_walker.h
struct StepSequence; // step_sequence.h

// The lines Bentley says at one VaultReaction, each time the next one.
#define VAULT_REACTION_LINE_CAPACITY 4
struct VaultReactionGroup {
    s32 lineIdCount;
    s32 lineIds[VAULT_REACTION_LINE_CAPACITY];
    s32 lineCount;          // the lines found by those ids
    StepSequence* lines[VAULT_REACTION_LINE_CAPACITY];
    s32 nextLine;           // a random one at start
};

// What Bentley tells Sly at a vault, by how many of the level's clue bottles he has found.
enum VaultReaction {
    VAULT_REACTION_NONE = -1,
    VAULT_REACTION_UNDER_HALF = 0,          // more clues are needed
    VAULT_REACTION_UNDER_80_PERCENT = 1,    // a few more are
    VAULT_REACTION_MOST = 2,                // the rest are
    VAULT_REACTION_ONE_LEFT = 3,            // one more is
    VAULT_REACTION_ALL_FOUND = 4,           // Circle to enter the code
    VAULT_REACTION_LAST_VAULT_LOCKED = 5,   // the clues are in code: IsLastVaultLocked
    VAULT_REACTION_COUNT
};

// One of a vault's three dials.
struct VaultDial {
    PlacedObject* wheel;    // the wheel with the digits
    StateGraph* stateGraph; // its clips from digit to digit, VAULT_DIAL_GRAPH_ID under the wheel
    StateWalker* walker;    // rests on VAULT_DIAL_KEY_DIGIT0 plus the digit
};

#define VAULT_DIAL_COUNT 3
#define VAULT_REWARD_COUNT 28       // the rows of g_vaultRewardTable (vault.cpp)
#define VAULT_LINE_QUEUE_CAPACITY 8

// A level's vault with its combination lock (vault.cpp). The clue bottles hold the combination;
// Paris's needs none, as Bentley tells the code.
struct Vault : Controllable {
    StateGraph* stateGraph;
    StateWalker* stateWalker; // the dial selected, or the opening (VAULT_KEY_DIAL0 to VAULT_KEY_OPEN)
    BaseObject* usePoint;   // where Sly stands to work it (ChooseNearbyPlayerTarget)
    VaultDial dials[VAULT_DIAL_COUNT];
    s32 combination;        // the three digits as a number, hundreds first
    s32 combinationLineId;
    StepSequence* combinationLine; // the line that tells the combination, in Paris
    s32 approachZoneId;
    BaseObject* approachZone; // the trigger volume around the vault
    s32 startsOnApproach;   // coming near turns Sly to the vault, as in Paris; elsewhere it plays a line
    VaultReactionGroup reactionGroups[VAULT_REACTION_COUNT];
    s32 reward;             // the VaultReward bit it gives, 0 for none
    s32 rewardIndex;        // its row in g_vaultRewardTable, -1 for none
    StepSequence* rewardSequences[VAULT_REWARD_COUNT]; // the lines that present each reward
    s32 queueCount;
    StepSequence* queue[VAULT_LINE_QUEUE_CAPACITY]; // the lines still to play
    u8 reserved[4];
};

typedef char check_VaultReactionGroup[sizeof(VaultReactionGroup) == 0x2C ? 1 : -1];
typedef char check_Vault[sizeof(Vault) == 0x800 ? 1 : -1];

#endif
