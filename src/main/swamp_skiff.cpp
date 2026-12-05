// SPDX-License-Identifier: CC0-1.0
// From 0x1963D8 to 0x198980: the object group's methods, Piranha Lake's swamp skiff, its piranhas
// and the tiki torch's start. Its name is ours, after the swamp skiff and its piranhas, which hold
// most of its code.
#include "common.h"
#include "agent_state.h"
#include "clamp_helper.h"
#include "oscillator.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "object_event.h"
#include "minigame_stage.h"
#include "asm_functions.h"
#include "switched_collider.h"
#include "asm_func.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/flagged_object.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_gatherer.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/pair_controller.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pose_source.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "functions/script_machine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"

#include "list_iter.h"
#include "object_group.h"
#include "world.h"
#include "tiki_torch.h"
#include "point_object.h"
#include "effect_spawner.h"
#include "object_link.h"
#include "attachment.h"
#include "shapes.h"
#include "globals.h"
#include "game_progress.h"
#include "screen_element.h"
#include "sound_state_object.h"
#include "pad_record.h"
#include "mul_rotation.h"
#include "value_range.h"
#include "attached_set.h"
#include "functions/buffered_stream.h"
#include "functions/player.h"
#include "functions/pooled_object.h"
#include "functions/world.h"

// The id that names no object in the level stream.
#define OBJECT_ID_NONE -1

// Notifications 10 and 11 (SWAMP_SKIFF_NOTICE_CONTACT_*): a value and the agent they are for.
struct AgentValueNotice {
    s32 value;
    s32 target;              // the agent the notification is for
};

// The classes this file finds and tests (config/us/classes.tsv).
enum SwampSkiffObjectClass {
    SWAMP_CLASS_PIRANHA = 0xF,          // Piranha, an agent (0xC20 bytes)
    SWAMP_CLASS_SWAMP_SKIFF = 0x18,     // SwampSkiff (0x6C0 bytes)
    SWAMP_CLASS_ATTACHED_SET = 0x1F,    // AttachedSet: the water and the floating surfaces (attached_set.h)
    SWAMP_CLASS_SPAWN_NODE = 0x44,      // SoundStateObject: a piranha's spawn node
    SWAMP_CLASS_TIKI_TORCH = 0x48,      // TikiTorch
};

// The notification kinds the skiff and the piranhas act on (agent.cpp's AgentNoticeKind,
// state_walker.cpp's STATE_WALKER_MESSAGE_EDGE_STARTED).
#define SWAMP_SKIFF_NOTICE_CONTACT_BEGAN 0xA    // sets noticeValue
#define SWAMP_SKIFF_NOTICE_CONTACT_ENDED 0xB    // clears it [inference: the end of the contact 0xA began]
#define SWAMP_SKIFF_NOTICE_WALKER_EDGE 0x14     // a state walker started an edge

// The flamethrower's carry walker keys (SwampSkiff::carryWalker).
#define SWAMP_SKIFF_CARRY_AT_REST 0x3DB         // ready to fire
#define SWAMP_SKIFF_CARRY_FIRING 0x3DC

// The buttons that fire the flamethrower.
#define SWAMP_SKIFF_FIRE_BUTTONS (PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)

// The piranha's state while it waits at its spawn node for the water (agent state 16, which a
// piranha never takes as AGENT_STATE_HURT).
#define PIRANHA_STATE_AT_SPAWN_NODE AGENT_STATE_HURT

// The largest float: the spawn time that never comes, and the fade distance read for "none".
#define SWAMP_FLOAT_MAX 3.4028235e+38f

// BaseObjectDescriptor::flags: the class is a placed object (class 0x02 and its descendants,
// config/us/classes.tsv).
#define OBJECT_CLASS_FLAG_PLACED 0x1

// The link of a spawn node in the skiff's node lists: SoundStateObject::listNext.
#define SPAWN_NODE_LINK_OFFSET 0x568

extern u8 g_swampSkiffFuelCaptionTarget[];
extern u8 g_aimSwitchPoseSourceMethods[];

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void InitObjectGroup(ObjectGroup* self);
void LoadObjectGroup(ObjectGroup* self, LoadStream* rd);
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src);
void StartObjectGroup(ObjectGroup* self);
void InitSwampSkiff(SwampSkiff* self);
void LoadSwampSkiff(SwampSkiff* self, BufferedStream* stream);
void StartSwampSkiff(SwampSkiff* self);
s32 AcceptColliderOfOtherRoot(void* root, Collider* self);
void RaiseAssistForSwampSkiffResult(SwampSkiff* self);
void EndSwampSkiffOnTimeout(s32 timer, s32 reason);
void HandleSwampSkiffActivation(SwampSkiff* self, void* activator);
void ShowSwampSkiffDisplays(SwampSkiff* self);
void SpawnPiranhaAtRandomNode(SwampSkiff* self);
void ReleasePiranhaSpawnNode(SwampSkiff* self, Piranha* piranha);
void ComputeSwampSkiffContactValue(SwampSkiff* self, BodyContact* out);
void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, void* rec);
void StartPiranha(Piranha* self);
s32 ChoosePiranhaState(Piranha* self);
void LeavePiranhaState(Piranha* self, s32 mode);
void EnterPiranhaState(Piranha* self, s32 evt, Animation* arg);
void HandlePiranhaNotification(Piranha* self, s32 code, AgentValueNotice* req);
void UpdatePiranha(Piranha* self, f32 dt);
u32 CanPiranhaAttackTarget(void);
void StartTikiTorch(TikiTorch* self);

