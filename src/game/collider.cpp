// SPDX-License-Identifier: CC0-1.0
// The file from 0x1B7968 to 0x1BE1E8 (its .rodata from 0x24D280, its .data from 0x2746C0): the
// collider (class 0x03): its registration, bounds, motion, anchors, attachments, contacts and the
// solving of collider groups, then the heap sort of records (SwapSortRecords, HeapSortRecords)
// that other files call. It starts at an exact edge (flashlight_guard.cpp's end). Its end is NOT
// proved by retail: the cut at 0x1BE1E8 follows the change of role only, from the collider to the
// sound system of sound_system.cpp. Retail's data allows it (this file's last .rodata, 0x24D2A0,
// is read by 0x1BB290 and its last .data, g_anchorPresets, by 0x1BB028; the next file's first,
// 0x24D2A8 and 0x274720, from 0x1BE1E8 on, with no gap of padding at either), so the cut could
// lie at any function start from 0x1BB378 to 0x1BE1E8 (0x1BE068 would give the sort to the next
// file), or the two could be one file. Its name is ours, after its class.
#include "common.h"
#include "sort_compare_fn.h"
#include "class_id.h"
#include "oscillator.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "sound_record.h"
#include "script_value.h"
#include "cursor_animator.h"
#include "switched_collider.h"
#include "list_iter.h"
#include "collider.h"
#include "state_graph.h"
#include "camera_positioned_object.h"
#include "world.h"
#include "attachment.h"
#include "state_walker.h"
#include "globals.h"
#include "buffered_stream.h"
#include "object_event.h"
#include "key_record.h"
#include "key_id.h"
#include "base_object.h"
#include "fpu.h"
#include "asm_func.h"
#include "point_object.h"
#include "id_linked_object.h"
#include "game_progress.h"
#include "shapes.h"
#include "property_descriptor.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "liquid_volume.h"
#include "active_set_solver.h"
#include "sound_level.h"
#include "list_walk.h"
#include "collider_pose.h"
#include "playing_sound.h"
#include "mesh_collision.h"
#include "functions/active_set_solver.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/effect_spawner.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/object_list.h"
#include "functions/pose_source.h"
#include "functions/script_machine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/liquid_volume.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/world.h"
#include "script_list.h"
#include "math_constants.h"

// The modes of a collider's anchors (linearAnchorMode, angularAnchorMode; ConstrainVectorByAnchor):
// how a motion vector is limited against the anchor's axis.
enum AnchorMode {
    ANCHOR_FREE = 0,        // kept as it is
    ANCHOR_OFF_AXIS = 1,    // its part along the axis removed
    ANCHOR_ON_AXIS = 2,     // only its part along the axis kept
    ANCHOR_LOCKED = 3,      // zero: no motion of its own
};

// An anchor preset (GetAnchorPreset): a direction and a mode.
struct AnchorPreset { const Vec4* quad; s32 value; };

// The two counts CollectConnectedColliders fills, kept together.
struct ConnectedCounts { s32 pad; s32 queuedCount; s32 flaggedCount; };

// What the update pass calls through the mover (BaseObjectDescriptor::move) of a collider's class (ProcessColliderGroups).
typedef void (*ColliderStepFn)(Collider* self, s32 flag, f32 dt);

// The box UpdateColliderBounds starts from (global_tables.cpp): every coordinate at the largest
// float for its minimum, at the lowest for its maximum.
extern const f32 g_colliderBoundsStartMin[4];
extern const u32 g_colliderBoundsStartMax[8];
extern "C" f32 Arccosine(f32 x);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" void* CopyBytes(void* dst, const void* src, s32 n);
extern "C" void SyncDataCache(s32 a);

// The file's .data.
f32 g_colliderPositionGains[4] = { 0.0f, 3.0f, 0.0f, 0.0f };
f32 g_colliderRotationGains[4] = { 0.0f, 0.75f, 0.0f, 0.0f };
AnchorPreset g_anchorPresets[8] = {
    { &g_zeroVector, 0 },
    { &g_zeroVector, 3 },
    { &g_unitXVector, 2 },
    { &g_unitYVector, 2 },
    { &g_unitZVector, 2 },
    { &g_unitZVector, 1 },
    { &g_unitYVector, 1 },
    { &g_unitXVector, 1 },
};

// Whether each of v's x, y and z is smaller than eps in size.
static inline s32 IsVectorNegligible(u128 v, f32 eps)
{
    s32 small = 0;
    if (__builtin_fabsf(Vu0::ToFloatMoved(v)) < eps
        && __builtin_fabsf(Vu0::ToFloatY(v)) < eps
        && __builtin_fabsf(Vu0::ToFloatZ(v)) < eps) {
        small = 1;
    }
    return small;
}

// Set-up of a collider's own state: links its part list, clears and copies its mesh record, gives
// a child locked anchors (it moves only with its parent), marks its solver index and index unused
// (-1), sets COLLIDER_FLAG_TRACKS_TOUCHING when its script scope has a handler for the touch events
// (SCRIPT_EVENT_TOUCH_START or SCRIPT_EVENT_TOUCH_END, the keys TriggerScriptEvent looks up), and takes the world's
// gravity. Runs from the class's init slot.
void InitCollider(Collider* self)
{
    ScriptValue found;
    s32 defined;
    SetListLinkOffset(&self->parts, offsetof(Collider, partLink));
    InitPlacedObject(self);
    ClearRecordBody(&self->mesh);
    self->meshCopy = self->mesh;
    if (self->parent != NULL) {
        SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    }
    self->solverIndex = -1;
    self->index = -1;
    if (self->scriptScope != NULL) {
        defined = LookupScriptVariable(self->scriptScope, SCRIPT_EVENT_TOUCH_START, 1, &found);
        defined |= LookupScriptVariable(self->scriptScope, SCRIPT_EVENT_TOUCH_END, 1, &found);
        if (defined != 0) {
            self->colliderFlags |= COLLIDER_FLAG_TRACKS_TOUCHING;
        }
    }
    self->gravity = self->world->gravity;

    ResolveContactHandler(self);
}

// Adds a collider to its world: counts it, and for a body (no parent) adds it to the sweep axes,
// gives it a contact table and puts it on the world's body list. Also lists it as a part,
// refreshes the anchor-mode flags of its body and resolves its contact handler.
void RegisterCollider(Collider* self)
{
    World* world = self->world;
    world->colliderCount++;
    if (self->parent == NULL) {
        AddColliderToSweepAxes(world, self);
        self->contacts = TakeContactTable(world, self);
        InitContactPairFlags(world, self);
        world->bodyCount++;
        AppendToList(&world->bodies, self);
    }
    RegisterPlacedObject(self);
    SetColliderPartListed(self, 1);
    self->desc03()->savePreviousPosition(self);
    if (!(self->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED)) {
        UpdateAnchorModeFlags(self->root03());
    } else {
        UpdateAnchorModeFlags(self);
    }
    ResolveContactHandler(self);
}

// Takes a collider out of the world: unlists it as a part, unregisters the placed object, and for
// a body without parent removes it from the sweep axes, frees its contact table and body list
// entry; frees its touch nodes and refreshes the anchor flags of its old root.
void UnregisterCollider(Collider* self)
{
    Collider* oldRoot = self->root03();
    World* world = self->world;
    SetColliderPartListed(self, 0);
    UnregisterPlacedObject(self);
    world->colliderCount--;
    if (self->parent == NULL) {
        RemoveColliderFromSweepAxes(world, self);
        ReleaseContactTable(world, self->contacts);
        world->bodyCount--;
        RemoveFromList(&world->bodies, self);
    }
    FreeTouchNodes(world, self->touching);
    u64 flags = self->colliderFlags;
    self->touching = NULL;
    if (!(flags & COLLIDER_FLAG_ANCHORS_LOCKED) && oldRoot != self) {
        UpdateAnchorModeFlags(oldRoot);
    }
}

// Lists or unlists the collider among its root's parts (flag bit 50), clears the root's state
// bits and calls the root's method 0x32 when the flag changes.
void SetColliderPartListed(Collider* self, s32 flag)
{
    if (flag == ((self->colliderFlags >> COLLIDER_FLAG_PART_LISTED_BIT) & 1)) {
        return;
    }
    if (flag != 0) {
        AppendToList(&self->root03()->parts, self);
    } else {
        RemoveFromList(&self->root03()->parts, self);
    }
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_PART_LISTED) | ((u64)(flag & 1) << COLLIDER_FLAG_PART_LISTED_BIT);
    ClearRootObjectStateBits(self->world, self, CONTACT_STATE_SETTLED);
    Collider* sub = self->root03();
    sub->desc03()->updateBounds(sub);
}

// Applies the move and the spin queued in pendingLinear and pendingAngular to the position and rotation (rotating
// by the axis-times-angle vector), clears them, settles the attachments and tells each child.
// Calls the class's frame recompute (recomputeFrame) when anything moved and quiet is 0.
void ApplyColliderPendingMove(Collider* self, s32 quiet)
{
    Mat3 turn;
    Mat3 turned;
    s32 moved = quiet;
    // The queued move, unless it is negligible in every axis.
    if (!IsVectorNegligible(Vu0::Q(self->pendingLinear), 0.0001f)) {
        Vu0::Q(self->pos) = Vu0::Add(Vu0::Q(self->pos), Vu0::Q(self->pendingLinear));
        if (self->positionAttachment != NULL) {
            SettlePoseSourceModes(self->positionAttachment);
        }
        Vu0::Q(self->pendingLinear) = Vu0::Zero();
        moved = 1;
    }
    // The queued spin: a turn about its axis by its length.
    if (!IsVectorNegligible(Vu0::Q(self->pendingAngular), 0.0001f)) {
        BuildRotationFromVector(&self->pendingAngular, &turn);
        MulRotationRowsIndexed(&turned, turn, self->rot);
        self->rot = turned;
        if (self->orientationAttachment != NULL) {
            SettlePoseSourceModes(self->orientationAttachment);
        }
        Vu0::Q(self->pendingAngular) = Vu0::Zero();
        moved = 1;
    }
    // Pass the move on to the child colliders, then let the class rebuild the frame.
    ListFrame it;
    ListWalkSteps::Begin(&it, &self->children);
    for (PlacedObject* c = (PlacedObject*)ListWalkSteps::Next(&it); c != NULL; c = (PlacedObject*)ListWalkSteps::Next(&it)) {
        if (c->desc->flags & CLASS_FLAG_COLLIDER) {
            c->desc02()->applyPendingMove(c, moved);
        }
    }
    if (moved && !quiet && self->desc->recomputeFrame != NULL) {
        self->desc->recomputeFrame(self);
    }
    ListWalkSteps::End(&it);
}

// Folds the queued pendingLinear and pendingAngular into velocity and angularVelocity instead of the
// position and rotation, clears them, settles the attachments and passes whether anything changed
// to each child.
void ApplyColliderPendingImpulse(Collider* self, s32 moved)
{
    // The queued move goes into the velocity...
    if (!IsVectorNegligible(Vu0::Q(self->pendingLinear), 0.0001f)) {
        Vu0::Q(self->velocity) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(self->pendingLinear));
        if (self->positionAttachment != NULL) {
            SettlePoseSourceModes(self->positionAttachment);
        }
        Vu0::Q(self->pendingLinear) = Vu0::Zero();
        moved = 1;
    }
    // ...and the queued spin into the angular velocity.
    if (!IsVectorNegligible(Vu0::Q(self->pendingAngular), 0.0001f)) {
        Vu0::Q(self->angularVelocity) = Vu0::Add(Vu0::Q(self->angularVelocity), Vu0::Q(self->pendingAngular));
        if (self->orientationAttachment != NULL) {
            SettlePoseSourceModes(self->orientationAttachment);
        }
        Vu0::Q(self->pendingAngular) = Vu0::Zero();
        moved = 1;
    }
    // Pass the change on to the child colliders.
    ListFrame it;
    ListWalkSteps::Begin(&it, &self->children);
    for (PlacedObject* c = (PlacedObject*)ListWalkSteps::Next(&it); c != NULL; c = (PlacedObject*)ListWalkSteps::Next(&it)) {
        if (c->desc->flags & CLASS_FLAG_COLLIDER) {
            ((Collider*)c)->desc03()->applyPendingImpulse((Collider*)c, moved);
        }
    }
    ListWalkSteps::End(&it);
}

// Like ApplyColliderPendingImpulse, but also advances the position and rotation by half a frame
// (g_frameDt * 0.5) of the queued change, so the integration is centered in the step; calls slot
// 18 when something moved and flag is 0.
void ApplyColliderPendingImpulseHalfStep(Collider* self, s32 flag)
{
    s32 moved = flag;
    // Queued move: into the velocity, and half a frame of it into the position.
    if (!IsVectorNegligible(Vu0::Q(self->pendingLinear), 0.0001f)) {
        Vu0::Q(self->velocity) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(self->pendingLinear));
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->pendingLinear), Vu0::Scalar(g_gameClock.dt * 0.5f));
        if (self->positionAttachment != NULL) {
            SettlePoseSourceModes(self->positionAttachment);
        }
        Vu0::Q(self->pendingLinear) = Vu0::Zero();
        moved = 1;
    }
    // Queued spin: into the angular velocity, and half a frame of it into the rotation.
    if (!IsVectorNegligible(Vu0::Q(self->pendingAngular), 0.0001f)) {
        Vec4 delta;
        Mat3 turn;
        Vu0::Q(self->angularVelocity) = Vu0::Add(Vu0::Vec::Of(self->angularVelocity), Vu0::Vec::Of(self->pendingAngular)).q;
        Vu0::Q(delta) = Vu0::MulX(Vu0::Q(self->pendingAngular), Vu0::Scalar(g_gameClock.dt * 0.5f));
        BuildRotationFromVector(&delta, &turn);
        MulRotationIntoRot(self, turn, self->rot);
        if (self->orientationAttachment != NULL) {
            SettlePoseSourceModes(self->orientationAttachment);
        }
        Vu0::Q(self->pendingAngular) = Vu0::Zero();
        moved = 1;
    }
    // Pass the change on to the child colliders, then let the class rebuild the frame.
    ListFrame it;
    ListWalkSteps::Begin(&it, &self->children);
    PlacedObject* c;
    while ((c = (PlacedObject*)ListWalkSteps::Next(&it)) != NULL) {
        if (c->desc->flags & CLASS_FLAG_COLLIDER) {
            ((Collider*)c)->desc03()->applyPendingImpulseHalfStep((Collider*)c, moved);
        }
    }
    if (moved != 0 && flag == 0 && self->desc->recomputeFrame != NULL) {
        self->desc->recomputeFrame(self);
    }
    ListWalkSteps::End(&it);
}

// Grows the collider's box and both bounding radii to take in the sphere at center. The outer
// radius's test compares the reach with the result of comparing it with the old radius (1 or 0):
// the outer radius takes any positive reach, even a smaller one, except a reach of 1 or less
// that exceeds it.
void ExpandColliderBoundsBySphere(Collider* self, Vec4* center, f32 radius)
{
    u128 c = Vu0::Q(*center);
    u128 dist = Vu0::Length(Vu0::Sub(c, Vu0::Q(self->worldPos)));
    Vu0::Q(self->boundsMin) = Vu0::Min(Vu0::Q(self->boundsMin), Vu0::MulAddX(c, Vu0::Q(g_unitScale), Vu0::Scalar(-radius)));
    f32 reach = Vu0::ToFloatMoved(dist) + radius;
    Vu0::Q(self->boundsMax) = Vu0::Max(Vu0::Q(self->boundsMax), Vu0::MulAddX(c, Vu0::Q(g_unitScale), Vu0::Scalar(radius)));
    if ((self->outerRadius < reach) < reach) {
        self->outerRadius = reach;
    }
    reach = Vu0::ToFloat(Vu0::Length(Vu0::Sub(c, Vu0::Q(self->boundsCenter)))) + radius;
    if (self->boundsRadius < reach) {
        self->boundsRadius = reach;
    }
}

