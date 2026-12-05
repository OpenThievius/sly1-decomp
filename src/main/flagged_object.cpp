// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "assist_controller.h"
#include "screen_element.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "list_iter.h"
#include "flagged_object.h"
#include "transform_object.h"
#include "object_gatherer.h"
#include "world.h"
#include "object_event.h"
#include "screen_fade.h"
#include "class_id.h"
#include "flag_table.h"
#include "vu0.h"
#include "object_finder.h"
#include "list_walk.h"
#include "pad_record.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/flagged_object.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/switched_collider.h"
#include "math_constants.h"

extern s32 g_timerCaptionState;

// "No flag raised yet": the flag table's point when cleared (FLT_MAX in every coordinate).
#define FLAG_TABLE_NO_POINT F32_MAX
// A raised flag may be raised again only this far from where it was last raised.
#define FLAG_RERAISE_DISTANCE 1000.0f
// The pad pattern a hit on the flagged object plays, and for how long (seconds).
#define FLAG_HIT_PAD_PATTERN 2
#define FLAG_HIT_PAD_SECONDS 0.2f

// The keys of a flagged object's state graph its walker is sent to.
enum FlaggedObjectStateKey {
    FLAGGED_STATE_UNRAISED = 0x546,         // started with its flag clear
    FLAGGED_STATE_ALREADY_RAISED = 0x547,   // started with its flag set (a checkpoint passed before)
    FLAGGED_STATE_RAISED = 0x548,           // the flag raised now for the first time
    FLAGGED_STATE_RAISED_AGAIN = 0x549,     // the flag raised again
};

// The file's .rodata: the FLT_MAX literal of ResetFlagTable, then the literal of
// UpdateFlaggedObject.

// The file's .data, in retail's order: the loader's link table of class 0x38, then the flag
// table (its bitmap and the snapshot SaveFlagTableSnapshot saves, 0x430 bytes in two labels).
u32 g_flaggedObjectLinks[4] = { 2, 0x545, 0x5A8, 0 };
// Retail has two labels over the one FlagTable (g_flagTableSaved at its 0x210), so it is defined as two
// byte arrays; the other files declare it as FlagTable.
u8 g_flagTable[528] = {0};
u8 g_flagTableSaved[544] = {0};

// Clears the flag table: no live or saved flags, the index counter at 0, the point set to a
// huge value and no fade recorded.
void ResetFlagTable(FlagTable* table)
{
    table->nextIndex = 0;
    table->live.count = 0;
    FillMemory(table->live.bits, 0, sizeof(table->live.bits));
    table->changed = 0;
    Vu0::Q(table->point) = Vu0::FromFloats(FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT);
    // The snapshot together with the two arrival keys after it
    FillMemory(&table->saved, 0, sizeof(table->saved) + sizeof(table->checkpointArrivalKeyA) + sizeof(table->checkpointArrivalKeyB));
    table->hasCheckpointArrival = 0;
    table->checkpointArrivalKeyA = -1;
    table->checkpointArrivalKeyB = -1;
}

// Saves a copy of the live flags (clearing the changed mark) together with the two fade values
// arrivalKeyA and arrivalKeyB, to be restored later by RestoreFlagTableSnapshot.
void SaveFlagTableSnapshot(FlagTable* table, s32 arrivalKeyA, s32 arrivalKeyB)
{
    table->changed = 0;
    table->saved = table->live;
    table->checkpointArrivalKeyA = arrivalKeyA;
    table->checkpointArrivalKeyB = arrivalKeyB;
    table->hasCheckpointArrival = 1;
}

// Starts a screen fade, using the fade values the table saved (flags 0x11) or none (flags
// 0x10).
void StartScreenFadeFromFlagTable(FlagTable* table)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = &g_loadedLevelKey;
    if (table->hasCheckpointArrival != 0) {
        request.arrivalKeyA = table->checkpointArrivalKeyA;
        request.arrivalKeyB = table->checkpointArrivalKeyB;
        request.flags = WORLD_LOAD_FLAG_RESTORE_CHECKPOINT | WORLD_LOAD_FLAG_SHOW_LIVES;
    } else {
        request.arrivalKeyA = -1;
        request.arrivalKeyB = -1;
        request.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
    }
    StartScreenFade(&g_screenFade, &request, SCREEN_FADE_STYLE_SLOW);
}

