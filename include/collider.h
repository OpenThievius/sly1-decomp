// SPDX-License-Identifier: CC0-1.0
// Class 0x03 (descriptor g_colliderClass, 0x550 bytes), the parent of every object with collision:
// what its load method LoadCollider reads before the common block is the collision prefix of
// docs/DISC.md ("Collision"). Written for this project from what the game's code does.
//
// The fields are the ones the class's own methods (src/game/collider.cpp, collider_contact.cpp,
// game_progress.cpp) and the families under it read. A 0x03 object is a part of a body: the
// topmost 0x03 object above it (PlacedObject::root, root03()) is the body, which keeps the list of its
// parts, the contacts between bodies and the flags that sum up its parts.
#ifndef COLLIDER_H
#define COLLIDER_H

#include "placed_object.h"
#include "common.h"
#include "mesh_feature.h"

// The collider's hook as InitColliderMeshMotion builds it: two vectors per vertex, and the three
// vertex indices of each face. AdvanceColliderMeshMotion moves the vertices by them, and
// AddContactVertexBlendVelocity blends a contact's vertices' velocities (none to skip).
struct MeshMotion {
    Vec4* velocity;
    Vec4* accel;
    struct Tri { s32 i[3]; } *tris;
};

struct MeshEdge;        // mesh_collision.h

struct Collider;
struct ActiveSetItem;   // active_set_solver.h
struct BodyContact;
struct HitRequest;      // hit_request.h
struct MeshFace;        // mesh_collision.h
struct LiquidVolume;    // liquid_volume.h
// A collider's clamp-contact-limit method at 0x108 (ColliderDescriptor::clampContactLimit): told of
// a solver item of one of its contacts.
typedef void (*ColliderContactItemFn)(Collider* self, s32 flags, ActiveSetItem* item, s32 end, f32 dt);
// A collider's contact-vertex-velocity, contact-value, resolve-contact and contact-handler methods:
// told of one of its contacts and which end is its own.
typedef void (*ColliderContactFn)(Collider* self, BodyContact* contact, s32 end);

// What a vector is constrained by: an axis, and how (0 none, 1 the part along the axis removed,
// 2 only the part along it kept, 3 zero) (ConstrainVectorByAnchor; the anchor of the path
// curves' nearest-point searches, include/path_curve.h).
struct VectorConstraint {
    Vec4 axis;              // 0x00
    s32 kind;               // 0x10
};

// A part's row of a solver item's response (one per part, Collider::index; ActiveSetItem::rows),
// as ComputeColliderImpulseResponse writes it: the change of velocity and of spin a unit x gives.
// SolveActiveSetSystem sums the parts' solved impulses in rows of the same kind.
struct ImpulseRow {
    Vec4 linear;           // 0x00
    Vec4 angular;          // 0x10
};

// A collision mesh as the loader keeps it (ReadMeshFromStream reads it, CopyMeshTransformed copies it,
// ClearRecordBody clears it): the radius of its bounding sphere, its vertices and its faces
// (0x20 bytes each), the edge records, and each face's bounding sphere.
struct CollisionMesh {
    f32 radius;             // 0x00
    s32 vertCount;          // 0x04
    Vec4* verts;            // 0x08
    s32 faceCount;          // 0x0C
    MeshFace* faces;        // 0x10
    s32 edgeCount;          // 0x14: CollectEdgeContacts
    MeshEdge* edges;        // 0x18: edgeCount of them, 0x10 bytes each (two vertex indices first)
    Vec4* faceCenters;      // 0x1C: faceCount points, the center of each face's bounding sphere, moved
                            // with the vertices (TransformMeshToWorld, CopyMeshTransformed)
    f32* faceRadii;         // 0x20: faceCount radii of those spheres: a sphere farther than its radius
                            // plus a face's from the face's center misses the face (CollectMeshHits,
                            // CollectMeshEdgeHitsFromFaces)
};

// A node of a mesh's BSP tree (ReadFaceTree): its face, whose plane splits space, then its back
// (behind the plane, the solid side) and front children. QueryPlaneTreePoint copies nodes into a
// list of the ones a sphere cuts, whose last node is the root of the cut tree; CollectTreeNodeSpans
// walks a tree, CreateMeshPairContacts and CollectMeshHits read the faces of such a list.
struct FaceTreeNode {
    MeshFace* face;         // 0x00
    FaceTreeNode* back;     // 0x04
    FaceTreeNode* front;    // 0x08
};

