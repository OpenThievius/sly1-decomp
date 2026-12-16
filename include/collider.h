// SPDX-License-Identifier: CC0-1.0
// Collider (descriptor g_colliderClass, 0x550 bytes), the parent of every object with collision:
// what its load method LoadCollider reads before the common block is the collision prefix of
// docs/DISC.md ("Collision").
//
// The fields are the ones the class's own methods (src/game/collider.cpp, collider_contact.cpp,
// game_progress.cpp) and the families under it read. A Collider is a part of a body: the
// topmost Collider above it (PlacedObject::root, body()) is the body, which keeps the list of its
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
struct FaceTreePlane;
struct LiquidVolume;    // liquid_volume.h
struct ColliderPose;    // collider_pose.h
// A collider's clamp-contact-limit method (ColliderDescriptor::clampContactLimit): told of
// a solver item of one of its contacts.
typedef void (*ColliderContactItemFn)(Collider* self, s32 flags, ActiveSetItem* item, s32 end, f32 dt);
// The passes of SolveColliderGroupContacts (its flags), which a clamp-contact-limit method is told
// with what kind of item it gets. UpdateWorld runs ProcessColliderGroups twice a frame:
// SOLVE_HALF_STEP before the objects' updates (it also steps the bodies), then
// SOLVE_DEPTH | SOLVE_VELOCITY after them.
enum ContactSolveFlag {
    SOLVE_HALF_STEP = 0x1,      // the half-step integration's solve; stores each contact's push
    SOLVE_VELOCITY = 0x2,       // the velocity solve; stores each contact's impulse
    SOLVE_DEPTH = 0x4,          // the position correction of the contacts' depths
    SOLVE_ITEM_NORMAL = 0x8,    // the item handed to the contact handlers is a contact's item along its normal
    SOLVE_ITEM_FRICTION = 0x10, // the item handed to the contact handlers is a friction item
};
// A collider's contact-vertex-velocity, contact-value, resolve-contact and contact-handler methods:
// told of one of its contacts and which end is its own.
typedef void (*ColliderContactFn)(Collider* self, BodyContact* contact, s32 end);

// What a vector is constrained by: an axis, and how (0 none, 1 the part along the axis removed,
// 2 only the part along it kept, 3 zero) (ConstrainVectorByAnchor; the anchor of the path
// curves' nearest-point searches, include/path_curve.h).
struct VectorConstraint {
    Vec4 axis;
    s32 kind;
};

// A part's row of a solver item's response (one per part, Collider::index; ActiveSetItem::rows),
// as ComputeColliderImpulseResponse writes it: the change of velocity and of spin a unit x gives.
// SolveActiveSetSystem sums the parts' solved impulses in rows of the same kind.
struct ImpulseRow {
    Vec4 linear;
    Vec4 angular;
};

// A collision mesh as the loader keeps it (ReadMeshFromStream reads it, CopyMeshTransformed copies it,
// ClearRecordBody clears it): the radius of its bounding sphere, its vertices and its faces
// (0x20 bytes each), the edge records, and each face's bounding sphere.
struct CollisionMesh {
    f32 radius;
    s32 vertCount;
    Vec4* verts;
    s32 faceCount;
    MeshFace* faces;
    s32 edgeCount;          // CollectEdgeContacts
    MeshEdge* edges;        // edgeCount of them, 0x10 bytes each (two vertex indices first)
    Vec4* faceCenters;      // faceCount points, the center of each face's bounding sphere, moved
                            // with the vertices (TransformMeshToWorld, CopyMeshTransformed)
    f32* faceRadii;         // faceCount radii of those spheres: a sphere farther than its radius
                            // plus a face's from the face's center misses the face (CollectMeshHits,
                            // CollectMeshEdgeHitsFromFaces)
};

// A node of a BSP tree: its face, whose plane splits space, then its back (behind the plane, the
// solid side) and front children. A mesh's tree (ReadFaceTree) splits by its faces: QueryPlaneTreePoint
// copies nodes into a list of the ones a sphere cuts, whose last node is the root of the cut tree;
// CollectTreeNodeSpans walks a tree, CreateMeshPairContacts and CollectMeshHits read the faces of
// such a list. A level object's tree (ReadMeshTables) splits by planes alone.
struct FaceTreeNode {
    union {
        MeshFace* face;         // a mesh's tree
        FaceTreePlane* plane;   // a level object's tree
    };
    union {
        struct {
            FaceTreeNode* back;
            FaceTreeNode* front;
        };
        FaceTreeNode* children[2]; // back and front, in the order a level object's tree lists them
    };
};

