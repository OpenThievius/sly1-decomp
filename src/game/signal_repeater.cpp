// SPDX-License-Identifier: CC0-1.0
// The flag table, which keeps what a level remembers across a lost life, and Bentley's signal repeaters,
// the checkpoints that save it (SignalRepeater).
#include "common.h"
#include "controllable.h"
#include "world_load_request.h"
#include "screen_element.h"
#include "list_iter.h"
#include "signal_repeater.h"
#include "transform_object.h"
#include "world.h"
#include "object_event.h"
#include "attack_kind.h"
#include "screen_fade.h"
#include "class_id.h"
#include "flag_table.h"
#include "vu0.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/signal_repeater.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/assist_controller.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/screen_fade.h"
#include "functions/controllable.h"
#include "functions/effect_spawner.h"
#include "functions/memory_set.h"
#include "functions/object_list.h"
#include "functions/screen_element_set.h"
#include "math_constants.h"
#include "object_link.h"
#include "level_data_ids.h"

// FlagTable::point where there is none.
#define FLAG_TABLE_NO_POINT F32_MAX
// How far Sly must have moved from where he last saved before an active repeater saves again.
#define SIGNAL_REPEATER_REACTIVATE_DISTANCE 1000.0f
// The rumble of a hit on it.
#define SIGNAL_REPEATER_HIT_PAD_PATTERN 2
#define SIGNAL_REPEATER_HIT_PAD_SECONDS 0.2f

ObjectLink g_signalRepeaterLinks[] = {
    { OBJECT_LINK_OPTIONAL, SIGNAL_REPEATER_GRAPH_ID, offsetof(SignalRepeater, stateGraph) },
};
FlagTable g_flagTable = { { 0 } };

void ResetFlagTable(FlagTable* table)
{
    table->nextIndex = 0;
    table->live.count = 0;
    FillMemory(table->live.bits, 0, sizeof(table->live.bits));
    table->changed = 0;
    Vu0::Q(table->point) = Vu0::FromFloats(FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT);
    // The snapshot and the two arrival ids after it.
    FillMemory(&table->saved, 0, sizeof(table->saved) + sizeof(table->checkpointArrivalPointId)
               + sizeof(table->checkpointArrivalScopeId));
    table->hasCheckpointArrival = 0;
    table->checkpointArrivalPointId = OBJECT_ID_NONE;
    table->checkpointArrivalScopeId = OBJECT_ID_NONE;
}

// Saves the flags, and where Sly arrives, for the next time the level is reloaded.
void SaveFlagTableSnapshot(FlagTable* table, s32 arrivalId, s32 arrivalScopeId)
{
    table->changed = 0;
    table->saved = table->live;
    table->checkpointArrivalPointId = arrivalId;
    table->checkpointArrivalScopeId = arrivalScopeId;
    table->hasCheckpointArrival = 1;
}

// Reloads the level after a lost life, from the last checkpoint or, without one, from the start.
void ReloadLevelFromCheckpoint(FlagTable* table)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = &g_worldLoadRequest.current;
    if (table->hasCheckpointArrival != 0) {
        request.arrivalPointId = table->checkpointArrivalPointId;
        request.arrivalScopeId = table->checkpointArrivalScopeId;
        request.flags = WORLD_LOAD_FLAG_RESTORE_CHECKPOINT | WORLD_LOAD_FLAG_SHOW_LIVES;
    } else {
        request.arrivalPointId = OBJECT_ID_NONE;
        request.arrivalScopeId = OBJECT_ID_NONE;
        request.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
    }
    StartScreenFade(&g_screenFade, &request, SCREEN_FADE_STYLE_SLOW);
}

// Puts the saved flags back, before the reloaded level's objects take their flags again.
void RestoreFlagTableSnapshot(FlagTable* table)
{
    table->nextIndex = 0;
    table->live = table->saved;
    table->changed = 0;
}

// Returns the index of the next free flag. The objects take theirs in the order they are created, so each gets
// the same one when the level is loaded again.
s32 TakeFlagTableIndex(FlagTable* table)
{
    table->nextIndex++;
    return table->nextIndex;
}

