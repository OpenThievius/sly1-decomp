// SPDX-License-Identifier: CC0-1.0
// Contacts between colliders: the friction and bounce of a pair of surface kinds, the pooled contact
// chains, the tests that make contacts (spheres, meshes and swept parts against each other) and the narrow
// phase that runs them for a pair of bodies.
#include "common.h"
#include "button_code.h"
#include "fpu.h"
#include "vu0.h"
#include "collider.h"
#include "scope_marker.h"
#include "placed_object.h"
#include "world.h"
#include "mesh_collision.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/vector_math.h"
#include "functions/switch.h"
#include "functions/heap.h"
#include "functions/memory_move.h"
#include "functions/pad_input.h"
#include "math_constants.h"
#include "mesh_hit_entry.h"
#include "scalar_math.h"

#define MAX_VERTEX_HITS 64          // the vertex hits CollectSphereMeshHits keeps aside
#define MAX_MESH_EDGE_SPANS 128     // the edge spans AddMeshMeshContacts collects for each mesh
#define MAX_SPHERE_MESH_HITS 64     // the hits AddSphereMeshContacts makes contacts of

// A surface kind's friction or bounce, times the weight it has against the other surface's: a pair's number is
// the sum of the two values over the sum of the two weights.
struct SurfaceWeight {
    f32 weight;
    f32 value;
};

// Both tables by SurfaceKind.
SurfaceWeight g_surfaceFriction[] = {
    { 1.0f, 0.5f },     // SURFACE_KIND_DEFAULT
    { 3.0f, 2.4f },     // SURFACE_KIND_EXPLOSIVE
    { 1.0f, 0.4f },
    { 1.0f, 0.5f },
    { 1.0f, 0.4f },
    { 1.0f, 1.0f },
    { 5.0f, 0.5f },
    { 1.0f, 1.5f },
    { 3.0f, 1.5f },
    { 3.0f, 2.4f },
    { 1.0f, 0.5f },
    { 1.0f, -10.0f },   // SURFACE_KIND_FLYING_BEE
    { 1.0f, -10.0f }    // SURFACE_KIND_EXPLOSIVE_SHOT
};
SurfaceWeight g_surfaceBounce[] = {
    { 1.0f, 0.5f },     // SURFACE_KIND_DEFAULT
    { 5.0f, 1.0f },     // SURFACE_KIND_EXPLOSIVE
    { 1.0f, 0.8f },
    { 1.0f, 0.4f },
    { 1.0f, 0.6f },
    { 1.0f, 0.9f },
    { 1.0f, 0.1f },
    { 1.0f, -1.0f },
    { 1.0f, -1.0f },
    { 1.0f, -1.0f },
    { 1.0f, -1.0f },
    { 1.0f, 0.5f },     // SURFACE_KIND_FLYING_BEE
    { 1.0f, 1.0f }      // SURFACE_KIND_EXPLOSIVE_SHOT
};

// The friction of two surface kinds together, at least 0, and a fifth of that while the Slippery
// Objects code is on.
f32 GetSurfacePairFriction(s32* pair)
{
    f32 value = g_surfaceFriction[pair[0]].value + g_surfaceFriction[pair[1]].value;
    f32 weight = g_surfaceFriction[pair[0]].weight + g_surfaceFriction[pair[1]].weight;
    f32 friction = value / weight;
    if (friction < 0.0f) {
        friction = 0.0f;
    }
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_SLIPPERY_OBJECTS) {
        friction *= 0.2f;
    }
    return friction;
}

// The bounce of two surface kinds together, clamped to 0..1.
f32 GetSurfacePairBounce(s32* pair)
{
    f32 value = g_surfaceBounce[pair[0]].value + g_surfaceBounce[pair[1]].value;
    f32 weight = g_surfaceBounce[pair[0]].weight + g_surfaceBounce[pair[1]].weight;
    return ClampBetween(value / weight, 0.0f, 1.0f);
}

// Takes a contact from the pool for two parts (the second may be none), fills it in, lets each end's
// handler adjust it (computeContactMaterial), completes it (ComputeContactVelocities) and puts it at the front
// of *list.
BodyContact* CreatePooledContact(Collider* partA, Collider* partB, const Vec4* point, const Vec4* normal, f32 depth,
                                 s32 kind, void* featureEnd0, void* featureEnd1, BodyContact** list)
{
    s32 surfaces[2];
    Vec4 scale;
    s32 side;
    Collider* part;
    BodyContact* contact = (BodyContact*)PopZeroedFreeSlot(&partA->world->contactPool);
    contact->depth = depth;
    contact->normal = *normal;
    ContactEnd* end = contact->end;
    for (side = 0; side < 2; side++) {
        part = (side == 0) ? partA : partB;
        end->part = part;
        if (part) {
            end->body = part->body();
        } else {
            Vu0::Q(end->velocity) = Vu0::Zero();
            end->body = NULL;
        }
        end++;
    }
    // End 0 at the point, end 1 the depth back along the normal
    contact->end[0].point = *point;
    Vu0::Q(scale) = Vu0::FromFloat(-depth);
    Vu0::V(contact->end[1].point) = Vu0::MulAddX(Vu0::Vec::Of(*point), Vu0::Vec::Of(*normal), Vu0::Vec::Of(scale));
    contact->kind = kind;
    // Each end's point in its part's frame, and its surface for the pair's friction and bounce
    for (side = 0; side < 2; side++) {
        ContactEnd* end = &contact->end[side];
        part = end->part;
        if (!part) {
            end->localPoint = end->point;
            surfaces[side] = SURFACE_KIND_DEFAULT;
            end->surface = SURFACE_KIND_DEFAULT;
        } else {
            TransformPointBetweenFrames(NULL, part, &end->point, &end->localPoint);
            s32 surface = (s8)part->surfaceKind;
            surfaces[side] = surface;
            end->surface = surface;
        }
    }
    contact->friction = GetSurfacePairFriction(surfaces);
    contact->bounce = GetSurfacePairBounce(surfaces);
    contact->featureEnd0.any = featureEnd0;
    contact->featureEnd1.any = featureEnd1;
    for (side = 0; side < 2; side++) {
        Collider* handler = FindContactHandler(contact->end[side].part, offsetof(ColliderDescriptor, computeContactMaterial));
        if (handler && handler->descriptor()->computeContactMaterial) {
            handler->descriptor()->computeContactMaterial(handler, contact, side);
        }
    }
    ComputeContactVelocities(partA->world, 1, &contact);
    contact->next = *list;
    *list = contact;
    return contact;
}

