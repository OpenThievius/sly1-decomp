// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "pickup.h"
#include "asm_functions.h"
#include "flag_table.h"
#include "asm_func.h"
#include "list_iter.h"
#include "timed_state_object.h"
#include "trigger_zone.h"
#include "zone_collider.h"
#include "masked_collider.h"
#include "child_group_object.h"
#include "switched_collider.h"
#include "object_message.h"
#include "world.h"
#include "object_event.h"
#include "transform_object.h"
#include "vu0.h"
#include "object_finder.h"
#include "list_walk.h"
#include "pad_record.h"
#include "globals.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/effect_spawner.h"
#include "functions/flagged_object.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/matrix.h"
#include "functions/object_gatherer.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/path_follower.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/zone_collider.h"
#include "functions/object_properties.h"
#include "functions/world.h"
#include "functions/placed_object.h"
#include "memory_reader.h"
#include "flagged_object.h"
#include "object_gatherer.h"

// An entry of TriggerZoneRecord::targetEntries (UpsertKeyedEntry adds or updates one, SetGatheredWalkerTargets applies a
// list of them): an object's id, a key it answers to (-1 any), and the states to set it to.
struct ZoneTargetEntry {
    s32 id;                 // 0x00
    s32 key;                // 0x04: -1 matches any
    s32 onState;            // 0x08: when the flag is set
    s32 offState;           // 0x0C: otherwise
};

typedef void (*Hook_CE40)(void* self);

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 Arccosine(f32 x);
s32 FindNearestStoredPoint(TriggerZone* self, f32* out);

// The file's .data, in retail's order: two boxes (the corners 0 and the size -1e8 or 1e8) and
// the records that point at them, which QueryPlaneTreePoint reads, then the disc code's sector check
// state (disc_access.cpp uses it; its own .data must start 8-aligned).
f32 g_planeTreeBelowBounds[8] = { 0.0f, 0.0f, 0.0f, 0.0f, -100000000.0f, 0.0f, 0.0f, 0.0f };
f32 g_planeTreeAboveBounds[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 100000000.0f, 0.0f, 0.0f, 0.0f };
f32* g_planeTreeEmptyBelow[4] = { g_planeTreeBelowBounds, 0, 0, 0 };
f32* g_planeTreeEmptyAbove[3] = { g_planeTreeAboveBounds, 0, 0 };
s32 g_discSectorCheckState = 0;

// Initialises a masked collider: scale range 0.8 to 1.2, tint of 16 in each channel, a new
// flag-table index and no receiver.
void InitMaskedCollider(MaskedCollider* self)
{
    MaskedCollider* masked = self;
    InitCollider(self);
    masked->scaleMin = 0.8f;
    masked->scaleMax = 1.2f;
    masked->hitLimit = 1;
    masked->impulseScale = 1.0f;
    masked->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING] = OBJECT_EVENT_FLAG_STRIKE;
    masked->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_STRIKE;
    masked->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = OBJECT_EVENT_FLAG_STRIKE;
    masked->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = OBJECT_EVENT_FLAG_STRIKE;
    masked->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = OBJECT_EVENT_FLAG_STRIKE;
    masked->flagIndex = TakeFlagTableIndex(&g_flagTable);
    masked->receiverKey = -1;
}

// Loads the collider; resolves its receiver from the receiver key (lookup mode 0x101) and
// starts it, or builds the member group when the key is -1.
void LoadMaskedCollider(MaskedCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    if (self->receiverKey == -1) {
        FindOrBuildMemberGroup((void**)&self->receiver, self);
        return;
    }
    BaseObject* receiver = (BaseObject*)FindFirstObjectById(self->world, 0x101, self->receiverKey, self);
    self->receiver = receiver;
    if (receiver != 0) {
        ResolveAndStartObject(receiver);
    }
}

// Copies the collider but keeps its own flag-table index, and gives the copy its own 0x24-byte
// copy of the sound parameters.
void CopyMaskedCollider(MaskedCollider* self, MaskedCollider* other)
{
    s32 saved = self->flagIndex;
    CopyCollider(self, other);
    self->flagIndex = saved;
    if (other->soundParams)
        self->soundParams = CopyToFrontMemory(0x24, other->soundParams);
}

// Starts the placed object and queues AttachMaskedColliderChildren for it.
void StartMaskedCollider(MaskedCollider* self)
{
    StartPlacedObject(self);
    AppendQueuedCall(self->world, (void*)AttachMaskedColliderChildren, self, 0, 0);
}

// A list walk's frame (ListFrame's words) with one more word after it, the flag
// GetClueBottleFound reads for each child.
struct ListFrameWithFlag { s32 list; s32 cursor; s32 link; s32 prev; s32 found; };

// Registers the children of a masked collider in its slot table: skips the kinds that are not its
// business (0x75, 0x7A, 0x53), for a busy collider only the clue bottles not yet found,
// enters each child under the first slot with its id (or a new slot of kind 4) and calls the
// child's method 3.
void AttachMaskedColliderChildren(MaskedCollider* self)
{
    ListFrameWithFlag frame;
    MaskedCollider* child;
    s32 i;
    MaskedQueueEntry* slot;
    if (TestFlagTableBit(&g_flagTable, self->flagIndex)) self->busy = 1;
    s32 list = (s32)&self->children;
    frame.cursor = list;
    frame.list = list;
    s32 old = *(s32*)&g_activeListFrames;
    s32 link = ((ObjectList*)list)->offset;
    *(s32*)&g_activeListFrames = (s32)&frame;
    frame.prev = old;
    s32 head = (s32)self->children.head;
    frame.link = link;
    frame.cursor = head + link;
    child = (MaskedCollider*)head;
    while (child != 0) {
        // Once broken (flag set) only the unfound clue bottles inside come back.
        if (self->busy) {
            if (!IsObjectOfKind(child, 0x2E)) goto next;
            GetClueBottleFound((ClueBottle*)child, &frame.found);
            if (frame.found) goto next;
        }
        if (IsObjectOfKind(child, 0x75)) goto next;
        if (IsObjectOfKind(child, 0x7A)) goto next;
        if (IsObjectOfKind(child, 0x53)) goto next;
        if (IsObjectOfKind(child, 0x27)) child->slots[1].kind = (s32)self;
        // File the child under its keyed slot, or a new slot of kind 4, and take it out of the
        // world until the collider breaks.
        for (i = 0; i < self->slotCount; i++) {
            slot = &self->slots[i];
            if (MatchesObjectId(child, slot->key)) {
                slot->node = (s32)child;
                switch (slot->kind) {
                case 0:
                case 1:
                case 3:
                    goto next;
                case 2:
                case 4:
                default:
                    break;
                }
                break;
            }
        }
        if (i >= self->slotCount) {
            slot = &self->slots[self->slotCount];
            self->slotCount = self->slotCount + 1;
            slot->kind = 4;
            slot->node = (s32)child;
        }
        child->desc->removeFromParent(child);
    next:
        s32 nextChild = *(s32*)frame.cursor;
        frame.cursor = nextChild + frame.link;
        child = (MaskedCollider*)nextChild;
    }
    *(s32*)&g_activeListFrames = frame.prev;
}

// Updates the collider; a busy collider is cleared and told through slot 0x48 of its class that
// its contact ended.
void UpdateMaskedCollider(MaskedCollider* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->busy != 0) {
        self->busy = 0;
        self->desc20()->handleActivation(self);
    }
}

// The masked collider's reaction to an event from another object: ignored while it holds something
// or if the source is not one of its kinds or accepted (IsObjectAccepted), and taken without effect
// when absorbed (OBJECT_EVENT_FLAG_ABSORB). On a knock it applies an
// impulse, and on a strike it shakes the pad when the player did it (not with a projectile), raises
// script event 0x14 and calls its method 0x48 once the count reaches its limit.
s32 HandleMaskedColliderEvent(MaskedCollider* self, ObjectEvent* ev)
{
    Vec4 push;
    Vec4 k;
    s32* counter;
    s32 i;

    // Only the kinds it reacts to, or objects it accepts.
    if (self->hold != 0) {
        return 1;
    }
    if (ev->eventFlags == 0) {
        return 0;
    }
    if (ev->source == 0) {
        return 0;
    }
    if ((ev->source->desc->flags & 2) == 0) {
        return 0;
    }
    for (i = 0; i < self->eventKindCount; i++) {
        if (IsObjectOfKind((MaskedCollider*)ev->source, (s32)self->eventKinds[i]) != 0) {
            break;
        }
    }
    if (i >= self->eventKindCount) {
        if (IsObjectAccepted(self, (PathFollower*)ev->source) == 0) {
            return 0;
        }
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) != 0) {
        return 1;
    }
    // A knock pushes it; a strike counts toward breaking it.
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
        Vu0::Q(k) = Vu0::FromFloatAt(self->impulseScale);
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(ev->velocity), Vu0::Q(k));
        SetColliderAnchors(self, 0, 0, 0, 0);
        ApplyColliderImpulseEvent(self, ev->strength, &ev->pos, &push);
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) == 0) {
        return 1;
    }
    if (ev->source == GetActiveSwitchedCollider()) {
        if ((ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            StartPadRecordPattern(&g_padRecord, 9, 0.3f);
        }
    }
    counter = &self->hitCount;
    self->hitCount++;
    TriggerScriptEvent(self, 0x14, 1, &counter);
    if (self->hitCount >= self->hitLimit) {
        self->desc20()->handleActivation(self);
    }
    return 1;
}

