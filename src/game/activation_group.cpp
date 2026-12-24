// SPDX-License-Identifier: CC0-1.0
// What the game freezes far from the camera: the activation groups (activation_group.h), the clusters of
// objects they join, which are active or frozen together, and the choice of the active ones each frame.
#include "common.h"
#include "object_motion.h"
#include "class_id.h"
#include "activation_group.h"
#include "placed_object.h"
#include "world.h"
#include "sound_params.h"
#include "vu0.h"
#include "collider.h"
#include "list_iter.h"
#include "list_walk.h"
#include "camera.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/activation_group.h"
#include "functions/sound_system.h"
#include "functions/world.h"
#include "functions/object_list.h"
#include "functions/camera.h"
#include "functions/object_finder.h"
#include "functions/memory_move.h"
#include "unaligned_word.h"

// Queues an object, once, to have its cluster built again when RegroupQueuedObjects next runs.
void QueueObjectForRegroup(World* world, PlacedObject* obj)
{
    if (!(obj->flags & PLACED_FLAG_REGROUP_QUEUED)) {
        obj->flags |= PLACED_FLAG_REGROUP_QUEUED;
        world->regroupObjects[world->regroupCount++] = obj;
    }
}

// Joins other's cluster onto the end of self's, whose members then all have self as their owner.
void MergeObjectClusters(World* world, PlacedObject* self, PlacedObject* other)
{
    ListFrame frame;
    if (self != other) {
        for (PlacedObject* member = (PlacedObject*)other->cluster.head; member;
             member = (PlacedObject*)member->clusterLink.next) {
            member->clusterOwner = self;
        }
        SpliceListToEnd(&self->cluster, &other->cluster);
    }
}

// Breaks the cluster of an owner apart: each member gets a cluster of its own again and is queued for
// regrouping.
void DissolveObjectCluster(World* world, PlacedObject* owner)
{
    ListFrame walk;
    PlacedObject* member;
    BeginListWalk(&walk, &owner->cluster);
    while ((member = NextInList<PlacedObject>(&walk))) {
        if (member != owner) {
            RemoveFromList(&owner->cluster, member);
            member->clusterOwner = member;
            member->cluster.tail = member;
            member->cluster.head = member;
        }
        QueueObjectForRegroup(world, member);
    }
    EndListWalk(&walk);
}

// Joins the clusters of an activation group's attached members into the first one's.
void MergeActivationGroup(World* self, ObjectSet* group)
{
    s32 i;
    for (i = 0; i < group->count; i++) {
        if (IsObjectAttached(group->objects[i])) {
            break;
        }
    }
    s32 first = i;
    for (; i < group->count; i++) {
        if (IsObjectAttached(group->objects[i])) {
            MergeObjectClusters(self, group->objects[first]->clusterOwner, group->objects[i]->clusterOwner);
        }
    }
}

// Adds an activation group of two or more objects to its members' lists of groups and joins their clusters.
void RegisterActivationGroup(World* world, ObjectSet* group)
{
    if (group->count >= 2) {
        for (s32 i = 0; i < group->count; i++) {
            PlacedObject* member = group->objects[i];
            if (member->activationGroupCount < ARRAY_COUNT(member->activationGroups)) {
                member->activationGroups[member->activationGroupCount++] = group;
            }
        }
        MergeActivationGroup(world, group);
    }
}

// Removes the last entry equal to value from an array of pointers, if there is one.
void RemoveFromPointerArray(s32* count, void** entries, void* value)
{
    for (s32 i = *count; --i >= 0;) {
        if (entries[i] == value) {
            // Bug: moves down the first entries, not those after the one removed.
            MoveMemory(entries, entries + 1, (*count - i) * sizeof(void*) - sizeof(void*));
            (*count)--;
            break;
        }
    }
}

// Takes an activation group of two or more objects out of its members' lists of groups and breaks their
// common cluster apart.
void UnregisterActivationGroup(World* world, ObjectSet* group)
{
    s32 i;
    PlacedObject* member;
    if (group->count >= 2) {
        for (i = 0; i < group->count; i++) {
            member = group->objects[i];
            RemoveFromPointerArray(&member->activationGroupCount, (void**)member->activationGroups, group);
        }
        for (i = 0; i < group->count; i++) {
            member = group->objects[i];
            if (member->clusterOwner) {
                DissolveObjectCluster(world, member->clusterOwner);
                break;
            }
        }
    }
}

// Builds the clusters of the queued objects again: each that owns its cluster joins those of the
// activation groups it belongs to.
void RegroupQueuedObjects(World* world)
{
    for (s32 i = world->regroupCount; --i >= 0;) {
        PlacedObject* obj = world->regroupObjects[i];
        obj->flags &= ~PLACED_FLAG_REGROUP_QUEUED;
        if (obj->clusterOwner == obj) {
            for (s32 j = obj->activationGroupCount; --j >= 0;) {
                MergeActivationGroup(world, obj->activationGroups[j]);
            }
        }
    }
    world->regroupCount = 0;
}

// Freezes or unfreezes an object and the placed objects under it.
void SetObjectTreeFrozen(PlacedObject* self, s32 frozen)
{
    ListFrame frame;
    if (self->desc->setFrozen) {
        self->desc->setFrozen(self, frozen);
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreeFrozen(child, frozen);
        }
    }
}

// Returns whether a placed object is frozen, also through out.
s32 GetPlacedObjectFrozen(PlacedObject* self, s32* out)
{
    s32 frozen = (self->flags & PLACED_FLAG_FROZEN) != 0;
    *out = frozen;
    return frozen;
}

