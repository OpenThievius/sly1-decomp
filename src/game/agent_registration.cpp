// SPDX-License-Identifier: CC0-1.0
// The chicken hunt agent's (class 0x10) register, unregister and copy, the chicken's (class 0x11)
// first two methods (InitChicken and StartChicken, which share the running count g_chickenCounter)
// and SetSinCosPair. Its name is ours, by its main role: five of its six functions put a chicken
// or bomb rooster on the world's list of chicken hunt agents or give a chicken its number;
// SetSinCosPair is the odd one out.
#include "common.h"
#include "switched_collider.h"
#include "pickup.h"
#include "world.h"
#include "camera.h"
#include "game_progress.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "chicken_hunt.h"
#include "dart.h"
#include "masked_collider.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "object_pool.h"
#include "hit_request.h"
#include "vu0.h"
#include "scope_marker.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "functions/agent.h"
#include "functions/object_list.h"
#include "functions/math_helpers.h"

// What SetSinCosPair fills: a direction from the two results of ComputeSinCos.
#include "sin_cos_pair.h"

// The file's statics.
static s32 g_chickenCounter;  // a running count, reset by InitChicken

// The chicken hunt agent's register method: registers the agent and appends it to the world's list
// of chicken hunt agents (World::chickenHuntAgents, 0x1CCC); UnregisterChickenHuntAgent undoes it.
void RegisterChickenHuntAgent(ChickenHuntAgent* self)
{
    RegisterAgent(self);
    AppendToList(&self->world->chickenHuntAgents, self);
}

// The chicken hunt agent's unregister method: unregisters the agent and removes it from
// World::chickenHuntAgents.
void UnregisterChickenHuntAgent(ChickenHuntAgent* self)
{
    UnregisterAgent(self);
    RemoveFromList(&self->world->chickenHuntAgents, self);
}

// The chicken hunt agent's copy method: copies an agent from other but keeps its own link in
// World::chickenHuntAgents rather than taking the other's.
void CopyChickenHuntAgent(ChickenHuntAgent* self, void* other)
{
    AgentListLink ownLink = self->listLink;
    CopyAgent(self, other);
    self->listLink = ownLink;
}

// Initializes the agent, sets its gauge value to 1 and resets the shared running count to 0, so the
// chickens set up after it are numbered from 0 again.
void InitChicken(Chicken* self)
{
    InitAgent(self);
    self->gaugeValue = 1;
    g_chickenCounter = 0;
}

// Starts the agent and gives it the next number from a running count shared by all of them.
void StartChicken(Chicken* self)
{
    StartAgent(self);
    self->number = g_chickenCounter++;
}

// Makes the pair the unit direction at angle in the XY plane: (cos, sin, 0).
void SetSinCosPair(f32 angle, SinCosPair* self)
{
    ComputeSinCos(angle, &self->y, &self->x);
    self->z = 0;
}
