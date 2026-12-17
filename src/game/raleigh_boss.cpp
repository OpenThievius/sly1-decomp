// SPDX-License-Identifier: CC0-1.0
// Sir Raleigh's fight (RaleighBoss), a cone guard that leaps around his ring of platforms.
#include "common.h"
#include "agent_state.h"
#include "base_object.h"
#include "placed_object.h"
#include "switched_collider.h"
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

ObjectLink g_raleighBossLinks[8] = {
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD, 0x2D5, offsetof(RaleighBoss, stateGraph) }, { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD, 0x2E7, offsetof(RaleighBoss, returnObject) }, { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x2E1, offsetof(RaleighBoss, platforms[0]) }, { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x2E2, offsetof(RaleighBoss, platforms[1]) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x2E3, offsetof(RaleighBoss, platforms[2]) }, { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x2E4, offsetof(RaleighBoss, platforms[3]) }, { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x2E5, offsetof(RaleighBoss, platforms[4]) }, { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x2E6, offsetof(RaleighBoss, platforms[5]) }
};

// Sir Raleigh's counts: the hits of his power meter, his ring of platforms and the bounces of each
// chase (more when, outside RALEIGH_PHASE_3, it starts within RALEIGH_HOME_RADIUS of where he was
// placed, initialPos).
enum {
    RALEIGH_HIT_COUNT = 4,
    RALEIGH_BOUNCES = 5,
    RALEIGH_PLATFORM_COUNT = 6,
    RALEIGH_BOUNCES_FROM_HOME = 8,
};
#define RALEIGH_HOME_RADIUS 300.0f

// Sir Raleigh's init method: a cone guard that sees all around (a full turn as the near angle) as
// far as the arena reaches, starting in RALEIGH_PHASE_1.
void InitRaleighBoss(RaleighBoss* self)
{
    InitConeGuard(self);
    self->phase = RALEIGH_PHASE_1;
    self->leashHeight = 30000.0f;
    self->leashDistance = 30000000.0f;
    self->nearRange = 3000000.0f;
    self->farRange = 3000000.0f;
    self->farAngle = 0;
    self->nearAngle = TWO_PI;
}

// The file's first read-only data, for FindNearestRaleighPlatform.
extern const f32 g_platformSearchStartDistance[4] = {F32_MAX, 0.0f, 0.0f, 0.0f};

// Sir Raleigh's start method: resolves his links, makes himself the world's active follower,
// creates his phase walker, sets four phases left (the four hits of his power meter) with a flag
// table index each, and starts the cone guard.
void StartRaleighBoss(RaleighBoss* self)
{
    ResolveObjectLinks(self, ARRAY_COUNT(g_raleighBossLinks), g_raleighBossLinks);
    SetWorldActiveFollower(self->world, self);
    if (self->stateGraph) {
        self->stateWalker = CreateStateWalker(self->stateGraph, NULL, RALEIGH_PHASE_INTRO, 0);
    }
    self->phasesLeft = RALEIGH_HIT_COUNT;
    for (u32 i = 0; i < RALEIGH_HIT_COUNT; i++) {
        self->phaseFlagIndices[i] = TakeFlagTableIndex(&g_flagTable);
    }
    StartConeGuard(self);
}

// Finds which of Sir Raleigh's six platforms is nearest a point on the ground plane (xy).
PlacedObject* FindNearestRaleighPlatform(RaleighBoss* self, Vec4* point)
{
    f32 best = g_platformSearchStartDistance[0];
    PlacedObject* nearest = NULL;
    for (u32 i = 0; i < 6; i++) {
        PlacedObject* platform = self->platforms[i];
        u128 d = Vu0::Sub(Vu0::Q(platform->worldPos), Vu0::Q(*point));
        f32 dist = Vu0::ToFloat(Vu0::DotXY(d, d));
        if (dist < best) {
            best = dist;
            nearest = platform;
        }
    }
    return nearest;
}

