// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "asm_func.h"
#include "list_iter.h"
#include "child_group_object.h"
#include "switched_collider.h"
#include "object_message.h"
#include "vu0.h"
#include "object_event.h"
#include "globals.h"
#include "transform_object.h"
#include "attachment.h"
#include "fpu.h"
#include "hit_request.h"
#include "hit_target.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/sound_system.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "functions/collider_contact.h"
#include "functions/switched_collider.h"

#include "class_id.h"
#include "player_state.h"
#include "sound_record.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// ChildGroupObject::contactMode: which contacts set the group off (HandleChildGroupObjectContact).
enum ChildGroupContactMode {
    CHILD_GROUP_CONTACT_ANY = 0,        // any contact, at the point it touched
    CHILD_GROUP_CONTACT_NEVER = 1,      // none (a notification or a strike still does)
    CHILD_GROUP_CONTACT_PLAYER = 2,     // only the active switched collider (Sly) or its parts
};

// ChildGroupObject::poseMode: the orientation RecordChildGroupPose records when the group is hit.
enum ChildGroupPoseMode {
    CHILD_GROUP_POSE_FACE_HIT = 0,      // turned so its z axis points along the hit
    CHILD_GROUP_POSE_ALONG_VELOCITY = 1, // x along its velocity, z as close to up as it can be
    CHILD_GROUP_POSE_KEEP = 2,          // its own rotation
};

// blastTime while no blast is due: FLT_MAX, a time the clock never reaches.
#define CHILD_GROUP_NO_BLAST 3.4028235e+38f
// The notification (kind) that sets a waiting group off; path_follower.cpp's stand-in also stops on it.
#define CHILD_GROUP_NOTIFY_SET_OFF 0xA
// The most children of class 0x27 a group keeps as its members.
#define CHILD_GROUP_MAX_MEMBERS 16
// The most aim spots a group records as contacts in a frame (its entries table).
#define CHILD_GROUP_MAX_AIM_HITS 4
// SetContactPairFlags bit: the pair is in contact whatever its bounds say (world_contacts.cpp).
#define CONTACT_PAIR_FORCED 0x40
// A child group the blast reaches goes off this many seconds later.
#define CHILD_GROUP_CHAIN_DELAY 0.1f
// The push aims this high above a pushed object's position, so it lifts as it flies.
#define CHILD_GROUP_PUSH_LIFT 200.0f
// A pushed object spins at random up to this fraction of its push on each axis, once the push
// is over CHILD_GROUP_MIN_SPIN_IMPULSE.
#define CHILD_GROUP_SPIN_PER_IMPULSE 0.01f
#define CHILD_GROUP_MIN_SPIN_IMPULSE 0.0001f
// A scattered member flies forward up to this many times the launch speed.
#define CHILD_GROUP_FORWARD_LAUNCH_SCALE 2.5f
// The message the member group gets when the group blows (BlastMessage).
#define CHILD_GROUP_MESSAGE_BLAST 9
// The blast's sound when the group has no record of its own, and its ranges and volume.
#define CHILD_GROUP_DEFAULT_SOUND 0x35
#define CHILD_GROUP_DEFAULT_SOUND_OUTER 3000.0f
#define CHILD_GROUP_DEFAULT_SOUND_INNER 300.0f
#define CHILD_GROUP_DEFAULT_SOUND_VOLUME 1.0f
// The script event a group's blast triggers on it.
#define CHILD_GROUP_SCRIPT_EVENT_BLOWN 2