// The file's .data, in retail's order.
f32 g_swampSkiffNoticeTopSpeed = 2200.0f;
f32 g_swampSkiffNoticePushStrength = 4000.0f;
f32 g_swampSkiffFloorTopSpeed = 2000.0f;
f32 g_swampSkiffFloorPushStrength = 4000.0f;
s32 g_swampSkiffMaxFuelShots = 5;
ObjectLink g_swampSkiffLoadLinks[1] = { { 0, 0x3D9, 0x610 } };
ObjectLink g_swampSkiffStartLinks[13] = {
    { 0x24, 0x3DD, 0x640 },
    { 0x20, 0x3DE, 0x648 },
    { 0x0, 0x3E7, 0x64C },
    { 0x0, 0x3E8, 0x650 },
    { 0x0, 0x3E9, 0x654 },
    { 0x0, 0x3EA, 0x658 },
    { 0x0, 0x3EC, 0x670 },
    { 0x4, 0x3ED, 0x65C },
    { 0x0, 0x3EE, 0x668 },
    { 0x0, 0x3F0, 0x66C },
    { 0x4, 0x3EF, 0x660 },
    { 0x24, 0x3EB, 0x678 },
    { 0x1, 0x3F1, 0x6B4 },
};
f32 g_swampSkiffTurnGain[6] = { 7.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f };
Vec4 g_swampSkiffDriveTurnCurve = { 3.0f, -2.0f, -1.0f, 0.0f };
Vec4 g_swampSkiffAirborneTime = { 0.25f, 0.0f, 0.0f, 0.0f };
Vec4 g_swampSkiffAirborneDriveCurve = { 1.2f, -1.2f, 0.0f, 0.0f };
f32 g_swampSkiffProbeTop = 60.0f;
f32 g_swampSkiffProbeBottom = -30.0f;
f32 g_swampSkiffTorchLookaheadTime = 0.25f;
f32 g_swampSkiffTorchMaxAngle = 0.7f;
f32 g_swampSkiffTorchSearchRange = 250.0f;
f32 g_swampSkiffTorchLightDelay = 0.25f;
f32 g_piranhaSpawnInterval = 0.5f;
f32 g_swampSkiffContactBounce = 0.2f;
f32 g_swampSkiffContactFriction = 0.1f;
f32 g_swampSkiffContactNormalGainBias = 1.3f;
Vec4 g_swampSkiffContactVelocityGain = { 0.0f, 3.0f, 0.0f, 0.0f };
Vec4 g_swampSkiffContactSpinGain = { 0.0f, 0.75f, 0.0f, 0.0f };
Vec4 g_piranhaMaxAcceleration = { 5000.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_piranhaAccelTurnCurve = { 3.0f, -2.0f, -1.0f, 0.0f };
Vec4 g_piranhaWanderMinDistance = { 500.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_piranhaAnimSpeedCurve = { 1.8f, -0.00024999998f, 0.0f, 0.0f };
Vec4 g_piranhaAnimSpeedRange = { 1.1f, 1.6f, 0.0f, 0.0f };
Vec4 g_piranhaAssistAnimSpeedCurve = { 1.4f, -0.005f, 0.0f, 0.0f };
f32 g_piranhaAssistAnimSpeedRange[2] = { 0.9f, 1.2f };
f32 g_piranhaLoseSightDistance = 2000.0f;
f32 g_piranhaSightDistance = 1100.0f;
ObjectLink g_tikiTorchLinks[3] = { { 0x0, 0x3E4, 0x558 }, { 0x0, 0x3E5, 0x554 }, { 0x20, 0x3E6, 0x55C } };
// The object InitSwampSkiff registers itself as; filled at run time.
SwampSkiff* g_swampSkiff = 0;

// Initialises the placed object and appends it to the world's list of object groups.
void InitObjectGroup(ObjectGroup* self)
{
    InitPlacedObject(self);
    AppendToList(&self->world->objectGroups, self);
}

// Loads a group of placed objects: rotation, position, then entries, each a clone from the world's
// spawned list or a new typed record that reads itself, given a cell on the group's list. It then
// reads per-object overrides (script scope, visibility mask, fade distance, properties), attaches
// the objects to the group (and a one-entry group's children to it).
void LoadObjectGroup(ObjectGroup* self, LoadStream* rd)
{
    PlacedObject* members[64];
    ListFrame frame;
    PlacedObject* target;
    PlacedObject* member;
    s32 memberCount;
    s32 i;
    s32 j;
    s32 overrideCount;
    s32 id;
    PlacedObject* child;
    PlacedObject* first;

    // The group's frame
    SetListLinkOffset((ObjectList*)&self->cells, 8);
    ReadBufferedRotation3((BufferedStream*)rd, &self->rot);
    ReadBufferedVector3((BufferedStream*)rd, &self->pos);
    memberCount = ReadBufferedU8((BufferedStream*)rd);
    if (self->desc->recomputeFrame != 0)
    {
        self->desc->recomputeFrame(self);
    }
    // Its members: a clone of a spawned object, or a new record that loads itself
    for (i = 0; i < memberCount; i++)
    {
        GroupCell* cell;
        id = ReadBufferedS16((BufferedStream*)rd);
        if (id == OBJECT_ID_NONE)
        {
            member = PopSpawnedClone(self->world, ReadBufferedS16((BufferedStream*)rd));
        }
        else
        {
            s32 recordArg = ReadBufferedS16((BufferedStream*)rd);
            member = (PlacedObject*)CreateTypedRecord(id, self->world, 0, recordArg, ReadBufferedS16((BufferedStream*)rd));
            member->desc->load(member, rd);
            PushCloneBatch(self->world, member, ReadBufferedS16((BufferedStream*)rd));
        }
        cell = (GroupCell*)AllocateZeroedFrontMemory(sizeof(GroupCell));
        cell->node = member;
        cell->id = self->id;
        member->alias = (ObjectAlias*)cell;
        AppendToList((ObjectList*)&self->cells, cell);
        members[i] = member;
    }
    // Per-member overrides, each naming a member (or an object found under one) by id
    overrideCount = ReadBufferedU8((BufferedStream*)rd);
    for (j = 0; j < overrideCount; j++)
    {
        f32 noFadeLimit = 1.0e10f;
        target = 0;
        id = ReadBufferedS16((BufferedStream*)rd);
        for (i = 0; i < memberCount; i++)
        {
            member = members[i];
            if (member->id == id)
            {
                target = member;
            }
            else if (member->desc->flags & OBJECT_CLASS_FLAG_PLACED)
            {
                target = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP | OBJECT_SEARCH_UNATTACHED, id, member);
            }
            if (target != 0)
            {
                break;
            }
        }
        // Its script scope, chained in front of the one it had
        s32 scopeId = ReadBufferedS16((BufferedStream*)rd);
        if (scopeId != OBJECT_ID_NONE)
        {
            void* scope = GetScriptEntryScope(scopeId, self->world);
            if (target->scriptScope != 0)
            {
                AddScriptScopeParent((ScriptScope*)scope, (ScriptScope*)target->scriptScope);
            }
            target->scriptScope = scope;
        }
        s32 visibilityMask = ReadBufferedU32((BufferedStream*)rd);
        if (target->desc->flags & OBJECT_CLASS_FLAG_PLACED)
        {
            target->visibilityMask = visibilityMask;
        }
        // Fade mode 2 reads a far fade distance; the largest float stands for no limit
        s32 fadeMode = ReadBufferedS8((BufferedStream*)rd);
        if (fadeMode == 2)
        {
            target->fadeCullMode = fadeMode;
            target->fadeDistanceFar = ReadBufferedFloat((BufferedStream*)rd);
            if (target->fadeDistanceFar == SWAMP_FLOAT_MAX)
            {
                target->fadeDistanceFar = noFadeLimit;
            }
        }
        ReadPropertyRecords(target, rd);
    }
    // Attach every member to the group's parent
    for (i = 0; i < memberCount; i++)
    {
        member = members[i];
        if (member->desc->reframe != 0)
        {
            member->desc->reframe(member, self);
        }
        member->desc->reparent(member, self->parent);
    }
    // A group of one member takes the slot objects that follow as its children
    if (memberCount == 1)
    {
        ObjectList* list = &self->children;
        ReadSlotObjects(self->world, self, rd);
        if (IsListEmpty(list) == 0)
        {
            // Walk the children under a list frame (list_iter.h)
            frame.list = list;
            frame.prev = g_activeListFrames;
            frame.offset = list->offset;
            g_activeListFrames = &frame;
            member = members[0];
            first = *(PlacedObject**)list;
            frame.link = (u8*)first + frame.offset;
            child = first;
            while (child != 0)
            {
                child->desc->reparent(child, member);
                PlacedObject* nextChild = *(PlacedObject**)frame.link;
                frame.link = (u8*)nextChild + frame.offset;
                child = nextChild;
            }
            g_activeListFrames = frame.prev;
        }
    }
    self->desc->removeFromParent(self);
    self->desc->addToParent(self);
}

// Copies a group from src: the placed object copy, then the cell list is rebuilt, each cell
// pointing to the matching child of the parent (found by its alias) or, if there is none, to the
// old cell's node.
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src)
{
    ObjectGroupKeptWords saved = self->kept;
    CopyPlacedObject(self, src);
    self->kept = saved;
    GroupList oldCells = self->cells;
    ClearList((ObjectList*)&self->cells);
    ListFrame unusedFrame;  // retail's frame reserves its stack slot
    GroupCell* oldCell = (GroupCell*)oldCells.first;
    while (oldCell != 0) {
        // The parent's child whose alias is the old cell: the copy of its member
        PlacedObject* copy = (PlacedObject*)((PlacedObject*)self->parent)->children.head;
        for (; copy != 0; copy = (PlacedObject*)copy->next) {
            if (copy->alias == (ObjectAlias*)oldCell) break;
        }
        GroupCell* cell = (GroupCell*)AllocateZeroedFrontMemory(sizeof(GroupCell));
        cell->id = self->id;
        if (copy != 0) {
            cell->node = copy;
            copy->alias = (ObjectAlias*)cell;
        } else {
            cell->node = oldCell->node;
        }
        AppendToList((ObjectList*)&self->cells, cell);
        oldCell = oldCell->next;
    }
}

