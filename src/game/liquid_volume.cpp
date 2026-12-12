// SPDX-License-Identifier: CC0-1.0
// The file from 0x1EEC60 to 0x1EF838 (no .rodata, .data or .bss of its own): the liquid volume
// (class 0x1F), a collider that floats what sinks into it. The range 0x1E88D0 to 0x1F2758
// has one static initializer, warp_menu.cpp's at its end, and retail shows no padding or other file
// edge inside it, so it could have been one file; it is cut by role, and each cut is a choice
// (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Having no data, both its cuts
// could lie anywhere from 0x1EE5C8 to 0x1EF868 (vif_writer.cpp says why); they are where the
// class's functions begin and end. Its name is ours, after the class.
#include "common.h"
#include "hit_kind.h"
#include "list_iter.h"
#include "globals.h"
#include "liquid_volume.h"
#include "oscillator.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/sound_system.h"
#include "functions/zone_collider.h"
#include "functions/game_progress.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/liquid_volume.h"

// The notification (OBJECT_NOTIFY_CONTACT_BEGAN or _ENDED) a floater gets when it starts or stops
// floating in the volume: the volume and the floater.
struct LiquidFloaterNotice { LiquidVolume* liquid; Collider* floater; };

// The type ApplyLiquidToFloater calls a floater's slot 70 (applyLiquidContact) as.
typedef void (*AttachNotifyFn)(void* self, void* arg);

void UpdateColliderBounds(Collider* self);

// The ListFrame of StartLiquidVolume's walk of its children, opened and closed by its lifetime.
struct ChildWalkFrame {
    s32* a; s32* b; s32 c; ChildWalkFrame* prev;
    ChildWalkFrame(s32* p) : a(p), b(p), c(p[2]), prev((ChildWalkFrame*)g_activeListFrames) {}
    ~ChildWalkFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// Slot 0 of the liquid volume: runs InitCollider, makes its own parts untouchable, turns its
// splash sound and droplets on, gives it unit drag and push factors (the floaters' buoyancy and
// drag are their own factors times these) and anchors 3, 0, 3, 0 (it does not move by contacts),
// and sets up the places the player is put back at, with the water hit as their hit kind.
void InitLiquidVolume(LiquidVolume* self)
{
    InitCollider(self);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    self->splashSoundEnabled = 1;
    self->splashBurstEnabled = 1;
    self->dragFactor = 1.0f;
    self->pushFactor = 1.0f;
    SetColliderAnchors(self, 3, 0, 3, 0);
    InitTrackedNodes(&self->trackedNodes, (ContactTracker*)self);
    self->trackedNodes.hitKind = HIT_KIND_WATER;
}

// Slot 16 of the liquid volume: starts the placed object, fills the put-back places, allocates the
// 0x80-byte item block of its group and, with an oscillator, grows its bounds by the waves' reach.
void StartLiquidVolume(LiquidVolume* self)
{
    ChildWalkFrame fr((s32*)&self->children);
    g_activeListFrames = (ListFrame*)&fr;
    StartPlacedObject(self);
    FillTrackedNodes(&self->trackedNodes);
    self->group.items = (void**)AllocateFrontMemory(0x80);
    if (self->oscillatorPart != 0) {
        self->desc03()->updateBounds(self);
    }
}

// The liquid's velocity at a world point (velocityOut) and its spin (spinOut): its own flow
// (flowVelocity, in the volume's frame) carried into the world with the volume's motion at the
// point taken to the volume's height plane (local z 0), plus, with an oscillator, the waves' rate
// of change at the point (ComputeOscillatorDisplacement's slope). Floaters' velocities are dragged
// toward it; their spin is damped toward none.
void GetLiquidFlowAtPoint(LiquidVolume* self, Vec4* point, Vec4* velocityOut, Vec4* spinOut)
{
    Vec4 local;
    Vec4 velocity;
    Vec4 spin;
    Vec4 wave;
    TransformDirectionBetweenFrames(0, self, point, &local);
    velocity = self->flowVelocity;
    local.z = 0.0f;
    spin = g_zeroVector;
    TransformStateToAncestorFrame(self, 0, &local, 0, &velocity, &spin);
    if (self->oscillatorPart != 0) {
        ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, point, 0, 0, 0, &wave);
        Vu0::Q(velocity) = Vu0::Add(Vu0::Q(velocity), Vu0::Q(wave));
    }
    if (velocityOut != 0) {
        *velocityOut = velocity;
    }
    if (spinOut != 0) {
        *spinOut = spin;
    }
}

