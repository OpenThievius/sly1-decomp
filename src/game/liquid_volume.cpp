// SPDX-License-Identifier: CC0-1.0
// The liquid volume, a collider that floats what sinks into it.
#include "common.h"
#include "hit_kind.h"
#include "list_walk.h"
#include "player.h"
#include "liquid_volume.h"
#include "object_message.h"
#include "oscillator.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/sound_system.h"
#include "functions/face_tree.h"
#include "functions/activation_group.h"
#include "functions/oscillator.h"
#include "functions/contact_hazard.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/liquid_volume.h"
#include "functions/global_tables.h"
#include "functions/player.h"
#include "scalar_math.h"
#include "sound_effect_id.h"

// The most colliders in a volume's group, the volume itself among them.
#define LIQUID_VOLUME_GROUP_CAPACITY 32

// How fast a collider must fall into the liquid to splash.
#define MIN_SPLASH_FALL_SPEED 100.0f
// The fall speed from which the splash has its full strength. Whatever splashes falls faster, so all splashes have it.
#define FULL_SPLASH_FALL_SPEED 6.0f
// The least buoyancy factor of a collider that floats.
#define MIN_FLOATING_BUOYANCY 0.0001f
// The most parts of a line that are looked for in the liquid.
#define LIQUID_SPAN_CAPACITY 16

void InitLiquidVolume(LiquidVolume* self)
{
    InitCollider(self);
    self->partUntouchable = 1;
    self->splashSoundEnabled = 1;
    self->splashBurstEnabled = 1;
    self->dragFactor = 1.0f;
    self->buoyancyFactor = 1.0f;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    InitHazardReturnPoints(&self->returnPoints, self);
    self->returnPoints.hitKind = HIT_KIND_WATER;
}

void StartLiquidVolume(LiquidVolume* self)
{
    ListWalk walk(&self->children); // unused
    StartPlacedObject(self);
    FillHazardReturnPoints(&self->returnPoints);
    self->group.items = (BaseObject**)AllocateFrontMemory(LIQUID_VOLUME_GROUP_CAPACITY * sizeof(BaseObject*));
    if (self->model.oscillatedParts) {
        self->descriptor()->updateBounds(self);
    }
}

// Finds how the liquid moves at a world point: its flow and the volume's own motion there, at the volume's height,
// and the motion of its waves. The spin is the volume's own. Both outputs are optional.
// Bug: takes the point into the volume's frame as a direction, without the volume's position, so the motion
// from the volume's spin is that of another place.
// Bug: adds how far the waves move a point per radian of their phase in place of how far per second, leaving out
// their frequencies.
void GetLiquidFlowAtPoint(LiquidVolume* self, Vec4* point, Vec4* outVelocity, Vec4* outSpin)
{
    Vec4 local;
    Vec4 velocity;
    Vec4 spin;
    Vec4 wave;
    TransformDirectionBetweenFrames(NULL, self, point, &local);
    velocity = self->flowVelocity;
    local.z = 0.0f;
    spin = g_zeroVector;
    TransformStateToAncestorFrame(self, NULL, &local, NULL, &velocity, &spin);
    if (self->model.oscillatedParts) {
        ComputeOscillatorDisplacement(self->model.oscillatedParts->oscillator, MIN_WAVELENGTH_FELT, point, NULL, NULL,
                                      NULL, &wave);
        Vu0::Q(velocity) = Vu0::Add(Vu0::Q(velocity), Vu0::Q(wave));
    }
    if (outVelocity) {
        *outVelocity = velocity;
    }
    if (outSpin) {
        *outSpin = spin;
    }
}

// Clears the marks UpdateLiquidVolume left on a collider.
static inline void ClearLiquidMarks(Collider* collider)
{
    collider->inLiquidAfter = 0;
    collider->inLiquidBefore = 0;
}