// Starts the placed object and then takes it out of its parent's list (removeFromParent).
void StartObjectGroup(ObjectGroup* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}

// Initialises the switched collider and sets its defaults (last ground time -10 s, the up
// vector as its ground normal, a 120 s time limit, push strength and top speed) and the links of
// its node lists; it also becomes the global swamp skiff.
void InitSwampSkiff(SwampSkiff* self)
{
    InitSwitchedCollider(self);
    self->lastGroundTime = -10.0f;
    (*(Quad16*)&self->groundNormal) = *(Quad16*)&g_unitZVector;
    self->timeLimit = 120.0f;
    self->pushStrength = g_swampSkiffFloorPushStrength;
    self->topSpeed = g_swampSkiffFloorTopSpeed;
    SetListLinkOffset(&self->usedSpawnNodes, SPAWN_NODE_LINK_OFFSET);
    SetListLinkOffset(&self->freeSpawnNodes, SPAWN_NODE_LINK_OFFSET);
    g_swampSkiff = self;
}

// Loads the collider from the stream and resolves its load links.
void LoadSwampSkiff(SwampSkiff* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_swampSkiffLoadLinks);
}

// Starts the swamp skiff: resolves its links, takes the heading from its rotation, creates the
// carry walker and a pose source for the pose object (with the rest target), gathers every
// piranha of the world (attached or not) and up to 32 spawn nodes onto its free list, and creates
// the stage walker with itself as its listener.
void StartSwampSkiff(SwampSkiff* self)
{
    s32 spawnNodes[32];
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0xD, g_swampSkiffStartLinks);
    self->heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->carryWalker = (StateWalker*)CreateStateWalker((StateGraph*)self->carryGraph, self, -1, 1);

    // The flamethrower's aim: a pose source on the pose object, aimed at the rest target
    self->poseSource = CreatePoseSource(self->world, (PlacedObject*)self->poseObject, (const AttachmentMethods*)g_aimSwitchPoseSourceMethods);
    ((Attachment*)self->poseSource)->rotationMode = 2;
    InsertAttachment((PlacedObject*)self->poseObject, (Attachment*)self->poseSource);
    ((AimAttachment*)self->poseSource)->hasTarget = 1;
    ((AimAttachment*)self->poseSource)->target = self->restTarget;
    *(Quad16*)&((AimAttachment*)self->poseSource)->point = *(Quad16*)&g_zeroVector;
    // Count the piranhas, then gather them into an array of that size
    s32 piranhaCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_TRUE_COUNT,
                                         SWAMP_CLASS_PIRANHA, 0, 0, 0);
    self->piranhaCount = piranhaCount;
    void* piranhas = AllocateFrontMemory(piranhaCount * sizeof(Piranha*));
    self->piranhas = piranhas;
    self->piranhaCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED, SWAMP_CLASS_PIRANHA, 0,
                                           self->piranhaCount, piranhas);
    // Every spawn node starts free
    s32 nodeCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, SWAMP_CLASS_SPAWN_NODE, 0, 32, spawnNodes);
    for (s32 i = 0; i < nodeCount; i++) {
        AppendToList(&self->freeSpawnNodes, (void*)spawnNodes[i]);
    }
    self->stageWalker = CreateStateWalker((StateGraph*)self->stageGraph, 0, -1, 0);
    AddStateWalkerListener((StateWalker*)self->stageWalker, (PlacedObject**)self);
}

// Physics step of the swamp skiff: turns it toward the heading rotation tilted to the ground
// normal, then adds a driving force along its forward axis (scaled by the push, by how far it has
// to turn, and by the time since it last touched the ground) and a drag force against its
// horizontal velocity that grows with speed.
void StepSwampSkiff(SwampSkiff* self, f32 dt)
{
    Mat3 goal;
    Mat3 tilt;

    StepCollider(self, dt);
    // Turn toward the heading, tilted onto the ground normal
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &goal);
    BuildShortestArcRotation(&g_unitZVector, &self->groundNormal, &tilt);
    {
        // goal = tilt * goal, row by row (the row copies only take retail's stack slots; every
        // MulRotation* helper of mul_rotation.h compiles differently)
        u128 tilt0 = Vu0::Q(tilt.r[0]);
        u128 tilt1 = Vu0::Q(tilt.r[1]);
        u128 tilt2 = Vu0::Q(tilt.r[2]);
        Vec4 row0;
        Vec4 row1;
        Vec4 row2;
        Mat3 tilted;
        u128 tilted0 = Vu0::RotateRows(tilt0, tilt1, tilt2, Vu0::Q(goal.r[0]));
        Vu0::Set(tilted.r[0], tilted0);
        Vu0::Set(row0, tilted0);
        u128 tilted1 = Vu0::RotateRows(tilt0, tilt1, tilt2, Vu0::Q(goal.r[1]));
        Vu0::Set(tilted.r[1], tilted1);
        Vu0::Set(row1, tilted1);
        u128 tilted2 = Vu0::RotateRows(tilt0, tilt1, tilt2, Vu0::Q(goal.r[2]));
        Vu0::Set(tilted.r[2], tilted2);
        Vu0::Set(row2, tilted2);
        goal = tilted;
    }
    TurnColliderTowardRotation(self, dt, &goal, g_swampSkiffTurnGain);
    // Drive along the heading, weaker while still turning and once airborne
    Mat3 upright;
    Mat3 uprightRot;
    Mat3 drive;
    RotateMatrixUpright(&self->rot, &upright, &uprightRot);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &drive);
    drive = MultiplyByTransposedMatrix3x3(upright, drive);
    Vec4 force;
    f32 turn = __builtin_fabsf(WrapAngle(ArctangentOfRatio(uprightRot.r[0].y, uprightRot.r[0].x) - self->heading));
    f32 turnScale = g_unitRange.Limit(g_swampSkiffDriveTurnCurve.x + turn * (g_swampSkiffDriveTurnCurve.y + turn * g_swampSkiffDriveTurnCurve.z));
    f32 airborne = (g_gameClock.time - self->lastGroundTime) / g_swampSkiffAirborneTime.x;
    f32 groundScale = g_unitRange.Limit(g_swampSkiffAirborneDriveCurve.x + airborne * (g_swampSkiffAirborneDriveCurve.y + airborne * g_swampSkiffAirborneDriveCurve.z));
    Vu0::Q(force) = Vu0::MulX(Vu0::Q(drive.r[0]), Vu0::Scalar(turnScale * groundScale * self->push));
    AddColliderForce(self, &force);
    // Drag against the horizontal velocity, growing with speed so the push tops out at the top
    // speed
    Vec4 drag;
    drag = self->velocity;
    drag.z = 0.0f;
    Vu0::Q(force) = Vu0::MulX(Vu0::Q(drag), Vu0::Scalar(-self->pushStrength / (self->topSpeed * self->topSpeed) * groundScale * Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(drag)))));
    AddColliderForce(self, &force);
}

