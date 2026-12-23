// SPDX-License-Identifier: CC0-1.0
// Sir Raleigh, the boss of Tide of Terror (RaleighBoss, a cone guard).
#include "common.h"
#include "agent_state.h"
#include "base_object.h"
#include "placed_object.h"
#include "controllable.h"
#include "shapes.h"
#include "object_link.h"
#include "functions/collider.h"
#include "functions/cone_guard.h"
#include "functions/signal_repeater.h"
#include "functions/memory_card.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/agent.h"
#include "functions/assist_controller.h"
#include "functions/game_progress.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/element_stack.h"
#include "functions/raleigh_boss.h"
#include "functions/screen_element_set.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "object_finder.h"
#include "level_data_ids.h"

ObjectLink g_raleighBossLinks[] = {
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL, RALEIGH_GRAPH_ID, offsetof(RaleighBoss, stateGraph) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL, RALEIGH_DAIS_ID, offsetof(RaleighBoss, returnObject) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RALEIGH_PLATFORM0_ID,
      offsetof(RaleighBoss, platforms[0]) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RALEIGH_PLATFORM1_ID,
      offsetof(RaleighBoss, platforms[1]) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RALEIGH_PLATFORM2_ID,
      offsetof(RaleighBoss, platforms[2]) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RALEIGH_PLATFORM3_ID,
      offsetof(RaleighBoss, platforms[3]) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RALEIGH_PLATFORM4_ID,
      offsetof(RaleighBoss, platforms[4]) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RALEIGH_PLATFORM5_ID,
      offsetof(RaleighBoss, platforms[5]) },
};

// His bounces of a chase: more when it starts near where the level placed him.
#define RALEIGH_BOUNCES 5
#define RALEIGH_BOUNCES_FROM_START 8
#define RALEIGH_START_RADIUS 300.0f

// He sees Sly anywhere in his arena.
void InitRaleighBoss(RaleighBoss* self)
{
    InitConeGuard(self);
    self->phase = RALEIGH_PHASE_1;
    self->leashHeight = 30000.0f;
    self->leashDistance = 30000000.0f;
    self->nearRange = 3000000.0f;
    self->farRange = 3000000.0f;
    self->farAngle = 0.0f;
    self->nearAngle = TWO_PI;
}

void StartRaleighBoss(RaleighBoss* self)
{
    ResolveObjectLinks(self, ARRAY_COUNT(g_raleighBossLinks), g_raleighBossLinks);
    SetWorldHudOwner(self->world, self);
    if (self->stateGraph) {
        self->stateWalker = CreateStateWalker(self->stateGraph, NULL, RALEIGH_PHASE_INTRO, 0);
    }
    self->phasesLeft = RALEIGH_HIT_COUNT;
    for (u32 i = 0; i < RALEIGH_HIT_COUNT; i++) {
        self->hitFlagIndices[i] = TakeFlagTableIndex(&g_flagTable);
    }
    StartConeGuard(self);
}

PlacedObject* FindNearestRaleighPlatform(RaleighBoss* self, Vec4* point)
{
    f32 best = F32_MAX;
    PlacedObject* nearest = NULL;
    for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
        PlacedObject* platform = self->platforms[i];
        u128 offset = Vu0::Sub(Vu0::Q(platform->worldPos), Vu0::Q(*point));
        f32 distanceSquared = Vu0::ToFloat(Vu0::DotXY(offset, offset));
        if (distanceSquared < best) {
            best = distanceSquared;
            nearest = platform;
        }
    }
    return nearest;
}

// Each chase sets the platforms for his phase and gives him his bounces. Each hit moves him on to the next phase,
// and lowers the assist level the first time it lands.
void EnterRaleighBossState(RaleighBoss* self, s32 previousState, Animation* clip)
{
    PlacedObject* spared;
    s32 hit;

    switch (self->state) {
    case AGENT_STATE_PATROL:
        if (self->stateWalker) {
            SetStateWalkerTarget(self->stateWalker, self->phase);
            // Where the platforms sink, the one nearest Sly stays up.
            PlacedObject* target = self->descriptor()->selectTarget(self);
            if (target) {
                spared = FindNearestRaleighPlatform(self, &target->worldPos);
            } else {
                spared = NULL;
            }
            for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
                PlacedObject* platform = self->platforms[i];
                s32 platformState;
                switch (self->phase) {
                case RALEIGH_PHASE_INTRO:
                case RALEIGH_PHASE_1:
                case RALEIGH_PHASE_3:
                    platformState = RALEIGH_PLATFORM_RAISED;
                    break;
                case RALEIGH_PHASE_2:
                case RALEIGH_PHASE_4:
                case RALEIGH_PHASE_AFTER_LAST_HIT:
                case RALEIGH_PHASE_DEFEATED:
                    platformState = RALEIGH_PLATFORM_SUNK;
                    if (platform == spared) {
                        platformState = RALEIGH_PLATFORM_RAISED;
                    }
                    break;
                }
                StateWalker* walker = FindObjectStateWalker(platform, OBJECT_ID_NONE);
                if (walker) {
                    SetStateWalkerTarget(walker, platformState);
                }
            }
        }
        if (self->phase != RALEIGH_PHASE_3) {
            u128 fromStart = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(self->initialPos));
            if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromStart, fromStart))) < RALEIGH_START_RADIUS) {
                self->bouncesLeft = RALEIGH_BOUNCES_FROM_START;
            } else {
                self->bouncesLeft = RALEIGH_BOUNCES;
            }
        } else {
            self->bouncesLeft = RALEIGH_BOUNCES;
        }
        self->lastPlatform = NULL;
        break;
    case AGENT_STATE_HURT:
        switch (self->phase) {
        case RALEIGH_PHASE_1:
            self->phase = RALEIGH_PHASE_2;
            hit = 0;
            break;
        case RALEIGH_PHASE_2:
            self->phase = RALEIGH_PHASE_3;
            hit = 1;
            break;
        case RALEIGH_PHASE_3:
            self->phase = RALEIGH_PHASE_4;
            hit = 2;
            break;
        case RALEIGH_PHASE_4:
            self->phase = RALEIGH_PHASE_AFTER_LAST_HIT;
            hit = 3;
            break;
        }
        if (!TestFlagTableBit(&g_flagTable, self->hitFlagIndices[hit])) {
            LowerAssistForProgress(&g_assistController, NULL);
        }
        SetFlagTableBit(&g_flagTable, self->hitFlagIndices[hit]);
        self->phasesLeft = RALEIGH_HIT_COUNT - 1 - hit;
        DecrementBossGauge(&g_bossGauge);
        break;
    case AGENT_STATE_DEFEATED:
        if (self->stateWalker) {
            SetStateWalkerTarget(self->stateWalker, RALEIGH_PHASE_DEFEATED);
        }
        for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
            StateWalker* walker = FindObjectStateWalker(self->platforms[i], OBJECT_ID_NONE);
            if (walker) {
                SetStateWalkerTarget(walker, RALEIGH_PLATFORM_RAISED);
            }
        }
        self->phasesLeft = 0;
        DecrementBossGauge(&g_bossGauge);
        MarkBossBeaten(EPISODE_TIDE_OF_TERROR);
        StartMemoryCardSave(&g_memoryCard);
        break;
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_ATTACK:
        self->bouncesLeft = 0;
        break;
    }
    EnterAgentState(self, previousState, clip);
}

