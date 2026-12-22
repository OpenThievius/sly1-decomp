// SPDX-License-Identifier: CC0-1.0
// The conveyor belt (conveyor_belt.h) and the pickups (pickup.h).
#include "common.h"
#include "unaligned_word.h"
#include "sound_effect_id.h"
#include "class_id.h"
#include "shapes.h"
#include "game_clock.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "pickup.h"
#include "object_event.h"
#include "attack_kind.h"
#include "world.h"
#include "conveyor_belt.h"
#include "cursor_animator.h"
#include "game_progress.h"
#include "object_link.h"
#include "switched_collider.h"
#include "camera.h"
#include "effect.h"
#include "effect_spawner.h"
#include "object_message.h"
#include "screen_element.h"
#include "scaled_transform.h"
#include "mesh_hit_entry.h"
#include "list_iter.h"
#include "list_walk.h"
#include "attachment.h"
#include "animation.h"
#include "anim_curve.h"
#include "state_walker.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/commentary_best_time.h"
#include "functions/effect.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/placed_object.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/state_walker.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/visibility_area_tree.h"
#include "functions/world_contacts.h"
#include "functions/world.h"
#include "functions/switched_collider.h"
#include "math_constants.h"

#define PICKUP_MAX_LIVES 99
#define PICKUP_MAX_NITROS 99                // Vehicle::nitros
#define PICKUP_COINS_PER_REWARD 100         // the coins that buy a lucky charm or a life

#include "functions/sound_system.h"
#include "functions/sort.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/pickup.h"
#include "functions/player.h"
#include "functions/screen_element_set.h"
#include "functions/world_update.h"
#include "libm.h"
#include "scalar_math.h"

ObjectLink g_pickupLinks[] = {
    { 0, 0x25F, offsetof(Pickup, stateGraph) },
    { OBJECT_LINK_OPTIONAL, 0x25B, offsetof(Pickup, glintAnchorAway) },
    { OBJECT_LINK_OPTIONAL, 0x25C, offsetof(Pickup, glintAnchorToward) },
    { OBJECT_LINK_OPTIONAL, 0x25E, offsetof(Pickup, collectListener) },
    { OBJECT_LINK_OPTIONAL, 0x25D, offsetof(Pickup, countListener) },
};
f32 g_pickupDragRate = -5.0f;
f32 g_pickupAimZScale = 0.25f;
f32 g_pickupGrowTime = 1.0f;
f32 g_pickupArriveTime = 0.25f;
f32 g_pickupFallTimeout = 5.0f;
Vec4 g_pickupFallAcceleration = { 0.0f, 0.0f, -2250.0f, 0.0f };
Vec4 g_pickupOrbitTarget = { 0.0f, 75.0f, 85.0f, 0.0f };
RampProfile g_pickupRollRamp = { 10.0f, 0.0f, 0.25f, 0.0f };
RampProfile g_pickupOrbitRamps[] = {
    { 20.0f, 5.0f, 0.15f, 120.0f },
    { 800.0f, 50.0f, 0.25f, 4500.0f },
    { 800.0f, 50.0f, 0.25f, 4500.0f }
};
f32 g_pickupCollectRadius = 300.0f;         // farther from the reach object, no pickup is collected
f32 g_pickupGlintInterval = 1.0f;
Vec4 g_pickupFacingDirection = { 1.0f, 1.0f, 0.0f, 0.0f };
Vec4 g_charmPushOffOffset = { -250.0f, 0.0f, 600.0f, 0.0f };
f32 g_pickupGrowScaleCurve[] = { 1.0f, -0.3f, 0.0f };
f32 g_pickupArriveScaleCurve[] = { 0.7f, -0.4f, 0.0f };
Vec4 g_awardedCharmStartVelocity = { 0.0f, 800.0f, 1200.0f, 0.0f };
f32 g_awardedCharmScreenPoint[] = { -0.6f, 0.85f, 300.0f }; // on the coin counter
Vec4 g_awardedCharmVelocity = { 5.0f, -500.0f, 0.0f, 0.0f };
CollectFlightParams g_coinCollectEffectParams = {
    { -0.85f, 0.8f, 100.0f, 0.0f },
    { -1.0f, -1.0f, 0.0f, 0.0f },
    { -1.0f, 2.0f, 0.0f, 0.0f },
    { 1.0f, 3.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 1.0f, -0.8f, 0.0f, 0.0f },
    (void (*)(void*))CollectCoin
};
f32 g_scatterStagger = 0.05f;
ValueRange g_scatterSpeedRange = { 75.0f, 100.0f };
ValueRange g_scatterLiftRange = { 1000.0f, 1300.0f };
CollectFlightParams g_extraLifeCollectEffectParams = {
    { -0.05f, 0.8f, 100.0f, 0.0f },
    { -1.0f, -1.0f, 0.0f, 0.0f },
    { -1.0f, 2.0f, 0.0f, 0.0f },
    { 1.0f, 3.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 1.0f, -0.8f, 0.0f, 0.0f },
    (void (*)(void*))CollectExtraLife
};
Vec4 g_nitroProbeOffset = { 0.0f, 0.0f, 200.0f, 0.0f };
f32 g_nitroPushScale = 0.75f;
f32 g_nitroSoundPitch = -1.0f;

void InitConveyorBelt(ConveyorBelt* self)
{
    InitCollider(self);
    self->speed = 100.0f;
}

void LoadConveyorBelt(ConveyorBelt* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    self->scrollScaleU = ReadStreamFloat(stream);
    self->scrollScaleV = ReadStreamFloat(stream);
}

void StartConveyorBelt(ConveyorBelt* self)
{
    StartPlacedObject(self);
    ApplyConveyorBeltScroll(self);
}

// Moves the touching point on the belt's own end of a contact with its surface: along the ground,
// across the belt's Y axis, at its speed.
void ResolveConveyorBeltContact(ConveyorBelt* self, BodyContact* contact, s32 end)
{
    Vec4 push;
    Vu0::Q(push) = Vu0::Cross(Vu0::Q(self->worldRot.r[1]), Vu0::Q(contact->normal));
    f32 length = Vu0::ToFloat(Vu0::Length(Vu0::Q(push)));
    if (!(length < 0.0001f)) {
        Vec4 factor;
        Vec4* velocity = &contact->end[end].velocity;
        u128 cur = Vu0::Q(*velocity);
        Vu0::Q(factor) = Vu0::FromFloat(-(self->speed / length));
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(push), Vu0::Q(factor));
        Vu0::Q(*velocity) = Vu0::Sub(cur, Vu0::Q(push));
    }
}

// Changes the belt's speed and wakes what rests on it, so that it is carried at the new speed.
void SetConveyorBeltSpeed(ConveyorBelt* self, f32 speed)
{
    if (speed != self->speed) {
        self->speed = speed;
        InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
        ApplyConveyorBeltScroll(self);
        ResetRootRestFrames(self);
    }
}

