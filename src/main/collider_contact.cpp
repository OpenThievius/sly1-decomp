// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "button_code.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "fpu.h"
#include "vu0.h"
#include "collider.h"
#include "cone_volume.h"
#include "scope_marker.h"
#include "placed_object.h"
#include "shapes.h"
#include "world.h"
#include "mesh_collision.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/zone_collider.h"
#include "functions/heap.h"

// Contacts between colliders: the friction and bounce of a pair of surface kinds, the pooled
// contact chains, the searches over a collider's edges, and class 0x03's contact method
// (CollideColliderParts) with the routines it runs, most of them VU0 assembly.

// MeshFace::flags marks the contact searches set on the faces they visit and clear on the way out.
#define MESH_FACE_NEAR 0x1          // CollectMeshEdgeHitsFromFaces: its bounding sphere reaches the collider
#define MESH_FACE_EDGES_DONE 0x2    // CollectMeshEdgeHitsFromFaces: its edges are collected
#define MESH_FACE_VISITED 0x4       // FindGraphPath: reached by the search
#define MESH_FACE_SEEN 0x8          // CreateMeshPairContacts: already scored for this vertex group
#define MESH_FACE_REACHED 0x10      // CollectMeshHits: the sphere reaches its plane within its bounds
#define MESH_FACE_EDGES_TESTED 0x20 // CollectMeshHits: its edges are tested
#define MESH_FACE_FACE_TESTED 0x40  // CollectMeshHits: tested for a face hit
#define MESH_FACE_FACE_HIT 0x80     // CollectMeshHits: the sphere hits it whole

// The descriptor slots FindHandlerForSlot looks up, as byte offsets (ColliderDescriptor).
#define SLOT_COMPUTE_CONTACT_VALUE 0x100 // computeContactValue, slot 60
#define SLOT_RESOLVE_CONTACT 0x104       // resolveContact, slot 61

// Colliders whose parts carry either bit make no contact with each other when one of them has
// bit 56 [inference: two groups of non-colliding parts].
#define COLLIDER_FLAG_CONTACT_GROUP_A (1ULL << 47)
#define COLLIDER_FLAG_CONTACT_GROUP_B (1ULL << 56)

// The most hits each contact search keeps.
#define MAX_MESH_EDGE_HITS 0x80
#define MAX_MESH_HITS 0x40

// A surface kind's weight and value; a pair's number is the sum of the values over the sum of
// the weights.
struct SurfaceWeight { f32 weight; f32 value; };

SurfaceWeight g_surfaceFriction[13] = {
    {1.0f, 0.5f},
    {3.0f, 2.4f},
    {1.0f, 0.4f},
    {1.0f, 0.5f},
    {1.0f, 0.4f},
    {1.0f, 1.0f},
    {5.0f, 0.5f},
    {1.0f, 1.5f},
    {3.0f, 1.5f},
    {3.0f, 2.4f},
    {1.0f, 0.5f},
    {1.0f, -10.0f},
    {1.0f, -10.0f}
};
SurfaceWeight g_surfaceBounce[13] = {
    {1.0f, 0.5f},
    {5.0f, 1.0f},
    {1.0f, 0.8f},
    {1.0f, 0.4f},
    {1.0f, 0.6f},
    {1.0f, 0.9f},
    {1.0f, 0.1f},
    {1.0f, -1.0f},
    {1.0f, -1.0f},
    {1.0f, -1.0f},
    {1.0f, -1.0f},
    {1.0f, 0.5f},
    {1.0f, 1.0f}
};

// Two surface kinds, indexes into the weight tables.
struct SurfacePair { s32 first; s32 second; };

// The friction of two surface types together: the sum of their values over the sum of their weights,
// at least 0, and a fifth of that while the Slippery Objects code is on.
f32 GetSurfacePairFriction(SurfacePair* pair)
{
    f32 num = g_surfaceFriction[pair->first].value + g_surfaceFriction[pair->second].value;
    f32 den = g_surfaceFriction[pair->first].weight + g_surfaceFriction[pair->second].weight;
    f32 result = num / den;
    if (result < 0.0f) result = 0.0f;
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_SLIPPERY_OBJECTS) result = result * 0.2f;
    return result;
}

// The bounce of two surface types together: the sum of their values over the sum of their weights,
// clamped to 0..1.
f32 GetSurfacePairBounce(SurfacePair* pair)
{
    f32 one = 1.0f;
    f32 num = g_surfaceBounce[pair->first].value + g_surfaceBounce[pair->second].value;
    f32 den = g_surfaceBounce[pair->first].weight + g_surfaceBounce[pair->second].weight;
    f32 result = num / den;
    if (result < 0.0f) return 0.0f;
    if (one < result) result = one;
    return result;
}

// A pooled contact as CreatePooledContact fills it: two ends of 0x40 bytes (the body and the part, a
// surface number, the point and its two transforms), the normal, then the numbers.
struct PooledEnd {
    Collider* body;         // 0x00
    Collider* part;         // 0x04
    s32 surface;            // 0x08
    u8 pad0C[4];
    Vec4 point;            // 0x10: ContactEnd::point
    Vec4 localPoint;       // 0x20: ContactEnd::localPoint: point in the part's frame
    Vec4 velocity;         // 0x30: ContactEnd::velocity, zeroed here
};
struct PooledContact {
    PooledEnd end[2];       // 0x00
    Vec4 normal;            // 0x80: BodyContact::normal
    f32 depth;              // 0x90: how far the two ends are pressed into each other
    f32 friction;           // 0x94: the surface pair's friction
    f32 bounce;             // 0x98: the surface pair's bounce
    s32 kind;               // 0x9C
    void* vertex;           // 0xA0: the vertex the contact came from
    void* face;             // 0xA4: the face the contact came from
    u8 padA8[0xD0 - 0xA8];
    PooledContact* next;    // 0xD0
};

