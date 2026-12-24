// SPDX-License-Identifier: CC0-1.0
// Treasure in the Depths, the submarine job of Tide of Terror: the chest hunt with its chests, crabs,
// spawn points and key holder. The submarine itself is in submarine.cpp.
//
// The chest hunt manager drops 40 treasure chests into the arena; Sly steers the submarine with the
// left stick and fires its gun with the right one. Shots break a chest open, which counts it.
// Crabs come out of tubes, chase the nearest free chest, grab it and carry it back to the nearest
// free tube; a crab shot on the way drops its chest. Opening every chest wins (the treasure key's
// holder opens); a single chest carried into a tube loses, and the try-again page opens.
#include "common.h"
#include "object_motion.h"
#include "class_id.h"
#include "game_clock.h"
#include "pause_menu_page.h"
#include "tuning_blend.h"
#include "vu0.h"
#include "list_iter.h"
#include "effect_spawner.h"
#include "triggered_effect.h"
#include "crab.h"
#include "treasure_chest.h"
#include "spawn_point.h"
#include "chest_hunt_key_holder.h"
#include "chest_hunt_manager.h"
#include "submarine.h"
#include "point_object.h"
#include "step_sequence.h"
#include "binocucom.h"
#include "screen_element.h"
#include "shapes.h"
#include "object_link.h"
#include "target_binding.h"
#include "game_progress.h"
#include "object_message.h"
#include "object_event.h"
#include "animation.h"
#include "heading_direction.h"
#include "pose_source.h"
#include "ramp_profile.h"
#include "object_finder.h"
#include "list_walk.h"
#include "playing_sound.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/effect_spawner.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/point_object.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/pause_menu.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/chest_hunt.h"
#include "functions/submarine.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/screen_element.h"
#include "math_constants.h"
#include "pickup.h"
#include "scalar_math.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "libm.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "normalize.h"

// The random spots DropTreasureChest tries before it gives up until the next frame.
#define CHEST_DROP_TRIES 8

// How far off its goal a crab may face and still drive at it.
#define CRAB_FACING_TOLERANCE DEGREES_TO_RADIANS(3.0f)

// How near on the ground a crab must come to the end of a tube, or to its roam point, to have reached it.
#define CRAB_TUBE_REACHED 10.0f
#define CRAB_ROAM_POINT_REACHED 50.0f

// How long the hunt goes on after the key is collected, and after the last chest where there is no key.
#define KEY_TAKEN_WAIT 3.0f
#define SUCCESS_WAIT 5.0f

// How far the sounds of hits on crabs and chests are heard, and up to where at full volume.
#define HIT_SOUND_FAR_RANGE 12000.0f
#define HIT_SOUND_NEAR_RANGE 8000.0f

// The speed the released key was to fly to the submarine at (UpdateChestHuntKeyHolder).
#define KEY_FLIGHT_SPEED 3000.0f

// A crab's states (Crab::state).
enum CrabState {
    CRAB_STATE_NONE = -1,       // before the first state
    CRAB_IN_TUBE = 0,           // in reserve
    CRAB_LEAVING = 1,           // heading for its tube's exit point
    CRAB_WANDERING = 2,         // no chest is free: roams the arena
    CRAB_CHASING = 3,           // heads for its chest
    CRAB_GRABBING = 4,          // touched a chest: plays the grab animation holding it
    CRAB_RETURNING = 5,         // backs up to a tube's exit point with it
    CRAB_DOCKING = 6,           // then backs into the tube
    CRAB_HUNT_LOST = 7,         // the hunt is lost: runs huntLostGraph
    CRAB_HUNT_WON = 8,          // the hunt is won: runs huntWonGraph
    CRAB_HIT = 9,               // shot
    CRAB_GONE = 10,             // back in reserve after a hit
};

// A treasure chest's states (TreasureChest::state): the hits it has taken, one forgotten every
// recoverDelay, then TREASURE_CHEST_BROKEN once they reach its hit limit.
enum TreasureChestState {
    TREASURE_CHEST_STATE_NONE = -1, // before the first state
    TREASURE_CHEST_UNTOUCHED = 0,
    TREASURE_CHEST_HIT_1 = 1,
    TREASURE_CHEST_HIT_2 = 2,
    TREASURE_CHEST_HIT_3 = 3,
    TREASURE_CHEST_HIT_4 = 4,
    TREASURE_CHEST_HIT_5 = 5,
    TREASURE_CHEST_HIT_6 = 6,
    TREASURE_CHEST_HIT_7 = 7,
    TREASURE_CHEST_HIT_8 = 8,
    TREASURE_CHEST_BROKEN = 9,
};

// The key holder's states (ChestHuntKeyHolder::state).
enum ChestHuntKeyHolderState {
    KEY_HOLDER_STATE_NONE = -1,    // before the first state
    KEY_HOLDER_WAITING = 0,
    KEY_HOLDER_OPENING = 1,
    KEY_HOLDER_FLYING = 2,         // the key is collected, which ends this state in the same update
    KEY_HOLDER_DONE = 3,           // the key is collected
};