// Puts the saved flags back as the live ones and clears the changed mark and the index counter.
void RestoreFlagTableSnapshot(FlagTable* table)
{
    table->nextIndex = 0;
    table->live = table->saved;
    table->changed = 0;
}

// Gives the next free flag index of the table (counting from 1).
s32 TakeFlagTableIndex(FlagTable* table)
{
    table->nextIndex = table->nextIndex + 1;
    return table->nextIndex;
}

// Whether the flag with this index is set in the table's live flags.
s32 TestFlagTableBit(FlagTable* table, s32 index)
{
    s32 mask = 1 << (index & 7);
    return (table->live.bits[index / 8] & mask) != 0;
}

// Sets one flag of the table, raising the live count and marking the table changed when it was
// clear.
void SetFlagTableBit(FlagTable* self, s32 bit)
{
    u8* bits = self->live.bits;
    u8* byte = bits + bit / 8;
    s32 mask = 1 << (bit & 7);
    s32 wasSet = *byte & mask;
    if (wasSet == 0) {
        self->changed = 1;
    }
    if (!(*byte & mask)) {
        *byte = (u8)(*byte | mask);
        self->live.count++;
    }
}

// Clears one flag of the table, lowering the live count and marking the table changed when it
// was set.
void ClearFlagTableBit(FlagTable* self, s32 bit)
{
    u8* bits = self->live.bits;
    u8* byte = bits + bit / 8;
    s32 mask = 1 << (bit & 7);
    s32 wasSet = *byte & mask;
    if (wasSet != 0) {
        self->changed = 1;
    }
    if (*byte & mask) {
        *byte = (u8)(*byte & ~mask);
        self->live.count--;
    }
}

// Reads an object's rotation (at +0x50), position (+0x40), four mesh tables (+0x80 to +0x8C)
// and its property records from the stream.
void ReadObjectTransformAndTables(MeshObject* self, BufferedStream* stream)
{
    ReadBufferedRotation3(stream, &self->rot);
    ReadBufferedVector3(stream, &self->pos);
    ReadMeshTables(stream, &self->pointCount, &self->points, &self->linkCount, &self->links);
    ReadPropertyRecords(self, stream);
}

// Whether a point lies inside the object's shape: converts it to the object's frame and tests
// it against the face tree.
s32 TestPointAgainstObjectShape(ObjectGatherer* self, void* point)
{
    Vec4 localPoint;
    ConvertPointIntoObjectFrame((TransformObject*)self, (Vec4*)point, &localPoint);
    return IsPointInsideFaceTree((FaceTreeNode*)self->f8C, (FacePoint*)&localPoint);
}

// Initialises the collider, gives it a flag-table index and the next ordinal of the world's
// count at +0x2304, no child id and anchors of 3.
void InitFlaggedObject(FlaggedObject* self)
{
    InitCollider(self);
    self->flagIndex = TakeFlagTableIndex((FlagTable*)g_flagTable);
    self->childId = -1;
    World* world = self->world;
    self->ordinal = world->flaggedObjectCount++;
    SetColliderAnchors(self, 3, 0, 3, 0);
}

// Loads the flagged object (as a collider), resolves its links, and sorts its children into two
// lists: those of kind 0x7B into the B list and those of kind 0x83 into the A list, each resolved
// and started.
void CollectChildLists(FlaggedObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_flaggedObjectLinks);

    // Sort the children: trigger shapes (kind 0x7B) into the B list, animations (kind 0x83)
    // into the A list
    ScopedListFrame frame(&self->children);
    // a field access here changes retail's code
    void* head = *(void**)((u8*)self + 0x34);
    frame.cursor = (void*)((s32)head + frame.next_off);
    void* node = head;
    if (node != 0) {
        do {
            // Written with a goto: a flag, or a Resolve call in each branch, both change the code
            if (IsObjectOfKind((BaseObject*)node, CLASS_FLAG_SHAPE_OBJECT)) {
                self->objsB[self->countB++] = node;
            } else {
                if (!IsObjectOfKind((BaseObject*)node, CLASS_ANIMATION)) {
                    goto nextChild;
                }
                self->objsA[self->countA++] = node;
            }
            ResolveAndStartObject((BaseObject*)node);
nextChild:
            void* next = *(void**)frame.cursor;
            frame.cursor = (void*)((s32)next + frame.next_off);
            node = next;
        } while (node != 0);
    }
}

