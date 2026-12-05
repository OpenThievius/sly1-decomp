// SPDX-License-Identifier: CC0-1.0
// 0x14EE40 to 0x1533A8 (its .rodata from 0x249FE0, its .data from 0x261CC8 to 0x261F28): the
// methods of classes 0x46, 0x23, 0x65 and 0x61, the threshold tables of AssistController and the
// display-list writer (PacketWriter, with its base vtable g_packetWriterVtable). Its .rodata ends with
// that vtable at 0x24A100: GCC 2.95 writes a file's vtables after all of its functions' literals
// and jump tables, so PivotActiveSet's jump table after it starts the next file
// (active_set_solver.cpp, which says why its start in the code is a choice). Its .data ends with
// the fifth DMA channel word: DrawPlacedObjectParts' matrix g_unitSquareToClipMatrix, which MultiplyMatrices
// reads with lqc2, is 16-aligned and this file's .data starts at 8 mod 16, so the matrix starts
// the next file's .data. One file between two edges otherwise; it could be several. Its name is
// ours, after its first and largest family, the pooled objects and their holder; the step
// sequence is nearly as large, and none of its families names the whole.
#include "listed_collision_part.h"
#include "common.h"
#include "id_linked_object.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "pickup.h"
#include "hit_kind.h"
#include "player_state.h"
#include "chicken_hunt.h"
#include "asm_func.h"
#include "pooled_object.h"
#include "object_event.h"
#include "masked_collider.h"
#include "world.h"
#include "screen_element.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "list_iter.h"
#include "texture_render_object.h"
#include "step_sequence.h"
#include "animation.h"
#include "attachment.h"
#include "camera.h"
#include "flagged_object.h"
#include "packet_writer.h"
#include "globals.h"
#include "game_progress.h"
#include "threshold_range.h"
#include "pad_record.h"
#include "active_set_solver.h"
#include "buffered_stream.h"
#include "texture_header.h"
#include "range_record.h"
#include "effect_spawner.h"
#include "effect_owner.h"
#include "effect.h"
#include "deferred_request.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "hit_request.h"
#include "switched_collider.h"
#include "vu0.h"
#include "fpu.h"
#include "object_finder.h"
#include "functions/active_set_solver.h"
#include "functions/agent.h"
#include "functions/arc_element.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/chicken_hunt.h"
#include "functions/group_marker.h"
#include "functions/main_loop.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/path_curve.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/state_walker.h"
#include "functions/symmetric_solve.h"
#include "functions/binocucom.h"
#include "functions/texture_upload.h"
#include "functions/zone_collider.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "dma_channel.h"
#include "gs_registers.h"
// An entry of a GCC 2.95 vtable as this file defines g_packetWriterVtable (packet_writer.h).
#include "vtable_entry.h"
#include "movie_player.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/warp_menu.h"
#include "functions/world.h"

// Slot 2 of an attachment's table, as ReleasePooledHolder and ThrowHeldPooledObject call it (with 7).
typedef void (*AttachmentSlot2Fn)(void* self, s32 arg);

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

// The Binocucom screen as SetStepSequenceState clears its sequence (BinocucomScreen::sequence, +0x324): an unaligned
// store (swl/swr), so a packed view.
struct __attribute__((packed)) BinocucomScreenPacked { u8 pad0[0x324]; void* sequence; };

// An item's link in a list (ObjectList::offset bytes into it): the next and the previous item.
struct ListLink { void* next; void* prev; };

// A word of a step sequence's message, read as an id or a time.
struct KeyRecord;
union MessageWord { s32 i; f32 f; KeyRecord* key; void* p; };

// The message HandleStepSequenceMessage takes.
struct SequenceMessage {
    u32 type;
    MessageWord f4, f8;
    s32 waitsForKey;        // 0x0C: type 3: nonzero waits for waitKey
    s32 waitKey;            // 0x10
    s8* text;
    s32 speakerId;          // 0x18: type 3: the id of the stored speaker that talks
    s32 animationId;        // 0x1C: type 3: an animation (type 2) to play on the speaker, -1 for its own
    s32 subjectId;          // 0x20: type 3: the Binocucom screen's subject, -1 for none
    s32 anchorId;           // 0x24: type 3: the camera's anchor object, -1 for the sequence's default
};

// What a step does (SequenceStep::type, SequenceMessage::type).
enum SequenceStepType {
    STEP_OPEN_KEY_RECORD = 0,   // open a key record (a voice line) and wait for it
    STEP_LEFT_SPEAKER = 1,      // set the left portrait arc's speaker
    STEP_RIGHT_SPEAKER = 2,     // set the right portrait arc's speaker
    STEP_LINE = 3,              // a spoken line: clip, typed caption, zoom, camera, waits
    STEP_SCRIPT_EVENT = 4,      // trigger the step script event with the step's payload
    STEP_SHOW_COUNTER = 5,      // show the world's counted screen element
    STEP_HIDE_COUNTER = 6,      // hide it
    STEP_MOVIE = 7              // queue a movie
};

// What the current step still waits for (StepSequence::waitFlags).
enum StepWaitFlag {
    STEP_WAIT_VOICE_PENDING = 0x001,    // the opened voice line has not started yet
    STEP_WAIT_LEFT_PORTRAIT = 0x002,    // the left arc has not shown its speaker yet
    STEP_WAIT_RIGHT_PORTRAIT = 0x004,   // the right arc has not shown its speaker yet
    STEP_WAIT_VOICE = 0x008,            // the voice stream still plays
    STEP_WAIT_CLIP = 0x010,             // the line's animation still plays
    STEP_WAIT_TEXT = 0x020,             // the caption is still being typed
    STEP_WAIT_ZOOM = 0x040,             // the camera has not reached the Binocucom zoom yet
    STEP_WAIT_DEADLINE = 0x080,         // waitDeadline has not come yet
    STEP_WAIT_KEY = 0x100               // the player has not done waitKey yet
};

// Draws a count between two bounds by the level's assist level (0 gives the first, 1 the second).
struct AssistLerp
{
    static s32 Get(s32 lo, s32 hi)
    {
        f32 s = g_currentLevel->assistLevel;
        if (lo == hi) return hi;
        if (lo < hi) return lo + (s32)(s * ((f32)hi + 0.999f - (f32)lo));
        return hi + (s32)((1.0f - s) * ((f32)lo + 0.999f - (f32)hi));
    }
};

// The keys of a pooled holder's state walker (PooledHolder::walker).
enum {
    HOLDER_KEY_IDLE = 0x2B7,            // nothing to aim at; the aim part rests at its initial pose
    HOLDER_KEY_AIM_AT_SLY = 0x2B8,      // Sly is near: aims at him
    HOLDER_KEY_AIM_AT_ITEM = 0x2B9,     // aims at a collected item
    HOLDER_KEY_THROW_AT_SLY = 0x2BA,    // throws, then back to HOLDER_KEY_AIM_AT_SLY
    HOLDER_KEY_THROW_AT_ITEM = 0x2BB,   // throws, then back to HOLDER_KEY_AIM_AT_ITEM
};

// The notification kinds the handlers here answer [inference: from their senders].
enum {
    NOTIFY_PLAYER_ENDED = 6,            // an animation player finished
    NOTIFY_WALKER_ARRIVED = 0x14,       // a state walker reached its key
};

// The colliders' flag (Collider::colliderFlags) set while a pooled object rests on a catcher.
#define COLLIDER_FLAG_ON_CATCHER ((u64)1 << 43)

#define POOLED_SOUND_LAND 0x33      // a thrown object lands
#define POOLED_SOUND_CAUGHT 0x34    // a catcher catches one
#define POOLED_RUMBLE_CAUGHT 4      // the pad pattern when the catcher Sly holds catches one
#define POOLED_LAND_EVENT_KIND 4    // HeldLandEvent::kind
#define POOLED_MAX_LEAD_TIME 0.25f  // a thrown object aims at most this far ahead of its target
#define HOLDER_AIMED_THROW_HEIGHT 15.0f // the height above an aimed item a throw goes to
#define HOLDER_MAX_ITEMS 8              // itemIds, items and collected hold at most this many
#define HOLDER_THROW_EVENT_ID 0xD       // the script event a throw sends, with the thrown object
#define SEQUENCE_ENDED_EVENT_ID 0x15    // the script event a step sequence sends when it stops running
#define SEQUENCE_WAIT_TIMEOUT 5.0f      // seconds a waiting or hinting sequence lasts before going idle
// The volume row a Binocucom sequence with dimsVolume dips (both columns) while it runs, and how far.
#define SEQUENCE_DIMMED_VOLUME_ROW 9
#define SEQUENCE_DIMMED_VOLUME 0.6f

// Other files' data, and this file's, defined at its end.
extern s32 g_screenFadeMode;
extern s32 g_worldLoadFlags;
extern s32 D_00270B30;
extern s32 D_002717A8;
extern ObjectLink g_pooledObjectLinks[1];
extern ObjectLink g_takerLinks[3];
extern f32 g_launchHorizontalSpeed;
extern f32 g_launchLiftSpeed;
extern u16 g_stepWaitButtonMasks[16];
extern u8 g_stepWaitButtonGlyphs[16];
extern s32 g_controlBlockingElementCount;
extern AssistTuning g_assistTuningNormal[2];
extern AssistTuning g_assistTuningKeyFound;
extern AssistTuning g_assistTuningNoCarryOver;
extern DmaChannel* g_vif0Channel;
extern DmaChannel* g_vif1Channel;
extern DmaChannel* g_gifChannel;

// Other files' functions.
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" u32 GetStringLength(const char* s);
extern "C" s32 ResetDmaController(s32 mode);
extern "C" DmaChannel* GetDmaChannel(u32 index);
extern "C" void SyncDataCache(s32 unused);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern void ResetGsPaths();

// This file's functions, called before their definitions.
void UpdateThrownPooledObject(PooledObject* self, f32 dt);
void SetPooledHolderWalkerState(PooledHolder* self, s32 code);
void UpdatePooledHolderAim(PooledHolder* self, s32* state);
s32 AcquirePooledObject(PooledHolder* self);
void ThrowHeldPooledObject(PooledHolder* self);
void SelectEarliestPooledObject(PooledHolder* self);
PooledObject* FindFirstAttachedPooledObject(PooledHolder* self);
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr);
void SetStepSequenceState(StepSequence* self, s32 next);
void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg);
s32 TestStepWaitConditions(StepSequence* self);
void SkipRemainingSteps(StepSequence* self);
void RunStepSequence(StepSequence* self);
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host);
void ChooseStepSequenceState(StepSequence* self);
void SetAssistLevel(AssistController* self, f32 level);
void AppendToList(ObjectList* self, void* item);
void RemoveFromList(ObjectList* list, void* item);
s32 IsInList(ObjectList* self, void* item);
s32 IsListEmpty(ObjectList* self);
void ClearPacketBuffer(PacketWriter* self);
void CloseDmaTag(PacketWriter* self);
void SkipDisplayListWriterSlot();

// Class 0x46 slot 0: sets up the collider with no state yet.
void InitPooledObject(PooledObject* self)
{
    InitCollider(self);
    SetPooledObjectState(self, POOLED_STATE_NONE);
}

// Class 0x46 slot 6 (addToParent): takes the object out of the world's free queue as it enters a
// parent, registers it as a collider and marks whether it rests on a catcher.
void RemoveFromWorldQueue(PooledObject* self)
{
    RegisterCollider(self);
    if (IsInList(&self->world->pooledObjects, self)) RemoveFromList(&self->world->pooledObjects, self);
    if (self->parent != 0 && IsObjectOfKind(self->parent, CLASS_LISTED_COLLISION_PART) != 0) {
        self->colliderFlags |= COLLIDER_FLAG_ON_CATCHER;
    } else {
        self->colliderFlags &= ~COLLIDER_FLAG_ON_CATCHER;
    }
}

// Class 0x46 slot 3 (removeFromParent): leaves its parent and goes back to the world's free queue.
void AddToWorldQueue(PooledObject* self)
{
    RemoveObjectFromParentList(self);
    AppendToList(&self->world->pooledObjects, self);
    SetPooledObjectState(self, POOLED_STATE_FREE);
}

// Class 0x46 slot 9: copies the collider from other but keeps this object's own eight bytes at
// 0x56C.
void CopyPooledObject(PooledObject* self, Collider* other)
{
    PooledKeptPair kept = self->keep56C;
    CopyCollider(self, other);
    self->keep56C = kept;
}