// The file's .data, in retail's order: class 0x3B's set-up values, then the constants of its
// assembly functions.
ChildGroupQuad g_childGroupMassRange = { 0x42480000, 0x459C4000, 0, 0 };
ChildGroupQuad g_childGroupScatterCurve = { 0x43FA0000, 0x3FE66666, 0, 0 };
ChildGroupQuad g_childGroupSpreadCurve = { 0x3F000000, 0x3E4CCCCD, 0, 0 };
ChildValueRange g_childGroupScatterRange = { 0x44160000, 0x44AF0000 };
ChildValueRange g_childGroupSpreadRange = { 0x41A00000, 0x42480000 };
f32 g_childGroupKnockbackSpeed = 600.0f;
f32 g_childGroupKnockbackLift = 800.0f;
// The two polynomials the knockback evaluates (TimePolynomial), aligned to 16 as the object's own
// polynomials at 0x5D0 and 0x5F0 are (ChildGroupQuad): retail has the 8 bytes of zeros that alignment
// leaves after the knockback's upward weight, g_childGroupKnockbackLift.
f32 g_childGroupApproachCurve[4] __attribute__((aligned(16))) = { 1.0f, -1.0f, 0.0f, 0.0f };
f32 g_childGroupDistanceCurve[4] __attribute__((aligned(16))) = { 2.0f, -1.5f, 0.0f, 0.0f };

// Slot 0, the constructor body of a child group: no blast due, blast radius 200 for both other
// objects and the player, any contact sets it off, push strength 800, objects up to 5000 heavy
// pushed, and the mass range and the scatter speed and spin curves and ranges from the globals
// (the mass range is the first half of a 16-aligned quad).
void InitChildGroupObject(ChildGroupObject* self)
{
    InitCollider(self);
    self->blastTime = CHILD_GROUP_NO_BLAST;
    self->blastRadius = 200.0f;
    self->playerBlastRadius = 200.0f;
    self->contactMode = CHILD_GROUP_CONTACT_ANY;
    self->massRange = *(ChildValueRange*)&g_childGroupMassRange;
    self->pushStrength = 800.0f;
    self->maxMass = 5000.0f;
    self->speedCurve = *(ChildGroupQuad*)&g_childGroupScatterCurve;
    self->speedRange = *(ChildValueRange*)&g_childGroupScatterRange;
    self->spinCurve = *(ChildGroupQuad*)&g_childGroupSpreadCurve;
    self->spinRange = *(ChildValueRange*)&g_childGroupSpreadRange;
    self->announceBlast = 1;
    self->selectable = 1;
    self->hitKind = HIT_KIND_KNOCKBACK;
}

// Slot 10: loads the collider from the stream, then finds or builds the member group.
void LoadChildGroupObject(ChildGroupObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
}

// Slot 9: copies the collider and gives this object its own copy (in front memory) of the
// other's blast sound record, if it has one.
void CopyChildGroupObject(ChildGroupObject* self, ChildGroupObject* other)
{
    CopyCollider(self, other);
    if (other->blastSound) self->blastSound = (SoundRecord*)CopyToFrontMemory(sizeof(SoundRecord), other->blastSound);
}

// A walk of an object list (list_iter.h), pushed on g_activeListFrames for its lifetime.
struct ChildListFrame {
    void* list; void* link; s32 offset; ChildListFrame* prev;
    ChildListFrame(ObjectList* objects) {
        link = objects;
        list = objects;
        ChildListFrame* previous = (ChildListFrame*)g_activeListFrames;
        offset = objects->offset;
        g_activeListFrames = (ListFrame*)this;
        prev = previous;
    }
    ~ChildListFrame() { g_activeListFrames = (ListFrame*)prev; }
    // The element the link points to, stepping the link on to the one inside it.
    void* Next() { void* next = *(void**)link; link = (u8*)next + offset; return next; }
};

// Slot 16, the start of a child group: starts the placed object, then keeps its children of
// class 0x27 (TimedStateObject, at most 16) as its members, resolving and starting each; a group
// that tracks aim spots gets its table of them.
void StartChildGroupObject(ChildGroupObject* self)
{
    StartPlacedObject(self);
    ChildListFrame frame(&self->children);
    for (void* child = frame.Next(); child != 0; child = frame.Next()) {
        if (IsObjectOfKind((BaseObject*)child, CLASS_TIMED_STATE_OBJECT)) {
            s32 count = self->memberCount;
            if ((u32)count < CHILD_GROUP_MAX_MEMBERS) {
                self->members[count] = (Collider*)child;
                self->memberCount = count + 1;
                ResolveAndStartObject((BaseObject*)child);
            }
        }
    }
    if (self->tracksAimSpots != 0) {
        self->entries = (ChildHitRecord*)AllocateFrontMemory(CHILD_GROUP_MAX_AIM_HITS * sizeof(ChildHitRecord));
    }
}