// The plane of a node of a level object's face tree (MeshObject::points and the like; ReadMeshTables
// reads them, IsPointInsideFaceTree tests a point against them): its distance from the origin,
// then its normal. Such a tree's FaceTreeNode::face points at one of these, not at a MeshFace.
struct FaceTreePlane {
    f32 dist;               // 0x00
    u8 reserved[0x10 - 0x04];
    Vec4 normal;            // 0x10
};

// A mesh's BSP tree (ReadFaceTree reads it, CloneTreeNodes copies it).
struct MeshTree {
    s32 count;              // 0x00
    s32 cutNodeCapacity;    // 0x04: the second count in the stream: the room a QueryPlaneTreePoint cut of
                            // the tree can need, which the queries size their node lists by
                            // (BuildObjectPairContacts, CollectMeshHits, TestTreeSegmentHit);
                            // UpdateHazardZone also passes it as the length of the whole node
                            // list to CreateMeshPairContacts, for which BuildObjectPairContacts
                            // passes count
    FaceTreeNode* nodes;    // 0x08
};

// A pair of values read with the collision prefix: a group (s16, u16 geometry entry) or a
// face reference (s16 geometry entry, s16 mesh).
struct CollisionRefPair {
    s32 a;                  // 0x00
    s32 b;                  // 0x04
};

// One end of a contact: the body and the part of it that touches, and the part's surface kind
// (CreatePooledContact).
struct ContactEnd {
    Collider* body;              // 0x00
    Collider* part;              // 0x04
    s32 surface;                 // 0x08: the part's surface kind (CreatePooledContact); friction and bounce come from
                                 // its local copy, so the field is never read
    u8 reserved[0x10 - 0x0C];
    Vec4 point;            // 0x10: the touching point in the world: end 0's at the contact's point, end 1's
                            // depth back along the normal (CreatePooledContact); handed on with the
                            // contact's normal by CollectTouchingObjects
    Vec4 localPoint;       // 0x20: the point in the part's frame, which RefreshContactEndPoints carries
                            // into point (CreatePooledContact sets it from point)
    Vec4 velocity;         // 0x30: the velocity of the touching point on this end (NotifyContactEnds fills
                            // it with ComputeObjectMotionInFrame, then the part's
                            // contact-vertex-velocity and resolve-contact methods add to it: a deforming
                            // mesh's vertex velocities, a walker's push and
                            // heading velocity (ResolveTurningColliderGroundContact), the player's
                            // (ResolvePlayerContact)); relativeVelocity is end 0's less end 1's
};

// A span a collider query writes (CollectTreeNodeSpans collects them from a tree, MergeOverlappingSpans merges
// the overlapping ones, FindFirstFreeSpan looks for a gap between them; CollectColliderSpansInTree
// fills up to n of them, and KeepNearestFootProbeHit keeps the one with the least entry time, skipping a
// first one at 0): entry and exit points (q[0..1]), their normals (q[2..3]), the two times and a kind.
struct ColliderSpan {
    Vec4 q[4];              // 0x00
    f32 time[2];            // 0x40: entry, exit
    s32 spanKind;           // 0x48
    s32 group;              // 0x4C: the collider's group the span is in, negative for none (FadeCameraObstructingParts)
    union {
        struct {
            MeshFace* entryFace; // 0x50: the face crossed at the entry (CollectTreeNodeSpans)
            MeshFace* exitFace; // 0x54: and at the exit, which a following span must share to extend it
        };
        f32 param[2];       // 0x50: the entry and exit along the second segment of a span between two (IntersectSegmentWithCapsule)
    };
    u8 reserved[0x70 - 0x58];
};

// BodyContact::kind as this file's contact builders give it (src/game/collider_contact.cpp); the
// "sphere" kinds have their end on a sphere part's surface (RefreshContactEndPoints).
enum ContactKind {
    CONTACT_KIND_VERTEX_FACE = 1,   // a mesh vertex against a mesh face
    CONTACT_KIND_EDGE_FACE = 2,     // a mesh edge's end against a mesh face
    CONTACT_KIND_EDGE_EDGE = 3,     // two crossing mesh edges at their closest points
    CONTACT_KIND_SPHERE_VERTEX = 4, // a sphere (end 0) on a mesh vertex
    CONTACT_KIND_SPHERE_EDGE = 5,   // a sphere (end 0) on a mesh edge
    CONTACT_KIND_SPHERE_FACE = 6,   // a sphere (end 0) on a mesh face
    CONTACT_KIND_SPHERE_SPHERE = 7, // two spheres (end 1 on its surface)
    CONTACT_KIND_SWEPT_MESH = 8,    // a fast part's motion through a mesh face
    CONTACT_KIND_SWEPT_SPHERE = 9,  // a fast part's motion into a sphere (end 1 on its surface)
};

