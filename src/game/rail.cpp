// SPDX-License-Identifier: CC0-1.0
// From 0x19AF00 to 0x19B038: the rail (class 0x71, path_curve_object.h), a path curve the world
// keeps in its list of rails, with an optional steering guide and height limit. Its .rodata is
// InitRail's FLT_MAX (0x24C8C4); it has no .data.
// Choice: both its ends are by role (2026-12-13). Its start could be any function start from
// 0x19AB78 to 0x19AF00 (vault.cpp says why); its end any from 0x19AF38 (after InitRail) to
// 0x19B0A0 (LoadRat, the first reader of the rat's .data): the functions between read neither
// file's data, and the 8 zero bytes before the rat's first jump table, which is on 16, are there
// whether or not a file starts at it. Both cuts are where the rail's methods begin and end.
// Its name is ours, after the class.
#include "common.h"
#include "switched_collider.h"
#include "path_curve_object.h"
#include "globals.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/rail.h"
#include "functions/object_list.h"
#include "math_constants.h"

// Rail::maxHeightAbove when the rail has no height limit (FLT_MAX).
#define RAIL_NO_HEIGHT_LIMIT F32_MAX

// Initializes a rail, with no steering guide and no height limit.
void InitRail(Rail* self)
{
    InitObject(self);
    self->steerGuideId = -1;
    self->maxHeightAbove = RAIL_NO_HEIGHT_LIMIT;
}

// Registers the rail and appends it to the world's rails.
void RegisterRail(Rail* self)
{
    RegisterObject(self);
    AppendToList(&self->world->rails, self);
}

// Unregisters the rail and removes it from the world's rails.
void UnregisterRail(Rail* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->rails, self);
}

// Starts the rail and looks up its steering guide by id, if it has one.
void StartRail(Rail* self)
{
    StartObject(self);
    if (self->steerGuideId != -1)
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->steerGuideId, self);
}

// Copies the rail's data but keeps its own list link.
void CopyRail(Rail* self, Rail* src)
{
    PathCurveObjectLink link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}
