// SPDX-License-Identifier: CC0-1.0
// From 0x1D9AC8 to 0x1DDCE0: the rest of class 0x19 (contacts, update, control, screen elements),
// the world (class 0x6C) and its script functions. Its .data runs from 0x275600 to the zeroed
// globals g_currentWorld to g_bufferedBlockStart that close it; its .rodata is the pairs of
// SpawnListedObjectCopies (0x24DC98 to 0x24DCA8). Its end is an edge retail proves. Its start is a choice:
// the cut after path_follower_helpers.cpp (that file's head), which no boundary signal shows. It reads
// g_pathFollowerTallyGoal and g_nitroCooldown, which path_follower.cpp defines. Its name is ours, after its largest
// family, the world and its script functions; it opens with the rest of the path follower.
#include "common.h"
#include "render_frame.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "button_code.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "sound_level.h"
#include "deferred_request.h"
#include "list_iter.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "child_group_object.h"
#include "masked_collider.h"
#include "screen_element.h"
#include "object_link.h"
#include "object_message.h"
#include "hit_request.h"
#include "output_buffer.h"
#include "shapes.h"
#include "globals.h"
#include "world.h"
#include "queued_call.h"
#include "effect.h"
#include "game_progress.h"
#include "buffered_stream.h"
#include "value_range.h"
#include "script_value.h"
#include "cone_volume.h"
#include "chain_link.h"
#include "font.h"
#include "level_entry.h"
#include "message_body.h"
#include "path_curve_object.h"
#include "pickup.h"
#include "fpu.h"
#include "scope_marker.h"
#include "object_finder.h"
#include "state_graph.h"
#include "functions/agent.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/child_group_object.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/display.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/path_follower.h"
#include "functions/path_follower_helpers.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/player_state2.h"
#include "functions/point_graph.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/pickup.h"
#include "functions/script_machine.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "functions/value.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "point_object.h"
#include "functions/curve_segment.h"
#include "functions/buffered_stream.h"
#include "functions/game_progress.h"
#include "functions/pooled_object.h"
#include "functions/warp_menu.h"
#include "quadratic_curve.h"

struct ColoredTriangleSet;

typedef void (*FollowerEffectFn)(void* self, s32 mode, PlacedObject* other);
typedef int Quadword __attribute__((mode(TI)));
typedef void (*ActiveFollowerFn)(void* self);
typedef u64 UQuadword __attribute__((mode(TI)));

struct FollowerEffectTarget { FollowerEffectFn* vtbl; };

struct NoticeLink { u8 pad[0x50]; void* owner; };
struct CountedNotice { u8 pad0[8]; s32 kind; u8 pad1[0x6CC - 0xC]; NoticeLink* link; };

struct __attribute__((packed)) PackedWord { s32 v; };

struct BlendRange {
    f32 lo;
    f32 hi;
    void Blend(f32 y, const BlendRange& a, f32 x, const BlendRange& b)
    {
        lo = y * a.lo + x * b.lo;
        hi = y * a.hi + x * b.hi;
    }
};
struct RangeClamp {
    f32 lo;
    f32 hi;
    f32 Clamp(f32 v)
    {
        if (v < lo)
            return lo;
        if (hi < v)
            return hi;
        return v;
    }
};

// The four key/value slots after offset 0x44 of a level entry (SetEntrySlotValue, GetEntrySlotValue).
struct EntrySlot { s32 key; s32 value; };
struct EntrySlotTable { u8 pad[0x44]; EntrySlot slots[4]; };

struct ActiveFollowerChild { ActiveFollowerFn* vtbl; };

struct __attribute__((packed)) PackedPageWord { s32 v; };

struct __attribute__((aligned(16))) CurveSample { s32 v[4]; };
struct __attribute__((packed)) PackedCurveColor { s32 v; };
struct CurveFrame { CurveSample pts[10]; PackedCurveColor c; };

struct __attribute__((aligned(16))) ClipPoint { f32 x, y, z, w; };
struct __attribute__((packed)) PackedColor { s32 v; };
struct SegmentEnd { f32 x, y, z; };
struct SegmentFrame { ClipPoint buf[4]; PackedColor tmp; };

// How many copies SpawnListedObjectCopies makes of the first object of a class.
struct ClassCopyCount { s32 classId; s32 count; };

struct ClipPlane { f32 x, y, z, w; };

extern u8 g_nitroCountCaptionTarget[];
extern u8 g_markStacks[];
extern s32 g_switchedColliderCount;
extern ColoredTriangleSet* g_coloredTriangleSet;
extern f32 g_stepScale;
extern s32 g_controlBlockingElementCount;
extern SegmentEnd g_projectionScale;
extern SegmentEnd g_projectionOffset;
extern s32 g_movieChecksumFailed;
extern float g_nitroCooldown;
extern s32 g_pathFollowerTallyGoal;
extern u8 g_screenClearPacketA[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void SetCachedVoiceParam(s32 index, s32 value);
void RefreshCachedVoiceParam(s32 i, s32 unused1);
void UpdateColliderBounds(Collider* self);
void ExpandColliderBoundsBySphere(void* self, void* p, f32 f);
void SetWorldActiveFollower(World* self, void* v);
void SetPathFollowerMode(PathFollower* self, s32 mode);
void SetIopChannel2Setting(World* self, s32 a, s32 b);
void InitContactTables(World* self);
void SetWorldGravityZ(World* self, f32 x);
s32 GetCachedVoiceParam(s32 index);
void StopAllSoundsAndWait(void);
Quadword AddWeightedVectors(Quadword a, Quadword b, Quadword c, Quadword d);
void* PushSoundLevel(s32 level);
void RemoveSoundLevelAndRecompute(SoundLevelEntry* p);
void SetPauseMenuLayerPage(PauseMenu* self, s32 mode, s32 value);
s32 HasStreamVoice(void);
void SetVolumeChannelFactor(s32 a, s32 b, f32 x);
void AppendQueuedCall(World* self, void* code, void* arg, s32 secondArg, s32 thirdArg);
s32 EnsureSoundBankLoaded(s32 bank);
void SilenceVolumeChannel2(void);
void RequestStagedBank(KeyRecord* self);
void PlayStagedBank(void* self);
void StartWorldSoundEntries(World* self);

f32 g_pushVelocity[4] = { 2000.0f, 0.0f, 2000.0f, 0.0f };
f32 g_pushVelocityShare = 0.5f;
f32 g_pushSpinScale = 0.00200000009f;
f32 g_pathFollowerGripMinSpeed = 800.0f;
f32 g_wheelAttachRamp[4] = { 2000.0f, 0.0f, 0.150000006f, 0.0f };
s32 g_coneVolumeMask[4] = { 1, 0, 0, 0 };
f32 g_coneVolumeColor[4] = { 0.0f, 255.0f, 255.0f, 0.0f };
f32 g_coneVolumeFirstAngle = 0;
f32 g_coneVolumeSecondLevel = 255.0f;
f32 g_coneVolumeSecondAngle = 240.0f;
f32 g_coneVolumeThirdLevel = 0;
f32 g_coneVolumeThirdAngle = 180.0f;
Vec4 g_coneVolumeDirection = { -0.2f, 0.3f, -1.0f, 0.0f };
f32 g_coneVolumePosition[4] = { 100.0f, -150.0f, 500.0f, 0.0f };
f32 g_coneVolumeMode1Range[2] = { 500.0f, 2500.0f };
f32 g_coneVolumeMode2Range[2] = { 500.0f, 2500.0f };
f32 g_coneVolumeMode3Range[4] = { 500.0f, 2500.0f, 0.0f, 0.0f };
ClipPlane g_clipVolumePlanes[6] = {
    { 1.0f, 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f },
    { 0.0f, -1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f, 1.0f }
};
World* g_currentWorld = 0;
u32 g_scriptStreamExtras = 0;
u8* g_bufferedBlockData = 0;
s32 g_bufferedBlockLoad = 0;
s32 g_bufferedBlockSize = 0;
s32 g_bufferedBlockKey = 0;
s32 g_bufferedBlockStart = 0;

// For each contact of the follower with another body that it has not pushed yet, gives that body a
// push (the g_pushVelocity turned into the follower's frame plus half its velocity, and a spin from
// it) and records it as pushed.
void ProcessPathFollowerContacts(PathFollower* self)
{
    Vec4 push;
    Vec4 spin;
    if (self->contacts == 0) {
        return;
    }
    for (BodyContact* contact = self->contacts; contact != 0; contact = contact->next) {
        s32 side = contact->end[0].body == (Collider*)self;
        Collider* other = contact->end[side].body;
        s32 i;
        // Skip a body it has pushed already
        for (i = 0; i < self->pushedCount; i++) {
            if (other == self->pushed[i]) {
                break;
            }
        }
        if (i < self->pushedCount) {
            continue;
        }
        // Push it: g_pushVelocity in the follower's frame plus a share of the follower's own
        // velocity, and a spin about the vertical
        TransformDirectionBetweenFrames(self, 0, (Vec4*)g_pushVelocity, &push);
        Vu0::Q(push) = Vu0::MulAddX(Vu0::Q(push), Vu0::Q(self->velocity), Vu0::ScalarAtCall(g_pushVelocityShare));
        Vu0::Set(spin, Vu0::MulX(Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(push)), Vu0::ScalarAtCall(g_pushSpinScale)));
        other->desc02()->setVelocity(other, &push);
        other->desc02()->setSpin(other, &spin);
        if ((u32)self->pushedCount < 8) {
            self->pushed[self->pushedCount++] = other;
        }
        // A pushed vehicle notes the time; a pushed agent goes to state 0x10
        if (IsObjectOfKind(other, 0x19)) {
            ((PathFollower*)other)->pushedTime = g_gameClock.time;
        } else if (IsObjectOfKind(other, 8)) {
            ChangeAgentState((Agent*)other, 0x10, 0);
        }
    }
    FreePooledContactChain(self->world, self->contacts);
    self->contacts = 0;
}

// Per-frame update of the path follower: updates it as a switched collider, then, in mode 1, its
// pace, its movement along the path and heading, and in all modes its sound, steering, wheel
// particles, entry advance and contacts; notes when it is upright.
void UpdatePathFollower(PathFollower* self, f32 dt)
{
    s32 passed = 0;
    UpdateSwitchedCollider(self, dt);
    if (self->mode != 1) {
        if (self->mode < 2) {
            if (self->mode == 0) {
                self->targetSpeed = 0;
            }
        }
    } else {
        UpdatePathFollowerPace(self);
        AdvancePathFollowerAlongPath(self, &passed);
        ComputePathFollowerHeadingTarget(self);
    }
    UpdatePathFollowerSound(self, dt);
    SteerPathFollower(self);
    EmitPathFollowerWheelParticles(self);
    AdvancePathFollowerEntry(self, passed);
    ProcessPathFollowerContacts(self);
    if (self->rot.r[2].z > 0.5f) {
        self->uprightTime = g_gameTime;
    }
    if (self->mode != 0) {
        ClearRootTries(self);
    }
}