// A contact between two bodies (0xE0 bytes, the world's pool at +0x1AFC: InitWorldPools sets it
// up for 0xE0-byte records, CreatePooledContact fills one, ExtractContactsByPartMode copies one
// whole; FreePooledContactChain gives a chain of them back). Each body's table lists the contacts
// it is an end of.
struct BodyContact {
    ContactEnd end[2];      // 0x00
    Vec4 normal;            // 0x80: CollectTouchingObjects; its z, signed by the end, is how much end 0 faces up (IsTurningColliderGroundContact)
    f32 depth;              // 0x90: how far the two ends are pressed into each other; PlaceColliderClearOfContacts moves on while it is below -2
    f32 friction;           // 0x94: the surface pair's friction; set by a body's contact-value method (ComputeTurningColliderContactValue: 1.5 or 0)
    f32 bounce;             // 0x98: the surface pair's bounce; cleared with it (ComputeAgentContactValue sets a float); class 0x43's contact-value method
                            // scales it by 0.6 (ComputeTreasureChestContactValue)
    s32 kind;               // 0x9C: 8 and 9 are dropped when a part stops colliding (DropColliderContacts)
    union {
        MeshFeature featureEnd0; // 0xA0: the mesh feature end 0 touches (a vertex for kinds 1 and 10, an edge for 2 and 3);
                            // its vertex is compared with TurningCollider::probeVertex (IsTurningColliderGroundContact)
        f32 limit;          // 0xA0: for CONTACT_KIND_BOUNDED, the most it may push (ApplyColliderImpulseEvent)
    };
    MeshFeature featureEnd1; // 0xA4: the feature end 1 touches (a vertex for kind 4, an edge for 3 and 5, a face for 1, 2, 6 and 8)
    u8 featureReserved[0xB0 - 0xA8];
    Vec4 relativeVelocity; // 0xB0: the ends' relative velocity (NotifyContactEnds); its part along the normal is
                            // the solve's residual, its part across it the sliding friction works against
                            // (AddFrictionItemsAndSolve)
    f32 push;               // 0xC0: x of its item in the half-step solve, the impulse that stops it closing (SolveColliderGroupContacts); never read
    f32 impulse;            // 0xC4: x of its item in the velocity solve; the notify-contact-handlers method tells both ends' contact handlers
                            // while it is positive, then clears it (NotifyContactHandlers)
    f32 closingSpeed;       // 0xC8: the speed along the normal the velocity solve starts from (negative while closing)
    s32 groupIndex;         // 0xCC: its place in the group solve (SolveColliderGroupContacts), which picks its entry of ActiveSetItem::responses
    BodyContact* next;      // 0xD0
    u8 reserved[0xE0 - 0xD4];  // 0xD4: copied with the rest (ExtractContactsByPartMode), never read or written alone
};

// A row of a body's contact table: its contacts with one other body (CollectGroupItems,
// CollectConnectedColliders) and where its last link is kept.
struct ContactRow {
    BodyContact* head;      // 0x00
    ContactRow* next;       // 0x04
    BodyContact** link;     // 0x08
    Collider* other;        // 0x0C: the other body
};

// A body's contact table (+0x480): the world gives one to every body (TakeContactTable) and
// takes it back (ReleaseContactTable), moving it between its free and used lists (World +0x1AE4,
// +0x1AE8; UnlinkContactTable takes one out, PushContactTable puts one in).
struct BodyContactTable {
    ContactRow* head;       // 0x00
    Collider* owner;        // 0x04
    BodyContactTable* next; // 0x08: in the world's free or used list
    BodyContactTable* prev; // 0x0C
};

// A list of up to four ids (classes 0x30 and 0x34): AddSecurityDeviceAcceptedObjectId, AddSecurityDeviceExcludedObjectId,
// AddSecurityDeviceAcceptedClassId, AddSecurityDeviceExcludedClassId, AddTeleportVolumeId and AddTeleportVolumeClassId add one;
// IsObjectInAcceptLists, IsObjectExcluded and TestTeleportVolumeIgnoresContact test an object's id (MatchesObjectId) or its class (IsObjectOfKind) against them.
struct ObjectIdList {
    s32 count;              // 0x00
    s32 items[4];           // 0x04
};

// A link between an object and a 0x03 object it is attached to (+0x4B0; AddColliderAttachment adds
// one, RemoveColliderAttachment removes it): the step method calls each owner's step-attached
// method, the send-notification method tells each owner's notification handler. The owner keeps its
// links in a list of its own (class 0x1F: +0x550).
struct ColliderAttachment {
    Collider* owner;             // 0x00
    Collider* target;            // 0x04: the object whose list it is in
    ColliderAttachment* next;    // 0x08: in the target's list
    ColliderAttachment* nextOwn; // 0x0C: in the owner's list
};