// The plane of a node of a level object's face tree (MeshObject::points and the like; ReadMeshTables
// reads them, IsPointInsideFaceTree tests a point against them): its distance from the origin,
// then its normal (FaceTreeNode::plane).
struct FaceTreePlane {
    f32 dist;
    u8 reserved[12];
    Vec4 normal;
};

// A mesh's BSP tree (ReadFaceTree reads it, CloneTreeNodes copies it).
struct MeshTree {
    s32 count;
    s32 cutNodeCapacity;    // the second count in the stream: the room a QueryPlaneTreePoint cut of
                            // the tree can need, which the queries size their node lists by
                            // (BuildObjectPairContacts, CollectMeshHits, TestTreeSegmentHit);
                            // UpdateHazardZone also passes it as the length of the whole node
                            // list to CreateMeshPairContacts, for which BuildObjectPairContacts
                            // passes count
    FaceTreeNode* nodes;
};

// A pair of values read with the collision prefix: a group (s16, u16 geometry entry) or a
// face reference (s16 geometry entry, s16 mesh).
struct CollisionRefPair {
    s32 a;
    s32 b;
};

// One end of a contact: the body and the part of it that touches, and the part's surface kind
// (CreatePooledContact).
struct ContactEnd {
    Collider* body;
    Collider* part;
    s32 surface;                 // the part's surface kind (CreatePooledContact); friction and bounce come from
                                 // its local copy, so the field is never read
    u8 reserved[4];
    Vec4 point;            // the touching point in the world: end 0's at the contact's point, end 1's
                            // depth back along the normal (CreatePooledContact); handed on with the
                            // contact's normal by CollectTouchingObjects
    Vec4 localPoint;       // the point in the part's frame, which RefreshContactEndPoints carries
                            // into point (CreatePooledContact sets it from point)
    Vec4 velocity;         // the velocity of the touching point on this end (NotifyContactEnds fills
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
    Vec4 q[4];
    f32 time[2];            // entry, exit
    s32 spanKind;
    s32 group;              // the collider's group the span is in, negative for none (FadeCameraObstructingParts)
    union {
        struct {
            MeshFace* entryFace; // the face crossed at the entry (CollectTreeNodeSpans)
            MeshFace* exitFace; // and at the exit, which a following span must share to extend it
        };
        f32 param[2];       // the entry and exit along the second segment of a span between two (IntersectSegmentWithCapsule)
    };
    u8 reserved[24];
};

// BodyContact::kind: 1 to 9 as the collision tests give it (src/game/collider_contact.cpp), the
// "sphere" kinds with their end on a sphere part's surface (RefreshContactEndPoints); 10 to 12 the
// constraints other code makes with CreatePooledContact, which the group solve treats apart
// (SolveColliderGroupContacts).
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
    CONTACT_KIND_ONE_SIDED = 10,    // a constraint pushing one way only (links, walls, a turning collider's side)
    CONTACT_KIND_TWO_SIDED = 11,    // a constraint holding both ways: its solver item is an equality, in the active
                                    // list at once; a depth pass skips it unless its depth exceeds 0.1 either way
    CONTACT_KIND_BOUNDED = 12,      // a knock (ApplyColliderImpulseEvent) that pushes no more than limit, its far
                                    // end moving at the event's velocity
};

