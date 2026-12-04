// SPDX-License-Identifier: CC0-1.0
// From 0x1963D8 to 0x198980: the object group's methods, Piranha Lake's swamp skiff, its piranhas
// and the tiki torch's start. Its name is ours, after the swamp skiff and its piranhas, which hold
// most of its code.
#include "common.h"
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
#include "functions/matrix.h"
#include "functions/object_gatherer.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/pair_controller.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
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
struct BufferedStream;
struct BaseObject;
struct Vec4;

struct BaseObject;
struct GraphQueryOwner;
struct PointGraphObject;
struct Vec4;

struct Effect;
struct PlacedObject;

struct Collider;

struct Mat3;
struct Vec4;




void AppendToList(ObjectList* self, void* item);
















void RemoveFromList(ObjectList* list, void* item);
void AppendToList(ObjectList* self, void* item);











struct AssistController;
void RaiseAssistForFailure(AssistController* self, f32 amount);



void RaiseAssistForSwampSkiffResult(SwampSkiff* self);



extern u8 g_swampSkiffFuelCaptionTarget[];


void SetWorldActiveFollower(World* self, void* v);
void EndSwampSkiffOnTimeout(s32 unused, s32 flag);

extern s32 CountListItems(ObjectList* list);
extern void RemoveFromList(ObjectList* list, void* item);
extern void AppendToList(ObjectList* self, void* item);







void SetListLinkOffset(ObjectList* p, s32 value);




extern u8 g_aimSwitchPoseSourceMethods[];

struct StateGraph;
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void* CreatePoseSource(World* root, PlacedObject* value, const AttachmentMethods* table);
void* AllocateFrontMemory(s32 size);
void AppendToList(ObjectList* self, void* item);




struct BufferedStream;
void SetListLinkOffset(ObjectList* self, s32 offset);
void ReadBufferedRotation3(BufferedStream* self, void* out);
void ReadBufferedVector3(BufferedStream* src, void* dst);
s32 ReadBufferedU8(BufferedStream* self);
s32 ReadBufferedS16(BufferedStream* self);
PlacedObject* PopSpawnedClone(World* self, s32 index);
PlacedObject* CreateTypedRecord(s32 index, void* a1, BaseObject* a2, s32 a3, s32 a4);
void PushCloneBatch(World* self, void* src, s32 n);
GroupCell* AllocateZeroedFrontMemory(s32 n);
void AppendToList(ObjectList* self, void* item);
struct ScriptScope;
s32 ReadBufferedU32(BufferedStream* self);
s32 ReadBufferedS8(BufferedStream* self);
f32 ReadBufferedFloat(BufferedStream* r);
void ReadPropertyRecords(void* self, void* obj);
void ReadSlotObjects(World* self, void* a1, void* a2);
s32 IsListEmpty(ObjectList* list);

// The id that names no object.
struct NoId {
    static s32 None() { return -1; }
};




void ClearList(ObjectList* p);
void AppendToList(ObjectList* self, void* item);



void AppendToList(ObjectList* self, void* item);
void RemoveFromList(ObjectList* list, void* item);












void ReleasePiranhaSpawnNode(SwampSkiff* self, PiranhaAgent* ctx);







// Notifications 10 and 11: a value and the agent they are for.
struct AgentValueNotice {
    s32 a;
    s32 b;
};

struct AgentNotification;
struct Agent;










struct ObjectGatherer;
PlacedObject* DeliverObjectEvent(ObjectEvent* ev, s32 n, PlacedObject** list);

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
// The object func_00196938 registers itself as; filled at run time.
SwampSkiff* g_swampSkiff = 0;

void InitObjectGroup(ObjectGroup* self);
void LoadObjectGroup(ObjectGroup* self, LoadStream* rd);
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src);
void StartObjectGroup(ObjectGroup* self);
void InitSwampSkiff(SwampSkiff* self);
void LoadSwampSkiff(SwampSkiff* self, BufferedStream* stream);
void StartSwampSkiff(SwampSkiff* self);
s32 AcceptColliderOfOtherRoot(void* root, Collider* self);
void RaiseAssistForSwampSkiffResult(SwampSkiff* self);
void EndSwampSkiffOnTimeout(s32 unused, s32 flag);
void HandleSwampSkiffActivation(SwampSkiff* a, void* b);
void ShowSwampSkiffDisplays(SwampSkiff* self);
void SpawnPiranhaAtRandomNode(SwampSkiff* self);
void ReleasePiranhaSpawnNode(SwampSkiff* self, PiranhaAgent* ctx);
void ComputeSwampSkiffContactValue(SwampSkiff* ctx, BodyContact* out);
void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, void* rec);
void StartPiranhaAgent(PiranhaAgent* self);
s32 ChoosePiranhaAgentState(PiranhaAgent* self);
void LeavePiranhaAgentState(PiranhaAgent* self, s32 arg);
void EnterPiranhaAgentState(PiranhaAgent* self, s32 evt, Animation* arg);
void HandlePiranhaAgentNotification(PiranhaAgent* self, s32 code, AgentValueNotice* req);
void UpdatePiranhaAgent(PiranhaAgent* s1, f32 f);
u32 CanPiranhaAgentAttackTarget(void);
void StartTikiTorch(TikiTorch* self);

