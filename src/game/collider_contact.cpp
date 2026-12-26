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
#include "functions/slot_pool.h"
#include "functions/vector_math.h"
#include "functions/face_tree.h"
#include "functions/heap.h"
#include "functions/memory_move.h"
#include "functions/pad_input.h"
#include "math_constants.h"
#include "mesh_hit_entry.h"
#include "scalar_math.h"

#define MAX_DIAMETER_SPANS 16       // the spans CollectSphereMeshHits takes of a sphere's diameter
#define MAX_VERTEX_HITS 64          // the vertex hits it keeps aside
#define MAX_MESH_EDGE_SPANS 128     // the edge spans AddMeshMeshContacts collects for each mesh
#define MAX_INSIDE_VERTICES 64      // room for the vertices of a mesh that lie inside the other; not checked
#define MAX_FACE_PATH 32            // room for the edges on the way between two faces of a mesh; not checked
#define MAX_PATH_SEARCH_STEPS 64    // room for the steps of the search for that way, the start among them; not checked
#define MAX_SPHERE_MESH_HITS 64     // the hits AddSphereMeshContacts makes contacts of
#define SWEEP_MIN_MOVE_SQUARED 1.0f // the square of how far a part moves in a frame before it is swept

// A surface kind's friction or bounce, times the weight it has against the other surface's: a pair's number is
// the sum of the two values over the sum of the two weights.
struct SurfaceWeight {
    f32 weight;
    f32 value;
};

// Both tables by SurfaceKind. A level can also give a collider the kinds without a name (SetColliderSurfaceKind).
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
    s32 side;
    Collider* part;
    BodyContact* contact = (BodyContact*)PopZeroedFreeSlot(&partA->world->contactPool);
    contact->depth = depth;
    contact->normal = *normal;
    ContactEnd* newEnd = contact->end;
    for (side = 0; side < 2; side++, newEnd++) {
        part = (side == 0) ? partA : partB;
        newEnd->part = part;
        if (part) {
            newEnd->body = part->body();
        } else {
            Vu0::Q(newEnd->velocity) = Vu0::Zero();
            newEnd->body = NULL;
        }
    }
    // End 0 at the point, end 1 the depth back along the normal
    contact->end[0].point = *point;
    Vu0::V(contact->end[1].point) = Vu0::MulAddX(Vu0::Vec::Of(*point), Vu0::Vec::Of(*normal), Vu0::Vec::Scalar(-depth));
    contact->kind = kind;
    // Each end's point in its part's frame, and its surface for the pair's friction and bounce
    for (side = 0; side < 2; side++) {
        ContactEnd* end = &contact->end[side];
        part = end->part;
        if (!part) {
            end->localPoint = end->point;
            end->surface = surfaces[side] = SURFACE_KIND_DEFAULT;
        } else {
            TransformPointBetweenFrames(NULL, part, &end->point, &end->localPoint);
            end->surface = surfaces[side] = (s8)part->surfaceKind;
        }
    }
    contact->friction = GetSurfacePairFriction(surfaces);
    contact->bounce = GetSurfacePairBounce(surfaces);
    contact->featureEnd0.any = featureEnd0;
    contact->featureEnd1.any = featureEnd1;
    for (side = 0; side < 2; side++) {
        Collider* handler = FindContactHandler(contact->end[side].part, offsetof(ColliderDescriptor, computeContactMaterial));
        if (handler) {
            CallComputeContactMaterial(handler, contact, side);
        }
    }
    ComputeContactVelocities(partA->world, 1, &contact);
    contact->next = *list;
    *list = contact;
    return contact;
}

// Puts a contact's end on its part's sphere, against the normal.
static inline void PutOnSphere(ContactEnd* end, Collider* part, BodyContact* contact)
{
    u128 center = Vu0::Q(part->worldPos);
    Vu0::Q(end->point) = Vu0::MulAddX(center, Vu0::Q(contact->normal), Vu0::Scalar(-part->sphereRadius));
}