// A contact between two bodies (0xE0 bytes, the pool World::contactPool: InitWorldPools sets it
// up for 0xE0-byte records, CreatePooledContact fills one, ExtractContactsByPartMode copies one
// whole; FreePooledContactChain gives a chain of them back). Each body's table lists the contacts
// it is an end of.
struct BodyContact {
    ContactEnd end[2];
    Vec4 normal;            // CollectTouchingObjects; its z, signed by the end, is how much end 0 faces up (IsTurningColliderGroundContact)
    f32 depth;              // how far the two ends are pressed into each other; PlaceColliderClearOfContacts moves on while it is below -2
    f32 friction;           // the surface pair's friction; set by a body's contact-value method (ComputeTurningColliderContactValue: 1.5 or 0)
    f32 bounce;             // the surface pair's bounce; cleared with it (ComputeAgentContactValue sets a float); TreasureChest's contact-value method
                            // scales it by 0.6 (ComputeTreasureChestContactValue)
    s32 kind;               // 8 and 9 are dropped when a part stops colliding (DropColliderContacts)
    union {
        MeshFeature featureEnd0; // the mesh feature end 0 touches (a vertex for kinds 1 and 10, an edge for 2 and 3);
                            // its vertex is compared with TurningCollider::probeVertex (IsTurningColliderGroundContact)
        f32 limit;          // for CONTACT_KIND_BOUNDED, the most it may push (ApplyColliderImpulseEvent)
    };
    MeshFeature featureEnd1; // the feature end 1 touches (a vertex for kind 4, an edge for 3 and 5, a face for 1, 2, 6 and 8)
    u8 featureReserved[8];
    Vec4 relativeVelocity; // the ends' relative velocity (NotifyContactEnds); its part along the normal is
                            // the solve's residual, its part across it the sliding friction works against
                            // (AddFrictionItemsAndSolve)
    f32 push;               // x of its item in the half-step solve, the impulse that stops it closing (SolveColliderGroupContacts); never read
    f32 impulse;            // x of its item in the velocity solve; the notify-contact-handlers method tells both ends' contact handlers
                            // while it is positive, then clears it (NotifyContactHandlers)
    f32 closingSpeed;       // the speed along the normal the velocity solve starts from (negative while closing)
    s32 groupIndex;         // its place in the group solve (SolveColliderGroupContacts), which picks its entry of ActiveSetItem::responses
    BodyContact* next;
    u8 reserved[12];  // copied with the rest (ExtractContactsByPartMode), never read or written alone
};

// A row of a body's contact table: its contacts with one other body (CollectGroupItems,
// CollectConnectedColliders) and where its last link is kept.
struct ContactRow {
    BodyContact* head;
    ContactRow* next;
    BodyContact** link;
    Collider* other;        // the other body
};

// A body's contact table (Collider::contacts): the world gives one to every body (TakeContactTable)
// and takes it back (ReleaseContactTable), moving it between its free and used lists
// (World::freeTables, World::usedTables; UnlinkContactTable takes one out, PushContactTable puts
// one in).
struct BodyContactTable {
    ContactRow* head;
    Collider* owner;
    BodyContactTable* next; // in the world's free or used list
    BodyContactTable* prev;
};

// A list of up to four ids (SecurityDevice and TeleportVolume): AddSecurityDeviceAcceptedObjectId,
// AddSecurityDeviceExcludedObjectId, AddSecurityDeviceAcceptedClassId,
// AddSecurityDeviceExcludedClassId, AddTeleportVolumeId and AddTeleportVolumeClassId add one;
// IsObjectInAcceptLists, IsObjectExcluded and TestTeleportVolumeIgnoresContact test an object's id
// (MatchesObjectId) or its class (IsObjectOfKind) against them.
struct ObjectIdList {
    s32 count;
    s32 items[4];
};

// A link between an object and a Collider it is attached to (Collider::attached; AddColliderAttachment adds
// one, RemoveColliderAttachment removes it): the step method calls each owner's step-attached
// method, the send-notification method tells each owner's notification handler. The owner keeps its
// links in a list of its own (LiquidVolume::floaters).
struct ColliderAttachment {
    Collider* owner;
    Collider* target;            // the object whose list it is in
    ColliderAttachment* next;    // in the target's list
    ColliderAttachment* nextOwn; // in the owner's list
};

// An object a part touched (Collider::touching; UpdateTouchingParts builds the list from the contacts, the
// world's pool takes it back with FreeTouchNodes).
struct TouchedObjectLink {
    Collider* obj;
    TouchedObjectLink* next;
};

// The types of the collider's slots, each taking the object as Collider.
typedef void (*ColliderFn)(Collider* self);
typedef void (*ColliderFlagFn)(Collider* self, s32 flag);
typedef void (*ColliderAttachmentStepFn)(Collider* self, ColliderAttachment* node, f32 dt);
typedef void (*ColliderMeshCopyFn)(Collider* self, Collider* src, s32 flag);
typedef void (*ColliderPartNumberFn)(Collider* self, s32* index, Collider** list);
typedef void (*ColliderImpulseResponseFn)(Collider* self, s32 flags, BodyContact* contact, s32 end, ActiveSetItem* item, ImpulseRow* rows);
typedef void (*ColliderChildRowsFn)(Collider* self, s32 flags, s32 count, Collider** parts, ImpulseRow* rows);
typedef s32 (*ColliderIgnoreFn)(Collider* self, Collider* other);
typedef void (*ColliderCollidePartsFn)(Collider* self, Collider* part, s32 sweep, s32 count, FaceTreeNode* nodes, FaceTreeNode* last, BodyContact** result);
typedef void (*ColliderCollideObjectFn)(Collider* self, Collider* part, s32 count, FaceTreeNode* nodes, FaceTreeNode* last, BodyContact** result);
typedef void (*ColliderUpdateFn)(Collider* self, f32 dt);
typedef void (*ColliderPoseFn)(Collider* self, ColliderPose* out);
typedef void (*ColliderLiquidFn)(Collider* self, LiquidVolume* liquid, f32 dt);
typedef s32 (*ColliderHitFn)(Collider* self, BodyContact* contact, HitRequest* hit);

