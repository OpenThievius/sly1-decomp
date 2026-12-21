// SPDX-License-Identifier: CC0-1.0
// The climbables (Climbable), the curves the player climbs after taking hold with the cane, and
// their global list; then the point objects (PointObject) and the Binocucom labels
// (BinocucomLabel).
#include "common.h"
#include "transform_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "globals.h"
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

ClimbableList g_climbables = { NULL };

// Sets the list's link offset: the list's nodes are linked through Climbable::link.
void SetClimbableListLinkOffset()
{
    SetListLinkOffset(&g_climbables.list, offsetof(Climbable, link));
}

// Empties the global list of climbables.
void ClearClimbableList(void)
{
    ClearList(&g_climbables.list);
}

// Initializes a climbable: the unit x vector in sideAxis, its grab and release sounds, the
// climb's way chosen by the slope (-1), no height limit and no steering guide.
void InitClimbable(Climbable* self)
{
    InitObject(self);
    self->sideAxis = g_unitXVector;
    self->releaseSound = SOUND_EFFECT_RELEASE;
    self->grabSound = SOUND_EFFECT_GRAB;
    self->climbFlip = -1;
    self->maxHeightAbove = F32_MAX;
    self->steerGuideId = OBJECT_ID_NONE;
}

// Registers the object and appends it to the global list of climbables.
void RegisterClimbable(Climbable* self)
{
    RegisterObject(self);
    AppendToList(&g_climbables.list, self);
}

// Unregisters the object and removes it from the list of climbables.
void UnregisterClimbable(Climbable* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_climbables.list, self);
}

// Starts the object and, if it names a steering guide, finds the nearest object with that id
// (OBJECT_SEARCH_NEAREST) as its guide.
void StartClimbable(Climbable* self)
{
    StartObject(self);
    if (self->steerGuideId != OBJECT_ID_NONE) {
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->steerGuideId, self);
    }
}

// Copies the object's data from src but keeps the list link of self.
void CopyClimbable(Climbable* self, Climbable* src)
{
    PathCurveObjectLink link;
    link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}

// Reads the point's position (3 floats) from the stream and then its property records.
void LoadPointObject(PointObject* self, BufferedStream* stream)
{
    ReadBufferedVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Gives back the object's position (pos) converted from its parent's frame to world space.
void ConvertPositionToWorld(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames(self->parent, NULL, &((TransformObject*)self)->pos, out);
}

// Converts the point's position from its old parent's frame into value's and then reparents it.
void ReparentPointObject(PointObject* self, BaseObject* value)
{
    Vec4* pos = &self->pos;
    TransformPointBetweenFrames(self->parent, (PlacedObject*)value, pos, pos);
    ReparentObject(self, value);
}

// Converts the point's position, in place, from the frame of other to world space.
void ConvertPointObjectPosition(PointObject* self, PlacedObject* other)
{
    Vec4* pos = &self->pos;
    TransformPointBetweenFrames(other, NULL, pos, pos);
}

// Loads the point and then reads its text string from the stream (a 16-bit string in PAL).
void LoadBinocucomLabel(BinocucomLabel* self, BufferedStream* stream)
{
    LoadPointObject(self, stream);
#ifdef VERSION_EU
    ReadBufferedWideString(stream, (void**)&self->text);
#else
    ReadBufferedString(stream, &self->text);
#endif
}

// Sets the Binocucom label's alpha and label scale (labelAlpha, labelScale) to 0.5.
void ResetBinocucomLabelToHalf(BinocucomLabel* self)
{
    self->labelAlpha = 0.5f;
    self->labelScale = 0.5f;
}
