// SPDX-License-Identifier: CC0-1.0
// Class 0x03 (descriptor D_00217568, 0x550 bytes), the parent of every object with collision:
// what its load method 0x1BAC30 reads before the common block is the collision prefix of
// docs/DISC.md ("Collision"). Written for this project from what retail's code does
// (config/us/classes.tsv).
//
// The fields are the ones the class's own methods (src/main/collider.cpp, collider_contact.cpp,
// game_progress.cpp) and the families under it read. A 0x03 object is a part of a body: the
// topmost 0x03 object above it (PlacedObject::root, root03()) is the body, which keeps the list of its
// parts, the contacts between bodies and the flags that sum up its parts.
#ifndef COLLIDER_H
#define COLLIDER_H

#include "placed_object.h"
#include "shapes.h"

struct Collider;
struct ActiveSetItem;   // active_set_solver.h
// A collider's slot 62 at 0x108 (ColliderDescriptor::clampContactLimit): told of a solver item of one of its contacts.
typedef void (*ColliderContactItemFn)(Collider* self, s32 flags, ActiveSetItem* item, s32 end, f32 dt);

// What a vector is constrained by: an axis, and how (0 none, 1 the part along the axis removed,
// 2 only the part along it kept, 3 zero) (ConstrainVectorByAnchor; the anchor of the path
// curves' nearest-point searches, include/path_curve.h).
struct VectorConstraint {
    Vec4 axis;             // 0x00
    s32 kind;               // 0x10
};

// A collision mesh as the loader keeps it (func_00137FB0 reads it, func_00160EA0 copies it,
// func_00160E80 clears it): the radius of its bounding sphere, its vertices and its faces
// (0x20 bytes each). The rest is the edge records and what the loader builds from them.
struct CollisionMesh {
    f32 radius;             // 0x00
    s32 vertCount;          // 0x04
    void* verts;            // 0x08
    s32 faceCount;          // 0x0C
    void* faces;            // 0x10
    s32 edgeCount;          // 0x14: CollectEdgeContacts (func_00186450)
    void* edges;            // 0x18: edgeCount of them, 0x10 bytes each (two vertex indices first)
    void* points;           // 0x1C: faceCount 16-byte points (func_00160EA0)
    void* words;            // 0x20: faceCount words (func_00160EA0)
};

// A node of a mesh's BSP tree (func_00138278): its face, then its back and front children.
struct TreeNode03 {
    void* face;             // 0x00
    TreeNode03* back;       // 0x04
    TreeNode03* front;      // 0x08
};

// A mesh's BSP tree (func_00138278 reads it, func_0013E6C8 copies it).
struct MeshTree {
    s32 count;              // 0x00
    s32 count2;             // 0x04: the same count in the stream
    TreeNode03* nodes;      // 0x08
};

// A pair of values read with the collision prefix: a group (s16, u16 geometry entry) or a
// face reference (s16 geometry entry, s16 mesh).
struct CollisionRefPair {
    s32 a;                  // 0x00
    s32 b;                  // 0x04
};

// One end of a contact: the body and the part of it that touches.
struct ContactEnd03 {
    Collider* body;              // 0x00
    Collider* part;              // 0x04
    u8 pad08[0x10 - 0x08];
    Vec4 point;            // 0x10: handed on with the contact's normal by func_001F5008
    Vec4 localPoint;       // 0x20: the point in the part's frame, which func_00185F48 carries
                            // into point (CreatePooledContact sets it from point)
    Vec4 velocity;         // 0x30: the velocity of the touching point on this end (NotifyContactEnds,
                            // func_001860A8, fills it with ComputeObjectMotionInFrame; relativeVelocity is end 0's
                            // less end 1's); the player adds to it (func_00170820)
};