// Whether a collider counts for the ground probes: a part queries leave out must be an attached
// set (the water), and it must not belong to the given root (the skiff itself).
s32 AcceptColliderOfOtherRoot(void* root, Collider* self)
{
    if (self->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        if (IsObjectOfKind(self, SWAMP_CLASS_ATTACHED_SET) == 0) return 0;
    }
    return self->root != root;
}

// Per-frame update of the swamp skiff: after the base update it sets top speed and push strength
// by whether it is on the floor (or a notice value is set), and averages the surface normals under
// its four probe points into groundNormal (the old one where a hit is steeper than 0.7 in z).
void UpdateSwampSkiff(SwampSkiff* self, f32 dt)
{
    Vec4 sum;
    Vec4 probePos;
    Vec4 boxBottom;
    Vec4 boxTop;
    ColliderSpan span;
    Vec4 normal;
    s32 colliderCount;
    Collider** colliders;
    u32 i;

    UpdateSwitchedCollider(self, dt);
    if (FindColliderFloorContact(self, 0, 0) != 0) {
        self->lastGroundTime = g_gameClock.time;
        self->topSpeed = g_swampSkiffFloorTopSpeed;
        self->pushStrength = g_swampSkiffFloorPushStrength;
    } else if (self->noticeValue != 0) {
        self->lastGroundTime = g_gameClock.time;
        self->topSpeed = g_swampSkiffNoticeTopSpeed;
        self->pushStrength = g_swampSkiffNoticePushStrength;
    }
    // The ground normal: the mean of the surface normals under the four probes (a moving
    // surface's moved by its oscillator); a hit steeper than 0.7 keeps the old normal
    sum = *(Vec4*)&g_zeroVector;
    for (i = 0; i < 4; i++) {
        // The colliders in a vertical box around the probe, and the nearest surface in it
        ConvertPositionToWorld((BaseObject*)self->groundProbes[i], &probePos);
        boxTop = probePos;
        boxBottom = probePos;
        boxTop.z = boxTop.z + g_swampSkiffProbeTop;
        boxBottom.z = boxBottom.z + g_swampSkiffProbeBottom;
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, 0, &boxTop, &boxBottom, AcceptColliderOfOtherRoot, self, &colliderCount, &colliders);
        Collider* hit = FindNearestSpanObject(1, &boxTop, &boxBottom, colliderCount, colliders, &span);
        if (hit != 0) {
            *(Quad16*)&normal = span.q[2];
            if (IsObjectOfKind(hit, SWAMP_CLASS_ATTACHED_SET) != 0 && ((PlacedObject*)hit)->oscillatorPart != 0) {
                Vec4 basis[3];  // the oscillator reads three offsets: the pair and the normal itself
                basis[2] = normal;
                BuildPerpendicularPair(&basis[2], basis, &g_unitXVector, &g_unitZVector);
                ComputeOscillatorDisplacement(((PlacedObject*)hit)->oscillatorPart->owner, 50.0f, (Vec4*)&span, basis, 0, basis, 0);
                Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(basis[0]), Vu0::Q(basis[1])), Vu0::Q(g_unitZVector)));
            }
            if (normal.z < 0.7f) {
                normal = self->groundNormal;
            }
        } else {
            normal = self->groundNormal;
        }
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(normal), Vu0::Scalar(0.25f));
        PopBackMemoryMark();
    }
    Vu0::Q(self->groundNormal) = Vu0::DivX(Vu0::Q(sum), Vu0::Length(Vu0::Q(sum)));
    ClearRootTries(self);
}

// Picks the unlit tiki torch for the flamethrower: a lookahead time ahead, the flame carrier's
// place is measured against the segment each torch's aim point sweeps over that time (seen from
// the carrier's offset), and the nearest under the search range whose direction is within the
// limit angle of the heading is taken; 0 if there is none.
TikiTorch* FindUnlitTorchAhead(SwampSkiff* self)
{
    TikiTorch* torches[64];
    Mat3 headingRot;
    Vec4 skiffAhead;
    Vec4 carrierNow;
    Vec4 carrierAhead;
    Vec4 carrierMove;
    TikiTorch* best = 0;
    // Where the flame carrier will be after the lookahead time, and how far it moves till then
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(skiffAhead) = Vu0::MulAddX(Vu0::Vec::Of(self->pos), Vu0::Vec::Of(self->velocity), Vu0::Vec::ScalarAt(g_swampSkiffTorchLookaheadTime)).q;
    ConvertPositionToWorld(self->carryNode, &carrierNow);
    Vu0::Q(carrierAhead) = Vu0::Add(Vu0::Rotate(headingRot, Vu0::Vec::Of(self->carryNode->pos)), Vu0::Vec::Of(skiffAhead)).q;
    Vu0::Q(carrierMove) = Vu0::Sub(Vu0::Vec::Of(carrierAhead), Vu0::Vec::Of(carrierNow)).q;
    f32 nearest = g_swampSkiffTorchSearchRange;
    // Each unlit torch: the segment from its aim point now (moved with the carrier) to where its
    // aim point will be
    s32 torchCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, SWAMP_CLASS_TIKI_TORCH, 0, 64, torches);
    for (s32 i = 0; i < torchCount; i++) {
        Vec4 framePos;
        Mat3 frameRot;
        Vec4 aimNow;
        Vec4 aimAhead;
        Vec4 toAim;
        f32 distance;
        f32 segmentT;
        TikiTorch* torch = torches[i];
        if (torch->lit != 0) {
            continue;
        }
        ComputeObjectFrameAtTime((PlacedObject*)torch->aimPoint->parent, 0, g_swampSkiffTorchLookaheadTime, &framePos, &frameRot, 0, 0);
        ConvertPositionToWorld(torch->aimPoint, &aimNow);
        Vu0::Q(aimNow) = Vu0::Add(Vu0::Vec::Of(aimNow), Vu0::Vec::Of(carrierMove)).q;
        Vu0::Q(aimAhead) = Vu0::Add(Vu0::Rotate(frameRot, Vu0::Vec::Of(torch->aimPoint->pos)), Vu0::Vec::Of(framePos)).q;
        MeasurePointToSegment(&carrierAhead, &aimNow, &aimAhead, &segmentT, &distance);
        if (distance < nearest) {
            Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimNow), Vu0::Q(self->worldPos));
            if (__builtin_fabsf(WrapAngle(ArctangentOfRatio(toAim.y, toAim.x) - self->heading)) > g_swampSkiffTorchMaxAngle) {
                continue;
            }
            nearest = distance;
            best = torch;
        }
    }
    return best;
}

