// SPDX-License-Identifier: CC0-1.0
// Finding objects in the world (object_finder.h): by id and by class, in a scope around another object, and the
// common ancestor of two.
#include "common.h"
#include "class_id.h"
#include "object_group.h"
#include "world.h"
#include "base_object.h"
#include "scope_marker.h"
#include "object_finder.h"
#include "functions/object_class.h"
#include "functions/base_object.h"
#include "functions/object_finder.h"
#include "functions/global_tables.h"

// No common ancestor met yet in a nearest search (OBJECT_SEARCH_NEAREST).
#define SEARCH_NO_LEVEL 0x7FFFFFFF
// The factor that spreads the ids over the world's hash lists.
#define OBJECT_HASH_PRIME 611957
// PlacedObject::mark in PlacedObject::flags.
#define SEARCH_MARK_SHIFT 42
#define SEARCH_MARK_MASK 0xF

// Returns the list of the world's hash table that holds the objects of an id, among others.
ObjectList* GetObjectHashList(World* world, s32 id)
{
    return &world->hashLists[(id * OBJECT_HASH_PRIME) & (ARRAY_COUNT(world->hashLists) - 1)];
}

// Adds an object to those found, except an unattached one when takeUnattached is 0. count goes on past max, but only
// max objects are stored.
static inline void AddFoundObject(PlacedObject* object, s32 takeUnattached, s32 max, s32* count, PlacedObject** found)
{
    if (takeUnattached == 0 && !IsObjectAttached(object)) {
        return;
    }
    if (*count < max) {
        found[*count] = object;
    }
    (*count)++;
}

// Returns PlacedObject::mark: an object's number in root's chain of ancestors, 0 when it is not in it.
static inline u32 GetSearchMark(PlacedObject* object)
{
    return (s32)(object->flags >> SEARCH_MARK_SHIFT) & SEARCH_MARK_MASK;
}

// Returns the id of the group of the nearest group member among an object and its ancestors, or -1.
static inline s32 GetNearestGroupId(PlacedObject* object)
{
    s32 groupId = -1;
    if (object) {
        for (PlacedObject* chain = object; chain; chain = chain->parent) {
            if (chain->groupRecord) {
                groupId = chain->groupRecord->groupId;
                break;
            }
        }
    }
    return groupId;
}