// The slots Collider adds, 47 to 71, named for what their methods do
// (config/names/). Slots 58 and 60 to 66 are empty in 0x03; ResolveContactHandler looks for the
// nearest object with a contact-value, resolve-contact, clamp-contact-limit or contact-handler
// method set. Every collider's descriptor lists them after the placed object slots.
#define COLLIDER_DESCRIPTOR_SLOTS \
    ColliderFlagFn applyPendingMove; /* add the pending move and turn, then tell the parts (ApplyColliderPendingMove) */ \
    ColliderFlagFn applyPendingImpulse; /* add the pending vectors into the velocity and spin, then the parts' (ApplyColliderPendingImpulse) */ \
    ColliderFlagFn applyPendingImpulseHalfStep; /* the same over half a step (ApplyColliderPendingImpulseHalfStep) */ \
    ColliderFn updateBounds;        /* the box, center and radii of the parts (UpdateColliderBounds, UpdatePlayerBounds, ...) */ \
    ColliderAttachmentStepFn stepAttached; /* run with the frame time for each link of what it is attached to by that object's StepCollider (ApplyLiquidToFloater; IgnoreColliderAttachmentStep does nothing) */ \
    ColliderMeshCopyFn copyMeshesInFrame; /* take src's meshes (CopyColliderMeshesInFrame) */ \
    ColliderPartNumberFn numberParts; /* (NumberColliderParts) */ \
    ColliderImpulseResponseFn computeImpulseResponse; /* the rows of each part's change of velocity and spin a unit x of a solver item gives at the body's end of its contact (ComputeColliderImpulseResponse, ComputeTurningColliderImpulseResponse, ComputeSubmarineImpulseResponse; BuildContactItemRows calls it) */ \
    ColliderChildRowsFn addParentVelocityToChildRows; /* add to each part's rows what its parent's motion carries along (AddParentVelocityToChildRows, which reads neither self nor flags; BuildContactItemRows calls it) */ \
    /* nonzero when this object ignores other: the pair gets no contacts */ \
    /* (InitContactPairFlags clears CONTACT_PAIR_NOT_EXCLUDED when either side says so) and the */ \
    /* gathers leave other out (GatherCollidersInBox, GatherCollidersInSphere). TestCollidersIgnoreContact */ \
    /* and 11 overrides: an agent ignores its own projectiles, a defeated agent all but locked bodies. */ \
    ColliderIgnoreFn ignoresContact; \
    /* collide this object with a part of another body (CollideColliderParts); */ \
    /* BuildObjectPairContacts hands it the part, whether to sweep fast parts (UpdateWorldContacts's */ \
    /* pass), the number of nodes the plane-tree cut found, the node list, the cut's root and the */ \
    /* contact list the new contacts join. */ \
    ColliderCollidePartsFn collideParts; \
    /* the same without sweeping, run after collideParts when set */ \
    /* (CollideTurningColliderWithObject, CollidePlayerWithObject, CollideAgentWithObject, ...). */ \
    ColliderCollideObjectFn collideWithObject; \
    ColliderContactFn addContactVertexBlendVelocity; /* (AddContactVertexBlendVelocity) */ \
    ColliderContactFn computeContactValue; /* (ComputeTurningColliderContactValue, ComputeAgentContactValue, LatchContactObject, ...) */ \
    ColliderContactFn resolveContact; /* (ResolveTurningColliderContact, ResolvePlayerContact, ...) */ \
    /* told of a solver item of one of its contacts (kind 9, 10, 0xC or a friction */ \
    /* pass's flags | 0x10) and the contact's end that is its own: ClampTurningColliderContactLimit */ \
    /* (TurningCollider) and the player's and agents' overrides limit the item (ProcessColliderGroup, */ \
    /* the active-set solver's friction items). */ \
    ColliderContactItemFn clampContactLimit; \
    ColliderFn collectContacts;     /* rebuild the body's contacts (CollectTurningColliderContacts, PrunePlayerContacts, ...; UpdateWorldContacts calls it) */ \
    ColliderFn releaseContacts;     /* (ReleasePlayerContacts, ReleasePathFollowerContacts, RebuildSwitchLimitContacts; the same) */ \
    ColliderContactFn handleContact; /* told of a contact by notifyContactHandlers (HandleTeleportVolumeContact) */ \
    ColliderUpdateFn updateBody;    /* the update UpdateWorld runs for every updated body before its contacts, when set; 0 in all 74 classes from 0x03 down */ \
    ColliderFn notifyContactHandlers; /* the post-update UpdateWorld runs for every updated body: run handleContact of both ends of each contact the velocity solve pushed (NotifyContactHandlers) */ \
    ColliderFn savePreviousPosition; /* keep worldPos in previousPos (SaveColliderPreviousPosition) */ \
    ColliderPoseFn capturePose;     /* fill a record with the position, velocity and heading (CaptureColliderPose) */ \
    ColliderLiquidFn applyLiquidContact; /* push and steer it by the liquid volume it is in over dt (ApplyColliderLiquidContact, ApplyPlayerLiquidContact, ApplySwampSkiffLiquidContact; ApplyLiquidToFloater calls it) */ \
    /* fill in the hit a contacted part deals through the contact (none for a */ \
    /* part that contains the object); 0 for none (PrepareColliderHit) */ \
    ColliderHitFn prepareHit;

