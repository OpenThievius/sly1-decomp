// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1A7FE8 to 0x1AA268, built whole (config/us/files.tsv): the object pool
// (class 0x8C, from its init method InitObjectPool), the agent of class 0x0D, and the set-up,
// update and drawing of the 37 screen elements (InstallScreenElements ... InitScreenElement), whose objects
// it defines. Its .rodata is the FLT_MAX literal of InitObjectPool (0x24CBC4); its .data
// (0x26C3E0 to 0x274398) is the per-element placement table g_elementPlaces, then the 37 screen
// objects, uninitialised (zero, filled at run time by InstallScreenElements), which GCC puts at the end
// of the file's .data in definition order. Its name is ours, after its first and largest family,
// the object pool.
#include "common.h"
#include "player_state.h"
#include "agent_state.h"
#include "asm_functions.h"
#include "attachment.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/font.h"

#include "switched_collider.h"
#include "list_iter.h"
#include "world.h"
#include "object_pool.h"
#include "child_group_object.h"
#include "masked_collider.h"
#include "point_object.h"
#include "transform_object.h"
#include "screen_element.h"
#include "font.h"
#include "shapes.h"
#include "game_clock.h"
#include "game_progress.h"
#include "text_reader.h"
#include "globals.h"
#include "asm_func.h"
#include "vu0.h"
#include "object_finder.h"
#include "memory_card.h"
#include "pad_record.h"
#include "screen_fade.h"
#include "functions/agent.h"
#include "functions/arc_element.h"
#include "functions/collider.h"
#include "functions/commentary_best_time.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/item_column.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/mode_walker.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/screen_element.h"
#include "functions/selection_menus.h"
#include "functions/text_format.h"
#include "functions/binocucom.h"
#include "functions/warp_menu.h"
#include "functions/sound_system.h"
#include "functions/world.h"
#include "placed_object.h"
#include "object_event.h"
#include "object_message.h"
#include "hit_target.h"
#include "value_range.h"

#define OBJECT_POOL_MAX_ENTRIES 4           // the entries AddObjectPoolEntry makes room for
#define OBJECT_POOL_MAX_REACH 20000.0f      // the default upper clamp of a shot's reach
#define OBJECT_POOL_DEFAULT_LIFETIME 5.0f   // seconds a launched child group lives by default
#define OBJECT_POOL_NO_LEAD_LIMIT 3.4028235e+38f    // FLT_MAX: no upper clamp on the lead time
#define OBJECT_POOL_SHARE_LINK_OFFSET 0x18  // the link of a share record in its owner's list of sharers
#define OBJECT_POOL_EVENT_LAUNCH 0xD        // the script event a launch sends (TriggerScriptEvent)
#define OBJECT_POOL_CLASS_FLAG_COLLIDER 0x2 // BaseObjectDescriptor::flags: class 0x03 (colliders) and below
#define PANDA_KING_MESSAGE_HIT 6            // SlotMessage::kind of the hit message (where, which way) [inference]
#define PAD_ROUTING_SCREEN_FADE 4           // g_padRouting: the screen fade reads the live pad [inference]

// The classes (config/us/classes.tsv) the pool tells apart among the objects it finds and launches.
enum ObjectPoolClass {
    OBJECT_POOL_CLASS_PLACED_OBJECT = 0x02,     // placed_object.h
    OBJECT_POOL_CLASS_AGENT = 0x08,             // the guards
    OBJECT_POOL_CLASS_CONE_GUARD = 0x0A,        // a guard with a sight cone (cone_guard.cpp)
    OBJECT_POOL_CLASS_MASKED_COLLIDER = 0x20,
    OBJECT_POOL_CLASS_CHILD_GROUP = 0x3B,       // child_group_object.h
    OBJECT_POOL_CLASS_CONTACT_LIST = 0x3C,      // a shot that flies at a point (ContactListObject)
    OBJECT_POOL_CLASS_GLIDER = 0x3D,            // a contact-list object without gravity (ContactListGlider)
    OBJECT_POOL_CLASS_TIMED_SHOT = 0x3E,        // a contact-list object launched along its heading
    OBJECT_POOL_CLASS_TRANSFORM_OBJECT = 0x73,  // a frame (transform_object.h)
    OBJECT_POOL_CLASS_AIM_SPOT = 0x75,
    OBJECT_POOL_CLASS_POINT_OBJECT = 0x7E,      // point_object.h
};

struct ReleasedObject;

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

extern ElementPlaceTable g_elementPlaces;
extern ScreenElement* const g_screenElements[];   // the 37 elements by ScreenElementIndex
extern const Fn_Table g_livesCaptionMethods[];
extern const Fn_Table g_clueBottleCaptionMethods[];
extern const Fn_Table g_keyCountCaptionMethods[];
extern const Fn_Table g_coinCountCaptionMethods[];
extern const Fn_Table g_pairControllerCountCaptionMethods[];
extern const Fn_Table g_minigameCountCaptionMethods[];
extern const Fn_Table g_nitroCountCaptionMethods[];
extern const Fn_Table g_racePlaceCaptionMethods[];
extern const Fn_Table g_raceLapCaptionMethods[];
extern const Fn_Table g_hitCountCaptionAMethods[];
extern const Fn_Table g_hitCountCaptionBMethods[];
extern const Fn_Table g_swampSkiffFuelCaptionMethods[];
extern const Fn_Table g_completionPercentCaptionMethods[];
extern const Fn_Table g_firstTallyCaptionMethods[];
extern const Fn_Table g_secondTallyCaptionMethods[];
extern const Fn_Table g_gaugeBarElementMethods[];
extern const Fn_Table g_pointerTextCaptionMethods[];
extern const Fn_Table g_copiedTextCaptionMethods[];
extern const Fn_Table g_hintGlyphElementMethods[];
extern const Fn_Table g_titleElementMethods[];
extern const Fn_Table g_promptElementMethods[];
extern const Fn_Table g_timerElementMethods[];
extern const Fn_Table g_letterboxElementMethods[];
extern const Fn_Table g_letterGlyphElementMethods[];
extern const Fn_Table g_cyclingGlyphElementMethods[];
extern const Fn_Table g_pauseMenuElementMethods[];
extern const Fn_Table g_stackedCaptionGroupMethods[];
extern const Fn_Table g_arcElementMethods[];
extern const Fn_Table g_binocucomScreenMethods[];
extern const Fn_Table g_spinningSpriteElementMethods[];
extern const Fn_Table g_mapScreenListMethods[];
extern const Fn_Table g_selectionCaptionMethods[];
extern const Fn_Table g_movieSelectorMethods[];
extern const Fn_Table g_timerCaptionMethods[];

