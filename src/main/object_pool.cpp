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
#include "functions/text_panel.h"
#include "functions/warp_menu.h"
#include "functions/sound_system.h"
#include "functions/world.h"
#include "placed_object.h"
#include "object_event.h"
#include "object_message.h"
#include "hit_target.h"
#include "value_range.h"

struct ReleasedObject;

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

extern ElementPlaceTable g_elementPlaces;
extern void* const g_screenElements[];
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
extern const Fn_Table g_typedTextCaptionBoxMethods[];
extern const Fn_Table g_spinningSpriteElementMethods[];
extern const Fn_Table g_mapScreenListMethods[];
extern const Fn_Table g_selectionCaptionMethods[];
extern const Fn_Table g_movieSelectorMethods[];
extern const Fn_Table g_timerCaptionMethods[];

void ClearObjectPoolChoice(ObjectPool* p);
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
CaptionBox g_typedTextCaptionBox;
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
// SpawnObjectPoolCopies.
void InitObjectPool(ObjectPool* self)
{
    InitObject(self);
    ObjectPoolLaunch* launch = &self->launch;
    self->launchSourceId = -1;
    self->targetId = -1;
    self->headingSourceId = -1;
    self->frameId = -1;
    (void)FillMemory(launch, 0, 0x80);
    launch->rot = g_identityMatrix;
    (void)FillMemory(&self->target, 0, 0x70);
    TimePolynomial* reach = &self->target.reachPolynomial;
    reach->x = 0.0f;
    reach->y = 1.0f;
    reach->z = 0.0f;
    self->target.reachRange.lo = 0.0f;
    self->target.reachRange.hi = 20000.0f;
    (void)FillMemory(&self->heading, 0, 0x18);
    f32 unbounded = 3.4028235e+38f;
    self->launch.lifetime = 5.0f;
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

// The pool's shared record, allocated (0x20 bytes, pointing back at the pool) on first use.
void* GetObjectPoolShare(ObjectPool* self)
{
    if (self->share == 0) {
        ObjectPoolShare* share = (ObjectPoolShare*)AllocateZeroedFrontMemory(0x20);
        self->share = share;
        *(ObjectPool**)share = self;
    }
    return self->share;
}

// Appends an entry (id, count and two flag bits) to the pool, allocating room for 4 entries on
// first use.
void AddObjectPoolEntry(ObjectPool* self, s32 id, s32 count, s32 keepsObjects, s32 enabled)
{
    if (self->entries == 0) {
        self->entries = (ObjectPoolEntry*)AllocateZeroedFrontMemory(0x50);
    }
    ObjectPoolEntry* entry = &self->entries[self->entryCount++];
    entry->id = id;
    entry->count = count;
    entry->flags = ((((entry->flags & -2) | (keepsObjects & 1)) & -3) | ((enabled & 1) << 1));
}

// Set-up of the pool's objects, queued by InitObjectPool: for each entry finds the original
// object by id and creates copies of it up to the entry's count (fewer when a lent-out sub pool
// already holds some), starting each one and recording them in the entry's list.
void SpawnObjectPoolCopies(ObjectPool* self)
{
    s32 i;
    // A pool shared with copies of itself keeps each entry's starting pose
    if (self->share != 0) {
        if (self->share->shared != 0) {
            self->share->savedPoses = (Quad16*)AllocateFrontMemory(self->entryCount << 5);
        }
    }
    for (i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        PlacedObject* obj = (PlacedObject*)FindFirstObjectById(self->world, 4, entry->id, self);
        s32 slots;
        s32 copies;
        if (obj == 0) {
            entry->count = 0;
            continue;
        }
        // Shared: the owner (role 1, taken on by the first) leaves a slot for each sharing pool's
        // own object and copies the rest; a sharer (role 2) makes none
        if (self->share != 0 && self->share->shared != 0) {
            s32 role = self->share->role;
            if (role == 1) goto c1;
            if (role < 2) {
                if (role == 0) goto c0;
            } else if (role == 2) {
                slots = 0;
                copies = 0;
            }
            goto done;
        c0:
            self->share->role = 1;
            SetListLinkOffset((ObjectList*)&self->share->sharers, 0x18);
        c1: {
                s32 sharerCount = CountListItems((ObjectList*)&self->share->sharers);
                s32 lim = sharerCount + 1;
                s32 wanted = entry->count;
                s32 needed = lim;
                if (needed < wanted) needed = wanted;
                slots = needed;
                copies = slots - sharerCount - 1;
            }
        } else {
            slots = entry->count;
            copies = slots - 1;
        }
    done:
        // The original and its copies: each set up and started, then taken out of the world
        // until the pool releases it
        if (slots != 0) entry->objects = (void**)AllocateFrontMemory(slots << 2);
        entry->objects[entry->total++] = obj;
        if (copies > 0) {
            s32 left = copies;
            do {
                PlacedObject* copy = (PlacedObject*)CreateObjectCopy(obj, obj->world, obj->parent);
                entry->objects[entry->total++] = copy;
                if (copy->desc->postLoad != 0) copy->desc->postLoad(copy);
                copy->desc->start(copy);
                copy->desc->reparent(copy, 0);
                copy->desc->removeFromParent(copy);
            } while (--left);
        }
        if (obj->desc->postLoad != 0) obj->desc->postLoad(obj);
        obj->desc->start(obj);
        obj->desc->reparent(obj, 0);
        obj->desc->removeFromParent(obj);
        // A shared pool remembers the original's starting position and angles
        if (self->share != 0 && self->share->shared != 0) {
            Quad16* saved = self->share->savedPoses + (i << 1);
            saved[0] = *(Quad16*)&obj->initialPos;
            saved[1] = *(Quad16*)&obj->initialAngles;
        }
    }
}

// Slot 9 of the object pool: copies the object data, then either shares the source's record
// (marking it lent and linking itself in its list) or duplicates the source's entry array.
void CopyObjectPool(ObjectPool* self, ObjectPool* other)
{
    CopyObjectData(self, other);
    if (self->share != 0 && self->share->shared != 0) {
        if (other->share->role != 0) {
            self->share = 0;
        } else {
            other->share->role = 1;
            SetListLinkOffset((ObjectList*)&other->share->sharers, 0x18);
            self->share = 0;
        }
        GetObjectPoolShare(self);
        self->share->shared = 1;
        self->share->role = 2;
        self->share->sharers = other;
        AppendToList((ObjectList*)&other->share->sharers, self->share);
    } else {
        self->entries = (ObjectPoolEntry*)CopyToFrontMemory(other->entryCount * 0x14, other->entries);
    }
}

// Starts a pool and, the first time, finds the objects its four ids name and files each by its
// kind (0x7E, 0x73, 2 or 0x75) in the matching field.
void StartObjectPool(ObjectPool* self)
{
    StartObject(self);
    if (self->idsResolved != 0) {
        return;
    }
    self->idsResolved = 1;
    // The launch source: a point, a frame or a placed object
    if (self->launchSourceId != -1) {
        void* found = FindFirstObjectByIdMode4(self->world, self->launchSourceId, self);
        if (found != 0) {
            if (IsObjectOfKind((BaseObject*)found, 0x7E) != 0) {
                self->launch.pointObject = (PointObject*)found;
            } else if (IsObjectOfKind((BaseObject*)found, 0x73) != 0) {
                self->launch.frameObject = (TransformObject*)found;
            } else if (IsObjectOfKind((BaseObject*)found, 2) != 0) {
                self->launch.placedObject = (PlacedObject*)found;
            }
        }
    }
    // The target: a placed object or an aim spot
    if (self->targetId != -1) {
        void* found = FindFirstObjectByIdMode4(self->world, self->targetId, self);
        if (found != 0) {
            if (IsObjectOfKind((BaseObject*)found, 2) != 0) {
                self->target.frameObject = (PlacedObject*)found;
            } else if (IsObjectOfKind((BaseObject*)found, 0x75) != 0) {
                self->target.aimSpot = (AimSpot*)found;
            }
        }
    }
    // The heading source: a frame or a collider
    if (self->headingSourceId != -1) {
        void* found = FindFirstObjectByIdMode4(self->world, self->headingSourceId, self);
        if (found != 0) {
            if (IsObjectOfKind((BaseObject*)found, 0x73) != 0) {
                self->heading.object = (TransformObject*)found;
            } else if (IsObjectOfKind((BaseObject*)found, 2) != 0) {
                self->heading.collider = (PlacedObject*)found;
            }
        }
    }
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
ObjectPoolEntry* FindObjectPoolEntry(ObjectPool* self, s32 key)
{
    s32 i;
    for (i = 0; i < self->entryCount; i++) {
        if (self->entries[i].id == key) break;
    }
    if (i < self->entryCount) return &self->entries[i];
    return 0;
}

// Sets the enabled bit (2) of the entry with the id.
void EnableObjectPoolEntry(ObjectPool* table, s32 key)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(table, key);
    if (entry) {
        entry->flags |= 2;
    }
}

// Clears the enabled bit (2) of the entry with the id.
void DisableObjectPoolEntry(ObjectPool* table, s32 key)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(table, key);
    if (entry != 0) {
        entry->flags &= ~2;
    }
}