// An object a part touched (+0x540; UpdateTouchingParts builds the list from the contacts, the
// world's pool takes it back with FreeTouchNodes).
struct TouchedObjectLink {
    Collider* obj;               // 0x00
    TouchedObjectLink* next;     // 0x04
};

// Class 0x03's descriptor: 0x02's slots, then twenty-four more (slot n at 0x10 + 4n), named for
// what their methods do (config/names/). Slots 58 and 60 to 66 are empty
// in 0x03; ResolveContactHandler looks for the nearest object with a contact-value, resolve-contact,
// clamp-contact-limit or contact-handler method set.
struct ColliderDescriptor : PlacedObjectDescriptor {
    void (*applyPendingImpulse)(Collider* self, s32 moved);          // 0xD0: slot 48, add the pending vectors into the velocity and spin, then the parts' (ApplyColliderPendingImpulse)
    void (*applyPendingImpulseHalfStep)(Collider* self, s32 moved);  // 0xD4: slot 49, the same over half a step (ApplyColliderPendingImpulseHalfStep)
    void (*updateBounds)(Collider* self);                            // 0xD8: slot 50, the box, center and radii of the parts (UpdateColliderBounds, UpdatePlayerBounds, ...)
    void (*stepAttached)(Collider* self, ColliderAttachment* node, f32 dt); // 0xDC: slot 51, run with the frame time for each link of what it is attached to by that object's StepCollider (ApplyLiquidToFloater; IgnoreColliderAttachmentStep does nothing)
    void (*copyMeshesInFrame)(Collider* self, void* src, s32 flag);  // 0xE0: slot 52, take src's meshes (CopyColliderMeshesInFrame)
    void (*numberParts)(Collider* self, s32* index, Collider** list); // 0xE4: slot 53 (NumberColliderParts)
    void (*computeImpulseResponse)(Collider* self, s32 flags, BodyContact* contact, s32 end, ActiveSetItem* item, ImpulseRow* rows); // 0xE8: slot 54, the rows of each part's change of velocity and spin a unit x of a solver item gives at the body's end of its contact (ComputeColliderImpulseResponse, ComputeTurningColliderImpulseResponse, ComputeSubmarineImpulseResponse; BuildContactItemRows calls it)
    void (*addParentVelocityToChildRows)(Collider* self, s32 flags, s32 count, Collider** parts, ImpulseRow* rows); // 0xEC: slot 55, add to each part's rows what its parent's motion carries along (AddParentVelocityToChildRows, which reads neither self nor flags; BuildContactItemRows calls it)
    // 0xF0: slot 56, nonzero when this object ignores other: the pair gets no contacts
    // (InitContactPairFlags clears CONTACT_PAIR_NOT_EXCLUDED when either side says so) and the
    // gathers leave other out (GatherCollidersInBox, GatherCollidersInSphere). TestCollidersIgnoreContact
    // and 11 overrides: an agent ignores its own projectiles, a defeated agent all but locked bodies.
    s32 (*ignoresContact)(Collider* self, Collider* other);
    // 0xF4: slot 57, collide this object with a part of another body (CollideColliderParts);
    // BuildObjectPairContacts hands it the part, whether to sweep fast parts (UpdateWorldContacts's
    // pass), the number of nodes the plane-tree cut found, the node list, the cut's root and the
    // contact list the new contacts join.
    s32 (*collideParts)(Collider* self, Collider* part, s32 sweep, s32 count, FaceTreeNode* nodes, FaceTreeNode* last, BodyContact** result);
    // 0xF8: slot 58, the same without sweeping, run after slot 57 when set
    // (CollideTurningColliderWithObject, CollidePlayerWithObject, CollideAgentWithObject, ...).
    s32 (*collideWithObject)(Collider* self, Collider* part, s32 count, FaceTreeNode* nodes, FaceTreeNode* last, BodyContact** result);
    ColliderContactFn addContactVertexBlendVelocity; // 0xFC: slot 59 (AddContactVertexBlendVelocity)
    ColliderContactFn computeContactValue;  // 0x100: slot 60 (ComputeTurningColliderContactValue, ComputeAgentContactValue, LatchContactObject, ...)
    ColliderContactFn resolveContact;       // 0x104: slot 61 (ResolveTurningColliderContact, ResolvePlayerContact, ...)
    // 0x108: slot 62, told of a solver item of one of its contacts (kind 9, 10, 0xC or a friction
    // pass's flags | 0x10) and the contact's end that is its own: ClampTurningColliderContactLimit
    // (class 0x06) and the player's and agents' overrides limit the item (ProcessColliderGroup,
    // the active-set solver's friction items).
    ColliderContactItemFn clampContactLimit;
    void (*collectContacts)(Collider* self); // 0x10C: slot 63, rebuild the body's contacts (CollectTurningColliderContacts, PrunePlayerContacts, ...; UpdateWorldContacts calls it through ContactPartVt)
    void (*releaseContacts)(Collider* self); // 0x110: slot 64 (ReleasePlayerContacts, ReleasePathFollowerContacts, RebuildSwitchLimitContacts; the same)
    ColliderContactFn handleContact;        // 0x114: slot 65, told of a contact by slot 67 (HandleTeleportVolumeContact)
    void (*updateBody)(Collider* self, f32 dt); // 0x118: slot 66, the update UpdateWorld runs for every updated body before its contacts, when set; 0 in all 74 classes from 0x03 down
    void (*notifyContactHandlers)(Collider* self); // 0x11C: slot 67, the post-update UpdateWorld runs for every updated body: run slot 65 of both ends of each contact the velocity solve pushed (NotifyContactHandlers)
    void (*savePreviousPosition)(Collider* self); // 0x120: slot 68, keep worldPos in previousPos (SaveColliderPreviousPosition)
    void (*capturePose)(Collider* self, void* out); // 0x124: slot 69, fill a record with the position, velocity and heading (CaptureColliderPose)
    void (*applyLiquidContact)(Collider* self, LiquidVolume* liquid, f32 dt); // 0x128: slot 70, push and steer it by the liquid volume it is in over dt (ApplyColliderLiquidContact, ApplyPlayerLiquidContact, ApplySwampSkiffLiquidContact; ApplyLiquidToFloater calls it)
    // 0x12C: slot 71, fill in the hit a contacted part deals through the contact (none for a
    // part that contains the object); 0 for none (PrepareColliderHit)
    s32 (*prepareHit)(Collider* self, BodyContact* contact, HitRequest* hit);
};

