// SPDX-License-Identifier: CC0-1.0
// The climbables (Climbable), the ropes, pipes and poles Sly climbs once his cane has hold of them; then
// the point objects (PointObject) and the labels the Binocucom shows (BinocucomLabel).
#include "common.h"
#include "transform_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/placed_object.h"
#include "functions/object_list.h"
#include "functions/pose_source.h"
#include "functions/climbable.h"
#include "functions/effect_spawner.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "sound_effect_id.h"

ObjectList g_climbableList = { NULL };

void InitClimbableList()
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
    self->sideAxis = g_unitXVector;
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

void LoadPointObject(PointObject* self, BufferedStream* stream)
{
    ReadStreamVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Converts the position an object keeps in its parent's frame to the world's.
void ConvertPositionToWorld(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames(self->parent, NULL, &((TransformObject*)self)->pos, out);
}

// Moves the point under another parent without moving it in the world.
void ReparentPointObject(PointObject* self, BaseObject* parent)
{
    Vec4* pos = &self->pos;
    TransformPointBetweenFrames(self->parent, (PlacedObject*)parent, pos, pos);
    ReparentObject(self, parent);
}

// Converts the point's position from another object's frame to the world's.
void ConvertPointObjectToWorld(PointObject* self, PlacedObject* other)
{
    Vec4* pos = &self->pos;
    TransformPointBetweenFrames(other, NULL, pos, pos);
}

void LoadBinocucomLabel(BinocucomLabel* self, BufferedStream* stream)
{
    LoadPointObject(self, stream);
#ifdef VERSION_EU
    ReadStreamWideString(stream, (void**)&self->text);
#else
    ReadStreamString(stream, &self->text);
#endif
}

void ResetBinocucomLabel(BinocucomLabel* self)
{
    self->labelAlpha = 0.5f;
    self->labelScale = 0.5f;
}