// Makes one contact from the pool for two parts (the second may be none): stores the penetration
// depth, point, normal and kind, the body and the point in each part's frame at both ends, the
// surface-pair friction and bounce and the vertex and face involved; lets each end's handler
// (slot 60) see it, completes it (NotifyContactEnds) and links it to the front of the list *list.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
PooledContact* CreatePooledContact(void* partA, void* partB, void* point, void* normal, f32 depth, s32 kind, void* vertex, void* face, void* list)
{
    s32 surfaces[2];
    Vec4 scale;
    PooledContact* contact;
    s32 side;
    Collider* part;
    // A zeroed contact from the world's pool: its depth, normal, and each end's part and body
    contact = (PooledContact*)PopZeroedFreeSlot(&((BaseObject*)partA)->world->contactPool);
    contact->depth = depth;
    contact->normal = *(Vec4*)normal;
    PooledEnd* end = contact->end;
    for (side = 0; side < 2; side++) {
        part = (side != 0) ? (Collider*)partB : (Collider*)partA;
        end->part = part;
        if (part != 0) {
            end->body = (Collider*)part->root;
        } else {
            Vu0::Q(end->velocity) = Vu0::Zero();
            end->body = 0;
        }
        end++;
    }
    // End 0 at the point, end 1 the depth back along the normal
    contact->end[0].point = *(Vec4*)point;
    Vu0::Q(scale) = Vu0::FromFloat(-depth);
    *(Vu0::Vec*)&contact->end[1].point = Vu0::MulAddX(Vu0::Vec::Of(*(Vec4*)point), Vu0::Vec::Of(*(Vec4*)normal), Vu0::Vec::Of(scale));
    contact->kind = kind;
    // Each end's point in its part's frame, and its surface for the pair's friction and bounce
    for (side = 0; side < 2; side++) {
        PooledEnd* pooledEnd = &contact->end[side];
        part = pooledEnd->part;
        if (part == 0) {
            pooledEnd->localPoint = pooledEnd->point;
            surfaces[side] = 0;
            pooledEnd->surface = 0;
        } else {
            TransformPointBetweenFrames(0, part, &pooledEnd->point, &pooledEnd->localPoint);
            s32 surface = (s8)part->surfaceKind;
            surfaces[side] = surface;
            pooledEnd->surface = surface;
        }
    }
    contact->friction = GetSurfacePairFriction((SurfacePair*)surfaces);
    contact->bounce = GetSurfacePairBounce((SurfacePair*)surfaces);
    contact->vertex = vertex;
    contact->face = face;
    // Each end's handler for slot 0x100 may adjust it; then the ends are told and it joins the
    // list
    for (side = 0; side < 2; side++) {
        Collider* obj = FindHandlerForSlot(contact->end[side].part, SLOT_COMPUTE_CONTACT_VALUE);
        if (obj != 0) {
            void (*fn)(Collider*, PooledContact*, s32) = (void (*)(Collider*, PooledContact*, s32))obj->desc03()->computeContactValue;
            if (fn != 0) {
                fn(obj, contact, side);
            }
        }
    }
    NotifyContactEnds(((BaseObject*)partA)->world, 1, (BodyContact**)&contact);
    contact->next = *(PooledContact**)list;
    *(PooledContact**)list = contact;
    return contact;
}

// Carries each contact's end points into the world: an end on a part takes the part's frame
// (TransformPointBetweenFrames), except for the kinds whose end lies on the part's sphere, where
// the point is the part's centre moved by its radius against the contact's normal (kinds 4 to 6
// at end 0, kinds 7 and 9 at end 1).
void RefreshContactEndPoints(World* world, s32 count, BodyContact** list)
{
    for (s32 i = 0; i < count; i++) {
        BodyContact* contact = list[i];
        for (s32 side = 0; side < 2; side++) {
            ContactEnd* end = &contact->end[side];
            Collider* part = end->part;
            if (part == 0) {
                continue;
            }
            // An end on a part's sphere sits on its surface against the normal; any other follows
            // the part's frame
            if (side == 0) {
                switch (contact->kind) {
                case CONTACT_KIND_SPHERE_VERTEX:
                case CONTACT_KIND_SPHERE_EDGE:
                case CONTACT_KIND_SPHERE_FACE: {
                    u128 centre = Vu0::Q(part->worldPos);
                    Vu0::Q(end->point) = Vu0::MulAddX(centre, Vu0::Q(contact->normal), Vu0::Scalar(-part->sphereRadius));
                    break;
                }
                default:
                    TransformPointBetweenFrames(end->part, 0, &end->localPoint, &end->point);
                    break;
                }
            } else if (contact->kind == CONTACT_KIND_SPHERE_SPHERE || contact->kind == CONTACT_KIND_SWEPT_SPHERE) {
                u128 centre = Vu0::Q(part->worldPos);
                Vu0::Q(end->point) = Vu0::MulAddX(centre, Vu0::Q(contact->normal), Vu0::Scalar(-part->sphereRadius));
            } else {
                TransformPointBetweenFrames(part, 0, &end->localPoint, &end->point);
            }
        }
    }
}

// For each contact of the list, works out the motion of each end's point and calls the part's
// slot 59 for it, then each end's contact handler (slot 61, the one found by FindHandlerForSlot)
// and stores the relative velocity of the ends (v B0).
void NotifyContactEnds(World* world, s32 count, BodyContact** list)
{
    for (s32 i = 0; i < count; i++) {
        BodyContact* contact = list[i];
        s32 side;
        for (side = 0; side < 2; side++) {
            if (contact->end[side].part != 0) {
                ComputeObjectMotionInFrame(contact->end[side].part, 0, &contact->end[side].point, &contact->end[side].velocity, 0, 0, 0);
                ((void (*)(Collider*, BodyContact*, s32))contact->end[side].part->desc03()->addContactVertexBlendVelocity)(contact->end[side].part, contact, side);
            }
        }
        for (side = 0; side < 2; side++) {
            Collider* handler = FindHandlerForSlot(contact->end[side].part, SLOT_RESOLVE_CONTACT);
            if (handler != 0) {
                void (*fn)(Collider*, BodyContact*, s32) = (void (*)(Collider*, BodyContact*, s32))handler->desc03()->resolveContact;
                if (fn != 0) {
                    fn(handler, contact, side);
                }
            }
        }
        Vu0::Q(contact->relativeVelocity) = Vu0::Sub(Vu0::Q(contact->end[0].velocity), Vu0::Q(contact->end[1].velocity));
    }
}

// Returns each contact of a chain to the world's contact pool.
void FreePooledContactChain(World* world, BodyContact* head)
{
    if (head != 0) {
        BodyContact* cur = head;
        do {
            BodyContact* next = cur->next;
            PushFreeSlot(&world->contactPool, cur);
            cur = next;
        } while (cur != 0);
    }
}

// Gives the parameter t of the point's projection on the infinite line through a and b (0 when
// the line is degenerate) and its distance to the line in *dist.
void MeasurePointToLine(Vec4* p, Vec4* a, Vec4* b, f32* t, f32* dist)
{
    Vec4 dir;
    Vec4 rel;
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    f32 len2 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(dir)));
    u128 distSq;
    if (len2 < 0.0001f) {
        *t = 0.0f;
        distSq = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        *t = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(rel))) / len2;
        // The foot of the perpendicular should be a + t dir; retail scales dir by len2 instead
        // [inference: a slip that only gives the right distance on a unit-length line]
        u128 foot = Vu0::MulXSum(Vu0::Q(*a), Vu0::Scalar(1.0f), Vu0::Q(dir), Vu0::Scalar(len2));
        u128 offset = Vu0::Sub(Vu0::Q(*p), foot);
        distSq = Vu0::Dot(offset, offset);
    }
    *(u32*)dist = Vu0::ToBits(Vu0::Sqrt(distSq));
}