// Initialises the placed object and appends it to the world's list at 0x1C3C.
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
    PlacedObject* arr[64];
    ListFrame fr;
    PlacedObject* t;
    PlacedObject* c;
    s32 n;
    s32 i;
    s32 j;
    s32 cnt;
    s32 id;
    PlacedObject* x;
    PlacedObject* h;

    SetListLinkOffset((ObjectList*)&self->cells, 8);
    ReadBufferedRotation3((BufferedStream*)rd, &self->rot);
    ReadBufferedVector3((BufferedStream*)rd, &self->pos);
    n = ReadBufferedU8((BufferedStream*)rd);
    if (self->desc->m12 != 0)
    {
        self->desc->m12(self);
    }
    for (i = 0; i < n; i++)
    {
        GroupCell* cell;
        id = ReadBufferedS16((BufferedStream*)rd);
        if (id == NoId::None())
        {
            c = PopSpawnedClone(self->world, ReadBufferedS16((BufferedStream*)rd));
        }
        else
        {
            s32 a = ReadBufferedS16((BufferedStream*)rd);
            c = CreateTypedRecord(id, self->world, 0, a, ReadBufferedS16((BufferedStream*)rd));
            c->desc->m0A(c, rd);
            PushCloneBatch(self->world, c, ReadBufferedS16((BufferedStream*)rd));
        }
        cell = AllocateZeroedFrontMemory(16);
        cell->node = c;
        cell->id = self->id;
        c->alias = (ObjectAlias*)cell;
        AppendToList((ObjectList*)&self->cells, cell);
        arr[i] = c;
    }
    cnt = ReadBufferedU8((BufferedStream*)rd);
    for (j = 0; j < cnt; j++)
    {
        f32 big = 1.0e10f;
        t = 0;
        id = ReadBufferedS16((BufferedStream*)rd);
        for (i = 0; i < n; i++)
        {
            c = arr[i];
            if (c->id == id)
            {
                t = c;
            }
            else if (c->desc->flags & 1)
            {
                t = (PlacedObject*)FindFirstObjectById(self->world, 0x101, id, c);
            }
            if (t != 0)
            {
                break;
            }
        }
        s32 res = ReadBufferedS16((BufferedStream*)rd);
        if (res != NoId::None())
        {
            void* r = GetScriptEntryScope(res, self->world);
            if (t->scriptScope != 0)
            {
                AddScriptScopeParent((ScriptScope*)r, (ScriptScope*)t->scriptScope);
            }
            t->scriptScope = r;
        }
        s32 w = ReadBufferedU32((BufferedStream*)rd);
        if (t->desc->flags & 1)
        {
            t->visibilityMask = w;
        }
        s32 m = ReadBufferedS8((BufferedStream*)rd);
        if (m == 2)
        {
            t->bits28 = m;
            t->fadeDistanceFar = ReadBufferedFloat((BufferedStream*)rd);
            if (t->fadeDistanceFar == 3.4028235e+38f)
            {
                t->fadeDistanceFar = big;
            }
        }
        ReadPropertyRecords(t, rd);
    }
    for (i = 0; i < n; i++)
    {
        c = arr[i];
        if (c->desc->m16 != 0)
        {
            c->desc->m16(c, self);
        }
        c->desc->m15(c, self->parent);
    }
    if (n == 1)
    {
        ObjectList* list = &self->children;
        ReadSlotObjects(self->world, self, rd);
        if (IsListEmpty(list) == 0)
        {
            fr.list = list;
            fr.prev = g_activeListFrames;
            fr.offset = list->offset;
            g_activeListFrames = &fr;
            c = arr[0];
            h = *(PlacedObject**)list;
            fr.link = (u8*)h + fr.offset;
            x = h;
            while (x != 0)
            {
                x->desc->m15(x, c);
                PlacedObject* nx = *(PlacedObject**)fr.link;
                fr.link = (u8*)nx + fr.offset;
                x = nx;
            }
            g_activeListFrames = fr.prev;
        }
    }
    self->desc->m03(self);
    self->desc->m02(self);
}

// Copies a group from src: the placed object copy, then the cell list is rebuilt, each cell
// pointing to the matching child of the parent (found by its alias) or, if there is none, to the
// old cell's node.
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src)
{
    ObjectGroupKeptWords saved = self->kept;
    CopyPlacedObject(self, src);
    self->kept = saved;
    GroupList list = self->cells;
    ClearList((ObjectList*)&self->cells);
    ListFrame frame;
    GroupCell* e = (GroupCell*)list.first;
    while (e != 0) {
        PlacedObject* it = (PlacedObject*)((PlacedObject*)self->parent)->children.head;
        for (; it != 0; it = (PlacedObject*)it->next) {
            if (it->alias == (ObjectAlias*)e) break;
        }
        GroupCell* cell = (GroupCell*)AllocateZeroedFrontMemory(16);
        cell->id = self->id;
        if (it != 0) {
            cell->node = it;
            it->alias = (ObjectAlias*)cell;
        } else {
            cell->node = e->node;
        }
        AppendToList((ObjectList*)&self->cells, cell);
        e = e->next;
    }
}

// Starts the placed object and then calls the class's method 3 on it.
void StartObjectGroup(ObjectGroup* self)
{
    StartPlacedObject(self);
    self->desc->m03(self);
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
    SetListLinkOffset(&self->usedSpawnNodes, 0x568);
    SetListLinkOffset(&self->freeSpawnNodes, 0x568);
    g_swampSkiff = self;
}

// Loads the collider from the stream and resolves its load links.
void LoadSwampSkiff(SwampSkiff* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_swampSkiffLoadLinks);
}