// A span a collider query writes (func_0013DFD8 collects them from a tree, func_001429F8 merges
// the overlapping ones, func_00145810 looks for a gap between them; CollectColliderSpansInTree
// fills up to n of them, and func_001C4790 keeps the one with the least entry time, skipping a
// first one at 0): entry and exit points (q[0..1]), their normals (q[2..3]), the two times and a kind.
struct ColliderSpan {
    Quad16 q[4];            // 0x00
    f32 time[2];            // 0x40: entry, exit
    s32 spanKind;           // 0x48
    s32 group;              // 0x4C: the collider's group the span is in, negative for none (func_00143BE0)
    union {
        struct {
            void* face50;   // 0x50: the face crossed at the entry (func_0013DFD8)
            void* face54;   // 0x54: and at the exit, which a following span must share to extend it
        };
        f32 param[2];       // 0x50: the entry and exit along the second segment of a span between two (func_00142278)
    };
    u8 pad58[0x70 - 0x58];
};

// A contact between two bodies (0xE0 bytes, the world's pool at +0x1AFC: func_001DB4C8 sets it
// up for 0xE0-byte records, func_001BC4D8 copies one whole; func_001861E8 gives a chain of them
// back). Each body's table lists the contacts it is an end of.
struct BodyContact {
    ContactEnd03 end[2];    // 0x00
    Vec4 normal;           // 0x80: func_001F5008; its z, signed by the end, is how much end 0 faces up (func_001C5248)
    f32 depth;              // 0x90: PlaceColliderClearOfContacts (func_001B9860) moves on while it is below -2
    f32 friction;           // 0x94: set by a body's slot 60 (func_001C5338: 1.5 or 0)
    f32 bounce;             // 0x98: cleared with it (func_001CAC30 sets a float); class 0x43's slot 60
                            // scales it by 0.6 (func_001A7290)
    s32 kind;               // 0x9C: 8 and 9 are dropped when a part stops colliding (func_001B94F0)
    s32 featureEnd0;        // 0xA0: compared with TurningCollider::probeVertex at end 0 (kinds 1, 10; func_001C5248)
    s32 featureEnd1;        // 0xA4: the same at end 1 (kind 4)
    u8 padA8[0xB0 - 0xA8];
    Vec4 relativeVelocity; // 0xB0: the ends' relative velocity (func_001860A8); func_00154088 limits it
    u8 padC0[0xC4 - 0xC0];
    f32 timer;              // 0xC4: slot 67 tells both ends' slot 65 while it is positive
    u8 padC8[0xCC - 0xC8];
    s32 axesIndex;          // 0xCC: the index of its axes in ActiveSetItem::axes (func_001536C8)
    BodyContact* next;        // 0xD0
    u8 fD4[0x0C];           // 0xD4: the tail func_001BC4D8 copies with the rest
};

// What a body's slot 66 (0x108) is handed to limit a contact (func_001C5388 for colliders,
// func_00170528 for the player, func_001CACB0 for agents): the contact, and a limit the player
// lowers and an agent clears when the contact faces up (its normal.z above 0.7).
struct ContactLimit03 {
    BodyContact* contact;     // 0x00
    u8 pad04[0x30 - 0x04];
    f32 limit;              // 0x30
};

// A row of a body's contact table: its contacts with one other body (func_001BD558,
// func_001BD678) and where its last link is kept.
struct ContactRow03 {
    BodyContact* head;        // 0x00
    ContactRow03* next;     // 0x04
    BodyContact** link;       // 0x08
    Collider* other;             // 0x0C: the other body
};

// A body's contact table (+0x480): the world gives one to every body (func_001DC7D0) and
// takes it back (func_001DC828), moving it between its free and used lists (World +0x1AE4,
// +0x1AE8; func_001DC710 takes one out, func_001DC7B0 puts one in).
struct BodyContactTable {
    ContactRow03* head;     // 0x00
    Collider* owner;             // 0x04
    BodyContactTable* next;       // 0x08: in the world's free or used list
    BodyContactTable* prev;       // 0x0C
};

// A list of up to four ids (classes 0x30 and 0x34): func_001AF000/001AF028/001AF050/001AF078
// and func_0012FCB0/0012FCD0 add one; func_001AED78, func_001AEE50 and func_0012FA88 test an
// object's id (func_001833F0) or its class (func_001300E8) against them.
struct ObjectIdList {
    s32 count;              // 0x00
    s32 items[4];           // 0x04
};

