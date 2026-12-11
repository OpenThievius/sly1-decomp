// SPDX-License-Identifier: CC0-1.0
// The file from 0x191EC0 to 0x1921A8 (its .rodata from 0x24B650, its .data from 0x269BA8): the
// target vectors (class 0x70), the climbables taken with the cane, and their global list; then
// the point objects (class 0x7E) and the text point objects (class 0x82). Its end is a choice:
// switched_collider.cpp's .data provably starts at 0x269BC0 (that file says why), and this
// file's last global, g_targetVectors (read by UnregisterTargetVector at 0x191FA0), ends before
// it, so any function start from 0x191FD8 to 0x192380 (CaptureSwitchedColliderPose, the first
// reader of 0x269BC0) can begin the next file; the cut is at 0x1921A8, where the switched
// collider's functions begin. Its start is a choice too: retail shows no file edge between the
// point graph and the target vectors, whose .rodata and .data run on with no padding of a file's
// own and no static initializer, so they could be one file. Cut by role, it can lie only at
// 0x191EC0 with each unit's data its own: SetTargetVectorListLinkOffset there is the first reader
// of g_targetVectors (0x269BA8, a record on 8), and the screen owner's word before it
// (g_screenOwner, 0x269BA4, read by SetScreenOwner and ClearScreenOwner) cannot start a unit that
// holds the record, so it and its two functions stay in point_graph.cpp; InitTargetVector's
// FLT_MAX (0x24B650) follows the point graph's last .rodata (0x24B64C). Its name is ours, after
// its first class (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file").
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
#include "math_constants.h"

TargetVectorList g_targetVectors = { 0 };

// Sets the list's link offset to 0x38: the list's nodes are linked through that field.
void SetTargetVectorListLinkOffset()
{
    SetListLinkOffset(&g_targetVectors.list, offsetof(TargetVector, link));
}

// Empties the global target-vector list.
void ClearTargetVectorList(void)
{
    ClearList(&g_targetVectors.list);
}

// Initializes a target vector object: the unit x vector at 0x40, its grab and release sounds, the
// climb's way chosen by the slope (-1), no height limit and no steering guide.
void InitTargetVector(TargetVector* self)
{
    InitObject(self);
    self->sideAxis = g_unitXVector;
    self->releaseSound = 9;
    self->grabSound = 8;
    self->climbFlip = -1;
    self->maxHeightAbove = F32_MAX;
    self->steerGuideId = -1;
}

// Registers the object and appends it to the global target-vector list.
void RegisterTargetVector(TargetVector* self)
{
    RegisterObject(self);
    AppendToList(&g_targetVectors.list, self);
}

// Unregisters the object and removes it from the target-vector list.
void UnregisterTargetVector(TargetVector* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_targetVectors.list, self);
}

// Starts the object and, if it names a steering guide, finds the nearest object with that id
// (OBJECT_SEARCH_NEAREST) as its guide.
void StartTargetVector(TargetVector* self)
{
    StartObject(self);
    if (self->steerGuideId != -1) {
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->steerGuideId, self);
    }
}

// Copies the object's data from src but keeps the list link of self.
void CopyTargetVector(TargetVector* self, TargetVector* src)
{
    PathCurveObjectLink link;
    link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}

// Reads the point's position (3 floats) from the stream and then its property records.
void LoadPointObject(PointObject* self, void* other)
{
    ReadBufferedVector3((BufferedStream*)other, &self->pos);
    ReadPropertyRecords(self, other);
}

// Gives back the object's position (at 0x40) converted from its parent's frame to world space.
void ConvertPositionToWorld(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames((PlacedObject*)self->parent, 0, &((TransformObject*)self)->pos, out);
}

// Converts the point's position from its old parent's frame into value's and then reparents it.
void ReparentPointObject(PointObject* self, BaseObject* value)
{
    Vec4* pos = &self->pos;
    TransformPointBetweenFrames((PlacedObject*)self->parent, (PlacedObject*)value, pos, pos);
    ReparentObject(self, value);
}

// Converts the point's position, in place, from the frame of other to world space.
void ConvertPointObjectPosition(PointObject* self, void* other)
{
    Vec4* pos = &self->pos;
    TransformPointBetweenFrames((PlacedObject*)other, 0, pos, pos);
}

// Loads the point and then reads its text string from the stream (a 16-bit string in PAL).
void LoadTextPointObject(TextPointObject* self, void* other)
{
    LoadPointObject(self, other);
#ifdef VERSION_EU
    ReadBufferedWideString((BufferedStream*)other, (void**)&self->text);
#else
    ReadBufferedString((BufferedStream*)other, &self->text);
#endif
}

// Sets the text point's label alpha and label scale (0x54, 0x58) to 0.5.
void ResetTextPointToHalf(TextPointObject* self)
{
    self->labelAlpha = 0.5f;
    self->labelScale = 0.5f;
}