// Starts the swamp skiff: resolves its links, takes the heading from its rotation, creates the
// carry walker and a pose source for the pose object (with the rest target), gathers its agents
// (ids 0x305 and 0x105 of kind 0xF) and up to 32 nodes (id 5 of kind 0x44) onto its free list, and
// creates the stage walker with itself as its listener.
void StartSwampSkiff(SwampSkiff* self)
{
    s32 arr[32];
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0xD, g_swampSkiffStartLinks);
    self->heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->carryWalker = (StateWalker*)CreateStateWalker((StateGraph*)self->carryGraph, self, -1, 1);

    self->poseSource = CreatePoseSource(self->world, (PlacedObject*)self->poseObject, (const AttachmentMethods*)g_aimSwitchPoseSourceMethods);
    ((Attachment*)self->poseSource)->mode1 = 2;
    InsertAttachment((PlacedObject*)self->poseObject, (Attachment*)self->poseSource);
    ((AimAttachment*)self->poseSource)->hasTarget = 1;
    ((AimAttachment*)self->poseSource)->target = self->restTarget;
    *(Quad16*)&((AimAttachment*)self->poseSource)->point = *(Quad16*)&g_zeroVector;
    s32 n1 = GatherObjectsById(self->world, 0x305, 0xF, 0, 0, 0);
    self->piranhaCount = n1;
    void* buf = AllocateFrontMemory(n1 * 4);
    self->piranhas = buf;
    self->piranhaCount = GatherObjectsById(self->world, 0x105, 0xF, 0, self->piranhaCount, buf);
    s32 cnt = GatherObjectsById(self->world, 5, 0x44, 0, 0x20, arr);
    for (s32 i = 0; i < cnt; i++) {
        AppendToList(&self->freeSpawnNodes, (void*)arr[i]);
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
    Mat3 b;
    Mat3 a;

    StepCollider(self, dt);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &b);
    BuildShortestArcRotation(&g_unitZVector, &self->groundNormal, &a);
    {
        u128 a0 = Vu0::Q(a.r[0]);
        u128 a1 = Vu0::Q(a.r[1]);
        u128 a2 = Vu0::Q(a.r[2]);
        Vec4 x;
        Vec4 y;
        Vec4 z;
        Mat3 r;
        u128 p0 = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
        Vu0::Set(r.r[0], p0);
        Vu0::Set(x, p0);
        u128 p1 = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
        Vu0::Set(r.r[1], p1);
        Vu0::Set(y, p1);
        u128 p2 = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
        Vu0::Set(r.r[2], p2);
        Vu0::Set(z, p2);
        b = r;
    }
    TurnColliderTowardRotation(self, dt, &b, g_swampSkiffTurnGain);
    Mat3 u;
    Mat3 v;
    Mat3 c;
    RotateMatrixUpright(&self->rot, &u, &v);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &c);
    c = MultiplyByTransposedMatrix3x3(u, c);
    Vec4 force;
    f32 turn = __builtin_fabsf(WrapAngle(ArctangentOfRatio(v.r[0].y, v.r[0].x) - self->heading));
    f32 k1 = g_unitRange.Limit(g_swampSkiffDriveTurnCurve.x + turn * (g_swampSkiffDriveTurnCurve.y + turn * g_swampSkiffDriveTurnCurve.z));
    f32 phase = (g_gameClock.time - self->lastGroundTime) / g_swampSkiffAirborneTime.x;
    f32 k2 = g_unitRange.Limit(g_swampSkiffAirborneDriveCurve.x + phase * (g_swampSkiffAirborneDriveCurve.y + phase * g_swampSkiffAirborneDriveCurve.z));
    Vu0::Q(force) = Vu0::MulX(Vu0::Q(c.r[0]), Vu0::Scalar(k1 * k2 * self->push));
    AddColliderForce(self, &force);
    Vec4 drag;
    drag = self->v150;
    drag.z = 0.0f;
    Vu0::Q(force) = Vu0::MulX(Vu0::Q(drag), Vu0::Scalar(-self->pushStrength / (self->topSpeed * self->topSpeed) * k2 * Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(drag)))));
    AddColliderForce(self, &force);
}

// Whether the collider counts: with flag 0x80000000000 set it must be of kind 0x1F, and in any
// case it must not share the given root.
s32 AcceptColliderOfOtherRoot(void* root, Collider* self)
{
    if (self->flags538 & 0x80000000000ULL) {
        if (IsObjectOfKind(self, 0x1F) == 0) return 0;
    }
    return self->root != root;
}

extern f32 g_swampSkiffNoticeTopSpeed;
extern f32 g_swampSkiffNoticePushStrength;
extern f32 g_swampSkiffFloorTopSpeed;
extern f32 g_swampSkiffFloorPushStrength;
extern f32 g_swampSkiffProbeTop;
extern f32 g_swampSkiffProbeBottom;
void PushBackMemoryMark(void);
void PopBackMemoryMark(void);

struct Oscillator;
void PushBackMemoryMark(void);
void PopBackMemoryMark(void);
void GatherCollidersInBox(World* world, Collider* skip, Vec4* a, Vec4* b, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out);
s32 AcceptColliderOfOtherRoot(void* root, Collider* self);

// The record PlacedObject::oscillatorBlock points at (a swinging part's oscillator): its oscillator at 0xC.
struct OscillatorBlock { u8 pad00[0x0C]; Oscillator* oscillator; };

// Per-frame update of the swamp skiff: after the base update it sets top speed and push strength
// by whether it is on the floor (or a notice value is set), and averages the surface normals under
// its four probe points into groundNormal (the old one where a hit is steeper than 0.7 in z).
void UpdateSwampSkiff(SwampSkiff* self, f32 dt)
{
    Vec4 sum;
    Vec4 pos;
    Vec4 lo;
    Vec4 hi;
    ColliderSpan span;
    Vec4 dir;
    s32 n;
    Collider** list;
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
    sum = *(Vec4*)&g_zeroVector;
    s32* np;
    Collider*** lp;
    Vec4* pp;
    pp = &pos;
    np = &n;
    lp = &list;
    for (i = 0; i < 4; i++) {
        ConvertPositionToWorld((BaseObject*)self->groundProbes[i], pp);
        hi = pos;
        lo = pos;
        hi.z = hi.z + g_swampSkiffProbeTop;
        lo.z = lo.z + g_swampSkiffProbeBottom;
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, 0, &hi, &lo, AcceptColliderOfOtherRoot, self, np, lp);
        Collider* hit = FindNearestSpanObject(1, &hi, &lo, n, list, &span);
        if (hit != 0) {
            *(Quad16*)&dir = span.q[2];
            if (IsObjectOfKind(hit, 0x1F) != 0 && ((PlacedObject*)hit)->oscillatorBlock != 0) {
                Vec4 basis[3];  // the oscillator reads three offsets: the pair and the direction itself
                basis[2] = dir;
                BuildPerpendicularPair(&basis[2], basis, &g_unitXVector, &g_unitZVector);
                ComputeOscillatorDisplacement(((OscillatorBlock*)((PlacedObject*)hit)->oscillatorBlock)->oscillator, 50.0f, (Vec4*)&span, basis, 0, basis, 0);
                Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(basis[0]), Vu0::Q(basis[1])), Vu0::Q(g_unitZVector)));
            }
            if (!(dir.z < 0.7f)) {
                goto keep;
            }
        }
        dir = self->groundNormal;
    keep:
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(dir), Vu0::Scalar(0.25f));
        PopBackMemoryMark();
    }
    Vu0::Q(self->groundNormal) = Vu0::DivX(Vu0::Q(sum), Vu0::Length(Vu0::Q(sum)));
    ClearRootTries(self);
}

