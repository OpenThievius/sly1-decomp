// SPDX-License-Identifier: CC0-1.0
// The guard squad, a group of guards that share one alert: its members, search spots and alarms, its state,
// which follows from whether any member sees the target, and what a change of it does to the members.
#include "common.h"
#include "vu0.h"
#include "class_id.h"
#include "game_clock.h"
#include "agent_state.h"
#include "base_object.h"
#include "placed_object.h"
#include "agent.h"
#include "level_data_ids.h"
#include "guard_squad.h"
#include "alarm.h"
#include "patrol_stop.h"
#include "gathered_objects.h"
#include "heading_direction.h"
#include "object_finder.h"
#include "value_range.h"
#include "functions/guard_squad.h"
#include "functions/base_object.h"
#include "functions/object_finder.h"
#include "functions/heap.h"
#include "functions/transform_object.h"
#include "functions/sound_system.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/patrol_stop.h"
#include "functions/object_loading.h"
#include "functions/world.h"
#include "functions/alarm.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "sound_level.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

ValueRange g_guardSearchTimeRange = { 0.0f, 4.0f };         // how long a guard searches on after its squad calms down
ValueRange g_guardAlertReactDelayRange = { 0.0f, 1.5f };    // how late a guard that sees nothing reacts to an alert
ValueRange g_guardLoseTargetDelayRange = { 0.0f, 0.3f };    // how long a guard goes on chasing after the alert ends
f32 g_guardSquadSearchSpacing[] = { 700.0f, 0.0f };         // between guards on their search ring; the second is unused
ValueRange g_guardSquadSearchAngleJitter = { -0.2f, 0.2f }; // a share of the angle between two of them
ValueRange g_guardSquadSearchRadiusScale[] = { { 0.8f, 1.2f }, { 0.0f, 0.0f } }; // the second is unused

// Creates a squad for a guard that the level puts in none.
GuardSquad* CreateGuardSquad(World* world)
{
    GuardSquad* squad = (GuardSquad*)CreateObject(CLASS_GUARD_SQUAD, world, NULL, GUARD_SQUAD_ID, SCRIPT_ENTRY_NONE);
    AppendQueuedCall(g_currentWorld, (QueuedCallFn)GroupGuardSquadPatrolStops, squad, 0, 0);
    return squad;
}

void InitGuardSquad(GuardSquad* self)
{
    InitObject(self);
    self->waitingStopGroupId = OBJECT_ID_NONE;
}

void AddGuardSquadMember(GuardSquad* self, Agent* member)
{
    if (self->members.count == 0) {
        SetGuardSquadState(self, GUARD_SQUAD_STATE_CALM);
    }
    if (self->members.count < ARRAY_COUNT(self->members.found)) {
        self->members.found[self->members.count++] = member;
    }
}

void AddGuardSquadMemberId(GuardSquad* self, s32 id)
{
    if (self->members.idCount < ARRAY_COUNT(self->members.ids)) {
        self->members.ids[self->members.idCount++] = id;
    }
}

void AddGuardSquadSearchSpotId(GuardSquad* self, s32 id)
{
    if (self->searchSpots.idCount < ARRAY_COUNT(self->searchSpots.ids)) {
        self->searchSpots.ids[self->searchSpots.idCount++] = id;
    }
}

void RemoveGuardSquadMember(GuardSquad* self, Agent* member)
{
    s32 i;
    for (i = 0; i < self->members.count; i++) {
        if (self->members.found[i] == member) {
            break;
        }
    }
    if (i >= self->members.count) {
        return;
    }
    self->members.count--;
    Agent** slot = &self->members.found[i];
    CopyMemory(slot, slot + 1, (self->members.count - i) * sizeof(*slot));
    if (self->members.count <= 0) {
        SetGuardSquadState(self, GUARD_SQUAD_STATE_EMPTY);
    }
}

// Finds the members and search spots the level names by id.
void ResolveGuardSquadIds(GuardSquad* self)
{
    for (s32 i = 0; i < self->members.idCount; i++) {
        Agent* member = (Agent*)FindNearestObjectById(g_currentWorld, self->members.ids[i], self);
        if (member && self->members.count < ARRAY_COUNT(self->members.found)) {
            self->members.found[self->members.count++] = member;
            member->squad = self;
        }
    }
    for (s32 i = 0; i < self->searchSpots.idCount; i++) {
        PlacedObject* spot = (PlacedObject*)FindNearestObjectById(g_currentWorld, self->searchSpots.ids[i], self);
        if (spot && self->searchSpots.count < ARRAY_COUNT(self->searchSpots.found)) {
            self->searchSpots.found[self->searchSpots.count++] = spot;
        }
    }
}

