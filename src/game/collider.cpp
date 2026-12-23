// SPDX-License-Identifier: CC0-1.0
// The collider: its registration, bounds, motion, anchors, attachments, contacts and the solving of
// collider groups, then the heap sort of records that other files share (HeapSortRecords).
#include "common.h"
#include "ramp_profile.h"
#include "sort_compare_fn.h"
#include "class_id.h"
#include "oscillator.h"
#include "game_clock.h"
#include "script_value.h"
#include "controllable.h"
#include "list_iter.h"
#include "collider.h"
#include "world.h"
#include "camera.h"
#include "object_event.h"
#include "base_object.h"
#include "fpu.h"
#include "shapes.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "liquid_volume.h"
#include "active_set_solver.h"
#include "list_walk.h"
#include "collider_pose.h"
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
#include "functions/switch.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/world.h"
#include "functions/arccosine.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "math_constants.h"
#include "kernel_calls.h"
#include "scalar_math.h"
#include "libm.h"
#include "scope_marker.h"

// An anchor the level data picks by number (ENUM_ANCHOR_PRESET).
struct AnchorPreset {
    const Vec4* axis;
    s32 mode;               // an AnchorMode
};

// The contacts DropColliderContacts removes from the collider's body, by the part at the body's
// own end of each.
enum ContactDropMode {
    CONTACT_DROP_NONE = 0,  // none (the body's state bits are still cleared)
    CONTACT_DROP_TREE = 1,  // the collider's or one of its descendants'
    CONTACT_DROP_PART = 2,  // exactly the collider's
    CONTACT_DROP_SWEPT = 3, // the swept contacts the collider is end 0 of
};

// How a liquid drags a collider's velocity and its spin toward its own (SteerColliderTowardPosition's and
// SteerColliderTowardRotation's velocity gains).
f32 g_liquidVelocityGains[] = { 0.0f, 3.0f, 0.0f, 0.0f };
f32 g_liquidSpinGains[] = { 0.0f, 0.75f, 0.0f, 0.0f };
AnchorPreset g_anchorPresets[] = {
    { &g_zeroVector, ANCHOR_FREE },
    { &g_zeroVector, ANCHOR_LOCKED },
    { &g_unitXVector, ANCHOR_ON_AXIS },
    { &g_unitYVector, ANCHOR_ON_AXIS },
    { &g_unitZVector, ANCHOR_ON_AXIS },
    { &g_unitZVector, ANCHOR_OFF_AXIS },
    { &g_unitYVector, ANCHOR_OFF_AXIS },
    { &g_unitXVector, ANCHOR_OFF_AXIS },
};

// Whether each of v's x, y and z is closer to 0 than epsilon.
static inline s32 IsVectorNegligible(u128 v, f32 epsilon)
{
    return fabsf(Vu0::ToFpuFloat(v)) < epsilon
        && fabsf(Vu0::ToFloatY(v)) < epsilon
        && fabsf(Vu0::ToFloatZ(v)) < epsilon;
}

// The collider class's init method. A child starts with locked anchors, so that it moves only with its
// parent; a collider whose script handles the touch events has its touching list kept.
void InitCollider(Collider* self)
{
    ScriptValue found;
    SetListLinkOffset(&self->parts, offsetof(Collider, partLink));
    InitPlacedObject(self);
    ClearCollisionMesh(&self->mesh);
    self->meshCopy = self->mesh;
    if (self->parent) {
        SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    }
    self->solverIndex = -1;
    self->partIndex = -1;
    if (self->scriptScope) {
        s32 handlesTouch = LookupScriptVariable(self->scriptScope, SCRIPT_EVENT_TOUCH_START, 1, &found);
        handlesTouch |= LookupScriptVariable(self->scriptScope, SCRIPT_EVENT_TOUCH_END, 1, &found);
        if (handlesTouch) {
            self->colliderFlags |= COLLIDER_FLAG_TRACKS_TOUCHING;
        }
    }
    self->gravity = self->world->gravity;
    ResolveContactHandler(self);
}

// Adds a collider to its world; a body (no parent) also joins the sweep axes and the body list and gets
// a contact table.
void RegisterCollider(Collider* self)
{
    World* world = self->world;
    world->colliderCount++;
    if (!self->parent) {
        AddColliderToSweepAxes(world, self);
        self->contacts = TakeContactTable(world, self);
        InitContactPairFlags(world, self);
        world->bodyCount++;
        AppendToList(&world->bodies, self);
    }
    RegisterPlacedObject(self);
    SetColliderPartListed(self, 1);
    self->descriptor()->savePreviousPosition(self);
    if (!(self->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED)) {
        UpdateAnchorModeFlags(self->body());
    } else {
        UpdateAnchorModeFlags(self);
    }
    ResolveContactHandler(self);
}

// Takes a collider out of its world, undoing RegisterCollider, and frees its touching list.
void UnregisterCollider(Collider* self)
{
    Collider* oldBody = self->body();
    World* world = self->world;
    SetColliderPartListed(self, 0);
    UnregisterPlacedObject(self);
    world->colliderCount--;
    if (!self->parent) {
        RemoveColliderFromSweepAxes(world, self);
        ReleaseContactTable(world, self->contacts);
        world->bodyCount--;
        RemoveFromList(&world->bodies, self);
    }
    ReleaseTouchedPartLinks(world, self->touching);
    u64 flags = self->colliderFlags;
    self->touching = NULL;
    if (!(flags & COLLIDER_FLAG_ANCHORS_LOCKED) && oldBody != self) {
        UpdateAnchorModeFlags(oldBody);
    }
}

// Puts the collider on its body's part list or takes it off, and brings the body's bounds up to date.
void SetColliderPartListed(Collider* self, s32 listed)
{
    if (listed == ((self->colliderFlags >> COLLIDER_FLAG_PART_LISTED_BIT) & 1)) {
        return;
    }
    if (listed) {
        AppendToList(&self->body()->parts, self);
    } else {
        RemoveFromList(&self->body()->parts, self);
    }
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_PART_LISTED)
        | ((u64)(listed & 1) << COLLIDER_FLAG_PART_LISTED_BIT);
    InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
    Collider* body = self->body();
    body->descriptor()->updateBounds(body);
}

// Applies the queued move and turn (pendingLinear, pendingAngular) to the position and rotation, then
// those of the children. When anything moved the frame is recomputed, unless an ancestor moved
// (parentMoved) and will recompute it.
void ApplyColliderPendingMove(Collider* self, s32 parentMoved)
{
    Mat3 turn;
    Mat3 turned;
    s32 moved = parentMoved;
    if (!IsVectorNegligible(Vu0::Q(self->pendingLinear), 0.0001f)) {
        Vu0::Q(self->pos) = Vu0::Add(Vu0::Q(self->pos), Vu0::Q(self->pendingLinear));
        if (self->positionSource) {
            UnsettlePoseSource(self->positionSource);
        }
        Vu0::Q(self->pendingLinear) = Vu0::Zero();
        moved = 1;
    }
    if (!IsVectorNegligible(Vu0::Q(self->pendingAngular), 0.0001f)) {
        BuildRotationFromVector(&self->pendingAngular, &turn);
        MulRotationInto(&turned, turn, self->rot);
        self->rot = turned;
        if (self->rotationSource) {
            UnsettlePoseSource(self->rotationSource);
        }
        Vu0::Q(self->pendingAngular) = Vu0::Zero();
        moved = 1;
    }
    ListFrame it;
    BeginListWalk(&it, &self->children);
    for (PlacedObject* c = NextInList<PlacedObject>(&it); c; c = NextInList<PlacedObject>(&it)) {
        if (c->desc->flags & CLASS_FLAG_COLLIDER) {
            c->descriptor()->applyPendingMove(c, moved);
        }
    }
    if (moved && !parentMoved && self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    EndListWalk(&it);
}

// Adds the queued impulses (pendingLinear, pendingAngular) to the velocity and spin, then the
// children's to theirs.
void ApplyColliderPendingImpulse(Collider* self, s32 parentMoved)
{
    s32 moved = parentMoved;
    if (!IsVectorNegligible(Vu0::Q(self->pendingLinear), 0.0001f)) {
        Vu0::Q(self->velocity) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(self->pendingLinear));
        if (self->positionSource) {
            UnsettlePoseSource(self->positionSource);
        }
        Vu0::Q(self->pendingLinear) = Vu0::Zero();
        moved = 1;
    }
    if (!IsVectorNegligible(Vu0::Q(self->pendingAngular), 0.0001f)) {
        Vu0::Q(self->spin) = Vu0::Add(Vu0::Q(self->spin), Vu0::Q(self->pendingAngular));
        if (self->rotationSource) {
            UnsettlePoseSource(self->rotationSource);
        }
        Vu0::Q(self->pendingAngular) = Vu0::Zero();
        moved = 1;
    }
    ListFrame it;
    BeginListWalk(&it, &self->children);
    for (PlacedObject* c = NextInList<PlacedObject>(&it); c; c = NextInList<PlacedObject>(&it)) {
        if (c->desc->flags & CLASS_FLAG_COLLIDER) {
            ((Collider*)c)->descriptor()->applyPendingImpulse((Collider*)c, moved);
        }
    }
    EndListWalk(&it);
}

// Like ApplyColliderPendingImpulse, but also moves the position and rotation by half a frame of the
// change in velocity, which centers the integration in the step (parentMoved as
// ApplyColliderPendingMove takes it).
void ApplyColliderPendingImpulseHalfStep(Collider* self, s32 parentMoved)
{
    s32 moved = parentMoved;
    if (!IsVectorNegligible(Vu0::Q(self->pendingLinear), 0.0001f)) {
        Vu0::Q(self->velocity) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(self->pendingLinear));
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->pendingLinear), Vu0::Scalar(g_gameClock.dt * 0.5f));
        if (self->positionSource) {
            UnsettlePoseSource(self->positionSource);
        }
        Vu0::Q(self->pendingLinear) = Vu0::Zero();
        moved = 1;
    }
    if (!IsVectorNegligible(Vu0::Q(self->pendingAngular), 0.0001f)) {
        Vec4 halfStepTurn;
        Mat3 turn;
        Vu0::Q(self->spin) = Vu0::Add(Vu0::Vec::Of(self->spin), Vu0::Vec::Of(self->pendingAngular)).q;
        Vu0::Q(halfStepTurn) = Vu0::MulX(Vu0::Q(self->pendingAngular), Vu0::Scalar(g_gameClock.dt * 0.5f));
        BuildRotationFromVector(&halfStepTurn, &turn);
        MulRotationInto(&self->rot, turn, self->rot);
        if (self->rotationSource) {
            UnsettlePoseSource(self->rotationSource);
        }
        Vu0::Q(self->pendingAngular) = Vu0::Zero();
        moved = 1;
    }
    ListFrame it;
    BeginListWalk(&it, &self->children);
    PlacedObject* c;
    while ((c = NextInList<PlacedObject>(&it))) {
        if (c->desc->flags & CLASS_FLAG_COLLIDER) {
            ((Collider*)c)->descriptor()->applyPendingImpulseHalfStep((Collider*)c, moved);
        }
    }
    if (moved && !parentMoved && self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    EndListWalk(&it);
}

// Grows the collider's box and both bounding radii to take in the sphere at center.
void ExpandColliderBoundsBySphere(Collider* self, Vec4* center, f32 radius)
{
    u128 c = Vu0::Q(*center);
    u128 dist = Vu0::Length(Vu0::Sub(c, Vu0::Q(self->worldPos)));
    Vu0::Q(self->boundsMin) = Vu0::Min(Vu0::Q(self->boundsMin), Vu0::MulAddX(c, Vu0::Q(g_unitScale), Vu0::Scalar(-radius)));
    f32 reach = Vu0::ToFpuFloat(dist) + radius;
    Vu0::Q(self->boundsMax) = Vu0::Max(Vu0::Q(self->boundsMax), Vu0::MulAddX(c, Vu0::Q(g_unitScale), Vu0::Scalar(radius)));
    // Bug: takes almost any reach, even a smaller one; `self->outerRadius < reach` was meant.
    if ((self->outerRadius < reach) < reach) {
        self->outerRadius = reach;
    }
    reach = Vu0::ToFloat(Vu0::Length(Vu0::Sub(c, Vu0::Q(self->boundsCenter)))) + radius;
    if (self->boundsRadius < reach) {
        self->boundsRadius = reach;
    }
}