void ClearObjectPoolChoice(ObjectPool* self);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void InitScreenElement();
void SpawnObjectPoolCopies(ObjectPool* self);
void GetObjectPoolLaunchTransform(ObjectPoolLaunch* self, Vec4* pos, Vec4* rot, void* frame);
void ComputeObjectPoolTargetPoint(ObjectPoolTarget* self, Vec4* target, Vec4* out, void* to);
void GetObjectPoolHeadingYaw(ObjectPoolHeading* self, f32* out, void* frame);
void GetObjectPoolHeadingPitch(ObjectPoolHeading* self, f32* out, void* frame);

// The list walk (list_iter.h): push a frame, step through the elements, pop it.
struct ListWalkEnd {
    static void Of(ListFrame* it)
    {
        g_activeListFrames = it->prev;
    }
};

// Data defined by this file.
ElementPlaceTable g_elementPlaces = {
    {
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 20.0f, 2, -1, -1 },
        { -18.0f, 20.0f, 1, -1, -1 },
        { -18.0f, 20.0f, 1, 4, 2 },
        { 18.0f, 20.0f, 0, -1, -1 },
        { -18.0f, 20.0f, 1, 5, 2 },
        { -18.0f, 20.0f, 1, -1, -1 },
        { 18.0f, 20.0f, 2, 6, 2 },
        { 0.0f, 20.0f, 2, 3, 2 },
        { -18.0f, 20.0f, 2, 5, 2 },
        { -18.0f, 20.0f, 2, 5, 2 },
        { 18.0f, 20.0f, 2, 6, 2 },
        { 18.0f, 20.0f, 0, -1, -1 },
        { 18.0f, 20.0f, 0, -1, -1 },
        { 18.0f, -20.0f, 0, -1, -1 },
        { 18.0f, -20.0f, 0, 16, 3 },
        { 18.0f, -20.0f, -1, -1, -1 },
        { -18.0f, -20.0f, 1, -1, -1 },
        { -18.0f, -20.0f, 1, 19, 3 },
        { 18.0f, -20.0f, 0, 18, 3 },
        { 18.0f, -20.0f, -1, -1, -1 },
        { 0.0f, -40.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 1.0f, -20.0f, 0, -1, -1 },
        { -1.0f, -20.0f, 1, -1, -1 },
        { -18.0f, 20.0f, 2, -1, -1 },
        { 18.0f, 20.0f, 2, -1, -1 },
        { 18.0f, 20.0f, 2, -1, -1 },
        { -18.0f, -20.0f, 3, -1, -1 },
        { 18.0f, 20.0f, -1, -1, -1 },
        { 18.0f, -20.0f, 2, -1, -1 },
        { 18.0f, -20.0f, 2, -1, -1 },
        { 18.0f, -20.0f, 3, -1, -1 },
        { 0.0f, -20.0f, 3, -1, -1 },
    },
    0,
};

// The 37 screen objects, in address order (g_screenElements lists them in another order). They have
// no initialiser: InstallScreenElements installs their tables at run time.
CounterCaption g_livesCaption;
CounterCaption g_clueBottleCaption;
CounterCaption g_keyCountCaption;
CounterCaption g_coinCountCaption;
CounterCaption g_pairControllerCountCaption;
CounterCaption g_minigameCountCaption;
CounterCaption g_raceLapCaption;
CounterCaption g_nitroCountCaption;
CounterCaption g_racePlaceCaption;
CounterCaption g_hitCountCaptionA;
CounterCaption g_hitCountCaptionB;
GaugeBar g_gaugeBarElement;
CounterCaption g_swampSkiffFuelCaption;
TimerElement g_timerElement;
SprintCaption g_timerCaption;
ButtonHintElement g_buttonHintElement;
PointerTextCaption g_pointerTextCaption;
CopiedTextCaption g_copiedTextCaption;
HintGlyphElement g_hintGlyphElement;
WarpPageList g_mapScreenList;
ObjectScreenCaption g_selectionCaption;
MovieSelector g_movieSelector;
PauseMenu g_pauseMenuElement;
BinocucomScreen g_binocucomScreen;
AimReticle g_spinningSpriteElement;
HeldItemSparkle g_leftArcElement;
HeldItemSparkle g_rightArcElement;
LetterboxElement g_letterboxElement;
CounterCaption g_firstTallyCaption;
CounterCaption g_secondTallyCaption;
TitleElement g_titleElement;
PromptElement g_promptElement;
StackedCaptionGroup g_stackedCaptionGroup;
BeatGlyphElement g_mzRubyCallGlyphElement;
BeatGlyphElement g_mzRubyResponseGlyphElement;
CyclingGlyphElement g_cyclingGlyphElement;
CounterCaption g_completionPercentCaption;

// Sets an object pool's defaults: the four ids to -1, its records cleared (the launch record with
// an identity rotation, the target record with the distance as the reach clamped to 20000 and no
// upper clamp on the lead time, the heading record), a 5 s lifetime, and queues
// SpawnObjectPoolCopies. Slot 0.
void InitObjectPool(ObjectPool* self)
{
    InitObject(self);
    ObjectPoolLaunch* launch = &self->launch;
    self->launchSourceId = -1;
    self->targetId = -1;
    self->headingSourceId = -1;
    self->frameId = -1;
    (void)FillMemory(launch, 0, sizeof(ObjectPoolLaunch));
    launch->rot = g_identityMatrix;
    (void)FillMemory(&self->target, 0, sizeof(ObjectPoolTarget));
    // The reach is the distance itself (0 + 1 d + 0 d^2), clamped to 0..20000
    TimePolynomial* reach = &self->target.reachPolynomial;
    reach->x = 0.0f;
    reach->y = 1.0f;
    reach->z = 0.0f;
    self->target.reachRange.lo = 0.0f;
    self->target.reachRange.hi = OBJECT_POOL_MAX_REACH;
    (void)FillMemory(&self->heading, 0, sizeof(ObjectPoolHeading));
    f32 unbounded = OBJECT_POOL_NO_LEAD_LIMIT;
    self->launch.lifetime = OBJECT_POOL_DEFAULT_LIFETIME;
    self->idsResolved = 0;
    self->target.leadTime.hi = unbounded;
    AppendQueuedCall(self->world, (void*)SpawnObjectPoolCopies, self, 0, 0);
}

// Slot 7 of the object pool: unregisters the object and clears the chosen item.
void UnregisterObjectPool(ObjectPool* self)
{
    UnregisterObject(self);
    ClearObjectPoolChoice(self);
}

// The pool's shared record, allocated (zeroed, pointing back at the pool) on first use.
void* GetObjectPoolShare(ObjectPool* self)
{
    if (self->share == 0) {
        ObjectPoolShare* share = (ObjectPoolShare*)AllocateZeroedFrontMemory(sizeof(ObjectPoolShare));
        self->share = share;
        share->owner = self;
    }
    return self->share;
}