// The larger of two floats, b first in max.s (retail's operand order, as pair_controller.cpp's).
static inline f32 MaxF(f32 first, f32 second) { return second >? first; }

// The sound a released zone plays (the block at 0x6B4, GetMaskedColliderSoundParams).
struct ZoneSound {
    s32 sound;              // 0x00
    f32 farRange;           // 0x04
    f32 nearRange;          // 0x08
    f32 volume;             // 0x0C
};

// Slot 72: the zone lets go, once. Each queued object it found is put back into the world
// (kinds 2 and 3 at rest, the others with a random push and spin, upright for classes 0x2E and
// 0x55) and told so (message 15); unless its flag was already set, the zone tells the object at
// 0x618 or the world's listener of its radius, scatters at its point and plays its sound. It
// leaves its parent's list unless kept, marks itself done in the flag table, tells itself
// (message 14) and its script (event 0x16 if it was done before, 2 if not).
void HandleMaskedColliderActivation(MaskedCollider* self)
{
    s32 wasSet;
    s32 i;

    if (self->hold != 0) {
        return;
    }
    wasSet = TestFlagTableBit(&g_flagTable, self->flagIndex) != 0;
    if (self->quiet == 0) {
        // Put each stored object back into the world: loose ones flung out spinning, those of
        // kinds 2 and 3 at rest; clue bottles and pickups set upright.
        for (i = 0; i < self->slotCount; i++) {
            MaskedQueueEntry* slot = &self->slots[i];
            MaskedCollider* node;
            ObjectMessage msg;
            if (slot->kind == 0) {
                continue;
            }
            node = (MaskedCollider*)slot->node;
            if (node == 0) {
                continue;
            }
            if (IsWorldBodyLimitReached(self->world, node, MatchesObjectId(node, self->matchKey)) != 0) {
                continue;
            }
            if ((node->desc->flags & 1) && !((u32)(slot->kind - 2) < 2)) {
                Vec4 velocity;
                Vec4 spinVelocity;
                f32 randX = RandomFloatInRange(-self->spread, self->spread);
                f32 randY = RandomFloatInRange(-self->spread, self->spread);
                f32 randZ = RandomFloatInRange(-self->spread, self->spread);
                u128 push = Vu0::FromFloats(randX, randY, randZ);
                Vu0::Set(velocity, push);
                f32 scale = RandomFloatInRange(self->scaleMin, self->scaleMax);
                Vu0::Set(velocity, Vu0::MulAddX(push, Vu0::Q(node->pos), Vu0::Scalar(scale)));
                node->desc02()->setVelocity(node, &velocity);
                randX = RandomFloatInRange(-self->spin, self->spin);
                randY = RandomFloatInRange(-self->spin, self->spin);
                randZ = RandomFloatInRange(-self->spin, self->spin);
                Vu0::Q(spinVelocity) = Vu0::FromFloats(randX, randY, randZ);
                node->desc02()->setSpin(node, &spinVelocity);
                if (node->desc->flags & 2) {
                    SetColliderAnchors(node, 0, 0, 0, 0);
                }
            }
            if (slot->kind == 4 || slot->kind == 2) {
                node->desc->addToParent(node);
            }
            if (!((u32)(slot->kind - 2) < 2) && (node->desc->flags & 2)) {
                node->desc->reparent(node, 0);
            } else {
                node->desc->reparent(node, self->parent);
            }
            if (node->desc->flags & 1) {
                if ((u32)(slot->kind - 2) < 2) {
                    node->desc02()->setVelocity(node, (Vec4*)&g_zeroVector);
                    node->desc02()->setSpin(node, (Vec4*)&g_zeroVector);
                } else if (IsObjectOfKind(node, 0x2E) || IsObjectOfKind(node, PICKUP_CLASS_PICKUP)) {
                    Mat3 upright;
                    RotateMatrixUpright(&node->rot, 0, &upright);
                    node->desc02()->setRotation(node, &upright);
                    node->desc02()->setSpin(node, (Vec4*)&g_zeroVector);
                    if (IsObjectOfKind(node, 0x2E)) {
                        SetColliderAnchors(node, 0, 0, 3, 0);
                    } else if (IsObjectOfKind(node, PICKUP_CLASS_TREASURE_KEY)) {
                        node->desc02()->setState(node, 1);
                    } else {
                        node->desc02()->setState(node, 3);
                    }
                }
            }
            msg.p0 = self;
            msg.target = node;
            node->desc->sendNotification(node, 15, &msg);
        }
        // The first break: a blast message or point event, the coin drop and the sound.
        if (!wasSet) {
            Vec4 point;
            SlotMessage release;
            f32 radius;
            BaseObject* other;
            switch (self->radiusKind) {
            case 0:
                radius = MaxF(self->f2A4, self->sphereRadius);
                break;
            case 1:
                radius = MaxF(self->boundRadius, self->outerRadius);
                break;
            }
            other = self->receiver;
            if (other != 0) {
                release.kind = 9;
                release.owner = self;
                release.scale = self->releaseScale;
                release.radius = radius;
                other->desc->receiveMessage(other, &release);
            } else {
                SendPointEventToWorldListener((Quad16*)&self->worldPos, radius);
            }
            TransformPointBetweenFrames(self, 0, &self->scatterPoint, &point);
            DropRewardPickups(&g_assistController, &point, self->coinDropCount, self->coinDropKeepsCountdowns);
            ZoneSound* sound = (ZoneSound*)self->soundParams;
            if (sound != 0) {
                StartSoundEffect(sound->sound, 0, 0, &self->worldPos, sound->farRange, sound->nearRange, sound->volume, 0.0f, 0.0f, 0, 0);
            } else {
                StartSoundEffect(0x2A, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        }
        if (self->keep == 0) {
            self->desc->removeFromParent(self);
        }
    }
    self->hold = 1;
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    self->desc->sendNotification(self, 14, self);
    if (wasSet) {
        TriggerScriptEvent(self, 0x16, 0, 0);
    } else {
        TriggerScriptEvent(self, 2, 0, 0);
    }
}

// Sets the hold flag and mirrors it in the collider's flag-table bit.
void SetObjectHold(MaskedCollider* self, s32 hold)
{
    self->hold = hold;
    if (hold != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    } else {
        ClearFlagTableBit(&g_flagTable, self->flagIndex);
    }
}

// Appends a key of kind 0 to the collider's list of 16 key slots (ignored when full).
void AddMaskedColliderKeyKind0(MaskedCollider* self, s32 value)
{
    if ((u32)self->slotCount < 16) {
        self->slots[self->slotCount].key = value;
        self->slots[self->slotCount].kind = 0;
        self->slotCount++;
    }
}

// Appends a key of kind 1 to the collider's list of 16 key slots (ignored when full).
void AddMaskedColliderKeyKind1(MaskedCollider* self, s32 value)
{
    if ((u32)self->slotCount < 16) {
        self->slots[self->slotCount].key = value;
        self->slots[self->slotCount].kind = 1;
        self->slotCount++;
    }
}

// Appends a key of kind 2 to the collider's list of 16 key slots (ignored when full).
void AddMaskedColliderKeyKind2(MaskedCollider* self, s32 value)
{
    if ((u32)self->slotCount < 16) {
        self->slots[self->slotCount].key = value;
        self->slots[self->slotCount].kind = 2;
        self->slotCount++;
    }
}

// Appends a key of kind 3 to the collider's list of 16 key slots (ignored when full).
void AddMaskedColliderKeyKind3(MaskedCollider* self, s32 value)
{
    if ((u32)self->slotCount < 16) {
        self->slots[self->slotCount].key = value;
        self->slots[self->slotCount].kind = 3;
        self->slotCount++;
    }
}

// Turns the player bit (1) of the collider's accept mask on or off; the mask becomes 8 when
// nothing else would be accepted.
void SetAcceptsPlayer(MaskedCollider* self, s32 enabled)
{
    if (enabled) {
        self->mask = (self->mask | 1) & ~8;
    } else {
        self->mask &= ~1;
        if (self->mask == 0) self->mask = 8;
    }
}

// Whether the collider accepts the player (bit 1 of its mask).
void GetAcceptsPlayer(MaskedCollider* self, s32* result)
{
    *result = self->mask & 1;
}

// Turns the flagged-objects bit (4) of the collider's accept mask on or off; the mask becomes 8
// when nothing else would be accepted.
void SetAcceptsFlaggedObjects(MaskedCollider* self, s32 enabled)
{
    if (enabled) {
        self->mask = (self->mask | 4) & ~8;
    } else {
        self->mask &= ~4;
        if (self->mask == 0) self->mask = 8;
    }
}

// Whether the collider accepts flagged objects (bit 4 of its mask).
void GetAcceptsFlaggedObjects(MaskedCollider* self, s32* result)
{
    *result = (self->mask >> 2) & 1;
}

// Adds an object id to the collider's list of 4 accepted ids and turns on the list bit (2) of
// its mask.
void AddAcceptedObjectId(MaskedCollider* self, s32 value) { if ((u32)self->acceptedIdCount < 4) { self->acceptedIds[self->acceptedIdCount++] = value; self->mask |= 2; } }

// Adds a kind to the collider's list of 4 accepted kinds and turns on the list bit (2) of its
// mask.
void AddAcceptedKind(MaskedCollider* self, s32 value)
{
    s32 n = self->acceptedKindCount;
    if ((u32)n < 4) {
        self->acceptedKinds[n] = value;
        self->acceptedKindCount = n + 1;
        self->mask |= 2;
    }
}

// Adds an entry to the collider's list of 3 and turns on the list bit (2) of its mask.
void AddMaskedColliderListEntry(MaskedCollider* self, void* value) { if ((u32)self->eventKindCount < 3) { self->eventKinds[self->eventKindCount++] = value; self->mask |= 2; } }

// The collider's sound parameters, created on first use.
void* GetMaskedColliderSoundParams(MaskedCollider* self)
{
    if (!self->soundParams) InitSoundParams((SoundRecord**)&self->soundParams);
    return self->soundParams;
}

// Whether a masked collider accepts an object by its mask: no mask accepts everything; bit 0
// accepts the active switched collider, bit 4 any object of flag 0x20, and bit 2 an object whose id
// or kind is in the collider's id list or kind list.
s32 IsObjectAccepted(MaskedCollider* self, BaseObject* object)
{
    if (self->mask == 0) {
        return 1;
    }
    if (self->mask & 1) {
        if (object == GetActiveSwitchedCollider()) {
            return 1;
        }
    }
    if (self->mask & 4) {
        if (object->desc->flags & 0x20) {
            return 1;
        }
    }
    if ((self->mask & 2) == 0) {
        return 0;
    }
    for (s32 i = 0; i < self->acceptedIdCount; i++) {
        if (MatchesObjectId(object, self->acceptedIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->acceptedKindCount; i++) {
        if (IsObjectOfKind(object, self->acceptedKinds[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Updates the collider; state 1 moves to state 2 once the object has been tried twice or its
// time limit has passed since the stamp.
void UpdateTimedState(TimedStateObject* self, f32 dt)
{
    s32 next;

    UpdateCollider(self, dt);
    next = self->state;
    if (next != 0) {
        if (next == 1) {
            if (self->tries >= 2 || self->limit < g_gameTime - self->stamp) {
                next = 2;
            }
        }
    }
    SetTimedState(self, next);
}

// After the base handling, notification 0xF about this object starts the timed state 1.
void HandleTimedStateNotification(TimedStateObject* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == 0xF) {
        if ((TimedStateObject*)msg->target == self) {
            SetTimedState(self, 1);
        }
    }
}

// Whether the contact counts: no for an object with flag bit 55, yes when it accepts all, and
// otherwise no for an object of kind 0x27 unless its child allows it.
s32 TestTimedStateContact(TimedStateObject* self, Collider* src)
{
    s32 isKind;
    if (src->colliderFlags & (1ULL << 55)) return 0;
    if (self->acceptAll != 0) return 1;
    TimedStateFilterObject* child = self->child;
    if (child == 0 || child->f694 == 0) {
        isKind = IsObjectOfKind(src, 0x27);
        if (isKind != 0) return 0;
    }
    return 1;
}

// Changes the timed state and stamps the time; entering state 2 fades the object out.
void SetTimedState(TimedStateObject* self, s32 state)
{
    if (state != self->state) {
        // stored through the field's address, which flags the store neither as a member nor as
        // a scalar: a member store changes retail's schedule (docs/toolchain/alias-classes.md)
        *&self->state = state;
        f32 now = g_gameTime;
        self->stamp = now;
        if (state == 2) {
            (void)FadeOutPlacedObject(self, self->param);
        }
    }
}

// Initialises the masked collider to accept the player and flagged objects (mask 5).
void InitPlayerFlaggedCollider(PlayerFlaggedCollider* self)
{
    InitMaskedCollider(self);
    self->mask = 5;
    self->coinDropCount = -1;
}

// Initialises the masked collider with mask 1, scale 1.0 and no anchor presets.
void InitMassScalingCollider(MassScalingCollider* self)
{
    InitMaskedCollider(self);
    self->mask = 1;
    self->scale = 1.0f;
    self->turnAnchorPreset = -1;
    self->moveAnchorPreset = -1;
}

// When the collider is not held or busy, takes the other object of a contact pair (by index) if
// accepted: applies its anchor presets, marks the collider busy, remembers the object and
// scales the mass by the scale.
void LatchContactObject(MassScalingCollider* self, u8* table, s32 index)
{
    BaseObject* other;
    s32 one;

    if (self->hold != 0) return;
    one = 1;
    other = *(BaseObject**)(table + ((one - index) << 6));
    if (self->busy != 0) return;
    if (IsObjectAccepted(self, other) == 0) return;
    if (self->turnAnchorPreset != -1) SetColliderTurnAnchorPreset(self, self->turnAnchorPreset);
    if (self->moveAnchorPreset != -1) SetColliderMoveAnchorPreset(self, self->moveAnchorPreset);
    self->busy = one;
    self->cur = other;
    self->mass = self->mass * self->scale;
}

// After LatchContactObject, remembers the other object of the contact pair as the collider's
// switched collider when it is of kind 5 and accepted.
void LatchAcceptedSwitchedCollider(LatchedSwitchCollider* self, u8* table, s32 index)
{
    BaseObject* other;

    LatchContactObject(self, table, index);
    if (self->hold != 0) return;
    other = *(BaseObject**)(table + ((1 - index) << 6));
    if (IsObjectOfKind(other, 5) != 0) {
        if (IsObjectAccepted(self, other) != 0) {
            self->latchedCollider = (SwitchedCollider*)other;
        }
    }
}

// Updates the masked collider and, if a switched collider was latched, sends it the owner
// message when it is still the active one, then forgets it.
void UpdateLatchedSwitchCollider(LatchedSwitchCollider* self, f32 dt)
{
    s32 request[4];
    UpdateMaskedCollider(self, dt);
    if (self->latchedCollider != 0) {
        if (self->latchedCollider != GetActiveSwitchedCollider()) {
            self->latchedCollider = 0;
            return;
        }
        InitHitRequest((HitRequest*)request, self->hitKind, self);
        SwitchedCollider* latched = self->latchedCollider;
        latched->desc05()->applyHit(latched, request);
        self->latchedCollider = 0;
    }
}

// A face of a mesh's tree as the walk reads it: its plane.
struct TreeFace {
    Vec4 normal;            // 0x00
    f32 offset;             // 0x10
};

// An entry of the tree walk's stack: the part of the segment from start on, in a subtree.
struct TreeWalkEntry {
    FaceTreeNode* node;     // 0x00: the subtree still to walk (0: the segment is in a leaf)
    f32 start;              // 0x04: where the part starts
    FaceTreeNode* solid;    // 0x08: the node behind whose face the part lies (0: in front)
    TreeFace* face;         // 0x0C: the face crossed at start
};

// The spans of the segment segStart-segEnd behind the faces of the tree at root, at most max of them, into
// spans: each run of the segment behind one solid node (of the group groups gives it, when given),
// from the point it enters to the point it leaves and the faces crossed there.
s32 CollectTreeNodeSpans(FaceTreeNode* root, Vec4* segStart, Vec4* segEnd, s32* groups, s32 max, ColliderSpan* spans)
{
    TreeWalkEntry cur;
    TreeWalkEntry stack[32];
    TreeWalkEntry* top = stack;
    ColliderSpan* span = 0;
    ColliderSpan* next = spans;
    cur.node = root;
    cur.start = 0.0f;
    cur.solid = 0;
    cur.face = 0;
    top->node = 0;
    top->start = 1.0f;
    top->solid = 0;
    top->face = 0;
    for (;;) {
        f32 one = 1.0f;
        // A leaf: a solid part either extends the open span (same exit face, same group) or
        // starts a new one; then take the next part from the stack.
        while (cur.node == 0) {
            if (cur.solid != 0) {
                if (span != 0 && cur.face == span->exitFace &&
                    (groups == 0 || span->group == groups[cur.solid - root])) {
                    {
                    f32 exitAt = top->start;
                    Vu0::Q(span->q[1]) = Vu0::MulXSum(Vu0::Vec::Of(*segStart), Vu0::Vec::Scalar(1.0f - exitAt), Vu0::Vec::Of(*segEnd), Vu0::Vec::Scalar(exitAt)).q;
                    }
                    span->exitFace = top->face;
                    Quad16* src = (Quad16*)top->face;
                    if (src == 0) {
                        src = (Quad16*)&g_zeroVector;
                    }
                    span->q[3] = *src;
                    span->time[1] = top->start;
                } else {
                    if (next - spans >= max) {
                        return max;
                    }
                    span = next++;
                    FillMemory(span, 0, 0x70);
                    Vu0::Q(span->q[0]) = Vu0::MulXSum(Vu0::Vec::Of(*segStart), Vu0::Vec::Scalar(1.0f - cur.start), Vu0::Vec::Of(*segEnd), Vu0::Vec::Scalar(cur.start)).q;
                    {
                    f32 exitAt = top->start;
                    Vu0::Q(span->q[1]) = Vu0::MulXSum(Vu0::Vec::Of(*segStart), Vu0::Vec::Scalar(1.0f - exitAt), Vu0::Vec::Of(*segEnd), Vu0::Vec::Scalar(exitAt)).q;
                    }
                    span->entryFace = cur.face;
                    span->exitFace = top->face;
                    if (cur.face != 0) {
                        span->q[2] = *(Quad16*)cur.face;
                    }
                    if (top->face != 0) {
                        span->q[3] = *(Quad16*)top->face;
                    }
                    span->time[0] = cur.start;
                    span->time[1] = top->start;
                    if (groups != 0) {
                        span->group = groups[cur.solid - root];
                    }
                }
            }
            if (top <= stack) {
                return next - spans;
            }
            cur = *top;
            top--;
        }
        // A node: both ends on one side follow that side; a crossing within the part splits it,
        // the far piece pushed for later.
        FaceTreeNode* node = cur.node;
        TreeFace* face = (TreeFace*)node->face;
        f32 da = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(*segStart), Vu0::Vec::Of(face->normal))) - face->offset;
        f32 db = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*segEnd), Vu0::Vec::Of(face->normal))) - face->offset;
        if (da <= 0.0f && db <= 0.0f) {
            cur.solid = node;
            cur.node = node->back;
            continue;
        }
        if (0.0f < da && 0.0f < db) {
            cur.solid = 0;
            cur.node = cur.node->front;
            continue;
        }
        f32 cross = da / (da - db);
        f32 dIn = db * cur.start + (one - cur.start) * da;
        f32 dOut = db * top->start + (one - top->start) * da;
        if (cur.start < cross && cross < top->start) {
            top++;
            top->start = cross;
            top->face = (TreeFace*)cur.node->face;
            if (dIn <= 0.0f) {
                top->solid = 0;
                top->node = cur.node->front;
            } else {
                top->solid = cur.node;
                top->node = cur.node->back;
            }
        }
        if (dIn < 0.0f || (dIn == 0.0f && dOut <= 0.0f)) {
            cur.solid = cur.node;
            cur.node = cur.node->back;
        } else {
            cur.solid = 0;
            cur.node = cur.node->front;
        }
    }
}

// A node of a plane tree: its plane and the two sides (the boxes g_planeTreeEmptyBelow and g_planeTreeEmptyAbove are
// such nodes, with a box for a plane); QueryPlaneTreePoint appends the nodes of the pieces it cuts.
struct PlaneTreePlane {
    Vec4 normal;            // 0x00
    f32 offset;             // 0x10
};

struct PlaneTreeNode {
    PlaneTreePlane* plane;  // 0x00
    PlaneTreeNode* below;   // 0x04
    PlaneTreeNode* above;   // 0x08
};

struct PlaneTreeOutput {
    PlaneTreeNode* cur;     // 0x00: the next node to write
};

// Classifies a point against a tree of planes within eps: gives 0 (outside), 1 (inside) or 2 (near
// a plane, in which case the part of the tree that the point's neighbourhood reaches is copied into
// out). It follows one side while the point is more than eps from the plane, and both sides when it
// is within eps.
s32 QueryPlaneTreePoint(PlaneTreeNode* node, Vec4* point, f32 eps, PlaneTreeOutput* output)
{
    f32 distance;
    s32 result;
    while (node != 0) {
        PlaneTreePlane* pl = node->plane;
        f32 dot = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*point), Vu0::Q(pl->normal)));
        distance = dot - pl->offset;
        if (eps < distance) {
            node = node->above;
            continue;
        }
        if (distance < -eps) {
            node = node->below;
            continue;
        }
        s32 lo;
        s32 hi;
        PlaneTreeNode* loNode;
        PlaneTreeNode* hiNode;
        // Near the plane: classify both sides, and copy a node for the cut when they differ.
        if (node->below != 0) {
            lo = QueryPlaneTreePoint(node->below, point, eps, output);
            loNode = output->cur - 1;
        } else {
            lo = 0;
        }
        if (node->above != 0) {
            hi = QueryPlaneTreePoint(node->above, point, eps, output);
            hiNode = output->cur - 1;
        } else {
            hi = 1;
        }
        if (lo == hi && hi != 2) {
            result = hi;
            goto done;
        }
        output->cur->plane = node->plane;
        switch (lo) {
        case 0:
            output->cur->below = 0;
            break;
        case 1:
            output->cur->below = (PlaneTreeNode*)g_planeTreeEmptyBelow;
            break;
        case 2:
            output->cur->below = loNode;
            break;
        }
        switch (hi) {
        case 0:
            output->cur->above = (PlaneTreeNode*)g_planeTreeEmptyAbove;
            break;
        case 1:
            output->cur->above = 0;
            break;
        case 2:
            output->cur->above = hiNode;
            break;
        }
        result = 2;
        output->cur++;
        goto done;
    }
    result = eps < distance;
done:
    return result;
}