ObjectLink g_crabLinks[] = {
    { OBJECT_LINK_OPTIONAL, CRAB_ROAM_CLIP, offsetof(Crab, roamAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_CARRY_CLIP, offsetof(Crab, carryAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_GRAB_CLIP, offsetof(Crab, grabAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_HIT_CLIP, offsetof(Crab, hitAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_HUNT_LOST_GRAPH_ID, offsetof(Crab, huntLostGraph) },
    { OBJECT_LINK_OPTIONAL, CRAB_HUNT_WON_GRAPH_ID, offsetof(Crab, huntWonGraph) },
};

ObjectLink g_treasureChestLoadLinks[] = {
    { OBJECT_LINK_OPTIONAL, TREASURE_CHEST_GRAPH_ID, offsetof(TreasureChest, stateGraph) },
};

ObjectLink g_treasureChestStartLinks[] = {
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, TREASURE_CHEST_BUBBLE_SPAWNER_ID, offsetof(TreasureChest, bubbleSpawner) },
};

RampProfile g_treasureChestTurnRamp = { { 2.0f, 0.0f, 0.7f }, 0.0f };

// The keys of the chest's state walker, by TreasureChestState.
s32 g_treasureChestStateKeys[] = {
    TREASURE_CHEST_KEY_UNTOUCHED, TREASURE_CHEST_KEY_HIT_1, TREASURE_CHEST_KEY_HIT_2, TREASURE_CHEST_KEY_HIT_3,
    TREASURE_CHEST_KEY_HIT_4, TREASURE_CHEST_KEY_HIT_5, TREASURE_CHEST_KEY_HIT_6, TREASURE_CHEST_KEY_HIT_7,
    TREASURE_CHEST_KEY_HIT_8, TREASURE_CHEST_KEY_BROKEN
};

ObjectLink g_spawnPointLinks[] = {
    { OBJECT_LINK_OPTIONAL, SPAWN_POINT_GRAPH_ID, offsetof(SpawnPoint, stateGraph) },
};

// The keys of the spawn point's state walker, by SpawnPointState.
s32 g_spawnPointStateKeys[] = { SPAWN_POINT_KEY_IDLE, SPAWN_POINT_KEY_ACTIVE };

ObjectLink g_chestHuntKeyHolderLinks[] = {
    { OBJECT_LINK_OPTIONAL, KEY_HOLDER_OPEN_CLIP, offsetof(ChestHuntKeyHolder, openAnimation) },
};

void InitChestHuntManager(ChestHuntManager* self)
{
    InitPlacedObject(self);
    SetListLinkOffset(&self->claimedChests, offsetof(TreasureChest, chestLink));
    SetListLinkOffset(&self->waitingChests, offsetof(TreasureChest, chestLink));
    SetListLinkOffset(&self->spareChests, offsetof(TreasureChest, chestLink));
    SetListLinkOffset(&self->activeCrabs, offsetof(Crab, crabLink));
    SetListLinkOffset(&self->spareCrabs, offsetof(Crab, crabLink));
    SetListLinkOffset(&self->freeTubes, offsetof(SpawnPoint, link));
    SetListLinkOffset(&self->usedTubes, offsetof(SpawnPoint, link));
    self->chestTemplateId = OBJECT_ID_NONE;
    self->crabTemplateId = OBJECT_ID_NONE;
    self->submarineId = OBJECT_ID_NONE;
    self->keyHolderId = OBJECT_ID_NONE;
    self->variant = CHEST_HUNT_VARIANT_NONE;
    self->state = CHEST_HUNT_STATE_NONE;
    self->chestTotal = 40;
    ChestHuntTuning tuning = {
        { 2.0f, 5.0f, { 0.0f, 1.0f, 0.0f } },
        { 0.0f, 8.0f, { 0.0f, 1.0f, 0.0f } },
        { { 1.0f, 2.5f }, { 0.1f, 0.3f }, { 0.0f, 1.0f, 0.0f } },
        { { 1.5f, 3.0f }, { 0.15f, 0.4f }, { 0.0f, 1.0f, 0.0f } },
        { 400.0f, 1500.0f, { 0.0f, 1.0f, 0.0f } },
        { 3.0f, 6.0f, { 0.0f, 1.0f, 0.0f } },
    };
    CopyMemory(&self->tunings[0], &tuning, sizeof(tuning));
    CopyMemory(&self->tunings[1], &tuning, sizeof(tuning));
    self->assistCurve = g_constantOneCurve;
    self->innerRadius = 0.0f;
    self->roamRadius = 2300.0f;
    self->chestDropRadius = 1500.0f;
    self->arenaStretchY = 1.46f;
    self->chestDropHeight = 3000.0f;
}

void SetChestHuntChestTemplateId(ChestHuntManager* self, s32 id)
{
    self->chestTemplateId = id;
}

void SetChestHuntCrabTemplateId(ChestHuntManager* self, s32 id)
{
    self->crabTemplateId = id;
}

void SetChestHuntSubmarineId(ChestHuntManager* self, s32 id)
{
    self->submarineId = id;
}

void SetChestHuntKeyHolderId(ChestHuntManager* self, s32 id)
{
    self->keyHolderId = id;
}

// Bug: the capacity is not checked, so with more than CHEST_HUNT_TUBE_CAPACITY tubes this writes past tubeIds.
void AddChestHuntTubeId(ChestHuntManager* self, s32 id)
{
    self->tubeIds[self->tubeCount++] = id;
}

// Returns the variant of the hunt the level is in, by what the player has already won here.
s32 GetCurrentChestHuntVariant(void)
{
    s32 flags = g_currentLevel->flags;
    if (!(flags & LEVEL_FLAG_VAULT)) {
        if (!(flags & LEVEL_FLAG_KEY)) {
            return CHEST_HUNT_VARIANT_FIRST_VISIT;
        }
        return CHEST_HUNT_VARIANT_KEY_TAKEN;
    }
    return CHEST_HUNT_VARIANT_VAULT_OPEN;
}

// The manager of the level's current variant finds the submarine, the key holder and the tubes, and
// makes enough chests and crabs for either tuning.
void ResolveChestHuntManagerLinks(ChestHuntManager* self)
{
    PostLoadPlacedObject(self);
    if (self->variant != GetCurrentChestHuntVariant()) {
        return;
    }
    self->submarine = (Submarine*)FindNearestObjectById(g_currentWorld, self->submarineId, self);
    self->submarine->chestHunt = self;
    TreasureChest* chestTemplate = (TreasureChest*)FindNearestObjectById(g_currentWorld, self->chestTemplateId, self);
    chestTemplate->chestHunt = self;
    Crab* crabTemplate = (Crab*)FindNearestObjectById(g_currentWorld, self->crabTemplateId, self);
    crabTemplate->chestHunt = self;
    if (self->keyHolderId != OBJECT_ID_NONE) {
        self->keyHolder = (ChestHuntKeyHolder*)FindNearestObjectById(g_currentWorld, self->keyHolderId, self);
        self->keyHolder->chestHunt = self;
    }
    for (s32 i = 0; (f32)i < Greater(self->tunings[0].chestLimit.to, self->tunings[1].chestLimit.to); i++) {
        BaseObject* chest;
        if (i == 0) {
            chest = chestTemplate;
        } else {
            chest = CreateObjectCopy(chestTemplate, g_currentWorld, chestTemplate->parent);
        }
        AppendToList(&self->spareChests, chest);
    }
    for (s32 i = 0; (f32)i < Greater(self->tunings[0].crabLimit.to, self->tunings[1].crabLimit.to); i++) {
        BaseObject* crab;
        if (i == 0) {
            crab = crabTemplate;
        } else {
            crab = CreateObjectCopy(crabTemplate, g_currentWorld, crabTemplate->parent);
        }
        AppendToList(&self->spareCrabs, crab);
    }
    for (s32 i = 0; i < self->tubeCount; i++) {
        BaseObject* found[2];
        s32 foundCount = GatherObjectsWithId(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                             self->tubeIds[i], self, ARRAY_COUNT(found), found);
        SpawnPoint* tube = NULL;
        for (s32 j = 0; j < foundCount; j++) {
            if (IsObjectOfKind(found[j], CLASS_SPAWN_POINT)) {
                tube = (SpawnPoint*)found[j];
                break;
            }
        }
        tube->chestHunt = self;
        AppendToList(&self->freeTubes, tube);
    }
}

// Starts the manager of the level's current variant (another leaves the level): blends its two
// tunings by the level's assist level and waits for the submarine.
void StartChestHuntManager(ChestHuntManager* self)
{
    StartPlacedObject(self);
    if (self->variant != GetCurrentChestHuntVariant()) {
        self->desc->removeFromParent(self);
        return;
    }
    f32 assistWeight = g_unitRange.Limit(self->assistCurve.Eval(g_currentLevel->assistLevel));
    BlendTunings(&self->tuning, self->tunings, assistWeight);
    UpdateChestHuntTuning(self, 0.0f);
    SetChestHuntState(self, CHEST_HUNT_STATE_WAIT_SUBMARINE);
}

void UpdateChestHuntManager(ChestHuntManager* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    s32 state;
    while ((state = ChooseChestHuntState(self)) != self->state) {
        SetChestHuntState(self, state);
    }
    switch (state) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
    case CHEST_HUNT_STATE_INTRO:
    case CHEST_HUNT_STATE_FAILED:
    case CHEST_HUNT_STATE_TRY_AGAIN:
    case CHEST_HUNT_STATE_DONE:
        break;
    case CHEST_HUNT_STATE_PLAYING:
        if (self->chestsDropped < self->chestTotal && self->nextChestTime < g_gameClock.time) {
            DropTreasureChest(self);
        }
        if (self->nextCrabTime < g_gameClock.time) {
            ReleaseCrabFromTube(self);
        }
        break;
    case CHEST_HUNT_STATE_SUCCEEDED: {
        // The key comes out once the success scene is over.
        ChestHuntKeyHolder* keyHolder = self->keyHolder;
        if (keyHolder && keyHolder->state == KEY_HOLDER_WAITING) {
            if (!self->sequence || self->sequence->state != SEQUENCE_STATE_RUNNING) {
                SetChestHuntKeyHolderState(keyHolder, KEY_HOLDER_OPENING);
            }
        }
        break;
    }
    }
}

// Shows the count of chests opened while playing, unless a menu or a fade covers the screen.
void ShowChestHuntCount(ChestHuntManager* self)
{
    s32 visible = 0;
    if (self->state == CHEST_HUNT_STATE_PLAYING) {
        visible = AreMenusAndFadeClear();
    }
    if (visible) {
        g_chestCountCaption.vt->show(&g_chestCountCaption);
    } else {
        g_chestCountCaption.vt->hide(&g_chestCountCaption);
    }
}

s32 ChooseChestHuntState(ChestHuntManager* self)
{
    s32 next = self->state;
    switch (next) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
        if (self->submarine->state == SUBMARINE_STATE_IDLE || self->submarine->state == SUBMARINE_STATE_MOVING) {
            next = CHEST_HUNT_STATE_INTRO;
        }
        break;
    case CHEST_HUNT_STATE_INTRO:
        if (!self->sequence || self->sequence->state != SEQUENCE_STATE_RUNNING) {
            next = CHEST_HUNT_STATE_PLAYING;
        }
        break;
    case CHEST_HUNT_STATE_PLAYING:
        if (self->chestsDelivered) {
            next = CHEST_HUNT_STATE_FAILED;
        } else if (self->chestsOpened == self->chestTotal) {
            next = CHEST_HUNT_STATE_SUCCEEDED;
        }
        break;
    case CHEST_HUNT_STATE_FAILED:
        if (self->sequence->state != SEQUENCE_STATE_RUNNING) {
            next = CHEST_HUNT_STATE_TRY_AGAIN;
        }
        break;
    case CHEST_HUNT_STATE_SUCCEEDED:
        // The key is collected first, if there is one to win.
        if (self->keyHolder) {
            if (self->keyHolder->state == KEY_HOLDER_DONE
                && self->keyHolder->stateStartTime + KEY_TAKEN_WAIT < g_gameClock.time) {
                next = CHEST_HUNT_STATE_DONE;
            }
        } else if (self->stateStartTime + SUCCESS_WAIT < g_gameClock.time
                   && (!self->sequence || self->sequence->state != SEQUENCE_STATE_RUNNING)) {
            next = CHEST_HUNT_STATE_DONE;
        }
        break;
    case CHEST_HUNT_STATE_TRY_AGAIN:
    case CHEST_HUNT_STATE_DONE:
        break;
    }
    return next;
}

// Finds a scene of the hunt, null if the level does not have it.
static inline StepSequence* FindChestHuntSequence(ChestHuntManager* self, s32 sequenceId)
{
    return (StepSequence*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, sequenceId, NULL);
}

void SetChestHuntState(ChestHuntManager* self, s32 state)
{
    ListFrame frame;
    if (self->state == state) {
        return;
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    self->sequence = NULL;
    switch (state) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
        break;
    case CHEST_HUNT_STATE_INTRO:
        // The intro, whose played flag is the first of the level's, plays only once.
        switch (self->variant) {
        case CHEST_HUNT_VARIANT_FIRST_VISIT:
        case CHEST_HUNT_VARIANT_KEY_TAKEN:
        case CHEST_HUNT_VARIANT_VAULT_OPEN:
            if (g_currentLevel->playedFlags[0]) {
                self->sequence = NULL;
            } else {
                self->sequence = FindChestHuntSequence(self, SEQUENCE_LEVEL_INTRO);
            }
            break;
        }
        if (self->sequence) {
            g_binocucomScreen.sequence = self->sequence;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        break;
    case CHEST_HUNT_STATE_PLAYING:
        g_chestCountCaption.target = &self->chestsOpened;
        g_chestCountCaption.limit = &self->chestTotal;
        SetWorldHudOwner(self->world, self);
        break;
    case CHEST_HUNT_STATE_SUCCEEDED:
        self->sequence = FindChestHuntSequence(self, SEQUENCE_CHESTS_WON);
        // Play it in the Binocucom screen, if the level has it
        if (self->sequence) {
            g_binocucomScreen.sequence = self->sequence;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        // Bug: leaving CRAB_HIT moves a crab to the end of spareCrabs, so its next is null: this walk stops there and
        // the crabs after it keep their state.
        for (Crab* crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
            SetCrabState(crab, CRAB_HUNT_WON);
        }
        ResetAssist(&g_assistController);
        break;
    case CHEST_HUNT_STATE_FAILED:
        self->sequence = FindChestHuntSequence(self, SEQUENCE_CHESTS_LOST);
        // Play it in the Binocucom screen, if the level has it
        if (self->sequence) {
            g_binocucomScreen.sequence = self->sequence;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        // The crabs carrying a chest go on with it.
        // Bug: the walk stops at a crab in CRAB_HIT, as above.
        for (Crab* crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
            TreasureChest* chest = crab->chest;
            if (!chest || chest->parent != crab) {
                SetCrabState(crab, CRAB_HUNT_LOST);
            }
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case CHEST_HUNT_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN);
        break;
    case CHEST_HUNT_STATE_DONE:
        SetSubmarineState(self->submarine, SUBMARINE_STATE_EXITING);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}

// Whether two spots are nearer to each other on the ground than the outer radii of two colliders add up to. Which
// collider goes with which spot makes no difference.
static inline s32 AreSpotsWithinReach(const Vec4& spotA, const Vec4& spotB, const Collider* a, const Collider* b)
{
    return Vu0::DistanceXY(spotA, spotB) < a->outerRadius + b->outerRadius;
}

// Lists a waiting chest as claimed by a crab.
static inline void ClaimChest(ChestHuntManager* self, TreasureChest* chest)
{
    RemoveFromList(&self->waitingChests, chest);
    AppendToList(&self->claimedChests, chest);
}

// Lists a claimed chest as waiting for a crab again.
static inline void UnclaimChest(ChestHuntManager* self, TreasureChest* chest)
{
    RemoveFromList(&self->claimedChests, chest);
    AppendToList(&self->waitingChests, chest);
}

// Lists a free tube as used.
static inline void ListTubeAsUsed(ChestHuntManager* self, SpawnPoint* tube)
{
    RemoveFromList(&self->freeTubes, tube);
    AppendToList(&self->usedTubes, tube);
}

// Lists the tube a crab uses as free.
static inline void ListCrabTubeAsFree(ChestHuntManager* self, Crab* crab)
{
    RemoveFromList(&self->usedTubes, crab->tube);
    AppendToList(&self->freeTubes, crab->tube);
}

// Lists a crab that is out as in reserve again.
static inline void ReserveCrab(ChestHuntManager* self, Crab* crab)
{
    RemoveFromList(&self->activeCrabs, crab);
    AppendToList(&self->spareCrabs, crab);
}

// Takes a chest that is gone off chestsOut. If as many were out as the limit allows, no other could drop, so the wait
// for the next one starts now.
static inline void CountChestGone(ChestHuntManager* self)
{
    if (self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + self->chestDelay.Random();
    }
    self->chestsOut--;
}

// The same for a crab and crabsOut.
static inline void CountCrabGone(ChestHuntManager* self)
{
    if (self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
    }
    self->crabsOut--;
}

// Drops the next chest in at a random spot of the arena clear of the submarine, the crabs and the
// other chests, and sends the nearest free crab after it. With as many chests out as the limit
// allows, the next one waits until one is gone.
void DropTreasureChest(ChestHuntManager* self)
{
    if (self->chestsOut >= self->chestLimit) {
        self->nextChestTime = TIME_NEVER;
        return;
    }
    TreasureChest* chest = (TreasureChest*)self->spareChests.head;
    Vec4 spot;
    ListFrame frame;
    s32 i;
    for (i = 0; i < CHEST_DROP_TRIES; i++) {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(self->innerRadius + chest->outerRadius, self->chestDropRadius);
        Collider* submarine = GetActiveControllable();
        ComputePolarOffset(&spot, angle, radius, 0.0f);
        spot.y *= self->arenaStretchY;
        Vu0::Q(spot) = Vu0::Add(Vu0::Q(self->arenaCenter), Vu0::Q(spot));
        if (submarine && AreSpotsWithinReach(spot, submarine->worldPos, chest, submarine)) {
            continue;
        }
        Crab* crab;
        for (crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
            if (AreSpotsWithinReach(spot, crab->worldPos, crab, chest)) {
                break;
            }
        }
        if (crab) {
            continue;
        }
        // The chests on the ground; one a crab carries is its child and does not count.
        TreasureChest* other;
        for (other = (TreasureChest*)self->claimedChests.head; other; other = other->chestLink.next) {
            if (!other->parent && AreSpotsWithinReach(spot, other->worldPos, chest, other)) {
                break;
            }
        }
        if (other) {
            continue;
        }
        for (other = (TreasureChest*)self->waitingChests.head; other; other = other->chestLink.next) {
            if (other != chest && AreSpotsWithinReach(spot, other->worldPos, chest, other)) {
                break;
            }
        }
        if (!other) {
            break;
        }
    }
    if (i < CHEST_DROP_TRIES) {
        self->chestsDropped++;
        self->chestsOut++;
        chest->desc->addToParent(chest);
        spot.z = self->chestDropHeight;
        chest->descriptor()->setPosition(chest, &spot);
        f32 heading = RandomFloatInRange(0.0f, TWO_PI);
        Mat3 turn;
        BuildAxisAngleMatrix(&g_unitZVector, heading, &turn);
        chest->descriptor()->setRotation(chest, &turn);
        StopObject(chest);
        SetColliderAnchors(chest, ANCHOR_ON_AXIS, &g_unitZVector, ANCHOR_LOCKED, NULL);
        SetTreasureChestState(chest, TREASURE_CHEST_UNTOUCHED);
        RemoveFromList(&self->spareChests, chest);
        AppendToList(&self->waitingChests, chest);
        PairChestWithNearestCrab(self, chest);
        self->nextChestTime = g_gameClock.time + self->chestDelay.Random();
    }
}

// Sends the next crab out of a random free tube. With as many crabs out as the limit allows, the
// next one waits until one is gone.
void ReleaseCrabFromTube(ChestHuntManager* self)
{
    if (self->crabsOut >= self->crabLimit) {
        self->nextCrabTime = TIME_NEVER;
        return;
    }
    Crab* crab = (Crab*)self->spareCrabs.head;
    s32 count = CountListItems(&self->freeTubes);
    if (count == 0) {
        return;
    }
    ListWalk walk(&self->freeTubes);
    SpawnPoint* tube;
    s32 pick = RandomIntInRange(0, count - 1);
    while (pick-- >= 0) {
        tube = NextInList<SpawnPoint>(&walk);
    }
    ListTubeAsUsed(self, tube);
    RemoveFromList(&self->spareCrabs, crab);
    AppendToList(&self->activeCrabs, crab);
    crab->tube = tube;
    self->crabsOut++;
    crab->desc->addToParent(crab);
    crab->descriptor()->setPosition(crab, &tube->worldPos);
    crab->descriptor()->setRotation(crab, &tube->worldRot);
    SetCrabState(crab, CRAB_LEAVING);
    SetSpawnPointState(crab->tube, SPAWN_POINT_STATE_ACTIVE);
    crab->maxSpeed = self->crabSpeed;
    crab->maxTurn = self->crabTurn;
    self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
    // SOUND_EFFECT_NONE plays nothing.
    StartSoundEffect(SOUND_EFFECT_NONE, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f,
                     0.0f, NULL, NULL);
    StartSoundEffect(SOUND_EFFECT_CRAB_LEAVES_TUBE, NULL, tube, NULL, 12000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// Sets the hunt's delays, limits and crab speeds for its progress, the share of the chests opened.
// When a limit that was reached rises, the next chest or crab is scheduled.
void UpdateChestHuntTuning(ChestHuntManager* self, f32 progress)
{
    f32 chestDelayMix = g_unitRange.Limit(self->tuning.chestDelay.curve.Eval(progress));
    self->chestDelay.lo = Lerp(chestDelayMix, self->tuning.chestDelay.from.lo, self->tuning.chestDelay.to.lo);
    self->chestDelay.hi = Lerp(chestDelayMix, self->tuning.chestDelay.from.hi, self->tuning.chestDelay.to.hi);

    f32 crabDelayMix = g_unitRange.Limit(self->tuning.crabDelay.curve.Eval(progress));
    self->crabDelay.lo = Lerp(crabDelayMix, self->tuning.crabDelay.from.lo, self->tuning.crabDelay.to.lo);
    self->crabDelay.hi = Lerp(crabDelayMix, self->tuning.crabDelay.from.hi, self->tuning.crabDelay.to.hi);

    f32 crabSpeedMix = g_unitRange.Limit(self->tuning.crabSpeed.curve.Eval(progress));
    self->crabSpeed = Lerp(crabSpeedMix, self->tuning.crabSpeed.from, self->tuning.crabSpeed.to);

    f32 crabTurnMix = g_unitRange.Limit(self->tuning.crabTurn.curve.Eval(progress));
    self->crabTurn = Lerp(crabTurnMix, self->tuning.crabTurn.from, self->tuning.crabTurn.to);

    f32 chestLimitMix = g_unitRange.Limit(self->tuning.chestLimit.curve.Eval(progress));
    s32 limit = (s32)Lerp(chestLimitMix, self->tuning.chestLimit.from, self->tuning.chestLimit.to);
    if (self->chestLimit < limit && self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + self->chestDelay.Random();
    }
    self->chestLimit = limit;

    f32 crabLimitMix = g_unitRange.Limit(self->tuning.crabLimit.curve.Eval(progress));
    limit = (s32)Lerp(crabLimitMix, self->tuning.crabLimit.from, self->tuning.crabLimit.to);
    if (self->crabLimit < limit && self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
    }
    self->crabLimit = limit;
}

// Counts an opened chest and takes it back; the crab that was after it goes for the next one.
void RemoveOpenedTreasureChest(ChestHuntManager* self, TreasureChest* chest)
{
    self->chestsOpened++;
    UpdateChestHuntTuning(self, (f32)self->chestsOpened / (f32)self->chestTotal);
    if (chest->crab) {
        RemoveFromList(&self->claimedChests, chest);
    } else {
        RemoveFromList(&self->waitingChests, chest);
    }
    AppendToList(&self->spareChests, chest);
    if (chest->crab) {
        if (PairCrabWithNearestChest(self, chest->crab) != 0) {
            SetCrabState(chest->crab, CRAB_CHASING);
        } else {
            chest->crab->chest = NULL;
            SetCrabState(chest->crab, CRAB_WANDERING);
        }
    }
    chest->crab = NULL;
    chest->desc->removeFromParent(chest);
    CountChestGone(self);
}

// Frees the tube of a crab that has come out of it.
void ReleaseCrabTube(ChestHuntManager* self, Crab* crab)
{
    ListCrabTubeAsFree(self, crab);
    SetSpawnPointState(crab->tube, SPAWN_POINT_STATE_IDLE);
    crab->tube = NULL;
}

// Plays the sound of a shot that hit a crab or a chest where it did.
static inline void PlayHitSound(s32 sound, Vec4* position)
{
    StartSoundEffect(sound, NULL, NULL, position, HIT_SOUND_FAR_RANGE, HIT_SOUND_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// Has the crab take hold of its chest, which moves with it from then on.
void GrabChestWithCrab(ChestHuntManager* self, Crab* crab)
{
    crab->chest->desc->reparent(crab->chest, crab);
    crab->chest->descriptor()->setVelocity(crab->chest, &g_zeroVector);
    crab->chest->descriptor()->setSpin(crab->chest, &g_zeroVector);
    SetColliderAnchors(crab->chest, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    PlaySoundEffect(SOUND_EFFECT_CRAB_GRAB);
}

// Has the crab let go of the chest it carries, which sinks to the ground.
void DropChestFromCrab(ChestHuntManager* self, Crab* crab)
{
    TreasureChest* chest = crab->chest;
    chest->desc->reparent(chest, NULL);
    StopObject(chest);
    SetColliderAnchors(chest, ANCHOR_ON_AXIS, &g_unitZVector, ANCHOR_LOCKED, NULL);
}

// Activates the tube a crab starts to back into.
void ActivateCrabTube(ChestHuntManager* self, Crab* crab)
{
    SetSpawnPointState(crab->tube, SPAWN_POINT_STATE_ACTIVE);
}

// Counts the delivery of a crab that is in its tube with its chest, which loses the hunt, and takes both
// back.
void DeliverChestWithCrab(ChestHuntManager* self, Crab* crab)
{
    self->chestsDelivered++;
    RemoveFromList(&self->claimedChests, crab->chest);
    AppendToList(&self->spareChests, crab->chest);
    ReserveCrab(self, crab);
    ListCrabTubeAsFree(self, crab);
    crab->chest->desc->reparent(crab->chest, NULL);
    crab->chest->desc->removeFromParent(crab->chest);
    crab->desc->removeFromParent(crab);
    SetSpawnPointState(crab->tube, SPAWN_POINT_STATE_IDLE);
    crab->tube = NULL;
    crab->chest->crab = NULL;
    crab->chest = NULL;
    CountChestGone(self);
    CountCrabGone(self);
    PlaySoundEffect(SOUND_EFFECT_FAILURE);
}

// Takes a shot crab back; the chest it carried or was after goes to the nearest free crab.
void RemoveHitCrab(ChestHuntManager* self, Crab* crab)
{
    ReserveCrab(self, crab);
    if (crab->tube) {
        ListCrabTubeAsFree(self, crab);
        SetSpawnPointState(crab->tube, SPAWN_POINT_STATE_IDLE);
    }
    TreasureChest* chest = crab->chest;
    if (chest) {
        if (chest->parent == crab) {
            DropChestFromCrab(self, crab);
        }
        UnclaimChest(self, chest);
        if (PairChestWithNearestCrab(self, chest) == 0) {
            chest->crab = NULL;
        }
    }
    crab->tube = NULL;
    crab->chest = NULL;
    crab->desc->removeFromParent(crab);
    CountCrabGone(self);
}

// Sends a crab after the nearest waiting chest. Returns 0 when none waits.
s32 PairCrabWithNearestChest(ChestHuntManager* self, Crab* crab)
{
    ListFrame frame;
    if (IsListEmpty(&self->waitingChests)) {
        return 0;
    }
    f32 nearestDistance = F32_MAX;
    TreasureChest* nearest;
    for (TreasureChest* chest = (TreasureChest*)self->waitingChests.head; chest; chest = chest->chestLink.next) {
        f32 distance = Vu0::DistanceXY(chest->worldPos, crab->worldPos);
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = chest;
        }
    }
    crab->chest = nearest;
    nearest->crab = crab;
    ClaimChest(self, nearest);
    return 1;
}

// Pairs a crab with the chest it ran into. The chest it was after, if another, waits for a crab
// again, and the crab that was after this one looks for another.
void LinkCrabAndChest(ChestHuntManager* self, Crab* crab, TreasureChest* chest)
{
    TreasureChest* oldChest = crab->chest;
    if (oldChest && oldChest == chest) {
        return;
    }
    Crab* oldCrab = chest->crab;
    crab->chest = chest;
    chest->crab = crab;
    if (!oldCrab) {
        ClaimChest(self, chest);
    }
    if (oldChest) {
        UnclaimChest(self, oldChest);
        oldChest->crab = NULL;
        PairChestWithNearestCrab(self, oldChest);
    }
    if (oldCrab) {
        oldCrab->chest = NULL;
        SetCrabState(oldCrab, CRAB_WANDERING);
        if (PairCrabWithNearestChest(self, oldCrab) != 0) {
            SetCrabState(oldCrab, CRAB_CHASING);
        }
    }
}

// Sends the nearest wandering crab after a waiting chest. Returns 0 when no crab is free.
s32 PairChestWithNearestCrab(ChestHuntManager* self, TreasureChest* chest)
{
    ListFrame frame;
    f32 nearestDistance = F32_MAX;
    Crab* nearest = NULL;
    for (Crab* crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
        if (!crab->chest && crab->state == CRAB_WANDERING) {
            f32 distance = Vu0::DistanceXY(chest->worldPos, crab->worldPos);
            if (distance < nearestDistance) {
                nearestDistance = distance;
                nearest = crab;
            }
        }
    }
    if (!nearest) {
        return 0;
    }
    chest->crab = nearest;
    nearest->chest = chest;
    ClaimChest(self, chest);
    SetCrabState(nearest, CRAB_CHASING);
    return 1;
}

// Assigns a crab with a chest the nearest free tube to carry it to. Returns 0 when none is free.
s32 AssignNearestTubeToCrab(ChestHuntManager* self, Crab* crab)
{
    ListFrame frame;
    if (IsListEmpty(&self->freeTubes)) {
        return 0;
    }
    f32 nearestDistance = F32_MAX;
    SpawnPoint* nearest = NULL;
    for (SpawnPoint* tube = (SpawnPoint*)self->freeTubes.head; tube; tube = tube->link.next) {
        f32 distance = Vu0::DistanceXY(tube->worldPos, crab->worldPos);
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = tube;
        }
    }
    ListTubeAsUsed(self, nearest);
    crab->tube = nearest;
    return 1;
}

void ChooseCrabRoamPoint(ChestHuntManager* self, Crab* crab)
{
    f32 angle = RandomFloatInRange(0.0f, TWO_PI);
    f32 radius = RandomFloatInRange(0.0f, self->roamRadius);
    // Bug: the center of the arena is not added, so this is right only for an arena at the origin.
    ComputePolarOffset(&crab->roamPoint, angle, radius, 0.0f);
    crab->roamPoint.y *= self->arenaStretchY;
}

// Returns the tuning the level's tuning properties set: at no assist or at full assist (editedTuning).
ChestHuntTuning* GetChestHuntTuning(ChestHuntManager* self)
{
    return &self->tunings[self->editedTuning];
}

void InitCrab(Crab* self)
{
    InitCollider(self);
    self->state = CRAB_STATE_NONE;
    self->roamWait.Set(1.0f, 2.5f);
    SetColliderAnchors(self, ANCHOR_OFF_AXIS, &g_unitZVector, ANCHOR_ON_AXIS, &g_unitZVector);
}

void LoadCrab(Crab* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_crabLinks), g_crabLinks);
    FindOrGroupTriggeredEffects(&self->hitEffect, self);
}

// Copies all but the list link.
void CopyCrab(Crab* self, Crab* src)
{
    CrabListLink link = self->crabLink;
    CopyCollider(self, src);
    self->crabLink = link;
}

void StartCrab(Crab* self)
{
    StartPlacedObject(self);
    SetCrabState(self, CRAB_IN_TUBE);
    self->desc->removeFromParent(self);
}

void UpdateCrab(Crab* self, f32 dt)
{
    Vec4 exitPos;
    UpdateCollider(self, dt);
    s32 state;
    while ((state = ChooseCrabState(self)) != self->state) {
        SetCrabState(self, state);
    }
    switch (state) {
    case CRAB_LEAVING:
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        SteerCrabTowardPoint(self, &exitPos, 0);
        break;
    case CRAB_WANDERING:
        if (self->nextRoamTime < g_gameClock.time || Vu0::DistanceXY(self->worldPos, self->roamPoint) < CRAB_ROAM_POINT_REACHED) {
            ChooseCrabRoamPoint(self->chestHunt, self);
            self->nextRoamTime = g_gameClock.time + self->roamWait.Random();
        }
        SteerCrabTowardPoint(self, &self->roamPoint, 0);
        break;
    case CRAB_CHASING:
        SteerCrabTowardPoint(self, &self->chest->worldPos, 0);
        break;
    case CRAB_RETURNING:
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        SteerCrabTowardPoint(self, &exitPos, 1);
        break;
    case CRAB_DOCKING:
        SteerCrabTowardPoint(self, &self->tube->worldPos, 1);
        break;
    case CRAB_IN_TUBE:
    case CRAB_GRABBING:
    case CRAB_HUNT_LOST:
    case CRAB_HUNT_WON:
    case CRAB_HIT:
    case CRAB_GONE:
        StopObject(self);
        break;
    }
}

// When the way crosses the obstacle in the middle of the arena, moves its end to the side it passes on, 1.5 times the
// obstacle's radius from the middle.
static inline void AvoidArenaObstacle(Crab* self, Vec4* from, Vec4* to)
{
    if (self->chestHunt->innerRadius > 0.0001f) {
        ColliderSpan span;
        if (CollectSphereSpans(&self->chestHunt->arenaCenter, from, to, self->chestHunt->innerRadius, 1, &span)) {
            Vec4 middle;
            Vec4 dir;
            Vu0::Q(middle) = Vu0::PointBetween(span.point[0], span.point[1], 0.5f);
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(middle), Vu0::Q(self->chestHunt->arenaCenter));
            NormalizeVector(dir);
            // Bug: the center of the arena is not added, so this is right only for an arena at the origin.
            Vu0::Q(*to) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(self->chestHunt->innerRadius * 1.5f));
        }
    }
}

// Steers the crab toward a goal on the ground, going around the obstacle in the middle of the arena
// (at 1.5 times its radius). It turns in place until it faces the goal, then drives at it, backwards
// if asked.
void SteerCrabTowardPoint(Crab* self, Vec4* goal, s32 backwards)
{
    Vec4 from = self->worldPos;
    from.z = 0.0f;
    Vec4 to = *goal;
    to.z = 0.0f;
    Vec4 delta;
    AvoidArenaObstacle(self, &from, &to);
    Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(from));
    f32 bearing = ArctangentOfRatio(delta.y, delta.x);
    f32 heading = GetRotationHeading(self->worldRot);
    if (backwards) {
        heading = WrapAngle(heading + PI);
    }
    f32 turn = WrapAngle(bearing - heading);
    if (fabsf(turn) > CRAB_FACING_TOLERANCE) {
        self->descriptor()->setVelocity(self, &g_zeroVector);
    } else {
        f32 speed = MinF(Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(delta))) / g_gameClock.dt, self->maxSpeed);
        if (backwards) {
            speed = -speed;
        }
        Vec4 velocity;
        Vu0::Q(velocity) = Vu0::FromFloats(speed, 0.0f, 0.0f);
        SetPlacedObjectLocalVelocity(self, &velocity);
    }
    f32 spin = ClampBetween(turn / g_gameClock.dt, -self->maxTurn, self->maxTurn);
    SetPlacedObjectSpinFromFloats(self, 0.0f, 0.0f, spin);
}

s32 ChooseCrabState(Crab* self)
{
    Vec4 exitPos;
    s32 next = self->state;
    switch (next) {
    case CRAB_LEAVING: {
        TreasureChest* chest = FindTouchedTreasureChest(self);
        if (chest) {
            LinkCrabAndChest(self->chestHunt, self, chest);
            next = CRAB_GRABBING;
            break;
        }
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        if (Vu0::DistanceXY(exitPos, self->worldPos) < CRAB_TUBE_REACHED) {
            next = CRAB_WANDERING;
            if (PairCrabWithNearestChest(self->chestHunt, self) != 0) {
                next = CRAB_CHASING;
            }
        }
        break;
    }
    case CRAB_WANDERING:
    case CRAB_CHASING: {
        TreasureChest* chest = FindTouchedTreasureChest(self);
        if (chest) {
            LinkCrabAndChest(self->chestHunt, self, chest);
            next = CRAB_GRABBING;
        }
        break;
    }
    case CRAB_GRABBING: {
        AnimationPlayer* grab = self->animationPlayer;
        if (grab && grab->time < self->grabAnimation->length) {
            next = CRAB_GRABBING;
        } else {
            next = AssignNearestTubeToCrab(self->chestHunt, self) ? CRAB_RETURNING : CRAB_WANDERING;
        }
        break;
    }
    case CRAB_RETURNING:
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        if (Vu0::DistanceXY(self->worldPos, exitPos) < CRAB_TUBE_REACHED) {
            next = CRAB_DOCKING;
        }
        break;
    case CRAB_DOCKING:
        if (Vu0::DistanceXY(self->worldPos, self->tube->worldPos) < CRAB_TUBE_REACHED) {
            next = CRAB_IN_TUBE;
        }
        break;
    case CRAB_IN_TUBE:
    case CRAB_HUNT_LOST:
    case CRAB_HUNT_WON:
    case CRAB_GONE:
        break;
    case CRAB_HIT:
        next = CRAB_GONE;
        break;
    }
    return next;
}

// Switches the crab's state: finishes the old one (the manager takes back its tube, its chest or
// the crab itself), then starts the new one's clip or state graph.
void SetCrabState(Crab* self, s32 state)
{
    TargetBinding bindings[2];

    if (self->state == state) {
        return;
    }
    StopAndClearAnimationPlayer(&self->animationPlayer);
    DestroyAndClearStateWalker(&self->graphWalker);
    switch (self->state) {
    case CRAB_LEAVING:
        ReleaseCrabTube(self->chestHunt, self);
        break;
    case CRAB_RETURNING:
        if (state == CRAB_DOCKING) {
            ActivateCrabTube(self->chestHunt, self);
        }
        break;
    case CRAB_DOCKING:
        if (state == CRAB_IN_TUBE) {
            DeliverChestWithCrab(self->chestHunt, self);
        }
        break;
    case CRAB_HIT:
        RemoveHitCrab(self->chestHunt, self);
        break;
    default:
        break;
    }
    self->state = state;
    Animation* animation = NULL;
    StateGraph* stateGraph = NULL;
    self->stateStartTime = g_gameClock.time;
    TargetBinding* binding = bindings;
    switch (state) {
    case CRAB_IN_TUBE:
    case CRAB_GONE:
        break;
    case CRAB_LEAVING:
    case CRAB_WANDERING:
    case CRAB_CHASING:
        animation = self->roamAnimation;
        break;
    case CRAB_GRABBING:
        GrabChestWithCrab(self->chestHunt, self);
        binding->key = BINDING_KEY_CHEST;
        binding->object = self->chest;
        binding++;
        animation = self->grabAnimation;
        break;
    case CRAB_RETURNING:
    case CRAB_DOCKING:
        binding->key = BINDING_KEY_CHEST;
        binding->object = self->chest;
        binding++;
        animation = self->carryAnimation;
        break;
    case CRAB_HUNT_LOST:
        stateGraph = self->huntLostGraph;
        break;
    case CRAB_HUNT_WON:
        stateGraph = self->huntWonGraph;
        break;
    case CRAB_HIT:
        animation = self->hitAnimation;
        break;
    }
    if (animation) {
        CreateAnimationPlayer(animation, self, binding - bindings, bindings, ANIMATION_PLAYER_FOLLOW_CURVES,
                              &self->animationPlayer, 0.0f, 1.0f);
    }
    if (stateGraph) {
        self->graphWalker = CreateStateWalker(stateGraph, self, STATE_WALKER_KEY_NONE, ANIMATION_PLAYER_FOLLOW_CURVES);
    }
}

// Sets off an effect, which must not be null, where a shot hit an object, thrown along the shot and upward.
static inline void SpawnHitEffects(TriggeredEffect* effect, const ObjectEvent* ev, f32 lift)
{
    ObjectMessage message;
    message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
    message.direction = ev->velocity;
    message.direction.z += lift;
    message.point = ev->pos;
    effect->desc->receiveMessage(effect, &message);
}

// A shot takes a crab out. When it is shot as it backs into its tube, its chest breaks open as well.
s32 HandleCrabHit(Crab* self, ObjectEvent* ev)
{
    if (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        switch (self->state) {
        case CRAB_LEAVING:
        case CRAB_WANDERING:
        case CRAB_CHASING:
        case CRAB_GRABBING:
        case CRAB_RETURNING:
        case CRAB_HUNT_LOST:
        case CRAB_HUNT_WON:
            SetCrabState(self, CRAB_HIT);
            break;
        case CRAB_DOCKING: {
            TreasureChest* chest = self->chest;
            SetCrabState(self, CRAB_HIT);
            if (chest) {
                SetTreasureChestState(chest, TREASURE_CHEST_BROKEN);
            }
            break;
        }
        }
        if (self->state == CRAB_HIT) {
            if (self->hitEffect) {
                SpawnHitEffects(self->hitEffect, ev, 3000.0f);
            }
            PlayHitSound(SOUND_EFFECT_CRAB_HIT, &ev->pos);
        }
    }
    return ev->eventFlags != 0;
}

TreasureChest* FindTouchedTreasureChest(Collider* self)
{
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        if (row->head && IsObjectOfKind(row->other, CLASS_TREASURE_CHEST)) {
            return (TreasureChest*)row->other;
        }
    }
    return NULL;
}

