// SPDX-License-Identifier: CC0-1.0
// The file from 0x1CB5B8 to 0x1CC410 (its .rodata from 0x24DA94, its .data from 0x274D08): the
// guard squad (class 0x89, GuardSquad), the group of guards that shares one alert. It creates the
// squad, keeps its member and search spot lists, groups the patrol stops its members reach, picks
// its state (calm, searching, alerted) from whether any member sees the target, and sends the
// members to their search spots. Its end is agent.cpp's end before this cut (layout/us/files.tsv).
// Retail shows no file edge between the guards and their squad: the .rodata and .data of
// agent.cpp and this file run on with no padding of a file's own and neither has a static
// initializer, so the two could have been one file; the cut is by role, and it is a choice
// (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). The agent's last data
// (PickAgentSecondaryTarget's FLT_MAX at 0x24DA90, DeliverAgentAttackHits' g_agentHitMaxSpeed) is
// read before 0x1CB328 and this file's first (g_guardSearchTimeRange) from 0x1CBEE8, so the cut
// could lie at any function start from 0x1CB328 to 0x1CBEE8; it is at 0x1CB5B8, CreateGuardSquad,
// where the class 0x08 methods end and the class 0x89 ones begin (matching/config/us/methods.tsv).
// Its .data does not start on 16, so it holds nothing aligned further than 8: the search radius
// scale, a range read as two floats, is four floats here (retail's label is 16 bytes). Its name is
// ours, after the class. Written for this project from what retail's code does.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "agent_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "globals.h"
#include "guard_squad.h"
#include "state_trigger.h"
#include "patrol_stop.h"
#include "functions/guard_squad.h"
#include "functions/base_object.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/oscillator.h"
#include "functions/sound_system.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/patrol_stop.h"
#include "functions/pose_source.h"
#include "functions/world.h"
#include "functions/placed_object.h"
#include "math_constants.h"

// What GatherAnimationEventObjects hands back for one agent: the objects and their count.
struct GatheredPatrolStops {
    s32 count;
    PatrolStop** items;
};

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// The file's .data: the random ranges SetGuardSquadState and AssignGuardSquadSearchSpots draw from.
f32 g_guardSearchTimeRange[2] = { 0.0f, 4.0f };
f32 g_guardAlertReactDelayRange[2] = { 0.0f, 1.5f };
f32 g_guardLoseTargetDelayRange[2] = { 0.0f, 0.3f };
float g_guardSquadSearchSpacing[2] = {700.0f, 0.0f};
float g_guardSquadSearchAngleJitter[2] = {-0.200000003f, 0.200000003f};
f32 g_guardSquadSearchRadiusScale[4] = { 0.800000012f, 1.20000005f, 0.0f, 0.0f };

// The sound a squad of flashlight guards plays as it goes from calm to alerted [inference: the
// whistle players hear when a flashlight guard spots Sly], and the sound level it holds while
// alerted: the top level (sound_level.h), as a sounding alarm's [inference: the alert music].
#define GUARD_SQUAD_SOUND_SPOTTED 0x3F
#define GUARD_SQUAD_ALERT_SOUND_LEVEL 0x6B

// The most members, member ids, search spots and search spot ids a squad lists.
enum { GUARD_SQUAD_LIST_CAPACITY = 16 };

// Creates a guard squad record (class 0x89) and queues GroupGuardSquadPatrolStops on it;
// StartAgent calls it.
GuardSquad* CreateGuardSquad(void* world)
{
    GuardSquad* squad = (GuardSquad*)CreateTypedRecord(CLASS_GUARD_SQUAD, world, NULL, 0x436, -1);
    AppendQueuedCall(g_currentWorld, (void*)GroupGuardSquadPatrolStops, squad, 0, 0);
    return squad;
}

// The squad's init method: base init, and no patrol stop group waited for (waitingStopGroupId -1).
void InitGuardSquad(GuardSquad* self)
{
    InitObject(self);
    self->waitingStopGroupId = -1;
}

// Adds a guard to the squad's list of at most 16; the first one makes the squad calm.
void AddGuardSquadMember(GuardSquad* self, Agent* member)
{
    u32 n;

    if (self->members.count == 0) {
        SetGuardSquadState(self, AGENT_SQUAD_STATE_CALM);
    }
    n = self->members.count;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->members.found[n] = member;
        self->members.count = n + 1;
    }
}

// Script built-in: adds a member's id for ResolveGuardSquadIds, while there are fewer than 16.
void AddGuardSquadMemberId(GuardSquad* self, s32 id)
{
    u32 n = self->members.wantedCount;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->members.wanted[n] = id;
        self->members.wantedCount = n + 1;
    }
}

