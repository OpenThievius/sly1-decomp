// SPDX-License-Identifier: CC0-1.0
// The teleport volume (teleport_volume.h).
#include "common.h"
#include "class_id.h"
#include "vu0.h"
#include "list_walk.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/object_finder.h"
#include "functions/world_contacts.h"
#include "teleport_volume.h"
#include "base_object.h"
#include "functions/global_tables.h"
#include "functions/placed_object.h"
#include "functions/teleport_volume.h"
#include "functions/object_class.h"

// Sets a teleport volume up: it does not move, and has no object to send things to.
void InitTeleportVolume(TeleportVolume* self)
{
    InitCollider(self);
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    self->destinationId = OBJECT_ID_NONE;
}

// Copies a teleport volume. For a root one, which bodies it can touch is then worked out again.
void CopyTeleportVolume(TeleportVolume* self, TeleportVolume* src)
{
    CopyCollider(self, src);
    if (!self->parent) {
        InitContactPairFlags(self->world, self);
    }
}

// Finds the place a teleport volume sends things to: the point object destinationId names or, without
// an id, its only child, which must be a point object and is taken out of the tree.
void StartTeleportVolume(TeleportVolume* self)
{
    StartPlacedObject(self);
    if (self->destinationId != OBJECT_ID_NONE) {
        self->destinationPoint = (PointObject*)FindNearestObjectById(self->world, self->destinationId, self);
        self->mode = TELEPORT_TO_POINT_OBJECT;
        return;
    }
    ListFrame walk;
    BeginListWalk(&walk, &self->children);
    PointObject* child = NextInList<PointObject>(&walk);
    if (!child || !IsObjectOfKind(child, CLASS_POINT_OBJECT)) {
        EndListWalk(&walk);
        return;
    }
    if (NextInList<BaseObject>(&walk)) {
        EndListWalk(&walk); // more than one child
        return;
    }
    TransformPointBetweenFrames(self, NULL, &child->pos, &self->destinationPos);
    self->mode = TELEPORT_TO_POSITION;
    child->desc->removeFromParent(child);
    EndListWalk(&walk);
}

// Puts the object that touched the volume at its place, at rest.
void UpdateTeleportVolume(TeleportVolume* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->pendingTarget) {
        self->pendingTarget->descriptor()->setVelocity(self->pendingTarget, &g_zeroVector);
        self->pendingTarget->descriptor()->setSpin(self->pendingTarget, &g_zeroVector);
        switch (self->mode) {
        case TELEPORT_TO_POSITION:
            self->pendingTarget->descriptor()->setPosition(self->pendingTarget, &self->destinationPos);
            break;
        case TELEPORT_TO_POINT_OBJECT: {
            Vec4 location;
            TransformPointBetweenFrames(self->destinationPoint->parent, NULL, &self->destinationPoint->pos, &location);
            self->pendingTarget->descriptor()->setPosition(self->pendingTarget, &location);
            break;
        }
        }
        self->placedTarget = self->pendingTarget;
        self->pendingTarget = NULL;
    }
}

// Whether the volume's object list names a collider.
static inline s32 IsObjectListedByVolume(TeleportVolume* self, Collider* other)
{
    s32 i;
    for (i = 0; i < self->objectIds.count; i++) {
        if (MatchesObjectId(other, self->objectIds.items[i])) {
            break;
        }
    }
    return i < self->objectIds.count;
}

// Whether a collider is of a class on the volume's class list.
static inline s32 IsClassListedByVolume(TeleportVolume* self, Collider* other)
{
    s32 i;
    for (i = 0; i < self->classIds.count; i++) {
        if (IsObjectOfKind(other, self->classIds.items[i])) {
            break;
        }
    }
    return i < self->classIds.count;
}

// Whether the volume lets a collider through: one its lists name (by object id or class), or for a
// volume that takes only those listed, any other.
s32 TestTeleportVolumeIgnoresContact(TeleportVolume* self, Collider* other)
{
    if (TestCollidersIgnoreContact(self, other)) {
        return 1;
    }
    s32 listed;
    if (IsObjectListedByVolume(self, other)) {
        listed = 1;
    } else {
        listed = IsClassListedByVolume(self, other);
    }
    if (self->ignoresListed) {
        return listed;
    }
    return !listed;
}

// Something touches the volume, which is end `end` of the contact: the script is told, and the object is
// due to be moved, unless the last one moved has not cleared the place yet.
void HandleTeleportVolumeContact(TeleportVolume* self, BodyContact* contact, s32 end)
{
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    Collider** otherPart = &contact->end[1 - end].part;
    TriggerScriptEvent(self, SCRIPT_EVENT_PAIR_CONTACT, 1, &otherPart);
    // Not while the last one moved is still within twice its radius of the place
    if (self->mode != TELEPORT_INACTIVE && !self->pendingTarget) {
        if (self->placedTarget) {
            Vec4 place;
            switch (self->mode) {
            case TELEPORT_TO_POSITION:
                place = self->destinationPos;
                break;
            case TELEPORT_TO_POINT_OBJECT:
                TransformPointBetweenFrames(self->destinationPoint->parent, NULL, &self->destinationPoint->pos, &place);
                break;
            }
            f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->placedTarget->worldPos), Vu0::Q(place))));
            s32 close = distance <= self->placedTarget->outerRadius * 2.0f;
            if (close) {
                return;
            }
        }
        self->pendingTarget = contact->end[1 - end].body;
    }
}

// Adds an object id to the volume's list.
// Bug: nothing stops an id past OBJECT_ID_LIST_CAPACITY from being written after the list; the class ids are the same.
void AddTeleportVolumeObjectId(TeleportVolume* self, s32 id)
{
    self->objectIds.items[self->objectIds.count++] = id;
}

// Adds a class id to the volume's list.
void AddTeleportVolumeClassId(TeleportVolume* self, s32 classId)
{
    self->classIds.items[self->classIds.count++] = classId;
}