// Out of bounces he does not taunt Sly. After a taunt he deflates.
s32 ChooseRaleighBossState(RaleighBoss* self)
{
    if (self->bouncesLeft <= 0) {
        self->tauntTime = F32_MAX;
    }
    s32 state = self->state;
    if (state == AGENT_STATE_TAUNT) {
        if (!self->statePlayer) {
            state = AGENT_STATE_LOSE_TARGET;
        }
    } else {
        state = ChooseAgentState(self);
    }
    return state;
}

// He goes for Sly while he has bounces left; out of them he deflates (AGENT_STATE_LOSE_TARGET).
s32 CanRaleighBossSeeTarget(RaleighBoss* self)
{
    if (self->disabled != 0) {
        return 0;
    }
    return self->bouncesLeft != 0;
}

// His tongue spin comes only in the fourth phase, and not before his first bounce.
s32 CanRaleighBossAttackTarget(RaleighBoss* self)
{
    if (self->phase != RALEIGH_PHASE_4) {
        return 0;
    }
    s32 bounces = self->bouncesLeft;
    if (bounces == RALEIGH_BOUNCES || bounces == 0) {
        return 0;
    }
    return 1;
}

// Outside the third phase each leap costs him a bounce.
void LeapRaleighBossToPathPoint(RaleighBoss* self)
{
    if (self->phase != RALEIGH_PHASE_3) {
        self->bouncesLeft = MaxInt(0, self->bouncesLeft - 1);
    }
    LeapAgentToPathPoint(self);
}

// In the third phase each new platform he lands on costs him a bounce and sinks, but for the last.
void LandRaleighBossLeap(RaleighBoss* self)
{
    if (self->phase == RALEIGH_PHASE_3 && self->state == AGENT_STATE_CHASE && FindColliderFloorContact(self, 0, NULL)) {
        PlacedObject* platform = FindNearestRaleighPlatform(self, &self->worldPos);
        if (platform != self->lastPlatform) {
            self->bouncesLeft = MaxInt(0, self->bouncesLeft - 1);
            if (self->bouncesLeft > 0) {
                StateWalker* walker = FindObjectStateWalker(platform, OBJECT_ID_NONE);
                if (walker) {
                    SetStateWalkerTarget(walker, RALEIGH_PLATFORM_SINKING);
                }
                self->lastPlatform = platform;
            }
        }
    }
    LandAgentLeap(self);
}

// Between chases he goes back to his dais. Deflated, he turns to Sly.
void UpdateRaleighBossGoal(RaleighBoss* self, s32 onEntry)
{
    switch (self->state) {
    case AGENT_STATE_RETURN:
        if (self->disabled != 0) {
            SetAgentGoalPoint(self, &self->initialPos);
        } else {
            Vec4 goal;
            GetObjectWorldPosition(self->returnObject, &goal);
            SetAgentGoalPoint(self, &goal);
        }
        break;
    case AGENT_STATE_LOSE_TARGET: {
        PlacedObject* target = self->descriptor()->selectTarget(self);
        if (target) {
            SetAgentGoalPoint(self, &target->worldPos);
        }
        break;
    }
    default:
        UpdateAgentGoal(self, onEntry);
        break;
    }
}

void UpdateRaleighBossState(RaleighBoss* self)
{
    if (self->state == AGENT_STATE_LOSE_TARGET) {
        FaceAgentTowardGoalPoint(self);
    } else {
        UpdateAgentState(self);
    }
}

void ShowRaleighBossGauge(RaleighBoss* self)
{
    if (AreMenusAndFadeClear()) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// Never ignores the platforms he stands on.
s32 TestRaleighBossIgnoresContact(RaleighBoss* self, Collider* other)
{
    PlacedObject* otherRoot = other->root;
    for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
        if (otherRoot == self->platforms[i]) {
            return 0;
        }
    }
    return TestAgentIgnoresContact(self, other);
}
