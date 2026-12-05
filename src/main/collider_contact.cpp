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

// A surface kind's weight and value; a pair's number is the sum of the values over the sum of
// the weights.
struct SurfaceWeight { f32 a; f32 b; };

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
struct SurfacePair { s32 a; s32 b; };

// The friction of two surface types together: the sum of their b values over the sum of their a
// values, at least 0, and a fifth of that while the Slippery Objects code is on.
f32 GetSurfacePairFriction(SurfacePair* p)
{
    f32 num = g_surfaceFriction[p->a].b + g_surfaceFriction[p->b].b;
    f32 den = g_surfaceFriction[p->a].a + g_surfaceFriction[p->b].a;
    f32 r = num / den;
    if (r < 0.0f) r = 0.0f;
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_SLIPPERY_OBJECTS) r = r * 0.2f;
    return r;
}

// The bounce of two surface types together: the sum of their b values over the sum of their a
// values, clamped to 0..1.
f32 GetSurfacePairBounce(SurfacePair* p)
{
    f32 one = 1.0f;
    f32 num = g_surfaceBounce[p->a].b + g_surfaceBounce[p->b].b;
    f32 den = g_surfaceBounce[p->a].a + g_surfaceBounce[p->b].a;
    f32 r = num / den;
    if (r < 0.0f) return 0.0f;
    if (one < r) r = one;
    return r;
}

// A pooled contact as CreatePooledContact fills it: two ends of 0x40 bytes (the body and the part, a
// surface number, the point and its two transforms), the normal, then the numbers.
struct PooledEnd {
    Collider* body;         // 0x00
    Collider* part;         // 0x04
    s32 surface;            // 0x08
    u8 pad0C[4];
    Vec4 point;            // 0x10: ContactEnd03::point
    Vec4 localPoint;       // 0x20: ContactEnd03::localPoint: point in the part's frame
    Vec4 velocity;         // 0x30: ContactEnd03::velocity, zeroed here
};
struct PooledContact {
    PooledEnd end[2];       // 0x00
    Vec4 normal;           // 0x80: BodyContact::normal
    f32 depth;              // 0x90: how far the two ends are pressed into each other
    f32 friction;           // 0x94: the surface pair's friction
    f32 bounce;             // 0x98: the surface pair's bounce
    s32 kind;               // 0x9C
    void* vertex;           // 0xA0: the vertex the contact came from
    void* face;             // 0xA4: the face the contact came from
    u8 padA8[0xD0 - 0xA8];
    PooledContact* next;    // 0xD0
};

struct FreeListPool;

// Makes one contact from the pool for two parts (the second may be none): stores the penetration
// depth, point, normal and kind, the body and the point in each part's frame at both ends, the
// surface-pair friction and bounce and the vertex and face involved; lets each end's handler
// (slot 60) see it, completes it (NotifyContactEnds) and links it to the front of the list *a7.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
PooledContact* CreatePooledContact(void* a0, void* a1, void* a2, void* a3, f32 f, s32 a4, void* a5, void* a6, void* a7)
{
    s32 surfaces[2];
    Vec4 k;
    PooledContact* c;
    s32 e;
    Collider* part;
    c = (PooledContact*)PopZeroedFreeSlot(&((BaseObject*)a0)->world->contactPool);
    c->depth = f;
    c->normal = *(Vec4*)a3;
    PooledEnd* end = c->end;
    for (e = 0; e < 2; e++) {
        part = (e != 0) ? (Collider*)a1 : (Collider*)a0;
        end->part = part;
        if (part != 0) {
            end->body = (Collider*)part->root;
        } else {
            Vu0::Q(end->velocity) = Vu0::Zero();
            end->body = 0;
        }
        end++;
    }
    c->end[0].point = *(Vec4*)a2;
    Vu0::Q(k) = Vu0::FromFloat(-f);
    *(Vu0::Vec*)&c->end[1].point = Vu0::MulAddX(Vu0::Vec::Of(*(Vec4*)a2), Vu0::Vec::Of(*(Vec4*)a3), Vu0::Vec::Of(k));
    c->kind = a4;
    for (e = 0; e < 2; e++) {
        PooledEnd* pe = &c->end[e];
        part = pe->part;
        if (part == 0) {
            pe->localPoint = pe->point;
            surfaces[e] = 0;
            pe->surface = 0;
        } else {
            TransformPointBetweenFrames(0, part, &pe->point, &pe->localPoint);
            s32 surface = (s8)part->surfaceKind;
            surfaces[e] = surface;
            pe->surface = surface;
        }
    }
    c->friction = GetSurfacePairFriction((SurfacePair*)surfaces);
    c->bounce = GetSurfacePairBounce((SurfacePair*)surfaces);
    c->vertex = a5;
    c->face = a6;
    for (e = 0; e < 2; e++) {
        Collider* obj = FindHandlerForSlot(c->end[e].part, 0x100);
        if (obj != 0) {
            void (*fn)(Collider*, PooledContact*, s32) = (void (*)(Collider*, PooledContact*, s32))obj->desc03()->computeContactValue;
            if (fn != 0) {
                fn(obj, c, e);
            }
        }
    }
    NotifyContactEnds(((BaseObject*)a0)->world, 1, (BodyContact**)&c);
    c->next = *(PooledContact**)a7;
    *(PooledContact**)a7 = c;
    return c;
}

