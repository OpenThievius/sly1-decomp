// SPDX-License-Identifier: CC0-1.0
// The effect systems (EffectSystem, effect_system.h) and the effects they run, kind by kind (effect.h).
#include "common.h"
#include "class_id.h"
#include "heading_direction.h"
#include "oscillator.h"
#include "game_clock.h"
#include "value_range.h"
#include "vu0.h"
#include "list_iter.h"
#include "effect_system.h"
#include "effect_spawner.h"
#include "trigger_volume.h"
#include "world.h"
#include "camera.h"
#include "effect.h"
#include "faded_transform.h"
#include "collider.h"
#include "shapes.h"
#include "object_message.h"
#include "object_event.h"
#include "attack_kind.h"
#include "base_object.h"
#include "placed_object.h"
#include "mul_rotation.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/object_finder.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/object_list.h"
#include "functions/script_builtins.h"
#include "functions/slot_pool.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/liquid_volume.h"
#include "functions/world.h"
#include "functions/face_tree.h"
#include "functions/player.h"

#include "math_constants.h"
#include "scalar_math.h"
#include "scaled_quadword.h"
#include "triggered_effect.h"
#include "functions/sort.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/class_descriptors.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "libm.h"
#include "normalize.h"
#include "vector_tests.h"

#define EFFECT_BOUNCE 0.7f              // the share of its speed an effect other than debris keeps as it bounces
#define EFFECT_FRICTION 0.8f            // and the friction it slides with
#define EFFECT_MIN_BOUNCE_RADIUS 10.0f  // an effect turns as it bounces as a ball of this radius at least
// The inverse moment of inertia of a solid ball is this over its mass and the square of its radius.
#define BALL_INVERSE_INERTIA 2.5f

#define DROPPING_EFFECT_HANG_TIME 0.15f // how long a dropping effect hangs, in seconds
#define BLAST_SMOKE_DELAY 0.15f         // how long after its start a blast makes its smoke, in seconds
#define BUBBLE_DRIFT_CHANCE 0.3f        // the share of its frames a moving bubble drifts in
#define TRAIL_MIN_ANCHOR_SPEED 200.0f   // a trail segment lets go of a slower anchor
#define TRAIL_SEGMENT_LENGTH 25.0f      // how far its anchor goes before the next segment is laid
#define TRAIL_WIDTH_PER_SIZE 100.0f     // a trail segment's width at a size of 1
#define RAY_LENGTH_PER_SIZE 100.0f      // a ray's length at a size of 1

// An effect's alpha until its kind sets its own.
PaddedQuadratic g_defaultEffectAlphaCurve = { { 1.0f, 1.666667f, -2.666667f } };

// An effect that touches a liquid volume: how long it takes up the liquid's flow and lasts, how far it takes it
// up at once, and the size of the ripple it leaves.
f32 g_liquidHitDuration = 0.5f;
f32 g_liquidHitBlend = 0.5f;
f32 g_liquidHitRippleScale = 1.5f;

// The least upward speed an effect bounces off a surface with, and the life left to one lifted to it.
f32 g_effectMinReboundSpeed = 200.0f;
f32 g_effectWeakReboundLife = 0.25f;

// The kinds' alpha and size curves, quadratics of the fraction of life gone, and the way smoke rises.
PaddedQuadratic g_scaledEffectSizeCurve = { { 0.5f, 2.0f, -2.0f } };
PaddedQuadratic g_trailSegmentAlphaCurve = { { 0.5f, -0.5f, 0.0f } };
PaddedQuadratic g_trailSegmentSizeCurve = { { 1.0f, -1.0f, 0.0f } };
PaddedQuadratic g_blastEffectSizeCurve = { { 0.0f, 2.0f, -1.0f } };
PaddedQuadratic g_blastEffectAlphaCurve = { { 4.0f, -4.0f, 0.0f } };
PaddedQuadratic g_smokeEffectAlphaCurve = { { 0.7f, 0.0f, -0.7f } };
Vec4 g_smokeEffectAcceleration = { 0.0f, 0.0f, 50.0f, 0.0f };
PaddedQuadratic g_wideTrailAlphaCurve = { { 0.75f, -0.75f, -0.0f } };
PaddedQuadratic g_wideTrailSizeCurve = { { 1.0f, 2.0f, -3.0f } };

f32 g_collectFlightLife = 0.5f;

// A dashed outline: how fast its dashes run around it, how far outside it they lie and its alpha while it fades in,
// and while it fades out (from the values it is steady at).
PaddedQuadratic g_dashedOutlineFadeInSpeedCurve = { { 0.0f, 0.0f, 1.0f } };
PaddedQuadratic g_dashedOutlineSpeedCurve = { { 1.0f, -0.7f, 0.0f } };
PaddedQuadratic g_dashedOutlineFadeInHeightCurve = { { 135.0f, 0.0f, -85.0f } };
PaddedQuadratic g_dashedOutlineHeightCurve = { { 50.0f, 170.0f, -85.0f } };
// The scale and the alpha of its dashes by their depth, and their number by its length on the screen.
PaddedQuadratic g_dashScaleDistanceCurve = { { 1.0f, 0.0005f, 0.0f } };
ValueRange g_dashScaleDistanceRange = { 1.0f, 10.0f };
PaddedQuadratic g_dashAlphaDistanceCurve = { { 1.65f, -0.0002f, 0.0f } };
ValueRange g_dashAlphaDistanceRange = { 0.65f, 1.0f };
PaddedQuadratic g_dashCountCurve = { { 0.0f, 6.0f, 0.0f } };
ValueRange g_dashCountRange = { 5.0f, 16.0f };
PaddedQuadratic g_dashedOutlineFadeInAlphaCurve = { { 0.0f, 1.0f, 0.0f } };
PaddedQuadratic g_dashedOutlineFadeOutAlphaCurve = { { 1.0f, -1.0f, 0.0f } };

// What a splatter flies through: bees, the controllables (Sly, the machines and every agent), crabs and treasure
// chests.
s32 g_splatterIgnoredClasses[] = { CLASS_BEE, CLASS_CONTROLLABLE, CLASS_CRAB, CLASS_TREASURE_CHEST };

// A tumbling piece: its spin rate by its speed along its facing, and the speed it settles at.
PaddedQuadratic g_tumbleSpinCurve = { { 0.0f, -0.01f, 0.0f } };
ValueRange g_tumbleSpinRange = { -10.0f, 10.0f };
f32 g_tumbleForwardDrag = -1.0f;
f32 g_tumbleForwardSpeed = 200.0f;

ValueRange g_debrisLifeScaleRange = { 0.75f, 1.25f };
PaddedQuadratic g_debrisSpinSpeedCurve = { { 0.0f, 0.001f, 0.0f } };

// A glint: its alpha, size and roll by its age, its size and alpha by its distance.
PaddedQuadratic g_glintAlphaCurve = { { 0.0f, 4.0f, -4.0f } };
PaddedQuadratic g_glintSizeCurve = { { 0.25f, 3.0f, -3.0f } };
PaddedQuadratic g_glintRollCurve = { { 0.0f, 1.0f, 0.0f } };
PaddedQuadratic g_glintDistanceSizeCurve = { { 0.0f, 0.75f, 0.0f } };
ValueRange g_glintDistanceSizeRange = { 1.0f, 5.0f };
PaddedQuadratic g_glintDistanceAlphaCurve = { { 0.5f, 0.0f, 0.5f } };
ValueRange g_glintDistanceAlphaRange = { 0.5f, 1.0f };

// ---------------------------------------------------------------------------------------------
// The effect systems.

// Returns an effect system to put effects in: an exclusive one, or the world's shared one, which is taken from the
// free ones when there is none yet. Returns null when the world has no free one left.
EffectSystem* AcquireEffectSystem(World* world, s32 exclusive)
{
    if (exclusive == 0 && world->sharedEffectSystem) {
        return world->sharedEffectSystem;
    }
    EffectSystem* system = world->freeEffectSystems;
    if (system) {
        world->freeEffectSystems = system->nextFree;
        system->exclusive = exclusive;
        system->desc->addToParent(system);
        if (exclusive == 0) {
            world->sharedEffectSystem = system;
        }
    }
    return system;
}

// Initializer of the effect system: a collider that nothing touches and that does not fall, always awake, and drawn
// or not as a whole by the default draw distance.
void InitEffectSystem(EffectSystem* self)
{
    InitCollider(self);
    SetListLinkOffset(&self->effects, offsetof(Effect, next));
    self->flags = (self->flags & ~PLACED_FLAG_FADE_CULL_MODE_MASK) | PLACED_FLAG_FADE_CULL_WHOLE;
    self->bodyUntouchable = 1;
    self->gravityDisabled = 1;
    self->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
    ForceGroupOn(self);
}

// Takes the bounds margin of a spawner's settings.
void SetEffectSystemBoundsMargin(EffectSystem* self, SpawnSettings* settings)
{
    self->boundsMargin = settings->output.effects.boundsMargin;
}

// The effect system's unregister method: removes its effects and gives it back to the world.
void UnregisterEffectSystem(EffectSystem* self)
{
    ListWalk walk(&self->effects);
    while (Effect* effect = NextInList<Effect>(&walk)) {
        RemoveEffect(effect);
    }
    self->nextFree = self->world->freeEffectSystems;
    self->world->freeEffectSystems = self;
    if (self == self->world->sharedEffectSystem) {
        self->world->sharedEffectSystem = NULL;
    }
    UnregisterCollider(self);
}

// Makes all the spheres of an effect system one size.
static inline void SetEffectSystemRadius(EffectSystem* system, f32 radius)
{
    system->outerRadius = radius;
    system->sphereRadius = radius;
    system->boundRadius = radius;
    system->extentRadius = radius;
}

// The effect system's move method: moves every effect that has started, then fits the system's box and
// spheres around the effects' paths this frame, grown by boundsMargin.
void MoveEffectSystem(EffectSystem* self, f32 dt)
{
    ListWalk walk(&self->effects);
    // Move each started effect and take the box of its path this frame.
    self->boundsMin.x = self->boundsMin.y = self->boundsMin.z = F32_MAX;
    self->boundsMax.x = self->boundsMax.y = self->boundsMax.z = -F32_MAX;
    while (Effect* effect = NextInList<Effect>(&walk)) {
        if (effect->start <= g_gameClock.time) {
            effect->vt->move(effect, dt);
        }
        Vu0::Q(self->boundsMin) = Vu0::Min(Vu0::Q(self->boundsMin), Vu0::Min(Vu0::Q(effect->pos), Vu0::Q(effect->prevPos)));
        Vu0::Q(self->boundsMax) = Vu0::Max(Vu0::Q(self->boundsMax), Vu0::Max(Vu0::Q(effect->pos), Vu0::Q(effect->prevPos)));
    }
    if (self->boundsMargin != 0.0f) {
        Vec4 margin;
        Vu0::Q(margin) = Vu0::Splat(self->boundsMargin);
        Vu0::Q(self->boundsMin) = Vu0::Sub(Vu0::Q(self->boundsMin), Vu0::Q(margin));
        Vu0::Q(self->boundsMax) = Vu0::Add(Vu0::Q(self->boundsMax), Vu0::Q(margin));
    }
    Vec4 center;
    Vu0::Q(center) = Vu0::PointBetween(self->boundsMin, self->boundsMax, 0.5f);
    self->descriptor()->setPosition(self, &center);
    f32 radius = Vu0::Distance(center, self->boundsMax);
    SetEffectSystemRadius(self, radius);
}

// The effect system's bounds method. It has nothing to do, as MoveEffectSystem keeps the bounds.
void UpdateEffectSystemBounds(void) {}