// Like MeasurePointToLine but for the segment from a to b: t is clamped to 0 to 1 and the
// distance is to the nearest point of the segment.
void MeasurePointToSegment(Vec4* p, Vec4* a, Vec4* b, f32* t, f32* dist)
{
    Vec4 dir;
    Vec4 rel;
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    f32 along = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(dir)));
    Vu0::Q(rel) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    u128 distSq;
    if (along < 0.0001f) {
        *t = 0.0f;
        distSq = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(rel))) / along;
        if (along < 0.0f) {
            *t = 0.0f;
        } else if (1.0f < along) {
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

// A 0x70-byte hit CollectTreeNodeSpans fills (CollectEdgeContacts, AddSweptPartMeshContact) and GroupEdgesByKey
// sorts: four quads, two floats, two words, the edge it came from and a link.

typedef char check_MeshHit[sizeof(MeshHit) == 0x70 ? 1 : -1];

// Casts each edge of self's mesh against the plane tree (ctx) of the other and collects up to cap
// hits into out, each tagged with its edge; gives the count.
s32 CollectEdgeContacts(Collider* other, Collider* self, u8* ctx, s32 cap, MeshHit* out)
{
    s32 i = self->meshCopy.edgeCount;
    i--;
    s32 total = 0;
    s32 filled = 0;
    MeshEdge* table = (MeshEdge*)self->meshCopy.edges;
    u8* base = (u8*)self->meshCopy.verts;

    while (i >= 0) {
        MeshEdge* edge = &table[i];
        total += CollectTreeNodeSpans((FaceTreeNode*)ctx, (Vec4*)(base + edge->x * 16), (Vec4*)(base + edge->y * 16), 0, cap - total, (ColliderSpan*)&out[total]);
        if (filled < total) {
            for (; filled < total; filled++)
                out[filled].edge = edge;
        }
        i--;
    }
    return total;
}

// A face a sweep may hit, in the list CollectMeshEdgeHitsFromFaces is given (12 bytes each).
struct FaceRef {
    MeshFace* face;         // 0x00
    u8 pad04[0x0C - 4];
};

// Collects the hits of the collider's tree on the edges of the listed faces: marks each listed
// face whose bounding sphere (the mesh's point and radius word for the face, grown by the
// collider's radius) reaches the collider's centre, then for each marked face not done yet runs
// CollectTreeNodeSpans on each edge whose far face is marked too, recording the edge in the
// hits it adds, and clears both marks at the end. Returns the number of hits.
s32 CollectMeshEdgeHitsFromFaces(Collider* self, Collider* other, s32 n, FaceRef* list, s32 cap, MeshHit* out)
{
    s32 i;
    MeshFace* face;
    s32 total = 0;
    s32 filled = 0;
    u8* verts = (u8*)other->meshCopy.verts;
    MeshFace* faces = (MeshFace*)other->meshCopy.faces;
    // Mark the faces whose bounding sphere reaches the collider
    for (i = n; --i >= 0; ) {
        face = list[i].face;
        s32 index = face - faces;
        f32 reach = self->sphereRadius + ((f32*)other->meshCopy.words)[index];
        u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(((Vec4*)other->meshCopy.points)[index]));
        if (!(reach * reach <= Vu0::ToFloatMoved(Vu0::Dot(offset, offset)))) {
            face->flags |= MESH_FACE_NEAR;
        }
    }
    // The edges of each marked face, once per face, that the face shares with another marked one
    for (i = n; --i >= 0; ) {
        face = list[i].face;
        if (face->flags & MESH_FACE_NEAR) {
            if (face->flags & MESH_FACE_EDGES_DONE) {
                continue;
            }
            face->flags |= MESH_FACE_EDGES_DONE;
            for (MeshEdge* edge = face->edges; edge != 0; edge = edge->next) {
                MeshFace* far = &faces[edge->face[1]];
                if (!(far->flags & MESH_FACE_NEAR)) {
                    continue;
                }
                total += CollectTreeNodeSpans((FaceTreeNode*)self->tree.nodes, (Vec4*)(verts + edge->x * 16), (Vec4*)(verts + edge->y * 16), 0, cap - total, (ColliderSpan*)&out[total]);
                if (filled < total) {
                    for (; filled < total; filled++) {
                        out[filled].edge = edge;
                    }
                }
            }
        }
    }
    // Clear both marks
    for (i = n; --i >= 0; ) {
        face = list[i].face;
        face->flags &= ~(MESH_FACE_NEAR | MESH_FACE_EDGES_DONE);
    }
    return total;
}

// Sorts mesh hits (edge-versus-face hits of two meshes) into groups sharing a vertex key (groups,
// keys, with the group count in *outCount) and a head list of the hits that cross from one face
// to another; hits are flipped so the shared end is first.
void GroupEdgesByKey(s32 count, MeshHit* base, s32* outCount, s32* keys, MeshHit** groups, MeshHit** head)
{
    MeshHit* unmatched = 0;
    s32 groupCount = 0;
    s32 i;
    s32 j;
    MeshHit* hit;
    *head = 0;
    // A hit that enters and leaves goes to the head list and one that does neither is kept apart;
    // the others are flipped so their inside end comes first and grouped by that end's vertex
    for (i = 0; i < count; i++) {
        hit = &base[i];
        if (hit->entryWord) {
            if (hit->exitWord) {
                hit->next = *head;
                *head = hit;
                continue;
            }
        } else if (!hit->exitWord) {
            hit->next = unmatched;
            unmatched = hit;
            continue;
        }
        if (!hit->exitWord) {
            Vec4 swap;
            swap = hit->firstPoint;
            hit->firstPoint = hit->secondPoint;
            hit->secondPoint = swap;
            swap = hit->firstAxis;
            hit->firstAxis = hit->secondAxis;
            hit->secondAxis = swap;
            s32 entryWord = hit->entryWord;
            s32 exitWord = hit->exitWord;
            f32 entryTime = hit->entryTime;
            f32 exitTime = hit->exitTime;
            hit->entryWord = exitWord;
            hit->exitWord = entryWord;
            hit->entryTime = exitTime;
            hit->exitTime = entryTime;
            hit->keyEnd = 1;
        }
        for (j = 0; j < groupCount; j++) {
            if (hit->edge->v[hit->keyEnd] == keys[j]) {
                break;
            }
        }
        if (j >= groupCount) {
            keys[j] = hit->edge->v[hit->keyEnd];
            groupCount++;
        } else {
            hit->next = groups[j];
        }
        groups[j] = hit;
    }
    // A group of one hit whose vertex no hit kept apart shares joins the head list
    for (j = 0; j < groupCount; j++) {
        if (groups[j]->next == 0) {
            // A goto: an inline search helper, a found flag, and a break tested after the loop
            // (continue or a nested if) all change the code
            hit = unmatched;
            while (hit) {
                MeshEdge* edge = hit->edge;
                if (edge->v[0] == keys[j] || edge->v[1] == keys[j]) {
                    goto next;
                }
                hit = hit->next;
            }
            groups[j]->next = *head;
            *head = groups[j];
            s32 bytes = (groupCount - j) * sizeof(s32) - sizeof(s32);
            MoveMemory(groups + j, groups + j + 1, bytes);
            MoveMemory(keys + j, keys + j + 1, bytes);
            j--;
            groupCount--;
        }
    next:;
    }
    *outCount = groupCount;
}