// Scrolls the belt's texture with its surface, through the first scroll animator of its model.
void ApplyConveyorBeltScroll(ConveyorBelt* self)
{
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        if (self->model.animators[i]->type == ANIMATOR_SCROLL) {
            ScrollAnimator* animator = (ScrollAnimator*)self->model.animators[i];
            animator->velocityU = -(self->speed * self->scrollScaleU);
            animator->velocityV = -(self->speed * self->scrollScaleV);
            break;
        }
    }
}

// Sets a pickup up on the world's list, at rest; the jump attack, the dive, the cane and projectiles
// strike it.
void InitPickup(Pickup* self)
{
    self->initialState = PICKUP_STATE_IDLE;
    self->countRate = 30.0f;
    self->state = self->idleKey = -1;
    InitPlacedObject(self);
    AppendToList(&self->world->pickups, self);
    self->collectedFlagIndex = TakeFlagTableIndex(&g_flagTable);
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_STRIKE;
    self->collectible = 1;
}

void LoadPickup(Pickup* self, BufferedStream* stream)
{
    SetAimSpotEnabled(self, 1);
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_pickupLinks), g_pickupLinks);
}

// Copies a pickup; the copy keeps its own place in the world's list and its own flag-table index.
void CopyPickup(Pickup* self, PlacedObject* other)
{
    s32 flagIndex = self->collectedFlagIndex;
    PickupLink savedLink = self->link;
    CopyPlacedObject(self, other);
    self->link = savedLink;
    self->collectedFlagIndex = flagIndex;
}

// Starts a pickup in its initial state, or gone when it was collected before the last checkpoint. In
// A Deadly Dance it always comes back.
void StartPickup(Pickup* self)
{
    StartPlacedObject(self);
    BaseObject* aimSpot = (BaseObject*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_AIM_SPOT, self);
    self->aimSpot = aimSpot;
    if (aimSpot) {
        aimSpot->desc->removeFromParent(aimSpot);
    }
    GameProgress* progress = g_saveData;
    if (LEVEL_ID(progress->episodeIndex, progress->levelIndex) != LEVEL_A_DEADLY_DANCE
        && TestFlagTableBit(&g_flagTable, self->collectedFlagIndex)) {
        self->initialState = PICKUP_STATE_GONE;
    }
    self->descriptor()->setState(self, self->initialState);
}

// Whether two floats are within 0.0001 of each other.
static inline s32 IsNearlyEqual(f32 a, f32 b)
{
    return AreFloatsNearlyEqual(a, b, 0.0001f);
}

// Sets an object's rotation to b followed by a.
static inline void SetRotationProduct(PlacedObject* object, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::Rotate(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::Rotate(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateXyz(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    object->rot = r;
}

// The same, with the rows of both read first.
static inline void SetRotationProductRows(PlacedObject* object, const Mat3& a, const Mat3& b)
{
    const u128* q = (const u128*)&a;
    u128 a0 = q[0];
    u128 a1 = q[1];
    u128 a2 = q[2];
    const u128* p = (const u128*)&b;
    u128 b0 = p[0];
    u128 b1 = p[1];
    u128 b2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(a0, a1, a2, b0);
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(a0, a1, a2, b1);
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, b2);
    object->rot = r;
}

// Moves a pickup for its state over dt seconds, then its children with it. An animation of its walker
// moves and turns it on top of that, facing the camera. With skipFrame its world frame is not computed.
void MovePickup(Pickup* self, f32 dt, s32 skipFrame)
{
    switch (self->state) {
    // Circle Sly toward a point behind him, facing him.
    case PICKUP_STATE_ORBITING: {
        Vec4 orbitTarget;
        Vec4 offset;
        Mat3 facing;
        Mat3 tilt;
        Mat3 roll;
        PickupCollector* lead = GetActivePickupCollector();
        orbitTarget = g_pickupOrbitTarget;
        PlacedObject* reachObject = lead->pickupReachObject;
        // Behind his heading: half a turn from it, plus two whole turns.
        f32 targetAngle = WrapAngle(ArctangentOfRatio(reachObject->worldRot.r[0].y, reachObject->worldRot.r[0].x)) + 5.0f * PI;
        orbitTarget.x = targetAngle;
        f32 gap = targetAngle - self->motionPos.x;
        if (fabsf(gap + TWO_PI) < fabsf(gap)) {
            orbitTarget.x = targetAngle + TWO_PI;
        }
        f32* velocities = &self->motionVel.x;
        f32* positions = &self->motionPos.x;
        for (s32 i = 0; i < 3; i++) {
            positions[i] = ApproachValueClampingVelocity(positions[i], velocities[i], (&orbitTarget.x)[i], dt, &g_pickupOrbitRamps[i], &velocities[i]);
        }
        u128 target = Vu0::Q(orbitTarget);
        u128 current = Vu0::Q(self->motionPos);
        s32 same = IsNearlyEqual(Vu0::ToFloatFromGpr(target), Vu0::ToFloatFromGpr(current))
            && IsNearlyEqual(Vu0::ToFloatY(target), Vu0::ToFloatY(current))
            && IsNearlyEqual(Vu0::ToFloatZ(target), Vu0::ToFloatZ(current));
        if (same) {
            self->orbitSettled = 1;
        }
        ComputePolarOffset(&offset, self->motionPos.x, self->motionPos.y, self->motionPos.z);
        Vu0::V(self->pos) = Vu0::Add(Vu0::Vec::Of(lead->charmAnchor->worldPos), Vu0::Vec::Of(offset));
        self->velocity = g_zeroVector;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(lead->charmAnchor->worldPos), Vu0::Q(self->pos));
        offset.z *= g_pickupAimZScale;
        BuildBasisFromX(&offset, &facing);
        BuildAxisAngleMatrix(&g_unitXVector, -2.5f, &tilt);
        MulRotation(&facing, facing, tilt);
        f32 rollAngle = ApproachAngleWithRamp(self->spinAngle, 0.0f, dt, &g_pickupRollRamp.ramp, NULL);
        self->spinAngle = rollAngle;
        BuildAxisAngleMatrix((const Vec4*)&self->spinAxis.x, rollAngle, &roll);
        SetRotationProduct(self, roll, facing);
        break;
    }
    // Move and turn into the place of the charm Sly wears, aiming at where it will be when the
    // arrival time is up.
    case PICKUP_STATE_ARRIVING: {
        Vec4 targetPos;
        Vec4 axis;
        Mat3 targetRot;
        Mat3 turn;
        PickupCollector* lead = GetActivePickupCollector();
        f32 timeLeft = self->stateSince + g_pickupArriveTime - g_gameTime;
        ComputeObjectFrameAtTime(lead->charmDisplays[1], NULL, timeLeft, &targetPos, &targetRot, NULL, NULL);
        MultiplyTransposedByMatrix3x3(&self->rot, &targetRot, &turn);
        f32 angle;
        MatrixToAxisAngle(&turn, &angle, (Vec4*)&axis.x);
        f32 fraction = dt / MaxF(timeLeft, dt);
        BuildAxisAngleMatrix((const Vec4*)&axis.x, angle * fraction, &turn);
        SetRotationProductRows(self, turn, self->rot);
        Vu0::Q(self->pos) = Vu0::MulXSum(Vu0::Q(targetPos), Vu0::Scalar(fraction), Vu0::Q(self->pos), Vu0::Scalar(1.0f - fraction));
        break;
    }
    // Close in on where the cane's tip will be when the cane move ends.
    case PICKUP_STATE_PULLED: {
        Vec4 tipPos;
        f32 timeLeft = g_player->caneModeEndTime - g_gameTime;
        timeLeft = MaxF(timeLeft, 0.0f);
        f32 fraction = dt / (timeLeft + dt);
        ComputeObjectFrameAtTime(g_player->caneTip, NULL, timeLeft, &tipPos, NULL, NULL, NULL);
        Vu0::Q(self->pos) = Vu0::MulXSum(Vu0::Q(tipPos), Vu0::Scalar(fraction), Vu0::Q(self->pos), Vu0::Scalar(1.0f - fraction));
        break;
    }
    default: {
        f32 drag;
        if (self->state == PICKUP_STATE_IDLE || self->state == PICKUP_STATE_VANISHING) {
            drag = g_pickupDragRate * dt + 1.0f;
        } else {
            drag = 1.0f;
        }
        Vu0::Q(self->motionVel) = Vu0::MulXSum(Vu0::Q(self->motionVel), Vu0::Scalar(drag), Vu0::Q(self->motionAccel), Vu0::Scalar(dt));
        Vu0::Q(self->motionPos) = Vu0::MulAddX(Vu0::Q(self->motionPos), Vu0::Q(self->motionVel), Vu0::Scalar(dt));
        self->pos = self->motionPos;
        self->velocity = self->motionVel;
        break;
    }
    }
    StateWalker* walker = self->stateWalker;
    if (walker && walker->animationPlayer && walker->animationPlayer->anim->rootMotionTrack) {
        Vec4 toCamera;
        Vec4 offset;
        Vec4 offsetVelocity;
        Vec4 spinRate;
        Mat3 cameraFacing;
        Mat3 animRot;
        Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->pos));
        toCamera.z = 0.0f;
        BuildBasisFromXAndZHint(&toCamera, &g_unitZVector, &cameraFacing);
        AnimationPlayer* anim = self->stateWalker->animationPlayer;
        PositionCurve* source = anim->anim->rootMotionTrack->pos;
        if (source) {
            source->vt->evaluate(source, self, anim->time, anim->speed, 0, &offset, &offsetVelocity);
            Vu0::Q(self->pos) = Vu0::Add(Vu0::Q(self->pos), Vu0::Rotate(cameraFacing, Vu0::Q(offset)));
            Vu0::Q(self->velocity) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Rotate(cameraFacing, Vu0::Q(offsetVelocity)));
        }
        anim = self->stateWalker->animationPlayer;
        RotationCurve* spin = anim->anim->rootMotionTrack->rot;
        if (spin) {
            spin->vt->evaluate(spin, self, 0, &animRot, &spinRate, anim->time, anim->speed);
            SetRotationProduct(self, cameraFacing, animRot);
            Vu0::Q(self->angularVelocity) = Vu0::Rotate(cameraFacing, Vu0::Q(spinRate));
        }
    }
    ListWalk frame(&self->children);
    PlacedObject* child = (PlacedObject*)frame.First();
    while (child) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            child->descriptor()->move(child, dt, 1);
        }
        child = (PlacedObject*)frame.Next();
    }
    if (skipFrame == 0 && self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
}