// The descriptor of Collider and of the colliders with no slots of their own.
struct ColliderDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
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

// The modes of a collider's anchors (linearAnchorMode, angularAnchorMode; ConstrainVectorByAnchor):
// how a motion vector is limited against the anchor's axis.
enum AnchorMode {
    ANCHOR_FREE = 0,        // kept as it is
    ANCHOR_OFF_AXIS = 1,    // its part along the axis removed
    ANCHOR_ON_AXIS = 2,     // only its part along the axis kept
    ANCHOR_LOCKED = 3,      // zero: no motion of its own
};

// Collider::partMode: what ExtractContactsByPartMode does with a contact of the part's.
enum ColliderPartMode {
    PART_MODE_NONE = 0,     // none of its own: its nearest ancestor's with one applies
    PART_MODE_COPY = 1,     // the contact is kept and a copy of it handed out
    PART_MODE_DROP = 3,     // the contact is freed
    PART_MODE_MOVE = 4,     // the contact is taken out and handed out
};

struct Collider : PlacedObject {
    ObjectListLink bodyLink;         // kept by the copy method
    ObjectList parts;                // (a body) its parts, linked at partLink (SetColliderPartListed)
    ObjectListLink partLink;         // the link in the body's parts
    u8 partLinkReserved[4];
    Mat3 inertia;           // the inertia tensor (the prefix; ComputeColliderInverseInertia scales it)
    Mat3 invInertia;        // its inverse (ComputeColliderInverseInertia)
    Vec4 gravity;           // the acceleration StepCollider adds each step to a body with no parent unless gravity is off, limited by the anchor (a property the level can load or set, and scaled by SetTurningColliderGravityScale): the world's (World::gravity) at set-up (InitCollider), except the player's (0, 0, -1750) (InitPlayer) and CLASS_STRAIGHT_SHOT's zero
    f32 pushFactor;         // 1.0 in LiquidVolume
    f32 dragFactor;         // 1.0 in LiquidVolume
    f32 mass;               // the prefix's mass
    u8 massReserved[4];
    Vec4 previousPos;       // worldPos kept by the save-previous-position method (SaveColliderPreviousPosition): the start of
                            // the segment a part moved along this frame (collider_contact.cpp)
    CollisionMesh mesh;     // the collision mesh as loaded
    CollisionMesh meshCopy; // the object's own (the same, or a copy of mesh)
    MeshMotion* hook;       // the move method calls AdvanceColliderMeshMotion while it is set
    f32 sphereRadius;       // mesh.radius at load
    f32 outerRadius;        // mesh.radius at load
    f32 boundsRadius;       // grown with outerRadius by a liquid volume's swing (UpdateLiquidVolumeBounds)
    u8 boundsReserved[8];
    Vec4 boundsCenter;      // the center of the bounding sphere of radius boundsRadius
                            // (ExpandColliderBoundsBySphere); the sweep's plane-tree
                            // query is made at it (BuildObjectPairContacts)
    MeshTree tree;          // meshCopy's tree
    s32 groupCount;
    CollisionRefPair* groups; // groupCount of them
    s32* nodeGroups;
    s32 refCount;
    CollisionRefPair* refs; // the face references: for each, a draw part (a) and its strip (b) whose
                            // MeshRangeCache UpdateRangeRecord adds a range record to
    s32* faceStarts;        // meshCopy.faceCount + 1 of them, with refs
    ObjectListLink updatedLink; // kept by the copy method
    u8 updatedLinkReserved[4];
    Vec4 boundsMin;        // the low corner of its box on the sweep axes, tested against a query's (AddColliderToSweepAxes, GatherCollidersInBox)
    Vec4 boundsMax;        // the high corner
    Vec4 linearAnchor;     // the axis of the constraint, with linearAnchorMode, on the linear vectors
                            // (velocity, force, gravity: ConstrainColliderVector), in the parent's
                            // frame (the reparent method carries it over); set by SetColliderAnchors
    union {
        s32 linearAnchorMode;        // a body sums up 3 and 3 in flag bit 54 (SetColliderAnchors)
        Vec4 linearAnchorModeQuad;   // Submarine's ComputeSubmarineImpulseResponse keeps it as one quad
    };
    Vec4 angularAnchor;    // the same with angularAnchorMode on the angular ones (angular velocity,
                            // torque); in the parent's frame; set by SetColliderAnchors
    s32 angularAnchorMode;
    u8 anchorReserved[12];
    BodyContactTable* contacts;   // a body's contact table (the register and unregister methods)
    u8 contactsReserved[12];
    Vec4 pendingLinear;    // the queued linear move (ApplySolvedImpulsesToParts adds to it):
                            // ApplyColliderPendingMove adds it to the position,
                            // ApplyColliderPendingImpulse to the velocity; taken into the attached
                            // effect's frame by ApplyHoverBlasterPendingImpulse
    Vec4 pendingAngular;   // a rotation (axis times angle) ApplyColliderPendingMove applies