LINKER_REMNANT(func_0013E650);

ASM_FUNC(func_0013E658);

// Copies a collision tree for a copy of its mesh: the counts, and a new node array (from front
// memory) in which every face and node pointer is moved by the offset between the old mesh and the
// new one.
void CloneTreeNodes(CollisionMesh* self, MeshTree* src, CollisionMesh* base, MeshTree* dst)
{
    dst->count = src->count;
    dst->count2 = src->count2;
    dst->nodes = (FaceTreeNode*)AllocateFrontMemory(src->count * 12);
    for (s32 i = 0; i < dst->count; i++) {
        FaceTreeNode* srcNode = &src->nodes[i];
        FaceTreeNode* dstNode = &dst->nodes[i];
        dstNode->face = (void*)((s32)base->faces + ((s32)srcNode->face - (s32)self->faces));
        dstNode->back = srcNode->back != 0 ? (FaceTreeNode*)((s32)dst->nodes + ((s32)srcNode->back - (s32)src->nodes)) : 0;
        dstNode->front = srcNode->front != 0 ? (FaceTreeNode*)((s32)dst->nodes + ((s32)srcNode->front - (s32)src->nodes)) : 0;
    }
}

// Looks up each id of the pair's list under its owner and, for each object found, adds it to
// the queued objects and starts it.
void ResolveZoneObjects(void* self, ZoneSideRecord* list, void* context)
{
    s32 n = list->seen.count;
    s32* items = list->seen.values;
    for (s32 i = 0; i < n; i++) {
        void* object = FindFirstObjectById((World*)self, 0x104, items[i], context);
        if (object) {
            AppendToQueuedObjects(list, (BaseObject*)object);
            ResolveAndStartObject((BaseObject*)object);
        }
    }
}

