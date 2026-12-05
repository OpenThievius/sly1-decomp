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
#include "player_state.h"

// The classes this file tests objects against with IsObjectOfKind (config/us/classes.tsv).
enum ZoneClass {
    ZONE_CLASS_SWITCHED_COLLIDER = 0x05,    // SwitchedCollider: Sly and the other bodies the pad drives
    ZONE_CLASS_TIMED_STATE = 0x27,          // TimedStateObject
    ZONE_CLASS_CLUE_BOTTLE = 0x2E,          // ClueBottle
    ZONE_CLASS_OBJECT_GROUP = 0x53,         // ObjectGroup
    ZONE_CLASS_CAMERA = 0x6D,               // Camera
    ZONE_CLASS_TRANSFORM_OBJECT = 0x73,     // TransformObject: a rotation marker
    ZONE_CLASS_AIM_SPOT = 0x75,             // AimSpot
    ZONE_CLASS_HOOK_SPOT = 0x76,            // HookSpot: a hook Sly swings on
    ZONE_CLASS_HOLDING_MEMBER = 0x7A,       // HoldingMember
    ZONE_CLASS_POINT_OBJECT = 0x7E,         // PointObject: a point marker
};

// BaseObjectDescriptor::flags bits this file tests: each marks a class and all its subclasses
// (config/us/classes.tsv's flags column).
enum ZoneClassFlag {
    ZONE_CLASS_FLAG_PLACED_OBJECT = 0x1,    // class 0x02 (PlacedObject) and below: it moves and spins
    ZONE_CLASS_FLAG_COLLIDER = 0x2,         // class 0x03 (Collider) and below
    ZONE_CLASS_FLAG_CHILD_GROUP = 0x20,     // class 0x3B (ChildGroupObject) and below
    ZONE_CLASS_FLAG_ANIMATION = 0x40,       // classes 0x83 (Animation) and 0x84: a clip a zone plays
};

// MaskedCollider::mask: which objects IsObjectAccepted lets set the collider off (0: any).
enum MaskedAcceptBit {
    MASKED_ACCEPT_PLAYER = 0x1,             // the active switched collider (Sly)
    MASKED_ACCEPT_LISTED = 0x2,             // an object whose id or kind is in its lists
    MASKED_ACCEPT_CHILD_GROUP = 0x4,        // any object of ZONE_CLASS_FLAG_CHILD_GROUP
    MASKED_ACCEPT_NOTHING = 0x8,            // set when every other bit is cleared, so the mask is not 0
};

// MaskedQueueEntry::kind: what becomes of a child of a masked collider (AttachMaskedColliderChildren)
// and of it when the collider breaks open (HandleMaskedColliderActivation).
enum MaskedSlotKind {
    MASKED_SLOT_IGNORED = 0,                // stays where it is and is left alone
    MASKED_SLOT_FLUNG = 1,                  // stays in the world; flung out on release
    MASKED_SLOT_HIDDEN_AT_REST = 2,         // out of the world until release, then put back at rest
    MASKED_SLOT_AT_REST = 3,                // stays in the world; stopped at rest on release
    MASKED_SLOT_HIDDEN_FLUNG = 4,           // out of the world until release, then flung out (every unlisted child)
};

#define MASKED_SLOT_CAPACITY 16
#define MASKED_ACCEPTED_CAPACITY 4          // acceptedIds and acceptedKinds
#define MASKED_EVENT_KIND_CAPACITY 3
#define MASKED_SOUND_PARAMS_SIZE 0x24       // the block soundParams points at
#define MASKED_RECEIVER_LOOKUP 0x101        // FindFirstObjectById's mode for the receiver
#define MASKED_RELEASE_MESSAGE 9            // SlotMessage::kind of the blast the receiver is sent
#define MASKED_HIT_PAD_PATTERN 9            // the pad rumble a strike by Sly starts
#define MASKED_HIT_PAD_SECONDS 0.3f
#define MASKED_BREAK_SOUND 0x2A             // the sound of a break with no sound parameters
#define ZONE_ACTIVATE_SOUND 2               // the sound a zone record plays when it activates
#define ZONE_SOUND_FAR 3000.0f              // StartSoundEffect's default ranges
#define ZONE_SOUND_NEAR 300.0f

// The notifications (slot sendNotification) this file sends.
enum ZoneNoticeKind {
    ZONE_NOTICE_ACTIVATED = 0xC,            // a zone record activated (msg: the record)
    ZONE_NOTICE_DEACTIVATED = 0xD,          // a zone record deactivated (msg: the record)
    MASKED_NOTICE_BROKEN = 0xE,             // a masked collider broke open (msg: itself)
    MASKED_NOTICE_RELEASED = 0xF,           // an object was released from a masked collider (msg->target)
};

// The script events this file raises (TriggerScriptEvent).
enum ZoneScriptEvent {
    ZONE_SCRIPT_ACTIVATED = 2,              // a zone activated, a masked collider broke
    ZONE_SCRIPT_DEACTIVATED = 3,
    ZONE_SCRIPT_INSIDE_CHANGED = 0xC,       // the objects inside a reporting zone collider changed
    ZONE_SCRIPT_HIT = 0x14,                 // a masked collider was struck (argument: its hit count)
    ZONE_SCRIPT_RESTORED = 0x16,            // as ACTIVATED, for a state restored from the flag table
};

// TriggerZoneRecord::mode (SetZoneMode).
enum ZoneMode {
    ZONE_MODE_UNSET = -1,                   // before the first SetZoneMode
    ZONE_MODE_OFF = 0,
    ZONE_MODE_ON = 1,                       // going from off to on activates the record
    ZONE_MODE_DONE = 2,                     // activated; times out after duration
    ZONE_MODE_FROZEN = 3,                   // nothing changes it [inference: set by a script]
    ZONE_MODE_RESETTING = 4,                // goes back to off or on by where the zone stands
};

// TriggerZone::state: what sets the zone off.
enum TriggerZoneState {
    TRIGGER_ZONE_SLIDE = 0,                 // slides between point markers; on at the second one
    TRIGGER_ZONE_TURN = 1,                  // turns between rotation markers; on at the second one
    TRIGGER_ZONE_CONTACT = 2,               // a contact with an object that passes the filters
    TRIGGER_ZONE_STRUCK = 3,                // an event (HandleTriggerZoneEvent)
    TRIGGER_ZONE_HOOK = 4,                  // Sly swinging on its hook
};

#define TRIGGER_ZONE_FRONT_ID 0x200         // a marker matching this id goes first in its list
#define TRIGGER_ZONE_POINT_NEAR 2.0f        // how near a point counts as reached
#define TRIGGER_ZONE_ANGLE_NEAR 0.1f        // how near a rotation counts as reached (radians)
#define TRIGGER_ZONE_WALL_SLACK 1e-4f       // how far past a limit before a wall contact is made
#define TRIGGER_ZONE_WALL_CONTACT 10        // CreatePooledContact's kind for a limit wall
#define TRIGGER_ZONE_AXIS_PICK 0.9f         // a hinge axis this close to X or Y is taken as that axis
#define TRIGGER_ZONE_TIP_LENGTH 100.0f      // how far out the limit test points are

// An entry of TriggerZoneRecord::targetEntries (UpsertKeyedEntry adds or updates one, SetGatheredWalkerTargets applies a
// list of them): an object's id, a key it answers to (-1 any), and the states to set it to.
struct ZoneTargetEntry {
    s32 id;                 // 0x00
    s32 key;                // 0x04: -1 matches any
    s32 onState;            // 0x08: when the flag is set
    s32 offState;           // 0x0C: otherwise
};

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

// Slot 0: a masked collider breaks between 0.8 and 1.2 times its spread, after one hit, with
// every attack but the hook counting as a strike, a new flag-table index and no receiver key.
void InitMaskedCollider(MaskedCollider* self)
{
    InitCollider(self);
    self->scaleMin = 0.8f;
    self->scaleMax = 1.2f;
    self->hitLimit = 1;
    self->impulseScale = 1.0f;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = OBJECT_EVENT_FLAG_STRIKE;
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->receiverKey = -1;
}

// Slot 10: loads the collider, then finds the receiver of its blast by the receiver key and
// starts it, or, with no key, builds the member group as the receiver.
void LoadMaskedCollider(MaskedCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    if (self->receiverKey == -1) {
        FindOrBuildMemberGroup((void**)&self->receiver, self);
        return;
    }
    BaseObject* receiver = (BaseObject*)FindFirstObjectById(self->world, MASKED_RECEIVER_LOOKUP, self->receiverKey, self);
    self->receiver = receiver;
    if (receiver != 0) {
        ResolveAndStartObject(receiver);
    }
}

// Slot 9: copies the collider but keeps its own flag-table index, and gives the copy its own
// copy of the sound parameters.
void CopyMaskedCollider(MaskedCollider* self, MaskedCollider* other)
{
    s32 ownFlagIndex = self->flagIndex;
    CopyCollider(self, other);
    self->flagIndex = ownFlagIndex;
    if (other->soundParams)
        self->soundParams = CopyToFrontMemory(MASKED_SOUND_PARAMS_SIZE, other->soundParams);
}

// Slot 16: starts the placed object and queues AttachMaskedColliderChildren, so the children are
// taken once the whole level has started.
void StartMaskedCollider(MaskedCollider* self)
{
    StartPlacedObject(self);
    AppendQueuedCall(self->world, (void*)AttachMaskedColliderChildren, self, 0, 0);
}