// Sets the count of the entry with the id, limited to its total.
void SetObjectPoolEntryCount(ObjectPool* table, s32 key, s32 value)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(table, key);
    if (entry != 0) {
        if (value >= entry->total) {
            value = entry->total;
        }
        entry->count = value;
    }
}

// True when query is one of the objects in the pool: finds the entry whose objects share query's id
// and looks through its list.
s32 IsObjectInPool(ObjectPool* list, BaseObject* query) { for(s32 i=0;i<list->entryCount;i++){ ObjectPoolEntry* row=&list->entries[i]; if(row->count<=0) continue; void** items=row->objects; if(*(s32*)((u8*)items[0]+8) != query->id) continue; for(s32 j=0;j<row->count;j++) if(query==items[j]) return 1; } return 0; }

// Tells whether an object can be released: not already chosen by another pool of the same sub
// pool, not attached anywhere, and, for kinds 0x3B and 0x20, in their right state.
s32 IsObjectPoolItemFree(ObjectPool* self, PlacedObject* key)
{
    ObjectPoolShare* group = self->share;

    // Shared: an object another pool of the group has chosen is not free; the owner asks its
    // sharers, a sharer its owner and the owner's other sharers
    if (group != 0 && group->shared != 0) {
        ObjectList* list;
        ObjectPool* skip;
        ListFrame it;
        u8* obj;

        switch (group->role) {
        case 1:
            list = (ObjectList*)&group->sharers;
            skip = 0;
            break;
        case 2: {
            ObjectPool* owner = (ObjectPool*)group->sharers;
            skip = self;
            if (owner->chosenObject == key) {
                return 0;
            }
            list = (ObjectList*)&owner->share->sharers;
            break;
        }
        }
        ListWalkBegin::Of(&it, list);
        for (obj = ListWalkNext::Of(&it); obj != 0; obj = ListWalkNext::Of(&it)) {
            ObjectPool* owner = *(ObjectPool**)obj;
            if (owner != skip && owner->chosenObject == key) {
                ListWalkEnd::Of(&it);
                return 0;
            }
        }
        ListWalkEnd::Of(&it);
    }
    // Nor is an object in the world, an unselectable child group (0x3B) or a held masked collider
    // (0x20)
    if (IsObjectAttached(key) != 0) {
        return 0;
    }
    if (IsObjectOfKind(key, 0x3B) != 0 && ((ChildGroupObject*)key)->selectable == 0) {
        return 0;
    }
    if (IsObjectOfKind(key, 0x20) != 0 && ((MaskedCollider*)key)->hold != 0) {
        return 0;
    }
    return 1;
}