s32 TestFlagTableBit(FlagTable* table, s32 index)
{
    s32 mask = 1 << (index & 7);
    return (table->live.bits[index / 8] & mask) != 0;
}

void SetFlagTableBit(FlagTable* table, s32 index)
{
    u8* bits = table->live.bits;
    u8* byte = bits + index / 8;
    s32 mask = 1 << (index & 7);
    s32 wasSet = *byte & mask;
    if (wasSet == 0) {
        table->changed = 1;
    }
    if (!(*byte & mask)) {
        *byte = (u8)(*byte | mask);
        table->live.count++;
    }
}

void ClearFlagTableBit(FlagTable* table, s32 index)
{
    u8* bits = table->live.bits;
    u8* byte = bits + index / 8;
    s32 mask = 1 << (index & 7);
    s32 wasSet = *byte & mask;
    if (wasSet != 0) {
        table->changed = 1;
    }
    if (*byte & mask) {
        *byte = (u8)(*byte & ~mask);
        table->live.count--;
    }
}

// Reads a zone shape or a rat hole: its place, its volume and its properties.
void LoadMeshObject(MeshObject* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    ReadVolumeTree(stream, &self->facePlaneCount, &self->facePlanes, &self->faceTreeNodeCount, &self->faceTree);
    ReadPropertyRecords(self, stream);
}

// Returns whether a point of the world lies inside the object's shape.
s32 IsPointInsideObjectShape(PlacedObject* self, const Vec4* point)
{
    Vec4 localPoint;
    ConvertPointIntoObjectFrame((TransformObject*)self, point, &localPoint);
    return IsPointInsideFaceTree(self->faceTree, &localPoint);
}

void InitSignalRepeater(SignalRepeater* self)
{
    InitCollider(self);
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->arrivalId = OBJECT_ID_NONE;
    self->ordinal = self->world->signalRepeaterCount++;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Loads the repeater, and takes the trigger shapes and the animations out of its children.
void LoadSignalRepeater(SignalRepeater* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_signalRepeaterLinks), g_signalRepeaterLinks);

    ListWalk frame(&self->children);
    for (BaseObject* node = NextInList<BaseObject>(&frame); node; node = NextInList<BaseObject>(&frame)) {
        if (IsObjectOfKind(node, CLASS_ZONE_SHAPE)) {
            self->triggers[self->triggerCount++] = node;
        } else if (IsObjectOfKind(node, CLASS_ANIMATION)) {
            self->animations[self->animationCount++] = node;
        } else {
            continue;
        }
        StartAndDetachObject(node);
    }
}

// Adds the animations and the trigger shapes the level names by id.
void PostLoadSignalRepeater(SignalRepeater* self)
{
    PostLoadPlacedObject(self);
    s32 i;
    for (i = 0; i < self->animationIdCount; i++) {
        BaseObject* found = FindNearestObjectById(self->world, self->animationIds[i], self);
        if (found) {
            self->animations[self->animationCount++] = found;
        }
    }
    for (i = 0; i < self->triggerIdCount; i++) {
        BaseObject* found = FindNearestObjectById(self->world, self->triggerIds[i], self);
        if (found) {
            self->triggers[self->triggerCount++] = found;
        }
    }
}

void StartSignalRepeater(SignalRepeater* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->animationCount; i++) {
        StartAndDetachObject(self->animations[i]);
    }
    for (s32 i = 0; i < self->triggerCount; i++) {
        StartAndDetachObject(self->triggers[i]);
    }
    // Its own arrival point, unless the level names another.
    if (self->arrivalId == OBJECT_ID_NONE) {
        ListFrame it;
        BaseObject* obj;
        BeginListWalk(&it, &self->children);
        while ((obj = NextInList<BaseObject>(&it))) {
            if (IsObjectOfKind(obj, CLASS_ARRIVAL_POINT)) {
                self->arrivalId = GetGroupIdOrNone(obj);
                if (self->arrivalId == OBJECT_ID_NONE) {
                    self->arrivalId = obj->id;
                }
                self->arrivalPoint = obj;
            }
        }
        EndListWalk(&it);
    } else {
        self->arrivalPoint = FindNearestObjectById(self->world, self->arrivalId, self);
    }
    if (self->stateGraph) {
        self->walker = CreateStateWalker(self->stateGraph, self, SIGNAL_REPEATER_STATE_INACTIVE, 0);
        if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
            SetStateWalkerTarget(self->walker, SIGNAL_REPEATER_STATE_ACTIVE_BEFORE);
        }
    }
}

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