// Attaches the floaters that got into the liquid this frame and detaches and frees those that got out, by
// the marks UpdateLiquidVolume left on each (inLiquidBefore and inLiquidAfter), which it clears.
void SettleLiquidFloaters(World* world, ColliderAttachment** head)
{
    ColliderAttachment** link = head;
    ColliderAttachment* node = *head;
    ColliderAttachment* removed = NULL;
    while (node) {
        Collider* floater = node->target;
        ColliderAttachment* next = node->nextOwn;
        if (floater->inLiquidBefore != floater->inLiquidAfter) {
            if (floater->inLiquidBefore) {
                RemoveColliderAttachment(floater, node);
            } else {
                AddColliderAttachment(floater, node);
            }
        }
        if (node->target->inLiquidAfter) {
            link = &node->nextOwn;
        } else {
            *link = next;
            node->nextOwn = removed;
            removed = node;
        }
        ClearLiquidMarks(node->target);
        node = next;
    }
    ReleaseColliderAttachments(world, removed);
}

// Finds how far the waves move a collider's position; not at all without waves.
static inline void GetWaveOffset(LiquidVolume* self, Collider* collider, Vec4* offset)
{
    if (self->model.oscillatedParts) {
        Vec4 displaced;
        ComputeOscillatorDisplacement(self->model.oscillatedParts->oscillator, MIN_WAVELENGTH_FELT, &collider->worldPos,
                                      NULL, &displaced, NULL, NULL);
        Vu0::Q(*offset) = Vu0::Sub(Vu0::Q(displaced), Vu0::Q(collider->worldPos));
    } else {
        *offset = g_zeroVector;
    }
}

// Returns the height of a collider's lowest point over its position: Sly's feet, or the bottom of its bounds.
static inline f32 GetLowestPointOffset(Collider* collider)
{
    if (collider == g_player) {
        return -PLAYER_FOOT_DEPTH;
    }
    return collider->boundsMin.z - collider->worldPos.z;
}

// Sets a collider's inLiquid from this frame's marks, and tells it that it got in or out.
static inline void UpdateInLiquid(LiquidVolume* self, Collider* collider)
{
    collider->inLiquid = collider->inLiquidAfter;
    ObjectNotice notice;
    notice.source = self;
    notice.object = collider;
    collider->desc->sendNotification(collider,
                                     collider->inLiquidBefore ? OBJECT_NOTIFY_CONTACT_ENDED : OBJECT_NOTIFY_CONTACT_BEGAN,
                                     &notice);
}

// Makes the sound and the splash of a collider falling through the surface, by its speed and size. point is on the
// surface without the waves, and is moved onto them.
static inline void SplashFallingCollider(LiquidVolume* self, Collider* collider, Vec4* point, const Vec4& waveOffset)
{
    f32 strength = MinF(-collider->velocity.z, FULL_SPLASH_FALL_SPEED) * (1.0f / FULL_SPLASH_FALL_SPEED);
    f32 size = ((collider->boundsMax.x - collider->boundsMin.x) + (collider->boundsMax.y - collider->boundsMin.y)) * 0.5f;
    if (collider->velocity.z < 0.0f) {
        StartSoundEffect(SOUND_EFFECT_LIQUID_ENTER, NULL, collider, NULL, 10.0f, 1.0f, strength, 0.0f, 0.0f, NULL, NULL);
        Vu0::Q(*point) = Vu0::Add(Vu0::Q(*point), Vu0::Q(waveOffset));
        SpawnSplashAtPoint(point, self, size * strength);
    }
}