// FindGraphPath's graph: links (a pair of node ids at +4 of the record at 0x58, chained at
// 0x60), nodes of 0x20 bytes with a visited flag (4) at 0x1C, and the search's steps.
struct PathEdgeEnds { u8 pad0[4]; s16 first; s16 second; };
struct PathEdge { u8 pad0[0x58]; PathEdgeEnds* pair; u8 pad1[4]; PathEdge* next; };
struct PathVertex { u8 pad0[0x1C]; u16 flags; u8 pad1[2]; };
struct PathSearchStep { PathSearchStep* parent; PathEdge* node; s32 id; };

// Breadth-first search over a list of edges (pairs of face keys) from face key to target; gives
// the number of edges of the path found in out (0 when there is none), using bit 4 of each face's
// flags as the visited mark and clearing it again.
s32 FindGraphPath(PathVertex* base, s32 key, s32 target, PathEdge* head, PathEdge** out)
{
    PathSearchStep steps[64];
    s32 pathLength;
    s32 stepCount;
    s32 i;

    steps[0].parent = 0;
    steps[0].node = 0;
    steps[0].id = key;
    // Breadth-first: each step's edges lead to the faces not visited yet
    for (i = 0, stepCount = 1; i < stepCount; i++) {
        PathSearchStep* step = &steps[i];
        PathEdge* edge;
        for (edge = head; edge != 0; edge = edge->next) {
            PathEdgeEnds* ends = edge->pair;
            s32 id;
            if (ends->first == step->id) {
                id = ends->second;
            } else if (ends->second == step->id) {
                id = ends->first;
            } else {
                continue;
            }
            if (id == target) {
                // Found: this edge and the edges back to the start
                out[0] = edge;
                pathLength = 1;
                while (step->node != 0) {
                    out[pathLength] = step->node;
                    pathLength++;
                    step = step->parent;
                }
                // A goto: a found flag in the loop condition and an early return through a
                // mark-clearing helper both change the code
                goto done;
            }
            PathVertex* vertex = &base[id];
            if ((vertex->flags & MESH_FACE_VISITED) == 0) {
                vertex->flags |= MESH_FACE_VISITED;
                PathSearchStep* added = &steps[stepCount++];
                added->parent = step;
                added->node = edge;
                added->id = id;
            }
        }
    }
    pathLength = 0;
done:
    // Clear the visited marks
    for (i = 0; i < stepCount; i++) {
        base[steps[i].id].flags &= ~MESH_FACE_VISITED;
    }
    return pathLength;
}

// The dot product of two vectors as a float, the vectors passed as values (each a movti copy
// into the parameter, which the GCSE table's size counts: docs/TOOLCHAIN.md, "GCSE"). The
// Moved form leaves the qmfc2 to the compiler (Vu0::ToFloatMoved), as retail's last
// edge-against-face contact has it.
static inline f32 DotFloat(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFloat(Vu0::Dot(a, b));
}

// DotFloat with the qmfc2 left to the compiler.
static inline f32 DotFloatMoved(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFloatMoved(Vu0::Dot(a, b));
}

