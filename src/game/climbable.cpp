// SPDX-License-Identifier: CC0-1.0
// The climbables (Climbable), the ropes, pipes and poles Sly climbs once his cane has hold of them.
#include "common.h"
#include "path_curve_object.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/climbable.h"
#include "functions/object_finder.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "sound_effect_id.h"

ObjectList g_climbableList = { NULL };

void InitClimbableList(void)
{
    SetListLinkOffset(&g_climbableList, offsetof(Climbable, link));
}

void ClearClimbableList(void)
{
    ClearList(&g_climbableList);
}

void InitClimbable(Climbable* self)
{
    InitObject(self);
    self->frontAxis = g_unitXVector;
    self->releaseSound = SOUND_EFFECT_RELEASE;
    self->grabSound = SOUND_EFFECT_GRAB;
    self->climbFlip = CLIMB_FLIP_BY_SLOPE;
    self->maxHeightAbove = F32_MAX;
    self->steerGuideId = OBJECT_ID_NONE;
}

void RegisterClimbable(Climbable* self)
{
    RegisterObject(self);
    AppendToList(&g_climbableList, self);
}

void UnregisterClimbable(Climbable* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_climbableList, self);
}

void StartClimbable(Climbable* self)
{
    StartObject(self);
    if (self->steerGuideId != OBJECT_ID_NONE) {
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->steerGuideId, self);
    }
}

// The copy keeps its own place in the list of climbables.
void CopyClimbable(Climbable* self, Climbable* src)
{
    PathCurveObjectLink link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}