// The effect system's update method: updates every effect that has started, then collides them. A frozen system,
// or one with no effects left, ends.
void UpdateEffectSystem(EffectSystem* self, f32 dt)
{
    ListWalk walk(&self->effects);
    while (Effect* effect = NextInList<Effect>(&walk)) {
        if (effect->start >= g_gameClock.time) {
            continue;
        }
        CountEffectUse(effect);
        effect->vt->update(effect, dt);
        ReleaseEffect(effect);
    }
    if ((self->flags & PLACED_FLAG_FROZEN) != 0 || IsListEmpty(&self->effects)) {
        self->desc->removeFromParent(self);
    } else {
        CollideEffects(self);
    }
    ResetRootRestFrames(self);
}

// Where an effect's path this frame crosses a collider.
struct EffectHits {
    ColliderSpan spans[4];

    ColliderSpan& operator[](s32 i) { return spans[i]; }
};

// Sweeps each effect of the walk that has started through a part; the first hit it accepts ends its tests.
static inline void SweepEffectsThroughPart(EffectSystem* self, Collider* part, ListFrame* walk)
{
    // Only the part of the tree near the system is tested; the query leaves its root last.
    FaceTreeNode* nearNodes;
    if (part->tree.count > 0) {
        nearNodes = (FaceTreeNode*)AllocateBackMemory(part->tree.cutNodeCapacity * sizeof(FaceTreeNode));
        if (ClassifySphereInFaceTree(part->tree.nodes, &self->worldPos, self->outerRadius, &nearNodes) != FACE_TREE_CUT) {
            return;
        }
        nearNodes--;
    } else {
        nearNodes = NULL;
    }
    while (Effect* effect = NextInList<Effect>(walk)) {
        if (effect->start >= g_gameClock.time) {
            continue;
        }
        EffectHits hits;
        s32 hitCount = CollectColliderSpansInCut(part, nearNodes, &effect->prevPos, &effect->pos, ARRAY_COUNT(hits.spans),
                                                 &hits[0]);
        for (s32 i = 0; i < hitCount; i++) {
            ColliderSpan* hit = &hits[i];
            if (hit->time[0] == 0.0f) {
                continue;
            }
            if (effect->vt->handleContact(effect, part, &hit->point[0], &hit->normal[0]) != 0) {
                break;
            }
        }
    }
}

// Collides an exclusive system's effects with the bodies near it, those its contact table lists: each started
// effect is swept from its previous point to its current one through every part, and its contact method is
// offered the hits on that part until it accepts one.
void CollideEffects(EffectSystem* self)
{
    if (self->exclusive != 1) {
        return;
    }
    for (ContactRow* contact = self->contacts->head; contact; contact = contact->next) {
        ListWalk partWalk(&contact->other->parts);
        if (contact->other->bodyUntouchable) {
            continue;
        }
        while (Collider* part = NextInList<Collider>(&partWalk)) {
            ListWalk effectWalk(&self->effects);
            if (part->partUntouchable && (part->desc->flags & CLASS_FLAG_LIQUID_VOLUME) == 0) {
                continue;
            }
            PushBackMemoryMark();
            SweepEffectsThroughPart(self, part, &effectWalk);
            PopBackMemoryMark();
        }
    }
    if (IsListEmpty(&self->effects)) {
        self->desc->removeFromParent(self);
    }
}

// The effect system's draw method: draws every effect that has started.
void DrawEffectSystem(EffectSystem* self, Camera* camera, FadedTransform* transform)
{
    ListWalk walk(&self->effects);
    while (Effect* effect = NextInList<Effect>(&walk)) {
        if (effect->start >= g_gameClock.time) {
            continue;
        }
        effect->vt->draw(effect, camera);
    }
}

// ---------------------------------------------------------------------------------------------
// What all kinds share.

// Returns the methods of an effect kind, or null for a number that is no kind.
const EffectMethods* GetEffectMethods(u32 kind)
{
    switch (kind) {
    case EFFECT_KIND_BASIC: return &g_basicEffectMethods;
    case EFFECT_KIND_DROPLET: return &g_dropletEffectMethods;
    case EFFECT_KIND_BUBBLE: return &g_bubbleEffectMethods;
    case EFFECT_KIND_RIPPLE: return &g_rippleEffectMethods;
    case EFFECT_KIND_GROWING: return &g_growingEffectMethods;
    case EFFECT_KIND_SHRINKING_FALL: return &g_shrinkingFallEffectMethods;
    case EFFECT_KIND_DROPPING: return &g_droppingEffectMethods;
    case EFFECT_KIND_SPARK: return &g_sparkEffectMethods;
    case EFFECT_KIND_SCALED: return &g_scaledEffectMethods;
    case EFFECT_KIND_TRAIL_SEGMENT: return &g_trailSegmentEffectMethods;
    case EFFECT_KIND_BLAST: return &g_blastEffectMethods;
    case EFFECT_KIND_SMOKE: return &g_smokeEffectMethods;
    case EFFECT_KIND_WIDE_TRAIL_SEGMENT: return &g_wideTrailSegmentEffectMethods;
    case EFFECT_KIND_SHORT_DROPLET: return &g_shortDropletEffectMethods;
    case EFFECT_KIND_FLASH_EMITTER: return &g_flashEmitterEffectMethods;
    case EFFECT_KIND_COLLECT_FLIGHT: return &g_collectFlightEffectMethods;
    case EFFECT_KIND_LONG_SPARK: return &g_longSparkEffectMethods;
    case EFFECT_KIND_DASHED_OUTLINE: return &g_dashedOutlineEffectMethods;
    case EFFECT_KIND_SPLATTER: return &g_splatterEffectMethods;
    case EFFECT_KIND_HIT_MARK: return &g_hitMarkEffectMethods;
    case EFFECT_KIND_TUMBLING: return &g_tumblingEffectMethods;
    case EFFECT_KIND_RAY: return &g_rayEffectMethods;
    case EFFECT_KIND_SHARD: return &g_shardEffectMethods;
    case EFFECT_KIND_DEBRIS: return &g_debrisEffectMethods;
    case EFFECT_KIND_GLINT: return &g_glintEffectMethods;
    case EFFECT_KIND_KEY_FLIGHT: return &g_keyFlightEffectMethods;
    case EFFECT_KIND_TRAIL_EMITTER: return &g_trailEmitterEffectMethods;
    default: return NULL;
    }
}

// Makes an effect of a kind in a system (the world's shared one when it is null). Returns null when none is
// free. The caller then calls the kind's init method.
Effect* CreateEffect(s32 kind, EffectSystem* system)
{
    if (!system) {
        system = AcquireEffectSystem(g_currentWorld, 0);
        if (!system) {
            return NULL;
        }
    }
    Effect* effect = (Effect*)PopFreeSlot(&system->world->effectPool);
    if (effect) {
        FillMemory(effect, 0, system->world->effectPool.size);
        effect->vt = GetEffectMethods(kind);
        effect->kind = kind;
        effect->system = system;
        AppendToList(&system->effects, effect);
        CountEffectUse(effect);
    }
    return effect;
}

// The init method of the kinds without one of their own, and the first step of the others': starts the effect at pos
// with a life of 1 s, and grows the system's spheres to reach it.
void InitEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    self->start = g_gameClock.time;
    self->life = 1.0f;
    self->target = target;
    self->sizeCurve.c[0] = scale;
    self->alphaCurve = g_defaultEffectAlphaCurve;
    self->prevPos = self->pos = *pos;
    CopyMat3(&self->rotation, &g_identityMatrix);
    EffectSystem* system = self->system;
    f32 dist = Vu0::Distance(self->pos, system->worldPos);
    if (system->extentRadius < dist) {
        SetEffectSystemRadius(system, dist);
    }
}

// Returns the fraction of an effect's life that is gone.
static inline f32 GetEffectLifeFraction(const Effect* self)
{
    return (g_gameClock.time - self->start) / self->life;
}

// Returns an effect's alpha when a fraction of its life is gone.
static inline f32 GetEffectAlpha(const Effect* self, f32 lifeFraction)
{
    return g_unitRange.Limit(self->alphaCurve.Eval(lifeFraction));
}

// Takes the effect out of its system; it is freed once nothing else uses it.
void RemoveEffect(Effect* self)
{
    RemoveFromList(&self->system->effects, self);
    ReleaseEffect(self);
}

// Adds a use of the effect (ReleaseEffect).
void CountEffectUse(Effect* self)
{
    self->uses++;
}

// Drops a use of the effect. When the last one goes it runs its kind's release method and its end
// callbacks, and is freed.
void ReleaseEffect(Effect* self)
{
    if (--self->uses != 0) {
        return;
    }
    if (self->vt->release) {
        self->vt->release(self);
    }
    // The hooks are detached first, so none of them sees the list it is being run from.
    ObjectCallback* hooks = self->endCallbacks;
    if (hooks) {
        self->endCallbacks = NULL;
        for (ObjectCallback* hook = hooks; hook; hook = hook->next) {
            hook->fn(hook->ctx, OBJECT_NOTIFY_EFFECT_ENDED, self);
        }
        ReleaseCallRecords(g_currentWorld, (QueuedCall*)hooks);
    }
    PushFreeSlot(&self->system->world->effectPool, self);
}

// The checkTarget method of most kinds: ends an effect inside its target.
void EndEffectInTarget(Effect* self, s32 inside)
{
    if (inside) {
        RemoveEffect(self);
    }
}

// Cuts the time the effect has left down to newRemaining, if it is longer, without a jump in its curves:
// life and start are changed so that the same fraction of its life is over.
void ShortenEffectLife(Effect* self, f32 newRemaining)
{
    f32 age = g_gameClock.time - self->start;
    f32 remaining = self->life - age;
    if (newRemaining < remaining) {
        f32 fractionLeft = remaining / self->life;
        self->life = newRemaining / fractionLeft;
        self->start = g_gameClock.time - (1.0f - fractionLeft) * self->life;
    }
}

// Carries an effect along with the liquid it touches: draws it toward the flow at the contact, leaves a ripple and soon
// ends it.
static inline void CarryEffectWithLiquid(Effect* self, PlacedObject* liquid, Vec4* point, f32 radius)
{
    Vec4 flow;
    GetLiquidFlowAtPoint((LiquidVolume*)liquid, point, &flow, NULL);
    Vu0::Vec vel =
        Vu0::MulAddX(Vu0::Vec::Of(self->velocity), Vu0::Sub(Vu0::Vec::Of(flow), Vu0::Vec::Of(self->velocity)),
                     Vu0::Vec::LoadScalar(g_liquidHitBlend));
    f32 duration = g_liquidHitDuration;
    Vu0::Q(self->velocity) = vel.q;
    Vu0::Q(self->velocityStep.acceleration) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(flow), vel), Vu0::Vec::Scalar(duration)).q;
    ShortenEffectLife(self, duration);
    SpawnRippleEffect(point, liquid, radius * g_liquidHitRippleScale);
}

// Returns a direction tilted by an amount along another, or along x when that one is almost 0.
static inline Vu0::Vec TiltDirection(Vu0::Vec direction, Vu0::Vec toward, f32 amount)
{
    Vu0::Vec scale;
    scale.q = Vu0::Scalar(amount);
    return Vu0::MulAddX(direction, Vu0::NormalizeOr(toward, Vu0::Vec::Of(g_unitXVector)), scale);
}

// Returns how much the velocity of a solid ball's point at arm from its center changes for each unit of an impulse along
// direction: by the ball's own motion, and by its turn. torque is arm crossed with direction.
static inline Vu0::Vec GetVelocityPerImpulse(Vu0::Vec direction, Vu0::Vec torque, Vu0::Vec arm, f32 radius)
{
    return Vu0::MulAddX(direction, Vu0::Cross(torque, arm), Vu0::Vec::Scalar(BALL_INVERSE_INERTIA / (radius * radius)));
}

// Returns the size of the impulse after which a velocity's part along the normal is -bounce times what it was.
static inline f32 GetBounceImpulse(Vu0::Vec velocity, Vu0::Vec velocityPerImpulse, Vu0::Vec normal, f32 bounce)
{
    return Vu0::ToFpuFloat(Vu0::Dot(velocity, normal)) * (-1.0f - bounce)
         / Vu0::ToFpuFloat(Vu0::Dot(velocityPerImpulse, normal));
}