// Class 0x46 slot 10: loads the collider, then finds or builds the group it reports landings to.
void LoadPooledObject(PooledObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
}

// Class 0x46 slot 13: when its landing clip's player ends, the object has settled.
void HandlePooledObjectNotification(PooledObject* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == NOTIFY_PLAYER_ENDED) {
        if (msg == self->landingPlayer) {
            self->landingPlayer = 0;
            SetPooledObjectState(self, POOLED_STATE_LANDED);
        }
    }
}

// Class 0x46 slot 16: starts the placed object and resolves its links (g_pooledObjectLinks).
void StartPooledObject(PooledObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_pooledObjectLinks);
}

// Class 0x46 slot 17, every frame: a thrown object flies on; a landed one starts fading once its
// delay is over, unless Sly is carrying the catcher it rests on.
void UpdatePooledObject(PooledObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->state) {
    case POOLED_STATE_FREE:
    case POOLED_STATE_HELD:
    case POOLED_STATE_SETTLING:
    case POOLED_STATE_FADING:
        break;
    case POOLED_STATE_THROWN:
        UpdateThrownPooledObject(self, dt);
        break;
    case POOLED_STATE_LANDED:
        if (self->delay < g_gameClock.time - self->stateTime) {
            if (g_player == 0 || self->parent != g_player->heldObject)
                SetPooledObjectState(self, POOLED_STATE_FADING);
        }
        break;
    }
}

// Moves the object to a new state and stamps its time; leaving the flight forgets its target and
// its taker, and entering POOLED_STATE_FADING starts the fade-out.
void SetPooledObjectState(PooledObject* self, s32 state)
{
    if (self->state != state) {
        if (self->state == POOLED_STATE_THROWN) {
            self->flightTarget = 0;
            self->flightTime = 0.0f;
            self->aimHeight = 0.0f;
            self->taker = 0;
        }
        self->state = state;
        self->stateTime = g_gameClock.time;
        if (state == POOLED_STATE_FADING) {
            (void)FadeOutPlacedObject(self, self->fadeOutTime);
        }
    }
}

// The hit callback of a thrown object that strikes Sly (UpdateThrownPooledObject): knocks the
// struck object away along the thrown object's horizontal heading (its velocity with z cleared,
// unit length, or +X when it has none) at g_launchHorizontalSpeed, lifted by g_launchLiftSpeed;
// Sly is knocked back.
// As ApplyChildGroupKnockback: the unit vector is stored through a pointer as a structure and
// the weights are read as the floats themselves, so the first weight's load does not wait for
// that store in sched2 (docs/toolchain/sched1.md, "Why the arms' stores cannot be written
// plainly").
void LaunchObjectFromPooledObject(PlacedObject* self, PlacedObject* other)
{
    Vec4 away = self->velocity;
    away.z = 0.0f;
    Vec4* awayPtr = &away;
    Vec4 push;
    *(Vu0::Vec*)awayPtr = Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector));
    const PlacedObjectDescriptor* desc = other->desc02();
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::ScalarAtValue(g_launchHorizontalSpeed), Vu0::Q(g_unitZVector), Vu0::ScalarAtValue(g_launchLiftSpeed));
    desc->setVelocity(other, &push);
    if (IsObjectOfKind(other, CLASS_PLAYER) != 0) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// The message the landing object's member group receives (receiveMessage; UpdateThrownPooledObject).
struct HeldLandEvent {
    s32 kind;               // 0x00: POOLED_LAND_EVENT_KIND
    u8 pad04[0x20 - 0x04];
    Vec4 pos;              // 0x20: where it landed
};

// A pooled object's sounds, heard from 3000 units and at full volume within 300.
static inline void StartPooledObjectSound(s32 sound)
{
    StartSoundEffect(sound, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// UpdatePooledObject's step while the object flies at its target. On contact: Sly (unless in a
// barrel) takes a knockback hit; a catcher catches it and it comes to rest there; a resting
// pooled object is knocked away while this one flies on; anything else is told it was struck.
// Unless caught or flying on, it lands: a sound, a landing event, and back to the free queue.
// With no contact it steers at the point above its target, leading the target's motion.
void UpdateThrownPooledObject(PooledObject* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Collider* touched = (Collider*)FindContactingPart(self);
    if (touched != 0) {
        s32 lands = 1;
        if (touched == (Collider*)g_player && (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_BARREL)) {
            HitRequest request;
            InitHitRequest(&request, HIT_KIND_KNOCKBACK, self);
            request.callback = (void (*)())LaunchObjectFromPooledObject;
            g_player->desc05()->applyHit(g_player, &request);
        } else if (IsObjectOfKind(touched, CLASS_LISTED_COLLISION_PART)) {
            // Caught: a sound (and a rumble when Sly carries the catcher), room made by fading
            // the earliest object it holds, then this one rests on it, playing its landing clip.
            StartPooledObjectSound(POOLED_SOUND_CAUGHT);
            if (g_player != 0 && g_player->heldObject == touched) {
                StartPadRecordPattern(&g_padRecord, POOLED_RUMBLE_CAUGHT, 0.25f);
            }
            if (!(CountHeldPooledChildren(touched) < ((ListedCollisionPart*)touched)->heldLimit)) {
                PooledObject* earliest = FindEarliestPooledChild((PooledObject*)touched);
                if (earliest != 0) {
                    SetPooledObjectState(earliest, POOLED_STATE_FADING);
                }
            }
            self->desc->reparent(self, touched);
            self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
            self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
            SetColliderAnchors(self, 3, 0, 3, 0);
            SetPooledObjectState(self, POOLED_STATE_LANDED);
            if (self->landingClip != 0) {
                CreateAnimationPlayerWithoutPresetTargets((Animation*)self->landingClip, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->landingPlayer);
                if (self->landingPlayer != 0) {
                    SetPooledObjectState(self, POOLED_STATE_SETTLING);
                }
            }
            lands = 0;
        } else if (IsObjectOfKind(touched, CLASS_POOLED_OBJECT)) {
            // A pooled object resting on a catcher is knocked back to the free queue and this
            // one flies on; one still free, held or in flight stops this one.
            switch (((PooledObject*)touched)->state) {
            case POOLED_STATE_FREE:
            case POOLED_STATE_HELD:
            case POOLED_STATE_THROWN:
                break;
            case POOLED_STATE_SETTLING:
            case POOLED_STATE_LANDED:
            case POOLED_STATE_FADING:
                lands = 0;
                touched->desc->reparent(touched, 0);
                touched->desc->removeFromParent(touched);
                break;
            }
        } else {
            ObjectEvent ev;
            ev.Clear();
            ev.target = touched;
            ev.pos = self->worldPos;
            ev.velocity = self->velocity;
            ev.source = self;
            DeliverObjectEvent(&ev, 0, 0);
        }
        if (lands) {
            // Tell the member group where it landed (or the world's listener), then back to the
            // free queue.
            StartPooledObjectSound(POOLED_SOUND_LAND);
            BaseObject* group = (BaseObject*)self->memberGroup;
            if (group != 0) {
                HeldLandEvent ev;
                ev.kind = POOLED_LAND_EVENT_KIND;
                ev.pos = self->worldPos;
                group->desc->receiveMessage(group, &ev);
            } else {
                SendPointEventToWorldListener((Quad16*)&self->worldPos, self->landEventValue);
            }
            self->desc->reparent(self, 0);
            self->desc->removeFromParent(self);
        }
        return;
    }
    // Frozen while Sly is hurt.
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        return;
    }
    // Aim where the target will be after the time it takes to get there (at most
    // POOLED_MAX_LEAD_TIME), aimHeight above it, and fly at that point at flightSpeed, facing it.
    Vec4 aimPoint;
    Vec4 velocity;
    Mat3 facing;
    aimPoint = self->flightTarget->worldPos;
    aimPoint.z = aimPoint.z + self->aimHeight;
    f32 leadTime = Vu0::Distance(aimPoint, self->worldPos) / self->flightSpeed;
    f32 minLead = 0.0f;
    f32 maxLead = POOLED_MAX_LEAD_TIME;
    if (leadTime < minLead) {
        leadTime = minLead;
    } else if (maxLead < leadTime) {
        leadTime = maxLead;
    }
    ComputeObjectFrameAtTime(self->flightTarget, 0, leadTime, &aimPoint, 0, 0, 0);
    aimPoint.z = aimPoint.z + self->aimHeight;
    u128 speedScalar = Vu0::ScalarAt(self->flightSpeed);
    Vu0::Set(velocity, Vu0::MulX(Vu0::NormalizeOr(Vu0::Sub(Vec::Of(aimPoint), Vec::Of(self->worldPos)), Vec::Of(g_zeroVector)).q, speedScalar));
    self->desc02()->setVelocity(self, &velocity);
    BuildBasisFromX(&velocity, &facing);
    self->desc02()->setRotation(self, &facing);
}

// Class 0x23 slot 0: sets up the collider with no template object yet.
void InitPooledHolder(PooledHolder* self)
{
    InitPlayerFlaggedCollider(self);
    self->templateId = -1;
}

// Class 0x23's notification handler: when its state walker arrives at HOLDER_KEY_IDLE, a holder
// put on hold (SetObjectHold) drops the walker; otherwise the aim part stops aiming and goes back
// to its initial pose, with its mount.
void HandlePooledHolderNotification(PooledHolder* self, s32 kind, void* msg)
{
    s32 arrivedKey;

    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == NOTIFY_WALKER_ARRIVED) {
        if (msg == self->walker) {
            GetStateWalkerTargetKey((StateWalker*)msg, &arrivedKey);
            if (arrivedKey == HOLDER_KEY_IDLE) {
                if (self->hold != 0) {
                    DestroyStateWalker((StateWalker*)self->walker);
                    self->walker = 0;
                } else {
                    ((HeldAimAttachment*)self->aimPart->aimAttachment)->hold = 1;
                    ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget = 0;
                    self->aimPart->desc02()->setPosition(self->aimPart, &self->aimPart->initialPos);
                    self->aimPart->desc02()->setRotation(self->aimPart, &self->aimPart->initialRot);
                    self->aimPartMount->desc02()->setRotation(self->aimPartMount, &self->aimPartMount->initialRot);
                }
            }
        }
    }
}

// After loading: looks up each stored item id and keeps the gatherer items (class 0x41) found.
void PostLoadPooledHolder(PooledHolder* self)
{
    PostLoadPlacedObject(self);
    for (s32 i = 0; i < self->itemIdCount; i++) {
        void* item = FindFirstObjectByIdMode4(self->world, self->itemIds[i], self);
        if (item != 0 && IsObjectOfKind((BaseObject*)item, CLASS_OBJECT_GATHERER) != 0) {
            self->items[self->itemCount++] = item;
        }
    }
}

// Queued by StartPooledHolder to run once the world is up: Sly's rig becomes the throw target.
void SyncPooledHolderWithPlayer(PooledHolder* self)
{
    if (g_player != 0) {
        self->throwTarget = (s32)g_player->rigObject;
    }
}

// Class 0x23 slot 16: fills the world's free queue with the holder's pooled objects: the template
// object (templateId) gives the pose they are taken at and their parent, and is copied until there
// are cnt objects in all, each started and sent to the queue, the template last. Then waits for Sly
// (SyncPooledHolderWithPlayer) and starts the state walker at HOLDER_KEY_IDLE.
void StartPooledHolder(PooledHolder* self)
{
    StartMaskedCollider(self);
    ResolveObjectLinks(self, 3, g_takerLinks);
    ((HeldAimAttachment*)self->aimPart->aimAttachment)->hold = 1;
    PlacedObject* original = (PlacedObject*)FindFirstObjectByIdMode1(self->world, self->templateId, self);
    self->savedPos = original->initialPos;
    self->savedRot = original->initialRot;
    self->savedParent = original->parent;
    for (s32 made = 1; made < self->cnt; made++) {
        BaseObject* copy = (BaseObject*)CreateObjectCopy(original, original->world, 0);
        if (copy->desc->postLoad != 0) {
            copy->desc->postLoad(copy);
        }
        copy->desc->start(copy);
        copy->desc->removeFromParent(copy);
    }
    original->desc->reparent(original, 0);
    original->desc->removeFromParent(original);
    AppendQueuedCall(self->world, (void*)(void (*)(void*))SyncPooledHolderWithPlayer, self, 0, 0);
    self->walker = CreateStateWalker((StateGraph*)self->stateGraph, self, HOLDER_KEY_IDLE, 1);
}