// Slot 13: handles the notification as a placed object does, then, when it is the set-off
// notification aimed at this group and the group is not already counting down, starts its blast
// now (HandleStandInNotification builds on it).
void HandleChildGroupNotification(ChildGroupObject* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == CHILD_GROUP_NOTIFY_SET_OFF) {
        ChildGroupObject* target = (ChildGroupObject*)msg->target;
        if (target == self && target->contactMode == CHILD_GROUP_CONTACT_ANY) {
            StartChildGroupDelay(target, 0.0f);
        }
    }
}

// Slot 17, the per-frame update: once the blast time has passed, or the group has slowed under
// its settle speed, it blows (ApplyChildGroupRepulsion); otherwise it moves as a collider and,
// when it tracks aim spots, records those it passed into.
void UpdateChildGroupObject(ChildGroupObject* self, f32 dt)
{
    // The speed test is stored as a 0 or 1 first: retail computes the flag and then branches on
    // it (testing the comparison directly branches on the FPU condition).
    s32 slow;
    if (self->blastTime <= g_gameTime || (slow = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) < self->settleSpeed)) {
        ApplyChildGroupRepulsion(self);
    } else {
        UpdateCollider(self, dt);
        if (self->tracksAimSpots != 0) {
            RefreshChildGroupObjectContacts(self);
        }
    }
}

// Rebuilds the group's table of up to 4 aim spots its last move passed into: it first stops
// forcing contact with last frame's ones, then looks through the aim spots open to projectiles
// for those whose sphere the move crossed, forces contact with each one's owner and records where
// and along which normal the move entered the sphere.
void RefreshChildGroupObjectContacts(ChildGroupObject* self)
{
    ListFrame frame;
    Vec4 spotPos;
    ColliderSpan span;

    // Forget the objects of last frame.
    for (s32 i = 0; i < self->entryCount; i++) {
        PlacedObject* hitObject = (PlacedObject*)self->entries[i].key;
        if (hitObject->root != 0) {
            SetContactPairFlags(self->world, self->contacts, ((Collider*)hitObject->root)->contacts, 0, CONTACT_PAIR_FORCED);
        }
    }
    self->entryCount = 0;
    // Aim spots open to projectiles, owned by an attached collider, whose sphere the object's
    // last move passed through.
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
        if (spot->enabled == 0) {
            continue;
        }
        if ((spot->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            continue;
        }
        PlacedObject* owner = (PlacedObject*)spot;
        while (owner != 0 && (owner->desc->flags & CLASS_FLAG_COLLIDER) == 0) {
            owner = (PlacedObject*)owner->parent;
        }
        if (owner == 0) {
            continue;
        }
        if (IsObjectAttached(owner) == 0) {
            continue;
        }
        GetObjectWorldPosition(spot, &spotPos);
        if (CollectBoundsSpans(&spotPos, &self->previousPos, &self->worldPos, spot->radius, 1, &span) == 0) {
            continue;
        }
        SetContactPairFlags(self->world, self->contacts, ((Collider*)owner->root)->contacts, CONTACT_PAIR_FORCED, 0);
        // The span's entry point and normal (its first and third vectors).
        ChildHitRecord* entry = &self->entries[self->entryCount++];
        entry->key = owner;
        u128 point = Vu0::Q(span.q[0]);
        Vu0::Q(entry->point) = point;
        u128 normal = Vu0::Q(span.q[2]);
        Vu0::StoreX(*(u32*)&entry->depth, Vu0::Dot(point, normal));
        Vu0::Q(entry->normal) = normal;
        if (self->entryCount >= CHILD_GROUP_MAX_AIM_HITS) {
            return;
        }
    }
}