void InitTreasureChest(TreasureChest* self)
{
    InitCollider(self);
    SetColliderAnchors(self, ANCHOR_ON_AXIS, &g_unitZVector, ANCHOR_LOCKED, NULL);
    self->recoverDelay = 1.0f;
    self->hitInterval = 0.2f;
    self->hitLimit = 8;
    self->state = TREASURE_CHEST_STATE_NONE;
    self->bubbleRateCurve.Set(1.0f, 0.0f, 0.0f);
}

void LoadTreasureChest(TreasureChest* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_treasureChestLoadLinks), g_treasureChestLoadLinks);
    FindOrGroupTriggeredEffects(&self->breakEffect, self);
}

// Copies all but the list link.
void CopyTreasureChest(TreasureChest* self, TreasureChest* src)
{
    TreasureChestListLink link = self->chestLink;
    CopyCollider(self, src);
    self->chestLink = link;
}

void StartTreasureChest(TreasureChest* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_treasureChestStartLinks), g_treasureChestStartLinks);
    if (self->bubbleSpawner) {
        self->bubbleRate = self->bubbleSpawner->rateRange;
    }
    if (self->stateGraph) {
        self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, 0);
    }
    SetTreasureChestState(self, TREASURE_CHEST_UNTOUCHED);
    self->desc->removeFromParent(self);
}

