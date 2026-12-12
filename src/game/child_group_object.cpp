// SPDX-License-Identifier: CC0-1.0
// The explosive (class 0x3B): an object that, once hit, touched or told to, waits for its blast
// time and blows: it pushes away or knocks back the colliders around it, sets off the other
// explosives it reaches, announces the blast with its sound and scatters its debris. Its subclasses
// are the contact-list objects (0x3C to 0x3E) a pool or a target follower launches and the Mine
// power-up's explosive hat (0x3F).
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
#include "treasure_chest.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/sound_system.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "functions/collider_contact.h"
#include "functions/switched_collider.h"

#include "class_id.h"
#include "player_state.h"
#include "sound_record.h"
#include "math_constants.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// Explosive::contactMode: which contacts set the explosive off (HandleExplosiveContact).
enum ExplosiveContactMode {
    EXPLOSIVE_CONTACT_ANY = 0,        // any contact, at the point it touched
    EXPLOSIVE_CONTACT_NEVER = 1,      // none (a notification or a strike still does)
    EXPLOSIVE_CONTACT_PLAYER = 2,     // only the active switched collider (Sly) or its parts
};

// Explosive::poseMode: the orientation RecordExplosiveHitPose records when the explosive is hit.
enum ExplosivePoseMode {
    EXPLOSIVE_POSE_FACE_HIT = 0,      // turned so its z axis points along the hit
    EXPLOSIVE_POSE_ALONG_VELOCITY = 1, // x along its velocity, z as close to up as it can be
    EXPLOSIVE_POSE_KEEP = 2,          // its own rotation
};

// blastTime while no blast is due: FLT_MAX, a time the clock never reaches.
#define EXPLOSIVE_NO_BLAST F32_MAX
// The most children of class 0x27 an explosive keeps as its debris.
#define EXPLOSIVE_MAX_DEBRIS 16
// The most aim spots an explosive records as contacts in a frame (aimSpotHits).
#define EXPLOSIVE_MAX_AIM_HITS 4
// An explosive the blast reaches goes off this many seconds later.
#define EXPLOSIVE_CHAIN_DELAY 0.1f
// The push aims this high above a pushed object's position, so it lifts as it flies.
#define EXPLOSIVE_PUSH_LIFT 200.0f
// A pushed object spins at random up to this fraction of its push on each axis, once the push
// is over EXPLOSIVE_MIN_SPIN_IMPULSE.
#define EXPLOSIVE_SPIN_PER_IMPULSE 0.01f
#define EXPLOSIVE_MIN_SPIN_IMPULSE 0.0001f
// A scattered piece of debris flies forward up to this many times the launch speed.
#define EXPLOSIVE_FORWARD_LAUNCH_SCALE 2.5f
// The message the member group gets when the explosive blows (BlastMessage).
#define EXPLOSIVE_MESSAGE_BLAST 9
// The blast's sound when the explosive has no record of its own, and its ranges and volume.
#define EXPLOSIVE_DEFAULT_SOUND 0x35
#define EXPLOSIVE_DEFAULT_SOUND_OUTER 3000.0f
#define EXPLOSIVE_DEFAULT_SOUND_INNER 300.0f
#define EXPLOSIVE_DEFAULT_SOUND_VOLUME 1.0f

// The file's .data: class 0x3B's set-up values, then the constants of its blast.
ValueRange g_explosiveMassRange __attribute__((aligned(16))) = { 50.0f, 5000.0f };
ExplosiveCurve g_explosiveScatterSpeedCurve = { { 500.0f, 1.8f, 0.0f }, 0.0f };
ExplosiveCurve g_explosiveScatterSpinCurve = { { 0.5f, 0.2f, 0.0f }, 0.0f };
ValueRange g_explosiveScatterSpeedRange = { 600.0f, 1400.0f };
ValueRange g_explosiveScatterSpinRange = { 20.0f, 50.0f };
f32 g_explosiveKnockbackSpeed = 600.0f;
f32 g_explosiveKnockbackLift = 800.0f;
// The two curves the push evaluates: of an object's speed away from the blast, and of its distance
// from it.
ExplosiveCurve g_explosiveApproachCurve = { { 1.0f, -1.0f, 0.0f }, 0.0f };
ExplosiveCurve g_explosiveDistanceCurve = { { 2.0f, -1.5f, 0.0f }, 0.0f };