// After a floater list has been rebuilt, compares each record's two marks in its floater's flags
// (COLLIDER_FLAG_IN_LIQUID_BEFORE for last frame, _AFTER for this one) to add the record to the
// floater's attachments or remove it, drops the records of colliders no longer in the liquid
// (freeing them in a chain) and clears both marks.
void ReconcileColliderAttachments(World* world, ColliderAttachment** head)
{
    ColliderAttachment** link = head;
    ColliderAttachment* node = *head;
    ColliderAttachment* removed = 0;
    while (node != 0) {
        Collider* floater = node->target;
        ColliderAttachment* next = node->nextOwn;
        // In the liquid now and not before, or the other way: attach or detach.
        if (((floater->colliderFlags >> COLLIDER_FLAG_IN_LIQUID_BEFORE_BIT) & 1) != ((floater->colliderFlags >> COLLIDER_FLAG_IN_LIQUID_AFTER_BIT) & 1)) {
            if (floater->colliderFlags & COLLIDER_FLAG_IN_LIQUID_BEFORE) {
                RemoveColliderAttachment(floater, node);
            } else {
                AddColliderAttachment(floater, node);
            }
        }
        // Keep the records of colliders still in it; chain the rest for release.
        Collider* kept = node->target;
        if (kept->colliderFlags & COLLIDER_FLAG_IN_LIQUID_AFTER) {
            link = &node->nextOwn;
        } else {
            *link = next;
            node->nextOwn = removed;
            removed = node;
        }
        // Clear both marks for the next frame.
        Collider* marked = node->target;
        marked->colliderFlags = marked->colliderFlags & ~COLLIDER_FLAG_IN_LIQUID_AFTER;
        marked->colliderFlags = marked->colliderFlags & ~COLLIDER_FLAG_IN_LIQUID_BEFORE;
        node = next;
    }
    ReleaseAttachRecords(world, removed);
}

// Per-frame update of a liquid volume: after the base update it marks its floaters of last frame,
// then takes as floaters this frame the pushing colliders in contact with its root that its tree
// cuts (MeasureLiquidImmersion not 0), a record for each newcomer. A newcomer falling faster than
// 100 makes a splash where it crossed the surface (when the volume splashes). Each floater that
// got in or out is told, and the group is registered again.
void UpdateLiquidVolume(LiquidVolume* self, f32 dt)
{
    s32 changed = 0;
    UpdateCollider(self, dt);
    if (self->tree.nodes == 0) {
        return;
    }
    World* world = self->world;
    ColliderAttachment* link;
    Collider* c;
    // Mark last frame's floaters (BEFORE), then this frame's (AFTER): every pushing collider in
    // contact that sinks into the liquid; newcomers get a record.
    for (link = self->floaters; link != 0; link = link->nextOwn) {
        link->target->colliderFlags |= COLLIDER_FLAG_IN_LIQUID_BEFORE;
    }
    for (ContactRow* r = ((Collider*)self->root)->contacts->head; r != 0; r = r->next) {
        c = r->other;
        if (c->pushFactor < 0.0001f) {
            continue;
        }
        // Skip colliders with both anchor modes 3 (bit 54, set by UpdateAnchorModeFlags)
        // and effect owners (COLLIDER_FLAG_BODY_UNTOUCHABLE) [inference].
        if (c->colliderFlags & (COLLIDER_FLAG_ANCHORS_LOCKED | COLLIDER_FLAG_BODY_UNTOUCHABLE)) {
            continue;
        }
        if (MeasureLiquidImmersion(self, (TurningCollider*)c, 0, 0) == 0.0f) {
            continue;
        }
        c->colliderFlags |= COLLIDER_FLAG_IN_LIQUID_AFTER;
        if (self->oscillatorPart != 0) {
            ResetRootRestFrames(c);
        }
        if (c->colliderFlags & COLLIDER_FLAG_IN_LIQUID_BEFORE) {
            continue;
        }
        link = TakeAttachRecord(world);
        link->owner = self;
        link->target = c;
        link->nextOwn = self->floaters;
        self->floaters = link;
        if (self->splashes == 0) {
            continue;
        }
        if (!(c->velocity.z < -100.0f)) {
            continue;
        }
        // A newcomer that fell fast: find where it crossed the surface (its path from last frame,
        // the waves' offset taken out), play the splash sound (0x22) by its fall speed and send the
        // spawn message there, scaled by its speed and width (BroadcastSpawnAtPoint: the splash).
        Vec4 from;
        Vec4 to;
        ColliderSpan spans[16];
        Vec4 off;
        if (self->oscillatorPart != 0) {
            Vec4 d;
            ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, &c->worldPos, 0, &d, 0, 0);
            Vu0::Q(off) = Vu0::Sub(Vu0::Vec::Of(d), Vu0::Vec::Of(c->worldPos)).q;
        } else {
            off = g_zeroVector;
        }
        Vu0::Q(from) = Vu0::Sub(Vu0::Vec::Of(c->previousPos), Vu0::Vec::Of(off)).q;
        Vu0::Q(to) = Vu0::Sub(Vu0::Vec::Of(c->worldPos), Vu0::Vec::Of(off)).q;
        f32 h;
        if (c == g_player) {
            h = -75.0f;
        } else {
            h = c->boundsMin.z - c->worldPos.z;
        }
        from.z = from.z + h;
        to.z = to.z + h;
        if (CollectTreeNodeSpans(self->tree.nodes, &from, &to, 0, 0x10, spans) <= 0) {
            continue;
        }
        if (spans[0].entryFace == 0) {
            continue;
        }
        f32 speed = c->velocity.z;
        f32 fullStrengthSpeed = 6.0f;
        f32 strength = (-speed <? fullStrengthSpeed) * 0.16666667f;
        f32 size = ((c->boundsMax.x - c->boundsMin.x) + (c->boundsMax.y - c->boundsMin.y)) * 0.5f;
        if (speed < 0.0f) {
            StartSoundEffect(0x22, 0, c, 0, 10.0f, 1.0f, strength, 0.0f, 0.0f, 0, 0);
            Vu0::Q(spans[0].q[0]) = Vu0::Add(Vu0::Vec::Of(spans[0].q[0]), Vu0::Vec::Of(off)).q;
            BroadcastSpawnAtPoint(&spans[0], self, size * strength);
        }
    }
    // Tell each collider that got in (OBJECT_NOTIFY_CONTACT_BEGAN) or out (_ENDED), and copy the
    // mark to its inLiquid bit.
    for (link = self->floaters; link != 0; link = link->nextOwn) {
        c = link->target;
        u64 f = c->colliderFlags;
        if (((f >> COLLIDER_FLAG_IN_LIQUID_BEFORE_BIT) & 1) != ((f >> COLLIDER_FLAG_IN_LIQUID_AFTER_BIT) & 1)) {
            c->inLiquid = (f >> COLLIDER_FLAG_IN_LIQUID_AFTER_BIT) & 1;
            LiquidFloaterNotice m;
            m.liquid = self;
            m.floater = c;
            c->desc->sendNotification(c, (c->colliderFlags & COLLIDER_FLAG_IN_LIQUID_BEFORE) ? OBJECT_NOTIFY_CONTACT_ENDED : OBJECT_NOTIFY_CONTACT_BEGAN, &m);
            changed = 1;
        }
    }
    ReconcileColliderAttachments(world, &self->floaters);
    if (changed) {
        RegisterLiquidVolumeGroup(self);
    }
}