// Builds the contacts between two meshes: collects the edges of each against the other's tree,
// groups them by vertex and makes a vertex-face contact for the deepest face of each group (and
// edge-face ones for the other edges of that group), then a contact for each pair of crossing
// edges found by FindGraphPath using the closest points of the two segments.
void CreateMeshPairContacts(Collider* self, Collider* other, s32 faceCount, FaceRef* faceList, u8* ctx, PooledContact** list)
{
    s32 counts[2];
    MeshHit hits[2][MAX_MESH_EDGE_HITS];
    s32 groupCounts[2];
    s32 keys[2][64];
    MeshHit* groups[2][64];
    MeshHit* heads[2];
    Collider* objs[2];
    MeshHit* path[32];
    f32 params[2];
    Vec4 normal;
    Vec4 pts[2];
    Vec4* seg[4];
    f32 depth;
    s32 i;
    s32 j;
    MeshHit* hit;

    // Each mesh's edges through the other's faces, grouped by the vertex inside
    counts[0] = CollectEdgeContacts(other, self, ctx, MAX_MESH_EDGE_HITS, hits[0]);
    counts[1] = CollectMeshEdgeHitsFromFaces(self, other, faceCount, faceList, MAX_MESH_EDGE_HITS, hits[1]);
    if (counts[0] == 0 && counts[1] == 0) {
        return;
    }
    for (i = 0; i < 2; i++) {
        GroupEdgesByKey(counts[i], hits[i], &groupCounts[i], keys[i], groups[i], &heads[i]);
    }
    objs[0] = self;
    objs[1] = other;
    // Each vertex group, both ways round: a vertex-face contact (kind 1) on the face the vertex is
    // best held behind, and an edge-face contact (kind 2) for each other edge reaching deeper
    for (i = 0; i < 2; i++) {
        for (j = 0; j < groupCounts[i]; j++) {
            MeshHit* group = groups[i][j];
            s32 key = keys[i][j];
            Vec4* verts = (Vec4*)objs[0]->meshCopy.verts;
            Vec4* keyPoint = &verts[key];
            f32 best = -3.40282347e+38f;
            MeshFace* bestFace = 0;
            f32 bestDot;
            MeshHit* h;
            MeshHit* c;
            for (c = group; c != 0; c = c->next) {
                MeshFace* candidate = c->exitFace;
                if (candidate->flags & MESH_FACE_SEEN) {
                    continue;
                }
                candidate->flags |= MESH_FACE_SEEN;
                f32 dot = DotFloat(Vu0::Vec::Of(*keyPoint), Vu0::Vec::Of(candidate->normal));
                f32 lowest = dot;
                for (h = group; h != 0; h = h->next) {
                    if (h->exitFace == candidate) {
                        continue;
                    }
                    f32 otherDot = DotFloat(Vu0::Vec::Of(verts[h->edge->v[1 - h->keyEnd]]), Vu0::Vec::Of(candidate->normal));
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
            for (c = group; c != 0; c = c->next) {
                c->exitFace->flags &= ~MESH_FACE_SEEN;
            }
            CreatePooledContact(objs[0], objs[1], keyPoint, bestFace, bestDot - bestFace->dist, CONTACT_KIND_VERTEX_FACE, &((Vec4*)objs[0]->meshCopy.verts)[key], bestFace, list);
            for (h = group; h != 0; h = h->next) {
                if (h->exitFace == bestFace) {
                    continue;
                }
                f32 dot = DotFloat(Vu0::Vec::Of(h->secondPoint), Vu0::Vec::Of(bestFace->normal));
                if (dot < bestDot) {
                    CreatePooledContact(objs[0], objs[1], &h->secondPoint, bestFace, dot - bestFace->dist, CONTACT_KIND_EDGE_FACE, h->edge, bestFace, list);
                }
            }
        }
        Collider* swapped = objs[0];
        objs[0] = objs[1];
        objs[1] = swapped;
    }
    // Each edge of self that crosses from one face of other to another: an edge-edge contact
    // (kind 3) at the closest points with each edge on the path between the two faces
    for (hit = heads[0]; hit != 0; hit = hit->next) {
        if (hit->entryFace == 0) {
            continue;
        }
        if (hit->exitFace == 0) {
            continue;
        }
        MeshFace* faces = (MeshFace*)other->meshCopy.faces;
        s32 n = FindGraphPath((PathVertex*)faces, hit->entryFace - faces, hit->exitFace - faces, (PathEdge*)heads[1],
                              (PathEdge**)path);
        if (n > 0) {
            for (s32 k = 0; k < n; k++) {
                MeshHit* h = path[k];
                Vec4* va = (Vec4*)self->meshCopy.verts;
                Vec4* vb = (Vec4*)other->meshCopy.verts;
                seg[0] = &va[hit->edge->v[0]];
                seg[1] = &va[hit->edge->v[1]];
                seg[2] = &vb[h->edge->v[0]];
                seg[3] = &vb[h->edge->v[1]];
                FindSegmentClosestParams(seg[0], seg[1], seg[2], seg[3], params, &depth, &normal);
                // Each weight beside its end, in the order retail stores and loads them (s, a,
                // t, b: docs/TOOLCHAIN.md, "A weighted sum's operands in insn order").
                Vu0::Vec s0 = Vu0::Vec::Scalar(1.0f - params[0]);
                Vu0::Vec a0 = Vu0::Vec::Of(*seg[0]);
                Vu0::Vec t0 = Vu0::Vec::Scalar(params[0]);
                Vu0::Vec b0 = Vu0::Vec::Of(*seg[1]);
                *(Vu0::Vec*)&pts[0] = Vu0::MulXSum(a0, s0, b0, t0);
                Vu0::Vec s1 = Vu0::Vec::Scalar(1.0f - params[1]);
                Vu0::Vec a1 = Vu0::Vec::Of(*seg[2]);
                Vu0::Vec t1 = Vu0::Vec::Scalar(params[1]);
                Vu0::Vec b1 = Vu0::Vec::Of(*seg[3]);
                *(Vu0::Vec*)&pts[1] = Vu0::MulXSum(a1, s1, b1, t1);
                CreatePooledContact(self, other, pts, &normal, -depth, CONTACT_KIND_EDGE_EDGE, hit->edge, h->edge, list);
            }
        } else {
            // No path: a vertex-face contact at the end on the collider's side, unless another hit
            // uses the edge's faces or the contact exists already
            MeshEdge* edge = hit->edge;
            for (s32 k = 0; k < counts[1]; k++) {
                MeshHit* h = &hits[1][k];
                MeshFace* faces = (MeshFace*)self->meshCopy.faces;
                if (h->entryFace == &faces[edge->face[0]] || h->entryFace == &faces[edge->face[1]] ||
                    h->exitFace == &faces[edge->face[0]] || h->exitFace == &faces[edge->face[1]]) {
                    // A goto: an inline search helper and a break tested after the loop both
                    // change the code
                    goto next;
                }
            }
            Vu0::Vec pos = Vu0::Vec::Of(self->worldPos);
            Vu0::Vec firstOffset = Vu0::Sub(pos, Vu0::Vec::Of(hit->firstPoint));
            Vu0::Vec secondOffset = Vu0::Sub(pos, Vu0::Vec::Of(hit->secondPoint));
            f32 firstDist = DotFloat(firstOffset, Vu0::Vec::Of(hit->firstAxis));
            f32 secondDist = DotFloat(secondOffset, Vu0::Vec::Of(hit->secondAxis));
            MeshFace* face;
            s32 end = hit->keyEnd;
            if (secondDist < firstDist) {
                face = hit->entryFace;
                end = 1 - end;
            } else {
                face = hit->exitFace;
            }
            Vec4* p = &((Vec4*)self->meshCopy.verts)[edge->v[end]];
            PooledContact* c;
            for (c = *list; c != 0; c = c->next) {
                if (c->kind == CONTACT_KIND_VERTEX_FACE && c->vertex == p && c->face == face) {
                    break;
                }
            }
            if (c != 0) {
                continue;
            }
            CreatePooledContact(self, other, p, face, DotFloatMoved(Vu0::Vec::Of(*p), Vu0::Vec::Of(face->normal)) - face->dist, CONTACT_KIND_VERTEX_FACE, p, face, list);
        }
    next:;
    }
}

// A 0x30-byte hit CollectMeshHits gives: the contact point, the normal, the depth, a kind (6 a
// face, 5 an edge, 4 a vertex) and the part hit.
struct MeshHitEntry {
    Vec4 point;             // 0x00
    Vec4 normal;            // 0x10
    f32 depth;              // 0x20
    s32 kind;               // 0x24
    void* part;             // 0x28
    u8 pad2C[4];
};

// A vertex contact kept until the edges are done.
struct VertexHit {
    s32 index;              // 0x00
    u8 pad4[0xC];
    Vec4 point;             // 0x10
    Vec4 normal;            // 0x20
    f32 depth;              // 0x30
    u8 pad34[0xC];
};

// The squared distance between two points.
static inline f32 DistanceSquared(const Vec4& a, const Vec4& b)
{
    Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(a), Vu0::Vec::Of(b));
    return Vu0::ToFloat(Vu0::Dot(d, d));
}

// Collects up to cap hits of a sphere (center, radius) on a mesh's faces, edges and vertices:
// marks each listed face whose bounding sphere and plane the sphere reaches (0x10), records a
// face hit where the tree's spans through the sphere along the normal find the face (0x80), then
// the edge hits of the marked faces not hit whole (0x20), keeping the vertex hits found on the
// way, and last the vertex hits no edge hit ends at. The list comes from QueryPlaneTreePoint when no
// cursor is given. The marks are cleared on the way out.
s32 CollectMeshHits(Vec4* center, f32 radius, s32 count, FaceRef* list, FaceRef* cursor, CollisionMesh* mesh, s32 cap, MeshHitEntry* out)
{
    VertexHit vertexHits[64];
    s32 hitCount;
    s32 vertexHitCount;
    s32 i;
    s32 firstEdge;
    s32 lastEdge;
    MeshFace* face;
    MeshHitEntry* hit;

    // The gotos stay: early returns that pop the mark, inline search helpers for the "already
    // kept" tests and a break tested after the loop each change the code
    PushBackMemoryMark();
    vertexHitCount = 0;
    hitCount = 0;
    if (cap <= 0) {
        goto done;
    }
    // Without a cursor, the plane tree gives the faces near the sphere
    if (cursor == 0) {
        FaceRef* buf = (FaceRef*)AllocateBackMemory(count * sizeof(FaceRef));
        cursor = buf;
        if (QueryPlaneTreePoint((PlaneTreeNode*)list, center, radius, (PlaneTreeOutput*)&cursor) != 2) {
            goto done;
        }
        list = buf;
        count = cursor - list;
        cursor--;
    }
    // Mark the faces (0x10) whose bounding sphere and plane the sphere reaches
    for (i = count; --i >= 0;) {
        face = list[i].face;
        s32 index = face - (MeshFace*)mesh->faces;
        f32* radii = (f32*)mesh->words;
        f32 reach = radius + radii[index];
        f32 distSq = DistanceSquared(*center, ((Vec4*)mesh->points)[index]);
        if (reach * reach <= distSq) {
            continue;
        }
        f32 planeDist = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*center), Vu0::Vec::Of(face->normal))) - face->dist;
        Vu0::Vec s = Vu0::Vec::Scalar(-planeDist);
        Vu0::Vec p = Vu0::MulAddX(Vu0::Vec::Of(*center), Vu0::Vec::Of(face->normal), s);
        f32 edgeDist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(p, Vu0::Vec::Of(((Vec4*)mesh->points)[index])))) - radii[index];
        edgeDist = edgeDist >? 0.0f;
        if (radius * radius < edgeDist * edgeDist + planeDist * planeDist) {
            continue;
        }
        face->flags |= MESH_FACE_REACHED;
    }
    // Face hits (kind 6, mark 0x80): the tree's spans along the face's normal through the sphere
    // cross that face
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
        MeshHit spans[16];
        Vec4 pt;
        Vu0::Set(top, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(radius)));
        Vu0::Set(bottom, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(-radius)));
        s32 spanCount = CollectTreeNodeSpans((FaceTreeNode*)cursor, &top, &bottom, 0, 0x10, (ColliderSpan*)spans);
        s32 index;
        for (index = 0; index < spanCount; index++) {
            MeshHit* span = &spans[index];
            MeshFace* crossed;
            if (1.0f < span->entryTime + span->exitTime) {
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
            hit->part = face;
            if (hitCount >= cap) {
                goto clear;
            }
        }
        face->flags |= MESH_FACE_FACE_HIT;
    }
    firstEdge = hitCount;
    // Edge hits (kind 5) on the edges between marked faces not hit whole; a nearest point at an
    // edge's end is kept as a vertex hit
    for (i = count; --i >= 0;) {
        Vec4* vtx = (Vec4*)mesh->verts;
        MeshFace* faces = (MeshFace*)mesh->faces;
        face = list[i].face;
        if (!(face->flags & MESH_FACE_REACHED)) {
            continue;
        }
        if (face->flags & (MESH_FACE_EDGES_TESTED | MESH_FACE_FACE_HIT)) {
            continue;
        }
        face->flags |= MESH_FACE_EDGES_TESTED;
        for (MeshEdge* edge = face->edges; edge != 0; edge = edge->next) {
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
            } else if (0.9999f < t) {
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
                s32 j;
                for (j = vertexHitCount - 1; j >= 0; j--) {
                    if (vertexHits[j].index == vertexIndex) {
                        goto next;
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
                    if ((u32)vertexHitCount < 64) {
                        VertexHit* vertex = &vertexHits[vertexHitCount++];
                        vertex->index = vertexIndex;
                        vertex->point = p;
                        vertex->normal = nrm;
                        vertex->depth = depth;
                    }
                } else if (hitCount < cap) {
                    hit = &out[hitCount++];
                    hit->point = p;
                    hit->normal = nrm;
                    hit->depth = depth;
                    hit->kind = CONTACT_KIND_SPHERE_EDGE;
                    hit->part = edge;
                    if (hitCount >= cap) {
                        goto clear;
                    }
                }
            }
        next:;
        }
    }
    lastEdge = hitCount;
    // Vertex hits (kind 4) that no edge hit ends at
    for (s32 j = vertexHitCount - 1; j >= 0; j--) {
        VertexHit* vertex = &vertexHits[j];
        s32 vertexIndex = vertex->index;
        s32 edgeHit;
        for (edgeHit = firstEdge; edgeHit < lastEdge; edgeHit++) {
            hit = &out[edgeHit];
            MeshEdge* edge = (MeshEdge*)hit->part;
            if (edge->v[0] == vertexIndex || edge->v[1] == vertexIndex) {
                goto nextv;
            }
        }
        if (hitCount < cap) {
            hit = &out[hitCount++];
            hit->point = vertex->point;
            hit->normal = vertex->normal;
            hit->depth = vertex->depth;
            hit->kind = CONTACT_KIND_SPHERE_VERTEX;
            hit->part = &((Vec4*)mesh->verts)[vertexIndex];
            if (hitCount >= cap) {
                goto clear;
            }
        }
    nextv:;
    }