    ColliderAttachment* attached;
    BodyContact* extraContacts; // a body's contacts outside its table's rows (CollectGroupItems)
    s32 stateBits;          // ContactStateBit bits; cleared by DropColliderContacts (on the body) and the copy method
    s32 solverIndex;        // -1 at set-up
    s32 index;              // -1 at set-up; the part's number (the number-parts method)
    u8 indexReserved[12];
    Vec4 offset;            // the prefix's offset (3 f32)
    s32 partMode;           // 1 in ContactHazard; ExtractContactsByPartMode walks up the parents to the first set
    Collider* handler;      // the nearest object (itself or above) with a contact-value, resolve-contact, clamp-contact-limit or contact-handler method (ResolveContactHandler)
    CollisionMesh cameraMesh;    // the second mesh as loaded: what the camera keeps out of (its tree
                            // is what the camera's line and push-out queries test, camera.cpp)
    CollisionMesh cameraMeshCopy; // the object's own
    union {
        MeshTree cameraTree;       // cameraMeshCopy's tree
        struct {
            u8 cameraTreeHead[8];
            // flags from bit 32 up (read as one doubleword, whose low
            // word is cameraTree.nodes): 32-35, 36-39, 40, 41, 42, 43, 44, 47, 48, 50 (in the
            // body's parts), 51, 52, 54 (the body: linearAnchor and angularAnchor in mode 3), 55, 56, 63
            u64 colliderFlags;
        };
    };
    TouchedObjectLink* touching;      // the objects it touched (UpdateTouchingParts)
    u8 reserved[12];

    const ColliderDescriptor* descriptor() const { return (const ColliderDescriptor*)desc; }
    Collider* body() const { return (Collider*)root; }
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
    COLLIDER_FLAG_LOADED_OPTION_BIT = 48,   // a level property SetColliderLoadedOption loads; nothing reads it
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
typedef char check_ColliderDescriptor[sizeof(ColliderDescriptor) == 0x130 ? 1 : -1];
typedef char check_Mesh03[sizeof(CollisionMesh) == 0x24 ? 1 : -1];
typedef char check_Contact03[sizeof(BodyContact) == 0xE0 ? 1 : -1];
typedef char check_Contacts03[sizeof(BodyContactTable) == 0x10 ? 1 : -1];
typedef char check_Ids03[sizeof(ObjectIdList) == 0x14 ? 1 : -1];

#endif