// Class 0x23 slot 17, every frame: while it is not on hold and knows Sly, and its walker rests at
// a key, picks the next key: Sly near beats items in range, which beat idling; while aiming it
// takes an object and throws it (the throw keys go back to the aim they came from).
void UpdatePooledHolder(PooledHolder* self, f32 dt)
{
    s32 keys[2]; // the walker's current key, then the one to go to
    UpdateMaskedCollider(self, dt);
    if (self->hold == 0 && self->throwTarget != 0 && self->walker != 0) {
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &keys[0]);
        GetStateWalkerTargetKey((StateWalker*)self->walker, &keys[1]);
        if (keys[1] == -1) keys[1] = keys[0];
        if (keys[0] == keys[1]) {
            switch (keys[0]) {
            case HOLDER_KEY_IDLE:
                if (self->playerTouched != 0) keys[1] = HOLDER_KEY_AIM_AT_SLY;
                else if (self->collectedCount > 0) keys[1] = HOLDER_KEY_AIM_AT_ITEM;
                break;
            case HOLDER_KEY_AIM_AT_SLY:
                if (self->playerTouched == 0) {
                    if (self->collectedCount > 0) keys[1] = HOLDER_KEY_AIM_AT_ITEM;
                    else keys[1] = HOLDER_KEY_IDLE;
                } else {
                    UpdatePooledHolderAim(self, &keys[1]);
                }
                break;
            case HOLDER_KEY_AIM_AT_ITEM:
                if (self->playerTouched != 0) keys[1] = HOLDER_KEY_AIM_AT_SLY;
                else if (self->collectedCount <= 0) keys[1] = HOLDER_KEY_IDLE;
                else UpdatePooledHolderAim(self, &keys[1]);
                break;
            case HOLDER_KEY_THROW_AT_SLY:
                ThrowHeldPooledObject(self);
                keys[1] = HOLDER_KEY_AIM_AT_SLY;
                break;
            case HOLDER_KEY_THROW_AT_ITEM:
                ThrowHeldPooledObject(self);
                keys[1] = HOLDER_KEY_AIM_AT_ITEM;
                break;
            }
            if (keys[1] != keys[0]) SetPooledHolderWalkerState(self, keys[1]);
        }
    }
}

// The holder always may touch a pooled object it took; anything else takes the colliders' test.
s32 TestPooledHolderMayContact(PooledHolder* self, Collider* other)
{
    if (IsObjectOfKind(other, CLASS_POOLED_OBJECT) != 0) {
        if (((PooledObject*)other)->taker == self) {
            return 1;
        }
    }
    return TestCollidersMayContact(self, other);
}

// Class 0x23 slot 72 (handleActivation): sends the object it holds back to the free queue, snaps
// the walker to HOLDER_KEY_IDLE and drops it once there, and tells the aim attachment (slot 2,
// with 7) before the masked collider's own activation.
void ReleasePooledHolder(PooledHolder* self)
{
    s32 currentKey;

    if (self->heldObject != 0) {
        self->heldObject->desc->reparent(self->heldObject, 0);
        self->heldObject->desc->removeFromParent(self->heldObject);
    }
    if (self->walker != 0) {
        TeleportStateWalker((StateWalker*)self->walker, HOLDER_KEY_IDLE);
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &currentKey);
        if (currentKey == HOLDER_KEY_IDLE) {
            DestroyStateWalker((StateWalker*)self->walker);
            self->walker = 0;
        }
    }
    {
        HeldAimAttachment* aim = (HeldAimAttachment*)self->aimPart->aimAttachment;
        ((AttachmentSlot2Fn)aim->vtbl[2])(aim, 7);
    }
    HandleMaskedColliderActivation(self);
}

// Sends the holder's state walker toward key unless it is there or already heading there.
// Leaving HOLDER_KEY_IDLE frees the aim part; the aim keys pick what it aims at and, unless
// coming back from a throw, let it take an object at once.
void SetPooledHolderWalkerState(PooledHolder* self, s32 key)
{
    s32 current;

    GetStateWalkerTargetKey((StateWalker*)self->walker, &current);
    if (current == -1) {
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &current);
    }
    if (key == current) {
        return;
    }
    if (current == HOLDER_KEY_IDLE) {
        ((HeldAimAttachment*)self->aimPart->aimAttachment)->hold = 0;
    }
    if (key < HOLDER_KEY_THROW_AT_SLY) {
        if (key >= HOLDER_KEY_AIM_AT_SLY) {
            ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget = (key == HOLDER_KEY_AIM_AT_ITEM);
            // Not from HOLDER_KEY_THROW_AT_SLY or HOLDER_KEY_THROW_AT_ITEM: retail's unsigned range
            // test (two != tests, and one && for the nested key range, compile differently).
            if (!((u32)(current - HOLDER_KEY_THROW_AT_SLY) < 2)) {
                self->acquireTime = 0;
            }
        }
    }
    SetStateWalkerTarget((StateWalker*)self->walker, key);
}

// UpdatePooledHolder's step while aiming (*key is the key to go to). At Sly it aims through the
// throw target; at an item it keeps aiming at an item in range that is still there. Once
// acquireDelay has passed since it last took an object, it takes one and goes to the throw key.
void UpdatePooledHolderAim(PooledHolder* self, s32* key)
{
    if (*key == HOLDER_KEY_AIM_AT_SLY) {
        ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget = 0;
        if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
            if (AcquirePooledObject(self)) {
                *key = HOLDER_KEY_THROW_AT_SLY;
            }
        }
        return;
    }
    if (self->targetObject == 0 || IsObjectAttached(self->targetObject) == 0
        || self->targetObject->state == POOLED_STATE_SETTLING || self->targetObject->state == POOLED_STATE_LANDED) {
        self->targetObject = FindFirstAttachedPooledObject(self);
    }
    if (self->targetObject == 0) {
        return;
    }
    AssignAimTarget((AimAttachment*)self->aimPart->aimAttachment, self->targetObject, (Vec4*)&g_zeroVector);
    if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
        if (AcquirePooledObject(self)) {
            *key = HOLDER_KEY_THROW_AT_ITEM;
        }
    }
}

// Gives the holder an object to throw: the first in the world's free queue, put under the
// template's parent at the saved pose, still, in POOLED_STATE_HELD. With the queue empty (or an
// object still fading for it) it has the earliest resting object fade to free one. Returns 1
// when the holder has an object.
s32 AcquirePooledObject(PooledHolder* self)
{
    PooledObject* object;

    if (self->heldObject != 0) {
        return 1;
    }
    if (self->reservedObject != 0) {
        if (self->reservedObject->state != POOLED_STATE_FADING) {
            self->reservedObject = 0;
        }
    }
    if (IsListEmpty(&self->world->pooledObjects) != 0 || self->reservedObject != 0) {
        SelectEarliestPooledObject(self);
        return 0;
    }
    object = (PooledObject*)self->world->pooledObjects.head;
    object->taker = self;
    object->desc->addToParent(object);
    object->desc->reparent(object, self->savedParent);
    SetColliderAnchors(object, 3, 0, 3, 0);
    object->desc03()->setPosition(object, &self->savedPos);
    object->desc03()->setRotation(object, &self->savedRot);
    object->desc03()->setVelocity(object, (Vec4*)&g_zeroVector);
    object->desc03()->setSpin(object, (Vec4*)&g_zeroVector);
    SetPooledObjectState(object, POOLED_STATE_HELD);
    self->heldObject = object;
    self->acquireTime = g_gameClock.time;
    return 1;
}

// Throws the held object: at the aimed item (HOLDER_AIMED_THROW_HEIGHT above it) when aiming at
// one that is still there (none left: no throw), else at Sly (throwHeight above him). The object
// faces the aim point and flies at its flightSpeed toward where the target will be when it gets
// there; the world listener and the holder's script (event 0xD, with the object) hear of it.
void ThrowHeldPooledObject(PooledHolder* self)
{
    Vec4 aimPoint;
    Vec4 toAim;
    Vec4 targetVelocity;
    Vec4 lead;
    Vec4 velocity;
    Mat3 facing;
    PooledObject* thrown;
    void* args[1];
    PlacedObject* target;
    f32 height;
    if (self->targetObject != 0 && ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget != 0) {
        if (IsObjectAttached(self->targetObject) == 0 || self->targetObject->state == POOLED_STATE_SETTLING || self->targetObject->state == POOLED_STATE_LANDED) {
            self->targetObject = 0;
            return;
        }
        height = HOLDER_AIMED_THROW_HEIGHT;
        target = self->targetObject;
    } else {
        target = (PlacedObject*)self->throwTarget;
        height = self->throwHeight;
    }
    thrown = (PooledObject*)self->heldObject;
    self->targetObject = 0;
    self->heldObject = 0;
    thrown->desc->reparent(thrown, 0);
    SetColliderAnchors(thrown, 0, 0, 0, 0);
    if (thrown->baseAttachment != 0) {
        void* attachment = thrown->baseAttachment;
        (*(AttachmentSlot2Fn**)attachment)[2](attachment, 7);
    }
    // Face the point above the target; the flight time at flightSpeed gives how far the target
    // moves meanwhile, and the object flies at that led point.
    aimPoint = target->worldPos;
    aimPoint.z += height;
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(thrown->worldPos));
    BuildBasisFromX(&toAim, &facing);
    thrown->desc02()->setRotation(thrown, &facing);
    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toAim)));
    thrown->flightTime = distance / thrown->flightSpeed;
    TransformDirectionBetweenFrames(target->root, 0, &target->root->velocity, &targetVelocity);
    Vu0::Q(lead) = Vu0::MulX(Vu0::Q(targetVelocity), Vu0::ScalarAt(thrown->flightTime));
    Vu0::Q(aimPoint) = Vu0::Add(Vu0::Q(aimPoint), Vu0::Q(lead));
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(thrown->worldPos));
    f32 ledDistance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toAim)));
    thrown->flightTime = ledDistance / thrown->flightSpeed;
    Vu0::Q(toAim) = Vu0::DivX(Vu0::Q(toAim), Vu0::Length(Vu0::Q(toAim)));
    Vu0::Q(velocity) = Vu0::MulX(Vu0::Q(toAim), Vu0::ScalarAt(thrown->flightSpeed));
    thrown->desc02()->setVelocity(thrown, &velocity);
    SetPooledObjectState(thrown, POOLED_STATE_THROWN);
    thrown->flightTarget = (Collider*)target;
    thrown->aimHeight = height;
    SendPointEventToWorldListener((Quad16*)&thrown->worldPos, thrown->throwEventValue);
    args[0] = &thrown;
    TriggerScriptEvent(self, HOLDER_THROW_EVENT_ID, 1, args);
}

// Frees an object for the holder (AcquirePooledObject), unless one is fading for it already: of
// the pooled objects resting on the catchers in g_partList, the one that came to rest first
// starts fading and is kept as reservedObject.
void SelectEarliestPooledObject(PooledHolder* self)
{
    ListFrame frame;
    if (self->reservedObject != 0) return;
    ListedCollisionPart* catcher = (ListedCollisionPart*)g_partList.head;
    PooledObject* earliest = 0;
    f32 earliestTime = 3.4028235e+38f; // FLT_MAX
    while (catcher != 0) {
        PooledObject* candidate = FindEarliestPooledChild(catcher);
        catcher = (ListedCollisionPart*)catcher->listLink.next;

        if (candidate != 0 && candidate->stateTime < earliestTime) { earliest = candidate; earliestTime = candidate->stateTime; }
    }
    if (earliest != 0) { SetPooledObjectState(earliest, POOLED_STATE_FADING); self->reservedObject = earliest; }
}

// The first item in range that is still attached and not resting on a catcher, or null.
PooledObject* FindFirstAttachedPooledObject(PooledHolder* self)
{
    for (s32 i = 0; i < self->collectedCount; ++i) {
        PooledObject* candidate = (PooledObject*)self->collected[i];
        if (IsObjectAttached(candidate) == 0) continue;
        if (candidate->state == POOLED_STATE_SETTLING) continue;
        if (candidate->state == POOLED_STATE_LANDED) continue;
        return candidate;
    }
    return 0;
}

// Adds an item's object id to the holder's list (PostLoadPooledHolder looks them up).
void AddPooledHolderItem(PooledHolder* self, s32 itemId)
{
    u32 count = (u32)self->itemIdCount;
    if (count < HOLDER_MAX_ITEMS) {
        self->itemIds[count] = itemId;
        self->itemIdCount = count + 1;
    }
}