// The contact method of most kinds. In a liquid volume the effect is carried along with the liquid,
// leaves a ripple and soon ends. Off anything else it bounces as a solid ball that touches at its
// object's vertex deepest in the surface (or at the ball's own point): one impulse along the normal, one
// tilted by the friction against the slide, blended where the slide stops. It leaves with at least
// g_effectMinReboundSpeed upward. Always takes the contact.
s32 HandleEffectContact(Effect* self, PlacedObject* other, Vec4* point, Vec4* normal)
{
    f32 radius;
    f32 bounce;
    f32 friction;
    if (self->kind == EFFECT_KIND_DEBRIS) {
        radius = self->radius;
        bounce = self->bounce;
        friction = self->friction;
    } else {
        radius = ((PlacedObject*)self->object)->boundRadius;
        bounce = EFFECT_BOUNCE;
        friction = EFFECT_FRICTION;
    }
    f32 lifeFraction = GetEffectLifeFraction(self);
    radius *= self->sizeCurve.Eval(lifeFraction);
    if (other->desc->flags & CLASS_FLAG_LIQUID_VOLUME) {
        CarryEffectWithLiquid(self, other, point, radius);
        return 1;
    }
    // The lever arm from the center to the touching point.
    Collider* shape = (Collider*)self->object;
    Vu0::Vec n = Vu0::Vec::Of(*normal);
    Vu0::Vec arm;
    if (shape->desc->flags & CLASS_FLAG_COLLIDER) {
        // The mesh vertex lowest along the normal, in the effect's own frame.
        Vec4 localNormal;
        Vu0::Set(localNormal, Vu0::RotateTransposed(self->rotation, n));
        Vec4 vertex;
        Vec4* end = shape->mesh.verts + shape->mesh.vertCount;
        Vec4 deepest;
        deepest = g_zeroVector;
        f32 deepestDot = F32_MAX;
        for (Vec4* v = shape->mesh.verts; v < end; v++) {
            vertex = *v;
            f32 dot = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(localNormal), Vu0::Vec::Of(vertex)));
            if (dot < deepestDot) {
                deepest = vertex;
                deepestDot = dot;
            }
        }
        arm = Vu0::RotateXyz(self->rotation, Vu0::Vec::Of(deepest));
    } else {
        arm = Vu0::MulX(n, Vu0::Vec::Scalar(-radius));
    }
    // First impulse, along the normal. rel is the velocity at the touching point relative to the surface.
    Vu0::Vec dir1 = n;
    Vu0::Vec torque1 = Vu0::Cross(arm, dir1);
    Vec4 surfaceVel;
    ComputeObjectMotionInFrame(other, NULL, point, &surfaceVel, NULL, NULL, NULL);
    radius = MaxF(EFFECT_MIN_BOUNCE_RADIUS, radius);
    Vu0::Vec turn = Vu0::Cross(Vu0::Vec::Of(self->spin), arm);
    Vu0::Vec rel = Vu0::Sub(Vu0::Add(Vu0::Vec::Of(self->velocity), turn), Vu0::Vec::Of(surfaceVel));
    Vu0::Vec perImpulse1 = GetVelocityPerImpulse(dir1, torque1, arm, radius);
    f32 impulse1 = GetBounceImpulse(rel, perImpulse1, n, bounce);
    Vu0::Vec after1 = Vu0::MulAddX(rel, perImpulse1, Vu0::Vec::Scalar(impulse1));
    Vu0::Vec slide1 = Vu0::PartAcross(after1, n);
    // Second impulse: the normal tilted by -friction along the slide that would be left.
    Vu0::Vec dir2 = TiltDirection(n, slide1, -friction);
    Vu0::Vec torque2 = Vu0::Cross(arm, dir2);
    Vu0::Vec perImpulse2 = GetVelocityPerImpulse(dir2, torque2, arm, radius);
    f32 impulse2 = GetBounceImpulse(rel, perImpulse2, n, bounce);
    Vu0::Vec after2 = Vu0::MulAddX(rel, perImpulse2, Vu0::Vec::Scalar(impulse2));
    Vu0::Vec slide2 = Vu0::PartAcross(after2, n);
    // Blend the two at the point of the segment slide1-slide2 nearest no slide at all.
    Vec4 slideA;
    Vec4 slideB;
    Vu0::Set(slideA, slide1);
    Vu0::Set(slideB, slide2);
    f32 along;
    f32 distance;
    MeasurePointToSegment(&g_zeroVector, &slideA, &slideB, &along, &distance);
    f32 blended1 = (1.0f - along) * impulse1;
    f32 blended2 = along * impulse2;
    Vu0::Set(self->velocity, Vu0::Add(Vu0::Vec::Of(self->velocity),
                                      Vu0::MulXSum(dir1, Vu0::Vec::Scalar(blended1), dir2, Vu0::Vec::Scalar(blended2))));
    Vu0::V(self->spin) = Vu0::MulAddX(Vu0::Vec::Of(self->spin),
                                      Vu0::MulXSum(torque1, Vu0::Vec::Scalar(blended1), torque2, Vu0::Vec::Scalar(blended2)),
                                      Vu0::Vec::Scalar(BALL_INVERSE_INERTIA / (radius * radius)));
    // A weak rebound is lifted to the least upward speed, and the effect soon ends.
    if (self->velocity.z < g_effectMinReboundSpeed) {
        self->velocity.z = g_effectMinReboundSpeed;
        ShortenEffectLife(self, g_effectWeakReboundLife);
    }
    // Push it out of the surface, one unit past the contact point.
    f32 depth = MaxF(Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(*point), Vu0::Vec::Of(self->pos)), n)), 0.0f) + 1.0f;
    Vu0::Set(self->pos, Vu0::MulAddX(Vu0::Vec::Of(self->pos), n, Vu0::Vec::Scalar(depth)));
    return 1;
}

// The move method of most kinds: turns the effect by its spin and moves it by its velocity, each with
// its drag.
void MoveEffect(Effect* self, f32 dt)
{
    if (!IsSpinNegligible(&self->spin)) {
        Vec4 axis;
        Mat3 turn;
        Mat3 turned;
        Vu0::Q(self->spin) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar(self->spinDrag * dt + 1.0f));
        f32 rate = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->spin)));
        if (rate > 0.0001f) {
            Vu0::Q(axis) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar(1.0f / rate));
            BuildAxisAngleMatrix(&axis, rate * dt, &turn);
            MulRotationInto(&turned, turn, self->rotation);
            self->rotation = turned;
        }
    }
    self->prevPos = self->pos;
    if (!IsVelocityNegligible(&self->velocity) || !IsAccelerationNegligible(&self->velocityStep.acceleration)) {
        Mat4A step;
        BuildVelocityStepMatrix(&self->velocityStep, dt, &step);
        u128 velocity = Vu0::Transform(step, Vu0::Q(self->velocity), 1.0f);
        Vu0::Q(self->velocity) = velocity;
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), velocity, Vu0::Scalar(dt));
    }
}

// The update method of most kinds: removes the effect at the end of its life. In a shared system, which
// does not collide its effects, it tells the kind whether the effect is inside its target.
void UpdateEffect(Effect* self, f32 dt)
{
    if (self->life < g_gameClock.time - self->start) {
        RemoveEffect(self);
        return;
    }
    if (self->system->exclusive == 1) {
        return;
    }
    if (!self->target || !self->target->tree.nodes) {
        return;
    }
    s32 inside = IsObjectAttached(self->target) && FindFaceTreeNodeForPoint(&self->pos, self->target->tree.nodes) != NULL;
    self->vt->checkTarget(self, inside);
}

// Queues the model parts of the object that an effect shows, for a transform.
static inline void QueueEffectModel(const Effect* self, Camera* cam, FadedTransform* draw)
{
    PlacedObject* model = (PlacedObject*)self->object;
    model->descriptor()->queueModelParts(model, cam, draw);
}

// Draws an effect as its object at a place, with the alpha and size its curves give, faded by its
// distance; an object with a drop shadow gets it too. Returns 0 when the effect has no life or is too far away.
s32 DrawEffectAt(Effect* self, Camera* cam, Vec4* pos, const Mat3* rot)
{
    PlacedObject* object = (PlacedObject*)self->object;
    if (!object) {
        return 1;
    }
    if (self->life <= 0.0f) {
        return 0;
    }
    // Alpha and size at this point of its life; skip it when outside the view or faded out.
    f32 lifeFraction = GetEffectLifeFraction(self);
    f32 alpha = GetEffectAlpha(self, lifeFraction);
    f32 size = self->sizeCurve.Eval(lifeFraction);
    f32 radius = object->boundRadius * size;
    u128 fromCamera = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(cam->position));
    if (!IsSphereInFrustum(cam, fromCamera, radius)) {
        return 1;
    }
    f32 fade;
    if (ComputeCameraDistanceFade(cam, fromCamera, &fade, radius, object->outerFadeDistance) == 0) {
        return 0;
    }
    if (alpha < 0.0001f && size < 0.0001f) {
        return 1;
    }
    // Queue the object's model parts with the scaled transform.
    Vec4 scale;
    Vu0::Q(scale) = Vu0::Splat(size);
    FadedTransform draw;
    BuildScaledTransformMatrix(pos, rot, &scale, &draw.matrix);
    draw.outerFade = alpha * fade;
    draw.innerFade = 1.0f;
    object->descriptor()->queueModelParts(object, cam, &draw);
    f32 shadowRadiusScale = object->shadowRadiusScale;
    if (shadowRadiusScale > 0.0f) {
        object->shadowRadiusScale = shadowRadiusScale * size;
        QueueObjectShadow(object, cam, &draw);
        object->shadowRadiusScale = shadowRadiusScale;
    }
    return 1;
}

// The draw method of most kinds: draws the effect at its place, which its oscillator, if any, moves. An
// effect with no life or too far away is removed.
void DrawEffect(Effect* self, Camera* camera)
{
    Vec4 shakenPos;
    Mat3 shakenRot;
    Vec4* drawPos;
    Mat3* drawRot;
    if (self->oscillator) {
        ComputeOscillatorDisplacement(self->oscillator, MIN_WAVELENGTH_FELT, &self->pos, self->rotation.r, &shakenPos,
                                      shakenRot.r, NULL);
        drawPos = &shakenPos;
        drawRot = &shakenRot;
    } else {
        drawPos = &self->pos;
        drawRot = &self->rotation;
    }
    if (DrawEffectAt(self, camera, drawPos, drawRot) == 0) {
        RemoveEffect(self);
    }
}

// Registers a listener, whose notification method is called when the effect ends.
void AddEffectListener(Effect* effect, BaseObject* listener)
{
    AddCallbackNode(g_currentWorld, &effect->endCallbacks, (NotificationFn)listener->desc->handleNotification, listener);
}

// Registers a function to be called with the payload when the effect ends.
void AddEffectCallback(Effect* effect, NotificationFn fn, void* payload)
{
    AddCallbackNode(g_currentWorld, &effect->endCallbacks, fn, payload);
}

// Removes a callback that AddEffectCallback registered.
void RemoveEffectCallback(Effect* effect, NotificationFn fn, void* payload)
{
    RemoveCallbackNode(g_currentWorld, &effect->endCallbacks, fn, payload);
}

// ---------------------------------------------------------------------------------------------
// Droplets, bubbles and ripples.

// A drop of water, which falls for up to 5 s.
void InitDropletEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->life = 5.0f;
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_DROPLET_EFFECT];
    self->velocityStep.acceleration = g_currentWorld->gravity;
}