// Moves entryIndex to the next entry (cyclically) that is enabled (flag 2) and has a free object;
// leaves it unchanged when there is none.
void AdvanceObjectPoolEntry(ObjectPool* self)
{
    s32 i;
    s32 pos;
    s32 k;

    if (self->entryCount == 0) {
        return;
    }
    i = 1;
    // Try each other entry once, from the one after the current
    pos = (self->entryIndex + 1) % self->entryCount;
    if (!(i < self->entryCount)) {
        return;
    }
    do {
        ObjectPoolEntry* rec = &self->entries[pos];
        if ((rec->flags & 2) != 0) {
            for (k = 0; k < rec->count; k++) {
                if (IsObjectPoolItemFree(self, (PlacedObject*)rec->objects[k]) != 0) {
                    goto found;
                }
            }
        }
        pos = (pos + 1) % self->entryCount;
        i++;
    } while (i < self->entryCount);
found:
    if (i < self->entryCount) {
        self->entryIndex = pos;
    }
}

// Picks the next item to release: moves on to the next entry that has a free object when needed
// (AdvanceObjectPoolEntry), and takes the first free object of the entry, removing it from the
// entry's list unless the entry's flag 1 keeps it; the choice is stored in chosenObject.
void ChooseObjectPoolItem(ObjectPool* self)
{
    s32 chosenPose = 0;
    s32 chosen = 0;
    if (self->entryCount != 0) {
        if (self->holdsEntry == 0) {
            AdvanceObjectPoolEntry(self);
        }
        ObjectPoolEntry* rec = &self->entries[self->entryIndex];

        // The entry's first free object; unless the entry keeps its objects (flag 1), it leaves
        // the list
        if (rec->flags & 2) {
            s32 i = 0;
            if (rec->count > 0) {
                do {
                    if (IsObjectPoolItemFree(self, (PlacedObject*)rec->objects[i]) != 0) {
                        chosen = (s32)rec->objects[i];
                        if (self->share != 0 && self->share->shared != 0) {
                            chosenPose = self->share->fC + (self->entryIndex << 5);
                        }
                        if (rec->flags & 1) {
                        } else {
                            rec->count = rec->count - 1;
                            s32* slot = (s32*)((u8*)0 + i * 4 + (u32)rec->objects);
                            MoveMemory(slot, slot + 1, (rec->count - i) * 4);
                        }
                        break;
                    }
                    i++;
                } while (i < rec->count);
            }
        }
    }
    self->chosenObject = (PlacedObject*)chosen;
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
struct ReleasedObjectTrack { u8 pad00[0x60]; void* frame; u8 pad64[0xB0 - 0x64]; u32 flags; };
struct ReleasedObject {
    ReleasedObjectClass* desc;
    u8 pad004[0x190 - 0x004];
    Vec4 initialPos;               // 0x190: PlacedObject::initialPos
    u8 pad1A0[0x1D0 - 0x1A0];
    Vec4 initialAngles;            // 0x1D0: PlacedObject::initialAngles
    u8 pad1E0[0x224 - 0x1E0];
    ReleasedObjectTrack* track;    // 0x224
    u8 pad228[0x554 - 0x228];
    f32 expiryTime;                 // 0x554: the game time at which the released object expires
    u8 pad558[0x690 - 0x558];
    f32 speed;                      // 0x690
    u8 pad694[0x6E4 - 0x694];
    void* allowedContact;           // 0x6E4: ContactListObject::allowedContact (class 0x3C)
    u8 pad6E8[0xC3C - 0x6E8];
    s32 fC3C;                       // 0xC3C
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
// target's frame, sets a launched agent going, and sends script event 0xD. Gives 1, or 0 when
// there is nothing to launch.
s32 LaunchChosenPoolObject(ObjectPool* pool, s32 aimAtTarget)
{
    Vec4 pos;
    Vec4 to;
    Vec4 dir;
    Mat3 rot;
    ReleasedObject* obj = (ReleasedObject*)pool->chosenObject;
    if (obj == 0) {
        ChooseObjectPoolItem(pool);
        if (pool->chosenObject == 0) {
            return 0;
        }
        obj = (ReleasedObject*)pool->chosenObject;
    }
    // Where it starts, and the target point brought to the reach the target's distance gives
    GetObjectPoolLaunchTransform(&pool->launch, &pos, rot.r, pool->launchFrame);
    ComputeObjectPoolTargetPoint(&pool->target, &pos, &to, pool->launchFrame);
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(to), Vu0::Q(pos));
    u128 len = NormalizeVectorOr(dir, g_unitXVector);
    f32 reach = pool->target.reachRange.Clamp(pool->target.reachPolynomial.Eval(Vu0::ToFloatMoved(len)));
    Vu0::Q(to) = Vu0::Add(Vu0::Q(pos), Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(reach)));
    // A contact-list object (0x3C) launched by a body remembers that body as its allowed contact
    if (pool->parent != 0 && ((PlacedObject*)pool->parent)->root != 0 && (((PlacedObject*)pool->parent)->root->desc->flags & 2) && IsObjectOfKind((BaseObject*)obj, 0x3C)) {
        obj->allowedContact = ((PlacedObject*)pool->parent)->root;
    }
    // Launched in a moving frame: the object's track follows that frame
    if (pool->launchFrame != 0) {
        if (obj->track == 0) {
            obj->track = (ReleasedObjectTrack*)AllocateZeroedFrontMemory(0xC0);
        }
        obj->track->flags |= 0xC;
        obj->track->frame = pool->launchFrame;
    }
    // Put it in the world at the launch point
    obj->desc->addToParent(obj);
    SetColliderAnchors((Collider*)obj, 0, 0, 0, 0);
    obj->desc->setPosition(obj, &pos);
    obj->desc->setRotation(obj, &rot);
    if (pool->share != 0 && pool->share->shared != 0) {
        Vec4* pose = (Vec4*)pool->share->chosenPose;
        obj->initialPos = pose[0];
        obj->initialAngles = pose[1];
    }
    // Its motion: the launch object's own, or a velocity toward the target and a spin
    if (pool->launch.placedObject != 0) {
        Vec4 vel;
        Vec4 spin;
        ComputeObjectMotionInFrame(pool->launch.placedObject, 0, &pool->launch.placedObject->worldPos, &vel, &spin, 0, 0);
        obj->desc->setVelocity(obj, &vel);
        obj->desc->setSpin(obj, &spin);
    } else {
        Vec4* vel = vel;
        if (aimAtTarget != 0) {
            ObjectPoolHeading* heading = &pool->heading;
            // Kinds 0x3E and 0x3D fly straight, by yaw and pitch (the heading record's, else
            // toward the target) at a speed (the record's, else its own)
            if (IsObjectOfKind((BaseObject*)obj, 0x3E) || IsObjectOfKind((BaseObject*)obj, 0x3D)) {
                Vec4 delta;
                Vec4 scale;
                Mat3 m;
                f32 yaw;
                f32 pitch;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(pos));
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
                BuildYawPitchMatrix(yaw, pitch, &m);
                Vu0::Q(scale) = Vu0::FromFloat(speed);
                Vu0::Q(pool->launch.velocity) = Vu0::MulX(Vu0::Q(m.r[0]), Vu0::Q(scale));
            } else {
                // Others are thrown on an arc: at the heading's pitch, at its speed, or the
                // default arc; the heading's yaw is compared with the target's and not used
                Vec4 delta;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(pos));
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
                    ForwardBallisticLaunchVelocity(launchPitch, &pos, &to, &pool->launch.velocity, (u8*)obj);
                } else if (pool->heading.flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    ComputeLaunchVelocityToPoint(heading->speed, &pos, &to, &pool->launch.velocity, (u8*)obj);
                } else {
                    ComputeBallisticLaunchVelocity(0.5f, &pos, &to, &pool->launch.velocity, (u8*)obj);
                }
            }
        }
        obj->desc->setVelocity(obj, &pool->launch.velocity);
        // A spin of random axis and of a size in the spin range, or the preset spin
        if (0.0f < pool->launch.spinRange.hi) {
            Vec4 spin;
            f32 m = pool->launch.spinRange.Random();
            spin.x = RandomFloatInRange(-1.0f, 1.0f);
            spin.y = RandomFloatInRange(-1.0f, 1.0f);
            spin.z = RandomFloatInRange(-1.0f, 1.0f);
            Vu0::Set(spin, Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(spin), Vu0::Q(g_unitXVector)), Vu0::Scalar(m)));
            obj->desc->setSpin(obj, &spin);
        } else {
            obj->desc->setSpin(obj, &pool->launch.spin);
        }
    }
    // A child group (0x3B) gets its lifetime
    if (0.0f < pool->launch.lifetime && IsObjectOfKind((BaseObject*)obj, 0x3B)) {
        obj->expiryTime = g_gameTime + pool->launch.lifetime;
    }
    // A contact-list object heads for the target point, or, homing, for the target's frame
    if (IsObjectOfKind((BaseObject*)obj, 0x3C)) {
        switch (pool->target.aimMode) {
        case OBJECT_POOL_AIM_MODE_CURRENT:
        case OBJECT_POOL_AIM_MODE_LEAD:
        default:
            obj->desc->launch(obj, 0, &to);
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
    // A launched agent starts in state 0x10
    if (IsObjectOfKind((BaseObject*)obj, 8)) {
        ChangeAgentState((Agent*)obj, 0x10, 0);
        if (IsObjectOfKind((BaseObject*)obj, 0xA)) {
            obj->fC3C = 1;
        }
    }
    ReleasedObject** held = &obj;
    TriggerScriptEvent((BaseObject*)pool, 0xD, 1, &held);
    ClearObjectPoolChoice(pool);
    return 1;
}

// Clears the chosen item, and the lent record's copy of it.
void ClearObjectPoolChoice(ObjectPool* self) { self->chosenObject = 0; if (self->share != 0 && self->share->shared != 0) self->share->chosenPose = 0; }

// Clears the pool's launch record (0x80 bytes) and sets its rotation to the identity, as
// InitObjectPool does; a script host function calls it.
void ResetObjectPoolLaunch(ObjectPool* self)
{
    ObjectPoolLaunch* launch = &self->launch;
    FillMemory(launch, 0, 0x80);
    launch->rot = g_identityMatrix;
}

// Clears the pool's target record (0x70 bytes) and sets the reach back to the distance clamped to
// 20000, as InitObjectPool does; a script host function calls it. Unlike InitObjectPool it leaves
// the lead time's upper clamp at 0.
void ResetObjectPoolTarget(ObjectPool* self)
{
    FillMemory(&self->target, 0, 0x70);
    TimePolynomial* reach = &self->target.reachPolynomial;
    reach->x = 0.0f;
    reach->y = 1.0f;
    reach->z = 0.0f;
    self->target.reachRange.hi = 20000.0f;
    self->target.reachRange.lo = 0.0f;
}

// Clears the pool's 0x18-byte heading record, as InitObjectPool does; a script host function calls
// it.
void ClearObjectPoolHeading(ObjectPool* self)
{
    FillMemory(&self->heading, 0, 0x18);
}

// Gives the release point of a placement record in pos (position) and rot (rotation): from its
// position object, its frame object, its placed object, or its own position and rotation;
// converted into frame when given.
void GetObjectPoolLaunchTransform(ObjectPoolLaunch* self, Vec4* pos, Vec4* rot, void* frame)
{
    if (self->pointObject != 0) {
        ConvertPositionToWorld(self->pointObject, pos);
        rot[0] = self->rot.r[0];
        rot[1] = self->rot.r[1];
        rot[2] = self->rot.r[2];
    } else if (self->frameObject != 0) {
        GetObjectWorldPosition(self->frameObject, pos);
        GetObjectWorldRotation(self->frameObject, (Mat3*)rot);
    } else {
        if (self->placedObject != 0) {
            pos[0] = self->placedObject->worldPos;
            PlacedObject* placed = self->placedObject;
            rot[0] = placed->worldRot.r[0];
            rot[1] = placed->worldRot.r[1];
            rot[2] = placed->worldRot.r[2];
        } else {
            pos[0] = self->pos;
            rot[0] = self->rot.r[0];
            rot[1] = self->rot.r[1];
            rot[2] = self->rot.r[2];
        }
    }
    if (frame != 0) {
        TransformPointBetweenFrames(0, (PlacedObject*)frame, pos, pos);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, (Mat3*)rot, (Mat3*)rot);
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
    Vec4 pos2;
    Mat3 rot2;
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
            ComputeObjectFrameAtTime((PlacedObject*)to, 0, lead, &pos2, &rot2, 0, 0);
            Vu0::Q(*out) = Vu0::RotateTransposed(rot2, Vu0::Sub(Vu0::Q(*out), Vu0::Q(pos2)));
        }
        break;
    }
    }
}