// Whether the object matches any id of the list.
s32 IsObjectInIdList(IdQueue* set, void* key)
{
    s32 i = set->count - 1;
    s32* base = set->values;
    if (i >= 0) {
        s32* cursor = (s32*)(i * 4 + (s32)base);
        do {
            if (MatchesObjectId((BaseObject*)key, *cursor) != 0) {
                return 1;
            }
            i--;
            cursor--;
        } while (i >= 0);
    }
    return 0;
}

// Adds an object to the pair's list of queued objects; false once the list has 16.
bool AppendToQueuedObjects(ZoneSideRecord* pair, BaseObject* value)
{
    pair->queued.values[pair->queued.count++] = value;
    return pair->queued.count < 16;
}

// Adds a value to a queue of at most 16; false once it is full.
bool AppendToObjectQueue(IdQueue* queue, s32 value)
{
    queue->values[queue->count++] = value;
    return queue->count < 16;
}

// Gives the zone record a flag-table index and no sequence.
void InitZoneRecord(TriggerZoneRecord* self)
{
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->sequenceId = -1;
}

// Takes the children of a collider that are of flag 0x40 into the zone record's first queue (and
// records the collider as its owner), skipping the ones already seen in either of its queues.
void CollectZoneChildren(TriggerZoneRecord* self, Collider* collider)
{
    ListFrame it;
    ListWalkBegin::Of(&it, &collider->children);
    self->owner = collider;
    BaseObject* node;
    while ((node = ListWalkNextBase::Of(&it)) != 0) {
        if (node->desc->flags & 0x40) {
            if (IsObjectInIdList(&self->pairs[1].seen, node) == 0) {
                if (IsObjectInIdList(&self->pairs[0].seen, node) == 0) {
                    AppendToQueuedObjects(&self->pairs[0], node);
                }
            }
        }
    }
    g_activeListFrames = (ListFrame*)it.prev;
}

