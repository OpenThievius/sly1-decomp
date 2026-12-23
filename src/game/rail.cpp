// SPDX-License-Identifier: CC0-1.0
// Rails (path_curve_object.h), which Sly walks along or, when they are slick, slides down.
#include "path_curve_object.h"
#include "base_object.h"
#include "world.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/object_finder.h"
#include "functions/rail.h"
#include "math_constants.h"

void InitRail(Rail* self)
{
    InitObject(self);
    self->steerGuideId = OBJECT_ID_NONE;
    self->maxHeightAbove = F32_MAX;
}

void RegisterRail(Rail* self)
{
    RegisterObject(self);
    AppendToList(&self->world->rails, self);
}

void UnregisterRail(Rail* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->rails, self);
}

// Starts the rail and finds its steering guide, if it has one.
void StartRail(Rail* self)
{
    StartObject(self);
    if (self->steerGuideId != OBJECT_ID_NONE) {
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->steerGuideId, self);
    }
}

// Copies the rail but keeps its own list link.
void CopyRail(Rail* self, Rail* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}