// The pad's control of a path follower: its heading from the stick, its pace in mode 2 and the
// button 0x80, then by kind the race places (0) or the end of the round (1).
void ControlPathFollower(PathFollower* self, PadRecord* pad, f32 dt)
{
    // The heading: from the stick, unless the path drives it (mode 1)
    if (self->mode != 1) {
        if (0.0f < pad->stickMagnitude) {
            ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->targetHeading);
        } else {
            self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
        }
    }
    // Driven by the pad (mode 2): the speed from the stick (cut when the movie checksum failed),
    // and Square for the kind's action
    if (self->mode == 2) {
        self->targetSpeed = self->maxSpeed * pad->stickMagnitude;
        if (g_movieChecksumFailed != 0) {
            self->targetSpeed = self->targetSpeed * 0.4f;
        }
        if ((pad->flags & PAD_BUTTON_SQUARE) != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
            switch (self->kind) {
            case 0:
                // Square spends a nitro, at most one per g_nitroCooldown; with none, a refusal sound.
                if (self->nitros > 0 && g_nitroCooldown < g_gameTime - self->nitroTime) {
                    UseNitro(self);
                    StartSoundEffect(0x5A, 0, 0, 0, 0.0f, 0.0f, 2.0f, -0.25f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(0x73, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                }
                break;
            case 1:
                if (self->walkerGraph != 0) {
                    SetStateWalkerTarget((StateWalker*)self->walker, 0x485);
                    self->pushedCount = 0;
                }
                break;
            case 2:         // a kind with nothing to do: retail's compare tree has it
                break;
            }
        }
    }
    HandleStepSequenceSkipButtons(self, pad);
    // A zone limits the speed
    if (self->activeZone != 0) {
        self->targetSpeed = self->activeZone->maxSpeed <? self->targetSpeed;
    }
    // The race's progress, by kind
    switch (self->kind) {
    // A race: while its walker is at 0x42F or 0x430, the place from the vehicles ahead, changed
    // at most twice a second
    case 0: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, 5, 0x42C, 0);
        if (graph != 0) {
            void* walker = graph->walkers.head;
            s32 code;
            GetStateWalkerTargetKey((StateWalker*)walker, &code);
            if (code == -1) {
                GetStateWalkerCurrentKey((StateWalker*)walker, &code);
            }
            if (code < 0x431) {
                if (code >= 0x42F && 0.5f < g_gameClock.time - self->placeChangeTime && self->path != 0) {
                    PathFollower* found[16];
                    s32 n = GatherObjectsById(self->world, 5, 0x19, 0, 0x10, found);
                    s32 place = 1;
                    for (s32 i = 0; i < n; i++) {
                        if (self != found[i] && IsPathFollowerAhead(found[i], self) != 0) {
                            place++;
                        }
                    }
                    if (place != self->place || n != self->placeCount) {
                        self->place = place;
                        self->placeCount = n;
                        self->placeChangeTime = g_gameClock.time;
                    }
                }
            }
        }
        break;
    }
    // A tally race: the first tally to reach the goal wins (0x432); the second loses (0x431) and
    // raises the assist level
    case 1: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, 5, 0x42C, 0);
        if (graph != 0) {
            void* walker = graph->walkers.head;
            s32 code;
            GetStateWalkerTargetKey((StateWalker*)walker, &code);
            if (code == -1) {
                GetStateWalkerCurrentKey((StateWalker*)walker, &code);
            }
            if (code == 0x42F) {
                if (g_firstTallyCaption.own >= g_pathFollowerTallyGoal) {
                    SetStateWalkerTarget((StateWalker*)walker, 0x432);
                } else if (g_secondTallyCaption.own >= g_pathFollowerTallyGoal) {
                    SetStateWalkerTarget((StateWalker*)walker, 0x431);
                    RaiseAssistForFailure(&g_assistController, 1.0f);
                }
            }
        }
        break;
    }
    case 2:             // as above
        break;
    }
}

// Shows or hides the follower's on-screen captions (two count captions and two tally captions)
// according to its kind: kind 0 shows the counts while a state walker is at a key in 0x42F..0x430
// and menus and fades are clear, kind 1 shows the tally when menus and fades are clear.
void UpdatePathFollowerScreenElements(PathFollower* self)
{
    s32 showCounts = 0;
    s32 showTally = 0;
    switch (self->kind) {
    case 0: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, 5, 0x42C, 0);
        if (graph != 0) {
            void* walker = graph->walkers.head;
            s32 code;
            GetStateWalkerTargetKey((StateWalker*)walker, &code);
            if (code == -1) {
                GetStateWalkerCurrentKey((StateWalker*)walker, &code);
            }
            if (code < 0x431) {
                if (code >= 0x42F) {
                    showCounts = AreMenusAndFadeClear();
                }
            }
        }
        break;
    }
    case 1:
        showTally = AreMenusAndFadeClear();
        break;
    }
    // The race's captions and the tally captions
    if (showCounts != 0) {
        g_nitroCountCaption.vt->show(&g_nitroCountCaption);
        g_raceLapCaption.vt->show(&g_raceLapCaption);
        g_racePlaceCaption.vt->show(&g_racePlaceCaption);
    } else {
        g_nitroCountCaption.vt->hide(&g_nitroCountCaption);
        g_raceLapCaption.vt->hide(&g_raceLapCaption);
        g_racePlaceCaption.vt->hide(&g_racePlaceCaption);
    }
    if (showTally != 0) {
        g_firstTallyCaption.vt->show(&g_firstTallyCaption);
        g_secondTallyCaption.vt->show(&g_secondTallyCaption);
    } else {
        g_firstTallyCaption.vt->hide(&g_firstTallyCaption);
        g_secondTallyCaption.vt->hide(&g_secondTallyCaption);
    }
}

// Advances the follower's contact stamp by one, which makes its current contacts count as
// released.
void ReleasePathFollowerContacts(PathFollower* self) { self->contactStamp++; }

// Whether a lies below b along axis (their dot products with it).
static inline s32 IsLowerAlong(const Vec4& a, const Vec4& b, const Vec4& axis)
{
    return Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(a), Vu0::Q(axis))) < Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(b), Vu0::Q(axis)));
}

// Collision of the path follower's four wheels with another collider that is flagged as ground
// (flag bit 40 or its class flag 0x10): for each wheel it sweeps a segment from the wheel's last
// position to its new one, lowered by the wheel radius (front pair and rear pair differ), in the
// follower's frame and looks for a hit.
void CollidePathFollowerWithObject(PathFollower* self, Collider* other, s32 faceCount, void* faceList, void* cursor)
{
    if ((other->colliderFlags & ((u64)0x8000 << 40)) != 0 || (((u32*)other->desc)[2] & 0x10) != 0) {
        // Ground: sweep each wheel from its last point to its new one, lowered by its radius
        for (u32 i = 0; i < 4; i++) {
            FollowerObjectSlot* slot = &self->wheels[i];
            s32 first = (s32)i < 2;
            Vec4 from;
            Vec4 to;
            Vec4 splat;
            ColliderSpan hit;
            from = *(Vec4*)&slot->startPoint->pos;
            from.z = from.z - (first ? self->frontWheelRadius : self->rearWheelRadius);
            TransformPointBetweenFrames(self, 0, &from, &from);
            to = slot->obj->initialPos;
            to.z = to.z - (first ? self->frontWheelRadius : self->rearWheelRadius);
            TransformPointBetweenFrames(self, 0, &to, &to);
            u128* pp = &Vu0::Q(from);
            u128 base = *pp;
            f32 radius = first ? self->frontWheelRadius : self->rearWheelRadius;
            u128 move = Vu0::Sub(Vu0::Q(from), Vu0::Q(to));
            Vu0::Q(splat) = Vu0::FromFloat(radius);
            *pp = Vu0::MulAddX(base, Vu0::DivX(move, Vu0::Sqrt(Vu0::Dot(move, move))), Vu0::Q(splat));
            if (CollectColliderSpansInTree(other, cursor, &from, &to, 1, &hit) > 0 && hit.time[0] > 0.0f) {
                // Keep the wheel's lowest contact of this frame, with the ground's motion there
                if (slot->contactStamp != self->contactStamp + 1 || IsLowerAlong(slot->contactPoint, *(Vec4*)&hit.q[0], self->rot.r[2])) {
                    slot->contactStamp = self->contactStamp + 1;
                    slot->contactPoint = *(Vec4*)&hit.q[0];
                    slot->contactDirection = *(Vec4*)&hit.q[2];
                    ComputeObjectMotionInFrame(other, 0, &slot->contactPoint, &slot->contactVelocity, 0, 0, 0);
                }
                // A child group touched starts its delay; a mass-scaling collider takes the
                // follower's weight
                if (other->id != 1) {
                    if ((other->desc->flags & 0x20) != 0) {
                        if (((ChildGroupObject*)other)->contactMode == 0) {
                            StartChildGroupDelay((ChildGroupObject*)other, 0.0f);
                        }
                    } else if (IsObjectOfKind(other, 0x25) != 0 && ((MassScalingCollider*)other)->busy == 0 && IsObjectAccepted((MaskedCollider*)other, self) != 0) {
                        if (((MassScalingCollider*)other)->turnAnchorPreset != -1) {
                            SetColliderTurnAnchorPreset(other, ((MassScalingCollider*)other)->turnAnchorPreset);
                        }
                        if (((MassScalingCollider*)other)->moveAnchorPreset != -1) {
                            SetColliderMoveAnchorPreset(other, ((MassScalingCollider*)other)->moveAnchorPreset);
                        }
                        f32 mass = other->mass;
                        ((MassScalingCollider*)other)->busy = 1;
                        ((MassScalingCollider*)other)->cur = self;
                        other->mass = mass * ((MassScalingCollider*)other)->scale;
                    }
                }
            }
        }
    // Anything else meets the follower's contact mesh: as a sphere or mesh against mesh
    } else if (self->contactMesh != 0 && IsObjectAttached((Collider*)self->contactMesh) != 0) {
        if ((other->colliderFlags & ((u64)0x8000 << 25)) != 0) {
            Collider* mesh = (Collider*)self->contactMesh;
            AddMeshContacts(other, other->sphereRadius, &other->worldPos, mesh, mesh->tree.count, (FaceRef*)mesh->tree.nodes, 0, (PooledContact**)&self->contacts);
        } else if (faceList != 0) {
            CreateMeshPairContacts((Collider*)self->contactMesh, other, faceCount, (FaceRef*)faceList, (u8*)cursor, (PooledContact**)&self->contacts);
        }
    }
}

ASM_FUNC(func_001DA6E0);

