// SPDX-License-Identifier: CC0-1.0
// The object groups (object_group.h): a group's members are loaded with it, new or as clones of ones loaded
// before, and a copy of the group finds the copies of its members.
#include "common.h"
#include "class_id.h"
#include "list_walk.h"
#include "math_constants.h"
#include "object_finder.h"
#include "object_group.h"
#include "object_motion.h"
#include "world.h"
#include "functions/buffered_stream.h"
#include "functions/object_finder.h"
#include "functions/heap.h"
#include "functions/object_list.h"
#include "functions/script_entries.h"
#include "functions/placed_object.h"
#include "functions/object_loading.h"
#include "functions/script_machine.h"
#include "functions/world.h"
#include "functions/object_group.h"

// The most members a group is loaded with.
#define OBJECT_GROUP_MEMBER_CAPACITY 64

// Stands in the level data in place of a member's class id: the member is a clone.
#define MEMBER_IS_CLONE -1

void InitObjectGroup(ObjectGroup* self)
{
    InitPlacedObject(self);
    AppendToList(&self->world->objectGroups, self);
}

// Loads a group: its frame, its members, each a clone of one loaded before or a new object that
// reads itself, then what a level changes of single members (script scope, visibility, fade
// distance, properties). A group of one member also reads the objects attached to it.
void LoadObjectGroup(ObjectGroup* self, BufferedStream* stream)
{
    PlacedObject* members[OBJECT_GROUP_MEMBER_CAPACITY];
    PlacedObject* object;
    s32 i;

    SetListLinkOffset(&self->members, offsetof(ObjectGroupMember, next));
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    s32 memberCount = ReadStreamU8(stream);
    RecomputeObjectFrame(self);
    for (i = 0; i < memberCount; i++) {
        s32 classId = ReadStreamS16(stream);
        if (classId == MEMBER_IS_CLONE) {
            object = PopCloneFromBatch(self->world, ReadStreamS16(stream));
        } else {
            s32 objectId = ReadStreamS16(stream);
            object = (PlacedObject*)CreateObject(classId, self->world, NULL, objectId, ReadStreamS16(stream));
            object->desc->load(object, stream);
            PushCloneBatch(self->world, object, ReadStreamS16(stream));
        }
        ObjectGroupMember* member = (ObjectGroupMember*)AllocateZeroedFrontMemory(sizeof(*member));
        member->object = object;
        member->groupId = self->id;
        object->groupRecord = (ObjectGroupRecord*)member;
        AppendToList(&self->members, member);
        members[i] = object;
    }
    // Each override names a member, or an object under one, by its id.
    s32 overrideCount = ReadStreamU8(stream);
    for (s32 j = 0; j < overrideCount; j++) {
        PlacedObject* target = NULL;
        f32 noFadeLimit = DEFAULT_OUTER_FADE_DISTANCE;
        s32 memberId = ReadStreamS16(stream);
        for (i = 0; i < memberCount; i++) {
            object = members[i];
            if (object->id == memberId) {
                target = object;
            } else if (object->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                target = (PlacedObject*)FindFirstObjectById(
                    self->world, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, memberId, object);
            }
            if (target) {
                break;
            }
        }
        s32 scopeId = ReadStreamS16(stream);
        if (scopeId != OBJECT_ID_NONE) {
            ScriptScope* scope = GetScriptEntryScope(scopeId, self->world);
            if (target->scriptScope) {
                AddScriptScopeParent(scope, target->scriptScope);
            }
            target->scriptScope = scope;
        }
        s32 visibilityMask = ReadStreamU32(stream);
        if (target->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            target->visibilityMask = visibilityMask;
        }
        s32 fadeMode = ReadStreamS8(stream);
        if (fadeMode == PLACED_FADE_CULL_WHOLE) {
            target->fadeCullMode = fadeMode;
            target->outerFadeDistance = ReadStreamFloat(stream);
            if (target->outerFadeDistance == FADE_DISTANCE_UNSET) {
                target->outerFadeDistance = noFadeLimit;
            }
        }
        ReadPropertyRecords(target, stream);
    }
    for (i = 0; i < memberCount; i++) {
        PlacedObject* member = members[i];
        if (member->desc->reframe) {
            member->desc->reframe(member, self);
        }
        member->desc->reparent(member, self->parent);
    }
    if (memberCount == 1) {
        LoadChildObjects(self->world, self, stream);
        if (!IsListEmpty(&self->children)) {
            ListWalk frame(&self->children);
            PlacedObject* member = members[0];
            PlacedObject* child;
            while ((child = NextInList<PlacedObject>(&frame))) {
                child->desc->reparent(child, member);
            }
        }
    }
    self->desc->removeFromParent(self);
    self->desc->addToParent(self);
}

// Copies a group whose members were copied before it: the copy's members are the objects under its
// parent whose group record is still the original's; a member with no copy is shared.
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src)
{
    ObjectGroupListLink groupLink = self->groupLink;
    CopyPlacedObject(self, src);
    self->groupLink = groupLink;
    ObjectList oldMembers = self->members;
    ClearList(&self->members);
    ListFrame frame;
    for (ObjectGroupMember* oldMember = (ObjectGroupMember*)oldMembers.head; oldMember; oldMember = oldMember->next) {
        PlacedObject* copy = (PlacedObject*)self->parent->children.head;
        while (copy && copy->groupRecord != (ObjectGroupRecord*)oldMember) {
            copy = (PlacedObject*)copy->next;
        }
        ObjectGroupMember* member = (ObjectGroupMember*)AllocateZeroedFrontMemory(sizeof(ObjectGroupMember));
        member->groupId = self->id;
        if (copy) {
            member->object = copy;
            copy->groupRecord = (ObjectGroupRecord*)member;
        } else {
            member->object = oldMember->object;
        }
        AppendToList(&self->members, member);
    }
}

void StartObjectGroup(ObjectGroup* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}