// Carries each contact's end points into the world: an end on a part takes the part's frame
// (TransformPointBetweenFrames), except for the kinds whose end lies on the part's sphere, where
// the point is the part's centre moved by its radius against the contact's normal (kinds 4 to 6
// at end 0, kinds 7 and 9 at end 1).
void RefreshContactEndPoints(World* world, s32 n, BodyContact** list)
{
    for (s32 i = 0; i < n; i++) {
        BodyContact* c = list[i];
        for (s32 e = 0; e < 2; e++) {
            ContactEnd03* end = &c->end[e];
            Collider* part = end->part;
            if (part == 0) {
                continue;
            }
            if (e == 0) {
                switch (c->kind) {
                case 4:
                case 5:
                case 6: {
                    u128 centre = Vu0::Q(part->worldPos);
                    Vu0::Q(end->point) = Vu0::MulAddX(centre, Vu0::Q(c->normal), Vu0::Scalar(-part->radius3CC));
                    break;
                }
                default:
                    TransformPointBetweenFrames(end->part, 0, &end->localPoint, &end->point);
                    break;
                }
            } else if (c->kind == 7 || c->kind == 9) {
                u128 centre = Vu0::Q(part->worldPos);
                Vu0::Q(end->point) = Vu0::MulAddX(centre, Vu0::Q(c->normal), Vu0::Scalar(-part->radius3CC));
            } else {
                TransformPointBetweenFrames(part, 0, &end->localPoint, &end->point);
            }
        }
    }
}

// For each contact of the list, works out the motion of each end's point and calls the part's
// slot 59 for it, then each end's contact handler (slot 61, the one found by FindHandlerForSlot)
// and stores the relative velocity of the ends (v B0).
void NotifyContactEnds(World* world, s32 n, BodyContact** list)
{
    for (s32 i = 0; i < n; i++) {
        BodyContact* c = list[i];
        s32 e;
        for (e = 0; e < 2; e++) {
            if (c->end[e].part != 0) {
                ComputeObjectMotionInFrame(c->end[e].part, 0, &c->end[e].point, &c->end[e].velocity, 0, 0, 0);
                ((void (*)(Collider*, BodyContact*, s32))c->end[e].part->desc03()->addContactVertexBlendVelocity)(c->end[e].part, c, e);
            }
        }
        for (e = 0; e < 2; e++) {
            Collider* obj = FindHandlerForSlot(c->end[e].part, 0x104);
            if (obj != 0) {
                void (*fn)(Collider*, BodyContact*, s32) = (void (*)(Collider*, BodyContact*, s32))obj->desc03()->resolveContact;
                if (fn != 0) {
                    fn(obj, c, e);
                }
            }
        }
        Vu0::Q(c->relativeVelocity) = Vu0::Sub(Vu0::Q(c->end[0].velocity), Vu0::Q(c->end[1].velocity));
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
    Vec4 e;
    Vec4 w;
    Vu0::Q(e) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(w) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    f32 len2 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(e), Vu0::Q(e)));
    u128 d;
    if (len2 < 0.0001f) {
        *t = 0.0f;
        d = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        *t = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(e), Vu0::Q(w))) / len2;
        u128 q = Vu0::MulXSum(Vu0::Q(*a), Vu0::Scalar(1.0f), Vu0::Q(e), Vu0::Scalar(len2));
        u128 r = Vu0::Sub(Vu0::Q(*p), q);
        d = Vu0::Dot(r, r);
    }
    *(u32*)dist = Vu0::ToBits(Vu0::Sqrt(d));
}

// Like MeasurePointToLine but for the segment from a to b: t is clamped to 0 to 1 and the
// distance is to the nearest point of the segment.
void MeasurePointToSegment(Vec4* p, Vec4* a, Vec4* b, f32* t, f32* dist)
{
    Vec4 e;
    Vec4 d;
    Vu0::Q(e) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    f32 r = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(e), Vu0::Q(e)));
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a));
    u128 sum;
    if (r < 0.0001f) {
        *t = 0.0f;
        sum = Vu0::Dot(Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)), Vu0::Sub(Vu0::Q(*p), Vu0::Q(*a)));
    } else {
        r = Vu0::ToFloat(Vu0::Dot(Vu0::Q(e), Vu0::Q(d))) / r;
        if (r < 0.0f) {
            *t = 0.0f;
        } else if (1.0f < r) {
            *t = 1.0f;
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*b));
        } else {
            *t = r;
            Vu0::Q(e) = Vu0::MulAddX(Vu0::Q(*a), Vu0::Q(e), Vu0::Scalar(r));
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(*p), Vu0::Q(e));
        }
        sum = Vu0::Dot(Vu0::Q(d), Vu0::Q(d));
    }
    *(u32*)dist = Vu0::ToBits(Vu0::Sqrt(sum));
}

struct DmaChannel;
extern DmaChannel* g_vif0Channel;
extern u8 g_vu0ProgramChain[];
extern "C" void SyncDataCache(s32 unused);
struct DmaChannel;
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);

struct DmaChannel;
extern DmaChannel* g_vif1Channel;
extern u8 g_vu1ProgramChain[];

extern "C" void SyncDataCache(s32 a);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);