// Writes the yaw a heading record names: that of its object's rotation, or of its collider's,
// seen from the frame, else the yaw stored in the record.
void GetObjectPoolHeadingYaw(ObjectPoolHeading* self, f32* out, void* frame)
{
    f32 rot[12];
    if (self->object != 0) {
        GetObjectWorldRotation(self->object, (Mat3*)rot);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, (Mat3*)rot, (Mat3*)rot);
        *out = ArctangentOfRatio(rot[1], rot[0]);
    } else if (self->collider != 0) {
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &self->collider->worldRot, (Mat3*)rot);
        *out = ArctangentOfRatio(rot[1], rot[0]);
    } else {
        *out = self->yaw;
    }
}

// Writes the pitch a heading record names: the elevation of its object's rotation seen from the
// frame, else the pitch stored in the record.
void GetObjectPoolHeadingPitch(ObjectPoolHeading* self, f32* out, void* frame)
{
    f32 rot[12] __attribute__((aligned(16)));
    if (self->object != 0) {
        GetObjectWorldRotation(self->object, (Mat3*)rot);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, (Mat3*)rot, (Mat3*)rot);
        u128 row0 = Vu0::Q(*(u128*)rot);
        *out = ArctangentOfRatio(rot[2], Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(row0, row0))));
    } else {
        *out = self->pitch;
    }
}