// Appends an entry (id, count and the keep and enabled flags) to the pool, allocating room for
// OBJECT_POOL_MAX_ENTRIES entries on first use. Level data calls it.
void AddObjectPoolEntry(ObjectPool* self, s32 id, s32 count, s32 keepsObjects, s32 enabled)
{
    if (self->entries == 0) {
        self->entries = (ObjectPoolEntry*)AllocateZeroedFrontMemory(OBJECT_POOL_MAX_ENTRIES * sizeof(ObjectPoolEntry));
    }
    ObjectPoolEntry* entry = &self->entries[self->entryCount++];
    entry->id = id;
    entry->count = count;
    // Written as two one-bit fields, each cleared then set from bit 0 of its argument
    entry->flags = (entry->flags & ~OBJECT_POOL_ENTRY_FLAG_KEEP) | (keepsObjects & 1);
    entry->flags = (entry->flags & ~OBJECT_POOL_ENTRY_FLAG_ENABLED) | ((enabled & 1) << 1);
}

// Makes the pool's share record the owner of the shared set: its sharers become a list of the
// copies' share records.
static inline void BecomeObjectPoolShareOwner(ObjectPool* pool)
{
    pool->share->role = OBJECT_POOL_SHARE_ROLE_OWNER;
    SetListLinkOffset(&pool->share->sharers, OBJECT_POOL_SHARE_LINK_OFFSET);
}

// Takes a freshly made (or the original) pool object out of play until the pool releases it: its
// post-load and start methods, then off its parent and out of the world.
static inline void ParkPoolObject(PlacedObject* object)
{
    if (object->desc->postLoad != 0) object->desc->postLoad(object);
    object->desc->start(object);
    object->desc->reparent(object, 0);
    object->desc->removeFromParent(object);
}

// Set-up of the pool's objects, queued by InitObjectPool: for each entry finds the original
// object by id and creates copies of it up to the entry's count (fewer when the pool shares its
// objects with copies of itself), parking each one and recording them in the entry's list.
void SpawnObjectPoolCopies(ObjectPool* self)
{
    s32 i;
    // A pool shared with copies of itself keeps each entry's starting pose
    if (self->share != 0) {
        if (self->share->shared != 0) {
            self->share->savedPoses = (ObjectPoolPose*)AllocateFrontMemory(self->entryCount * sizeof(ObjectPoolPose));
        }
    }
    for (i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        PlacedObject* original = (PlacedObject*)FindFirstObjectById(self->world, 4, entry->id, self);
        s32 slots;
        s32 copies;
        if (original == 0) {
            entry->count = 0;
            continue;
        }
        // Shared: the owner (the first to get here takes the role) leaves a slot for each
        // sharing pool's own object and copies the rest; a sharer makes none
        if (self->share != 0 && self->share->shared != 0) {
            switch (self->share->role) {
            case OBJECT_POOL_SHARE_ROLE_SHARER:
                slots = 0;
                copies = 0;
                break;
            case OBJECT_POOL_SHARE_ROLE_NONE:
                BecomeObjectPoolShareOwner(self);
                // fall through
            case OBJECT_POOL_SHARE_ROLE_OWNER: {
                s32 sharerCount = CountListItems(&self->share->sharers);
                s32 needed = sharerCount + 1;
                if (needed < entry->count) needed = entry->count;
                slots = needed;
                copies = slots - sharerCount - 1;
                break;
            }
            }
        } else {
            slots = entry->count;
            copies = slots - 1;
        }
        // The original and its copies, each parked until the pool releases it
        if (slots != 0) entry->objects = (void**)AllocateFrontMemory(slots * sizeof(void*));
        entry->objects[entry->total++] = original;
        if (copies > 0) {
            s32 left = copies;
            do {
                PlacedObject* copy = (PlacedObject*)CreateObjectCopy(original, original->world, original->parent);
                entry->objects[entry->total++] = copy;
                ParkPoolObject(copy);
            } while (--left);
        }
        ParkPoolObject(original);
        // A shared pool remembers the original's starting position and angles
        if (self->share != 0 && self->share->shared != 0) {
            ObjectPoolPose* saved = &self->share->savedPoses[i];
            saved->pos = original->initialPos;
            saved->angles = original->initialAngles;
        }
    }
}

// Slot 9 of the object pool: copies the object data, then either shares the source's objects (a
// share record of its own, linked into the source's list of sharers, the source becoming the
// owner) or duplicates the source's entry array.
void CopyObjectPool(ObjectPool* self, ObjectPool* other)
{
    CopyObjectData(self, other);
    if (self->share != 0 && self->share->shared != 0) {
        if (other->share->role == OBJECT_POOL_SHARE_ROLE_NONE) {
            BecomeObjectPoolShareOwner(other);
        }
        self->share = 0;
        GetObjectPoolShare(self);
        self->share->shared = 1;
        self->share->role = OBJECT_POOL_SHARE_ROLE_SHARER;
        self->share->original = other;
        AppendToList(&other->share->sharers, self->share);
    } else {
        self->entries = (ObjectPoolEntry*)CopyToFrontMemory(other->entryCount * sizeof(ObjectPoolEntry), other->entries);
    }
}

// Slot 16 of the object pool: starts it and, the first time, finds the objects its four ids name
// and files each by its class in the matching record.
void StartObjectPool(ObjectPool* self)
{
    StartObject(self);
    if (self->idsResolved != 0) {
        return;
    }
    self->idsResolved = 1;
    // The launch source: a point, a frame or a placed object
    if (self->launchSourceId != -1) {
        BaseObject* found = (BaseObject*)FindFirstObjectByIdMode4(self->world, self->launchSourceId, self);
        if (found != 0) {
            if (IsObjectOfKind(found, OBJECT_POOL_CLASS_POINT_OBJECT) != 0) {
                self->launch.pointObject = (PointObject*)found;
            } else if (IsObjectOfKind(found, OBJECT_POOL_CLASS_TRANSFORM_OBJECT) != 0) {
                self->launch.frameObject = (TransformObject*)found;
            } else if (IsObjectOfKind(found, OBJECT_POOL_CLASS_PLACED_OBJECT) != 0) {
                self->launch.placedObject = (PlacedObject*)found;
            }
        }
    }
    // The target: a placed object or an aim spot
    if (self->targetId != -1) {
        BaseObject* found = (BaseObject*)FindFirstObjectByIdMode4(self->world, self->targetId, self);
        if (found != 0) {
            if (IsObjectOfKind(found, OBJECT_POOL_CLASS_PLACED_OBJECT) != 0) {
                self->target.frameObject = (PlacedObject*)found;
            } else if (IsObjectOfKind(found, OBJECT_POOL_CLASS_AIM_SPOT) != 0) {
                self->target.aimSpot = (AimSpot*)found;
            }
        }
    }
    // The heading source: a frame or a placed object
    if (self->headingSourceId != -1) {
        BaseObject* found = (BaseObject*)FindFirstObjectByIdMode4(self->world, self->headingSourceId, self);
        if (found != 0) {
            if (IsObjectOfKind(found, OBJECT_POOL_CLASS_TRANSFORM_OBJECT) != 0) {
                self->heading.object = (TransformObject*)found;
            } else if (IsObjectOfKind(found, OBJECT_POOL_CLASS_PLACED_OBJECT) != 0) {
                self->heading.collider = (PlacedObject*)found;
            }
        }
    }
    // The frame the whole launch happens in
    if (self->frameId != -1) {
        self->launchFrame = FindFirstObjectByIdMode4(self->world, self->frameId, self);
    }
}