// An edge of a collision mesh (CollisionMesh::edges): its two vertex indices first.

// A face of a collision mesh (CollisionMesh::faces, 0x20 bytes): its plane, then flags (8 marks a face
// CreateMeshPairContacts has tried).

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
        MeshEdge* e = &table[i];
        total += CollectTreeNodeSpans((TreeNode03*)ctx, (Vec4*)(base + e->x * 16), (Vec4*)(base + e->y * 16), 0, cap - total, (ColliderSpan*)&out[total]);
        if (filled < total) {
            for (; filled < total; filled++)
                out[filled].edge = e;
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
    MeshFace* f;
    s32 total = 0;
    s32 filled = 0;
    u8* verts = (u8*)other->meshCopy.verts;
    MeshFace* faces = (MeshFace*)other->meshCopy.faces;
    for (i = n; --i >= 0; ) {
        f = list[i].face;
        s32 k = f - faces;
        f32 reach = self->radius3CC + ((f32*)other->meshCopy.words)[k];
        u128 d = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(((Vec4*)other->meshCopy.points)[k]));
        if (!(reach * reach <= Vu0::ToFloatMoved(Vu0::Dot(d, d)))) {
            f->flags |= 1;
        }
    }
    for (i = n; --i >= 0; ) {
        f = list[i].face;
        if (f->flags & 1) {
            if (f->flags & 2) {
                continue;
            }
            f->flags |= 2;
            for (MeshEdge* e = f->edges; e != 0; e = e->next) {
                MeshFace* far = &faces[e->face[1]];
                if (!(far->flags & 1)) {
                    continue;
                }
                total += CollectTreeNodeSpans((TreeNode03*)self->tree.nodes, (Vec4*)(verts + e->x * 16), (Vec4*)(verts + e->y * 16), 0, cap - total, (ColliderSpan*)&out[total]);
                if (filled < total) {
                    for (; filled < total; filled++) {
                        out[filled].edge = e;
                    }
                }
            }
        }
    }
    for (i = n; --i >= 0; ) {
        f = list[i].face;
        f->flags &= 0xFFFC;
    }
    return total;
}

// Sorts mesh hits (edge-versus-face hits of two meshes) into groups sharing a vertex key (groups,
// keys, with the group count in *outCount) and a head list of the hits that cross from one face
// to another; hits are flipped so the shared end is first.
void GroupEdgesByKey(s32 count, MeshHit* base, s32* outCount, s32* keys, MeshHit** groups, MeshHit** head)
{
    MeshHit* single = 0;
    s32 n = 0;
    s32 i;
    s32 j;
    MeshHit* e;
    *head = 0;
    for (i = 0; i < count; i++) {
        e = &base[i];
        if (e->i50) {
            if (e->i54) {
                e->next = *head;
                *head = e;
                continue;
            }
        } else if (!e->i54) {
            e->next = single;
            single = e;
            continue;
        }
        if (!e->i54) {
            Vec4 t;
            t = e->r0;
            e->r0 = e->r1;
            e->r1 = t;
            t = e->r2;
            e->r2 = e->r3;
            e->r3 = t;
            s32 x = e->i50;
            s32 y = e->i54;
            f32 fa = e->entryTime;
            f32 fb = e->exitTime;
            e->i50 = y;
            e->i54 = x;
            e->entryTime = fb;
            e->exitTime = fa;
            e->slot5C = 1;
        }
        for (j = 0; j < n; j++) {
            if (e->edge->v[e->slot5C] == keys[j]) {
                break;
            }
        }
        if (j >= n) {
            keys[j] = e->edge->v[e->slot5C];
            n++;
        } else {
            e->next = groups[j];
        }
        groups[j] = e;
    }
    for (j = 0; j < n; j++) {
        if (groups[j]->next == 0) {
            e = single;
            while (e) {
                MeshEdge* r = e->edge;
                if (r->v[0] == keys[j] || r->v[1] == keys[j]) {
                    goto next;
                }
                e = e->next;
            }
            groups[j]->next = *head;
            *head = groups[j];
            s32 bytes = (n - j) * 4 - 4;
            MoveMemory(groups + j, groups + j + 1, bytes);
            MoveMemory(keys + j, keys + j + 1, bytes);
            j--;
            n--;
        }
    next:;
    }
    *outCount = n;
}

// FindGraphPath's graph: links (a pair of node ids at +4 of the record at 0x58, chained at
// 0x60), nodes of 0x20 bytes with a visited flag (4) at 0x1C, and the search's steps.
struct PathEdgeEnds { u8 pad0[4]; s16 k1; s16 k2; };
struct PathEdge { u8 pad0[0x58]; PathEdgeEnds* pair; u8 pad1[4]; PathEdge* next; };
struct PathVertex { u8 pad0[0x1C]; u16 flags; u8 pad1[2]; };
struct PathSearchStep { PathSearchStep* parent; PathEdge* node; s32 id; };