// Whether a pickup bounces off a collider: not off characters, debris, explosives, bees, clue bottles
// or what queries leave out.
s32 IsPickupBounceSurface(void* pickup, Collider* surface)
{
    if (surface->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        return 0;
    }
    if (IsObjectOfKind(surface->root, CLASS_CONTROLLABLE) || IsObjectOfKind(surface->root, CLASS_DEBRIS) ||
        IsObjectOfKind(surface->root, CLASS_EXPLOSIVE) || IsObjectOfKind(surface->root, CLASS_BEE) ||
        IsObjectOfKind(surface->root, CLASS_CLUE_BOTTLE)) {
        return 0;
    }
    return 1;
}

// Bounces a pickup off the surface it overlaps deepest, of those it moves toward, and pushes it out.
// A floor under a falling pickup sends back its vertical speed; the first bounce too weak for
// minBounceSpeed is raised to it and marks the pickup landed.
void BouncePickupOffSurfaces(Pickup* self)
{
    typedef Vu0::Vec Vec;
    PushBackMemoryMark();
    f32 deepest = 0.0f;
    Vec4 boxMin;
    Vec4 boxMax;
    Vu0::Q(boxMin) = Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(g_unitScale), Vec::Scalar(-self->collisionRadius)).q;
    Vu0::Q(boxMax) = Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(g_unitScale), Vec::Scalar(self->collisionRadius)).q;
    Vec4 awayDir;
    Vec4 bestNormal;
    MeshHitEntry hits[8];
    s32 count;
    Collider** colliders;
    GatherCollidersInBox(self->world, NULL, &boxMin, &boxMax, IsPickupBounceSurface, self, &count, &colliders);
    for (s32 i = 0; i < count; i++) {
        Collider* collider = colliders[i];
        if (collider->colliderFlags & COLLIDER_FLAG_SPHERE) {
            f32 dist = Vu0::Distance(collider->worldPos, self->worldPos) - collider->sphereRadius - self->collisionRadius;
            if (dist < deepest) {
                Vu0::Set(awayDir, Vu0::NormalizeOr(Vu0::Sub(Vec::Of(self->motionPos), Vec::Of(collider->worldPos)),
                                               Vec::Of(g_unitXVector)).q);
                if (Vu0::ToFloat(Vu0::Dot(Vec::Of(self->motionVel), Vec::Of(awayDir))) < 0.0f) {
                    deepest = dist;
                    bestNormal = awayDir;
                }
            }
        } else if (collider->tree.nodes) {
            s32 hitCount = CollectMeshHits(&self->worldPos, self->collisionRadius, collider->tree.count, collider->tree.nodes, NULL, &collider->meshCopy, ARRAY_COUNT(hits), hits);
            for (s32 j = 0; j < hitCount; j++) {
                MeshHitEntry* hit = &hits[j];
                f32 depth = hit->depth;
                if (depth < deepest && Vu0::ToFloat(Vu0::Dot(Vec::Of(self->motionVel), Vec::Of(hit->normal))) < 0.0f) {
                    bestNormal = hit->normal;
                    deepest = depth;
                }
            }
        }
    }
    if (deepest < 0.0f) {
        Vec4 along;
        Vec4 across;
        Vec4 motion;
        if (bestNormal.z > 0.7f && self->state == PICKUP_STATE_FALLING) {
            SplitVectorAlongAxis(&self->motionVel, &g_unitZVector, &along, &across);
            Vu0::Q(motion) = Vu0::MulXSum(Vec::Of(along), Vec::Scalar(-self->bounceRetention), Vec::Of(across),
                                          Vec::ScalarAt(self->slideRetention)).q;
            if (self->landed == 0 && Vu0::ToFloat(Vu0::Dot(Vec::Of(motion), Vec::Of(bestNormal))) < self->minBounceSpeed) {
                across.z = MaxF(0.0f, across.z);
                Vu0::Q(motion) = Vu0::MulAddX(Vec::Of(across), Vec::Of(g_unitZVector), Vec::Scalar(self->minBounceSpeed)).q;
                self->landed = 1;
            }
        } else {
            SplitVectorAlongAxis(&self->motionVel, &bestNormal, &along, &across);
            Vu0::Q(motion) = Vu0::MulXSum(Vec::Of(along), Vec::Scalar(-self->bounceRetention), Vec::Of(across),
                                          Vec::ScalarAt(self->slideRetention)).q;
        }
        Vu0::Q(self->motionPos) = Vu0::MulAddX(Vec::Of(self->motionPos), Vec::Of(bestNormal), Vec::Scalar(-deepest)).q;
        self->motionVel = motion;
    }
    PopBackMemoryMark();
}

