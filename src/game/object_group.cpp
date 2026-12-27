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
#define MEMBER_IS_CLONE (-1)

void InitObjectGroup(ObjectGroup* self)
{
    InitPlacedObject(self);
    AppendToList(&self->world->objectGroups, self);
}

// Returns the next member: a clone of one loaded before, or a new object that reads itself.
static inline PlacedObject* LoadGroupMember(ObjectGroup* self, BufferedStream* stream)
{
    PlacedObject* member;
    s32 classId = ReadStreamS16(stream);
    if (classId == MEMBER_IS_CLONE) {
        member = PopCloneFromBatch(self->world, ReadStreamS16(stream));
    } else {
        s32 objectId = ReadStreamS16(stream);
        member = (PlacedObject*)CreateObject(classId, self->world, NULL, objectId, ReadStreamS16(stream));
        member->desc->load(member, stream);
        PushCloneBatch(self->world, member, ReadStreamS16(stream));
    }
    return member;
}

// Reads what the level changes of one object of the group: its script scope, visibility, fade distance and
// properties.
// Bug: the fade is set on an object of any class, though only placed objects have its fields.
static inline void ReadGroupMemberOverride(ObjectGroup* self, PlacedObject* target, BufferedStream* stream)
{
    s32 scopeId = ReadStreamS16(stream);
    if (scopeId != SCRIPT_ENTRY_NONE) {
        ScriptScope* scope = GetScriptEntryScope(scopeId, self->world);
        if (target->scriptScope) {
            AddScriptScopeParent(scope, target->scriptScope);
        }
        target->scriptScope = scope;
    }
    u32 visibilityMask = ReadStreamU32(stream);
    if (target->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
        target->visibilityMask = visibilityMask;
    }
    s32 fadeMode = ReadStreamS8(stream);
    if (fadeMode == PLACED_FADE_CULL_WHOLE) {
        target->fadeCullMode = fadeMode;
        target->outerFadeDistance = ReadStreamFloat(stream);
        if (target->outerFadeDistance == FADE_DISTANCE_UNSET) {
            target->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
        }
    }
    ReadPropertyRecords(target, stream);
}

// Loads a group: its frame, its members, then what the level changes of single ones. A group of one member
// also reads the objects attached to it.
// Bug: the level's count of members is not held to the array's size.
void LoadObjectGroup(ObjectGroup* self, BufferedStream* stream)
{
    PlacedObject* members[OBJECT_GROUP_MEMBER_CAPACITY];
    PlacedObject* member;
    s32 i;

    SetListLinkOffset(&self->members, offsetof(ObjectGroupMember, next));
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    s32 memberCount = ReadStreamU8(stream);
    RecomputeObjectFrame(self);
    for (i = 0; i < memberCount; i++) {
        member = LoadGroupMember(self, stream);
        ObjectGroupMember* link = (ObjectGroupMember*)AllocateZeroedFrontMemory(sizeof(ObjectGroupMember));
        link->member = member;
        link->groupId = self->id;
        member->groupRecord = link;
        AppendToList(&self->members, link);
        members[i] = member;
    }
    // Each override names a member, or an object under one, by its id.
    // Bug: when no object has the id, the override is applied through a null pointer.
    s32 overrideCount = ReadStreamU8(stream);
    for (s32 j = 0; j < overrideCount; j++) {
        PlacedObject* target = NULL;
        s32 memberId = ReadStreamS16(stream);
        for (i = 0; i < memberCount; i++) {
            member = members[i];
            if (member->id == memberId) {
                target = member;
            } else if (member->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                target = (PlacedObject*)FindFirstObjectById(
                    self->world, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, memberId, member);
            }
            if (target) {
                break;
            }
        }
        ReadGroupMemberOverride(self, target, stream);
    }
    for (i = 0; i < memberCount; i++) {
        member = members[i];
        if (member->desc->reframe) {
            member->desc->reframe(member, self);
        }
        member->desc->reparent(member, self->parent);
    }
    if (memberCount == 1) {
        LoadChildObjects(self->world, self, stream);
        if (!IsListEmpty(&self->children)) {
            ListWalk walk(&self->children);
            member = members[0];
            while (PlacedObject* child = NextInList<PlacedObject>(&walk)) {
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
    for (ObjectGroupMember* oldLink = (ObjectGroupMember*)oldMembers.head; oldLink; oldLink = oldLink->next) {
        PlacedObject* copy = (PlacedObject*)self->parent->children.head;
        while (copy && copy->groupRecord != oldLink) {
            copy = (PlacedObject*)copy->next;
        }
        ObjectGroupMember* link = (ObjectGroupMember*)AllocateZeroedFrontMemory(sizeof(ObjectGroupMember));
        link->groupId = self->id;
        if (copy) {
            link->member = copy;
            copy->groupRecord = link;
        } else {
            link->member = oldLink->member;
        }
        AppendToList(&self->members, link);
    }
}

void StartObjectGroup(ObjectGroup* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}
