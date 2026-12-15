// SPDX-License-Identifier: CC0-1.0
// The perch curve (class 0x72, include/path_curve_object.h), with no data:
// its register, unregister and copy methods, which keep it in the world's perch curves that
// FindBeeLandingPoint walks. The name is ours, after the class.
#include "common.h"
#include "path_curve_object.h"
#include "world.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/perch_curve.h"

// Registers the perch curve and appends it to the world's perch curves (+0x1C9C).
void RegisterPerchCurve(PerchCurve* self)
{
    RegisterObject(self);
    AppendToList(&self->world->perchCurves, self);
}

// Unregisters the perch curve and removes it from the world's perch curves.
void UnregisterPerchCurve(PerchCurve* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->perchCurves, self);
}

// Copies the perch curve's data from src but keeps its own list link.
void CopyPerchCurve(PerchCurve* self, PerchCurve* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}