// Slot 16 of the fourth boss: starts the agent and makes itself the world's active follower.
void StartPandaKingBoss(PandaKingBoss* self)
{
    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
}

// Slot 0x16C of the fourth boss: 0 while the pad-select hold is set, else its free flag.
s32 CanPandaKingBossSeeTarget(PandaKingBoss* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0)
        return 0;
    return self->seesTarget;
}

// Slot 94 of the fourth boss: the agent's goal, and in state 0x10 the position of the object its
// slot 98 (AgentDescriptor::selectTarget) returns.
void UpdatePandaKingBossGoal(PandaKingBoss* self, s32 flag)
{
    UpdateAgentGoal(self, flag);
    if (self->state == AGENT_STATE_HURT) {
        void* target = self->desc08()->selectTarget(self);
        if (target != 0)
            SetAgentGoalPoint(self, &((PlacedObject*)target)->worldPos);
    }
}

// Slot 90 of the fourth boss: the agent's state update, and in state 0x10 it turns toward the goal
// point.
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

// Slot 17 of the fourth boss: updates the agent, then stops and forgets the animation player at
// +0xC20 once its rate has fallen to 0.
void UpdatePandaKingBoss(PandaKingBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
    AnimationPlayer* player = self->hitPlayer;
    if (player != 0) {
        if (player->speed == 0.0f) {
            StopAnimationPlayer(player);
            self->hitPlayer = 0;
        }
    }
}