// Moves each contact's end points with their parts: an end on a part's sphere sits on the sphere's
// surface against the normal, any other keeps its place in the part's frame.
// Bug: the normal points out of the sphere at end 1, so that end is put on the sphere's far side.
void RefreshContactEndPoints(World* world, s32 count, BodyContact** list)
{
    for (s32 i = 0; i < count; i++) {
        BodyContact* contact = list[i];
        for (s32 side = 0; side < 2; side++) {
            ContactEnd* end = &contact->end[side];
            Collider* part = end->part;
            if (!part) {
                continue;
            }
            if (side == 0) {
                switch (contact->kind) {
                case CONTACT_KIND_SPHERE_VERTEX:
                case CONTACT_KIND_SPHERE_EDGE:
                case CONTACT_KIND_SPHERE_FACE: {
                    u128 center = Vu0::Q(part->worldPos);
                    Vu0::Q(end->point) = Vu0::MulAddX(center, Vu0::Q(contact->normal), Vu0::Scalar(-part->sphereRadius));
                    break;
                }
                default:
                    TransformPointBetweenFrames(end->part, NULL, &end->localPoint, &end->point);
                    break;
                }
            } else if (contact->kind == CONTACT_KIND_SPHERE_SPHERE || contact->kind == CONTACT_KIND_SWEPT_SPHERE) {
                u128 center = Vu0::Q(part->worldPos);
                Vu0::Q(end->point) = Vu0::MulAddX(center, Vu0::Q(contact->normal), Vu0::Scalar(-part->sphereRadius));
            } else {
                TransformPointBetweenFrames(part, NULL, &end->localPoint, &end->point);
            }
        }
    }
}

// Works out how fast the two ends of each contact move against each other: the motion of each end's
// part at the point, what a deforming mesh adds to it, and what the end's handler makes of it
// (resolveContact).
void ComputeContactVelocities(World* world, s32 count, BodyContact** list)
{
    for (s32 i = 0; i < count; i++) {
        BodyContact* contact = list[i];
        s32 side;
        for (side = 0; side < 2; side++) {
            ContactEnd* end = &contact->end[side];
            if (end->part) {
                ComputeObjectMotionInFrame(end->part, NULL, &end->point, &end->velocity, NULL, NULL, NULL);
                end->part->descriptor()->addContactVertexBlendVelocity(end->part, contact, side);
            }
        }
        for (side = 0; side < 2; side++) {
            Collider* handler = FindContactHandler(contact->end[side].part, offsetof(ColliderDescriptor, resolveContact));
            if (handler && handler->descriptor()->resolveContact) {
                handler->descriptor()->resolveContact(handler, contact, side);
            }
        }
        Vu0::Q(contact->relativeVelocity) = Vu0::Sub(Vu0::Q(contact->end[0].velocity), Vu0::Q(contact->end[1].velocity));
    }
}

// Returns each contact of a chain to the world's contact pool.
void FreePooledContactChain(World* world, BodyContact* head)
{
    if (!head) {
        return;
    }
    BodyContact* next;
    for (BodyContact* contact = head; contact; contact = next) {
        next = contact->next;
        PushFreeSlot(&world->contactPool, contact);
    }
}

// Projects p on the infinite line through a and b: *t gets the projection's fraction of the way from a to
// b (0 when the two are the same point) and *dist the distance from the line.
// Bug: the distance is measured to a + |b - a|^2 (b - a), not to the projection a + t (b - a).
void MeasurePointToLine(Vec4* p, Vec4* a, Vec4* b, f32* t, f32* dist)
{
    Vec4 dir;
    Vec4 rel;
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    f32 lengthSq = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(dir)));
    u128 distSq;
    if (lengthSq < 0.0001f) {
        *t = 0.0f;
        distSq = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        *t = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(rel))) / lengthSq;
        u128 foot = Vu0::MulXSum(Vu0::Q(*a), Vu0::Scalar(1.0f), Vu0::Q(dir), Vu0::Scalar(lengthSq));
        u128 offset = Vu0::Sub(Vu0::Q(*p), foot);
        distSq = Vu0::Dot(offset, offset);
    }
    *(u32*)dist = Vu0::ToBits(Vu0::Sqrt(distSq));
}

// Projects p on the segment from a to b: *t gets the nearest point's fraction of the way (0 to 1) and *dist
// the distance to it.
void MeasurePointToSegment(const Vec4* p, const Vec4* a, const Vec4* b, f32* t, f32* dist)
{
    Vec4 dir;
    Vec4 rel;
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    f32 along = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(dir)));
    Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    u128 distSq;
    if (along < 0.0001f) {
        *t = 0.0f;
        distSq = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(rel))) / along;
        if (along < 0.0f) {
            *t = 0.0f;
        } else if (along > 1.0f) {
            *t = 1.0f;
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*b));
        } else {
            *t = along;
            Vu0::Q(dir) = Vu0::MulAddX(Vu0::Q(*a), Vu0::Q(dir), Vu0::Scalar(along));
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(dir));
        }
        distSq = Vu0::Dot(Vu0::Q(rel), Vu0::Q(rel));
    }
    *(u32*)dist = Vu0::ToBits(Vu0::Sqrt(distSq));
}

// Collects the spans of self's mesh edges inside the other mesh (tree, its cut), at most cap, each with
// its edge. Returns the count.
s32 CollectMeshEdgeSpans(Collider* other, Collider* self, FaceTreeNode* tree, s32 cap, ColliderSpan* out)
{
    s32 i = self->meshCopy.edgeCount;
    s32 total = 0;
    s32 filled = 0;
    MeshEdge* edges = self->meshCopy.edges;
    Vec4* verts = self->meshCopy.verts;
    while (--i >= 0) {
        MeshEdge* edge = &edges[i];
        total += CollectFaceTreeSpans(tree, &verts[edge->v[0]], &verts[edge->v[1]], NULL, cap - total, &out[total]);
        for (; filled < total; filled++) {
            out[filled].edge = edge;
        }
    }
    return total;
}