struct TikiTorchAimNode {
    u8 pad00[0x18];
    s32 target;             // 0x18
    u8 pad1C[0x40 - 0x1C];
    Quad16 q40;             // 0x40
};

struct TikiTorchView {
    u8 pad00[0x550];
    s32 taken;              // 0x550
    TikiTorchAimNode* anchor;   // 0x554
    BaseObject* object;     // 0x558
    s32 f55C;               // 0x55C
};


// Gives the not yet taken object (of the ones found by id 0x48) that the collider is moving toward:
// it tests each object's anchor segment against a point ahead of the collider, takes the one with
// the smallest parameter below a limit whose direction is within a limit angle of the heading, or 0
// if there is none.
TikiTorchView* FindUnlitTorchAhead(SwampSkiff* self)
{
    TikiTorchView* list[0x40];
    Mat3 rot;
    Vec4 ahead;
    Vec4 here;
    Vec4 start;
    Vec4 diff;
    TikiTorchView* best = 0;
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &rot);
    Vu0::Q(ahead) = Vu0::MulAddX(Vu0::Vec::Of(self->pos), Vu0::Vec::Of(self->v150), Vu0::Vec::ScalarAt(g_swampSkiffTorchLookaheadTime)).q;
    ConvertPositionToWorld((BaseObject*)self->carryNode, &here);
    Vu0::Q(start) = Vu0::Add(Vu0::Rotate(rot, Vu0::Vec::Of(((TikiTorchAimNode*)self->carryNode)->q40)), Vu0::Vec::Of(ahead)).q;
    Vu0::Q(diff) = Vu0::Sub(Vu0::Vec::Of(start), Vu0::Vec::Of(here)).q;
    f32 nearest = g_swampSkiffTorchSearchRange;
    s32 n = GatherObjectsById(self->world, 5, 0x48, 0, 0x40, list);
    for (s32 i = 0; i < n; i++) {
        Vec4 framePos;
        Mat3 frameRot;
        Vec4 world;
        Vec4 end;
        Vec4 d;
        f32 t;
        f32 dist;
        TikiTorchView* o = list[i];
        if (o->taken != 0) {
            continue;
        }
        ComputeObjectFrameAtTime((PlacedObject*)o->anchor->target, 0, g_swampSkiffTorchLookaheadTime, &framePos, &frameRot, 0, 0);
        ConvertPositionToWorld((BaseObject*)o->anchor, &world);
        Vu0::Q(world) = Vu0::Add(Vu0::Vec::Of(world), Vu0::Vec::Of(diff)).q;
        Vu0::Q(end) = Vu0::Add(Vu0::Rotate(frameRot, Vu0::Vec::Of(o->anchor->q40)), Vu0::Vec::Of(framePos)).q;
        MeasurePointToSegment(&start, &world, &end, &dist, &t);
        if (t < nearest) {
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(world), Vu0::Q(self->v140));
            if (__builtin_fabsf(WrapAngle(ArctangentOfRatio(d.y, d.x) - self->heading)) > g_swampSkiffTorchMaxAngle) {
                continue;
            }
            nearest = t;
            best = o;
        }
    }
    return best;
}

// When the time runs out: raises the assist level and extra-life meter as a failure scaled by how
// much was missed, 1 - 0.8 * (torches lit / torches), the ratio clamped to 0..1.
void RaiseAssistForSwampSkiffResult(SwampSkiff* self)
{
    f32 one = 1.0f;
    f32 t = (f32)self->litTorchCount / (f32)self->torchCount;
    f32 c;
    if (t < 0.0f) {
        c = 0.0f;
    } else if (one < t) {
        c = one;
    } else {
        c = t;
    }
    RaiseAssistForFailure(&g_assistController, 1.0f - c * 0.8f);
}

// Timer end callback: when flag is 1 and the stage walker is neither at nor heading to SWAMP_SKIFF_STAGE_WON,
// sets its target to SWAMP_SKIFF_STAGE_TIMED_OUT and applies the delivered ratio to the effect.
void EndSwampSkiffOnTimeout(s32 unused, s32 flag)
{
    s32 out[4];
    if (flag == 1) {
        if (g_swampSkiff->stageWalker != 0) {
            GetStateWalkerTargetKey((StateWalker*)g_swampSkiff->stageWalker, &out[0]);
            GetStateWalkerCurrentKey((StateWalker*)g_swampSkiff->stageWalker, &out[1]);
            if (out[0] != SWAMP_SKIFF_STAGE_WON && out[1] != SWAMP_SKIFF_STAGE_WON) {
                SetStateWalkerTarget((StateWalker*)g_swampSkiff->stageWalker, SWAMP_SKIFF_STAGE_TIMED_OUT);
                RaiseAssistForSwampSkiffResult(g_swampSkiff);
            }
        }
    }
}