// Script built-in: adds a search spot object's id for ResolveGuardSquadIds, while there are fewer
// than 16.
void AddGuardSquadSearchSpotId(GuardSquad* self, s32 id)
{
    u32 n = self->searchSpots.wantedCount;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->searchSpots.wanted[n] = id;
        self->searchSpots.wantedCount = n + 1;
    }
}

// Removes a guard from the squad's member list, closing the gap; the squad is empty when none
// are left.
void RemoveGuardSquadMember(GuardSquad* self, Agent* member)
{
    s32 i;
    for (i = 0; i < self->members.count; i++) {
        if (self->members.found[i] == member) break;
    }
    if (i >= self->members.count) return;
    s32 left = self->members.count - 1;
    self->members.count = left;
    Agent** slot = &self->members.found[i];
    CopyMemory(slot, slot + 1, (left - i) * sizeof(*slot));
    if (self->members.count <= 0) {
        SetGuardSquadState(self, AGENT_SQUAD_STATE_EMPTY);
    }
}

// Resolves the squad's lists of wanted ids: each member found is added (up to 16) and told its
// squad, then each search spot object found is added (up to 16).
void ResolveGuardSquadIds(GuardSquad* self)
{
    for (s32 i = 0; i < self->members.wantedCount; i++) {
        Agent* member = (Agent*)FindNearestObjectById(g_currentWorld, self->members.wanted[i], self);
        if (member != NULL) {
            s32 n = self->members.count;
            if ((u32)n < GUARD_SQUAD_LIST_CAPACITY) {
                self->members.found[n] = member;
                self->members.count = n + 1;
                member->squad = self;
            }
        }
    }
    for (s32 i = 0; i < self->searchSpots.wantedCount; i++) {
        Agent* spot = (Agent*)FindNearestObjectById(g_currentWorld, self->searchSpots.wanted[i], self);
        if (spot != NULL) {
            s32 n = self->searchSpots.count;
            if ((u32)n < GUARD_SQUAD_LIST_CAPACITY) {
                self->searchSpots.found[n] = spot;
                self->searchSpots.count = n + 1;
            }
        }
    }
}

// Queued by CreateGuardSquad, so only for the one-guard squads StartAgent makes for a guard without
// one (a level's squads take their members in ResolveGuardSquadIds at post-load, before any
// StartAgent, and queue nothing):
// groups the patrol stops the members' patrol clips reach. Each stop not yet grouped gets a new
// group the squad owns, and the later members' stops with the same groupId join it (whatever group
// they had).
void GroupGuardSquadPatrolStops(GuardSquad* self)
{
    GatheredPatrolStops* gathered;
    s32 i;
    s32 j;
    s32 k;
    s32 m;

    // Each member's patrol objects, gathered for the time of the grouping.
    PushBackMemoryMark();
    gathered = (GatheredPatrolStops*)AllocateZeroedBackMemory(self->members.count * sizeof(*gathered));
    for (i = 0; i < self->members.count; i++) {
        Agent* agent = self->members.found[i];
        if (agent->patrolClip != NULL) {
            GatherAnimationEventObjects(agent->patrolClip, agent, &gathered[i].count, (BaseObject***)&gathered[i].items);
        }
    }
    for (i = 0; i < self->members.count; i++) {
        GatheredPatrolStops* own = &gathered[i];
        for (j = 0; j < own->count; j++) {
            PatrolStop* node = own->items[j];
            if (node->group == NULL) {
                node->group = CreatePatrolStopGroup();
                node->group->owner = self;
                AddPatrolStopToGroup(node->group, node);
                if (node->groupId != -1) {
                    for (k = i + 1; k < self->members.count; k++) {
                        GatheredPatrolStops* later = &gathered[k];
                        for (m = 0; m < later->count; m++) {
                            PatrolStop* item = later->items[m];
                            if (item->groupId == node->groupId) {
                                item->group = node->group;
                                AddPatrolStopToGroup(node->group, item);
                            }
                        }
                    }
                }
            }
        }
    }
    PopBackMemoryMark();
}

// Queues UpdateGuardSquad on the world, unless the squad is empty or already queued (until the
// update runs); UpdateAgent calls it.
void QueueGuardSquadUpdate(GuardSquad* self)
{
    if (self->state == AGENT_SQUAD_STATE_EMPTY) {
        return;
    }
    if (self->queued != 0) {
        return;
    }
    self->queued = 1;
    AppendQueuedCall(g_currentWorld, (void*)UpdateGuardSquad, self, -1, 0);
}

// The target (selectTarget) of the squad's first member.
void* GetGuardSquadTarget(GuardSquad* self)
{
    Agent* first = self->members.found[0];
    return first->desc08()->selectTarget(first);
}