// out = a times b, each row kept in a local as retail stores it.
static inline void MulMatInto(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    out->r[0] = r.r[0];
    Vu0::Q(y) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    out->r[1] = r.r[1];
    Vu0::Q(z) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    out->r[2] = r.r[2];
}

// Updates the follower's attachment frames, then turns each of its four wheels: advances its spin
// angle, places it on its contact point (raised by the wheel radius) when it touched the ground
// this frame, or eases it toward the object's position, and builds the wheel's matrix from the
// steering tilt (front pair only) and the spin.
void UpdatePathFollowerAttachmentFrames(PathFollower* self, ParentFrame* frame)
{
    u32 i = 0;
    UpdateAttachmentFrames(self, frame);
    for (; i < 4; i++) {
        FollowerObjectSlot* wheel = &self->wheels[i];
        Mat3 world;
        Mat3 tilt;
        Mat3 turn;
        wheel->turnAngle += wheel->turnRate * g_gameClock.dt;
        // On the ground this frame: at the contact point raised by the radius; else eased back
        // toward its rest position
        if (wheel->contactStamp == self->contactStamp) {
            TransformPointBetweenFrames(0, self, &wheel->contactPoint, &wheel->placedPos);
            wheel->placedPos.z = wheel->placedPos.z + (((s32)i < 2) ? self->frontWheelRadius : self->rearWheelRadius);
        } else {
            *(u128*)&wheel->placedPos = ApproachPointWithRamp(*(u128*)&wheel->placedPos, *(u128*)&wheel->obj->initialPos, g_gameClock.dt, (RampProfile*)g_wheelAttachRamp, 0);
        }
        if ((s32)i < 2) {
            BuildAxisAngleMatrix(&g_unitZVector, self->steerAngle, &tilt);
        } else {
            tilt = g_identityMatrix;
        }
        BuildAxisAngleMatrix(&g_unitYVector, wheel->turnAngle, &turn);
        MulMatInto(&world, tilt, turn);
        if (wheel->obj2 != 0) {
            Vec4 moved;
            TransformPointBetweenFrames((PlacedObject*)wheel->obj->parent, (PlacedObject*)wheel->obj2->parent, &wheel->placedPos, &moved);
            wheel->obj2->desc02()->setPosition(wheel->obj2, &moved);
        }
        wheel->obj->desc02()->setPosition(wheel->obj, &wheel->placedPos);
        wheel->obj->desc02()->setRotation(wheel->obj, &world);
    }
}

// The draw argument as DrawPathFollower reads it: a ScaledTransform (scaled_transform.h).
struct DrawScale {
    u8 pad00[0x40];
    f32 outerFade;          // 0x40: ScaledTransform::outerFade, which the beams are drawn with
};

// Draws the follower as a collider, then its body object (turned upright, scaled by the largest
// axis lengths, placed at its own offset) and, if they exist, the front and rear beams.
void DrawPathFollower(PathFollower* self, void* viewer, DrawScale* scale)
{
    DrawCollider(self, viewer, scale);
    // The body: upright, stretched by the largest axis lengths
    if (self->bodyObject != 0) {
        f32 len[3];
        DrawTransform transform;
        Vec4 pos;
        Mat3 rot;
        for (s32 i = 0; i < 3; i++) {
            Vu0::StoreX(len[i], Vu0::Length(Vu0::Q(self->worldRot.r[i])));
        }
        BuildPlacedObjectTransform(self, (Quad16*)scale, (ScaledTransform*)&transform);
        RotateMatrixUpright(&self->worldRot, 0, &rot);
        f32 sx = len[2] >? len[0];
        f32 sy = len[2] >? len[1];
        Vu0::Q(rot.r[0]) = Vu0::MulX(Vu0::Q(rot.r[0]), Vu0::Scalar(sx));
        Vu0::Q(rot.r[1]) = Vu0::MulX(Vu0::Q(rot.r[1]), Vu0::Scalar(sy));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Rotate(rot, Vu0::Q(self->bodyObject->pos)));
        BuildMatrixFromRotationAndTranslation(&pos, &rot, (Mat4A*)&transform);
        self->bodyObject->desc02()->queueModelParts(self->bodyObject, viewer, &transform);
    }
    // The beams between the wheel pairs
    if (self->frontBeam != 0 || self->rearBeam != 0) {
        Vec4 wheelPoints[4];
        for (s32 i = 0; i < 4; i++) {
            TransformPointBetweenFrames(self, 0, &self->wheels[i].placedPos, &wheelPoints[i]);
        }
        if (self->frontBeam != 0) {
            DrawBeamBetweenPoints((PlacedObject*)self->frontBeam, (PlacedObject*)viewer, &wheelPoints[0], &wheelPoints[1], 1.0f, scale != 0 ? scale->outerFade : 1.0f);
        }
        if (self->rearBeam != 0) {
            DrawBeamBetweenPoints((PlacedObject*)self->rearBeam, (PlacedObject*)viewer, &wheelPoints[2], &wheelPoints[3], 1.0f, scale != 0 ? scale->outerFade : 1.0f);
        }
    }
}

// Updates the collider bounds and expands them by a sphere around each of the four wheel
// objects (front wheels use the front radius, rear ones the rear radius).
void UpdatePathFollowerBounds(PathFollower* self)
{
    u32 i;
    Quad16 center;
    UpdateColliderBounds(self);
    for (i = 0; i < 4; i++) {
        FollowerObjectSlot* slot = &self->wheels[i];
        if (slot->obj != 0) {
            f32 radius;
            center = *(Quad16*)&slot->obj->initialPos;
            TransformPointBetweenFrames(self, 0, (Vec4*)&center, (Vec4*)&center);
            radius = ((s32)i < 2) ? self->frontWheelRadius : self->rearWheelRadius;
            ExpandColliderBoundsBySphere(self, &center, radius);
        }
    }
}

// Starts an effect through the follower's partner (after resetting the partner's main clip),
// or, with no partner, through the base switched collider.
void StartPathFollowerEffect(PathFollower* self, s32 mode, PlacedObject* other)
{
    if (((FollowerEffectTarget*)self->partner) != 0) {
        SetAgentMainClip((Agent*)(((FollowerEffectTarget*)self->partner)), 0);
        FollowerEffectTarget* partner = ((FollowerEffectTarget*)self->partner);
        partner->vtbl[82](partner, mode, other);
    } else {
        StartSwitchedColliderEffect(self, mode, other);
    }
}

// Finds where the follower is on its path: the nearest path time and point, the distance along the
// path and the signed side offset from it (the dot of the offset with the side direction).
void FindPathFollowerPathPosition(PathFollower* self)
{
    if (self->path != 0) {
        Vec4 nearest;
        Vec4 tangent;
        Vec4 side;
        PathCurve* curve = self->path->curve;
        if (curve->vt->findNearestNearTime) {
            curve->vt->findNearestNearTime(curve, self->pathTime, &self->pos, 0, &nearest, &tangent, &self->pathTime, 0);
        }
        u128 crossed = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent));
        Vu0::Q(side) = Vu0::DivX(crossed, Vu0::Length(crossed));
        self->pathDistance = self->path->curve->vt->lengthAtTime(self->path->curve, self->pathTime);
        Vu0::StoreX(self->sideOffset, Vu0::Dot(Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(nearest)), Vu0::Q(side)));
    }
}

// Recomputes the collider's frame, then the follower's position on its path.
void RecomputePathFollowerFrame(PathFollower* self)
{
    RecomputeColliderFrame(self);
    FindPathFollowerPathPosition(self);
}

// Captures the collider's pose, as the base collider does.
void CapturePathFollowerPose(PathFollower* self, ColliderPose* pose)
{
    CaptureColliderPose(self, pose);
}

// After the base handling, an activation points the race captions at the vehicle's nitros, lap and
// place and makes it the world's active follower; a deactivation puts a follower in mode 2 back to
// mode 0.
void HandlePathFollowerActivation(PathFollower* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active != 0) {
        CounterCaption* lapCaption = &g_raceLapCaption;
        g_nitroCountCaption.target = &self->nitros;
        CounterCaption* placeCaption = &g_racePlaceCaption;
        lapCaption->target = &self->lap;
        lapCaption->limit = &self->lapCount;
        placeCaption->target = &self->place;
        placeCaption->limit = &self->placeCount;
        SetWorldActiveFollower(self->world, self);
    } else {
        if (self->mode == 2) {
            SetPathFollowerMode(self, 0);
        }
    }
}

// After the base switched-collider handling, on notification 0xE of kind 0x426 counts one for
// the first or the second caption counter (by which follower the notice's link belongs to)
// while both are under their limit.
void HandlePathFollowerNotification(PathFollower* self, s32 code, CountedNotice* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code == 0xE && rec->kind == 0x426) {
        CounterCaption* firstCaption = &g_firstTallyCaption;
        s32 lim = g_pathFollowerTallyGoal;
        if (firstCaption->own < lim) {
            CounterCaption* secondCaption = &g_secondTallyCaption;
            if (secondCaption->own < lim) {
                if (rec->link->owner == self) {
                    firstCaption->own = firstCaption->own + 1;
                } else {
                    secondCaption->own = secondCaption->own + 1;
                }
            }
        }
    }
}

// Gives the follower a path curve: finds its start time and position on it, takes the path length
// and the path length position of every marker that is an item (kind 0).
void SetPathFollowerPath(PathFollower* self, PathCurveObject* path)
{
    self->path = path;
    PathCurve* curve = path->curve;
    if (curve->vt->findNearestPoint) curve->vt->findNearestPoint(curve, &self->pos, 0, 0, 0, &self->pathTime, 0);
    FindPathFollowerPathPosition(self);
    self->sideTarget = self->sideOffset;
    self->pathLength = self->path->curve->vt->endLength(self->path->curve);
    for (s32 i = 0; i < self->markerCount; i++) {
        PathMarker* marker = &self->markers[i];
        if (marker->kind == 0) {
            s32 loc[4];
            GetObjectWorldPosition((BaseObject*)marker->item, (Vec4*)loc);
            PathCurve* itemCurve = self->path->curve;
            if (itemCurve->vt->findNearestPoint) itemCurve->vt->findNearestPoint(itemCurve, (Vec4*)loc, 0, 0, 0, 0, &marker->pathLength);
        }
    }
}

// Sets the follower's second path object and asks its curve for the position along it nearest
// the follower, stored at +0x84C.
void SetPathFollowerSecondPath(u8* self, PathCurveObject* obj)
{
    s32 loc[4];
    PathCurve* inner;

    PathFollower* follower = (PathFollower*)self;
    follower->sidePath = obj;
    inner = obj->curve;
    if (inner->vt->findNearestPoint != 0) {
        inner->vt->findNearestPoint(inner, &follower->pos, 0, (Vec4*)loc, 0, &follower->sidePathTime, 0);
    }
}

