// SPDX-License-Identifier: CC0-1.0
// The perch curve (class 0x72, include/path_curve_object.h), 0x180EB0 to 0x180F68, with no data:
// its register, unregister and copy methods, which keep it in the world's perch curves that
// FindObjectCyclerLandingPoint walks. Its start is proved by the binary: colored_triangle_set.cpp
// ends with its static initializer (_GLOBAL_$I$ at 0x180E90), which GCC writes at a file's end.
// Its end is a choice by role: none of these functions, nor InitTurretVan after them, reads
// .rodata or .data, and turret_van.cpp's first read of either is StartTurretVan's, so the cut
// could lie at 0x180EE8, 0x180F20, 0x180F68 or 0x180F98. The name is ours, after the class.
#include "common.h"
#include "path_curve_object.h"
#include "world.h"
#include "functions/base_object.h"
#include "functions/object_list.h"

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