// Collider::stateBits of a body as the contact pass reads them (UpdateWorldContacts): a clear bit
// says what changed since the last pass (ClearRootObjectStateBits clears them on the root). The
// pass sets all of them again at its end.
enum ContactStateBit {
    CONTACT_STATE_CONTACTS_CURRENT = 1, // clear: the body's contacts with others are rebuilt [inference: it moved or changed shape]
    CONTACT_STATE_MOTION_CURRENT = 2,   // clear: its velocity or spin changed (SetColliderVelocity, SetColliderSpin); the ledge grab
                                        // reports a contact again unless both bodies have it
    CONTACT_STATE_PARTS_CURRENT = 4,    // clear: the body's parts release their contacts
    CONTACT_STATE_SETTLED = 7,          // all set: nothing to redo for the body
};

struct Collider : PlacedObject {
    ObjectListLink bodyLink;         // 0x2D0: kept by the copy method
    ObjectList parts;                // 0x2D8: (a body) its parts, linked at partLink (SetColliderPartListed)
    ObjectListLink partLink;         // 0x2E4: the link in the body's parts
    u8 partLinkReserved[0x2F0 - 0x2EC];
    Mat3 inertia;           // 0x2F0: the inertia tensor (the prefix; ComputeColliderInverseInertia scales it)
    Mat3 invInertia;        // 0x320: its inverse (ComputeColliderInverseInertia)
    Vec4 gravity;           // 0x350: the acceleration StepCollider adds each step to a body with no parent unless gravity is off, limited by the anchor (a property the level can load or set, and scaled by SetTurningColliderGravityScale): the world's (+0x1EE0) at set-up (InitCollider), except the player's (0, 0, -1750) (InitPlayer) and class 0x3D's zero
    f32 pushFactor;         // 0x360: 1.0 in class 0x1F
    f32 dragFactor;         // 0x364: 1.0 in class 0x1F
    f32 mass;               // 0x368: the prefix's mass
    u8 massReserved[0x370 - 0x36C];
    Vec4 previousPos;       // 0x370: worldPos kept by the save-previous-position method (SaveColliderPreviousPosition): the start of
                            // the segment a part moved along this frame (collider_contact.cpp)
    CollisionMesh mesh;     // 0x380: the collision mesh as loaded
    CollisionMesh meshCopy; // 0x3A4: the object's own (the same, or a copy of mesh)
    MeshMotion* hook;       // 0x3C8: the move method calls AdvanceColliderMeshMotion while it is set
    f32 sphereRadius;       // 0x3CC: mesh.radius at load
    f32 outerRadius;        // 0x3D0: mesh.radius at load
    f32 boundsRadius;       // 0x3D4: grown with outerRadius by a liquid volume's swing (UpdateLiquidVolumeBounds)
    u8 boundsReserved[0x3E0 - 0x3D8];
    Vec4 boundsCenter;      // 0x3E0: the center of the bounding sphere of radius boundsRadius
                            // (ExpandColliderBoundsBySphere); the sweep's plane-tree
                            // query is made at it (BuildObjectPairContacts)
    MeshTree tree;          // 0x3F0: meshCopy's tree
    s32 groupCount;         // 0x3FC
    CollisionRefPair* groups; // 0x400: groupCount of them
    s32* nodeGroups;        // 0x404
    s32 refCount;           // 0x408
    CollisionRefPair* refs; // 0x40C: the face references: for each, a draw part (a) and its strip (b) whose
                            // MeshRangeCache UpdateRangeRecord adds a range record to
    s32* faceStarts;        // 0x410: meshCopy.faceCount + 1 of them, with refs
    ObjectListLink updatedLink; // 0x414: kept by the copy method
    u8 updatedLinkReserved[0x420 - 0x41C];
    Vec4 boundsMin;        // 0x420: the low corner of its box on the sweep axes, tested against a query's (AddColliderToSweepAxes, GatherCollidersInBox)
    Vec4 boundsMax;        // 0x430: the high corner
    Vec4 linearAnchor;     // 0x440: the axis of the constraint, with linearAnchorMode, on the linear vectors
                            // (velocity, force, gravity: ConstrainColliderVector), in the parent's
                            // frame (the reparent method carries it over); set by SetColliderAnchors
    union {
        s32 linearAnchorMode;        // 0x450: a body sums up 3 and 3 in flag bit 54 (SetColliderAnchors)
        Vec4 linearAnchorModeQuad;   // 0x450: class 0x15's ComputeSubmarineImpulseResponse keeps it as one quad
    };
    Vec4 angularAnchor;    // 0x460: the same with angularAnchorMode on the angular ones (angular velocity,
                            // torque); in the parent's frame; set by SetColliderAnchors
    s32 angularAnchorMode; // 0x470
    u8 anchorReserved[0x480 - 0x474];
    BodyContactTable* contacts;   // 0x480: a body's contact table (the register and unregister methods)
    u8 contactsReserved[0x490 - 0x484];
    Vec4 pendingLinear;    // 0x490: the queued linear move (ApplySolvedImpulsesToParts adds to it):
                            // ApplyColliderPendingMove adds it to the position,
                            // ApplyColliderPendingImpulse to the velocity; taken into the attached
                            // effect's frame by ApplyHoverBlasterPendingImpulse
    Vec4 pendingAngular;   // 0x4A0: a rotation (axis times angle) ApplyColliderPendingMove applies

