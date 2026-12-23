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
#include "controllable.h"
#include "guard_squad.h"
#include "alarm.h"
#include "patrol_stop.h"
#include "gathered_objects.h"
#include "object_finder.h"
#include "value_range.h"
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
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "sound_level.h"

ValueRange g_guardSearchTimeRange = { 0.0f, 4.0f };         // how long a guard searches on after its squad has calmed down
ValueRange g_guardAlertReactDelayRange = { 0.0f, 1.5f };    // how long a guard that sees nothing takes to react to an alert
ValueRange g_guardLoseTargetDelayRange = { 0.0f, 0.3f };    // how long a guard goes on chasing after the alert ends
f32 g_guardSquadSearchSpacing[] = { 700.0f, 0.0f };         // between the guards on the ring they search; the second is unused
ValueRange g_guardSquadSearchAngleJitter = { -0.2f, 0.2f }; // a share of the angle between two of them
ValueRange g_guardSquadSearchRadiusScale[] = { { 0.8f, 1.2f }, { 0.0f, 0.0f } }; // the second is unused

// The whistle of a guard that has spotted Sly.
#define GUARD_SQUAD_SOUND_SPOTTED 0x3F
// The level of the music that plays during an alert.
#define GUARD_SQUAD_ALERT_SOUND_LEVEL SOUND_LEVEL_MAX

// Creates a squad for a guard that the level puts in none.
GuardSquad* CreateGuardSquad(void* world)
{
    GuardSquad* squad = (GuardSquad*)CreateObject(CLASS_GUARD_SQUAD, world, NULL, GUARD_SQUAD_ID, OBJECT_ID_NONE);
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
    u32 n = self->members.count;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->members.found[n] = member;
        self->members.count = n + 1;
    }
}

void AddGuardSquadMemberId(GuardSquad* self, s32 id)
{
    u32 n = self->members.idCount;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->members.ids[n] = id;
        self->members.idCount = n + 1;
    }
}

void AddGuardSquadSearchSpotId(GuardSquad* self, s32 id)
{
    u32 n = self->searchSpots.idCount;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->searchSpots.ids[n] = id;
        self->searchSpots.idCount = n + 1;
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
    s32 left = self->members.count - 1;
    self->members.count = left;
    Agent** slot = &self->members.found[i];
    CopyMemory(slot, slot + 1, (left - i) * sizeof(*slot));
    if (self->members.count <= 0) {
        SetGuardSquadState(self, GUARD_SQUAD_STATE_EMPTY);
    }
}

// Finds the members and search spots the level names by id.
void ResolveGuardSquadIds(GuardSquad* self)
{
    for (s32 i = 0; i < self->members.idCount; i++) {
        Agent* member = (Agent*)FindNearestObjectById(g_currentWorld, self->members.ids[i], self);
        if (member) {
            s32 n = self->members.count;
            if ((u32)n < GUARD_SQUAD_LIST_CAPACITY) {
                self->members.found[n] = member;
                self->members.count = n + 1;
                member->squad = self;
            }
        }
    }
    for (s32 i = 0; i < self->searchSpots.idCount; i++) {
        PlacedObject* spot = (PlacedObject*)FindNearestObjectById(g_currentWorld, self->searchSpots.ids[i], self);
        if (spot) {
            s32 n = self->searchSpots.count;
            if ((u32)n < GUARD_SQUAD_LIST_CAPACITY) {
                self->searchSpots.found[n] = spot;
                self->searchSpots.count = n + 1;
            }
        }
    }
}

// Puts the stops of the members' patrols in groups: the stops of all members with the same groupId in one,
// and each stop without a groupId in one of its own.
void GroupGuardSquadPatrolStops(GuardSquad* self)
{
    GatheredPatrolStops* gathered;
    s32 i;
    s32 j;
    s32 k;
    s32 m;

    PushBackMemoryMark();
    gathered = (GatheredPatrolStops*)AllocateZeroedBackMemory(self->members.count * sizeof(*gathered));
    for (i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        if (member->patrolClip) {
            GatherAnimationEventObjects(member->patrolClip, member, &gathered[i].count, (BaseObject***)&gathered[i].stops);
        }
    }
    for (i = 0; i < self->members.count; i++) {
        GatheredPatrolStops* own = &gathered[i];
        for (j = 0; j < own->count; j++) {
            PatrolStop* stop = own->stops[j];
            if (!stop->group) {
                stop->group = CreatePatrolStopGroup();
                stop->group->owner = self;
                AddPatrolStopToGroup(stop->group, stop);
                if (stop->groupId != OBJECT_ID_NONE) {
                    for (k = i + 1; k < self->members.count; k++) {
                        GatheredPatrolStops* later = &gathered[k];
                        for (m = 0; m < later->count; m++) {
                            PatrolStop* other = later->stops[m];
                            if (other->groupId == stop->groupId) {
                                other->group = stop->group;
                                AddPatrolStopToGroup(stop->group, other);
                            }
                        }
                    }
                }
            }
        }
    }
    PopBackMemoryMark();
}