// The chest trails bubbles while it sinks, at the share of their rate that bubbleRateCurve gives for its speed.
void UpdateTreasureChest(TreasureChest* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 state;
    while ((state = ChooseTreasureChestState(self)) != self->state) {
        SetTreasureChestState(self, state);
    }
    if (self->bubbleSpawner) {
        f32 sinkSpeed = -self->velocity.z;
        if (sinkSpeed > 0.0001f) {
            ResumeEffectSpawner(self->bubbleSpawner);
            f32 scale = g_unitRange.Limit(self->bubbleRateCurve.Eval(sinkSpeed));
            self->bubbleSpawner->rateRange.Set(self->bubbleRate.lo * scale, self->bubbleRate.hi * scale);
        } else {
            StopEffectSpawner(self->bubbleSpawner);
        }
    }
}

// A chest no crab carries rights itself.
void StepTreasureChest(TreasureChest* self, f32 dt)
{
    StepCollider(self, dt);
    if (!self->parent) {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, NULL, &upright);
        TurnColliderTowardRotation(self, g_gameClock.dt, &upright, &g_treasureChestTurnRamp.ramp);
    }
}

// Damps the bounce of a chest's contacts.
void ComputeTreasureChestContactMaterial(TreasureChest* self, BodyContact* contact)
{
    contact->bounce *= 0.6f;
}