// Slot 58, the slot the class tables share with the other colliders: when the group tracks aim
// spots and recorded one for the given object this frame, creates a pooled contact (a swept
// sphere) with it from the recorded point, normal and depth.
void RunKeyedChildGroupEntry(ChildGroupObject* self, void* key, void* unusedCount, void* unusedNodes, void* unusedLast, void* result)
{
    s32 i;
    if (self->tracksAimSpots) {
        for (i = 0; i < self->entryCount; i++) {
            if (self->entries[i].key == key) break;
        }
        if (i < self->entryCount) {
            ChildHitRecord* entry = &self->entries[i];
            CreatePooledContact(self, key, &entry->point, &entry->normal, entry->depth, CONTACT_KIND_SWEPT_SPHERE, 0, 0, result);
        }
    }
}

// What HandleChildGroupObjectContact is given: the two sides of a contact, 0x40 bytes each (the object at +4),
// and its normal after them (a BodyContact, collider.h).
struct ContactSide {
    u8 pad0[4];
    Collider* obj;          // 0x04
    u8 pad8[0x40 - 8];
};

struct ContactPair {
    ContactSide side[2];    // 0x00
    Vec4 normal;            // 0x80: BodyContact::normal, seen from side 0
};

// Slot 60, called for a contact of the group with another collider (the group is side `which` of
// the pair): unless it was already hit, a contact its contact mode accepts records the hit (with
// the contact's normal, turned to face the group) and starts the blast now.
void HandleChildGroupObjectContact(ChildGroupObject* self, ContactPair* pair, s32 which)
{
    Vec4 pos;
    ColliderSpan span;
    Vec4 dir;
    Vec4 negOne;

    if (self->poseRecorded != 0) {
        return;
    }
    pos = self->worldPos;
    ContactSide* side = &pair->side[1 - which];
    Collider* hitter = side->obj;
    // Mode 0 blows on any contact, at the point it touched; mode 2 only on the active switched
    // collider (Sly) or its parts; mode 1 never.
    switch (self->contactMode) {
    case CHILD_GROUP_CONTACT_NEVER:
        return;
    case CHILD_GROUP_CONTACT_PLAYER: {
        Collider* active = (Collider*)GetActiveSwitchedCollider();
        if (active == 0 || IsObjectDescendantOf(hitter, active) == 0) {
            return;
        }
        break;
    }
    case CHILD_GROUP_CONTACT_ANY:
        if (FindNearestSpanObject(0, &self->previousPos, &self->worldPos, 1, &side->obj, &span) != 0) {
            pos = *(Vec4*)&span.q[0];
        }
        break;
    default:
        return;
    }
    u128 normal;
    if (which == 0) {
        normal = Vu0::Q(pair->normal);
    } else {
        Vu0::Q(negOne) = Vu0::FromFloat(-1.0f);
        normal = Vu0::MulX(Vu0::Q(pair->normal), Vu0::Q(negOne));
    }
    Vu0::Q(dir) = normal;
    RecordChildGroupPose(self, hitter, &pos, &dir);
    StartChildGroupDelay(self, 0.0f);
}

// Handles an event for the group: after the normal handling, a handled strike records the hit
// with the event's direction (normalised, the z axis when zero) and starts the blast now.
s32 HandleChildGroupObjectEvent(ChildGroupObject* self, ObjectEvent* ev)
{
    s32 handled = HandleObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) != 0) {
        Vec4 dir;
        Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(ev->velocity), Vu0::Q(g_unitZVector));
        RecordChildGroupPose(self, 0, 0, &dir);
        StartChildGroupDelay(self, 0.0f);
    }
    return handled;
}

