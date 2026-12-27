// SPDX-License-Identifier: CC0-1.0
// Perch curves (path_curve_object.h): where bees land.
#include "path_curve_object.h"
#include "world.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/perch_curve.h"

void RegisterPerchCurve(PerchCurve* self)
{
    RegisterObject(self);
    AppendToList(&self->world->perchCurves, self);
}

void UnregisterPerchCurve(PerchCurve* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->perchCurves, self);
}

// Copies the curve but keeps its own list link.
void CopyPerchCurve(PerchCurve* self, PerchCurve* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}