void HandleSwampSkiffActivation(SwampSkiff* a, void* b)
{
    HandleSwitchedColliderActivation(a, b);
}

struct SkiffFlameRec {
    u8 pad00[0x18C];
    void* f18C;             // 0x18C
};

struct SkiffFlame : BaseObject {
    u8 pad34[0x2D0 - 0x34];
    SkiffFlameRec* rec;   // 0x2D0
};

TikiTorchView* FindUnlitTorchAhead(SwampSkiff* self);
extern f32 g_swampSkiffTorchLightDelay;

// Pad control: the stick sets the heading (camera-relative) and the push. A button press (0xC0) at
// the carry walker's rest key with agents waiting drops the held object and starts a delivery;
// after its delay the object is taken, counted, and at the delivery limit the stage walker moves on
// and the timer stops. While the carrier is attached it picks up a held object ahead.
void ControlSwampSkiff(SwampSkiff* self, PadRecord* pad, f32 dt)
{
    s32 cur;
    s32 tgt;
    s32 cur2;
    s32 tgt2;
    s32 cur3;
    Vec4 pos;
    Vec4 delta;

    if (0.0f < pad->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->heading);
    }
    self->push = pad->stickMagnitude * self->pushStrength;
    if (pad->flags & 0xC0) {
        GetStateWalkerCurrentKey(self->carryWalker, &cur);
        GetStateWalkerTargetKey(self->carryWalker, &tgt);
        if (cur == 0x3DB && tgt == cur) {
            if (self->fuelShots > 0) {
                self->targetTorch = 0;
                ((SkiffFlame*)self->carrier)->rec->f18C = self->f678;
                SetStateWalkerTarget(self->carryWalker, 0x3DC);
                self->fuelShots--;
                self->fireTime = g_gameClock.time;
            }
        }
    }
    TikiTorchView* held = (TikiTorchView*)self->targetTorch;
    if (held != 0 && self->fireTime + g_swampSkiffTorchLightDelay < g_gameClock.time) {
        held->taken = 1;
        BaseObject* o = ((TikiTorchView*)self->targetTorch)->object;
        o->desc->m02(o);
        BaseObject* c = (BaseObject*)self->carrier;
        c->desc->m03(c);
        self->litTorchCount++;
        if (self->litTorchCount >= self->torchCount) {
            if (self->stageWalker == 0) {
                self->targetTorch = 0;
                goto settled;
            }
            GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &cur2);
            GetStateWalkerTargetKey((StateWalker*)self->stageWalker, &tgt2);
            if (cur2 != SWAMP_SKIFF_STAGE_TIMED_OUT && tgt2 != SWAMP_SKIFF_STAGE_TIMED_OUT) {
                SetStateWalkerTarget((StateWalker*)self->stageWalker, SWAMP_SKIFF_STAGE_WON);
            }
            StopTimer(&g_timerElement);
        }
        self->targetTorch = 0;
    }
settled:
    if (IsObjectAttached((BaseObject*)self->carrier) != 0) {
        if (self->targetTorch == 0) {
            self->targetTorch = FindUnlitTorchAhead(self);
            if (self->targetTorch != 0) {
                TikiTorchView* h = (TikiTorchView*)self->targetTorch;
                ConvertPositionToWorld((BaseObject*)h->anchor, &pos);
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->v140));
                self->heading = ArctangentOfRatio(delta.y, delta.x);
                ((AimAttachment*)self->poseSource)->target = (void*)((TikiTorchView*)self->targetTorch)->anchor->target;
                ((AimAttachment*)self->poseSource)->point = *(Vec4*)&((TikiTorchView*)self->targetTorch)->anchor->q40;
                ((SkiffFlame*)self->carrier)->rec->f18C = (void*)((TikiTorchView*)self->targetTorch)->f55C;
            }
        }
    } else {
        ((AimAttachment*)self->poseSource)->target = self->restTarget;
        *(Quad16*)&((AimAttachment*)self->poseSource)->point = *(Quad16*)&g_zeroVector;
    }
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &cur3);
    if (cur3 == SWAMP_SKIFF_STAGE_PLAYING) {
        SpawnPiranhaAtRandomNode(self);
    }
}

// Looks at the stage walker's current key: when it is SWAMP_SKIFF_STAGE_PLAYING and the menus and fade are clear,
// calls method 14 of the amount caption, the collider caption and the timer element (probably
// showing them), otherwise method 15 of the same three (probably hiding them).
void ShowSwampSkiffDisplays(SwampSkiff* self)
{
    s32 v;
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &v);
    s32 p = 0;
    if (v == SWAMP_SKIFF_STAGE_PLAYING) p = AreMenusAndFadeClear();
    if (p != 0) {
        g_minigameCountCaption.vt->show(&g_minigameCountCaption);
        g_swampSkiffFuelCaption.vt->show(&g_swampSkiffFuelCaption);
        g_timerElement.vt->show(&g_timerElement);
        return;
    }
    g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
    g_swampSkiffFuelCaption.vt->hide(&g_swampSkiffFuelCaption);
    g_timerElement.vt->hide(&g_timerElement);
}