// Recomputes the body's bounds from its parts: the box around their spheres or meshes, now and where a
// swept part was last frame, the outer radius about the body's position, and the bounding sphere about
// the box's center.
void UpdateColliderBounds(Collider* self)
{
    Vu0::Vec lo = Vu0::Vec::Of(g_colliderBoundsStartMin);
    Vu0::Vec hi = Vu0::Vec::Of(g_colliderBoundsStartMax);
    f32 outer = 0.0f;
    Vu0::Vec origin = Vu0::Vec::Of(self->worldPos);
    ListFrame frame;
    Collider* part;
    for (part = (Collider*)self->parts.head; part; part = (Collider*)part->partLink.next) {
        if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
            lo = Vu0::Min(lo, Vu0::MulAddX(Vu0::Vec::Of(part->worldPos), Vu0::Vec::Of(g_unitScale),
                                           Vu0::Vec::Scalar(-part->sphereRadius)));
            hi = Vu0::Max(hi, Vu0::MulAddX(Vu0::Vec::Of(part->worldPos), Vu0::Vec::Of(g_unitScale),
                                           Vu0::Vec::Scalar(part->sphereRadius)));
        } else {
            if (!part->tree.nodes) {
                continue;
            }
            for (s32 i = 0; i < part->meshCopy.vertCount; i++) {
                lo = Vu0::Min(lo, Vu0::Vec::Of(part->meshCopy.verts[i]));
                hi = Vu0::Max(hi, Vu0::Vec::Of(part->meshCopy.verts[i]));
            }
            for (s32 i = 0; i < part->cameraMeshCopy.vertCount; i++) {
                lo = Vu0::Min(lo, Vu0::Vec::Of(part->cameraMeshCopy.verts[i]));
                hi = Vu0::Max(hi, Vu0::Vec::Of(part->cameraMeshCopy.verts[i]));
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
    // Bug: not set until a part reaches past radius, so a first part of no size at the box's center is
    // compared with garbage (docs/PORTING.md).
    f32 radiusSquared;
    for (part = (Collider*)self->parts.head; part; part = (Collider*)part->partLink.next) {
        if (!(part->colliderFlags & COLLIDER_FLAG_SPHERE) && !part->tree.nodes) {
            continue;
        }
        f32 reach = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(part->worldPos),
                                                      Vu0::Vec::Of(self->boundsCenter))).q) + part->sphereRadius;
        if (radius < reach) {
            radius = reach;
            radiusSquared = reach * reach;
        }
        if (part->colliderFlags & COLLIDER_FLAG_NO_SWEEP) {
            continue;
        }
        f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(part->worldPos), center),
                                      Vu0::Sub(Vu0::Vec::Of(part->worldPos), center)).q);
        if (radiusSquared < d) {
            radiusSquared = d;
            radius = Fpu::Sqrt(d);
        }
        d = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(part->previousPos), center),
                                  Vu0::Sub(Vu0::Vec::Of(part->previousPos), center)).q);
        if (radiusSquared < d) {
            radiusSquared = d;
            radius = Fpu::Sqrt(d);
        }
    }
    self->boundsRadius = radius;
}

// Places a mesh in the world: writes its vertices, face centers and face planes, turned by rotation and
// moved to position, to out. A mesh whose copy shares its vertices never moves.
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

// Computes the world frame and carries both meshes into the world with it.
void ComputeColliderWorldFrame(Collider* self)
{
    ComputePlacedObjectWorldFrame(self);
    TransformMeshToWorld(&self->mesh, &self->meshCopy, Vu0::Vec::Of(self->worldPos), &self->worldRot);
    TransformMeshToWorld(&self->cameraMesh, &self->cameraMeshCopy, Vu0::Vec::Of(self->worldPos), &self->worldRot);
}

// Recomputes the frame and the body's bounds, and has the body's contacts rebuilt.
void RecomputeColliderFrame(Collider* self)
{
    RecomputePlacedObjectFrame(self);
    self->body()->descriptor()->updateBounds(self->body());
    InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
    MarkSweepAxesUnsorted(self->world);
}

// Collider's contact-ignore test: a fixed body and one that ignores fixed bodies make no contacts with
// a fixed one.
s32 TestCollidersIgnoreContact(Collider* self, Collider* other)
{
    if ((self->colliderFlags & (COLLIDER_FLAG_IGNORES_LOCKED | COLLIDER_FLAG_TREE_LOCKED))
        && (other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
        return 1;
    }
    return 0;
}

// Tells the handlers of both ends (handleContact) of each contact of the body that pushed in the last
// velocity solve.
void NotifyContactHandlers(Collider* self)
{
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        BodyContact* contact = row->head;
        while (contact) {
            if (contact->impulse > 0.0001f) {
                for (s32 end = 0; end < 2; end++) {
                    Collider* handler = FindContactHandler(contact->end[end].part, offsetof(ColliderDescriptor, handleContact));
                    if (handler && handler->descriptor()->handleContact) {
                        handler->descriptor()->handleContact(handler, contact, end);
                    }
                }
                contact->impulse = 0.0f;
            }
            // A handler may have emptied the row.
            if (!row->head) {
                break;
            }
            contact = contact->next;
        }
    }
}

// Where a point projects onto the line from start to end, as a fraction of the way (0 at start, 1 at end).
f32 ComputeSegmentParameter(const Vec4* start, const Vec4* end, const Vec4* point)
{
    Vec4 toPoint;
    Vec4 toEnd;
    Vu0::Q(toPoint) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(*start));
    Vu0::Q(toEnd) = Vu0::Sub(Vu0::Q(*end), Vu0::Q(*start));
    return Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(toPoint), Vu0::Q(toEnd))) / Vu0::ToFloat(Vu0::Dot(Vu0::Q(toEnd), Vu0::Q(toEnd)));
}

// For a contact on a deforming mesh, adds the velocity of the mesh's surface at the contact point to the
// contact end's: the velocities of the touched vertex, edge or face's vertices, blended by the point's
// barycentric weights.
void AddContactVertexBlendVelocity(Collider* self, BodyContact* contact, s32 endIndex)
{
    typedef Vu0::Vec Vec;
    if (!self->meshMotion) {
        return;
    }
    s32 corners[3];
    f32 weights[3];
    Vec4 sum;
    ContactEnd* end = &contact->end[endIndex];
    // The vertices of the feature this end touches
    s32 cornerCount = 0;
    if (endIndex == 0) {
        switch (contact->kind) {
        case CONTACT_KIND_VERTEX_FACE:
            cornerCount = 1;
            corners[0] = contact->featureEnd0.vertex - self->meshCopy.verts;
            break;
        case CONTACT_KIND_EDGE_FACE:
        case CONTACT_KIND_EDGE_EDGE:
            cornerCount = 2;
            corners[0] = contact->featureEnd0.edge->v[0];
            corners[1] = contact->featureEnd0.edge->v[1];
            break;
        }
    } else {
        switch (contact->kind) {
        case CONTACT_KIND_SPHERE_VERTEX:
            cornerCount = 1;
            corners[0] = contact->featureEnd1.vertex - self->meshCopy.verts;
            break;
        case CONTACT_KIND_EDGE_EDGE:
        case CONTACT_KIND_SPHERE_EDGE:
            cornerCount = 2;
            corners[0] = contact->featureEnd1.edge->v[0];
            corners[1] = contact->featureEnd1.edge->v[1];
            break;
        case CONTACT_KIND_VERTEX_FACE:
        case CONTACT_KIND_EDGE_FACE:
        case CONTACT_KIND_SPHERE_FACE:
        case CONTACT_KIND_SWEPT_MESH:
            cornerCount = 3;
            CopyMemory(corners, self->meshMotion->tris[contact->featureEnd1.face - self->meshCopy.faces].i, sizeof(corners));
            break;
        }
    }
    // The weights of the contact point over those vertices
    switch (cornerCount) {
    case 0:
        return;
    case 1:
        weights[0] = 1.0f;
        break;
    case 2: {
        Vec4* verts = self->meshCopy.verts;
        f32 along = ClampBetween(ComputeSegmentParameter(&verts[corners[0]], &verts[corners[1]], &end->point), 0.0f, 1.0f);
        weights[1] = along;
        weights[0] = 1.0f - along;
        break;
    }
    case 3: {
        Vec4* verts = self->meshCopy.verts;
        // A corner's weight is the point's height above the opposite edge as a fraction of the corner's
        // own; the third is what remains.
        // Bug: each weight is stored for the edge's first corner, not for the opposite corner it belongs to.
        for (s32 i = 0; i < 2; i++) {
            // The opposite corner moved back along the edge to stand over edgeStart
            f32 footAlong = ComputeSegmentParameter(&verts[corners[i]], &verts[corners[i + 1]], &verts[corners[(i + 2) % 3]]);
            Vec startWeight = Vec::Scalar(footAlong);
            Vec edgeStart = Vec::Of(verts[corners[i]]);
            Vec endWeight = Vec::Scalar(-footAlong);
            Vec edgeEnd = Vec::Of(verts[corners[i + 1]]);
            Vec cornerWeight = Vec::Scalar(1.0f);
            Vec corner = Vec::Of(verts[corners[(i + 2) % 3]]);
            Vu0::Q(sum) = Vu0::MulXSum3(edgeStart, startWeight, edgeEnd, endWeight, corner, cornerWeight).q;
            weights[i] = ComputeSegmentParameter(&verts[corners[i]], &sum, &end->point);
        }
        weights[0] = ClampBetween(weights[0], 0.0f, 1.0f);
        weights[1] = ClampBetween(weights[1], 0.0f, 1.0f - weights[0]);
        weights[2] = 1.0f - weights[0] - weights[1];
        break;
    }
    }
    if (!self->meshMotion->velocity) {
        return;
    }
    Vu0::Q(sum) = Vec::Zero().q;
    for (s32 n = 0; n < cornerCount; n++) {
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(self->meshMotion->velocity[corners[n]]), Vu0::LoadScalar(weights[n]));
    }
    TransformDirectionBetweenFrames(self, NULL, &sum, &sum);
    Vu0::Q(end->velocity) = Vu0::Add(Vec::Of(end->velocity), Vec::Of(sum)).q;
}

// Applies the inverse inertia to a world vector.
void ApplyColliderInverseInertia(Collider* self, Vec4* in, Vec4* out)
{
    u128 local = Vu0::RotateTransposed(self->worldRot, Vu0::Q(*in));
    Vu0::Q(*out) = Vu0::Rotate(self->worldRot, Vu0::Rotate(self->invInertia, local));
}

// Adds a force that pulls the collider's position toward target (when positionGains is given) and
// one that pulls its velocity toward targetVelocity (when velocityGains is given). Over a gap of length
// d, gains g pull with g[0] + g[1] d + g[2] d^2; the velocity pull never more than closes the gap in a
// step of dt.
void SteerColliderTowardPosition(Collider* self, const Vec4* target, f32* positionGains, const Vec4* targetVelocity,
                                 f32* velocityGains, f32 dt)
{
    Vec4 force;
    Vec4 gap;
    Vec4 gain;
    Vu0::Q(force) = Vu0::Zero();
    // Spring toward the target position.
    if (positionGains) {
        Vu0::Q(gap) = Vu0::Sub(Vu0::Q(*target), Vu0::Q(self->pos));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(gap)));
        if (len > 0.0001f) {
            Vu0::Q(gain) = Vu0::FromFloat(positionGains[2] * len + positionGains[1] + positionGains[0] / len);
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(gap), Vu0::Q(gain));
        }
    }
    // Damping toward the aimed velocity.
    if (velocityGains) {
        Vu0::Q(gap) = Vu0::Sub(Vu0::Q(*targetVelocity), Vu0::Q(self->velocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(gap)));
        if (len > 0.0001f) {
            f32 amount = velocityGains[2] * len + velocityGains[1] + velocityGains[0] / len;
            f32 cap = 1.0f / dt;
            if (cap < amount) {
                amount = cap;
            }
            Vu0::Q(gain) = Vu0::FromFloat(amount);
            Vu0::Q(force) = Vu0::MulAddX(Vu0::Q(force), Vu0::Q(gap), Vu0::Q(gain));
        }
    }
    AddColliderForce(self, &force);
}

// Adds a torque that turns the collider toward the rotation target (when rotationGains is given) and one
// that pulls its spin toward targetSpin (when spinGains is given), with gains over the angle and the
// spin's gap as SteerColliderTowardPosition's.
void SteerColliderTowardRotation(Collider* self, Mat3* target, f32* rotationGains, const Vec4* targetSpin, f32* spinGains, f32 dt)
{
    Vec4 torque;
    Vu0::Q(torque) = Vu0::Zero();
    // Spring toward the target rotation.
    if (rotationGains) {
        Mat3 difference;
        Vec4 axis;
        Vec4 gain;
        f32 angle;
        ComputeTurnBetweenRotations(&self->rot, target, &difference);
        ConvertMatrixToAxisAngle(&difference, &angle, &axis);
        if (angle > 0.0001f) {
            Vu0::Q(gain) = Vu0::FromFloat(rotationGains[2] * angle * angle + rotationGains[1] * angle + rotationGains[0]);
            Vu0::Q(torque) = Vu0::MulX(Vu0::Q(axis), Vu0::Q(gain));
        }
    }
    // Damping toward the aimed spin.
    if (spinGains) {
        Vec4 gap;
        Vec4 gain;
        Vu0::Q(gap) = Vu0::Sub(Vu0::Q(*targetSpin), Vu0::Q(self->spin));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(gap)));
        if (len > 0.0001f) {
            f32 amount = spinGains[2] * len + spinGains[1] + spinGains[0] / len;
            f32 cap = 1.0f / dt;
            if (cap < amount) {
                amount = cap;
            }
            Vu0::Q(gain) = Vu0::FromFloat(amount);
            Vu0::Q(torque) = Vu0::MulAddX(Vu0::Q(torque), Vu0::Q(gap), Vu0::Q(gain));
        }
    }
    AddColliderTorque(self, &torque);
}