// Counts a shot on a chest no crab carries, at most one every hitInterval; the last one breaks it
// open.
s32 ApplyTreasureChestHit(TreasureChest* self, ObjectEvent* ev)
{
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) && !self->parent) {
        s32 hits = self->state;
        if (hits != TREASURE_CHEST_BROKEN && !(g_gameClock.time < self->stateStartTime + self->hitInterval)) {
            hits++;
            if (hits >= self->hitLimit) {
                SetTreasureChestState(self, TREASURE_CHEST_BROKEN);
                if (self->breakEffect) {
                    SpawnHitEffects(self->breakEffect, ev, 1000.0f);
                }
                PlayHitSound(SOUND_EFFECT_TREASURE_CHEST_BROKEN, &ev->pos);
            } else {
                SetTreasureChestState(self, hits);
                PlayHitSound(SOUND_EFFECT_TREASURE_CHEST_HIT, &ev->pos);
            }
        }
    }
    return ev->eventFlags != 0;
}

s32 ChooseTreasureChestState(TreasureChest* self)
{
    s32 next = self->state;
    switch (next) {
    case TREASURE_CHEST_HIT_1:
    case TREASURE_CHEST_HIT_2:
    case TREASURE_CHEST_HIT_3:
    case TREASURE_CHEST_HIT_4:
    case TREASURE_CHEST_HIT_5:
    case TREASURE_CHEST_HIT_6:
    case TREASURE_CHEST_HIT_7:
    case TREASURE_CHEST_HIT_8:
        if (self->recoverDelay < g_gameClock.time - self->stateStartTime) {
            next--;
        }
        break;
    case TREASURE_CHEST_BROKEN:
        next = TREASURE_CHEST_UNTOUCHED;
        break;
    }
    return next;
}