    ColliderAttachment* attached; // 0x4B0
    BodyContact* extraContacts; // 0x4B4: a body's contacts outside its table's rows (CollectGroupItems)
    s32 stateBits;          // 0x4B8: ContactStateBit bits; cleared by DropColliderContacts (on the body) and the copy method
    s32 solverIndex;        // 0x4BC: -1 at set-up
    s32 index;              // 0x4C0: -1 at set-up; the part's number (the number-parts method)
    u8 indexReserved[0x4D0 - 0x4C4];
    Vec4 offset;            // 0x4D0: the prefix's offset (3 f32)
    s32 partMode;           // 0x4E0: 1 in class 0x36; ExtractContactsByPartMode walks up the parents to the first set
    Collider* handler;      // 0x4E4: the nearest object (itself or above) with a contact-value, resolve-contact, clamp-contact-limit or contact-handler method (ResolveContactHandler)
    CollisionMesh mesh2;    // 0x4E8: the second mesh as loaded
    CollisionMesh mesh2Copy; // 0x50C: the object's own
    union {
        MeshTree tree2;       // 0x530: mesh2Copy's tree
        struct {
            u8 tree2Head[0x538 - 0x530];
            // 0x538: flags from bit 32 up (read as one doubleword, whose low
            // word is tree2.nodes): 32-35, 36-39, 40, 41, 42, 43, 44, 47, 48, 50 (in the
            // body's parts), 51, 52, 54 (the body: linearAnchor and angularAnchor in mode 3), 55, 56, 63
            u64 colliderFlags;
        };
    };
    TouchedObjectLink* touching;      // 0x540: the objects it touched (UpdateTouchingParts)
    u8 reserved[0x550 - 0x544];