// A droplet back inside its target, the liquid it came from, ends and leaves a ripple where it crossed
// the surface; the ripple rides the liquid's oscillator.
void EndDropletInTarget(Effect* self, s32 inside)
{
    if (inside != 0) {
        ColliderSpan crossings[16];
        crossings[0].point[0] = self->pos;
        if (self->target->tree.nodes) {
            CollectFaceTreeSpans(self->target->tree.nodes, &self->prevPos, &self->pos, NULL, ARRAY_COUNT(crossings), crossings);
        }
        Effect* ripple = CreateEffect(EFFECT_KIND_RIPPLE, NULL);
        if (ripple) {
            ripple->vt->init(ripple, &crossings[0].point[0], 40.0f, NULL);
            ripple->life = 0.75f;
            ripple->sizeCurve.c[1] = 30.0f;
            if (self->target->model.oscillatedParts) {
                ripple->oscillator = self->target->model.oscillatedParts->oscillator;
            }
        }
        RemoveEffect(self);
    }
}

// A bubble: like a droplet, smaller, rising gently against a strong drag.
void InitBubbleEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitDropletEffect(self, pos, scale, target);
    self->sizeCurve.c[0] = 0.33f;
    Vu0::Q(self->velocityStep.acceleration) = Vu0::MulX(Vu0::Q(g_currentWorld->gravity), Vu0::Scalar(-0.2f));
    self->velocityStep.drag = -8.0f;
}

// A moving bubble wobbles: in a share of its frames (BUBBLE_DRIFT_CHANCE) it is pushed sideways in a random direction,
// the harder the lower the roll.
void MoveBubbleEffect(Effect* self, f32 dt)
{
    MoveEffect(self, dt);
    f32 roll = RandomFraction();
    // A bubble that stands still does not drift.
    bool drift = !IsVectorNegligible(Vu0::Q(self->velocity), 0.0001f) && roll < BUBBLE_DRIFT_CHANCE;
    if (drift) {
        Vec4 heading = self->velocity;
        Vec4 side[2];
        Vu0::Q(heading) = Vu0::Normalize(Vu0::Q(heading));
        BuildPerpendicularPair(&heading, side, &g_unitXVector, &g_unitZVector);
        // roll over the chance runs from 0 to 1 over the frames that drift.
        f32 speed = RandomFloatInRange(100.0f, (1.0f - roll * (1.0f / BUBBLE_DRIFT_CHANCE)) * 300.0f + 100.0f);
        f32 sine;
        f32 cosine;
        ComputeSinCos(RandomFloatInRange(0.0f, TWO_PI), &sine, &cosine);
        Vec4 push;
        Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(side[0]), Vu0::Scalar(sine * speed), Vu0::Q(side[1]), Vu0::Scalar(cosine * speed));
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(push), Vu0::Scalar(dt));
    }
}

// A bubble that has left the liquid ends in a ripple.
void EndBubbleOutsideTarget(Effect* self, s32 inside)
{
    EndDropletInTarget(self, inside == 0);
}

// A ripple, which grows from its size, at most 200, by 0.6 of it over its life.
void InitRippleEffect(Effect* self, const Vec4* pos, f32 size, Collider* target)
{
    InitEffect(self, pos, size, target);
    f32 capped = MinF(200.0f, size);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_RIPPLE_EFFECT];
    self->sizeCurve.c[0] = capped;
    self->sizeCurve.c[1] = capped * 0.6f;
}

// ---------------------------------------------------------------------------------------------
// Simple effects: growing, falling, dropping, sparks and scaled ones.

// An effect that grows for 3 s.
void InitGrowingEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->life = 3.0f;
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_GROWING_EFFECT];
    self->sizeCurve.c[1] = 0.6f;
}

// An effect that falls and shrinks for 2 s.
void InitShrinkingFallEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->life = 2.0f;
    self->velocityStep.acceleration = g_currentWorld->gravity;
    self->sizeCurve.c[2] = -1.0f;
}

// An effect that hangs for a moment and then drops, 0.5 s in all.
void InitDroppingEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_DROPPING_EFFECT];
    self->life = 0.5f;
}

// Starts the drop after DROPPING_EFFECT_HANG_TIME. When the effect's target has left the world, its nearest parent
// still there takes its place.
void UpdateDroppingEffect(Effect* self, f32 dt)
{
    while (self->target && !IsObjectAttached(self->target)) {
        self->target = (Collider*)self->target->parent;
    }
    if (g_gameClock.time - self->start > DROPPING_EFFECT_HANG_TIME) {
        self->velocityStep.drag = -8.0f;
        Vu0::Q(self->velocityStep.acceleration) = Vu0::MulX(Vu0::Q(g_currentWorld->gravity), Vu0::Scalar(0.5f));
    }
    UpdateEffect(self, dt);
}

// Draws a dropping effect, with a thin beam behind it while it moves fast.
void DrawDroppingEffect(Effect* self, Camera* camera)
{
    DrawEffect(self, camera);
    u128 step = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(self->prevPos));
    if (Vu0::ToFloat(Vu0::Dot(step, step)) > 10.0f * 10.0f) {
        f32 lifeFraction = GetEffectLifeFraction(self);
        f32 alpha = GetEffectAlpha(self, lifeFraction);
        DrawBeamBetweenPoints((PlacedObject*)g_currentWorld->keyedObjects[WORLD_KEYED_BEAM_EFFECT], camera, &self->prevPos,
                              &self->pos, 0.1f, alpha);
    }
}

// A dropping effect ends inside its target.
void EndDroppingEffectInTarget(Effect* self, s32 inside)
{
    if (inside != 0) {
        RemoveEffect(self);
    }
}

// A spark, a short beam along its velocity for 0.25 s.
void InitSparkEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->life = 0.25f;
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_SPARK_EFFECT];
    self->alphaCurve = g_constantOneCurve;
    self->tailTime = 0.05f;
}

// Draws a spark as a beam from where it was up to tailTime ago to where it is. A spark whose alpha or
// width has come down to 0 is removed.
void DrawSparkEffect(Effect* self, Camera* camera)
{
    f32 age = g_gameClock.time - self->start;
    f32 tailTime = self->tailTime;
    if (age < tailTime) {
        tailTime = age;
    }
    Vec4 tail;
    Vu0::Q(tail) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(-tailTime));
    f32 lifeFraction = age / self->life;
    f32 alpha = GetEffectAlpha(self, lifeFraction);
    f32 width = self->sizeCurve.Eval(lifeFraction);
    if (alpha <= 0.0f || width <= 0.0f) {
        RemoveEffect(self);
    } else {
        DrawBeamBetweenPoints((PlacedObject*)self->object, camera, &tail, &self->pos, width, alpha);
    }
}

// An effect that swells from half its size to all of it and back, and fades out, in 0.5 s.
void InitScaledEffect(Effect* self, const Vec4* pos, f32 size, Collider* target)
{
    InitEffect(self, pos, size, target);
    self->life = 0.5f;
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_SCALED_EFFECT];
    StoreScaledQuadword(&self->sizeCurve, size, &g_scaledEffectSizeCurve);
}

// ---------------------------------------------------------------------------------------------
// Trail segments.

// A trail segment, a beam that narrows and fades out over 0.35 s.
void InitTrailSegment(Effect* self, const Vec4* pos, f32 width, Collider* target)
{
    InitEffect(self, pos, width, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_BEAM_EFFECT];
    self->velocityStep.drag = -15.0f;
    self->alphaCurve = g_trailSegmentAlphaCurve;
    self->life = 0.35f;
    StoreScaledQuadword(&self->sizeCurve, width, &g_trailSegmentSizeCurve);
}

// Lets go of the segment's anchor.
void ReleaseTrailSegment(Effect* self)
{
    SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, NULL);
}

// Changes what a trail segment's far end follows. The segment starts where its new anchor is and is told
// when that ends; a segment left fixed stops, its far end where its old anchor was (or, for an object
// anchor, at the point given as the target).
// Bug: TRAIL_ANCHOR_NEXT_SEGMENT does not store the next segment, so the far end keeps to the effect that was the
// anchor (after an object, anchorEffect is null).
void SetTrailSegmentAnchor(Effect* self, s32 anchor, void* target)
{
    if (self->anchor == anchor) {
        return;
    }
    // Let go of the old anchor.
    switch (self->anchor) {
    case TRAIL_ANCHOR_EFFECT:
        RemoveEffectCallback(self->anchorEffect, (NotificationFn)OnTrailAnchorEnded, self);
        if (anchor == TRAIL_ANCHOR_FIXED) {
            self->prevPos = self->anchorEffect->pos;
        }
        break;
    case TRAIL_ANCHOR_OBJECT: {
        self->anchorObject->desc->removeCallback(self->anchorObject, (NotificationFn)OnTrailAnchorEnded, self);
        if (anchor == TRAIL_ANCHOR_FIXED) {
            if (target) {
                self->prevPos = *(Vec4*)target;
            } else {
                self->prevPos = self->anchorObject->worldPos;
            }
        }
        break;
    }
    }
    self->anchor = anchor;
    // Take the new anchor: start at its position and velocity, and be told when it ends.
    switch (anchor) {
    case TRAIL_ANCHOR_EFFECT: {
        Effect* effect = (Effect*)target;
        self->pos = effect->pos;
        self->velocity = effect->velocity;
        self->anchorEffect = effect;
        AddEffectCallback(effect, (NotificationFn)OnTrailAnchorEnded, self);
        break;
    }
    case TRAIL_ANCHOR_OBJECT: {
        PlacedObject* object = (PlacedObject*)target;
        self->pos = object->worldPos;
        self->velocity = object->velocity;
        self->anchorObject = object;
        object->desc->addCallback(object, (NotificationFn)OnTrailAnchorEnded, self);
        break;
    }
    case TRAIL_ANCHOR_FIXED:
        Vu0::Q(self->velocity) = Vu0::Zero();
        break;
    }
}

// Lays the next piece of a trail: a new segment, which starts where the anchor is now, takes over the anchor, and this
// one is anchored to it (but see SetTrailSegmentAnchor). With no effect free the segment is left fixed.
void SplitTrailSegment(Effect* self)
{
    Effect* next = CreateEffect(EFFECT_KIND_TRAIL_SEGMENT, NULL);
    if (next) {
        next->vt->init(next, &self->pos, 0.0f, NULL);
        next->object = self->object;
        next->velocityStep.drag = self->velocityStep.drag;
        next->alphaCurve = self->alphaCurve;
        next->life = self->life;
        // Behind an effect, the new segment's width is this one's times how much the effect has grown
        // since this one started, and it tapers to nothing. Behind an object the size curve is passed on
        // unchanged.
        void* anchor;
        if (self->anchor == TRAIL_ANCHOR_EFFECT) {
            Effect* effect = self->anchorEffect;
            anchor = effect;
            f32 fraction = (self->start - effect->start) / effect->life;
            f32 width = self->sizeCurve.c[0] / effect->sizeCurve.Eval(fraction);
            fraction = (g_gameClock.time - effect->start) / effect->life;
            width *= effect->sizeCurve.Eval(fraction);
            next->sizeCurve.c[0] = width;
            next->sizeCurve.c[1] = -width;
        } else {
            next->sizeCurve = self->sizeCurve;
            anchor = self->anchorObject;
        }
        SetTrailSegmentAnchor(next, self->anchor, anchor);
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_NEXT_SEGMENT, next);
    } else {
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, NULL);
    }
}

