// SPDX-License-Identifier: CC0-1.0
// Collider (g_colliderClass), the parent class of every object with collision. A collider is a part of a
// body: the topmost collider above it (body()) is the body, which keeps the list of its parts and the
// contacts with other bodies. The collision data comes from the level (docs/DISC.md, "Collision").
#ifndef COLLIDER_H
#define COLLIDER_H

#include "placed_object.h"
#include "common.h"
#include "mesh_feature.h"

// The motion of a deforming collision mesh (InitColliderMeshMotion).
struct MeshMotion {
    Vec4* velocity;         // of each vertex, null for none
    Vec4* accel;            // of each vertex
    struct Tri {
        s32 i[3];
    }* tris;                // the vertices of each face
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

// The passes of a contact solve (SolveColliderGroups). UpdateWorld runs SOLVE_HALF_STEP before the
// objects' updates, moving the bodies with it, and SOLVE_DEPTH | SOLVE_VELOCITY after them. The item
// flags tell a clamp-contact-limit method what it is given.
enum ContactSolveFlag {
    SOLVE_HALF_STEP = 0x1,      // the velocities at the middle of the step
    SOLVE_VELOCITY = 0x2,       // the velocities at its end, with bounce
    SOLVE_DEPTH = 0x4,          // the bodies pushed apart
    SOLVE_ITEM_NORMAL = 0x8,    // the item is a contact's along its normal
    SOLVE_ITEM_FRICTION = 0x10, // the item is a contact's friction
};

// A method told of one of the collider's contacts, and which end of it is the collider's.
typedef void (*ColliderContactFn)(Collider* self, BodyContact* contact, s32 end);
// The same of a solver item of one of its contacts, in the pass flags (ContactSolveFlag).
typedef void (*ColliderContactItemFn)(Collider* self, s32 flags, ActiveSetItem* item, s32 end, f32 dt);

// What limits a vector.
struct VectorConstraint {
    Vec4 axis;
    s32 mode;               // an AnchorMode
};

// How a part's motion changes, for one unit of a solver item or by the solved items together.
struct ImpulseRow {
    Vec4 linear;
    Vec4 angular;
};

// A collision mesh (ReadCollisionMesh).
struct CollisionMesh {
    f32 radius;             // of its bounding sphere
    s32 vertCount;
    Vec4* verts;
    s32 faceCount;
    MeshFace* faces;
    s32 edgeCount;
    MeshEdge* edges;
    Vec4* faceCenters;      // each face's bounding sphere
    f32* faceRadii;
};

// A node of a BSP tree of solid space: the face whose plane splits it, then its child behind the plane
// (the solid side) and in front of it. A null child is a leaf. A query cuts a tree down to the nodes near
// a sphere (ClassifySphereInFaceTree): a list of copies, the cut's root last.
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

// Where a sphere lies against a face tree (ClassifySphereInFaceTree).
enum FaceTreeSide {
    FACE_TREE_INSIDE = 0,      // wholly in the solid
    FACE_TREE_OUTSIDE = 1,     // wholly outside it
    FACE_TREE_CUT = 2,         // across the surface: the nodes it cuts are written, the cut's root last
};

// The plane of a node of a level object's tree, which has no mesh (ReadVolumeTree).
struct FaceTreePlane {
    f32 dist;               // from the origin along the normal
    Vec4 normal;
};

// A mesh's BSP tree (ReadFaceTree).
struct MeshTree {
    s32 count;
    s32 cutNodeCapacity;    // the most nodes a cut of the tree can need
    FaceTreeNode* nodes;
};

// A part of the model that fades with a group when the group comes between the camera and what it looks
// at (FadeCameraObstructingParts). A group is a run of these: its first has a group number, the others a
// negative one.
struct FadeGroupPart {
    s32 group;
    s32 part;
};

// A strip of the model that covers part of a collision face, for the projectors that light it.
struct FaceStripRef {
    s32 part;
    s32 strip;
};

// The smallest z of a surface's normal that still counts as floor: a slope of about 45 degrees.
#define FLOOR_MIN_NORMAL_Z 0.7f

// One end of a contact.
struct ContactEnd {
    Collider* body;
    Collider* part;             // the part of the body that touches
    s32 surface;                // unused; the part's SurfaceKind
    Vec4 point;                 // the touching point in the world, end 1's depth back along the normal from
                                // end 0's
    Vec4 localPoint;            // and in the part's frame
    Vec4 velocity;              // of the touching point: the part's motion there, a deforming mesh's own and
                                // what the resolve-contact methods add (a walker's steps)
};

// What a span ran through (ColliderSpan::spanKind).
enum SpanKind {
    SPAN_KIND_TREE = 0,         // the solid side of a face tree (CollectFaceTreeSpans)
    SPAN_KIND_SPHERE = 1,       // a bounding sphere (CollectSphereSpans, FindSegmentSphereSpan)
    SPAN_KIND_CAPSULE = 2,      // the capsule around a swept segment (IntersectSegmentWithCapsule)
    SPAN_KIND_GRAPH_AREA = 3,   // a point graph's area (CollectSegmentSpansInPlaneTree)
    SPAN_KIND_MERGED = 4,       // overlapping spans joined into one (MergeOverlappingSpans)
};

// The part of a segment that lies inside a collider: where it enters (index 0) and where it leaves (index 1).
struct ColliderSpan {
    Vec4 point[2];
    Vec4 normal[2];             // the surface's outward normal at each point
    f32 time[2];                // each point as a fraction of the segment
    s32 spanKind;               // a SpanKind
    s32 group;                  // the camera fade group the span is in, negative for none
    union {
        struct {
            MeshFace* entryFace; // the faces crossed, null where the segment starts or ends inside
            MeshFace* exitFace;
        };
        f32 param[2];           // SPAN_KIND_CAPSULE: each point as a fraction of the capsule's segment
    };
    MeshEdge* edge;             // the mesh edge the segment is (AddMeshMeshContacts)
    s32 insideEnd;              // which end of that edge lies inside the other mesh
    ColliderSpan* next;         // in the lists GroupEdgeSpansByVertex makes
    u8 reserved[12];
};

// FindFirstColliderOnSegment's flags (collider_span.cpp).
enum NearestSpanFlag {
    NEAREST_SPAN_SKIP_START = 0x1,  // a collider the segment starts inside of counts only where it is entered again
};

// BodyContact::kind: what touches what, or a constraint made as a contact.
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
    CONTACT_KIND_ONE_SIDED = 10,    // a constraint pushing one way only (links, walls, a character's side)
    CONTACT_KIND_TWO_SIDED = 11,    // a constraint holding both ways: its solver item is an equality, in the active
                                    // list at once; a depth pass skips it unless its depth exceeds 0.1 either way
    CONTACT_KIND_BOUNDED = 12,      // a knock (KnockCollider) that pushes no more than limit, its far
                                    // end moving at the event's velocity
};