// Finds what is in the liquid this frame, tells the colliders that got in or out, and makes
// the splash of what fell in.
void UpdateLiquidVolume(LiquidVolume* self, f32 dt)
{
    s32 changed = 0;
    UpdateCollider(self, dt);
    if (!self->tree.nodes) {
        return;
    }
    World* world = self->world;
    ColliderAttachment* link;
    Collider* collider;
    for (link = self->floaters; link; link = link->nextOwn) {
        link->target->inLiquidBefore = 1;
    }
    // Find the bodies near the liquid that can float and are partly in it.
    for (ContactRow* row = self->body()->contacts->head; row; row = row->next) {
        collider = row->other;
        if (collider->buoyancyFactor < MIN_FLOATING_BUOYANCY || collider->anchorsLocked || collider->bodyUntouchable
            || MeasureLiquidImmersion(self, collider, NULL, NULL) == 0.0f) {
            continue;
        }
        collider->inLiquidAfter = 1;
        if (self->model.oscillatedParts) {
            ResetRootRestFrames(collider);
        }
        if (collider->inLiquidBefore) {
            continue;
        }
        link = TakeColliderAttachment(world);
        link->owner = self;
        link->target = collider;
        link->nextOwn = self->floaters;
        self->floaters = link;
        if (self->splashes == 0 || !(collider->velocity.z < -MIN_SPLASH_FALL_SPEED)) {
            continue;
        }
        // It fell in: splash where the path of its lowest point crossed the surface, both without the
        // waves.
        Vec4 from;
        Vec4 to;
        ColliderSpan spans[LIQUID_SPAN_CAPACITY];
        Vec4 waveOffset;
        GetWaveOffset(self, collider, &waveOffset);
        Vu0::Q(from) = Vu0::Sub(Vu0::Vec::Of(collider->previousPos), Vu0::Vec::Of(waveOffset)).q;
        Vu0::Q(to) = Vu0::Sub(Vu0::Vec::Of(collider->worldPos), Vu0::Vec::Of(waveOffset)).q;
        f32 lowest = GetLowestPointOffset(collider);
        from.z += lowest;
        to.z += lowest;
        if (CollectFaceTreeSpans(self->tree.nodes, &from, &to, NULL, ARRAY_COUNT(spans), spans) <= 0 || !spans[0].entryFace) {
            continue;
        }
        SplashFallingCollider(self, collider, &spans[0].point[0], waveOffset);
    }
    for (link = self->floaters; link; link = link->nextOwn) {
        collider = link->target;
        if (collider->inLiquidBefore != collider->inLiquidAfter) {
            UpdateInLiquid(self, collider);
            changed = 1;
        }
    }
    SettleLiquidFloaters(world, &self->floaters);
    if (changed) {
        RegisterLiquidVolumeGroup(self);
    }
}

// Has a floater react to the liquid in its own way.
void ApplyLiquidToFloater(LiquidVolume* self, ColliderAttachment* link, f32 dt)
{
    Collider* floater = link->target;
    floater->descriptor()->applyLiquidContact(floater, self, dt);
}

// When the volume leaves the world, it lets every floater go. A floater that leaves the world is taken out
// of the liquid.
// Bug: the inLiquid flag of the floaters it lets go stays set, and when the volume leaves they are not told that they
// got out.
void HandleLiquidVolumeNotification(LiquidVolume* self, s32 kind, void* arg)
{
    s32 changed = 0;
    if (kind == OBJECT_NOTIFY_DETACHED) {
        if (arg == self) {
            for (ColliderAttachment* node = self->floaters; node; node = node->nextOwn) {
                RemoveColliderAttachment(node->target, node);
            }
            changed = 1;
            ReleaseColliderAttachments(self->world, self->floaters);
            self->floaters = NULL;
        } else {
            ColliderAttachment** link;
            ColliderAttachment* node;
            for (link = &self->floaters; (node = *link); link = &(*link)->nextOwn) {
                if (node->target == (Collider*)arg) {
                    *link = node->nextOwn;
                    break;
                }
            }
            // Bug: reads through node even when the object was not in the liquid.
            ObjectNotice notice;
            notice.source = self;
            notice.object = node->target;
            if (node) {
                node->nextOwn = NULL;
                changed = 1;
                RemoveColliderAttachment(node->target, node);
                ReleaseColliderAttachments(self->world, node);
            }
            notice.object->desc->sendNotification(notice.object, OBJECT_NOTIFY_CONTACT_ENDED, &notice);
        }
    }
    if (changed) {
        RegisterLiquidVolumeGroup(self);
    }
    HandlePlacedObjectNotification(self, kind, arg);
}