// Breadth-first search over a list of edges (pairs of face keys) from face key to target; gives
// the number of edges of the path found in out (0 when there is none), using bit 4 of each face's
// flags as the visited mark and clearing it again.
s32 FindGraphPath(PathVertex* base, s32 key, s32 target, PathEdge* head, PathEdge** out)
{
    PathSearchStep recs[64];
    s32 n;
    s32 nrec;
    s32 i;

    recs[0].parent = 0;
    recs[0].node = 0;
    recs[0].id = key;
    for (i = 0, nrec = 1; i < nrec; i++) {
        PathSearchStep* rc = &recs[i];
        PathEdge* g;
        for (g = head; g != 0; g = g->next) {
            PathEdgeEnds* p = g->pair;
            s32 id;
            if (p->k1 == rc->id) {
                id = p->k2;
            } else if (p->k2 == rc->id) {
                id = p->k1;
            } else {
                continue;
            }
            if (id == target) {
                out[0] = g;
                n = 1;
                while (rc->node != 0) {
                    out[n] = rc->node;
                    n++;
                    rc = rc->parent;
                }
                goto done;
            }
            PathVertex* it = &base[id];
            if ((it->flags & 4) == 0) {
                it->flags |= 4;
                PathSearchStep* r = &recs[nrec++];
                r->parent = rc;
                r->node = g;
                r->id = id;
            }
        }
    }
    n = 0;
done:
    for (i = 0; i < nrec; i++) {
        base[recs[i].id].flags &= ~4;
    }
    return n;
}

// The dot product of two vectors as a float, the vectors passed as values (each a movti copy
// into the parameter, which the GCSE table's size counts: docs/TOOLCHAIN.md, "GCSE"). The
// Moved form leaves the qmfc2 to the compiler (Vu0::ToFloatMoved), as retail's last
// edge-against-face contact has it.
static inline f32 DotFloat(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFloat(Vu0::Dot(a, b));
}

static inline f32 DotFloatMoved(Vu0::Vec a, Vu0::Vec b)
{
    return Vu0::ToFloatMoved(Vu0::Dot(a, b));
}

// Builds the contacts between two meshes: collects the edges of each against the other's tree,
// groups them by vertex and makes a vertex-face contact for the deepest face of each group (and
// edge-face ones for the other edges of that group), then a contact for each pair of crossing
// edges found by FindGraphPath using the closest points of the two segments.
void CreateMeshPairContacts(Collider* self, Collider* other, s32 a2, FaceRef* a3, u8* ctx, PooledContact** list)
{
    s32 counts[2];
    MeshHit hits[2][0x80];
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
    MeshHit* e;

    counts[0] = CollectEdgeContacts(other, self, ctx, 0x80, hits[0]);
    counts[1] = CollectMeshEdgeHitsFromFaces(self, other, a2, a3, 0x80, hits[1]);
    if (counts[0] == 0 && counts[1] == 0) {
        return;
    }
    for (i = 0; i < 2; i++) {
        GroupEdgesByKey(counts[i], hits[i], &groupCounts[i], keys[i], groups[i], &heads[i]);
    }
    objs[0] = self;
    objs[1] = other;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < groupCounts[i]; j++) {
            MeshHit* g = groups[i][j];
            s32 key = keys[i][j];
            Vec4* verts = (Vec4*)objs[0]->meshCopy.verts;
            Vec4* kp = &verts[key];
            f32 best = -3.40282347e+38f;
            MeshFace* bestFace = 0;
            f32 bestDot;
            MeshHit* h;
            MeshHit* c;
            for (c = g; c != 0; c = c->next) {
                MeshFace* f = c->face54;
                if (f->flags & 8) {
                    continue;
                }
                f->flags |= 8;
                f32 d = DotFloat(Vu0::Vec::Of(*kp), Vu0::Vec::Of(f->normal));
                f32 m = d;
                for (h = g; h != 0; h = h->next) {
                    if (h->face54 == f) {
                        continue;
                    }
                    f32 d2 = DotFloat(Vu0::Vec::Of(verts[h->edge->v[1 - h->slot5C]]), Vu0::Vec::Of(f->normal));
                    if (d2 < m) {
                        m = d2;
                    }
                }
                m -= f->dist;
                if (best < m) {
                    bestFace = f;
                    best = m;
                    bestDot = d;
                }
            }
            for (c = g; c != 0; c = c->next) {
                c->face54->flags &= ~8;
            }
            CreatePooledContact(objs[0], objs[1], kp, bestFace, bestDot - bestFace->dist, 1, &((Vec4*)objs[0]->meshCopy.verts)[key], bestFace, list);
            for (h = g; h != 0; h = h->next) {
                if (h->face54 == bestFace) {
                    continue;
                }
                f32 d = DotFloat(Vu0::Vec::Of(h->r1), Vu0::Vec::Of(bestFace->normal));
                if (d < bestDot) {
                    CreatePooledContact(objs[0], objs[1], &h->r1, bestFace, d - bestFace->dist, 2, h->edge, bestFace, list);
                }
            }
        }
        Collider* t = objs[0];
        objs[0] = objs[1];
        objs[1] = t;
    }
    for (e = heads[0]; e != 0; e = e->next) {
        if (e->face50 == 0) {
            continue;
        }
        if (e->face54 == 0) {
            continue;
        }
        MeshFace* faces = (MeshFace*)other->meshCopy.faces;
        s32 n = FindGraphPath((PathVertex*)faces, e->face50 - faces, e->face54 - faces, (PathEdge*)heads[1],
                              (PathEdge**)path);
        if (n > 0) {
            for (s32 k = 0; k < n; k++) {
                MeshHit* h = path[k];
                Vec4* va = (Vec4*)self->meshCopy.verts;
                Vec4* vb = (Vec4*)other->meshCopy.verts;
                seg[0] = &va[e->edge->v[0]];
                seg[1] = &va[e->edge->v[1]];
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
                CreatePooledContact(self, other, pts, &normal, -depth, 3, e->edge, h->edge, list);
            }
        } else {
            MeshEdge* edge = e->edge;
            for (s32 k = 0; k < counts[1]; k++) {
                MeshHit* h = &hits[1][k];
                MeshFace* faces = (MeshFace*)self->meshCopy.faces;
                if (h->face50 == &faces[edge->face[0]] || h->face50 == &faces[edge->face[1]] ||
                    h->face54 == &faces[edge->face[0]] || h->face54 == &faces[edge->face[1]]) {
                    goto next;
                }
            }
            Vu0::Vec pos = Vu0::Vec::Of(self->worldPos);
            Vu0::Vec v0 = Vu0::Sub(pos, Vu0::Vec::Of(e->r0));
            Vu0::Vec v1 = Vu0::Sub(pos, Vu0::Vec::Of(e->r1));
            f32 d0 = DotFloat(v0, Vu0::Vec::Of(e->r2));
            f32 d1 = DotFloat(v1, Vu0::Vec::Of(e->r3));
            MeshFace* face;
            s32 end = e->slot5C;
            if (d1 < d0) {
                face = e->face50;
                end = 1 - end;
            } else {
                face = e->face54;
            }
            Vec4* p = &((Vec4*)self->meshCopy.verts)[edge->v[end]];
            PooledContact* c;
            for (c = *list; c != 0; c = c->next) {
                if (c->kind == 1 && c->vertex == p && c->face == face) {
                    break;
                }
            }
            if (c != 0) {
                continue;
            }
            CreatePooledContact(self, other, p, face, DotFloatMoved(Vu0::Vec::Of(*p), Vu0::Vec::Of(face->normal)) - face->dist, 1, p, face, list);
        }
    next:;
    }
}

