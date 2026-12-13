// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "assist_controller.h"
#include "screen_element.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "list_iter.h"
#include "signal_repeater.h"
#include "transform_object.h"
#include "rat.h"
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
#include "functions/signal_repeater.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/assist_controller.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/screen_fade.h"
#include "functions/switched_collider.h"
#include "math_constants.h"

extern s32 g_sprintCaptionState;

// "No checkpoint position yet": the flag table's point when cleared (FLT_MAX in every coordinate).
#define FLAG_TABLE_NO_POINT F32_MAX
// An active repeater activates again only this far from where the last one activated.
#define FLAG_RERAISE_DISTANCE 1000.0f
// The pad pattern a strike on the repeater plays, and for how long (seconds).
#define FLAG_HIT_PAD_PATTERN 2
#define FLAG_HIT_PAD_SECONDS 0.2f

// The keys of a signal repeater's state graph its walker is sent to.
enum SignalRepeaterStateKey {
    SIGNAL_REPEATER_STATE_INACTIVE = 0x546,         // started with its flag clear
    SIGNAL_REPEATER_STATE_ACTIVE_BEFORE = 0x547,    // started with its flag set (activated before the last death)
    SIGNAL_REPEATER_STATE_ACTIVATED = 0x548,        // activated now for the first time
    SIGNAL_REPEATER_STATE_REACTIVATED = 0x549,      // activated again
};

// The file's .rodata: the FLT_MAX literal of ResetFlagTable, then the literal of
// UpdateSignalRepeater.

// The file's .data: the loader's link table of class 0x38, then the flag table (its bitmap and
// the snapshot SaveFlagTableSnapshot saves, 0x430 bytes in two labels).
u32 g_signalRepeaterLinks[4] = { 2, 0x545, 0x5A8, 0 };
// The one FlagTable has a second label at its point (0x210), so it is defined as two byte
// arrays; the other files declare it as FlagTable.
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
s32 TestPointAgainstObjectShape(PlacedObject* self, void* point)
{
    Vec4 localPoint;
    ConvertPointIntoObjectFrame((TransformObject*)self, (Vec4*)point, &localPoint);
    return IsPointInsideFaceTree(self->faceTree, &localPoint);
}

// Initializes the signal repeater: its bit in the flag table, the next ordinal of the world's
// count at +0x2304 (its progress mark), no arrival id and anchors of 3.
void InitSignalRepeater(SignalRepeater* self)
{
    InitCollider(self);
    self->flagIndex = TakeFlagTableIndex((FlagTable*)g_flagTable);
    self->arrivalId = -1;
    self->ordinal = self->world->signalRepeaterCount++;
    SetColliderAnchors(self, 3, NULL, 3, NULL);
}

// Loads the signal repeater (as a collider), resolves its link (the state graph), and sorts its
// children: trigger shapes (kind 0x7B) and animations (kind 0x83), each resolved and started.
void LoadSignalRepeater(SignalRepeater* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_signalRepeaterLinks);

    // Sort the children: trigger shapes (kind 0x7B) and animations (kind 0x83)
    ScopedListFrame frame(&self->children);
    void* head = *(void**)&self->children;
    frame.cursor = (u8*)((s32)head + frame.next_off);
    void* node = head;
    if (node != NULL) {
        do {
            if (IsObjectOfKind((BaseObject*)node, CLASS_FLAG_SHAPE_OBJECT)) {
                self->triggers[self->triggerCount++] = (BaseObject*)node;
            } else {
                if (!IsObjectOfKind((BaseObject*)node, CLASS_ANIMATION)) {
                    goto nextChild;
                }
                self->animations[self->animationCount++] = (BaseObject*)node;
            }
            StartAndDetachObject((BaseObject*)node);
nextChild:
            void* next = *(void**)frame.cursor;
            frame.cursor = (u8*)((s32)next + frame.next_off);
            node = next;
        } while (node != NULL);
    }
}

// After loading, adds the animations and the trigger shapes found by the ids the level data gave
// (those that exist).
void ResolveSignalRepeaterIds(SignalRepeater* self)
{
    PostLoadPlacedObject(self);
    s32 i;
    for (i = 0; i < self->animationIdCount; i++) {
        void* found = FindNearestObjectById(self->world, self->animationIds[i], self);
        if (found != NULL) {
            self->animations[self->animationCount++] = (BaseObject*)found;
        }
    }
    for (i = 0; i < self->triggerIdCount; i++) {
        void* found = FindNearestObjectById(self->world, self->triggerIds[i], self);
        if (found != NULL) {
            self->triggers[self->triggerCount++] = (BaseObject*)found;
        }
    }
}

// Starts the signal repeater: starts its animations and trigger shapes, finds its arrival point
// (by id, or its last child of kind 0x74), and, when it has a state graph, creates its state
// walker, sending it to active-before when its flag is already set in the flag table.
void StartSignalRepeater(SignalRepeater* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->animationCount; i++)
        StartAndDetachObject(self->animations[i]);
    for (s32 i = 0; i < self->triggerCount; i++)
        StartAndDetachObject(self->triggers[i]);
    // Without an arrival id, the arrival point is the last child of kind 0x74, known by its alias
    // id or its own id
    if (self->arrivalId == -1) {
        ListFrame it;
        u8* obj;
        ListWalkBegin::Of(&it, (ObjectList*)&self->children);
        while ((obj = ListWalkNext::Of(&it)) != NULL) {
            if (IsObjectOfKind((BaseObject*)obj, CLASS_ARRIVAL_POINT) != 0) {
                self->arrivalId = GetAliasId((BaseObject*)obj);
                if (self->arrivalId == -1)
                    self->arrivalId = ((BaseObject*)obj)->id;
                self->arrivalPoint = (BaseObject*)obj;
            }
        }
        g_activeListFrames = (ListFrame*)it.prev;
    } else {
        self->arrivalPoint = FindNearestObjectById(self->world, self->arrivalId, self);
    }
    // The state walker starts inactive, or goes straight to active-before when the flag is set
    if (self->stateGraph != NULL) {
        self->walker = (StateWalker*)CreateStateWalker(self->stateGraph, self, SIGNAL_REPEATER_STATE_INACTIVE, 0);

        if (TestFlagTableBit((FlagTable*)g_flagTable, self->flagIndex) != 0)
            SetStateWalkerTarget(self->walker, SIGNAL_REPEATER_STATE_ACTIVE_BEFORE);
    }
}

