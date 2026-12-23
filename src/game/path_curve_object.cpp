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
    if (self->curve->vt->read) {
        self->curve->vt->read(self->curve, stream);
    }
    ReadPropertyRecords(self, stream);
}

// Gives the object a new parent, moving the curve's points, which are kept in the parent's frame, from
// the old parent's frame to the new one's.
// Bug: the curves apply the two transforms in the wrong order (TransformPointsBetweenFrames), so the points
// only keep their place in the world when the two commute (as when neither parent is rotated).
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* newParent)
{
    Mat4A oldFrame;
    Mat4A newFrame;
    if (self->parent) {
        BuildMatrixFromRotationAndTranslation(&self->parent->worldPos, &self->parent->worldRot, &oldFrame);
    } else {
        oldFrame = g_identityMatrix4.m;
    }
    if (newParent) {
        PlacedObject* placedParent = (PlacedObject*)newParent;
        BuildMatrixFromRotationAndTranslation(&placedParent->worldPos, &placedParent->worldRot, &newFrame);
    } else {
        newFrame = g_identityMatrix4.m;
    }
    if (self->curve->vt->transformPoints) {
        self->curve->vt->transformPoints(self->curve, &oldFrame, &newFrame);
    }
    ReparentObject(self, newParent);
}