// A 0x30-byte hit CollectMeshHits gives: the contact point, the normal, the depth, a kind (6 a
// face, 5 an edge, 4 a vertex) and the part hit.
struct MeshHitEntry {
    Vec4 point;            // 0x00
    Vec4 normal;           // 0x10
    f32 depth;              // 0x20
    s32 kind;               // 0x24
    void* part;             // 0x28
    u8 pad2C[4];
};

// A vertex contact kept until the edges are done.
struct VertexHit {
    s32 index;              // 0x00
    u8 pad4[0xC];
    Vec4 point;            // 0x10
    Vec4 normal;           // 0x20
    f32 depth;              // 0x30
    u8 pad34[0xC];
};

struct PlaneTreeNode;
struct PlaneTreeOutput;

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
    VertexHit verts[64];
    s32 n;
    s32 nv;
    s32 i;
    s32 firstEdge;
    s32 lastEdge;
    MeshFace* face;
    MeshHitEntry* o;

    PushBackMemoryMark();
    nv = 0;
    n = 0;
    if (cap <= 0) {
        goto done;
    }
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
    for (i = count; --i >= 0;) {
        face = list[i].face;
        s32 k = face - (MeshFace*)mesh->faces;
        f32* w = (f32*)mesh->words;
        f32 r = radius + w[k];
        f32 dsq = DistanceSquared(*center, ((Vec4*)mesh->points)[k]);
        if (r * r <= dsq) {
            continue;
        }
        f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*center), Vu0::Vec::Of(face->normal))) - face->dist;
        Vu0::Vec s = Vu0::Vec::Scalar(-d);
        Vu0::Vec p = Vu0::MulAddX(Vu0::Vec::Of(*center), Vu0::Vec::Of(face->normal), s);
        f32 e = Vu0::ToFloat(Vu0::Length(Vu0::Sub(p, Vu0::Vec::Of(((Vec4*)mesh->points)[k])))) - w[k];
        e = e >? 0.0f;
        if (radius * radius < e * e + d * d) {
            continue;
        }
        face->flags |= 0x10;
    }
    for (i = count; --i >= 0;) {
        face = list[i].face;
        if (!(face->flags & 0x10)) {
            continue;
        }
        if (face->flags & 0x40) {
            continue;
        }
        face->flags |= 0x40;
        Vec4 top;
        Vec4 bottom;
        MeshHit spans[16];
        Vec4 pt;
        Vu0::Set(top, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(radius)));
        Vu0::Set(bottom, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(-radius)));
        s32 m = CollectTreeNodeSpans((TreeNode03*)cursor, &top, &bottom, 0, 0x10, (ColliderSpan*)spans);
        s32 k;
        for (k = 0; k < m; k++) {
            MeshHit* h = &spans[k];
            MeshFace* f;
            if (1.0f < h->entryTime + h->exitTime) {
                f = h->face50;
            } else {
                f = h->face54;
            }
            if (f == face) {
                break;
            }
        }
        if (k >= m) {
            continue;
        }
        Vu0::Set(pt, Vu0::MulAddX(Vu0::Q(*center), Vu0::Q(face->normal), Vu0::Scalar(-radius)));
        if (n < cap) {
            o = &out[n++];
            o->point = pt;
            o->normal = face->normal;
            o->depth = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(pt), Vu0::Vec::Of(face->normal))) - face->dist;
            o->kind = 6;
            o->part = face;
            if (n >= cap) {
                goto clear;
            }
        }
        face->flags |= 0x80;
    }
    firstEdge = n;
    for (i = count; --i >= 0;) {
        Vec4* vtx = (Vec4*)mesh->verts;
        MeshFace* faces = (MeshFace*)mesh->faces;
        face = list[i].face;
        if (!(face->flags & 0x10)) {
            continue;
        }
        if (face->flags & 0xA0) {
            continue;
        }
        face->flags |= 0x20;
        for (MeshEdge* ed = face->edges; ed != 0; ed = ed->next) {
            MeshFace* of = &faces[ed->face[1]];
            if (!(of->flags & 0x10)) {
                continue;
            }
            if (of->flags & 0x80) {
                continue;
            }
            Vec4* a = &vtx[ed->v[0]];
            Vec4* b = &vtx[ed->v[1]];
            Vec4 dir;
            Vec4 rel;
            Vec4 nrm;
            Vec4 p;
            s32 vi;
            Vu0::Set(dir, Vu0::Sub(Vu0::Vec::Of(*b), Vu0::Vec::Of(*a)).q);
            f32 lsq = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(dir), Vu0::Vec::Of(dir)));
            Vu0::Set(rel, Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(*a)).q);
            f32 t = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(rel), Vu0::Vec::Of(dir))) / lsq;
            if (t < 0.0001f) {
                vi = ed->v[0];
            } else if (0.9999f < t) {
                vi = ed->v[1];
                Vu0::Set(rel, Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(*b)).q);
            } else {
                vi = -1;
                Vu0::Set(p, Vu0::MulAddX(Vu0::Vec::Of(*a), Vu0::Vec::Of(dir), Vu0::Vec::Scalar(t)).q);
                Vu0::Set(rel, Vu0::Sub(Vu0::Vec::Of(*center), Vu0::Vec::Of(p)).q);
            }
            f32 dsq = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(rel), Vu0::Vec::Of(rel)));
            if (radius * radius < dsq) {
                continue;
            }
            if (vi >= 0) {
                s32 j;
                for (j = nv - 1; j >= 0; j--) {
                    if (verts[j].index == vi) {
                        goto next;
                    }
                }
            }
            {
                f32 depth = Fpu::Sqrt(dsq);
                Vu0::Vec s = Vu0::Vec::Scalar(1.0f / depth);
                Vu0::Set(nrm, Vu0::MulX(Vu0::Vec::Of(rel), s).q);
                Vu0::Set(p, Vu0::MulAddX(Vu0::Vec::Of(*center), Vu0::Vec::Of(nrm), Vu0::Vec::Scalar(-radius)).q);
                depth -= radius;
                if (vi >= 0) {
                    if ((u32)nv < 64) {
                        VertexHit* v = &verts[nv++];
                        v->index = vi;
                        v->point = p;
                        v->normal = nrm;
                        v->depth = depth;
                    }
                } else if (n < cap) {
                    o = &out[n++];
                    o->point = p;
                    o->normal = nrm;
                    o->depth = depth;
                    o->kind = 5;
                    o->part = ed;
                    if (n >= cap) {
                        goto clear;
                    }
                }
            }
        next:;
        }
    }
    lastEdge = n;
    for (s32 j = nv - 1; j >= 0; j--) {
        VertexHit* v = &verts[j];
        s32 vi = v->index;
        s32 q;
        for (q = firstEdge; q < lastEdge; q++) {
            o = &out[q];
            MeshEdge* ed = (MeshEdge*)o->part;
            if (ed->v[0] == vi || ed->v[1] == vi) {
                goto nextv;
            }
        }
        if (n < cap) {
            o = &out[n++];
            o->point = v->point;
            o->normal = v->normal;
            o->depth = v->depth;
            o->kind = 4;
            o->part = &((Vec4*)mesh->verts)[vi];
            if (n >= cap) {
                goto clear;
            }
        }
    nextv:;
    }