// Collider's step method: adds the gravity to a body, then lets what the collider is attached to act on
// it (stepAttached).
void StepCollider(Collider* self, f32 dt)
{
    Vec4 force;
    if (!self->parent && !(self->colliderFlags & COLLIDER_FLAG_GRAVITY_OFF)) {
        ConstrainColliderVector(self, &self->linearAnchor, &self->gravity, &force, NULL);
        AddColliderForce(self, &force);
    }
    for (ColliderAttachment* node = self->attached; node; node = node->next) {
        Collider* owner = node->owner;
        owner->descriptor()->stepAttached(owner, node, dt);
    }
}

// Collider's draw method.
void DrawCollider(Collider* self, Camera* camera, FadedTransform* transform)
{
    DrawPlacedObject(self, camera, transform);
}

// Collider's update method, every frame.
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
    ScaleColliderInertia(self, ratio);
}

// Multiplies the inertia by scale and recomputes its inverse (zeros when it cannot be inverted).
void ScaleColliderInertia(Collider* self, f32 scale)
{
    Mat3 result;
    Vec4 factor;
    Mat3 scaled;
    Vu0::Q(factor) = Vu0::FromFloat(scale);
    Vu0::Q(scaled.r[0]) = Vu0::MulX(Vu0::Q(self->inertia.r[0]), Vu0::Q(factor));
    Vu0::Q(scaled.r[1]) = Vu0::MulX(Vu0::Q(self->inertia.r[1]), Vu0::Q(factor));
    Vu0::Q(scaled.r[2]) = Vu0::MulX(Vu0::Q(self->inertia.r[2]), Vu0::Q(factor));
    CopyBytes(&result, &scaled, sizeof(Mat3));
    self->inertia = result;
    if (!InvertMatrix3x3((Matrix3x4*)&self->inertia, (Matrix3x4*)&self->invInertia)) {
        FillMemory(&self->invInertia, 0, sizeof(Mat3));
    }
}

// Frees the contacts of the collider's body that mode picks, and has the body's contacts rebuilt.
void DropColliderContacts(Collider* self, s32 mode)
{
    Collider* body = self->body();
    if (!body) {
        return;
    }
    if (mode != CONTACT_DROP_NONE) {
        BodyContact* freed = NULL;
        for (ContactRow* row = body->contacts->head; row; row = row->next) {
            BodyContact** link = &row->head;
            BodyContact* contact;
            while ((contact = *link)) {
                s32 nearEnd = contact->end[0].body != body;
                ContactEnd* end = &contact->end[nearEnd];
                s32 drop;
                switch (mode) {
                case CONTACT_DROP_TREE:
                    drop = IsObjectDescendantOf(end->part, self);
                    break;
                case CONTACT_DROP_PART:
                    drop = end->part == self;
                    break;
                case CONTACT_DROP_SWEPT:
                    drop = 0;
                    if (end->part == self && nearEnd == 0) {
                        if (contact->kind >= CONTACT_KIND_SWEPT_MESH && contact->kind <= CONTACT_KIND_SWEPT_SPHERE) {
                            drop = 1;
                        }
                    }
                    break;
                default:
                    drop = 0;
                    break;
                }
                if (drop) {
                    *link = contact->next;
                    contact->next = freed;
                    freed = contact;
                } else {
                    link = &contact->next;
                }
            }
            *row->mirrorHead = row->head;
        }
        FreePooledContactChain(self->world, freed);
    }
    body->stateBits = 0;
}

// Keeps the current position as the previous one.
void SaveColliderPreviousPosition(Collider* self)
{
    self->previousPos = self->worldPos;
}

// What a collider's position change sends (OBJECT_NOTIFY_MOVED).
struct ColliderMoveNotice : MoveNotice {
    u8 unused[16];
};

// Collider's set-position method: moves the collider to a new position at once, not as a motion.
void SetColliderPosition(Collider* self, const Vec4* pos)
{
    ColliderMoveNotice notice;
    notice.object = self;
    notice.before = self->worldPos;
    // When the collider the player controls jumps more than 10 units, the camera snaps to its new place.
    if (self->colliderFlags & COLLIDER_FLAG_ACTIVE_CONTROLLABLE) {
        if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(*pos)))) > 10.0f) {
            Camera* cam = g_camera;
            cam->currentTarget = NULL;
            SnapCamera(cam, NULL);
        }
    }
    self->pos = *pos;
    // Every part at or below it takes its new position as its previous one, so that no contact is swept
    // over the jump.
    if (self->root) {
        if (self->desc->recomputeFrame) {
            self->desc->recomputeFrame(self);
        }
        DropColliderContacts(self, CONTACT_DROP_TREE);
        Collider* body = self->body();
        for (Collider* part = (Collider*)body->parts.head; part; part = (Collider*)part->partLink.next) {
            if (self == body || self == part || IsObjectDescendantOf(part, self)) {
                part->descriptor()->savePreviousPosition(part);
            }
        }
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_MOVED, &notice);
}

// Collider's set-rotation method: turns the collider at once, not as a motion.
void SetColliderRotation(Collider* self, const Mat3* rotation)
{
    self->rot = *rotation;
    if (self->root) {
        if (self->desc->recomputeFrame) {
            self->desc->recomputeFrame(self);
        }
        DropColliderContacts(self, CONTACT_DROP_TREE);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_ROTATED, self);
}

// The positions PlaceColliderClearOfContacts tries.
#define MAX_PLACEMENT_TRIES 10

// Puts the collider at start or, while one of its contacts there is deeper than 2 units, step further
// on, up to ten tries.
void PlaceColliderClearOfContacts(Collider* self, const Vec4* start, const Vec4* step)
{
    Vec4 pos = *start;
    for (s32 triesLeft = MAX_PLACEMENT_TRIES - 1; triesLeft >= 0; triesLeft--) {
        self->descriptor()->setPosition(self, &pos);
        UpdateWorldContacts(self->world, 0);
        for (ContactRow* row = self->contacts->head; row; row = row->next) {
            for (BodyContact* contact = row->head; contact; contact = contact->next) {
                if (contact->depth < -2.0f) {
                    goto tooDeep;
                }
            }
        }
        return;
    tooDeep:
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(*step));
    }
}

// Collider's set-velocity method. A change of 2 or more in some axis was to have the body's contacts
// looked at again.
// Bug: takes the change after the velocity is set, so it is always 0.
void SetColliderVelocity(Collider* self, const Vec4* velocity)
{
    SetPlacedObjectVelocity(self, velocity);
    Vec4 change;
    Vu0::Q(change) = Vu0::Sub(Vu0::Q(*velocity), Vu0::Q(self->velocity));
    if (!IsVectorNegligible(Vu0::Q(change), 2.0f)) {
        InvalidateContactState(self->world, self, CONTACT_STATE_MOTION_CURRENT);
    }
}

// Collider's set-spin method. A change of 0.02 or more in some axis was to have the body's contacts
// looked at again.
// Bug: takes the change after the spin is set, so it is always 0.
void SetColliderSpin(Collider* self, const Vec4* spin)
{
    SetPlacedObjectSpin(self, spin);
    Vec4 change;
    Vu0::Q(change) = Vu0::Sub(Vu0::Q(*spin), Vu0::Q(self->spin));
    if (!IsVectorNegligible(Vu0::Q(change), 0.02f)) {
        InvalidateContactState(self->world, self, CONTACT_STATE_MOTION_CURRENT);
    }
}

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
    Vu0::Q(self->spinAcceleration) = Vu0::Add(Vu0::Q(*torque), Vu0::Q(self->spinAcceleration));
}

// Sets the two anchors, each a mode (AnchorMode) and an axis, null to keep the axis it has.
void SetColliderAnchors(Collider* self, s32 linearMode, const Vec4* linearAxis, s32 angularMode, const Vec4* angularAxis)
{
    self->linearAnchor.mode = linearMode;
    u64 wasLocked = (self->colliderFlags >> COLLIDER_FLAG_ANCHORS_LOCKED_BIT) & 1;
    if (linearAxis) {
        self->linearAnchor.axis = *linearAxis;
    }
    self->angularAnchor.mode = angularMode;
    if (angularAxis) {
        self->angularAnchor.axis = *angularAxis;
    }
    Collider* body = self->body();
    if (body) {
        s32 locked = linearMode == ANCHOR_LOCKED && angularMode == ANCHOR_LOCKED;
        if (wasLocked != locked) {
            UpdateAnchorModeFlags(body);
        }
    }
}

// Collider's reparent method: moves the collider under a new parent, its anchors' axes staying as they are in
// the world.
void ReparentCollider(Collider* self, BaseObject* parent)
{
    Vec4 linearWorld;
    Vec4 angularWorld;
    if (self->parent == parent) {
        return;
    }
    Collider* oldBody = self->body();
    TransformDirectionBetweenFrames(self->parent, NULL, &self->linearAnchor.axis, &linearWorld);
    TransformDirectionBetweenFrames(self->parent, NULL, &self->angularAnchor.axis, &angularWorld);
    ReparentPlacedObject(self, parent);
    TransformDirectionBetweenFrames(NULL, (PlacedObject*)parent, &linearWorld, &self->linearAnchor.axis);
    TransformDirectionBetweenFrames(NULL, (PlacedObject*)parent, &angularWorld, &self->angularAnchor.axis);
    if (self->root) {
        if ((self->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) && oldBody) {
            UpdateAnchorModeFlags(oldBody);
        }
        Collider* newBody = self->body();
        if (newBody->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) {
            UpdateAnchorModeFlags(newBody);
        } else {
            UpdateAnchorModeFlags(self);
        }
    }
    ResolveContactHandler(self);
}

// Collider's reframe method: turns the anchors' axes with the object into frame's frame.
void ReframeCollider(Collider* self, PlacedObject* frame)
{
    Vec4 linearAxis;
    Vec4 angularAxis;
    ReframePlacedObject(self, frame);
    Vu0::Q(linearAxis) = Vu0::Rotate(frame->rot, Vu0::Q(self->linearAnchor.axis));
    Vu0::Q(angularAxis) = Vu0::Rotate(frame->rot, Vu0::Q(self->angularAnchor.axis));
    SetColliderAnchors(self, self->linearAnchor.mode, &linearAxis, self->angularAnchor.mode, &angularAxis);
}

// Adds a torque that turns the collider toward the target rotation without overshooting: it spins at
// ramp's maxSpeed at most and slows over the ramp's time before the target.
void TurnColliderTowardRotation(Collider* self, f32 dt, Mat3* target, const RampProfileHead* ramp)
{
    Mat3 difference;
    Vec4 axis;
    Vec4 wantedSpin;
    Vec4 torque;
    Vec4 spinAfterStep;
    f32 angle;
    f32 maxSpeed = ramp->maxSpeed;
    f32 maxAccel = (maxSpeed - ramp->endSpeed) / ramp->rampTime;
    f32 brakingAngle = maxSpeed * maxSpeed / (2.0f * maxAccel);
    f32 speed = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->spin)));
    // Brake a spin above the limit.
    if (maxSpeed < speed) {
        Vu0::Q(torque) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar((maxSpeed - speed) * 2.5f / speed));
        AddColliderTorque(self, &torque);
    }
    // The speed wanted about the axis toward the target, in proportion to the angle left (at the end of
    // the step) within the braking angle.
    ComputeTurnBetweenRotations(&self->rot, target, &difference);
    ConvertMatrixToAxisAngle(&difference, &angle, &axis);
    f32 wantedSpeed = ClampToMagnitude(angle / brakingAngle * maxSpeed, maxSpeed);
    speed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->spin), Vu0::Q(axis)));
    f32 angleLeft = angle - (speed + wantedSpeed) * (dt * 0.5f);
    if (angleLeft < brakingAngle) {
        wantedSpeed = ClampToMagnitude(angleLeft / brakingAngle * maxSpeed, maxSpeed);
    }
    Vu0::Q(wantedSpin) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(wantedSpeed));
    // A torque that closes the gap between that spin and the one the step would end with, as far as
    // the acceleration allows.
    Vu0::Q(spinAfterStep) = Vu0::MulAddX(Vu0::Q(self->spin), Vu0::Q(self->spinAcceleration), Vu0::Scalar(dt));
    u128 gap = Vu0::Sub(Vu0::Q(wantedSpin), Vu0::Q(spinAfterStep));
    Vu0::Q(torque) = gap;
    f32 gapLength = Vu0::ToFpuFloat(Vu0::Length(gap));
    if (gapLength < maxAccel * dt) {
        Vu0::Q(torque) = Vu0::MulX(gap, Vu0::Scalar(1.0f / dt));
    } else {
        Vu0::Q(torque) = Vu0::MulX(gap, Vu0::Scalar(maxAccel / gapLength));
    }
    AddColliderTorque(self, &torque);
}