void SetTreasureChestState(TreasureChest* self, s32 state)
{
    s32 oldState = self->state;
    if (state == oldState) {
        return;
    }
    if (oldState == TREASURE_CHEST_BROKEN) {
        RemoveOpenedTreasureChest(self->chestHunt, self);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    if (self->stateWalker) {
        SendStateWalker(self->stateWalker, g_treasureChestStateKeys[state], oldState);
    }
}

void InitSpawnPoint(SpawnPoint* self)
{
    InitCollider(self);
    self->state = SPAWN_POINT_STATE_NONE;
}

void LoadSpawnPoint(SpawnPoint* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_spawnPointLinks), g_spawnPointLinks);
}

// Copies all but the list link.
void CopySpawnPoint(SpawnPoint* self, SpawnPoint* src)
{
    SpawnPointListLink link = self->link;
    CopyCollider(self, src);
    self->link = link;
}

void StartSpawnPoint(SpawnPoint* self)
{
    ListFrame frame;
    StartPlacedObject(self);
    if (self->stateGraph) {
        self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, ANIMATION_PLAYER_FOLLOW_CURVES);
    }
    for (BaseObject* child = (BaseObject*)self->children.head; child; child = child->next) {
        if (IsObjectOfKind(child, CLASS_POINT_OBJECT)) {
            self->exitPoint = (PointObject*)child;
            break;
        }
    }
    SetSpawnPointState(self, SPAWN_POINT_STATE_IDLE);
}