// When the time runs out: raises the assist level and extra-life meter as a failure scaled by how
// much was missed, 1 - 0.8 * (torches lit / torches), the ratio clamped to 0..1.
void RaiseAssistForSwampSkiffResult(SwampSkiff* self)
{
    f32 litShare = ClampHelper::Of((f32)self->litTorchCount / (f32)self->torchCount, 0.0f, 1.0f);
    RaiseAssistForFailure(&g_assistController, 1.0f - litShare * 0.8f);
}

// Timer end callback: when the time is up (reason 1) and the stage walker is neither at nor
// heading to SWAMP_SKIFF_STAGE_WON, sets its target to SWAMP_SKIFF_STAGE_TIMED_OUT and raises the
// assist level by the share of torches left unlit.
void EndSwampSkiffOnTimeout(s32 timer, s32 reason)
{
    s32 keys[4];
    if (reason == 1) {
        if (g_swampSkiff->stageWalker != 0) {
            GetStateWalkerTargetKey((StateWalker*)g_swampSkiff->stageWalker, &keys[0]);
            GetStateWalkerCurrentKey((StateWalker*)g_swampSkiff->stageWalker, &keys[1]);
            if (keys[0] != SWAMP_SKIFF_STAGE_WON && keys[1] != SWAMP_SKIFF_STAGE_WON) {
                SetStateWalkerTarget((StateWalker*)g_swampSkiff->stageWalker, SWAMP_SKIFF_STAGE_TIMED_OUT);
                RaiseAssistForSwampSkiffResult(g_swampSkiff);
            }
        }
    }
}

// Activation of the swamp skiff: the switched collider's.
void HandleSwampSkiffActivation(SwampSkiff* self, void* activator)
{
    HandleSwitchedColliderActivation(self, activator);
}

// Pad control of the swamp skiff: the stick sets the heading (camera-relative) and the push. A fire
// press (Cross or Square) with the flamethrower at rest and a fuel shot left fires it; after the
// light delay the torch it aims at is lit and counted, and at the last torch the stage walker
// moves on to SWAMP_SKIFF_STAGE_WON and the timer stops. While the flame carrier is attached it
// aims at the unlit torch ahead. During play the piranhas keep spawning.
void ControlSwampSkiff(SwampSkiff* self, PadRecord* pad, f32 dt)
{
    s32 carryKey;
    s32 carryTarget;
    s32 stageKey;
    s32 stageTarget;
    s32 stageNow;
    Vec4 aimPos;
    Vec4 toAim;

    if (0.0f < pad->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->heading);
    }
    self->push = pad->stickMagnitude * self->pushStrength;
    // Fire: spend a fuel shot and send the flamethrower to its firing key
    if (pad->flags & SWAMP_SKIFF_FIRE_BUTTONS) {
        GetStateWalkerCurrentKey(self->carryWalker, &carryKey);
        GetStateWalkerTargetKey(self->carryWalker, &carryTarget);
        if (carryKey == SWAMP_SKIFF_CARRY_AT_REST && carryTarget == carryKey) {
            if (self->fuelShots > 0) {
                self->targetTorch = 0;
                self->carrier->rec->member = (RecordMember*)self->freeFlameMember;
                SetStateWalkerTarget(self->carryWalker, SWAMP_SKIFF_CARRY_FIRING);
                self->fuelShots--;
                self->fireTime = g_gameClock.time;
            }
        }
    }
    // After the light delay the target torch catches fire; the last one wins the game
    TikiTorch* lighting = self->targetTorch;
    if (lighting != 0 && self->fireTime + g_swampSkiffTorchLightDelay < g_gameClock.time) {
        lighting->lit = 1;
        BaseObject* flame = self->targetTorch->flame;
        flame->desc->addToParent(flame);
        BaseObject* carrier = self->carrier;
        carrier->desc->removeFromParent(carrier);
        self->litTorchCount++;
        if (self->litTorchCount >= self->torchCount && self->stageWalker != 0) {
            GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &stageKey);
            GetStateWalkerTargetKey((StateWalker*)self->stageWalker, &stageTarget);
            if (stageKey != SWAMP_SKIFF_STAGE_TIMED_OUT && stageTarget != SWAMP_SKIFF_STAGE_TIMED_OUT) {
                SetStateWalkerTarget((StateWalker*)self->stageWalker, SWAMP_SKIFF_STAGE_WON);
            }
            StopTimer(&g_timerElement);
        }
        self->targetTorch = 0;
    }
    // Aim the flamethrower at the next unlit torch ahead while the carrier is attached, else at
    // its rest target
    if (IsObjectAttached(self->carrier) != 0) {
        if (self->targetTorch == 0) {
            self->targetTorch = FindUnlitTorchAhead(self);
            if (self->targetTorch != 0) {
                TikiTorch* torch = self->targetTorch;
                ConvertPositionToWorld(torch->aimPoint, &aimPos);
                Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPos), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(toAim.y, toAim.x);
                ((AimAttachment*)self->poseSource)->target = self->targetTorch->aimPoint->parent;
                ((AimAttachment*)self->poseSource)->point = *(Vec4*)&self->targetTorch->aimPoint->pos;
                self->carrier->rec->member = (RecordMember*)self->targetTorch->flameMember;
            }
        }
    } else {
        ((AimAttachment*)self->poseSource)->target = self->restTarget;
        *(Quad16*)&((AimAttachment*)self->poseSource)->point = *(Quad16*)&g_zeroVector;
    }
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &stageNow);
    if (stageNow == SWAMP_SKIFF_STAGE_PLAYING) {
        SpawnPiranhaAtRandomNode(self);
    }
}