// Puts every stop of a later member (from own + 1 on) with the groupId of the given stop in that stop's group.
static inline void JoinLaterPatrolStops(GuardSquad* self, GatheredPatrolStops* gathered, s32 own, PatrolStop* stop)
{
    for (s32 i = own + 1; i < self->members.count; i++) {
        GatheredPatrolStops* member = &gathered[i];
        for (s32 j = 0; j < member->count; j++) {
            PatrolStop* other = member->stops[j];
            if (other->groupId == stop->groupId) {
                other->group = stop->group;
                AddPatrolStopToGroup(stop->group, other);
            }
        }
    }
}

// Puts the stops of the members' patrols in groups: a stop and those of the later members with the same groupId
// in one, and each stop without a groupId in one of its own.
void GroupGuardSquadPatrolStops(GuardSquad* self)
{
    s32 i;
    PushBackMemoryMark();
    GatheredPatrolStops* gathered = (GatheredPatrolStops*)AllocateZeroedBackMemory(self->members.count * sizeof(*gathered));
    for (i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        if (member->patrolClip) {
            GatherAnimationEventObjects(member->patrolClip, member, &gathered[i].count, (BaseObject***)&gathered[i].stops);
        }
    }
    for (i = 0; i < self->members.count; i++) {
        GatheredPatrolStops* own = &gathered[i];
        for (s32 j = 0; j < own->count; j++) {
            PatrolStop* stop = own->stops[j];
            if (stop->group) {
                continue;
            }
            stop->group = CreatePatrolStopGroup();
            stop->group->owner = self;
            AddPatrolStopToGroup(stop->group, stop);
            if (stop->groupId != OBJECT_ID_NONE) {
                JoinLaterPatrolStops(self, gathered, i, stop);
            }
        }
    }
    PopBackMemoryMark();
}

// Queues the squad's update, once a frame, to run after its members' own (UpdateAgent).
void QueueGuardSquadUpdate(GuardSquad* self)
{
    if (self->state == GUARD_SQUAD_STATE_EMPTY || self->updateQueued != 0) {
        return;
    }
    self->updateQueued = 1;
    AppendQueuedCall(g_currentWorld, (QueuedCallFn)UpdateGuardSquad, self, -1, 0);
}

// Returns whom the squad is after, by its first member. The squad must have members.
PlacedObject* GetGuardSquadTarget(GuardSquad* self)
{
    Agent* first = self->members.found[0];
    return first->descriptor()->selectTarget(first);
}

void UpdateGuardSquad(GuardSquad* self)
{
    self->updateQueued = 0;
    if (self->state == GUARD_SQUAD_STATE_EMPTY) {
        return;
    }
    self->targetSeen = DoesAnyGuardSquadMemberSeeTarget(self);
    s32 next;
    while ((next = ChooseGuardSquadState(self)) != self->state) {
        SetGuardSquadState(self, next);
    }
}

// Chooses the squad's next state from the one it is in and whether a member sees the target. A squad of
// flashlight guards whistles when it is alerted out of its calm.
s32 ChooseGuardSquadState(GuardSquad* self)
{
    s32 state = self->state;
    switch (state) {
    case GUARD_SQUAD_STATE_CALM:
        if (self->targetSeen != 0) {
            s32 i = 0;
            while (i < self->members.count && IsObjectOfKind(self->members.found[i], CLASS_FLASHLIGHT_GUARD)) {
                i++;
            }
            if (i >= self->members.count) { // all are flashlight guards
                PlaySoundEffect(SOUND_EFFECT_GUARD_WHISTLE);
            }
            state = GUARD_SQUAD_STATE_ALERTED;
        }
        break;
    case GUARD_SQUAD_STATE_SEARCHING:
        if (self->targetSeen != 0) {
            state = GUARD_SQUAD_STATE_ALERTED;
        } else if (AreGuardSquadMembersDoneSearching(self)) {
            state = GUARD_SQUAD_STATE_CALM;
        }
        break;
    case GUARD_SQUAD_STATE_ALERTED:
        if (self->targetSeen == 0) {
            state = GUARD_SQUAD_STATE_SEARCHING;
        }
        break;
    }
    return state;
}

// Whether any member sees the target. If one does, notes where the target is.
s32 DoesAnyGuardSquadMemberSeeTarget(GuardSquad* self)
{
    s32 i;
    for (i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        if (member->descriptor()->canSeeTarget(member)) {
            break;
        }
    }
    if (i >= self->members.count) {
        return 0;
    }
    PlacedObject* target = GetGuardSquadTarget(self);
    if (target) {
        self->lastSeenTargetPos = target->worldPos;
    }
    return 1;
}

s32 AreGuardSquadMembersDoneSearching(GuardSquad* self)
{
    s32 result = 1;
    for (s32 i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        switch (member->descriptor()->answerSearchPoll(member)) {
        case AGENT_SEARCH_DONE:
            break;
        case AGENT_SEARCH_GOING_ON:
            result = 0;
            break;
        case AGENT_SEARCH_OVER_NOW:
            return 1;
        }
    }
    return result;
}