// Recomputes the body's bounds from its parts: the box around their spheres or mesh vertices and
// previous positions, the outer radius about the body's position, and the sphere about the box's
// center.
void UpdateColliderBounds(Collider* self)
{
    Vu0::Vec lo = Vu0::Vec::Of(g_colliderBoundsStartMin);
    Vu0::Vec hi = Vu0::Vec::Of(g_colliderBoundsStartMax);
    f32 outer = 0.0f;
    Vu0::Vec origin = Vu0::Vec::Of(self->worldPos);
    ListFrame frame;
    Collider* part;
    for (part = (Collider*)self->parts.head; part != NULL; part = (Collider*)part->partLink.next) {
        if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
            lo = Vu0::Min(lo, Vu0::MulAddX(Vu0::Vec::Of(part->worldPos), Vu0::Vec::Of(g_unitScale), Vu0::Vec::Scalar(-part->sphereRadius)));
            hi = Vu0::Max(hi, Vu0::MulAddX(Vu0::Vec::Of(part->worldPos), Vu0::Vec::Of(g_unitScale), Vu0::Vec::Scalar(part->sphereRadius)));
        } else {
            if (part->tree.nodes == NULL) {
                continue;
            }
            for (s32 i = 0; i < part->meshCopy.vertCount; i++) {
                lo = Vu0::Min(lo, Vu0::Vec::Of(part->meshCopy.verts[i]));
                hi = Vu0::Max(hi, Vu0::Vec::Of(part->meshCopy.verts[i]));
            }
            for (s32 i = 0; i < part->mesh2Copy.vertCount; i++) {
                lo = Vu0::Min(lo, Vu0::Vec::Of(part->mesh2Copy.verts[i]));
                hi = Vu0::Max(hi, Vu0::Vec::Of(part->mesh2Copy.verts[i]));
            }
        }
        if (!(part->colliderFlags & COLLIDER_FLAG_NO_SWEEP)) {
            lo = Vu0::Min(lo, Vu0::Vec::Of(part->previousPos));
            hi = Vu0::Max(hi, Vu0::Vec::Of(part->previousPos));
        }
        Vu0::Vec pos = Vu0::Vec::Of(part->worldPos);
        Vu0::Vec offset = Vu0::Sub(pos, origin);
        f32 reach = Vu0::ToFloat(Vu0::Length(offset)) + part->sphereRadius;
        if (outer < reach) {
            outer = reach;
        }
    }
    if (outer == 0.0f) {
        self->boundsCenter = self->worldPos;
        self->boundsMax = self->worldPos;
        self->boundsMin = self->worldPos;
        self->boundsRadius = outer;
        self->outerRadius = outer;
        return;
    }
    self->outerRadius = outer;
    Vu0::Q(self->boundsMin) = lo.q;
    Vu0::Q(self->boundsMax) = hi.q;
    Vu0::Vec half = Vu0::Vec::Scalar(0.5f);
    Vu0::Vec center = Vu0::MulXSum(lo, half, hi, half);
    Vu0::Q(self->boundsCenter) = center.q;
    f32 radius = 0.0f;
    // Set by the first part that reaches past radius. A first part with no reach (at the center,
    // with no radius) compares against it unset: retail reads whatever $f3 holds there, and
    // initializing it changes retail's code. A port sets it to 0 (docs/PORTING.md).
    f32 radiusSquared;
    for (part = (Collider*)self->parts.head; part != NULL; part = (Collider*)part->partLink.next) {
        if (!(part->colliderFlags & COLLIDER_FLAG_SPHERE) && part->tree.nodes == NULL) {
            continue;
        }
        f32 reach = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(part->worldPos), Vu0::Vec::Of(self->boundsCenter))).q) + part->sphereRadius;
        if (radius < reach) {
            radius = reach;
            radiusSquared = reach * reach;
        }
        if (part->colliderFlags & COLLIDER_FLAG_NO_SWEEP) {
            continue;
        }
        f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(part->worldPos), center), Vu0::Sub(Vu0::Vec::Of(part->worldPos), center)).q);
        if (radiusSquared < d) {
            radiusSquared = d;
            radius = Fpu::Sqrt(d);
        }
        d = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(part->previousPos), center), Vu0::Sub(Vu0::Vec::Of(part->previousPos), center)).q);
        if (radiusSquared < d) {
            radiusSquared = d;
            radius = Fpu::Sqrt(d);
        }
    }
    self->boundsRadius = radius;
}

// Fills out with mesh placed in the world: its vertices and face points turned by rotation and
// moved to position, its face planes turned and their distances computed again.
void TransformMeshToWorld(CollisionMesh* mesh, CollisionMesh* out, Vu0::Vec position, Mat3* rotation)
{
    if (mesh->verts == out->verts) {
        return;
    }
    for (s32 i = 0; i < mesh->vertCount; i++) {
        Vu0::Q(out->verts[i]) = Vu0::Add(position, Vu0::Vec::Of(Vu0::Rotate(*rotation, Vu0::Q(mesh->verts[i])))).q;
    }
    for (s32 i = 0; i < mesh->faceCount; i++) {
        MeshFace* face = &out->faces[i];
        MeshFace* src = &mesh->faces[i];
        u128 normal = Vu0::Rotate(*rotation, Vu0::Q(src->normal));
        Vu0::Q(face->normal) = normal;
        Vu0::StoreX(face->dist, Vu0::Dot(normal, Vu0::Q(out->verts[face->ref])));
        Vu0::Q(out->faceCenters[i]) = Vu0::Add(position, Vu0::Vec::Of(Vu0::Rotate(*rotation, Vu0::Q(mesh->faceCenters[i])))).q;
    }
}

// Computes the placed object's world frame and moves both of the collider's meshes into the world
// with it.
void ComputeColliderWorldFrame(Collider* self)
{
    ComputePlacedObjectWorldFrame(self);
    TransformMeshToWorld(&self->mesh, &self->meshCopy, Vu0::Vec::Of(self->worldPos), &self->worldRot);
    TransformMeshToWorld(&self->mesh2, &self->mesh2Copy, Vu0::Vec::Of(self->worldPos), &self->worldRot);
}

// Recomputes the placed object's frame, calls the root's method 0x32, clears its state bits and
// marks the sweep axes as unsorted.
void RecomputeColliderFrame(Collider* self)
{
    RecomputePlacedObjectFrame(self);
    self->root03()->desc03()->updateBounds(self->root03());
    ClearRootObjectStateBits(self->world, self, CONTACT_STATE_SETTLED);
    MarkSweepAxesUnsorted(self->world);
}

// Class 0x03's contact-ignore test: whether a ignores b (no contacts, left out of gathers): only
// when b is tree-locked and a is too, or has COLLIDER_FLAG_IGNORES_LOCKED. Two fixed bodies
// never touch.
s32 TestCollidersIgnoreContact(Collider* a, Collider* b)
{
    if ((a->colliderFlags & (COLLIDER_FLAG_IGNORES_LOCKED | COLLIDER_FLAG_TREE_LOCKED)) != 0) {
        if ((b->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) != 0) {
            return 1;
        }
    }
    return 0;
}

// For every contact of the collider whose impulse from the last velocity solve is above 0.0001,
// calls the contact handler (the class's handleContact) of the object at each end, if it has one,
// and clears the impulse.
void NotifyContactHandlers(Collider* self)
{
    for (ContactRow* row = self->contacts->head; row != NULL; row = row->next) {
        BodyContact* contact = row->head;
        while (contact != NULL) {
            if (0.0001f < contact->impulse) {
                for (s32 end = 0; end < 2; end++) {
                    Collider* handler = FindHandlerForSlot(contact->end[end].part, (s32)&((ColliderDescriptor*)0)->handleContact);
                    if (handler != NULL) {
                        ColliderContactFn handle = handler->desc03()->handleContact;
                        if (handle != NULL) {
                            handle(handler, contact, end);
                        }
                    }
                }
                contact->impulse = 0.0f;
            }
            // A handler may have emptied the row.
            if (row->head == NULL) {
                break;
            }
            contact = contact->next;
        }
    }
}

// Where the point p projects onto the line start to end, as a fraction of its length (0 at start, 1 at end).
f32 ComputeSegmentParameter(const Vec4* start, const Vec4* end, const Vec4* point)
{
    Vec4 toPoint;
    Vec4 toEnd;
    Vu0::Q(toPoint) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(*start));
    Vu0::Q(toEnd) = Vu0::Sub(Vu0::Q(*end), Vu0::Q(*start));
    return Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(toPoint), Vu0::Q(toEnd))) / Vu0::ToFloat(Vu0::Dot(Vu0::Q(toEnd), Vu0::Q(toEnd)));
}

// v limited to lo..hi.
static inline f32 ClampFloat(f32 v, f32 lo, f32 hi)
{
    f32 r;
    if (v < lo) {
        r = lo;
    } else if (hi < v) {
        r = hi;
    } else {
        r = v;
    }
    return r;
}

// For a contact on a mesh that moves per vertex (hook, a MeshMotion), works out which vertex, edge
// or face end endIndex of the contact touches, blends that feature's per-vertex velocities by the
// contact point's barycentric weights and adds the result, brought into the world frame, to the
// contact end's velocity.
void AddContactVertexBlendVelocity(Collider* self, BodyContact* contact, s32 endIndex)
{
    typedef Vu0::Vec Vec;
    if (self->hook == NULL) {
        return;
    }
    s32 corners[3];
    f32 weights[3];
    Vec4 sum;
    ContactEnd* end = &contact->end[endIndex];
    // Which feature of this mesh the contact's end touches: a vertex (one index), an edge (two)
    // or, for the far end, a face (its three corners).
    s32 cornerCount = 0;
    if (endIndex == 0) {
        switch (contact->kind) {
        case 1:
            cornerCount = 1;
            corners[0] = contact->featureEnd0.vertex - (Vec4*)self->meshCopy.verts;
            break;
        case 2:
        case 3:
            cornerCount = 2;
            corners[0] = contact->featureEnd0.edge->v[0];
            corners[1] = contact->featureEnd0.edge->v[1];
            break;
        }
    } else {
        switch (contact->kind) {
        case 4:
            cornerCount = 1;
            corners[0] = contact->featureEnd1.vertex - (Vec4*)self->meshCopy.verts;
            break;
        case 3:
        case 5:
            cornerCount = 2;
            corners[0] = contact->featureEnd1.edge->v[0];
            corners[1] = contact->featureEnd1.edge->v[1];
            break;
        case 1:
        case 2:
        case 6:
        case 8:
            cornerCount = 3;
            // The face's index picks its row of vertex indices.
            CopyMemory(corners, self->hook->tris[contact->featureEnd1.face - self->meshCopy.faces].i, sizeof(corners));
            break;
        }
    }
    // The weights of the contact point over that feature's vertices.
    switch (cornerCount) {
    case 0:
        return;
    case 1:
        weights[0] = 1.0f;
        break;
    case 2: {
        Vec4* verts = self->meshCopy.verts;
        f32 along = ClampFloat(ComputeSegmentParameter(&verts[corners[0]], &verts[corners[1]], &end->point), 0.0f, 1.0f);
        weights[1] = along;
        weights[0] = 1.0f - along;
        break;
    }
    case 3: {
        Vec4* verts = self->meshCopy.verts;
        // Each of the first two weights is the point's height above one edge, as a fraction of the
        // opposite corner's height; the third is what remains. Clamped to the face.
        for (s32 i = 0; i < 2; i++) {
            // apex = corner + footAlong * (edgeStart - edgeEnd): the opposite corner moved back
            // along the edge by its foot's distance, so edgeStart to apex is the edge's height.
            f32 footAlong = ComputeSegmentParameter(&verts[corners[i]], &verts[corners[i + 1]], &verts[corners[(i + 2) % 3]]);
            Vec startWeight = Vec::Scalar(footAlong);
            Vec edgeStart = Vec::Of(verts[corners[i]]);
            Vec endWeight = Vec::Scalar(-footAlong);
            Vec edgeEnd = Vec::Of(verts[corners[i + 1]]);
            Vec cornerWeight = Vec::Scalar(1.0f);
            Vec corner = Vec::Of(verts[corners[(i + 2) % 3]]);
            Vu0::Q(sum) = Vu0::MulXSum3(edgeStart, startWeight, edgeEnd, endWeight, corner, cornerWeight).q;
            weights[i] = ComputeSegmentParameter(&verts[corners[i]], &sum, &end->point); // sum is the apex
        }
        weights[0] = ClampFloat(weights[0], 0.0f, 1.0f);
        weights[1] = ClampFloat(weights[1], 0.0f, 1.0f - weights[0]);
        weights[2] = 1.0f - weights[0] - weights[1];
        break;
    }
    }
    // Blend the per-vertex vectors by the weights and add the sum, in world terms, to the end.
    if (self->hook->velocity == NULL) {
        return;
    }
    Vu0::Q(sum) = Vec::Zero().q;
    for (s32 n = 0; n < cornerCount; n++) {
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(self->hook->velocity[corners[n]]), Vu0::ScalarAt(weights[n]));
    }
    TransformDirectionBetweenFrames(self, NULL, &sum, &sum);
    Vu0::Q(end->velocity) = Vu0::Add(Vec::Of(end->velocity), Vec::Of(sum)).q;
}

LINKER_REMNANT(func_001B8FE0);

// Applies the inverse inertia to a world vector: into the body frame, through invInertia, and
// back out to the world.
void ApplyColliderInverseInertia(Collider* self, Vec4* in, Vec4* out)
{
    u128 local = Vu0::RotateTransposed(self->worldRot, Vu0::Q(*in));
    Vu0::Q(*out) = Vu0::Rotate(self->worldRot, Vu0::Rotate(self->invInertia, local));
}

// Adds a force that pulls the collider's position toward target (when positionGains is given) and
// one that pulls its velocity toward targetVelocity (when velocityGains is given). Each gain triple
// g makes the pull g[2]*d + g[1] + g[0]/d per unit of the gap d; the velocity pull is capped at
// 1/limit, so it never more than closes the gap in a step of length limit.
void SteerColliderTowardPosition(Collider* self, const Vec4* target, f32* positionGains, const Vec4* targetVelocity, f32* velocityGains, f32 limit)
{
    Vec4 force;
    Vec4 gap;
    Vec4 gain;
    Vu0::Q(force) = Vu0::Zero();
    // Spring toward the target position.
    if (positionGains != NULL) {
        Vu0::Q(gap) = Vu0::Sub(Vu0::Q(*target), Vu0::Q(self->pos));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(gap)));
        if (0.0001f < len) {
            Vu0::Q(gain) = Vu0::FromFloat(positionGains[2] * len + positionGains[1] + positionGains[0] / len);
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(gap), Vu0::Q(gain));
        }
    }
    // Damping toward the aimed velocity.
    if (velocityGains != NULL) {
        Vu0::Q(gap) = Vu0::Sub(Vu0::Q(*targetVelocity), Vu0::Q(self->velocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(gap)));
        if (0.0001f < len) {
            f32 amount = velocityGains[2] * len + velocityGains[1] + velocityGains[0] / len;
            f32 cap = 1.0f / limit;
            if (cap < amount) {
                amount = cap;
            }
            Vu0::Q(gain) = Vu0::FromFloat(amount);
            Vu0::Q(force) = Vu0::MulAddX(Vu0::Q(force), Vu0::Q(gap), Vu0::Q(gain));
        }
    }
    AddColliderForce(self, &force);
}