// A contact between two bodies, or of one with nothing at end 1 (CreatePooledContact).
struct BodyContact {
    ContactEnd end[2];
    Vec4 normal;                // away from end 1, the way end 0 is pushed
    f32 depth;                  // how far the ends are apart along the normal, negative when pressed together
    f32 friction;               // both start as the surface pair's; the bodies' computeContactMaterial may change them
    f32 bounce;
    s32 kind;                   // a ContactKind
    union {
        MeshFeature featureEnd0; // the mesh feature end 0 touches with (a vertex or an edge)
        f32 limit;              // CONTACT_KIND_BOUNDED: the most it may push
    };
    MeshFeature featureEnd1;    // the mesh feature it touches at end 1 (a vertex, an edge or a face)
    u8 featureReserved[8];
    Vec4 relativeVelocity;      // end 0's velocity less end 1's
    f32 push;                   // unused; the impulse of the last half-step solve
    f32 impulse;                // the impulse of the last velocity solve, until the contact handlers are told
    f32 closingSpeed;           // the speed along the normal before the velocity solve, negative while closing
    s32 groupIndex;             // its number in the solve under way
    BodyContact* next;
};

// A row of a body's contact table: its contacts with one other body.
struct ContactRow {
    BodyContact* head;
    ContactRow* next;
    BodyContact** mirrorHead;   // where the other body's row keeps the same list's head
    Collider* other;            // the other body
};