// Moves the segment. When its anchor slows below TRAIL_MIN_ANCHOR_SPEED or, for an object, enters a liquid,
// the segment is left fixed; once the anchor is TRAIL_SEGMENT_LENGTH away the next piece is laid.
void MoveTrailSegment(Effect* self, f32 dt)
{
    Vu0::Q(self->velocity) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(self->velocityStep.drag * dt + 1.0f),
                                          Vu0::Q(self->velocityStep.acceleration), Vu0::Scalar(dt));
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
    Vec4* anchorVel;
    Vec4* anchorPos;
    switch (self->anchor) {
    case TRAIL_ANCHOR_FIXED:
        Vu0::Q(self->prevPos) = Vu0::MulAddX(Vu0::Q(self->prevPos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
        return;
    case TRAIL_ANCHOR_EFFECT:
        anchorPos = &self->anchorEffect->pos;
        anchorVel = &self->anchorEffect->velocity;
        break;
    case TRAIL_ANCHOR_OBJECT: {
        PlacedObject* object = self->anchorObject;
        if (object->flags & PLACED_FLAG_IN_LIQUID) {
            SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, NULL);
            return;
        }
        anchorPos = &object->worldPos;
        anchorVel = &object->velocity;
        break;
    }
    default:
        return;
    }
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(*anchorVel), Vu0::Q(*anchorVel))) < TRAIL_MIN_ANCHOR_SPEED * TRAIL_MIN_ANCHOR_SPEED) {
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, NULL);
        return;
    }
    u128 gap = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(*anchorPos));
    if (Vu0::ToFloat(Vu0::Dot(gap, gap)) > TRAIL_SEGMENT_LENGTH * TRAIL_SEGMENT_LENGTH) {
        SplitTrailSegment(self);
    }
}

// Draws a beam from the segment to its far end, and removes it once it has faded.
void DrawTrailSegment(Effect* self, Camera* cam)
{
    PlacedObject* object = (PlacedObject*)self->object;
    if (!object) {
        RemoveEffect(self);
        return;
    }
    f32 radius = object->boundRadius;
    u128 fromCamera = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(cam->position));
    f32 fade;
    bool visible = IsSphereInFrustum(cam, fromCamera, radius)
        && ComputeCameraDistanceFade(cam, fromCamera, &fade, radius, object->outerFadeDistance) != 0;
    if (!visible) {
        return;
    }
    f32 lifeFraction = GetEffectLifeFraction(self);
    f32 alpha = GetEffectAlpha(self, lifeFraction);
    f32 size = self->sizeCurve.Eval(lifeFraction);
    if (alpha > 0.0001f && size > 0.0001f) {
        Vec4* farEnd;
        switch (self->anchor) {
        case TRAIL_ANCHOR_EFFECT:
        case TRAIL_ANCHOR_NEXT_SEGMENT:
            farEnd = &self->anchorEffect->pos;
            break;
        case TRAIL_ANCHOR_OBJECT:
            farEnd = &self->anchorObject->worldPos;
            break;
        case TRAIL_ANCHOR_FIXED:
            farEnd = &self->prevPos;
            break;
        }
        DrawBeamBetweenPoints((PlacedObject*)self->object, cam, &self->pos, farEnd, size * TRAIL_WIDTH_PER_SIZE, alpha * fade);
        return;
    }
    RemoveEffect(self);
}

// The callback a trail segment registers with its anchor. The segment is left fixed when the anchor ends,
// touches a liquid or is moved to another place; in the last case its far end stays where the anchor was.
void OnTrailAnchorEnded(Effect* self, s32 kind, void* arg)
{
    switch (kind) {
    case OBJECT_NOTIFY_DETACHED:
    case OBJECT_NOTIFY_CONTACT_BEGAN:
    case OBJECT_NOTIFY_EFFECT_ENDED:
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, NULL);
        break;
    case OBJECT_NOTIFY_MOVED:
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, &((MoveNotice*)arg)->before);
        break;
    }
}

// ---------------------------------------------------------------------------------------------
// Blasts and smoke, and the wide trail segment and the short droplet.

// A blast, a flash that grows for 0.25 s.
void InitBlastEffect(Effect* self, const Vec4* pos, f32 size, Collider* target)
{
    InitEffect(self, pos, size, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_BLAST_EFFECT];
    self->life = 0.25f;
    StoreScaledQuadword(&self->sizeCurve, size, &g_blastEffectSizeCurve);
    self->alphaCurve = g_blastEffectAlphaCurve;
}

// A blast makes a puff of smoke BLAST_SMOKE_DELAY after it starts.
void UpdateBlastEffect(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    f32 sinceSpawn = g_gameClock.time - self->start - BLAST_SMOKE_DELAY;
    if (sinceSpawn >= 0.0f && sinceSpawn < dt) {
        // The size the blast was given: g_blastEffectSizeCurve scales it by -1 in the curve's last coefficient.
        f32 size = -self->sizeCurve.c[2];
        Effect* smoke = CreateEffect(EFFECT_KIND_SMOKE, NULL);
        if (smoke) {
            smoke->vt->init(smoke, &self->pos, size, NULL);
        }
    }
}

// A puff of smoke, which rises slowly and grows for 3 s.
void InitSmokeEffect(Effect* self, const Vec4* pos, f32 size, Collider* target)
{
    InitEffect(self, pos, size, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_SMOKE_PUFF];
    self->life = 3.0f;
    self->alphaCurve = g_smokeEffectAlphaCurve;
    self->sizeCurve.c[1] = self->sizeCurve.c[0] * 0.25f;
    self->velocityStep.acceleration = g_smokeEffectAcceleration;
    self->velocityStep.drag = -1.0f;
}

// A trail segment that widens first.
void InitWideTrailSegment(Effect* self, const Vec4* pos, f32 size, Collider* target)
{
    InitTrailSegment(self, pos, size, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_WIDE_TRAIL_EFFECT];
    self->velocityStep.drag = -15.0f;
    self->alphaCurve = g_wideTrailAlphaCurve;
    StoreScaledQuadword(&self->sizeCurve, size, &g_wideTrailSizeCurve);
}

// A droplet that lasts 0.5 s.
void InitShortDropletEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_DROPLET_EFFECT];
    self->life = 0.5f;
    self->velocityStep.acceleration = g_currentWorld->gravity;
}

// ---------------------------------------------------------------------------------------------
// Collect flights and flash emitters.

// Something just collected, which flies to its place on the screen: it starts where pos appears on the
// screen, with a random velocity.
void InitCollectFlightEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    const CollectFlightParams* params = self->params;
    ProjectPointToCamera(g_camera, pos, &self->cameraPoint);
    f32 x = RandomFloatInRange(params->minStartVelocity.x, params->maxStartVelocity.x);
    f32 y = RandomFloatInRange(params->minStartVelocity.y, params->maxStartVelocity.y);
    f32 z = RandomFloatInRange(params->minStartVelocity.z, params->maxStartVelocity.z);
    self->life = g_collectFlightLife;
    Vu0::Q(self->velocity) = Vu0::FromFloats(x, y, z);
    self->alphaCurve = g_constantOneCurve;
    self->sizeCurve = params->sizeCurve;
}

// Steers the flight along a curve that ends at its place on the screen at the end of its life.
void MoveCollectFlightEffect(Effect* self, f32 dt)
{
    Vec4 newPoint;
    f32 timeLeft = MaxF(self->start + self->life - g_gameClock.time, dt);
    Vec4 newVelocity;
    EvaluateHermiteVectorSegment(timeLeft, dt, 1.0f, &self->cameraPoint, &self->velocity, &self->params->endPoint,
                                 &self->params->endVelocity, &newPoint, &newVelocity, NULL);
    self->cameraPoint = newPoint;
    self->velocity = newVelocity;
    UnprojectCameraPoint(g_camera, &newPoint, &self->pos);
}

// Draws the flight's object, which turns toward the camera's own axes as it goes and spins once about
// spinAxis.
void DrawCollectFlightEffect(Effect* self, Camera* cam)
{
    Vec4 point;
    Mat3 toCamera;
    Mat3 follow;
    Mat3 spin;
    Mat3 out;
    Vec4 axis;

    UnprojectCameraPoint(cam, &self->cameraPoint, &point);
    ComputeTurnBetweenRotations(&self->rotation, &cam->rotationMatrix, &toCamera);
    f32 angle;
    ConvertMatrixToAxisAngle(&toCamera, &angle, &axis);
    f32 lifeFraction = GetEffectLifeFraction(self);
    BuildAxisAngleMatrix(&axis, angle * lifeFraction, &follow);
    BuildAxisAngleMatrix(&self->params->spinAxis, (2.0f * lifeFraction) * PI, &spin);
    out = MulRotationByRow(MulRotation(follow, spin), self->rotation);
    DrawEffectAt(self, cam, &point, &out);
}

// At the end of the flight the player gets what was collected (onArrive).
void UpdateCollectFlightEffect(Effect* self, f32 dt)
{
    if (self->life < g_gameClock.time - self->start) {
        RemoveEffect(self);
        self->params->onArrive(self->source);
    }
}

// A flash emitter, which goes around its host until its last flash. Its distance and turn rate change over the
// first 2 s.
void InitFlashEmitterEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->alphaCurve = g_constantOneCurve;
    self->life = 2.0f;
}

// Springs the emitter toward a distance from its host (x) and a turn rate that both follow its age. The
// y of its velocity is that turn rate, and moves nothing.
void MoveFlashEmitterEffect(Effect* self, f32 dt)
{
    Vec4 toPoint, toRate, motion, targetPoint, targetRate;
    Quadratic16 pointCurve = { 125.0f, -25.0f, 0.0f };
    Quadratic16 rateCurve = { 20.0f, 20.0f, 0.0f };
    f32 lifeFraction = ClampBetween(GetEffectLifeFraction(self), 0.0f, 1.0f);
    Vu0::Q(targetPoint) = Vu0::FromFloats(pointCurve.Eval(lifeFraction), 0.0f, 0.0f);
    Vu0::Q(targetRate) = Vu0::FromFloats(0.0f, rateCurve.Eval(lifeFraction), 0.0f);
    // A spring toward the point (stiffness 25) damped toward the rate (10).
    Vu0::Q(toPoint) = Vu0::Sub(Vu0::Q(targetPoint), Vu0::Q(self->pos));
    Vu0::Q(toRate) = Vu0::Sub(Vu0::Q(targetRate), Vu0::Q(self->velocity));
    Vu0::Q(toRate) = Vu0::MulXSum(Vu0::Q(toPoint), Vu0::Scalar(25.0f), Vu0::Q(toRate), Vu0::Scalar(10.0f));
    Vu0::Q(self->velocity) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(toRate), Vu0::Scalar(dt));
    // Move by the velocity without its turn rate.
    motion = self->velocity;
    motion.y = 0.0f;
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(motion), Vu0::Scalar(dt));
}

// Stores where a flash emitter is in the world when it is turned by rotation around its host.
static inline void GetFlashEmitterPosition(const Effect* self, const Mat3& rotation, Vec4& pos)
{
    Vu0::Set(pos, Vu0::Rotate(rotation, Vu0::Vec::Of(self->pos)));
    Vu0::Set(pos, Vu0::Add(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->host->worldPos)));
}

// Turns the emitter around its host. Each time it comes round from the far side of the host to the camera's it makes
// a flash, but not in the first 0.5 s; after the last one it ends.
void UpdateFlashEmitterEffect(Effect* self, f32 dt)
{
    Mat3 turn;
    BuildAxisAngleMatrix(&g_unitZVector, self->velocity.y * dt, &turn);
    Mat3 turned;
    MulRotationInto(&turned, turn, self->rotation);
    bool flash = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rotation.r[0]), Vu0::Q(g_camera->forward))) > 0.0f
        && Vu0::ToFloat(Vu0::Dot(Vu0::Q(turned.r[0]), Vu0::Q(g_camera->forward))) <= 0.0f
        && g_gameClock.time - self->start > 0.5f;
    if (flash) {
        Vec4 pos;
        GetFlashEmitterPosition(self, turned, pos);
        Effect* flashEffect = CreateEffect(EFFECT_KIND_COLLECT_FLIGHT, NULL);
        if (flashEffect) {
            // Bug: a collect flight needs its params, which are left null here.
            flashEffect->vt->init(flashEffect, &pos, 1.0f, NULL);
            flashEffect->life = 0.25f;
        }
        if (--self->flashesLeft <= 0) {
            RemoveEffect(self);
            return;
        }
    }
    self->rotation = turned;
}