// Slot 20 of the object pool: clears the chosen item when the flag is set.
void ClearObjectPoolChoiceIfFlag(ObjectPool* self, s32 flag)
{
    if (flag) {
        ClearObjectPoolChoice(self);
    }
}

// The pool entry with the given id, or 0.
ObjectPoolEntry* FindObjectPoolEntry(ObjectPool* self, s32 id)
{
    s32 i;
    for (i = 0; i < self->entryCount; i++) {
        if (self->entries[i].id == id) break;
    }
    if (i < self->entryCount) return &self->entries[i];
    return 0;
}

// Enables the entry with the id (a script host function).
void EnableObjectPoolEntry(ObjectPool* self, s32 id)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry) {
        entry->flags |= OBJECT_POOL_ENTRY_FLAG_ENABLED;
    }
}

// Disables the entry with the id (a script host function).
void DisableObjectPoolEntry(ObjectPool* self, s32 id)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry != 0) {
        entry->flags &= ~OBJECT_POOL_ENTRY_FLAG_ENABLED;
    }
}

// Sets the count of the entry with the id, limited to the objects it has (a script host function).
void SetObjectPoolEntryCount(ObjectPool* self, s32 id, s32 count)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry != 0) {
        if (count >= entry->total) {
            count = entry->total;
        }
        entry->count = count;
    }
}

// True when query is one of the pool's objects in use: finds the entries whose objects share
// query's id and looks through their lists.
s32 IsObjectInPool(ObjectPool* self, BaseObject* query)
{
    for (s32 i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        if (entry->count <= 0) continue;
        BaseObject** objects = (BaseObject**)entry->objects;
        if (objects[0]->id != query->id) continue;
        for (s32 j = 0; j < entry->count; j++) {
            if (query == objects[j]) return 1;
        }
    }
    return 0;
}

// Tells whether an object can be released: not chosen by another pool sharing the same objects,
// not attached anywhere, and, for child groups and masked colliders, in their right state.
s32 IsObjectPoolItemFree(ObjectPool* self, PlacedObject* object)
{
    ObjectPoolShare* share = self->share;

    // Shared: an object another pool of the group has chosen is not free; the owner asks its
    // sharers, a sharer its owner and the owner's other sharers
    if (share != 0 && share->shared != 0) {
        ObjectList* sharers;
        ObjectPool* skip;
        ListFrame it;
        u8* sharerShare;

        switch (share->role) {
        case OBJECT_POOL_SHARE_ROLE_OWNER:
            sharers = &share->sharers;
            skip = 0;
            break;
        case OBJECT_POOL_SHARE_ROLE_SHARER: {
            ObjectPool* owner = share->original;
            skip = self;
            if (owner->chosenObject == object) {
                return 0;
            }
            sharers = &owner->share->sharers;
            break;
        }
        }
        ListWalkBegin::Of(&it, sharers);
        for (sharerShare = ListWalkNext::Of(&it); sharerShare != 0; sharerShare = ListWalkNext::Of(&it)) {
            ObjectPool* sharer = ((ObjectPoolShare*)sharerShare)->owner;
            if (sharer != skip && sharer->chosenObject == object) {
                ListWalkEnd::Of(&it);
                return 0;
            }
        }
        ListWalkEnd::Of(&it);
    }
    // Nor is an object in the world, an unselectable child group or a held masked collider
    if (IsObjectAttached(object) != 0) {
        return 0;
    }
    if (IsObjectOfKind(object, OBJECT_POOL_CLASS_CHILD_GROUP) != 0 && ((ChildGroupObject*)object)->selectable == 0) {
        return 0;
    }
    if (IsObjectOfKind(object, OBJECT_POOL_CLASS_MASKED_COLLIDER) != 0 && ((MaskedCollider*)object)->hold != 0) {
        return 0;
    }
    return 1;
}

// Moves entryIndex to the next entry (cyclically) that is enabled and has a free object; leaves
// it unchanged when there is none.
void AdvanceObjectPoolEntry(ObjectPool* self)
{
    s32 tried;
    s32 i;

    if (self->entryCount == 0) {
        return;
    }
    // Try each other entry once, from the one after the current; the search of an entry's
    // objects leaves both loops at once (a bool helper or a second "found" test both cost
    // instructions)
    s32 entryIndex = (self->entryIndex + 1) % self->entryCount;
    for (tried = 1; tried < self->entryCount; tried++) {
        ObjectPoolEntry* entry = &self->entries[entryIndex];
        if ((entry->flags & OBJECT_POOL_ENTRY_FLAG_ENABLED) != 0) {
            for (i = 0; i < entry->count; i++) {
                if (IsObjectPoolItemFree(self, (PlacedObject*)entry->objects[i]) != 0) {
                    goto found;
                }
            }
        }
        entryIndex = (entryIndex + 1) % self->entryCount;
    }
found:
    if (tried < self->entryCount) {
        self->entryIndex = entryIndex;
    }
}

// Picks the next object to release: moves on to the next entry that has a free object unless the
// pool holds its entry (AdvanceObjectPoolEntry), and takes the first free object of the entry,
// removing it from the entry's list unless the entry keeps its objects; the choice is stored in
// chosenObject, and a shared pool's record notes the entry's saved pose.
void ChooseObjectPoolItem(ObjectPool* self)
{
    ObjectPoolPose* chosenPose = 0;
    PlacedObject* chosen = 0;
    if (self->entryCount != 0) {
        if (self->holdsEntry == 0) {
            AdvanceObjectPoolEntry(self);
        }
        ObjectPoolEntry* entry = &self->entries[self->entryIndex];

        if (entry->flags & OBJECT_POOL_ENTRY_FLAG_ENABLED) {
            for (s32 i = 0; i < entry->count; i++) {
                if (IsObjectPoolItemFree(self, (PlacedObject*)entry->objects[i]) != 0) {
                    chosen = (PlacedObject*)entry->objects[i];
                    if (self->share != 0 && self->share->shared != 0) {
                        chosenPose = &self->share->savedPoses[self->entryIndex];
                    }
                    if ((entry->flags & OBJECT_POOL_ENTRY_FLAG_KEEP) == 0) {
                        // Close the gap in the list
                        entry->count--;
                        void** slot = (void**)(i * sizeof(void*) + (u32)entry->objects);
                        MoveMemory(slot, slot + 1, (entry->count - i) * sizeof(void*));
                    }
                    break;
                }
            }
        }
    }
    self->chosenObject = chosen;
    if (self->share != 0 && self->share->shared != 0) {
        self->share->chosenPose = chosenPose;
    }
}