// Collider's capture-pose method: the pose the camera follows it by, seen from behind.
void CaptureColliderPose(Collider* self, f32 dt, ColliderPose* out)
{
    Mat3 upright;
    out->position = self->worldPos;
    out->dir = self->velocity;
    RotateMatrixUpright(&self->worldRot, NULL, &upright);
    out->heading = ArctangentOfRatio(-upright.r[0].y, -upright.r[0].x);
    out->lookAheadDistance = 100.0f;
    out->flags = 0;
    out->stampTime = g_gameClock.time;
    out->turnAxis = CAMERA_TURN_AXIS_ACROSS;
}

// Whether a part at or below this collider touches one at or below other.
s32 AreCollidersTouching(Collider* self, Collider* other)
{
    BodyContact* contact = GetContactsBetween(self, other);
    PlacedObject* body = self->root;
    for (; contact; contact = contact->next) {
        s32 ownEnd = body != contact->end[0].body;
        if (IsObjectDescendantOf(contact->end[ownEnd].part, self)
            && IsObjectDescendantOf(contact->end[1 - ownEnd].part, other)) {
            return 1;
        }
    }
    return 0;
}

// The first part that touches this collider or one of its descendants; null if none.
Collider* FindContactingPart(Collider* self)
{
    Collider* body = self->body();
    for (ContactRow* row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = body != contact->end[0].body;
            if (IsObjectDescendantOf(contact->end[ownEnd].part, self)) {
                return contact->end[1 - ownEnd].part;
            }
        }
    }
    return NULL;
}

// Collider's copy method: copies another collider into this one, which keeps its own list links, part list,
// contact table and handler and gets its own copies of the meshes and face trees.
void CopyCollider(Collider* self, Collider* other)
{
    u64 listed = (self->colliderFlags >> COLLIDER_FLAG_PART_LISTED_BIT) & 1;
    ListLink bodyLink;
    ListLink partLink;
    ListLink updatedLink;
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
    if (self->meshCopy.vertCount) {
        CopyMeshTransformed(&other->meshCopy, NULL, &self->meshCopy);
    }
    if (self->tree.nodes) {
        CloneFaceTree(&other->meshCopy, &other->tree, &self->meshCopy, &self->tree);
    }
    if (self->cameraMeshCopy.vertCount) {
        CopyMeshTransformed(&other->cameraMeshCopy, NULL, &self->cameraMeshCopy);
    }
    if (self->cameraTree.nodes) {
        CloneFaceTree(&other->cameraMeshCopy, &other->cameraTree, &self->cameraMeshCopy, &self->cameraTree);
    }
    self->touching = NULL;
    self->colliderFlags |= COLLIDER_FLAG_COPIED;
}

// The anchor's axis in the world, kept in worldAxis when the collider has a parent to turn it.
static inline Vec4* GetWorldAnchorAxis(Collider* self, VectorConstraint* anchor, Vec4* worldAxis)
{
    PlacedObject* parent = self->parent;
    if (parent) {
        Vu0::Q(*worldAxis) = Vu0::Rotate(parent->worldRot, Vu0::Q(anchor->axis));
        return worldAxis;
    }
    return &anchor->axis;
}

// Limits a vector in the world by one of the collider's anchors, whose axis is in the parent's frame, as
// ConstrainVectorByAnchor does.
void ConstrainColliderWorldVector(Collider* self, VectorConstraint* anchor, Vec4* in, Vec4* out, Vec4* removed)
{
    Vec4 worldAxis;
    Vec4 scratch;
    if (!out) {
        out = &scratch;
    }
    switch (anchor->mode) {
    case ANCHOR_FREE:
        if (out != in) {
            *out = *in;
        }
        break;
    case ANCHOR_ON_AXIS: {
        Vec4* axis = GetWorldAnchorAxis(self, anchor, &worldAxis);
        Vu0::Q(*out) = Vu0::MulX(Vu0::Q(*axis), Vu0::Dot(Vu0::Q(*in), Vu0::Q(*axis)));
        break;
    }
    case ANCHOR_OFF_AXIS: {
        Vec4* axis = GetWorldAnchorAxis(self, anchor, &worldAxis);
        Vu0::Q(*out) = Vu0::Sub(Vu0::Q(*in), Vu0::MulX(Vu0::Q(*axis), Vu0::Dot(Vu0::Q(*in), Vu0::Q(*axis))));
        break;
    }
    case ANCHOR_LOCKED:
        Vu0::Q(*out) = Vu0::Zero();
        break;
    }
    if (removed) {
        Vu0::Q(*removed) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(*out));
    }
}

// Limits the vector in as the anchor's mode says. The result goes to out and what was taken off it to
// removed, each optional.
void ConstrainVectorByAnchor(VectorConstraint* anchor, Vec4* in, Vec4* out, Vec4* removed)
{
    Vec4 scratch;
    if (!out) {
        out = &scratch;
    }
    switch (anchor->mode) {
    case ANCHOR_FREE:
        if (out != in) {
            *out = *in;
        }
        break;
    case ANCHOR_ON_AXIS:
        Vu0::Q(*out) = Vu0::MulX(Vu0::Q(anchor->axis), Vu0::Dot(Vu0::Q(*in), Vu0::Q(anchor->axis)));
        break;
    case ANCHOR_OFF_AXIS:
        Vu0::Q(*out) = Vu0::Sub(Vu0::Q(*in), Vu0::MulX(Vu0::Q(anchor->axis), Vu0::Dot(Vu0::Q(*in), Vu0::Q(anchor->axis))));
        break;
    case ANCHOR_LOCKED:
        Vu0::Q(*out) = Vu0::Zero();
        break;
    }
    if (removed) {
        Vu0::Q(*removed) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(*out));
    }
}

// Limits a vector in the parent's frame by one of the collider's anchors (ConstrainVectorByAnchor).
void ConstrainColliderVector(Collider* self, VectorConstraint* anchor, Vec4* in, Vec4* out, Vec4* removed)
{
    ConstrainVectorByAnchor(anchor, in, out, removed);
}

// Attaches the collider by the node, which wakes its body.
void AddColliderAttachment(Collider* self, ColliderAttachment* node)
{
    node->next = self->attached;
    self->attached = node;
    ResetRootRestFrames(self);
}

// Detaches the node from the collider, if it is on its list, and wakes the body.
void RemoveColliderAttachment(Collider* self, ColliderAttachment* node)
{
    ColliderAttachment** link = &self->attached;
    if (*link) {
        if (self->attached == node) {
            self->attached = node->next;
            node->next = NULL;
        } else {
            ColliderAttachment* prev;
            ColliderAttachment* next;
            do {
                prev = *link;
                next = prev->next;
                link = &prev->next;
            } while (next && next != node);
            if (next) {
                prev->next = node->next;
                node->next = NULL;
            }
        }
    }
    ResetRootRestFrames(self);
}

// The rows of m, each turned by r.
static inline Mat3 RotateRowsBy(const Mat3& r, const Mat3& m) return out
{
    Mat3 t;
    Vu0::Q(t.r[0]) = Vu0::Rotate(r, Vu0::Vec::Of(m.r[0])).q;
    out.r[0] = t.r[0];
    Vu0::Q(t.r[1]) = Vu0::RotateXyz(r, Vu0::Vec::Of(m.r[1])).q;
    out.r[1] = t.r[1];
    Vu0::Q(t.r[2]) = Vu0::Rotate(r, Vu0::Vec::Of(m.r[2])).q;
    out.r[2] = t.r[2];
}

// Collider's liquid-contact method: a collider in a liquid floats up against its gravity, is dragged by
// the flow, stops spinning, stands up on the surface and splashes.
// Bug: with no drag flowVelocity is not set, but the splashes still go by it.
void ApplyColliderLiquidContact(Collider* self, LiquidVolume* liquid, f32 dt)
{
    Vec4 flowVelocity;
    Vec4 flowSpin;
    Vec4 force;
    Vec4 spin;
    Vec4 point;
    Vec4 normal;
    f32 gains[3];
    f32 immersion = MeasureLiquidImmersion(liquid, (Character*)self, &point, &normal);
    if (immersion < 0.0001f) {
        return;
    }
    // Where waves run over the surface, take the normal of their slope.
    if (liquid->model.oscillatedParts) {
        Vec4 axes[3];       // two directions along the surface and the normal
        axes[2] = normal;
        BuildPerpendicularPair(&axes[2], &axes[0], &g_unitXVector, &g_unitZVector);
        ComputeOscillatorDisplacement(liquid->model.oscillatedParts->oscillator, 50.0f, &point, &axes[0], NULL, &axes[0], NULL);
        Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(axes[0]), Vu0::Q(axes[1])), Vu0::Q(g_unitZVector)));
    }
    f32 buoyancy;
    if (!(self->colliderFlags & COLLIDER_FLAG_GRAVITY_OFF)) {
        buoyancy = self->buoyancyFactor * liquid->buoyancyFactor;
    } else {
        buoyancy = 0.0f;
    }
    f32 drag = self->dragFactor * liquid->dragFactor;
    if (buoyancy != 0.0f) {
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-buoyancy * immersion));
        ConstrainColliderVector(self, &self->linearAnchor, &force, &force, NULL);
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
        // Drag, along and across the surface's normal apart: the velocity toward the flow's, the spin
        // toward none.
        GetLiquidFlowAtPoint(liquid, &self->worldPos, &flowVelocity, &flowSpin);
        Vu0::Q(force) = Vu0::Sub(Vu0::Q(flowVelocity), Vu0::Q(self->velocity));
        f32 upward = SplitVectorAlongAxis(&force, &normal, &along, &across);
        f32 scale = 1.0f;
        if (immersion != 1.0f && !(upward > 0.0f)) {
            scale = immersion * 0.5f + 0.5f;
        }
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_liquidVelocityGains[i] * scale * drag;
        }
        Vu0::Q(alongTarget) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(along));
        SteerColliderTowardPosition(self, NULL, NULL, &alongTarget, gains, dt);
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_liquidVelocityGains[i] * immersion * drag;
        }
        Vu0::Q(acrossTarget) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(across));
        SteerColliderTowardPosition(self, NULL, NULL, &acrossTarget, gains, dt);
        Vu0::Q(spin) = Vu0::Sub(Vu0::Q(g_zeroVector), Vu0::Q(self->spin));
        SplitVectorAlongAxis(&spin, &normal, &spinAlong, &spinAcross);
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_liquidSpinGains[i] * immersion * drag;
        }
        Vu0::Q(spinAlongTarget) = Vu0::Add(Vu0::Q(self->spin), Vu0::Q(spinAlong));
        SteerColliderTowardRotation(self, NULL, NULL, &spinAlongTarget, gains, dt);
        for (s32 i = 0; i < 3; i++) {
            gains[i] = g_liquidSpinGains[i] * drag;
        }
        Vu0::Q(spinAcrossTarget) = Vu0::Add(Vu0::Q(self->spin), Vu0::Q(spinAcross));
        SteerColliderTowardRotation(self, NULL, NULL, &spinAcrossTarget, gains, dt);
    }
    // Turn the collider's initial pose, stood up on the surface's normal, into the pose it leans toward.
    if (buoyancy != 0.0f) {
        Mat3 upright = self->initialRot;
        Mat3 tilt;
        Vec4 axis;
        Vec4 torque;
        self->descriptor()->applyFrameOffsetToPose(self, &upright, NULL);
        BuildShortestArcRotation(&g_unitZVector, &normal, &tilt);
        upright = RotateRowsBy(tilt, upright);
        f32 angle = Arccosine(Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(self->worldRot.r[2]), Vu0::Vec::Of(upright.r[2]))));
        Vu0::Set(axis, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(self->worldRot.r[2]), Vu0::Q(upright.r[2])), Vu0::Q(g_unitXVector)));
        Vu0::Q(torque) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(angle * (buoyancy * 3.0f) * immersion));
        AddColliderTorque(self, &torque);
    }
    // It splashes while it breaks a nearly level surface.
    if (immersion > 0.0f && immersion < 1.0f && normal.z > 0.9f) {
        SpawnLiquidSplashes(self, liquid, &flowVelocity, dt, &point, 0.1f,
                            ((self->boundsMax.x - self->boundsMin.x) + (self->boundsMax.y - self->boundsMin.y)) * 0.25f);
    } else if (self->desc->flags & CLASS_FLAG_CONTROLLABLE) {
        EndPlayingSound(((Controllable*)self)->splashSound, 0);
    }
}

