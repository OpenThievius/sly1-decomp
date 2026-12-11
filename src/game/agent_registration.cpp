// SPDX-License-Identifier: CC0-1.0
// The file from 0x14B550 to 0x14B6A8 (its .bss from 0x27C008): class 0x10's register, unregister
// and copy, class 0x11's first two methods (InitChicken and StartChicken, which share
// the running count g_chickenCounter) and SetSinCosPair. Its start is not proved by retail, only by the
// change of role from the symmetric solve (symmetric_solve.cpp). Its end is chicken_hunt.cpp's
// .rodata start, the one edge here retail proves in the data; but any function start from
// 0x14A7B8 to 0x14B6A8 links to the same bytes (chicken_hunt.cpp says why), so these functions
// could as well open chicken_hunt.cpp, which holds the rest of class 0x11: g_chickenCounter can be
// either file's .bss, since a file of words aligns its .bss to 4. Its name is ours, by its main
// role: five of its six functions put an agent of class 0x10 on the world's list or give one of
// class 0x11 its number; SetSinCosPair is the odd one out.
#include "common.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "pickup.h"
#include "world.h"
#include "camera.h"
#include "game_progress.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "chicken_hunt.h"
#include "pooled_object.h"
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

// The file's statics (.bss from 0x27C008).
static s32 g_chickenCounter;  // a running count, reset by InitChicken

// Registers the agent and appends it to the world's list at 0x1CCC; UnregisterWorldListedAgent
// undoes it.
void RegisterWorldListedAgent(WorldListedAgent* self)
{
    RegisterAgent(self);
    AppendToList(&self->world->listedAgents, self);
}

// Unregisters the agent and removes it from the world's list at 0x1CCC.
void UnregisterWorldListedAgent(WorldListedAgent* self)
{
    UnregisterAgent(self);
    RemoveFromList(&self->world->listedAgents, self);
}

// Copies an agent from other but keeps its own link in the world's list (listedAgents) rather than
// taking the other's.
void CopyWorldListedAgent(WorldListedAgent* self, void* other)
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