// A link between an object and a 0x03 object it is attached to (+0x4B0; func_001BA528 adds
// one, func_001BA550 removes it): slot 28 calls each owner's slot 51, slot 14 tells each
// owner's slot 13. The owner keeps its links in a list of its own (class 0x1F: +0x550).
struct ColliderAttachment {
    Collider* owner;             // 0x00
    Collider* target;            // 0x04: the object whose list it is in
    ColliderAttachment* next;         // 0x08: in the target's list
    ColliderAttachment* nextOwn;      // 0x0C: in the owner's list
};

// An object a part touched (+0x540; func_001BB9D0 builds the list from the contacts, the
// world's pool takes it back with func_001DC108).
struct TouchedObjectLink {
    Collider* obj;               // 0x00
    TouchedObjectLink* next;          // 0x04
};

// Class 0x03's descriptor: 0x02's slots, then twenty-four more (slot n at 0x10 + 4n), named for
// what their methods do (config/us/classes.tsv, config/names/). Slots 58 and 60 to 66 are empty
// in 0x03; func_001BB4A0 looks for the nearest object with slot 60, 61, 62 or 65 set.
struct ColliderDescriptor : PlacedObjectDescriptor {
    void (*applyPendingImpulse)(Collider* self, s32 moved);          // 0xD0: slot 48, add the pending vectors into the velocity and spin, then the parts' (ApplyColliderPendingImpulse)
    void (*applyPendingImpulseHalfStep)(Collider* self, s32 moved);  // 0xD4: slot 49, the same over half a step (ApplyColliderPendingImpulseHalfStep)
    void (*updateBounds)(Collider* self);                            // 0xD8: slot 50, the box, centre and radii of the parts (UpdateColliderBounds, UpdatePlayerBounds, ...)
    void (*stepAttached)(Collider* self, ColliderAttachment* node, f32 dt);  // 0xDC: slot 51, run with the frame time by what it is attached to (StepCollider; IgnoreColliderAttachmentStep does nothing)
    void (*copyMeshesInFrame)(Collider* self, void* src, s32 flag);  // 0xE0: slot 52, take src's meshes (CopyColliderMeshesInFrame)
    void (*numberParts)(Collider* self, s32* index, Collider** list);  // 0xE4: slot 53 (NumberColliderParts)
    void* computeImpulseResponse;           // 0xE8: slot 54, the change of motion a unit push gives the body (ComputeColliderImpulseResponse)
    void* addParentVelocityToChildRows;     // 0xEC: slot 55 (AddParentVelocityToChildRows)
    s32 (*testMayContact)(Collider* self, Collider* other);         // 0xF0: slot 56, whether the two may touch (TestCollidersMayContact and 11 overrides)
    // 0xF4: slot 57, collide this object with a part of another body (CollideColliderParts);
    // BuildObjectPairContacts hands it the part, the caller's argument, the number of nodes
    // the query found, the node list, its last node and the result.
    s32 (*collideParts)(Collider* self, Collider* part, s32 arg, s32 count, TreeNode03* nodes, TreeNode03* last, s32* result);
    // 0xF8: slot 58, the same without the argument, run after slot 57 when set
    // (CollideTurningColliderWithObject, CollidePlayerWithObject, CollideAgentWithObject, ...).
    s32 (*collideWithObject)(Collider* self, Collider* part, s32 count, TreeNode03* nodes, TreeNode03* last, s32* result);
    void* addContactVertexBlendVelocity;    // 0xFC: slot 59 (AddContactVertexBlendVelocity)
    void* computeContactValue;              // 0x100: slot 60 (ComputeTurningColliderContactValue, ComputeAgentContactValue, LatchContactObject, ...)
    void* resolveContact;                   // 0x104: slot 61 (ResolveTurningColliderContact, ResolvePlayerContact, ...)
    // 0x108: slot 62, told of a solver item of one of its contacts (kind 9, 10, 0xC or a friction
    // pass's flags | 0x10) and the contact's end that is its own: ClampTurningColliderContactLimit
    // (class 0x06) and the player's and agents' overrides limit the item (ProcessColliderGroup,
    // the active-set solver's friction items).
    ColliderContactItemFn clampContactLimit;
    void* collectContacts;                  // 0x10C: slot 63, rebuild the body's contacts (CollectTurningColliderContacts, PrunePlayerContacts, ...)
    void* releaseContacts;                  // 0x110: slot 64 (ReleasePlayerContacts, ReleasePathFollowerContacts, ReleaseTriggerZoneContacts)
    void (*handleContact)(Collider* self, BodyContact* c, s32 end);  // 0x114: slot 65, told of a contact by slot 67 (HandleIdFilterObjectContact)
    void* m42;                              // 0x118: slot 66, 0 in every class
    void (*notifyContactHandlers)(Collider* self);                   // 0x11C: slot 67, run slot 65 of both ends of each contact (NotifyContactHandlers)
    void (*savePreviousPosition)(Collider* self);                    // 0x120: slot 68, keep worldPos in previousPos (SaveColliderPreviousPosition)
    void (*capturePose)(Collider* self, void* out);                  // 0x124: slot 69, fill a record with the position, velocity and heading (CaptureColliderPose)
    void* applyAttachedSetContact;          // 0x128: slot 70, push and steer it by the attached set it is in (ApplyColliderAttachedSetContact)
    s32 (*prepareHit)(Collider* self);      // 0x12C: slot 71, fill in the hit a contacted part deals; 0 for none (PrepareColliderHit)
};