// Collects the spans inside self's mesh of other's edges between two of the count listed faces that
// lie near self, at most cap, each with its edge. Returns the count.
s32 CollectNearFaceEdgeSpans(Collider* self, Collider* other, s32 count, FaceTreeNode* list, s32 cap, ColliderSpan* out)
{
    s32 i;
    MeshFace* face;
    s32 total = 0;
    s32 filled = 0;
    Vec4* verts = other->meshCopy.verts;
    MeshFace* faces = other->meshCopy.faces;
    // Mark the faces whose bounding sphere reaches the collider's
    for (i = count; --i >= 0; ) {
        face = list[i].face;
        s32 index = face - faces;
        f32 reach = self->sphereRadius + other->meshCopy.faceRadii[index];
        u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(other->meshCopy.faceCenters[index]));
        if (!(reach * reach <= Vu0::ToFpuFloat(Vu0::Dot(offset, offset)))) {
            face->flags |= MESH_FACE_NEAR;
        }
    }
    // The edges of each marked face, once per face, that the face shares with another marked one
    for (i = count; --i >= 0; ) {
        face = list[i].face;
        if ((face->flags & MESH_FACE_NEAR) && !(face->flags & MESH_FACE_EDGES_DONE)) {
            face->flags |= MESH_FACE_EDGES_DONE;
            for (MeshEdge* edge = face->edges; edge; edge = edge->next) {
                MeshFace* farFace = &faces[edge->face[1]];
                if (!(farFace->flags & MESH_FACE_NEAR)) {
                    continue;
                }
                total += CollectFaceTreeSpans(self->tree.nodes, &verts[edge->v[0]], &verts[edge->v[1]], NULL,
                                              cap - total, &out[total]);
                for (; filled < total; filled++) {
                    out[filled].edge = edge;
                }
            }
        }
    }
    for (i = count; --i >= 0; ) {
        face = list[i].face;
        face->flags &= ~(MESH_FACE_NEAR | MESH_FACE_EDGES_DONE);
    }
    return total;
}

// Sorts the edge spans of one mesh inside the other: a span with one end inside goes to the group of
// that end's vertex (vertices[j] is group j's), flipped if need be so that the inside end comes
// first; a span through the whole mesh goes to the *crossing list.
void GroupEdgeSpansByVertex(s32 count, ColliderSpan* spans, s32* outCount, s32* vertices, ColliderSpan** groups,
                            ColliderSpan** crossing)
{
    ColliderSpan* enclosed = NULL;  // the edges wholly inside
    s32 groupCount = 0;
    s32 j;
    ColliderSpan* hit;
    *crossing = NULL;
    for (s32 i = 0; i < count; i++) {
        hit = &spans[i];
        if (hit->entryFace) {
            if (hit->exitFace) {
                hit->next = *crossing;
                *crossing = hit;
                continue;
            }
        } else if (!hit->exitFace) {
            hit->next = enclosed;
            enclosed = hit;
            continue;
        }
        if (!hit->exitFace) {
            Vec4 swap;
            swap = hit->point[0];
            hit->point[0] = hit->point[1];
            hit->point[1] = swap;
            swap = hit->normal[0];
            hit->normal[0] = hit->normal[1];
            hit->normal[1] = swap;
            MeshFace* entryFace = hit->entryFace;
            MeshFace* exitFace = hit->exitFace;
            f32 entryTime = hit->time[0];
            f32 exitTime = hit->time[1];
            hit->entryFace = exitFace;
            hit->exitFace = entryFace;
            hit->time[0] = exitTime;
            hit->time[1] = entryTime;
            hit->insideEnd = 1;
        }
        for (j = 0; j < groupCount; j++) {
            if (hit->edge->v[hit->insideEnd] == vertices[j]) {
                break;
            }
        }
        if (j >= groupCount) {
            vertices[j] = hit->edge->v[hit->insideEnd];
            groupCount++;
        } else {
            hit->next = groups[j];
        }
        groups[j] = hit;
    }
    // A group of one span whose vertex no enclosed edge shares joins the crossing list
    for (j = 0; j < groupCount; j++) {
        if (!groups[j]->next) {
            hit = enclosed;
            if (hit) {
                s32 isShared;
                do {
                    MeshEdge* edge = hit->edge;
                    isShared = edge->v[0] == vertices[j];
                    if (!isShared) {
                        isShared = edge->v[1] == vertices[j];
                    }
                } while (!isShared && (hit = hit->next));
                if (isShared) {
                    continue;
                }
            }
            groups[j]->next = *crossing;
            *crossing = groups[j];
            s32 bytes = (groupCount - j) * sizeof(s32) - sizeof(s32);
            MoveMemory(groups + j, groups + j + 1, bytes);
            MoveMemory(vertices + j, vertices + j + 1, bytes);
            j--;
            groupCount--;
        }
    }
    *outCount = groupCount;
}

// A step of FindEdgePathBetweenFaces's search.
struct FacePathStep {
    FacePathStep* parent;   // the step it came from
    ColliderSpan* via;      // the span whose edge led to the face
    s32 face;               // the face reached
};

// Finds the way from face start to face target of a mesh across the edges of the crossing spans (each edge
// joins its two faces), breadth first. The spans on the way go to out, the last first. Returns their number,
// 0 when there is no way.
s32 FindEdgePathBetweenFaces(MeshFace* faces, s32 start, s32 target, ColliderSpan* crossing, ColliderSpan** out)
{
    FacePathStep steps[64];
    s32 pathLength;
    s32 stepCount;
    s32 i;

    steps[0].parent = NULL;
    steps[0].via = NULL;
    steps[0].face = start;
    for (i = 0, stepCount = 1; i < stepCount; i++) {
        FacePathStep* step = &steps[i];
        ColliderSpan* hit;
        for (hit = crossing; hit; hit = hit->next) {
            MeshEdge* edge = hit->edge;
            s32 face;
            if (edge->face[0] == step->face) {
                face = edge->face[1];
            } else if (edge->face[1] == step->face) {
                face = edge->face[0];
            } else {
                continue;
            }
            if (face == target) {
                // Found: this span and those back to the start
                out[0] = hit;
                pathLength = 1;
                while (step->via) {
                    out[pathLength] = step->via;
                    pathLength++;
                    step = step->parent;
                }
                goto done;
            }
            MeshFace* reached = &faces[face];
            if ((reached->flags & MESH_FACE_VISITED) == 0) {
                reached->flags |= MESH_FACE_VISITED;
                FacePathStep* added = &steps[stepCount++];
                added->parent = step;
                added->via = hit;
                added->face = face;
            }
        }
    }
    pathLength = 0;
done:
    for (i = 0; i < stepCount; i++) {
        faces[steps[i].face].flags &= ~MESH_FACE_VISITED;
    }
    return pathLength;
}

// The dot product of two vectors, on its way to a comparison.
static inline f32 DotFloat(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFloat(Vu0::Dot(a, b));
}

// The dot product of two vectors, for more arithmetic.
static inline f32 DotFpuFloat(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFpuFloat(Vu0::Dot(a, b));
}