// Adds a torque that turns the collider toward the rotation target (rotationGains g give
// g[2]*a*a + g[1]*a + g[0] about the axis of the angle a between them) and one that pulls its spin
// toward targetSpin (spinGains, as SteerColliderTowardPosition's velocity pull, capped at 1/limit).
void SteerColliderTowardRotation(Collider* self, Mat3* target, f32* rotationGains, const Vec4* targetSpin, f32* spinGains, f32 limit)
{
    Vec4 torque;
    Vu0::Q(torque) = Vu0::Zero();
    // Spring toward the target rotation, by the angle of the difference about its axis.
    if (rotationGains != NULL) {
        Mat3 difference;
        Vec4 axis;
        Vec4 gain;
        f32 angle;
        MultiplyTransposedByMatrix3x3(&self->rot, target, &difference);
        MatrixToAxisAngle(&difference, &angle, &axis);
        if (0.0001f < angle) {
            Vu0::Q(gain) = Vu0::FromFloat(rotationGains[2] * angle * angle + rotationGains[1] * angle + rotationGains[0]);
            Vu0::Q(torque) = Vu0::MulX(Vu0::Q(axis), Vu0::Q(gain));
        }
    }
    // Damping toward the aimed spin.
    if (spinGains != NULL) {
        Vec4 gap;
        Vec4 gain;
        Vu0::Q(gap) = Vu0::Sub(Vu0::Q(*targetSpin), Vu0::Q(self->angularVelocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(gap)));
        if (0.0001f < len) {
            f32 amount = spinGains[2] * len + spinGains[1] + spinGains[0] / len;
            f32 cap = 1.0f / limit;
            if (cap < amount) {
                amount = cap;
            }
            Vu0::Q(gain) = Vu0::FromFloat(amount);
            Vu0::Q(torque) = Vu0::MulAddX(Vu0::Q(torque), Vu0::Q(gap), Vu0::Q(gain));
        }
    }
    AddColliderTorque(self, &torque);
}

// Per-step work of a collider: for a body without parent and without COLLIDER_FLAG_GRAVITY_OFF adds the
// gravity, limited by the anchor, as a force; then calls method 0x33 of each attached object with
// the time step.
void StepCollider(Collider* self, f32 dt)
{
    Vec4U force;
    if (self->parent == NULL) {
        if ((self->colliderFlags & COLLIDER_FLAG_GRAVITY_OFF) == 0) {
            ConstrainColliderVector(self, &self->linearAnchor, &self->gravity, &force, 0);
            AddColliderForce(self, (Vec4*)&force);
        }
    }
    for (ColliderAttachment* node = self->attached; node != NULL; node = node->next) {
        Collider* owner = node->owner;
        owner->desc03()->stepAttached(owner, node, dt);
    }
}

// Class 0x03's draw method: draws the collider as a placed object.
void DrawCollider(Collider* self, void* camera, ScaledTransform* transform)
{
    DrawPlacedObject(self, camera, transform);
}

// Class 0x03's update method, every frame: updates the collider as a placed object.
void UpdateCollider(Collider* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
}

// Sets the mass and scales the inertia by the same ratio.
void SetColliderMass(Collider* self, f32 mass)
{
    f32 oldMass = self->mass;
    f32 ratio = mass / oldMass;
    self->mass = oldMass * ratio;
    ComputeColliderInverseInertia(self, ratio);
}

// Scales the inertia matrix by scale and recomputes its inverse (zeros when it cannot be
// inverted).
void ComputeColliderInverseInertia(Collider* self, f32 scale)
{
    Mat3 copy;
    Vec4 factor;
    Mat3 scaled;
    Vu0::Q(factor) = Vu0::FromFloat(scale);
    Vu0::Q(scaled.r[0]) = Vu0::MulX(Vu0::Q(self->inertia.r[0]), Vu0::Q(factor));
    Vu0::Q(scaled.r[1]) = Vu0::MulX(Vu0::Q(self->inertia.r[1]), Vu0::Q(factor));
    Vu0::Q(scaled.r[2]) = Vu0::MulX(Vu0::Q(self->inertia.r[2]), Vu0::Q(factor));
    CopyBytes(&copy, &scaled, sizeof(Mat3));
    self->inertia = copy;
    if (!InvertMatrix3x3((Matrix3x4*)&self->inertia, (Matrix3x4*)&self->invInertia)) {
        FillMemory(&self->invInertia, 0, sizeof(Mat3));
    }
}

// Removes contacts from the collider's body by the part at the body's own end of each: mode 1
// the collider or one of its descendants, mode 2 exactly the collider, mode 3 the collider as end
// 0 of a contact of kind 8 or 9. Frees them, and clears the body's state bits.
void DropColliderContacts(Collider* self, s32 mode)
{
    Collider* body = self->root03();
    if (body == NULL) {
        return;
    }
    if (mode != 0) {
        BodyContact* freed = NULL;
        // Unlink each matching contact from its row onto a free chain; give the chain back to the
        // world's pool at the end.
        for (ContactRow* row = body->contacts->head; row != NULL; row = row->next) {
            BodyContact** link = &row->head;
            BodyContact* contact;
            while ((contact = *link) != NULL) {
                s32 nearEnd = contact->end[0].body != body;
                ContactEnd* end = &contact->end[nearEnd];
                s32 drop;
                switch (mode) {
                case 1:
                    drop = IsObjectDescendantOf(end->part, self);
                    break;
                case 2:
                    drop = end->part == self;
                    break;
                case 3:
                    drop = 0;
                    if (end->part == self && nearEnd == 0) {
                        if (contact->kind >= 8 && contact->kind <= 9) {
                            drop = 1;
                        }
                    }
                    break;
                default:
                    drop = 0;
                    break;
                }
                if (drop != 0) {
                    *link = contact->next;
                    contact->next = freed;
                    freed = contact;
                } else {
                    link = &contact->next;
                }
            }
            *row->link = row->head;
        }
        FreePooledContactChain(self->world, freed);
    }
    body->stateBits = 0;
}

// Copies the current position into the previous one (previousPos).
void SaveColliderPreviousPosition(Collider* self)
{
    self->previousPos = self->worldPos;
}

// The record a collider's position change sends (OBJECT_NOTIFY_MOVED): a MoveNotice (the collider and
// its position before the move), then a quadword SetColliderPosition leaves unset and no listener
// reads.
struct ColliderMoveNote : MoveNotice {
    u8 pad20[0x30 - 0x20];
};

// Moves the collider to a new position: snaps the camera when a camera-followed collider jumps
// more than 10 units, drops its contacts, refreshes its parts and sends event 3 with the previous
// position.
void SetColliderPosition(Collider* self, const Vec4* pos)
{
    ColliderMoveNote note;
    note.object = self;
    note.before = self->worldPos;
    // A camera-followed collider (flag 45) that jumps more than 10 units makes the camera cut.
    if ((self->colliderFlags & COLLIDER_FLAG_ACTIVE_SWITCHED) != 0) {
        if (10.0f < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(*pos))))) {
            Camera* cam = g_camera;
            cam->currentTarget = NULL;
            RequestCameraSnap(cam, NULL);
        }
    }
    self->pos = *pos;
    // In a world: rebuild the frame, drop the contacts at the collider and let every part at or
    // below it take the new position as its previous one, so the jump is not seen as motion.
    if (self->root != NULL) {
        if (self->desc->recomputeFrame != NULL) {
            self->desc->recomputeFrame(self);
        }
        DropColliderContacts(self, 1);
        Collider* root = (Collider*)self->root;
        Collider* part = (Collider*)root->parts.head;
        while (part != NULL) {
            if (self == root || self == part || IsObjectDescendantOf(part, self) != 0) {
                ((ColliderDescriptor*)part->desc)->savePreviousPosition(part);
            }
            part = (Collider*)part->partLink.next;
        }
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_MOVED, &note);
}

// Sets the rotation matrix; when the collider is in a world it calls method 0x12 and drops its
// contacts (mode 1), and in any case sends notification 4.
void SetColliderRotation(Collider* self, Mat3* src)
{
    self->rot.r[0] = src->r[0];
    self->rot.r[1] = src->r[1];
    self->rot.r[2] = src->r[2];
    if (self->root != NULL) {
        if (self->desc->recomputeFrame != NULL) {
            self->desc->recomputeFrame(self);
        }
        DropColliderContacts(self, 1);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_ROTATED, self);
}

// Tries up to ten positions starting at start and moving by step each time: puts the collider
// there, updates the world's contacts and stops at the first position where none of its contacts
// is deeper than 2 units.
void PlaceColliderClearOfContacts(Collider* self, Vec4* start, Vec4* step)
{
    Vec4 pos = *start;
    s32 triesLeft = 9;
    do {
        self->desc02()->setPosition(self, &pos);
        UpdateWorldContacts(self->world, 0);
        for (ContactRow* row = self->contacts->head; row != NULL; row = row->next) {
            for (BodyContact* contact = row->head; contact != NULL; contact = contact->next) {
                if (contact->depth < -2.0f) {
                    goto tooDeep;
                }
            }
        }
        return;
    tooDeep:
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(*step));
    } while (--triesLeft >= 0);
}

LINKER_REMNANT(func_001B9938);

// Sets the velocity; when it differs from the old one by 2 or more in some axis, clears the
// root's CONTACT_STATE_MOTION_CURRENT (the body is no longer at rest).
void SetColliderVelocity(Collider* self, const Vec4* velocity)
{
    SetPlacedObjectVelocity(self, velocity);
    Vec4 change;
    Vu0::Q(change) = Vu0::Sub(Vu0::Q(*velocity), Vu0::Q(self->velocity));
    if (!IsVectorNegligible(Vu0::Q(change), 2.0f)) {
        ClearRootObjectStateBits(self->world, self, CONTACT_STATE_MOTION_CURRENT);
    }
}

// Sets the spin; when it differs from the old one by 0.02 or more in some axis, clears the root's
// CONTACT_STATE_MOTION_CURRENT (the body is no longer at rest).
void SetColliderSpin(Collider* self, const Vec4* spin)
{
    SetPlacedObjectSpin(self, spin);
    Vec4 change;
    Vu0::Q(change) = Vu0::Sub(Vu0::Q(*spin), Vu0::Q(self->angularVelocity));
    if (!IsVectorNegligible(Vu0::Q(change), 0.02f)) {
        ClearRootObjectStateBits(self->world, self, CONTACT_STATE_MOTION_CURRENT);
    }
}

LINKER_REMNANT(func_001B9AA8);

// Adds force to the collider's linear acceleration. No mass divides it: the "forces" of the
// colliders (gravity, the steering helpers, buoyancy) are accelerations, which MovePlacedObject
// integrates; mass and inertia enter only the contact solve (ComputeColliderImpulseResponse).
void AddColliderForce(Collider* self, Vec4* force)
{
    Vu0::Q(self->acceleration) = Vu0::Add(Vu0::Q(*force), Vu0::Q(self->acceleration));
}

// Adds torque to the collider's angular acceleration (as AddColliderForce, no inertia divides it).
void AddColliderTorque(Collider* self, Vec4* torque)
{
    Vu0::Q(self->angularAcceleration) = Vu0::Add(Vu0::Q(*torque), Vu0::Q(self->angularAcceleration));
}

// Sets the two anchors (mode and vector each, the vector left alone when null) and refreshes the
// root's anchor flags if COLLIDER_FLAG_ANCHORS_LOCKED no longer says whether both are ANCHOR_LOCKED.
void SetColliderAnchors(Collider* self, s32 linearMode, Vec4* linearAnchor, s32 angularMode, Vec4* angularAnchor)
{
    self->linearAnchorMode = linearMode;
    u64 flag = (self->colliderFlags >> COLLIDER_FLAG_ANCHORS_LOCKED_BIT) & 1;
    if (linearAnchor != NULL) {
        self->linearAnchor = *linearAnchor;
    }
    self->angularAnchorMode = angularMode;
    if (angularAnchor != NULL) {
        self->angularAnchor = *angularAnchor;
    }
    Collider* sub = self->root03();
    if (sub != NULL) {
        s32 bothLocked = 0;
        if (linearMode == ANCHOR_LOCKED) {
            bothLocked = (angularMode == ANCHOR_LOCKED);
        }
        if (flag != bothLocked) {
            UpdateAnchorModeFlags(sub);
        }
    }
}

// Gives the collider a new parent while keeping its anchor vectors: they are taken to the world
// frame and back into the new parent's. Updates the anchor flags of the old and new bodies and
// resolves the contact handler.
void ReparentCollider(Collider* self, BaseObject* parent)
{
    Vec4 linearWorld;
    Vec4 angularWorld;
    if (self->parent == parent) {
        return;
    }
    Collider* oldRoot = self->root03();
    TransformDirectionBetweenFrames((PlacedObject*)self->parent, NULL, &self->linearAnchor, &linearWorld);
    TransformDirectionBetweenFrames((PlacedObject*)self->parent, NULL, &self->angularAnchor, &angularWorld);
    ReparentPlacedObject(self, parent);
    TransformDirectionBetweenFrames(NULL, (PlacedObject*)parent, &linearWorld, &self->linearAnchor);
    TransformDirectionBetweenFrames(NULL, (PlacedObject*)parent, &angularWorld, &self->angularAnchor);
    if (self->root != NULL) {
        if ((self->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) != 0 && oldRoot != NULL) {
            UpdateAnchorModeFlags(oldRoot);
        }
        Collider* newRoot = self->root03();
        if ((newRoot->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) != 0) {
            UpdateAnchorModeFlags(newRoot);
        } else {
            UpdateAnchorModeFlags(self);
        }
    }
    ResolveContactHandler(self);
}

// Reframes the placed object against frame and rotates both anchor vectors by the frame's
// rotation, keeping their modes.
void ReframeColliderAnchors(Collider* self, PlacedObject* frame)
{
    Vec4 linearAnchor;
    Vec4 angularAnchor;
    ReframePlacedObject(self, frame);
    Vu0::Q(linearAnchor) = Vu0::Rotate(frame->rot, Vu0::Q(self->linearAnchor));
    Vu0::Q(angularAnchor) = Vu0::Rotate(frame->rot, Vu0::Q(self->angularAnchor));
    SetColliderAnchors(self, self->linearAnchorMode, &linearAnchor, self->angularAnchorMode, &angularAnchor);
}

LINKER_REMNANT(func_001B9D08);

// Adds a torque that turns the collider toward the target rotation without overshooting, in the
// manner of a motor with a speed limit (gain[0]), a rate set by gain[1] and gain[2] and a braking
// zone; also brakes the spin when it is above the limit.
void TurnColliderTowardRotation(Collider* self, f32 dt, Mat3* target, f32* gain)
{
    Mat3 m;
    Vec4 axis;
    Vec4 want;
    Vec4 torque;
    Vec4 have;
    f32 angle;
    // limit is the top spin, rate the angular acceleration, zone the angle it takes to brake from
    // the top spin.
    f32 limit = gain[0];
    f32 rate = (limit - gain[1]) / gain[2];
    f32 zone = limit * limit / (rate + rate);
    f32 speed = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->angularVelocity)));
    // Brake a spin above the limit.
    if (limit < speed) {
        Vu0::Q(torque) = Vu0::MulX(Vu0::Q(self->angularVelocity), Vu0::Scalar((limit - speed) * 2.5f / speed));
        AddColliderTorque(self, &torque);
    }
    // The spin wanted about the axis toward the target, ramping down inside the braking zone.
    MultiplyTransposedByMatrix3x3(&self->rot, target, &m);
    MatrixToAxisAngle(&m, &angle, &axis);
    f32 step = ClampToMagnitude(angle / zone * limit, limit);
    speed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->angularVelocity), Vu0::Q(axis)));
    f32 rest = angle - (speed + step) * (dt * 0.5f);
    if (rest < zone) {
        step = ClampToMagnitude(rest / zone * limit, limit);
    }
    Vu0::Q(want) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(step));
    // A torque that closes the gap between that spin and the one the step would end with, no
    // stronger than rate allows.
    Vu0::Q(have) = Vu0::MulAddX(Vu0::Q(self->angularVelocity), Vu0::Q(self->angularAcceleration), Vu0::Scalar(dt));
    u128 diff = Vu0::Sub(Vu0::Q(want), Vu0::Q(have));
    Vu0::Q(torque) = diff;
    f32 error = Vu0::ToFloatMoved(Vu0::Length(diff));
    if (error < rate * dt) {
        Vu0::Q(torque) = Vu0::MulX(diff, Vu0::Scalar(1.0f / dt));
    } else {
        Vu0::Q(torque) = Vu0::MulX(diff, Vu0::Scalar(rate / error));
    }
    AddColliderTorque(self, &torque);
}