// Collider's step-attached method: a plain collider does nothing to what it is attached to.
void IgnoreColliderAttachmentStep(Collider* self, ColliderAttachment* node, f32 dt)
{
}

// The collider class's load method: reads the collision prefix, then the placed object's own part.
void LoadCollider(Collider* self, BufferedStream* in)
{
    // The mesh and its face tree. An object that never moves uses the mesh as loaded, with no copy of its own.
    u8 shared = ReadStreamU8(in) & 1;
    self->flags = (self->flags & ~PLACED_FLAG_MESH_SHARED) | ((u64)shared << PLACED_FLAG_MESH_SHARED_BIT);
    ReadCollisionMesh(in, &self->mesh);
    self->outerRadius = self->mesh.radius;
    self->sphereRadius = self->mesh.radius;
    if (self->flags & PLACED_FLAG_MESH_SHARED) {
        self->meshCopy = self->mesh;
    } else {
        CopyMeshTransformed(&self->mesh, NULL, &self->meshCopy);
    }
    ReadFaceTree(in, &self->meshCopy, &self->tree);
    // The mass, the inertia and the center of mass.
    self->mass = ReadStreamFloat(in);
    ReadStreamRotation(in, &self->inertia);
    ReadStreamVector3(in, &self->offset);
    ScaleColliderInertia(self, 1.0f);
    // The camera fade groups' parts, the group of each tree node, then each face's strips.
    self->fadePartCount = ReadStreamU16(in);
    self->fadeParts = (FadeGroupPart*)AllocateFrontMemory(self->fadePartCount * sizeof(FadeGroupPart));
    for (s32 i = 0; i < self->fadePartCount; i++) {
        FadeGroupPart* entry = &self->fadeParts[i];
        entry->group = ReadStreamS16(in);
        entry->part = ReadStreamU16(in);
    }
    s32 nodeGroupCount = ReadStreamU32(in);
    self->nodeFadeGroups = (s32*)AllocateFrontMemory(nodeGroupCount * sizeof(s32));
    for (s32 j = 0; j < nodeGroupCount; j++) {
        self->nodeFadeGroups[j] = ReadStreamS16(in);
    }
    self->faceStripCount = ReadStreamU32(in);
    self->faceStrips = (FaceStripRef*)AllocateFrontMemory(self->faceStripCount * sizeof(FaceStripRef));
    for (s32 i = 0; i < self->faceStripCount; i++) {
        FaceStripRef* entry = &self->faceStrips[i];
        entry->part = ReadStreamS16(in);
        entry->strip = ReadStreamS16(in);
    }
    if (self->faceStripCount > 0) {
        self->faceStarts = (s32*)AllocateFrontMemory((self->meshCopy.faceCount + 1) * sizeof(s32));
        for (s32 j = 0; j <= self->meshCopy.faceCount; j++) {
            self->faceStarts[j] = ReadStreamS16(in);
        }
    }
    // The camera's mesh and its face tree.
    ReadCollisionMesh(in, &self->cameraMesh);
    if (self->flags & PLACED_FLAG_MESH_SHARED) {
        self->cameraMeshCopy = self->cameraMesh;
    } else {
        CopyMeshTransformed(&self->cameraMesh, NULL, &self->cameraMeshCopy);
    }
    ReadFaceTree(in, &self->cameraMeshCopy, &self->cameraTree);
    LoadPlacedObject(self, in);
    SetColliderPartListed(self, 1);
    self->descriptor()->savePreviousPosition(self);
    if (!self->parent) {
        self->descriptor()->updateBounds(self);
        InitContactPairFlags(self->world, self);
    }
}

// Property load: makes the collider a sphere of that radius instead of its mesh.
void SetColliderSphereRadius(Collider* self, f32 radius)
{
    self->colliderFlags |= COLLIDER_FLAG_SPHERE;
    self->sphereRadius = radius;
}

// Property load: locks both anchors.
void LockColliderAnchors(Collider* self)
{
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Gets the mode and the axis of an anchor preset.
void GetAnchorPreset(s32 index, s32* mode, Vec4* axis)
{
    *mode = g_anchorPresets[index].mode;
    *axis = *g_anchorPresets[index].axis;
}

// Property setter and load: gives the linear anchor a preset, its axis turned by the collider's rotation.
void SetColliderLinearAnchorPreset(Collider* self, s32 index)
{
    Vec4 axis;
    Vec4 presetAxis;
    s32 mode;
    GetAnchorPreset(index, &mode, &presetAxis);
    Vu0::Q(axis) = Vu0::Rotate(self->rot, Vu0::Q(presetAxis));
    SetColliderAnchors(self, mode, &axis, self->angularAnchor.mode, &self->angularAnchor.axis);
}

// Property setter and load: gives the angular anchor a preset, its axis turned by the collider's rotation.
void SetColliderAngularAnchorPreset(Collider* self, s32 index)
{
    Vec4 axis;
    Vec4 presetAxis;
    s32 mode;
    GetAnchorPreset(index, &mode, &presetAxis);
    Vu0::Q(axis) = Vu0::Rotate(self->rot, Vu0::Q(presetAxis));
    SetColliderAnchors(self, self->linearAnchor.mode, &self->linearAnchor.axis, mode, &axis);
}

// Property load: whether the collider is an obstacle to the camera (COLLIDER_FLAG_CAMERA_CLASS_SHIFT).
void SetColliderCameraClass(Collider* self, u32 cameraClass)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_CAMERA_CLASS_MASK)
        | ((u64)(cameraClass & 0xF) << COLLIDER_FLAG_CAMERA_CLASS_SHIFT);
}

// Property setter and load: whether the collider passes through fixed bodies.
void SetColliderIgnoresLocked(Collider* self, u32 ignores)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_IGNORES_LOCKED)
        | ((u64)(ignores & 1) << COLLIDER_FLAG_IGNORES_LOCKED_BIT);
}

// Property load: sets a flag that has no effect.
void SetColliderUnusedFlag(Collider* self, s32 value)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_UNUSED) | ((u64)(value & 1) << COLLIDER_FLAG_UNUSED_BIT);
}

// Property setter and load: what the collider's surface is made of, for its contacts' friction and bounce.
void SetColliderSurfaceKind(Collider* self, u8 kind)
{
    self->surfaceKind = kind;
}

// Sets whether Sly can hang from the collider's ledges (COLLIDER_FLAG_LEDGE_CLASS_SHIFT).
void SetColliderLedgeClass(Collider* self, u32 ledgeClass)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LEDGE_CLASS_MASK)
        | ((u64)(ledgeClass & 0xF) << COLLIDER_FLAG_LEDGE_CLASS_SHIFT);
}

// Collider's send-notification method: tells the collider's listeners, then what it is attached to.
void SendColliderNotification(Collider* self, s32 kind, void* arg)
{
    SendObjectNotification(self, kind, arg);
    ColliderAttachment* next;
    for (ColliderAttachment* node = self->attached; node; node = next) {
        next = node->next;
        Collider* owner = node->owner;
        if (owner != self && owner->desc->handleNotification) {
            owner->desc->handleNotification(owner, kind, arg);
        }
    }
}

// How far up a contact's normal must point, from the collider's side, for the contact to be a floor.
#define FLOOR_NORMAL_MIN_Z 0.7f

// The body's contact with a floor, the lowest when there are several; null if none. With part, only
// that part's contacts count. *outEnd (optional) gets which end of the contact is the body's.
BodyContact* FindColliderFloorContact(Collider* self, Collider* part, s32* outEnd)
{
    BodyContact* lowest = NULL;
    s32 lowestEnd = 0;
    f32 lowestZ = F32_MAX;
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != self;
            if (part && contact->end[ownEnd].part != part) {
                continue;
            }
            f32 normalZ = contact->normal.z;
            if (!(ownEnd == 0 ? FLOOR_NORMAL_MIN_Z < normalZ : normalZ < -FLOOR_NORMAL_MIN_Z)) {
                continue;
            }
            f32 z = contact->end[ownEnd].point.z;
            if (z < lowestZ) {
                lowestZ = z;
                lowestEnd = ownEnd;
                lowest = contact;
            }
        }
    }
    if (outEnd) {
        *outEnd = lowestEnd;
    }
    return lowest;
}

// Property setter and load: whether the body is free of gravity.
void SetColliderGravityDisabled(Collider* self, s32 disabled)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_GRAVITY_OFF)
        | ((u64)(disabled & 1) << COLLIDER_FLAG_GRAVITY_OFF_BIT);
}

// Property setter and load: whether nothing touches the collider or its descendants.
void SetColliderBodyUntouchable(Collider* self, s32 untouchable)
{
    u64 bit = (u64)(untouchable & 1) << COLLIDER_FLAG_BODY_UNTOUCHABLE_BIT;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_BODY_UNTOUCHABLE) | bit;
    DropColliderContacts(self, untouchable ? CONTACT_DROP_TREE : CONTACT_DROP_NONE);
}

// Property setter and load: whether nothing touches the collider itself.
void SetColliderPartUntouchable(Collider* self, s32 untouchable)
{
    u64 bit = (u64)(untouchable & 1) << COLLIDER_FLAG_PART_UNTOUCHABLE_BIT;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_PART_UNTOUCHABLE) | bit;
    DropColliderContacts(self, untouchable ? CONTACT_DROP_PART : CONTACT_DROP_NONE);
}

// Property setter and load: whether the collider's fast motions are not swept for contacts.
void SetColliderSweepDisabled(Collider* self, s32 disabled)
{
    u64 bit = (u64)(disabled & 1) << COLLIDER_FLAG_NO_SWEEP_BIT;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_NO_SWEEP) | bit;
    DropColliderContacts(self, disabled ? CONTACT_DROP_SWEPT : CONTACT_DROP_NONE);
}

// Works out which object handles the contacts of this collider and its descendants (Collider::handler):
// the nearest from it up whose class has a contact method.
void ResolveContactHandler(Collider* self)
{
    ListFrame frame;
    const ColliderDescriptor* desc = self->descriptor();
    if (desc->handleContact || desc->computeContactMaterial || desc->resolveContact || desc->clampContactLimit) {
        self->handler = self;
    } else {
        Collider* parent = (Collider*)self->parent;
        if (parent) {
            self->handler = parent->handler;
        } else {
            self->handler = NULL;
        }
    }
    for (Collider* child = (Collider*)self->children.head; child; child = (Collider*)child->next) {
        if (child->desc->flags & CLASS_FLAG_COLLIDER) {
            ResolveContactHandler(child);
        }
    }
}

// Finds the object that handles a part's contacts with the contact method at methodOffset in
// ColliderDescriptor: the nearest contact handler from the part up whose class has the method; null if none does.
Collider* FindContactHandler(Collider* part, s32 methodOffset)
{
    Collider* handler;
    while (part && (handler = part->handler)) {
        void* method = *(void**)((u8*)handler->desc + methodOffset);
        if (method) {
            return handler;
        }
        part = (Collider*)handler->parent;
    }
    return NULL;
}

// Recomputes the flags that sum up the anchors (COLLIDER_FLAG_ANCHORS_LOCKED, _LOCKED_TO_BODY and
// _TREE_LOCKED) of a collider and its descendants.
void UpdateAnchorModeFlags(Collider* self)
{
    ListFrame frame;
    s32 locked = self->linearAnchor.mode == ANCHOR_LOCKED && self->angularAnchor.mode == ANCHOR_LOCKED;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_ANCHORS_LOCKED)
        | ((u64)locked << COLLIDER_FLAG_ANCHORS_LOCKED_BIT);
    s32 treeLocked = locked & 1;
    s32 lockedToBody = 0;
    if (self->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) {
        if (!self->parent || (((Collider*)self->parent)->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY)) {
            lockedToBody = 1;
        }
    }
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LOCKED_TO_BODY)
        | ((u64)lockedToBody << COLLIDER_FLAG_LOCKED_TO_BODY_BIT);
    for (Collider* child = (Collider*)self->children.head; child; child = (Collider*)child->next) {
        if (child->desc->flags & CLASS_FLAG_COLLIDER) {
            UpdateAnchorModeFlags(child);
            if (!(child->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                treeLocked = 0;
            }
        }
    }
    u64 wasTreeLocked = (self->colliderFlags >> COLLIDER_FLAG_TREE_LOCKED_BIT) & 1;
    if (wasTreeLocked != (u64)treeLocked) {
        self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_TREE_LOCKED)
            | ((u64)(treeLocked & 1) << COLLIDER_FLAG_TREE_LOCKED_BIT);
        if (!self->parent && self->root) {
            InitContactPairFlags(self->world, self);
        }
    }
}