// Starts a zone record: mode -1, resolves the objects of both pairs, and, for a persistent
// record whose flag-table bit is set, queues DeferZoneRecordActivation.
void StartZoneRecord(TriggerZoneRecord* self)
{
    s32 n;
    ZoneSideRecord* p;
    void* target;

    self->mode = -1;
    target = self->owner->world;
    p = self->pairs;
    n = 1;
    do {
        ResolveZoneObjects(target, p, self->owner);
        p++;
    } while (--n >= 0);
    if (self->persistent != 0) {
        if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
            AppendQueuedCall((World*)target, (void*)DeferZoneRecordActivation, self, 0, 0);
        }
    }
}

// Queued call: the first run (mode 0) queues itself once more with mode 0xC, and the run after
// that activates the zone record, so the activation is deferred by a queue pass.
void DeferZoneRecordActivation(void* selfp, s32 mode)
{
    TriggerZoneRecord* self = (TriggerZoneRecord*)selfp;
    if (mode == 0) {
        AppendQueuedCall(self->owner->world, (void*)DeferZoneRecordActivation, self, 0xC, 0);
    } else {
        ActivateZoneRecord(self, 1, 1);
    }
}

// Sets a zone target entry (a flag, then id, key and state) in the zone's table of 8.
void SetZoneEntry(TriggerZoneRecord* self, s32 flag, s32 id, s32 key, s32 state)
{
    UpsertKeyedEntry((ZoneTargetEntry*)self->targetEntries, 8, &self->targetEntryCount, flag, id, key, state);
}

// Changes the zone record's mode and stamps the time; going from 0 to 1 activates the record,
// going to 0 from any mode but -1 deactivates it.
void SetZoneMode(TriggerZoneRecord* self, s32 mode)
{
    s32 old = self->mode;
    if (mode == old) {
        return;
    }
    s32 activate = 0;
    if (old == 0) {
        activate = (mode == 1);
    }
    s32 deactivate = 0;
    if (old != -1) {
        if (mode == 0) {
            deactivate = 1;
        }
    }
    // stored through the field's address, which flags the store neither as a member nor as a
    // scalar: a member store changes retail's schedule (docs/toolchain/alias-classes.md)
    *&self->mode = mode;
    self->stamp = g_gameTime;
    ClearRootTries(self->owner);
    if (activate != 0) {
        ActivateZoneRecord(self, 0, 0);
    }
    if (deactivate != 0) {
        DeactivateZoneRecord(self, 0);
    }
}

// Sets the on-state (flag set) or off-state of the entry with the id and the key (or any key),
// adding the entry if there is room (capacity); 0 when the table is full.
s32 UpsertKeyedEntry(ZoneTargetEntry* table, s32 capacity, s32* count, s32 flag, s32 id, s32 key, s32 state)
{
    for (s32 i = 0; i < *count; i++) {
        ZoneTargetEntry* existing = &table[i];
        if (existing->id == id && (existing->key == -1 || existing->key == key)) {
            if (flag != 0) {
                existing->onState = state;
            } else {
                existing->offState = state;
            }
            return 1;
        }
    }
    s32 n = *count;
    if (n + 1 >= capacity) {
        return 0;
    }
    *count = n + 1;
    ZoneTargetEntry* added = (ZoneTargetEntry*)((n << 4) + (s32)table);
    added->id = id;
    added->key = key;
    if (flag != 0) {
        added->onState = state;
        added->offState = -1;
    } else {
        added->offState = state;
        added->onState = -1;
    }
    return 1;
}

// For each of n entries, gathers the object with the entry's id, finds the walker handle with the
// entry's key on it and sets that walker's target to the entry's on-state (flag set) or off-state
// (flag clear), unless it is -1. Stops at the first entry whose object cannot be found.
void SetGatheredWalkerTargets(void* self, s32 n, ZoneTargetEntry* entries, void* context, s32 flag)
{
    s32 count = 0;
    void* found;
    if (n > 0) {
        ZoneTargetEntry* entry = entries;
        do {
            if (GatherObjectsByMode((World*)self, 0x304, entry->id, context, 1, &found) != 1) {
                return;
            }
            void* walker = FindObjectHandle((PlacedObject*)found, entry->key);
            if (walker == 0) {
                count++;
            } else {
                s32 state;
                if (flag != 0) {
                    state = entry->onState;
                } else {
                    state = entry->offState;
                }
                if (state != -1) {
                    SetStateWalkerTarget((StateWalker*)walker, state);
                }
                count++;
            }
            entry++;
        } while (count < n);
    }
}

// An object queued in a zone (RunZoneRecordEntries): the id of the object it goes to and a flag.
struct ZoneQueuedObject { u8 pad[0x40]; s32 targetId; s32 flag44; };

// Runs a zone record's queued objects for a mode: seeks the animation players of each (forward or
// backward by the sign of the seek time and the reversed flag), sets the gathered walker targets
// and, when the record has a step sequence, resets it (mode 1) or has it choose its state (mode 0).
void RunZoneRecordEntries(TriggerZoneRecord* self, s32 mode, s32 restoreSeek, s32 restored)
{
    s32 n = self->pairs[mode].queued.count;
    // Play each queued object's clip toward its end, back toward its start when reversed (or
    // restored to a past seek).
    {
        BaseObject** list = self->pairs[mode].queued.values;
        s32 i;
        for (i = 0; i < n; i++) {
            ZoneQueuedObject* queued = (ZoneQueuedObject*)list[i];
            void* other;
            s32 dir;
            if (MatchesObjectId(self->owner, queued->targetId)) {
                other = self->owner;
            } else if (queued->targetId != -1) {
                other = FindFirstObjectByIdMode4(self->owner->world, queued->targetId, self->owner);
            } else {
                other = 0;
            }
            if (restoreSeek != 0 && queued->flag44 == 0) {
                f32 seekTime = self->seekTime;
                dir = 0;
                if (seekTime >= 0.0f) {
                    dir = 2;
                }
                FindOrCreateSeekedAnimationPlayer(queued, (BaseObject*)other, dir, 0, 0.0f, seekTime);
            } else if (self->reversed != 0) {
                f32 seekTime = self->seekTime;
                dir = 0;
                if (seekTime < 0.0f) {
                    dir = 2;
                }
                FindOrCreateSeekedAnimationPlayer(queued, (BaseObject*)other, dir, 0, 0.0f, seekTime);
            } else {
                FindOrCreateSeekedAnimationPlayer(queued, (BaseObject*)other, 1, 0, 0.0f, self->seekTime);
            }
        }
    }
    // The state walkers listed for the mode, then the step sequence.
    SetGatheredWalkerTargets(self->owner->world, self->targetEntryCount, (ZoneTargetEntry*)self->targetEntries, self->owner, mode == 0);
    if (self->sequenceId != -1 && restored == 0) {
        void* sequence = FindFirstObjectByIdMode4(self->owner->world, self->sequenceId, self->owner);
        if (mode != 0) {
            if (mode == 1) {
                ResetStepSequence((StepSequence*)sequence);
            }
            return;
        }
        ChooseStepSequenceState((StepSequence*)sequence);
    }
}