// A list walk's frame (ListFrame's words) with one more word after it, the flag
// GetClueBottleFound reads for each child.
struct ListFrameWithFlag { s32 list; s32 cursor; s32 link; s32 prev; s32 found; };

// The walk's next child, the cursor moved past it.
static inline MaskedCollider* NextMaskedChild(ListFrameWithFlag* frame)
{
    s32 nextChild = *(s32*)frame->cursor;
    frame->cursor = nextChild + frame->link;
    return (MaskedCollider*)nextChild;
}

// Queued by StartMaskedCollider: takes the things the collider holds (a crate's contents) out of
// the world until it breaks. A collider already broken (its flag-table bit set, as on a reload)
// is marked busy and keeps only the clue bottles not yet found. Aim spots, holding members and
// object groups stay where they are. Each other child is filed under the slot whose key it
// matches, or a new slot of kind MASKED_SLOT_HIDDEN_FLUNG, and leaves its parent unless its slot
// keeps it in the world.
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
    for (child = (MaskedCollider*)head; child != 0; child = NextMaskedChild(&frame)) {
        if (self->busy) {
            if (!IsObjectOfKind(child, ZONE_CLASS_CLUE_BOTTLE)) continue;
            GetClueBottleFound((ClueBottle*)child, &frame.found);
            if (frame.found) continue;
        }
        if (IsObjectOfKind(child, ZONE_CLASS_AIM_SPOT)) continue;
        if (IsObjectOfKind(child, ZONE_CLASS_HOLDING_MEMBER)) continue;
        if (IsObjectOfKind(child, ZONE_CLASS_OBJECT_GROUP)) continue;
        if (IsObjectOfKind(child, ZONE_CLASS_TIMED_STATE)) ((TimedStateObject*)child)->child = (TimedStateFilterObject*)self;
        // File it under the slot keyed for it, or a new slot. (A slot that keeps its child in the
        // world jumps to the next child from inside the switch: retail tests the kind there, and
        // a flag tested after the search or a switch after it compile differently.)
        for (i = 0; i < self->slotCount; i++) {
            slot = &self->slots[i];
            if (MatchesObjectId(child, slot->key)) {
                slot->node = (s32)child;
                switch (slot->kind) {
                case MASKED_SLOT_IGNORED:
                case MASKED_SLOT_FLUNG:
                case MASKED_SLOT_AT_REST:
                    goto nextChild;
                case MASKED_SLOT_HIDDEN_AT_REST:
                case MASKED_SLOT_HIDDEN_FLUNG:
                default:
                    break;
                }
                break;
            }
        }
        if (i >= self->slotCount) {
            slot = &self->slots[self->slotCount];
            self->slotCount = self->slotCount + 1;
            slot->kind = MASKED_SLOT_HIDDEN_FLUNG;
            slot->node = (s32)child;
        }
        child->desc->removeFromParent(child);
    nextChild:;
    }
    *(s32*)&g_activeListFrames = frame.prev;
}

// Slot 17: updates the collider; a collider marked busy (already broken when its children were
// taken) breaks open now, through slot handleActivation.
void UpdateMaskedCollider(MaskedCollider* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->busy != 0) {
        self->busy = 0;
        self->desc20()->handleActivation(self);
    }
}