// Slot 0, the constructor body of an explosive: no blast due, blast radius 200 for both other
// objects and the player, any contact sets it off, push strength 800, objects up to 5000 heavy
// pushed, and the mass range and the scatter speed and spin curves and ranges from the globals
// (the mass range is the first half of a 16-aligned quad).
void InitExplosive(Explosive* self)
{
    InitCollider(self);
    self->blastTime = EXPLOSIVE_NO_BLAST;
    self->blastRadius = 200.0f;
    self->playerBlastRadius = 200.0f;
    self->contactMode = EXPLOSIVE_CONTACT_ANY;
    self->massRange = g_explosiveMassRange;
    self->pushStrength = 800.0f;
    self->maxMass = 5000.0f;
    self->speedCurve = g_explosiveScatterSpeedCurve;
    self->speedRange = g_explosiveScatterSpeedRange;
    self->spinCurve = g_explosiveScatterSpinCurve;
    self->spinRange = g_explosiveScatterSpinRange;
    self->announceBlast = 1;
    self->selectable = 1;
    self->hitKind = HIT_KIND_KNOCKBACK;
}

// Slot 10: loads the collider from the stream, then finds or builds the member group.
void LoadExplosive(Explosive* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
}

// Slot 9: copies the collider and gives this object its own copy (in front memory) of the
// other's blast sound record, if it has one.
void CopyExplosive(Explosive* self, Explosive* other)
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

// Slot 16, the start of an explosive: starts the placed object, then keeps its children of class
// 0x27 (TimedStateObject, at most 16) as its debris, resolving and starting each; an explosive that
// tracks aim spots gets its table of them.
void StartExplosive(Explosive* self)
{
    StartPlacedObject(self);
    ChildListFrame frame(&self->children);
    for (void* child = frame.Next(); child != 0; child = frame.Next()) {
        if (IsObjectOfKind((BaseObject*)child, CLASS_TIMED_STATE)) {
            s32 count = self->debrisCount;
            if ((u32)count < EXPLOSIVE_MAX_DEBRIS) {
                self->debris[count] = (Collider*)child;
                self->debrisCount = count + 1;
                StartAndDetachObject((BaseObject*)child);
            }
        }
    }
    if (self->tracksAimSpots != 0) {
        self->aimSpotHits = (ExplosiveAimSpotHit*)AllocateFrontMemory(EXPLOSIVE_MAX_AIM_HITS * sizeof(ExplosiveAimSpotHit));
    }
}

// Slot 13: handles the notification as a placed object does, then, when the explosive floated into
// a liquid volume (OBJECT_NOTIFY_CONTACT_BEGAN, UpdateLiquidVolume's notice naming it) while its
// contact mode is EXPLOSIVE_CONTACT_ANY, starts its blast now (HandleExplosiveHatNotification builds
// on it: the hat also stops drifting).
void HandleExplosiveNotification(Explosive* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN) {
        Explosive* target = (Explosive*)msg->target;
        if (target == self && target->contactMode == EXPLOSIVE_CONTACT_ANY) {
            StartExplosiveCountdown(target, 0.0f);
        }
    }
}

// Slot 17, the per-frame update: once the blast time has passed, or the explosive has slowed under
// its settle speed, it blows (DetonateExplosive); otherwise it moves as a collider and,
// when it tracks aim spots, records those it passed into.
void UpdateExplosive(Explosive* self, f32 dt)
{
    s32 slow;
    if (self->blastTime <= g_gameTime || (slow = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) < self->settleSpeed)) {
        DetonateExplosive(self);
    } else {
        UpdateCollider(self, dt);
        if (self->tracksAimSpots != 0) {
            RecordExplosiveAimSpotHits(self);
        }
    }
}

// Rebuilds the explosive's table of up to 4 aim spots its last move passed into: it first stops
// forcing contact with last frame's ones, then looks through the aim spots open to projectiles
// for those whose sphere the move crossed, forces contact with each one's owner and records where
// and along which normal the move entered the sphere.
void RecordExplosiveAimSpotHits(Explosive* self)
{
    ListFrame frame;
    Vec4 spotPos;
    ColliderSpan span;

    // Forget the objects of last frame.
    for (s32 i = 0; i < self->aimSpotHitCount; i++) {
        PlacedObject* hitObject = self->aimSpotHits[i].key;
        if (hitObject->root != 0) {
            SetContactPairFlags(self->world, self->contacts, ((Collider*)hitObject->root)->contacts, 0, CONTACT_PAIR_FORCED);
        }
    }
    self->aimSpotHitCount = 0;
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
        ExplosiveAimSpotHit* entry = &self->aimSpotHits[self->aimSpotHitCount++];
        entry->key = owner;
        u128 point = Vu0::Q(span.q[0]);
        Vu0::Q(entry->point) = point;
        u128 normal = Vu0::Q(span.q[2]);
        Vu0::StoreX(entry->depth, Vu0::Dot(point, normal));
        Vu0::Q(entry->normal) = normal;
        if (self->aimSpotHitCount >= EXPLOSIVE_MAX_AIM_HITS) {
            return;
        }
    }
}