// Slot 46 of the fourth boss: shows the gauge bar element while the menus and fade are clear,
// otherwise hides it.
void ShowPandaKingBossBar(void)
{
    if (AreMenusAndFadeClear()) {
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    } else {
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
    }
}

// Object event handler of the world 4 boss: on an event with flag 0x20 it counts the hit, lowers
// the gauge, sends a message to its attached object and starts one of three animations (chosen by
// the event's extra flags and the player's aim mode); then handles the event as an agent.
s32 HandlePandaKingBossObjectEvent(PandaKingBoss* self, ObjectEvent* ev)
{
    if (self->hitAnimation != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) != 0) {
        self->hitCount = self->hitCount + 1;
        DecrementGaugeCount(&g_gaugeBarElement);
        if (self->memberGroup != 0) {
            SlotMessage msg;
            msg.kind = 6;
            msg.vb = ev->pos;
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
            BaseObject* group = self->memberGroup;
            group->desc->receiveMessage(group, &msg);
        }
        // The reaction: by the cane's attack mode, the jump attack's, or the default
        Animation* which;
        if ((ev->attackMask & ATTACK_KIND_CANE) != 0) {
            if (g_player == 0 || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING)
                which = self->hitAnimation;
            else
                which = self->altHitAnimation;
        } else if ((ev->attackMask & ATTACK_KIND_JUMP_ATTACK) != 0) {
            which = self->thirdHitAnimation;
        } else {
            which = self->hitAnimation;
        }
        ReplaceAnimationPlayer(which, self, 1, &self->hitPlayer, 0.0f, 1.0f);
        ev->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
    }
    return HandleAgentObjectEvent(self, (ObjectEvent*)ev);
}