// Forgets what is in range: the items and Sly.
void ResetCollectedItems(PooledHolder* self)
{
    self->collectedCount = 0;
    self->playerTouched = 0;
}

// Notes an object in the holder's range: Sly, or one of its own listed items.
void RecordCollectedItem(PooledHolder* self, void* object)
{
    if (IsObjectOfKind((BaseObject*)object, CLASS_PLAYER)) {
        self->playerTouched = 1;
        return;
    }
    if (!IsObjectOfKind((BaseObject*)object, CLASS_OBJECT_GATHERER)) {
        return;
    }
    s32 found = 0;
    for (s32 i = 0; i < self->itemCount; i++) {
        if (self->items[i] == object) {
            found = 1;
            break;
        }
    }
    if (found) {
        u32 count = self->collectedCount;
        if (count < HOLDER_MAX_ITEMS) {
            self->collected[count] = object;
            self->collectedCount = count + 1;
        }
    }
}

// Class 0x65 slot 0: sets up the placed object, sets its flag bit 32 (as SetArcSpecialObject does
// for an arc's object [inference: what it means is not known]) and has neither a camera anchor nor
// a played-slot index yet.
void InitStepSequence(StepSequence* self)
{
    InitPlacedObject(self);
    self->flags |= (u64)1 << 32;
    self->cameraAnchorId = -1;
    self->playedSlotIndex = -1;
}

// Class 0x65 slot 10: loads the placed object, then its steps.
void LoadStepSequence(StepSequence* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadSequenceSteps(self, stream, &self->stepCount, (SequenceStep**)&self->steps);
}

// Reads a step list from the stream: a count byte, then each step's type byte and the fields
// that type has (SequenceMessage names them).
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr)
{
    s32 i = 0;
    *outCount = ReadBufferedS8(stream);
    *outArr = (SequenceStep*)AllocateZeroedFrontMemory(*outCount * sizeof(SequenceMessage));
    for (i = 0; i < *outCount; i++) {
        SequenceMessage* step = &((SequenceMessage*)*outArr)[i];
        step->type = ReadBufferedS8(stream);
        switch (step->type) {
        case STEP_OPEN_KEY_RECORD:
        case STEP_MOVIE:
            ReadOptionalBufferedBlock(stream, (u8**)&step->f4.p);
            break;
        case STEP_LEFT_SPEAKER:
        case STEP_RIGHT_SPEAKER:
            // The speaker's id and its partner's.
            step->f4.i = ReadBufferedS16(stream);
            step->f8.i = ReadBufferedS16(stream);
            break;
        case STEP_LINE:
            step->f4.f = ReadBufferedFloat(stream);
            step->f8.f = ReadBufferedFloat(stream);
            step->waitsForKey = ReadBufferedU8(stream);
            step->waitKey = ReadBufferedU8(stream);
            step->speakerId = ReadBufferedS16(stream);
            step->animationId = ReadBufferedS16(stream);
            step->subjectId = ReadBufferedS16(stream);
            step->anchorId = ReadBufferedS16(stream);
            ReadBufferedString(stream, (u8**)&step->text);
            break;
        case STEP_SCRIPT_EVENT:
            // The event's payload.
            step->f4.i = ReadBufferedS16(stream);
            break;
        }
    }
}

// Class 0x65 slot 16: finds the word that records the sequence as played: the level's slot for
// playedSlotIndex (by default the sequence's id), else the sequence's own word.
void StartStepSequence(StepSequence* self)
{
    StartPlacedObject(self);
    if (self->playedSlotIndex == -1) {
        self->playedSlotIndex = self->id;
    }
    void* slot = GetIndexedTargetSlot(g_currentLevel, self->playedSlotIndex);
    self->playedSlot = slot;
    if (!slot) {
        self->playedSlot = self->ownPlayedSlot;
    }
}

void SetStepSequenceModeOne(StepSequence* self)
{
    self->mode = SEQUENCE_MODE_FREE;
}

void SetStepSequenceCameraMode(StepSequence* self)
{
    self->mode = SEQUENCE_MODE_BINOCUCOM;
}

// Reads whether the sequence has been played.
void ReadSequenceTarget(StepSequence* self, s32* value)
{
    *value = *(s32*)self->playedSlot;
}

// Records whether the sequence has been played.
void WriteSequenceTarget(StepSequence* self, s32 value)
{
    *(s32*)self->playedSlot = value;
}

// Moves the step sequence to a new state: first undoes what the old state set up, then sets up
// the new one, and stamps the time.
void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 previous = self->state;
    if (next == previous) {
        return;
    }
    switch (previous) {
    case SEQUENCE_STATE_HINT_SHOWN:
        // Give up the hint glyph.
        if (g_hintGlyphElement.owner == self) {
            g_hintGlyphElement.owner = 0;
        }
        break;
    case SEQUENCE_STATE_WAITING:
        // Give Sly his control back.
        if (self->mode != SEQUENCE_MODE_FREE) {
            g_controlBlockingElementCount = g_controlBlockingElementCount - 1;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        // Record it as played, stop the voice, tell the script (event 0x15) and give back the
        // camera, the pad's select flag, the clip and the volume.
        *(s32*)self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, SEQUENCE_ENDED_EVENT_ID, 0, 0);
        if (self->mode == SEQUENCE_MODE_BINOCUCOM) {
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        (void)PopStackValue(&g_camera->targetController);
        if ((self->waitFlags & STEP_WAIT_CLIP) != 0 && self->animationPlayer != 0) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == SEQUENCE_MODE_BINOCUCOM && self->dimsVolume != 0) {
            f32 factor = 1.0f;
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, factor);
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, factor);
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // The caption is gone: the Binocucom screen forgets the sequence and turns off.
        ((BinocucomScreenPacked*)&g_binocucomScreen)->sequence = 0;
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_OFF);
        break;
    }
    switch (next) {
    case SEQUENCE_STATE_HINT_SHOWN:
        // Take the hint glyph from the sequence that shows it.
        if (g_hintGlyphElement.owner != 0) {
            SetStepSequenceState(g_hintGlyphElement.owner, SEQUENCE_STATE_IDLE);
        }
        g_hintGlyphElement.owner = self;
        self->state = next;
        break;
    case SEQUENCE_STATE_WAITING:
        // Hold Sly's control.
        if (self->mode != SEQUENCE_MODE_FREE) {
            g_controlBlockingElementCount = g_controlBlockingElementCount + 1;
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_RUNNING:
        // From before the first step. On the Binocucom: its camera controller, the pad's select
        // flag, no subject yet and the volume dipped; otherwise the target camera, anchored on
        // cameraAnchorId in SEQUENCE_MODE_NORMAL.
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == SEQUENCE_MODE_BINOCUCOM) {
            PushStackValue(&g_camera->targetController, 4);
            PushCameraController(g_camera, 6, &g_camera->targetController, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetBinocucomSubject(&g_binocucomScreen, 0);
            if (self->dimsVolume != 0) {
                f32 factor = SEQUENCE_DIMMED_VOLUME;
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, factor);
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, factor);
            }
        } else {
            PushStackValue(&g_camera->targetController, 3);
            if (self->mode == SEQUENCE_MODE_NORMAL) {
                if (self->cameraAnchorId != -1) {
                    g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
                } else {
                    g_camera->targetController.anchorObject = 0;
                }
            }
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_CLOSING:
        // Clear both portrait arcs.
        SetArcTarget(&g_leftArcElement, 0);
        SetArcSpecialObject(&g_leftArcElement, 0);
        SetArcTarget(&g_rightArcElement, 0);
        SetArcSpecialObject(&g_rightArcElement, 0);
        self->state = next;
        break;
    default:
        self->state = next;
        break;
    }
    self->stateTime = g_gameClock.time;
}

// Class 0x65 slot 17, every frame: moves the sequence through its states by what Sly (the active
// switched collider) allows, then runs its steps while it is running. A caption on screen, a
// locked voice or a fade-out sends a waiting or hinting sequence back to idle.
void UpdateStepSequence(StepSequence* self, f32 dt)
{
    s32 interact[2]; // what Sly allows: [0] showing the hint, [1] starting it
    s32 nextState;
    SwitchedCollider* host;

    UpdatePlacedObject(self, dt);
    if (!(g_timerCaption.state < 2 && g_timerCaption.pressed == 0 && IsStreamVoiceLocked() == 0 && g_screenFadeMode != SCREEN_FADE_MODE_FADING_OUT)) {
        s32 state = self->state;
        switch (state) {
        case SEQUENCE_STATE_WAITING:
        case SEQUENCE_STATE_HINT_SHOWN:
        case SEQUENCE_STATE_HINT_HIDDEN:
            SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
            return;
        }
    }
    // Nothing while the base camera controller is on top; without Sly it may start.
    FillMemory(interact, 0, 8);
    host = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (IsTopCameraController(&g_camera->baseController) != 0) {
        interact[1] = 0;
        interact[0] = 0;
    } else if (host != 0) {
        host->desc05()->getInteractFlags(host, self, interact);
    } else {
        interact[1] = 1;
    }
    nextState = self->state;
    switch (nextState) {
    case SEQUENCE_STATE_IDLE:
        // Start a pending run when allowed.
        if (self->startPending != 0) {
            if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE && interact[1] != 0) {
                self->startPending = 0;
                ChooseStepSequenceState(self);
                nextState = self->state;
            }
        }
        break;
    // The hint glyph shown or hidden as Sly allows; both time out. The gotos share retail's one
    // timeout block: an inline timeout test in each arm, and one merged case testing the state,
    // both change the jump table.
    case SEQUENCE_STATE_HINT_SHOWN:
        if (interact[0] == 0) {
            nextState = SEQUENCE_STATE_HINT_HIDDEN;
            break;
        }
        goto timeout;
    case SEQUENCE_STATE_HINT_HIDDEN:
        if (interact[0] != 0) {
            nextState = SEQUENCE_STATE_HINT_SHOWN;
            break;
        }
        goto timeout;
    case SEQUENCE_STATE_WAITING:
        // Show the text once no other sequence runs (skipping a running one that allows it);
        // time out while Sly does not allow it.
        if (interact[1] != 0) {
            StepSequence* active = g_activeStepSequence;
            if (active == 0) {
                ShowStepSequenceText(self, host);
                nextState = self->state;
            } else if (active != self) {
                if (active->otherSkipBlocked == 0 && active->state == SEQUENCE_STATE_RUNNING) {
                    SkipRemainingSteps(active);
                }
            }
            break;
        }
    timeout:
        if (g_gameClock.time - self->stateTime >= SEQUENCE_WAIT_TIMEOUT) nextState = SEQUENCE_STATE_IDLE;
        break;
    case SEQUENCE_STATE_RUNNING:
        // Past the last step, or on a fade-out, the Binocucom screen is popped (which closes it).
        if (self->mode != SEQUENCE_MODE_BINOCUCOM) {
            if (!(self->stepIndex < self->stepCount) || g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT) {
                PopStackElement(&g_elementStack);
                nextState = self->state;
            }
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // Idle once the captions are gone.
        if (D_00270B30 == 0) {
            if (D_002717A8 == 0) nextState = SEQUENCE_STATE_IDLE;
        }
        break;
    }
    SetStepSequenceState(self, nextState);
    switch (self->state) {
    case SEQUENCE_STATE_IDLE:
    case SEQUENCE_STATE_WAITING:
    case SEQUENCE_STATE_STOPPED:
    case SEQUENCE_STATE_CLOSING:
    case SEQUENCE_STATE_HINT_SHOWN:
    case SEQUENCE_STATE_HINT_HIDDEN:
        break;
    case SEQUENCE_STATE_RUNNING:
        RunStepSequence(self);
        break;
    }
}

// StepSequence::waitKey: 0 to 8 index the button tables (g_stepWaitButtonMasks and the glyphs
// g_stepWaitButtonGlyphs); the others are conditions.
enum StepWaitKey {
    STEP_KEY_LEFT_STICK = 9,    // the left stick pushed past STEP_KEY_STICK_THRESHOLD
    STEP_KEY_RIGHT_STICK = 10,  // the right stick
    STEP_KEY_STICK_X = 11,      // the left stick sideways
    STEP_KEY_STICK_Y = 12,      // the left stick forward or back
    STEP_KEY_DOUBLE_JUMP = 13,  // Sly double-jumping
    STEP_KEY_VAULT_OPENED = 14  // the level's vault opened
};
#define STEP_KEY_STICK_THRESHOLD 0.8f