// Slot 45 (handleEvent): an attack on the collider. Once broken it takes every event without
// effect. Otherwise it reacts only to a collider of one of its event kinds or one it accepts
// (IsObjectAccepted), and takes an absorbed event without effect. A knock pushes it; a strike
// rumbles the pad when Sly did it (not with a projectile), raises the hit script event and
// breaks it open once the hits reach its limit.
s32 HandleMaskedColliderEvent(MaskedCollider* self, ObjectEvent* ev)
{
    Vec4 push;
    Vec4 impulseScale;
    s32* hitCount;
    s32 i;

    if (self->hold != 0) {
        return 1;
    }
    if (ev->eventFlags == 0) {
        return 0;
    }
    if (ev->source == 0) {
        return 0;
    }
    if ((ev->source->desc->flags & ZONE_CLASS_FLAG_COLLIDER) == 0) {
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
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
        Vu0::Q(impulseScale) = Vu0::FromFloatAt(self->impulseScale);
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(ev->velocity), Vu0::Q(impulseScale));
        SetColliderAnchors(self, 0, 0, 0, 0);
        ApplyColliderImpulseEvent(self, ev->strength, &ev->pos, &push);
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) == 0) {
        return 1;
    }
    if (ev->source == GetActiveSwitchedCollider()) {
        if ((ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
            StartPadRecordPattern(&g_padRecord, MASKED_HIT_PAD_PATTERN, MASKED_HIT_PAD_SECONDS);
        }
    }
    hitCount = &self->hitCount;
    self->hitCount++;
    TriggerScriptEvent(self, ZONE_SCRIPT_HIT, 1, &hitCount);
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

// Whether a slot's object is released at rest rather than flung (kinds 2 and 3).
static inline bool IsReleasedAtRest(s32 kind)
{
    return (u32)(kind - MASKED_SLOT_HIDDEN_AT_REST) < 2;
}

// Slot 72 (handleActivation): the collider breaks open, once. Each object it holds is put back
// into the world (MASKED_SLOT_* says how; clue bottles and pickups are set upright) and told
// it was released. The first time (its flag-table bit not yet set) it also blasts its receiver
// (or the world's listener) with its radius, drops its coins at its scatter point and plays its
// break sound. It leaves its parent's list unless kept, marks itself broken in the flag table and
// tells itself and its script (restored if it was broken before).
void HandleMaskedColliderActivation(MaskedCollider* self)
{
    s32 wasBroken;
    s32 i;

    if (self->hold != 0) {
        return;
    }
    wasBroken = TestFlagTableBit(&g_flagTable, self->flagIndex) != 0;
    if (self->quiet == 0) {
        for (i = 0; i < self->slotCount; i++) {
            MaskedQueueEntry* slot = &self->slots[i];
            MaskedCollider* node;
            ObjectMessage msg;
            if (slot->kind == MASKED_SLOT_IGNORED) {
                continue;
            }
            node = (MaskedCollider*)slot->node;
            if (node == 0) {
                continue;
            }
            if (IsWorldBodyLimitReached(self->world, node, MatchesObjectId(node, self->matchKey)) != 0) {
                continue;
            }
            // Fling it: a random push within the spread, scaled from its position, and a random spin.
            if ((node->desc->flags & ZONE_CLASS_FLAG_PLACED_OBJECT) && !IsReleasedAtRest(slot->kind)) {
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
                if (node->desc->flags & ZONE_CLASS_FLAG_COLLIDER) {
                    SetColliderAnchors(node, 0, 0, 0, 0);
                }
            }
            // Back into the world: a flung collider free in the level, anything else under the
            // collider's parent.
            if (slot->kind == MASKED_SLOT_HIDDEN_FLUNG || slot->kind == MASKED_SLOT_HIDDEN_AT_REST) {
                node->desc->addToParent(node);
            }
            if (!IsReleasedAtRest(slot->kind) && (node->desc->flags & ZONE_CLASS_FLAG_COLLIDER)) {
                node->desc->reparent(node, 0);
            } else {
                node->desc->reparent(node, self->parent);
            }
            // Stopped dead, or a flung clue bottle or pickup turned upright with no spin.
            if (node->desc->flags & ZONE_CLASS_FLAG_PLACED_OBJECT) {
                if (IsReleasedAtRest(slot->kind)) {
                    node->desc02()->setVelocity(node, (Vec4*)&g_zeroVector);
                    node->desc02()->setSpin(node, (Vec4*)&g_zeroVector);
                } else if (IsObjectOfKind(node, ZONE_CLASS_CLUE_BOTTLE) || IsObjectOfKind(node, PICKUP_CLASS_PICKUP)) {
                    Mat3 upright;
                    RotateMatrixUpright(&node->rot, 0, &upright);
                    node->desc02()->setRotation(node, &upright);
                    node->desc02()->setSpin(node, (Vec4*)&g_zeroVector);
                    if (IsObjectOfKind(node, ZONE_CLASS_CLUE_BOTTLE)) {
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
            node->desc->sendNotification(node, MASKED_NOTICE_RELEASED, &msg);
        }
        // The first break: the blast, the coin drop and the sound.
        if (!wasBroken) {
            Vec4 point;
            SlotMessage release;
            f32 radius;
            BaseObject* receiver;
            switch (self->radiusKind) {
            case 0:
                radius = MaxF(self->f2A4, self->sphereRadius);
                break;
            case 1:
                radius = MaxF(self->boundRadius, self->outerRadius);
                break;
            }
            receiver = self->receiver;
            if (receiver != 0) {
                release.kind = MASKED_RELEASE_MESSAGE;
                release.owner = self;
                release.scale = self->releaseScale;
                release.radius = radius;
                receiver->desc->receiveMessage(receiver, &release);
            } else {
                SendPointEventToWorldListener((Quad16*)&self->worldPos, radius);
            }
            TransformPointBetweenFrames(self, 0, &self->scatterPoint, &point);
            DropRewardPickups(&g_assistController, &point, self->coinDropCount, self->coinDropKeepsCountdowns);
            ZoneSound* sound = (ZoneSound*)self->soundParams;
            if (sound != 0) {
                StartSoundEffect(sound->sound, 0, 0, &self->worldPos, sound->farRange, sound->nearRange, sound->volume, 0.0f, 0.0f, 0, 0);
            } else {
                StartSoundEffect(MASKED_BREAK_SOUND, 0, 0, &self->worldPos, ZONE_SOUND_FAR, ZONE_SOUND_NEAR, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        }
        if (self->keep == 0) {
            self->desc->removeFromParent(self);
        }
    }
    self->hold = 1;
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    self->desc->sendNotification(self, MASKED_NOTICE_BROKEN, self);
    if (wasBroken) {
        TriggerScriptEvent(self, ZONE_SCRIPT_RESTORED, 0, 0);
    } else {
        TriggerScriptEvent(self, ZONE_SCRIPT_ACTIVATED, 0, 0);
    }
}

// Script setter: holds the collider (broken: it takes events without effect and does not break
// again) or lets it go, and mirrors that in its flag-table bit.
void SetObjectHold(MaskedCollider* self, s32 hold)
{
    self->hold = hold;
    if (hold != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    } else {
        ClearFlagTableBit(&g_flagTable, self->flagIndex);
    }
}

// Appends a slot for the objects matching a key to the collider's slots (ignored when full). A
// macro: as an inline function the kind constant is loaded later than retail loads it (in the
// callers whose kind is not 0 or 1).
#define ADD_MASKED_SLOT(self, slotKey, slotKind)                     \
    if ((u32)(self)->slotCount < MASKED_SLOT_CAPACITY) {             \
        (self)->slots[(self)->slotCount].key = (slotKey);            \
        (self)->slots[(self)->slotCount].kind = (slotKind);          \
        (self)->slotCount++;                                         \
    }

// Script setter: the children matching the key are left alone (MASKED_SLOT_IGNORED).
void AddMaskedColliderKeyKind0(MaskedCollider* self, s32 value)
{
    ADD_MASKED_SLOT(self, value, MASKED_SLOT_IGNORED);
}

// Script setter: the children matching the key stay in the world and are flung (MASKED_SLOT_FLUNG).
void AddMaskedColliderKeyKind1(MaskedCollider* self, s32 value)
{
    ADD_MASKED_SLOT(self, value, MASKED_SLOT_FLUNG);
}

// Script setter: the children matching the key are hidden and come back at rest
// (MASKED_SLOT_HIDDEN_AT_REST).
void AddMaskedColliderKeyKind2(MaskedCollider* self, s32 value)
{
    ADD_MASKED_SLOT(self, value, MASKED_SLOT_HIDDEN_AT_REST);
}

// Script setter: the children matching the key stay in the world and stop at rest
// (MASKED_SLOT_AT_REST).
void AddMaskedColliderKeyKind3(MaskedCollider* self, s32 value)
{
    ADD_MASKED_SLOT(self, value, MASKED_SLOT_AT_REST);
}

// Turns a bit of the collider's accept mask on or off; a mask left with no bit becomes
// MASKED_ACCEPT_NOTHING rather than 0 (which accepts everything).
static inline void SetMaskedAcceptBit(MaskedCollider* self, s32 bit, s32 enabled)
{
    if (enabled) {
        self->mask = (self->mask | bit) & ~MASKED_ACCEPT_NOTHING;
    } else {
        self->mask &= ~bit;
        if (self->mask == 0) self->mask = MASKED_ACCEPT_NOTHING;
    }
}

// Script setter: whether Sly can set the collider off.
void SetAcceptsPlayer(MaskedCollider* self, s32 enabled)
{
    SetMaskedAcceptBit(self, MASKED_ACCEPT_PLAYER, enabled);
}

// Script getter: whether Sly can set the collider off.
void GetAcceptsPlayer(MaskedCollider* self, s32* result)
{
    *result = self->mask & MASKED_ACCEPT_PLAYER;
}

// Script setter: whether child group objects can set the collider off.
void SetAcceptsFlaggedObjects(MaskedCollider* self, s32 enabled)
{
    SetMaskedAcceptBit(self, MASKED_ACCEPT_CHILD_GROUP, enabled);
}

// Script getter: whether child group objects can set the collider off.
void GetAcceptsFlaggedObjects(MaskedCollider* self, s32* result)
{
    *result = (self->mask & MASKED_ACCEPT_CHILD_GROUP) != 0;
}

// Script setter: adds an object id to the ids the collider accepts (ignored when full).
void AddAcceptedObjectId(MaskedCollider* self, s32 value)
{
    if ((u32)self->acceptedIdCount < MASKED_ACCEPTED_CAPACITY) {
        self->acceptedIds[self->acceptedIdCount++] = value;
        self->mask |= MASKED_ACCEPT_LISTED;
    }
}

// Script setter: adds a class to the classes the collider accepts (ignored when full).
void AddAcceptedKind(MaskedCollider* self, s32 value)
{
    if ((u32)self->acceptedKindCount < MASKED_ACCEPTED_CAPACITY) {
        self->acceptedKinds[self->acceptedKindCount++] = value;
        self->mask |= MASKED_ACCEPT_LISTED;
    }
}

// Script setter: adds a class whose events the collider always reacts to (ignored when full).
void AddMaskedColliderListEntry(MaskedCollider* self, void* value)
{
    if ((u32)self->eventKindCount < MASKED_EVENT_KIND_CAPACITY) {
        self->eventKinds[self->eventKindCount++] = value;
        self->mask |= MASKED_ACCEPT_LISTED;
    }
}

// Script getter: the collider's break sound parameters, created on first use.
void* GetMaskedColliderSoundParams(MaskedCollider* self)
{
    if (!self->soundParams) InitSoundParams((SoundRecord**)&self->soundParams);
    return self->soundParams;
}

// Whether the collider's accept mask lets an object set it off: an empty mask accepts every
// object, otherwise Sly, a child group object or an object whose id or class is listed, each
// when its bit is set.
s32 IsObjectAccepted(MaskedCollider* self, BaseObject* object)
{
    if (self->mask == 0) {
        return 1;
    }
    if (self->mask & MASKED_ACCEPT_PLAYER) {
        if (object == GetActiveSwitchedCollider()) {
            return 1;
        }
    }
    if (self->mask & MASKED_ACCEPT_CHILD_GROUP) {
        if (object->desc->flags & ZONE_CLASS_FLAG_CHILD_GROUP) {
            return 1;
        }
    }
    if ((self->mask & MASKED_ACCEPT_LISTED) == 0) {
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

// Slot 17: updates the collider; a released object (state 1) times out to state 2 once it has
// been tried twice or its time limit has passed.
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

// Slot 13: after the base handling, the object's own release from a masked collider
// (HandleMaskedColliderActivation) starts state 1.
void HandleTimedStateNotification(TimedStateObject* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == MASKED_NOTICE_RELEASED) {
        if ((TimedStateObject*)msg->target == self) {
            SetTimedState(self, 1);
        }
    }
}

// Whether a contact with another collider counts: never for one flagged COLLIDER_FLAG_KEEP_TRIES,
// always when the object accepts all, and otherwise not for another timed state object unless
// the masked collider that held it allows it.
s32 TestTimedStateContact(TimedStateObject* self, Collider* src)
{
    s32 isTimedState;
    if (src->colliderFlags & COLLIDER_FLAG_KEEP_TRIES) return 0;
    if (self->acceptAll != 0) return 1;
    TimedStateFilterObject* holder = self->child;
    if (holder == 0 || holder->f694 == 0) {
        isTimedState = IsObjectOfKind(src, ZONE_CLASS_TIMED_STATE);
        if (isTimedState != 0) return 0;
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

// Slot 0: a masked collider that Sly and child group objects set off, dropping the assisted coin
// count.
void InitPlayerFlaggedCollider(PlayerFlaggedCollider* self)
{
    InitMaskedCollider(self);
    self->mask = MASKED_ACCEPT_PLAYER | MASKED_ACCEPT_CHILD_GROUP;
    self->coinDropCount = -1;
}

// Slot 0: a masked collider only Sly sets off, with its mass unscaled and no anchor presets.
void InitMassScalingCollider(MassScalingCollider* self)
{
    InitMaskedCollider(self);
    self->mask = MASKED_ACCEPT_PLAYER;
    self->scale = 1.0f;
    self->turnAnchorPreset = -1;
    self->moveAnchorPreset = -1;
}

// The contact slot: when the collider is neither held nor busy and accepts the other body of the
// contact (end 1 - index of the BodyContact at table), it applies its anchor presets, marks
// itself busy, remembers the body and scales its mass.
void LatchContactObject(MassScalingCollider* self, u8* table, s32 index)
{
    BaseObject* other;

    if (self->hold != 0) return;
    other = ((BodyContact*)table)->end[1 - index].body;
    if (self->busy != 0) return;
    if (IsObjectAccepted(self, other) == 0) return;
    if (self->turnAnchorPreset != -1) SetColliderLinearAnchorPreset(self, self->turnAnchorPreset);
    if (self->moveAnchorPreset != -1) SetColliderAngularAnchorPreset(self, self->moveAnchorPreset);
    self->busy = 1;
    self->cur = other;
    self->mass = self->mass * self->scale;
}

// The contact slot of the latching class: LatchContactObject, then the other body of the contact
// is remembered when it is an accepted switched collider (Sly).
void LatchAcceptedSwitchedCollider(LatchedSwitchCollider* self, u8* table, s32 index)
{
    BaseObject* other;

    LatchContactObject(self, table, index);
    if (self->hold != 0) return;
    other = ((BodyContact*)table)->end[1 - index].body;
    if (IsObjectOfKind(other, ZONE_CLASS_SWITCHED_COLLIDER) != 0) {
        if (IsObjectAccepted(self, other) != 0) {
            self->latchedCollider = (SwitchedCollider*)other;
        }
    }
}

// Slot 17: updates the masked collider; a latched switched collider that is still the active
// one (Sly) is hit with the collider's hit kind, then forgotten.
void UpdateLatchedSwitchCollider(LatchedSwitchCollider* self, f32 dt)
{
    HitRequest request;
    UpdateMaskedCollider(self, dt);
    if (self->latchedCollider != 0) {
        if (self->latchedCollider != GetActiveSwitchedCollider()) {
            self->latchedCollider = 0;
            return;
        }
        InitHitRequest(&request, self->hitKind, self);
        SwitchedCollider* latched = self->latchedCollider;
        latched->desc05()->applyHit(latched, &request);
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

// The point a fraction t along the segment from segStart to segEnd.
static inline u128 PointAlongSegment(Vec4* segStart, Vec4* segEnd, f32 t)
{
    return Vu0::MulXSum(Vu0::Vec::Of(*segStart), Vu0::Vec::Scalar(1.0f - t), Vu0::Vec::Of(*segEnd), Vu0::Vec::Scalar(t)).q;
}

// The collision query for a segment against a mesh's BSP tree: writes into spans (at most max)
// each run of the segment segStart-segEnd that lies behind the faces of the tree at root (inside
// the solid), with the points and fractions where it enters and leaves and the faces crossed
// there; with groups, a run is also split where the solid node's group changes. Gives the count.
s32 CollectTreeNodeSpans(FaceTreeNode* root, Vec4* segStart, Vec4* segEnd, s32* groups, s32 max, ColliderSpan* spans)
{
    TreeWalkEntry cur;
    TreeWalkEntry stack[32];
    TreeWalkEntry* top = stack;
    ColliderSpan* span = 0;
    ColliderSpan* freeSpan = spans;
    // The whole segment from the root, and below it on the stack its end (0 to 1, in front).
    cur.node = root;
    cur.start = 0.0f;
    cur.solid = 0;
    cur.face = 0;
    top->node = 0;
    top->start = 1.0f;
    top->solid = 0;
    top->face = 0;
    for (;;) {
        // A leaf: a solid part either extends the open span (same exit face, same group) or
        // starts a new one; then take the next part from the stack.
        while (cur.node == 0) {
            if (cur.solid != 0) {
                if (span != 0 && cur.face == span->exitFace &&
                    (groups == 0 || span->group == groups[cur.solid - root])) {
                    Vu0::Q(span->q[1]) = PointAlongSegment(segStart, segEnd, top->start);
                    span->exitFace = top->face;
                    Quad16* exitNormal = (Quad16*)top->face;
                    if (exitNormal == 0) {
                        exitNormal = (Quad16*)&g_zeroVector;
                    }
                    span->q[3] = *exitNormal;
                    span->time[1] = top->start;
                } else {
                    if (freeSpan - spans >= max) {
                        return max;
                    }
                    span = freeSpan++;
                    FillMemory(span, 0, sizeof(ColliderSpan));
                    Vu0::Q(span->q[0]) = PointAlongSegment(segStart, segEnd, cur.start);
                    Vu0::Q(span->q[1]) = PointAlongSegment(segStart, segEnd, top->start);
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
                return freeSpan - spans;
            }
            cur = *top;
            top--;
        }
        // A node: both ends on one side follow that side; a crossing within the part splits it,
        // the far piece pushed for later.
        FaceTreeNode* node = cur.node;
        TreeFace* face = (TreeFace*)node->face;
        f32 startDistance = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(*segStart), Vu0::Vec::Of(face->normal))) - face->offset;
        f32 endDistance = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*segEnd), Vu0::Vec::Of(face->normal))) - face->offset;
        if (startDistance <= 0.0f && endDistance <= 0.0f) {
            cur.solid = node;
            cur.node = node->back;
            continue;
        }
        if (0.0f < startDistance && 0.0f < endDistance) {
            cur.solid = 0;
            cur.node = cur.node->front;
            continue;
        }
        // Where the segment crosses the plane, and the distances at the part's two ends.
        f32 crossAt = startDistance / (startDistance - endDistance);
        f32 partStartDistance = endDistance * cur.start + (1.0f - cur.start) * startDistance;
        f32 partEndDistance = endDistance * top->start + (1.0f - top->start) * startDistance;
        if (cur.start < crossAt && crossAt < top->start) {
            top++;
            top->start = crossAt;
            top->face = (TreeFace*)cur.node->face;
            if (partStartDistance <= 0.0f) {
                top->solid = 0;
                top->node = cur.node->front;
            } else {
                top->solid = cur.node;
                top->node = cur.node->back;
            }
        }
        if (partStartDistance < 0.0f || (partStartDistance == 0.0f && partEndDistance <= 0.0f)) {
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

// QueryPlaneTreePoint's answer: the leaf the point falls in, or a cut through it.
enum PlaneTreeAnswer {
    PLANE_TREE_BELOW = 0,   // the leaf an empty below side ends in
    PLANE_TREE_ABOVE = 1,   // the leaf an empty above side ends in
    PLANE_TREE_CUT = 2,     // the neighbourhood reaches both: the node written last is the cut
};

// Classifies a point against a tree of planes within eps: follows the one side while the point
// is more than eps from a plane and both sides when it is within eps. Two sides that answer
// differently are joined by a copy of the node appended to output (empty sides replaced by the
// boxes g_planeTreeEmptyBelow and g_planeTreeEmptyAbove), and the answer is PLANE_TREE_CUT.
s32 QueryPlaneTreePoint(PlaneTreeNode* node, Vec4* point, f32 eps, PlaneTreeOutput* output)
{
    // (The answer is set and the shared return reached by goto: retail returns through one
    // copy of it; early returns, or a break out of the loop with the leaf's answer set before or
    // after it, compile differently.)
    f32 distance;
    s32 answer;
    while (node != 0) {
        PlaneTreePlane* plane = node->plane;
        f32 dot = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*point), Vu0::Q(plane->normal)));
        distance = dot - plane->offset;
        if (eps < distance) {
            node = node->above;
            continue;
        }
        if (distance < -eps) {
            node = node->below;
            continue;
        }
        s32 belowAnswer;
        s32 aboveAnswer;
        PlaneTreeNode* belowCut;
        PlaneTreeNode* aboveCut;
        // Near the plane: classify both sides, and copy a node for the cut when they differ.
        if (node->below != 0) {
            belowAnswer = QueryPlaneTreePoint(node->below, point, eps, output);
            belowCut = output->cur - 1;
        } else {
            belowAnswer = PLANE_TREE_BELOW;
        }
        if (node->above != 0) {
            aboveAnswer = QueryPlaneTreePoint(node->above, point, eps, output);
            aboveCut = output->cur - 1;
        } else {
            aboveAnswer = PLANE_TREE_ABOVE;
        }
        if (belowAnswer == aboveAnswer && aboveAnswer != PLANE_TREE_CUT) {
            answer = aboveAnswer;
            goto done;
        }
        output->cur->plane = node->plane;
        switch (belowAnswer) {
        case PLANE_TREE_BELOW:
            output->cur->below = 0;
            break;
        case PLANE_TREE_ABOVE:
            output->cur->below = (PlaneTreeNode*)g_planeTreeEmptyBelow;
            break;
        case PLANE_TREE_CUT:
            output->cur->below = belowCut;
            break;
        }
        switch (aboveAnswer) {
        case PLANE_TREE_BELOW:
            output->cur->above = (PlaneTreeNode*)g_planeTreeEmptyAbove;
            break;
        case PLANE_TREE_ABOVE:
            output->cur->above = 0;
            break;
        case PLANE_TREE_CUT:
            output->cur->above = aboveCut;
            break;
        }
        answer = PLANE_TREE_CUT;
        output->cur++;
        goto done;
    }
    // A leaf: the side it is on.
    answer = eps < distance;
done:
    return answer;
}

LINKER_REMNANT(func_0013E650);

ASM_FUNC(func_0013E658);

// A pointer into one block moved to the same place in a copy of the block.
static inline void* RelocatePointer(void* pointer, void* oldBase, void* newBase)
{
    return (void*)((s32)newBase + ((s32)pointer - (s32)oldBase));
}

// Copies a mesh's BSP tree for a copy of the mesh (base): the counts, and a new node array (from
// front memory) whose face and child pointers point at the same places in the copies.
void CloneTreeNodes(CollisionMesh* self, MeshTree* src, CollisionMesh* base, MeshTree* dst)
{
    dst->count = src->count;
    dst->count2 = src->count2;
    dst->nodes = (FaceTreeNode*)AllocateFrontMemory(src->count * sizeof(FaceTreeNode));
    for (s32 i = 0; i < dst->count; i++) {
        FaceTreeNode* srcNode = &src->nodes[i];
        FaceTreeNode* dstNode = &dst->nodes[i];
        dstNode->face = RelocatePointer(srcNode->face, self->faces, base->faces);
        dstNode->back = srcNode->back != 0 ? (FaceTreeNode*)RelocatePointer(srcNode->back, src->nodes, dst->nodes) : 0;
        dstNode->front = srcNode->front != 0 ? (FaceTreeNode*)RelocatePointer(srcNode->front, src->nodes, dst->nodes) : 0;
    }
}

#define ZONE_OBJECT_LOOKUP 0x104    // FindFirstObjectById's mode for a zone side's objects
#define ZONE_QUEUE_CAPACITY 16      // IdQueue and ZoneObjectQueue
#define ZONE_TARGET_CAPACITY 8      // TriggerZoneRecord::targetEntries
#define ZONE_DEFERRED_PASS 0xC      // the queue pass DeferZoneRecordActivation activates in

// TriggerZoneRecord::pairs: the clips each side runs (RunZoneRecordEntries's mode).
enum ZoneSide {
    ZONE_SIDE_ACTIVATE = 0,
    ZONE_SIDE_DEACTIVATE = 1,
};

// Finds the object of each id a zone side has listed (looked up from context) and queues and
// starts it.
void ResolveZoneObjects(void* self, ZoneSideRecord* list, void* context)
{
    s32 count = list->seen.count;
    s32* ids = list->seen.values;
    for (s32 i = 0; i < count; i++) {
        void* object = FindFirstObjectById((World*)self, ZONE_OBJECT_LOOKUP, ids[i], context);
        if (object) {
            AppendToQueuedObjects(list, (BaseObject*)object);
            ResolveAndStartObject((BaseObject*)object);
        }
    }
}

// Whether the object matches any id of the list (searched from the last).
s32 IsObjectInIdList(IdQueue* set, void* key)
{
    s32 i = set->count - 1;
    s32* ids = set->values;
    for (; i >= 0; i--) {
        if (MatchesObjectId((BaseObject*)key, ids[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Queues an object on a zone side; false once the queue is full.
bool AppendToQueuedObjects(ZoneSideRecord* pair, BaseObject* value)
{
    pair->queued.values[pair->queued.count++] = value;
    return pair->queued.count < ZONE_QUEUE_CAPACITY;
}

// Adds a value to an id queue; false once it is full.
bool AppendToObjectQueue(IdQueue* queue, s32 value)
{
    queue->values[queue->count++] = value;
    return queue->count < ZONE_QUEUE_CAPACITY;
}

// Gives the zone record a flag-table index and no step sequence.
void InitZoneRecord(TriggerZoneRecord* self)
{
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->sequenceId = -1;
}

// Slot 10's part for a zone: records the collider as the record's owner and queues the clips
// (animations) among its children on the activation side, except the ones either side lists.
void CollectZoneChildren(TriggerZoneRecord* self, Collider* collider)
{
    ListFrame it;
    ListWalkBegin::Of(&it, &collider->children);
    self->owner = collider;
    BaseObject* node;
    while ((node = ListWalkNextBase::Of(&it)) != 0) {
        if (node->desc->flags & ZONE_CLASS_FLAG_ANIMATION) {
            if (IsObjectInIdList(&self->pairs[ZONE_SIDE_DEACTIVATE].seen, node) == 0) {
                if (IsObjectInIdList(&self->pairs[ZONE_SIDE_ACTIVATE].seen, node) == 0) {
                    AppendToQueuedObjects(&self->pairs[ZONE_SIDE_ACTIVATE], node);
                }
            }
        }
    }
    g_activeListFrames = (ListFrame*)it.prev;
}

// Slot 16's part for a zone: no mode yet, the objects both sides list found and queued, and a
// persistent record already activated in the flag table (on a reload) queued to activate again.
void StartZoneRecord(TriggerZoneRecord* self)
{
    s32 side;
    void* world;

    self->mode = ZONE_MODE_UNSET;
    world = self->owner->world;
    for (side = 0; side < 2; side++) {
        ResolveZoneObjects(world, &self->pairs[side], self->owner);
    }
    if (self->persistent != 0) {
        if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
            AppendQueuedCall((World*)world, (void*)DeferZoneRecordActivation, self, 0, 0);
        }
    }
}

// Queued call: the first run (pass 0) queues itself once more for pass ZONE_DEFERRED_PASS, and
// that run activates the record as restored, so the level has settled first.
void DeferZoneRecordActivation(void* selfp, s32 pass)
{
    TriggerZoneRecord* self = (TriggerZoneRecord*)selfp;
    if (pass == 0) {
        AppendQueuedCall(self->owner->world, (void*)DeferZoneRecordActivation, self, ZONE_DEFERRED_PASS, 0);
    } else {
        ActivateZoneRecord(self, 1, 1);
    }
}

// Sets a target entry (UpsertKeyedEntry) in the zone record's table.
void SetZoneEntry(TriggerZoneRecord* self, s32 flag, s32 id, s32 key, s32 state)
{
    UpsertKeyedEntry((ZoneTargetEntry*)self->targetEntries, ZONE_TARGET_CAPACITY, &self->targetEntryCount, flag, id, key, state);
}

// Changes the zone record's mode and stamps the time: off to on activates the record, and any
// set mode to off deactivates it.
void SetZoneMode(TriggerZoneRecord* self, s32 mode)
{
    s32 old = self->mode;
    if (mode == old) {
        return;
    }
    s32 activate = 0;
    if (old == ZONE_MODE_OFF) {
        activate = (mode == ZONE_MODE_ON);
    }
    s32 deactivate = 0;
    if (old != ZONE_MODE_UNSET) {
        if (mode == ZONE_MODE_OFF) {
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
    s32 used = *count;
    if (used + 1 >= capacity) {
        return 0;
    }
    *count = used + 1;
    // (added as integers, the offset first: &table[used] or byte-pointer forms add the two the
    // other way round)
    ZoneTargetEntry* added = (ZoneTargetEntry*)(used * (s32)sizeof(ZoneTargetEntry) + (s32)table);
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

#define ZONE_WALKER_LOOKUP 0x304    // GatherObjectsByMode's mode for a target entry's object

// For each of count target entries: finds the object with the entry's id, the state walker on it
// with the entry's key, and sends the walker to the entry's on-state (on set) or off-state,
// unless that is -1. Stops at the first entry whose object is not found.
void SetGatheredWalkerTargets(void* self, s32 count, ZoneTargetEntry* entries, void* context, s32 on)
{
    void* found;
    for (s32 i = 0; i < count; i++) {
        ZoneTargetEntry* entry = &entries[i];
        if (GatherObjectsByMode((World*)self, ZONE_WALKER_LOOKUP, entry->id, context, 1, &found) != 1) {
            return;
        }
        void* walker = FindObjectHandle((PlacedObject*)found, entry->key);
        if (walker != 0) {
            s32 state;
            if (on != 0) {
                state = entry->onState;
            } else {
                state = entry->offState;
            }
            if (state != -1) {
                SetStateWalkerTarget((StateWalker*)walker, state);
            }
        }
    }
}

// A clip queued on a zone side (RunZoneRecordEntries): the id of the object it plays on and
// whether it skips the jump to its end on a restore.
struct ZoneQueuedObject { u8 pad[0x40]; s32 targetId; s32 flag44; };

// FindOrCreateSeekedAnimationPlayer's seek modes as a zone uses them (always with time 0).
enum ZoneClipSeek {
    ZONE_CLIP_FROM_START = 0,   // ANIM_SEEK_ABSOLUTE: the start
    ZONE_CLIP_FROM_HERE = 1,    // ANIM_SEEK_RELATIVE: where it is
    ZONE_CLIP_FROM_END = 2,     // ANIM_SEEK_FROM_END: the end
};

// Runs one side of a zone record: plays each clip queued on it at the record's clip speed (on
// the object of its target id), sends the listed state walkers to their states, and, unless
// restored, makes the record's step sequence choose its state (activate side) or resets it
// (deactivate side). A clip normally plays on from where it is; when reversed it starts from the
// end it plays away from, and on a restore it jumps straight to the end it plays toward.
void RunZoneRecordEntries(TriggerZoneRecord* self, s32 side, s32 restoreSeek, s32 restored)
{
    s32 count = self->pairs[side].queued.count;
    {
        BaseObject** list = self->pairs[side].queued.values;
        s32 i;
        for (i = 0; i < count; i++) {
            ZoneQueuedObject* clip = (ZoneQueuedObject*)list[i];
            void* target;
            s32 seek;
            if (MatchesObjectId(self->owner, clip->targetId)) {
                target = self->owner;
            } else if (clip->targetId != -1) {
                target = FindFirstObjectByIdMode4(self->owner->world, clip->targetId, self->owner);
            } else {
                target = 0;
            }
            if (restoreSeek != 0 && clip->flag44 == 0) {
                f32 speed = self->clipSpeed;
                seek = ZONE_CLIP_FROM_START;
                if (speed >= 0.0f) {
                    seek = ZONE_CLIP_FROM_END;
                }
                FindOrCreateSeekedAnimationPlayer(clip, (BaseObject*)target, seek, 0, 0.0f, speed);
            } else if (self->reversed != 0) {
                f32 speed = self->clipSpeed;
                seek = ZONE_CLIP_FROM_START;
                if (speed < 0.0f) {
                    seek = ZONE_CLIP_FROM_END;
                }
                FindOrCreateSeekedAnimationPlayer(clip, (BaseObject*)target, seek, 0, 0.0f, speed);
            } else {
                FindOrCreateSeekedAnimationPlayer(clip, (BaseObject*)target, ZONE_CLIP_FROM_HERE, 0, 0.0f, self->clipSpeed);
            }
        }
    }
    SetGatheredWalkerTargets(self->owner->world, self->targetEntryCount, (ZoneTargetEntry*)self->targetEntries, self->owner, side == ZONE_SIDE_ACTIVATE);
    if (self->sequenceId != -1 && restored == 0) {
        void* sequence = FindFirstObjectByIdMode4(self->owner->world, self->sequenceId, self->owner);
        if (side != ZONE_SIDE_ACTIVATE) {
            if (side == ZONE_SIDE_DEACTIVATE) {
                ResetStepSequence((StepSequence*)sequence);
            }
            return;
        }
        ChooseStepSequenceState((StepSequence*)sequence);
    }
}

// Activates a zone record (off to on, or restored from the flag table): raises the script event
// on its owner, plays the activation sound unless silent or restored, runs the activate side,
// goes to ZONE_MODE_DONE unless it stays active, marks a persistent record in the flag table and
// tells the owner.
void ActivateZoneRecord(TriggerZoneRecord* self, s32 restoreSeek, s32 restored)
{
    if (restored != 0) {
        TriggerScriptEvent(self->owner, ZONE_SCRIPT_RESTORED, 0, 0);
    } else {
        TriggerScriptEvent(self->owner, ZONE_SCRIPT_ACTIVATED, 0, 0);
    }
    if (self->silent == 0) {
        if (restored == 0) {
            StartSoundEffect(ZONE_ACTIVATE_SOUND, 0, self->owner, 0, ZONE_SOUND_FAR, ZONE_SOUND_NEAR, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
    RunZoneRecordEntries(self, ZONE_SIDE_ACTIVATE, restoreSeek, restored);
    if (self->staysActive == 0) {
        SetZoneMode(self, ZONE_MODE_DONE);
    }
    if (self->persistent != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    }
    self->owner->desc->sendNotification(self->owner, ZONE_NOTICE_ACTIVATED, self);
}

// Deactivates a zone record (back to off): raises the script event, runs the deactivate side and
// tells the owner.
void DeactivateZoneRecord(TriggerZoneRecord* self, s32 restoreSeek)
{
    TriggerScriptEvent(self->owner, ZONE_SCRIPT_DEACTIVATED, 0, 0);
    RunZoneRecordEntries(self, ZONE_SIDE_DEACTIVATE, restoreSeek, 0);
    Collider* owner = self->owner;
    owner->desc->sendNotification(owner, ZONE_NOTICE_DEACTIVATED, self);
}

// Slot 0: initialises the collider and its zone record.
void InitTriggerZone(TriggerZone* self)
{
    InitCollider(self);
    InitZoneRecord(&self->zone);
}

// Slot 10: loads the collider and collects the zone's clips.
void LoadTriggerZone(TriggerZone* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    CollectZoneChildren(&self->zone, self);
}

// Adds a point marker's position to a sliding zone's points: the marker matching
// TRIGGER_ZONE_FRONT_ID goes first (the off end), the others after the ones already there.
void AddTriggerZoneQuad(TriggerZone* self, void* object, TriggerZoneQuad* quad)
{
    s32 count = self->quadCount;
    s32 index;
    if (MatchesObjectId((BaseObject*)object, TRIGGER_ZONE_FRONT_ID)) {
        index = 0;
        if (count > 0) {
            // (written as self plus the size, then the field's offset 0x7C0: &self->quads[count]
            // adds the field's offset first)
            s32 size = count * sizeof(TriggerZoneQuad);
            MoveMemory((u8*)(size + (s32)self) + 0x7C0, &self->quads[0], size);
        }
    } else {
        index = count;
    }
    self->quads[index] = *quad;
    self->quadCount++;
}

// count rotations moved up by one place: the size is the inline's own product, which retail
// multiplies again apart from the destination's.
static inline void MoveRotations(void* dst, void* src, s32 count) { MoveMemory(dst, src, count * sizeof(ZoneRotationEntry)); }

// Adds a rotation marker's rotation to a turning zone's rotations: the marker matching
// TRIGGER_ZONE_FRONT_ID goes first (the off end), the others after the ones already there.
void AddTriggerZoneRotation(TriggerZone* self, BaseObject* object, Mat3* rotation)
{
    s32 count = self->rotationCount;
    s32 index;
    if (MatchesObjectId(object, TRIGGER_ZONE_FRONT_ID)) {
        index = 0;
        if (count > 0) {
            MoveRotations(&self->entries[count], &self->entries[0], count);
        }
    } else {
        index = count;
    }
    *(Mat3*)&self->entries[index] = *rotation;
    self->rotationCount++;
}

// A walk over a list, pushed on the active walks while it lives (its words are ListFrame's).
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
    // The next element, the cursor moved past it.
    void* Next()
    {
        void* element = *(void**)cursor;
        cursor = (void*)((s32)element + linkOffset);
        return element;
    }
};

// The address of a matrix's row i.
static inline Vec4* RowOf(Mat3* matrix, s32 i)
{
    return &matrix->r[i];
}

// Slot 16: starts the placed object and its zone record, off. A sliding zone takes the positions
// of its point markers, a turning zone the rotations of its rotation markers (which leave the
// world), and the hook among its children is kept. A sliding zone's points are then held to its
// slide axis and its two limits face along the line of points; a turning zone's limit planes are
// the rows of the first and last rotations across its hinge axis, facing away from each other.
void StartTriggerZone(TriggerZone* self)
{
    ZoneListFrame frame(&self->children);
    Vec4 work;
    StartPlacedObject(self);
    StartZoneRecord(&self->zone);
    SetTriggerZoneMode(self, ZONE_MODE_OFF);
    s32 state = self->state;
    for (PlacedObject* node = (PlacedObject*)frame.Next(); node != 0; node = (PlacedObject*)frame.Next()) {
        if (state == TRIGGER_ZONE_SLIDE && IsObjectOfKind(node, ZONE_CLASS_POINT_OBJECT)) {
            TransformPointBetweenFrames(self, (PlacedObject*)self->parent, (Vec4*)&((TransformObject*)node)->pos, &work);
            AddTriggerZoneQuad(self, node, (TriggerZoneQuad*)&work);
        } else if (state == TRIGGER_ZONE_TURN && IsObjectOfKind(node, ZONE_CLASS_TRANSFORM_OBJECT) && !IsObjectOfKind(node, ZONE_CLASS_AIM_SPOT)) {
            Mat3 rotation;
            TransformRotationBetweenFrames(self, (PlacedObject*)self->parent, (Mat3*)&((TransformObject*)node)->rot, &rotation);
            AddTriggerZoneRotation(self, node, &rotation);
            node->desc->removeFromParent(node);
        }
        if (IsObjectOfKind(node, ZONE_CLASS_HOOK_SPOT)) {
            self->hook = (HookSpot*)node;
        }
    }
    switch (state) {
    case TRIGGER_ZONE_SLIDE: {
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
    case TRIGGER_ZONE_TURN: {
        Mat3 rows;
        Vec4 sideTip;
        Vec4 lastTip;
        Vec4 axis;
        s32 lastIndex = self->rotationCount - 1;
        TransformDirectionBetweenFrames((PlacedObject*)self->parent, self, &self->angularAnchor, &axis);
        Vec4* side;
        Vec4* last;
        const Vec4* up;
        // By the hinge axis (X, Y or else Z): the limit normals are the next row of the first and
        // last rotations, the side directions the row after, and the test point lies along the
        // next unit axis.
        if (TRIGGER_ZONE_AXIS_PICK < axis.x) {
            rows.r[0] = ((Mat3*)self->entries)->r[2];
            side = &((Mat3*)self->entries)->r[1];
            up = &g_unitYVector;
            last = RowOf((Mat3*)&self->entries[lastIndex], 1);
            rows.r[1] = ((Mat3*)&self->entries[lastIndex])->r[2];
        } else if (TRIGGER_ZONE_AXIS_PICK < axis.y) {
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
        CopyMemory(&self->firstLimitNormal, &rows, 2 * sizeof(Vec4));
        Vu0::Q(self->testPoint) = Vu0::MulX(Vu0::Q(*up), Vu0::Scalar(TRIGGER_ZONE_TIP_LENGTH));
        Vu0::Q(sideTip) = Vu0::MulAddX(Vu0::Q(rows.r[2]), Vu0::Q(*side), Vu0::Scalar(TRIGGER_ZONE_TIP_LENGTH));
        Vu0::Q(lastTip) = Vu0::MulAddX(Vu0::Q(rows.r[2]), Vu0::Q(*last), Vu0::Scalar(TRIGGER_ZONE_TIP_LENGTH));

        // Turn the limit that faces toward the other one around.
        Vu0::Q(work) = Vu0::Sub(Vu0::Q(lastTip), Vu0::Q(sideTip));
        if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->secondLimitNormal), Vu0::Q(work)))) {
            Vu0::Q(self->secondLimitNormal) = Vu0::MulX(Vu0::Q(self->secondLimitNormal), Vu0::Scalar(-1.0f));
        } else {
            Vu0::Q(self->firstLimitNormal) = Vu0::MulX(Vu0::Q(self->firstLimitNormal), Vu0::Scalar(-1.0f));
        }
        break;
    }
    case TRIGGER_ZONE_CONTACT:
        break;
    }
}

// Slot 9: copies the collider but keeps the zone's own flag-table index and points the zone's
// owner at itself.
void CopyTriggerZone(TriggerZone* self, TriggerZone* src)
{
    s32 ownFlagIndex = self->zone.flagIndex;
    CopyCollider(self, src);
    self->zone.flagIndex = ownFlagIndex;
    self->zone.owner = self;
}

// Sets the zone record's mode (SetZoneMode).
void SetTriggerZoneMode(TriggerZone* self, s32 mode)
{
    SetZoneMode(&self->zone, mode);
}

// Whether an object may set a contact zone off: when the zone lists ids that count, the object
// must match one, otherwise it must match none of the ids that do not; the same then for the
// lists of classes. With no lists every object passes. (Four loops written out: a shared inline
// search, by count or by the count's address, compiles differently.)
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

// The turning zone's rotation nearest its own rotation (the product of the two with the largest
// rotation cosine), and through angle the angle between them; 0 when there are none.
s32 FindLargestEntryIndex(TriggerZone* self, f32* angle)
{
    Mat3U product;
    f32 bestCosine = 0.0f;
    s32 bestIndex;
    s32 i;

    if (self->rotationCount == 0) {
        return 0;
    }
    for (i = self->rotationCount - 1; i >= 0; i--) {
        ZoneRotationEntry* entry = &self->entries[i];
        MultiplyMatrices3x3(&self->rot, (Mat3*)entry, (Mat3*)&product);
        f32 cosine = GetMatrixRotationCosine((f32*)&product);
        if (bestCosine < cosine) {
            bestCosine = cosine;
            bestIndex = i;
        }
    }
    if (angle != 0) {
        *angle = Arccosine(bestCosine);
    }
    return bestIndex;
}

// Slot 28: the collider's step, then a sliding or turning zone springs toward its chosen point or
// rotation, or back to the first (off) one while resetting.
void StepTriggerZone(TriggerZone* self, f32 dt)
{
    StepCollider(self, dt);
    switch (self->state) {
    case TRIGGER_ZONE_SLIDE:
        if (self->quadCount != 0) {
            TriggerZoneQuad* target = self->quads;
            if (self->zone.mode != ZONE_MODE_RESETTING) {
                target += self->chosenIndex;
            }
            SteerColliderTowardPosition(self, (Vec4*)target, (f32*)self->positionSpring, (Vec4*)&g_zeroVector, (f32*)self->velocitySpring, dt);
        }
        break;
    case TRIGGER_ZONE_TURN:
        if (self->rotationCount != 0) {
            ZoneRotationEntry* target = self->entries;
            if (self->zone.mode != ZONE_MODE_RESETTING) {
                target += self->chosenIndex;
            }
            SteerColliderTowardRotation(self, (Mat3*)target, (f32*)self->rotationSpring, (Vec4*)&g_zeroVector, (f32*)self->spinSpring, dt);
        }
        break;
    }
}

// Rebuilds the limit walls of a sliding or turning zone: frees the extra contacts it made last
// time, then measures the zone against its two limit planes (a sliding zone's position against
// the planes through its end points, a turning zone's test point against the planes through its
// hinge) and, past one by more than TRIGGER_ZONE_WALL_SLACK, makes a bounceless wall contact
// along that limit's normal.
void ReleaseTriggerZoneContacts(TriggerZone* self)
{
    Vec4 limitPoints[2];
    Vec4 limitNormals[2];
    Vec4 testPos;
    Vec4* where;
    f32 firstAlong;         // where the zone is, along each limit's normal
    f32 secondAlong;
    f32 firstLimit;         // and where the limit is
    f32 secondLimit;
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
            TransformPointBetweenFrames((PlacedObject*)self->parent, 0, (Vec4*)&self->quads[i], &limitPoints[i]);
        }
        TransformDirectionBetweenFrames((PlacedObject*)self->parent, 0, &(&self->firstLimitNormal)[i], &limitNormals[i]);
    }
    if (self->state == TRIGGER_ZONE_SLIDE) {
        // Sliding: the zone's own position against the two end points (the normals opposite).
        where = &self->worldPos;
        firstAlong = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[0])));
        firstLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(limitPoints[0]), Vu0::Q(limitNormals[0])));
        secondLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(limitPoints[1]), Vu0::Q(limitNormals[1])));
        secondAlong = -firstAlong;
    } else {
        // Turning: a point on the zone against the two limit planes through its hinge.
        TransformPointBetweenFrames(self, 0, &self->testPoint, &testPos);
        where = &testPos;
        firstLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[0])));
        secondLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[1])));
        firstAlong = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(limitNormals[0])));
        secondAlong = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(limitNormals[1])));
    }
    // Past a limit: a contact that stops it there.
    f32 gap = firstAlong - firstLimit;
    if (gap < -TRIGGER_ZONE_WALL_SLACK) {
        BodyContact* contact = (BodyContact*)CreatePooledContact(self, 0, where, &limitNormals[0], gap, TRIGGER_ZONE_WALL_CONTACT, 0, 0, &self->extraContacts);
        contact->bounce = 0.0f;
    } else {
        gap = secondAlong - secondLimit;
        if (gap < -TRIGGER_ZONE_WALL_SLACK) {
            BodyContact* contact = (BodyContact*)CreatePooledContact(self, 0, where, &limitNormals[1], gap, TRIGGER_ZONE_WALL_CONTACT, 0, 0, &self->extraContacts);
            contact->bounce = 0.0f;
        }
    }
}