// Draws the emitter, unrotated, where it is around its host.
void DrawFlashEmitterEffect(Effect* self, Camera* camera)
{
    Vec4 pos;
    GetFlashEmitterPosition(self, self->rotation, pos);
    Mat3 rot;
    rot = g_identityMatrix;
    DrawEffectAt(self, camera, &pos, &rot);
}

// ---------------------------------------------------------------------------------------------
// The long spark and dashed outlines.

// A spark with a longer tail.
void InitLongSparkEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitSparkEffect(self, pos, scale, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_OUTLINE_DASH];
    self->tailTime = 0.15f;
}

// A dashed outline, a loop of dashes around an object that marks it in the Binocucom.
void InitDashedOutlineEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_OUTLINE_DASH];
    self->outlinePhase = DASHED_OUTLINE_UNSTARTED;
    self->dashCount = -1;
}

// The move method of a dashed outline: it has nothing to move, as its points follow the object.
void MoveDashedOutlineEffect(Effect* self, f32 dt)
{
}

// Returns how many dash spacings a second its dashes run around the outline.
static inline f32 GetDashedOutlineSpeed(Effect* self, f32 lifeFraction)
{
    f32 speed;
    switch (self->outlinePhase) {
    case DASHED_OUTLINE_FADE_IN: speed = g_dashedOutlineFadeInSpeedCurve.Eval(lifeFraction); break;
    case DASHED_OUTLINE_STEADY: speed = g_dashedOutlineSpeedCurve.c[0]; break;
    case DASHED_OUTLINE_FADE_OUT: speed = g_dashedOutlineSpeedCurve.Eval(lifeFraction); break;
    }
    return speed;
}

// Runs the dashes around the outline, and goes on to the next phase when one is over; after the fade out
// the outline ends.
void UpdateDashedOutlineEffect(Effect* self, f32 dt)
{
    f32 lifeFraction = GetEffectLifeFraction(self);
    f32 speed = GetDashedOutlineSpeed(self, lifeFraction);
    self->phase += speed * dt;
    if (self->phase >= 1.0f) {
        self->phase -= 1.0f;
    }
    if (lifeFraction > 1.0f) {
        switch (self->outlinePhase) {
        case DASHED_OUTLINE_FADE_IN:
            SetDashedOutlinePhase(self, DASHED_OUTLINE_STEADY);
            break;
        case DASHED_OUTLINE_STEADY:
            SetDashedOutlinePhase(self, DASHED_OUTLINE_FADE_OUT);
            break;
        case DASHED_OUTLINE_FADE_OUT:
            RemoveEffect(self);
            break;
        }
    }
}

// A point of a dashed outline: the world and screen points, which the effect's points callback writes as those of a
// HullPoint, and what DrawDashedOutlineEffect works out.
struct DashedOutlinePoint {
    Vec4 world;
    Vec4 screen;            // projected (HullPoint::screen); z is the depth
    f32 heading;            // the angle from the next point to this one on the screen, 0 to 2 pi
    f32 length;             // the distance to the next point on the screen
    f32 cornerLength;       // the length of the arc around the next point
    s32 id;                 // never filled
};

// Returns how far outside the outline its dashes lie at t, the fraction of the phase gone.
static inline f32 GetDashedOutlineHeight(Effect* self, f32 t)
{
    f32 height;
    switch (self->outlinePhase) {
    case DASHED_OUTLINE_FADE_IN:
        height = g_dashedOutlineFadeInHeightCurve.Eval(t);
        break;
    case DASHED_OUTLINE_STEADY:
        height = g_dashedOutlineHeightCurve.c[0];
        break;
    case DASHED_OUTLINE_FADE_OUT:
        height = g_dashedOutlineHeightCurve.Eval(t);
        break;
    }
    return height;
}

// Returns the turn from a point's heading to the next point's, more than 0 up to a full one.
static inline f32 GetCornerTurn(const DashedOutlinePoint* p)
{
    f32 turn = p[1].heading - p->heading;
    if (turn <= 0.0f) {
        turn += TWO_PI;
    }
    return turn;
}

// Draws the dashes at even spacing along the outline's straight parts and around its corners.
void DrawDashedOutlineEffect(Effect* self, Camera* cam)
{
    DashedOutlinePoint pts[64];
    FadedTransform draw;
    Vec4 v;
    // How far outside the outline the dashes lie, by the phase and the time into it.
    f32 t = ClampBetween(GetEffectLifeFraction(self), 0.0f, 1.0f);
    f32 height = GetDashedOutlineHeight(self, t);
    // Measure the outline: each point's heading and length to the next, and the strongest alpha and
    // smallest scale its distance from the camera allows.
    f32 total = 0.0f;
    // The entry after the last repeats the first, closing the loop
    s32 count = self->points(self->source, ARRAY_COUNT(pts) - 1, pts);
    pts[count] = pts[0];
    f32 scaleMin = F32_MAX;
    draw.innerFade = 1.0f;
    draw.outerFade = 0.0f;
    s32 i;
    DashedOutlinePoint* p;
    for (i = 0; i < count; i++) {
        p = &pts[i];
        Vu0::Q(v) = Vu0::Sub(Vu0::Q(p[1].screen), Vu0::Q(p->screen));
        p->heading = ArctangentOfRatio(v.y, v.x) + PI;
        f32 depth = MaxF(cam->nearDistance, p->screen.z);
        f32 alpha = GetEffectAlpha(self, t);
        f32 alphaByDepth = g_dashAlphaDistanceRange.Limit(g_dashAlphaDistanceCurve.Eval(depth));
        draw.outerFade = MaxF(alpha * alphaByDepth, draw.outerFade);
        f32 dashScale = self->sizeCurve.Eval(t);
        f32 scaleByDepth = g_dashScaleDistanceRange.Limit(g_dashScaleDistanceCurve.Eval(depth));
        scaleMin = MinF(dashScale * scaleByDepth, scaleMin);
        p->length = Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(v)));
        total += p->length;
    }
    pts[count] = pts[0];
    // The turns at the corners count toward the outline's length too, as arcs.
    for (i = 0; i < count; i++) {
        p = &pts[i];
        p->cornerLength = GetCornerTurn(p) * g_dashedOutlineHeightCurve.c[0] / p[1].screen.z;
        total += p->cornerLength;
    }
    pts[count] = pts[0];
    // How many dashes the outline holds, fixed the first time, and the point they start at.
    s32 cur;
    if (self->dashCount < 0) {
        self->dashCount = (s32)g_dashCountRange.Limit(g_dashCountCurve.Eval(total));
        cur = count;
    } else {
        // Bug: nothing fills the points' ids, so startPointId is compared with stray values. It does no harm, since the
        // only outlines drawn have a single point.
        for (cur = 0; cur < count; cur++) {
            if (pts[cur].id == self->startPointId) {
                break;
            }
        }
    }
    if (cur >= count) {
        self->startPointId = pts[0].id;
        cur = 0;
    }
    // Lay the dashes along the outline at even spacing, shifted by the cycling phase: along each
    // straight, then around each corner. nextDash is how far along the current part its first dash lies, and
    // pastEnd how far that is past the part's end. t is now the share of the part that lies before a dash.
    f32 nextDash = self->phase * total / (f32)self->dashCount;
    for (i = 0; i < count; i++) {
        p = &pts[cur];
        f32 step = 0.0f;
        f32 pastEnd = nextDash - p->length;
        Mat3 headingTurn;
        Mat3 rot;
        Vec4 scale;
        for (f32 past = pastEnd; past < 0.0f; past = pastEnd + step) {
            t = (nextDash + step) / (nextDash - pastEnd);
            BuildAxisAngleMatrix(&g_unitXVector, p->heading, &headingTurn);
            rot = MulRotation(cam->billboardFrame, headingTurn);
            u128 startWeight = Vu0::Scalar(1.0f - t);
            Vu0::Vec start = Vu0::Vec::Of(p->world);
            u128 endWeight = Vu0::Scalar(t);
            Vu0::Vec end = Vu0::Vec::Of(p[1].world);
            Vu0::Q(v) = Vu0::MulXSum3(start.q, startWeight, end.q, endWeight, Vu0::Q(rot.r[2]), Vu0::Scalar(height * scaleMin));
            Vu0::Q(scale) = Vu0::Splat(scaleMin);
            BuildScaledTransformMatrix(&v, &rot, &scale, &draw.matrix);
            QueueEffectModel(self, cam, &draw);
            step += total / (f32)self->dashCount;
        }
        nextDash = pastEnd + step;
        step = 0.0f;
        pastEnd = nextDash - p->cornerLength;
        for (f32 past = pastEnd; past < 0.0f; past = pastEnd + step) {
            t = (nextDash + step) / (nextDash - pastEnd);
            f32 headingChange = GetCornerTurn(p);
            BuildAxisAngleMatrix(&g_unitXVector, p->heading + t * headingChange, &headingTurn);
            rot = MulRotation(cam->billboardFrame, headingTurn);
            Vu0::Q(v) = Vu0::MulAddX(Vu0::Vec::Of(p[1].world), Vu0::Vec::Of(rot.r[2]), Vu0::Vec::Scalar(height * scaleMin)).q;
            Vu0::Q(scale) = Vu0::Splat(scaleMin);
            BuildScaledTransformMatrix(&v, &rot, &scale, &draw.matrix);
            QueueEffectModel(self, cam, &draw);
            step += total / (f32)self->dashCount;
        }
        cur = (cur + 1) % count;
        nextDash = pastEnd + step;
    }
}

// Starts a phase of a dashed outline. A fade that replaces the opposite one goes on from the alpha that one
// had reached.
void SetDashedOutlinePhase(Effect* self, s32 phase)
{
    if (phase == self->outlinePhase) {
        return;
    }
    f32 t = ClampBetween(GetEffectLifeFraction(self), 0.0f, 1.0f);
    switch (phase) {
    case DASHED_OUTLINE_FADE_IN:
        self->alphaCurve = g_dashedOutlineFadeInAlphaCurve;
        self->life = 0.25f;
        break;
    case DASHED_OUTLINE_STEADY:
        self->alphaCurve = g_constantOneCurve;
        self->life = F32_MAX;
        break;
    case DASHED_OUTLINE_FADE_OUT:
        self->alphaCurve = g_dashedOutlineFadeOutAlphaCurve;
        self->life = 0.5f;
        break;
    }
    if ((phase == DASHED_OUTLINE_FADE_IN || phase == DASHED_OUTLINE_FADE_OUT)
        && (self->outlinePhase == DASHED_OUTLINE_FADE_IN || self->outlinePhase == DASHED_OUTLINE_FADE_OUT)) {
        t = 1.0f - t;
    } else {
        t = 0.0f;
    }
    self->start = g_gameClock.time - t * self->life;
    self->outlinePhase = phase;
}

// ---------------------------------------------------------------------------------------------
// The convex hull of points on the screen.

// Sorts hull points by angle.
s32 CompareHullPointAngles(HullPoint* a, HullPoint* b)
{
    if (a->angle < b->angle) {
        return -1;
    }
    return 1;
}

// Finds the convex hull of points as the camera sees them when it looks at target. Reorders pts so that the
// points on the hull come first, and returns their number.
s32 ComputeHullSeenFromCamera(Vec4* target, s32 count, HullPoint* pts)
{
    Mat4A toEye;
    Mat4A lookAt;
    Vec4 toTarget;
    Mat3 basis;
    InitIdentityMatrix(&toEye);
    InitIdentityMatrix(&lookAt);
    toEye.m[3][0] = -g_camera->position.x;
    toEye.m[3][1] = -g_camera->position.y;
    toEye.m[3][2] = -g_camera->position.z;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(*target), Vu0::Q(g_camera->position));
    BuildBasisFromX(&toTarget, &basis);
    // Screen x is the basis's -y, screen y its z, and depth its x (the view direction).
    lookAt.m[0][0] = -basis.r[1].x;
    lookAt.m[1][0] = -basis.r[1].y;
    lookAt.m[2][0] = -basis.r[1].z;
    lookAt.m[0][1] = basis.r[2].x;
    lookAt.m[1][1] = basis.r[2].y;
    lookAt.m[2][1] = basis.r[2].z;
    lookAt.m[0][2] = basis.r[0].x;
    lookAt.m[1][2] = basis.r[0].y;
    lookAt.m[2][2] = basis.r[0].z;
    Mat4A view;
    view = MultiplyMatrices(lookAt, toEye);
    return ComputeProjectedHull(&view, count, pts);
}