// The script event a STEP_SCRIPT_EVENT step triggers (with one argument, its payload's address).
#define STEP_SCRIPT_EVENT_ID 0x10
// A speaker's id search: the nearest group level, unattached objects included.
#define SPEAKER_SEARCH (OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST)
// The id of a speaker's own talking animation, among its group's objects.
#define SPEAKER_TALK_ANIMATION_ID 0x54A
// The state a speaker's state walker is sent to when it takes a portrait [inference: its talk pose].
#define SPEAKER_PORTRAIT_STATE 0x34C
// The caption colour when no speaker talks (grey, RGBA 0x80 each), and the typing speed without
// a duration, in characters per second.
#define CAPTION_DEFAULT_COLOR 0x80808080
#define CAPTION_DEFAULT_CHARS_PER_SECOND 15.0f
// Characters added to a caption's length so that its typing ends a little before its duration.
#define CAPTION_TYPING_SLACK 10

// Where a step's speakers and subjects are searched: under the sequence's root, else itself.
static inline void* StepSearchScope(StepSequence* self)
{
    return self->root ? self->root : self;
}

// Starts one step of a step sequence (a scripted run that shows portraits and captions, plays
// voice lines and clips and starts movies), by the step's type; RunStepSequence calls it as the
// previous step's waits end. self->waitFlags collects what the step must wait for
// (TestStepWaitConditions clears each as it ends).
//  STEP_OPEN_KEY_RECORD: opens the key record in f4 (a voice line) and waits for it to start.
//  STEP_LEFT_SPEAKER, STEP_RIGHT_SPEAKER: look up the speaker (id f4) and a partner (id f8;
//     -1 means none), send the speaker's state walker to its portrait state, make them the target
//     and the special object of the left or right portrait arc and wait for the arc to show it.
//  STEP_LINE: fades in the arc of the stored speaker the message names and the other out; plays
//     the message's animation (waited for) or else the speaker's own talking animation; types the
//     text in the Binocucom screen in the speaker's colour, at a speed that ends it with the
//     clip (or the duration f8; 15 chars/s without one); zooms to f4 percent (f4 >= 0); waits
//     until f8 seconds from now (f8 >= 0); sets the Binocucom subject and the camera's anchor
//     (the message's, else the sequence's default, else none); waits for a key if asked, and
//     always for the voice.
//  STEP_SCRIPT_EVENT: triggers the step script event with the payload at f4;
//  STEP_SHOW_COUNTER, STEP_HIDE_COUNTER: show and hide the world's counted screen element;
//  STEP_MOVIE: queues the movie f4 on the movie player.
void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg)
{
    IdLinkedObject* speaker;
    IdLinkedObject* partner;
    s32 animationId;
    BaseObject* animation;
    f32 duration;
    s8* caption;
    switch (msg->type) {
    case STEP_OPEN_KEY_RECORD:
        OpenKeyRecord(msg->f4.key);
        self->waitFlags |= STEP_WAIT_VOICE_PENDING;
        break;
    case STEP_LEFT_SPEAKER:
    case STEP_RIGHT_SPEAKER:
        if (msg->f4.i != -1) {
            speaker = (IdLinkedObject*)FindFirstObjectById(self->world, SPEAKER_SEARCH, msg->f4.i, StepSearchScope(self));
        } else {
            speaker = 0;
        }
        if (msg->f8.i != -1) {
            partner = (IdLinkedObject*)FindFirstObjectById(self->world, SPEAKER_SEARCH, msg->f8.i, StepSearchScope(self));
        } else {
            partner = 0;
        }
        if (speaker && speaker->link) {
            SetStateWalkerTarget(speaker->link, SPEAKER_PORTRAIT_STATE);
        }
        switch (msg->type) {
        case STEP_LEFT_SPEAKER:
            SetArcTarget(&g_leftArcElement, speaker);
            SetArcSpecialObject(&g_leftArcElement, partner);
            self->leftSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= STEP_WAIT_LEFT_PORTRAIT;
            }
            break;
        case STEP_RIGHT_SPEAKER:
            SetArcTarget(&g_rightArcElement, speaker);
            SetArcSpecialObject(&g_rightArcElement, partner);
            self->rightSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= STEP_WAIT_RIGHT_PORTRAIT;
            }
            break;
        }
        break;
    case STEP_LINE:
        // The speaker's portrait comes to the front.
        if (self->leftSpeaker && MatchesObjectId(self->leftSpeaker, msg->speakerId)) {
            speaker = self->leftSpeaker;
            SetArcFade(&g_leftArcElement, 1);
            SetArcFade(&g_rightArcElement, 0);
        } else if (self->rightSpeaker && MatchesObjectId(self->rightSpeaker, msg->speakerId)) {
            speaker = self->rightSpeaker;
            SetArcFade(&g_rightArcElement, 1);
            SetArcFade(&g_leftArcElement, 0);
        } else {
            speaker = 0;
        }
        // Its clip: the message's own animation (waited for), else the speaker's talking one.
        animationId = msg->animationId;
        animation = 0;
        if (animationId != -1) {
            animation = FindFirstObjectById(self->world, OBJECT_SEARCH_CHILDREN, animationId, self);
            self->waitFlags |= STEP_WAIT_CLIP;
        } else {
            if (speaker) {
                animation = FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP, SPEAKER_TALK_ANIMATION_ID, speaker);
            }
        }
        if (animation) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, (BaseObject*)speaker, 0.0f, 1.0f, 1, &self->animationPlayer);
            AddAnimationPlayerRecordCallback(self->animationPlayer, (PlacedObject**)self);
        }
        // The caption, typed in the speaker's colour so that it ends with the clip or the duration.
        caption = msg->text;
        if (caption && *caption) {
            g_binocucomScreen.vt->setText(&g_binocucomScreen, (const char*)caption);
            if (speaker) {
                *(Rgba4*)&g_binocucomScreen.textColor = speaker->colorBytes;
            } else {
                g_binocucomScreen.textColor = CAPTION_DEFAULT_COLOR;
            }
            if (self->animationPlayer) {
                if (msg->animationId == -1) {
                    duration = msg->f8.f;
                } else {
                    duration = self->animationPlayer->anim->length;
                }
            } else {
                duration = msg->f8.f;
            }
            // A pointer to the screen in each branch: one shared pointer, or none, makes GCC keep
            // the screen's address in another register than retail.
            if (0.0f < duration) {
                BinocucomScreen* captionBox = &g_binocucomScreen;
                captionBox->charsPerSecond = (f32)(GetStringLength((const char*)msg->text) + CAPTION_TYPING_SLACK) / duration;
            } else {
                BinocucomScreen* captionBox = &g_binocucomScreen;
                captionBox->charsPerSecond = CAPTION_DEFAULT_CHARS_PER_SECOND;
            }
            self->waitFlags |= STEP_WAIT_TEXT;
        }
        // The zoom (f4 percent) and the time limit (f8 seconds), when given.
        if (msg->f4.f >= 0.0f) {
            SetBinocucomTargetZoomPercent(&g_binocucomScreen, msg->f4.f + 1.0f);
            self->waitFlags |= STEP_WAIT_ZOOM;
        }
        if (msg->f8.f >= 0.0f) {
            self->waitFlags |= STEP_WAIT_DEADLINE;
            self->waitDeadline = g_gameClock.time + msg->f8.f;
        }
        // What the Binocucom looks at, and what the camera is anchored to.
        if (msg->subjectId != -1) {
            BaseObject* subject = FindFirstObjectById(self->world, SPEAKER_SEARCH, msg->subjectId, StepSearchScope(self));
            SetBinocucomSubject(&g_binocucomScreen, subject);
        }
        if (msg->anchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, msg->anchorId, 0);
        } else if (self->cameraAnchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
        } else {
            g_camera->targetController.anchorObject = 0;
        }
        if (msg->waitsForKey) {
            self->waitFlags |= STEP_WAIT_KEY;
            self->waitKey = msg->waitKey;
        }
        self->waitFlags |= STEP_WAIT_VOICE;
        break;
    case STEP_SCRIPT_EVENT: {
        void* payload = &msg->f4;
        TriggerScriptEvent(self, STEP_SCRIPT_EVENT_ID, 1, &payload);
        break;
    }
    case STEP_SHOW_COUNTER:
        ShowCountedScreenElement(self->world);
        break;
    case STEP_HIDE_COUNTER:
        HideCountedScreenElement(self->world);
        break;
    case STEP_MOVIE:
        QueueMovie(&g_moviePlayer, msg->f4.p);
        break;
    }
}

// The notification an animation player sends when it is stopped (ANIM_NOTICE_STOPPED in
// placed_object.cpp; StopAnimationPlayer sends it with the player).
#define ANIMATION_PLAYER_STOPPED 6

// Slot 13 of class 0x65: passes the notification on and forgets the line's animation player when
// that player reports it has stopped.
void HandleStepSequenceNotification(StepSequence* self, s32 kind, void* value)
{
    HandlePlacedObjectNotification(self, kind, value);
    if (kind == ANIMATION_PLAYER_STOPPED && value == self->animationPlayer)
        self->animationPlayer = 0;
}

// The arc phase in which a portrait is fully shown (HeldItemSparkle::phase).
#define ARC_PHASE_FULL 1
// The g_padRouting bit that lets the player's controls read the pad [inference: the bit the
// player's own readers test].
#define PAD_ROUTE_PLAYER 4

// The step after the current one, or none at the last.
static inline SequenceStep* NextStep(StepSequence* self)
{
    return self->stepIndex < self->stepCount - 1 ? &((SequenceStep*)self->steps)[self->stepIndex + 1] : 0;
}