void UpdateSpawnPoint(SpawnPoint* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 state;
    while ((state = GetSpawnPointState(self)) != self->state) {
        SetSpawnPointState(self, state);
    }
}

// A spawn point stays as its owner sets it.
s32 GetSpawnPointState(SpawnPoint* self)
{
    return self->state;
}

void SetSpawnPointState(SpawnPoint* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) {
        return;
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    if (self->stateWalker) {
        SendStateWalker(self->stateWalker, g_spawnPointStateKeys[state], oldState);
    }
}

void InitChestHuntKeyHolder(ChestHuntKeyHolder* self)
{
    InitCollider(self);
    self->state = KEY_HOLDER_STATE_NONE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

void LoadChestHuntKeyHolder(ChestHuntKeyHolder* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_chestHuntKeyHolderLinks), g_chestHuntKeyHolderLinks);
    FindOrGroupTriggeredEffects(&self->openEffect, self);
}

void StartChestHuntKeyHolder(ChestHuntKeyHolder* self)
{
    StartPlacedObject(self);
    if (!self->chestHunt) {
        self->desc->removeFromParent(self);
        return;
    }
    self->key = FindFirstObjectOfClass(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                       CLASS_TREASURE_KEY, (BaseObject*)self->children.head);
    SetChestHuntKeyHolderState(self, KEY_HOLDER_WAITING);
}