// Slot 58, the slot the class tables share with the other colliders: when the explosive tracks aim
// spots and recorded one for the given object this frame, creates a pooled contact (a swept
// sphere) with it from the recorded point, normal and depth.
void AddExplosiveAimSpotContact(Explosive* self, void* key, void* unusedCount, void* unusedNodes, void* unusedLast, BodyContact** result)
{
    s32 i;
    if (self->tracksAimSpots) {
        for (i = 0; i < self->aimSpotHitCount; i++) {
            if (self->aimSpotHits[i].key == key) break;
        }
        if (i < self->aimSpotHitCount) {
            ExplosiveAimSpotHit* entry = &self->aimSpotHits[i];
            CreatePooledContact(self, (Collider*)key, &entry->point, &entry->normal, entry->depth, CONTACT_KIND_SWEPT_SPHERE, 0, 0, result);
        }
    }
}

// What HandleExplosiveContact is given: the two sides of a contact, 0x40 bytes each (the object at
// +4), and its normal after them (a BodyContact, collider.h).
struct ContactSide {
    u8 pad0[4];
    Collider* obj;          // 0x04
    u8 pad8[0x40 - 8];
};

struct ContactPair {
    ContactSide side[2];    // 0x00
    Vec4 normal;            // 0x80: BodyContact::normal, seen from side 0
};

// Slot 60, called for a contact of the explosive with another collider (the explosive is side
// `which` of the pair): unless it was already hit, a contact its contact mode accepts records the
// hit (with the contact's normal, turned to face the explosive) and starts the blast now.
void HandleExplosiveContact(Explosive* self, ContactPair* pair, s32 which)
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
    case EXPLOSIVE_CONTACT_NEVER:
        return;
    case EXPLOSIVE_CONTACT_PLAYER: {
        Collider* active = (Collider*)GetActiveSwitchedCollider();
        if (active == 0 || IsObjectDescendantOf(hitter, active) == 0) {
            return;
        }
        break;
    }
    case EXPLOSIVE_CONTACT_ANY:
        if (FindNearestSpanObject(0, &self->previousPos, &self->worldPos, 1, &side->obj, &span) != 0) {
            Vu0::Q(pos) = Vu0::Q(span.q[0]);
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
    RecordExplosiveHitPose(self, hitter, &pos, &dir);
    StartExplosiveCountdown(self, 0.0f);
}

// Handles an event for the explosive: after the normal handling, a handled strike records the hit
// with the event's direction (normalized, the z axis when zero) and starts the blast now.
s32 HandleExplosiveEvent(Explosive* self, ObjectEvent* ev)
{
    s32 handled = HandleObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) != 0) {
        Vec4 dir;
        Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(ev->velocity), Vu0::Q(g_unitZVector));
        RecordExplosiveHitPose(self, 0, 0, &dir);
        StartExplosiveCountdown(self, 0.0f);
    }
    return handled;
}

// The product of the turn and the object's matrix, row by row, into the pose at +0x620.
static inline void MulPoseRows(Explosive* self, const Mat3& turn, const Mat3& matrix)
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

// Records the explosive's state at the moment it is hit (once: it does nothing when already
// recorded), for the blast to start from: the object that hit it, the hit position (or its own),
// its velocity and spin, and an orientation chosen by its pose mode.
void RecordExplosiveHitPose(Explosive* self, Collider* hitter, Vec4* pos, Vec4* direction)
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
    case EXPLOSIVE_POSE_FACE_HIT: {
        // Turn the world rotation so its z axis lies along the hit (up when none is given),
        // then express it in the frame its rotation is kept in.
        BuildShortestArcRotation(&self->worldRot.r[2], direction ? direction : (Vec4*)&g_unitZVector, &turn);
        MulPoseRows(self, turn, self->worldRot);
        LinkRecord* rec = self->linkRecord;
        void* frame = (rec != 0 && (rec->flags & LINK_FOLLOW_ROTATION) != 0) ? rec->followed : self->parent;
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &self->hitRot, &self->hitRot);
        break;
    }
    case EXPLOSIVE_POSE_ALONG_VELOCITY:
        BuildBasisFromXAndZHint(&self->hitVelocity, &g_unitZVector, &self->hitRot);
        break;
    case EXPLOSIVE_POSE_KEEP:
        self->hitRot = self->rot;
        break;
    }
}