// Tests what the current step still waits for (StepWaitFlag bits of waitFlags), clearing each
// condition that is over, and returns whether any is left; RunStepSequence calls it every frame.
// A portrait wait alone is dropped when the next step brings the other portrait (both arcs then
// open together). The key wait counts only once everything else is over, and shows the key's
// button glyph in the Binocucom screen meanwhile.
s32 TestStepWaitConditions(StepSequence* self)
{
    // The masks are unsigned (~(u32)): retail clears the bits with a 32-bit mask built by
    // lui/ori, which a signed ~ (li -3) does not give.
    s32 flags = self->waitFlags;
    if (flags & STEP_WAIT_LEFT_PORTRAIT) {
        SequenceStep* nextStep = NextStep(self);
        if (nextStep != 0 && nextStep->type == STEP_RIGHT_SPEAKER) {
            if (flags == STEP_WAIT_LEFT_PORTRAIT) return 0;
        }
        if (g_leftArcElement.target == self->leftSpeaker && g_leftArcElement.phase == ARC_PHASE_FULL) flags &= ~(u32)STEP_WAIT_LEFT_PORTRAIT;
    }
    if (flags & STEP_WAIT_RIGHT_PORTRAIT) {
        SequenceStep* nextStep = NextStep(self);
        if (nextStep != 0 && nextStep->type == STEP_LEFT_SPEAKER && flags == STEP_WAIT_RIGHT_PORTRAIT) return 0;
        if (g_rightArcElement.target == self->rightSpeaker && g_rightArcElement.phase == ARC_PHASE_FULL) flags &= ~(u32)STEP_WAIT_RIGHT_PORTRAIT;
    }
    if (flags & STEP_WAIT_VOICE_PENDING) {
        if (CheckStreamVoicePending() == 0) flags &= ~(u32)STEP_WAIT_VOICE_PENDING;
    }
    if (flags & STEP_WAIT_VOICE) {
        if (HasStreamVoice() == 0) flags &= ~(u32)STEP_WAIT_VOICE;
    }
    if (flags & STEP_WAIT_CLIP) {
        if (self->animationPlayer == 0) flags &= ~(u32)STEP_WAIT_CLIP;
    }
    if (flags & STEP_WAIT_TEXT) {
        if (IsBinocucomTextTyped(&g_binocucomScreen) != 0) flags &= ~(u32)STEP_WAIT_TEXT;
    }
    if (flags & STEP_WAIT_ZOOM) {
        if (g_camera->targetController.zoomFraction == g_binocucomScreen.targetZoom) flags &= ~(u32)STEP_WAIT_ZOOM;
    }
    if (flags & STEP_WAIT_DEADLINE) {
        if (self->waitDeadline <= g_gameClock.time) flags &= ~(u32)STEP_WAIT_DEADLINE;
    }
    // The key wait, once it is all that is left.
    g_binocucomScreen.buttonGlyph = 0;
    if (flags == STEP_WAIT_KEY) {
        s32 done;
        PadRecord* pad = (g_padRouting & PAD_ROUTE_PLAYER) ? &g_padRecord : &g_blankPadRecord;
        s32 key = self->waitKey;
        done = 0;
        switch (key) {
        case STEP_KEY_LEFT_STICK:
            if (STEP_KEY_STICK_THRESHOLD < pad->stickMagnitude) done = 1;
            break;
        case STEP_KEY_RIGHT_STICK:
            if (STEP_KEY_STICK_THRESHOLD < pad->secondStickMagnitude) done = 1;
            break;
        case STEP_KEY_STICK_X:
            if (STEP_KEY_STICK_THRESHOLD < __builtin_fabsf(pad->stickX)) done = 1;
            break;
        case STEP_KEY_STICK_Y:
            if (STEP_KEY_STICK_THRESHOLD < __builtin_fabsf(pad->stickY)) done = 1;
            break;
        case STEP_KEY_DOUBLE_JUMP:
            if (g_player != 0 && g_player->state == PLAYER_STATE_AIR) done = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
            break;
        case STEP_KEY_VAULT_OPENED:
        {
            // The vault bit read through a local of its own, unsigned: read in place, or signed,
            // GCC builds the test differently.
            LevelRecord* level = g_currentLevel;
            u32 vaultBit = level->bits & LEVEL_FLAG_VAULT;
            done = vaultBit != 0;
        }
            break;
        default:
            done = (pad->flags & g_stepWaitButtonMasks[key]) != 0;
            break;
        }
        if (done != 0) {
            flags = 0;
        } else {
            g_binocucomScreen.buttonGlyph = g_stepWaitButtonGlyphs[key];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}

// Ends the sequence early (the player skipped it): plays the lasting effects of every step not yet
// started (its script events and the counted screen element shown or hidden), leaving out the
// portraits, lines, voices and movies, and takes the Binocucom screen off the element stack in
// its Binocucom mode. Does nothing once the sequence is closing.
void SkipRemainingSteps(StepSequence* self)
{
    if (self->state != SEQUENCE_STATE_CLOSING) {
        if (self->stepIndex < self->stepCount) {
            for (self->stepIndex++; self->stepIndex < self->stepCount; self->stepIndex++) {
                SequenceStep* step = &((SequenceStep*)self->steps)[self->stepIndex];
                switch (step->type) {
                // The steps without a lasting effect have their own cases: without them the
                // jump table (and the code) is not retail's.
                case STEP_OPEN_KEY_RECORD: case STEP_LEFT_SPEAKER: case STEP_RIGHT_SPEAKER: case STEP_LINE: case STEP_MOVIE:
                    break;
                case STEP_SCRIPT_EVENT: {
                    s32* payload = &step->w4;
                    TriggerScriptEvent(self, STEP_SCRIPT_EVENT_ID, 1, &payload);
                    break;
                }
                case STEP_SHOW_COUNTER:
                    ShowCountedScreenElement(self->world);
                    break;
                case STEP_HIDE_COUNTER:
                    HideCountedScreenElement(self->world);
                    break;
                }
            }
        }
        if (self->mode == SEQUENCE_MODE_BINOCUCOM)
            PopStackElement(&g_elementStack);
    }
}

// Plays the sequence while it is running (UpdateStepSequence, every frame): as long as the
// current step's waits are over, stops its clip and starts the next step; past the last step,
// ends the sequence (SkipRemainingSteps then has nothing left to play).
void RunStepSequence(StepSequence* self)
{
    s32 index;

    if (self->stepIndex < self->stepCount) {
        for (;;) {
            if (TestStepWaitConditions(self) != 0) {
                return;
            }
            if (self->animationPlayer != 0) {
                StopAnimationPlayer(self->animationPlayer);
                self->animationPlayer = 0;
            }
            index = self->stepIndex + 1;
            self->stepIndex = index;
            if (!(index < self->stepCount)) {
                break;
            }
            HandleStepSequenceMessage(self, (SequenceMessage*)&((SequenceStep*)self->steps)[index]);
        }
        SkipRemainingSteps(self);
    }
}

// Opens the sequence's text box when SetStepSequenceState starts it running: the given host
// object takes the sequence (its receiveNode method) if there is one, else the Binocucom screen
// is given the sequence and pushed on the element stack.
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host)
{
    if (host != 0) {
        host->desc05()->receiveNode(host, sequence);
    } else {
        g_binocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

// Triggers a step sequence (scripts, gatherers and touched objects call it): not while the sprint
// timer caption is up or pressed, a voice is locked, the screen fades out or it already runs.
// A sequence not played yet starts waiting; one already played (its own slot, or one of its extra
// target slots, set) only shows its hint glyph, and a Binocucom one keeps its state.
void ChooseStepSequenceState(StepSequence* self)
{
    SprintCaption* timer = &g_timerCaption;
    if (timer->state >= 2 || timer->pressed != 0)
        return;
    if (IsStreamVoiceLocked() != 0)
        return;
    if (g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT)
        return;
    if (self == g_activeStepSequence)
        return;
    s32 state = SEQUENCE_STATE_WAITING;
    if (*(s32*)self->playedSlot != 0) {
        state = (self->mode == SEQUENCE_MODE_BINOCUCOM) ? self->state : SEQUENCE_STATE_HINT_SHOWN;
    } else {
        s32 count = self->extraTargetCount;
        if (count > 0) {
            for (s32 i = 0; i < count; i++) {
                if (*(s32*)self->extraTargets[i] != 0) {
                    state = SEQUENCE_STATE_HINT_SHOWN;
                    break;
                }
            }
        }
    }
    SetStepSequenceState(self, state);
}

// Puts the sequence back to idle (a script function), unless it is waiting or running.
void ResetStepSequence(StepSequence* self)
{
    if (self->state != SEQUENCE_STATE_WAITING && self->state != SEQUENCE_STATE_RUNNING) {
        SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
    }
}

// A script function: adds the target slot `kind` of level `key` to the slots that count the
// sequence as played (ChooseStepSequenceState), at most four.
void AddSequenceExtraTarget(StepSequence* self, s32 key, u32 kind)
{
    if ((u32)self->extraTargetCount >= sizeof(self->extraTargets) / sizeof(self->extraTargets[0])) return;
    void* level = GetLevelRecord(key);
    if (!level) return;
    void* slot = GetIndexedTargetSlot(level, kind);
    if (!slot) return;
    u32 count = self->extraTargetCount;
    self->extraTargets[count] = slot;
    self->extraTargetCount = count + 1;
}

// The game's single assist controller.
void* GetAssistController(void)
{
    return &g_assistController;
}

// Zeroes the controller's 0x24 bytes.
void ClearAssistController(void* controller)
{
    FillMemory(controller, 0, sizeof(AssistController));
}

// The episodes and the level number whose assist level is not carried over between visits
// (g_assistTuningNoCarryOver): the prologue, the last episode and each episode's hub [inference:
// level 1 of an episode is its hub].
#define EPISODE_PROLOGUE 0
#define EPISODE_LAST 5
#define LEVEL_INDEX_HUB 1

// Resets the assist controller for a new level (ApplyLevelEntryAssist's caller, on loading a
// level): the coin ranges to their defaults, the tuning by the level (no carry-over in the
// prologue, the last episode and the hubs, none once the treasure key is found, else the normal
// one), the assist level clamped to it, and the countdowns to the next bonus drop (by the assist
// level) and the next extra life (by the extra-life meter).
void ResetAssistForLevel(AssistController* self)
{
    self->bonusCoinsMin = 4;
    self->bonusCoinsMax = 6;
    self->coinsMin = 1;
    self->coinsMax = 3;
    GameProgress* progress = g_saveData;
    // The tuning for this level.
    if (progress->episodeIndex == EPISODE_PROLOGUE || progress->episodeIndex == EPISODE_LAST || progress->levelIndex == LEVEL_INDEX_HUB) self->tuning = &g_assistTuningNoCarryOver;
    else if (!(g_currentLevel->flags & LEVEL_FLAG_KEY)) self->tuning = g_assistTuningNormal;
    else self->tuning = &g_assistTuningKeyFound;
    SetAssistLevel(self, g_currentLevel->assistLevel);
    // Drops until the next coin bonus: a random count between bounds that move with the assist
    // level.
    s32 intervalMin = AssistLerp::Get(self->tuning->bonusIntervalMinAtZero, self->tuning->bonusIntervalMinAtFull);
    s32 intervalMax = AssistLerp::Get(self->tuning->bonusIntervalMaxAtZero, self->tuning->bonusIntervalMaxAtFull);
    s32 drops = RandomIntInRange(intervalMin, intervalMax);
    s32 i = 0;
    ThresholdRange* interval = 0;
    self->dropsUntilBonus = drops;
    // Drops until the next extra life: from the first interval the extra-life meter reaches (the
    // intervals go from the highest threshold down). Written out in this order: as a helper, or
    // with the store of dropsUntilBonus after it, GCC schedules it otherwise.
    for (; i < self->tuning->lifeIntervalCount; i++) {
        interval = &self->tuning->lifeIntervals[i];
        if (interval->threshold <= g_currentLevel->extraLifeMeter) break;
    }
    self->dropsUntilLife = RandomIntInRange(interval->low, interval->high);
    self->mercyCharmsGiven = 0;
}

// On entering a level (after ResetAssistForLevel): when it is the level just played being
// reloaded (WORLD_LOAD_FLAG_SAME_LEVEL), tops Sly's lucky charms up to what his assist level has
// earned (mercyCharms1 from mercyCharmLevel1, mercyCharms2 from mercyCharmLevel2); on a fresh entry
// clamps the assist level to the tuning's entry range. Then removes the lucky charm pickups.
void ApplyLevelEntryAssist(AssistController* self)
{
    if (g_worldLoadFlags & WORLD_LOAD_FLAG_SAME_LEVEL) {
        if (self->tuning->mercyCharmLevel1 <= g_currentLevel->assistLevel && g_currentLevel->assistLevel < self->tuning->mercyCharmLevel2) {
            if (g_saveData->luckyCharms < self->tuning->mercyCharms1) {
                SetLuckyCharms(self->tuning->mercyCharms1);
                self->mercyCharmsGiven = 1;
            }
        } else if (self->tuning->mercyCharmLevel2 <= g_currentLevel->assistLevel) {
            if (g_saveData->luckyCharms < self->tuning->mercyCharms2) {
                SetLuckyCharms(self->tuning->mercyCharms2);
                self->mercyCharmsGiven = 1;
            }
        }
    } else {
        f32 level = ClampToRange((ValueRange*)self->tuning->entryLevelRange, g_currentLevel->assistLevel);
        SetAssistLevel(self, level);
    }
    RemoveLuckyCharmPickups(g_currentWorld);
}

// The assist controller's load notification: nothing to do.
void NotifyAssistControllerLoaded(void* self)
{
}

// A failure (a life lost, a race or minigame lost; amount 1 or less for a minigame done in part):
// raises the assist level by amount times the tuning's failure step, and the extra-life meter by
// amount times a step that grows with few lives left or after a game over, clamped to 0..1.
void RaiseAssistForFailure(AssistController* self, f32 amount)
{
    f32 level = g_currentLevel->assistLevel + amount * self->tuning->failureStep;
    SetAssistLevel(self, level);
    s32 lives = g_saveData->lives;
    f32 lifeStep;
    if (lives < 0) {
        lifeStep = self->tuning->lifeMeterStepGameOver;
    } else {
        lifeStep = self->tuning->lifeMeterStep;
        if (lives <= self->tuning->lowLives) {
            lifeStep += self->tuning->lifeMeterStepLowLives;
        }
    }
    f32 meter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + amount * lifeStep);
    g_currentLevel->extraLifeMeter = meter;
}

// Whether the checkpoint with this ordinal is marked as reached in the level's record.
static inline s32 IsProgressMarked(LevelRecord* level, s32 ordinal)
{
    return level->progressMarks[ordinal / 8] & (1 << (ordinal & 7));
}

// Progress (a checkpoint, or a boss phase hit): changes the assist level by the tuning's step for
// a checkpoint reached for the first time (newProgressStep) or again (repeatProgressStep; no
// checkpoint counts as new), then marks the checkpoint as reached.
void LowerAssistForProgress(AssistController* self, FlaggedObject* checkpoint)
{
    f32 step;
    if (checkpoint != 0 && IsProgressMarked(g_currentLevel, checkpoint->ordinal)) {
        step = self->tuning->repeatProgressStep;
    } else {
        step = self->tuning->newProgressStep;
    }
    SetAssistLevel(self, g_currentLevel->assistLevel + step);
    if (checkpoint != 0) {
        LevelRecord* level = g_currentLevel;
        s32 ordinal = checkpoint->ordinal;
        if (IsProgressMarked(level, ordinal)) return;
        level->progressMarks[ordinal / 8] |= 1 << (ordinal & 7);
        level->progressMarkCount++;
    }
}

// Success (the treasure key, a race or a pair job won): the assist level and the extra-life meter
// back to 0, and the progress marks cleared.
void ResetAssist(AssistController* self)
{
    SetAssistLevel(self, 0.0f);
    LevelRecord* level = g_currentLevel;
    level->extraLifeMeter = 0.0f;
    level->progressMarkCount = 0;
    FillMemory(level->progressMarks, 0, 1);
}

// What a defeated guard or a broken object drops at a point (while the world's coins are enabled):
// n coins for n above 0, nothing for 0, and for COIN_DROP_ASSISTED an extra life when its
// countdown has run out and the extra-life meter allows (which costs the meter), else a bonus of
// 4 to 6 coins when its countdown has run out, else 1 to 3. Unless keepCountdowns is set the drop
// counts down both countdowns and wears the meter down a little.
void DropRewardPickups(AssistController* self, void* point, s32 n, s32 keepCountdowns)
{
    s32 dropLife = 0;
    if (g_currentWorld->coinsEnabled != 0 && n != COIN_DROP_NONE) {
        if (!keepCountdowns) {
            self->dropsUntilLife--;
            self->dropsUntilBonus--;
        }
        if (n > 0) {
            ScatterPickups(g_currentWorld, PICKUP_CLASS_COIN, (Vec4*)point, n, 0);
        } else {
            // An extra life is due: spend the meter on it and draw the next countdown.
            if (self->dropsUntilLife < 0) {
                if (g_currentLevel->extraLifeMeter != 0.0f) {
                    dropLife = 1;
                    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + self->tuning->lifeMeterCostPerLife);
                }
                s32 i = 0;
                ThresholdRange* interval = 0;
                while (i < self->tuning->lifeIntervalCount) {
                    interval = &self->tuning->lifeIntervals[i];
                    if (g_currentLevel->extraLifeMeter >= interval->threshold) break;
                    i++;
                }
                self->dropsUntilLife = RandomIntInRange(interval->low, interval->high);
            }
            // A fuller meter shortens the countdown to the next life (to a draw from the first
            // interval it reaches, the last one left out).
            if (!keepCountdowns) {
                // The interval is indexed in place each time: through a pointer local GCC
                // schedules the loop otherwise.
                for (s32 i = 0; i < self->tuning->lifeIntervalCount - 1; i++) {
                    if (self->tuning->lifeIntervals[i].threshold <= g_currentLevel->extraLifeMeter) {
                        s32 drops = RandomIntInRange(self->tuning->lifeIntervals[i].low, self->tuning->lifeIntervals[i].high);
                        self->dropsUntilLife = (self->dropsUntilLife < drops) ? self->dropsUntilLife : drops;
                        break;
                    }
                }
            }
            // Drop the life, else the bonus coins (and draw the next bonus countdown), else a
            // few coins.
            if (dropLife) {
                ScatterPickups(g_currentWorld, PICKUP_CLASS_EXTRA_LIFE, (Vec4*)point, 1, 0);
            } else {
                s32 minCoins, maxCoins;
                if (self->dropsUntilBonus < 0) {
                    minCoins = self->bonusCoinsMin;
                    maxCoins = self->bonusCoinsMax;
                    s32 intervalMin = AssistLerp::Get(self->tuning->bonusIntervalMinAtZero, self->tuning->bonusIntervalMinAtFull);
                    s32 intervalMax = AssistLerp::Get(self->tuning->bonusIntervalMaxAtZero, self->tuning->bonusIntervalMaxAtFull);
                    self->dropsUntilBonus = RandomIntInRange(intervalMin, intervalMax);
                } else {
                    minCoins = self->coinsMin;
                    maxCoins = self->coinsMax;
                }
                n = RandomIntInRange(minCoins, maxCoins);
                if (n) ScatterPickups(g_currentWorld, PICKUP_CLASS_COIN, (Vec4*)point, n, 0);
            }
        }
    }
    if (!keepCountdowns) {
        g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + self->tuning->lifeMeterDecayPerDrop);
    }
}