clear:
    for (i = count; --i >= 0;) {
        face = list[i].face;
        face->flags &= ~0xF0;
    }
done:
    PopBackMemoryMark();
    return n;
}

// Collects the mesh hits of a2 near a1 (up to 64) and creates a pooled contact for each, deepest
// last.
void AddMeshContacts(Collider* a0, f32 radius, Vec4* a1, Collider* a2, s32 a3, FaceRef* a4, FaceRef* a5, PooledContact** a6)
{
    MeshHitEntry ents[64];
    s32 n = CollectMeshHits(a1, radius, a3, a4, a5, &a2->meshCopy, 0x40, ents);
    for (s32 i = n - 1; i >= 0; i--) {
        MeshHitEntry* e = &ents[i];
        CreatePooledContact(a0, a2, e, &e->normal, e->depth, e->kind, 0, e->part, a6);
    }
}

// Adds a sphere-sphere contact (kind 7) when the bounding spheres of two colliders overlap:
// normal along the line between the centres, point on self's sphere, depth the distance minus the
// sum of the radii.
void AddSphereSphereContact(Collider* self, Collider* other, void* a2)
{
    Vec4 d;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(other->worldPos));
    f32 rs = self->radius3CC;
    f32 dist2 = Vu0::ToFloatNow(Vu0::Dot(Vu0::Q(d), Vu0::Q(d)));
    f32 sum = rs + other->radius3CC;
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
        Vu0::Q(n) = Vu0::MulX(Vu0::Q(d), Vu0::Q(k));
    }
    {
        Vec4 k;
        Vu0::Q(k) = Vu0::FromFloat(-rs);
        Vu0::Q(point) = Vu0::MulAddX(Vu0::Q(self->worldPos), Vu0::Q(n), Vu0::Q(k));
    }
    CreatePooledContact(self, other, &point, &n, dist - sum, 7, 0, 0, a2);
}