// The squad's queued update: unless the squad is empty, records whether any member sees the
// target and changes state until ChooseGuardSquadState keeps the current one.
void UpdateGuardSquad(GuardSquad* self)
{
    s32 next;

    self->queued = 0;
    if (self->state != AGENT_SQUAD_STATE_EMPTY) {
        self->targetSeen = DoesAnyGuardSquadMemberSeeTarget(self);
        for (;;) {
            next = ChooseGuardSquadState(self);
            if (next == self->state) {
                break;
            }
            SetGuardSquadState(self, next);
        }
    }
}

// Chooses the squad's next state from whether any member sees the target: calm goes to alerted
// when one does (with the spotted sound when every member is a flashlight guard), searching to
// alerted when one does or to calm when the members are done searching, and alerted back to
// searching when none does. A squad with a member that keeps the agent's answer to the search poll
// (AnswerAgentSearchPoll, AGENT_SEARCH_OVER_NOW: the cone guards) goes from searching to calm in the
// same UpdateGuardSquad, so it never searches.
s32 ChooseGuardSquadState(GuardSquad* self)
{
    s32 state = self->state;
    s32 i;

    switch (state) {
    case AGENT_SQUAD_STATE_CALM:
        // Calm: alerted when a member sees the target, with the spotted sound when every member is
        // a flashlight guard (class 0x09).
        if (self->targetSeen != 0) {
            for (i = 0; i < self->members.count; i++) {
                if (IsObjectOfKind(self->members.found[i], CLASS_FLASHLIGHT_AGENT) == 0) {
                    break;
                }
            }
            if (i >= self->members.count) {
                StartSoundEffect(GUARD_SQUAD_SOUND_SPOTTED, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            }
            state = AGENT_SQUAD_STATE_ALERTED;
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        if (self->targetSeen != 0) {
            state = AGENT_SQUAD_STATE_ALERTED;
        } else if (AreGuardSquadMembersDoneSearching(self) != 0) {
            state = AGENT_SQUAD_STATE_CALM;
        }
        break;
    case AGENT_SQUAD_STATE_ALERTED:
        if (self->targetSeen == 0) {
            state = AGENT_SQUAD_STATE_SEARCHING;
        }
        break;
    }
    return state;
}

// True when some member sees the target (slot canSeeTarget); the squad then also records where
// the target is.
s32 DoesAnyGuardSquadMemberSeeTarget(GuardSquad* self)
{
    s32 i;
    for (i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        if (member->desc08()->canSeeTarget(member) != 0) {
            break;
        }
    }
    if (i >= self->members.count) {
        return 0;
    }
    PlacedObject* target = (PlacedObject*)GetGuardSquadTarget(self);
    if (target != NULL) {
        self->lastSeenTargetPos = target->worldPos;
    }
    return 1;
}

// Whether the search is over: asks every member (slot answerSearchPoll). Any AGENT_SEARCH_OVER_NOW
// ends it at once; otherwise it is over unless some member is still searching.
s32 AreGuardSquadMembersDoneSearching(GuardSquad* self)
{
    s32 result = 1;
    for (s32 i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        s32 answer = member->desc08()->answerSearchPoll(member);
        switch (answer) {
        case AGENT_SEARCH_DONE: break;
        case AGENT_SEARCH_GOING_ON: result = 0; break;
        case AGENT_SEARCH_OVER_NOW: return 1;
        }
    }
    return result;
}

// Adds an alarm to the squad's list of at most 4 unless it is already in it.
void AddGuardSquadAlarm(GuardSquad* self, Alarm* alarm)
{
    for (s32 i = 0; i < self->alarmCount; i++)
        if (alarm == self->alarms[i]) return;
    s32 n = self->alarmCount;
    if ((u32)n < 4) {
        self->alarms[n] = alarm;
        self->alarmCount = n + 1;
    }
}

// Passes a message to each of the squad's alarms: SetGuardSquadState sounds them on entering the
// alert, silences them (idle) on calm and disables them on empty, when every guard is gone.
void SetGuardSquadAlarmStates(GuardSquad* self, s32 mode)
{
    for (s32 i = 0; i < self->alarmCount; i++) {
        SetAlarmStateFromMessage(self->alarms[i], mode);
    }
}

// Changes the squad's state. Leaving the alert removes its sound level and gives each member a
// random lose-target time; leaving the search gives each a random search end time. Entering the
// alert pushes the alert sound level, sounds the squad's alarms and sets the members'
// alertReactTime; entering the search assigns the members' search spots, and calm and empty
// silence and disable the alarms.
void SetGuardSquadState(GuardSquad* self, s32 newState)
{
    if (self->state == newState)
        return;
    // Leaving the alert ends its sound level and gives each member a random delay before it loses
    // the target; leaving the search a random time before it gives the search up.
    switch (self->state) {
    case AGENT_SQUAD_STATE_ALERTED:
        RemoveSoundLevelAndRecompute(self->alertSoundLevel);
        self->alertSoundLevel = NULL;
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 delay = RandomFloatInRange(g_guardLoseTargetDelayRange[0], g_guardLoseTargetDelayRange[1]);
            member->loseTargetTime = g_gameClock.time + delay;
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        for (s32 i = 0; i < self->members.count; i++) {
            f32 duration = RandomFloatInRange(g_guardSearchTimeRange[0], g_guardSearchTimeRange[1]);
            self->members.found[i]->searchEndTime = g_gameClock.time + duration;
        }
        break;
    }
    // Entering the alert pushes its sound level and sounds the alarms; a member that sees the
    // target reacts at once, the others after a random delay. Entering the search hands out the
    // search spots.
    switch (newState) {
    case AGENT_SQUAD_STATE_ALERTED:
        self->alertSoundLevel = PushSoundLevel(GUARD_SQUAD_ALERT_SOUND_LEVEL);
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_SOUND);
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            if (member->desc08()->canSeeTarget(member) != 0) {
                member->alertReactTime = g_gameClock.time;
            } else {
                f32 delay = RandomFloatInRange(g_guardAlertReactDelayRange[0], g_guardAlertReactDelayRange[1]);
                member->alertReactTime = g_gameClock.time + delay;
            }
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        AssignGuardSquadSearchSpots(self);
        break;
    case AGENT_SQUAD_STATE_CALM:
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_SILENCE);
        break;
    case AGENT_SQUAD_STATE_EMPTY:
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_DISABLE);
        break;
    }
    self->state = newState;
    self->stateSince = g_gameClock.time;
}

