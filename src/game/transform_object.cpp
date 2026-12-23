// SPDX-License-Identifier: CC0-1.0
// The transform objects (transform_object.h): places in the level, each a position and a rotation in its parent's frame.
#include "common.h"
#include "transform_object.h"
#include "vu0.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/global_tables.h"
#include "functions/transform_object.h"
#include "functions/placed_object.h"
#include "functions/object_loading.h"

void InitTransformObject(TransformObject* self)
{
    InitObject(self);
    Mat3* rotation = &self->rot;
    *rotation = g_identityMatrix;
}

void ReadTransformObject(TransformObject* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Puts the object under another parent without moving it in the world.
void ReparentObjectKeepingTransform(TransformObject* self, BaseObject* newParent)
{
    TransformPointBetweenFrames(self->parent, (PlacedObject*)newParent, &self->pos, &self->pos);
    TransformRotationBetweenFrames(self->parent, (PlacedObject*)newParent, &self->rot, &self->rot);
    ReparentObject(self, newParent);
}

// TransformObject's reframe method: converts the object's position and rotation from frame's coordinates to the
// world's.
void ReframeTransformObject(TransformObject* self, PlacedObject* frame)
{
    TransformPointBetweenFrames(frame, NULL, &self->pos, &self->pos);
    TransformRotationBetweenFrames(frame, NULL, &self->rot, &self->rot);
}

// Converts a point in the world to the object's frame.
void ConvertPointIntoObjectFrame(TransformObject* self, const Vec4* point, Vec4* out)
{
    Vec4 inParent;
    TransformPointBetweenFrames(NULL, self->parent, point, &inParent);
    Vu0::Q(inParent) = Vu0::Sub(Vu0::Q(inParent), Vu0::Q(self->pos));
    Vu0::Q(*out) = Vu0::RotateTransposed(self->rot, Vu0::Q(inParent));
}

void GetObjectWorldPosition(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames(self->parent, NULL, &((TransformObject*)self)->pos, out);
}

void GetObjectWorldRotation(BaseObject* self, Mat3* out)
{
    TransformRotationBetweenFrames(self->parent, NULL, &((TransformObject*)self)->rot, out);
}