// Property getter: adds each part touching this collider to a script list, once. Returns 0 when the list is
// full.
s32 CollectContactingPartsToScriptList(Collider* self, void* list)
{
    Collider* body = self->body();
    for (ContactRow* row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (contact->end[ownEnd].part == self) {
                Collider* other = contact->end[1 - ownEnd].part;
                if (!IsValueInScriptList((ScriptListBuilder*)list, &other)
                    && !AppendValueToScriptList((ScriptListBuilder*)list, &other)) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

// Lists, once each, the parts touching this collider or its descendants, in an array in back memory. Returns
// their number, which also goes to *outCount.
s32 CollectContactingParts(Collider* self, s32* outCount, Collider*** outParts)
{
    Collider* body = self->body();
    ContactRow* row;
    BodyContact* contact;
    s32 count = 0;
    // As many parts as contacts, at most
    for (row = body->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (IsObjectDescendantOf(contact->end[ownEnd].part, self)) {
                count++;
            }
        }
    }
    Collider** parts = (Collider**)AllocateBackMemory(count * sizeof(Collider*));
    Collider** end = parts;
    for (row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (IsObjectDescendantOf(contact->end[ownEnd].part, self)) {
                Collider* other = contact->end[1 - ownEnd].part;
                Collider** seen;
                for (seen = parts; seen < end; seen++) {
                    if (*seen == other) {
                        break;
                    }
                }
                if (seen >= end) {
                    *end++ = other;
                }
            }
        }
    }
    *outParts = parts;
    s32 partCount = end - parts;
    *outCount = partCount;
    return partCount;
}

// Whether part is on a touching list.
s32 IsInTouchingList(TouchedPartLink* list, Collider* part)
{
    for (; list; list = list->next) {
        if (list->part == part) {
            return 1;
        }
    }
    return 0;
}

// Fires the script events of the parts that began or stopped touching the collider since the last call,
// and rebuilds its touching list from the contacts it has now.
void UpdateTouchingParts(Collider* self)
{
    Collider* body = self->body();
    ContactRow* row;
    BodyContact* contact;
    TouchedPartLink* link;
    TouchedPartLink* last;
    Collider* other;
    void* args;
    for (row = body->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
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
    for (link = self->touching; link; link = link->next) {
        s32 found = 0;
        for (row = body->contacts->head; row && !found; row = row->next) {
            for (contact = row->head; contact && !found; contact = contact->next) {
                s32 ownEnd = contact->end[0].body != body;
                if (contact->end[ownEnd].part == self) {
                    other = contact->end[1 - ownEnd].part;
                    if (other == link->part) {
                        found = 1;
                    }
                }
            }
        }
        if (!found) {
            args = link;
            TriggerScriptEvent(self, SCRIPT_EVENT_TOUCH_END, 1, &args);
        }
    }
    ReleaseTouchedPartLinks(self->world, self->touching);
    self->touching = NULL;
    for (row = body->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            s32 ownEnd = contact->end[0].body != body;
            if (contact->end[ownEnd].part == self) {
                other = contact->end[1 - ownEnd].part;
                TouchedPartLink* added = TakeTouchedPartLink(self->world);
                added->part = other;
                if (self->touching) {
                    last->next = added;
                } else {
                    self->touching = added;
                }
                last = added;
            }
        }
    }
}

// Collider's prepare-hit method: a plain collider deals no hit to what touches it.
s32 PrepareColliderHit(Collider* self, BodyContact* contact, HitRequest* hit)
{
    return 0;
}

// Gives the collider a deforming mesh's motion if it has none: its vertices at rest, and each face's
// corners, found from its edges.
void InitColliderMeshMotion(Collider* self)
{
    Vec4 edge1;
    Vec4 edge2;
    Vec4 normal;
    if (self->meshMotion) {
        return;
    }
    PushBackMemoryMark();
    MeshMotion* motion = (MeshMotion*)AllocateFrontMemory(sizeof(MeshMotion));
    self->meshMotion = motion;
    motion->velocity = (Vec4*)AllocateZeroedFrontMemory(self->meshCopy.vertCount * sizeof(Vec4));
    motion->accel = (Vec4*)AllocateZeroedFrontMemory(self->meshCopy.vertCount * sizeof(Vec4));
    motion->tris = (MeshMotion::Tri*)AllocateZeroedFrontMemory(self->meshCopy.faceCount * sizeof(MeshMotion::Tri));
    s32* cornerCounts = (s32*)AllocateZeroedBackMemory(self->meshCopy.faceCount * sizeof(s32));
    MeshMotion::Tri* tri;
    s32 f;
    // The three different vertices of the edges that bound each face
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
    // In the order that turns about the face's normal
    Vec4* verts = self->mesh.verts;
    for (f = 0; f < self->meshCopy.faceCount; f++) {
        tri = &motion->tris[f];
        MeshFace* face = &self->mesh.faces[f];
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

// Moves the vertices of a deforming mesh over dt and recomputes the bounding radius and the faces' planes.
void AdvanceColliderMeshMotion(Collider* self, f32 dt)
{
    Vec4 edge1;
    Vec4 edge2;
    Vec4* verts = self->mesh.verts;
    Vec4* vel = self->meshMotion->velocity;
    Vec4* acc = self->meshMotion->accel;
    f32 farthestSq = 0.0f;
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
    MeshFace* faces = self->mesh.faces;
    MeshMotion::Tri* tri = self->meshMotion->tris;
    for (s32 i = 0; i < self->mesh.faceCount; i++) {
        MeshFace* face = &faces[i];
        Vu0::Q(edge1) = Vu0::Sub(Vu0::Q(verts[tri[i].i[1]]), Vu0::Q(verts[tri[i].i[0]]));
        Vu0::Q(edge2) = Vu0::Sub(Vu0::Q(verts[tri[i].i[2]]), Vu0::Q(verts[tri[i].i[0]]));
        Vu0::Q(face->normal) = Vu0::Cross(Vu0::Q(edge1), Vu0::Q(edge2));
        Vu0::Q(face->normal) = Vu0::DivX(Vu0::Q(face->normal), Vu0::Sqrt(Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(face->normal))));
        Vu0::StoreX(face->dist, Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(verts[face->ref])));
    }
}

// Collider's move method: moves the vertices of a deforming mesh too.
void MoveCollider(Collider* self, f32 dt, s32 parentMoved)
{
    if (self->meshMotion) {
        AdvanceColliderMeshMotion(self, dt);
    }
    MovePlacedObject(self, dt, parentMoved);
}

// Knocks the collider at position with something moving at velocity: solves a contact between the two that
// pushes with strength at most.
void KnockCollider(Collider* self, f32 strength, Vec4* position, Vec4* velocity)
{
    Vec4 ownVelocity;
    Vec4 dir;
    Collider* group[1];
    ComputeObjectMotionInFrame(self, NULL, position, &ownVelocity, NULL, NULL, NULL);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(*velocity), Vu0::Q(ownVelocity)), Vu0::Q(g_unitZVector)));
    BodyContact* contact = NULL;
    CreatePooledContact(self, NULL, position, &dir, 0.0f, CONTACT_KIND_BOUNDED, NULL, NULL, &contact);
    contact->end[1].velocity = *velocity;
    contact->bounce = 0.0f;
    contact->friction = 1.0f;
    contact->limit = strength;
    ComputeContactVelocities(self->world, 1, &contact);
    group[0] = (Collider*)self->root;
    SolveContacts(self->world, 1, group, 1, &contact, 0.0f, SOLVE_VELOCITY);
    FreePooledContactChain(self->world, contact);
}

// The launch velocity that carries the collider to target under its own gravity, over a peak that is rise
// higher than the higher of the two ends. It climbs to the peak by v^2 = -2 g h, and the flight takes until
// the later root of g/2 t^2 + v t + (z0 - z1) = 0.
void ComputeColliderJumpVelocity(Collider* self, Vec4* target, Vec4* velocity, f32 rise)
{
    f32 times[4];
    f32 peakBase = MaxF(target->z, self->worldPos.z);
    velocity->z = Fpu::Sqrt(self->gravity.z * ((peakBase + rise - self->worldPos.z) * -2.0f));
    SolveQuadratic(self->gravity.z * 0.5f, velocity->z, self->worldPos.z - target->z, times);
    f32 dx = target->x - self->worldPos.x;
    f32 firstTime = times[0];
    f32 secondTime = times[1];
    f32 flightTime = MaxF(secondTime, firstTime);
    velocity->x = dx / flightTime;
    velocity->y = (target->y - self->worldPos.y) / flightTime;
}

// Collider's object-event method: takes any event, and a knock moves it.
s32 HandleColliderObjectEvent(Collider* self, ObjectEvent* event)
{
    if (event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) {
        KnockCollider(self, event->strength, &event->pos, &event->velocity);
    }
    return event->eventFlags != 0;
}

// Makes this collider a deforming copy of src's mesh, placed as src is, with room for extraVerts more
// vertices.
void CopyColliderMeshesInFrame(Collider* self, Collider* src, s32 extraVerts)
{
    Mat4A frame;
    CollisionMesh mesh;
    BuildMatrixFromRotationAndTranslation(&src->pos, &src->rot, &frame);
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
    mesh.vertCount += extraVerts;
    CopyMeshTransformed(&mesh, &frame, &self->mesh);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &frame);
    CopyMeshTransformed(&self->mesh, &frame, &self->meshCopy);
    self->stateBits = 0;
    CloneFaceTree(&src->meshCopy, &src->tree, &self->meshCopy, &self->tree);
    CloneFaceTree(&src->cameraMeshCopy, &src->cameraTree, &self->cameraMeshCopy, &self->cameraTree);
    InitColliderMeshMotion(self);
}

// Goes through a body's contacts as the parts it touches ask (ColliderPartMode of the part or its nearest
// ancestor with one): those to hand out go to *out, those to drop are freed.
void ExtractContactsByPartMode(Collider* self, BodyContact** out)
{
    BodyContact* dropped = NULL;
    if (self->root != self) {
        return;
    }
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        BodyContact** at = &row->head;
        BodyContact* contact;
        while ((contact = *at)) {
            s32 ownEnd = contact->end[0].body != self;
            Collider* part = contact->end[1 - ownEnd].part;
            while (part && part->partMode == PART_MODE_NONE) {
                part = (Collider*)part->parent;
            }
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
        *row->mirrorHead = row->head;
    }
    FreePooledContactChain(self->world, dropped);
}

// Whether the point lies inside the collider's sphere or mesh.
s32 IsPointInsideCollider(Collider* self, Vec4* point)
{
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
        s32 inside = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*point), Vu0::Q(self->worldPos)))) < self->sphereRadius;
        if (inside) {
            return 1;
        }
    }
    if (self->tree.nodes && FindFaceTreeNodeForPoint(point, self->tree.nodes) != 0) {
        return 1;
    }
    return 0;
}

// Property setter and load: whether Sly is never put back at a place on this collider (Player::safePlaces).
void SetColliderUnsafePlace(Collider* self, u32 unsafe)
{
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_UNSAFE_PLACE)
        | ((u64)(unsafe & 1) << COLLIDER_FLAG_UNSAFE_PLACE_BIT);
}

// Property getter of SetColliderUnsafePlace.
void GetColliderUnsafePlace(Collider* self, u32* out)
{
    *out = (u32)(self->colliderFlags >> COLLIDER_FLAG_UNSAFE_PLACE_BIT) & 1;
}

// Collider's number-parts method: lists the collider and its descendants in parts, each at its number
// (Collider::partIndex), a parent before its children.
void NumberColliderParts(Collider* self, s32* count, Collider** parts)
{
    ListFrame frame;
    self->partIndex = *count;
    parts[*count] = self;
    (*count)++;
    for (Collider* child = (Collider*)self->children.head; child; child = (Collider*)child->next) {
        if (child->desc->flags & CLASS_FLAG_COLLIDER) {
            child->descriptor()->numberParts(child, count, parts);
        }
    }
}

// The velocity at a point in the world of a part that moves by row.
void ComputeColliderPointVelocity(Collider* part, Vec4* point, ImpulseRow* row, Vec4* out)
{
    u128 offset = Vu0::Sub(Vu0::Q(*point), Vu0::Q(part->worldPos));
    Vu0::Q(*out) = Vu0::Add(Vu0::Q(row->linear), Vu0::Cross(Vu0::Q(row->angular), offset));
}