// The point a fraction t of the way from a to b.
static inline Vu0::Vec PointBetween(const Vec4& a, const Vec4& b, f32 t)
{
    Vu0::Vec startWeight = Vu0::Vec::Scalar(1.0f - t);
    Vu0::Vec start = Vu0::Vec::Of(a);
    Vu0::Vec endWeight = Vu0::Vec::Scalar(t);
    Vu0::Vec end = Vu0::Vec::Of(b);
    return Vu0::MulXSum(start, startWeight, end, endWeight);
}

// The most vertices of a mesh that may lie inside the other at once.
#define MAX_INSIDE_VERTICES 64
// The most edges the way between two faces of a mesh may cross.
#define MAX_FACE_PATH 32

// Adds a vertex-face contact at the end on self's side of an edge of self that passes through other (hit),
// unless an edge of other crosses one of the edge's faces or the vertex has that contact already. spans holds
// self's edge spans, then other's.
static inline void AddCrossingEdgeEndContact(Collider* self, Collider* other, const ColliderSpan* hit,
                                             const ColliderSpan (&spans)[2][MAX_MESH_EDGE_SPANS],
                                             const s32& otherSpanCount, BodyContact** list)
{
    MeshEdge* edge = hit->edge;
    for (s32 k = 0; k < otherSpanCount; k++) {
        const ColliderSpan* h = &spans[1][k];
        MeshFace* ownFaces = self->meshCopy.faces;
        if (h->entryFace == &ownFaces[edge->face[0]] || h->entryFace == &ownFaces[edge->face[1]]
            || h->exitFace == &ownFaces[edge->face[0]] || h->exitFace == &ownFaces[edge->face[1]]) {
            return;
        }
    }
    Vu0::Vec pos = Vu0::Vec::Of(self->worldPos);
    Vu0::Vec firstOffset = Vu0::Sub(pos, Vu0::Vec::Of(hit->point[0]));
    Vu0::Vec secondOffset = Vu0::Sub(pos, Vu0::Vec::Of(hit->point[1]));
    f32 firstDist = DotFloat(firstOffset, Vu0::Vec::Of(hit->normal[0]));
    f32 secondDist = DotFloat(secondOffset, Vu0::Vec::Of(hit->normal[1]));
    MeshFace* face;
    s32 end = hit->insideEnd;
    if (secondDist < firstDist) {
        face = hit->entryFace;
        end = 1 - end;
    } else {
        face = hit->exitFace;
    }
    Vec4* p = &self->meshCopy.verts[edge->v[end]];
    BodyContact* c;
    for (c = *list; c; c = c->next) {
        if (c->kind == CONTACT_KIND_VERTEX_FACE && c->featureEnd0.vertex == p && c->featureEnd1.face == face) {
            break;
        }
    }
    if (c) {
        return;
    }
    CreatePooledContact(self, other, p, &face->normal,
                        DotFpuFloat(Vu0::Vec::Of(*p), Vu0::Vec::Of(face->normal)) - face->dist,
                        CONTACT_KIND_VERTEX_FACE, p, face, list);
}

// Adds the contacts of two meshes (nodes is the cut of other's face tree near self, tree its root):
// for each vertex inside the other mesh a vertex-face contact, with edge-face ones for its edges
// that reach deeper, then edge-edge contacts where an edge of self passes through a ridge of other.
void AddMeshMeshContacts(Collider* self, Collider* other, s32 nodeCount, FaceTreeNode* nodes, FaceTreeNode* tree,
                         BodyContact** list)
{
    s32 counts[2];
    ColliderSpan hits[2][MAX_MESH_EDGE_SPANS];
    s32 groupCounts[2];
    s32 vertices[2][MAX_INSIDE_VERTICES];
    ColliderSpan* groups[2][MAX_INSIDE_VERTICES];
    ColliderSpan* crossing[2];
    Collider* colliders[2];
    ColliderSpan* path[MAX_FACE_PATH];
    f32 params[2];
    Vec4 normal;
    Vec4 pts[2];
    Vec4* edgeEnds[4];
    f32 depth;
    s32 i;
    s32 j;
    ColliderSpan* hit;

    // Each mesh's edge spans inside the other, grouped by the vertex inside
    counts[0] = CollectMeshEdgeSpans(other, self, tree, MAX_MESH_EDGE_SPANS, hits[0]);
    counts[1] = CollectNearFaceEdgeSpans(self, other, nodeCount, nodes, MAX_MESH_EDGE_SPANS, hits[1]);
    if (counts[0] == 0 && counts[1] == 0) {
        return;
    }
    for (i = 0; i < 2; i++) {
        GroupEdgeSpansByVertex(counts[i], hits[i], &groupCounts[i], vertices[i], groups[i], &crossing[i]);
    }
    colliders[0] = self;
    colliders[1] = other;
    // Each vertex group, self's vertices in other and then the other way round: the face the group is
    // the least deep behind gets the vertex, and each edge that leaves by another face and reaches
    // deeper gets a contact of its own
    for (i = 0; i < 2; i++) {
        for (j = 0; j < groupCounts[i]; j++) {
            ColliderSpan* group = groups[i][j];
            s32 vertex = vertices[i][j];
            Vec4* verts = colliders[0]->meshCopy.verts;
            Vec4* vertexPoint = &verts[vertex];
            f32 best = -F32_MAX;
            MeshFace* bestFace = NULL;
            f32 bestDot;
            ColliderSpan* h;
            ColliderSpan* c;
            for (c = group; c; c = c->next) {
                MeshFace* candidate = c->exitFace;
                if (candidate->flags & MESH_FACE_SEEN) {
                    continue;
                }
                candidate->flags |= MESH_FACE_SEEN;
                f32 dot = DotFloat(Vu0::Vec::Of(*vertexPoint), Vu0::Vec::Of(candidate->normal));
                f32 lowest = dot;
                for (h = group; h; h = h->next) {
                    if (h->exitFace == candidate) {
                        continue;
                    }
                    f32 otherDot = DotFloat(Vu0::Vec::Of(verts[h->edge->v[1 - h->insideEnd]]), Vu0::Vec::Of(candidate->normal));
                    if (otherDot < lowest) {
                        lowest = otherDot;
                    }
                }
                lowest -= candidate->dist;
                if (best < lowest) {
                    bestFace = candidate;
                    best = lowest;
                    bestDot = dot;
                }
            }
            for (c = group; c; c = c->next) {
                c->exitFace->flags &= ~MESH_FACE_SEEN;
            }
            CreatePooledContact(colliders[0], colliders[1], vertexPoint, &bestFace->normal, bestDot - bestFace->dist,
                                CONTACT_KIND_VERTEX_FACE, &colliders[0]->meshCopy.verts[vertex], bestFace, list);
            for (h = group; h; h = h->next) {
                if (h->exitFace == bestFace) {
                    continue;
                }
                f32 dot = DotFloat(Vu0::Vec::Of(h->point[1]), Vu0::Vec::Of(bestFace->normal));
                if (dot < bestDot) {
                    CreatePooledContact(colliders[0], colliders[1], &h->point[1], &bestFace->normal, dot - bestFace->dist,
                                        CONTACT_KIND_EDGE_FACE, h->edge, bestFace, list);
                }
            }
        }
        Collider* swapped = colliders[0];
        colliders[0] = colliders[1];
        colliders[1] = swapped;
    }
    // Each edge of self that goes in through one face of other and out through another: an edge-edge
    // contact at the closest points with each edge on the way between the two faces
    for (hit = crossing[0]; hit; hit = hit->next) {
        if (!hit->entryFace || !hit->exitFace) {
            continue;
        }
        MeshFace* faces = other->meshCopy.faces;
        s32 n = FindEdgePathBetweenFaces(faces, hit->entryFace - faces, hit->exitFace - faces, crossing[1], path);
        if (n > 0) {
            for (s32 k = 0; k < n; k++) {
                ColliderSpan* h = path[k];
                Vec4* va = self->meshCopy.verts;
                Vec4* vb = other->meshCopy.verts;
                edgeEnds[0] = &va[hit->edge->v[0]];
                edgeEnds[1] = &va[hit->edge->v[1]];
                edgeEnds[2] = &vb[h->edge->v[0]];
                edgeEnds[3] = &vb[h->edge->v[1]];
                FindClosestLineParams(edgeEnds[0], edgeEnds[1], edgeEnds[2], edgeEnds[3], params, &depth, &normal);
                Vu0::V(pts[0]) = PointBetween(*edgeEnds[0], *edgeEnds[1], params[0]);
                Vu0::V(pts[1]) = PointBetween(*edgeEnds[2], *edgeEnds[3], params[1]);
                CreatePooledContact(self, other, pts, &normal, -depth, CONTACT_KIND_EDGE_EDGE, hit->edge, h->edge, list);
            }
        } else {
            // No way between them
            AddCrossingEdgeEndContact(self, other, hit, hits, counts[1], list);
        }
    }
}