// Finds the convex hull of points projected by a matrix (a Graham scan): the lowest point, then the others in
// the order of their angle around it, each kept while the hull turns left. Returns the number of points on
// the hull, which come first in pts.
s32 ComputeProjectedHull(const Mat4A* projection, s32 count, HullPoint* pts)
{
    f32 lowest = F32_MAX;
    s32 lowestIndex = -1;
    s32 i;
    HullPoint* p;
    for (i = 0; i < count; i++) {
        p = &pts[i];
        TransformByMatrixWithW(projection, &p->world, 1.0f, &p->screen);
        f32 depth = p->screen.z;
        p->screen.y /= depth;
        p->screen.x /= depth;
        if (p->screen.y < lowest) {
            lowest = p->screen.y;
            lowestIndex = i;
        }
    }
    {
        HullPoint swap = pts[0];
        pts[0] = pts[lowestIndex];
        pts[lowestIndex] = swap;
    }
    for (i = 1; i < count; i++) {
        p = &pts[i];
        p->angle = GetHeadingBetween(pts[0].screen, p->screen);
    }
    SortElements(&pts[1], count - 1, sizeof(HullPoint), (s32 (*)(const void*, const void*))CompareHullPointAngles);
    HullPoint* out = pts;
    for (i = 0; i < count; i++) {
        p = &pts[i];
        while (out >= &pts[2] && !(GetSideOfLine(out[-2].screen, out[-1].screen, p->screen) < 0.0f)) {
            out--;
        }
        *out = *p;
        out++;
    }
    return out - pts;
}

// ---------------------------------------------------------------------------------------------
// Splatters, hit marks and tumbling pieces.

// A splatter, a blob that flies until it hits something and leaves a stain there.
void ApplySplatterEffectSettings(Effect* self, SpawnSettings* settings)
{
    self->hitMarkObject = settings->output.effects.hitMarkObject;
    self->facesCamera = settings->kindParams.splatter.facesCamera;
}

// Draws a splatter along its velocity, its up toward the camera or the world's up.
void DrawSplatterEffect(Effect* self, Camera* camera)
{
    Vec4 upHint;
    Mat3 rot;
    Vu0::Set(upHint, self->facesCamera != 0 ? Vu0::Negate(Vu0::Vec::Of(g_camera->forward))
                                            : Vu0::Vec::Of(g_unitZVector));
    BuildBasisFromXAndZHint(&self->velocity, &upHint, &rot);
    DrawEffectAt(self, camera, &self->pos, &rot);
}

// Leaves a mark showing markObject where an effect hit something, held in the frame of what it hit: flat
// on the surface, at a random roll and size, shrinking away over 5 s. On a steep surface it slides
// slowly down. Stores the mark, or null, in *out when out is not null.
// Bug: the mark's rotation and velocity are set in the world's frame but used in the object's, so on a turned
// object it lies and slides askew. HandleTumblingEffectContact puts the rotation right for its own mark.
void AttachHitMarkEffect(Effect* self, BaseObject* markObject, PlacedObject* other, Vec4* point, Vec4* normal, Effect** out)
{
    Effect* mark = NULL;
    if (markObject) {
        mark = CreateEffect(EFFECT_KIND_HIT_MARK, NULL);
        if (mark) {
            Vec4 local;
            Mat3 basis;
            Vec4 angles;
            TransformPointBetweenFrames(NULL, other, point, &local);
            // A random size around the hitting effect's current one, shrinking away over 5 seconds.
            f32 lifeFraction = GetEffectLifeFraction(self);
            f32 size = self->sizeCurve.Eval(lifeFraction) * RandomFloatInRange(0.8f, 1.4f);
            mark->vt->init(mark, &local, size, NULL);
            mark->object = markObject;
            mark->life = 5.0f;
            mark->sizeCurve.c[2] = -size;
            mark->host = other;
            // Lie flat on the surface, at a random roll.
            basis.r[2] = *normal;
            BuildPerpendicularPair(normal, basis.r, &g_unitXVector, &g_unitZVector);
            angles.x = angles.y = 0.0f;
            angles.z = RandomFloatInRange(0.0f, TWO_PI);
            Mat3 roll;
            BuildEulerRotationMatrix(&angles, &roll);
            mark->rotation = MulRotation(basis, roll);
            // On a steep surface the mark slides slowly down it.
            if (fabsf(normal->z) < 0.7f) {
                Vec4 level = *normal;
                level.z = 0.0f;
                Mat3 tilt;
                BuildShortestArcRotation(&level, normal, &tilt);
                Vu0::Q(mark->velocity) = Vu0::Rotate(tilt, Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-50.0f)));
            }
        }
    }
    if (out) {
        *out = mark;
    }
}

// A splatter ends at what it hits and, but for a liquid, leaves its stain on it.
s32 HandleSplatterEffectContact(Effect* self, PlacedObject* other, Vec4* point, Vec4* normal)
{
    for (u32 i = 0; i < ARRAY_COUNT(g_splatterIgnoredClasses); i++) {
        if (IsObjectOfKind(other->root, g_splatterIgnoredClasses[i])) {
            return 0;
        }
    }
    if (!IsObjectOfKind(other, CLASS_LIQUID_VOLUME)) {
        AttachHitMarkEffect(self, self->hitMarkObject, other, point, normal, NULL);
    }
    RemoveEffect(self);
    return 1;
}

// A hit mark ends with the object it sits on.
// Bug: a mark whose time runs out in the frame that object goes is already removed by UpdateEffect, and removing it
// again empties the list of its whole system.
void UpdateHitMarkEffect(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    if (self->host && !IsObjectAttached(self->host)) {
        RemoveEffect(self);
    }
}

// Draws a hit mark, whose place is in the frame of the object it sits on.
void DrawHitMarkEffect(Effect* self, Camera* camera)
{
    Vec4 pos;
    Mat3 rot;

    TransformPointBetweenFrames(self->host, NULL, &self->pos, &pos);
    TransformRotationBetweenFrames(self->host, NULL, &self->rotation, &rot);
    DrawEffectAt(self, camera, &pos, &rot);
}

// A tumbling piece starts at a random orientation, roughly facing up.
void ApplyTumblingEffectSettings(Effect* self, SpawnSettings* settings)
{
    f32 x = RandomSignedFraction();
    f32 y = RandomSignedFraction();
    f32 z = RandomFloatInRange(0.1f, 0.9f) + 0.1f;
    Vec4 axis;
    Vu0::Q(axis) = Vu0::FromFloats(x, y, z);
    BuildBasisFromX(&axis, &self->rotation);
}

// Turns an effect's velocity and orientation by angle about the side (y) axis of rot, its orientation. Stores the
// turn.
static inline void TurnEffectAboutSideAxis(Effect* effect, const Mat3& rot, Mat3* turn, f32 angle)
{
    BuildAxisAngleMatrix(&rot.r[1], angle, turn);
    Vu0::Q(effect->velocity) = Vu0::Rotate(*turn, Vu0::Q(effect->velocity));
    MulRotationInto(&effect->rotation, *turn, rot);
}

// Moves a tumbling piece, a flat one that flutters as it flies: it flips at a rate set by its speed along its facing.
// That speed settles at g_tumbleForwardSpeed; the piece's own drag slows only its speed across.
void MoveTumblingEffect(Effect* self, f32 dt)
{
    f32 forwardSpeed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(self->rotation.r[0])));
    f32 spinRate = g_tumbleSpinRange.Limit(g_tumbleSpinCurve.Eval(forwardSpeed));
    Mat3 turn;
    TurnEffectAboutSideAxis(self, self->rotation, &turn, spinRate * dt);
    f32 drag = self->velocityStep.drag;
    self->velocityStep.drag = 0.0f;
    Vec4 along;
    Vec4 across;
    SplitVectorAlongAxis(&self->velocity, &self->rotation.r[0], &along, &across);
    forwardSpeed = NormalizeVector(along, g_unitXVector);
    Vu0::Q(self->velocity) =
        Vu0::MulXSum(Vu0::Vec::Of(along),
                     Vu0::Vec::Scalar(g_tumbleForwardSpeed
                                      + (g_tumbleForwardDrag * dt + 1.0f) * (forwardSpeed - g_tumbleForwardSpeed)),
                     Vu0::Vec::Of(across), Vu0::Vec::Scalar(drag * dt + 1.0f)).q;
    MoveEffect(self, dt);
    self->velocityStep.drag = drag;
}

// A tumbling piece sticks to what it hits, as a hit mark of its own object.
s32 HandleTumblingEffectContact(Effect* self, PlacedObject* other, Vec4* point, Vec4* normal)
{
    if (IsObjectOfKind(other->root, CLASS_BEE) || IsObjectOfKind(other->root, CLASS_CHARACTER)) {
        return 0;
    }
    Effect* mark;
    AttachHitMarkEffect(self, self->object, other, point, normal, &mark);
    if (mark) {
        TransformRotationBetweenFrames(NULL, other, &mark->rotation, &mark->rotation);
    }
    RemoveEffect(self);
    return 1;
}

// ---------------------------------------------------------------------------------------------
// Rays, shards and debris.

// Whether a collider stops a ray: not the object that shoots it, nor a part that cannot be touched.
s32 IsRayEffectObstacle(SpawnSettings* settings, Collider* other)
{
    if (other->partUntouchable) {
        return 0;
    }
    return other != settings->shape.target;
}

// A ray, a beam along its velocity that does not move. Its size curve gives its length in hundreds of units; the
// curve is scaled down so that the ray, at its longest, ends at the first collider in its way.
void ApplyRayEffectSettings(Effect* self, SpawnSettings* settings)
{
    // The size curve's highest value over the life: at either end, or at its vertex.
    // Bug: the vertex counts even when it lies outside the life. When it is the curve's highest point, a ray that
    // something stops is then too short.
    Quadratic16* sizeCurve = &settings->output.effects.sizeCurve;
    f32 scale = self->sizeCurve.c[0];
    f32 peak = sizeCurve->x;
    f32 b = sizeCurve->y;
    f32 c = sizeCurve->z;
    peak = MaxF(peak + b + c, peak);
    if (fabsf(c) > 0.0001f) {
        f32 vertex = -b / (2.0f * c);
        peak = MaxF(sizeCurve->Eval(vertex), peak);
    }
    Vec4 end;
    ColliderSpan span;
    // Shorten the ray to the first object in the way.
    f32 reach = scale * peak;
    Vec4* from = &self->pos;
    Vu0::Q(self->velocity) = Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitZVector));
    Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(*from), Vu0::Q(self->velocity), Vu0::Scalar(reach * RAY_LENGTH_PER_SIZE));
    PushBackMemoryMark();
    s32 count;
    Collider** list;
    GatherCollidersInBox(g_currentWorld, NULL, from, &end, (ColliderFilterFn)IsRayEffectObstacle, settings, &count,
                         &list);
    if (FindFirstColliderOnSegment(NEAREST_SPAN_SKIP_START, from, &end, count, list, &span)) {
        scale *= span.time[0];
    }
    PopBackMemoryMark();
    StoreScaledQuadword(&self->sizeCurve, scale, sizeCurve);
    BuildBasisFromX(&self->velocity, &self->rotation);
    Vu0::Q(self->velocity) = Vu0::Zero();
}