// A body's contact table (World::freeContactTables, World::usedContactTables).
struct BodyContactTable {
    ContactRow* head;
    Collider* owner;
    BodyContactTable* next;     // in the world's free or used list
    BodyContactTable* prev;
};

// A list of ids of objects or classes that a SecurityDevice or a TeleportVolume accepts or leaves out.
#define OBJECT_ID_LIST_CAPACITY 4
struct ObjectIdList {
    s32 count;
    s32 items[OBJECT_ID_LIST_CAPACITY];
};

// A collider (target) under another's influence (owner): the owner acts on it in its every step
// (stepAttached) and is told of its notifications. A liquid volume attaches what floats in it so.
struct ColliderAttachment {
    Collider* owner;
    Collider* target;
    ColliderAttachment* next;   // in the target's list (Collider::attached)
    ColliderAttachment* nextOwn; // in the owner's list
};

// A part that touches a collider (Collider::touching).
struct TouchedPartLink {
    Collider* part;
    TouchedPartLink* next;
};

// The types of the methods Collider adds.
typedef void (*ColliderFn)(Collider* self);
typedef void (*ColliderApplyPendingFn)(Collider* self, s32 parentMoved);
typedef void (*ColliderAttachmentStepFn)(Collider* self, ColliderAttachment* node, f32 dt);
typedef void (*ColliderMeshCopyFn)(Collider* self, Collider* src, s32 extraVerts);
typedef void (*ColliderPartNumberFn)(Collider* self, s32* count, Collider** parts);
typedef void (*ColliderImpulseResponseFn)(Collider* self, s32 passFlags, BodyContact* contact, s32 endIndex,
                                          ActiveSetItem* item, ImpulseRow* rows);
typedef void (*ColliderChildRowsFn)(Collider* self, s32 passFlags, s32 partCount, Collider** parts, ImpulseRow* rows);
typedef s32 (*ColliderIgnoreFn)(Collider* self, Collider* other);
typedef void (*ColliderCollidePartsFn)(Collider* self, Collider* part, s32 sweep, s32 count, FaceTreeNode* nodes,
                                       FaceTreeNode* cut, BodyContact** result);
typedef void (*ColliderCollideObjectFn)(Collider* self, Collider* part, s32 count, FaceTreeNode* nodes, FaceTreeNode* cut,
                                        BodyContact** result);
typedef void (*ColliderUpdateFn)(Collider* self, f32 dt);
typedef void (*ColliderPoseFn)(Collider* self, f32 dt, ColliderPose* out);
typedef void (*ColliderLiquidFn)(Collider* self, LiquidVolume* liquid, f32 dt);
typedef s32 (*ColliderHitFn)(Collider* self, BodyContact* contact, HitRequest* hit);

// Whether a query takes a part, asked with the context its caller gave it (GatherCollidersInBox).
typedef s32 (*ColliderFilterFn)(void* context, Collider* part);