// Shows the torch count, the fuel caption and the timer while the stage walker is in
// SWAMP_SKIFF_STAGE_PLAYING and the menus and fade are clear; hides them otherwise.
void ShowSwampSkiffDisplays(SwampSkiff* self)
{
    s32 stageKey;
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &stageKey);
    s32 shown = 0;
    if (stageKey == SWAMP_SKIFF_STAGE_PLAYING) shown = AreMenusAndFadeClear();
    if (shown != 0) {
        g_minigameCountCaption.vt->show(&g_minigameCountCaption);
        g_swampSkiffFuelCaption.vt->show(&g_swampSkiffFuelCaption);
        g_timerElement.vt->show(&g_timerElement);
        return;
    }
    g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
    g_swampSkiffFuelCaption.vt->hide(&g_swampSkiffFuelCaption);
    g_timerElement.vt->hide(&g_timerElement);
}

// Once the next spawn time has come, puts the first piranha not in play at a random free spawn
// node (moved to the used list): position and orientation from the node, velocities cleared,
// PIRANHA_STATE_AT_SPAWN_NODE, node state 1, and schedules the next time. With every piranha in
// play the time becomes the largest float, so it stops trying.
void SpawnPiranhaAtRandomNode(SwampSkiff* self)
{
    ListFrame unusedFrame;  // retail's frame reserves its stack slot
    if (g_gameClock.time < self->nextPiranhaSpawnTime) return;
    // The first piranha not in play
    s32 i = 0;
    for (; i < self->piranhaCount; i++) {
        if (IsObjectAttached(((Piranha**)self->piranhas)[i]) == 0) break;
    }
    if (i >= self->piranhaCount) {
        self->nextPiranhaSpawnTime = SWAMP_FLOAT_MAX;
        return;
    }
    Piranha* piranha = ((Piranha**)self->piranhas)[i];
    // A random free node, moved to the used list
    s32 skip = RandomIntInRange(0, CountListItems(&self->freeSpawnNodes) - 1);
    SoundStateObject* node = (SoundStateObject*)self->freeSpawnNodes.head;
    if (skip > 0) {
        do {
            node = node->listNext;
        } while (--skip);
    }
    if (node == 0) return;
    RemoveFromList(&self->freeSpawnNodes, node);
    AppendToList(&self->usedSpawnNodes, node);
    // The piranha appears there, at rest
    piranha->desc->addToParent(piranha);
    piranha->desc02()->setPosition(piranha, &node->worldPos);
    piranha->desc02()->setRotation(piranha, &node->worldRot);
    piranha->desc02()->setVelocity(piranha, (Vec4*)&g_zeroVector);
    piranha->desc02()->setSpin(piranha, (Vec4*)&g_zeroVector);
    ChangeAgentState(piranha, PIRANHA_STATE_AT_SPAWN_NODE, 0);
    piranha->node = node;
    SetSoundStateObjectState(node, 1);
    self->nextPiranhaSpawnTime = g_gameClock.time + g_piranhaSpawnInterval;
}

// Gives the piranha's spawn node back: its sound state object to state 0, from the used list to
// the free list, and the piranha's node cleared.
void ReleasePiranhaSpawnNode(SwampSkiff* self, Piranha* piranha)
{
    void* node = piranha->node;
    SetSoundStateObjectState((SoundStateObject*)node, 0);
    RemoveFromList(&self->usedSpawnNodes, node);
    AppendToList(&self->freeSpawnNodes, node);
    piranha->node = 0;
}

// Fills the contact's bounce and friction with fixed values; the collider itself is not read.
void ComputeSwampSkiffContactValue(SwampSkiff* self, BodyContact* out)
{
    (void)self;
    out->bounce = g_swampSkiffContactBounce;
    out->friction = g_swampSkiffContactFriction;
}

// Applies the contact of the collider with the attached set it rests on, from the depth
// MeasureAttachedSetContactDepth gives (and a normal perturbed by the set's oscillator): pushes out
// against gravity by the depth and steers position and rotation toward the set's motion. A shallow
// flat contact spawns effects, otherwise the sound stops.
void ApplySwampSkiffAttachedSetContact(SwampSkiff* self, AttachedSet* set, f32 dt)
{
    Vec4 surfaceVel;
    Vec4 surfaceSpin;
    Vec4 force;
    Vec4 spinChange;
    Vec4 point;
    Vec4 normal;
    Vec4 gains;
    // The depth and normal of the contact, the normal moved with a moving surface
    f32 depth = MeasureAttachedSetContactDepth(set, (TurningCollider*)self, &point, &normal);
    if (set->oscillatorPart != 0) {
        Vec4 basis[3];  // the oscillator reads three offsets: the pair and the normal itself
        basis[2] = normal;
        BuildPerpendicularPair(&basis[2], basis, &g_unitXVector, &g_unitZVector);
        ComputeOscillatorDisplacement(set->oscillatorPart->owner, 50.0f, &point, basis, 0, basis, 0);
        Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(basis[0]), Vu0::Q(basis[1])), Vu0::Q(g_unitZVector)));
    }
    // Float: push up against gravity by the depth
    f32 push = self->pushFactor * set->pushFactor;
    f32 hold = self->dragFactor * set->dragFactor;
    if (push != 0.0f) {
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-push * depth));
        ConstrainColliderVector(self, &self->linearAnchor, &force, &force, 0);
        AddColliderForce(self, &force);
    }
    // Take on the surface's motion: velocity along and across the normal, then spin
    if (hold != 0.0f) {
        Vec4 velAlong;
        Vec4 velAcross;
        Vec4 targetVelAlong;
        Vec4 targetVelAcross;
        Vec4 spinAlong;
        Vec4 spinAcross;
        Vec4 targetSpinAlong;
        Vec4 targetSpinAcross;
        s32 i;
        GetAttachedSetPointMotion(set, &self->worldPos, (Quad16*)&surfaceVel, (Quad16*)&surfaceSpin);
        Vu0::Q(force) = Vu0::Sub(Vu0::Q(surfaceVel), Vu0::Q(self->velocity));
        SplitVectorAlongAxis(&force, &normal, &velAlong, &velAcross);
        // Along the normal the pull grows with the depth plus a bias
        f32 normalGain = g_swampSkiffContactNormalGainBias + depth;
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactVelocityGain.x)[i] * normalGain * hold;
        }
        Vu0::Q(targetVelAlong) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(velAlong));
        SteerColliderTowardPosition(self, 0, 0, &targetVelAlong, &gains.x, dt);
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactVelocityGain.x)[i] * depth * hold;
        }
        Vu0::Q(targetVelAcross) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(velAcross));
        SteerColliderTowardPosition(self, 0, 0, &targetVelAcross, &gains.x, dt);
        // The spin is damped toward none: about the normal by the depth, across it fully
        Vu0::Q(spinChange) = Vu0::Sub(Vu0::Q(g_zeroVector), Vu0::Q(self->angularVelocity));
        SplitVectorAlongAxis(&spinChange, &normal, &spinAlong, &spinAcross);
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactSpinGain.x)[i] * depth * hold;
        }
        Vu0::Q(targetSpinAlong) = Vu0::Add(Vu0::Q(self->angularVelocity), Vu0::Q(spinAlong));
        SteerColliderTowardRotation(self, 0, 0, &targetSpinAlong, &gains.x, dt);
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactSpinGain.x)[i] * hold;
        }
        Vu0::Q(targetSpinAcross) = Vu0::Add(Vu0::Q(self->angularVelocity), Vu0::Q(spinAcross));
        SteerColliderTowardRotation(self, 0, 0, &targetSpinAcross, &gains.x, dt);
    }
    // A shallow contact on a flat surface makes its effects [inference: the wake]
    if (0.0f < depth && depth < 1.0f && 0.9f < normal.z) {
        SpawnSurfaceContactEffects(self, (u8*)set, (Quad16*)&surfaceVel, dt, (Quad16*)&point, 0.1f,
                      ((self->boundsMax.x - self->boundsMin.x) + (self->boundsMax.y - self->boundsMin.y)) * 0.25f);
    } else {
        StopSoundRecord(self->playingSound, 0);
    }
}