// A vertex the sphere touches, kept until the edges are done.
struct VertexHit {
    s32 vertex;
    Vec4 point;
    Vec4 normal;
    f32 depth;
};

// The squared distance between two points.
static inline f32 DistanceSquared(const Vec4& a, const Vec4& b)
{
    Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(a), Vu0::Vec::Of(b));
    return Vu0::ToFloat(Vu0::Dot(d, d));
}

// Collects up to cap hits of a sphere on a mesh, each on the largest feature it touches: a face it touches
// inside its edges, an edge between two faces it reaches but touches neither of so, or a vertex none
// of those edges ends at. Without cut, list is the root of the mesh's whole tree and count the most nodes its
// cut can need; with it, list is already the count nodes of the cut near the sphere and cut its root.
s32 CollectSphereMeshHits(Vec4* center, f32 radius, s32 count, FaceTreeNode* list, FaceTreeNode* cut,
                          CollisionMesh* mesh, s32 cap, MeshHitEntry* out)
{
    VertexHit vertexHits[MAX_VERTEX_HITS];
    s32 i;
    s32 firstEdge;
    s32 lastEdge;
    MeshFace* face;
    MeshHitEntry* hit;

    PushBackMemoryMark();
    s32 vertexHitCount = 0;
    s32 hitCount = 0;
    if (cap <= 0) {
        goto done;
    }
    if (!cut) {
        FaceTreeNode* nodes = (FaceTreeNode*)AllocateBackMemory(count * sizeof(FaceTreeNode));
        cut = nodes;
        if (ClassifySphereInFaceTree(list, center, radius, &cut) != FACE_TREE_CUT) {
            goto done;
        }
        list = nodes;
        count = cut - list;
        cut--;
    }
    // Mark the faces whose bounding sphere and plane the sphere reaches
    for (i = count; --i >= 0;) {
        face = list[i].face;
        s32 index = face - mesh->faces;
        f32* radii = mesh->faceRadii;
        f32 reach = radius + radii[index];
        f32 distSq = DistanceSquared(*center, mesh->faceCenters[index]);
        if (reach * reach <= distSq) {
            continue;
        }
        f32 planeDist = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*center), Vu0::Vec::Of(face->normal))) - face->dist;
        Vu0::Vec s = Vu0::Vec::Scalar(-planeDist);
        Vu0::Vec p = Vu0::MulAddX(Vu0::Vec::Of(*center), Vu0::Vec::Of(face->normal), s);
        f32 edgeDist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(p, Vu0::Vec::Of(mesh->faceCenters[index])))) - radii[index];
        edgeDist = MaxF(edgeDist, 0.0f);
        if (radius * radius < edgeDist * edgeDist + planeDist * planeDist) {
            continue;
        }
        face->flags |= MESH_FACE_REACHED;
    }
    // Face hits: the sphere's diameter along the face's normal crosses the mesh's surface at that face
    for (i = count; --i >= 0;) {
        face = list[i].face;
        if (!(face->flags & MESH_FACE_REACHED)) {
            continue;
        }
        if (face->flags & MESH_FACE_FACE_TESTED) {
            continue;
        }
        face->flags |= MESH_FACE_FACE_TESTED;
        Vec4 top;
        Vec4 bottom;
        ColliderSpan spans[16];
        Vec4 pt;
        Vu0::Set(top, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(radius)));
        Vu0::Set(bottom, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(-radius)));
        s32 spanCount = CollectFaceTreeSpans(cut, &top, &bottom, NULL, ARRAY_COUNT(spans), spans);
        s32 index;
        for (index = 0; index < spanCount; index++) {
            ColliderSpan* span = &spans[index];
            MeshFace* crossed;
            if (span->time[0] + span->time[1] > 1.0f) {
                crossed = span->entryFace;
            } else {
                crossed = span->exitFace;
            }
            if (crossed == face) {
                break;
            }
        }
        if (index >= spanCount) {
            continue;
        }
        Vu0::Set(pt, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(-radius)));
        if (hitCount < cap) {
            hit = &out[hitCount++];
            hit->point = pt;
            hit->normal = face->normal;
            hit->depth = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(pt), Vu0::Vec::Of(face->normal))) - face->dist;
            hit->kind = CONTACT_KIND_SPHERE_FACE;
            hit->feature.face = face;
            if (hitCount >= cap) {
                goto clearMarks;
            }
        }
        face->flags |= MESH_FACE_FACE_HIT;
    }
    firstEdge = hitCount;
    // Edge hits, on the edges between reached faces without a face hit; where the nearest point is
    // the edge's end, the vertex is kept for later
    for (i = count; --i >= 0;) {
        Vec4* vtx = mesh->verts;
        MeshFace* faces = mesh->faces;
        face = list[i].face;
        if (!(face->flags & MESH_FACE_REACHED)) {
            continue;
        }
        if (face->flags & (MESH_FACE_EDGES_TESTED | MESH_FACE_FACE_HIT)) {
            continue;
        }
        face->flags |= MESH_FACE_EDGES_TESTED;
        for (MeshEdge* edge = face->edges; edge; edge = edge->next) {
            MeshFace* farFace = &faces[edge->face[1]];
            if (!(farFace->flags & MESH_FACE_REACHED)) {
                continue;
            }
            if (farFace->flags & MESH_FACE_FACE_HIT) {
                continue;
            }
            Vec4* a = &vtx[edge->v[0]];
            Vec4* b = &vtx[edge->v[1]];
            Vec4 dir;
            Vec4 rel;
            Vec4 nrm;
            Vec4 p;
            s32 vertexIndex;
            Vu0::Set(dir, Vu0::Sub(Vu0::Vec::Of(*b), Vu0::Vec::Of(*a)).q);
            f32 lengthSq = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(dir), Vu0::Vec::Of(dir)));
            Vu0::Set(rel, Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(*a)).q);
            f32 t = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(rel), Vu0::Vec::Of(dir))) / lengthSq;
            if (t < 0.0001f) {
                vertexIndex = edge->v[0];
            } else if (t > 0.9999f) {
                vertexIndex = edge->v[1];
                Vu0::Set(rel, Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(*b)).q);
            } else {
                vertexIndex = -1;
                Vu0::Set(p, Vu0::MulAddX(Vu0::Vec::Of(*a), Vu0::Vec::Of(dir), Vu0::Vec::Scalar(t)).q);
                Vu0::Set(rel, Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(p)).q);
            }
            f32 distSq = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(rel), Vu0::Vec::Of(rel)));
            if (radius * radius < distSq) {
                continue;
            }
            if (vertexIndex >= 0) {
                s32 j = vertexHitCount - 1;
                if (j >= 0) {
                    s32 isKept;
                    do {
                        isKept = vertexHits[j].vertex == vertexIndex;
                    } while (!isKept && --j >= 0);
                    if (isKept) {
                        continue;
                    }
                }
            }
            {
                f32 depth = Fpu::Sqrt(distSq);
                Vu0::Vec s = Vu0::Vec::Scalar(1.0f / depth);
                Vu0::Set(nrm, Vu0::MulX(Vu0::Vec::Of(rel), s).q);
                Vu0::Set(p, Vu0::MulAddX(Vu0::Vec::Of(*center), Vu0::Vec::Of(nrm), Vu0::Vec::Scalar(-radius)).q);
                depth -= radius;
                if (vertexIndex >= 0) {
                    if ((u32)vertexHitCount < MAX_VERTEX_HITS) {
                        VertexHit* kept = &vertexHits[vertexHitCount++];
                        kept->vertex = vertexIndex;
                        kept->point = p;
                        kept->normal = nrm;
                        kept->depth = depth;
                    }
                } else if (hitCount < cap) {
                    hit = &out[hitCount++];
                    hit->point = p;
                    hit->normal = nrm;
                    hit->depth = depth;
                    hit->kind = CONTACT_KIND_SPHERE_EDGE;
                    hit->feature.edge = edge;
                    if (hitCount >= cap) {
                        goto clearMarks;
                    }
                }
            }
        }
    }
    lastEdge = hitCount;
    // Vertex hits, on the vertices no edge hit ends at
    for (s32 j = vertexHitCount - 1; j >= 0; j--) {
        VertexHit* kept = &vertexHits[j];
        s32 vertexIndex = kept->vertex;
        s32 edgeHit = firstEdge;
        if (edgeHit < lastEdge) {
            s32 endsHere;
            do {
                hit = &out[edgeHit];
                MeshEdge* edge = hit->feature.edge;
                endsHere = edge->v[0] == vertexIndex;
                if (!endsHere) {
                    endsHere = edge->v[1] == vertexIndex;
                }
            } while (!endsHere && ++edgeHit < lastEdge);
            if (endsHere) {
                continue;
            }
        }
        if (hitCount < cap) {
            hit = &out[hitCount++];
            hit->point = kept->point;
            hit->normal = kept->normal;
            hit->depth = kept->depth;
            hit->kind = CONTACT_KIND_SPHERE_VERTEX;
            hit->feature.vertex = &mesh->verts[vertexIndex];
            if (hitCount >= cap) {
                break;
            }
        }
    }