struct Collider : PlacedObject {
    ObjectListLink link2D0;         // 0x2D0: kept by slot 9
    ObjectList parts;           // 0x2D8: (a body) its parts, linked at link2E4 (func_001B7C40)
    ObjectListLink link2E4;         // 0x2E4: the link in the body's parts
    u8 pad2EC[0x2F0 - 0x2EC];
    Mat3 inertia;          // 0x2F0: the inertia tensor (the prefix; func_001B9448 scales it)
    Mat3 invInertia;       // 0x320: its inverse (func_001B9448)
    Vec4 gravity;          // 0x350: the world's (+0x1EE0) at set-up
    f32 pushFactor;         // 0x360: 1.0 in class 0x1F
    f32 dragFactor;         // 0x364: 1.0 in class 0x1F
    f32 mass;               // 0x368: the prefix's mass
    u8 pad36C[0x370 - 0x36C];
    Vec4 previousPos;      // 0x370: worldPos kept by slot 68 (SaveColliderPreviousPosition): the start of
                            // the segment a part moved along this frame (collider_contact.cpp)
    CollisionMesh mesh;            // 0x380: the collision mesh as loaded
    CollisionMesh meshCopy;        // 0x3A4: the object's own (the same, or a copy of mesh)
    void* hook;             // 0x3C8: slot 27 calls func_001BBEB8 while it is set
    f32 radius3CC;          // 0x3CC: mesh.radius at load
    f32 radius3D0;          // 0x3D0: mesh.radius at load
    f32 radius3D4;          // 0x3D4: grown with radius3D0 by an attached set's swing (func_001EF768)
    u8 pad3D8[0x3E0 - 0x3D8];
    Vec4 boundsCenter;     // 0x3E0: the centre of the bounding sphere of radius radius3D4
                            // (ExpandColliderBoundsBySphere, func_001B8420); the sweep's plane-tree
                            // query is made at it (BuildObjectPairContacts)
    MeshTree tree;            // 0x3F0: meshCopy's tree
    s32 groupCount;         // 0x3FC
    CollisionRefPair* groups;         // 0x400: groupCount of them
    s32* nodeGroups;        // 0x404
    s32 refCount;           // 0x408
    CollisionRefPair* refs;           // 0x40C: the face references
    s32* faceStarts;        // 0x410: meshCopy.faceCount + 1 of them, with refs
    ObjectListLink link414;         // 0x414: kept by slot 9
    u8 pad41C[0x420 - 0x41C];
    Vec4 boundsMin;        // 0x420: the low corner of its box on the sweep axes, tested against a query's (func_00138828, func_001DC238)
    Vec4 boundsMax;        // 0x430: the high corner
    Vec4 linearAnchor;     // 0x440: the axis of the constraint, with mode450, on the linear vectors
                            // (velocity, force, gravity: ConstrainColliderVector), in the parent's
                            // frame (slot 21 carries it over); set by SetColliderAnchors
    union {
        s32 mode450;        // 0x450: a body sums up 3 and 3 in flag bit 54 (func_001B9AE0)
        Vec4 q450;         // 0x450: class 0x15's func_001A4610 keeps it as one quad
    };
    Vec4 angularAnchor;    // 0x460: the same with mode470 on the angular ones (angular velocity,
                            // torque); in the parent's frame; set by SetColliderAnchors
    s32 mode470;            // 0x470
    u8 pad474[0x480 - 0x474];
    BodyContactTable* contacts;   // 0x480: a body's contact table (slots 6, 7)
    u8 pad484[0x490 - 0x484];
    Vec4 pendingLinear;    // 0x490: the queued linear move (ApplySolvedImpulsesToParts adds to it):
                            // ApplyColliderPendingMove (func_001B7D00) adds it to the position,
                            // ApplyColliderPendingImpulse to the velocity; taken into the attached
                            // effect's frame by func_001DF520
    Vec4 spin4A0;          // 0x4A0: a rotation (axis times angle) ApplyColliderPendingMove applies