// Moves each contact's end points with their parts. End 0 of a sphere on a mesh, and end 1 of a sphere-sphere or a
// swept-sphere contact, are put on the sphere's surface against the normal; any other end, end 0 of two spheres too,
// keeps its place in the part's frame.
// Bug: the normal points out of the sphere at end 1, so that end is put on the sphere's far side.
void RefreshContactEndPoints(World* world, s32 count, BodyContact** list)
{
    for (s32 i = 0; i < count; i++) {
        BodyContact* contact = list[i];
        for (s32 side = 0; side < 2; side++) {
            ContactEnd* end = &contact->end[side];
            if (!end->part) {
                continue;
            }
            if (side == 0) {
                switch (contact->kind) {
                case CONTACT_KIND_SPHERE_VERTEX:
                case CONTACT_KIND_SPHERE_EDGE:
                case CONTACT_KIND_SPHERE_FACE:
                    PutOnSphere(end, end->part, contact);
                    break;
                default:
                    TransformPointBetweenFrames(end->part, NULL, &end->localPoint, &end->point);
                    break;
                }
            } else if (contact->kind == CONTACT_KIND_SPHERE_SPHERE || contact->kind == CONTACT_KIND_SWEPT_SPHERE) {
                PutOnSphere(end, end->part, contact);
            } else {
                TransformPointBetweenFrames(end->part, NULL, &end->localPoint, &end->point);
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
            if (handler) {
                CallResolveContact(handler, contact, side);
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

// The dot product of two vectors' x, y and z.
static inline f32 DotProduct(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFpuFloat(Vu0::Dot(a, b));
}

static inline f32 DotProduct(const Vec4& a, const Vec4& b)
{
    return DotProduct(Vu0::Vec::Of(a), Vu0::Vec::Of(b));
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
    f32 lengthSq = DotProduct(dir, dir);
    u128 distSq;
    if (lengthSq < 0.0001f) {
        *t = 0.0f;
        distSq = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        *t = DotProduct(dir, rel) / lengthSq;
        u128 foot = Vu0::MulXSum(Vu0::Q(*a), Vu0::Scalar(1.0f), Vu0::Q(dir), Vu0::Scalar(lengthSq));
        u128 offset = Vu0::Sub(Vu0::Q(*p), foot);
        distSq = Vu0::Dot(offset, offset);
    }
    Vu0::StoreX(*dist, Vu0::Sqrt(distSq));
}

// Projects p on the segment from a to b: *t gets the nearest point's fraction of the way (0 to 1) and *dist
// the distance to it.
void MeasurePointToSegment(const Vec4* p, const Vec4* a, const Vec4* b, f32* t, f32* dist)
{
    Vec4 dir;
    Vec4 rel;
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    // along: the squared length here, the fraction of the way below
    f32 along = DotProduct(dir, dir);
    Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    u128 distSq;
    if (along < 0.0001f) {
        *t = 0.0f;
        distSq = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        along = DotProduct(dir, rel) / along;
        if (along < 0.0f) {
            *t = 0.0f;
        } else if (along > 1.0f) {
            *t = 1.0f;
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*b));
        } else {
            *t = along;
            // dir: the nearest point from here on
            Vu0::Q(dir) = Vu0::MulAddX(Vu0::Q(*a), Vu0::Q(dir), Vu0::Scalar(along));
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(dir));
        }
        distSq = Vu0::Dot(Vu0::Q(rel), Vu0::Q(rel));
    }
    Vu0::StoreX(*dist, Vu0::Sqrt(distSq));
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
        if (reach * reach <= Vu0::DistanceSquared(self->worldPos, other->meshCopy.faceCenters[index])) {
            continue;
        }
        face->flags |= MESH_FACE_NEAR;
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

// Takes the item at index out of an array of count items: moves those after it down by one.
template <class T> static inline void RemoveAt(T* items, s32 count, s32 index)
{
    MoveMemory(items + index, items + index + 1, (count - index) * sizeof(T) - sizeof(T));
}

// Turns a span around, so that the end inside comes first.
static inline void ReverseSpan(ColliderSpan* span)
{
    Swap(span->point[0], span->point[1]);
    Swap(span->normal[0], span->normal[1]);
    Swap(span->entryFace, span->exitFace);
    Swap(span->time[0], span->time[1]);
    span->insideEnd = 1;
}

// Sorts the edge spans of one mesh inside the other: a span with one end inside goes to the group of
// that end's vertex (vertices[j] is group j's), flipped if need be so that the inside end comes
// first; a span through the whole mesh goes to the *crossing list.
// Bug: the groups are not bounded, so more than MAX_INSIDE_VERTICES of them write past vertices and groups.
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
        if (hit->entryFace && hit->exitFace) {
            hit->next = *crossing;
            *crossing = hit;
            continue;
        }
        if (!hit->entryFace && !hit->exitFace) {
            hit->next = enclosed;
            enclosed = hit;
            continue;
        }
        if (!hit->exitFace) {
            ReverseSpan(hit);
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
        if (groups[j]->next) {
            continue;
        }
        for (hit = enclosed; hit; hit = hit->next) {
            if (hit->edge->v[0] == vertices[j] || hit->edge->v[1] == vertices[j]) {
                goto nextGroup;
            }
        }
        groups[j]->next = *crossing;
        *crossing = groups[j];
        RemoveAt(groups, groupCount, j);
        RemoveAt(vertices, groupCount, j);
        j--;
        groupCount--;
    nextGroup:;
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
// Bug: the search is not bounded: one of more than MAX_PATH_SEARCH_STEPS steps writes past steps, and a way of more
// than MAX_FACE_PATH spans writes past out.
s32 FindEdgePathBetweenFaces(MeshFace* faces, s32 start, s32 target, ColliderSpan* crossing, ColliderSpan** out)
{
    FacePathStep steps[MAX_PATH_SEARCH_STEPS];
    s32 pathLength;
    s32 stepCount;
    s32 i;

    steps[0].parent = NULL;
    steps[0].via = NULL;
    steps[0].face = start;
    for (i = 0, stepCount = 1; i < stepCount; i++) {
        FacePathStep* step = &steps[i];
        for (ColliderSpan* hit = crossing; hit; hit = hit->next) {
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
                for (; step->via; step = step->parent) {
                    out[pathLength++] = step->via;
                }
                goto clearMarks;
            }
            MeshFace* reached = &faces[face];
            if (!(reached->flags & MESH_FACE_VISITED)) {
                reached->flags |= MESH_FACE_VISITED;
                FacePathStep* added = &steps[stepCount++];
                added->parent = step;
                added->via = hit;
                added->face = face;
            }
        }
    }
    pathLength = 0;
clearMarks:
    for (i = 0; i < stepCount; i++) {
        faces[steps[i].face].flags &= ~MESH_FACE_VISITED;
    }
    return pathLength;
}

// A point's distance from the plane through planePoint with a unit normal, negative behind it.
static inline f32 DistanceFromPlane(const Vec4& point, const Vec4& planePoint, const Vec4& normal)
{
    Vu0::Vec offset = Vu0::Sub(Vu0::Vec::Of(point), Vu0::Vec::Of(planePoint));
    return DotProduct(offset, Vu0::Vec::Of(normal));
}

// A point's distance from a face's plane, negative behind it.
static inline f32 DistanceFromPlane(const Vec4& point, const MeshFace* face)
{
    return DotProduct(point, face->normal) - face->dist;
}

// Finds a vertex's contact with a face in a list, NULL when it has none.
static inline BodyContact* FindVertexFaceContact(BodyContact* list, const Vec4* vertex, const MeshFace* face)
{
    BodyContact* contact;
    for (contact = list; contact; contact = contact->next) {
        if (contact->kind == CONTACT_KIND_VERTEX_FACE && contact->featureEnd0.vertex == vertex
            && contact->featureEnd1.face == face) {
            break;
        }
    }
    return contact;
}

// Adds a vertex-face contact for an edge of self that passes through other (hit): the face that self's center is
// further in front of gets the end on the other side of other. Adds none when an edge of other crosses one of the
// edge's faces or the vertex has that contact already. spans holds self's edge spans, then other's.
static inline void AddCrossingEdgeEndContact(Collider* self, Collider* other, const ColliderSpan* hit,
                                             const ColliderSpan spans[2][MAX_MESH_EDGE_SPANS],
                                             s32 otherSpanCount, BodyContact** list)
{
    MeshEdge* edge = hit->edge;
    for (s32 i = 0; i < otherSpanCount; i++) {
        const ColliderSpan* otherHit = &spans[1][i];
        MeshFace* ownFaces = self->meshCopy.faces;
        if (otherHit->entryFace == &ownFaces[edge->face[0]] || otherHit->entryFace == &ownFaces[edge->face[1]]
            || otherHit->exitFace == &ownFaces[edge->face[0]] || otherHit->exitFace == &ownFaces[edge->face[1]]) {
            return;
        }
    }
    f32 entryDist = DistanceFromPlane(self->worldPos, hit->point[0], hit->normal[0]);
    f32 exitDist = DistanceFromPlane(self->worldPos, hit->point[1], hit->normal[1]);
    // hit goes right through other, so its insideEnd is 0: the edge's end in front of the entry face
    s32 end = hit->insideEnd;
    MeshFace* face;
    if (entryDist > exitDist) {
        face = hit->entryFace;
        end = 1 - hit->insideEnd;
    } else {
        face = hit->exitFace;
    }
    Vec4* vertex = &self->meshCopy.verts[edge->v[end]];
    if (FindVertexFaceContact(*list, vertex, face)) {
        return;
    }
    CreatePooledContact(self, other, vertex, &face->normal, DistanceFromPlane(*vertex, face), CONTACT_KIND_VERTEX_FACE,
                        vertex, face, list);
}

// The two colliders of a vertex group: the one the vertex is of, and the one it lies inside.
struct VertexGroupPair {
    Collider* self;
    Collider* other;
};

// Adds the contacts of one vertex of pair's self that lies inside its other, from the group of its edges' spans
// there. The face the group is the least deep behind gets the vertex, and each edge that leaves by another face and
// reaches deeper gets a contact of its own.
static inline void AddVertexGroupContacts(const VertexGroupPair* pair, ColliderSpan* group, s32 vertex,
                                          BodyContact** list)
{
    Vec4* verts = pair->self->meshCopy.verts;
    Vec4* vertexPoint = &verts[vertex];
    f32 bestDist = -F32_MAX;
    MeshFace* bestFace = NULL;
    f32 bestVertexDot;
    ColliderSpan* edgeSpan;
    ColliderSpan* faceSpan;
    // Find the face the group is the least deep behind, going by the deepest point: the vertex, or the far end of an
    // edge that leaves by another face
    for (faceSpan = group; faceSpan; faceSpan = faceSpan->next) {
        MeshFace* candidate = faceSpan->exitFace;
        if (candidate->flags & MESH_FACE_SEEN) {
            continue;
        }
        candidate->flags |= MESH_FACE_SEEN;
        f32 vertexDot = DotProduct(*vertexPoint, candidate->normal);
        f32 lowest = vertexDot;
        for (edgeSpan = group; edgeSpan; edgeSpan = edgeSpan->next) {
            if (edgeSpan->exitFace == candidate) {
                continue;
            }
            f32 farDot = DotProduct(verts[edgeSpan->edge->v[1 - edgeSpan->insideEnd]], candidate->normal);
            if (farDot < lowest) {
                lowest = farDot;
            }
        }
        lowest -= candidate->dist;
        if (lowest > bestDist) {
            bestFace = candidate;
            bestDist = lowest;
            bestVertexDot = vertexDot;
        }
    }
    for (faceSpan = group; faceSpan; faceSpan = faceSpan->next) {
        faceSpan->exitFace->flags &= ~MESH_FACE_SEEN;
    }
    CreatePooledContact(pair->self, pair->other, vertexPoint, &bestFace->normal, bestVertexDot - bestFace->dist,
                        CONTACT_KIND_VERTEX_FACE, &pair->self->meshCopy.verts[vertex], bestFace, list);
    for (edgeSpan = group; edgeSpan; edgeSpan = edgeSpan->next) {
        if (edgeSpan->exitFace == bestFace) {
            continue;
        }
        f32 dot = DotProduct(edgeSpan->point[1], bestFace->normal);
        if (dot < bestVertexDot) {
            CreatePooledContact(pair->self, pair->other, &edgeSpan->point[1], &bestFace->normal, dot - bestFace->dist,
                                CONTACT_KIND_EDGE_FACE, edgeSpan->edge, bestFace, list);
        }
    }
}

// Adds the contacts of two meshes (nodes is the cut of other's face tree near self, tree its root):
// for each vertex inside the other mesh a vertex-face contact, with edge-face ones for its edges
// that reach deeper, then edge-edge contacts where an edge of self passes through a ridge of other.
void AddMeshMeshContacts(Collider* self, Collider* other, s32 nodeCount, FaceTreeNode* nodes, FaceTreeNode* tree,
                         BodyContact** list)
{
    // [0] is for self's edges inside other, [1] for other's edges inside self
    s32 spanCounts[2];
    ColliderSpan spans[2][MAX_MESH_EDGE_SPANS];
    s32 groupCounts[2];
    s32 vertices[2][MAX_INSIDE_VERTICES];
    ColliderSpan* groups[2][MAX_INSIDE_VERTICES];
    ColliderSpan* crossing[2];
    VertexGroupPair pair;
    s32 i;

    // Each mesh's edge spans inside the other, grouped by the vertex inside
    spanCounts[0] = CollectMeshEdgeSpans(other, self, tree, MAX_MESH_EDGE_SPANS, spans[0]);
    spanCounts[1] = CollectNearFaceEdgeSpans(self, other, nodeCount, nodes, MAX_MESH_EDGE_SPANS, spans[1]);
    if (spanCounts[0] == 0 && spanCounts[1] == 0) {
        return;
    }
    for (i = 0; i < 2; i++) {
        GroupEdgeSpansByVertex(spanCounts[i], spans[i], &groupCounts[i], vertices[i], groups[i], &crossing[i]);
    }
    pair.self = self;
    pair.other = other;
    // Each vertex group, self's vertices in other and then the other way round
    for (i = 0; i < 2; i++) {
        for (s32 j = 0; j < groupCounts[i]; j++) {
            AddVertexGroupContacts(&pair, groups[i][j], vertices[i][j], list);
        }
        Swap(pair.self, pair.other);
    }
    // Each edge of self that goes in through one face of other and out through another: an edge-edge
    // contact at the closest points with each edge on the way between the two faces
    for (ColliderSpan* hit = crossing[0]; hit; hit = hit->next) {
        if (!hit->entryFace || !hit->exitFace) {
            continue;
        }
        ColliderSpan* path[MAX_FACE_PATH];
        MeshFace* faces = other->meshCopy.faces;
        s32 pathLength = FindEdgePathBetweenFaces(faces, hit->entryFace - faces, hit->exitFace - faces, crossing[1],
                                                  path);
        if (pathLength > 0) {
            for (s32 step = 0; step < pathLength; step++) {
                ColliderSpan* otherHit = path[step];
                // [0] is of self's edge, [1] of other's; ends holds the two vertices of each
                f32 params[2];
                Vec4 normal;
                Vec4 points[2];
                Vec4* ends[2][2];
                f32 depth;
                ends[0][0] = &self->meshCopy.verts[hit->edge->v[0]];
                ends[0][1] = &self->meshCopy.verts[hit->edge->v[1]];
                ends[1][0] = &other->meshCopy.verts[otherHit->edge->v[0]];
                ends[1][1] = &other->meshCopy.verts[otherHit->edge->v[1]];
                FindClosestLineParams(ends[0][0], ends[0][1], ends[1][0], ends[1][1], params, &depth, &normal);
                Vu0::V(points[0]) = Vu0::PointBetweenAsVec(*ends[0][0], *ends[0][1], params[0]);
                Vu0::V(points[1]) = Vu0::PointBetweenAsVec(*ends[1][0], *ends[1][1], params[1]);
                CreatePooledContact(self, other, &points[0], &normal, -depth, CONTACT_KIND_EDGE_EDGE, hit->edge,
                                    otherHit->edge, list);
            }
        } else {
            // No way between them
            AddCrossingEdgeEndContact(self, other, hit, spans, spanCounts[1], list);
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

// Marks a face (MESH_FACE_REACHED) when the sphere reaches the disc around it: in its plane, about its center, of the
// radius in faceRadii.
static inline void MarkFaceIfReached(Vec4* center, f32 radius, CollisionMesh* mesh, MeshFace* face)
{
    s32 index = face - mesh->faces;
    f32 reach = radius + mesh->faceRadii[index];
    if (reach * reach <= Vu0::DistanceSquared(*center, mesh->faceCenters[index])) {
        return;
    }
    f32 planeDist = DistanceFromPlane(*center, face);
    u128 inPlane = Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(-planeDist));
    f32 centerDist = Vu0::Distance(inPlane, Vu0::Q(mesh->faceCenters[index]));
    f32 edgeDist = MaxF(centerDist - mesh->faceRadii[index], 0.0f);
    if (edgeDist * edgeDist + planeDist * planeDist > radius * radius) {
        return;
    }
    face->flags |= MESH_FACE_REACHED;
}

// Returns the face through which a span comes nearest to the middle of its segment.
static inline MeshFace* GetFaceNearMiddle(const ColliderSpan* span)
{
    return (span->time[0] + span->time[1] > 1.0f) ? span->entryFace : span->exitFace;
}

// How a sphere touches an edge.
struct EdgeTouch {
    Vec4 edgeDir;   // from the edge's first end to its second
    Vec4 toCenter;  // from the edge's nearest point to the sphere's center
    Vec4 normal;    // the same at length 1
};

// Finds the point of an edge nearest to a sphere's center: sets touch's edgeDir and toCenter. Returns the vertex the
// point is at, or -1 for a point between the two.
static inline s32 FindNearestOnEdge(const Vec4* center, const MeshEdge* edge, const Vec4* verts, EdgeTouch* touch)
{
    s32 vertexIndex;
    const Vec4* start = &verts[edge->v[0]];
    const Vec4* end = &verts[edge->v[1]];
    Vu0::V(touch->edgeDir) = Vu0::Sub(Vu0::Vec::Of(*end), Vu0::Vec::Of(*start));
    Vu0::V(touch->toCenter) = Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(*start));
    f32 t = DotProduct(touch->toCenter, touch->edgeDir) / DotProduct(touch->edgeDir, touch->edgeDir);
    if (t < 0.0001f) {
        vertexIndex = edge->v[0];
    } else if (t > 0.9999f) {
        vertexIndex = edge->v[1];
        Vu0::V(touch->toCenter) = Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(*end));
    } else {
        vertexIndex = -1;
        Vec4 nearest;
        Vu0::V(nearest) = Vu0::MulAddX(Vu0::Vec::Of(*start), Vu0::Vec::Of(touch->edgeDir), Vu0::Vec::Scalar(t));
        Vu0::V(touch->toCenter) = Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(nearest));
    }
    return vertexIndex;
}

// Finds the point dist along a direction from a sphere's center.
static inline void FindPointAlong(const Vec4* center, const Vec4& dir, f32 dist, Vec4* point)
{
    Vu0::Q(*point) = Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(dir), Vu0::Scalar(dist));
}

static inline void SetFaceHit(MeshHitEntry* hit, const Vec4& point, MeshFace* face)
{
    hit->point = point;
    hit->normal = face->normal;
    hit->depth = DistanceFromPlane(point, face);
    hit->kind = CONTACT_KIND_SPHERE_FACE;
    hit->feature.face = face;
}

static inline void SetEdgeHit(MeshHitEntry* hit, const Vec4& point, const Vec4& normal, f32 depth, MeshEdge* edge)
{
    hit->point = point;
    hit->normal = normal;
    hit->depth = depth;
    hit->kind = CONTACT_KIND_SPHERE_EDGE;
    hit->feature.edge = edge;
}

static inline void SetVertexHit(VertexHit* hit, s32 vertex, const Vec4& point, const Vec4& normal, f32 depth)
{
    hit->vertex = vertex;
    hit->point = point;
    hit->normal = normal;
    hit->depth = depth;
}

// Collects up to cap hits of a sphere on a mesh, each on the largest feature it touches: a face it touches
// inside its edges, an edge between two faces it reaches but touches neither of so, or a vertex none
// of those edges ends at. Without cut, list is the root of the mesh's tree or of a cut of it, and count at least the
// nodes a cut of that can need; with it, list is already the count nodes of the cut near the sphere and cut its root.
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
        cut--;  // from the cut's end to its last node, the root
    }
    for (i = count; --i >= 0;) {
        face = list[i].face;
        MarkFaceIfReached(center, radius, mesh, face);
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
        ColliderSpan spans[MAX_DIAMETER_SPANS];
        Vec4 point;
        FindPointAlong(center, face->normal, radius, &top);
        FindPointAlong(center, face->normal, -radius, &bottom);
        s32 spanCount = CollectFaceTreeSpans(cut, &top, &bottom, NULL, ARRAY_COUNT(spans), spans);
        s32 index;
        for (index = 0; index < spanCount; index++) {
            const ColliderSpan* span = &spans[index];
            if (GetFaceNearMiddle(span) == face) {
                break;
            }
        }
        if (index >= spanCount) {
            continue;
        }
        // The contact is at the bottom, the sphere's point furthest against the normal
        FindPointAlong(center, face->normal, -radius, &point);
        if (hitCount < cap) {
            hit = &out[hitCount++];
            SetFaceHit(hit, point, face);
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
        Vec4* verts = mesh->verts;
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
            EdgeTouch touch;
            s32 vertexIndex = FindNearestOnEdge(center, edge, verts, &touch);
            f32 distSq = DotProduct(touch.toCenter, touch.toCenter);
            if (distSq > radius * radius) {
                continue;
            }
            Vec4 point;
            f32 depth;
            if (vertexIndex >= 0) {
                for (s32 j = vertexHitCount - 1; j >= 0; j--) {
                    if (vertexHits[j].vertex == vertexIndex) {
                        goto nextEdge;
                    }
                }
            }
            depth = Fpu::Sqrt(distSq);
            Vu0::Q(touch.normal) = Vu0::MulX(Vu0::Q(touch.toCenter), Vu0::Scalar(1.0f / depth));
            FindPointAlong(center, touch.normal, -radius, &point);
            depth -= radius;
            if (vertexIndex >= 0) {
                if (vertexHitCount < ARRAY_COUNT(vertexHits)) {
                    SetVertexHit(&vertexHits[vertexHitCount++], vertexIndex, point, touch.normal, depth);
                }
            } else if (hitCount < cap) {
                hit = &out[hitCount++];
                SetEdgeHit(hit, point, touch.normal, depth, edge);
                if (hitCount >= cap) {
                    goto clearMarks;
                }
            }
        nextEdge:;
        }
    }
    lastEdge = hitCount;
    // Vertex hits, on the vertices no edge hit ends at
    for (s32 j = vertexHitCount - 1; j >= 0; j--) {
        VertexHit* kept = &vertexHits[j];
        s32 vertexIndex = kept->vertex;
        for (s32 edgeHit = firstEdge; edgeHit < lastEdge; edgeHit++) {
            hit = &out[edgeHit];
            MeshEdge* edge = hit->feature.edge;
            if (edge->v[0] == vertexIndex || edge->v[1] == vertexIndex) {
                goto nextVertex;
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
    nextVertex:;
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
    f32 distSq = DotProduct(offset, offset);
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
    f32 best = DotProduct(part->worldPos, *normal);
    if (part->meshCopy.vertCount > 0) {
        Vec4* verts = part->meshCopy.verts;
        *out = part->worldPos;
        for (s32 i = part->meshCopy.vertCount; --i >= 0; ) {
            f32 dot = DotProduct(verts[i], *normal);
            if (dot < best) {
                *out = verts[i];
                best = dot;
            }
        }
    } else {
        best -= part->sphereRadius;
        Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(part->worldPos), Vu0::Q(*normal), Vu0::Scalar(-part->sphereRadius));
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
    if (count > 0 && !spans[0].entryFace) {
        firstEntry = 1;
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
    Vu0::Q(motion) = Vu0::Sub(Vu0::Q(*end), Vu0::Q(*start));
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*start), Vu0::Q(*center));
    f32 quadA = DotProduct(motion, motion);
    f32 quadB = 2.0f * DotProduct(motion, offset);
    f32 quadC = DotProduct(offset, offset) - radius * radius;
    f32 discriminant = quadB * quadB - quadA * (4.0f * quadC);
    if (discriminant < 0.0f) {
        return 0;
    }
    f32 time = (-quadB - Fpu::Sqrt(discriminant)) / (2.0f * quadA);
    if (time < 0.0f || time > 1.0f) {
        return 0;
    }
    Vu0::Q(point) = Vu0::PointBetweenEndFirst(*start, *end, time);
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
        *outPlaneDist = DotProduct(normal, *center) + radius;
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
// another. With sweep, a part that moved more than a unit since the last frame is swept first. nodes holds the
// nodeCount nodes of other's face tree near this body, cut the root of that cut.
void CollideColliderParts(Collider* self, Collider* other, s32 sweep, s32 nodeCount, FaceTreeNode* nodes,
                          FaceTreeNode* cut, BodyContact** contacts)
{
    ScopeMarker scope;
    for (Collider* part = self->firstPart(); part; part = part->nextPart()) {
        if (part->partUntouchable) {
            continue;
        }
        if (!part->isSphere && !part->tree.nodes) {
            continue;
        }
        // A part locked to its body meets neither another locked part nor one that ignores them
        if ((part->ignoresLocked || part->lockedToBody) && (other->ignoresLocked || other->lockedToBody)
            && (part->lockedToBody || other->lockedToBody)) {
            continue;
        }
        // Whichever of the two moved far enough since the last frame is first swept against the other
        if (sweep) {
            if (!part->sweepDisabled && Vu0::DistanceSquared(part->previousPos, part->worldPos) > SWEEP_MIN_MOVE_SQUARED) {
                if (other->isSphere) {
                    if (AddSweptPartSphereContact(part, other, contacts)) {
                        part->hasSweptContact = 1;
                        continue;
                    }
                } else if (AddSweptPartMeshContact(part, other, nodeCount, nodes, cut, contacts)) {
                    part->hasSweptContact = 1;
                    continue;
                }
            }
            if (!other->sweepDisabled && Vu0::DistanceSquared(other->previousPos, other->worldPos) > SWEEP_MIN_MOVE_SQUARED) {
                if (part->isSphere) {
                    if (AddSweptPartSphereContact(other, part, contacts)) {
                        other->hasSweptContact = 1;
                        continue;
                    }
                } else if (AddSweptPartMeshContact(other, part, part->tree.count, part->tree.nodes,
                                                   part->tree.nodes, contacts)) {
                    other->hasSweptContact = 1;
                    continue;
                }
            }
        }
        if (other->isSphere) {
            if (part->isSphere) {
                AddSphereSphereContact(part, other, contacts);
            } else {
                AddSphereMeshContacts(other, other->sphereRadius, &other->worldPos, part, part->tree.cutNodeCapacity,
                                      part->tree.nodes, NULL, contacts);
            }
        } else if (part->isSphere) {
            // The cut was made at the body's bounds: a sphere other than those is cut again from its root
            s32 cutAgain = part != self || part->sphereRadius != part->boundsRadius;
            AddSphereMeshContacts(part, part->sphereRadius, &part->worldPos, other, nodeCount,
                                  cutAgain ? cut : nodes, cutAgain ? NULL : cut, contacts);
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
    for (part = ordered.larger->firstPart(); part; part = part->nextPart()) {
        nodeCapacity = MaxInt(nodeCapacity, part->tree.cutNodeCapacity);
    }
    {
        BackMemoryScope mark;
        FaceTreeNode* nodeBuffer = (FaceTreeNode*)AllocateBackMemory(nodeCapacity * sizeof(FaceTreeNode));
        s32 nodeCount;  // not set for a sphere, which has no nodes
        // The smaller body against each part of the larger: a sphere, or a face tree whose surface the
        // smaller body's bounding sphere straddles
        for (part = ordered.larger->firstPart(); part; part = part->nextPart()) {
            if (part->partUntouchable) {
                continue;
            }
            if (part->isSphere) {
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
                cut--;  // from the cut's end to its last node, the root
            }
            ordered.smaller->descriptor()->collideParts(ordered.smaller, part, sweep, nodeCount, nodeBuffer, cut, &contactList);
            if (ordered.smaller->descriptor()->collideWithObject) {
                ordered.smaller->descriptor()->collideWithObject(ordered.smaller, part, nodeCount, nodeBuffer, cut, &contactList);
            }
        }
        // Then the larger body's extra test against each part of the smaller
        for (part = ordered.smaller->firstPart(); part; part = part->nextPart()) {
            if (part->partUntouchable) {
                continue;
            }
            if (!part->isSphere && !part->tree.nodes) {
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