// Copies the collider but keeps its own flag index and ordinal, and gives the copy its own
// copies of the objects in both of its lists.
void CopySignalRepeater(SignalRepeater* self, SignalRepeater* src)
{
    s32 ownFlagIndex = self->flagIndex;
    s32 ownOrdinal = self->ordinal;
    CopyCollider(self, src);
    self->flagIndex = ownFlagIndex;
    self->ordinal = ownOrdinal;
    for (s32 i = 0; i < self->animationCount; i++) {
        self->animations[i] = CreateObjectCopy(self->animations[i], self->world, self);
    }
    for (s32 j = 0; j < self->triggerCount; j++) {
        self->triggers[j] = CreateObjectCopy(self->triggers[j], self->world, self);
    }
}

// Per-frame update: taken out of the world once a Master Thief Sprint's timer runs (no
// checkpoints in a sprint); else, when the active player stands inside one of its trigger shapes,
// it records the shape's position as the table's point and activates. An active repeater does so
// again only after another flag changed and with the player 1000 or more from that point.
void UpdateSignalRepeater(SignalRepeater* self, f32 dt)
{
    UpdateCollider(self, dt);
    // Once a sprint's timer runs, the object takes itself out of its parent
    if (g_sprintCaptionState >= SPRINT_CAPTION_STATE_RUNNING) {
        self->desc->removeFromParent(self);
        return;
    }
    PlacedObject* player = (PlacedObject*)GetActiveSwitchedCollider();
    if (player == NULL) {
        return;
    }
    // Already active: it may activate again only after the table has changed and the player is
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
    // The player inside one of the trigger shapes activates it at that shape's position
    for (s32 i = 0; i < self->triggerCount; i++) {
        void* shape = self->triggers[i];
        if (TestPointAgainstObjectShape((PlacedObject*)shape, &player->worldPos)) {
            GetObjectWorldPosition((BaseObject*)shape, (Vec4*)g_flagTableSaved);
            ActivateSignalRepeater(self);
            break;
        }
    }
}

// An event from the active switched collider (Sly striking it) activates it, with a short pad
// rumble unless the strike is a projectile, and counts as handled; any other event takes the base
// handling.
s32 HandleSignalRepeaterEvent(SignalRepeater* self, ObjectEvent* ev)
{
    void* active = GetActiveSwitchedCollider();
    if (ev->source == active) {
        if ((ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            StartPadRecordPattern(&g_padRecord, FLAG_HIT_PAD_PATTERN, FLAG_HIT_PAD_SECONDS);
        }
        ActivateSignalRepeater(self);
        return 1;
    }
    return HandleObjectEvent(self, ev);
}

// Activates the signal repeater (a checkpoint reached): lowers the assist level for the progress
// (LowerAssistForProgress), sets its flag and takes the flag table's snapshot with its arrival
// point's id and the outermost alias id of its tree (SaveFlagTableSnapshot: where a death brings
// the player back, and the flags it restores), starts its animations and moves its state walker to
// activated, or activated again.
void ActivateSignalRepeater(SignalRepeater* self)
{
    LowerAssistForProgress(&g_assistController, self);
    s32 stateKey;
    if (self->walker != NULL) {
        stateKey = TestFlagTableBit((FlagTable*)g_flagTable, self->flagIndex) ? SIGNAL_REPEATER_STATE_REACTIVATED : SIGNAL_REPEATER_STATE_ACTIVATED;
    }
    // The snapshot names the outermost alias of the repeater's tree when its arrival point is inside it
    s32 aliasId = -1;
    SetFlagTableBit((FlagTable*)g_flagTable, self->flagIndex);
    if (IsObjectDescendantOf(self->arrivalPoint, self)) {
        for (BaseObject* node = self; node != NULL; node = node->parent) {
            ObjectAlias* alias = node->alias;
            if (alias != NULL) {
                aliasId = alias->id;
            }
        }
        if (aliasId == -1) {
            aliasId = self->id;
        }
    }
    SaveFlagTableSnapshot((FlagTable*)g_flagTable, self->arrivalId, aliasId);
    for (s32 i = 0; i < self->animationCount; i++) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)self->animations[i], NULL, 0.0f, 1.0f, 0, NULL);
    }
    if (self->walker != NULL) {
        SetStateWalkerTarget(self->walker, stateKey);
    }
}

// Adds the id of a trigger shape (ResolveSignalRepeaterIds looks it up); the level loader's
// property setter calls it.
void AddSignalRepeaterTriggerId(SignalRepeater* self, s32 id)
{
    self->triggerIds[self->triggerIdCount++] = id;
}

// Adds the id of an animation (ResolveSignalRepeaterIds looks it up); the id comes in a
// pointer-sized argument.
void AddSignalRepeaterAnimationId(SignalRepeater* self, void* id)
{
    self->animationIds[self->animationIdCount++] = (s32)id;
}

// Sets the id of the arrival point StartSignalRepeater looks up.
void SetSignalRepeaterArrivalId(SignalRepeater* self, s32 value)
{
    self->arrivalId = value;
}