// Slot 0xDC of the liquid volume, run for each floater: the floater reacts to the liquid through
// its slot 70 (ApplyColliderLiquidContact, or the player's and the skiff's own).
void ApplyLiquidToFloater(LiquidVolume* self, ColliderAttachment* link)
{
    Collider* target = link->target;
    ((AttachNotifyFn)target->desc03()->applyLiquidContact)(target, self);
}

// Handles the destruction message (kind 2) of a liquid volume: when it is the volume itself, it
// lets every floater go and frees the records; when it is a floater, that record is removed and
// the floater is told it is out (OBJECT_NOTIFY_CONTACT_ENDED). Registers the group again if
// anything changed.
void HandleLiquidVolumeNotification(LiquidVolume* self, s32 kind, void* msg)
{
    s32 flag = 0;
    if (kind == OBJECT_NOTIFY_DETACHED) {
        // The volume itself is destroyed: let every floater go.
        if (msg == (void*)self) {
            ColliderAttachment* n = self->floaters;
            if (n != 0) {
                do {
                    RemoveColliderAttachment(n->target, n);
                    n = n->nextOwn;
                } while (n != 0);
            }
            flag = 1;
            ReleaseAttachRecords(self->world, self->floaters);
            self->floaters = 0;
        } else {
            // A floater is destroyed: unlink its record and tell it it is out.
            ColliderAttachment** link = &self->floaters;
            ColliderAttachment* n = *link;
            if (n != 0) {
                if (n->target == (Collider*)msg) {
                    *link = n->nextOwn;
                } else {
                    for (;;) {
                        link = &(*link)->nextOwn;
                        n = *link;
                        if (n == 0) {
                            break;
                        }
                        if (n->target == (Collider*)msg) {
                            *link = n->nextOwn;
                            break;
                        }
                    }
                }
            }
            LiquidFloaterNotice m;
            m.liquid = self;
            m.floater = n->target;
            if (n != 0) {
                n->nextOwn = 0;
                flag = 1;
                RemoveColliderAttachment(n->target, n);
                ReleaseAttachRecords(self->world, n);
            }
            m.floater->desc->sendNotification(m.floater, OBJECT_NOTIFY_CONTACT_ENDED, &m);
        }
    }
    if (flag != 0) {
        RegisterLiquidVolumeGroup(self);
    }
    HandlePlacedObjectNotification(self, kind, msg);
}