clear:
    // Clear the marks
    for (i = count; --i >= 0;) {
        face = list[i].face;
        face->flags &= ~(MESH_FACE_REACHED | MESH_FACE_EDGES_TESTED | MESH_FACE_FACE_TESTED | MESH_FACE_FACE_HIT);
    }
done:
    PopBackMemoryMark();
    return hitCount;
}

// Collects the mesh hits of other near center (up to 64) and creates a pooled contact for each, deepest
// last.
void AddMeshContacts(Collider* self, f32 radius, Vec4* center, Collider* other, s32 count, FaceRef* list, FaceRef* cursor, PooledContact** contacts)
{
    MeshHitEntry hits[MAX_MESH_HITS];
    s32 n = CollectMeshHits(center, radius, count, list, cursor, &other->meshCopy, MAX_MESH_HITS, hits);
    for (s32 i = n - 1; i >= 0; i--) {
        MeshHitEntry* hit = &hits[i];
        CreatePooledContact(self, other, hit, &hit->normal, hit->depth, hit->kind, 0, hit->part, contacts);
    }
}

// Adds a sphere-sphere contact (kind 7) when the bounding spheres of two colliders overlap:
// normal along the line between the centres, point on self's sphere, depth the distance minus the
// sum of the radii.
void AddSphereSphereContact(Collider* self, Collider* other, void* contacts)
{
    Vec4 offset;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(other->worldPos));
    f32 rs = self->sphereRadius;
    f32 dist2 = Vu0::ToFloatNow(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
    f32 sum = rs + other->sphereRadius;
    if (dist2 < 0.0001f) {
        return;
    }
    if (sum * sum < dist2) {
        return;
    }
    f32 dist = Fpu::Sqrt(dist2);
    Vec4 point;
    Vec4 n;
    {
        Vec4 k;
        Vu0::Q(k) = Vu0::FromFloat(1.0f / dist);
        Vu0::Q(n) = Vu0::MulX(Vu0::Q(offset), Vu0::Q(k));
    }
    {
        Vec4 k;
        Vu0::Q(k) = Vu0::FromFloat(-rs);
        Vu0::Q(point) = Vu0::MulAddX(Vu0::Q(self->worldPos), Vu0::Q(n), Vu0::Q(k));
    }
    CreatePooledContact(self, other, &point, &n, dist - sum, CONTACT_KIND_SPHERE_SPHERE, 0, 0, contacts);
}