void AddGuardSquadAlarm(GuardSquad* self, Alarm* alarm)
{
    for (s32 i = 0; i < self->alarmCount; i++) {
        if (alarm == self->alarms[i]) {
            return;
        }
    }
    if (self->alarmCount < ARRAY_COUNT(self->alarms)) {
        self->alarms[self->alarmCount++] = alarm;
    }
}

void SetGuardSquadAlarmStates(GuardSquad* self, s32 message)
{
    for (s32 i = 0; i < self->alarmCount; i++) {
        SetAlarmStateFromMessage(self->alarms[i], message);
    }
}

// Changes the squad's state, with its music and alarms, and sets when each member reacts to the change.
void SetGuardSquadState(GuardSquad* self, s32 newState)
{
    if (self->state == newState) {
        return;
    }
    switch (self->state) {
    case GUARD_SQUAD_STATE_ALERTED:
        ReleaseSoundLevelGradually(self->alertSoundLevel);
        self->alertSoundLevel = NULL;
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            member->loseTargetTime = g_gameClock.time + g_guardLoseTargetDelayRange.Random();
        }
        break;
    case GUARD_SQUAD_STATE_SEARCHING:
        for (s32 i = 0; i < self->members.count; i++) {
            self->members.found[i]->searchEndTime = g_gameClock.time + g_guardSearchTimeRange.Random();
        }
        break;
    }
    switch (newState) {
    case GUARD_SQUAD_STATE_ALERTED:
        self->alertSoundLevel = PushSoundLevel(SOUND_LEVEL_MAX);
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_SOUND);
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            if (member->descriptor()->canSeeTarget(member) != 0) {
                member->alertReactTime = g_gameClock.time;
            } else {
                member->alertReactTime = g_gameClock.time + g_guardAlertReactDelayRange.Random();
            }
        }
        break;
    case GUARD_SQUAD_STATE_SEARCHING:
        AssignGuardSquadSearchSpots(self);
        break;
    case GUARD_SQUAD_STATE_CALM:
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_SILENCE);
        break;
    case GUARD_SQUAD_STATE_EMPTY:
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_DISABLE);
        break;
    }
    self->state = newState;
    self->stateTime = g_gameClock.time;
}

// Returns the index of the search spot nearest to where the target was last seen, of those not taken, or -1.
static inline s32 FindNearestFreeSpot(GuardSquad* self, s32* taken)
{
    s32 best = -1;
    f32 bestDist = F32_MAX;
    for (s32 i = 0; i < self->searchSpots.count; i++) {
        if (taken[i] == 0) {
            Vec4 pos;
            GetObjectWorldPosition(self->searchSpots.found[i], &pos);
            f32 dist = Vu0::Distance(self->lastSeenTargetPos, pos);
            if (dist < bestDist) {
                bestDist = dist;
                best = i;
            }
        }
    }
    return best;
}

// Sends the members to search around where the target was last seen: to the nearest search spots, one each,
// and those left over to a ring around the place, the first of them ahead of the target.
void AssignGuardSquadSearchSpots(GuardSquad* self)
{
    Vec4 offset;
    Mat3 rot;
    s32 i;
    PushBackMemoryMark();
    s32* taken = (s32*)AllocateZeroedBackMemory(self->searchSpots.count * sizeof(s32));
    for (i = 0; i < MinInt(self->members.count, self->searchSpots.count); i++) {
        Agent* member = self->members.found[i];
        s32 best = FindNearestFreeSpot(self, taken);
        taken[best] = 1;
        PlacedObject* spot = self->searchSpots.found[best];
        GetObjectWorldPosition(spot, &member->searchSpot);
        GetObjectWorldRotation(spot, &rot);
        member->searchHeading = GetRotationHeading(rot);
    }
    PopBackMemoryMark();
    if (i != self->members.count) {
        f32 radius = self->members.count * g_guardSquadSearchSpacing[0] * (1.0f / TWO_PI);
        f32 step = TWO_PI / self->members.count;
        PlacedObject* target = GetGuardSquadTarget(self);
        f32 heading = target ? ArctangentOfRatio(target->velocity.y, target->velocity.x) : 0.0f;
        for (; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 angle = WrapAngle(heading + g_guardSquadSearchAngleJitter.Random() * step);
            ComputePolarOffset(&offset, angle, g_guardSquadSearchRadiusScale[0].Random() * radius, 0.0f);
            Vu0::Q(member->searchSpot) = Vu0::Add(Vu0::Q(self->lastSeenTargetPos), Vu0::Q(offset));
            member->searchHeading = angle;
            heading = WrapAngle(heading + step);
        }
    }
}