    const ColliderDescriptor* desc03() const { return (const ColliderDescriptor*)desc; }
    Collider* root03() const { return (Collider*)root; }
};

typedef char check_Collider[sizeof(Collider) == 0x550 ? 1 : -1];

// Collider::colliderFlags from bit 32 up, as bit numbers (the code shifts by some); the masks
// below are made from them.
enum ColliderFlagBit {
    COLLIDER_FLAG_CAMERA_CLASS_SHIFT = 32,  // a 4-bit field at 32-35: the camera class (SetColliderCameraClass);
                                            // IsCameraObstacle takes class 1 as an obstacle
    COLLIDER_FLAG_LEDGE_CLASS_SHIFT = 36,   // a 4-bit field at 36-39: the ledge class (SetColliderLedgeClass);
                                            // the nearest owner with one decides, 2 refuses hanging [inference]
    COLLIDER_FLAG_SPHERE_BIT = 40,          // collides as a sphere of sphereRadius, not a mesh
                                            // (SetColliderOverrideRadius; the player while rolling)
    COLLIDER_FLAG_COPIED_BIT = 41,          // made by CopyCollider [inference]
    COLLIDER_FLAG_BODY_UNTOUCHABLE_BIT = 42, // takes part in no query, nor do its descendants' contacts
                                            // (SetColliderTreeContactsDropped; every effect owner)
    COLLIDER_FLAG_PART_UNTOUCHABLE_BIT = 43, // takes no contacts of its own; queries without a filter leave
                                            // it out (SetColliderContactsDropped; contactless colliders,
                                            // attack volumes, a dart on a barrel)
    COLLIDER_FLAG_NO_SWEEP_BIT = 44,        // its motion is not swept for fast contacts; drops its contacts
                                            // of kind 8 or 9 (SetColliderKindContactsDropped) [inference]
    COLLIDER_FLAG_ACTIVE_SWITCHED_BIT = 45, // the switched collider in play (ActivateSwitchedCollider), which
                                            // the camera follows: a jump makes it cut
    COLLIDER_FLAG_IGNORES_LOCKED_BIT = 47,  // ignores a tree-locked body (TestCollidersIgnoreContact); a part
                                            // with it skips the parts locked to their bodies
                                            // (CollideColliderParts)
    COLLIDER_FLAG_LOADED_OPTION_BIT = 48,   // a level property SetColliderFlagBit48 loads; nothing reads it
    COLLIDER_FLAG_PART_LISTED_BIT = 50,     // on its body's part list
    COLLIDER_FLAG_GRAVITY_OFF_BIT = 51,     // no gravity force (SetColliderGravityDisabled; every effect owner)
    COLLIDER_FLAG_SKIPS_TARGET_MEMO_BIT = 52, // the player's memo of places does not record a ground on it
                                            // (SetColliderSkipsTargetMemo, RecordPlayerTargetMemo)
    COLLIDER_FLAG_SWEPT_CONTACT_BIT = 53,   // a swept contact was made for it this frame
    COLLIDER_FLAG_ANCHORS_LOCKED_BIT = 54,  // both anchors ANCHOR_LOCKED: it takes its parent's motion and never floats in a liquid volume (UpdateLiquidVolume)
    COLLIDER_FLAG_TREE_LOCKED_BIT = 55,     // locked, and so are all its children: releasing its contacts
                                            // keeps its root's try count; a path follower's wheels run on it
    COLLIDER_FLAG_LOCKED_TO_BODY_BIT = 56,  // locked, and so is every parent up to the body
    COLLIDER_FLAG_SEEN_BIT = 57,            // a walk over the contact graph reached it
    COLLIDER_FLAG_MARKED_BIT = 58,          // a body a contact-graph walk collected
    COLLIDER_FLAG_IN_LIQUID_BEFORE_BIT = 59, // floated in a liquid volume before its records were rebuilt (UpdateLiquidVolume)
    COLLIDER_FLAG_IN_LIQUID_AFTER_BIT = 60, // floats in it after them
    COLLIDER_FLAG_CONTACTS_TOUCHED_BIT = 61, // UpdateWorldContacts: a body whose contacts this pass rebuilt or
                                            // released, collected at its end
    COLLIDER_FLAG_DIVE_GATHERED_BIT = 62,   // gathered by SendDiveLandingEvents, cleared before it returns
    COLLIDER_FLAG_TRACKS_TOUCHING_BIT = 63, // its script scope defines variable 6 or 7: UpdateWorld runs
                                            // UpdateTouchingParts for it
};