// Slot 17: after the collider's update, works out the zone's mode. Done times out to resetting
// (the clock held while Sly swings on its hook); resetting goes back to on or off by the zone's
// state and where it stands. While off or on: a hook zone is on while Sly swings on its hook, a
// contact zone while an object that passes its filters touches it, and a sliding or turning zone
// switches when it reaches the other end (TRIGGER_ZONE_POINT_NEAR, TRIGGER_ZONE_ANGLE_NEAR),
// choosing the nearest end as the one it springs toward.
void UpdateTriggerZone(TriggerZone* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->zone.mode) {
    case ZONE_MODE_DONE: {
        Player* player = g_player;
        f32 duration;
        if (player) {
            if (player->state == PLAYER_STATE_SWING && player->boundObject == self->hook) self->zone.stamp = g_gameTime;
        }
        duration = self->zone.duration;
        if (0.0f <= duration) {
            if (duration < g_gameTime - self->zone.stamp) SetTriggerZoneMode(self, ZONE_MODE_RESETTING);
        }
        break;
    }
    case ZONE_MODE_FROZEN:
        break;
    case ZONE_MODE_RESETTING: {
        s32 nextMode = ZONE_MODE_UNSET;
        switch (self->state) {
        case TRIGGER_ZONE_SLIDE: if (!FindNearestStoredPoint(self, 0)) nextMode = ZONE_MODE_ON; break;
        case TRIGGER_ZONE_TURN: if (!FindLargestEntryIndex(self, 0)) nextMode = ZONE_MODE_ON; break;
        case TRIGGER_ZONE_CONTACT:
        case TRIGGER_ZONE_HOOK: nextMode = ZONE_MODE_ON; break;
        case TRIGGER_ZONE_STRUCK: nextMode = ZONE_MODE_OFF; break;
        }
        if (nextMode != ZONE_MODE_UNSET) SetTriggerZoneMode(self, nextMode);
        break;
    }
    case ZONE_MODE_OFF:
    case ZONE_MODE_ON: {
        s32 nextMode = self->zone.mode;
        s32 state = self->state;
        switch (state) {
        case TRIGGER_ZONE_STRUCK:
            break;
        case TRIGGER_ZONE_HOOK: {
            Player* player = g_player;
            nextMode = ZONE_MODE_OFF;
            if (player) {
                if (player->state == PLAYER_STATE_SWING) nextMode = player->boundObject == self->hook;
            }
            break;
        }
        case TRIGGER_ZONE_CONTACT: {
            // On while some contact of the body is with this part and an object that passes.
            // (The search leaves both loops by goto, as retail jumps straight to the mode change;
            // an inline search returning the mode, or the mode tested in the outer loop's
            // condition, compiles differently.)
            Collider* root = self->root03();
            ContactRow* row = root->contacts->head;
            nextMode = ZONE_MODE_OFF;
            for (; row; row = row->next) {
                BodyContact* contact = row->head;
                for (; contact; contact = contact->next) {
                    s32 side = contact->end[0].body != root;
                    if (contact->end[side].part == self) {
                        if (PassesTriggerFilters(self, contact->end[1 - side].body)) { nextMode = ZONE_MODE_ON; goto setMode; }
                    }
                }
            }
            break;
        }
        default: {
            // The end nearest the zone (0 the off end, 1 the on end) and how near it is.
            f32 nearness[2];
            s32 index;
            s32 close;
            s32 mode = self->zone.mode;
            nextMode = mode;
            if (state == TRIGGER_ZONE_SLIDE) {
                index = FindNearestStoredPoint(self, &nearness[0]);
                close = nearness[0] < TRIGGER_ZONE_POINT_NEAR;
            } else {
                index = FindLargestEntryIndex(self, &nearness[1]);
                close = nearness[1] < TRIGGER_ZONE_ANGLE_NEAR;
            }
            if (close) {
                if (index == 0 && mode == ZONE_MODE_ON) nextMode = ZONE_MODE_OFF;
                else if (index == 1 && !mode) nextMode = ZONE_MODE_ON;
            }
            if (self->chosenIndex != index) {
                ClearRootTries(self);
                self->chosenIndex = index;
            }
            break;
        }
        }
    setMode:
        SetTriggerZoneMode(self, nextMode);
        break;
    }
    }
}