// Adds an object as a passive marker (kind 0, at most 16) to the follower's circular marker
// list; with a path set, also asks the path's curve for the object's position along it (stored
// in the marker's pathLength).
void AddPathFollowerEntry(PathFollower* self, void* item)
{
    if (item == 0) {
        return;
    }
    s32 n = self->markerCount;
    if ((u32)n >= 16) {
        return;
    }
    self->markerCount = n + 1;
    PathMarker* marker = &self->markers[n];
    marker->item = item;
    marker->kind = 0;
    // Link it into the circular list after the first marker
    if (self->firstMarker == 0) {
        self->currentMarker = marker;
        self->firstMarker = marker;
        marker->next = marker;
    } else {
        marker->next = self->firstMarker->next;
        self->firstMarker->next = marker;
        marker->index = marker->next->index + 1;
    }
    // Its distance along the path
    if (self->path != 0) {
        Vec4 at;
        GetObjectWorldPosition((BaseObject*)item, &at);
        PathCurve* curve = self->path->curve;
        void (*fn)(PathCurve*, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = curve->vt->findNearestPoint;
        if (fn != 0) {
            fn(curve, &at, 0, 0, 0, 0, &marker->pathLength);
        }
    }
}

// Adds an object as an active marker (kind 1, at most 16) with two floats and two words of
// parameters.
void AddPathFollowerActiveEntry(PathFollower* self, void* item, f32 x, f32 y, s32 b, s32 c) { if (item && (u32)self->markerCount < 16) { PathMarker* marker = &self->markers[self->markerCount]; self->markerCount++; marker->item = item; marker->kind = 1; marker->x = x; marker->y = y; marker->b = b; marker->c = c; } }

// Changes the follower's mode (recording the time of the change); mode 2 also makes it the
// active switched collider.
void SetPathFollowerMode(PathFollower* self, s32 mode)
{
    if (mode != self->mode) {
        // stored through the field's address, which flags the store neither as a member nor as a
        // scalar: a member store is scheduled after the clock's load (docs/toolchain/alias-classes.md)
        *&self->mode = mode;
        self->modeTime = g_gameTime;
        if (mode == 2 && self != GetActiveSwitchedCollider()) {
            ActivateSwitchedCollider(self);
        }
    }
}

// Puts the follower back at the start: lap 1, the first marker, the timers at -10 (long ago) and
// the pace blend recomputed from the level's assist level.
void ResetPathFollower(PathFollower* self)
{
    self->lap = 1;
    self->currentMarker = self->firstMarker;
    self->nitros = 0;
    self->nitroTime = -10.0f;
    self->paceChangeTime = -10.0f;
    self->pushedTime = -10.0f;
    self->placeChangeTime = -10.0f;
    // The pace: the two ends of the pace range blended by the level's assist level
    LevelRecord* rec = g_currentLevel;
    f32 t = ((QuadraticCurve*)&self->paceBlendCurve)->Eval(rec->assistLevel);
    f32 l = g_unitRange.lo;
    f32 h = g_unitRange.hi;
    f32 x;
    if (t < l)
        x = l;
    else if (h < t)
        x = h;
    else
        x = t;
    f32 y = 1.0f - x;
    u8* p630 = self->firstEnd;
    u8* p650 = self->secondEnd;
    u8* p670 = self->blendedEnd;
    Quadword a, b, c, d;
    Quadword a2, b2, c2, d2;
    StoreFloatAsQuadword((u128*)&a, y);
    a2 = a;
    CopyQuadword((u128*)&b, p630);
    b2 = b;
    StoreFloatAsQuadword((u128*)&c, x);
    c2 = c;
    CopyQuadword((u128*)&d, p650);
    d2 = d;
    StoreQuadword((u128*)p670, AddWeightedVectors(a2, b2, c2, d2));
    ((BlendRange*)&self->paceMin)->Blend(y, *(BlendRange*)&self->firstRangeLo, x, *(BlendRange*)&self->secondRangeLo);
    f32 r = ((RangeClamp*)&self->paceMin)->Clamp(*(f32*)p670);
    self->paceTarget = r;
    self->pace = r;
}

LINKER_REMNANT(func_001DB448);

ASM_FUNC(func_001DB460);

// Sets the link offset (0xC) of each of the world's 0x200 hash lists.
void InitWorldHashLists(u8* self)
{
    u32 i;
    for (i = 0; i < 0x200; i++) {
        SetListLinkOffset(&((World*)self)->hashLists[i], 0xC);
    }
}

// Sets up a world's memory: the two big buffers, the contact tables and the many fixed-size slot
// pools (each by its slot size and count), then the world's lists and default values.
void InitWorldPools(World* self)
{
    f32 x;
    InitObject(self);
    SetIopChannel2Setting(self, 0, 0);
    // Buffers, contact tables and the slot pools, each by its slot size and count
    self->sweepAxes = (void*)AllocateFrontMemory(0x4800);
    self->tablePairFlags = AllocateZeroedFrontMemory(0x10000);
    InitContactTables(self);
    InitSlotPool(&self->contactRowPool, 0x10, 0x400);
    InitSlotPool(&self->contactPool, 0xE0, 0x100);
    InitSlotPool(&self->attachRecordPool, 0x10, 0x80);
    InitSlotPool(&self->queuedCallPool, 0x14, 0x400);
    InitSlotPool(&self->effectPool, 0x140, 0x180);
    InitAlignedSlotPool(&self->listedRecordPool, 0x10C0, 0x80);
    InitSlotPool(&self->renderSlotPool, 0x580, 0x20);
    InitSlotPool(&self->animationPlayerPool, 0xEC, 0x100);
    InitSlotPool(&self->attachmentPool, 0xD0, 0x400);
    InitSlotPool(&self->soundRecordPool, 0x90, 0x80);
    InitSlotPool(&self->soundLevelEntryPool, 0xC, 0x20);
    InitSlotPool(&self->walkerHandlePool, 0x40, 0x100);
    InitSlotPool(&self->rangeRecordPool, 0x2E0, 0x20);
    InitSlotPool(&self->delayedMessagePool, 0x70, 0x20);
    InitSlotPool(&self->touchNodePool, 0x8, 0x80);
    InitSlotPool(&self->clockNodePool, 0x14, 0x100);
    self->regroupObjects = (PlacedObject**)AllocateFrontMemory(0x1000);
    // The world's object lists, each by its link's offset in the objects
    SetListLinkOffset(&self->rootObjects, 0x1C);
    SetListLinkOffset(&self->rootPlacedObjects, 0x48);
    SetListLinkOffset(&self->steppedRootObjects, 0x48);
    SetListLinkOffset((ObjectList*)&self->pendingStarts, 0x40);
    SetListLinkOffset((ObjectList*)&self->updatedObjects, 0x414);
    SetListLinkOffset(&self->bodies, 0x2D0);
    SetListLinkOffset(&self->animationPlayers, 0x34);
    SetListLinkOffset(&self->listedAnimationPlayers, 0x34);
    SetListLinkOffset((ObjectList*)&self->endedAnimationPlayers, 0x34);
    SetListLinkOffset(&self->walkerHandles, 0x10);
    SetListLinkOffset(&self->soundRecords, 0x64);
    SetListLinkOffset(&self->soundLevelEntries, 0x4);
    SetListLinkOffset(&self->coneVolumes, 0x410);
    SetListLinkOffset(&self->rangeRecords, 0xB8);
    SetListLinkOffset(&self->delayedMessages, 0x64);
    SetListLinkOffset(&self->objectGroups, 0x2DC);
    SetListLinkOffset(&self->objectCyclers, 0x5DC);
    SetListLinkOffset(&self->pickupList, 0x374);
    SetListLinkOffset(&self->objectGatherers, 0x600);
    SetListLinkOffset(&self->gatherTargets, 0x90);
    SetListLinkOffset(&self->pooledObjects, 0x56C);
    SetListLinkOffset(&self->listedPoints, 0x50);
    SetListLinkOffset(&self->rails, 0x38);
    SetListLinkOffset(&self->listedKeepObjects, 0x38);
    SetListLinkOffset(&self->timedGroups, 0xAF0);
    SetListLinkOffset(&self->registeredListedObjects, 0x630);
    SetListLinkOffset(&self->unregisteredListedObjects, 0x630);
    SetListLinkOffset(&self->worldClockNodes, 0xC);
    SetListLinkOffset(&self->stepClockNodes, 0xC);
    SetListLinkOffset(&self->listedAgents, 0xC10);
    SetListLinkOffset(&self->runningColorFades, 0x34);
    // Defaults: gravity (lighter under the low-gravity code), the fill colour, the sound bank,
    // the timers and the world's value
    x = -1500.0f;
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_LOW_GRAVITY) {
        x = -900.0f;
    }
    SetWorldGravityZ(self, x);
    self->fillRed = 0x10;
    self->fillGreen = 0x10;
    self->fillBlue = 0x40;
    self->lightingParamB = 50.0f;
    self->soundBank = -1;
    self->stagedBank = 0;
    self->deadlineTime = 15.0f;
    self->timerDuration = 180.0f;
    self->value = 1.0f;
    self->valueTarget = 1.0f;
    self->coinsEnabled = 1;
    self->flagBits = 0xF03FFFFF;
}

// Tears down the world's global state before another one loads: switched colliders, the player and
// pad routing, the camera, object lists, sounds, screen resources, the script pools and front
// memory, and clears a range of globals.
void ResetWorldSubsystems(World* world)
{
    if (world != 0) {
        ActivateSwitchedColliderIndex(-1);
        g_switchedColliderCount = 0;
        g_player = 0;
        g_padSelectFlags = 0;
        UpdatePadRouting();
        ClearCameraObjectList(g_camera);
        ClearAimSpotList();
        ClearPointObjectList();
        ClearTargetVectorList();
        ClearObjectLists();
        StopAllSoundsAndWait();
        ResetScreenResources();
        ShutDownScriptValuePools();
        ResetElementStack(&g_elementStack);
        ResetFrontMemory();
        // a field access here changes retail's code: the elements' callback words (onDone, onWarn)
        // are stored packed, and the elements are reached through byte pointers
        u8* coinCaption = (u8*)&g_coinCountCaption;
        u8* timer = (u8*)&g_timerElement;
        g_camera = 0;
        g_coloredTriangleSet = 0;
        g_stepScale = 1.0f;
        ((PackedWord*)(coinCaption + 0x274))->v = 0;
        ((PackedWord*)(timer + 0x280))->v = 0;
        g_controlBlockingElementCount = 0;
        *(s32*)(coinCaption + 0x278) = 0;
        *(s32*)(timer + 0x28C) = 0;
    }
}