#define COLLIDER_FLAG_CAMERA_CLASS_MASK (0xFULL << COLLIDER_FLAG_CAMERA_CLASS_SHIFT)
#define COLLIDER_FLAG_CAMERA_CLASS_OBSTACLE (1ULL << COLLIDER_FLAG_CAMERA_CLASS_SHIFT)
#define COLLIDER_FLAG_LEDGE_CLASS_MASK (0xFULL << COLLIDER_FLAG_LEDGE_CLASS_SHIFT)
#define COLLIDER_FLAG_LEDGE_CLASS_NO_HANG (2ULL << COLLIDER_FLAG_LEDGE_CLASS_SHIFT)
#define COLLIDER_FLAG_SPHERE (1ULL << COLLIDER_FLAG_SPHERE_BIT)
#define COLLIDER_FLAG_COPIED (1ULL << COLLIDER_FLAG_COPIED_BIT)
#define COLLIDER_FLAG_BODY_UNTOUCHABLE (1ULL << COLLIDER_FLAG_BODY_UNTOUCHABLE_BIT)
#define COLLIDER_FLAG_PART_UNTOUCHABLE (1ULL << COLLIDER_FLAG_PART_UNTOUCHABLE_BIT)
#define COLLIDER_FLAG_NO_SWEEP (1ULL << COLLIDER_FLAG_NO_SWEEP_BIT)
#define COLLIDER_FLAG_ACTIVE_SWITCHED (1ULL << COLLIDER_FLAG_ACTIVE_SWITCHED_BIT)
#define COLLIDER_FLAG_IGNORES_LOCKED (1ULL << COLLIDER_FLAG_IGNORES_LOCKED_BIT)
#define COLLIDER_FLAG_LOADED_OPTION (1ULL << COLLIDER_FLAG_LOADED_OPTION_BIT)
#define COLLIDER_FLAG_PART_LISTED (1ULL << COLLIDER_FLAG_PART_LISTED_BIT)
#define COLLIDER_FLAG_GRAVITY_OFF (1ULL << COLLIDER_FLAG_GRAVITY_OFF_BIT)
#define COLLIDER_FLAG_SKIPS_TARGET_MEMO (1ULL << COLLIDER_FLAG_SKIPS_TARGET_MEMO_BIT)
#define COLLIDER_FLAG_SWEPT_CONTACT (1ULL << COLLIDER_FLAG_SWEPT_CONTACT_BIT)
#define COLLIDER_FLAG_ANCHORS_LOCKED (1ULL << COLLIDER_FLAG_ANCHORS_LOCKED_BIT)
#define COLLIDER_FLAG_TREE_LOCKED (1ULL << COLLIDER_FLAG_TREE_LOCKED_BIT)
#define COLLIDER_FLAG_LOCKED_TO_BODY (1ULL << COLLIDER_FLAG_LOCKED_TO_BODY_BIT)
#define COLLIDER_FLAG_SEEN (1ULL << COLLIDER_FLAG_SEEN_BIT)
#define COLLIDER_FLAG_MARKED (1ULL << COLLIDER_FLAG_MARKED_BIT)
#define COLLIDER_FLAG_IN_LIQUID_BEFORE (1ULL << COLLIDER_FLAG_IN_LIQUID_BEFORE_BIT)
#define COLLIDER_FLAG_IN_LIQUID_AFTER (1ULL << COLLIDER_FLAG_IN_LIQUID_AFTER_BIT)
#define COLLIDER_FLAG_CONTACTS_TOUCHED (1ULL << COLLIDER_FLAG_CONTACTS_TOUCHED_BIT)
#define COLLIDER_FLAG_DIVE_GATHERED (1ULL << COLLIDER_FLAG_DIVE_GATHERED_BIT)
#define COLLIDER_FLAG_TRACKS_TOUCHING (1ULL << COLLIDER_FLAG_TRACKS_TOUCHING_BIT)

typedef char check_ColliderSpan[sizeof(ColliderSpan) == 0x70 ? 1 : -1];
typedef char check_Desc03[sizeof(ColliderDescriptor) == 0x130 ? 1 : -1];
typedef char check_Mesh03[sizeof(CollisionMesh) == 0x24 ? 1 : -1];
typedef char check_Contact03[sizeof(BodyContact) == 0xE0 ? 1 : -1];
typedef char check_Contacts03[sizeof(BodyContactTable) == 0x10 ? 1 : -1];
typedef char check_Ids03[sizeof(ObjectIdList) == 0x14 ? 1 : -1];

#endif