// Once the next place time has come, takes the first unattached agent and places it at a random
// free node (moved to the used list): position and orientation from the node, velocities cleared,
// agent state 0x10, node state 1, and schedules the next time. With no free agent the time becomes
// the largest float, so it stops trying.
void SpawnPiranhaAtRandomNode(SwampSkiff* self)
{
    ListFrame frame;
    if (g_gameClock.time < self->nextPiranhaSpawnTime) return;
    s32 i = 0;
    for (; i < self->piranhaCount; i++) {
        if (IsObjectAttached(((PiranhaAgent**)self->piranhas)[i]) == 0) break;
    }
    if (i >= self->piranhaCount) {
        self->nextPiranhaSpawnTime = 3.4028235e+38f;
        return;
    }
    PiranhaAgent* o = ((PiranhaAgent**)self->piranhas)[i];
    s32 n = RandomIntInRange(0, CountListItems(&self->freeSpawnNodes) - 1);
    SoundStateObject* nd = (SoundStateObject*)self->freeSpawnNodes.head;
    if (n > 0) {
        do {
            nd = nd->listNext;
        } while (--n);
    }
    if (nd == 0) return;
    RemoveFromList(&self->freeSpawnNodes, nd);
    AppendToList(&self->usedSpawnNodes, nd);
    o->desc->m02(o);
    o->desc02()->m1D(o, &nd->v140);
    o->desc02()->m1E(o, &nd->m110);
    o->desc02()->m20(o, (Vec4*)&g_zeroVector);
    o->desc02()->m21(o, (Vec4*)&g_zeroVector);
    ChangeAgentState(o, 0x10, 0);
    o->node = nd;
    SetSoundStateObjectState(nd, 1);
    self->nextPiranhaSpawnTime = g_gameClock.time + g_piranhaSpawnInterval;
}


// Gives the agent's node back: sets its sound state object state to 0, moves it from the used
// list (0x6A8) to the other list (0x69C) and clears the agent's node.
void ReleasePiranhaSpawnNode(SwampSkiff* self, PiranhaAgent* ctx)
{
    void* p = ctx->node;
    SetSoundStateObjectState((SoundStateObject*)p, 0);
    RemoveFromList(&self->usedSpawnNodes, p);
    AppendToList(&self->freeSpawnNodes, p);
    ctx->node = 0;
}

// Fills the contact's bounce and friction with fixed values; the collider itself is not read.
void ComputeSwampSkiffContactValue(SwampSkiff* ctx, BodyContact* out)
{
    (void)ctx;
    out->bounce = g_swampSkiffContactBounce;
    out->friction = g_swampSkiffContactFriction;
}

struct PlayingSound;

// Applies the contact of the collider with the attached set it rests on, from the depth
// MeasureAttachedSetContactDepth gives (and a normal perturbed by the set's oscillator): pushes out
// against gravity by the depth and steers position and rotation toward the set's motion. A shallow
// flat contact spawns effects, otherwise the sound stops.
void ApplySwampSkiffAttachedSetContact(SwampSkiff* self, AttachedSet* set, f32 dt)
{
    Vec4 at;
    Vec4 atVel;
    Vec4 v;
    Vec4 w;
    Vec4 point;
    Vec4 normal;
    Vec4 gains;
    f32 depth = MeasureAttachedSetContactDepth(set, (TurningCollider*)self, &point, &normal);
    if (set->oscillatorBlock != 0) {
        Vec4 basis[3];  // the oscillator reads three offsets: the pair and the normal itself
        basis[2] = normal;
        BuildPerpendicularPair(&basis[2], basis, &g_unitXVector, &g_unitZVector);
        ComputeOscillatorDisplacement(((OscillatorBlock*)set->oscillatorBlock)->oscillator, 50.0f, &point, basis, 0, basis, 0);
        Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(basis[0]), Vu0::Q(basis[1])), Vu0::Q(g_unitZVector)));
    }
    f32 push = self->pushFactor * set->pushFactor;
    f32 hold = self->dragFactor * set->dragFactor;
    if (push != 0.0f) {
        Vu0::Q(v) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-push * depth));
        ConstrainColliderVector(self, &self->v440, &v, &v, 0);
        AddColliderForce(self, &v);
    }
    if (hold != 0.0f) {
        Vec4 along;
        Vec4 rest;
        Vec4 aim;
        Vec4 aim2;
        Vec4 spinAlong;
        Vec4 spinRest;
        Vec4 aim3;
        Vec4 aim4;
        s32 i;
        GetAttachedSetPointMotion(set, &self->v140, (Quad16*)&at, (Quad16*)&atVel);
        Vu0::Q(v) = Vu0::Sub(Vu0::Q(at), Vu0::Q(self->v150));
        SplitVectorAlongAxis(&v, &normal, &along, &rest);
        f32 k = g_swampSkiffContactNormalGainBias + depth;
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactVelocityGain.x)[i] * k * hold;
        }
        Vu0::Q(aim) = Vu0::Add(Vu0::Q(self->v150), Vu0::Q(along));
        SteerColliderTowardPosition(self, 0, 0, &aim, &gains.x, dt);
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactVelocityGain.x)[i] * depth * hold;
        }
        Vu0::Q(aim2) = Vu0::Add(Vu0::Q(self->v150), Vu0::Q(rest));
        SteerColliderTowardPosition(self, 0, 0, &aim2, &gains.x, dt);
        Vu0::Q(w) = Vu0::Sub(Vu0::Q(g_zeroVector), Vu0::Q(self->v160));
        SplitVectorAlongAxis(&w, &normal, &spinAlong, &spinRest);
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactSpinGain.x)[i] * depth * hold;
        }
        Vu0::Q(aim3) = Vu0::Add(Vu0::Q(self->v160), Vu0::Q(spinAlong));
        SteerColliderTowardRotation(self, 0, 0, &aim3, &gains.x, dt);
        for (i = 0; i < 3; i++) {
            (&gains.x)[i] = (&g_swampSkiffContactSpinGain.x)[i] * hold;
        }
        Vu0::Q(aim4) = Vu0::Add(Vu0::Q(self->v160), Vu0::Q(spinRest));
        SteerColliderTowardRotation(self, 0, 0, &aim4, &gains.x, dt);
    }
    if (0.0f < depth && depth < 1.0f && 0.9f < normal.z) {
        SpawnSurfaceContactEffects(self, (u8*)set, (Quad16*)&at, dt, (Quad16*)&point, 0.1f,
                      ((self->boundsMax.x - self->boundsMin.x) + (self->boundsMax.y - self->boundsMin.y)) * 0.25f);
    } else {
        StopSoundRecord((PlayingSound*)self->playingSound, 0);
    }
}