    ColliderAttachment* attached;     // 0x4B0
    BodyContact* contacts4B4; // 0x4B4: a body's contacts outside its table's rows (func_001BD558)
    s32 stateBits;          // 0x4B8: cleared by func_001B94F0 (on the body) and slot 9
    s32 solverIndex;        // 0x4BC: -1 at set-up
    s32 index;              // 0x4C0: -1 at set-up; the part's number (slot 53)
    u8 pad4C4[0x4D0 - 0x4C4];
    Vec4 offset;           // 0x4D0: the prefix's offset (3 f32)
    s32 partMode;           // 0x4E0: 1 in class 0x36; func_001BC4D8 walks up the parents to the first set
    Collider* handler;           // 0x4E4: the nearest object (itself or above) with slot 60, 61, 62 or 65 (func_001BB4A0)
    CollisionMesh mesh2;           // 0x4E8: the second mesh as loaded
    CollisionMesh mesh2Copy;       // 0x50C: the object's own
    union {
        MeshTree tree2;       // 0x530: mesh2Copy's tree
        struct {
            u8 pad530[0x538 - 0x530];
            // 0x538: flags from bit 32 up (retail reaches them as one doubleword, whose low
            // word is tree2.nodes): 32-35, 36-39, 40, 41, 42, 43, 44, 47, 48, 50 (in the
            // body's parts), 51, 52, 54 (the body: linearAnchor and angularAnchor in mode 3), 55, 56, 63
            u64 flags538;
        };
    };
    TouchedObjectLink* touching;      // 0x540: the objects it touched (func_001BB9D0)
    u8 pad544[0x550 - 0x544];

    const ColliderDescriptor* desc03() const { return (const ColliderDescriptor*)desc; }
    Collider* root03() const { return (Collider*)root; }
};

typedef char check_Collider[sizeof(Collider) == 0x550 ? 1 : -1];

typedef char check_ColliderSpan[sizeof(ColliderSpan) == 0x70 ? 1 : -1];
typedef char check_Desc03[sizeof(ColliderDescriptor) == 0x130 ? 1 : -1];
typedef char check_Mesh03[sizeof(CollisionMesh) == 0x24 ? 1 : -1];
typedef char check_Contact03[sizeof(BodyContact) == 0xE0 ? 1 : -1];
typedef char check_Contacts03[sizeof(BodyContactTable) == 0x10 ? 1 : -1];
typedef char check_Ids03[sizeof(ObjectIdList) == 0x14 ? 1 : -1];

#endif