// Slot 45 (handleEvent): after the base event handling, an event that counts and is not absorbed
// turns a struck zone on.
s32 HandleTriggerZoneEvent(TriggerZone* self, ObjectEvent* ev)
{
    s32 handled = HandleObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) == 0 && self->state == TRIGGER_ZONE_STRUCK && self->zone.mode == ZONE_MODE_OFF) {
        SetTriggerZoneMode(self, ZONE_MODE_ON);
    }
    return handled;
}

// Slot 0: initialises the collider and its zone record; the zone is a part queries leave out
// and both its anchors use preset 3.
void InitZoneCollider(ZoneCollider* self)
{
    InitCollider(self);
    InitZoneRecord(&self->zone);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, 3, 0, 3, 0);
}

// Slot 10: loads the collider and collects its zone's clips; a collider that reports who is
// inside keeps its zone on.
void LoadZoneCollider(ZoneCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    CollectZoneChildren(&self->zone, self);
    if (self->reportInside != 0) {
        self->zone.staysActive = 1;
    }
}

// Slot 16: starts the placed object and its zone record, off, and finds the objects of the ids
// it watches; with no ids it watches Sly.
void StartZoneCollider(ZoneCollider* self)
{
    StartPlacedObject(self);
    StartZoneRecord(&self->zone);
    SetZoneColliderMode(self, ZONE_MODE_OFF);
    for (s32 i = 0; i < self->countIds; i++) {
        void* object = FindFirstObjectByIdMode4(self->world, self->ids[i], self);
        if (object != 0) {
            s32 count = self->countObjs;
            self->objs[count] = (s32)object;
            self->countObjs = count + 1;
        }
    }
    if (self->countIds == 0) {
        self->testsActiveCollider = 1;
    }
}