// Collects a pickup within the player's reach, or one the mesh of his reach object touches. With the
// Coin Magnet page a coin within g_pickupCollectRadius is collected too, unless it is moving away
// from him fast.
void CollectPickupNearPlayer(Pickup* self)
{
    MeshHitEntry hit;
    Vec4 reachVelocity;
    Vec4 ownVelocity;
    if (self->collectible == 0) {
        return;
    }
    PickupCollector* data = GetActivePickupCollector();
    if (data->pickupReachActive == 0 || !data->pickupReachObject) {
        return;
    }
    Vec4* pos = &self->worldPos;
    f32 radius = g_pickupCollectRadius;
    u128 diff = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
    f32 distSq = Vu0::ToFloatFromGpr(Vu0::Dot(diff, diff));
    if (radius * radius < distSq) {
        return;
    }
    f32 reach = data->pickupReachRadius;
    if (distSq < reach * reach) {
        self->descriptor()->setState(self, PICKUP_STATE_COLLECTED);
        return;
    }
    if ((GetUsableVaultRewards() & VAULT_REWARD_COIN_MAGNET) != 0 && IsObjectOfKind(self, CLASS_COIN_PICKUP)) {
        ComputeObjectMotionInFrame(data->pickupReachObject, NULL, &data->pickupReachObject->worldPos, &reachVelocity, NULL, NULL, NULL);
        ComputeObjectMotionInFrame(self, NULL, pos, &ownVelocity, NULL, NULL, NULL);
        u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
        u128 fallback = Vu0::Q(g_zeroVector);
        u128 relativeVelocity = Vu0::Sub(Vu0::Q(ownVelocity), Vu0::Q(reachVelocity));
        u128 away = Vu0::NormalizeOr(offset, fallback);
        if (Vu0::ToFloat(Vu0::Dot(relativeVelocity, away)) > -50.0f) {
            self->descriptor()->setState(self, PICKUP_STATE_COLLECTED);
            return;
        }
    }
    PlacedObject* reachObject = data->pickupReachObject;
    if ((reachObject->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
        Collider* reachCollider = (Collider*)reachObject;
        if (reachCollider->tree.nodes
            && CollectMeshHits(pos, self->touchRadius, reachCollider->tree.count, reachCollider->tree.nodes, NULL, &reachCollider->meshCopy, 1, &hit) != 0) {
            self->descriptor()->setState(self, PICKUP_STATE_COLLECTED);
        }
    }
}

// An attack on a pickup: a strike collects it.
s32 HandlePickupEvent(Pickup* self, ObjectEvent* event)
{
    if (self->collectible != 0 && event->eventFlags & OBJECT_EVENT_FLAG_STRIKE) {
        self->descriptor()->setState(self, PICKUP_STATE_COLLECTED);
    }
    return 1;
}

// Updates a pickup: moves it on by its state, and lets it glint now and then as its face turns past
// the camera.
void UpdatePickup(Pickup* self, f32 dt)
{
    s32 side = 1;
    Vec4 facing;
    UpdatePlacedObject(self, dt);
    TransformDirectionBetweenFrames(self, NULL, &g_pickupFacingDirection, &facing);
    if (!(Vu0::ToFloat(Vu0::Dot(Vu0::Q(facing), Vu0::Q(g_camera->left))) < 0.0f)) {
        side = 0;
    }
    if (side != self->glintSide) {
        if (RandomFloatInRange(0.0f, 1.0f) < self->glintChance && g_pickupGlintInterval < g_gameClock.time - self->lastGlintTime) {
            PlacedObject* at;
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(facing), Vu0::Q(g_camera->forward))) < 0.0f) {
                at = self->glintAnchorAway;
            } else {
                at = self->glintAnchorToward;
            }
            if (at) {
                Effect* effect = CreateEffect(EFFECT_KIND_GLINT, NULL);
                if (effect) {
                    self->lastGlintTime = g_gameClock.time;
                    effect->vt->init(effect, (u8*)&at->activeRootLink, 1.0f, NULL);
                    effect->host = self;
                    effect->life = 1.5f / MaxF(1.0f, fabsf(self->angularVelocity.z));
                }
            }
        }
        self->glintSide = side;
    }
    // While it is pulled its listener is told each whole unit counted.
    if (self->state == PICKUP_STATE_PULLED && self->countListener) {
        self->countAccum += dt * self->countRate;
        if (self->countAccum >= 1.0f) {
            PickupListenerMessage msg;
            msg.units = (s32)self->countAccum;
            msg.state = PICKUP_MESSAGE_COUNTED;
            msg.sender = self;
            self->countListener->desc->receiveMessage(self->countListener, &msg);
            self->countAccum -= (f32)(s32)self->countAccum;
        }
    }
    switch (self->state) {
    case PICKUP_STATE_IDLE:
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->motionVel), Vu0::Q(self->motionVel))) > 10000.0f) {
            BouncePickupOffSurfaces(self);
        }
        CollectPickupNearPlayer(self);
        break;
    case PICKUP_STATE_FALLING:
        if (g_pickupFallTimeout < g_gameClock.time - self->stateSince) {
            self->descriptor()->setState(self, PICKUP_STATE_GONE);
            break;
        }
        if (self->landed != 0 && self->motionVel.z < 25.0f) {
            self->landed = 0;
            self->descriptor()->setState(self, PICKUP_STATE_IDLE);
            break;
        }
        BouncePickupOffSurfaces(self);
        // It can be struck and collected after a second.
        if (!(g_gameClock.time - self->stateSince > 1.0f)) {
            break;
        }
        self->aimSpot->desc->addToParent(self->aimSpot);
        // fall through
    case PICKUP_STATE_VANISHING:
        CollectPickupNearPlayer(self);
        break;
    case PICKUP_STATE_ORBITING:
        if (GetActivePickupCollector()->pickupReachActive == 0) {
            self->descriptor()->setState(self, PICKUP_STATE_FALLING);
        } else if (self->orbitSettled != 0) {
            self->descriptor()->setState(self, PICKUP_STATE_ARRIVING);
        }
        break;
    // Counted once it has arrived, or pushed off to fall if Sly has no room for it by then.
    case PICKUP_STATE_ARRIVING: {
        PickupCollector* active = GetActivePickupCollector();
        if (active->pickupReachActive == 0 || g_saveData->luckyCharms >= GetMaxLuckyCharms()) {
            PlacedObject* reachObject = active->pickupReachObject;
            Vec4 pushVelocity;
            Vu0::Q(pushVelocity) = Vu0::Add(Vu0::Vec::Of(reachObject->velocity), Vu0::Rotate(reachObject->rot, Vu0::Vec::Of(g_charmPushOffOffset))).q;
            self->descriptor()->setVelocity(self, &pushVelocity);
            self->descriptor()->setState(self, PICKUP_STATE_FALLING);
        } else if (g_pickupArriveTime < g_gameTime - self->stateSince) {
            g_saveData->luckyCharms++;
            self->descriptor()->setState(self, PICKUP_STATE_GONE);
            RemoveLuckyCharmPickups(g_currentWorld);
        }
        break;
    }
    case PICKUP_STATE_PULLED:
        if (g_player->caneModeEndTime <= g_gameTime) {
            self->descriptor()->setState(self, PICKUP_STATE_COLLECTED);
        }
        break;
    }
    ResetRootRestFrames(self);
}