clearMarks:
    for (i = count; --i >= 0;) {
        face = list[i].face;
        face->flags &= ~(MESH_FACE_REACHED | MESH_FACE_EDGES_TESTED | MESH_FACE_FACE_TESTED | MESH_FACE_FACE_HIT);
    }
done:
    PopBackMemoryMark();
    return hitCount;
}

// Adds a contact between self's sphere at center and other's mesh for each feature the sphere touches
// (count, list and cut as CollectSphereMeshHits takes them).
void AddSphereMeshContacts(Collider* self, f32 radius, Vec4* center, Collider* other, s32 count, FaceTreeNode* list,
                           FaceTreeNode* cut, BodyContact** contacts)
{
    MeshHitEntry hits[MAX_SPHERE_MESH_HITS];
    s32 hitCount = CollectSphereMeshHits(center, radius, count, list, cut, &other->meshCopy, MAX_SPHERE_MESH_HITS, hits);
    for (s32 i = hitCount - 1; i >= 0; i--) {
        MeshHitEntry* hit = &hits[i];
        CreatePooledContact(self, other, &hit->point, &hit->normal, hit->depth, hit->kind, NULL, hit->feature.any, contacts);
    }
}

// Adds the contact of two sphere parts that overlap, on self's surface along the line between the centers.
void AddSphereSphereContact(Collider* self, Collider* other, BodyContact** contacts)
{
    Vec4 offset;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(other->worldPos));
    f32 radius = self->sphereRadius;
    f32 distSq = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
    f32 reach = radius + other->sphereRadius;
    if (distSq < 0.0001f || reach * reach < distSq) {
        return;
    }
    f32 dist = Fpu::Sqrt(distSq);
    Vec4 point;
    Vec4 normal;
    Vu0::Q(normal) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(1.0f / dist));
    Vu0::Q(point) = Vu0::MulAddX(Vu0::Q(self->worldPos), Vu0::Q(normal), Vu0::Scalar(-radius));
    CreatePooledContact(self, other, &point, &normal, dist - reach, CONTACT_KIND_SPHERE_SPHERE, NULL, NULL, contacts);
}