// Reads the header of a block from a buffered stream (two ints, a size and a key, in the stream's
// mode) and allocates front memory of that size for the block, adjusting the bytes left to read.
void ReadBufferedBlockHeader(s32 wanted, BufferedStream* self)
{
    s32 load = wanted;
    s32 size;
    s32 key;
    if (self->mode == 1) {
        if (load == 0) {
            ReduceBufferedStreamBytesLeft(self, g_bufferedBlockStart);
            self->bytesToRead -= g_bufferedBlockStart;
        }
        size = ReadBufferedS32(self);
        key = ReadBufferedS32(self);
    } else {
        size = ReadBufferedS32(self);
        key = ReadBufferedS32(self);
        if (key != g_bufferedBlockKey) load = 1;
        if (load == 0) {
            s32 left = self->bytesToRead - g_bufferedBlockStart;
            self->bytesToRead = (load < left) ? left : 0;
        }
    }
    u8* data = (u8*)AllocateFrontMemory(size);
    g_bufferedBlockKey = key;
    g_bufferedBlockSize = size;
    g_bufferedBlockData = data;
    g_bufferedBlockLoad = load;
}

// When a block load is wanted, notes where the block starts, aligns to 16 bytes and reads the
// block's bytes into its buffer.
void ReadBufferedBlockBody(BufferedStream* self)
{
    if (g_bufferedBlockLoad != 0) {
        g_bufferedBlockStart = self->bytesToRead;
        AlignBufferedStreamPosition(self, 0x10);
        ReadBufferedStreamBytes(self, g_bufferedBlockSize, g_bufferedBlockData);
    }
}

// Sets the world's gravity vector to (0, 0, z).
void SetWorldGravityZ(World* self, f32 z)
{
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, z);
}

// For the script built-ins: sets cached voice parameter index to value (SetCachedVoiceParam).
void SetCachedVoiceParamBuiltin(void* self, s32 index, s32 value)
{
    SetCachedVoiceParam(index, value);
}

// For the script built-ins: cached voice parameter index (GetCachedVoiceParam).
s32 GetCachedVoiceParamBuiltin(void* unused, s32 index)
{
    return GetCachedVoiceParam(index);
}

// For the script built-ins: refreshes cached voice parameter index (RefreshCachedVoiceParam).
void RefreshCachedVoiceParamBuiltin(void* unused, s32 index, s32 ignored)
{
    RefreshCachedVoiceParam(index, ignored);
}

// True for an object whose descriptor has flag 2 when the world already holds 0xF7 or more
// bodies and value is 0.
s32 IsWorldBodyLimitReached(World* self, BaseObject* obj, u32 value) { return (obj->desc->flags & 2) && self->bodyCount >= 0xF7 && value == 0; }

// Takes a 16-byte attach record from the world's pool, zeroed.
ColliderAttachment* TakeAttachRecord(World* self)
{
    void* p = TakePoolSlot(&self->attachRecordPool);
    FillMemory(p, 0, 16);
    return (ColliderAttachment*)p;
}

// Gives a chain of attach records (linked through nextOwn) back to the world's attach pool.
void ReleaseAttachRecords(World* self, ColliderAttachment* node)
{
    if (node) {
        do {
            ColliderAttachment* next = node->nextOwn;
            PushFreeSlot(&self->attachRecordPool, node);
            node = next;
        } while (node);
    }
}

// Takes a 0x14-byte call record from the world's pool, zeroed.
void* TakeCallRecord(World* self)
{
    void* p = TakePoolSlot(&self->queuedCallPool);
    FillMemory(p, 0, 0x14);
    return p;
}

// Gives a chain of call records back to the world's call-record pool.
void ReleaseCallRecords(World* self, EffectEndHook* node)
{
    while (node != 0) {
        EffectEndHook* next = node->next;
        PushFreeSlot(&self->queuedCallPool, node);
        node = next;
    }
}

// Queues a call unless an identical one is already waiting in the world's queue.
void AppendQueuedCallOnce(World* self, void* code, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* call = self->queuedCallHead;
    if (call != 0) {
        do {
            if (call->code == code && call->arg == arg && call->secondArg == secondArg && call->thirdArg == thirdArg) {
                return;
            }
            call = call->next;
        } while (call != 0);
    }
    AppendQueuedCall(self, code, arg, secondArg, thirdArg);
}

// Queues a call (code, arg and two more words) at the end of the world's queued-call list, to
// be run by RunQueuedCalls.
void AppendQueuedCall(World* self, void* code, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* call = (QueuedCall*)TakeCallRecord(self);
    call->code = code;
    call->arg = arg;
    call->secondArg = secondArg;
    call->thirdArg = thirdArg;
    if (self->queuedCallTail != 0) self->queuedCallTail->next = call;
    else self->queuedCallHead = call;
    self->queuedCallTail = call;
}

// Removes the queued calls that match: mask bits 1, 2, 4 and 8 say which of the call's code, arg
// and two keys must equal the arguments given.
void RemoveQueuedCalls(World* self, u32 mask, void* code, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* prev = 0;
    QueuedCall* removed = 0;
    QueuedCall* cur = self->queuedCallHead;
    QueuedCall* next;
    s32 bit;

    if (cur != 0) {
        do {
            next = cur->next;
            // A call matches when every field the mask names equals the argument
            bit = 1;
            while (bit < 16) {
                if (mask & bit) {
                    switch (bit) {
                    case 1:
                        if (cur->code != code) goto miss;
                        break;
                    case 2:
                        if (cur->arg != arg) goto miss;
                        break;
                    case 4:
                        if (cur->secondArg != secondArg) goto miss;
                        break;
                    case 8:
                        if (cur->thirdArg != thirdArg) goto miss;
                        break;
                    }
                }
                bit <<= 1;
            }
            // Unlink a match into the removed chain
            if (prev != 0) {
                prev->next = next;
            } else {
                self->queuedCallHead = next;
            }
            if (next == 0) {
                self->queuedCallTail = prev;
            }
            cur->next = removed;
            removed = cur;
            goto advance;
        miss:
            prev = cur;
        advance:
            cur = next;
        } while (cur != 0);
    }
    ReleaseCallRecords(self, (EffectEndHook*)removed);
}

// Runs and releases every call queued on the world (AppendQueuedCall), in order, calling fn
// with the call's arg and two keys.
void RunQueuedCalls(World* self)
{
    while (self->queuedCallHead != 0) {
        QueuedCall* node = self->queuedCallHead;
        if (node == self->queuedCallTail) self->queuedCallTail = 0;
        self->queuedCallHead = node->next;
        node->next = 0;
        node->fn(node->arg, node->secondArg, node->thirdArg);
        ReleaseCallRecords(self, (EffectEndHook*)node);
    }
}

// Walks the list of delayed script calls kept in a script variable of the world: each entry's time
// is reduced by the elapsed time limit, and the ones that have run out are evaluated (their
// expression) and dropped from the list, which is stored back.
void RunDueDelayedScriptCalls(World* self, f32 limit)
{
    ScriptValue a;
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&a);
    InitScriptValue(&q);
    MarkPoolLiveEnds((MarkStacks*)g_markStacks);
    LookupScriptVariable((ScriptScope*)self->scriptScope, self->scopeVariableId, 0, &a);
    ScriptValueNode* n;
    s32 found;
    if (a.tag != 0x1E) {
        goto fin;
    }
    // Count each entry down; run the ones that are due and blank them
    {
        n = a.node;
        found = 0;
        while (n) {
            ScriptValueNode* e = n->node;
            f32 d = e->f - limit;
            if (d <= 0.0f) {
                found = 1;
                EvalScriptExpression(&t, (ScriptValueNode*)e->next, (ScriptScope*)self->scriptScope);
                AssignScriptValue(&q, &t);
                DestroyScriptValue(&t, 2);
                SetScriptValueTag(n, 0);
            } else {
                SetScriptValueFloat(e, d);
            }
            n = n->next;
        }
        if (!found) {
        fin:
            DestroyScriptValue(&q, 2);
            DestroyScriptValue(&a, 2);
            return;
        }
    }
    // Drop the blanked entries and store the list back
    LookupScriptVariable((ScriptScope*)self->scriptScope, self->scopeVariableId, 0, &a);
    {
        ScriptValueNode* head = a.node;
        ScriptValueNode* prev = 0;
        for (n = a.node; n; n = n->next) {
            if (n->tag == 0x1E) {
                prev = n;
            } else if (prev) {
                prev->next = n->next;
            } else {
                head = n->next;
            }
        }
        if (head != a.node) {
            if (head) {
                SetScriptValueChain(&a, head);
            } else {
                SetScriptValueTag(&a, 0);
            }
            AssignScriptVariable(&t, (ScriptScope*)self->scriptScope, self->scopeVariableId, &a);
            DestroyScriptValue(&t, 2);
        }
    }
    DestroyScriptValue(&q, 2);
    DestroyScriptValue(&a, 2);
}

// Takes an 8-byte touch node from the world's pool, zeroed.
TouchedObjectLink* AllocateTouchNode(World* self)
{
    void* p = TakePoolSlot(&self->touchNodePool);
    FillMemory(p, 0, 0x8);
    return (TouchedObjectLink*)p;
}

// Gives a chain of touch nodes back to the world's touch-node pool.
void FreeTouchNodes(World* owner, TouchedObjectLink* node)
{
    while (node != 0) {
        TouchedObjectLink* next = node->next;
        PushFreeSlot(&owner->touchNodePool, node);
        node = next;
    }
}

// Makes n-1 copies of the source object (CreateObjectCopy) in a freshly allocated array and
// records the array and count as the world's next clone batch.
void PushCloneBatch(World* self, void* src, s32 n)
{
    CloneBatch batch;
    s32 i;
    s32 idx;

    batch.count = n - 1;
    if (batch.count > 0) {
        batch.values = (PlacedObject**)AllocateFrontMemory(batch.count * 4);
        for (i = 0; i < batch.count; i++) {
            batch.values[i] = (PlacedObject*)CreateObjectCopy((BaseObject*)src, self, 0);
        }
    }
    idx = self->cloneBatchCount;
    self->cloneBatches[idx] = batch;
    self->cloneBatchCount = idx + 1;
}

// Pops and gives back the last value of the world's clone batch number index.
PlacedObject* PopSpawnedClone(World* self, s32 index) { CloneBatch* s = &self->cloneBatches[index]; s->count--; return s->values[s->count]; }

