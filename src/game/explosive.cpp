// SPDX-License-Identifier: CC0-1.0
// The explosives (Explosive): the mines and barrels that blow when hit or touched, and what the shots of
// movie_player.cpp and the explosive hat share with them.
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "list_iter.h"
#include "list_walk.h"
#include "explosive.h"
#include "switched_collider.h"
#include "object_message.h"
#include "vu0.h"
#include "object_event.h"
#include "attack_kind.h"
#include "world.h"
#include "transform_object.h"
#include "attachment.h"
#include "fpu.h"
#include "hit_request.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/explosive.h"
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
#include "functions/switch.h"
#include "functions/collider_contact.h"
#include "functions/switched_collider.h"
#include "functions/aim_spot.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"

#include "class_id.h"
#include "player_state.h"
#include "sound_record.h"
#include "effect_spawner.h"
#include "math_constants.h"
#include "mesh_hit_entry.h"
#include "scalar_math.h"
#include "shapes.h"

// Explosive::blastTime while no blast is due.
#define EXPLOSIVE_NO_BLAST F32_MAX
#define EXPLOSIVE_MAX_AIM_HITS 4
// How much later another explosive in the blast goes off, in seconds.
#define EXPLOSIVE_CHAIN_DELAY 0.1f
// The push aims this far above an object's position, so that it lifts as it flies.
#define EXPLOSIVE_PUSH_LIFT 200.0f
// A pushed object's random spin about each axis, at most, for its push.
#define EXPLOSIVE_SPIN_PER_IMPULSE 0.01f
#define EXPLOSIVE_MIN_SPIN_IMPULSE 0.0001f
// The debris flies faster forward than to the sides.
#define EXPLOSIVE_DEBRIS_FORWARD_SCALE 2.5f
// The blast's sound when the explosive has none of its own.
#define EXPLOSIVE_DEFAULT_SOUND 0x35
#define EXPLOSIVE_DEFAULT_SOUND_OUTER 3000.0f
#define EXPLOSIVE_DEFAULT_SOUND_INNER 300.0f
#define EXPLOSIVE_DEFAULT_SOUND_VOLUME 1.0f

ValueRange g_explosiveMassRange = { 50.0f, 5000.0f };
PaddedQuadratic g_explosiveDebrisSpeedCurve = { { 500.0f, 1.8f, 0.0f } };
PaddedQuadratic g_explosiveDebrisSpinCurve = { { 0.5f, 0.2f, 0.0f } };
ValueRange g_explosiveDebrisSpeedRange = { 600.0f, 1400.0f };
ValueRange g_explosiveDebrisSpinRange = { 20.0f, 50.0f };
f32 g_explosiveKnockbackSpeed = 600.0f;
f32 g_explosiveKnockbackLift = 800.0f;
// The share of the push an object takes, by its speed away from the blast and its distance from it.
PaddedQuadratic g_explosiveApproachCurve = { { 1.0f, -1.0f, 0.0f } };
PaddedQuadratic g_explosiveDistanceCurve = { { 2.0f, -1.5f, 0.0f } };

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
    self->debrisSpeedCurve = g_explosiveDebrisSpeedCurve;
    self->debrisSpeedRange = g_explosiveDebrisSpeedRange;
    self->debrisSpinCurve = g_explosiveDebrisSpinCurve;
    self->debrisSpinRange = g_explosiveDebrisSpinRange;
    self->announceBlast = 1;
    self->selectable = 1;
    self->hitKind = HIT_KIND_KNOCKBACK;
}

void LoadExplosive(Explosive* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrGroupTriggeredEffects(&self->memberGroup, self);
}

void CopyExplosive(Explosive* self, Explosive* other)
{
    CopyCollider(self, other);
    if (other->blastSound) {
        self->blastSound = (SoundRecord*)CopyToFrontMemory(sizeof(SoundRecord), other->blastSound);
    }
}