// The point of a collision part that lies furthest against direction a1: the vertex of its mesh
// copy with the smallest dot product (or the sphere's point opposite the direction). Gives it in
// a2 and, in a3, that dot product less the radius and f.
void FindPartSupportPoint(void* a0, void* a1, void* a2, void* a3, f32 f)
{
    Collider* part = (Collider*)a0;
    Vec4* dir = (Vec4*)a1;
    Vec4* out = (Vec4*)a2;
    f32 best = Vu0::ToFloat(Vu0::Dot(Vu0::Q(part->worldPos), Vu0::Q(*dir)));
    if (part->meshCopy.vertCount > 0) {
        Vec4* verts = (Vec4*)part->meshCopy.verts;
        Vu0::Q(*out) = Vu0::Q(part->worldPos);
        s32 i = part->meshCopy.vertCount; i--; for (; i >= 0; i--) {
            u128 p = Vu0::Q(verts[i]);
            f32 d = Vu0::ToFloat(Vu0::Dot(p, Vu0::Q(*dir)));
            if (d < best) {
                Vu0::Q(*out) = p;
                best = d;
            }
        }
    } else {
        f32 r = part->radius3CC;
        Vec4 k;
        best -= r;
        Vu0::Q(k) = Vu0::FromFloat(-r);
        Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(part->worldPos), Vu0::Q(*dir), Vu0::Q(k));
    }
    best -= f;
    *(f32*)a3 = best;
}