// Sets the blast time to the game time plus delta (the explosive blows once that time has passed).
void StartExplosiveCountdown(Explosive* self, f32 delta)
{
    self->blastTime = g_gameTime + delta;
}

// The owner-message callback of an explosive's knockback: pushes the object away from the
// explosive (from the explosive to it, flat and unit length, or along X when they coincide; a
// glider's (class 0x3D) own velocity instead), by g_explosiveKnockbackSpeed along it and
// g_explosiveKnockbackLift upward, constrained by the object's parent anchor, through the object's
// slot 36; Sly is knocked back.
void ApplyExplosiveKnockback(Explosive* self, Collider* other)
{
    Vec4 away;
    Vec4 push;
    if (IsObjectOfKind(self, CLASS_CONTACT_LIST_OBJECT_WITHOUT_GRAVITY) != 0) {
        away = ((ContactListGlider*)self)->goalVelocity;
    } else {
        Vu0::Q(away) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
    }
    away.z = 0.0f;
    Vec4* awayPtr = &away;
    *(Vu0::Vec*)awayPtr = Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector));
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::ScalarAtValue(g_explosiveKnockbackSpeed), Vu0::Q(g_unitZVector), Vu0::ScalarAtValue(g_explosiveKnockbackLift));
    ConstrainVectorByParentAnchor(other, (VectorConstraint*)&other->linearAnchor, &push, &push, 0);
    other->desc02()->setVelocity(other, &push);
    if (IsObjectOfKind(other, CLASS_PLAYER) != 0) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// The larger of two floats.
static inline f32 MaxF(f32 first, f32 second) { return second >? first; }

// The message an Explosive's member group gets when it blows (EXPLOSIVE_MESSAGE_BLAST):
// the explosive, then the blast's strength (0x30, blastStrength) and radius (0x34, blastRadius).
struct BlastMessage { s32 kind; Explosive* from; u8 pad08[0x30 - 0x08]; f32 strength; f32 radius; };