// Has the world update the volume and what is in it now together.
// Bug: with 32 colliders or more in the liquid it writes past the end of the group's items.
void RegisterLiquidVolumeGroup(LiquidVolume* self)
{
    if (self->root == self) {
        ObjectSet* group = &self->group;
        UnregisterActivationGroup(self->world, group);
        group->items[0] = self;
        group->count = 1;
        for (ColliderAttachment* node = self->floaters; node; node = node->nextOwn) {
            group->items[group->count++] = node->target;
        }
        RegisterActivationGroup(self->world, group);
    }
}

// Returns how much of a collider is in the liquid, 0 to 1: the share of the upright line from its lowest point to
// its highest one (from Sly's feet, or the ground he stands on, to his). *outPoint receives the point
// where the line leaves the liquid, before the waves move it, and *outNormal the surface's normal there. Both
// are optional.
f32 MeasureLiquidImmersion(LiquidVolume* self, Collider* collider, Vec4* outPoint, Vec4* outNormal)
{
    Vec4 from;
    Vec4 to;
    ColliderSpan spans[LIQUID_SPAN_CAPACITY];
    // Move the line back by the waves' displacement instead of moving the liquid.
    if (self->model.oscillatedParts) {
        ComputeOscillatorDisplacement(self->model.oscillatedParts->oscillator, MIN_WAVELENGTH_FELT,
                                      &collider->worldPos, NULL, &from, NULL, NULL);
        Vu0::Q(from) = Vu0::Q(to) = Vu0::MulXSum(Vu0::Q(collider->worldPos), Vu0::Scalar(2.0f), Vu0::Q(from), Vu0::Scalar(-1.0f));
    } else {
        from = to = collider->worldPos;
    }
    if (collider == g_player) {
        from.z += -PLAYER_FOOT_DEPTH;
        if (g_player->groundContact != 0) {
            from.z = MaxF(g_player->groundContactPoint.z, from.z);
        }
    } else {
        from.z += collider->boundsMin.z - collider->worldPos.z;
    }
    to.z += collider->boundsMax.z - collider->worldPos.z;
    s32 count = CollectFaceTreeSpans(self->tree.nodes, &from, &to, NULL, ARRAY_COUNT(spans), spans);
    if (count == 0) {
        if (outNormal) {
            *outNormal = g_unitZVector;
        }
        return 0.0f;
    }
    if (outPoint) {
        *outPoint = spans[0].point[1];
    }
    if (outNormal) {
        if (spans[0].exitFace) {
            *outNormal = spans[0].exitFace->normal;
        } else {
            *outNormal = g_unitZVector;
        }
    }
    return spans[0].time[1] - spans[0].time[0];
}

// Updates the volume's bounds and grows them by its waves' largest swing.
void UpdateLiquidVolumeBounds(LiquidVolume* self)
{
    UpdateColliderBounds(self);
    OscillatedPart* part = self->model.oscillatedParts;
    if (part && part->oscillator) {
        Vec4 maxDisplacement;
        ComputeOscillatorMaxDisplacement(part->oscillator, &maxDisplacement);
        Vu0::Q(self->boundsMin) = Vu0::Sub(Vu0::Q(self->boundsMin), Vu0::Q(maxDisplacement));
        Vu0::Q(self->boundsMax) = Vu0::Add(Vu0::Q(self->boundsMax), Vu0::Q(maxDisplacement));
        f32 reach = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(maxDisplacement)));
        self->outerRadius += reach;
        self->boundsRadius += reach;
    }
}

// Prepares the hit of a touch: water, which drowns Sly.
s32 PrepareLiquidVolumeHit(LiquidVolume* self, BodyContact* contact, HitRequest* hit)
{
    PrepareHazardHit(&self->returnPoints, contact, hit);
    return 1;
}

// Returns the volume's return points, for the level's properties to set.
HazardReturnPoints* GetLiquidVolumeReturnPoints(LiquidVolume* self)
{
    return &self->returnPoints;
}

// Forgets the volume's return points, for a script.
void ClearLiquidVolumeReturnPoints(LiquidVolume* self)
{
    self->returnPoints.pointCount = 0;
}