LINKER_REMNANT(func_001B9F28);

// Writes a small pose record for the collider (position, velocity, the heading pointing back from
// its facing, a look-ahead distance of 100.0 and the game time).
void CaptureColliderPose(Collider* self, ColliderPose* out)
{
    Mat3 upright;
    out->position = self->worldPos;
    out->dir = self->velocity;
    RotateMatrixUpright(&self->worldRot, NULL, &upright);
    out->heading = ArctangentOfRatio(-upright.r[0].y, -upright.r[0].x);
    out->lookAheadDistance = 100.0f;
    out->flags = 0;
    out->stampTime = g_gameClock.time;
    out->turnAxis = 0;
}

// Whether there is a contact between a descendant of this collider and a descendant of other.
s32 IsContactBetweenParts(Collider* self, void* other)
{
    BodyContact* contact = (BodyContact*)GetContactRowHead(self, (Collider*)other);
    PlacedObject* root = self->root;
    for (; contact != NULL; contact = contact->next) {
        // The contact's end on this collider's body, and the far end.
        s32 nearEnd = root != contact->end[0].body;
        if (IsObjectDescendantOf(contact->end[nearEnd].part, self) != 0) {
            if (IsObjectDescendantOf(contact->end[1 - nearEnd].part, (BaseObject*)other) != 0) {
                return 1;
            }
        }
    }
    return 0;
}

// Walks the contacts of the collider's root and gives the object at the far end of the first one
// whose near end is the collider or one of its descendants; 0 if none.
void* FindContactingPart(Collider* self)
{
    Collider* root = self->root03();
    ContactRow* row = root->contacts->head;
    for (; row != NULL; row = row->next) {
        BodyContact* contact = row->head;
        while (contact != NULL) {
            s32 nearEnd = root != contact->end[0].body;
            if (IsObjectDescendantOf(contact->end[nearEnd].part, self) != 0) {
                return contact->end[1 - nearEnd].part;
            }
            contact = contact->next;
        }
    }
    return NULL;
}

// Copies another collider's data into this one (CopyPlacedObject), keeping this one's own links,
// contact table, part list and handler; then copies the meshes and their plane trees and relists
// the part.
void CopyCollider(Collider* self, Collider* other)
{
    // Keep this collider's own list links, contact table and handler across the copy.
    u64 listed = (self->colliderFlags >> COLLIDER_FLAG_PART_LISTED_BIT) & 1;
    ObjectListLink bodyLink, partLink, updatedLink;
    ObjectList parts;
    bodyLink = self->bodyLink;
    parts = self->parts;
    partLink = self->partLink;
    BodyContactTable* contacts = self->contacts;
    Collider* handler = self->handler;
    updatedLink = self->updatedLink;
    CopyPlacedObject(self, other);
    self->contacts = contacts;
    self->bodyLink = bodyLink;
    self->parts = parts;
    self->partLink = partLink;
    self->updatedLink = updatedLink;
    self->handler = handler;
    self->attached = NULL;
    self->stateBits = 0;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_PART_LISTED) | (listed << COLLIDER_FLAG_PART_LISTED_BIT);
    SetColliderPartListed(self, 1);
    // Rebuild the meshes and plane trees from the other's into this collider's own storage.
    if (self->meshCopy.vertCount) CopyMeshTransformed(&other->meshCopy, 0, &self->meshCopy);
    if (self->tree.nodes) CloneTreeNodes(&other->meshCopy, &other->tree, &self->meshCopy, &self->tree);
    if (self->mesh2Copy.vertCount) CopyMeshTransformed(&other->mesh2Copy, 0, &self->mesh2Copy);
    if (self->tree2.nodes) CloneTreeNodes(&other->mesh2Copy, &other->tree2, &self->mesh2Copy, &self->tree2);
    self->touching = NULL;
    self->colliderFlags |= COLLIDER_FLAG_COPIED;
}

// Limits the vector in by an anchor (AnchorMode), like ConstrainVectorByAnchor but with the axis
// turned into the world by the parent's frame when there is a parent. Writes the result to out
// (or a scratch vector) and what was taken off to rem if given.
void ConstrainVectorByParentAnchor(Collider* self, VectorConstraint* c, Vec4* in, Vec4* out, Vec4* rem)
{
    Vec4 axis;
    Vec4 scratch;
    if (out == NULL) {
        out = &scratch;
    }
    switch (c->kind) {
    // Free: the vector as it is.
    case ANCHOR_FREE:
        if (out != in) {
            *out = *in;
        }
        break;
    // Along the axis only (the axis turned with the parent).
    case ANCHOR_ON_AXIS: {
        Vec4* a;
        PlacedObject* parent = (PlacedObject*)self->parent;
        if (parent != NULL) {
            Vu0::Q(axis) = Vu0::Rotate(parent->worldRot, Vu0::Q(c->axis));
            a = &axis;
        } else {
            a = &c->axis;
        }
        Vu0::Q(*out) = Vu0::MulX(Vu0::Q(*a), Vu0::Dot(Vu0::Q(*in), Vu0::Q(*a)));
        break;
    }
    // Everything but the part along the axis.
    case ANCHOR_OFF_AXIS: {
        Vec4* a;
        PlacedObject* parent = (PlacedObject*)self->parent;
        if (parent != NULL) {
            Vu0::Q(axis) = Vu0::Rotate(parent->worldRot, Vu0::Q(c->axis));
            a = &axis;
        } else {
            a = &c->axis;
        }
        Vu0::Q(*out) = Vu0::Sub(Vu0::Q(*in), Vu0::MulX(Vu0::Q(*a), Vu0::Dot(Vu0::Q(*in), Vu0::Q(*a))));
        break;
    }
    // Fixed: nothing.
    case ANCHOR_LOCKED:
        Vu0::Q(*out) = Vu0::Zero();
        break;
    }
    if (rem != NULL) {
        Vu0::Q(*rem) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(*out));
    }
}

// Limits the vector in by the anchor's mode (AnchorMode): kept, its part along the axis removed,
// only that part kept, or zero. The result goes in out (or a scratch vector) and what was removed
// in rem if given.
void ConstrainVectorByAnchor(VectorConstraint* c, Vec4* in, Vec4* out, Vec4* rem)
{
    Vec4 scratch;
    if (out == NULL) {
        out = &scratch;
    }
    switch (c->kind) {
    case ANCHOR_FREE:
        if (out != in) {
            *out = *in;
        }
        break;
    case ANCHOR_ON_AXIS:
        Vu0::Q(*out) = Vu0::MulX(Vu0::Q(c->axis), Vu0::Dot(Vu0::Q(*in), Vu0::Q(c->axis)));
        break;
    case ANCHOR_OFF_AXIS:
        Vu0::Q(*out) = Vu0::Sub(Vu0::Q(*in), Vu0::MulX(Vu0::Q(c->axis), Vu0::Dot(Vu0::Q(*in), Vu0::Q(c->axis))));
        break;
    case ANCHOR_LOCKED:
        Vu0::Q(*out) = Vu0::Zero();
        break;
    }
    if (rem != NULL) {
        Vu0::Q(*rem) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(*out));
    }
}

// Calls ConstrainVectorByAnchor with the arguments passed as untyped pointers (rem as a number),
// for the class tables.
void ConstrainColliderVector(void* self, void* constraint, void* in, void* out, s32 rem)
{
    ConstrainVectorByAnchor((VectorConstraint*)constraint, (Vec4*)in, (Vec4*)out, (Vec4*)(s32)rem);
}

// Puts the node at the head of the collider's attached list and resets the root's rest count.
void AddColliderAttachment(Collider* self, ColliderAttachment* node)
{
    node->next = self->attached;
    self->attached = node;
    ResetRootRestFrames(self);
}

// Removes the node from the collider's attached list, if it is on it, and resets the root's
// rest count.
void RemoveColliderAttachment(Collider* self, ColliderAttachment* node)
{
    ColliderAttachment** link = &self->attached;
    if (*link == NULL) {
        goto done;
    }
    if (self->attached == node) {
        self->attached = node->next;
    } else {
        ColliderAttachment* prev;
        for (;;) {
            prev = *link;
            ColliderAttachment* next = prev->next;
            link = &prev->next;
            if (next == NULL) {
                goto done;
            }
            if (next == node) {
                break;
            }
        }
        prev->next = node->next;
    }
    node->next = NULL;
done:
    ResetRootRestFrames(self);
}

// The rows of m, each turned by r, returned by value in the named result out: each row goes to
// the result as soon as it is made.
static inline Mat3 RotateRowsBy(const Mat3& r, const Mat3& m) return out
{
    Mat3 t;
    Vu0::Q(t.r[0]) = Vu0::RotateUntied(r, Vu0::Vec::Of(m.r[0])).q;
    out.r[0] = t.r[0];
    Vu0::Q(t.r[1]) = Vu0::RotateUntied(r, Vu0::Vec::Of(m.r[1])).q;
    out.r[1] = t.r[1];
    Vu0::Q(t.r[2]) = Vu0::RotateUntied(r, Vu0::Vec::Of(m.r[2])).q;
    out.r[2] = t.r[2];
}

// Reacts to a collider touching a liquid volume: measures the penetration depth, then adds a push
// against gravity, a drag-like pull of its velocity toward the liquid's flow and a damping of its
// spin toward none, a torque that tilts the collider onto the surface normal, and spawns surface
// contact effects or stops its sound.
void ApplyColliderLiquidContact(Collider* self, LiquidVolume* other, f32 dt)
{
    Vec4 flowVelocity;
    Vec4 flowSpin;          // the liquid's spin there (GetLiquidFlowAtPoint), not used here
    Vec4 force;
    Vec4 spin;
    Vec4 point;
    Vec4 normal;
    f32 gains[3];
    f32 depth = MeasureLiquidImmersion(other, (TurningCollider*)self, &point, &normal);
    if (depth < 0.0001f) {
        return;
    }
    // On an oscillating surface, take the normal from the surface's displaced shape.
    if (other->oscillatorPart != NULL) {
        Vec4 axes[3];  // the oscillator reads three offsets: the pair and the normal itself
        axes[2] = normal;
        BuildPerpendicularPair(&axes[2], &axes[0], &g_unitXVector, &g_unitZVector);
        ComputeOscillatorDisplacement(other->oscillatorPart->owner, 50.0f, &point, &axes[0], NULL, &axes[0], NULL);
        Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(axes[0]), Vu0::Q(axes[1])), Vu0::Q(g_unitZVector)));
    }
    // Buoyancy: a push against gravity in proportion to the depth (none when gravity is off).
    f32 push;
    if ((self->colliderFlags & COLLIDER_FLAG_GRAVITY_OFF) == 0) {
        push = self->pushFactor * other->pushFactor;
    } else {
        push = 0.0f;
    }
    f32 drag = self->dragFactor * other->dragFactor;
    if (push != 0.0f) {
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-push * depth));
        ConstrainColliderVector(self, &self->linearAnchor, &force, &force, 0);
        AddColliderForce(self, &force);
    }
    if (drag != 0.0f) {
        Vec4 along;
        Vec4 across;
        Vec4 alongTarget;
        Vec4 acrossTarget;
        Vec4 spinAlong;
        Vec4 spinAcross;
        Vec4 spinAlongTarget;
        Vec4 spinAcrossTarget;
        // Drag: pull the velocity toward the liquid's flow at the collider, across and along
        // the normal with separate gains, then damp the spin toward none the same way.
        GetLiquidFlowAtPoint(other, &self->worldPos, &flowVelocity, &flowSpin);
        Vu0::Q(force) = Vu0::Sub(Vu0::Q(flowVelocity), Vu0::Q(self->velocity));
        f32 dot = SplitVectorAlongAxis(&force, &normal, &along, &across);
        f32 scale = 1.0f;
        if (depth != 1.0f && !(0.0f < dot)) {
            scale = depth * 0.5f + 0.5f;
        }
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_colliderPositionGains[i] * scale * drag;
        }
        Vu0::Q(alongTarget) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(along));
        SteerColliderTowardPosition(self, NULL, NULL, &alongTarget, gains, dt);
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_colliderPositionGains[i] * depth * drag;
        }
        Vu0::Q(acrossTarget) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(across));
        SteerColliderTowardPosition(self, NULL, NULL, &acrossTarget, gains, dt);
        Vu0::Q(spin) = Vu0::Sub(Vu0::Q(g_zeroVector), Vu0::Q(self->angularVelocity));
        SplitVectorAlongAxis(&spin, &normal, &spinAlong, &spinAcross);
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_colliderRotationGains[i] * depth * drag;
        }
        Vu0::Q(spinAlongTarget) = Vu0::Add(Vu0::Q(self->angularVelocity), Vu0::Q(spinAlong));
        SteerColliderTowardRotation(self, NULL, NULL, &spinAlongTarget, gains, dt);
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_colliderRotationGains[i] * drag;
        }
        Vu0::Q(spinAcrossTarget) = Vu0::Add(Vu0::Q(self->angularVelocity), Vu0::Q(spinAcross));
        SteerColliderTowardRotation(self, NULL, NULL, &spinAcrossTarget, gains, dt);
    }
    // Tilt the collider so that its across pose stands on the surface normal.
    if (push != 0.0f) {
        Mat3 m = self->initialRot;
        Mat3 r;
        Vec4 axis;
        Vec4 torque;
        self->desc03()->applyFrameOffsetToPose(self, &m, NULL);
        BuildShortestArcRotation(&g_unitZVector, &normal, &r);
        m = RotateRowsBy(r, m);
        f32 angle = Arccosine(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(self->worldRot.r[2]), Vu0::Vec::Of(m.r[2]))));
        Vu0::Set(axis, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(self->worldRot.r[2]), Vu0::Q(m.r[2])), Vu0::Q(g_unitXVector)));
        Vu0::Q(torque) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(angle * (push * 3.0f) * depth));
        AddColliderTorque(self, &torque);
    }
    // Splashes while partly under a near-horizontal surface; otherwise silence a switched
    // collider's sound.
    if (0.0f < depth && depth < 1.0f && 0.9f < normal.z) {
        SpawnSurfaceContactEffects((BaseObject*)self, other, &flowVelocity, dt, &point, 0.1f, ((self->boundsMax.x - self->boundsMin.x) + (self->boundsMax.y - self->boundsMin.y)) * 0.25f);
    } else if (self->desc->flags & CLASS_FLAG_SWITCHED_COLLIDER) {
        StopSoundRecord(((SwitchedCollider*)self)->playingSound, 0);
    }
}

// Empty: this collider takes no part in an attachment's step.
void IgnoreColliderAttachmentStep(Collider* self, ColliderAttachment* node, f32 dt)
{
}