// Handles notifications after the base handler: 0xB clears the notice value, 0xA sets it, and 0x14
// from the stage walker reacts to its key. At SWAMP_SKIFF_STAGE_PLAYING the game starts (caption targets, the world's
// active follower and the timer with its limit, calling EndSwampSkiffOnTimeout); its end
// (won or timed out) stops the timer, hide the captions and the timer and release the active follower.
void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, void* rec)
{
    s32 code;
    HandleSwitchedColliderNotification(self, kind, rec);
    switch (kind) {
    case 0xB:
        self->noticeValue = 0;
        return;
    case 0xA:
        self->noticeValue = *(s32*)rec;
        return;
    case 0x14:
        if (rec != self->stageWalker) {
            return;
        }
        GetStateWalkerCurrentKey((StateWalker*)rec, &code);
        if (code == SWAMP_SKIFF_STAGE_PLAYING) {
            *(void**)g_swampSkiffFuelCaptionTarget = &self->fuelShots;
            g_minigameCountCaption.target = &self->litTorchCount;
            g_minigameCountCaption.limit = &self->torchCount;
            SetWorldActiveFollower(self->world, self);
            StartTimer(&g_timerElement, self->timeLimit);
            SetTimerLimit(&g_timerElement, 0.0f, (TimerElementFn)EndSwampSkiffOnTimeout);
            StartTimerCounting(&g_timerElement);
        } else {
            if (code < SWAMP_SKIFF_STAGE_PLAYING) {
                return;
            }
            if (code < SWAMP_SKIFF_STAGE_TIMED_OUT + 1) {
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

void StartPiranhaAgent(PiranhaAgent* self)
{
    StartAgent(self);
}


// Physics step of an agent of the swamp skiff: when it has a notice value and its arrival time
// has passed, it applies the turning collider's drive, an acceleration toward the heading velocity
// (limited by a curve of the turn angle), gravity if it has no parent and the flag is clear, and
// the force steps of the attached objects; otherwise it steps as a plain agent.
void StepPiranhaAgent(PiranhaAgent* self, f32 dt)
{
    if (self->noticeValue != 0 && *(f32*)&self->arrivalTime <= g_gameClock.time) {
        Vec4 accel;
        Vec4 moved;
        ApplyTurningColliderDrive(self);
        Vu0::Q(moved) = Vu0::RotateMembers(self->m110, Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::Scalar(-1.0f)));
        Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(moved), Vu0::Q(self->v150)), Vu0::Scalar(dt));
        f32 turn = WrapAngle(self->heading - ArctangentOfRatio(self->m110.r[0].y, self->m110.r[0].x));
        f32 a = __builtin_fabsf(turn);
        f32 t = g_unitRange.Limit(g_piranhaAccelTurnCurve.x + a * (g_piranhaAccelTurnCurve.y + a * g_piranhaAccelTurnCurve.z));
        ClampVectorLength(&accel, &accel, g_piranhaMaxAcceleration.x * t);
        AddColliderForce(self, &accel);
        if (self->parent == 0 && (self->flags538 & 0x8000000000000ULL) == 0) {
            Vec4 local;
            ConstrainColliderVector(self, &self->v440, &self->gravity, &local, 0);
            AddColliderForce(self, &local);
        }
        for (ColliderAttachment* n = self->attached; n != 0; n = n->next) {
            n->owner->desc03()->m33(n->owner, n, dt);
        }
    } else {
        StepAgent(self, dt);
    }
}

// The agent's next state: from state 2 it goes to 4 when the squad's state is 0; state 0x10 is
// kept until a notice value is set, then it becomes 0; other cases take the ordinary agent
// choice.
s32 ChoosePiranhaAgentState(PiranhaAgent* self)
{
    s32 r;

    switch (self->state) {
    case 2:
        if (GetAgentSquadState(self) == 0) {
            r = 4;
            break;
        }
        r = ChooseAgentState(self);
        break;
    case 0x10:
        r = 0x10;
        if (self->noticeValue != 0) {
            r = 0;
        }
        break;
    default:
        r = ChooseAgentState(self);
        break;
    }
    return r;
}


// The agent's next goal by state: 800 on from the active collider, away on the ground (12
// and 13); a random point of its graph at least D_0026A890 away (4); its own place on the
// graph (16); the agent's own choice otherwise. States 4 and 16 only when asked.
void UpdatePiranhaAgentGoal(PiranhaAgent* self, s32 pick)
{
    Vec4 d;
    Vec4 t;
    Vec4 k;
    switch (self->state) {
    case 12:
    case 13: {
        SwitchedCollider* c = (SwitchedCollider*)GetActiveSwitchedCollider();
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(c->v140));
        d.z = 0.0f;
        Vu0::Q(k) = Vu0::FromFloat(800.0f);
        u128 v = Vu0::Q(d);
        Vu0::Q(d) = Vu0::MulX(Vu0::DivX(v, Vu0::Length(v)), Vu0::Q(k));
        FitStepToPointGraph(self->pathGraph, 1.0f, &self->v140, &d);
        Vu0::Q(t) = Vu0::Add(Vu0::Q(self->v140), Vu0::Q(d));
        SetAgentGoalPoint(self, &t);
        break;
    }
    case 4:
        if (pick == 0) {
            break;
        }
        s32 far;
        do {
            PickRandomPointOnPointGraph(self->pathGraph, &d);
            u128 e = Vu0::Sub(Vu0::Q(d), Vu0::Q(self->v140));
            far = g_piranhaWanderMinDistance.x < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(e, e)));
        } while (far == 0);
        SetAgentGoalPoint(self, &d);
        break;
    case 16:
        if (pick == 0) {
            break;
        }
        SnapPointToOwnerGraph(self->pathGraph, &self->v140, &d);
        SetAgentGoalPoint(self, &d);
        break;
    default:
        UpdateAgentGoal(self, pick);
        break;
    }
}

