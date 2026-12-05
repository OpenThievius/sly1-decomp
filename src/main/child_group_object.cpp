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

extern "C" void* FillMemory(void* p, s32 value, s32 size);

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

// Constructor body of the child group: sets the defaults of its blast (never timed, radius 200 for
// both group and player, mode 0), mass range, push strength 800, maximum mass 5000, and the speed
// and spin curves and ranges from the globals.
void InitChildGroupObject(ChildGroupObject* self)
{
    InitCollider(self);
    self->blastTime = 3.4028235e+38f;
    self->blastRadius = 200.0f;
    self->playerBlastRadius = 200.0f;
    self->contactMode = 0;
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

// Loads the collider from the stream, then finds or builds the member group.
void LoadChildGroupObject(ChildGroupObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
}

// Copies the collider and, if the source has a slot record (0x24 bytes), makes a copy of it in
// front memory for this object.
void CopyChildGroupObject(ChildGroupObject* self, ChildGroupObject* other)
{
    CopyCollider(self, other);
    if (other->slot) self->slot = (void*)CopyToFrontMemory(0x24, other->slot);
}

struct ChildListFrame {
    void* base; void* cur; s32 off; ChildListFrame* prev;
    ChildListFrame(ObjectList* list) {
        cur = list;
        base = list;
        ChildListFrame* previous = (ChildListFrame*)g_activeListFrames;
        off = list->offset;
        g_activeListFrames = (ListFrame*)this;
        prev = previous;
    }
    ~ChildListFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// Start of a child group: starts the placed object and collects its children of class 0x27 (at most
// 16) into the group's array, resolving and starting each.
void StartChildGroupObject(ChildGroupObject* self)
{
    StartPlacedObject(self);
    ChildListFrame frame(&self->children);
    void* item;
    void* first = *(void**)frame.base;
    frame.cur = (u8*)first + frame.off;
    item = first;
    if (item != 0) {
        do {
            if (IsObjectOfKind((BaseObject*)item, 0x27)) {
                s32 count = self->count;
                if ((u32)count < 16) {
                    self->arr[count] = (s32)item;
                    self->count = count + 1;
                    ResolveAndStartObject((BaseObject*)item);
                }
            }
            void* link = frame.cur; s32 offset = frame.off; void* next = *(void**)link;
            frame.cur = (u8*)next + offset; item = next;
        } while (item != 0);
    }
    if (self->active != 0) {
        self->entries = (ChildHitRecord*)AllocateFrontMemory(0xC0);
    }
}

// Handles the placed-object notification, and on kind 0xA aimed at this object starts the delay
// with no offset unless a contact mode is already set.
void HandleChildGroupNotification(ChildGroupObject* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == 0xA) {
        if ((ChildGroupObject*)msg->target == self) {
            if (((ChildGroupObject*)msg->target)->contactMode == 0) {
                StartChildGroupDelay((ChildGroupObject*)msg->target, 0.0f);
            }
        }
    }
}

// Per-frame update: once the blast time has passed, or the speed has dropped under the settle
// speed, applies the repulsion from the group; otherwise moves the collider as usual and
// refreshes its contacts while it is active.
void UpdateChildGroupObject(ChildGroupObject* self, f32 dt)
{
    s32 slow;
    if (self->blastTime <= g_gameTime || (slow = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) < self->settleSpeed)) {
        ApplyChildGroupRepulsion(self);
    } else {
        UpdateCollider(self, dt);
        if (self->active != 0) {
            RefreshChildGroupObjectContacts(self);
        }
    }
}

