// SPDX-License-Identifier: CC0-1.0
// Placing an object and stopping it.
#ifndef OBJECT_MOTION_H
#define OBJECT_MOTION_H

#include "common.h"
#include "placed_object.h"
#include "list_walk.h"
#include "class_id.h"
#include "functions/placed_object.h"
#include "functions/global_tables.h"

// Brings an object to rest: no velocity and no spin.
inline void StopObject(PlacedObject* object)
{
    object->descriptor()->setVelocity(object, &g_zeroVector);
    object->descriptor()->setSpin(object, &g_zeroVector);
}

// Places an object in its parent's frame, at rest.
inline void PlaceObjectAtRest(PlacedObject* object, const Vec4* pos, const Mat3* rot)
{
    object->descriptor()->setPosition(object, pos);
    object->descriptor()->setRotation(object, rot);
    StopObject(object);
}

// Brings an object's world frame up to date after its position, rotation or rates changed.
inline void RecomputeObjectFrame(BaseObject* object)
{
    if (object->desc->recomputeFrame) {
        object->desc->recomputeFrame(object);
    }
}

// Moves the children of an object that has moved, each by its move method, then brings the object's world frame
// up to date unless its parent, which is being moved too, does that.
inline void MoveChildrenOfObject(PlacedObject* self, f32 dt, s32 parentMoved)
{
    ListWalk walk(&self->children);
    for (PlacedObject* child = NextInList<PlacedObject>(&walk); child; child = NextInList<PlacedObject>(&walk)) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            child->descriptor()->move(child, dt, 1);
        }
    }
    if (parentMoved == 0) {
        RecomputeObjectFrame(self);
    }
}

#endif