// Handles notifications after the base handler: a contact's end clears the notice value, its
// beginning sets it, and an edge of the stage walker reacts to its key. At
// SWAMP_SKIFF_STAGE_PLAYING the game starts (caption targets, the world's active follower and the
// timer with its limit, calling EndSwampSkiffOnTimeout); its end (won or timed out) stops the
// timer, hides the captions and the timer and releases the active follower.
void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, void* rec)
{
    s32 stageKey;
    HandleSwitchedColliderNotification(self, kind, rec);
    switch (kind) {
    case SWAMP_SKIFF_NOTICE_CONTACT_ENDED:
        self->noticeValue = 0;
        return;
    case SWAMP_SKIFF_NOTICE_CONTACT_BEGAN:
        self->noticeValue = *(s32*)rec;
        return;
    case SWAMP_SKIFF_NOTICE_WALKER_EDGE:
        if (rec != self->stageWalker) {
            return;
        }
        GetStateWalkerCurrentKey((StateWalker*)rec, &stageKey);
        if (stageKey == SWAMP_SKIFF_STAGE_PLAYING) {
            // The game starts: the captions count the fuel and the torches, the timer runs
            *(void**)g_swampSkiffFuelCaptionTarget = &self->fuelShots;
            g_minigameCountCaption.target = &self->litTorchCount;
            g_minigameCountCaption.limit = &self->torchCount;
            SetWorldActiveFollower(self->world, self);
            StartTimer(&g_timerElement, self->timeLimit);
            SetTimerLimit(&g_timerElement, 0.0f, (TimerElementFn)EndSwampSkiffOnTimeout);
            StartTimerCounting(&g_timerElement);
        } else {
            // Won or timed out: the game ends (a single else-if on the range, or on the two
            // keys, compiles differently)
            if (stageKey < SWAMP_SKIFF_STAGE_PLAYING) {
                return;
            }
            if (stageKey <= SWAMP_SKIFF_STAGE_TIMED_OUT) {
                StopTimer(&g_timerElement);
                g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
                g_swampSkiffFuelCaption.vt->hide(&g_swampSkiffFuelCaption);
                g_timerElement.vt->hide(&g_timerElement);
                SetWorldActiveFollower(self->world, 0);
            }
        }
        return;
    }
}

// Start of a piranha: the common agent start.
void StartPiranha(Piranha* self)
{
    StartAgent(self);
}

// Physics step of a piranha: once it is in the water (a notice value) and its leap has landed, it
// applies the turning collider's drive, an acceleration toward the heading velocity (limited by a
// curve of the turn angle), gravity if it has no parent and gravity is on, and the force steps
// of the attached objects; otherwise it steps as a plain agent.
void StepPiranha(Piranha* self, f32 dt)
{
    if (self->noticeValue != 0 && self->arrivalTime <= g_gameClock.time) {
        Vec4 accel;
        Vec4 targetVel;
        ApplyTurningColliderDrive(self);
        // Swim: accelerate toward the heading velocity, harder the less it has to turn
        Vu0::Q(targetVel) = Vu0::RotateMembers(self->worldRot, Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::Scalar(-1.0f)));
        Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(targetVel), Vu0::Q(self->velocity)), Vu0::Scalar(dt));
        f32 turn = WrapAngle(self->heading - ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x));
        f32 turnSize = __builtin_fabsf(turn);
        f32 accelScale = g_unitRange.Limit(g_piranhaAccelTurnCurve.x + turnSize * (g_piranhaAccelTurnCurve.y + turnSize * g_piranhaAccelTurnCurve.z));
        ClampVectorLength(&accel, &accel, g_piranhaMaxAcceleration.x * accelScale);
        AddColliderForce(self, &accel);
        if (self->parent == 0 && (self->colliderFlags & COLLIDER_FLAG_GRAVITY_OFF) == 0) {
            Vec4 force;
            ConstrainColliderVector(self, &self->linearAnchor, &self->gravity, &force, 0);
            AddColliderForce(self, &force);
        }
        for (ColliderAttachment* link = self->attached; link != 0; link = link->next) {
            link->owner->desc03()->stepAttached(link->owner, link, dt);
        }
    } else {
        StepAgent(self, dt);
    }
}

// A piranha's next state: idle it returns once its squad is calm; at its spawn node it waits for
// the water (a notice value), then decides; other cases take the ordinary agent choice.
s32 ChoosePiranhaState(Piranha* self)
{
    s32 next;

    switch (self->state) {
    case AGENT_STATE_IDLE:
        if (GetGuardSquadState(self) == AGENT_SQUAD_STATE_CALM) {
            next = AGENT_STATE_RETURN;
            break;
        }
        next = ChooseAgentState(self);
        break;
    case PIRANHA_STATE_AT_SPAWN_NODE:
        next = PIRANHA_STATE_AT_SPAWN_NODE;
        if (self->noticeValue != 0) {
            next = AGENT_STATE_DECIDE;
        }
        break;
    default:
        next = ChooseAgentState(self);
        break;
    }
    return next;
}

// A piranha's next goal by state: chasing or facing the skiff it flees instead, 800 units on
// straight away from the active collider on the ground; returning, a random point of its graph at
// least g_piranhaWanderMinDistance away; at its spawn node, its own place on the graph; the
// agent's own choice otherwise. Returning and the spawn node only when asked (pick).
void UpdatePiranhaGoal(Piranha* self, s32 pick)
{
    Vec4 step;
    Vec4 goal;
    Vec4 fleeDistance;
    switch (self->state) {
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET: {
        SwitchedCollider* skiff = (SwitchedCollider*)GetActiveSwitchedCollider();
        Vu0::Q(step) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(skiff->worldPos));
        step.z = 0.0f;
        Vu0::Q(fleeDistance) = Vu0::FromFloat(800.0f);
        u128 away = Vu0::Q(step);
        Vu0::Q(step) = Vu0::MulX(Vu0::DivX(away, Vu0::Length(away)), Vu0::Q(fleeDistance));
        FitStepToPointGraph(self->pathGraph, 1.0f, &self->worldPos, &step);
        Vu0::Q(goal) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Q(step));
        SetAgentGoalPoint(self, &goal);
        break;
    }
    case AGENT_STATE_RETURN:
        if (pick == 0) {
            break;
        }
        s32 farEnough;
        do {
            PickRandomPointOnPointGraph(self->pathGraph, &step);
            u128 offset = Vu0::Sub(Vu0::Q(step), Vu0::Q(self->worldPos));
            farEnough = g_piranhaWanderMinDistance.x < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        } while (farEnough == 0);
        SetAgentGoalPoint(self, &step);
        break;
    case PIRANHA_STATE_AT_SPAWN_NODE:
        if (pick == 0) {
            break;
        }
        SnapPointToOwnerGraph(self->pathGraph, &self->worldPos, &step);
        SetAgentGoalPoint(self, &step);
        break;
    default:
        UpdateAgentGoal(self, pick);
        break;
    }
}

