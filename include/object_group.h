// SPDX-License-Identifier: CC0-1.0
// ObjectGroup (g_objectGroupClass): placed objects loaded together and known by one id, the
// group's. The level data repeats a group by naming the clones of its members (LoadObjectGroup). The
// group itself leaves the level once it has started; its members stay, each answering to the group's
// id through its group record (BaseObject::groupRecord).
#ifndef OBJECT_GROUP_H
#define OBJECT_GROUP_H

#include "placed_object.h"

struct ObjectGroup;

// A member of a group (ObjectGroup::members). The member's groupRecord points to it, so it starts like
// an ObjectGroupRecord (base_object.h).
struct ObjectGroupMember {
    PlacedObject* object;
    s32 groupId;
    ObjectGroupMember* next;
    ObjectGroupMember* prev;
};

struct ObjectGroupListLink {
    ObjectGroup* next;
    ObjectGroup* prev;
};

struct ObjectGroup : PlacedObject {
    ObjectList members;     // ObjectGroupMember
    ObjectGroupListLink groupLink; // the link in World::objectGroups
    u8 reserved[12];
};

typedef char check_ObjectGroup[sizeof(ObjectGroup) == 0x2F0 ? 1 : -1];

#endif