// The point of a part that lies deepest behind a plane (its mesh's vertex, or its sphere's point, furthest
// against the normal) and that point's distance from the plane, negative behind it.
void FindPartSupportPoint(Collider* part, Vec4* normal, Vec4* out, f32* outDepth, f32 planeDist)
{
    f32 best = Vu0::ToFloat(Vu0::Dot(Vu0::Q(part->worldPos), Vu0::Q(*normal)));
    if (part->meshCopy.vertCount > 0) {
        Vec4* verts = part->meshCopy.verts;
        *out = part->worldPos;
        for (s32 i = part->meshCopy.vertCount; --i >= 0; ) {
            u128 p = Vu0::Q(verts[i]);
            f32 dot = Vu0::ToFloat(Vu0::Dot(p, Vu0::Q(*normal)));
            if (dot < best) {
                Vu0::Q(*out) = p;
                best = dot;
            }
        }
    } else {
        f32 radius = part->sphereRadius;
        Vec4 scale;
        best -= radius;
        Vu0::Q(scale) = Vu0::FromFloat(-radius);
        Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(part->worldPos), Vu0::Q(*normal), Vu0::Q(scale));
    }
    best -= planeDist;
    *outDepth = best;
}

// Sweeps a part's motion of this frame against other's mesh (tree, its cut): when it went in through a
// face, adds a contact at the part's deepest point behind that face. Returns whether it did.
s32 AddSweptPartMeshContact(Collider* part, Collider* other, s32 nodeCount, FaceTreeNode* nodes, FaceTreeNode* tree,
                            BodyContact** contacts)
{
    ColliderSpan spans[2];
    Vec4 support;
    f32 depth;
    s32 count = CollectFaceTreeSpans(tree, &part->previousPos, &part->worldPos, NULL, ARRAY_COUNT(spans), spans);
    // The first span with an entry: a motion that starts inside the mesh first leaves it
    s32 firstEntry = 0;
    if (count > 0) {
        firstEntry = (spans[0].entryFace == NULL);
    }
    if (firstEntry >= count) {
        return 0;
    }
    MeshFace* face = spans[firstEntry].entryFace;
    FindPartSupportPoint(part, &face->normal, &support, &depth, face->dist);
    CreatePooledContact(part, other, &support, &face->normal, depth, CONTACT_KIND_SWEPT_MESH, NULL, face, contacts);
    return 1;
}

// Finds where the segment from start to end enters the sphere: the fraction of the segment, the point, the
// sphere's normal there and the distance along it of the plane that touches the sphere there (each
// output optional). Returns 0 for a segment that does not enter it.
//
// Solves |start + t (end - start) - center|^2 = radius^2, A t^2 + B t + C = 0, for its lower root.
s32 IntersectSegmentWithSphere(Vec4* center, Vec4* start, Vec4* end, f32* outTime, Vec4* outPoint, Vec4* outNormal,
                               f32* outPlaneDist, f32 radius)
{
    Vec4 motion;
    Vec4 offset;
    Vec4 point;
    Vec4 fromCenter;
    Vec4 normal;
    u128 toStart = Vu0::Sub(Vu0::Q(*start), Vu0::Q(*center));
    u128 startToEnd = Vu0::Sub(Vu0::Q(*end), Vu0::Q(*start));
    Vu0::Q(motion) = startToEnd;
    Vu0::Q(offset) = toStart;
    f32 offsetSq = Vu0::ToFpuFloat(Vu0::Dot(toStart, toStart));
    f32 quadA = Vu0::ToFpuFloat(Vu0::Dot(startToEnd, startToEnd));
    f32 halfB = Vu0::ToFpuFloat(Vu0::Dot(startToEnd, toStart));
    f32 quadC = offsetSq - radius * radius;
    f32 quadB = 2.0f * halfB;
    f32 discriminant = quadB * quadB - quadA * (quadC * 4.0f);
    if (discriminant < 0.0f) {
        return 0;
    }
    f32 time = (-quadB - Fpu::Sqrt(discriminant)) / (2.0f * quadA);
    if (time < 0.0f || time > 1.0f) {
        return 0;
    }
    Vu0::Q(point) = Vu0::MulXSum(Vu0::Q(*end), Vu0::Scalar(time), Vu0::Q(*start), Vu0::Scalar(1.0f - time));
    Vu0::Q(fromCenter) = Vu0::Sub(Vu0::Q(point), Vu0::Q(*center));
    Vu0::Q(normal) = Vu0::MulX(Vu0::Q(fromCenter), Vu0::Scalar(1.0f / radius));
    if (outTime) {
        *outTime = time;
    }
    if (outPoint) {
        *outPoint = point;
    }
    if (outNormal) {
        *outNormal = normal;
    }
    if (outPlaneDist) {
        *outPlaneDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(*center))) + radius;
    }
    return 1;
}

// Sweeps a part's motion of this frame against a sphere part: when it entered the sphere, adds a contact at the
// part's deepest point behind the plane that touches the sphere where it entered. Returns whether it did.
s32 AddSweptPartSphereContact(Collider* part, Collider* sphere, BodyContact** contacts)
{
    Vec4 point;
    Vec4 normal;
    f32 planeDist;
    f32 depth;
    if (!IntersectSegmentWithSphere(&sphere->worldPos, &part->previousPos, &part->worldPos, NULL, &point, &normal,
                                    &planeDist, sphere->sphereRadius)) {
        return 0;
    }
    FindPartSupportPoint(part, &normal, &point, &depth, planeDist);
    CreatePooledContact(part, sphere, &point, &normal, depth, CONTACT_KIND_SWEPT_SPHERE, NULL, NULL, contacts);
    return 1;
}