// Leaving state 0x10 releases the agent's node on the active collider and gives the agent its own
// velocity with z cleared; then the ordinary agent leave.
void LeavePiranhaAgentState(PiranhaAgent* self, s32 arg)
{
    if (self->state == 0x10) {
        void* h = GetActiveSwitchedCollider();
        ReleasePiranhaSpawnNode((SwampSkiff*)h, self);
        Vec4 ctx = self->v150;
        ctx.z = 0;
        self->desc02()->m20(self, &ctx);
    }
    LeaveAgentState(self, arg);
}

// The ordinary agent enter, and then in state 0x10 turns the agent along its path.
void EnterPiranhaAgentState(PiranhaAgent* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    if (self->state == 0x10) {
        FaceAgentAlongPath(self);
    }
}

extern LevelRecord* g_currentLevel;

// In state 12, the animation runs at a speed that grows with the distance on the ground from
// the active collider (a quadratic, clamped), both blended by the level's assist level.
void UpdatePiranhaAgentState(PiranhaAgent* self)
{
    f32 q[3];
    f32 r[2];
    UpdateAgentState(self);
    if (self->state != 12) {
        return;
    }
    for (s32 i = 0; i < 3; i++) {
        q[i] = g_currentLevel->assistLevel * ((f32*)&g_piranhaAssistAnimSpeedCurve)[i] + (1.0f - g_currentLevel->assistLevel) * ((f32*)&g_piranhaAnimSpeedCurve)[i];
    }
    for (s32 i = 0; i < 2; i++) {
        r[i] = g_currentLevel->assistLevel * g_piranhaAssistAnimSpeedRange[i] + (1.0f - g_currentLevel->assistLevel) * ((f32*)&g_piranhaAnimSpeedRange)[i];
    }
    u128 p = Vu0::Q(self->v140);
    SwitchedCollider* c = (SwitchedCollider*)GetActiveSwitchedCollider();
    u128 d = Vu0::Sub(p, Vu0::Q(c->v140));
    f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
    f32 v = q[0] + dist * (q[1] + dist * q[2]);
    f32 lo = r[0];
    f32 hi = r[1];
    if (v < lo) {
        v = lo;
    } else if (hi < v) {
        v = hi;
    }
    SetAnimationPlayerSpeed(self->statePlayer, v);
}

// Handles the agent notification and tracks a notice value: kind 10 aimed at this agent stores
// the message's value, kind 11 aimed at it clears it.
void HandlePiranhaAgentNotification(PiranhaAgent* self, s32 code, AgentValueNotice* req)
{
    HandleAgentNotification(self, code, (AgentNotification*)req);
    if (code != 10) {
        if (code == 11) {
            if (req->b == (s32)self) {
                self->noticeValue = 0;
            }
        }
    } else {
        if (req->b == (s32)self) {
            self->noticeValue = req->a;
        }
    }
}

// Per-frame update of an agent: when the active collider is a swamp skiff with a drop zone
// attached and the agent is inside that zone and takes a cane event of its own (DeliverObjectEvent), it counts one more waiting
// agent for that collider (limited by a maximum) and, if no placement is scheduled, schedules one.
// Then does the base agent's update.
void UpdatePiranhaAgent(PiranhaAgent* s1, f32 f)
{
    SwampSkiff* s0 = (SwampSkiff*)GetActiveSwitchedCollider();

    if (IsObjectOfKind(s0, 0x18) != 0) {
        if (s0->dropZone != 0) {
            if (IsObjectAttached((BaseObject*)s0->dropZone) != 0) {
                if (TestPointAgainstObjectShape((ObjectGatherer*)s0->dropZone, &s1->v140) != 0) {
                    ObjectEvent ev;
                    ev.source = s1;
                    ev.attackMask = ATTACK_KIND_CANE;
                    ev.target = s1;
                    if (DeliverObjectEvent(&ev, 0, 0) != 0) {
                        s32 n = s0->fuelShots + 1;
                        if (!(n < g_swampSkiffMaxFuelShots)) {
                            n = g_swampSkiffMaxFuelShots;
                        }
                        s0->fuelShots = n;
                        if (s0->nextPiranhaSpawnTime == 3.4028235e+38f) {
                            s0->nextPiranhaSpawnTime = g_gameClock.time + g_piranhaSpawnInterval;
                        }
                    }
                }
            }
        }
    }
    UpdateAgent(s1, f);
}

// Always 0: this agent never counts its target as in range.
u32 CanPiranhaAgentAttackTarget(void) { return 0; }

// Whether the active collider, if it is of kind 0x18, is near the agent in the XY plane; the
// answer has hysteresis, switching to near under one distance and back only past a larger one.
s32 CanPiranhaAgentSeeTarget(PiranhaAgent* self)
{
    SwitchedCollider* c = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (c == 0 || IsObjectOfKind(c, 0x18) == 0) {
        return 0;
    }
    u128 d = Vu0::Sub(Vu0::Q(c->v140), Vu0::Q(self->v140));
    f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
    if (self->nearCollider != 0) {
        if (g_piranhaLoseSightDistance < dist) {
            self->nearCollider = 0;
        }
    } else if (dist < g_piranhaSightDistance) {
        self->nearCollider = 1;
    }
    return self->nearCollider;
}

// Resolves its links and starts the placed object, then adds one to the delivery limit of the
// swamp skiff found in the world (so the limit counts these objects).
void StartTikiTorch(TikiTorch* self)
{
    ResolveObjectLinks(self, 3, g_tikiTorchLinks);
    StartPlacedObject(self);
    SwampSkiff* p = (SwampSkiff*)FindFirstObjectByIdGathered(self->world, 5, 0x18, 0);
    if (p != 0) {
        p->torchCount = p->torchCount + 1;
    }
}