// Tests the segment a part moved along this frame (from its previous position, previousPos, to the
// current one) against a plane tree; on a hit adds a contact of kind 8 at the part's support
// point for the face hit. Gives 1 when it did.
s32 AddSweptPartMeshContact(void* a0, void* a1, s32 a2, void* a3, void* a4, void* a5)
{
    MeshHit recs[2];
    Vec4U v1;
    Vec4U v2;
    s32 count = CollectTreeNodeSpans((TreeNode03*)a4, &((Collider*)a0)->previousPos, &((PlacedObject*)a0)->worldPos, 0, 2, (ColliderSpan*)recs);
    s32 idx = 0;
    if (count > 0) {
        idx = (recs[0].face50 == 0);
    }
    if (idx >= count) {
        return 0;
    }
    MeshFace* face = recs[idx].face50;
    FindPartSupportPoint(a0, face, &v1, &v2, face->dist);
    CreatePooledContact(a0, a1, &v1, face, v2.x, 8, 0, face, a5);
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
    f32 t = (-b2 - Fpu::Sqrt(disc)) / (2.0f * aa);
    if (t < 0.0f || 1.0f < t) {
        return 0;
    }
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

// AddSweptPartSphereContact's locals: the support point, the sphere hit, its distance and the contact's.
struct SphereHitFrame { s32 a[4]; s32 b[4]; f32 fa; f32 fb; s32 pad[2]; };

// Contact of a part against a sphere: intersects the segment of the part's motion with the
// sphere and, on a hit, makes a pooled contact (kind 9) at its support point. Gives 1 on a hit.
s32 AddSweptPartSphereContact(void* a0, void* a1, void* a2)
{
    SphereHitFrame loc;
    if (IntersectSegmentWithSphere(&((PlacedObject*)a1)->worldPos, &((Collider*)a0)->previousPos, &((PlacedObject*)a0)->worldPos, 0, (Vec4*)&loc, (Vec4*)loc.b, &loc.fa, ((Collider*)a1)->radius3CC) == 0) {
        return 0;
    }
    FindPartSupportPoint(a0, loc.b, loc.a, &loc.fb, loc.fa);
    CreatePooledContact(a0, a1, loc.a, loc.b, loc.fb, 9, 0, 0, a2);
    return 1;
}

// Class 0x03's contact method: each part of this collider against another body. The hit test is
// written in each arm of both sweeps: the two tails are separate blocks until jump2 merges them
// after sched2, so PRE shares no load of the flags across them and the bit-53 constant has four
// uses (docs/toolchain/gcse.md, "A test written in each arm").
void CollideColliderParts(Collider* self, Collider* other, s32 sweep, s32 a3, FaceRef* a4, FaceRef* a5, PooledContact** a6)
{
    // Retail's frame has a slot at 0(sp) that nothing touches, under the sweep flag's spill at
    // 4(sp): a scope object whose body is compiled out (include/scope_marker.h;
    // docs/toolchain/stack-slots.md, "A 4-byte slot nothing touches").
    ScopeMarker scope;
    for (Collider* p = (Collider*)self->parts.head; p != 0; p = (Collider*)p->link2E4.next) {
        u64 f = p->flags538;
        if (f & (1ULL << 43)) {
            continue;
        }
        if (!(f & (1ULL << 40)) && p->tree.nodes == 0) {
            continue;
        }
        u64 g = other->flags538;
        if (f & ((1ULL << 47) | (1ULL << 56))) {
            if (g & ((1ULL << 47) | (1ULL << 56))) {
                if (f & (1ULL << 56)) {
                    continue;
                }
                if (g & (1ULL << 56)) {
                    continue;
                }
            }
        }
        if (sweep != 0) {
            if (!(p->flags538 & (1ULL << 44))) {
                u128 d = Vu0::Sub(Vu0::Q(p->previousPos), Vu0::Q(p->worldPos));
                if (1.0f < Vu0::ToFloat(Vu0::Dot(d, d))) {
                    if (g & (1ULL << 40)) {
                        if (AddSweptPartSphereContact(p, other, a6) != 0) {
                            p->flags538 |= (1ULL << 53);
                            continue;
                        }
                    } else {
                        if (AddSweptPartMeshContact(p, other, a3, a4, a5, a6) != 0) {
                            p->flags538 |= (1ULL << 53);
                            continue;
                        }
                    }
                }
            }
            if (!(other->flags538 & (1ULL << 44))) {
                u128 d = Vu0::Sub(Vu0::Q(other->previousPos), Vu0::Q(other->worldPos));
                if (1.0f < Vu0::ToFloat(Vu0::Dot(d, d))) {
                    if (p->flags538 & (1ULL << 40)) {
                        if (AddSweptPartSphereContact(other, p, a6) != 0) {
                            other->flags538 |= (1ULL << 53);
                            continue;
                        }
                    } else {
                        if (AddSweptPartMeshContact(other, p, p->tree.count, p->tree.nodes, p->tree.nodes, a6) != 0) {
                            other->flags538 |= (1ULL << 53);
                            continue;
                        }
                    }
                }
            }
        }
        if (other->flags538 & (1ULL << 40)) {
            if (p->flags538 & (1ULL << 40)) {
                AddSphereSphereContact(p, other, a6);
            } else {
                AddMeshContacts(other, other->radius3CC, &other->worldPos, p, p->tree.count2, (FaceRef*)p->tree.nodes, 0, a6);
            }
        } else if (p->flags538 & (1ULL << 40)) {
            s32 v = p != self || p->radius3CC != p->radius3D4;
            AddMeshContacts(p, p->radius3CC, &p->worldPos, other, a3, v ? a5 : a4, v ? (FaceRef*)0 : a5, a6);
        } else {
            CreateMeshPairContacts(p, other, a3, a4, (u8*)a5, a6);
        }
    }
}

struct ColliderPair {
    Collider* a;
    Collider* b;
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
// then calls slot 58 of the second one against the first's parts. Gives the result count in *res.
s32 BuildObjectPairContacts(World* world, ColliderPair* pair, s32 arg)
{
    ColliderPair ord;
    TreeNode03* cur;
    s32 res;
    Collider* pa = pair->a;
    Collider* pb = pair->b;
    f32 da = pa->radius3D0;
    f32 db = pb->radius3D0;
    res = 0;
    if (da > db) {
        ord.a = pb;
        ord.b = pa;
    } else {
        ord.a = pa;
        ord.b = pb;
    }
    s32 most = 0;
    Collider* n;
    for (n = (Collider*)ord.b->parts.head; n; n = (Collider*)n->link2E4.next) {
        if (n->tree.count2 > most) {
            most = n->tree.count2;
        }
    }
    {
        BackMemoryScope mark;
        TreeNode03* buf = (TreeNode03*)AllocateBackMemory(most * 12);
        s32 idx;
        for (n = (Collider*)ord.b->parts.head; n; n = (Collider*)n->link2E4.next) {
            if (n->flags538 & 0x80000000000ULL) {
                continue;
            }
            if (n->flags538 & 0x10000000000ULL) {
                cur = 0;
            } else {
                TreeNode03* h = n->tree.nodes;
                if (h == 0) {
                    continue;
                }
                cur = buf;
                if (QueryPlaneTreePoint((PlaneTreeNode*)h, &ord.a->boundsCenter, ord.a->radius3D4, (PlaneTreeOutput*)&cur) != 2) {
                    continue;
                }
                idx = cur - buf;
                cur = cur - 1;
            }
            ord.a->desc03()->collideParts(ord.a, n, arg, idx, buf, cur, &res);
            if (ord.a->desc03()->collideWithObject) {
                ord.a->desc03()->collideWithObject(ord.a, n, idx, buf, cur, &res);
            }
        }
        for (n = (Collider*)ord.a->parts.head; n; n = (Collider*)n->link2E4.next) {
            if (n->flags538 & 0x80000000000ULL) {
                continue;
            }
            if (!(n->flags538 & 0x10000000000ULL) && n->tree.nodes == 0) {
                continue;
            }
            if (ord.b->desc03()->collideWithObject) {
                ord.b->desc03()->collideWithObject(ord.b, n, n->tree.count, n->tree.nodes, n->tree.nodes, &res);
            }
        }
    }
    return res;
}