// Returns where the chain of an object's placed ancestors starts: at the object, or at its parent when it is not placed
// itself. Null for no object.
static inline PlacedObject* GetAncestorChain(BaseObject* object)
{
    if (object && !(object->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
        return object->parent;
    }
    return (PlacedObject*)object;
}

// Adds an object to those found if it is in the scope a search asks for. While a search runs, root's ancestors are
// numbered in PlacedObject::mark (1 for root itself, or for its parent when root is not placed), so the first mark met
// going up from the object is that of their nearest common ancestor. fromGroup is set for an object found through its
// group's id, which may then pass its own group record.
void CollectObjectInSearchScope(PlacedObject* self, s32 scope, s32 takeUnattached, s32 fromGroup, PlacedObject* root, s32 max,
                                s32* count, PlacedObject** found, s32* nearestLevel)
{
    PlacedObject* up;
    switch (scope) {
    case OBJECT_SEARCH_CHILDREN:
        if (self->groupRecord && fromGroup == 0) {
            return;
        }
        if (self->parent == root) {
            break;
        }
        return;
    case OBJECT_SEARCH_DESCENDANTS:
        if (self->groupRecord && fromGroup == 0) {
            return;
        }
        for (up = self->parent; up; up = up->parent) {
            switch (up->mark) {
            case 0:
                if (up->groupRecord) {
                    return;
                }
                break;
            case 1:
                AddFoundObject(self, takeUnattached, max, count, found);
                return;
            default:
                return;
            }
        }
        return;
    case OBJECT_SEARCH_ANCESTORS:
        if ((self->desc->flags & CLASS_FLAG_PLACED_OBJECT) && self->mark != 0) {
            break;
        }
        return;
    // Those whose common ancestor with root is nearest to root; an object without one counts only while no other
    // has been found. The only group record passed on the way is that of root's own group.
    case OBJECT_SEARCH_NEAREST: {
        PlacedObject* stop = NULL;
        for (up = self->desc->flags & CLASS_FLAG_PLACED_OBJECT ? self : self->parent; up; up = up->parent) {
            if (up->mark != 0) {
                u32 level = GetSearchMark(up);
                if (level <= *nearestLevel) {
                    if (level < *nearestLevel) {
                        *nearestLevel = level;
                        *count = 0;
                        *found = NULL;
                    }
                    AddFoundObject(self, takeUnattached, max, count, found);
                    return;
                }
            }
            if (up == stop) {
                return;
            }
            if (up->groupRecord && (up != self || fromGroup == 0)) {
                // The group must be the one nearest root; the walk then stops at its parent.
                s32 rootGroupId = GetNearestGroupId(root);
                if (up->groupRecord->groupId != rootGroupId) {
                    return;
                }
                stop = up->parent;
            }
        }
        if (*nearestLevel != SEARCH_NO_LEVEL) {
            return;
        }
        break;
    }
    case OBJECT_SEARCH_WORLD:
        break;
    default:
        return;
    }
    AddFoundObject(self, takeUnattached, max, count, found);
}

// Collects the objects of an id, or the members of a group of that id, that are in a scope around root
// (ObjectSearchFlags). Returns how many there are, at most max unless the true count is asked for.
// Without a root the scopes of descendants and nearest are the whole world, and that of ancestors is empty.
s32 GatherObjectsWithId(World* host, s32 flags, s32 id, BaseObject* rootObject, s32 max, void* foundObjects)
{
    PlacedObject* root = (PlacedObject*)rootObject;
    PlacedObject** found = (PlacedObject**)foundObjects;
    ScopeMarker marker;
    GetObjectHashList(host, id); // the result is not used
    if (id == OBJECT_ID_NONE) {
        return 0;
    }
    s32 scope = flags & OBJECT_SEARCH_SCOPE_MASK;
    s32 nearestLevel;
    PlacedObject* chainStart;
    PlacedObject* chain;
    switch (scope) {
    case OBJECT_SEARCH_DESCENDANTS:
    case OBJECT_SEARCH_ANCESTORS:
    case OBJECT_SEARCH_NEAREST: {
        chainStart = GetAncestorChain(root);
        s32 depth = 0;
        for (chain = chainStart; chain; chain = chain->parent) {
            chain->mark = ++depth;
        }
        nearestLevel = SEARCH_NO_LEVEL;
        if (!root) {
            if (scope == OBJECT_SEARCH_ANCESTORS) {
                return 0;
            }
            scope = OBJECT_SEARCH_WORLD;
        }
        break;
    }
    default:
        chainStart = NULL;
        break;
    }
    s32 count = 0;
    for (BaseObject* obj = (BaseObject*)GetObjectHashList(host, id)->head; obj; obj = obj->nextHashed) {
        if (obj->id != id) {
            continue;
        }
        if (obj->desc->flags & CLASS_FLAG_OBJECT_GROUP) {
            for (ObjectGroupMember* link = (ObjectGroupMember*)((ObjectGroup*)obj)->members.head; link; link = link->next) {
                CollectObjectInSearchScope(link->member, scope, flags & OBJECT_SEARCH_UNATTACHED, 1, root, max, &count,
                                           found, &nearestLevel);
            }
        } else if (!obj->groupRecord || obj->groupRecord->groupId != obj->id) {
            CollectObjectInSearchScope((PlacedObject*)obj, scope, flags & OBJECT_SEARCH_UNATTACHED, 0, root, max, &count,
                                       found, &nearestLevel);
        }
    }
    for (chain = chainStart; chain; chain = chain->parent) {
        chain->mark = 0;
    }
    if (!(flags & OBJECT_SEARCH_TRUE_COUNT) && max < count) {
        count = max;
    }
    return count;
}

// Returns the first object of an id in a scope around root, or null.
BaseObject* FindFirstObjectById(World* self, s32 flags, s32 id, BaseObject* root)
{
    BaseObject* out = NULL;
    GatherObjectsWithId(self, flags | OBJECT_SEARCH_TRUE_COUNT, id, root, 1, &out);
    return out;
}

// Returns the object of an id nearest to root in the tree, or null.
BaseObject* FindNearestObjectById(World* self, s32 id, BaseObject* root)
{
    BaseObject* out = NULL;
    GatherObjectsWithId(self, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_NEAREST, id, root, 1, &out);
    return out;
}

// Returns the first object of an id among root's descendants, or null.
BaseObject* FindDescendantById(World* self, s32 id, BaseObject* root)
{
    BaseObject* out = NULL;
    GatherObjectsWithId(self, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS, id, root, 1, &out);
    return out;
}

// Whether the class at an index of the class table is the class of an id or one derived from it.
s32 IsClassOfKind(s32 index, s32 classId)
{
    return IsClassHeadOfKind(g_classDescriptorTable[index], classId);
}

// Collects the objects of a class and those derived from it that are in a scope around root
// (ObjectSearchFlags). Returns how many there are, at most max unless the true count is asked for.
s32 GatherObjectsOfClass(World* world, s32 flags, s32 classId, BaseObject* rootObject, s32 max, void* foundObjects)
{
    PlacedObject* root = (PlacedObject*)rootObject;
    PlacedObject** found = (PlacedObject**)foundObjects;

    if (classId == CLASS_NONE) {
        return 0;
    }
    // A search for children, the one scope with neither bit, needs a root.
    if (!root && (flags & (OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_NEAREST)) == 0) {
        return 0;
    }
    s32 scope = flags & OBJECT_SEARCH_SCOPE_MASK;
    s32 count = 0;
    PlacedObject* obj;
    if (scope == OBJECT_SEARCH_ANCESTORS) {
        // Bug: obj, which should start at root, is not set.
        if (!(obj->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            obj = obj->parent;
        }
        for (; obj; obj = obj->parent) {
            if (IsObjectOfKind(obj, classId)) {
                AddFoundObject(obj, flags & OBJECT_SEARCH_UNATTACHED, max, &count, found);
            }
        }
    } else if (scope == OBJECT_SEARCH_CHILDREN && !(flags & OBJECT_SEARCH_UNATTACHED)) {
        if (!(root->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            return 0;
        }
        // Taken without a test: a child on root's list is in the live tree whenever root is.
        for (obj = (PlacedObject*)root->children.head; obj; obj = (PlacedObject*)obj->next) {
            if (IsObjectOfKind(obj, classId)) {
                AddFoundObject(obj, 1, max, &count, found);
            }
        }
    } else {
        s32 nearestLevel;
        PlacedObject* chainStart;
        PlacedObject* chain;
        switch (scope) {
        case OBJECT_SEARCH_DESCENDANTS:
        case OBJECT_SEARCH_ANCESTORS:   // handled above
        case OBJECT_SEARCH_NEAREST: {
            chainStart = GetAncestorChain(root);
            chain = chainStart;
            s32 depth = 0;
            while (chain) {
                chain->mark = ++depth;
                chain = chain->parent;
            }
            nearestLevel = SEARCH_NO_LEVEL;
            break;
        }
        default:
            chainStart = NULL;
            break;
        }
        // Bug: this takes the derived classes to follow the class in the table, but LevelExit, a PlacedObject, comes
        // after classes that are none, so a search for PlacedObject misses it.
        for (u32 classIndex = classId; classIndex < ARRAY_COUNT(world->objectsByClass)
            && IsClassOfKind(classIndex, classId); classIndex++) {
            for (obj = (PlacedObject*)world->objectsByClass[classIndex]; obj; obj = (PlacedObject*)obj->nextOfClass) {
                CollectObjectInSearchScope(obj, scope, flags & OBJECT_SEARCH_UNATTACHED, 0, root, max, &count, found,
                                           &nearestLevel);
            }
        }
        for (chain = chainStart; chain; chain = chain->parent) {
            chain->mark = 0;
        }
    }
    if (!(flags & OBJECT_SEARCH_TRUE_COUNT) && max < count) {
        count = max;
    }
    return count;
}

// Returns the first object of a class in a scope around root, or null.
PlacedObject* FindFirstObjectOfClass(World* self, s32 flags, s32 classId, BaseObject* root)
{
    PlacedObject* out = NULL;
    GatherObjectsOfClass(self, flags | OBJECT_SEARCH_TRUE_COUNT, classId, root, 1, &out);
    return out;
}

// Returns the lowest object in the tree that both are, or are under, or null.
PlacedObject* FindCommonAncestor(PlacedObject* object, PlacedObject* other)
{
    for (PlacedObject* mine = object; mine; mine = mine->parent) {
        for (PlacedObject* theirs = other; theirs; theirs = theirs->parent) {
            if (mine == theirs) {
                return mine;
            }
        }
    }
    return NULL;
}