// True when the pool has a chosen item, choosing one first when it has none.
s32 HasObjectPoolChoice(ObjectPool* self)
{
    if (self->chosenObject != 0) {
        return 1;
    }
    ChooseObjectPoolItem(self);
    return self->chosenObject != 0;
}

struct ReleasedObjectClass {
    u8 pad00[8];
    u32 flags;                      // 0x08
    u8 pad0C[0x18 - 0x0C];
    void (*addToParent)(ReleasedObject* self);                 // 0x18: slot 2, into the parent's list (BaseObjectDescriptor::addToParent)
    u8 pad1C[0x84 - 0x1C];
    void (*setPosition)(ReleasedObject* self, Vec4* pos);     // 0x84: slot 29 (PlacedObjectDescriptor::setPosition)
    void (*setRotation)(ReleasedObject* self, void* rot);     // 0x88: slot 30, the orientation
    void (*copyFrameFrom)(ReleasedObject* self, Vec4* v);     // 0x8C: slot 31
    void (*setVelocity)(ReleasedObject* self, Vec4* vel);     // 0x90: slot 32
    void (*setSpin)(ReleasedObject* self, Vec4* spin);        // 0x94: slot 33
    u8 pad98[0x130 - 0x98];
    void (*launch)(ReleasedObject* self, void* frame, void* at);  // 0x130: slot 72 of class 0x3C, launch it at a point (LaunchContactListObject)
};
struct ReleasedObject {
    ReleasedObjectClass* desc;
    u8 pad004[0x190 - 0x004];
    Vec4 initialPos;               // 0x190: PlacedObject::initialPos
    u8 pad1A0[0x1D0 - 0x1A0];
    Vec4 initialAngles;            // 0x1D0: PlacedObject::initialAngles
    u8 pad1E0[0x224 - 0x1E0];
    LinkRecord* linkRecord;        // 0x224: PlacedObject::linkRecord
    u8 pad228[0x554 - 0x228];
    f32 expiryTime;                 // 0x554: the game time at which the released object expires
    u8 pad558[0x690 - 0x558];
    f32 speed;                      // 0x690
    u8 pad694[0x6E4 - 0x694];
    void* allowedContact;           // 0x6E4: ContactListObject::allowedContact (class 0x3C)
};

// v made a unit vector, or the fallback when shorter than 1e-4; its length.
static inline u128 NormalizeVectorOr(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Q(v) = Vu0::DivX(Vu0::Q(v), len);
    }
    return len;
}

// Launches the pool's chosen object (choosing one first if none is): places it at the launch
// point and gives it a velocity and spin, either the launch placed object's motion or, with
// aimAtTarget, aimed at the target point (by the heading record, on a ballistic arc or at a set
// speed; else the preset launch velocity). Also sets its lifetime, hands a homing shot the
// target's frame, sets a launched guard going, and sends the script event OBJECT_POOL_EVENT_LAUNCH
// with the object. Gives 1, or 0 when there is nothing to launch. Script host functions and the
// pool's owners (guards, bosses, turrets) call it.
s32 LaunchChosenPoolObject(ObjectPool* pool, s32 aimAtTarget)
{
    Vec4 launchPos;
    Vec4 aimPoint;
    Vec4 dir;
    Mat3 launchRot;
    ReleasedObject* obj = (ReleasedObject*)pool->chosenObject;
    if (obj == 0) {
        ChooseObjectPoolItem(pool);
        if (pool->chosenObject == 0) {
            return 0;
        }
        obj = (ReleasedObject*)pool->chosenObject;
    }
    // Where it starts, and the target point brought aimPoint the reach the target's distance gives
    GetObjectPoolLaunchTransform(&pool->launch, &launchPos, launchRot.r, pool->launchFrame);
    ComputeObjectPoolTargetPoint(&pool->target, &launchPos, &aimPoint, pool->launchFrame);
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
    u128 distance = NormalizeVectorOr(dir, g_unitXVector);
    f32 reach = pool->target.reachRange.Clamp(pool->target.reachPolynomial.Eval(Vu0::ToFloatMoved(distance)));
    Vu0::Q(aimPoint) = Vu0::Add(Vu0::Q(launchPos), Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(reach)));
    // A contact-list shot launched by a collider remembers that collider as its allowed contact
    if (pool->parent != 0 && ((PlacedObject*)pool->parent)->root != 0 && (((PlacedObject*)pool->parent)->root->desc->flags & OBJECT_POOL_CLASS_FLAG_COLLIDER) && IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_CONTACT_LIST)) {
        obj->allowedContact = ((PlacedObject*)pool->parent)->root;
    }
    // Launched in a moving frame: the object's position and rotation follow that frame
    if (pool->launchFrame != 0) {
        if (obj->linkRecord == 0) {
            obj->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        obj->linkRecord->flags |= LINK_FOLLOWS_FRAME;
        obj->linkRecord->followed = (BaseObject*)pool->launchFrame;
    }
    // Put it in the world at the launch point
    obj->desc->addToParent(obj);
    SetColliderAnchors((Collider*)obj, 0, 0, 0, 0);
    obj->desc->setPosition(obj, &launchPos);
    obj->desc->setRotation(obj, &launchRot);
    // A shared pool gives it the starting pose saved for its entry
    if (pool->share != 0 && pool->share->shared != 0) {
        ObjectPoolPose* pose = pool->share->chosenPose;
        obj->initialPos = pose->pos;
        obj->initialAngles = pose->angles;
    }
    // Its motion: the launch object's own, or a velocity toward the target and a spin
    if (pool->launch.placedObject != 0) {
        Vec4 vel;
        Vec4 spin;
        ComputeObjectMotionInFrame(pool->launch.placedObject, 0, &pool->launch.placedObject->worldPos, &vel, &spin, 0, 0);
        obj->desc->setVelocity(obj, &vel);
        obj->desc->setSpin(obj, &spin);
    } else {
        if (aimAtTarget != 0) {
            ObjectPoolHeading* heading = &pool->heading;
            // Timed shots and gliders fly straight, by yaw and pitch (the heading record's, else
            // toward the target) at a speed (the record's, else their own)
            if (IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_TIMED_SHOT) || IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_GLIDER)) {
                Vec4 delta;
                Vec4 scale;
                Mat3 headingRot;
                f32 yaw;
                f32 pitch;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
                    GetObjectPoolHeadingYaw(heading, &yaw, pool->launchFrame);
                } else {
                    yaw = ArctangentOfRatio(delta.y, delta.x);
                }
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
                    GetObjectPoolHeadingPitch(heading, &pitch, pool->launchFrame);
                } else {
                    pitch = ArctangentOfRatio(delta.z, Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(delta), Vu0::Q(delta)))));
                }
                f32 speed;
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    speed = heading->speed;
                } else {
                    speed = obj->speed;
                }
                BuildYawPitchMatrix(yaw, pitch, &headingRot);
                Vu0::Q(scale) = Vu0::FromFloat(speed);
                Vu0::Q(pool->launch.velocity) = Vu0::MulX(Vu0::Q(headingRot.r[0]), Vu0::Q(scale));
            } else {
                // Others are thrown on an arc: at the heading's pitch, at its speed, or the
                // default arc; the heading's yaw is compared with the target's and not used
                Vec4 delta;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
                    f32 yaw;
                    f32 directYaw = ArctangentOfRatio(delta.y, delta.x);
                    GetObjectPoolHeadingYaw(heading, &yaw, pool->launchFrame);
                    directYaw = WrapAngle(directYaw);
                    AreFloatsNearlyEqual(directYaw, WrapAngle(yaw), 0.0001f);
                }
                if (pool->heading.flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
                    f32 launchPitch;
                    GetObjectPoolHeadingPitch(heading, &launchPitch, pool->launchFrame);
                    ForwardBallisticLaunchVelocity(launchPitch, &launchPos, &aimPoint, &pool->launch.velocity, (u8*)obj);
                } else if (pool->heading.flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    ComputeLaunchVelocityToPoint(heading->speed, &launchPos, &aimPoint, &pool->launch.velocity, (u8*)obj);
                } else {
                    ComputeBallisticLaunchVelocity(0.5f, &launchPos, &aimPoint, &pool->launch.velocity, (u8*)obj);
                }
            }
        }
        obj->desc->setVelocity(obj, &pool->launch.velocity);
        // A spin of random axis and of a size in the spin range, or the preset spin
        if (0.0f < pool->launch.spinRange.hi) {
            Vec4 spin;
            f32 spinSize = pool->launch.spinRange.Random();
            spin.x = RandomFloatInRange(-1.0f, 1.0f);
            spin.y = RandomFloatInRange(-1.0f, 1.0f);
            spin.z = RandomFloatInRange(-1.0f, 1.0f);
            Vu0::Set(spin, Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(spin), Vu0::Q(g_unitXVector)), Vu0::Scalar(spinSize)));
            obj->desc->setSpin(obj, &spin);
        } else {
            obj->desc->setSpin(obj, &pool->launch.spin);
        }
    }
    // A child group gets its lifetime
    if (0.0f < pool->launch.lifetime && IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_CHILD_GROUP)) {
        obj->expiryTime = g_gameTime + pool->launch.lifetime;
    }
    // A contact-list object heads for the target point, or, homing, for the target's frame
    if (IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_CONTACT_LIST)) {
        switch (pool->target.aimMode) {
        case OBJECT_POOL_AIM_MODE_CURRENT:
        case OBJECT_POOL_AIM_MODE_LEAD:
        default:
            obj->desc->launch(obj, 0, &aimPoint);
            break;
        case OBJECT_POOL_AIM_MODE_HOMING: {
            void* frame = pool->target.frameObject;
            void* point;
            if (frame != 0 || pool->target.aimSpot == 0) {
                point = &pool->target.point;
            } else {
                frame = pool->target.aimSpot->parent;
                point = &pool->target.aimSpot->pos;
            }
            obj->desc->launch(obj, frame, point);
            break;
        }
        }
    }
    // A launched guard starts in state 16 (AGENT_STATE_HURT, as if knocked flying [inference]); a
    // cone guard then always sees its target (CanConeGuardSeeTarget)
    if (IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_AGENT)) {
        ChangeAgentState((Agent*)obj, AGENT_STATE_HURT, 0);
        if (IsObjectOfKind((BaseObject*)obj, OBJECT_POOL_CLASS_CONE_GUARD)) {
            ((ConeGuard*)obj)->launched = 1;
        }
    }
    // The script event, with the launched object as its argument
    ReleasedObject** launched = &obj;
    TriggerScriptEvent((BaseObject*)pool, OBJECT_POOL_EVENT_LAUNCH, 1, &launched);
    ClearObjectPoolChoice(pool);
    return 1;
}