// The collider class's load method, at level load: reads the mesh and its face tree, mass, inertia and
// offset, the groups and face references, a second mesh with its tree, then the placed object's
// own part; lists the collider as a part and, for a body, adds its contact pair flags.
void LoadCollider(Collider* self, BufferedStream* in)
{
    s32 i;
    s32 j;
    CollisionRefPair* pair;
    // The first mesh and its face tree, used as loaded when the stream says it needs no copy.
    u8 shared = ReadBufferedU8(in) & 1;
    self->flags = (self->flags & ~PLACED_FLAG_MESH_SHARED) | ((u64)shared << PLACED_FLAG_MESH_SHARED_BIT);
    ReadMeshFromStream(in, &self->mesh);
    self->outerRadius = self->mesh.radius;
    self->sphereRadius = self->mesh.radius;
    if (self->flags & PLACED_FLAG_MESH_SHARED) {
        self->meshCopy = self->mesh;
    } else {
        CopyMeshTransformed(&self->mesh, 0, &self->meshCopy);
    }
    ReadFaceTree(in, &self->meshCopy, &self->tree);
    // Mass properties.
    self->mass = ReadBufferedFloat(in);
    ReadBufferedRotation3(in, &self->inertia);
    ReadBufferedVector3(in, &self->offset);
    ComputeColliderInverseInertia(self, 1.0f);
    // The groups, the node groups, the face references and, with references, where each face's
    // references start.
    i = 0;
    self->groupCount = ReadBufferedU16(in);
    self->groups = (CollisionRefPair*)AllocateFrontMemory(self->groupCount * sizeof(CollisionRefPair));
    if (self->groupCount > 0) {
        do {
            pair = self->groups;
            pair += i++;
            pair->a = ReadBufferedS16(in);
            pair->b = ReadBufferedU16(in);
        } while (i < self->groupCount);
    }
    s32 nodeGroupCount = ReadBufferedU32(in);
    self->nodeGroups = (s32*)AllocateFrontMemory(nodeGroupCount * sizeof(s32));
    for (j = 0; j < nodeGroupCount; j++) {
        self->nodeGroups[j] = ReadBufferedS16(in);
    }
    self->refCount = ReadBufferedU32(in);
    i = 0;
    self->refs = (CollisionRefPair*)AllocateFrontMemory(self->refCount * sizeof(CollisionRefPair));
    while (i < self->refCount) {
        pair = self->refs;
        pair += i++;
        pair->a = ReadBufferedS16(in);
        pair->b = ReadBufferedS16(in);
    }
    if (self->refCount > 0) {
        self->faceStarts = (s32*)AllocateFrontMemory((self->meshCopy.faceCount + 1) * sizeof(s32));
        for (j = 0; j <= self->meshCopy.faceCount; j++) {
            self->faceStarts[j] = ReadBufferedS16(in);
        }
    }
    // The second mesh and its face tree, then the placed object's own part.
    ReadMeshFromStream(in, &self->mesh2);
    if (self->flags & PLACED_FLAG_MESH_SHARED) {
        self->mesh2Copy = self->mesh2;
    } else {
        CopyMeshTransformed(&self->mesh2, 0, &self->mesh2Copy);
    }
    ReadFaceTree(in, &self->mesh2Copy, &self->tree2);
    LoadPlacedObject(self, in);
    SetColliderPartListed(self, 1);
    self->desc03()->savePreviousPosition(self);
    if (self->parent == NULL) {
        self->desc03()->updateBounds(self);
        InitContactPairFlags(self->world, self);
    }
}

// Property load (a collider's radius): sets the bounding sphere's radius and COLLIDER_FLAG_SPHERE,
// so that IsPointInsideCollider accepts any point within it.
void SetColliderOverrideRadius(Collider* self, f32 radius)
{
    self->colliderFlags |= COLLIDER_FLAG_SPHERE;
    self->sphereRadius = radius;
}

// Property load: locks both anchors (ANCHOR_LOCKED) and leaves their axes as they are.
void ResetColliderAnchors(void* self)
{
    SetColliderAnchors((Collider*)self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Gives the mode and the axis of anchor preset index (g_anchorPresets, eight of them).
void GetAnchorPreset(s32 index, s32* mode, Vec4* axis)
{
    *mode = g_anchorPresets[index].value;
    *axis = *g_anchorPresets[index].quad;
}

// Property setter and load: gives the linear anchor (the first) preset index: its mode, and its
// axis turned by the collider's rotation; the angular anchor stays.
void SetColliderLinearAnchorPreset(Collider* self, s32 index)
{
    Vec4 axis;
    Vec4 presetAxis;
    s32 mode;
    GetAnchorPreset(index, &mode, &presetAxis);
    Vu0::Q(axis) = Vu0::Rotate(self->rot, Vu0::Q(presetAxis));
    SetColliderAnchors(self, mode, &axis, self->angularAnchorMode, &self->angularAnchor);
}

// Property setter and load: gives the angular anchor (the second) preset index: its mode, and
// its axis turned by the collider's rotation; the linear anchor stays.
void SetColliderAngularAnchorPreset(Collider* self, s32 index)
{
    Vec4 axis;
    Vec4 presetAxis;
    s32 mode;
    GetAnchorPreset(index, &mode, &presetAxis);
    Vu0::Q(axis) = Vu0::Rotate(self->rot, Vu0::Q(presetAxis));
    SetColliderAnchors(self, self->linearAnchorMode, &self->linearAnchor, mode, &axis);
}

// Property load: stores the low 4 bits of value as the collider's camera class (bits 32 to 35 of
// the collider flags); IsCameraObstacle takes a collider of class 1 as an obstacle.
void SetColliderCameraClass(Collider* self, u32 value) { self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_CAMERA_CLASS_MASK) | ((u64)(value & 0xF) << COLLIDER_FLAG_CAMERA_CLASS_SHIFT); }

// Property setter and load: stores the low bit of value in COLLIDER_FLAG_IGNORES_LOCKED, with
// which TestCollidersIgnoreContact makes the collider ignore tree-locked bodies.
void SetColliderIgnoresLocked(Collider* self, u32 value) { self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_IGNORES_LOCKED) | ((u64)(value & 1) << COLLIDER_FLAG_IGNORES_LOCKED_BIT); }

// Property load: stores the low bit of flag in COLLIDER_FLAG_BIT48, a bit no code reads.
void SetColliderFlagBit48(Collider* self, s32 flag)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_BIT48) | ((u64)(flag & 1) << COLLIDER_FLAG_BIT48_BIT);
}

// Property setter and load: the surface kind each contact end of the collider reports
// (CreatePooledContact).
void SetColliderSurfaceKind(Collider* self, u8 kind) { self->surfaceKind = kind; }

// Stores the low 4 bits of value as the collider's ledge class (bits 36 to 39 of the collider
// flags); the script built-in SetScriptColliderLedgeClass calls it.
void SetColliderLedgeClass(Collider* self, u32 value) { self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LEDGE_CLASS_MASK) | ((u64)(value & 0xF) << COLLIDER_FLAG_LEDGE_CLASS_SHIFT); }

// Sends a notification to the collider (SendObjectNotification), then to the notification
// method of every other object attached to it.
void SendColliderNotification(Collider* self, s32 kind, void* data)
{
    SendObjectNotification(self, kind, data);
    ColliderAttachment* node = self->attached;
    while (node != NULL) {
        ColliderAttachment* next = node->next;
        Collider* owner = node->owner;
        if (owner != self) {
            void (*notify)(BaseObject*, s32, void*) = owner->desc->handleNotification;
            if (notify != NULL) {
                notify(owner, kind, data);
            }
        }
        node = next;
    }
}

// The least z a floor contact's point can have before FindColliderFloorContact finds one.
#define FLOOR_SEARCH_START_Z F32_MAX   // FLT_MAX
// The z component a contact's normal (pointing away from end 0) needs to count as floor.
#define FLOOR_NORMAL_MIN_Z 0.7f

// Gives back the contact of the collider (only those with the part key, when given) that best
// looks like a floor under it: its normal points up from the collider's own end (z above 0.7, or
// below -0.7 when the collider is end 1), and the collider's point of it lies lowest. *ownEnd
// (when asked) gets which end is the collider's.
void* FindColliderFloorContact(void* self, s32 key, s32* ownEnd)
{
    ContactRow* row = ((Collider*)self)->contacts->head;
    BodyContact* best = NULL;
    s32 bestEnd = 0;
    f32 lowestZ = FLOOR_SEARCH_START_Z;
    while (row) {
        ContactRow* nextRow = row->next;
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 end = contact->end[0].body != self;
            if (key != 0) {
                if ((s32)contact->end[end].part != key) {
                    continue;
                }
            }
            f32 z = contact->normal.z;
            if (!(end == 0 ? FLOOR_NORMAL_MIN_Z < z : z < -FLOOR_NORMAL_MIN_Z)) {
                continue;
            }
            z = contact->end[end].point.z;
            if (z < lowestZ) {
                lowestZ = z;
                bestEnd = end;
                best = contact;
            }
        }
        row = nextRow;
    }
    if (ownEnd != NULL) {
        *ownEnd = bestEnd;
    }
    return best;
}

// Property setter and load: stores the low bit of flag in COLLIDER_FLAG_GRAVITY_OFF; set, StepCollider adds
// no gravity to the body.
void SetColliderGravityDisabled(Collider* self, s32 flag)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_GRAVITY_OFF) | ((u64)(flag & 1) << COLLIDER_FLAG_GRAVITY_OFF_BIT);
}

// Property setter and load: stores COLLIDER_FLAG_BODY_UNTOUCHABLE and, when set, drops the body's
// contacts with the collider or any of its descendants (DropColliderContacts mode 1).
void SetColliderTreeContactsDropped(Collider* self, s32 value)
{
    u64 bit = (u64)(value & 1) << COLLIDER_FLAG_BODY_UNTOUCHABLE_BIT;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_BODY_UNTOUCHABLE) | bit;
    DropColliderContacts(self, value != 0);
}

// Property setter and load: stores COLLIDER_FLAG_PART_UNTOUCHABLE and, when set, drops the body's contacts
// with exactly this collider (DropColliderContacts mode 2).
void SetColliderContactsDropped(Collider* self, s32 value)
{
    u64 bit = (u64)(value & 1) << COLLIDER_FLAG_PART_UNTOUCHABLE_BIT;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_PART_UNTOUCHABLE) | bit;
    DropColliderContacts(self, value != 0 ? 2 : 0);
}

// Property setter and load: stores COLLIDER_FLAG_NO_SWEEP and, when set, drops the contacts of
// kind 8 or 9 the collider is end 0 of (DropColliderContacts mode 3).
void SetColliderKindContactsDropped(Collider* self, s32 value)
{
    u64 bit = (u64)(value & 1) << COLLIDER_FLAG_NO_SWEEP_BIT;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_NO_SWEEP) | bit;
    DropColliderContacts(self, value != 0 ? 3 : 0);
}

// Works out which collider handles this one's contacts: itself when its class has a contact method
// (computeContactValue, resolveContact, clampContactLimit or handleContact), otherwise its parent's
// handler (none for a body); then does the same for its collider children. Runs at set-up and on a
// change of parent.
void ResolveContactHandler(Collider* self)
{
    ListFrame frame;
    const ColliderDescriptor* desc = self->desc03();
    if (desc->handleContact != NULL || desc->computeContactValue != NULL || desc->resolveContact != NULL) {
        self->handler = self;
    } else if (desc->clampContactLimit != NULL) {
        self->handler = self;
    } else {
        Collider* parent = (Collider*)self->parent;
        if (parent != NULL) {
            self->handler = parent->handler;
        } else {
            self->handler = NULL;
        }
    }
    Collider* child = (Collider*)self->children.head;
    while (child != NULL) {
        if (child->desc->flags & CLASS_FLAG_COLLIDER) ResolveContactHandler(child);
        child = (Collider*)child->next;
    }
}

// Walks from part up through each contact handler and its parent until one whose class fills the
// method at slotOffset bytes into its descriptor (0x100 slot 60 ... 0x114 slot 65), and gives
// that handler; 0 if none does.
Collider* FindHandlerForSlot(Collider* part, s32 slotOffset)
{
    Collider* handler;
    while (part != NULL && (handler = part->handler) != NULL) {
        if (*(s32*)((u8*)handler->desc + slotOffset) != 0) return handler;
        part = (Collider*)handler->parent;
    }
    return NULL;
}

// Recomputes the anchor flags of a collider and, recursively, of its collider children:
// COLLIDER_FLAG_ANCHORS_LOCKED when both anchors are ANCHOR_LOCKED, COLLIDER_FLAG_LOCKED_TO_BODY when that holds all the
// way up to the body, COLLIDER_FLAG_TREE_LOCKED when it holds for it and all of its children. A body whose
// COLLIDER_FLAG_TREE_LOCKED changes refreshes its contact pair flags.
void UpdateAnchorModeFlags(Collider* self)
{
    ListFrame frame;
    s32 locked = 0;
    if (self->linearAnchorMode == ANCHOR_LOCKED) {
        locked = (self->angularAnchorMode == ANCHOR_LOCKED);
    }
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_ANCHORS_LOCKED) | ((u64)locked << COLLIDER_FLAG_ANCHORS_LOCKED_BIT);
    s32 treeLocked = locked & 1;
    s32 lockedToBody = 0;
    if (self->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) {
        if (self->parent == NULL || (((Collider*)self->parent)->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) != 0) lockedToBody = 1;
    }
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LOCKED_TO_BODY) | ((u64)lockedToBody << COLLIDER_FLAG_LOCKED_TO_BODY_BIT);
    // Locked here and in every collider child below.
    Collider* child = (Collider*)self->children.head;
    while (child != NULL) {
        if (child->desc->flags & CLASS_FLAG_COLLIDER) {
            UpdateAnchorModeFlags(child);
            if ((child->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) == 0) treeLocked = 0;
        }
        child = (Collider*)child->next;
    }
    u64 wasTreeLocked = (self->colliderFlags >> COLLIDER_FLAG_TREE_LOCKED_BIT) & 1;
    if (wasTreeLocked != (u64)treeLocked) {
        self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_TREE_LOCKED) | ((u64)(treeLocked & 1) << COLLIDER_FLAG_TREE_LOCKED_BIT);
        if (self->parent == NULL && self->root != NULL) {
            InitContactPairFlags(self->world, self);
        }
    }
}

// Property getter: adds to a script list each object touching this collider (without repeats);
// gives 1 when all fit and 0 when appending fails.
s32 CollectContactingPartsToScriptList(Collider* self, void* list)
{
    Collider* body = self->root03();
    for (ContactRow* row = body->contacts->head; row != NULL; row = row->next) {
        for (BodyContact* contact = row->head; contact != NULL; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (contact->end[ownEnd].part == self) {
                void* other = contact->end[1 - ownEnd].part;
                if (ScriptListContainsValue((ScriptValueFilter*)list, &other) == 0) {
                    if (AppendPropertyToScriptList((ScriptListBuilder*)list, &other) == 0) return 0;
                }
            }
        }
    }
    return 1;
}

// Gives back the count and an array (in back memory) of the distinct objects in contact with this
// collider or its descendants.
s32 CollectContactingParts(Collider* obj, s32* outCount, void*** outArr)
{
    Collider* body = obj->root03();
    ContactRow* row;
    BodyContact* contact;
    s32 count = 0;
    // Count the contacts at the collider or its descendants to size the array...
    for (row = body->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (IsObjectDescendantOf(contact->end[ownEnd].part, obj))
                count++;
        }
    }
    void** parts = (void**)AllocateBackMemory(count * sizeof(void*));
    void** end = parts;
    // ...then fill it with the parts at their far ends, each once.
    for (row = body->contacts->head; row; row = row->next) {
        for (BodyContact* c = row->head; c; c = c->next) {
            s32 ownEnd = c->end[0].body != body;
            if (IsObjectDescendantOf(c->end[ownEnd].part, obj)) {
                void* other = c->end[1 - ownEnd].part;
                void** seen;
                for (seen = parts; seen < end; seen++)
                    if (*seen == other) break;
                if (!(seen < end)) {
                    *end = other;
                    end++;
                }
            }
        }
    }
    *outArr = parts;
    s32 n = end - parts;
    *outCount = n;
    return n;
}

// Whether obj is on the touching list that starts at node.
s32 IsInTouchingList(TouchedObjectLink* node, Collider* obj)
{
    while (node != NULL) {
        if (node->obj == obj) return 1;
        node = node->next;
    }
    return 0;
}

