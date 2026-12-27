// SPDX-License-Identifier: CC0-1.0
// The spire points (SpirePoint), the points Sly can land and perch on, in the world's list of them.
#include "common.h"
#include "world.h"
#include "point_object.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/spire_point.h"
#include "math_constants.h"

// SpirePoint's init method: no height limit.
void InitSpirePoint(SpirePoint* self)
{
    InitObject(self);
    self->maxHeightAbove = F32_MAX;
}

// Registers a spire point and adds it to the world's list of them.
void RegisterSpirePoint(SpirePoint* self)
{
    RegisterObject(self);
    AppendToList(&self->world->spirePoints, self);
}

// Undoes RegisterSpirePoint.
void UnregisterSpirePoint(SpirePoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->spirePoints, self);
}

// SpirePoint's copy method: copies the object's data but keeps its own list link.
void CopySpirePoint(SpirePoint* self, SpirePoint* src)
{
    PointObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}