// The methods Collider adds, in every collider's descriptor after the placed object's. A contact is
// handled by the nearest object from the part up that has the method asked for (FindContactHandler:
// computeContactMaterial, resolveContact, clampContactLimit and handleContact).
#define COLLIDER_DESCRIPTOR_SLOTS \
    ColliderApplyPendingFn applyPendingMove; /* move by the queued move and turn; parentMoved: an ancestor moved */ \
    ColliderApplyPendingFn applyPendingImpulse; /* add the queued impulses to the velocities */ \
    ColliderApplyPendingFn applyPendingImpulseHalfStep; /* the same, moving by half a step of them too */ \
    ColliderFn updateBounds;            /* recompute a body's box, bounding sphere and outer radius */ \
    ColliderAttachmentStepFn stepAttached; /* act on a collider attached to this one for a step */ \
    ColliderMeshCopyFn copyMeshesInFrame; /* become a deforming copy of another's mesh */ \
    ColliderPartNumberFn numberParts;   /* list the collider and its descendants for a solve */ \
    ColliderImpulseResponseFn computeImpulseResponse; /* what a unit impulse at a contact does to its parts */ \
    ColliderChildRowsFn addParentVelocityToChildRows; /* carry that on from each part to its children */ \
    ColliderIgnoreFn ignoresContact;    /* whether the two make no contacts and queries leave the other out */ \
    ColliderCollidePartsFn collideParts; /* add the contacts with a part of another body */ \
    ColliderCollideObjectFn collideWithObject; /* add this class's own contacts with it, null for none */ \
    ColliderContactFn addContactVertexBlendVelocity; /* add a deforming mesh's velocity to a contact's end */ \
    ColliderContactFn computeContactMaterial; /* adjust a new contact's friction and bounce */ \
    ColliderContactFn resolveContact;   /* adjust the velocity of the collider's end of a contact */ \
    ColliderContactItemFn clampContactLimit; /* limit how hard a contact may push or rub */ \
    ColliderFn collectContacts;         /* go over the contacts after they were rebuilt, adding the class's own */ \
    ColliderFn releaseContacts;         /* drop or remake the class's own contacts after a part of the body changed */ \
    ColliderContactFn handleContact;    /* react to a contact that pushed in the last velocity solve */ \
    ColliderUpdateFn updateBody;        /* unused */ \
    ColliderFn notifyContactHandlers;   /* tell the handlers of the contacts that pushed */ \
    ColliderFn savePreviousPosition;    /* keep the position for the next sweep */ \
    ColliderPoseFn capturePose;         /* write the pose the camera follows */ \
    ColliderLiquidFn applyLiquidContact; /* float in a liquid volume for a step */ \
    ColliderHitFn prepareHit;           /* fill in the hit the collider deals to what touches it; 0 for none */

// The descriptor of Collider and of the classes that add no methods to it.
struct ColliderDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
};

// Collider::stateBits of a body: what of it has not changed since the last contact pass
// (UpdateWorldContacts), which sets them all.
enum ContactStateBit {
    CONTACT_STATE_CONTACTS_CURRENT = 1, // where it is and its shape; clear, its contacts are rebuilt
    CONTACT_STATE_MOTION_CURRENT = 2,   // its velocity and spin
    CONTACT_STATE_PARTS_CURRENT = 4,    // its parts
    CONTACT_STATE_SETTLED = 7,          // all of them: nothing to redo
};

// VectorConstraint::mode: what is left of a motion.
enum AnchorMode {
    ANCHOR_FREE = 0,        // all of it
    ANCHOR_OFF_AXIS = 1,    // all but its part along the axis
    ANCHOR_ON_AXIS = 2,     // only its part along the axis
    ANCHOR_LOCKED = 3,      // none: the collider moves only with its parent
};

// Collider::partMode: what becomes of another body's contacts with the part (ExtractContactsByPartMode).
enum ColliderPartMode {
    PART_MODE_NONE = 0,     // what its nearest ancestor with a mode says
    PART_MODE_COPY = 1,     // they are solved, and a copy is handed out
    PART_MODE_KEEP = 2,     // they are solved, whatever the ancestors say
    PART_MODE_DROP = 3,     // they are freed: the part is passed through
    PART_MODE_MOVE = 4,     // they are only handed out: it is passed through, but known to be touched
};