// Clears the chosen item, and the lent record's copy of it.
void ClearObjectPoolChoice(ObjectPool* self)
{
    self->chosenObject = 0;
    if (self->share != 0 && self->share->shared != 0) {
        self->share->chosenPose = 0;
    }
}

// Clears the pool's launch record (0x80 bytes) and sets its rotation to the identity, as
// InitObjectPool does; a script host function calls it.
void ResetObjectPoolLaunch(ObjectPool* self)
{
    ObjectPoolLaunch* launch = &self->launch;
    FillMemory(launch, 0, sizeof(ObjectPoolLaunch));
    launch->rot = g_identityMatrix;
}

// Clears the pool's target record (0x70 bytes) and sets the reach back to the distance clamped to
// 20000, as InitObjectPool does; a script host function calls it. Unlike InitObjectPool it leaves
// the lead time's upper clamp at 0.
void ResetObjectPoolTarget(ObjectPool* self)
{
    FillMemory(&self->target, 0, sizeof(ObjectPoolTarget));
    TimePolynomial* reach = &self->target.reachPolynomial;
    reach->x = 0.0f;
    reach->y = 1.0f;
    reach->z = 0.0f;
    self->target.reachRange.hi = OBJECT_POOL_MAX_REACH;
    self->target.reachRange.lo = 0.0f;
}

// Clears the pool's 0x18-byte heading record, as InitObjectPool does; a script host function calls
// it.
void ClearObjectPoolHeading(ObjectPool* self)
{
    FillMemory(&self->heading, 0, sizeof(ObjectPoolHeading));
}

// Gives where a pool's shots start, from its launch record: the position in pos and the rotation
// in rot (three rows), from its point object (with the record's rotation), its frame object, its
// placed object, or the record's own position and rotation; converted into frame when given.
void GetObjectPoolLaunchTransform(ObjectPoolLaunch* self, Vec4* pos, Vec4* rot, void* frame)
{
    Mat3* rotation = (Mat3*)rot;
    if (self->pointObject != 0) {
        ConvertPositionToWorld(self->pointObject, pos);
        *rotation = self->rot;
    } else if (self->frameObject != 0) {
        GetObjectWorldPosition(self->frameObject, pos);
        GetObjectWorldRotation(self->frameObject, rotation);
    } else if (self->placedObject != 0) {
        *pos = self->placedObject->worldPos;
        *rotation = self->placedObject->worldRot;
    } else {
        *pos = self->pos;
        *rotation = self->rot;
    }
    if (frame != 0) {
        TransformPointBetweenFrames(0, (PlacedObject*)frame, pos, pos);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, rotation, rotation);
    }
}