// The point of a collision part that lies furthest against direction dir: the vertex of its mesh
// copy with the smallest dot product (or the sphere's point opposite the direction). Gives it in
// out and, in outDot, that dot product less the radius and margin.
void FindPartSupportPoint(Collider* part, Vec4* dir, Vec4* out, f32* outDot, f32 margin)
{
    f32 best = Vu0::ToFloat(Vu0::Dot(Vu0::Q(part->worldPos), Vu0::Q(*dir)));
    if (part->meshCopy.vertCount > 0) {
        Vec4* verts = (Vec4*)part->meshCopy.verts;
        Vu0::Q(*out) = Vu0::Q(part->worldPos);
        s32 i = part->meshCopy.vertCount; i--; for (; i >= 0; i--) {
            u128 p = Vu0::Q(verts[i]);
            f32 dot = Vu0::ToFloat(Vu0::Dot(p, Vu0::Q(*dir)));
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
        Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(part->worldPos), Vu0::Q(*dir), Vu0::Q(scale));
    }
    best -= margin;
    *outDot = best;
}

// Tests the segment a part moved along this frame (from its previous position, previousPos, to the
// current one) against a plane tree; on a hit adds a contact of kind 8 at the part's support
// point for the face hit. Gives 1 when it did.
s32 AddSweptPartMeshContact(Collider* part, Collider* other, s32 faceCount, void* faceList, void* tree, PooledContact** contacts)
{
    MeshHit spans[2];
    Vec4 support;
    f32 supportDot;
    s32 count = CollectTreeNodeSpans((FaceTreeNode*)tree, &part->previousPos, &part->worldPos, 0, 2, (ColliderSpan*)spans);
    s32 idx = 0;
    if (count > 0) {
        idx = (spans[0].entryFace == 0);
    }
    if (idx >= count) {
        return 0;
    }
    MeshFace* face = spans[idx].entryFace;
    FindPartSupportPoint(part, &face->normal, &support, &supportDot, face->dist);
    CreatePooledContact(part, other, &support, face, supportDot, CONTACT_KIND_SWEPT_MESH, 0, face, contacts);
    return 1;
}

// Where the segment from b to c first meets the sphere of radius r around a: the quadratic in t
// of |b + t(c - b) - a|^2 = r^2 (aa = e.e, b2 = 2 e.d, cc = d.d - r^2). The two differences are
// stored as locals before the products are taken, and the squared length of e before the cross
// term: local-alloc then ranks d's register ahead of the products' (docs/TOOLCHAIN.md,
// "Local allocation's ranking"). Its outputs are optional.
s32 IntersectSegmentWithSphere(Vec4* a, Vec4* b, Vec4* c, f32* tOut, Vec4* hitOut, Vec4* nOut, f32* dOut, f32 r)
{
    Vec4 e;
    Vec4 d;
    Vec4 p;
    Vec4 w;
    Vec4 n;
    u128 dv = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    u128 ev = Vu0::Sub(Vu0::Q(*c), Vu0::Q(*b));
    Vu0::Q(e) = ev;
    Vu0::Q(d) = dv;
    f32 dd = Vu0::ToFloatMoved(Vu0::Dot(dv, dv));
    f32 aa = Vu0::ToFloatMoved(Vu0::Dot(ev, ev));
    f32 bb = Vu0::ToFloatMoved(Vu0::Dot(ev, dv));
    f32 cc = dd - r * r;
    f32 b2 = 2.0f * bb;
    f32 disc = b2 * b2 - aa * (cc * 4.0f);
    if (disc < 0.0f) {
        return 0;
    }
    // The first root, when it lies on the segment
    f32 t = (-b2 - Fpu::Sqrt(disc)) / (2.0f * aa);
    if (t < 0.0f || 1.0f < t) {
        return 0;
    }
    // The hit point, the sphere's normal there and the plane's distance along it
    Vu0::Q(p) = Vu0::MulXSum(Vu0::Q(*c), Vu0::Scalar(t), Vu0::Q(*b), Vu0::Scalar(1.0f - t));
    Vu0::Q(w) = Vu0::Sub(Vu0::Q(p), Vu0::Q(*a));
    Vu0::Q(n) = Vu0::MulX(Vu0::Q(w), Vu0::Scalar(1.0f / r));
    if (tOut != 0) {
        *tOut = t;
    }
    if (hitOut != 0) {
        *hitOut = p;
    }
    if (nOut != 0) {
        *nOut = n;
    }
    if (dOut != 0) {
        *dOut = Vu0::ToFloat(Vu0::Dot(Vu0::Q(n), Vu0::Q(*a))) + r;
    }
    return 1;
}

// Contact of a part against a sphere: intersects the segment of the part's motion with the
// sphere and, on a hit, makes a pooled contact (kind 9) at its support point. Gives 1 on a hit.
s32 AddSweptPartSphereContact(Collider* part, Collider* sphere, PooledContact** contacts)
{
    Vec4 point;
    Vec4 normal;
    f32 planeDist;
    f32 depth;
    if (IntersectSegmentWithSphere(&sphere->worldPos, &part->previousPos, &part->worldPos, 0, &point, &normal, &planeDist, sphere->sphereRadius) == 0) {
        return 0;
    }
    FindPartSupportPoint(part, &normal, &point, &depth, planeDist);
    CreatePooledContact(part, sphere, &point, &normal, depth, CONTACT_KIND_SWEPT_SPHERE, 0, 0, contacts);
    return 1;
}