// Compares the collider's touching list with the contacts it has now and fires its script events:
// 6 for each object newly touching, 7 for each one no longer touching; then rebuilds the touching
// list from the contacts.
void UpdateTouchingParts(Collider* self)
{
    Collider* body = self->root03();
    ContactRow* row;
    BodyContact* contact;
    TouchedObjectLink* link;
    TouchedObjectLink* last;
    Collider* other;
    void* args;
    // Event 6 for each object touching now that was not on the list.
    for (row = body->contacts->head; row != NULL; row = row->next) {
        for (contact = row->head; contact != NULL; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (contact->end[ownEnd].part == self) {
                other = contact->end[1 - ownEnd].part;
                if (!IsInTouchingList(self->touching, other)) {
                    args = &other;
                    TriggerScriptEvent(self, SCRIPT_EVENT_TOUCH_START, 1, &args);
                }
            }
        }
    }
    // Event 7 for each listed object no longer touching.
    for (link = self->touching; link != NULL; link = link->next) {
        s32 found = 0;
        for (row = body->contacts->head; row != NULL && !found; row = row->next) {
            for (contact = row->head; contact != NULL && !found; contact = contact->next) {
                s32 ownEnd = contact->end[0].body != body;
                if (contact->end[ownEnd].part == self) {
                    other = contact->end[1 - ownEnd].part;
                    if (other == link->obj) found = 1;
                }
            }
        }
        if (!found) {
            args = link;
            TriggerScriptEvent(self, SCRIPT_EVENT_TOUCH_END, 1, &args);
        }
    }
    // Rebuild the list from the contacts, in their order.
    FreeTouchNodes(self->world, self->touching);
    self->touching = NULL;
    for (row = body->contacts->head; row != NULL; row = row->next) {
        for (contact = row->head; contact != NULL; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (contact->end[ownEnd].part == self) {
                other = contact->end[1 - ownEnd].part;
                TouchedObjectLink* added = AllocateTouchNode(self->world);
                added->obj = other;
                if (self->touching != NULL) last->next = added; else self->touching = added;
                last = added;
            }
        }
    }
}

// The hit preparation: asked to fill in the hit a contacted part of it deals, a plain collider
// deals none (0), and the caller asks its parent next.
s32 PrepareColliderHit(Collider* self, void* source, HitRequest* offer)
{
    return 0;
}

// Sets up a deforming mesh's motion (hook) once: a zeroed velocity and acceleration per vertex,
// and the three corners of each face gathered from the edges that bound it, then wound to turn
// about the face's normal. CopyColliderMeshesInFrame calls it.
void InitColliderMeshMotion(Collider* self)
{
    Vec4 edge1;
    Vec4 edge2;
    Vec4 normal;
    if (self->hook != NULL) {
        return;
    }
    PushBackMemoryMark();
    MeshMotion* motion = (MeshMotion*)AllocateFrontMemory(sizeof(MeshMotion));
    self->hook = motion;
    motion->velocity = (Vec4*)AllocateZeroedFrontMemory(self->meshCopy.vertCount * sizeof(Vec4));
    motion->accel = (Vec4*)AllocateZeroedFrontMemory(self->meshCopy.vertCount * sizeof(Vec4));
    motion->tris = (MeshMotion::Tri*)AllocateZeroedFrontMemory(self->meshCopy.faceCount * sizeof(MeshMotion::Tri));
    s32* cornerCounts = (s32*)AllocateZeroedBackMemory(self->meshCopy.faceCount * sizeof(s32));
    MeshMotion::Tri* tri;
    s32 f;
    // Gather each face's three corners from the edges that bound it.
    for (s32 i = 0; i < self->meshCopy.edgeCount; i++) {
        MeshEdge* edge = &self->meshCopy.edges[i];
        for (s32 side = 0; side < 2; side++) {
            f = edge->face[side];
            tri = &motion->tris[f];
            for (s32 k = 0; k < 2; k++) {
                s32 vertex = edge->v[k];
                s32 m;
                for (m = 0; m < cornerCounts[f]; m++) {
                    if (vertex == tri->i[m]) {
                        break;
                    }
                }
                if (m >= cornerCounts[f] && m < 3) {
                    tri->i[cornerCounts[f]] = vertex;
                    cornerCounts[f]++;
                }
            }
        }
    }
    // Wind each triangle so that its corners turn about the face's normal.
    Vec4* verts = (Vec4*)self->mesh.verts;
    for (f = 0; f < self->meshCopy.faceCount; f++) {
        tri = &motion->tris[f];
        MeshFace* face = &((MeshFace*)self->mesh.faces)[f];
        Vu0::Q(edge1) = Vu0::Sub(Vu0::Q(verts[tri->i[1]]), Vu0::Q(verts[tri->i[0]]));
        Vu0::Q(edge2) = Vu0::Sub(Vu0::Q(verts[tri->i[2]]), Vu0::Q(verts[tri->i[0]]));
        Vu0::Q(normal) = Vu0::Cross(Vu0::Q(edge1), Vu0::Q(edge2));
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(face->normal))) < 0.0f) {
            s32 swap = tri->i[1];
            tri->i[1] = tri->i[2];
            tri->i[2] = swap;
        }
    }
    PopBackMemoryMark();
}

// Moves the vertices of a deforming mesh (hook) over dt: each vertex by
// p += v dt + a dt^2 / 2 and its velocity by v += a dt; then recomputes the bounding radius
// and every face's normal and plane distance. MoveCollider calls it.
void AdvanceColliderMeshMotion(Collider* self, f32 dt)
{
    Vec4 edge1, edge2;
    Vec4* verts = self->mesh.verts;
    Vec4* vel = self->hook->velocity;
    Vec4* acc = self->hook->accel;
    f32 farthestSq = 0.0f;
    // Advance each vertex and keep the farthest from the center for the radius.
    for (s32 i = 0; i < self->mesh.vertCount; i++) {
        u128 p = Vu0::Q(verts[i]);
        u128 t = Vu0::Scalar(dt);
        u128 v = Vu0::Q(vel[i]);
        u128 halfTSq = Vu0::Scalar(dt * (dt * 0.5f));
        u128 a = Vu0::Q(acc[i]);
        Vu0::Q(verts[i]) = Vu0::MulAddX2(p, v, t, a, halfTSq);
        u128 velocity = Vu0::Q(vel[i]);
        u128 step = Vu0::Scalar(dt);
        u128 accel = Vu0::Q(acc[i]);
        Vu0::Q(vel[i]) = Vu0::MulAddX(velocity, accel, step);
        f32 distSq = Vu0::ToFloat(Vu0::Dot(Vu0::Q(verts[i]), Vu0::Q(verts[i])));
        if (farthestSq < distSq) {
            farthestSq = distSq;
        }
    }
    self->sphereRadius = Fpu::Sqrt(farthestSq);
    // Each face's unit normal from its corners, and its plane's distance through its reference vertex.
    MeshFace* faces = self->mesh.faces;
    MeshMotion::Tri* tri = self->hook->tris;
    for (s32 i = 0; i < self->mesh.faceCount; i++) {
        MeshFace* face = &faces[i];
        Vu0::Q(edge1) = Vu0::Sub(Vu0::Q(verts[tri[i].i[1]]), Vu0::Q(verts[tri[i].i[0]]));
        Vu0::Q(edge2) = Vu0::Sub(Vu0::Q(verts[tri[i].i[2]]), Vu0::Q(verts[tri[i].i[0]]));
        // The normal is stored, then normalized in place.
        Vu0::Q(face->normal) = Vu0::Cross(Vu0::Q(edge1), Vu0::Q(edge2));
        Vu0::Q(face->normal) = Vu0::DivX(Vu0::Q(face->normal), Vu0::Sqrt(Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(face->normal))));
        *(u32*)&face->dist = Vu0::ToBits(Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(verts[face->ref])));
    }
}

// The collider class's mover (move), its motion: advances a deforming mesh first, then moves
// the placed object over dt.
void MoveCollider(Collider* self, f32 dt, s32 flag)
{
    if (self->hook != NULL) {
        AdvanceColliderMeshMotion(self, dt);
    }
    MovePlacedObject(self, dt, flag);
}

// Contact kinds (BodyContact::kind) the group solve treats apart: a two-sided contact holds both
// ways (its solver item enters the active list at once), a bounded one pushes no more than its
// limit.
#define CONTACT_KIND_TWO_SIDED 11
#define CONTACT_KIND_BOUNDED 12

// The passes of SolveColliderGroupContacts (its flags). UpdateWorld runs ProcessColliderGroups
// twice a frame: SOLVE_HALF_STEP before the objects' updates (it also steps the bodies), then
// SOLVE_DEPTH | SOLVE_VELOCITY after them.
#define SOLVE_HALF_STEP 1   // the half-step integration's solve; stores each contact's push
#define SOLVE_VELOCITY 2    // the velocity solve; stores each contact's impulse
#define SOLVE_DEPTH 4       // the position correction of the contacts' depths
// Added to a pass's flags when a contact's solver item along its normal is handed to the contact
// handlers (ColliderDescriptor::clampContactLimit; the friction items get 0x10).
#define SOLVE_ITEM_NORMAL 8

// Knocks the collider (HandleObjectEvent): makes a bounded contact at the event's position whose
// far end moves at the event's velocity, pushing along the difference between that velocity and
// the collider's own there (up when they agree), at most strength; solves it as a velocity pass
// for the collider's body alone (SolveColliderGroupContacts) and frees it.
void ApplyColliderImpulseEvent(Collider* self, f32 strength, Vec4* position, Vec4* velocity)
{
    Vec4 ownVelocity;
    Vec4 dir;
    BodyContact* contact;
    Collider* group[1];
    ComputeObjectMotionInFrame(self, NULL, position, &ownVelocity, NULL, NULL, NULL);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(*velocity), Vu0::Q(ownVelocity)), Vu0::Q(g_unitZVector)));
    contact = NULL;
    CreatePooledContact(self, NULL, position, &dir, 0.0f, CONTACT_KIND_BOUNDED, NULL, NULL, &contact);
    contact->end[1].velocity = *velocity;
    contact->bounce = 0.0f;
    contact->friction = 1.0f;
    contact->limit = strength;
    NotifyContactEnds(self->world, 1, &contact);
    group[0] = (Collider*)self->root;
    SolveColliderGroupContacts(self->world, 1, group, 1, &contact, 0.0f, SOLVE_VELOCITY);
    FreePooledContactChain(self->world, contact);
}

// Works out the launch velocity that carries the collider to target under its own gravity,
// peaking rise above the higher of its height and the target's: z so that it climbs to the peak
// (v^2 = -2 g h), the flight time as the later root of the height equation
// g/2 t^2 + vz t + (z0 - z1) = 0, and x and y as the horizontal distance over that time.
void ComputeColliderJumpVelocity(Collider* self, f32* target, f32* velocity, f32 rise)
{
    f32 times[4];
    f32 peakBase = target[2] >? self->worldPos.z;
    velocity[2] = Fpu::Sqrt(self->gravity.z * ((peakBase + rise - self->worldPos.z) * -2.0f));
    SolveQuadratic(self->gravity.z * 0.5f, velocity[2], self->worldPos.z - target[2], times);
    f32 dx = target[0] - self->worldPos.x;
    f32 firstTime = times[0];
    f32 secondTime = times[1];
    f32 flightTime = secondTime >? firstTime;
    velocity[0] = dx / flightTime;
    velocity[1] = (target[1] - self->worldPos.y) / flightTime;
}

// The collider class's object-event handler (its overrides call it as their base): a knock (OBJECT_EVENT_FLAG_KNOCK) pushes the collider with
// the event's strength at its position and velocity; gives whether the event had any flags.
s32 HandleObjectEvent(Collider* self, ObjectEvent* ev)
{
    if (ev->eventFlags & OBJECT_EVENT_FLAG_KNOCK) {
        ApplyColliderImpulseEvent(self, ev->strength, &ev->pos, &ev->velocity);
    }
    return ev->eventFlags != 0;
}

// Rebuilds this collider's meshes from another's: src's mesh (with extra more vertices) moved by
// src's position and rotation, then into this collider's world frame; takes its bounding radius
// from src's farthest vertex, copies both face trees and sets up the mesh's motion
// (InitColliderMeshMotion).
void CopyColliderMeshesInFrame(Collider* self, Collider* src, s32 extra)
{
    Vec4 frame[4];
    CollisionMesh mesh;
    BuildMatrixFromRotationAndTranslation(&src->pos, &src->rot, (Mat4A*)frame);
    f32 farthestSq = 0.0f;
    for (s32 i = 0; i < src->mesh.vertCount; i++) {
        Vec4* vert = &src->mesh.verts[i];
        f32 distSq = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*vert), Vu0::Q(*vert)));
        if (farthestSq < distSq) {
            farthestSq = distSq;
        }
    }
    self->sphereRadius = Fpu::Sqrt(farthestSq);
    mesh = src->mesh;
    mesh.vertCount += extra;
    CopyMeshTransformed(&mesh, (s32)frame, &self->mesh);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, (Mat4A*)frame);
    CopyMeshTransformed(&self->mesh, (s32)frame, &self->meshCopy);
    self->stateBits = 0;
    CloneTreeNodes(&src->meshCopy, &src->tree, &self->meshCopy, &self->tree);
    CloneTreeNodes(&src->mesh2Copy, &src->tree2, &self->mesh2Copy, &self->tree2);
    InitColliderMeshMotion(self);
}

// Collider::partMode values ExtractContactsByPartMode acts on (0: look at the parent instead).
#define PART_MODE_COPY 1   // keep the contact and hand out a copy of it
#define PART_MODE_DROP 3   // free the contact
#define PART_MODE_MOVE 4   // take the contact out and hand it out

// For a body, goes through its contacts by the part at their far end (or that part's nearest
// ancestor with a part mode): PART_MODE_COPY copies the contact to *out, PART_MODE_MOVE moves it
// there, PART_MODE_DROP frees it.
void ExtractContactsByPartMode(Collider* self, BodyContact** out)
{
    BodyContact* dropped = NULL;
    if (self->root != self) {
        return;
    }
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        BodyContact** at = &row->head;
        BodyContact* contact;
        while ((contact = *at) != NULL) {
            // The part at the far end, or its nearest ancestor with a part mode.
            s32 ownEnd = (contact->end[0].body != self);
            Collider* part = contact->end[1 - ownEnd].part;
            while (part && !part->partMode) part = (Collider*)part->parent;
            if (part) {
                switch (part->partMode) {
                case PART_MODE_COPY: {
                    BodyContact* copy = (BodyContact*)TakePoolSlot(&self->world->contactPool);
                    *copy = *contact;
                    copy->next = *out;
                    *out = copy;
                    break;
                }
                case PART_MODE_DROP:
                    *at = contact->next;
                    contact->next = dropped;
                    dropped = contact;
                    continue;
                case PART_MODE_MOVE:
                    *at = contact->next;
                    contact->next = *out;
                    *out = contact;
                    continue;
                }
            }
            at = &contact->next;
        }
        // The row's list may have a new head: pass it on through the row's link.
        *row->link = row->head;
    }
    FreePooledContactChain(self->world, dropped);
}

// Whether the point lies inside the collider: within its bounding sphere when it has an override
// radius (COLLIDER_FLAG_SPHERE), or inside its face tree.
s32 IsPointInsideCollider(Collider* self, Vec4* point)
{
    if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
        s32 inside = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*point), Vu0::Q(self->worldPos)))) < self->sphereRadius;
        if (inside) {
            return 1;
        }
    }
    if (self->tree.nodes != NULL && FindPlaneTreeNodeForPoint(point, self->tree.nodes) != 0) {
        return 1;
    }
    return 0;
}