// Activates the repeater when Sly walks into one of its trigger shapes. An active one saves again only once
// another flag has changed and Sly has moved far enough from where he last saved. There are no checkpoints in a
// Master Thief Sprint.
void UpdateSignalRepeater(SignalRepeater* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (g_sprintCaption.state >= SPRINT_CAPTION_STATE_RUNNING) {
        self->desc->removeFromParent(self);
        return;
    }
    PlacedObject* player = GetActiveControllable();
    if (!player) {
        return;
    }
    FlagTable* table = &g_flagTable;
    if (TestFlagTableBit(table, self->flagIndex)) {
        if (table->changed == 0) {
            return;
        }
        u128 offset = Vu0::Sub(Vu0::Q(table->point), Vu0::Q(player->worldPos));
        if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < SIGNAL_REPEATER_REACTIVATE_DISTANCE) {
            return;
        }
        Vu0::Q(table->point) = Vu0::FromFloats(FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT, FLAG_TABLE_NO_POINT);
    }
    for (s32 i = 0; i < self->triggerCount; i++) {
        BaseObject* shape = self->triggers[i];
        if (IsPointInsideObjectShape((PlacedObject*)shape, &player->worldPos)) {
            GetObjectWorldPosition(shape, &g_flagTable.point);
            ActivateSignalRepeater(self);
            break;
        }
    }
}

// A hit from Sly activates it.
s32 HandleSignalRepeaterObjectEvent(SignalRepeater* self, ObjectEvent* ev)
{
    Controllable* player = GetActiveControllable();
    if (ev->source == player) {
        if ((ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            StartPadRecordPattern(&g_padRecord, SIGNAL_REPEATER_HIT_PAD_PATTERN, SIGNAL_REPEATER_HIT_PAD_SECONDS);
        }
        ActivateSignalRepeater(self);
        return 1;
    }
    return HandleColliderObjectEvent(self, ev);
}

// Saves the checkpoint: Sly comes back at its arrival point with the flags as they are now.
void ActivateSignalRepeater(SignalRepeater* self)
{
    LowerAssistForProgress(&g_assistController, self);
    s32 stateKey;
    if (self->walker) {
        stateKey = TestFlagTableBit(&g_flagTable, self->flagIndex) ? SIGNAL_REPEATER_STATE_REACTIVATED
                                                                   : SIGNAL_REPEATER_STATE_ACTIVATED;
    }
    // The arrival point is looked up in the outermost group that holds the repeater.
    s32 arrivalScopeId = OBJECT_ID_NONE;
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    if (IsObjectDescendantOf(self->arrivalPoint, self)) {
        for (BaseObject* node = self; node; node = node->parent) {
            ObjectGroupRecord* record = node->groupRecord;
            if (record) {
                arrivalScopeId = record->groupId;
            }
        }
        if (arrivalScopeId == OBJECT_ID_NONE) {
            arrivalScopeId = self->id;
        }
    }
    SaveFlagTableSnapshot(&g_flagTable, self->arrivalId, arrivalScopeId);
    for (s32 i = 0; i < self->animationCount; i++) {
        CreateAnimationPlayerForObject((Animation*)self->animations[i], NULL, 0.0f, 1.0f, 0, NULL);
    }
    if (self->walker) {
        SetStateWalkerTarget(self->walker, stateKey);
    }
}

void AddSignalRepeaterTriggerId(SignalRepeater* self, s32 id)
{
    self->triggerIds[self->triggerIdCount++] = id;
}

void AddSignalRepeaterAnimationId(SignalRepeater* self, s32 id)
{
    self->animationIds[self->animationIdCount++] = id;
}

void SetSignalRepeaterArrivalId(SignalRepeater* self, s32 id)
{
    self->arrivalId = id;
}