// Activates a zone record: raises script event 2 (0x16 when restored is set) on its owner, plays its sound
// unless silent, runs its queued entries, leaves the active mode unless it stays active, sets its
// saved flag if persistent and sends its owner notification 0xC.
void ActivateZoneRecord(TriggerZoneRecord* self, s32 restoreSeek, s32 restored)
{
    if (restored != 0) {
        TriggerScriptEvent(self->owner, 0x16, 0, 0);
    } else {
        TriggerScriptEvent(self->owner, 2, 0, 0);
    }
    if (self->silent == 0) {
        if (restored == 0) {
            StartSoundEffect(2, 0, self->owner, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
    RunZoneRecordEntries(self, 0, restoreSeek, restored);
    if (self->staysActive == 0) {
        SetZoneMode(self, 2);
    }
    if (self->persistent != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    }
    self->owner->desc->sendNotification(self->owner, 0xC, self);
}

// Triggers script event 3, runs the record's off entries and tells the owner (message 13).
void DeactivateZoneRecord(TriggerZoneRecord* self, s32 restoreSeek)
{
    TriggerScriptEvent(self->owner, 3, 0, 0);
    RunZoneRecordEntries(self, 1, restoreSeek, 0);
    Collider* owner = self->owner;
    owner->desc->sendNotification(owner, 13, self);
}

// Initialises the collider and its zone record.
void InitTriggerZone(TriggerZone* self)
{
    InitCollider(self);
    InitZoneRecord(&self->zone);
}

// Loads the collider and collects the zone's children.
void LoadTriggerZone(TriggerZone* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    CollectZoneChildren(&self->zone, self);
}

// Adds a quad to the trigger zone; an object matching id 0x200 puts its quad first (shifting
// the others up), any other goes last.
void AddTriggerZoneQuad(TriggerZone* self, void* object, TriggerZoneQuad* quad)
{
    s32 n = self->quadCount;
    s32 idx;
    if (MatchesObjectId((BaseObject*)object, 0x200)) {
        idx = 0;
        if (n > 0) {
            u8* end = (u8*)self + n * 16;
            s32 size = n * 16;
            // address arithmetic over a variable index
            MoveMemory((u8*)(size + (s32)self) + 0x7C0, &self->quads[0], size);
        }
    } else {
        idx = n;
    }
    self->quads[idx] = *quad;
    self->quadCount++;
}

// The 0x30-byte entry copied as three quadwords.
struct __attribute__((aligned(16))) ZoneEntryBlock { u8 bytes[0x30]; };

// n rotations moved by one place: the size is the inline's own product, which retail multiplies
// again apart from the destination's.
static inline void MoveRotations(void* dst, void* src, s32 n) { MoveMemory(dst, src, n * 0x30); }

// Adds a rotation entry to the trigger zone; an object matching id 0x200 puts its entry first
// (shifting the others up), any other goes last.
void AddTriggerZoneRotation(TriggerZone* self, BaseObject* object, Mat3* rotation)
{
    s32 n = self->rotationCount;
    s32 idx;
    if (MatchesObjectId(object, 0x200)) {
        idx = 0;
        if (n > 0) {
            MoveRotations(&self->entries[n], &self->entries[0], n);
        }
    } else {
        idx = n;
    }
    *(ZoneEntryBlock*)&self->entries[idx] = *(ZoneEntryBlock*)rotation;
    self->rotationCount++;
}

struct ZoneListFrame {
    void* list;
    void* cursor;
    s32 linkOffset;
    ZoneListFrame* prev;
    ZoneListFrame(ObjectList* source)
    {
        list = source;
        cursor = source;
        ZoneListFrame* previous = (ZoneListFrame*)g_activeListFrames;
        linkOffset = source->offset;
        g_activeListFrames = (ListFrame*)this;
        prev = previous;
    }
    ~ZoneListFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// The address of a matrix's row i.
static inline Vec4* RowOf(Mat3* matrix, s32 i)
{
    return &matrix->r[i];
}

// The trigger zone's start method: starts the placed object and its zone record, sets mode 0 and
// takes its child markers: in state 0 each quad marker (kind 0x7E) becomes a stored point, in state
// 1 each rotation marker (0x73) a stored rotation, and the kind 0x76 child is kept as the marker
// node. It then constrains the points (state 0) or works out the plane vectors (state 1).
void StartTriggerZone(TriggerZone* self)
{
    ZoneListFrame frame(&self->children);
    Vec4 work;
    StartPlacedObject(self);
    StartZoneRecord(&self->zone);
    SetTriggerZoneMode(self, 0);
    s32 state = self->state;
    // Take the child markers: points in state 0, rotations in state 1, and the hook.
    void* head = *(void**)frame.cursor;
    frame.cursor = (void*)((s32)head + frame.linkOffset);
    PlacedObject* node = (PlacedObject*)head;
    if (node != 0) {
        do {
            if (state == 0 && IsObjectOfKind(node, 0x7E)) {
                TransformPointBetweenFrames(self, (PlacedObject*)self->parent, (Vec4*)&((TransformObject*)node)->pos, &work);
                AddTriggerZoneQuad(self, node, (TriggerZoneQuad*)&work);
            } else if (state == 1 && IsObjectOfKind(node, 0x73) && !IsObjectOfKind(node, 0x75)) {
                Mat3 rotation;
                TransformRotationBetweenFrames(self, (PlacedObject*)self->parent, (Mat3*)&((TransformObject*)node)->rot, &rotation);
                AddTriggerZoneRotation(self, node, &rotation);
                node->desc->removeFromParent(node);
            }
            if (IsObjectOfKind(node, 0x76)) {
                self->hook = (HookSpot*)node;
            }
            void* next = *(void**)frame.cursor;
            frame.cursor = (void*)((s32)next + frame.linkOffset);
            node = (PlacedObject*)next;
        } while (node != 0);
    }
    switch (state) {
    // A sliding zone: points held to its axis; the limits face along the line of points.
    case 0: {
        s32 i;
        for (i = 0; i < self->quadCount; i++) {
            Vu0::Q(work) = Vu0::Sub(Vu0::Q(self->quads[i]), Vu0::Q(self->pos));
            ConstrainColliderVector(self, &self->linearAnchor, &work, &work, 0);
            Vu0::Q(self->quads[i]) = Vu0::Add(Vu0::Q(self->pos), Vu0::Q(work));
        }
        u128 span = Vu0::Sub(Vu0::Q(self->quads[self->quadCount - 1]), Vu0::Q(self->quads[0]));
        Vu0::Q(self->firstLimitNormal) = span;
        Vu0::Q(self->firstLimitNormal) = Vu0::DivX(span, Vu0::Length(span));
        Vu0::Q(self->secondLimitNormal) = Vu0::MulX(Vu0::Q(self->firstLimitNormal), Vu0::Scalar(-1.0f));
        break;
    }
    // A turning zone: the limit planes from the first and last rotations about the hinge axis.
    case 1: {
        Mat3 rows;
        Vec4 sideTip;
        Vec4 lastTip;
        Vec4 dir;
        s32 lastIndex = self->rotationCount - 1;
        TransformDirectionBetweenFrames((PlacedObject*)self->parent, self, &self->angularAnchor, &dir);
        Vec4* side;
        Vec4* last;
        const Vec4* up;
        if (0.9f < dir.x) {
            rows.r[0] = ((Mat3*)self->entries)->r[2];
            side = &((Mat3*)self->entries)->r[1];
            up = &g_unitYVector;
            last = RowOf((Mat3*)&self->entries[lastIndex], 1);
            rows.r[1] = ((Mat3*)&self->entries[lastIndex])->r[2];
        } else if (0.9f < dir.y) {
            rows.r[0] = ((Mat3*)self->entries)->r[0];
            side = &((Mat3*)self->entries)->r[2];
            up = &g_unitZVector;
            last = RowOf((Mat3*)&self->entries[lastIndex], 2);
            rows.r[1] = ((Mat3*)&self->entries[lastIndex])->r[0];
        } else {
            rows.r[0] = ((Mat3*)self->entries)->r[1];
            side = &((Mat3*)self->entries)->r[0];
            up = &g_unitXVector;
            last = RowOf((Mat3*)&self->entries[lastIndex], 0);
            rows.r[1] = ((Mat3*)&self->entries[lastIndex])->r[1];
        }
        if (self->parent != 0) {
            rows.r[2] = self->pos;
        } else {
            rows.r[2] = self->worldPos;
        }
        CopyMemory(&self->firstLimitNormal, &rows, 0x20);
        Vu0::Q(self->testPoint) = Vu0::MulX(Vu0::Q(*up), Vu0::Scalar(100.0f));
        Vu0::Q(sideTip) = Vu0::MulAddX(Vu0::Q(rows.r[2]), Vu0::Q(*side), Vu0::Scalar(100.0f));
        Vu0::Q(lastTip) = Vu0::MulAddX(Vu0::Q(rows.r[2]), Vu0::Q(*last), Vu0::Scalar(100.0f));

        Vu0::Q(work) = Vu0::Sub(Vu0::Q(lastTip), Vu0::Q(sideTip));
        if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->secondLimitNormal), Vu0::Q(work)))) {
            Vu0::Q(self->secondLimitNormal) = Vu0::MulX(Vu0::Q(self->secondLimitNormal), Vu0::Scalar(-1.0f));
        } else {
            Vu0::Q(self->firstLimitNormal) = Vu0::MulX(Vu0::Q(self->firstLimitNormal), Vu0::Scalar(-1.0f));
        }
        break;
    }
    case 2:
        break;
    }
}

// Copies the collider but keeps the zone's own flag-table index and points the zone's owner at
// itself.
void CopyTriggerZone(TriggerZone* self, TriggerZone* src)
{
    s32 keep = self->zone.flagIndex;
    CopyCollider(self, src);
    self->zone.flagIndex = keep;
    self->zone.owner = self;
}

// Sets the zone record's mode.
void SetTriggerZoneMode(TriggerZone* self, s32 mode)
{
    SetZoneMode(&self->zone, mode);
}