void StartExplosive(Explosive* self)
{
    StartPlacedObject(self);
    ListWalk frame(&self->children);
    for (void* child = frame.Next(); child; child = frame.Next()) {
        if (IsObjectOfKind((BaseObject*)child, CLASS_DEBRIS)) {
            s32 count = self->debrisCount;
            if ((u32)count < EXPLOSIVE_DEBRIS_CAPACITY) {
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

// It blows when it falls into water.
void HandleExplosiveNotification(Explosive* self, s32 kind, ObjectNotice* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN) {
        Explosive* target = (Explosive*)msg->object;
        if (target == self && target->contactMode == EXPLOSIVE_CONTACT_ANY) {
            StartExplosiveCountdown(target, 0.0f);
        }
    }
}

static inline s32 HasExplosiveSettled(Explosive* self)
{
    return Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) < self->settleSpeed;
}

// It blows when its time has come or once it has all but stopped.
void UpdateExplosive(Explosive* self, f32 dt)
{
    if (self->blastTime <= g_gameTime || HasExplosiveSettled(self)) {
        DetonateExplosive(self);
    } else {
        UpdateCollider(self, dt);
        if (self->tracksAimSpots != 0) {
            RecordExplosiveAimSpotHits(self);
        }
    }
}

// Finds the aim spots that the last move went through and makes it touch their owners, whose colliders it
// may have missed.
void RecordExplosiveAimSpotHits(Explosive* self)
{
    ListFrame frame;
    Vec4 spotPos;
    ColliderSpan span;

    for (s32 i = 0; i < self->aimSpotHitCount; i++) {
        PlacedObject* hitObject = self->aimSpotHits[i].object;
        if (hitObject->root) {
            SetContactPairFlags(self->world, self->contacts, ((Collider*)hitObject->root)->contacts, 0, CONTACT_PAIR_FORCED);
        }
    }
    self->aimSpotHitCount = 0;
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot; spot = (AimSpot*)spot->link.next) {
        if (spot->enabled == 0) {
            continue;
        }
        if ((spot->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            continue;
        }
        PlacedObject* owner = (PlacedObject*)spot;
        while (owner && (owner->desc->flags & CLASS_FLAG_COLLIDER) == 0) {
            owner = owner->parent;
        }
        if (!owner) {
            continue;
        }
        if (!IsObjectAttached(owner)) {
            continue;
        }
        GetObjectWorldPosition(spot, &spotPos);
        if (CollectBoundsSpans(&spotPos, &self->previousPos, &self->worldPos, spot->radius, 1, &span) == 0) {
            continue;
        }
        SetContactPairFlags(self->world, self->contacts, ((Collider*)owner->root)->contacts, CONTACT_PAIR_FORCED, 0);
        ExplosiveAimSpotHit* entry = &self->aimSpotHits[self->aimSpotHitCount++];
        entry->object = owner;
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

// The contact with the owner of an aim spot it went through.
void AddExplosiveAimSpotContact(Explosive* self, Collider* other, s32 count, FaceTreeNode* nodes, FaceTreeNode* last, BodyContact** result)
{
    s32 i;
    if (self->tracksAimSpots) {
        for (i = 0; i < self->aimSpotHitCount; i++) {
            if (self->aimSpotHits[i].object == other) {
                break;
            }
        }
        if (i < self->aimSpotHitCount) {
            ExplosiveAimSpotHit* entry = &self->aimSpotHits[i];
            CreatePooledContact(self, other, &entry->point, &entry->normal, entry->depth, CONTACT_KIND_SWEPT_SPHERE, NULL, NULL, result);
        }
    }
}

void HandleExplosiveContact(Explosive* self, BodyContact* contact, s32 end)
{
    Vec4 pos;
    ColliderSpan span;
    Vec4 dir;
    Vec4 negOne;

    if (self->hitRecorded != 0) {
        return;
    }
    pos = self->worldPos;
    ContactEnd* side = &contact->end[1 - end];
    Collider* hitter = side->part;
    switch (self->contactMode) {
    case EXPLOSIVE_CONTACT_NEVER:
        return;
    case EXPLOSIVE_CONTACT_PLAYER: {
        Collider* active = GetActiveControllable();
        if (!active || !IsObjectDescendantOf(hitter, active)) {
            return;
        }
        break;
    }
    case EXPLOSIVE_CONTACT_ANY:
        if (FindNearestSpanObject(0, &self->previousPos, &self->worldPos, 1, &side->part, &span)) {
            pos = span.q[0];
        }
        break;
    default:
        return;
    }
    u128 normal;
    if (end == 0) {
        normal = Vu0::Q(contact->normal);
    } else {
        Vu0::Q(negOne) = Vu0::FromFloat(-1.0f);
        normal = Vu0::MulX(Vu0::Q(contact->normal), Vu0::Q(negOne));
    }
    Vu0::Q(dir) = normal;
    RecordExplosiveHit(self, hitter, &pos, &dir);
    StartExplosiveCountdown(self, 0.0f);
}

// A strike sets it off.
s32 HandleExplosiveEvent(Explosive* self, ObjectEvent* ev)
{
    s32 handled = HandleObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) != 0) {
        Vec4 dir;
        Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(ev->velocity), Vu0::Q(g_unitZVector));
        RecordExplosiveHit(self, NULL, NULL, &dir);
        StartExplosiveCountdown(self, 0.0f);
    }
    return handled;
}

static inline void MulPoseRows(Explosive* self, const Mat3& turn, const Mat3& matrix)
{
    const u128* rows = (const u128*)&matrix;
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Mat3 pose;
    Vu0::Q(pose.r[0]) = Vu0::Q(row0) = Vu0::Rotate(turn, rows[0]);
    Vu0::Q(pose.r[1]) = Vu0::Q(row1) = Vu0::Rotate(turn, rows[1]);
    Vu0::Q(row2) = Vu0::Q(pose.r[2]) = Vu0::RotateXyz(turn, rows[2]);
    self->hitRot = pose;
}

// Keeps where and how it was when it was first hit, for the blast to start from.
void RecordExplosiveHit(Explosive* self, Collider* hitter, Vec4* pos, Vec4* direction)
{
    Mat3 turn;

    if (self->hitRecorded != 0) {
        return;
    }
    self->hitter = hitter;
    self->hitRecorded = 1;
    if (pos) {
        self->hitPos = *pos;
    } else {
        self->hitPos = self->worldPos;
    }
    self->hitVelocity = self->velocity;
    self->hitAngularVelocity = self->angularVelocity;
    switch (self->poseMode) {
    case EXPLOSIVE_POSE_FACE_HIT: {
        BuildShortestArcRotation(&self->worldRot.r[2], direction ? direction : &g_unitZVector, &turn);
        MulPoseRows(self, turn, self->worldRot);
        LinkRecord* rec = self->linkRecord;
        PlacedObject* frame = (rec && (rec->flags & LINK_FOLLOW_ROTATION) != 0) ? rec->followed : self->parent;
        TransformRotationBetweenFrames(NULL, frame, &self->hitRot, &self->hitRot);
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

void StartExplosiveCountdown(Explosive* self, f32 delay)
{
    self->blastTime = g_gameTime + delay;
}

// The answer of the blast's hit: throws the receiver up and away from the explosive, or on the way a
// straight shot flew.
void ApplyExplosiveKnockback(Explosive* self, Collider* other)
{
    Vec4 away;
    Vec4 push;
    if (IsObjectOfKind(self, CLASS_STRAIGHT_SHOT)) {
        away = ((SteeredShot*)self)->goalVelocity;
    } else {
        Vu0::Q(away) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
    }
    away.z = 0.0f;
    Vec4* awayPtr = &away;
    Vu0::V(*awayPtr) = Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector));
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::ScalarAtValue(g_explosiveKnockbackSpeed), Vu0::Q(g_unitZVector), Vu0::ScalarAtValue(g_explosiveKnockbackLift));
    ConstrainVectorByParentAnchor(other, &other->linearAnchor, &push, &push, NULL);
    other->descriptor()->setVelocity(other, &push);
    if (IsObjectOfKind(other, CLASS_PLAYER)) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// The blast: hits or pushes away what it reaches, sets off other explosives and scatters the debris.
void DetonateExplosive(Explosive* self)
{
    s32 count;
    Collider** list;
    RecordExplosiveHit(self, NULL, NULL, NULL);
    Collider* player = GetActiveControllable();
    PushBackMemoryMark();
    if (self->contactBlast != 0) {
        CollectContactingParts(self, &count, (void***)&list);
        if (self->hitter) {
            s32 i;
            for (i = 0; i < count; i++) {
                if (self->hitter == list[i]) {
                    break;
                }
            }
            if (i >= count) {
                Collider** withHitter = (Collider**)AllocateBackMemory((count + 1) * sizeof(Collider*));
                withHitter[0] = self->hitter;
                CopyMemory(withHitter + 1, list, count * sizeof(Collider*));
                list = withHitter;
            }
        }
    } else {
        GatherCollidersInSphere(self->world, NULL, Greater(self->blastRadius, self->playerBlastRadius), &self->hitPos, NULL, NULL, &count, &list);
    }
    Vec4* pos = &self->hitPos;
    Mat3* rot = &self->hitRot;
    Vec4* vel = &self->hitVelocity;
    Vec4* spin = &self->hitAngularVelocity;
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->root == self->root) {
            continue;
        }
        if (collider->id == 1) {
            continue;
        }
        if ((collider->desc->flags & CLASS_FLAG_EXPLOSIVE) != 0 && ((Explosive*)collider)->contactMode != EXPLOSIVE_CONTACT_NEVER) {
            StartExplosiveCountdown((Explosive*)collider, EXPLOSIVE_CHAIN_DELAY);
            continue;
        }
        if (self->contactBlast == 0 && collider->tree.nodes) {
            MeshHitEntry hit;
            if (!CollectMeshHits(pos, collider->root == player ? self->playerBlastRadius : self->blastRadius, collider->tree.cutNodeCapacity, collider->tree.nodes, NULL, &collider->meshCopy, 1, &hit)) {
                continue;
            }
        }
        if (IsObjectOfKind(collider, CLASS_CONTROLLABLE)) {
            HitRequest hit;
            InitHitRequest(&hit, self->hitKind, self);
            hit.onHit = (void (*)(void*, void*))ApplyExplosiveKnockback;
            Controllable* target = (Controllable*)collider;
            target->descriptor()->applyHit(target, &hit);
            continue;
        }
        if (collider->mass < self->maxMass && !collider->parent) {
            // The push is weaker for a heavier object, one that already moves away and one further off.
            Vec4 dir;
            Vec4 push;
            Vec4 newVelocity;
            Vec4 spinKick;
            Vec4 newSpin;
            Vec4 offset;
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(collider->worldPos), Vu0::Q(self->hitPos));
            offset = dir;
            dir.z += EXPLOSIVE_PUSH_LIFT;
            Vu0::Q(dir) = Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitZVector));
            f32 massScale = 1.0f / Fpu::Sqrt(ClampToRange(&self->massRange, collider->mass) / self->massRange.lo);
            f32 approachScale = g_unitRange.Limit(g_explosiveApproachCurve.Eval(Vu0::ToFloatFromGpr(Vu0::Dot(Vu0::Q(collider->velocity), Vu0::Q(dir))) / self->pushStrength));
            f32 gap = Vu0::ToFloatFromGpr(Vu0::Length(Vu0::Q(offset))) - (collider->sphereRadius + self->outerRadius);
            f32 distanceScale = g_unitRange.Limit(g_explosiveDistanceCurve.Eval((gap >? 0.0f) / self->blastRadius));
            f32 impulse = self->pushStrength * massScale * approachScale * distanceScale;
            Vu0::Q(push) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(impulse));
            ConstrainColliderVector(collider, &collider->linearAnchor, &push, &push, NULL);
            Vu0::Q(newVelocity) = Vu0::Add(Vu0::Q(collider->velocity), Vu0::Q(push));
            collider->descriptor()->setVelocity(collider, &newVelocity);
            if (impulse > EXPLOSIVE_MIN_SPIN_IMPULSE) {
                f32 jitter = impulse * EXPLOSIVE_SPIN_PER_IMPULSE;
                f32 negJitter = -jitter;
                f32 spinX = RandomFloatInRange(negJitter, jitter);
                f32 spinY = RandomFloatInRange(negJitter, jitter);
                f32 spinZ = RandomFloatInRange(negJitter, jitter);
                Vu0::Q(spinKick) = Vu0::FromFloats(spinX, spinY, spinZ);
                ConstrainColliderVector(collider, &collider->angularAnchor, &spinKick, &spinKick, NULL);
                Vu0::Q(newSpin) = Vu0::Add(Vu0::Q(collider->angularVelocity), Vu0::Q(spinKick));
                collider->descriptor()->setSpin(collider, &newSpin);
            }
        }
        ObjectEvent ev;
        FillMemory(&ev, 0, sizeof(ev));
        ev.target = collider;
        ev.pos = self->hitPos;
        ev.velocity = self->velocity;
        ev.attackMask = ATTACK_KIND_PROJECTILE;
        ev.source = self;
        DeliverObjectEvent(&ev, 0, NULL);
    }
    PopBackMemoryMark();
    // Go back to where and how it was hit.
    Vec4 at;
    PlacedObject* frame;
    if (self->linkRecord && (self->linkRecord->flags & LINK_FOLLOW_POSITION) != 0) {
        frame = self->linkRecord->followed;
    } else {
        frame = self->parent;
    }
    TransformPointBetweenFrames(NULL, frame, pos, &at);
    self->descriptor()->setPosition(self, &at);
    self->descriptor()->setRotation(self, rot);
    self->descriptor()->setVelocity(self, vel);
    self->descriptor()->setSpin(self, spin);
    if (self->announceBlast != 0) {
        if (self->memberGroup) {
            SlotMessage msg;
            msg.flags = SPAWN_MESSAGE_TARGET | SPAWN_MESSAGE_SCALE;
            msg.scale = self->blastStrength;
            msg.radius = self->blastRadius;
            msg.owner = self;
            self->memberGroup->desc->receiveMessage(self->memberGroup, &msg);
        } else {
            SpawnSmokePuff(&self->worldPos, self->blastRadius);
        }
        Vec4* blastPos = &self->worldPos;
        SoundRecord* sound = self->blastSound;
        if (sound) {
            StartSoundEffect(sound->soundId, NULL, NULL, blastPos, sound->outerRange, sound->innerRange, sound->baseVolume, 0.0f, 0.0f, NULL, NULL);
        } else {
            StartSoundEffect(EXPLOSIVE_DEFAULT_SOUND, NULL, NULL, blastPos, EXPLOSIVE_DEFAULT_SOUND_OUTER, EXPLOSIVE_DEFAULT_SOUND_INNER, EXPLOSIVE_DEFAULT_SOUND_VOLUME, 0.0f, 0.0f, NULL, NULL);
        }
    }
    if (self->debrisCount > 0) {
        f32 launchSpeed = self->debrisSpeedRange.Limit(self->debrisSpeedCurve.Eval(self->blastRadius));
        f32 launchSpin = self->debrisSpinRange.Limit(self->debrisSpinCurve.Eval(self->blastRadius));
        for (s32 j = 0; j < self->debrisCount; j++) {
            Collider* piece = self->debris[j];
            if (IsObjectAttached(piece)) {
                continue;
            }
            f32 velX, velY, velZ;
            f32 negSpeed = -launchSpeed;
            f32 negSpin = -launchSpin;
            Vec4 launch;
            Vec4 pieceSpin;
            Vec4 rotatedLaunch;
            piece->desc->addToParent(piece);
            piece->desc->reparent(piece, NULL);
            SetDebrisState((Debris*)piece, 1);
            piece->descriptor()->setPosition(piece, &self->worldPos);
            velX = RandomFloatInRange(0.0f, launchSpeed * EXPLOSIVE_DEBRIS_FORWARD_SCALE);
            velY = RandomFloatInRange(negSpeed, launchSpeed);
            velZ = RandomFloatInRange(negSpeed, launchSpeed);
            Vu0::Q(launch) = Vu0::FromFloats(velX, velY, velZ);
            Vu0::Q(rotatedLaunch) = Vu0::Rotate(self->worldRot, Vu0::Q(launch));
            piece->descriptor()->setVelocity(piece, &rotatedLaunch);
            f32 spinX = RandomFloatInRange(negSpin, launchSpin);
            f32 spinY = RandomFloatInRange(negSpin, launchSpin);
            f32 spinZ = RandomFloatInRange(negSpin, launchSpin);
            Vu0::Q(pieceSpin) = Vu0::FromFloats(spinX, spinY, spinZ);
            piece->descriptor()->setSpin(piece, &pieceSpin);
        }
    }
    self->desc->removeFromParent(self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    self->hitRecorded = 0;
    self->blastTime = EXPLOSIVE_NO_BLAST;
}

// The blast's sound, set up with the defaults on first use.
SoundRecord* GetExplosiveBlastSound(Explosive* self)
{
    if (!self->blastSound) {
        InitSoundParams(&self->blastSound);
    }
    return self->blastSound;
}
