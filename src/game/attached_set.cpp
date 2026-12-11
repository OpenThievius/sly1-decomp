// SPDX-License-Identifier: CC0-1.0
// The file from 0x1EEC60 to 0x1EF838 (no .rodata, .data or .bss of its own): the attached set
// (class 0x1F), a collider that moves the objects attached to it. The range 0x1E88D0 to 0x1F2758
// has one static initializer, warp_menu.cpp's at its end, and retail shows no padding or other file
// edge inside it, so it could have been one file; it is cut by role, and each cut is a choice
// (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Having no data, both its cuts
// could lie anywhere from 0x1EE5C8 to 0x1EF868 (vif_writer.cpp says why); they are where the
// class's functions begin and end. Its name is ours, after the class.
#include "common.h"
#include "hit_kind.h"
#include "list_iter.h"
#include "globals.h"
#include "attached_set.h"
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
#include "functions/attached_set.h"

// The message (kind 11) HandleAttachedSetNotification sends the object it detaches.
struct DetachMsg { AttachedSet* self; Collider* obj; };

// The type HandleAttachedSetNotification calls an attached object's contact slot as.
typedef void (*AttachNotifyFn)(void* self, void* arg);

void UpdateColliderBounds(Collider* self);

// The ListFrame of StartAttachedSet's walk of its children, opened and closed by its lifetime.
struct ChildWalkFrame {
    s32* a; s32* b; s32 c; ChildWalkFrame* prev;
    ChildWalkFrame(s32* p) : a(p), b(p), c(p[2]), prev((ChildWalkFrame*)g_activeListFrames) {}
    ~ChildWalkFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// Slot 0 of the attached set: runs InitCollider, sets a flag bit, unit drag and push factors and
// anchors 3, 0, 3, 0, and sets up the tracked nodes.
void InitAttachedSet(AttachedSet* self)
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

// Slot 16 of the attached set: starts the placed object, fills the tracked nodes, allocates the
// 0x80-byte item block of its group and updates its bounds when it has an oscillator part.
void StartAttachedSet(AttachedSet* self)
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

// Gives the position (outA) and velocity (outB) that a point in (given in world space) of the
// attached set has, by taking it into the set's frame and moving it with the set's state up the
// frames to the ancestor (and, if the set has an oscillator, adding the oscillator's displacement
// at the point).
void GetAttachedSetPointMotion(AttachedSet* self, Vec4* in, Vec4* outA, Vec4* outB)
{
    Vec4 local;
    Vec4 velocity;
    Vec4 spin;
    Vec4 wave;
    TransformDirectionBetweenFrames(0, self, in, &local);
    velocity = self->baseVelocity;
    local.z = 0.0f;
    spin = g_zeroVector;
    TransformStateToAncestorFrame(self, 0, &local, 0, &velocity, &spin);
    if (self->oscillatorPart != 0) {
        ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, in, 0, 0, 0, &wave);
        Vu0::Q(velocity) = Vu0::Add(Vu0::Q(velocity), Vu0::Q(wave));
    }
    if (outA != 0) {
        *outA = velocity;
    }
    if (outB != 0) {
        *outB = spin;
    }
}

// After the attach records of an owner have been rebuilt, compares each one's two marker bits in
// its target's flags (59 for the old records, 60 for the new) to remove or add the attachment on
// the target, drops the records without bit 60 from the list (freeing them in a chain) and clears
// both bits.
void ReconcileColliderAttachments(World* world, ColliderAttachment** head)
{
    ColliderAttachment** link = head;
    ColliderAttachment* node = *head;
    ColliderAttachment* removed = 0;
    while (node != 0) {
        Collider* rider = node->target;
        ColliderAttachment* next = node->nextOwn;
        // Riding changed this frame: attach or detach.
        if (((rider->colliderFlags >> COLLIDER_FLAG_RIDING_BEFORE_BIT) & 1) != ((rider->colliderFlags >> COLLIDER_FLAG_RIDING_AFTER_BIT) & 1)) {
            if (rider->colliderFlags & COLLIDER_FLAG_RIDING_BEFORE) {
                RemoveColliderAttachment(rider, node);
            } else {
                AddColliderAttachment(rider, node);
            }
        }
        // Keep the records of riders; chain the rest for release.
        Collider* kept = node->target;
        if (kept->colliderFlags & COLLIDER_FLAG_RIDING_AFTER) {
            link = &node->nextOwn;
        } else {
            *link = next;
            node->nextOwn = removed;
            removed = node;
        }
        // Clear both marks for the next frame.
        Collider* marked = node->target;
        marked->colliderFlags = marked->colliderFlags & ~COLLIDER_FLAG_RIDING_AFTER;
        marked->colliderFlags = marked->colliderFlags & ~COLLIDER_FLAG_RIDING_BEFORE;
        node = next;
    }
    ReleaseAttachRecords(world, removed);
}