// Collider's impulse-response method: how a unit impulse of a solver item at one end of a contact changes
// the velocity and spin of the part there and of each of its ancestors (rows by part number), before
// what they pass on to their children. With r the point's offset from the part, linear = push / mass and
// angular = inertia^-1 (r x push), as far as the part's anchors let it move; what the linear anchor
// holds back pushes the parent.
void ComputeColliderImpulseResponse(Collider* self, s32 passFlags, BodyContact* contact, s32 endIndex,
                                    ActiveSetItem* item, ImpulseRow* rows)
{
    Vec4 push;
    Vec4 linear;
    Vec4 torque;
    Vec4 invMass;
    ContactEnd* end = &contact->end[endIndex];
    // The two ends take equal and opposite impulses.
    if (endIndex == 0) {
        push = item->axis;
    } else {
        Vu0::Q(linear) = Vu0::FromFloat(-1.0f);
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(item->axis), Vu0::Q(linear));
    }
    for (Collider* part = contact->end[endIndex].part; part; part = (Collider*)part->parent) {
        if (part->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) {
            if (part->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) {
                break;
            }
            continue;
        }
        ImpulseRow* row = &rows[part->partIndex];
        Vu0::Set(torque, Vu0::Cross(Vu0::Sub(Vu0::Q(end->point), Vu0::Q(part->worldPos)), Vu0::Q(push)));
        ConstrainColliderWorldVector(part, &part->linearAnchor, &push, &linear, &push);
        Vu0::Q(invMass) = Vu0::FromFloat(1.0f / part->mass);
        Vu0::Q(row->linear) = Vu0::MulX(Vu0::Q(linear), Vu0::Q(invMass));
        ApplyColliderInverseInertia(part, &torque, &row->angular);
        ConstrainColliderWorldVector(part, &part->angularAnchor, &row->angular, &row->angular, NULL);
    }
}

// Collider's child-rows method: adds to each part's row the motion its parent's row gives it: the parent's
// velocity at the part's position and its spin, as far as the part's anchors do not let it move freely.
// A part that turns freely about a point off its center (offset) also swings.
void AddParentVelocityToChildRows(Collider* self, s32 passFlags, s32 partCount, Collider** parts, ImpulseRow* rows)
{
    Vec4 vel;
    Vec4 spin;
    Vec4 localVel;
    Vec4 axis;
    Vec4 inertiaAxis;
    Vec4 worldOffset;
    Vec4 swing;
    // Parents come before their children, the body first
    for (s32 i = 1; i < partCount; i++) {
        Collider* part = parts[i];
        Collider* parent = (Collider*)part->parent;
        ImpulseRow* row = &rows[part->partIndex];
        ImpulseRow* parentRow = &rows[parent->partIndex];
        ComputeColliderPointVelocity(parent, &part->worldPos, parentRow, &vel);
        if (part->colliderFlags & COLLIDER_FLAG_ANCHORS_LOCKED) {
            Vu0::Q(row->linear) = Vu0::Add(Vu0::Vec::Of(row->linear), Vu0::Vec::Of(vel)).q;
            Vu0::Q(row->angular) = Vu0::Add(Vu0::Vec::Of(row->angular), Vu0::Vec::Of(parentRow->angular)).q;
            continue;
        }
        ConstrainColliderWorldVector(part, &part->linearAnchor, &vel, NULL, &vel);
        ConstrainColliderWorldVector(part, &part->angularAnchor, &parentRow->angular, NULL, &spin);
        if (part->angularAnchor.mode != ANCHOR_LOCKED) {
            if (!IsVectorNegligible(Vu0::Vec::Of(part->offset).q, 0.0001f)) {
                // The axis the velocity turns the offset about, in the part's frame...
                const u128& fallback = Vu0::Q(g_zeroVector);
                Vu0::Q(localVel) = Vu0::RotateTransposed(part->worldRot, Vu0::Vec::Of(vel)).q;
                Vu0::Q(axis) = Vu0::Cross(Vu0::Vec::Of(part->offset), Vu0::Vec::Of(localVel)).q;
                Vu0::Vec axisLength = Vu0::Length(Vu0::Vec::Of(axis));
                if (Vu0::ToFloat(axisLength) < 0.0001f) {
                    Vu0::Set(axis, fallback);
                } else {
                    Vu0::Set(axis, Vu0::DivX(Vu0::Vec::Of(axis), axisLength).q);
                }
                // ...and the spin about it: (v x r) / |r|^2, scaled by m / (m + I_axis / |offset|^2).
                if (Vu0::ToFloat(axisLength) > 0.0001f) {
                    Vu0::Q(inertiaAxis) = Vu0::RotateXyz(part->inertia, Vu0::Vec::Of(axis)).q;
                    f32 axisInertia = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(inertiaAxis), Vu0::Vec::Of(axis)));
                    f32 offsetSq = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(part->offset), Vu0::Vec::Of(part->offset)));
                    f32 mass = part->mass;
                    Vu0::Q(worldOffset) = Vu0::Rotate(part->worldRot, Vu0::Vec::Of(part->offset)).q;
                    f32 worldOffsetSq = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(worldOffset), Vu0::Vec::Of(worldOffset)));
                    Vu0::Q(swing) = Vu0::Cross(Vu0::Vec::Of(vel), Vu0::Vec::Of(worldOffset)).q;
                    Vu0::Q(swing) = Vu0::MulX(Vu0::Vec::Of(swing),
                                              Vu0::Vec::Scalar(mass / (mass + axisInertia / offsetSq) / worldOffsetSq)).q;
                    ConstrainColliderWorldVector(part, &part->angularAnchor, &swing, &swing, NULL);
                    Vu0::Q(spin) = Vu0::Add(Vu0::Vec::Of(spin), Vu0::Vec::Of(swing)).q;
                }
            }
        }
        Vu0::Q(row->linear) = Vu0::Add(Vu0::Vec::Of(row->linear), Vu0::Vec::Of(vel)).q;
        Vu0::Q(row->angular) = Vu0::Add(Vu0::Vec::Of(row->angular), Vu0::Vec::Of(spin)).q;
    }
}

// Lets the handler of each end of a contact limit its solver item (clampContactLimit).
static inline void LimitContactItemByHandlers(BodyContact* contact, ActiveSetItem* item, s32 passFlags, f32 dt)
{
    for (s32 end = 0; end < 2; end++) {
        Collider* handler = FindContactHandler(contact->end[end].part, offsetof(ColliderDescriptor, clampContactLimit));
        if (handler && handler->descriptor()->clampContactLimit) {
            handler->descriptor()->clampContactLimit(handler, passFlags, item, end, dt);
        }
    }
}

// How fast a contact's ends part along its normal, negative while they close.
static inline u128 GetContactSpeedAlongNormal(BodyContact* contact)
{
    return Vu0::Dot(Vu0::Q(contact->relativeVelocity), Vu0::Q(contact->normal));
}

// The most parts a body may have.
#define MAX_BODY_PARTS 48

// Solves the contacts between a set of bodies with the active-set solver, in the passes flags asks for
// (ContactSolveFlag) and the contacts need: SOLVE_DEPTH pushes the bodies apart and moves them at once,
// SOLVE_HALF_STEP and SOLVE_VELOCITY change their velocities, with friction.
void SolveContacts(World* world, s32 bodyCount, Collider** bodies, s32 contactCount, BodyContact** contacts, f32 dt, s32 flags)
{
    ActiveSetSolver solver;
    s32 i;
    // The depth pass is needed by a contact deeper than 2 (a two-sided one off by 0.1), the velocity pass
    // by one that closes faster than 5
    if (flags & SOLVE_HALF_STEP) {
        if (contactCount == 0) {
            return;
        }
    } else {
        if (flags & SOLVE_DEPTH) {
            for (i = 0; i < contactCount; i++) {
                BodyContact* contact = contacts[i];
                if (contact->kind == CONTACT_KIND_TWO_SIDED) {
                    if (fabsf(contact->depth) > 0.1f) {
                        break;
                    }
                } else if (contact->depth < -2.0f) {
                    break;
                }
            }
            if (i >= contactCount) {
                flags &= ~SOLVE_DEPTH;
            }
        }
        if (flags & SOLVE_VELOCITY) {
            for (i = 0; i < contactCount; i++) {
                BodyContact* contact = contacts[i];
                if (contact->kind == CONTACT_KIND_TWO_SIDED) {
                    if (fabsf(Vu0::ToFloat(GetContactSpeedAlongNormal(contact))) > 5.0f) {
                        break;
                    }
                } else if (Vu0::ToFloat(GetContactSpeedAlongNormal(contact)) < -5.0f) {
                    break;
                }
            }
            if (i >= contactCount) {
                flags &= ~SOLVE_VELOCITY;
            }
        }
        if (flags == 0) {
            return;
        }
    }
    // Number the bodies, their parts and the contacts, and make a solver item per contact along its normal
    PushBackMemoryMark();
    Collider*** parts = (Collider***)AllocateBackMemory(bodyCount * sizeof(Collider**));
    s32* partCounts = (s32*)AllocateBackMemory(bodyCount * sizeof(s32));
    FillMemory(partCounts, 0, bodyCount * sizeof(s32));
    for (s32 k = 0; k < bodyCount; k++) {
        Collider* body = bodies[k];
        body->solverIndex = k;
        parts[k] = (Collider**)AllocateBackMemory(MAX_BODY_PARTS * sizeof(Collider*));
        body->descriptor()->numberParts(body, &partCounts[k], parts[k]);
    }
    for (i = 0; i < contactCount; i++) {
        contacts[i]->groupIndex = i;
    }
    InitActiveSetSolver(&solver, contactCount);
    for (i = 0; i < contactCount; i++) {
        BodyContact* contact = contacts[i];
        ActiveSetItem* item = GetSolverItem(&solver, i);
        item->contact = contact;
        item->axis = contact->normal;
        switch (contact->kind) {
        case CONTACT_KIND_TWO_SIDED:
            item->kind = ACTIVE_SET_KIND_EQUALITY;
            break;
        case CONTACT_KIND_BOUNDED:
            item->kind = ACTIVE_SET_KIND_CONTACT;
            item->bounded = 1;
            item->limit = contact->limit;
            break;
        default:
            item->kind = ACTIVE_SET_KIND_CONTACT;
            break;
        }
        AddActiveSetItem(&solver, item);
    }
    // Depth pass: the items' x are displacements. One-sided contacts may stay pressed in by up to 1,
    // two-sided ones end at 0
    if (flags & SOLVE_DEPTH) {
        for (s32 j = 0; j < contactCount; j++) {
            ActiveSetItem* item = GetSolverItem(&solver, j);
            BodyContact* contact = contacts[j];
            if (item->kind == ACTIVE_SET_KIND_EQUALITY) {
                item->residual = contact->depth;
            } else {
                item->residual = contact->depth + 1.0f;
            }
            LimitContactItemByHandlers(contact, item, SOLVE_DEPTH | SOLVE_ITEM_NORMAL, dt);
        }
        RunActiveSetSolver(&solver, SOLVE_DEPTH, contactCount, contacts, partCounts, parts);
        ApplySolvedImpulsesToParts(&solver, bodyCount, partCounts, parts, 100.0f, 1.0f);
        for (s32 j = 0; j < bodyCount; j++) {
            bodies[j]->descriptor()->applyPendingMove(bodies[j], 0);
        }
        if (flags == SOLVE_DEPTH) {
            goto done;
        }
        ResetActiveSetSolver(&solver);
    }
    if (flags & SOLVE_HALF_STEP) {
        // Half-step pass: no contact goes on closing, and none bounces
        RefreshContactEndPoints(world, contactCount, contacts);
        ComputeContactVelocities(world, contactCount, contacts);
        for (s32 j = 0; j < contactCount; j++) {
            ActiveSetItem* item = GetSolverItem(&solver, j);
            BodyContact* contact = contacts[j];
            Vu0::StoreX(item->residual, GetContactSpeedAlongNormal(contact));
            LimitContactItemByHandlers(contact, item, SOLVE_HALF_STEP | SOLVE_ITEM_NORMAL, dt);
        }
    } else {
        // Velocity pass: a contact that closes at speed v leaves at -e v, e its bounce give or take 10%
        for (s32 j = 0; j < contactCount; j++) {
            BodyContact* contact = contacts[j];
            ActiveSetItem* item = GetSolverItem(&solver, j);
            Vu0::StoreX(contact->closingSpeed, GetContactSpeedAlongNormal(contact));
            f32 bounce = RandomFloatInRange(0.9f, 1.1f);
            item->residual = contact->closingSpeed * (contact->bounce * bounce + 1.0f);
            LimitContactItemByHandlers(contact, item, SOLVE_VELOCITY | SOLVE_ITEM_NORMAL, dt);
        }
    }
    AddFrictionItemsAndSolve(&solver, flags & ~SOLVE_DEPTH, contactCount, contacts, partCounts, parts, dt);
    if (flags & SOLVE_HALF_STEP) {
        ApplySolvedImpulsesToParts(&solver, bodyCount, partCounts, parts, 5000.0f, 50.0f);
    } else {
        ApplySolvedImpulsesToParts(&solver, bodyCount, partCounts, parts, 5000.0f, 50.0f);
    }
done:
    for (i = 0; i < bodyCount; i++) {
        Collider* body = bodies[i];
        body->solverIndex = -1;
        if (flags & SOLVE_HALF_STEP) {
            body->descriptor()->applyPendingImpulseHalfStep(body, 0);
        } else if (flags & SOLVE_VELOCITY) {
            body->descriptor()->applyPendingImpulse(body, 0);
        }
        for (s32 j = 0; j < partCounts[i]; j++) {
            parts[i][j]->partIndex = -1;
        }
    }
    if (flags & SOLVE_HALF_STEP) {
        for (i = 0; i < contactCount; i++) {
            contacts[i]->push = solver.items[i].x;
        }
    } else if (flags & SOLVE_VELOCITY) {
        for (i = 0; i < contactCount; i++) {
            contacts[i]->impulse = solver.items[i].x;
        }
    }
    PopBackMemoryMark();
}