// A list walk's frame (as ListFrame) that pushes itself and pops itself when it goes.
struct ColliderListWalker {
    ObjectList* list;
    s32* cur;
    s32 step;
    ColliderListWalker* prev;
    ColliderListWalker(ObjectList* l)
    {
        list = l;
        cur = (s32*)&l->head;
        step = l->offset;
        prev = (ColliderListWalker*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~ColliderListWalker() { g_activeListFrames = (ListFrame*)prev; }
    s32 Next()
    {
        s32 n = *cur;
        cur = (s32*)(n + step);
        return n;
    }
};

// Collects the world's colliders whose bounding boxes touch the box between a and b, apart from
// skip and those the filter callback refuses, into a back-memory array (*out), and gives their
// count. Gives none when skip is flagged as not colliding.
void GatherCollidersInBox(World* world, Collider* skip, Vec4* a, Vec4* b, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * 4;
    ColliderListWalker walk((ObjectList*)&world->updatedObjects);
    Collider** cursor = *out = (Collider**)AllocateBackMemory(size);
    if (skip != 0 && ((skip->colliderFlags & 0x80000000000ull) != 0 || (skip->root03()->colliderFlags & 0x40000000000ull) != 0)) {
        goto done;
    }
    {
        Vec4 lo;
        Vec4 hi;
        ScopeMarker scope;
        Vu0::Q(lo) = Vu0::Min(Vu0::Q(*a), Vu0::Q(*b));
        Vu0::Q(hi) = Vu0::Max(Vu0::Q(*a), Vu0::Q(*b));
        Collider* c;
        // Each collider whose box meets the box and that may touch skip both ways: its parts the
        // filter takes (without a filter, those not flagged out)
        while ((c = (Collider*)walk.Next()) != 0) {
            if (c == skip) {
                continue;
            }
            if (c->boundsMin.x > hi.x || c->boundsMax.x < lo.x || c->boundsMin.y > hi.y || c->boundsMax.y < lo.y ||
                c->boundsMin.z > hi.z || c->boundsMax.z < lo.z) {
                continue;
            }
            if (c->root03()->colliderFlags & 0x40000000000ull) {
                continue;
            }
            if (skip != 0) {
                if (skip->desc03()->testMayContact(skip, c) != 0) {
                    continue;
                }
                if (c->desc03()->testMayContact(c, skip) != 0) {
                    continue;
                }
            }
            for (Collider* part = (Collider*)c->parts.head; part != 0; part = (Collider*)part->partLink.next) {
                if (filter != 0) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if ((part->colliderFlags & 0x80000000000ull) != 0) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
done:
    *count = cursor - *out;
}

// Collects the world's colliders whose bounding sphere touches the sphere (center, radius), apart
// from skip and those the filter callback refuses, into a back-memory array (*out), and gives their
// count.
void GatherCollidersInSphere(World* world, Collider* skip, f32 radius, Vec4* center, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * 4;
    ColliderListWalker walk((ObjectList*)&world->updatedObjects);
    Collider** cursor = *out = (Collider**)AllocateBackMemory(size);
    if (skip != 0 && ((skip->colliderFlags & 0x80000000000ull) != 0 || (skip->root03()->colliderFlags & 0x40000000000ull) != 0)) {
        goto done;
    }
    {
        Collider* c;
        // Each collider whose sphere meets the sphere and that may touch skip both ways: its parts
        // the filter takes (without a filter, those not flagged out)
        while ((c = (Collider*)walk.Next()) != 0) {
            if (c == skip) {
                continue;
            }
            Vec4 d;
            ScopeMarker scope;
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(*center), Vu0::Q(c->worldPos));
            f32 dist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(d), Vu0::Q(d)));
            f32 reach = radius + c->outerRadius;
            if (reach * reach < dist) {
                continue;
            }
            if (c->root03()->colliderFlags & 0x40000000000ull) {
                continue;
            }
            if (skip != 0) {
                if (skip->desc03()->testMayContact(skip, c) != 0) {
                    continue;
                }
                if (c->desc03()->testMayContact(c, skip) != 0) {
                    continue;
                }
            }
            for (Collider* part = (Collider*)c->parts.head; part != 0; part = (Collider*)part->partLink.next) {
                if (filter != 0) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if ((part->colliderFlags & 0x80000000000ull) != 0) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
done:
    *count = cursor - *out;
}

// Removes a contact table from the doubly linked list whose head is *head.
void UnlinkContactTable(BodyContactTable* table, BodyContactTable** head)
{
    BodyContactTable* next;
    if (table->next == 0) {
        next = table->prev;
    } else {
        table->next->prev = table->prev;
        next = table->prev;
    }
    if (next != 0) {
        next->next = table->next;
    } else {
        *head = table->next;
    }
}

// Allocates 0x100 contact tables of 16 bytes and links them into a free list.
void InitContactTables(World* self)
{
    void* mem = AllocateZeroedFrontMemory(0x1000);
    self->tables = (BodyContactTable*)mem;
    self->freeTables = (BodyContactTable*)mem;
    for (s32 i = 0; i < 0x100; i++) {
        BodyContactTable* n = (BodyContactTable*)((u8*)self->tables + (i << 4));
        n->prev = (i < 1) ? 0 : n - 1;
        n->next = (i > 0xFE) ? 0 : n + 1;
    }
}

// Puts a contact table at the head of the doubly linked list *head.
void PushContactTable(BodyContactTable* node, BodyContactTable** head)
{
    node->next = *head;
    node->prev = 0;
    if (*head != 0) {
        (*head)->prev = node;
    }
    *head = node;
}

// Moves a table from the world's free list to its used list and gives it to the collider.
BodyContactTable* TakeContactTable(World* owner, Collider* self)
{
    BodyContactTable* n = owner->freeTables;
    UnlinkContactTable(n, &owner->freeTables);
    PushContactTable(n, &owner->usedTables);
    n->owner = self;
    return n;
}

// Frees a body's contact table: for each row it unlinks the matching row of the other body, frees
// the pooled contact chain (clearing the root tries of both bodies unless flag bit 55 is set) and
// returns both rows to the pool.
void ReleaseContactTable(World* owner, BodyContactTable* handle)
{
    // Each row: unlink the other body's mirror row and free the contacts between the two bodies
    ContactRow03* row = handle->head;
    if (row != 0) {
        void* freeList = &owner->contactRowPool;
        do {
            ContactRow03* next = row->next;
            ContactRow03* mirror = UnlinkContactRow(owner, &row->other->contacts->head, handle);
            if (row->head != 0) {
                FreePooledContactChain(owner, row->head);
                if (!(row->other->colliderFlags & (1ULL << 55))) {
                    ClearRootTries(row->other);
                }
                if (!(mirror->other->colliderFlags & (1ULL << 55))) {
                    ClearRootTries(mirror->other);
                }
            }
            mirror->head = 0;
            row->head = 0;
            PushFreeSlot((FreeListPool*)freeList, row);
            PushFreeSlot((FreeListPool*)freeList, mirror);
            row = next;
        } while (row != 0);
    }
    // Clear the table's pair flags with every used table, and put it back on the free list
    handle->head = 0;
    BodyContactTable** hb = &owner->usedTables;
    s32 a3 = handle - owner->tables;
    BodyContactTable* p = *hb;
    if (p != 0) {
        do {
            s32 b = p - owner->tables;
            u8* tab = (u8*)owner->tablePairFlags;
            u8* r1 = tab + (a3 << 8);
            u8* r2 = tab + (b << 8);
            r2[a3] = 0;
            r1[b] = 0;
            p = p->next;
        } while (p != 0);
    }
    handle->owner = 0;
    UnlinkContactTable(handle, hb);
    PushContactTable(handle, &owner->freeTables);
}

// Creates the world's default cone volume objects (class 0x51): one for each bit of
// g_coneVolumeMask, with a colour, three cone angles and levels and a direction taken from the
// g_coneVolume globals; the second has mode 1.
void CreateConeVolumes(World* self)
{
    ConeVolume* p;

    // One cone volume for each bit of the mask, the bit's mode (0 to 3) with the shared colour,
    // angles and levels, and from mode 1 on a position and a range
    if (g_coneVolumeMask[0] & 1) {
        p = (ConeVolume*)CreateTypedRecord(0x51, self, 0, 0x201, -1);
        SetConeVolumeColor(p, (Quad16*)g_coneVolumeColor);
        SetConeVolumeFirstAngle(p, g_coneVolumeFirstAngle);
        SetConeVolumeSecondLevel(p, g_coneVolumeSecondLevel);
        SetConeVolumeSecondAngle(p, g_coneVolumeSecondAngle);
        SetConeVolumeThirdLevel(p, g_coneVolumeThirdLevel);
        SetConeVolumeThirdAngle(p, g_coneVolumeThirdAngle);
        SetConeVolumeDirection(p, (Quad16*)&g_coneVolumeDirection);
    }
    if (g_coneVolumeMask[0] & 2) {
        p = (ConeVolume*)CreateTypedRecord(0x51, self, 0, 0x201, -1);
        SetConeVolumeMode(p, 1);
        SetConeVolumeColor(p, (Quad16*)g_coneVolumeColor);
        SetConeVolumeFirstAngle(p, g_coneVolumeFirstAngle);
        SetConeVolumeSecondLevel(p, g_coneVolumeSecondLevel);
        SetConeVolumeSecondAngle(p, g_coneVolumeSecondAngle);
        SetConeVolumeThirdLevel(p, g_coneVolumeThirdLevel);
        SetConeVolumeThirdAngle(p, g_coneVolumeThirdAngle);
        SetConeVolumeRange(p, (U64P*)g_coneVolumeMode1Range);
        p->desc02()->setPosition(p, (Vec4*)g_coneVolumePosition);
    }
    if (g_coneVolumeMask[0] & 4) {
        p = (ConeVolume*)CreateTypedRecord(0x51, self, 0, 0x201, -1);
        SetConeVolumeMode(p, 2);
        SetConeVolumeColor(p, (Quad16*)g_coneVolumeColor);
        SetConeVolumeFirstAngle(p, g_coneVolumeFirstAngle);
        SetConeVolumeSecondLevel(p, g_coneVolumeSecondLevel);
        SetConeVolumeSecondAngle(p, g_coneVolumeSecondAngle);
        SetConeVolumeThirdLevel(p, g_coneVolumeThirdLevel);
        SetConeVolumeThirdAngle(p, g_coneVolumeThirdAngle);
        SetConeVolumeDirection(p, (Quad16*)&g_coneVolumeDirection);
        SetConeVolumeRange(p, (U64P*)g_coneVolumeMode2Range);
        p->desc02()->setPosition(p, (Vec4*)g_coneVolumePosition);
    }
    if (g_coneVolumeMask[0] & 8) {
        p = (ConeVolume*)CreateTypedRecord(0x51, self, 0, 0x201, -1);
        SetConeVolumeMode(p, 3);
        SetConeVolumeColor(p, (Quad16*)g_coneVolumeColor);
        SetConeVolumeFirstAngle(p, g_coneVolumeFirstAngle);
        SetConeVolumeSecondLevel(p, g_coneVolumeSecondLevel);
        SetConeVolumeSecondAngle(p, g_coneVolumeSecondAngle);
        SetConeVolumeThirdLevel(p, g_coneVolumeThirdLevel);
        SetConeVolumeThirdAngle(p, g_coneVolumeThirdAngle);
        SetConeVolumeDirection(p, (Quad16*)&g_coneVolumeDirection);
        SetConeVolumeRange(p, (U64P*)g_coneVolumeMode3Range);
        p->desc02()->setPosition(p, (Vec4*)g_coneVolumePosition);
    }
}

// Reads a block count and, when the script stream has its extras, skips all but the first of
// that many blocks.
void SkipBufferedBlocks(BufferedStream* self)
{
    s32 n = ReadBufferedU32(self);
    if (g_scriptStreamExtras) {
        s32 i = 1;
        if (i < n) {
            i = n - 1;
            do {
                SkipBufferedBlock(self);
                i--;
            } while (i != 0);
        }
    }
}

// After a world loads, makes extra copies of the first object of two classes (0x58 x 0x23 and 0x56
// x 5) from the world's notifier list, each started in mode 2.
void SpawnListedObjectCopies(World* self)
{
    ClassCopyCount pairs[2] = { { 0x58, 0x23 }, { 0x56, 0x5 } };
    u32 i;
    for (i = 0; i < 2; i++) {
        Pickup* n;
        for (n = (Pickup*)self->pickupList.head; n != 0; n = n->nextPickup) {
            if (n->notPooled == 0 && n->desc->id == pairs[i].classId) {
                break;
            }
        }
        if (n == 0) {
            continue;
        }
        for (s32 k = 0; k < pairs[i].count; k++) {
            Pickup* o = (Pickup*)CreateObjectCopy(n, self, 0);
            o->initialState = 2;
            if (o->desc->postLoad != 0) {
                o->desc->postLoad(o);
            }
            o->desc->start(o);
        }
    }
}

// Loads a level's world from its stream and brings it to a running state. In order:
//  1. resets the assist controller and the script value pools; reads the script stream extras
//     byte and the world's sound bank id, skips a block;
//  2. creates the camera (type 0x6D) and the pools of 10 (type 0x1E) and 0x28 (type 0x4D) helper
//     records, taking each out of its parent's list (slot 3);
//  3. reads the script entry table, the property records, the optional commentary record, the
//     credits text, the optional staged bank, the screen resources and the placed objects;
//  4. loads the sound bank if the id is >= 0, silences volume channel 2 when the world has it off,
//     requests the staged bank and sends the resident images;
//  5. creates the cone volumes if none were read, sets the fill alpha to 0x80, fills the screen
//     clear packet with the world's colour and scales two floats by 1/255 (0.003921569);
//  6. spawns the listed object copies, then runs the queued calls, calls method 0x0F of every
//     object in the main list (rootObjects) that has one, runs the queued calls again, calls method
//     0x10 of every object of that list (walked under a ListFrame so the list may change), and
//     runs the queued calls a third time;
//  7. updates the level-entry assist, resumes the element stack, and when no map screen is
//     current on a level other than 0 reserves 0x80000 bytes of zeroed front memory;
//  8. places the camera, updates the world's contacts, plays the staged bank and starts the
//     world's sound entries.
void LoadWorld(World* self, BufferedStream* s)
{
    Rgba4 color;
    ListFrame walk;
    ListFrame frame;
    s32 i;
    // 1. Script state and the stream's header
    ResetAssistForLevel(&g_assistController);
    InitScriptValuePools();
    g_scriptStreamExtras = ReadBufferedU8(s);
    self->soundBank = ReadBufferedS16(s);
    SkipBufferedBlocks(s);
    // 2. The camera and the pooled helper records
    g_camera = (Camera*)CreateTypedRecord(0x6D, self, 0, 4, -1);
    for (i = 0; i < 10; i++) {
        BaseObject* o = (BaseObject*)CreateTypedRecord(0x1E, self, 0, 0xA, -1);
        o->desc->removeFromParent(o);
    }
    for (i = 0; i < 0x28; i++) {
        BaseObject* o = (BaseObject*)CreateTypedRecord(0x4D, self, 0, 0xB, -1);
        o->desc->removeFromParent(o);
    }
    // 3. The world's data
    LoadScriptEntryTable(self, s);
    ReadPropertyRecords(self, s);
    ReadOptionalBufferedBlock(s, (u8**)&self->commentaryRecord);
    ReadBufferedString(s, (u8**)&self->creditsText);
    ReadOptionalBufferedBlock(s, (u8**)&self->stagedBank);
    LoadScreenResources(s);
    ReadSlotObjects(self, 0, s);
    ReadBufferedBlockBody(s);
    // 4. Sounds and the resident images
    if (self->soundBank >= 0) {
        EnsureSoundBankLoaded(self->soundBank);
    }
    if (self->volumeChannel2On == 0) {
        SilenceVolumeChannel2();
    }
    RequestStagedBank(self->stagedBank);
    SendResidentImages();
    // 5. Cone volumes and lighting defaults
    if (IsListEmpty(&self->coneVolumes) != 0) {
        CreateConeVolumes(self);
    }
    self->fillAlpha = 0x80;
    color = self->fillColor;
    FillScreenColor(g_screenClearPacketA, &color, 0);
    self->lightingParamB *= 0.003921569f;
    self->lightingParamA *= 0.003921569f;
    // 6. Set every object up and start it, running the calls each step queues
    SpawnListedObjectCopies(self);
    RunQueuedCalls(self);
    for (BaseObject* o = (BaseObject*)self->rootObjects.head; o != 0; o = o->next) {
        if (o->desc->postLoad != 0) {
            o->desc->postLoad(o);
        }
    }
    RunQueuedCalls(self);
    ObjectList* list = &self->rootObjects;
    frame.list = list;
    frame.offset = list->offset;
    frame.prev = g_activeListFrames;
    g_activeListFrames = &frame;
    BaseObject* head = *(BaseObject**)frame.list;
    frame.link = (u8*)head + frame.offset;
    BaseObject* h = head;
    while (h != 0) {
        h->desc->start(h);
        BaseObject* nx = *(BaseObject**)frame.link;
        frame.link = (u8*)nx + frame.offset;
        h = nx;
    }
    g_activeListFrames = frame.prev;
    RunQueuedCalls(self);
    // 7. and 8. The assist level, the element stack, the camera and the world's sounds
    ApplyLevelEntryAssist(&g_assistController);
    ResumeElementStackState(&g_elementStack);
    if (g_mapScreenList.current == 0 && g_saveData->episodeIndex != 0) {
        AllocateZeroedFrontMemory(0x80000);
    }
    UpdateCameraLocation(g_camera);
    UpdateWorldContacts(self, 0);
    PlayStagedBank(self->stagedBank);
    StartWorldSoundEntries(self);
}

// Clips the segment of two 4-component points against the six planes of the clip volume, moving an
// end that is outside onto the plane. Returns 0 when the whole segment is outside, 1 otherwise.
s32 ClipSegmentToPlanes(ClipPoint* pts)
{
    u32 i;
    for (i = 0; i < 6; i++) {
        const ClipPlane* pl = &g_clipVolumePlanes[i];
        f32 d[2];
        s32 k;
        for (k = 0; k < 2; k++) {
            d[k] = pts[k].x * pl->x + pts[k].y * pl->y + pts[k].z * pl->z + pts[k].w * pl->w;
        }
        // Both ends inside this plane: on to the next; both outside: nothing is left
        if (d[0] >= 0.0f && d[1] >= 0.0f) {
            continue;
        }
        if (d[0] < 0.0f && d[1] < 0.0f) {
            return 0;
        }
        // Move the end outside onto the plane
        f32 t = d[1] / (d[1] - d[0]);
        if (d[0] >= 0.0f) {
            f32 u = 1.0f - t;
            pts[1].x = t * pts[0].x + u * pts[1].x;
            pts[1].y = t * pts[0].y + u * pts[1].y;
            pts[1].z = t * pts[0].z + u * pts[1].z;
            pts[1].w = t * pts[0].w + u * pts[1].w;
        } else {
            f32 u = 1.0f - t;
            pts[0].x = t * pts[0].x + u * pts[1].x;
            pts[0].y = t * pts[0].y + u * pts[1].y;
            pts[0].z = t * pts[0].z + u * pts[1].z;
            pts[0].w = t * pts[0].w + u * pts[1].w;
        }
    }
    return 1;
}

// Draws a line between two points: both are transformed by the object's matrix at +0x100 (w set to
// 1), clipped by ClipSegmentToPlanes, and, if any of it is left, projected and drawn in the colour
// c.
void DrawProjectedLine(ClipPoint* a, ClipPoint* b, PackedColor* c, u8* obj, s32 k)
{
    SegmentFrame L;
    ClipPoint* base;
    ClipPoint* p;
    s32 n;

    base = &L.buf[2];

    // Both ends, with w 1, into clip space by the object's matrix
    L.buf[0] = *a;
    L.buf[0].w = 1.0f;
    L.buf[1] = *b;
    L.buf[1].w = 1.0f;

    p = base;
    n = 1;
    do {
        // the object's class is not known: its 4x4 matrix starts at 0x100
        *(UQuadword*)p = TransformVector4(obj + 0x100, *(UQuadword*)(p - 2));
        n--;
        p++;
    } while (n >= 0);

    if (ClipSegmentToPlanes(base) != 0) {
        void* tp = &L.tmp;
        // Divide by w and map to the screen
        ClipPoint* q = base;
        n = 1;
        do {
            f32 r = 1.0f / q->w;
            q->x = q->x * r * g_projectionScale.x + g_projectionOffset.x;
            q->y = q->y * r * g_projectionScale.y + g_projectionOffset.y;
            q->z = q->z * r * g_projectionScale.z + g_projectionOffset.z;
            n--;
            q++;
        } while (n >= 0);
        L.tmp = *c;
        DrawLineSegment(*(s32*)&L.buf[2].x, *(s32*)&L.buf[2].y, *(s32*)&L.buf[2].z,
                      *(s32*)&L.buf[3].x, *(s32*)&L.buf[3].y, *(s32*)&L.buf[3].z,
                      tp, k);
    }
}

// Draws a curve through four control points as 9 projected line segments (10 samples) in the
// colour a4 points to.
void DrawProjectedCurve(void* a0, void* a1, void* a2, void* a3, void* a4, u8* obj, s32 unused6, f32 x)
{
    CurveFrame L;
    CurveSample* p;
    CurveSample* q;
    u32 i;

    SampleCurvePoints(x, (const Vec4*)a0, (const Vec4*)a1, (const Vec4*)a2, (const Vec4*)a3, 10, (CurvePoint*)L.pts, 0.0f, x);
    i = 1;
    q = &L.pts[1];
    p = &L.pts[0];
    do {
        L.c = *(PackedCurveColor*)a4;
        DrawProjectedLine((ClipPoint*)p, (ClipPoint*)q, (PackedColor*)&L.c, obj, 1);
        i++;
        q++;
        p++;
    } while (i < 10);
}

// Sets the world's first lighting parameter and notes the frame it changed in.
void SetWorldLightingParamA(World* self, f32 v)
{
    self->lightingParamA = v;
    g_lightingChangeFrame = g_frameCount;
}

// Sets the world's second lighting parameter and notes the frame it changed in.
void SetWorldLightingParamB(World* self, f32 v)
{
    self->lightingParamB = v;
    g_lightingChangeFrame = g_frameCount;
}

// Sets the world's sound level, forces the previous-level cache to refresh and sends the
// rounded level to the IOP.
void SetWorldSoundLevel(void* self, f32 x)
{
    World* s = (World*)self;

    s->soundLevel = x;
    g_previousSoundLevel = -100;
    SetVolumeChannelFactor(7, 1, 1.0f);
    SendIopSoundLevel((s32)(s->soundLevel + 0.5f));
}

// Script built-ins: what the level with the id has done (LevelFlag bits of its record).
s32 IsLevelVisited(void* unused, s32 id)
{
    return GetLevelRecordFlags(id) & LEVEL_FLAG_VISITED;
}

// Whether the level with the id has its treasure key found.
s32 IsKeyFound(void* unused, s32 id)
{
    return GetLevelRecordFlags(id) & LEVEL_FLAG_KEY;
}

// Whether the level with the id has its vault opened.
s32 IsVaultOpened(void* unused, s32 id)
{
    return GetLevelRecordFlags(id) & LEVEL_FLAG_VAULT;
}

// Whether the level with the id has its Master Thief Sprint beaten.
s32 IsSprintBeaten(void* unused, s32 id)
{
    return GetLevelRecordFlags(id) & LEVEL_FLAG_SPRINT;
}

// The three below (script built-ins) answer whether a goal of a level is open: the level with the
// id has the goal, and the current level has done every goal it has before it, in the game's
// order (visited, key, vault, sprint). The sprint's is how the game decides a Master Thief Sprint
// can be started (InitCommentaryPromptElement); that the key's and the vault's gate those goals
// the same way is an inference.
s32 IsKeyUnlocked(World* unused, s32 id)
{
    s32 one = 1;
    u32 has = GetLevelFlags(id);
    s32 open = 0;
    if (has & LEVEL_FLAG_KEY) open = (g_currentLevel->flags & LEVEL_FLAG_VISITED) ? one : 0;
    return open;
}

// The vault: the level has one, and the current level has done whichever of the visit and key
// goals the level has.
s32 IsVaultUnlocked(void* unused, s32 id)
{
    u32 has = GetLevelFlags(id);
    u32 needed = has & (LEVEL_FLAG_VISITED | LEVEL_FLAG_KEY);
    s32 open = 0;
    if (has & LEVEL_FLAG_VAULT) {
        LevelRecord* level = g_currentLevel;
        u32 done = (u32)level->flags;
        open = ((needed & done) ^ needed) < 1;
    }
    return open;
}

// The sprint: the level has one, and the current level has done every earlier goal the level has.
s32 IsSprintUnlocked(void* unused, s32 id)
{
    u32 has = GetLevelFlags(id);
    u32 needed = has & (LEVEL_FLAG_VISITED | LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT);
    s32 open = 0;
    if (has & LEVEL_FLAG_SPRINT) {
        LevelRecord* level = g_currentLevel;
        u32 done = (u32)level->flags;
        open = ((needed & done) ^ needed) < 1;
    }
    return open;
}

// Stores value under key in the first of the four slots of the level entry obj, reusing the
// slot that already has that key and otherwise the first free one.
void SetEntrySlotValue(void* self, s32 obj, s32 key, s32 value)
{
    EntrySlotTable* t = (EntrySlotTable*)GetLevelRecord(obj);
    if (t) {
        EntrySlot* found = 0;
        for (u32 i = 0; i < 4; i++) {
            EntrySlot* p = &t->slots[i];
            if (found == 0 && p->key == 0) {
                found = p;
                continue;
            }
            if (p->key == key) {
                found = p;
                break;
            }
        }
        if (found) {
            found->key = key;
            found->value = value;
        }
    }
}

// The value stored under key in the four slots of the level entry obj, or 0.
s32 GetEntrySlotValue(void* self, s32 obj, s32 key)
{
    EntrySlotTable* t = (EntrySlotTable*)GetLevelRecord(obj);
    if (t != 0) {
        EntrySlot* p = t->slots;
        for (u32 i = 0; i < 4; i++) {
            if (p->key == key) {
                return p->value;
            }
            p++;
        }
    }
    return 0;
}

// Whether the episode has been visited (one of its levels entered).
s32 IsEpisodeVisited(void* unused, s32 episode)
{
    return g_saveData->episodes[episode].flags & EPISODE_FLAG_VISITED;
}

// Whether the episode's boss is beaten (MarkBossBeaten).
s32 IsBossBeaten(void* unused, s32 episode)
{
    return g_saveData->episodes[episode].flags & EPISODE_FLAG_BOSS_BEATEN;
}

// For the script built-ins: recomputes the save's completion percentage.
s32 RecomputeSaveCompletion(void* self)
{
    return ComputeCompletionPercent(g_saveData);
}

// Picks a random count between a and b and, if it is not 0, scatters that many coins (type
// 0x58) around the point c in the current world.
void ScatterRandomCoins(void* unused, s32 a, s32 b, void* c)
{
    s32 r = RandomIntInRange(a, b);
    if (r != 0) {
        ScatterPickups(g_currentWorld, PICKUP_CLASS_COIN, (Vec4*)c, r, 0);
    }
}

// For the script built-ins: sets the assist level (SetAssistLevel).
void SetScriptAssistLevel(f32 level)
{
    SetAssistLevel(&g_assistController, level);
}

// For the script built-ins: the current level's assist level.
void GetScriptAssistLevel(void* unused, f32* out)
{
    *out = g_currentLevel->assistLevel;
}

// Clamps level to the unit range and stores it in the current entry.
void SetScriptExtraLifeMeter(void* unused, f32 level)
{
    f32 r = ClampToRange(&g_unitRange, level);
    g_currentLevel->extraLifeMeter = r;
}

// For the script built-ins: the current level's extra-life meter.
void GetScriptExtraLifeMeter(void* unused, f32* out)
{
    *out = g_currentLevel->extraLifeMeter;
}

// Counts one more hold on the pad-select flag; the first hold sets pad select flag 2.
void AcquirePadSelectFlag(World* a0)
{
    s32 n = a0->padSelectHolds + 1;
    a0->padSelectHolds = n;
    if (n == 1) {
        SetPadSelectFlags(2);
    }
}

// Drops one hold on the pad-select flag; when the count reaches 0, pad select flag 2 is
// cleared.
void ReleasePadSelectFlag(World* self)
{
    s32 v = self->padSelectHolds - 1;
    self->padSelectHolds = v;
    if (v == 0) {
        ClearPadSelectFlags(2);
    }
}

// Whether anything holds the pad-select flag (AcquirePadSelectFlag).
s32 IsPadSelectFlagHeld(World* self) { return self->padSelectHolds > 0; }

// For the script built-ins: whether there is a streamed voice (HasStreamVoice).
void GetHasStreamVoice(void* self, s32* out)
{
    *out = HasStreamVoice();
}

// Sets both the world's value and its target to v, so there is no transition.
void SetWorldValueAndTarget(World* self, f32 v)
{
    self->valueTarget = v;
    self->value = v;
}

// Sets the target the world's value moves toward (StepWorldValueTowardTarget).
void SetWorldValueTarget(World* self, f32 value) { self->valueTarget = value; }

// Pops the element stack when the active step sequence is in mode 1 or 2 and not in state 4.
void PopActiveSequenceElement(World* world)
{
    StepSequence* ctx = g_activeStepSequence;
    if (ctx != 0 && ctx->state != 4) {
        u32 t = (u32)(ctx->mode - 1);
        if (t < 2) PopStackElement(&g_elementStack);
    }
}

// Stores a2 as the pause menu's page word and shows page a1 of its layer.
void ShowPauseMenuPageWith(void* unused, s32 a1, s32 a2)
{
    s32 saved = a1;
    // a field access here changes retail's code (the pause menu element's word 0x280, f280, stored packed)
    u8* p = (u8*)&g_pauseMenuElement;
    ((PackedPageWord*)(p + 0x280))->v = a2;
    SetPauseMenuLayerPage(&g_pauseMenuElement, 0, saved);
}

// Counts one more hold on the letterbox element; the first hold shows it with a hold time of 0.
void ShowCountedScreenElement(World* self)
{
    if (++self->elementHolds == 1) {
        SetScreenElementHoldTime(&g_letterboxElement, 0.0f);
        g_letterboxElement.vt->show(&g_letterboxElement);
    }
}

// Drops one hold on the letterbox element; when the count reaches 0 it is hidden.
void HideCountedScreenElement(World* self)
{
    if (--self->elementHolds == 0) {
        g_letterboxElement.vt->hide(&g_letterboxElement);
    }
}

LINKER_REMNANT(func_001DDBF0);

// For the script built-ins: pushes a sound level (PushSoundLevel).
void* PushSoundLevelBuiltin(void* self, s32 p)
{
    return PushSoundLevel(p);
}

// For the script built-ins: removes a sound level and recomputes the level in force.
void RemoveSoundLevelBuiltin(void* unused, void* p)
{
    RemoveSoundLevelAndRecompute((SoundLevelEntry*)p);
}

// Makes an object the world's active follower (NotifyWorldActiveFollower calls it).
void SetWorldActiveFollower(World* self, void* v)
{
    self->activeFollower = v;
}

// Calls slot 50 of the active follower's method table, if there is a follower and a method.
void NotifyWorldActiveFollower(World* self)
{
    ActiveFollowerChild* p = (ActiveFollowerChild*)self->activeFollower;
    if (p != 0) {
        ActiveFollowerFn fn = p->vtbl[50];
        if (fn != 0) {
            fn(p);
        }
    }
}

// Sets bit number bit of the world's flag bits.
void SetWorldFlagBit(World* self, s32 bit)
{
    s32 m = 1;
    m <<= bit;
    self->flagBits |= m;
}

// Clears bit number bit of the world's flag bits.
void ClearWorldFlagBit(World* self, s32 bit)
{
    s32 m = 1;
    m <<= bit;
    self->flagBits &= ~m;
}

// Script properties: the lucky charms Sly wears and his lives (object_host_functions.cpp).
void GetSavedLuckyCharms(void* unused, s32* out)
{
    *out = g_saveData->luckyCharms;
}

// The lives Sly has.
void GetSavedLives(void* unused, s32* out)
{
    *out = g_saveData->lives;
}