struct Collider : PlacedObject {
    ListLink bodyLink;          // in World::bodies
    ObjectList parts;           // a body's parts, itself among them (partLink)
    ListLink partLink;          // in the body's parts
    u8 partLinkReserved[4];
    Mat3 inertia;
    Mat3 invInertia;
    Vec4 gravity;               // the acceleration a body falls with: the world's at set-up, unless the level sets it
    f32 buoyancyFactor;         // times a liquid's own, how hard it floats up: at 1 the liquid just carries it when
                                // it is wholly under, at 0 it does not float
    f32 dragFactor;             // times a liquid's own, how hard the liquid drags it
    f32 mass;
    u8 massReserved[4];
    Vec4 previousPos;           // worldPos at the last frame, where a swept motion starts
    CollisionMesh mesh;         // the collision mesh as loaded
    CollisionMesh meshCopy;     // the same in the world, or the same mesh when the object never moves
    MeshMotion* meshMotion;     // the motion of a deforming mesh's vertices, null for a rigid one
    f32 sphereRadius;           // the radius of the sphere about worldPos that holds the mesh, or of a collider that is one
    f32 outerRadius;            // a body's reach from worldPos, all its parts counted
    f32 boundsRadius;           // a body's bounding sphere, about boundsCenter
    u8 boundsReserved[8];
    Vec4 boundsCenter;
    MeshTree tree;              // meshCopy's
    s32 fadePartCount;
    FadeGroupPart* fadeParts;   // the model parts that fade when they come between the camera and its target
    s32* nodeFadeGroups;        // for each node of the tree, where its group starts in fadeParts, or negative; null
                                // when nothing fades
    s32 faceStripCount;
    FaceStripRef* faceStrips;   // the model strips on each face of the mesh, face by face
    s32* faceStarts;            // where each face's begin in faceStrips, and the end; null when there are none
    ListLink updatedLink;       // in World::updatedObjects
    u8 updatedLinkReserved[4];
    Vec4 boundsMin;             // a body's box in the world
    Vec4 boundsMax;
    VectorConstraint linearAnchor;  // what is left of a move, a velocity or a force; the axis in the parent's frame
    VectorConstraint angularAnchor; // and of a turn, a spin or a torque
    BodyContactTable* contacts; // a body's contacts with others
    u8 contactsReserved[12];
    Vec4 pendingLinear;         // the solve's result for the part, a move or a change of velocity, until it is applied
    Vec4 pendingAngular;        // the same of its rotation or spin (an axis times an angle)
    ColliderAttachment* attached; // the liquids and the like that act on it
    BodyContact* extraContacts; // a body's contacts with nothing at the other end, made by its class
    s32 stateBits;              // ContactStateBit bits
    s32 solverIndex;            // a body's number in the solve under way, -1 outside one
    s32 partIndex;              // the part's number in its body's list for the solve, -1 outside one
    u8 partIndexReserved[12];
    Vec4 offset;                // from the point a part turns about to its center of mass
    s32 partMode;               // a ColliderPartMode
    Collider* handler;          // the nearest object from it up whose class handles contacts
    CollisionMesh cameraMesh;   // the mesh the camera keeps out of, as loaded
    CollisionMesh cameraMeshCopy; // the same in the world
    union {
        MeshTree cameraTree;    // cameraMeshCopy's
        struct {
            u8 cameraTreeHead[8];
            u64 colliderFlags;  // ColliderFlagBit bits above bit 31; the low word is cameraTree.nodes
        };
    };
    TouchedPartLink* touching;  // the parts touching it, kept when its script asks (COLLIDER_FLAG_TRACKS_TOUCHING)
    u8 reserved[12];

    const ColliderDescriptor* descriptor() const { return (const ColliderDescriptor*)desc; }
    Collider* body() const { return (Collider*)root; }
};

typedef char check_Collider[sizeof(Collider) == 0x550 ? 1 : -1];

