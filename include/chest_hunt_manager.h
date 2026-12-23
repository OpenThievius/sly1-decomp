// SPDX-License-Identifier: CC0-1.0
// ChestHuntManager (g_chestHuntManagerClass), the manager of Treasure in the Depths
// (chest_hunt.cpp): it drops the treasure chests (TreasureChest), sends the crabs (Crab) out of
// their tubes, counts the chests opened against chestTotal and fails the job when a crab delivers
// one.
#ifndef CHEST_HUNT_MANAGER_H
#define CHEST_HUNT_MANAGER_H

#include "placed_object.h"
#include "progress_blend.h"
#include "value_range.h"

struct ChestHuntKeyHolder; // chest_hunt_key_holder.h
struct StepSequence;       // step_sequence.h
struct Submarine;          // controllable.h

// The visits to the level a manager is for: the level places one for each it has a hunt for.
enum ChestHuntVariant {
    CHEST_HUNT_VARIANT_NONE = -1,
    CHEST_HUNT_VARIANT_FIRST_VISIT = 0, // the treasure key is still to win
    CHEST_HUNT_VARIANT_KEY_TAKEN = 1,
    CHEST_HUNT_VARIANT_VAULT_OPEN = 2,
};

// ChestHuntManager::state.
enum ChestHuntState {
    CHEST_HUNT_STATE_WAIT_SUBMARINE = 0, // the submarine comes in
    CHEST_HUNT_STATE_INTRO = 1,         // Bentley's briefing plays
    CHEST_HUNT_STATE_PLAYING = 2,
    CHEST_HUNT_STATE_FAILED = 3,        // a crab got a chest into a tube: the failure scene plays
    CHEST_HUNT_STATE_TRY_AGAIN = 4,     // the pause menu's try-again page is open
    CHEST_HUNT_STATE_SUCCEEDED = 5,     // every chest is open: the success scene plays, the key comes
    CHEST_HUNT_STATE_DONE = 6,          // the submarine leaves the level
};

// The hunt's tuning over its progress, the share of its chests opened (UpdateChestHuntTuning).
struct ChestHuntTuning {
    ProgressBlend chestLimit;       // the most treasure chests out at once
    ProgressBlend crabLimit;        // the most crabs out at once
    ProgressRangeBlend chestDelay;  // the wait before the next chest
    ProgressRangeBlend crabDelay;   // the wait before the next crab
    ProgressBlend crabSpeed;        // the crabs' top speed
    ProgressBlend crabTurn;         // the crabs' top turn rate
};

// The floats of a ChestHuntTuning, which StartChestHuntManager blends one by one.
#define CHEST_HUNT_TUNING_FLOAT_COUNT 48
#define CHEST_HUNT_TUBE_CAPACITY 19

struct ChestHuntManager : PlacedObject {
    s32 chestTemplateId;    // the chest and the crab the others are copied from
    s32 crabTemplateId;
    s32 submarineId;
    s32 keyHolderId;        // -1 for none
    s32 tubeCount;
    s32 tubeIds[CHEST_HUNT_TUBE_CAPACITY];
    // The arena, an ellipse about arenaCenter: circles stretched along y by arenaStretchY.
    Vec4 arenaCenter;
    f32 innerRadius;        // the obstacle in the middle: no chest drops there and the crabs go around it
    f32 chestDropRadius;    // chests drop in up to this far out
    f32 roamRadius;         // crabs without a chest wander up to this far out
    f32 arenaStretchY;
    f32 chestDropHeight;
    Submarine* submarine;
    ChestHuntKeyHolder* keyHolder; // none when the key is already taken
    ObjectList claimedChests; // the chests a crab is after or carrying (TreasureChest::chestLink)
    ObjectList waitingChests; // the chests out that no crab is after
    ObjectList spareChests; // the chests not out
    s32 chestsOut;
    ObjectList activeCrabs; // the crabs out (Crab::crabLink)
    ObjectList spareCrabs;
    s32 crabsOut;
    ObjectList freeTubes;   // the tubes no crab is using (SpawnPoint::link)
    ObjectList usedTubes;   // the tubes a crab is leaving or carrying its chest to
    s32 chestTotal;         // the chests to open, 40
    s32 chestsDropped;
    s32 chestsDelivered;    // the chests the crabs got into a tube: one fails the hunt
    s32 chestsOpened;
    u8 reserved[8];
    Vec4 assistCurve;       // the weight of the tuning at full assist, a quadratic of the level's assist level (x, y, z)
    ChestHuntTuning tunings[2]; // the tuning at no assist and at full assist
    ChestHuntTuning tuning; // the two blended for the level's assist level
    s32 editedTuning;       // which of tunings the level's tuning properties set (GetChestHuntTuning)
    s32 chestLimit;         // the values of tuning at the hunt's progress
    s32 crabLimit;
    ValueRange chestDelay;
    f32 nextChestTime;      // when the next chest drops; TIME_NEVER while as many as chestLimit are out
    ValueRange crabDelay;
    f32 nextCrabTime;       // when the next crab comes out; TIME_NEVER while as many as crabLimit are out
    f32 crabSpeed;
    f32 crabTurn;
    s32 variant;            // the ChestHuntVariant it runs: the level places one manager per variant
    s32 state;              // a ChestHuntState, -1 at set-up
    f32 stateStartTime;     // when the state was entered
    StepSequence* sequence; // the scene the state plays, if any
};

typedef char check_ChestHuntManager[sizeof(ChestHuntManager) == 0x660 ? 1 : -1];

#endif