// Collider's contact method (collideParts): adds the contacts of each part of this body with a part of
// another. With sweep, a part that moved far since the last frame is swept first. nodes holds the
// nodeCount nodes of other's face tree near this body, cut the root of that cut.
void CollideColliderParts(Collider* self, Collider* other, s32 sweep, s32 nodeCount, FaceTreeNode* nodes,
                          FaceTreeNode* cut, BodyContact** contacts)
{
    ScopeMarker scope;
    for (Collider* part = (Collider*)self->parts.head; part; part = (Collider*)part->partLink.next) {
        // A part locked to its body meets neither another locked part nor one that ignores them
        u64 flags = part->colliderFlags;
        if (flags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
            continue;
        }
        if (!(flags & COLLIDER_FLAG_SPHERE) && !part->tree.nodes) {
            continue;
        }
        u64 otherFlags = other->colliderFlags;
        if ((flags & (COLLIDER_FLAG_IGNORES_LOCKED | COLLIDER_FLAG_LOCKED_TO_BODY))
            && (otherFlags & (COLLIDER_FLAG_IGNORES_LOCKED | COLLIDER_FLAG_LOCKED_TO_BODY))
            && ((flags & COLLIDER_FLAG_LOCKED_TO_BODY) || (otherFlags & COLLIDER_FLAG_LOCKED_TO_BODY))) {
            continue;
        }
        // Whichever of the two moved more than 1 since the last frame is first swept against the other
        if (sweep != 0) {
            if (!(part->colliderFlags & COLLIDER_FLAG_NO_SWEEP)) {
                u128 moved = Vu0::Sub(Vu0::Q(part->previousPos), Vu0::Q(part->worldPos));
                if (Vu0::ToFloat(Vu0::Dot(moved, moved)) > 1.0f) {
                    if (otherFlags & COLLIDER_FLAG_SPHERE) {
                        if (AddSweptPartSphereContact(part, other, contacts)) {
                            part->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                            continue;
                        }
                    } else if (AddSweptPartMeshContact(part, other, nodeCount, nodes, cut, contacts)) {
                        part->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                        continue;
                    }
                }
            }
            if (!(other->colliderFlags & COLLIDER_FLAG_NO_SWEEP)) {
                u128 moved = Vu0::Sub(Vu0::Q(other->previousPos), Vu0::Q(other->worldPos));
                if (Vu0::ToFloat(Vu0::Dot(moved, moved)) > 1.0f) {
                    if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
                        if (AddSweptPartSphereContact(other, part, contacts)) {
                            other->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                            continue;
                        }
                    } else if (AddSweptPartMeshContact(other, part, part->tree.count, part->tree.nodes,
                                                       part->tree.nodes, contacts)) {
                        other->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                        continue;
                    }
                }
            }
        }
        if (other->colliderFlags & COLLIDER_FLAG_SPHERE) {
            if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
                AddSphereSphereContact(part, other, contacts);
            } else {
                AddSphereMeshContacts(other, other->sphereRadius, &other->worldPos, part, part->tree.cutNodeCapacity,
                                      part->tree.nodes, NULL, contacts);
            }
        } else if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
            // The cut was made at the body's bounds: a sphere other than those is cut again from its root
            s32 cutAgain = part != self || part->sphereRadius != part->boundsRadius;
            AddSphereMeshContacts(part, part->sphereRadius, &part->worldPos, other, nodeCount,
                                  cutAgain ? cut : nodes, cutAgain ? (FaceTreeNode*)NULL : cut, contacts);
        } else {
            AddMeshMeshContacts(part, other, nodeCount, nodes, cut, contacts);
        }
    }
}

// The two bodies of BuildObjectPairContacts by their size.
struct ColliderPair {
    Collider* smaller;
    Collider* larger;
};

// A mark on the back memory for as long as it is in scope.
struct BackMemoryScope {
    BackMemoryScope() { PushBackMemoryMark(); }
    ~BackMemoryScope() { PopBackMemoryMark(); }
};

// The narrow phase of a pair of bodies: returns the list of contacts between them, made by the smaller
// body's collideParts and collideWithObject against the larger's parts, then by the larger's
// collideWithObject against the smaller's. sweep as CollideColliderParts takes it.
BodyContact* BuildObjectPairContacts(World* world, Collider** pair, s32 sweep)
{
    ColliderPair ordered;
    FaceTreeNode* cut;
    BodyContact* contactList = NULL;
    if (pair[0]->outerRadius > pair[1]->outerRadius) {
        ordered.smaller = pair[1];
        ordered.larger = pair[0];
    } else {
        ordered.smaller = pair[0];
        ordered.larger = pair[1];
    }
    // Room for the largest cut of a part of the larger body
    s32 nodeCapacity = 0;
    Collider* part;
    for (part = (Collider*)ordered.larger->parts.head; part; part = (Collider*)part->partLink.next) {
        if (part->tree.cutNodeCapacity > nodeCapacity) {
            nodeCapacity = part->tree.cutNodeCapacity;
        }
    }
    {
        BackMemoryScope mark;
        FaceTreeNode* nodeBuffer = (FaceTreeNode*)AllocateBackMemory(nodeCapacity * sizeof(FaceTreeNode));
        s32 nodeCount;
        // The smaller body against each part of the larger: a sphere, or a face tree whose surface the
        // smaller body's bounding sphere straddles
        for (part = (Collider*)ordered.larger->parts.head; part; part = (Collider*)part->partLink.next) {
            if (part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
                continue;
            }
            if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
                cut = NULL;
            } else {
                FaceTreeNode* tree = part->tree.nodes;
                if (!tree) {
                    continue;
                }
                cut = nodeBuffer;
                if (ClassifySphereInFaceTree(tree, &ordered.smaller->boundsCenter, ordered.smaller->boundsRadius,
                                             &cut) != FACE_TREE_CUT) {
                    continue;
                }
                nodeCount = cut - nodeBuffer;
                cut--;
            }
            ordered.smaller->descriptor()->collideParts(ordered.smaller, part, sweep, nodeCount, nodeBuffer, cut, &contactList);
            if (ordered.smaller->descriptor()->collideWithObject) {
                ordered.smaller->descriptor()->collideWithObject(ordered.smaller, part, nodeCount, nodeBuffer, cut, &contactList);
            }
        }
        // Then the larger body's extra test against each part of the smaller
        for (part = (Collider*)ordered.smaller->parts.head; part; part = (Collider*)part->partLink.next) {
            if (part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
                continue;
            }
            if (!(part->colliderFlags & COLLIDER_FLAG_SPHERE) && !part->tree.nodes) {
                continue;
            }
            if (ordered.larger->descriptor()->collideWithObject) {
                ordered.larger->descriptor()->collideWithObject(ordered.larger, part, part->tree.count,
                                                                part->tree.nodes, part->tree.nodes, &contactList);
            }
        }
    }
    return contactList;
}