// Collider::colliderFlags, as bit numbers. "Locked" is moving only with the parent (both anchors
// ANCHOR_LOCKED); a fixed body is one all of whose parts are locked.
enum ColliderFlagBit {
    COLLIDER_FLAG_CAMERA_CLASS_SHIFT = 32,  // 4 bits: 1, an obstacle whose parts fade before the camera
    COLLIDER_FLAG_LEDGE_CLASS_SHIFT = 36,   // 4 bits: 2, Sly cannot hang from its ledges; 0, as its parent's
    COLLIDER_FLAG_SPHERE_BIT = 40,          // a sphere of sphereRadius, not a mesh (Sly while rolling)
    COLLIDER_FLAG_COPIED_BIT = 41,          // made by CopyCollider
    COLLIDER_FLAG_BODY_UNTOUCHABLE_BIT = 42, // in no query and no contact, nor are its descendants (effect systems)
    COLLIDER_FLAG_PART_UNTOUCHABLE_BIT = 43, // in no contact, and only in the queries that ask for it (liquids)
    COLLIDER_FLAG_NO_SWEEP_BIT = 44,        // its fast motions are not swept for contacts
    COLLIDER_FLAG_ACTIVE_CONTROLLABLE_BIT = 45, // what the player controls now (ActivateControllable)
    COLLIDER_FLAG_IGNORES_LOCKED_BIT = 47,  // passes through fixed bodies and locked parts
    COLLIDER_FLAG_UNUSED_BIT = 48,          // unused (SetColliderUnusedFlag)
    COLLIDER_FLAG_PART_LISTED_BIT = 50,     // on its body's part list
    COLLIDER_FLAG_GRAVITY_OFF_BIT = 51,     // free of gravity
    COLLIDER_FLAG_UNSAFE_PLACE_BIT = 52,    // no place Sly is put back at while it is his ground
    COLLIDER_FLAG_SWEPT_CONTACT_BIT = 53,   // a swept contact was made for it this frame
    COLLIDER_FLAG_ANCHORS_LOCKED_BIT = 54,  // locked
    COLLIDER_FLAG_TREE_LOCKED_BIT = 55,     // locked, and so are all its descendants
    COLLIDER_FLAG_LOCKED_TO_BODY_BIT = 56,  // locked, and so is every parent up to the body
    COLLIDER_FLAG_SEEN_BIT = 57,            // already in a group of connected bodies (SolveColliderGroups)
    COLLIDER_FLAG_MARKED_BIT = 58,          // its contacts are already gathered (CollectGroupContacts)
    COLLIDER_FLAG_IN_LIQUID_BEFORE_BIT = 59, // floated in the liquid being updated last frame
    COLLIDER_FLAG_IN_LIQUID_AFTER_BIT = 60, // floats in it this frame
    COLLIDER_FLAG_CONTACTS_TOUCHED_BIT = 61, // its contacts changed in the contact pass under way
    COLLIDER_FLAG_DIVE_GATHERED_BIT = 62,   // already told of the dive landing under way
    COLLIDER_FLAG_TRACKS_TOUCHING_BIT = 63, // its script handles the touch events (UpdateTouchingParts)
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
#define COLLIDER_FLAG_ACTIVE_CONTROLLABLE (1ULL << COLLIDER_FLAG_ACTIVE_CONTROLLABLE_BIT)
#define COLLIDER_FLAG_IGNORES_LOCKED (1ULL << COLLIDER_FLAG_IGNORES_LOCKED_BIT)
#define COLLIDER_FLAG_UNUSED (1ULL << COLLIDER_FLAG_UNUSED_BIT)
#define COLLIDER_FLAG_PART_LISTED (1ULL << COLLIDER_FLAG_PART_LISTED_BIT)
#define COLLIDER_FLAG_GRAVITY_OFF (1ULL << COLLIDER_FLAG_GRAVITY_OFF_BIT)
#define COLLIDER_FLAG_UNSAFE_PLACE (1ULL << COLLIDER_FLAG_UNSAFE_PLACE_BIT)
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
typedef char check_CollisionMesh[sizeof(CollisionMesh) == 0x24 ? 1 : -1];
typedef char check_BodyContact[sizeof(BodyContact) == 0xE0 ? 1 : -1];

// Returns which end of a contact a body is: 0 or 1.
inline s32 GetContactEndOf(const BodyContact* contact, const Collider* body)
{
    return contact->end[0].body != body;
}
typedef char check_BodyContactTable[sizeof(BodyContactTable) == 0x10 ? 1 : -1];
typedef char check_ObjectIdList[sizeof(ObjectIdList) == 0x14 ? 1 : -1];

#endif
