// SPDX-License-Identifier: CC0-1.0
// The path-curve object (path_curve_object.h): the loading of its curve, and its move to a new parent.
#include "common.h"
#include "path_curve_object.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/global_tables.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/object_loading.h"
#include "functions/path_curve_object.h"

// Loads a path-curve object: its curve's kind and data, then its properties.
void LoadPathCurveObject(PathCurveObject* self, BufferedStream* stream)
{
    self->curve = CreatePathCurve(ReadStreamU8(stream));
    READ_CURVE(self->curve, stream);
    ReadPropertyRecords(self, stream);
}

// Writes the frame of an object, or the identity for none.
static inline void BuildParentFrame(PlacedObject* object, Mat4A* out)
{
    if (object) {
        BuildMatrixFromRotationAndTranslation(&object->worldPos, &object->worldRot, out);
    } else {
        *out = g_identityMatrix4.m;
    }
}

// Gives the object a new parent, moving the curve's points, which are kept in the parent's frame, from
// the old parent's frame to the new one's.
// Bug: the curves apply the two transforms in the wrong order (TransformPointsBetweenFrames), so the points
// only keep their place in the world when the two commute (as when neither parent is rotated).
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* newParent)
{
    Mat4A oldFrame;
    Mat4A newFrame;
    BuildParentFrame(self->parent, &oldFrame);
    BuildParentFrame((PlacedObject*)newParent, &newFrame);
    if (self->curve->vt->transformPoints) {
        self->curve->vt->transformPoints(self->curve, &oldFrame, &newFrame);
    }
    ReparentObject(self, newParent);
}