// Moves the holder through its states: once it has opened, its key is collected.
// Bug: the released key was to fly to the submarine, facing where it goes, but it never does: KEY_HOLDER_FLYING
// collects it, which sets LEVEL_FLAG_KEY at once (SetTreasureKeyState), so the loop goes on to KEY_HOLDER_DONE.
void UpdateChestHuntKeyHolder(ChestHuntKeyHolder* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 state;
    while ((state = ChooseChestHuntKeyHolderState(self)) != self->state) {
        SetChestHuntKeyHolderState(self, state);
    }
    if (state == KEY_HOLDER_FLYING) {
        Vec4 dir;
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(self->chestHunt->submarine->worldPos), Vu0::Q(self->key->worldPos));
        NormalizeVector(dir, g_unitXVector);
        f32 currentSpeed = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(self->key->velocity)));
        RampProfileHead ramp;
        ramp.Set(KEY_FLIGHT_SPEED, 0.0f, 0.2f);
        f32 speed = ApproachValueWithRamp(currentSpeed, KEY_FLIGHT_SPEED, g_gameClock.dt, &ramp, NULL);
        Vec4 velocity;
        Vu0::Q(velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(speed));
        self->key->descriptor()->setVelocity(self->key, &velocity);
        Mat3 basis;
        BuildBasisFromX(&dir, &basis);
        self->key->descriptor()->setRotation(self->key, &basis);
    }
}

void SetChestHuntKeyHolderState(ChestHuntKeyHolder* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    StopAndClearAnimationPlayer(&self->animationPlayer);
    self->state = state;
    Animation* animation = NULL;
    self->stateStartTime = g_gameClock.time;
    switch (state) {
    case KEY_HOLDER_OPENING:
        animation = self->openAnimation;
        if (self->openEffect) {
            TriggerEffectAtPoint(self->openEffect, &self->worldPos);
        }
        break;
    case KEY_HOLDER_FLYING:
        self->key->desc->reparent(self->key, NULL);
        self->key->descriptor()->setState(self->key, PICKUP_STATE_COLLECTED);
        break;
    }
    if (animation) {
        CreateAnimationPlayerForObject(animation, self, 0.0f, 1.0f, 0, &self->animationPlayer);
    }
}

s32 ChooseChestHuntKeyHolderState(ChestHuntKeyHolder* self)
{
    s32 next = self->state;
    switch (next) {
    case KEY_HOLDER_WAITING:
        break;
    case KEY_HOLDER_OPENING: {
        AnimationPlayer* opening = self->animationPlayer;
        if (!opening || opening->anim->length <= opening->time) {
            next = KEY_HOLDER_FLYING;
        }
    }
        // fall through: either state ends once the level's key is taken
    case KEY_HOLDER_FLYING:
        if (g_currentLevel->flags & LEVEL_FLAG_KEY) {
            next = KEY_HOLDER_DONE;
        }
        break;
    }
    return next;
}