// Stores three animation values in the fourth boss (+0xC14, +0xC18, +0xC1C).
void SetPandaKingBossValues(PandaKingBoss* self, Animation* hit, Animation* altHit, Animation* thirdHit)
{
    self->hitAnimation = hit;
    self->altHitAnimation = altHit;
    self->thirdHitAnimation = thirdHit;
}

// Sets the method table of each screen element global (captions, gauges, timer, prompts, menus,
// letterbox, glyph elements), calls slot 0 of each of the 0x25 elements with its index and resets
// the screen fade.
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
    g_typedTextCaptionBox.vt = (const ScreenElementMethods*)g_typedTextCaptionBoxMethods;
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
    for (s32 i = 0x24; i >= 0; i--) {
        ((ScreenElement**)g_screenElements)[i]->vt->init(((ScreenElement**)g_screenElements)[i], i);
    }
    ResetScreenFade(&g_screenFade);
}

// Initialises every screen element (slot 1, last to first).
void InitScreenElements(void)
{
    ScreenElement** base = (ScreenElement**)g_screenElements;
    ScreenElement** slot = base + 36;
    s32 i = 0x24;
    do {
        i--;
        (*slot)->vt->setUp(*slot);
        slot--;
    } while (i >= 0);
}

// Updates every screen element (slot 2, last to first), then the screen fade with the live pad
// record or a blank one depending on the pad routing bit.
void UpdateScreenElements(void)
{
    ScreenElement** slots = (ScreenElement**)g_screenElements;
    for (s32 i = 36; i >= 0; i--) {
        ScreenElement* element = slots[i];
        element->vt->updateSlide(element);
    }
    ScreenFade* fade = &g_screenFade;
    void* pad;
    if (g_padRouting & 4) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    UpdateScreenFade(fade, (PadRecord*)pad);
}