// After loading, appends to the A list and the B list the objects found by the ids stored for
// each (those that exist).
void ResolveListIds(FlaggedObject* self)
{
    PostLoadPlacedObject(self);
    s32 i;
    for (i = 0; i < self->nIdsA; i++) {
        void* found = FindFirstObjectByIdMode4(self->world, self->idsA[i], self);
        if (found != 0) {
            self->objsA[self->countA++] = found;
        }
    }
    for (i = 0; i < self->nIdsB; i++) {
        void* found = FindFirstObjectByIdMode4(self->world, self->idsB[i], self);
        if (found != 0) {
            self->objsB[self->countB++] = found;
        }
    }
}

// Starts the flagged object: starts the objects of both lists, finds its child (by id, or the
// first child of kind 0x74 when it has none yet), and, when it has a state graph, creates its
// state walker, sending it to key 0x547 when its flag is already set in the flag table.
void StartFlaggedObject(FlaggedObject* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->countA; i++)
        ResolveAndStartObject((BaseObject*)self->objsA[i]);
    for (s32 i = 0; i < self->countB; i++)
        ResolveAndStartObject((BaseObject*)self->objsB[i]);
    // Without a child id, the child is the last child of kind 0x74, known by its alias id or its
    // own id
    if (self->childId == -1) {
        ListFrame it;
        u8* obj;
        ListWalkBegin::Of(&it, (ObjectList*)&self->children);
        while ((obj = ListWalkNext::Of(&it)) != 0) {
            if (IsObjectOfKind((BaseObject*)obj, CLASS_ARRIVAL_POINT) != 0) {
                self->childId = GetAliasId((BaseObject*)obj);
                if (self->childId == -1)
                    self->childId = ((BaseObject*)obj)->id;
                self->child = obj;
            }
        }
        g_activeListFrames = (ListFrame*)it.prev;
    } else {
        self->child = FindFirstObjectByIdMode4(self->world, self->childId, self);
    }
    // The state walker starts unraised, or goes straight to already raised when the flag is set
    if (self->stateGraph != 0) {
        self->handle = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, FLAGGED_STATE_UNRAISED, 0);

        if (TestFlagTableBit((FlagTable*)g_flagTable, self->flagIndex) != 0)
            SetStateWalkerTarget(self->handle, FLAGGED_STATE_ALREADY_RAISED);
    }
}

// Copies the collider but keeps its own flag index and ordinal, and gives the copy its own
// copies of the objects in both of its lists.
void CopyFlaggedObject(FlaggedObject* self, FlaggedObject* src)
{
    s32 ownFlagIndex = self->flagIndex;
    s32 ownOrdinal = self->ordinal;
    CopyCollider(self, src);
    self->flagIndex = ownFlagIndex;
    self->ordinal = ownOrdinal;
    for (s32 i = 0; i < self->countA; i++) {
        self->objsA[i] = CreateObjectCopy((BaseObject*)self->objsA[i], self->world, self);
    }
    for (s32 j = 0; j < self->countB; j++) {
        self->objsB[j] = CreateObjectCopy((BaseObject*)self->objsB[j], self->world, self);
    }
}