// Slot 9: copies the collider but keeps the zone's own flag-table index and points the zone's
// owner at itself.
void CopyZoneCollider(ZoneCollider* self, ZoneCollider* src)
{
    s32 ownFlagIndex = self->zone.flagIndex;
    CopyCollider(self, src);
    self->zone.flagIndex = ownFlagIndex;
    self->zone.owner = self;
}

// Sets the zone record's mode (SetZoneMode).
void SetZoneColliderMode(ZoneCollider* self, s32 mode)
{
    SetZoneMode(&self->zone, mode);
}

// Slot 17: after the collider's update, done times out to on or off (timedModeNext). While off
// or on the zone is on when any object it watches (or Sly) is inside its sphere or its plane
// tree; a zone that reports who is inside keeps the attached ones and raises the script event
// when they change.
void UpdateZoneCollider(ZoneCollider* self, f32 dt)
{
    PlacedObject* found[8];
    Vec4 pos;
    PlacedObject* candidate;
    UpdateCollider(self, dt);
    switch (self->zone.mode) {
    case ZONE_MODE_DONE:
        if (0.0f <= self->zone.duration && self->zone.duration < g_gameTime - self->zone.stamp) {
            if (self->timedModeNext != 0) {
                SetZoneColliderMode(self, ZONE_MODE_ON);
            } else {
                SetZoneColliderMode(self, ZONE_MODE_OFF);
            }
        }
        return;
    case ZONE_MODE_OFF:
    case ZONE_MODE_ON:
        break;
    case ZONE_MODE_FROZEN:
    default:
        return;
    }
    s32 foundCount = 0;
    s32 anyInside = 0;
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
        // Its position in the world, by what it is.
        if (candidate->desc->flags & ZONE_CLASS_FLAG_PLACED_OBJECT) {
            pos = candidate->worldPos;
        } else if (IsObjectOfKind((Collider*)candidate, ZONE_CLASS_CAMERA)) {
            pos = ((TransformObject*)candidate)->pos;
        } else if (IsObjectOfKind((Collider*)candidate, ZONE_CLASS_POINT_OBJECT)) {
            ConvertPositionToWorld((BaseObject*)candidate, &pos);
        } else if (IsObjectOfKind((Collider*)candidate, ZONE_CLASS_TRANSFORM_OBJECT)) {
            GetObjectWorldPosition((BaseObject*)candidate, &pos);
        }
        s32 inside = 0;
        if (((self->colliderFlags & COLLIDER_FLAG_SPHERE) && Vu0::Distance(pos, self->worldPos) < self->sphereRadius)
            || (self->tree.nodes != 0 && FindPlaneTreeNodeForPoint(&pos, self->tree.nodes) != 0)) {
            inside = 1;
        }
        if (inside) {
            anyInside = 1;
            if (self->reportInside == 0) {
                break;
            }
            if (IsObjectAttached((BaseObject*)candidate) != 0) {
                found[foundCount++] = candidate;
            }
        }
    }
    // Report a change of who is inside.
    if (self->reportInside != 0) {
        s32 changed = 0;
        if (self->countInside != foundCount) {
            changed = 1;
        } else {
            for (s32 i = 0; i < foundCount; i++) {
                if (found[i] != self->inside[i]) {
                    changed = 1;
                    break;
                }
            }
        }
        if (changed) {
            self->countInside = foundCount;
            CopyMemory(self->inside, found, foundCount * sizeof(found[0]));
            TriggerScriptEvent(self, ZONE_SCRIPT_INSIDE_CHANGED, 0, 0);
        }
    }
    SetZoneColliderMode(self, anyInside);
}