// Hides every screen element (slot 16 with 0).
void HideScreenElements(void)
{
    ScreenElement** base = (ScreenElement**)g_screenElements;
    ScreenElement** slot = base + 36;
    s32 i = 0x24;
    do {
        ScreenElement* element = *slot;
        slot--;
        element->vt->setMode(element, 0);
        i--;
    } while (i >= 0);
}

// Resets every screen element (slot 5).
void ResetScreenElements(void)
{
    ScreenElement** slot = (ScreenElement**)g_screenElements;
    s32 n = 0x24;
    do {
        n--;
        ScreenElement* element = *slot;
        element->vt->reset(element);
        slot++;
    } while (n >= 0);
}

// Lets each shown screen element that has a queueing slot (10) queue its draw;
// QueueScreenElementDraws calls it.
void QueueEachScreenElementDraw(void)
{
    s32 n = 0x24;
    ScreenElement** slot = (ScreenElement**)g_screenElements;
    do {
        ScreenElement* element = *slot;
        slot++;
        n--;
        if (element->mode != 0) {
            void (*fn)(ScreenElement*) = element->vt->queueDraw;
            if (fn != 0) {
                fn(element);
            }
        }
    } while (n >= 0);
}

// Draws every screen element that is on (slot 9), then the screen fade and the cycling glyph
// element.
void DrawScreenElements(void)
{
    s32 i;
    for (i = 0; i < 0x25; i++) {
        ScreenElement* element = ((ScreenElement**)g_screenElements)[i];
        if (element->mode != 0) {
            element->vt->draw(element);
        }
    }
    DrawScreenFade(&g_screenFade);
    DrawCyclingGlyphElement((CyclingGlyphElement*)&g_cyclingGlyphElement);
}

// Sets up a screen element from its placement record number: slide times of 0.25, the default
// clock, its size, and its position at the hidden spot.
void InitScreenElement(ScreenElement* self, s32 index)
{
    self->place = (ElementPlace*)((u8*)&g_elementPlaces + index * 20);
    self->outTime = 0.25f;
    self->inTime = 0.25f;
    self->clock = &g_elapsedTime;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    self->x = self->hiddenX;
    self->y = self->hiddenY;
}