// Per-frame update: when the active player enters the shape of one of the B objects and the
// object's flag is not yet set (or was set far away), it saves that object's position in the flag
// table and raises the flag.
void UpdateFlaggedObject(FlaggedObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    // Once a sprint's timer runs, the object takes itself out of its parent
    if (g_timerCaptionState >= SPRINT_CAPTION_STATE_RUNNING) {
        self->desc->removeFromParent(self);
        return;
    }
    PlacedObject* player = (PlacedObject*)GetActiveSwitchedCollider();
    if (player == 0) {
        return;
    }
    // Already raised: it may be raised again only after the table has changed and the player is
    // 1000 units or more from the saved point, which is then forgotten
    FlagTable* table = (FlagTable*)g_flagTable;
    if (TestFlagTableBit(table, self->flagIndex)) {
        if (table->changed == 0) {
            return;
        }
        u128 offset = Vu0::Sub(Vu0::Q(table->point), Vu0::Q(player->worldPos));
        if (Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < FLAG_RERAISE_DISTANCE) {
            return;
        }
        Vu0::Q(table->point) = Vu0::FromFloats(FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT);
    }
    // The player inside one of the trigger shapes raises the flag at that shape's position
    for (s32 i = 0; i < self->countB; i++) {
        void* shape = self->objsB[i];
        if (TestPointAgainstObjectShape((ObjectGatherer*)shape, &player->worldPos)) {
            GetObjectWorldPosition((BaseObject*)shape, (Vec4*)g_flagTableSaved);
            RaiseObjectFlag(self);
            break;
        }
    }
}

// An event from the active switched collider gives a short pad pattern (unless the event's flag
// 0x10 is set) and raises the object's flag, and counts as handled; any other event takes the
// base handling.
s32 HandleFlaggedObjectEvent(FlaggedObject* self, ObjectEvent* ev)
{
    void* active = GetActiveSwitchedCollider();
    if (ev->source == active) {
        if ((ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            StartPadRecordPattern(&g_padRecord, FLAG_HIT_PAD_PATTERN, FLAG_HIT_PAD_SECONDS);
        }
        RaiseObjectFlag(self);
        return 1;
    }
    return HandleObjectEvent(self, ev);
}

// Sets the object's bit in the flag table (a checkpoint reached): lowers the assist level for it
// (LowerAssistForProgress), saves a snapshot
// of the flag table with the child's id and the alias id of its tree, starts the animations of
// the A list and moves its state walker to raised, or raised again.
void RaiseObjectFlag(FlaggedObject* self)
{
    LowerAssistForProgress(&g_assistController, self);
    s32 stateKey;
    if (self->handle != 0) {
        stateKey = TestFlagTableBit((FlagTable*)g_flagTable, self->flagIndex) ? FLAGGED_STATE_RAISED_AGAIN : FLAGGED_STATE_RAISED;
    }
    // The snapshot names the outermost alias of the object's tree when its child is inside it
    s32 aliasId = -1;
    SetFlagTableBit((FlagTable*)g_flagTable, self->flagIndex);
    if (IsObjectDescendantOf((BaseObject*)self->child, self)) {
        for (BaseObject* node = self; node != 0; node = node->parent) {
            ObjectAlias* alias = node->alias;
            if (alias != 0) {
                aliasId = alias->id;
            }
        }
        if (aliasId == -1) {
            aliasId = self->id;
        }
    }
    SaveFlagTableSnapshot((FlagTable*)g_flagTable, self->childId, aliasId);
    for (s32 i = 0; i < self->countA; i++) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)self->objsA[i], 0, 0.0f, 1.0f, 0, 0);
    }
    if (self->handle != 0) {
        SetStateWalkerTarget(self->handle, stateKey);
    }
}

// Adds an id to the object's B list of ids (the trigger shapes ResolveListIds looks up); the
// level loader's property setter calls it.
void AppendFlaggedObjectIdB(FlaggedObject* self, s32 id)
{
    self->idsB[self->nIdsB++] = id;
}

// Adds an id to the object's A list of ids (the animations ResolveListIds looks up); the id
// comes in a pointer-sized argument.
void AppendFlaggedObjectIdA(FlaggedObject* self, void* id)
{
    self->idsA[self->nIdsA++] = (s32)id;
}

// Sets the id of the child StartFlaggedObject looks up.
void SetFlaggedChildId(FlaggedObject* self, s32 value)
{
    self->childId = value;
}