// Queues the squad's update, once a frame, to run after its members' own (UpdateAgent).
void QueueGuardSquadUpdate(GuardSquad* self)
{
    if (self->state == GUARD_SQUAD_STATE_EMPTY) {
        return;
    }
    if (self->updateQueued != 0) {
        return;
    }
    self->updateQueued = 1;
    AppendQueuedCall(g_currentWorld, (QueuedCallFn)UpdateGuardSquad, self, -1, 0);
}

PlacedObject* GetGuardSquadTarget(GuardSquad* self)
{
    Agent* first = self->members.found[0];
    return first->descriptor()->selectTarget(first);
}

void UpdateGuardSquad(GuardSquad* self)
{
    s32 next;

    self->updateQueued = 0;
    if (self->state != GUARD_SQUAD_STATE_EMPTY) {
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

// Chooses the squad's next state from the one it is in and whether a member sees the target. A squad of
// flashlight guards whistles when it is alerted.
s32 ChooseGuardSquadState(GuardSquad* self)
{
    s32 state = self->state;
    s32 i;

    switch (state) {
    case GUARD_SQUAD_STATE_CALM:
        if (self->targetSeen != 0) {
            for (i = 0; i < self->members.count; i++) {
                if (!IsObjectOfKind(self->members.found[i], CLASS_FLASHLIGHT_GUARD)) {
                    break;
                }
            }
            if (i >= self->members.count) {
                StartSoundEffect(GUARD_SQUAD_SOUND_SPOTTED, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            }
            state = GUARD_SQUAD_STATE_ALERTED;
        }
        break;
    case GUARD_SQUAD_STATE_SEARCHING:
        if (self->targetSeen != 0) {
            state = GUARD_SQUAD_STATE_ALERTED;
        } else if (AreGuardSquadMembersDoneSearching(self) != 0) {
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
        if (member->descriptor()->canSeeTarget(member) != 0) {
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
        s32 answer = member->descriptor()->answerSearchPoll(member);
        switch (answer) {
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
    s32 n = self->alarmCount;
    if ((u32)n < GUARD_SQUAD_ALARM_CAPACITY) {
        self->alarms[n] = alarm;
        self->alarmCount = n + 1;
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
            f32 delay = g_guardLoseTargetDelayRange.Random();
            member->loseTargetTime = g_gameClock.time + delay;
        }
        break;
    case GUARD_SQUAD_STATE_SEARCHING:
        for (s32 i = 0; i < self->members.count; i++) {
            f32 duration = g_guardSearchTimeRange.Random();
            self->members.found[i]->searchEndTime = g_gameClock.time + duration;
        }
        break;
    }
    switch (newState) {
    case GUARD_SQUAD_STATE_ALERTED:
        self->alertSoundLevel = PushSoundLevel(GUARD_SQUAD_ALERT_SOUND_LEVEL);
        SetGuardSquadAlarmStates(self, ALARM_MESSAGE_SOUND);
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            if (member->descriptor()->canSeeTarget(member) != 0) {
                member->alertReactTime = g_gameClock.time;
            } else {
                f32 delay = g_guardAlertReactDelayRange.Random();
                member->alertReactTime = g_gameClock.time + delay;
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

// Sends the members to search around where the target was last seen: to the nearest search spots, one each,
// and those left over to a ring around the place, the first of them ahead of the target.
void AssignGuardSquadSearchSpots(GuardSquad* self)
{
    Vec4 offset;
    Mat3 rot;
    Vec4 pos;
    s32 i = 0;
    PushBackMemoryMark();
    s32* taken = (s32*)AllocateZeroedBackMemory(self->searchSpots.count * sizeof(s32));
    while (i < MinInt(self->members.count, self->searchSpots.count)) {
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
        PlacedObject* spot = self->searchSpots.found[best];
        i++;
        GetObjectWorldPosition(spot, &member->searchSpot);
        GetObjectWorldRotation(spot, &rot);
        member->searchHeading = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    }
    PopBackMemoryMark();
    if (i != self->members.count) {
        f32 memberCount = (f32)self->members.count;
        f32 radius = memberCount * g_guardSquadSearchSpacing[0] * (1.0f / TWO_PI);
        f32 step = TWO_PI / memberCount;
        PlacedObject* target = GetGuardSquadTarget(self);
        f32 heading;
        if (target) {
            heading = ArctangentOfRatio(target->velocity.y, target->velocity.x);
        } else {
            heading = 0.0f;
        }
        for (; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 jitter = g_guardSquadSearchAngleJitter.Random();
            f32 angle = WrapAngle(heading + jitter * step);
            f32 radiusScale = g_guardSquadSearchRadiusScale[0].Random();
            ComputePolarOffset(&offset, angle, radiusScale * radius, 0.0f);
            u128 spot = Vu0::Add(Vu0::Q(self->lastSeenTargetPos), Vu0::Q(offset));
            member->searchHeading = angle;
            Vu0::Q(member->searchSpot) = spot;
            heading = WrapAngle(heading + step);
        }
    }
}