// Property setter and load: stores the low bit of flag in COLLIDER_FLAG_SKIPS_TARGET_MEMO, which
// keeps the player's memo of places from recording a ground of this collider
// (RecordPlayerTargetMemo); GetColliderSkipsTargetMemo reads it back.
void SetColliderSkipsTargetMemo(Collider* self, u32 flag)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_SKIPS_TARGET_MEMO) | ((u64)(flag & 1) << COLLIDER_FLAG_SKIPS_TARGET_MEMO_BIT);
}

// Property getter: gives COLLIDER_FLAG_SKIPS_TARGET_MEMO of the collider through out.
void GetColliderSkipsTargetMemo(Collider* self, u32* out)
{
    *out = (u32)(self->colliderFlags >> COLLIDER_FLAG_SKIPS_TARGET_MEMO_BIT) & 1;
}

// The collider class's part numbering: gives the collider the next part number (Collider::index),
// enters it in list at that number and does the same for its collider children, depth first.
// SolveColliderGroupContacts numbers each body's parts so.
void NumberColliderParts(Collider* self, s32* index, Collider** list)
{
    ListFrame frame;
    self->index = *index;
    list[*index] = self;
    (*index)++;
    for (Collider* child = (Collider*)self->children.head; child; child = (Collider*)child->next)
        if (child->desc->flags & CLASS_FLAG_COLLIDER)
            child->desc03()->numberParts(child, index, list);
}

// The velocity a row's linear and angular parts give the world point: linear plus angular
// crossed with the point's offset from the body.
void ComputeColliderPointVelocity(Collider* body, Vec4* point, ImpulseRow* row, Vec4* out)
{
    u128 offset = Vu0::Sub(Vu0::Q(*point), Vu0::Q(body->worldPos));
    Vu0::Q(*out) = Vu0::Add(Vu0::Q(row->linear), Vu0::Cross(Vu0::Q(row->angular), offset));
}

// For one end of a contact, fills the rows (indexed by part number) with the change of velocity
// and spin a unit x of a solver item makes on that end's part and each of its ancestors, through
// each part's anchors: linear = push / mass, angular = invInertia (r x push), r the touching
// point's offset from the part. Parts locked to their parent take none of their own, and the walk
// stops at one locked all the way to the body. BuildContactItemRows calls it with the solver
// item and its flags as mode.
void ComputeColliderImpulseResponse(void* self, s32 mode, BodyContact* c, s32 idx, ActiveSetItem* item, ImpulseRow* rows)
{
    Vec4 push;
    Vec4 linear;
    Vec4 torque;
    Vec4 invMass;
    ContactEnd* end = &c->end[idx];
    // The push is the item's axis at end 0 and its opposite at end 1: the two ends take equal
    // and opposite impulses.
    if (idx == 0) {
        push = *(Vec4*)item->axis;
    } else {
        Vu0::Q(linear) = Vu0::FromFloat(-1.0f);
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(*(Vec4*)item->axis), Vu0::Q(linear));
    }
    for (Collider* part = c->end[idx].part; part != NULL; part = (Collider*)part->parent) {
        if (part->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) {
            if (part->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) {
                break;
            }
            continue;
        }
        // Velocity: the part of the push its linear anchor lets through, over its mass (the rest
        // goes on up to the parent); spin: the torque about its center through its inverse
        // inertia, as its angular anchor allows.
        ImpulseRow* row = &rows[part->index];
        Vu0::Set(torque, Vu0::Cross(Vu0::Sub(Vu0::Q(end->point), Vu0::Q(part->worldPos)), Vu0::Q(push)));
        ConstrainVectorByParentAnchor(part, (VectorConstraint*)&part->linearAnchor, &push, &linear, &push);
        Vu0::Q(invMass) = Vu0::FromFloat(1.0f / part->mass);
        Vu0::Q(row->linear) = Vu0::MulX(Vu0::Q(linear), Vu0::Q(invMass));
        ApplyColliderInverseInertia(part, &torque, &row->angular);
        ConstrainVectorByParentAnchor(part, (VectorConstraint*)&part->angularAnchor, &row->angular, &row->angular, NULL);
    }
}

// For each part below the body (in part order, so parents come first), adds to its impulse row
// the motion it gets from its parent's row: the parent's velocity at the part's position and
// the parent's spin, through the part's anchors. A part with an offset and an unlocked angular anchor
// also gets the spin a push on its offset gives it.
void AddParentVelocityToChildRows(void* unusedA, void* unusedB, s32 n, Collider** list, ImpulseRow* rows)
{
    Vec4 vel;
    Vec4 spin;
    Vec4 localVel;
    Vec4 axis;
    Vec4 inertiaAxis;
    Vec4 worldOffset;
    Vec4 extraSpin;
    for (s32 i = 1; i < n; i++) {
        Collider* part = list[i];
        Collider* parent = (Collider*)part->parent;
        ImpulseRow* row = &rows[part->index];
        ImpulseRow* parentRow = &rows[parent->index];
        ComputeColliderPointVelocity(parent, &part->worldPos, parentRow, &vel);
        // A locked part simply takes its parent's motion.
        if (part->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) {
            Vu0::Q(row->linear) = Vu0::Add(Vu0::Vec::Of(row->linear), Vu0::Vec::Of(vel)).q;
            Vu0::Q(row->angular) = Vu0::Add(Vu0::Vec::Of(row->angular), Vu0::Vec::Of(parentRow->angular)).q;
            continue;
        }
        // Otherwise what its anchors take of it, plus the spin a push on its offset gives it.
        ConstrainVectorByParentAnchor(part, (VectorConstraint*)&part->linearAnchor, &vel, NULL, &vel);
        ConstrainVectorByParentAnchor(part, (VectorConstraint*)&part->angularAnchor, &parentRow->angular, NULL, &spin);
        if (part->angularAnchorMode != ANCHOR_LOCKED) {
            s32 noOffset = __builtin_fabsf(Vu0::ToFloatMoved(Vu0::Vec::Of(part->offset))) < 0.0001f
                && __builtin_fabsf(Vu0::ToFloatY(Vu0::Vec::Of(part->offset))) < 0.0001f
                && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Vec::Of(part->offset))) < 0.0001f;
            if (!noOffset) {
                // The axis the velocity turns the offset about (in the part's frame)...
                const u128& fallback = Vu0::Q(g_zeroVector);
                Vu0::Q(localVel) = Vu0::RotateTransposed(part->worldRot, Vu0::Vec::Of(vel)).q;
                Vu0::Q(axis) = Vu0::Cross(Vu0::Vec::Of(part->offset), Vu0::Vec::Of(localVel)).q;
                Vu0::Vec axisLength = Vu0::Length(Vu0::Vec::Of(axis));
                if (Vu0::ToFloatMoved(axisLength) < 0.0001f) {
                    Vu0::Set(axis, fallback);
                } else {
                    Vu0::Set(axis, Vu0::DivX(Vu0::Vec::Of(axis), axisLength).q);
                }
                // ...and the spin about it: (v x r) / |r|^2, scaled by m / (m + I_axis / |offset|^2).
                if (0.0001f < Vu0::ToFloat(axisLength)) {
                    Vu0::Q(inertiaAxis) = Vu0::RotateUntied(part->inertia, Vu0::Vec::Of(axis)).q;
                    f32 axisInertia = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(inertiaAxis), Vu0::Vec::Of(axis)));
                    f32 offsetSq = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(part->offset), Vu0::Vec::Of(part->offset)));
                    f32 mass = part->mass;
                    Vu0::Q(worldOffset) = Vu0::Rotate(part->worldRot, Vu0::Vec::Of(part->offset)).q;
                    f32 worldOffsetSq = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(worldOffset), Vu0::Vec::Of(worldOffset)));
                    Vu0::Q(extraSpin) = Vu0::Cross(Vu0::Vec::Of(vel), Vu0::Vec::Of(worldOffset)).q;
                    Vu0::Q(extraSpin) = Vu0::MulX(Vu0::Vec::Of(extraSpin), Vu0::Vec::Scalar(mass / (mass + axisInertia / offsetSq) / worldOffsetSq)).q;
                    ConstrainVectorByParentAnchor(part, (VectorConstraint*)&part->angularAnchor, &extraSpin, &extraSpin, NULL);
                    Vu0::Q(spin) = Vu0::Add(Vu0::Vec::Of(spin), Vu0::Vec::Of(extraSpin)).q;
                }
            }
        }
        Vu0::Q(row->linear) = Vu0::Add(Vu0::Vec::Of(row->linear), Vu0::Vec::Of(vel)).q;
        Vu0::Q(row->angular) = Vu0::Add(Vu0::Vec::Of(row->angular), Vu0::Vec::Of(spin)).q;
    }
}

// The solver item of contact i (SolveColliderGroupContacts makes them in the contacts' order).
static inline ActiveSetItem* ContactSolverItem(ActiveSetSolver* solver, s32 i)
{
    return (ActiveSetItem*)solver->items + i;
}

// Hands a contact's solver item to the contact handler of each end that limits items
// (ColliderDescriptor::clampContactLimit), with the pass's flags.
static inline void LimitContactItemByHandlers(BodyContact* c, ActiveSetItem* item, s32 passFlags, f32 dt)
{
    for (s32 e = 0; e < 2; e++) {
        Collider* handler = FindHandlerForSlot(c->end[e].part, (s32)&((ColliderDescriptor*)0)->clampContactLimit);
        if (handler != NULL && handler->desc03()->clampContactLimit != NULL) {
            handler->desc03()->clampContactLimit(handler, passFlags, item, e, dt);
        }
    }
}

// The most parts a body may number (room for each body's list of parts).
#define MAX_BODY_PARTS 48

// Solves a group of contacts for a set of bodies with the active-set solver (InitActiveSetSolver,
// RunActiveSetSolver), in the passes flags asks for (SOLVE_*): SOLVE_DEPTH pushes the bodies apart
// and moves them at once; SOLVE_HALF_STEP solves for the half-step integration (the bodies'
// applyPendingImpulseHalfStep) and keeps each contact's push; SOLVE_VELOCITY solves the velocities
// (applyPendingImpulse) and keeps each contact's impulse. Passes no contact needs are dropped
// first; friction is added. ProcessColliderGroup and ApplyColliderImpulseEvent call it.
void SolveColliderGroupContacts(World* world, s32 nParts, Collider** parts, s32 n, BodyContact** contacts, f32 dt, s32 flags)
{
    ActiveSetSolver solver;
    s32 i;
    // Drop the passes no contact needs: the depth pass when none is deeper than 2 (or off by 0.1
    // for a two-sided one), the velocity pass when none closes faster than 5.
    if (flags & SOLVE_HALF_STEP) {
        if (n == 0) {
            return;
        }
    } else {
        if (flags & SOLVE_DEPTH) {
            for (i = 0; i < n; i++) {
                BodyContact* c = contacts[i];
                if (c->kind == CONTACT_KIND_TWO_SIDED) {
                    if (0.1f < __builtin_fabsf(c->depth)) {
                        break;
                    }
                } else if (c->depth < -2.0f) {
                    break;
                }
            }
            if (!(i < n)) {
                flags &= ~SOLVE_DEPTH;
            }
        }
        if (flags & SOLVE_VELOCITY) {
            i = 0;
            if (i < n) {
                do {
                    BodyContact* c = contacts[i];
                    if (c->kind == CONTACT_KIND_TWO_SIDED) {
                        if (5.0f < __builtin_fabsf(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(c->relativeVelocity), Vu0::Q(c->normal))))) {
                            break;
                        }
                    } else if (Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(c->relativeVelocity), Vu0::Q(c->normal))) < -5.0f) {
                        break;
                    }
                    i++;
                } while (i < n);
            }
            if (!(i < n)) {
                flags &= ~SOLVE_VELOCITY;
            }
        }
        if (flags == 0) {
            return;
        }
    }
    // Number the parts of each body and the contacts, and make a solver item per contact along
    // its normal.
    PushBackMemoryMark();
    void** lists = (void**)AllocateBackMemory(nParts * sizeof(void*));
    s32* counts = (s32*)AllocateBackMemory(nParts * sizeof(s32));
    FillMemory(counts, 0, nParts * sizeof(s32));
    for (s32 k = 0; k < nParts; k++) {
        Collider* part = parts[k];
        part->solverIndex = k;
        lists[k] = AllocateBackMemory(MAX_BODY_PARTS * sizeof(Collider*));
        part->desc03()->numberParts(part, &counts[k], (Collider**)lists[k]);
    }
    for (i = 0; i < n; i++) {
        contacts[i]->groupIndex = i;
    }
    InitActiveSetSolver(&solver, n);
    for (i = 0; i < n; i++) {
        BodyContact* c = contacts[i];
        ActiveSetItem* item = ContactSolverItem(&solver, i);
        item->contact = c;
        *(Vec4*)item->axis = c->normal;
        switch (c->kind) {
        case CONTACT_KIND_TWO_SIDED:
            item->kind = ACTIVE_SET_KIND_EQUALITY;
            break;
        case CONTACT_KIND_BOUNDED:
            item->kind = ACTIVE_SET_KIND_CONTACT;
            item->bounded = 1;
            item->limit = c->limit;
            break;
        default:
            item->kind = ACTIVE_SET_KIND_CONTACT;
            break;
        }
        AddActiveSetItem(&solver, item);
    }
    // Depth pass: push the bodies apart and apply the move at once. x is a displacement here:
    // depth + A x >= -1 leaves a one-sided contact pressed in by up to 1 [inference: so that it
    // is still found next frame], a two-sided one at depth 0; each part's move is cut to 100 and
    // its turn to 1.
    if (flags & SOLVE_DEPTH) {
        for (s32 j = 0; j < n; j++) {
            ActiveSetItem* item = ContactSolverItem(&solver, j);
            BodyContact* c = contacts[j];
            if (item->kind == ACTIVE_SET_KIND_EQUALITY) {
                item->residual = c->depth;
            } else {
                item->residual = c->depth + 1.0f;
            }
            LimitContactItemByHandlers(c, item, SOLVE_DEPTH | SOLVE_ITEM_NORMAL, dt);
        }
        RunActiveSetSolver(&solver, SOLVE_DEPTH, n, contacts, counts, lists);
        ApplySolvedImpulsesToParts(&solver, nParts, counts, (Collider***)lists, 100.0f, 1.0f);
        for (s32 j = 0; j < nParts; j++) {
            parts[j]->desc03()->applyPendingMove(parts[j], 0);
        }
        // A depth pass alone ends here.
        if (flags == SOLVE_DEPTH) {
            goto done;
        }
        ResetActiveSetSolver(&solver);
    }
    if (flags & SOLVE_HALF_STEP) {
        // Half-step pass: relative speed + A x >= 0 along each normal, so no contact keeps
        // closing; no bounce.
        RefreshContactEndPoints(world, n, contacts);
        NotifyContactEnds(world, n, contacts);
        for (s32 j = 0; j < n; j++) {
            ActiveSetItem* item = ContactSolverItem(&solver, j);
            BodyContact* c = contacts[j];
            Vu0::StoreX(item->residual, Vu0::Dot(Vu0::Q(c->relativeVelocity), Vu0::Q(c->normal)));
            LimitContactItemByHandlers(c, item, SOLVE_HALF_STEP | SOLVE_ITEM_NORMAL, dt);
        }
    } else {
        // Velocity pass: aim at the closing speed with a slightly random bounce. With v the
        // closing speed (negative while closing) and e the bounce, residual = v (1 + e) and the
        // solve makes v + A x >= -e v, the speed the contact leaves at.
        for (s32 j = 0; j < n; j++) {
            BodyContact* c = contacts[j];
            ActiveSetItem* item = ContactSolverItem(&solver, j);
            Vu0::StoreX(c->closingSpeed, Vu0::Dot(Vu0::Q(c->relativeVelocity), Vu0::Q(c->normal)));
            f32 bounce = RandomFloatInRange(0.9f, 1.1f);
            item->residual = c->closingSpeed * (c->bounce * bounce + 1.0f);
            LimitContactItemByHandlers(c, item, SOLVE_VELOCITY | SOLVE_ITEM_NORMAL, dt);
        }
    }
    // Solve with friction and queue the result on the parts.
    AddFrictionItemsAndSolve(&solver, flags & ~SOLVE_DEPTH, n, contacts, counts, lists, dt);
    if (flags & SOLVE_HALF_STEP) {
        ApplySolvedImpulsesToParts(&solver, nParts, counts, (Collider***)lists, 5000.0f, 50.0f);
    } else {
        ApplySolvedImpulsesToParts(&solver, nParts, counts, (Collider***)lists, 5000.0f, 50.0f);
    }