// Sir Raleigh's enter-state method: he enters a state. Patrolling (each new chase) sends his walker
// to his phase, raises or sinks the six platforms by the phase (in phases 2 and 4 all but the one
// nearest Sly sink) and sets his bounces (outside phase 3, 8 when he starts within
// RALEIGH_HOME_RADIUS of where he was placed; else 5). A hit moves to the next phase, sets its flag
// bit and lowers his power meter; defeat raises every platform, empties the meter, marks the boss
// beaten and saves. A taunt or an attack ends the bounces.
void EnterRaleighBossState(RaleighBoss* self, s32 evt, Animation* clipOverride)
{
    PlacedObject* spared;
    s32 hit;

    switch (self->state) {
    case AGENT_STATE_PATROL:
        if (self->stateWalker) {
            SetStateWalkerTarget(self->stateWalker, self->phase);
            // Raise or sink the six platforms for the phase; where they sink, the one nearest
            // Sly stays up.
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
                StateWalker* walker = FindObjectHandle(platform, -1);
                if (walker) {
                    SetStateWalkerTarget(walker, platformState);
                }
            }
        }
        // Bounces before he gives up the chase: outside phase 3, more when he starts near where he
        // was placed (initialPos).
        if (self->phase != RALEIGH_PHASE_3) {
            u128 fromHome = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(self->initialPos));
            if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromHome, fromHome))) < RALEIGH_HOME_RADIUS) {
                self->bouncesLeft = RALEIGH_BOUNCES_FROM_HOME;
            } else {
                self->bouncesLeft = RALEIGH_BOUNCES;
            }
        } else {
            self->bouncesLeft = RALEIGH_BOUNCES;
        }
        self->lastPlatform = NULL;
        break;
    case AGENT_STATE_HURT:
        // A damaging hit with hits left (HandleAgentObjectEvent; the last is AGENT_STATE_DEFEATED
        // instead): advance the phase; the first time each hit lands, the assist level drops a step.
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
        if (!TestFlagTableBit(&g_flagTable, self->phaseFlagIndices[hit])) {
            LowerAssistForProgress(&g_assistController, NULL);
        }
        SetFlagTableBit(&g_flagTable, self->phaseFlagIndices[hit]);
        self->phasesLeft = RALEIGH_HIT_COUNT - 1 - hit;
        DecrementGaugeCount(&g_gaugeBarElement);
        break;
    case AGENT_STATE_DEFEATED:
        // Every platform rises, the meter empties and the beaten boss is saved.
        if (self->stateWalker) {
            SetStateWalkerTarget(self->stateWalker, RALEIGH_PHASE_DEFEATED);
        }
        for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
            StateWalker* walker = FindObjectHandle(self->platforms[i], -1);
            if (walker) {
                SetStateWalkerTarget(walker, RALEIGH_PLATFORM_RAISED);
            }
        }
        self->phasesLeft = 0;
        DecrementGaugeCount(&g_gaugeBarElement);
        MarkBossBeaten(1);
        StartMemoryCardSave(&g_memoryCard);
        break;
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_ATTACK:
        self->bouncesLeft = 0;
        break;
    }
    EnterAgentState(self, evt, clipOverride);
}

// Sir Raleigh's state chooser: with no bounces left he does not taunt; a taunt lasts while its clip
// plays and then gives the chase up, any other state is chosen by ChooseAgentState.
s32 ChooseRaleighBossState(RaleighBoss* self)
{
    if (self->bouncesLeft <= 0) {
        self->tauntTime = F32_MAX;
    }
    s32 state = self->state;
    if (state == AGENT_STATE_TAUNT) {
        state = (!self->statePlayer) ? AGENT_STATE_LOSE_TARGET : AGENT_STATE_TAUNT;
    } else {
        state = ChooseAgentState(self);
    }
    return state;
}

// Sir Raleigh's sight test: he sees Sly while he has bounces left, unless disabled.
s32 CanRaleighBossSeeTarget(RaleighBoss* self)
{
    if (self->disabled != 0) return 0;
    return self->bouncesLeft != 0;
}