// Freezes a placed object, stopping its motion and its sound, or unfreezes it and restores them.
void SetPlacedObjectFrozen(PlacedObject* self, s32 frozen)
{
    if (frozen) {
        self->frozenVelocity = self->velocity;
        self->frozenSpin = self->spin;
        self->eventTimer = 0.0f;
        if (self->soundParams) {
            EndPlayingSound(self->soundParams->sound, 0);
        }
        StopObject(self);
        self->flags |= PLACED_FLAG_FROZEN;
    } else {
        self->flags &= ~PLACED_FLAG_FROZEN;
        self->descriptor()->setVelocity(self, &self->frozenVelocity);
        self->descriptor()->setSpin(self, &self->frozenSpin);
        SoundParams* sound = self->soundParams;
        if (sound) {
            StartSoundEffect(sound->soundId, &sound->sound, self, NULL, sound->farRange, sound->nearRange,
                             sound->baseVolume, sound->pitch, sound->dopplerScale, &sound->interval, NULL);
        }
    }
}

// Freezes a collider, also locking its anchors and forgetting what it touches, or unfreezes it and restores
// its anchors.
void SetColliderFrozen(Collider* self, s32 frozen)
{
    if (frozen) {
        self->savedLinearAnchorMode = self->linearAnchor.mode;
        self->savedAngularAnchorMode = self->angularAnchor.mode;
        SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
        Vu0::Q(self->acceleration) = Vu0::Zero();
        Vu0::Q(self->spinAcceleration) = Vu0::Zero();
        ReleaseTouchedPartLinks(self->world, self->touching);
        self->touching = NULL;
        SetPlacedObjectFrozen(self, 1);
    } else {
        SetPlacedObjectFrozen(self, 0);
        SetColliderAnchors(self, self->savedLinearAnchorMode, NULL, self->savedAngularAnchorMode, NULL);
    }
}

// Makes a root object of a cluster active, so that it moves and is updated (World::activeRoots and
// updatedObjects), or freezes it, unless it is so already.
static inline void SetClusterMemberActive(World* world, PlacedObject* member, s32 active)
{
    if (active == ((member->flags & PLACED_FLAG_IN_ACTIVE_LISTS) != 0)) {
        return;
    }
    if (active) {
        SetObjectTreeFrozen(member, 0);
        AppendToList(&world->activeRoots, member);
        if (member->desc->flags & CLASS_FLAG_COLLIDER) {
            AppendToList(&world->updatedObjects, member);
        }
    } else {
        SetObjectTreeFrozen(member, 1);
        RemoveFromList(&world->activeRoots, member);
        if (member->desc->flags & CLASS_FLAG_COLLIDER) {
            RemoveFromList(&world->updatedObjects, member);
        }
    }
    u64 activeBit = (u64)active << PLACED_FLAG_IN_ACTIVE_LISTS_BIT;
    member->flags = (member->flags & ~PLACED_FLAG_IN_ACTIVE_LISTS) | activeBit;
}

// Chooses each frame which clusters of root objects are active; the others are frozen. The first member to
// decide settles it: one that is forced on, or that the camera's areas see within its fade distance, makes the
// cluster active, and one that is forced off inactive. Without any the cluster is inactive.
void UpdateGroupsNearCamera(World* world)
{
    for (PlacedObject* root = (PlacedObject*)world->rootPlacedObjects.head; root;
         root = (PlacedObject*)root->rootListLink.next) {
        if (root->clusterOwner != root) {
            continue;
        }
        PlacedObject* member = (PlacedObject*)root->cluster.head;
        PlacedObject* first = member;
        // The first member that decides ends the search; member is left null when the cluster is to be inactive
        if (member) {
            do {
                Camera* camera = g_camera;
                s32 mode = member->groupMode;
                if (mode == PLACED_GROUP_MODE_FORCE_ON) {
                    break;
                }
                if (mode == PLACED_GROUP_MODE_FORCE_OFF) {
                    member = NULL;
                    break;
                }
                if ((member->visibilityMask & camera->areaMask) == camera->areaMask) {
                    f32 reach = member->outerFadeDistance + member->boundRadius;
                    u128 offset = Vu0::Sub(Vu0::Q(member->worldPos), Vu0::Q(camera->position));
                    f32 distanceSquared = Vu0::ToFpuFloat(Vu0::Dot(offset, offset));
                    if (!(reach * reach < distanceSquared)) {
                        break;
                    }
                }
                member = (PlacedObject*)member->clusterLink.next;
            } while (member);
        }
        s32 active = member != NULL;
        for (member = first; member; member = (PlacedObject*)member->clusterLink.next) {
            SetClusterMemberActive(world, member, active);
        }
    }
}

// Brings the clusters and the lists of active objects up to date, each frame.
void UpdateWorldObjectLists(World* world)
{
    RegroupQueuedObjects(world);
    UpdateGroupsNearCamera(world);
}

// Starts an activation group: finds its members under its parent and registers them as a group.
void StartActivationGroup(ActivationGroup* self)
{
    StartObject(self);
    World* world = self->world;
    ObjectSet* members = &self->members;
    members->items = (BaseObject**)AllocateFrontMemory(self->idCount * sizeof(BaseObject*));
    for (s32 i = 0; i < self->idCount; i++) {
        BaseObject* obj = FindDescendantById(world, self->ids[i], self->parent);
        if (obj) {
            members->items[members->count++] = obj;
        }
    }
    RegisterActivationGroup(world, &self->members);
}

// Adds a member's id to an activation group.
// Bug: does not test for room, so that an id past the eighth is stored over members.
void AddActivationGroupId(ActivationGroup* self, s32 id)
{
    self->ids[self->idCount++] = id;
}