// Script getter: appends each object inside a reporting zone collider to the script list; 0 as
// soon as the list refuses one, else 1.
s32 TestListedEntriesAccepted(ZoneCollider* self, void* builder)
{
    for (s32 i = 0; i < self->countInside; i++) {
        if (AppendPropertyToScriptList((ScriptListBuilder*)builder, &self->inside[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

// Lists an id of a clip the zone record runs when it activates.
void AppendZoneFirstQueue(void* record, void* unusedOwner, s32 id)
{
    AppendToObjectQueue(&((TriggerZoneRecord*)record)->pairs[ZONE_SIDE_ACTIVATE].seen, id);
}

// Script setter: lists an id of a clip the trigger zone runs when it activates.
void AppendTriggerZoneFirstQueue(TriggerZone* self, s32 value)
{
    AppendZoneFirstQueue(&self->zone, self, value);
}

// Script setter: lists an id of a clip the zone collider runs when it activates.
void AppendZoneColliderFirstQueue(void* self, int value)
{
    AppendZoneFirstQueue(&((ZoneCollider*)self)->zone, self, value);
}

// Lists an id of a clip the zone record runs when it deactivates.
void AppendZoneSecondQueue(void* self, void* unusedOwner, int id)
{
    AppendToObjectQueue(&((TriggerZoneRecord*)self)->pairs[ZONE_SIDE_DEACTIVATE].seen, id);
}

// Script setter: lists an id of a clip the trigger zone runs when it deactivates.
void AppendTriggerZoneSecondQueue(TriggerZone* self, int value)
{
    AppendZoneSecondQueue(&self->zone, self, value);
}

// Script setter: lists an id of a clip the zone collider runs when it deactivates.
void AppendZoneColliderSecondQueue(ZoneCollider* self, s32 id)
{
    AppendZoneSecondQueue(&self->zone, self, id);
}

// Script setter: adds an object id to the contact zone's ids that count.
void AddIncludedId(TriggerZone* self, s32 value)
{
    self->idsIn[self->countIdsIn++] = value;
}

// Script setter: adds an object id to the contact zone's ids that do not count.
void AddExcludedId(TriggerZone* self, s32 value)
{
    self->idsOut[self->countIdsOut++] = value;
}

// Script setter: adds a class to the contact zone's classes that count.
void AddIncludedKind(TriggerZone* self, s32 value)
{
    self->kindsIn[self->countKindsIn++] = value;
}

// Script setter: adds a class to the contact zone's classes that do not count.
void AddExcludedKind(TriggerZone* self, s32 value)
{
    self->kindsOut[self->countKindsOut++] = value;
}

// Script setter: adds an object id to the ids the zone collider watches (found when it starts).
void AddZoneColliderId(ZoneCollider* self, s32 value)
{
    self->ids[self->countIds++] = value;
}

// Script setter: sets a target entry of the trigger zone's record (SetZoneEntry).
void SetTriggerZoneEntry(TriggerZone* self, s32 flag, s32 id, s32 key, s32 state)
{
    SetZoneEntry(&self->zone, flag, id, key, state);
}

// Script setter: sets a target entry of the zone collider's record (SetZoneEntry).
void SetZoneColliderEntry(ZoneCollider* self, s32 flag, s32 id, s32 key, s32 state)
{
    SetZoneEntry(&self->zone, flag, id, key, state);
}