// Leaving its spawn node gives the node back to the skiff and keeps the piranha's own velocity
// with z cleared; then the ordinary agent leave.
void LeavePiranhaState(Piranha* self, s32 mode)
{
    if (self->state == PIRANHA_STATE_AT_SPAWN_NODE) {
        void* skiff = GetActiveSwitchedCollider();
        ReleasePiranhaSpawnNode((SwampSkiff*)skiff, self);
        Vec4 velocity = self->velocity;
        velocity.z = 0;
        self->desc02()->setVelocity(self, &velocity);
    }
    LeaveAgentState(self, mode);
}

// The ordinary agent enter, and then at its spawn node turns the piranha along its path.
void EnterPiranhaState(Piranha* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    if (self->state == PIRANHA_STATE_AT_SPAWN_NODE) {
        FaceAgentAlongPath(self);
    }
}

// State update of a piranha: while it flees (AGENT_STATE_CHASE) its animation runs at a speed
// that grows with its distance on the ground from the skiff (a quadratic, clamped), the curve and
// limits blended by the level's assist level.
void UpdatePiranhaState(Piranha* self)
{
    f32 curve[3];
    f32 range[2];
    UpdateAgentState(self);
    if (self->state != AGENT_STATE_CHASE) {
        return;
    }
    for (s32 i = 0; i < 3; i++) {
        curve[i] = g_currentLevel->assistLevel * ((f32*)&g_piranhaAssistAnimSpeedCurve)[i] + (1.0f - g_currentLevel->assistLevel) * ((f32*)&g_piranhaAnimSpeedCurve)[i];
    }
    for (s32 i = 0; i < 2; i++) {
        range[i] = g_currentLevel->assistLevel * g_piranhaAssistAnimSpeedRange[i] + (1.0f - g_currentLevel->assistLevel) * ((f32*)&g_piranhaAnimSpeedRange)[i];
    }
    u128 pos = Vu0::Q(self->worldPos);
    SwitchedCollider* skiff = (SwitchedCollider*)GetActiveSwitchedCollider();
    u128 offset = Vu0::Sub(pos, Vu0::Q(skiff->worldPos));
    f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
    f32 speed = ClampHelper::Of(curve[0] + dist * (curve[1] + dist * curve[2]), range[0], range[1]);
    SetAnimationPlayerSpeed(self->statePlayer, speed);
}

// Handles the agent notification and tracks a notice value: a contact beginning aimed at this
// piranha stores the message's value, its end aimed at it clears it.
void HandlePiranhaNotification(Piranha* self, s32 code, AgentValueNotice* req)
{
    HandleAgentNotification(self, code, (AgentNotification*)req);
    // (Retail tests "not a contact beginning" first: a switch and an if/else-if on the beginning
    // both compile differently.)
    if (code != SWAMP_SKIFF_NOTICE_CONTACT_BEGAN) {
        if (code == SWAMP_SKIFF_NOTICE_CONTACT_ENDED && req->target == (s32)self) {
            self->noticeValue = 0;
        }
    } else if (req->target == (s32)self) {
        self->noticeValue = req->value;
    }
}

// Per-frame update of a piranha: when the active collider is the swamp skiff with its run-over
// zone attached, and the piranha is inside that zone and takes the cane event of its own
// (DeliverObjectEvent), the skiff gains a fuel shot (up to the maximum) and, if no spawn is
// scheduled, schedules one. Then the base agent's update.
void UpdatePiranha(Piranha* self, f32 dt)
{
    SwampSkiff* skiff = (SwampSkiff*)GetActiveSwitchedCollider();

    if (IsObjectOfKind(skiff, SWAMP_CLASS_SWAMP_SKIFF) != 0 && skiff->dropZone != 0
        && IsObjectAttached((BaseObject*)skiff->dropZone) != 0
        && TestPointAgainstObjectShape((ObjectGatherer*)skiff->dropZone, &self->worldPos) != 0) {
        ObjectEvent ev;
        ev.source = self;
        ev.attackMask = ATTACK_KIND_CANE;
        ev.target = self;
        if (DeliverObjectEvent(&ev, 0, 0) != 0) {
            s32 shots = skiff->fuelShots + 1;
            if (!(shots < g_swampSkiffMaxFuelShots)) {
                shots = g_swampSkiffMaxFuelShots;
            }
            skiff->fuelShots = shots;
            if (skiff->nextPiranhaSpawnTime == SWAMP_FLOAT_MAX) {
                skiff->nextPiranhaSpawnTime = g_gameClock.time + g_piranhaSpawnInterval;
            }
        }
    }
    UpdateAgent(self, dt);
}

// Always 0: a piranha never attacks.
u32 CanPiranhaAttackTarget(void) { return 0; }

// Whether the active collider, if it is the swamp skiff, is near the piranha in the XY plane; the
// answer has hysteresis, switching to near under the sight distance and back only past the larger
// lose-sight distance.
s32 CanPiranhaSeeTarget(Piranha* self)
{
    SwitchedCollider* skiff = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (skiff == 0 || IsObjectOfKind(skiff, SWAMP_CLASS_SWAMP_SKIFF) == 0) {
        return 0;
    }
    u128 offset = Vu0::Sub(Vu0::Q(skiff->worldPos), Vu0::Q(self->worldPos));
    f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
    if (self->nearCollider != 0) {
        if (g_piranhaLoseSightDistance < dist) {
            self->nearCollider = 0;
        }
    } else if (dist < g_piranhaSightDistance) {
        self->nearCollider = 1;
    }
    return self->nearCollider;
}

// Resolves its links and starts the placed object, then adds one to the torch count of the swamp
// skiff found in the world (so the count to light is the number of torches).
void StartTikiTorch(TikiTorch* self)
{
    ResolveObjectLinks(self, 3, g_tikiTorchLinks);
    StartPlacedObject(self);
    SwampSkiff* skiff = (SwampSkiff*)FindFirstObjectByIdGathered(self->world, OBJECT_SEARCH_WORLD, SWAMP_CLASS_SWAMP_SKIFF, 0);
    if (skiff != 0) {
        skiff->torchCount = skiff->torchCount + 1;
    }
}