// Sets the scale a charm is drawn at: a quadratic Curve of the fraction of *Duration it has spent in
// its state.
template <f32* Duration, f32* Curve>
static inline void SetScaleFromCurve(Vec4* scale, Pickup* self)
{
    f32 progress = (g_gameTime - self->stateSince) / *Duration;
    f32 x = ClampBetween(progress, 0.0f, 1.0f);
    Vu0::Q(*scale) = Vu0::Splat(Curve[0] + x * (Curve[1] + x * Curve[2]));
}

// The transform a pickup is drawn with: an awarded charm changes size as it starts to orbit and as it
// arrives.
void ApplyPickupScale(Pickup* self, Camera* camera, ScaledTransform* transform)
{
    if (self->flags & PLACED_FLAG_HIDDEN) return;
    s32 state = self->state;
    switch (state) {
    case PICKUP_STATE_ORBITING:
    case PICKUP_STATE_ARRIVING: {
        ScaledTransform scaled;
        Vec4 scale;
        Mat4A scaleMatrix;
        if (state == PICKUP_STATE_ORBITING) {
            SetScaleFromCurve<&g_pickupGrowTime, g_pickupGrowScaleCurve>(&scale, self);
        } else {
            SetScaleFromCurve<&g_pickupArriveTime, g_pickupArriveScaleCurve>(&scale, self);
        }
        BuildScaledTransformMatrix(&g_zeroVector, &g_identityMatrix, &scale, &scaleMatrix);
        BuildPlacedObjectTransform(self, transform, &scaled);
        scaled.matrix = MultiplyMatrices(scaled.matrix, scaleMatrix);
        transform = &scaled;
        break;
    }
    }
    ApplyPlacedObjectTransform(self, camera, transform);
}

// Enters a state: sets the motion it moves by, puts its aim spot in or out of the world and starts,
// moves on or destroys its state walker. The subclasses' setState methods end here.
void SetPickupState(Pickup* self, s32 state)
{
    s32 walkerKey = STATE_WALKER_KEY_NONE;
    if (self->state == state) {
        return;
    }
    PickupCollector* active = GetActivePickupCollector();
    // Outside rest and vanishing it moves in the world's frame.
    if (state != PICKUP_STATE_IDLE && state != PICKUP_STATE_VANISHING) {
        self->desc->reparent(self, NULL);
    }
    // Coming from a state without free motion, it moves on from where the object is.
    switch (self->state) {
    case PICKUP_STATE_NONE:
    case PICKUP_STATE_GONE:
    case PICKUP_STATE_ORBITING:
    case PICKUP_STATE_ARRIVING:
        self->motionPos = self->pos;
        self->motionVel = self->velocity;
        break;
    default:
        break;
    }
    switch (state) {
    case PICKUP_STATE_IDLE:
        self->motionAccel = g_zeroVector;
        walkerKey = self->idleKey != STATE_WALKER_KEY_NONE ? self->idleKey : PICKUP_KEY_IDLE;
        break;
    case PICKUP_STATE_PULLED:
        walkerKey = PICKUP_KEY_PULLED;
        self->motionAccel = g_zeroVector;
        break;
    case PICKUP_STATE_FALLING:
        walkerKey = PICKUP_KEY_FALLING;
        self->motionAccel = g_pickupFallAcceleration;
        break;
    case PICKUP_STATE_GONE:
        if (self->notPooled == 0) {
            self->pooled = 1;
        }
        self->desc->removeFromParent(self);
        break;
    // The orbit starts from where it is, and from the turn it must still make to face the anchor.
    case PICKUP_STATE_ORBITING: {
        Vec4 dir;
        Mat3 basis;
        Mat3 turned;
        ConvertOffsetToCylindrical(&self->worldPos, &active->charmAnchor->worldPos, &self->motionPos.x, &self->motionPos.y, &self->motionPos.z);
        self->motionVel = g_awardedCharmStartVelocity;
        self->motionAccel = g_zeroVector;
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(active->charmAnchor->worldPos), Vu0::Q(self->worldPos));
        dir.z *= g_pickupAimZScale;
        BuildBasisFromX(&dir, &basis);
        BuildAxisAngleMatrix(&g_unitXVector, -2.5f, &turned);
        MulRotation(&basis, basis, turned);
        MultiplyTransposedByMatrix3x3(&basis, &self->worldRot, &turned);
        MatrixToAxisAngle(&turned, &self->spinAngle, &self->spinAxis);
        self->orbitSettled = 0;
        break;
    }
    case PICKUP_STATE_ARRIVING:
        Vu0::Q(self->motionPos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(active->charmAnchor->worldPos));
        self->motionVel = self->motionAccel = g_zeroVector;
        break;
    case PICKUP_STATE_VANISHING:
        walkerKey = PICKUP_KEY_VANISHING;
        self->motionAccel = g_zeroVector;
        break;
    default:
        break;
    }
    if (state == PICKUP_STATE_IDLE || state == PICKUP_STATE_VANISHING) {
        BaseObject* aimSpot = self->aimSpot;
        if (aimSpot) {
            aimSpot->desc->addToParent(aimSpot);
        } else {
            aimSpot->desc->removeFromParent(NULL);  // Bug: calls through the missing aim spot.
        }
    } else {
        BaseObject* aimSpot = self->aimSpot;
        if (aimSpot) {
            aimSpot->desc->removeFromParent(aimSpot);
        }
    }
    self->state = state;
    self->stateSince = g_gameClock.time;
    if (walkerKey != STATE_WALKER_KEY_NONE) {
        StateWalker* walker = self->stateWalker;
        if (!walker) {
            StateWalker* made = CreateStateWalker(self->stateGraph, self, walkerKey, 0);
            self->stateWalker = made;
            if (self->walkerTimeOffset > 0.0f) {
                AdvanceStateWalkerTime(made, self->walkerTimeOffset);
            }
        } else {
            SetStateWalkerTarget(walker, walkerKey);
        }
    } else {
        StateWalker* walker = self->stateWalker;
        if (walker) {
            DestroyStateWalker(walker);
            self->stateWalker = NULL;
        }
    }
}