// Per-frame update of an attached set (a collider others ride on): after the base update it clears
// the old attach records and takes a new one for each collider in contact with its root that pushes
// and sinks into it (MeasureAttachedSetContactDepth not 0). When the set tells landings and the
// collider fell faster than 100, it checks by a segment test where it landed and notifies it.
void UpdateAttachedSet(AttachedSet* self, f32 dt)
{
    s32 changed = 0;
    UpdateCollider(self, dt);
    if (self->tree.nodes == 0) {
        return;
    }
    World* world = self->world;
    ColliderAttachment* link;
    Collider* c;
    // Mark the colliders riding now (bit 59), then mark those riding after this frame (bit 60):
    // every pushing collider in contact that sinks into the set; newcomers get a record.
    for (link = self->links; link != 0; link = link->nextOwn) {
        link->target->colliderFlags |= COLLIDER_FLAG_RIDING_BEFORE;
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
        if (MeasureAttachedSetContactDepth(self, (TurningCollider*)c, 0, 0) == 0.0f) {
            continue;
        }
        c->colliderFlags |= COLLIDER_FLAG_RIDING_AFTER;
        if (self->oscillatorPart != 0) {
            ResetRootRestFrames(c);
        }
        if (c->colliderFlags & COLLIDER_FLAG_RIDING_BEFORE) {
            continue;
        }
        link = TakeAttachRecord(world);
        link->owner = self;
        link->target = c;
        link->nextOwn = self->links;
        self->links = link;
        if (self->tellsLanding == 0) {
            continue;
        }
        if (!(c->velocity.z < -100.0f)) {
            continue;
        }
        // A newcomer that fell fast: find where it lands on the set, play a splash sound and send
        // the record members a spawn message there, scaled by its speed and width (BroadcastSpawnAtPoint).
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
    // Tell each collider whose riding changed that it got on (10) or off (11).
    for (link = self->links; link != 0; link = link->nextOwn) {
        c = link->target;
        u64 f = c->colliderFlags;
        if (((f >> COLLIDER_FLAG_RIDING_BEFORE_BIT) & 1) != ((f >> COLLIDER_FLAG_RIDING_AFTER_BIT) & 1)) {
            c->onSet = (f >> COLLIDER_FLAG_RIDING_AFTER_BIT) & 1;
            DetachMsg m;
            m.self = self;
            m.obj = c;
            c->desc->sendNotification(c, (c->colliderFlags & COLLIDER_FLAG_RIDING_BEFORE) ? OBJECT_NOTIFY_CONTACT_ENDED : OBJECT_NOTIFY_CONTACT_BEGAN, &m);
            changed = 1;
        }
    }
    ReconcileColliderAttachments(world, &self->links);
    if (changed) {
        RebuildAttachedSet(self);
    }
}

// Slot 0xDC of the attached set: passes the step on to its link's target (that object's slot 46,
// with this set).
void ForwardAttachedSetLinkStep(AttachedSet* self, ColliderAttachment* link)
{
    Collider* target = link->target;
    ((AttachNotifyFn)target->desc03()->applyAttachedSetContact)(target, self);
}

// Handles the destruction message (kind 2) of an attached set: when it is the set itself, it
// detaches all its attached colliders and frees the records; when it is a collider it was carrying,
// that attach record is removed and the collider is told (message 11). Rebuilds the set afterwards
// if anything changed.
void HandleAttachedSetNotification(AttachedSet* self, s32 kind, void* msg)
{
    s32 flag = 0;
    if (kind == OBJECT_NOTIFY_DETACHED) {
        // The set itself is destroyed: let every rider go.
        if (msg == (void*)self) {
            ColliderAttachment* n = self->links;
            if (n != 0) {
                do {
                    RemoveColliderAttachment(n->target, n);
                    n = n->nextOwn;
                } while (n != 0);
            }
            flag = 1;
            ReleaseAttachRecords(self->world, self->links);
            self->links = 0;
        } else {
            // A rider is destroyed: unlink its record and tell it it got off.
            ColliderAttachment** link = &self->links;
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
            DetachMsg m;
            m.self = self;
            m.obj = n->target;
            if (n != 0) {
                n->nextOwn = 0;
                flag = 1;
                RemoveColliderAttachment(n->target, n);
                ReleaseAttachRecords(self->world, n);
            }
            m.obj->desc->sendNotification(m.obj, OBJECT_NOTIFY_CONTACT_ENDED, &m);
        }
    }
    if (flag != 0) {
        RebuildAttachedSet(self);
    }
    HandlePlacedObjectNotification(self, kind, msg);
}

// On the root of an attached set, rebuilds the registered group of the object plus the target of
// each attached link and registers it with the world.
void RebuildAttachedSet(AttachedSet* self)
{
    if (self->root == self) {
        AttachedGroup* group = &self->group;
        UnregisterObjectGroup(self->world, (FoundList*)group);
        group->items[0] = self;
        group->count = 1;
        ColliderAttachment* node = self->links;
        if (node) {
            do {
                group->items[group->count++] = node->target;
                node = node->nextOwn;
            } while (node);
        }
        RegisterObjectGroup(self->world, (FoundList*)group);
    }
}

// Measures how far collider o sinks into the set: a segment from below the collider (the player's
// feet 75 below, else its lower bound) to its upper bound is tested against the set's tree
// (displaced by its oscillator). Gives the first span's length as a fraction of the segment (0 for
// none); nOut gets its normal, hitOut the surface normal or the z axis.
f32 MeasureAttachedSetContactDepth(AttachedSet* self, TurningCollider* o, Vec4* nOut, Vec4* hitOut)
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
void UpdateAttachedSetBounds(AttachedSet* self)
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

// Slot 71 of the attached set (a water body): its hit is its tracked nodes' (PrepareTrackedNodeHit),
// which return the player to one of them; returns 1.
s32 PrepareAttachedSetHit(AttachedSet* self, void* source, HitRequest* offer)
{
    PrepareTrackedNodeHit(&self->trackedNodes, source, offer);
    return 1;
}

// The set's tracked nodes, a property target of the script.
void* GetAttachedSetTrackedNodes(AttachedSet* self)
{
    return &self->trackedNodes;
}

// Empties the set's tracked nodes (a script built-in).
void ClearAttachedSetTrackedNodes(AttachedSet* self)
{
    self->trackedNodes.found = 0;
}