// Whether an object may set a trigger zone off: if the zone lists ids to accept, the object must
// match one, otherwise it must match none of the ids to refuse; the same then for the lists of
// kinds. With no lists every object passes.
s32 PassesTriggerFilters(TriggerZone* self, void* object)
{
    if (self->countIdsIn > 0) {
        s32 i;
        for (i = 0; i < self->countIdsIn; i++) {
            if (MatchesObjectId((BaseObject*)object, self->idsIn[i]) != 0) {
                break;
            }
        }
        if (i >= self->countIdsIn) {
            return 0;
        }
    } else if (self->countIdsOut > 0) {
        s32 i;
        for (i = 0; i < self->countIdsOut; i++) {
            if (MatchesObjectId((BaseObject*)object, self->idsOut[i]) != 0) {
                break;
            }
        }
        if (i < self->countIdsOut) {
            return 0;
        }
    }
    if (self->countKindsIn > 0) {
        s32 i;
        for (i = 0; i < self->countKindsIn; i++) {
            if (IsObjectOfKind((BaseObject*)object, self->kindsIn[i]) != 0) {
                break;
            }
        }
        if (i >= self->countKindsIn) {
            return 0;
        }
    } else if (self->countKindsOut > 0) {
        s32 i;
        for (i = 0; i < self->countKindsOut; i++) {
            if (IsObjectOfKind((BaseObject*)object, self->kindsOut[i]) != 0) {
                break;
            }
        }
        if (i < self->countKindsOut) {
            return 0;
        }
    }
    return 1;
}

// The vector FindNearestStoredPoint loads.
extern const Vec4 D_00249DD0 = { 3.4028235e+38f, 0.0f, 0.0f, 0.0f };

ASM_FUNC(func_0013F8A0);

// Gives the index of the zone's rotation entry closest to the zone's own rotation (the largest
// rotation cosine of the product), and through out that angle with Arccosine; 0 when there are
// none.
s32 FindLargestEntryIndex(TriggerZone* self, f32* angle)
{
    Mat3U product;
    f32 best = 0.0f;
    s32 idx;
    s32 i;

    if (self->rotationCount == 0) {
        return 0;
    }
    for (i = self->rotationCount - 1; i >= 0; i--) {
        ZoneRotationEntry* entry = &self->entries[i];
        MultiplyMatrices3x3(&self->rot, (Mat3*)entry, (Mat3*)&product);
        f32 cosine = GetMatrixRotationCosine((f32*)&product);
        if (best < cosine) {
            best = cosine;
            idx = i;
        }
    }
    if (angle != 0) {
        *angle = Arccosine(best);
    }
    return idx;
}

// The trigger zone's per-step motion: the collider's, then, in state 0 or 1, steers the zone toward
// the stored point (state 0) or rotation (state 1) of its chosen index, or the first one while in
// mode 4.
void StepTriggerZone(TriggerZone* self, f32 dt)
{
    StepCollider(self, dt);
    switch (self->state) {
    case 0:
        if (self->quadCount != 0) {
            u8* target = (u8*)self->quads;
            if (self->zone.mode != 4) {
                target += self->chosenIndex << 4;
            }
            SteerColliderTowardPosition(self, (Vec4*)target, (f32*)self->positionSpring, (Vec4*)&g_zeroVector, (f32*)self->velocitySpring, dt);
        }
        break;
    case 1:
        if (self->rotationCount != 0) {
            u8* target = (u8*)self->entries;
            if (self->zone.mode != 4) {
                target += self->chosenIndex * 0x30;
            }
            SteerColliderTowardRotation(self, (Mat3*)target, (f32*)self->rotationSpring, (Vec4*)&g_zeroVector, (f32*)self->spinSpring, dt);
        }
        break;
    }
}

// Frees the trigger zone's pooled contacts and makes new ones for the zone's walls: two planes,
// from the stored points (state 0) or the rotation planes, each tested against the zone's own
// position; a wall the position is past (by more than 0.0001) gets one contact of kind 10 with no
// bounce.
void ReleaseTriggerZoneContacts(TriggerZone* self)
{
    Vec4 wallPoints[2];
    Vec4 wallNormals[2];
    Vec4 testPos;
    Vec4* where;
    f32 fa;
    f32 fb;
    f32 ga;
    f32 gb;
    s32 i;

    if (self->quadCount == 0 && self->rotationCount == 0) {
        return;
    }
    if (self->extraContacts != 0) {
        FreePooledContactChain(self->world, self->extraContacts);
        self->extraContacts = 0;
    }
    for (i = 0; i < 2; i++) {
        if (i < self->quadCount) {
            TransformPointBetweenFrames((PlacedObject*)self->parent, 0, (Vec4*)&self->quads[i], &wallPoints[i]);
        }
        TransformDirectionBetweenFrames((PlacedObject*)self->parent, 0, &(&self->firstLimitNormal)[i], &wallNormals[i]);
    }
    if (self->state == 0) {
        // Sliding: the zone's own position against the two end points.
        where = &self->worldPos;
        fa = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(wallNormals[0])));
        ga = Vu0::ToFloat(Vu0::Dot(Vu0::Q(wallPoints[0]), Vu0::Q(wallNormals[0])));
        gb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(wallPoints[1]), Vu0::Q(wallNormals[1])));
        fb = -fa;
    } else {
        // Turning: a point on the zone against the two limit planes through its hinge.
        TransformPointBetweenFrames(self, 0, &self->testPoint, &testPos);
        where = &testPos;
        ga = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(wallNormals[0])));
        gb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(wallNormals[1])));
        fa = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(wallNormals[0])));
        fb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(wallNormals[1])));
    }
    // Past a limit: a contact that stops it there.
    f32 gap = fa - ga;
    if (gap < -1e-4f) {
        BodyContact* contact = (BodyContact*)CreatePooledContact(self, 0, where, &wallNormals[0], gap, 10, 0, 0, &self->extraContacts);
        contact->bounce = 0.0f;
    } else {
        gap = fb - gb;
        if (gap < -1e-4f) {
            BodyContact* contact = (BodyContact*)CreatePooledContact(self, 0, where, &wallNormals[1], gap, 10, 0, 0, &self->extraContacts);
            contact->bounce = 0.0f;
        }
    }
}

// The trigger zone's per-frame update: after the collider's, sets the zone mode by its state. Mode
// 2 times out to mode 4, and mode 4 settles to mode 0 or 1. In modes 0 and 1, states 2 to 4 test
// the player's marker or a contact that passes the filters, and the others test how near the
// nearest stored point or largest entry is (under 2 units or 0.1), and set the chosen index.
void UpdateTriggerZone(TriggerZone* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->zone.mode) {
    // 2: done; times out (held while Sly swings on the zone's hook) to 4.
    case 2: {
        Player* player = g_player;
        f32 duration;
        if (player) {
            if (player->state == 3 && player->boundObject == self->hook) self->zone.stamp = g_gameTime;
        }
        duration = self->zone.duration;
        if (0.0f <= duration) {
            if (duration < g_gameTime - self->zone.stamp) SetTriggerZoneMode(self, 4);
        }
        break;
    }
    case 3:
        break;
    // 4: resetting; goes back to off or on by where it stands.
    case 4: {
        s32 nextMode = -1;
        switch (self->state) {
        case 0: if (!FindNearestStoredPoint(self, 0)) nextMode = 1; break;
        case 1: if (!FindLargestEntryIndex(self, 0)) nextMode = 1; break;
        case 2:
        case 4: nextMode = 1; break;
        case 3: nextMode = 0; break;
        }
        if (nextMode != -1) SetTriggerZoneMode(self, nextMode);
        break;
    }
    // 0 off, 1 on: state 4 follows Sly swinging on the hook, state 2 a contact that passes the
    // filters, states 0 and 1 the end point or rotation nearest the zone.
    case 0:
    case 1: {
        s32 nextMode = self->zone.mode;
        s32 st = self->state;
        switch (st) {
        case 3:
            break;
        case 4: {
            Player* player = g_player;
            nextMode = 0;
            if (player) {
                if (player->state == 3) nextMode = player->boundObject == self->hook;
            }
            break;
        }
        case 2: {
            Collider* root = self->root03();
            ContactRow* row = root->contacts->head;
            nextMode = 0;
            for (; row; row = row->next) {
                BodyContact* contact = row->head;
                for (; contact; contact = contact->next) {
                    s32 side = contact->end[0].body != root;
                    if (((ContactEnd*)((u8*)contact + (side << 6)))->part == self) {
                        if (PassesTriggerFilters(self, contact->end[1 - side].body)) { nextMode = 1; goto done; }
                    }
                }
            }
            break;
        }
        default: {
            f32 nearness[2];
            s32 index;
            s32 close;
            s32 mode = self->zone.mode;
            nextMode = mode;
            if (st == 0) {
                index = FindNearestStoredPoint(self, &nearness[0]);
                close = nearness[0] < 2.0f;
            } else {
                index = FindLargestEntryIndex(self, &nearness[1]);
                close = nearness[1] < 0.1f;
            }
            if (close) {
                if (index == 0 && mode == 1) nextMode = 0;
                else if (index == 1 && !mode) nextMode = 1;
            }
            if (self->chosenIndex != index) {
                ClearRootTries(self);
                self->chosenIndex = index;
            }
            break;
        }
        }
    done:
        SetTriggerZoneMode(self, nextMode);
        break;
    }
    }
}