done:
    // Apply the queued impulses and clear the numbering.
    for (i = 0; i < nParts; i++) {
        Collider* part = parts[i];
        part->solverIndex = -1;
        if (flags & SOLVE_HALF_STEP) {
            part->desc03()->applyPendingImpulseHalfStep(part, 0);
        } else if (flags & SOLVE_VELOCITY) {
            part->desc03()->applyPendingImpulse(part, 0);
        }
        for (s32 j = 0; j < counts[i]; j++) {
            ((Collider**)lists[i])[j]->index = -1;
        }
    }
    // Keep each contact's result for its handlers.
    if (flags & SOLVE_HALF_STEP) {
        for (i = 0; i < n; i++) {
            contacts[i]->push = ((ActiveSetItem*)solver.items)[i].x;
        }
    } else if (flags & SOLVE_VELOCITY) {
        for (i = 0; i < n; i++) {
            contacts[i]->impulse = ((ActiveSetItem*)solver.items)[i].x;
        }
    }
    PopBackMemoryMark();
}

// Gathers up to cap contacts of the given bodies into out: each body's loose contacts, then those
// of each of its contact rows whose other body is not taken yet, so that a pair's contacts come
// once. Marks the bodies taken with COLLIDER_FLAG_MARKED while it works; gives the count.
s32 CollectGroupItems(s32 count, Collider** bodies, s32 cap, BodyContact** out)
{
    s32 n = 0;
    s32 i;
    Collider* body;
    for (i = 0; i < count; i++) {
        body = bodies[i];
        body->colliderFlags |= COLLIDER_FLAG_MARKED;
        for (BodyContact* contact = body->extraContacts; contact; contact = contact->next) {
            if (n >= cap) goto full;
            out[n++] = contact;
        }
        for (ContactRow* row = body->contacts->head; row; row = row->next) {
            if (row->other->colliderFlags & COLLIDER_FLAG_MARKED) continue;
            for (BodyContact* contact = row->head; contact; contact = contact->next) {
                if (n >= cap) goto full;
                out[n++] = contact;
            }
        }
    }
full:
    // Unmark the bodies.
    {
        Collider** at = bodies;
        if (count > 0) {
            i = count;
            do {
                body = *at;
                i--;
                at++;
                body->colliderFlags &= ~COLLIDER_FLAG_MARKED;
            } while (i != 0);
        }
    }
    return n;
}

// Starting from one body, finds the bodies connected to it through contacts, breadth first over
// the contact rows. Bodies locked with all their parts (COLLIDER_FLAG_TREE_LOCKED) are listed in locked but
// not followed further; the others are queued and followed. Gives both counts; the queued bodies
// keep their COLLIDER_FLAG_SEEN mark for the caller (ProcessColliderGroups) to clear.
void CollectConnectedColliders(Collider* self, s32* outQueued, Collider** queue, s32* outLocked, Collider** locked)
{
    s32 queuedCount = 1;
    s32 lockedCount = 0;
    queue[0] = self;
    self->colliderFlags |= COLLIDER_FLAG_SEEN;
    s32 i;
    for (i = 0; i < queuedCount; i++) {
        Collider* body = queue[i];
        for (ContactRow* row = body->contacts->head; row != NULL; row = row->next) {
            Collider* other = row->other;
            if ((other->colliderFlags & COLLIDER_FLAG_SEEN) == 0 && row->head != NULL) {
                if (other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) {
                    locked[lockedCount] = other;
                    lockedCount++;
                } else {
                    queue[queuedCount] = other;
                    queuedCount++;
                }
                other->colliderFlags |= COLLIDER_FLAG_SEEN;
            }
        }
    }
    // Unmark the locked bodies, which other groups may touch too.
    for (i = 0; i < lockedCount; i++) {
        locked[i]->colliderFlags &= ~COLLIDER_FLAG_SEEN;
    }
    *outQueued = queuedCount;
    *outLocked = lockedCount;
}

// Bits of PlacedObject::savedAnchorFlags: where SetColliderForcedState keeps COLLIDER_FLAG_ANCHORS_LOCKED and
// COLLIDER_FLAG_TREE_LOCKED.
#define SAVED_ANCHORS_LOCKED 0
#define SAVED_TREE_LOCKED 1

// Locked set (ProcessColliderGroup, for the half of a group held still): locks the collider
// rigidly to its parent for a solve (both anchors ANCHOR_LOCKED, COLLIDER_FLAG_ANCHORS_LOCKED and
// COLLIDER_FLAG_TREE_LOCKED set), keeping the old modes and flags; cleared, restores them.
void SetColliderForcedState(Collider* self, s32 locked)
{
    if (locked) {
        u64 flags = self->colliderFlags;
        u64 saved = self->savedAnchorFlags;
        saved &= ~((u64)1 << SAVED_ANCHORS_LOCKED);
        saved |= (flags >> COLLIDER_FLAG_ANCHORS_LOCKED_BIT) & 1;
        saved &= ~((u64)1 << SAVED_TREE_LOCKED);
        u64 treeLocked = (flags >> COLLIDER_FLAG_TREE_LOCKED_BIT) & 1;
        flags |= COLLIDER_FLAG_ANCHORS_LOCKED;
        s32 linearMode = self->linearAnchorMode;
        s32 angularMode = self->angularAnchorMode;
        flags |= COLLIDER_FLAG_TREE_LOCKED;
        saved |= treeLocked << SAVED_TREE_LOCKED;
        self->savedLinearAnchorMode = linearMode;
        self->savedAngularAnchorMode = angularMode;
        self->savedAnchorFlags = saved;
        self->linearAnchorMode = ANCHOR_LOCKED;
        self->angularAnchorMode = ANCHOR_LOCKED;
        self->colliderFlags = flags;
    } else {
        u64 anchorsLocked = (s32)self->savedAnchorFlags & 1;
        u64 treeLocked = (u64)((s32)(self->savedAnchorFlags >> SAVED_TREE_LOCKED) & 1);
        s32 linearMode = self->savedLinearAnchorMode;
        s32 angularMode = self->savedAngularAnchorMode;
        self->linearAnchorMode = linearMode;
        self->angularAnchorMode = angularMode;
        self->colliderFlags = ((self->colliderFlags & ~COLLIDER_FLAG_ANCHORS_LOCKED) | (anchorsLocked << COLLIDER_FLAG_ANCHORS_LOCKED_BIT))
            & ~COLLIDER_FLAG_TREE_LOCKED | (treeLocked << COLLIDER_FLAG_TREE_LOCKED_BIT);
    }
}

// The count SortCollidersByContactCount stops at: bodies with this many rows or more sort last.
#define SORT_CONTACT_COUNT_CAP 4

// Sorts the bodies, stably and in place, by how many of their contact rows have contacts (a
// count only a COLLIDER_FLAG_TREE_LOCKED body has; capped at 4) with a counting sort. ProcessColliderGroup
// sorts a large group so before splitting it.
void SortCollidersByContactCount(s32 n, Collider** bodies)
{
    s32 starts[SORT_CONTACT_COUNT_CAP + 1];
    Collider** sorted;
    s32* counts;
    s32 i;

    if (n < 2) {
        return;
    }
    PushBackMemoryMark();
    sorted = (Collider**)AllocateBackMemory(n * sizeof(Collider*));
    counts = (s32*)AllocateBackMemory(n * sizeof(s32));
    FillMemory(counts, 0, n * sizeof(s32));
    FillMemory(starts, 0, sizeof(starts));
    // Count each body's rows with contacts, and how many bodies have each count (one place on).
    for (i = 0; i < n; i++) {
        Collider* body = bodies[i];
        u32 count = 0;
        for (ContactRow* row = body->contacts->head; row != NULL; row = row->next) {
            if (row->head != NULL && (body->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) != 0) {
                count++;
                if (count >= SORT_CONTACT_COUNT_CAP) {
                    break;
                }
            }
        }
        counts[i] = count;
        if (count < SORT_CONTACT_COUNT_CAP) {
            starts[count + 1]++;
        }
    }
    // Sum them into each count's first place, then place each body at its count's next one.
    i = 1;
    do {
        starts[i] += starts[i - 1];
        i++;
    } while ((u32)i < SORT_CONTACT_COUNT_CAP + 1);
    for (i = 0; i < n; i++) {
        s32 count = counts[i];
        s32 place = starts[count];
        sorted[place] = bodies[i];
        starts[count] = place + 1;
    }
    CopyMemory(bodies, sorted, n * sizeof(Collider*));
    PopBackMemoryMark();
}

// The most contacts ProcessColliderGroup solves at once; a group with more is split.
#define MAX_GROUP_CONTACTS 64

// Locks (or unlocks) every part of a body for a solve (SetColliderForcedState).
static inline void SetBodyPartsLocked(ListFrame* it, Collider* body, s32 locked)
{
    ListWalkSteps::Begin(it, &body->parts);
    for (Collider* part = (Collider*)ListWalkSteps::Next(it); part; part = (Collider*)ListWalkSteps::Next(it)) {
        SetColliderForcedState(part, locked);
    }
    ListWalkSteps::End(it);
}

// Solves one connected group of bodies (ProcessColliderGroups). With fewer than 64 contacts (or a
// single body) it is solved at once; otherwise it is sorted by contact count and split in halves:
// the second half is solved without its contacts with the first (marked COLLIDER_FLAG_MARKED, which
// CollectGroupItems skips), then the first with the second locked still.
void ProcessColliderGroup(World* world, s32 count, Collider** bodies, f32 dt, s32 flags)
{
    BodyContact* contacts[MAX_GROUP_CONTACTS];
    ListFrame it;
    s32 n = CollectGroupItems(count, bodies, MAX_GROUP_CONTACTS, contacts);
    if (n < MAX_GROUP_CONTACTS || count < 2) {
        SolveColliderGroupContacts(world, count, bodies, n, contacts, dt, flags);
        return;
    }
    SortCollidersByContactCount(count, bodies);
    s32 half = count / 2;
    s32 i;
    // The second half alone...
    for (i = 0; i < half; i++) {
        bodies[i]->colliderFlags |= COLLIDER_FLAG_MARKED;
    }
    ProcessColliderGroup(world, count - half, bodies + half, dt, flags);
    for (i = 0; i < half; i++) {
        bodies[i]->colliderFlags &= ~COLLIDER_FLAG_MARKED;
    }
    // ...then the first half against the second held still.
    for (i = half; i < count; i++) {
        SetBodyPartsLocked(&it, bodies[i], 1);
    }
    ProcessColliderGroup(world, half, bodies, dt, flags);
    for (i = half; i < count; i++) {
        SetBodyPartsLocked(&it, bodies[i], 0);
    }
}

// The world's collision solve, each frame: on a stepping pass (flags bit 0) first steps (the mover)
// the awake roots that are not colliders or are locked with all their parts, unless they have
// settled; then for each group of connected bodies not yet seen, steps its bodies (skipping a
// group that has all settled) and solves it (ProcessColliderGroup), and wakes the bodies still
// moving (ResetRootRestFrames).
void ProcessColliderGroups(World* self, s32 flags, f32 dt)
{
    ListFrame fr;
    ConnectedCounts counts;
    Collider** queue;
    Collider** locked;
    s32 j;
    s32 i;
    Collider* body;
    PushBackMemoryMark();
    queue = (Collider**)AllocateBackMemory(self->bodyCount * sizeof(Collider*));
    counts.queuedCount = 0;
    locked = (Collider**)AllocateBackMemory(self->bodyCount * sizeof(Collider*));
    counts.flaggedCount = 0;
    SyncDataCache(0);
    if (flags & SOLVE_HALF_STEP) {
        ListWalkSteps::Begin(&fr, (ObjectList*)&self->activeRoots);
        for (Collider* node = (Collider*)ListWalkSteps::Next(&fr); node; node = (Collider*)ListWalkSteps::Next(&fr)) {
            if (!(node->desc->flags & CLASS_FLAG_COLLIDER) || (node->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                if (node->restFrames < 2) {
                    ((ColliderStepFn)node->desc->move)(node, 0, g_gameClock.dt);
                }
            }
        }
        ListWalkSteps::End(&fr);
    }
    for (body = (Collider*)self->updatedObjects.head; body != NULL; body = (Collider*)body->updatedLink.next) {
        if (body->colliderFlags & COLLIDER_FLAG_SEEN) continue;
        if (body->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) continue;
        CollectConnectedColliders(body, &counts.queuedCount, queue, &counts.flaggedCount, locked);
        if (flags & SOLVE_HALF_STEP) {
            // Skip a group whose bodies have all settled (at rest two frames); step the others.
            for (i = 0; i < counts.queuedCount; i++) {
                if (queue[i]->restFrames < 2) break;
            }
            if (i >= counts.queuedCount) {
                for (j = 0; j < counts.flaggedCount; j++) {
                    if (locked[j]->restFrames < 2) break;
                }
                if (j >= counts.flaggedCount) continue;
            }
            for (i = 0; i < counts.queuedCount; i++) {
                ((ColliderStepFn)queue[i]->desc->move)(queue[i], 0, g_gameClock.dt);
            }
        }
        ProcessColliderGroup(self, counts.queuedCount, queue, dt, flags);
        for (i = 0; i < counts.queuedCount; i++) {
            if (!IsObjectTreeAtRest((UpdatedObject*)queue[i])) {
                ResetRootRestFrames(queue[i]);
            }
        }
    }
    // Clear the seen marks.
    for (body = (Collider*)self->bodies.head; body != NULL; body = (Collider*)body->bodyLink.next) {
        body->colliderFlags &= ~COLLIDER_FLAG_SEEN;
    }
    PopBackMemoryMark();
}

// Swaps the records at rows rowA and rowB of a table of stride-byte records, a word at a time
// (HeapSortRecords's swap).
void SwapSortRecords(u8* base, s32 stride, s32 rowB, s32 rowA)
{
    s32* b = (s32*)(base + rowB * stride);
    s32* a = (s32*)(base + rowA * stride);
    for (s32 left = stride; left > 0; left -= 4) {
        s32 wordA = *a;
        s32 wordB = *b;
        *b = wordA;
        *a = wordB;
        a++;
        b++;
    }
}

// Heap sort, in place, of n records of size bytes (a multiple of 4) into the order cmp gives
// (cmp(a, b) < 0 puts a first); other files call it on their tables.
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn cmp)
{
    u8* base = (u8*)records;
    if (n < 2) return;
    s32 last = n - 1;
    s32 start = n / 2;
    // First build the heap, sifting down each parent from the middle back to the root; then
    // repeatedly swap the root (the greatest) with the heap's last record, shrink the heap and
    // sift the new root down.
    for (;;) {
        if (start > 0) {
            start--;
        } else {
            SwapSortRecords(base, size, last, 0);
            if (last-- < 2) return;
        }
        // Sift down from start: swap with the greater child while it is greater.
        s32 parent = start;
        s32 child = 2 * parent + 1;
        if (last < child) continue;
        for (;;) {
            if (child < last) {
                s32 right = child + 1;
                if (cmp(base + child * size, base + right * size) < 0) child = right;
            }
            if (cmp(base + parent * size, base + child * size) < 0) {
                SwapSortRecords(base, size, parent, child);
                parent = child;
                child = child + (child + 1);
                if (last < child) break;
                continue;
            }
            break;
        }
    }
}