// Gathers the contacts of a group of bodies, each once, up to cap of them. Returns their number. Contacts
// with a body marked before the call (COLLIDER_FLAG_MARKED) are left out.
s32 CollectGroupContacts(s32 count, Collider** bodies, s32 cap, BodyContact** out)
{
    s32 contactCount = 0;
    s32 i;
    Collider* body;
    for (i = 0; i < count; i++) {
        body = bodies[i];
        body->colliderFlags |= COLLIDER_FLAG_MARKED;
        for (BodyContact* contact = body->extraContacts; contact; contact = contact->next) {
            if (contactCount >= cap) {
                goto full;
            }
            out[contactCount++] = contact;
        }
        for (ContactRow* row = body->contacts->head; row; row = row->next) {
            if (row->other->colliderFlags & COLLIDER_FLAG_MARKED) {
                continue;
            }
            for (BodyContact* contact = row->head; contact; contact = contact->next) {
                if (contactCount >= cap) {
                    goto full;
                }
                out[contactCount++] = contact;
            }
        }
    }
full:
    for (i = 0; i < count; i++) {
        body = bodies[i];
        body->colliderFlags &= ~COLLIDER_FLAG_MARKED;
    }
    return contactCount;
}

// Finds the bodies connected to one through contacts, breadth first: the group that moves together, and
// the fixed bodies it touches, which do not connect it further. The group's bodies stay marked
// (COLLIDER_FLAG_SEEN) so that no other group takes them.
void CollectConnectedColliders(Collider* self, s32* outGroupCount, Collider** group, s32* outFixedCount, Collider** fixed)
{
    s32 groupCount = 1;
    s32 fixedCount = 0;
    group[0] = self;
    self->colliderFlags |= COLLIDER_FLAG_SEEN;
    s32 i;
    for (i = 0; i < groupCount; i++) {
        Collider* body = group[i];
        for (ContactRow* row = body->contacts->head; row; row = row->next) {
            Collider* other = row->other;
            if (!(other->colliderFlags & COLLIDER_FLAG_SEEN) && row->head) {
                if (other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) {
                    fixed[fixedCount++] = other;
                } else {
                    group[groupCount++] = other;
                }
                other->colliderFlags |= COLLIDER_FLAG_SEEN;
            }
        }
    }
    // Other groups may touch the same fixed bodies
    for (i = 0; i < fixedCount; i++) {
        fixed[i]->colliderFlags &= ~COLLIDER_FLAG_SEEN;
    }
    *outGroupCount = groupCount;
    *outFixedCount = fixedCount;
}

// PlacedObject::savedAnchorFlags, as bit numbers: COLLIDER_FLAG_ANCHORS_LOCKED and COLLIDER_FLAG_TREE_LOCKED as
// they were before the collider was held still.
#define SAVED_ANCHORS_LOCKED_BIT 0
#define SAVED_TREE_LOCKED_BIT 1

// Holds the collider still for a solve, as if both its anchors were locked, or puts its own anchors back.
void SetColliderHeldStill(Collider* self, s32 held)
{
    if (held) {
        u64 flags = self->colliderFlags;
        u64 saved = self->savedAnchorFlags;
        saved &= ~((u64)1 << SAVED_ANCHORS_LOCKED_BIT);
        saved |= ((flags >> COLLIDER_FLAG_ANCHORS_LOCKED_BIT) & 1) << SAVED_ANCHORS_LOCKED_BIT;
        saved &= ~((u64)1 << SAVED_TREE_LOCKED_BIT);
        u64 treeLocked = (flags >> COLLIDER_FLAG_TREE_LOCKED_BIT) & 1;
        flags |= COLLIDER_FLAG_ANCHORS_LOCKED;
        s32 linearMode = self->linearAnchor.mode;
        s32 angularMode = self->angularAnchor.mode;
        flags |= COLLIDER_FLAG_TREE_LOCKED;
        saved |= treeLocked << SAVED_TREE_LOCKED_BIT;
        self->savedLinearAnchorMode = linearMode;
        self->savedAngularAnchorMode = angularMode;
        self->savedAnchorFlags = saved;
        self->linearAnchor.mode = ANCHOR_LOCKED;
        self->angularAnchor.mode = ANCHOR_LOCKED;
        self->colliderFlags = flags;
    } else {
        u64 anchorsLocked = (s32)(self->savedAnchorFlags >> SAVED_ANCHORS_LOCKED_BIT) & 1;
        u64 treeLocked = (s32)(self->savedAnchorFlags >> SAVED_TREE_LOCKED_BIT) & 1;
        s32 linearMode = self->savedLinearAnchorMode;
        s32 angularMode = self->savedAngularAnchorMode;
        self->linearAnchor.mode = linearMode;
        self->angularAnchor.mode = angularMode;
        self->colliderFlags = ((self->colliderFlags & ~COLLIDER_FLAG_ANCHORS_LOCKED)
            | (anchorsLocked << COLLIDER_FLAG_ANCHORS_LOCKED_BIT))
            & ~COLLIDER_FLAG_TREE_LOCKED | (treeLocked << COLLIDER_FLAG_TREE_LOCKED_BIT);
    }
}

// The most contacting bodies SortCollidersByContactCount counts for a body.
#define SORT_CONTACT_COUNT_CAP 4

// Sorts bodies, stably, by how many others they touch, those with SORT_CONTACT_COUNT_CAP or more last.
// Bug: only a fixed body's are counted, and a group has no fixed body, so the order never changes.
void SortCollidersByContactCount(s32 n, Collider** bodies)
{
    s32 starts[SORT_CONTACT_COUNT_CAP + 1];
    s32 i;

    if (n < 2) {
        return;
    }
    PushBackMemoryMark();
    Collider** sorted = (Collider**)AllocateBackMemory(n * sizeof(Collider*));
    s32* counts = (s32*)AllocateBackMemory(n * sizeof(s32));
    FillMemory(counts, 0, n * sizeof(s32));
    FillMemory(starts, 0, sizeof(starts));
    // starts[c + 1] counts the bodies of count c...
    for (i = 0; i < n; i++) {
        Collider* body = bodies[i];
        u32 count = 0;
        for (ContactRow* row = body->contacts->head; row; row = row->next) {
            if (row->head && (body->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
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
    // ...and summed, starts[c] is where those of count c begin
    for (i = 1; i < ARRAY_COUNT(starts); i++) {
        starts[i] += starts[i - 1];
    }
    for (i = 0; i < n; i++) {
        sorted[starts[counts[i]]++] = bodies[i];
    }
    CopyMemory(bodies, sorted, n * sizeof(Collider*));
    PopBackMemoryMark();
}

// The most contacts solved at once; a group with as many is split.
#define MAX_GROUP_CONTACTS 64

// Holds every part of a body still for a solve, or lets them go.
static inline void SetBodyHeldStill(ListFrame* it, Collider* body, s32 held)
{
    BeginListWalk(it, &body->parts);
    for (Collider* part = NextInList<Collider>(it); part; part = NextInList<Collider>(it)) {
        SetColliderHeldStill(part, held);
    }
    EndListWalk(it);
}

// Solves the contacts of one connected group of bodies. A group with too many contacts is split in halves:
// the second half is solved first, without its contacts with the first, then the first against the
// second held still.
void SolveColliderGroup(World* world, s32 count, Collider** bodies, f32 dt, s32 flags)
{
    BodyContact* contacts[MAX_GROUP_CONTACTS];
    ListFrame it;
    s32 contactCount = CollectGroupContacts(count, bodies, MAX_GROUP_CONTACTS, contacts);
    if (contactCount < MAX_GROUP_CONTACTS || count < 2) {
        SolveContacts(world, count, bodies, contactCount, contacts, dt, flags);
        return;
    }
    SortCollidersByContactCount(count, bodies);
    s32 half = count / 2;
    s32 i;
    for (i = 0; i < half; i++) {
        bodies[i]->colliderFlags |= COLLIDER_FLAG_MARKED;
    }
    SolveColliderGroup(world, count - half, bodies + half, dt, flags);
    for (i = 0; i < half; i++) {
        bodies[i]->colliderFlags &= ~COLLIDER_FLAG_MARKED;
    }
    for (i = half; i < count; i++) {
        SetBodyHeldStill(&it, bodies[i], 1);
    }
    SolveColliderGroup(world, half, bodies, dt, flags);
    for (i = half; i < count; i++) {
        SetBodyHeldStill(&it, bodies[i], 0);
    }
}

// Solves the contacts of the world's bodies, one group of connected bodies at a time, in the passes flags
// asks for (ContactSolveFlag). The half-step pass moves the objects first, those that have not
// settled, and skips a group that has.
void SolveColliderGroups(World* self, s32 flags, f32 dt)
{
    ListFrame it;
    ScopeMarker scope;
    s32 groupCount;
    s32 fixedCount;
    s32 j;
    s32 i;
    Collider* body;
    PushBackMemoryMark();
    Collider** group = (Collider**)AllocateBackMemory(self->bodyCount * sizeof(Collider*));
    groupCount = 0;
    Collider** fixed = (Collider**)AllocateBackMemory(self->bodyCount * sizeof(Collider*));
    fixedCount = 0;
    SyncCache(CACHE_WRITE_BACK_DATA);
    if (flags & SOLVE_HALF_STEP) {
        // The roots no group moves: those that are not colliders, and the fixed bodies
        BeginListWalk(&it, &self->activeRoots);
        for (Collider* root = NextInList<Collider>(&it); root; root = NextInList<Collider>(&it)) {
            if (!(root->desc->flags & CLASS_FLAG_COLLIDER) || (root->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                if (root->restFrames < REST_FRAMES_SETTLED) {
                    root->descriptor()->move(root, g_gameClock.dt, 0);
                }
            }
        }
        EndListWalk(&it);
    }
    for (body = (Collider*)self->updatedObjects.head; body; body = (Collider*)body->updatedLink.next) {
        if (body->colliderFlags & COLLIDER_FLAG_SEEN) {
            continue;
        }
        if (body->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) {
            continue;
        }
        CollectConnectedColliders(body, &groupCount, group, &fixedCount, fixed);
        if (flags & SOLVE_HALF_STEP) {
            for (i = 0; i < groupCount; i++) {
                if (group[i]->restFrames < REST_FRAMES_SETTLED) {
                    break;
                }
            }
            if (i >= groupCount) {
                for (j = 0; j < fixedCount; j++) {
                    if (fixed[j]->restFrames < REST_FRAMES_SETTLED) {
                        break;
                    }
                }
                if (j >= fixedCount) {
                    continue;
                }
            }
            for (i = 0; i < groupCount; i++) {
                group[i]->descriptor()->move(group[i], g_gameClock.dt, 0);
            }
        }
        SolveColliderGroup(self, groupCount, group, dt, flags);
        for (i = 0; i < groupCount; i++) {
            if (!IsObjectTreeAtRest(group[i])) {
                ResetRootRestFrames(group[i]);
            }
        }
    }
    for (body = (Collider*)self->bodies.head; body; body = (Collider*)body->bodyLink.next) {
        body->colliderFlags &= ~COLLIDER_FLAG_SEEN;
    }
    PopBackMemoryMark();
}

// Swaps two records of a table of records of stride bytes (a multiple of 4).
void SwapSortRecords(u8* base, s32 stride, s32 rowB, s32 rowA)
{
    s32* b = (s32*)(base + rowB * stride);
    s32* a = (s32*)(base + rowA * stride);
    for (s32 left = stride; left > 0; left -= sizeof(s32)) {
        s32 wordA = *a;
        s32 wordB = *b;
        *b = wordA;
        *a = wordB;
        a++;
        b++;
    }
}

// Heap sort, in place, of n records of size bytes (a multiple of 4) by compare (compare(a, b) < 0 puts a
// first).
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn compare)
{
    u8* base = (u8*)records;
    if (n < 2) {
        return;
    }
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
            if (last-- < 2) {
                return;
            }
        }
        // Sift down from start: swap with the greater child while it is greater.
        s32 parent = start;
        s32 child = 2 * parent + 1;
        if (last < child) {
            continue;
        }
        for (;;) {
            if (child < last) {
                s32 right = child + 1;
                if (compare(base + child * size, base + right * size) < 0) {
                    child = right;
                }
            }
            if (compare(base + parent * size, base + child * size) < 0) {
                SwapSortRecords(base, size, parent, child);
                parent = child;
                child += child + 1;
                if (last < child) {
                    break;
                }
                continue;
            }
            break;
        }
    }
}