// Rebuilds the group's list of up to 4 contacting attached objects: it first clears the contact
// flags set for the old ones, then looks through the class 75 list for objects whose bounds touch
// the group's, sets the flags again and records each one's contact point and direction.
void RefreshChildGroupObjectContacts(ChildGroupObject* self)
{
    ListFrame frame;
    Vec4 spotPos;
    ColliderSpan span;

    // Forget the objects of last frame.
    for (s32 i = 0; i < self->entryCount; i++) {
        PlacedObject* hitObject = (PlacedObject*)self->entries[i].key;
        if (hitObject->root != 0) {
            SetContactPairFlags(self->world, self->contacts, ((Collider*)hitObject->root)->contacts, 0, 0x40);
        }
    }
    self->entryCount = 0;
    // Aim spots open to projectiles whose sphere the object's last move passed through.
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
        if (spot->enabled == 0) {
            continue;
        }
        if ((spot->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            continue;
        }
        PlacedObject* owner = (PlacedObject*)spot;
        while (owner != 0 && (owner->desc->flags & 2) == 0) {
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
        SetContactPairFlags(self->world, self->contacts, ((Collider*)owner->root)->contacts, 0x40, 0);
        ChildHitRecord* entry = &self->entries[self->entryCount++];
        entry->key = owner;
        u128 point = Vu0::Q(span.q[0]);
        Vu0::Q(entry->v[0]) = point;
        u128 dir = Vu0::Q(span.q[2]);
        Vu0::StoreX(*(u32*)&entry->value, Vu0::Dot(point, dir));
        Vu0::Q(entry->v[1]) = dir;
        if (self->entryCount >= 4) {
            return;
        }
    }
}

// Looks up the entry with the given key among the object's entries and, if found and the object
// is active, creates a pooled contact for it (kind 9) carrying that entry's data and value; this
// is the slot the class tables share with the other colliders.
void RunKeyedChildGroupEntry(ChildGroupObject* self, void* key, void* unusedCount, void* unusedNodes, void* unusedLast, void* result)
{
    s32 i;
    if (self->active) {
        for (i = 0; i < self->entryCount; i++) {
            if (self->entries[i].key == key) break;
        }
        if (i < self->entryCount) {
            ChildHitRecord* entry = &self->entries[i];
            CreatePooledContact(self, key, entry, &entry->data, entry->value, 9, 0, 0, result);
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

// Called for a contact of the group with another collider (side which of the pair); unless a pose
// is already recorded, it works from the group's contact mode (mode 1 ignores it) and the span of
// the contact to record the hit.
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
    // Mode 0 explodes on any contact, at the point it touched; mode 2 only on the active
    // switched collider (Sly) or its parts; mode 1 never.
    switch (self->contactMode) {
    case 1:
        return;
    case 2: {
        Collider* other = (Collider*)GetActiveSwitchedCollider();
        if (other == 0) {
            return;
        }
        if (IsObjectDescendantOf(hitter, other) != 0) {
            break;
        }
        return;
    }
    case 0:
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

// Handles an event for the group: after the normal handling, a handled event with flag 0x10 records
// the hit pose with the event's direction (normalised, z axis when zero) and starts the group's
// delay at 0.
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

// Records the group's pose at the moment it is hit (once: it does nothing when already recorded):
// the object that hit it, the hit position (or its own), its velocity and spin, and the hit
// direction, which is stored as the group's frame.
void RecordChildGroupPose(ChildGroupObject* self, Collider* hitter, Vec4* pos, Vec4* direction)
{
    Mat3 turn;

    if ((self->poseRecorded) != 0) {
        return;
    }
    (self->hitter) = hitter;
    (self->poseRecorded) = 1;
    if (pos != 0) {
        (self->hitPos) = *pos;
    } else {
        (self->hitPos) = self->worldPos;
    }
    (self->hitVelocity) = self->velocity;
    (self->hitAngularVelocity) = self->angularVelocity;
    switch ((self->poseMode)) {
    case 0: {
        BuildShortestArcRotation(&self->worldRot.r[2], direction ? direction : (Vec4*)&g_unitZVector, &turn);
        MulPoseRows(self, turn, self->worldRot);
        LinkRecord* rec = self->linkRecord;
        void* frame;
        if (rec != 0) {
            if ((rec->flags & 8) != 0) {
                frame = rec->followed;
            } else {
                frame = self->parent;
            }
        } else {
            frame = self->parent;
        }
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &self->hitRot, &self->hitRot);
        break;
    }
    case 1:
        BuildBasisFromXAndZHint(&self->hitVelocity, &g_unitZVector, &self->hitRot);
        break;
    case 2:
        (self->hitRot) = self->rot;
        break;
    }
}

// Sets the blast time to the game time plus delta (the group reacts once that time has passed).
void StartChildGroupDelay(ChildGroupObject* self, f32 delta)
{
    self->blastTime = g_gameTime + delta;
}

// The owner-message callback of a group's knockback: pushes the object away from the group
// (from the group to it, flat and unit length, or along X when they coincide; a kind-0x3D
// group's own direction at 0x700 instead), by g_childGroupKnockbackSpeed along it and g_childGroupKnockbackLift upward,
// constrained by the object's parent anchor, through the object's slot 36; a kind-7 object is
// put in state 0x2B.
// The unit vector is stored through a pointer as a structure, and the first weight is read as
// the float itself: a scalar at a fixed address does not wait for a structure store at a
// varying one, so sched2 loads the weight in the store's shadow and no argument move takes
// the slot (docs/toolchain/sched1.md, "A store in each arm leaves the join block to sched2").
void ApplyChildGroupKnockback(ChildGroupObject* self, Collider* other)
{
    Vec4 away;
    Vec4 push;
    if (IsObjectOfKind(self, 0x3D) != 0) {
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
    if (IsObjectOfKind(other, 7) != 0) {
        SetPlayerState((Player*)other, 4, 0x2B);
    }
}

// The larger of two floats.
static inline f32 MaxF(f32 first, f32 second) { return second >? first; }

// The message a ChildGroupObject's member gets (kind 9): the object, then the blast's strength
// (0x30, blastStrength) and radius (0x34, blastRadius).
struct BlastMessage { s32 kind; ChildGroupObject* from; u8 pad08[0x30 - 0x08]; f32 strength; f32 radius; };
// The sound slot at +0x680.
struct BlastSound { s32 id; f32 outerRange; f32 innerRange; f32 baseVolume; };

// Applies the group's blast: from the pose recorded when it was hit, it takes the colliders
// touching the group (or those within the larger of its blast and player blast radius) and pushes
// each away, using the group's push strength, mass limits and its speed and spin curves.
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
                Collider** nl = (Collider**)AllocateBackMemory((count + 1) * 4);
                nl[0] = self->hitter;
                CopyMemory(nl + 1, list, count * 4);
                list = nl;
            }
        }
    } else {
        GatherCollidersInSphere(self->world, 0, MaxF(self->blastRadius, self->playerBlastRadius), &self->hitPos, 0, 0, &count, &list);
    }
    pos = &self->hitPos;
    rot = &self->hitRot;
    vel = &self->hitVelocity;
    spin = &self->hitAngularVelocity;
    // Push each one away: Sly and the other switched colliders take a knockback hit, other
    // groups go off in turn 0.1 s later, light loose objects fly off spinning, and each gets
    // a projectile event.
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->root == self->root)
            continue;
        if (collider->id == 1)
            continue;
        if ((collider->desc->flags & 0x20) != 0 && ((ChildGroupObject*)collider)->contactMode != 1) {
            StartChildGroupDelay((ChildGroupObject*)collider, 0.1f);
            continue;
        }
        if (self->contactBlast == 0 && collider->tree.nodes != 0) {
            u8 hits[0x30];
            if (!CollectMeshHits(pos, collider->root == player ? self->playerBlastRadius : self->blastRadius, collider->tree.count2, (FaceRef*)collider->tree.nodes, 0, &collider->meshCopy, 1, (MeshHitEntry*)hits))
                continue;
        }
        if (IsObjectOfKind(collider, 5)) {
            HitRequest msg;
            InitHitRequest(&msg, self->hitKind, self);
            msg.callback = (void (*)())ApplyChildGroupKnockback;
            ((const SwitchedColliderDescriptor*)collider->desc)->applyHit((SwitchedCollider*)collider, &msg);
            continue;
        }
        if (collider->mass < self->maxMass && collider->parent == 0) {
            Vec4 dir;
            Vec4 imp;
            Vec4 newVelocity;
            Vec4 spinKick;
            Vec4 newSpin;
            Vec4 off;
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(collider->worldPos), Vu0::Q(self->hitPos));
            Vu0::Q(off) = Vu0::Q(dir);
            dir.z += 200.0f;
            Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitZVector));
            f32 massScale = 1.0f / Fpu::Sqrt(ClampToRange((ValueRange*)&self->massRange, collider->mass) / *(f32*)&self->massRange.a);
            f32 sv = g_unitRange.Limit(((TimePolynomial*)g_childGroupApproachCurve)->Eval(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(collider->velocity), Vu0::Q(dir))) / self->pushStrength));
            f32 gap = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(off))) - (collider->sphereRadius + self->outerRadius);
            f32 sd = g_unitRange.Limit(((TimePolynomial*)g_childGroupDistanceCurve)->Eval((gap >? 0.0f) / self->blastRadius));
            f32 impulse = self->pushStrength * massScale * sv * sd;
            Vu0::Q(imp) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(impulse));
            ConstrainColliderVector(collider, &collider->linearAnchor, &imp, &imp, 0);
            Vu0::Q(newVelocity) = Vu0::Add(Vu0::Q(collider->velocity), Vu0::Q(imp));
            ((const PlacedObjectDescriptor*)collider->desc)->setVelocity(collider, &newVelocity);
            if (0.0001f < impulse) {
                f32 jitter = impulse * 0.01f;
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
    // Put the group back where and how it was hit.
    Vec4 at;
    {
        PlacedObject* frame;
        if (self->linkRecord != 0 && ((u32)self->linkRecord->flags & 4) != 0)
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
        Vec4* at;
        if (self->memberGroup != 0) {
            BlastMessage msg;
            msg.kind = 9;
            msg.strength = self->blastStrength;
            msg.radius = self->blastRadius;
            msg.from = self;
            ((BaseObject*)self->memberGroup)->desc->receiveMessage((BaseObject*)self->memberGroup, &msg);
            at = &self->worldPos;
        } else {
            SendPointEventToWorldListener((Quad16*)&self->worldPos, self->blastRadius);
            at = &self->worldPos;
        }
        BlastSound* snd = (BlastSound*)self->slot;
        if (snd != 0)
            StartSoundEffect(snd->id, 0, 0, at, snd->outerRange, snd->innerRange, snd->baseVolume, 0.0f, 0.0f, 0, 0);
        else
            StartSoundEffect(0x35, 0, 0, at, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    // Scatter the detached members (debris) at random speeds and spins set by the radius.
    if (self->count > 0) {
        f32 launchSpeed = ((ValueRange*)&self->speedRange)->Limit(((TimePolynomial*)&self->speedCurve)->Eval(self->blastRadius));
        f32 launchSpin = ((ValueRange*)&self->spinRange)->Limit(((TimePolynomial*)&self->spinCurve)->Eval(self->blastRadius));
        for (s32 j = 0; j < self->count; j++) {
            Collider* member = (Collider*)self->arr[j];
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
            velX = RandomFloatInRange(0.0f, launchSpeed * 2.5f);
            velY = RandomFloatInRange(negSpeed, launchSpeed);
            velZ = RandomFloatInRange(negSpeed, launchSpeed);
            Vu0::Q(launch) = Vu0::FromFloats(velX, velY, velZ);
            Vu0::Q(rotatedLaunch) = Vu0::Rotate(self->worldRot, Vu0::Q(launch));
            ((const PlacedObjectDescriptor*)member->desc)->setVelocity(member, &rotatedLaunch);
            f32 sx = RandomFloatInRange(negSpin, launchSpin);
            f32 sy = RandomFloatInRange(negSpin, launchSpin);
            f32 sz = RandomFloatInRange(negSpin, launchSpin);
            Vu0::Q(memberSpin) = Vu0::FromFloats(sx, sy, sz);
            ((const PlacedObjectDescriptor*)member->desc)->setSpin(member, &memberSpin);
        }
    }
    // The group itself is gone; its script hears event 2.
    self->desc->removeFromParent(self);
    TriggerScriptEvent(self, 2, 0, 0);
    self->poseRecorded = 0;
    self->blastTime = 3.4028235e+38f;
}

// Gives back the object's sound parameters record, creating and initialising it on first use.
s32 GetChildGroupSoundParams(ChildGroupObject* self)
{
    if (self->slot == 0) {
        InitSoundParams((SoundRecord**)&self->slot);
    }
    return (s32)self->slot;
}