// On the root of a liquid volume, rebuilds the group of the volume and its floaters and registers
// it with the world again.
void RegisterLiquidVolumeGroup(LiquidVolume* self)
{
    if (self->root == self) {
        LiquidVolumeGroup* group = &self->group;
        UnregisterObjectGroup(self->world, (FoundList*)group);
        group->items[0] = self;
        group->count = 1;
        ColliderAttachment* node = self->floaters;
        if (node) {
            do {
                group->items[group->count++] = node->target;
                node = node->nextOwn;
            } while (node);
        }
        RegisterObjectGroup(self->world, (FoundList*)group);
    }
}

// How deep collider o is in the liquid: a segment from below the collider (the player's feet 75
// below, or his ground contact if higher; else its lower bound) to its upper bound, shifted back
// by the waves' offset at the collider, is cut by the volume's tree. Gives the first span's length
// as a fraction of the segment, the immersed fraction (0 for none); nOut gets the span's normal,
// hitOut the surface's normal where the segment leaves the liquid (or the z axis).
f32 MeasureLiquidImmersion(LiquidVolume* self, TurningCollider* o, Vec4* nOut, Vec4* hitOut)
{
    Vec4 from;
    Vec4 to;
    ColliderSpan spans[16];
    // The segment, moved back by the oscillator's displacement at the collider.
    if (self->oscillatorPart != 0) {
        ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, &o->worldPos, 0, &from, 0, 0);
        Vu0::Q(from) = Vu0::Q(to) = Vu0::MulXSum(Vu0::Q(o->worldPos), Vu0::Scalar(2.0f), Vu0::Q(from), Vu0::Scalar(-1.0f));
    } else {
        from = to = o->worldPos;
    }
    if (o == g_player) {
        from.z = from.z + -75.0f;
        if (o->groundContact != 0) {
            from.z = o->groundContactPoint.z >? from.z;
        }
    } else {
        from.z = from.z + (o->boundsMin.z - o->worldPos.z);
    }
    to.z = to.z + (o->boundsMax.z - o->worldPos.z);
    s32 n = CollectTreeNodeSpans(self->tree.nodes, &from, &to, 0, 0x10, spans);
    if (n == 0) {
        if (hitOut != 0) {
            *hitOut = g_unitZVector;
        }
        return 0.0f;
    }
    if (nOut != 0) {
        *nOut = spans[0].q[1];
    }
    if (hitOut != 0) {
        if (spans[0].exitFace != 0) {
            *hitOut = *(Vec4*)spans[0].exitFace;
        } else {
            *hitOut = g_unitZVector;
        }
    }
    return spans[0].time[1] - spans[0].time[0];
}

// Grows the box and both radii by the oscillator's largest swing.
void UpdateLiquidVolumeBounds(LiquidVolume* self)
{
    UpdateColliderBounds(self);
    OscPart* r = self->oscillatorPart;
    if (r != 0 && r->owner != 0) {
        Vec4 d;
        ComputeOscillatorMaxDisplacement(r->owner, &d);
        u128 v = Vu0::Q(d);
        f32 len = Vu0::ToFloatMoved(Vu0::SelfLength(v));
        u128 lo = Vu0::Q(self->boundsMin);
        u128 hi = Vu0::Q(self->boundsMax);
        Vu0::Q(self->boundsMax) = Vu0::Add(hi, v);
        Vu0::Q(self->boundsMin) = Vu0::Sub(lo, v);
        self->outerRadius += len;
        self->boundsRadius += len;
    }
}

// Slot 71 of the liquid volume: the hit it offers is its put-back places' (PrepareTrackedNodeHit,
// HIT_KIND_WATER), which return the player to one of them; returns 1.
s32 PrepareLiquidVolumeHit(LiquidVolume* self, void* source, HitRequest* offer)
{
    PrepareTrackedNodeHit(&self->trackedNodes, source, offer);
    return 1;
}

// The volume's put-back places, a property target of the level data (their keys and objects).
void* GetLiquidVolumeTrackedNodes(LiquidVolume* self)
{
    return &self->trackedNodes;
}

// Empties the volume's put-back places (a script built-in).
void ClearLiquidVolumeTrackedNodes(LiquidVolume* self)
{
    self->trackedNodes.found = 0;
}