// A shard, a piece that flies fast without drag from the settings' point, and may bounce or strike what
// it hits.
void ApplyShardEffectSettings(Effect* self, SpawnSettings* settings)
{
    TransformPointBetweenFrames(settings->shape.target, NULL, &settings->shape.point, &self->pos);
    self->velocityStep.drag = 0.0f;
    self->spinDrag = 0.0f;
    self->bounces = settings->kindParams.shard.bounces;
    self->strikes = settings->kindParams.shard.strikes;
}

// Draws a shard's object along its velocity, or a beam 100 units long when it has none.
void DrawShardEffect(Effect* self, Camera* camera)
{
    if (!self->object) {
        PlacedObject* beam = (PlacedObject*)g_currentWorld->keyedObjects[WORLD_KEYED_DEFAULT_BEAM];
        Vec4 dir = self->velocity;
        Vu0::Q(dir) = Vu0::Normalize(Vu0::Q(dir));
        Vec4 tip;
        Vu0::Q(tip) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(dir), Vu0::Scalar(100.0f));
        DrawBeamBetweenPoints(beam, camera, &tip, &self->pos, 10.0f, 1.0f);
    } else {
        Mat3 rot;
        BuildBasisFromXAndYHint(&self->velocity, &camera->forward, &rot);
        DrawEffectAt(self, camera, &self->pos, &rot);
    }
}

// Attacks an object with the effect. Returns whether it took the hit.
static inline bool StrikeObject(Effect* self, PlacedObject* other, Vec4* point)
{
    ObjectEvent ev;
    ev.Clear();
    ev.pos = *point;
    ev.velocity = self->velocity;
    ev.target = other;
    ev.source = self->system;
    ev.attackMask = ATTACK_KIND_PROJECTILE;
    return DeliverObjectEvent(&ev, 0, NULL) != NULL;
}

// A shard that strikes ends in an object that takes the hit. Otherwise it bounces off with some random
// spread, or ends.
s32 HandleShardEffectContact(Effect* self, PlacedObject* other, Vec4* point, Vec4* normal)
{
    if ((self->strikes == 0 || !StrikeObject(self, other, point)) && self->bounces != 0) {
        Mat3 basis;
        self->pos = *point;
        BuildBasisFromX(normal, &basis);
        Vec4 velocityInBasis;
        Vu0::Q(velocityInBasis) = Vu0::RotateTransposed(basis, Vu0::Q(self->velocity));
        velocityInBasis.x *= RandomFloatInRange(-0.95f, -0.85f);
        velocityInBasis.y += RandomFloatInRange(-400.0f, 400.0f);
        velocityInBasis.z += RandomFloatInRange(-400.0f, 400.0f);
        Vu0::Q(self->velocity) = Vu0::Rotate(basis, Vu0::Q(velocityInBasis));
        return 1;
    }
    RemoveEffect(self);
    return 1;
}

// Debris, a piece that bounces about, with a random spin that can be the greater the faster it flies.
void ApplyDebrisEffectSettings(Effect* self, SpawnSettings* settings)
{
    self->life *= g_debrisLifeScaleRange.Random();
    f32 speed = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(self->velocity)));
    self->radius = settings->kindParams.debris.radius;
    self->bounce = settings->kindParams.debris.bounce;
    self->friction = settings->kindParams.debris.friction;
    f32 maxSpin = g_unitRange.Limit(g_debrisSpinSpeedCurve.Eval(speed)) * 10.0f;
    for (s32 axis = 0; axis < 3; axis++) {
        self->spin[axis] = RandomFloatInRange(-maxSpin, maxSpin);
    }
}

// Debris bounces off everything but the characters.
s32 HandleDebrisEffectContact(Effect* self, PlacedObject* other, Vec4* point, Vec4* normal)
{
    if (IsObjectOfKind(other->root, CLASS_CHARACTER)) {
        return 0;
    }
    return HandleEffectContact(self, other, point, normal);
}

// Draws debris lifted by its radius, so that it rests on the ground it bounces on.
void DrawDebrisEffect(Effect* self, Camera* camera)
{
    Vec4 pos;
    Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(g_unitZVector), Vu0::LoadScalar(self->radius));
    DrawEffectAt(self, camera, &pos, &self->rotation);
}

// ---------------------------------------------------------------------------------------------
// Glints, key flights and trail emitters.

// A glint, a sprite that flares up for 0.5 s.
void InitGlintEffect(Effect* self, const Vec4* pos, f32 scale, Collider* target)
{
    InitEffect(self, pos, scale, target);
    self->life = 0.5f;
    self->object = g_currentWorld->keyedObjects[WORLD_KEYED_GLINT_EFFECT];
    self->alphaCurve = g_glintAlphaCurve;
    self->sizeCurve = g_glintSizeCurve;
}

// Draws a glint in its host's frame, facing the camera and rolling; a far one is drawn larger and
// stronger. A glint out of the camera's view is removed.
void DrawGlintEffect(Effect* self, Camera* cam)
{
    Vec4 pos;
    Vec4 toCamera;
    Vec4 scale;
    Mat3 roll;
    Mat3 basis;
    Mat3 rot;
    FadedTransform draw;
    PlacedObject* model = (PlacedObject*)self->object;
    if (!model) {
        return;
    }
    TransformPointBetweenFrames(self->host, NULL, &self->pos, &pos);
    // Gone once its bounding sphere is outside one of the view's side planes.
    u128 radius = Vu0::LoadScalar(model->boundRadius);
    u128 fromEye = Vu0::Sub(Vu0::Q(pos), Vu0::Q(cam->position));
    if (!IsSphereInFrustum(cam, fromEye, radius)) {
        RemoveEffect(self);
        return;
    }
    // Turn to face the camera; its size and alpha come from its age and its distance (in
    // thousands of units).
    Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(pos));
    BuildBasisFromXAndZHint(&toCamera, &g_unitZVector, &basis);
    f32 lifeFraction = GetEffectLifeFraction(self);
    f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(toCamera))) * 0.001f;
    f32 size = self->sizeCurve.Eval(lifeFraction);
    f32 sizeByDistance = g_glintDistanceSizeRange.Limit(g_glintDistanceSizeCurve.Eval(distance));
    Vu0::Q(scale) = Vu0::Splat(size * sizeByDistance);
    f32 alpha = GetEffectAlpha(self, lifeFraction);
    f32 alphaByDistance = g_glintDistanceAlphaRange.Limit(g_glintDistanceAlphaCurve.Eval(distance));
    draw.outerFade = alpha * alphaByDistance;
    draw.innerFade = 1.0f;
    BuildAxisAngleMatrix(&g_unitXVector, g_glintRollCurve.Eval(lifeFraction), &roll);
    rot = MulRotation(basis, roll);
    BuildScaledTransformMatrix(&pos, &rot, &scale, &draw.matrix);
    QueueEffectModel(self, cam, &draw);
}

// The flight of a key, from Sly to the lock it opens and back, or of a collected one to the hand that takes it: an
// object flies from where the source object is to its own place, its scale going from size to 1.
void InitKeyFlightEffect(Effect* self, const Vec4* pos, f32 size, Collider* target)
{
    InitEffect(self, pos, size, target);
    self->alphaCurve = g_constantOneCurve;
    self->sizeCurve.c[0] = size;
    self->sizeCurve.c[1] = 1.0f - size;
    self->sizeCurve.c[2] = 0.0f;
}

// Starts the flight: takes the source's place and removes the source from the world, sets off with the
// velocity that brings the object to its own place in time, and picks the turn that brings it to its own
// orientation, with one full turn more.
void StartKeyFlightEffect(Effect* self)
{
    Vec4 endPos;
    Mat3 endRot;
    Mat3 turn;
    PlacedObject* src = (PlacedObject*)self->source;
    self->pos = src->worldPos;
    self->rotation = src->worldRot;
    ComputeObjectFrameAhead((PlacedObject*)self->object, NULL, self->life, &endPos, &endRot, NULL, NULL);
    // v = (end - start) / life - acceleration * life / 2
    Vu0::Q(self->velocity) = Vu0::MulXSum(Vu0::Sub(Vu0::Q(endPos), Vu0::Q(self->pos)), Vu0::Scalar(1.0f / self->life),
                                     Vu0::Q(self->velocityStep.acceleration), Vu0::Scalar(self->life * -0.5f));
    ComputeTurnBetweenRotations(&endRot, &self->rotation, &turn);
    ConvertMatrixToAxisAngle(&turn, &self->turnAngle, &self->turnAxis);
    if (self->turnAngle > 0.0f) {
        self->turnAngle += TWO_PI;
    } else {
        self->turnAngle -= TWO_PI;
    }
    self->source->desc->removeFromParent(self->source);
    self->source = NULL;
}

// Steers the flight along a curve that ends at the object's own place, wherever that is by then.
void MoveKeyFlightEffect(Effect* self, f32 dt)
{
    Vec4 endPos;
    Vec4 endTangent;
    Vec4 newPos;
    Vec4 newVel;
    Mat3 endRot;
    Mat3 turn;

    if (g_gameClock.time < self->start) {
        return;
    }
    self->prevPos = self->pos;
    f32 timeLeft = MaxF(dt, self->start + self->life - g_gameClock.time);
    ComputeObjectFrameAhead((PlacedObject*)self->object, NULL, timeLeft, &endPos, &endRot, NULL, NULL);
    // The velocity to arrive with: 1.5 (end - pos) / timeLeft - velocity / 2
    // + acceleration * timeLeft / 4.
    u128 toEnd = Vu0::Sub(Vu0::Q(endPos), Vu0::Q(self->pos));
    u128 toEndWeight = Vu0::Scalar(1.5f / timeLeft);
    u128 velocityWeight = Vu0::Scalar(-0.5f);
    u128 pullWeight = Vu0::Scalar(0.25f);
    u128 pull = Vu0::MulX(Vu0::Q(self->velocityStep.acceleration), Vu0::Scalar(timeLeft));
    Vu0::Q(endTangent) = Vu0::MulXSum3(toEnd, toEndWeight, Vu0::Q(self->velocity), velocityWeight, pull, pullWeight);
    EvaluateHermiteVectorSegment(timeLeft, dt, 1.0f, &self->pos, &self->velocity, &endPos, &endTangent, &newPos,
                                 &newVel, NULL);
    BuildAxisAngleMatrix(&self->turnAxis, self->turnAngle * timeLeft / self->life, &turn);
    self->pos = newPos;
    self->velocity = newVel;
    self->rotation = MulRotation(turn, endRot);
}

// Starts the flight when its time comes; at its end puts the object itself into the world.
void UpdateKeyFlightEffect(Effect* self, f32 dt)
{
    if (self->start <= g_gameClock.time && self->source) {
        StartKeyFlightEffect(self);
    }
    if (self->life < g_gameClock.time - self->start) {
        BaseObject* object = self->object;
        object->desc->addToParent(object);
        RemoveEffect(self);
    }
}

// Draws a flight that has started.
void DrawKeyFlightEffect(Effect* self, Camera* camera)
{
    if (g_gameClock.time < self->start) {
        return;
    }
    DrawEffect(self, camera);
}

// A trail emitter, a piece that triggers another effect along its way.
void ApplyTrailEmitterEffectSettings(Effect* self, SpawnSettings* settings)
{
    self->trailEffect =
        (TriggeredEffect*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                              settings->kindParams.trailEmitter.effectId, settings->shape.target);
    self->trailRate = settings->kindParams.trailEmitter.rate;
}

// Triggers the trail effect at the emitter's position trailRate times a second.
void UpdateTrailEmitterEffect(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    if (!self->trailEffect) {
        return;
    }
    self->trailRemainder += dt * self->trailRate;
    while (self->trailRemainder >= 1.0f) {
        ObjectMessage message;
        message.flags = SPAWN_MESSAGE_POINT;
        message.point = self->pos;
        self->trailEffect->desc->receiveMessage(self->trailEffect, &message);
        self->trailRemainder -= 1.0f;
    }
}