// After the base event handling, a handled event the zone does not absorb
// (OBJECT_EVENT_FLAG_ABSORB) sets mode 1 on a zone that is in state 3 and in mode 0.
s32 HandleTriggerZoneEvent(TriggerZone* self, ObjectEvent* ev)
{
    s32 handled = HandleObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) == 0 && self->state == 3 && self->zone.mode == 0) {
        SetTriggerZoneMode(self, 1);
    }
    return handled;
}

// Initialises the collider and its zone record, sets flag bit 43 and sets both anchors to 3.
void InitZoneCollider(ZoneCollider* self)
{
    u64 flagBit = 0x8000;
    InitCollider(self);
    InitZoneRecord(&self->zone);
    flagBit <<= 28;
    self->colliderFlags = self->colliderFlags | flagBit;
    SetColliderAnchors(self, 3, 0, 3, 0);
}

// Loads the collider and collects its zone's children; a collider that reports what is inside
// keeps its zone active.
void LoadZoneCollider(ZoneCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    CollectZoneChildren(&self->zone, self);
    if (self->reportInside != 0) {
        self->zone.staysActive = 1;
    }
}

// Starts the placed object and its zone record, sets mode 0, resolves each listed id to its
// first object (mode 4 lookup) into the object list, and, when no ids were listed, makes it
// test the active collider.
void StartZoneCollider(ZoneCollider* self)
{
    StartPlacedObject(self);
    StartZoneRecord(&self->zone);
    SetZoneColliderMode(self, 0);
    for (s32 i = 0; i < self->countIds; i++) {
        void* object = FindFirstObjectByIdMode4(self->world, self->ids[i], self);
        if (object != 0) {
            s32 n = self->countObjs;
            self->objs[n] = (s32)object;
            self->countObjs = n + 1;
        }
    }
    if (self->countIds == 0) {
        self->testsActiveCollider = 1;
    }
}

// Copies the collider but keeps the zone's own flag-table index and points the zone's owner at
// itself.
void CopyZoneCollider(ZoneCollider* self, ZoneCollider* src)
{
    s32 saved = self->zone.flagIndex;
    CopyCollider(self, src);
    self->zone.flagIndex = saved;
    self->zone.owner = self;
}

// Sets the zone record's mode.
void SetZoneColliderMode(ZoneCollider* self, s32 flag)
{
    SetZoneMode(&self->zone, flag);
}

// The zone collider's per-frame update: after the collider's, a timed mode (2) ends when its
// duration is over. Otherwise it tests whether any of its objects (or the active switched collider)
// is inside its radius or plane tree, sets mode 1 if so and 0 if not, and, with reportInside, keeps
// the list of those inside and sends script event 0xC when it changes.
void UpdateZoneCollider(ZoneCollider* self, f32 dt)
{
    PlacedObject* found[8];
    Vec4 pos;
    PlacedObject* candidate;
    UpdateCollider(self, dt);
    switch (self->zone.mode) {
    case 2:
        if (0.0f <= self->zone.duration && self->zone.duration < g_gameTime - self->zone.stamp) {
            if (self->timedModeNext != 0) {
                SetZoneColliderMode(self, 1);
            } else {
                SetZoneColliderMode(self, 0);
            }
        }
        return;
    case 0:
    case 1:
        break;
    case 3:
    default:
        return;
    }
    s32 n = 0;
    s32 hit = 0;
    // Which of the listed objects (or Sly) are inside its sphere or its plane tree.
    if (self->testsActiveCollider != 0) {
        candidate = (PlacedObject*)GetActiveSwitchedCollider();
        if (candidate != 0) {
            self->objs[0] = (s32)candidate;
            self->countObjs = 1;
        } else {
            self->countObjs = 0;
        }
    }
    for (s32 i = 0; i < self->countObjs; i++) {
        candidate = (PlacedObject*)self->objs[i];
        if (candidate->desc->flags & 1) {
            pos = candidate->worldPos;
        } else if (IsObjectOfKind((Collider*)candidate, 0x6D)) {
            pos = ((TransformObject*)candidate)->pos;
        } else if (IsObjectOfKind((Collider*)candidate, 0x7E)) {
            ConvertPositionToWorld((BaseObject*)candidate, &pos);
        } else if (IsObjectOfKind((Collider*)candidate, 0x73)) {
            GetObjectWorldPosition((BaseObject*)candidate, &pos);
        }
        s32 inside = 0;
        if (((self->colliderFlags & 0x10000000000ULL) && Vu0::Distance(pos, self->worldPos) < self->sphereRadius)
            || (self->tree.nodes != 0 && FindPlaneTreeNodeForPoint(&pos, self->tree.nodes) != 0)) {
            inside = 1;
        }
        if (inside) {
            hit = 1;
            if (self->reportInside == 0) {
                break;
            }
            if (IsObjectAttached((BaseObject*)candidate) != 0) {
                found[n++] = candidate;
            }
        }
    }
    // Report a change of who is inside.
    if (self->reportInside != 0) {
        s32 changed = 0;
        if (self->countInside != n) {
            changed = 1;
        } else {
            for (s32 i = 0; i < n; i++) {
                if (found[i] != self->inside[i]) {
                    changed = 1;
                    break;
                }
            }
        }
        if (changed) {
            self->countInside = n;
            CopyMemory(self->inside, found, n * 4);
            TriggerScriptEvent(self, 0xC, 0, 0);
        }
    }
    SetZoneColliderMode(self, hit);
}

// Appends each of the collider's listed inside entries to the script list; 0 as soon as one is
// refused, else 1.
s32 TestListedEntriesAccepted(ZoneCollider* self, void* builder)
{
    for (s32 i = 0; i < self->countInside; i++) {
        if (AppendPropertyToScriptList((ScriptListBuilder*)builder, &self->inside[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

// Adds an id to the zone record's first seen list (the objects run on activation).
void AppendZoneFirstQueue(void* record, void* unusedOwner, s32 id)
{
    AppendToObjectQueue(&((TriggerZoneRecord*)record)->pairs[0].seen, id);
}

// Adds an id to the trigger zone's first seen list.
void AppendTriggerZoneFirstQueue(TriggerZone* self, s32 value)
{
    AppendZoneFirstQueue(&self->zone, self, value);
}

// Adds an id to the zone collider's first seen list.
void AppendZoneColliderFirstQueue(void* self, int value)
{
    AppendZoneFirstQueue(&((ZoneCollider*)self)->zone, self, value);
}

// Adds an id to the zone record's second seen list (the objects run on deactivation).
void AppendZoneSecondQueue(void* self, void* unusedOwner, int id)
{
    AppendToObjectQueue(&((TriggerZoneRecord*)self)->pairs[1].seen, id);
}

// Adds an id to the trigger zone's second seen list.
void AppendTriggerZoneSecondQueue(TriggerZone* self, int value)
{
    AppendZoneSecondQueue(&self->zone, self, value);
}

// Adds an id to the zone collider's second seen list.
void AppendZoneColliderSecondQueue(ZoneCollider* self, s32 id)
{
    AppendZoneSecondQueue(&self->zone, self, id);
}

// Adds an object id to the zone's list of ids that count.
void AddIncludedId(TriggerZone* self, s32 value)
{
    self->idsIn[self->countIdsIn++] = value;
}

// Adds an object id to the zone's list of ids that do not count.
void AddExcludedId(TriggerZone* self, s32 value)
{
    s32 n = self->countIdsOut;
    self->idsOut[n] = value;
    self->countIdsOut = n + 1;
}

// Adds a kind to the zone's list of kinds that count.
void AddIncludedKind(TriggerZone* self, s32 value)
{
    s32 n = self->countKindsIn;
    self->kindsIn[n] = value;
    self->countKindsIn = n + 1;
}

// Adds a kind to the zone's list of kinds that do not count.
void AddExcludedKind(TriggerZone* self, s32 value)
{
    s32 i = self->countKindsOut;
    self->kindsOut[i] = value;
    self->countKindsOut = i + 1;
}

// Adds an object id to the collider's list of ids to look for when it starts.
void AddZoneColliderId(ZoneCollider* self, s32 value)
{
    s32 i = self->countIds;
    self->ids[i] = value;
    self->countIds = i + 1;
}

// Sets a target entry of the trigger zone's record.
void SetTriggerZoneEntry(TriggerZone* self, s32 flag, s32 id, s32 key, s32 state)
{
    SetZoneEntry(&self->zone, flag, id, key, state);
}

void SetZoneColliderEntry(ZoneCollider* self, s32 flag, s32 id, s32 key, s32 state) { SetZoneEntry(&self->zone, flag, id, key, state); }