// Gives in *out the point a pool's target record aims at, in the frame `to` (or the world): the
// point's local position in its frame object (or its point object's), as it is now, or, in the
// lead modes, as the frame will be a time ahead (a clamped quadratic of the distance from
// `target`, the launch point).
void ComputeObjectPoolTargetPoint(ObjectPoolTarget* self, Vec4* target, Vec4* out, void* to)
{
    Vec4 here;
    Mat3 rot;
    Vec4 toPos;
    Mat3 toRot;
    void* frame;
    Vec4* localPoint;
    // The point: the record's own in its frame object, or the aim spot's in its parent
    if (self->frameObject != 0 || self->aimSpot == 0) {
        frame = self->frameObject;
        localPoint = &self->point;
    } else {
        frame = self->aimSpot->parent;
        localPoint = &self->aimSpot->pos;
    }
    switch (self->aimMode) {
    case OBJECT_POOL_AIM_MODE_CURRENT:
        TransformPointBetweenFrames((PlacedObject*)frame, (PlacedObject*)to, localPoint, out);
        return;
    case OBJECT_POOL_AIM_MODE_LEAD:
    case OBJECT_POOL_AIM_MODE_HOMING: {
        // Lead: the point as its frame will be after the lead time, a clamped curve of the distance
        TransformPointBetweenFrames((PlacedObject*)frame, 0, localPoint, &here);
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(here), Vu0::Q(*target))));
        f32 lead = self->leadTime.Limit(self->leadPolynomial.Eval(len));
        ComputeObjectFrameAtTime((PlacedObject*)frame, 0, lead, &here, &rot, 0, 0);
        Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(*localPoint)), Vu0::Q(here));
        if (to != 0) {
            ComputeObjectFrameAtTime((PlacedObject*)to, 0, lead, &toPos, &toRot, 0, 0);
            Vu0::Q(*out) = Vu0::RotateTransposed(toRot, Vu0::Sub(Vu0::Q(*out), Vu0::Q(toPos)));
        }
        break;
    }
    }
}

// Writes the yaw a heading record names: that of its object's rotation, or of its collider's,
// seen from the frame, else the yaw stored in the record.
void GetObjectPoolHeadingYaw(ObjectPoolHeading* self, f32* out, void* frame)
{
    Mat3 rot;
    if (self->object != 0) {
        GetObjectWorldRotation(self->object, &rot);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &rot, &rot);
        *out = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    } else if (self->collider != 0) {
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &self->collider->worldRot, &rot);
        *out = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    } else {
        *out = self->yaw;
    }
}

// Writes the pitch a heading record names: the elevation of its object's rotation seen from the
// frame, else the pitch stored in the record.
void GetObjectPoolHeadingPitch(ObjectPoolHeading* self, f32* out, void* frame)
{
    Mat3 rot;
    if (self->object != 0) {
        GetObjectWorldRotation(self->object, &rot);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &rot, &rot);
        // The forward axis's rise over its run in the ground plane
        u128 forward = Vu0::Q(rot.r[0]);
        *out = ArctangentOfRatio(rot.r[0].z, Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(forward, forward))));
    } else {
        *out = self->pitch;
    }
}

// Slot 16 of the Panda King (the boss of episode 4): starts the agent and makes himself the
// world's active follower.
void StartPandaKingBoss(PandaKingBoss* self)
{
    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
}

// The Panda King's sight test (AgentDescriptor slot at 0x16C): never while the pad-select hold is
// set, else whatever his script last set (seesTarget).
s32 CanPandaKingBossSeeTarget(PandaKingBoss* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0)
        return 0;
    return self->seesTarget;
}

// Slot 94 of the Panda King: the agent's goal and, while hurt (state 16), the position of the
// target his slot 98 (AgentDescriptor::selectTarget) picks.
void UpdatePandaKingBossGoal(PandaKingBoss* self, s32 flag)
{
    UpdateAgentGoal(self, flag);
    if (self->state == AGENT_STATE_HURT) {
        void* target = self->desc08()->selectTarget(self);
        if (target != 0)
            SetAgentGoalPoint(self, &((PlacedObject*)target)->worldPos);
    }
}

// Slot 90 of the Panda King: the agent's state update and, while hurt (state 16), turning toward
// the goal point.
void UpdatePandaKingBossState(PandaKingBoss* self)
{
    UpdateAgentState(self);
    if (self->state == AGENT_STATE_HURT)
        FaceAgentTowardGoalPoint(self);
}

// Slot 92 of the Panda King: enters the agent state; on his defeat it marks the boss of episode 4
// beaten (MarkBossBeaten(4)) and saves the game.
void EnterPandaKingBossState(PandaKingBoss* self, s32 evt, Animation* anim)
{
    EnterAgentState(self, evt, anim);
    if (self->state == AGENT_STATE_DEFEATED) {
        MarkBossBeaten(4);
        StartMemoryCardSave(&g_memoryCard);
    }
}

// Slot 17 of the Panda King: updates the agent, then stops and forgets the player of his hit
// animation once its rate has fallen to 0.
void UpdatePandaKingBoss(PandaKingBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer != 0) {
        if (hitPlayer->speed == 0.0f) {
            StopAnimationPlayer(hitPlayer);
            self->hitPlayer = 0;
        }
    }
}

// Slot 46 of the Panda King: shows his health gauge (g_gaugeBarElement) while no menu or fade is
// up, otherwise hides it.
void ShowPandaKingBossBar(void)
{
    if (AreMenusAndFadeClear()) {
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    } else {
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
    }
}

// The Panda King's object event handler: on a damaging event (once his hit animations are set) he
// counts the hit, lowers his gauge, sends the hit message (where and which way) to his member
// group and plays one of three hit animations, chosen by the attack (the cane's, by Sly's cane
// mode, or the jump attack's), and takes the damage flag off the event; then he handles it as
// any agent.
s32 HandlePandaKingBossObjectEvent(PandaKingBoss* self, ObjectEvent* ev)
{
    if (self->hitAnimation != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) != 0) {
        self->hitCount = self->hitCount + 1;
        DecrementGaugeCount(&g_gaugeBarElement);
        if (self->memberGroup != 0) {
            SlotMessage msg;
            msg.kind = PANDA_KING_MESSAGE_HIT;
            msg.vb = ev->pos;
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
            BaseObject* group = self->memberGroup;
            group->desc->receiveMessage(group, &msg);
        }
        // The reaction: by the cane's attack mode, the jump attack's, or the default
        Animation* hitAnimation;
        if ((ev->attackMask & ATTACK_KIND_CANE) != 0) {
            if (g_player == 0 || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING)
                hitAnimation = self->hitAnimation;
            else
                hitAnimation = self->altHitAnimation;
        } else if ((ev->attackMask & ATTACK_KIND_JUMP_ATTACK) != 0) {
            hitAnimation = self->thirdHitAnimation;
        } else {
            hitAnimation = self->hitAnimation;
        }
        ReplaceAnimationPlayer(hitAnimation, self, 1, &self->hitPlayer, 0.0f, 1.0f);
        ev->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
    }
    return HandleAgentObjectEvent(self, (ObjectEvent*)ev);
}