// The smaller of two counts.
static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// Run on entering the search: sends the members to search spots. Each of the first members, as
// many as there are spot objects, takes the free spot nearest where the target was last seen
// (marked taken in a zeroed back-memory array) and faces along the spot's x axis; the rest stand
// at random on a ring around that point.
void AssignGuardSquadSearchSpots(GuardSquad* self)
{
    Vec4 offset;
    Mat3 rot;
    Vec4 pos;
    s32 i = 0;
    PushBackMemoryMark();
    s32* taken = (s32*)AllocateZeroedBackMemory(self->searchSpots.count * sizeof(s32));
    while (i < MinOfCounts(self->members.count, self->searchSpots.count)) {
        Agent* member = self->members.found[i];
        s32 best = -1;
        f32 bestDist = F32_MAX;
        for (s32 j = 0; j < self->searchSpots.count; j++) {
            if (taken[j] == 0) {
                GetObjectWorldPosition(self->searchSpots.found[j], &pos);
                f32 dist = Vu0::Distance(self->lastSeenTargetPos, pos);
                if (dist < bestDist) {
                    bestDist = dist;
                    best = j;
                }
            }
        }
        taken[best] = 1;
        Agent* spotObject = self->searchSpots.found[best];
        i++;
        GetObjectWorldPosition(spotObject, &member->searchSpot);
        GetObjectWorldRotation(spotObject, &rot);
        member->searchHeading = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    }
    PopBackMemoryMark();
    // Members left over without a spot stand on a ring around where the target was last seen,
    // spread evenly (one step of 2 pi / members apart) from the target's direction of travel with
    // some jitter; the ring's circumference is the squad's size times g_guardSquadSearchSpacing,
    // so its radius is that over 2 pi, scaled at random.
    if (i != self->members.count) {
        f32 memberCount = (f32)self->members.count;
        f32 radius = memberCount * g_guardSquadSearchSpacing[0] * 0.15915494f;  // 1 / (2 pi)
        f32 step = TWO_PI / memberCount;
        PlacedObject* target = (PlacedObject*)GetGuardSquadTarget(self);
        f32 heading;
        if (target != NULL) {
            heading = ArctangentOfRatio(target->velocity.y, target->velocity.x);
        } else {
            heading = 0.0f;
        }
        for (; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 jitter = RandomFloatInRange(g_guardSquadSearchAngleJitter[0], g_guardSquadSearchAngleJitter[1]);
            f32 angle = WrapAngle(heading + jitter * step);
            f32 radiusScale = RandomFloatInRange(g_guardSquadSearchRadiusScale[0], g_guardSquadSearchRadiusScale[1]);
            ComputePolarOffset((Vec3*)&offset, angle, radiusScale * radius, 0.0f);
            u128 spot = Vu0::Add(Vu0::Q(self->lastSeenTargetPos), Vu0::Q(offset));
            member->searchHeading = angle;
            Vu0::Q(member->searchSpot) = spot;
            heading = WrapAngle(heading + step);
        }
    }
}

LINKER_REMNANT(func_001CC3F8);