// Slot 17's blast, once the explosive's time has come: from the state recorded when it was hit,
// it takes the colliders touching the explosive (or those within the larger of its two blast radii)
// and pushes each away, sets off the other explosives among them, puts itself back where it was
// hit, announces the blast with its sound, scatters its debris and removes itself.
void DetonateExplosive(Explosive* self)
{
    Collider* player;
    s32 count;
    Collider** list;
    Vec4* pos;
    Mat3* rot;
    Vec4* vel;
    Vec4* spin;
    RecordExplosiveHitPose(self, 0, 0, 0);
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
    // Push each one away (not the explosive's own parts, nor objects of id 1, which world.cpp's
    // wheels pass over too): other explosives go off in turn 0.1 s later; a mesh the sphere does
    // not touch is left alone; Sly and the other switched colliders take a knockback hit; light
    // loose objects fly off spinning; and each gets a projectile event.
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->root == self->root)
            continue;
        if (collider->id == 1)
            continue;
        if ((collider->desc->flags & CLASS_FLAG_EXPLOSIVE) != 0 && ((Explosive*)collider)->contactMode != EXPLOSIVE_CONTACT_NEVER) {
            StartExplosiveCountdown((Explosive*)collider, EXPLOSIVE_CHAIN_DELAY);
            continue;
        }
        if (self->contactBlast == 0 && collider->tree.nodes != 0) {
            u8 hits[0x30];
            if (!CollectMeshHits(pos, collider->root == player ? self->playerBlastRadius : self->blastRadius, collider->tree.cutNodeCapacity, collider->tree.nodes, 0, &collider->meshCopy, 1, (MeshHitEntry*)hits))
                continue;
        }
        if (IsObjectOfKind(collider, CLASS_SWITCHED_COLLIDER)) {
            HitRequest msg;
            InitHitRequest(&msg, self->hitKind, self);
            msg.callback = (void (*)())ApplyExplosiveKnockback;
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
            dir.z += EXPLOSIVE_PUSH_LIFT;
            Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitZVector));
            f32 massScale = 1.0f / Fpu::Sqrt(ClampToRange(&self->massRange, collider->mass) / self->massRange.lo);
            f32 approachScale = g_unitRange.Limit(g_explosiveApproachCurve.poly.Eval(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(collider->velocity), Vu0::Q(dir))) / self->pushStrength));
            f32 gap = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(offset))) - (collider->sphereRadius + self->outerRadius);
            f32 distanceScale = g_unitRange.Limit(g_explosiveDistanceCurve.poly.Eval((gap >? 0.0f) / self->blastRadius));
            f32 impulse = self->pushStrength * massScale * approachScale * distanceScale;
            Vu0::Q(push) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(impulse));
            ConstrainColliderVector(collider, &collider->linearAnchor, &push, &push, 0);
            Vu0::Q(newVelocity) = Vu0::Add(Vu0::Q(collider->velocity), Vu0::Q(push));
            ((const PlacedObjectDescriptor*)collider->desc)->setVelocity(collider, &newVelocity);
            // A random spin in proportion to the push.
            if (EXPLOSIVE_MIN_SPIN_IMPULSE < impulse) {
                f32 jitter = impulse * EXPLOSIVE_SPIN_PER_IMPULSE;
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
    // Put the explosive back where and how it was hit (its position in the frame it is kept in).
    Vec4 at;
    {
        PlacedObject* frame;
        if (self->linkRecord != 0 && (self->linkRecord->flags & LINK_FOLLOW_POSITION) != 0)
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
            msg.kind = EXPLOSIVE_MESSAGE_BLAST;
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
            StartSoundEffect(EXPLOSIVE_DEFAULT_SOUND, 0, 0, at, EXPLOSIVE_DEFAULT_SOUND_OUTER, EXPLOSIVE_DEFAULT_SOUND_INNER, EXPLOSIVE_DEFAULT_SOUND_VOLUME, 0.0f, 0.0f, 0, 0);
    }
    // Scatter the debris still attached to nothing: each is detached, put in its timed state 1,
    // and launched from the explosive at a random speed (mostly forward, in the explosive's frame)
    // and spin, both set by the blast radius through its curves.
    if (self->debrisCount > 0) {
        f32 launchSpeed = self->speedRange.Limit(self->speedCurve.poly.Eval(self->blastRadius));
        f32 launchSpin = self->spinRange.Limit(self->spinCurve.poly.Eval(self->blastRadius));
        for (s32 j = 0; j < self->debrisCount; j++) {
            Collider* piece = self->debris[j];
            if (IsObjectAttached(piece))
                continue;
            f32 velX, velY, velZ;
            f32 negSpeed = -launchSpeed;
            f32 negSpin = -launchSpin;
            Vec4 launch;
            Vec4 pieceSpin;
            Vec4 rotatedLaunch;
            piece->desc->addToParent(piece);
            piece->desc->reparent(piece, 0);
            SetTimedState((TimedStateObject*)piece, 1);
            ((const PlacedObjectDescriptor*)piece->desc)->setPosition(piece, &self->worldPos);
            velX = RandomFloatInRange(0.0f, launchSpeed * EXPLOSIVE_FORWARD_LAUNCH_SCALE);
            velY = RandomFloatInRange(negSpeed, launchSpeed);
            velZ = RandomFloatInRange(negSpeed, launchSpeed);
            Vu0::Q(launch) = Vu0::FromFloats(velX, velY, velZ);
            Vu0::Q(rotatedLaunch) = Vu0::Rotate(self->worldRot, Vu0::Q(launch));
            ((const PlacedObjectDescriptor*)piece->desc)->setVelocity(piece, &rotatedLaunch);
            f32 spinX = RandomFloatInRange(negSpin, launchSpin);
            f32 spinY = RandomFloatInRange(negSpin, launchSpin);
            f32 spinZ = RandomFloatInRange(negSpin, launchSpin);
            Vu0::Q(pieceSpin) = Vu0::FromFloats(spinX, spinY, spinZ);
            ((const PlacedObjectDescriptor*)piece->desc)->setSpin(piece, &pieceSpin);
        }
    }
    // The explosive itself is gone: off the world, its script hears the event, and it is ready to
    // be hit again.
    self->desc->removeFromParent(self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
    self->poseRecorded = 0;
    self->blastTime = EXPLOSIVE_NO_BLAST;
}

// Gives back the explosive's blast sound record, creating it with the defaults on first use.
s32 GetExplosiveBlastSound(Explosive* self)
{
    if (self->blastSound == 0) {
        InitSoundParams(&self->blastSound);
    }
    return (s32)self->blastSound;
}