// Class 0x03's contact method: each part of this collider against another body. The hit test is
// written in each arm of both sweeps: the two tails are separate blocks until jump2 merges them
// after sched2, so PRE shares no load of the flags across them and the bit-53 constant has four
// uses (docs/toolchain/gcse.md, "A test written in each arm").
void CollideColliderParts(Collider* self, Collider* other, s32 sweep, s32 faceCount, FaceRef* faceList, FaceRef* cursor, PooledContact** contacts)
{
    // Retail's frame has a slot at 0(sp) that nothing touches, under the sweep flag's spill at
    // 4(sp): a scope object whose body is compiled out (include/scope_marker.h;
    // docs/toolchain/stack-slots.md, "A 4-byte slot nothing touches").
    ScopeMarker scope;
    for (Collider* part = (Collider*)self->parts.head; part != 0; part = (Collider*)part->partLink.next) {
        // Skip a part left out of queries or with no shape (neither a sphere nor a tree), and a pair
        // in the contact groups when either is in group B
        u64 flags = part->colliderFlags;
        if (flags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
            continue;
        }
        if (!(flags & COLLIDER_FLAG_SPHERE) && part->tree.nodes == 0) {
            continue;
        }
        u64 otherFlags = other->colliderFlags;
        if (flags & (COLLIDER_FLAG_CONTACT_GROUP_A | COLLIDER_FLAG_CONTACT_GROUP_B)) {
            if (otherFlags & (COLLIDER_FLAG_CONTACT_GROUP_A | COLLIDER_FLAG_CONTACT_GROUP_B)) {
                if (flags & COLLIDER_FLAG_CONTACT_GROUP_B) {
                    continue;
                }
                if (otherFlags & COLLIDER_FLAG_CONTACT_GROUP_B) {
                    continue;
                }
            }
        }
        // When sweeping, a part or body that moved more than 1 since the last frame is first swept
        // against the other; a hit marks it (COLLIDER_FLAG_SWEPT_CONTACT) and ends this part
        if (sweep != 0) {
            if (!(part->colliderFlags & COLLIDER_FLAG_NO_SWEEP)) {
                u128 moved = Vu0::Sub(Vu0::Q(part->previousPos), Vu0::Q(part->worldPos));
                if (1.0f < Vu0::ToFloat(Vu0::Dot(moved, moved))) {
                    if (otherFlags & COLLIDER_FLAG_SPHERE) {
                        if (AddSweptPartSphereContact(part, other, contacts) != 0) {
                            part->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                            continue;
                        }
                    } else {
                        if (AddSweptPartMeshContact(part, other, faceCount, faceList, cursor, contacts) != 0) {
                            part->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                            continue;
                        }
                    }
                }
            }
            if (!(other->colliderFlags & COLLIDER_FLAG_NO_SWEEP)) {
                u128 moved = Vu0::Sub(Vu0::Q(other->previousPos), Vu0::Q(other->worldPos));
                if (1.0f < Vu0::ToFloat(Vu0::Dot(moved, moved))) {
                    if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
                        if (AddSweptPartSphereContact(other, part, contacts) != 0) {
                            other->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                            continue;
                        }
                    } else {
                        if (AddSweptPartMeshContact(other, part, part->tree.count, part->tree.nodes, part->tree.nodes, contacts) != 0) {
                            other->colliderFlags |= COLLIDER_FLAG_SWEPT_CONTACT;
                            continue;
                        }
                    }
                }
            }
        }
        // Then the overlap: sphere against sphere, sphere against mesh or mesh against mesh
        if (other->colliderFlags & COLLIDER_FLAG_SPHERE) {
            if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
                AddSphereSphereContact(part, other, contacts);
            } else {
                AddMeshContacts(other, other->sphereRadius, &other->worldPos, part, part->tree.count2, (FaceRef*)part->tree.nodes, 0, contacts);
            }
        } else if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
            s32 queried = part != self || part->sphereRadius != part->boundsRadius;
            AddMeshContacts(part, part->sphereRadius, &part->worldPos, other, faceCount, queried ? cursor : faceList, queried ? (FaceRef*)0 : cursor, contacts);
        } else {
            CreateMeshPairContacts(part, other, faceCount, faceList, (u8*)cursor, contacts);
        }
    }
}

struct ColliderPair {
    Collider* first;
    Collider* second;
};

// A mark on the back memory for as long as it is in scope. Retail's frame has its one-byte
// slot at 0x10, between the ordered pair and the two address-taken locals, and reads the result
// after PopBackMemoryMark (docs/TOOLCHAIN.md, "A scalar local's store and a call's argument
// registers").
struct BackMemoryScope {
    BackMemoryScope() { PushBackMemoryMark(); }
    ~BackMemoryScope() { PopBackMemoryMark(); }
};

// For a pair of colliders (the one with the smaller radius is queried against the other's parts):
// for each part with a plane tree it queries the tree with the point and radius of the other and,
// where the point is inside, calls slot 57 and 58 of the first collider to make the contacts;
// then calls slot 58 of the second one against the first's parts. The slots link the contacts
// they make into one list, whose head it returns.
s32 BuildObjectPairContacts(World* world, ColliderPair* pair, s32 sweep)
{
    ColliderPair ordered;
    FaceTreeNode* faceCursor;
    s32 contactList;
    Collider* firstCollider = pair->first;
    Collider* secondCollider = pair->second;
    f32 firstRadius = firstCollider->outerRadius;
    f32 secondRadius = secondCollider->outerRadius;
    contactList = 0;
    if (firstRadius > secondRadius) {
        ordered.first = secondCollider;
        ordered.second = firstCollider;
    } else {
        ordered.first = firstCollider;
        ordered.second = secondCollider;
    }
    // Room for the longest face list a part of the larger collider can give
    s32 mostFaces = 0;
    Collider* part;
    for (part = (Collider*)ordered.second->parts.head; part; part = (Collider*)part->partLink.next) {
        if (part->tree.count2 > mostFaces) {
            mostFaces = part->tree.count2;
        }
    }
    {
        BackMemoryScope mark;
        FaceTreeNode* faceBuffer = (FaceTreeNode*)AllocateBackMemory(mostFaces * sizeof(FaceRef));
        s32 faceCount;
        // Each part of the larger collider (a sphere, or a plane tree that holds the smaller's
        // bounds) against the smaller collider (slots 57 and 58)
        for (part = (Collider*)ordered.second->parts.head; part; part = (Collider*)part->partLink.next) {
            if (part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
                continue;
            }
            if (part->colliderFlags & COLLIDER_FLAG_SPHERE) {
                faceCursor = 0;
            } else {
                FaceTreeNode* tree = part->tree.nodes;
                if (tree == 0) {
                    continue;
                }
                faceCursor = faceBuffer;
                if (QueryPlaneTreePoint((PlaneTreeNode*)tree, &ordered.first->boundsCenter, ordered.first->boundsRadius, (PlaneTreeOutput*)&faceCursor) != 2) {
                    continue;
                }
                faceCount = faceCursor - faceBuffer;
                faceCursor = faceCursor - 1;
            }
            ordered.first->desc03()->collideParts(ordered.first, part, sweep, faceCount, faceBuffer, faceCursor, &contactList);
            if (ordered.first->desc03()->collideWithObject) {
                ordered.first->desc03()->collideWithObject(ordered.first, part, faceCount, faceBuffer, faceCursor, &contactList);
            }
        }
        // Then the larger collider's own test (slot 58) against each part of the smaller
        for (part = (Collider*)ordered.first->parts.head; part; part = (Collider*)part->partLink.next) {
            if (part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
                continue;
            }
            if (!(part->colliderFlags & COLLIDER_FLAG_SPHERE) && part->tree.nodes == 0) {
                continue;
            }
            if (ordered.second->desc03()->collideWithObject) {
                ordered.second->desc03()->collideWithObject(ordered.second, part, part->tree.count, part->tree.nodes, part->tree.nodes, &contactList);
            }
        }
    }
    return contactList;
}