// Sets the Panda King's three hit animations (a script host function).
void SetPandaKingBossValues(PandaKingBoss* self, Animation* hit, Animation* altHit, Animation* thirdHit)
{
    self->hitAnimation = hit;
    self->altHitAnimation = altHit;
    self->thirdHitAnimation = thirdHit;
}

// Sets the method table of each screen element (captions, gauges, timer, prompts, menus,
// letterbox, glyph elements), sets each of the 37 up (slot 0) with its index and resets the
// screen fade. Runs once at start-up.
void InstallScreenElements()
{
    g_livesCaption.vt = (const ScreenElementMethods*)g_livesCaptionMethods;
    g_clueBottleCaption.vt = (const ScreenElementMethods*)g_clueBottleCaptionMethods;
    g_keyCountCaption.vt = (const ScreenElementMethods*)g_keyCountCaptionMethods;
    g_coinCountCaption.vt = (const ScreenElementMethods*)g_coinCountCaptionMethods;
    g_pairControllerCountCaption.vt = (const ScreenElementMethods*)g_pairControllerCountCaptionMethods;
    g_minigameCountCaption.vt = (const ScreenElementMethods*)g_minigameCountCaptionMethods;
    g_raceLapCaption.vt = (const ScreenElementMethods*)g_raceLapCaptionMethods;
    g_nitroCountCaption.vt = (const ScreenElementMethods*)g_nitroCountCaptionMethods;
    g_racePlaceCaption.vt = (const ScreenElementMethods*)g_racePlaceCaptionMethods;
    g_hitCountCaptionA.vt = (const ScreenElementMethods*)g_hitCountCaptionAMethods;
    g_hitCountCaptionB.vt = (const ScreenElementMethods*)g_hitCountCaptionBMethods;
    g_gaugeBarElement.vt = (const ScreenElementMethods*)g_gaugeBarElementMethods;
    g_swampSkiffFuelCaption.vt = (const ScreenElementMethods*)g_swampSkiffFuelCaptionMethods;
    g_timerElement.vt = (const ScreenElementMethods*)g_timerElementMethods;
    g_timerCaption.vt = (const ScreenElementMethods*)g_timerCaptionMethods;
    g_buttonHintElement.vt = &g_buttonHintElementMethods;
    g_pointerTextCaption.vt = (const ScreenElementMethods*)g_pointerTextCaptionMethods;
    g_copiedTextCaption.vt = (const ScreenElementMethods*)g_copiedTextCaptionMethods;
    g_hintGlyphElement.vt = (const ScreenElementMethods*)g_hintGlyphElementMethods;
    g_mapScreenList.vt = (const ScreenElementMethods*)g_mapScreenListMethods;
    g_selectionCaption.vt = (const ScreenElementMethods*)g_selectionCaptionMethods;
    g_movieSelector.vt = (const ScreenElementMethods*)g_movieSelectorMethods;
    g_pauseMenuElement.vt = (const ScreenElementMethods*)g_pauseMenuElementMethods;
    g_binocucomScreen.vt = (const ScreenElementMethods*)g_binocucomScreenMethods;
    g_spinningSpriteElement.vt = (const ScreenElementMethods*)g_spinningSpriteElementMethods;
    g_leftArcElement.vt = (const ScreenElementMethods*)g_arcElementMethods;
    g_rightArcElement.vt = (const ScreenElementMethods*)g_arcElementMethods;
    g_firstTallyCaption.vt = (const ScreenElementMethods*)g_firstTallyCaptionMethods;
    g_secondTallyCaption.vt = (const ScreenElementMethods*)g_secondTallyCaptionMethods;
    g_titleElement.vt = (const ScreenElementMethods*)g_titleElementMethods;
    g_promptElement.vt = (const ScreenElementMethods*)g_promptElementMethods;
    g_letterboxElement.vt = (const ScreenElementMethods*)g_letterboxElementMethods;
    g_stackedCaptionGroup.vt = (const ScreenElementMethods*)g_stackedCaptionGroupMethods;
    g_mzRubyCallGlyphElement.vt = (const ScreenElementMethods*)g_letterGlyphElementMethods;
    g_mzRubyResponseGlyphElement.vt = (const ScreenElementMethods*)g_letterGlyphElementMethods;
    g_cyclingGlyphElement.vt = (const ScreenElementMethods*)g_cyclingGlyphElementMethods;
    g_completionPercentCaption.vt = (const ScreenElementMethods*)g_completionPercentCaptionMethods;
    // Then each element's set-up (slot 0) with its index, last to first
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        g_screenElements[i]->vt->init(g_screenElements[i], i);
    }
    ResetScreenFade(&g_screenFade);
}

// Sets up every screen element for the level (slot 1, last to first).
void InitScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        g_screenElements[i]->vt->setUp(g_screenElements[i]);
    }
}

// Updates every screen element (slot 2, its slide in and out, last to first), then the screen
// fade with the live pad record or a blank one depending on the pad routing bit.
void UpdateScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        ScreenElement* element = g_screenElements[i];
        element->vt->updateSlide(element);
    }
    // The fade's address is taken before the pad is picked (taken at the call, it is loaded later)
    ScreenFade* fade = &g_screenFade;
    PadRecord* pad;
    if (g_padRouting & PAD_ROUTING_SCREEN_FADE) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    UpdateScreenFade(fade, pad);
}

// Hides every screen element (slot 16 with mode 0, last to first).
void HideScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        ScreenElement* element = g_screenElements[i];
        element->vt->setMode(element, 0);
    }
}

// Resets every screen element (slot 5).
void ResetScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        element->vt->reset(element);
    }
}

// Lets each shown screen element that has a queueing slot (10) queue its draw;
// QueueScreenElementDraws calls it.
void QueueEachScreenElementDraw(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        if (element->mode != 0) {
            void (*queueDraw)(ScreenElement*) = element->vt->queueDraw;
            if (queueDraw != 0) {
                queueDraw(element);
            }
        }
    }
}

// Draws every shown screen element (slot 9), then the screen fade and the cycling glyph element
// over them.
void DrawScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        if (element->mode != 0) {
            element->vt->draw(element);
        }
    }
    DrawScreenFade(&g_screenFade);
    DrawCyclingGlyphElement(&g_cyclingGlyphElement);
}

// Sets up a screen element from its placement record number: slide times of 0.25, the default
// clock, its size, and its position at the hidden spot.
void InitScreenElement(ScreenElement* self, s32 index)
{
    self->place = &g_elementPlaces.e[index];
    self->outTime = 0.25f;
    self->inTime = 0.25f;
    self->clock = &g_elapsedTime;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    self->x = self->hiddenX;
    self->y = self->hiddenY;
}
