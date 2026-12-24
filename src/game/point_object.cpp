// SPDX-License-Identifier: CC0-1.0
// The point objects (PointObject, point_object.h) and the labels the Binocucom shows (BinocucomLabel).
#include "common.h"
#include "point_object.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/placed_object.h"
#include "functions/object_loading.h"
#include "functions/point_object.h"

void LoadPointObject(PointObject* self, BufferedStream* stream)
{
    ReadStreamVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Converts the position an object keeps in its parent's frame to the world's. A transform object will do too: it
// keeps its position at the same place.
void ConvertPositionToWorld(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames(self->parent, NULL, &((PointObject*)self)->pos, out);
}

// Moves the point under another parent without moving it in the world.
void ReparentPointObject(PointObject* self, PlacedObject* parent)
{
    TransformPointBetweenFrames(self->parent, parent, &self->pos, &self->pos);
    ReparentObject(self, parent);
}

// Converts the point's position from another object's frame to the world's.
void ConvertPointObjectToWorld(PointObject* self, PlacedObject* other)
{
    TransformPointBetweenFrames(other, NULL, &self->pos, &self->pos);
}

void LoadBinocucomLabel(BinocucomLabel* self, BufferedStream* stream)
{
    LoadPointObject(self, stream);
#ifdef VERSION_EU
    ReadStreamWideString(stream, &self->text);
#else
    ReadStreamString(stream, &self->text);
#endif
}

void ResetBinocucomLabel(BinocucomLabel* self)
{
    self->labelAlpha = 0.5f;
    self->labelScale = 0.5f;
}