// Stores the level's assist level, clamped to the tuning's bounds (its first two words, levelMin
// and levelMax).
void SetAssistLevel(AssistController* self, f32 level)
{
    f32 value = ClampToRange((ValueRange*)self->tuning, level);
    g_currentLevel->assistLevel = value;
}

// Sets where in an item the list's links sit.
void SetListLinkOffset(ObjectList* self, s32 offset)
{
    self->offset = offset;
}

// Empties the list (head and tail cleared).
void ClearList(ObjectList* self)
{
    self->tail = 0;
    self->head = 0;
}

// Clears an item's next and previous links.
void ClearListLinks(ListLink* links)
{
    links->prev = 0;
    links->next = 0;
}

// An item's links in the list.
ListLink* GetListLinks(ObjectList* list, void* item)
{
    return (ListLink*)((u8*)item + list->offset);
}

// Puts item at the tail of the list.
void AppendToList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    if (self->tail == 0) {
        self->head = item;
    } else {
        ListLink* oldTail = GetListLinks(self, self->tail);
        slot->prev = self->tail;
        oldTail->next = item;
    }
    self->tail = item;
}

// Puts item at the head of the list.
void PrependToList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    if (self->head == 0) {
        self->tail = item;
        self->head = item;
        return;
    }
    ListLink* oldHead = GetListLinks(self, self->head);
    slot->next = self->head;
    oldHead->prev = item;
    self->head = item;
}

// Inserts item into the list just before the item before; a null before appends, the head prepends.
void InsertBeforeInList(ObjectList* self, void* before, void* item)
{
    if (before == 0) {
        AppendToList(self, item);
        return;
    }
    if (before == self->head) {
        PrependToList(self, item);
        return;
    }
    ListLink* itemLinks = GetListLinks(self, item);
    ListLink* beforeLinks = GetListLinks(self, before);
    void* previous = beforeLinks->prev;
    ListLink* previousLinks = GetListLinks(self, previous);
    itemLinks->next = before;
    itemLinks->prev = previous;
    beforeLinks->prev = item;
    previousLinks->next = item;
}

LINKER_REMNANT(func_001525F8);

// Unlinks item from the intrusive list. Any live list walk (ListFrame) that stands on it is first
// stepped back to the previous item, so the walk can go on safely; the item's links are cleared.
void RemoveFromList(ObjectList* list, void* item)
{
    ListLink* link = GetListLinks(list, item);
    ListFrame* frame = g_activeListFrames;
    while (frame != 0) {
        if (frame->link != (u8*)link) {
            frame = frame->prev;
            continue;
        }
        if (link->prev != 0) frame->link = (u8*)GetListLinks(list, link->prev);
        else frame->link = (u8*)list;
        frame = frame->prev;
    }
    if (link->prev != 0) {
        GetListLinks(list, link->prev)->next = link->next;
    } else {
        list->head = link->next;
    }
    if (link->next != 0) {
        GetListLinks(list, link->next)->prev = link->prev;
    } else {
        list->tail = link->prev;
    }
    link->next = 0;
    link->prev = 0;
}

// True when item is linked in the list: it has a next link or is the tail.
s32 IsInList(ObjectList* self, void* item)
{
    // A flag set in one if: returning the condition itself compiles to longer code.
    ListLink* links = GetListLinks(self, item);
    s32 linked = 0;
    if (links->next != 0 || self->tail == item) linked = 1;
    return linked;
}

// Whether the list has no items.
s32 IsListEmpty(ObjectList* self)
{
    return self->head == 0;
}

// Moves every item of src onto the end of dst and empties src.
void SpliceListToEnd(ObjectList* dst, ObjectList* src)
{
    if (src->head != 0) {
        if (dst->head == 0) {
            *dst = *src;
            ClearList(src);
        } else {
            ListLink* dstTail = GetListLinks(dst, dst->tail);
            ListLink* srcHead = GetListLinks(src, src->head);
            dstTail->next = src->head;
            srcHead->prev = dst->tail;
            dst->tail = src->tail;
            ClearList(src);
        }
    }
}

// Counts the items by walking the list's next links.
s32 CountListItems(ObjectList* list)
{
    s32 count = 0;
    // The link offset is read once, before the walk (GetListLinks in the loop, or a for loop,
    // reads it each step).
    u8* item = (u8*)list->head;
    if (item != 0) {
        s32 linkOffset = list->offset;
        do {
            item = (u8*)((ListLink*)(item + linkOffset))->next;
            count++;
        } while (item != 0);
    }
    return count;
}

// The EE's DMA channels the game uses, by number (GetDmaChannel).
#define DMA_CHANNEL_VIF0 0
#define DMA_CHANNEL_VIF1 1
#define DMA_CHANNEL_GIF 2
#define DMA_CHANNEL_FROM_SPR 8
#define DMA_CHANNEL_TO_SPR 9

// Resets the DMA controller and GS paths and keeps the channel records of VIF0, VIF1, GIF, from-SPR
// and to-SPR (channels 0, 1, 2, 8 and 9).
void InitDmaChannels()
{
    ResetDmaController(1);
    ResetGsPaths();
    g_vif0Channel = GetDmaChannel(DMA_CHANNEL_VIF0);
    g_vif1Channel = GetDmaChannel(DMA_CHANNEL_VIF1);
    g_gifChannel = GetDmaChannel(DMA_CHANNEL_GIF);
    g_fromSprChannel = GetDmaChannel(DMA_CHANNEL_FROM_SPR);
    g_toSprChannel = GetDmaChannel(DMA_CHANNEL_TO_SPR);
}

extern const VtableEntry g_packetWriterVtable[4] = {{0, 0}, {0, SkipDisplayListWriterSlot}, {0, 0}, {0, 0}};

// Clears the buffer and installs the packet writer's method table.
PacketWriter* InitPacketBuffer(PacketWriter* self)
{
    self->padsOnClose = 0;
    self->closesThroughTable = 0;
    self->vt = (const PacketWriterVt*)g_packetWriterVtable;
    ClearPacketBuffer(self);
    return self;
}

// Forgets the buffer's memory: begin, cursor, end and open tag are zeroed.
void ClearPacketBuffer(PacketWriter* self)
{
    self->end = 0;
    self->begin = 0;
    self->openHeader = 0;
    self->cur = 0;
}

// Moves the cursor back to the start and forgets the open tag.
void RewindPacketBuffer(PacketWriter* self)
{
    u8* begin = self->begin;
    self->openHeader = 0;
    self->cur = begin;
}

// Reserves count quadwords of permanent memory for the buffer.
void AllocatePacketBuffer(PacketWriter* self, s32 count)
{
    s32 size = count << 4;
    u8* base = (u8*)ReservePermanentMemory(size);
    self->cur = base;
    self->end = base + size;
    self->begin = base;
}

// Takes count quadwords from front memory for the buffer.
void AllocateQuadwordBuffer(PacketWriter* buffer, u32 count, u32 kind)
{
    u32 bytes = count << 4;
    u8* memory = (u8*)AllocateFrontMemory(bytes);
    buffer->cur = memory;
    buffer->end = memory + bytes;
    buffer->begin = memory;
}

// Takes count quadwords from back (temporary) memory for the buffer.
void AllocateTempPacketBuffer(PacketWriter* buffer, u32 count)
{
    u32 bytes = count << 4;
    u8* memory = (u8*)AllocateBackMemory(bytes);
    buffer->cur = memory;
    buffer->end = memory + bytes;
    buffer->begin = memory;
}

// Points the buffer at count quadwords of caller-provided memory.
void UsePacketBufferMemory(PacketWriter* self, s32 count, void* memory)
{
    u8* base = (u8*)memory;
    self->begin = base;
    self->cur = base;
    self->end = base + count * 16;
}

// Closes the buffer's tag, gives its quadword count and start address, and clears the buffer
// without freeing it.
void DetachPacketBuffer(PacketWriter* self, u32* outCount, u8** outBegin)
{
    CloseDmaTag(self);
    if (outCount != 0) {
        *outCount = ((u32)self->cur - (u32)self->begin) >> 4;
    }
    if (outBegin != 0) {
        *outBegin = self->begin;
    }
    ClearPacketBuffer(self);
}