// The product of the turn and the object's matrix into the pose at +0x620: the matrix's rows read by
// index, each result stored to its vector local and to the matrix local, the last in the other
// order, then the matrix written through the object.
static inline void MulPoseRows(ChildGroupObject* self, const Mat3& turn, const Mat3& matrix)
{
    const u128* rows = (const u128*)&matrix;
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Mat3 pose;
    Vu0::Q(pose.r[0]) = Vu0::Q(row0) = Vu0::RotateUntied(turn, rows[0]);
    Vu0::Q(pose.r[1]) = Vu0::Q(row1) = Vu0::RotateUntied(turn, rows[1]);
    Vu0::Q(row2) = Vu0::Q(pose.r[2]) = Vu0::RotateUntied(turn, rows[2]);
    self->hitRot = pose;
}

// Records the group's state at the moment it is hit (once: it does nothing when already
// recorded), for the blast to start from: the object that hit it, the hit position (or its own),
// its velocity and spin, and an orientation chosen by its pose mode.
void RecordChildGroupPose(ChildGroupObject* self, Collider* hitter, Vec4* pos, Vec4* direction)
{
    Mat3 turn;

    if (self->poseRecorded != 0) {
        return;
    }
    self->hitter = hitter;
    self->poseRecorded = 1;
    if (pos != 0) {
        self->hitPos = *pos;
    } else {
        self->hitPos = self->worldPos;
    }
    self->hitVelocity = self->velocity;
    self->hitAngularVelocity = self->angularVelocity;
    switch (self->poseMode) {
    case CHILD_GROUP_POSE_FACE_HIT: {
        // Turn the world rotation so its z axis lies along the hit (up when none is given),
        // then express it in the frame its rotation is kept in.
        BuildShortestArcRotation(&self->worldRot.r[2], direction ? direction : (Vec4*)&g_unitZVector, &turn);
        MulPoseRows(self, turn, self->worldRot);
        LinkRecord* rec = self->linkRecord;
        void* frame = (rec != 0 && (rec->flags & LINK_FOLLOW_ROTATION) != 0) ? rec->followed : self->parent;
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &self->hitRot, &self->hitRot);
        break;
    }
    case CHILD_GROUP_POSE_ALONG_VELOCITY:
        BuildBasisFromXAndZHint(&self->hitVelocity, &g_unitZVector, &self->hitRot);
        break;
    case CHILD_GROUP_POSE_KEEP:
        self->hitRot = self->rot;
        break;
    }
}

// Sets the blast time to the game time plus delta (the group blows once that time has passed).
void StartChildGroupDelay(ChildGroupObject* self, f32 delta)
{
    self->blastTime = g_gameTime + delta;
}

// The owner-message callback of a group's knockback: pushes the object away from the group
// (from the group to it, flat and unit length, or along X when they coincide; a glider (class
// 0x3D) group's own velocity instead), by g_childGroupKnockbackSpeed along it and
// g_childGroupKnockbackLift upward, constrained by the object's parent anchor, through the
// object's slot 36; Sly is knocked back.
// The unit vector is stored through a pointer as a structure, and the first weight is read as
// the float itself: a scalar at a fixed address does not wait for a structure store at a
// varying one, so sched2 loads the weight in the store's shadow and no argument move takes
// the slot (docs/toolchain/sched1.md, "A store in each arm leaves the join block to sched2").
void ApplyChildGroupKnockback(ChildGroupObject* self, Collider* other)
{
    Vec4 away;
    Vec4 push;
    if (IsObjectOfKind(self, CLASS_CONTACT_LIST_GLIDER) != 0) {
        away = ((ContactListGlider*)self)->goalVelocity;
    } else {
        Vu0::Q(away) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
    }
    away.z = 0.0f;
    Vec4* awayPtr = &away;
    *(Vu0::Vec*)awayPtr = Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector));
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::ScalarAtValue(g_childGroupKnockbackSpeed), Vu0::Q(g_unitZVector), Vu0::ScalarAtValue(g_childGroupKnockbackLift));
    ConstrainVectorByParentAnchor(other, (VectorConstraint*)&other->linearAnchor, &push, &push, 0);
    other->desc02()->setVelocity(other, &push);
    if (IsObjectOfKind(other, CLASS_PLAYER) != 0) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// The larger of two floats.