void InitCoinPickup(CoinPickup* self)
{
    InitPickup(self);
    self->collisionRadius = 45.0f;
    self->maxBounceSpeed = 250.0f;
    self->minBounceSpeed = self->touchRadius = 50.0f;
    self->slideRetention = 0.6f;
    self->bounceRetention = 0.75f;
    self->glintChance = 0.25f;
    self->lifetime.lo = 8.0f;
    self->lifetime.hi = 10.0f;
}

void FinishCoinVanish(CoinPickup* self)
{
    self->descriptor()->setState(self, PICKUP_STATE_GONE);
}

// The notification handler of a pickup that can vanish: when its vanish animation starts it plays the
// world's effect for it and queues Finish, which ends the vanish.
template <class PickupClass, void (*Finish)(PickupClass*)>
static inline void HandleVanishingPickupNotification(PickupClass* self, s32 kind, void* target)
{
    SlotMessage msg;
    s32 key;
    HandlePlacedObjectNotification(self, kind, target);
    if (kind != OBJECT_NOTIFY_WALKER_EDGE_STARTED) return;
    if (target != self->stateWalker) return;
    GetStateWalkerCurrentKey((StateWalker*)target, &key);
    if (key != PICKUP_KEY_VANISHING) return;
    BaseObject* effect = self->world->keyedObjects[WORLD_KEYED_PICKUP_VANISH_EFFECT];
    if (effect) {
        msg.flags = SPAWN_MESSAGE_TARGET;
        msg.owner = self;
        effect->desc->receiveMessage(effect, &msg);
    }
    AppendQueuedCall(self->world, (void*)(void (*)(void*))Finish, self, 0, 0);
}

// Updates a coin or an extra life: a dropped one at rest vanishes when its lifetime is over. The
// lifetime stands still during a Binocucom conversation.
template <class PickupClass>
static inline void UpdateDroppedPickup(PickupClass* self, f32 dt)
{
    UpdatePickup(self, dt);
    if (self->state != PICKUP_STATE_IDLE || self->pooled == 0) return;
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CONVERSATION) {
        self->lifetimeLeft -= g_gameClock.dt;
    }
    if (self->lifetimeLeft <= 0.0f) {
        self->descriptor()->setState(self, PICKUP_STATE_VANISHING);
    }
}

void HandleCoinPickupNotification(CoinPickup* self, s32 kind, void* target)
{
    HandleVanishingPickupNotification<CoinPickup, FinishCoinVanish>(self, kind, target);
}

void UpdateCoinPickup(CoinPickup* self, f32 dt)
{
    UpdateDroppedPickup(self, dt);
}

// Gives Sly the lucky charm his 100th coin bought: a charm from the drop pool flies in from the coin
// counter and counts when it reaches him. With none free it counts at once.
void AwardLuckyCharm(World* world)
{
    LuckyCharmPickup* charm;
    Vec4 launchPoint;
    if (GatherFreePickups(world, CLASS_LUCKY_CHARM_PICKUP, 1, (Pickup**)&charm) == 0) {
        GameProgress* save = g_saveData;
        s32 maxCharms = GetMaxLuckyCharms();
        s32 charms = save->luckyCharms + 1;
        g_saveData->luckyCharms = charms < maxCharms ? charms : maxCharms;
    } else {
        charm->desc->addToParent(charm);
        charm->desc->reparent(charm, NULL);
        UnprojectCameraPoint(g_camera, g_awardedCharmScreenPoint, &launchPoint);
        charm->descriptor()->setPosition(charm, &launchPoint);
        charm->descriptor()->setRotation(charm, &g_identityMatrix);
        charm->descriptor()->setVelocity(charm, &g_zeroVector);
        charm->descriptor()->setSpin(charm, &g_zeroVector);
        charm->descriptor()->setState(charm, PICKUP_STATE_ORBITING);
        charm->motionVel = g_awardedCharmVelocity;
        QueryVisibilityAreaMask(world->visibilityAreaTree, charm->boundRadius, &charm->worldPos, &charm->visibilityMask);
    }
}

// Gives Sly the extra life his 100th coin bought.
void AddLife(void)
{
    GameProgress* save = g_saveData;
    s32 lives = PICKUP_MAX_LIVES;
    if (save->lives + 1 < PICKUP_MAX_LIVES) lives = save->lives + 1;
    save->lives = lives;
}

// Counts a coin, when its flight to the coin counter ends. The 100th buys a lucky charm, or a life
// when Sly wears all he can, given once the counter on screen has run down to 0; with neither to
// give, the count stays at 99.
void CollectCoin(CoinPickup* coin)
{
    GameProgress* save = g_saveData;
    if (++save->coins >= PICKUP_COINS_PER_REWARD) {
        if (save->luckyCharms < GetMaxLuckyCharms()) {
            g_saveData->coins = 0;
            CounterCaption* caption = &g_coinCountCaption;
            STORE_FLOAT(&caption->rate, 250.0f);
            caption->onDone = (void (*)(void*))AwardLuckyCharm;
            caption->doneArg = coin->world;
            return;
        }
        if (g_saveData->lives < PICKUP_MAX_LIVES) {
            g_saveData->coins = 0;
            g_coinCountCaption.rate = 250.0f;
            g_coinCountCaption.doneArg = NULL;
            g_coinCountCaption.onDone = (void (*)(void*))AddLife;
            g_livesCaption.vt->show(&g_livesCaption);
        } else {
            g_saveData->coins = PICKUP_COINS_PER_REWARD - 1;
        }
    }
}