// Closes the buffer's tag and gives its quadword count and start; with copy non-null a copy of the
// data in front memory. The buffer is then cleared.
void DetachPacketBufferCopy(PacketWriter* self, s32* count, u8** begin, void** copy, s32 flags)
{
    CloseDmaTag(self);
    u32 n = (self->curU - (u32)self->begin) >> 4;
    if (count != 0) {
        *count = n;
    }
    if (begin != 0) {
        *begin = self->begin;
    }
    if (copy != 0) {
        *copy = CopyToFrontMemory(n << 4, self->begin);
    }
    ClearPacketBuffer(self);
}

// Closes the buffer's tag, flushes the data cache, starts the DMA chain from the buffer's start on
// the given channel and rewinds the cursor.
void SubmitPacketBuffer(PacketWriter* self, DmaChannel* dma)
{
    CloseDmaTag(self);
    SyncDataCache(0);
    StartDmaChain(dma, self->begin);
    self->cur = self->begin;
}

LINKER_REMNANT(func_00152B30);

// Opens a count tag at the cursor (its data follows it); CloseDmaTag fills in its size later.
static inline void OpenCountTag(PacketWriter* self)
{
    u8* tag = self->cur;
    self->openHeader = (s32*)tag;
    self->cur = tag + 16;
    *(u64*)tag = DMA_TAG_CNT;
    *(u64*)((u8*)self->openHeader + 8) = 0;
}

// Closes any open tag and opens a new count tag at the cursor.
void BeginDmaTag(PacketWriter* self)
{
    CloseDmaTag(self);
    OpenCountTag(self);
}

// Appends a DMA REFS tag: qwc quadwords taken from address. If a tag was open it is closed first
// and a fresh count tag is opened after it.
void AddDmaRefTag(PacketWriter* self, s32 qwc, void* address)
{
    s32 reopen = 0;
    if (self->openHeader != 0) {
        CloseDmaTag(self);
        reopen = 1;
    }
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = (u64)qwc | DMA_TAG_REFS | ((u64)(u32)address << 32);
    *(u64*)(tag + 8) = 0;
    if (reopen != 0) {
        OpenCountTag(self);
    }
}

// Appends a DMA CALL tag to the chain at address; an open tag is closed first and reopened after
// it.
void AddDmaCallTag(PacketWriter* self, void* address)
{
    s32 reopen = 0;
    if (self->openHeader != 0) {
        CloseDmaTag(self);
        reopen = 1;
    }
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = ((u64)(u32)address << 32) | DMA_TAG_CALL;
    *(u64*)(tag + 8) = 0;
    if (reopen != 0) {
        OpenCountTag(self);
    }
}

// Closes the open tag and appends a DMA RET tag (the end of a called chain).
void AddDmaReturnTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u64* tag = (u64*)self->cur;
    self->cur = (u8*)tag + 16;
    tag[0] = DMA_TAG_RET;
    tag[1] = 0;
}

// Copies n quadwords from src at the write cursor and advances it.
void AppendPacketQuadwords(PacketWriter* self, s32 n, void* src)
{
    CopyQuadwords(self->cur, src, n);
    self->cur += n * 16;
}

// Closes the open tag and appends a DMA END tag (the end of the chain).
void AddDmaEndTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = DMA_TAG_END;
    *(u64*)(tag + 8) = 0;
}

// Ends the open DMA tag: pads the write cursor with zero words to a quadword, then stores in the
// tag the quadwords written after it and forgets it. A GIF writer (closesThroughTable) closes
// through its virtual method instead of padding.
void CloseDmaTag(PacketWriter* self)
{
    if (self->padsOnClose != 0) {
        s32 cursor = self->curS;
        if ((cursor & 0xF) != 0) {
            *(s32*)cursor = 0;
            cursor += 4;
            while ((cursor & 0xF) != 0) { *(s32*)cursor = 0; cursor += 4; }
        }
        self->curS = cursor;
    } else if (self->closesThroughTable != 0) {
        self->Close(0);
    }
    s32* header = self->openHeader;
    if (header != 0) {
        *header = *header | (((self->curS - (s32)header) >> 4) - 1);
        self->openHeader = 0;
    }
}

// An empty method.
void SkipDisplayListWriterSlot() {}

LINKER_REMNANT(func_00152E20);

// A texture render object's initialiser: a placed object's.
void InitTextureRenderObject(TextureRenderObject* self)
{
    InitPlacedObject(self);
}

// Builds, for a texture render object, the two DMA packets that draw into the range record's
// texture: the first clears the texture's area and sets the frame, the second draws the sprites
// that render into it (GIF register writes, tags and vertices for a texture of tex->w by tex->h).
// They are kept in the object and sent when it renders.
void BuildTexturePackets(TextureRenderObject* self, RangeRecord* range)
{
    PacketWriter gifWriter;
    PacketWriter vifWriter;
    Vec4U innerCorner;
    Vec4U outerCorner;
    Quad4 gifTag;
    TextureHeader* tex;
    s32 i;
    u64 bits;
    s32 right;
    s32 bottom;
    s32 rightHalf;
    s32 bottomHalf;

    self->drawRange = range;
    if (range == 0) {
        return;
    }
    tex = (TextureHeader*)*range->link->elems->entries;
    // First packet: clear the texture to black, then two corner vectors for the VU code
    // [inference: its clip bounds].
    InitGifPacket(&gifWriter);
    InitPacketWriter(&vifWriter);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&gifWriter, 0x40);
    AllocateTempPacketBuffer(&vifWriter, 0x40);
    WriteVifFlushE(&vifWriter);
    SetupTextureRenderTarget(tex, &gifWriter);
    // A black sprite over the whole texture (GS coordinates in 1/16 pixels), then the scissor
    // one pixel in from each edge.
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 3, GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZ2, GIF_REG_XYZ2));
    AddGifRgbaEntry(&gifWriter, 0);
    AddGifXyzEntry(&gifWriter, 0, 0, 0);
    AddGifXyzEntry(&gifWriter, tex->w << 4, tex->h << 4, 0);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_SCISSOR_2, GS_SCISSOR(1, tex->w - 2, 1, tex->h - 2));
    EndGifPacket(&gifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    innerCorner.x = (f32)((tex->w - 1) * 8) * 1024.0f;
    innerCorner.y = (f32)((tex->h - 1) * 8) * 1024.0f;
    innerCorner.z = 0;
    outerCorner.x = (f32)(tex->w * 8) * 1024.0f + 8589934592.0f;
    outerCorner.y = (f32)(tex->h * 8) * 1024.0f + 8589934592.0f;
    outerCorner.z = 0;
    WriteVifBaseOffset(&vifWriter, 0, 0);
    CopyWordsToWriter(&vifWriter, 8, 1, (u32*)&innerCorner, 0);
    CopyWordsToWriter(&vifWriter, 8, 1, (u32*)&outerCorner, 1);
    ClearPacketBuffer(&gifWriter);
    UsePacketBufferMemory(&gifWriter, 1, &gifTag);
    ReserveGifPackedData(&gifWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 0, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), 0);
    CopyWordsToWriter(&vifWriter, 0xC, 1, (u32*)&gifTag, 0xC);
    DetachPacketBufferCopy(&vifWriter, &self->firstPacketQwc, 0, &self->firstPacket, 0x13);
    PopBackMemoryMark();
    // Second packet: draw the texture over itself three times per pass, shifted by half and
    // whole texels, two passes [inference: a soften].
    PushBackMemoryMark();
    ClearPacketBuffer(&gifWriter);
    ClearPacketBuffer(&vifWriter);
    AllocateTempPacketBuffer(&gifWriter, 0x80);
    AllocateTempPacketBuffer(&vifWriter, 0x80);
    // The texture itself as the source, decal (its colours as they are), filtered linearly; an
    // alpha test that never passes writes the colour only.
    bits = (tex->tex0 & ~GS_TEX0(0, 0, 0, 0, 0, 0, 3)) | GS_TEX0(0, 0, 0, 0, 0, 0, GS_TFX_DECAL);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    AddGifRegisterWrite(&gifWriter, GS_TEX0_2, bits);
    AddGifRegisterWrite(&gifWriter, GS_TEX1_2, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&gifWriter, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV | GS_PRIM_CONTEXT2, 5, GIF_REGS5(GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_AD));
    right = tex->w << 4;
    bottom = tex->h << 4;
    rightHalf = right + 8;
    bottomHalf = bottom + 8;
    for (i = 1; i >= 0; i--) {
        AddGifUvEntry(&gifWriter, 0x10, 8);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, right + 0x10, bottomHalf);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        AddGifUvEntry(&gifWriter, 8, 0x10);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottom + 0x10);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        AddGifUvEntry(&gifWriter, 8, 8);
        AddGifXyzEntry(&gifWriter, 8, 8, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottomHalf);
        AddGifXyzEntry(&gifWriter, rightHalf, bottomHalf, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    }
    EndGifPacket(&gifWriter);
    WriteVifFlush(&vifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    DetachPacketBufferCopy(&vifWriter, &self->secondPacketQwc, 0, &self->secondPacket, 0x13);
    PopBackMemoryMark();
}

// Slot 37 of class 0x61, when the world is drawn: once BuildTexturePackets has a range to draw
// into, updates the object's attachment frames and queues a deferred request that draws its parts
// (DrawPlacedObjectParts, which sends the two packets) with a transform built from the given matrix.
void QueuePlacedObjectDraw(TextureRenderObject* self, void* unused, void* matrix)
{
    (void)unused;
    if (self->drawRange != 0) {
        self->desc02()->updateAttachmentFrames(self, matrix);
        DeferredRequest request;
        (void)FillMemory(&request, 0, sizeof(request));
        request.callback = (void*)DrawPlacedObjectParts;
        request.group = 0;
        BuildPlacedObjectTransform(self, (Quad16*)matrix, (ScaledTransform*)&request.block);
        request.arg = self;
        QueueDeferredRequest(&request);
    }
}

// The file's .data, 0x261CC8 to 0x261F28, in retail's order: the globals its functions read
// (g_assistController and the DMA channel words are read by many files, which keep them extern).
ObjectLink g_pooledObjectLinks[1] = { { 2, 0x2BC, 0x574 } };
f32 g_launchHorizontalSpeed = 500.0f;
f32 g_launchLiftSpeed = 800.0f;
ObjectLink g_takerLinks[3] = { { 4, 0x2B4, 0x734 }, { 4, 0x2B5, 0x738 }, { 0, 0x2B6, 0x73C } };
u16 g_stepWaitButtonMasks[16] = {0x40,0x40,0x80,0x20,0x10,4,1,8,2,0,0,0,0,0,0,0};
u8 g_stepWaitButtonGlyphs[16] = {0x58,0x58,0x53,0x4F,0x54,0x4C,0x6C,0x52,0x72,0x28,0x29,0x28,0x28,0x58,0,0};
// size: s32 counter (lw/sw), 4 bytes before an 8-aligned next label
s32 g_controlBlockingElementCount = 0;
ThresholdRange g_extraLifeIntervals[4] = {
    { 0.8f, 2, 5 }, { 0.4f, 6, 10 }, { 0.2f, 15, 25 }, { 0.0f, 50, 100 }
};
AssistTuning g_assistTuningNormal[2] = {
    { 0, 1.0f, 0.0f, 0.6f, 0.1f, -0.8f, 0.0f, 4, 6, 0, 2, 0.399f, 1, 0.799f, 2, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 },
    { 0, 0.5f, 0.0f, 0.2f, 0.1f, -0.4f, -0.4f, 4, 6, 0, 2, 0.399f, 0, 0.799f, 0, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 },
};
AssistTuning g_assistTuningKeyFound = { 0, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 4, 6, 0, 2, 0.399f, 0, 0.799f, 0, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 };
AssistTuning g_assistTuningNoCarryOver = { 0, 1.0f, 0.0f, 0.0f, 0.1f, -0.8f, 0.0f, 4, 6, 0, 2, 0.399f, 1, 0.799f, 2, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 };
// size: ClearAssistController clears 0x24 bytes of it
AssistController g_assistController = {};
// size: semaphore id from GetDmaChannel (lw/sw), 4-byte label
DmaChannel* g_vif0Channel = 0;
DmaChannel* g_vif1Channel = 0;
DmaChannel* g_gifChannel = 0;
DmaChannel* g_fromSprChannel = 0;
// The file's last .data: the 8 zero bytes after it are the linker's padding before
// active_set_solver.cpp's 16-aligned .data (g_unitSquareToClipMatrix).
DmaChannel* g_toSprChannel = 0;