static inline f32 MaxF(f32 first, f32 second) { return second >? first; }

// The message a ChildGroupObject's member group gets when it blows (CHILD_GROUP_MESSAGE_BLAST):
// the group, then the blast's strength (0x30, blastStrength) and radius (0x34, blastRadius).
struct BlastMessage { s32 kind; ChildGroupObject* from; u8 pad08[0x30 - 0x08]; f32 strength; f32 radius; };

// Slot 17's blast, once the group's time has come: from the state recorded when it was hit,
// it takes the colliders touching the group (or those within the larger of its two blast radii)
// and pushes each away, sets off the other groups among them, puts itself back where it was
// hit, announces the blast with its sound, scatters its members and removes itself.
void ApplyChildGroupRepulsion(ChildGroupObject* self)
{
    Collider* player;
    s32 count;
    Collider** list;
    Vec4* pos;
    Mat3* rot;
    Vec4* vel;
    Vec4* spin;
    RecordChildGroupPose(self, 0, 0, 0);
    player = (Collider*)GetActiveSwitchedCollider();
    PushBackMemoryMark();
    // Who the blast reaches: the parts in contact (and the hitter), or everything in its radius.
    if (self->contactBlast != 0) {
        CollectContactingParts(self, &count, (void***)&list);
        if (self->hitter != 0) {
            s32 i;
            for (i = 0; i < count; i++) {
                if (self->hitter == list[i])
                    break;
            }
            if (i >= count) {
                Collider** withHitter = (Collider**)AllocateBackMemory((count + 1) * sizeof(Collider*));
                withHitter[0] = self->hitter;
                CopyMemory(withHitter + 1, list, count * sizeof(Collider*));
                list = withHitter;
            }
        }
    } else {
        GatherCollidersInSphere(self->world, 0, MaxF(self->blastRadius, self->playerBlastRadius), &self->hitPos, 0, 0, &count, &list);
    }
    pos = &self->hitPos;
    rot = &self->hitRot;
    vel = &self->hitVelocity;
    spin = &self->hitAngularVelocity;
    // Push each one away (not the group's own parts, nor objects of id 1, which world.cpp's
    // wheels pass over too): other groups go off in turn 0.1 s later; a mesh the sphere does not
    // touch is left alone; Sly and the other switched colliders take a knockback hit; light
    // loose objects fly off spinning; and each gets a projectile event.
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->root == self->root)
            continue;
        if (collider->id == 1)
            continue;
        if ((collider->desc->flags & CLASS_FLAG_CHILD_GROUP) != 0 && ((ChildGroupObject*)collider)->contactMode != CHILD_GROUP_CONTACT_NEVER) {
            StartChildGroupDelay((ChildGroupObject*)collider, CHILD_GROUP_CHAIN_DELAY);
            continue;
        }
        if (self->contactBlast == 0 && collider->tree.nodes != 0) {
            u8 hits[0x30];
            if (!CollectMeshHits(pos, collider->root == player ? self->playerBlastRadius : self->blastRadius, collider->tree.count2, (FaceRef*)collider->tree.nodes, 0, &collider->meshCopy, 1, (MeshHitEntry*)hits))
                continue;
        }
        if (IsObjectOfKind(collider, CLASS_SWITCHED_COLLIDER)) {
            HitRequest msg;
            InitHitRequest(&msg, self->hitKind, self);
            msg.callback = (void (*)())ApplyChildGroupKnockback;
            ((const SwitchedColliderDescriptor*)collider->desc)->applyHit((SwitchedCollider*)collider, &msg);
            continue;
        }
        if (collider->mass < self->maxMass && collider->parent == 0) {
            // The push: along the way from the blast to a point above the object, weaker for
            // heavier objects (1 / sqrt of the mass over the lightest), for objects already
            // moving away and for objects further from the blast (the two curves, each kept
            // in 0..1), and constrained by the object's anchor.
            Vec4 dir;
            Vec4 push;
            Vec4 newVelocity;
            Vec4 spinKick;
            Vec4 newSpin;
            Vec4 offset;
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(collider->worldPos), Vu0::Q(self->hitPos));
            Vu0::Q(offset) = Vu0::Q(dir);
            dir.z += CHILD_GROUP_PUSH_LIFT;
            Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitZVector));
            f32 massScale = 1.0f / Fpu::Sqrt(ClampToRange((ValueRange*)&self->massRange, collider->mass) / *(f32*)&self->massRange.a);
            f32 approachScale = g_unitRange.Limit(((TimePolynomial*)g_childGroupApproachCurve)->Eval(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(collider->velocity), Vu0::Q(dir))) / self->pushStrength));
            f32 gap = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(offset))) - (collider->sphereRadius + self->outerRadius);
            f32 distanceScale = g_unitRange.Limit(((TimePolynomial*)g_childGroupDistanceCurve)->Eval((gap >? 0.0f) / self->blastRadius));
            f32 impulse = self->pushStrength * massScale * approachScale * distanceScale;
            Vu0::Q(push) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(impulse));
            ConstrainColliderVector(collider, &collider->linearAnchor, &push, &push, 0);
            Vu0::Q(newVelocity) = Vu0::Add(Vu0::Q(collider->velocity), Vu0::Q(push));
            ((const PlacedObjectDescriptor*)collider->desc)->setVelocity(collider, &newVelocity);
            // A random spin in proportion to the push.
            if (CHILD_GROUP_MIN_SPIN_IMPULSE < impulse) {
                f32 jitter = impulse * CHILD_GROUP_SPIN_PER_IMPULSE;
                f32 negJitter = -jitter;
                f32 spinX = RandomFloatInRange(negJitter, jitter);
                f32 spinY = RandomFloatInRange(negJitter, jitter);
                f32 spinZ = RandomFloatInRange(negJitter, jitter);
                Vu0::Q(spinKick) = Vu0::FromFloats(spinX, spinY, spinZ);
                ConstrainColliderVector(collider, &collider->angularAnchor, &spinKick, &spinKick, 0);
                Vu0::Q(newSpin) = Vu0::Add(Vu0::Q(collider->angularVelocity), Vu0::Q(spinKick));
                ((const PlacedObjectDescriptor*)collider->desc)->setSpin(collider, &newSpin);
            }
        }
        ObjectEvent ev;
        FillMemory(&ev, 0, sizeof(ev));
        ev.target = collider;
        Vu0::Q(ev.pos) = Vu0::Q(self->hitPos);
        Vu0::Q(ev.velocity) = Vu0::Q(self->velocity);
        ev.attackMask = ATTACK_KIND_PROJECTILE;
        ev.source = self;
        DeliverObjectEvent(&ev, 0, 0);
    }
    PopBackMemoryMark();
    // Put the group back where and how it was hit (its position in the frame it is kept in).
    Vec4 at;
    {
        PlacedObject* frame;
        if (self->linkRecord != 0 && ((u32)self->linkRecord->flags & LINK_FOLLOW_POSITION) != 0)
            frame = (PlacedObject*)self->linkRecord->followed;
        else
            frame = (PlacedObject*)self->parent;
        TransformPointBetweenFrames(0, frame, pos, &at);
        ((const PlacedObjectDescriptor*)self->desc)->setPosition(self, &at);
    }
    ((const PlacedObjectDescriptor*)self->desc)->setRotation(self, rot);
    ((const PlacedObjectDescriptor*)self->desc)->setVelocity(self, vel);
    ((const PlacedObjectDescriptor*)self->desc)->setSpin(self, spin);
    // Announce the blast to the member group or the world's listeners, with its sound.
    if (self->announceBlast != 0) {
        if (self->memberGroup != 0) {
            BlastMessage msg;
            msg.kind = CHILD_GROUP_MESSAGE_BLAST;
            msg.strength = self->blastStrength;
            msg.radius = self->blastRadius;
            msg.from = self;
            ((BaseObject*)self->memberGroup)->desc->receiveMessage((BaseObject*)self->memberGroup, &msg);
        } else {
            SendPointEventToWorldListener((Quad16*)&self->worldPos, self->blastRadius);
        }
        Vec4* at = &self->worldPos;
        SoundRecord* sound = self->blastSound;
        if (sound != 0)
            StartSoundEffect(sound->soundId, 0, 0, at, sound->outerRange, sound->innerRange, sound->baseVolume, 0.0f, 0.0f, 0, 0);
        else
            StartSoundEffect(CHILD_GROUP_DEFAULT_SOUND, 0, 0, at, CHILD_GROUP_DEFAULT_SOUND_OUTER, CHILD_GROUP_DEFAULT_SOUND_INNER, CHILD_GROUP_DEFAULT_SOUND_VOLUME, 0.0f, 0.0f, 0, 0);
    }
    // Scatter the members still attached to nothing (the debris): each is detached, put in its
    // timed state 1, and launched from the group at a random speed (mostly forward, in the
    // group's frame) and spin, both set by the blast radius through the group's curves.
    if (self->memberCount > 0) {
        f32 launchSpeed = ((ValueRange*)&self->speedRange)->Limit(((TimePolynomial*)&self->speedCurve)->Eval(self->blastRadius));
        f32 launchSpin = ((ValueRange*)&self->spinRange)->Limit(((TimePolynomial*)&self->spinCurve)->Eval(self->blastRadius));
        for (s32 j = 0; j < self->memberCount; j++) {
            Collider* member = self->members[j];
            if (IsObjectAttached(member))
                continue;
            f32 velX, velY, velZ;
            f32 negSpeed = -launchSpeed;
            f32 negSpin = -launchSpin;
            Vec4 launch;
            Vec4 memberSpin;
            Vec4 rotatedLaunch;
            member->desc->addToParent(member);
            member->desc->reparent(member, 0);
            SetTimedState((TimedStateObject*)member, 1);
            ((const PlacedObjectDescriptor*)member->desc)->setPosition(member, &self->worldPos);
            velX = RandomFloatInRange(0.0f, launchSpeed * CHILD_GROUP_FORWARD_LAUNCH_SCALE);
            velY = RandomFloatInRange(negSpeed, launchSpeed);
            velZ = RandomFloatInRange(negSpeed, launchSpeed);
            Vu0::Q(launch) = Vu0::FromFloats(velX, velY, velZ);
            Vu0::Q(rotatedLaunch) = Vu0::Rotate(self->worldRot, Vu0::Q(launch));
            ((const PlacedObjectDescriptor*)member->desc)->setVelocity(member, &rotatedLaunch);
            f32 spinX = RandomFloatInRange(negSpin, launchSpin);
            f32 spinY = RandomFloatInRange(negSpin, launchSpin);
            f32 spinZ = RandomFloatInRange(negSpin, launchSpin);
            Vu0::Q(memberSpin) = Vu0::FromFloats(spinX, spinY, spinZ);
            ((const PlacedObjectDescriptor*)member->desc)->setSpin(member, &memberSpin);
        }
    }
    // The group itself is gone: off the world, its script hears the event, and it is ready to be
    // hit again.
    self->desc->removeFromParent(self);
    TriggerScriptEvent(self, CHILD_GROUP_SCRIPT_EVENT_BLOWN, 0, 0);
    self->poseRecorded = 0;
    self->blastTime = CHILD_GROUP_NO_BLAST;
}

// Gives back the group's blast sound record, creating it with the defaults on first use.
s32 GetChildGroupSoundParams(ChildGroupObject* self)
{
    if (self->blastSound == 0) {
        InitSoundParams(&self->blastSound);
    }
    return (s32)self->blastSound;
}