// The coin's setState method: a collected coin flies to the coin counter, where it counts, or counts
// at once when no effect is free.
void SetCoinPickupState(CoinPickup* self, s32 state)
{
    if (self->state != state) {
        switch (state) {
        case PICKUP_STATE_IDLE:
            if (self->pooled != 0) {
                self->lifetimeLeft = self->lifetime.Random();
            }
            break;
        case PICKUP_STATE_COLLECTED:
            Effect* effect = CreateEffect(EFFECT_KIND_COLLECT_FLIGHT, NULL);
            if (effect) {
                effect->params = &g_coinCollectEffectParams;
                effect->source = self;
                effect->vt->init(effect, &self->worldPos, 1.0f, NULL);
                effect->object = self;
                effect->rotation.r[0] = self->worldRot.r[0];
                effect->rotation.r[1] = self->worldRot.r[1];
                effect->rotation.r[2] = self->worldRot.r[2];
            } else {
                CollectCoin(self);
            }
            g_coinCountCaption.vt->show(&g_coinCountCaption);
            StartSoundEffect(SOUND_EFFECT_COIN_PICKUP, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            if (self->collectListener) {
                PickupListenerMessage msg;
                msg.state = PICKUP_STATE_COLLECTED;
                msg.sender = self;
                self->collectListener->desc->receiveMessage(self->collectListener, &msg);
            }
            state = PICKUP_STATE_GONE;
            break;
        }
        SetPickupState(self, state);
    }
}

void InitLuckyCharmPickup(LuckyCharmPickup* self)
{
    InitPickup(self);
    self->collisionRadius = 60.0f;
    self->minBounceSpeed = 0.0f;
    self->touchRadius = 60.0f;
    self->maxBounceSpeed = 300.0f;
    self->slideRetention = 0.75f;
    self->bounceRetention = 0.5f;
    self->glintChance = 0.35f;
}

// The lucky charm's setState method: a collected charm orbits Sly until it reaches him.
void SetLuckyCharmPickupState(LuckyCharmPickup* self, s32 state)
{
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        StartSoundEffect(SOUND_EFFECT_LUCKY_CHARM_PICKUP, NULL, self, NULL, 1500.0f, 0.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        state = PICKUP_STATE_ORBITING;
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    SetPickupState(self, state);
}

// Sets a treasure key up; it is gone when the level's key was found before.
void InitTreasureKey(TreasureKey* self)
{
    InitPickup(self);
    self->touchRadius = self->collisionRadius = 35.0f;
    self->maxBounceSpeed = 500.0f;
    self->minBounceSpeed = 250.0f;
    self->bounceRetention = self->slideRetention = 0.6f;
    self->glintChance = 0.75f;
    if (g_currentLevel->flags & LEVEL_FLAG_KEY) {
        self->initialState = PICKUP_STATE_GONE;
    }
}

// The treasure key's setState method: a collected key counts for the level and the episode, has the
// player celebrate, eases the assist level back and saves the game. US counts nothing once the
// running code has failed its checksum.
void SetTreasureKeyState(TreasureKey* self, s32 state)
{
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        LevelProgress* level = g_currentLevel;
        s32 levelFlags = level->flags;
        if ((levelFlags & LEVEL_FLAG_KEY) == 0) {
#ifdef VERSION_EU
            level->flags = levelFlags | LEVEL_FLAG_KEY;
            g_currentEpisode->keysFound++;
#else
            level->flags = levelFlags | LEVEL_FLAG_KEY;
            g_currentEpisode->keysFound++;
            // The key is taken back when the game's code was tampered with.
            if (g_memoryChecksumFailed != 0) {
                g_currentEpisode->keysFound--;
            }
#endif
        }
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        Controllable* player = GetActiveControllable();
        if (player) {
            player->descriptor()->startKeyScene(player, 0, self);
        }
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
        state = PICKUP_STATE_GONE;
        ResetAssist(&g_assistController);
        StartMemoryCardSave(&g_memoryCard);
    }
    SetPickupState(self, state);
}

// Sets the sprint's hourglass up; it is gone unless a Master Thief Sprint can be started.
void InitSprintHourglass(SprintHourglass* self)
{
    InitPickup(self);
    self->collisionRadius = 60.0f;
    self->touchRadius = 60.0f;
    self->maxBounceSpeed = 500.0f;
    self->slideRetention = 0.6f;
    self->minBounceSpeed = 250.0f;
    self->bounceRetention = 0.6f;
    self->glintChance = 0.75f;
    if (g_sprintCaption.active == 0) {
        self->initialState = PICKUP_STATE_GONE;
    }
}

void StartSprintHourglass(SprintHourglass* self)
{
    StartPickup(self);
    g_sprintCaption.hourglass = self;
}

void FinishSprintHourglassVanish(SprintHourglass* self)
{
    self->descriptor()->setState(self, PICKUP_STATE_GONE);
}

void HandleSprintHourglassNotification(SprintHourglass* self, s32 kind, void* target)
{
    HandleVanishingPickupNotification<SprintHourglass, FinishSprintHourglassVanish>(self, kind, target);
}

// Updates the hourglass: it vanishes when the level has run for the world's hourglassVanishTime, so that a
// sprint starts only in the first seconds after a load or a restart.
void UpdateSprintHourglass(SprintHourglass* self, f32 dt)
{
    UpdatePickup(self, dt);
    if (self->state != PICKUP_STATE_IDLE) return;
    if (self->world->hourglassVanishTime <= g_gameTime) self->descriptor()->setState(self, PICKUP_STATE_VANISHING);
}

// The hourglass's setState method: collecting it starts the Master Thief Sprint.
void SetSprintHourglassState(SprintHourglass* self, s32 state)
{
    PickupListenerMessage msg;
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        SetSprintCaptionState(&g_sprintCaption, SPRINT_CAPTION_STATE_RUNNING);
        if (self->collectListener) {
            msg.state = state;
            msg.sender = self;
            self->collectListener->desc->receiveMessage(self->collectListener, &msg);
        }
        state = PICKUP_STATE_GONE;
    }
    SetPickupState(self, state);
}

// The order of a sort from the largest float to the smallest.
s32 CompareFloatsDescending(const f32* first, const f32* second)
{
    return *first < *second ? 1 : -1;
}

// A pickup of the drop pool and its squared distance from the viewer.
struct PickupCandidate {
    union {
        f32 dist;
        u32 bits;
    };
    Pickup* pickup;
};

// Finds up to max pickups of a class in the drop pool: those gone first, then the farthest from the
// player, so that one in view is taken last. Gives how many.
s32 GatherFreePickups(World* self, s32 kind, s32 max, Pickup** out)
{
    Vec4 origin;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    Controllable* viewer = GetActiveControllable();
    Vec4* src;
    if (viewer) {
        src = &viewer->worldPos;
    } else {
        src = &g_camera->position;
    }
    origin = *src;
    s32 n = 0;
    PickupCandidate* candidates = (PickupCandidate*)AllocateBackMemory(CountListItems(&self->pickups) * sizeof(PickupCandidate));
    for (Pickup* pickup = (Pickup*)self->pickups.head; pickup; pickup = pickup->link.next) {
        if (pickup->pooled != 0 && pickup->desc->head.id == kind) {
            PickupCandidate* candidate = &candidates[n++];
            candidate->pickup = pickup;
            if (pickup->state == PICKUP_STATE_GONE) {
                candidate->dist = F32_MAX;
            } else {
                u128 offset = Vu0::Sub(Vu0::Q(origin), Vu0::Q(pickup->worldPos));
                candidate->bits = Vu0::ToBits(Vu0::Dot(offset, offset));
            }
        }
    }
    SortElements(candidates, n, sizeof(PickupCandidate), (s32 (*)(const void*, const void*))CompareFloatsDescending);
    if (n < max) {
        max = n;
    }
    for (s32 i = 0; i < max; i++) {
        out[i] = candidates[i].pickup;
    }
    PopBackMemoryMark();
    return max;
}

// Drops n pickups of a class from the drop pool around a point: thrown up and outward at even angles
// round a circle, their animations a little apart. Gives how many there were, and the pickups through
// out when given.
s32 ScatterPickups(World* self, s32 kind, Vec4* point, s32 n, Pickup** out)
{
    PushBackMemoryMark();
    if (!out) {
        out = (Pickup**)AllocateBackMemory(n * sizeof(Pickup*));
    }
    s32 count = GatherFreePickups(self, kind, n, out);
    f32 angleStep = TWO_PI / (f32)n;
    f32 angle = RandomFloatInRange(0.0f, TWO_PI);
    for (s32 i = 0; i < count; i++) {
        Pickup* pickup = out[i];
        Vec4* motionVel = &pickup->motionVel;
        pickup->desc->addToParent(pickup);
        pickup->desc->reparent(pickup, NULL);
        pickup->descriptor()->setPosition(pickup, point);
        pickup->descriptor()->setRotation(pickup, &g_identityMatrix);
        pickup->descriptor()->setVelocity(pickup, &g_zeroVector);
        pickup->descriptor()->setSpin(pickup, &g_zeroVector);
        pickup->walkerTimeOffset = (f32)i * g_scatterStagger;
        pickup->landed = 0;
        pickup->descriptor()->setState(pickup, PICKUP_STATE_FALLING);
        f32 speed = g_scatterSpeedRange.Random();
        f32 lift = g_scatterLiftRange.Random();
        ComputePolarOffset(motionVel, angle, speed, lift);
        angle += angleStep;
        QueryVisibilityAreaMask(self->visibilityAreaTree, pickup->boundRadius, &pickup->worldPos, &pickup->visibilityMask);
    }
    PopBackMemoryMark();
    return count;
}