// Sir Raleigh's attack test: he attacks (his tongue spin) only in RALEIGH_PHASE_4, and not with
// exactly RALEIGH_BOUNCES or no bounces left.
s32 CanRaleighBossAttackTarget(RaleighBoss* self)
{
    if (self->phase != RALEIGH_PHASE_4) return 0;
    // With 5 bounces to start, not before his first bounce of the chase; with 8, the refusal
    // comes at 5 left. Never once they have run out.
    s32 bounces = self->bouncesLeft;
    if (bounces == RALEIGH_BOUNCES || bounces == 0) return 0;
    return 1;
}

// Sir Raleigh's leap method: outside RALEIGH_PHASE_3 each leap to the next path point is a bounce
// (not below 0); then he leaps as every agent does.
void LeapRaleighBossToPathPoint(RaleighBoss* self)
{
    if (self->phase != RALEIGH_PHASE_3) {
        s32 bounces = self->bouncesLeft - 1;
        if (bounces <= 0) bounces = 0;
        self->bouncesLeft = bounces;
    }
    LeapAgentToPathPoint(self);
}

// Sir Raleigh's leap-landing method: in RALEIGH_PHASE_3, chasing and landed, a landing on a new
// platform is a bounce and starts that platform sinking; then the leap lands as every agent's does.
void LandRaleighBossLeap(RaleighBoss* self)
{
    if (self->phase == RALEIGH_PHASE_3 && self->state == AGENT_STATE_CHASE && FindColliderFloorContact(self, 0, NULL)) {
        PlacedObject* platform = FindNearestRaleighPlatform(self, &self->worldPos);
        if (platform != self->lastPlatform) {
            s32 bounces = self->bouncesLeft - 1;
            if (bounces <= 0) bounces = 0;
            self->bouncesLeft = bounces;
            if (bounces > 0) {
                StateWalker* walker = FindObjectHandle(platform, -1);
                if (walker) SetStateWalkerTarget(walker, RALEIGH_PLATFORM_SINKING);
                self->lastPlatform = platform;
            }
        }
    }
    LandAgentLeap(self);
}

// Sir Raleigh's goal update: returning, he heads to where he was placed (initialPos) when disabled
// or else to his return object [inference: his dais]; giving the chase up, he heads to his target;
// otherwise the agent's usual goal.
void UpdateRaleighBossGoal(RaleighBoss* self, s32 flag)
{
    Vec4U goal;
    switch (self->state) {
    case AGENT_STATE_RETURN:
        if (self->disabled != 0) {
            SetAgentGoalPoint(self, &self->initialPos);
        } else {
            GetObjectWorldPosition(self->returnObject, (Vec4*)&goal);
            SetAgentGoalPoint(self, (Vec4*)&goal);
        }
        break;
    case AGENT_STATE_LOSE_TARGET: {
        PlacedObject* target = self->descriptor()->selectTarget(self);
        if (target) SetAgentGoalPoint(self, &target->worldPos);
        break;
    }
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Sir Raleigh's state update: giving the chase up, he stands and turns toward his goal point (Sly)
// [inference: deflated, the moment the cane can hit him]; otherwise the agent's usual state update.
void UpdateRaleighBossState(RaleighBoss* self)
{
    if (self->state == AGENT_STATE_LOSE_TARGET) {
        FaceAgentTowardGoalPoint(self);
    } else {
        UpdateAgentState(self);
    }
}

// Sir Raleigh's screen-element method: his power meter, the gauge bar, shows while nothing covers
// the game, else it hides.
void ShowRaleighBossBar(void)
{
    if (AreMenusAndFadeClear()) {
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    } else {
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
    }
}

// Sir Raleigh's contact filter: 0 (never ignored) when the probe belongs to one of his six
// platforms, else the agent's usual test (TestAgentIgnoresContact).
s32 TestRaleighBossIgnoresContactExceptPlatforms(RaleighBoss* self, Collider* probe)
{
    PlacedObject* probeRoot = probe->root;
    for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
        if (probeRoot == self->platforms[i]) return 0;
    }
    return TestAgentIgnoresContact(self, probe);
}
