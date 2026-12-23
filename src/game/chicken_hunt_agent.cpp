// SPDX-License-Identifier: CC0-1.0
// The agents of the chicken hunt, the chickens and the bomb roosters: their place in the world's list of
// them, the chickens' numbers, and the direction of the headings they try (SetHeadingDirection).
#include "common.h"
#include "heading_direction.h"
#include "chicken_hunt.h"
#include "world.h"
#include "functions/agent.h"
#include "functions/object_list.h"
#include "functions/math_helpers.h"

// The number of the next chicken to start.
static s32 g_chickenCounter;

void RegisterChickenHuntAgent(ChickenHuntAgent* self)
{
    RegisterAgent(self);
    AppendToList(&self->world->chickenHuntAgents, self);
}

void UnregisterChickenHuntAgent(ChickenHuntAgent* self)
{
    UnregisterAgent(self);
    RemoveFromList(&self->world->chickenHuntAgents, self);
}

// Copies another agent, but keeps its own place in the world's list.
void CopyChickenHuntAgent(ChickenHuntAgent* self, ChickenHuntAgent* source)
{
    AgentListLink ownLink = self->listLink;
    CopyAgent(self, source);
    self->listLink = ownLink;
}

// Every chicken is set up before the first one starts, so the numbers begin at 0 in each level.
void InitChicken(Chicken* self)
{
    InitAgent(self);
    self->countValue = 1;
    g_chickenCounter = 0;
}

void StartChicken(Chicken* self)
{
    StartAgent(self);
    self->number = g_chickenCounter++;
}

// Sets a direction to the horizontal unit vector at a heading.
void SetHeadingDirection(f32 heading, HeadingDirection* out)
{
    ComputeSinCos(heading, &out->y, &out->x);
    out->z = 0.0f;
}