// Removes the level's lucky charms once Sly wears as many as he can or runs a Master Thief Sprint.
// A Deadly Dance keeps them.
void RemoveLuckyCharmPickups(World* world)
{
    GameProgress* save = g_saveData;
    if (LEVEL_ID(save->episodeIndex, save->levelIndex) == LEVEL_A_DEADLY_DANCE) return;
    if (save->luckyCharms < GetMaxLuckyCharms() && g_sprintCaption.state < SPRINT_CAPTION_STATE_RUNNING) return;
    for (Pickup* pickup = (Pickup*)world->pickups.head; pickup; pickup = pickup->link.next) {
        if (IsObjectOfKind(pickup, CLASS_LUCKY_CHARM_PICKUP)) {
            pickup->descriptor()->setState(pickup, PICKUP_STATE_GONE);
        }
    }
}

void InitExtraLifePickup(ExtraLifePickup* self)
{
    InitPickup(self);
    self->collisionRadius = 45.0f;
    self->maxBounceSpeed = 250.0f;
    self->minBounceSpeed = self->touchRadius = 50.0f;
    self->slideRetention = 0.05f;
    self->bounceRetention = 0.5f;
    self->lifetime.lo = 4.0f;
    self->glintChance = 0.0f;
    self->lifetime.hi = 6.0f;
}

void FinishExtraLifeVanish(ExtraLifePickup* self)
{
    self->descriptor()->setState(self, PICKUP_STATE_GONE);
}

void HandleExtraLifePickupNotification(ExtraLifePickup* self, s32 kind, void* target)
{
    HandleVanishingPickupNotification<ExtraLifePickup, FinishExtraLifeVanish>(self, kind, target);
}

void UpdateExtraLifePickup(ExtraLifePickup* self, f32 dt)
{
    UpdateDroppedPickup(self, dt);
}

// Counts an extra life, when its flight to the lives counter ends.
void CollectExtraLife(ExtraLifePickup* pickup)
{
    CounterCaption* caption = &g_livesCaption;
    caption->vt->show(caption);
    GameProgress* save = g_saveData;
    if (save->lives < PICKUP_MAX_LIVES) {
        save->lives++;
        caption->rate = 250.0f;
        caption->onDone = NULL;
        caption->doneArg = NULL;
    } else {
        save->lives = PICKUP_MAX_LIVES;
    }
}

// The extra life's setState method: a collected one flies to the lives counter, where it counts, or
// counts at once when no effect is free, and stays collected.
void SetExtraLifePickupState(ExtraLifePickup* self, s32 state)
{
    if (self->state == state) return;
    switch (state) {
    case PICKUP_STATE_IDLE:
        if (self->pooled != 0) {
            self->lifetimeLeft = self->lifetime.Random();
        }
        break;
    case PICKUP_STATE_COLLECTED: {
        Effect* effect = CreateEffect(EFFECT_KIND_COLLECT_FLIGHT, NULL);
        if (effect) {
            effect->source = self;
            effect->params = &g_extraLifeCollectEffectParams;
            effect->vt->init(effect, &self->worldPos, 1.0f, NULL);
            effect->object = self;
            effect->rotation.r[0] = self->worldRot.r[0];
            effect->rotation.r[1] = self->worldRot.r[1];
            effect->rotation.r[2] = self->worldRot.r[2];
        } else {
            CollectExtraLife(self);
        }
        g_livesCaption.vt->show(&g_livesCaption);
        SetFlagTableBit(&g_flagTable, self->collectedFlagIndex);
        StartSoundEffect(SOUND_EFFECT_EXTRA_LIFE_PICKUP, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        if (self->collectListener) {
            PickupListenerMessage msg;
            msg.state = PICKUP_STATE_COLLECTED;
            msg.sender = self;
            self->collectListener->desc->receiveMessage(self->collectListener, &msg);
        }
        state = PICKUP_STATE_GONE;
        break;
    }
    }
    SetPickupState(self, state);
}

// Sets a nitro up; only a race vehicle takes it.
void InitNitroPickup(NitroPickup* self)
{
    InitPickup(self);
    self->collectible = 0;
}

// Updates a nitro: a race vehicle whose mesh touches it takes it, and knocks it on along its way. The
// player's vehicle counts it.
void UpdateNitroPickup(NitroPickup* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Vec4 probe;
    PlacedObject* found[6];
    MeshHitEntry hit;
    Vec4 push;

    UpdatePickup(self, dt);
    Vu0::Q(probe) = Vu0::Add(Vec::Of(self->worldPos), Vec::Of(g_nitroProbeOffset)).q;
    s32 n = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_VEHICLE, NULL, ARRAY_COUNT(found), found);
    for (s32 i = 0; i < n; i++) {
        Vehicle* vehicle = (Vehicle*)found[i];
        Vec offset = Vu0::Sub(Vec::Of(vehicle->worldPos), Vec::Of(probe));
        if (Vu0::ToFloat(Vu0::Dot(offset, offset)) > 250000.0f) {
            continue;
        }
        if (CollectMeshHits(&probe, 100.0f, vehicle->tree.cutNodeCapacity, vehicle->tree.nodes, NULL, &vehicle->meshCopy, 1, &hit) <= 0) {
            continue;
        }
        if (vehicle == GetActiveControllable()) {
            s32 nitros = PICKUP_MAX_NITROS;
            if (vehicle->nitros + 1 < PICKUP_MAX_NITROS) nitros = vehicle->nitros + 1;
            vehicle->nitros = nitros;
        }
        Vec pushScale = Vec::ScalarAtValue(g_nitroPushScale);
        Vu0::Q(push) = Vu0::MulX(Vec::Of(vehicle->velocity), pushScale).q;
        push.z = MaxF(0.0f, push.z);
        self->descriptor()->setVelocity(self, &push);
        if (self->collectListener) {
            PickupListenerMessage msg;
            msg.state = PICKUP_STATE_COLLECTED;
            msg.sender = self;
            self->collectListener->desc->receiveMessage(self->collectListener, &msg);
        }
        StartSoundEffect(SOUND_EFFECT_NITRO_PICKUP, NULL, NULL, &self->worldPos, 7500.0f, 2500.0f, 2.0f, g_nitroSoundPitch, 0.0f, NULL, NULL);
        self->descriptor()->setState(self, PICKUP_STATE_GONE);
    }
}
