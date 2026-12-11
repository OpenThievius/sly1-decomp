// SPDX-License-Identifier: CC0-1.0
// From 0x1D9AC8 to 0x1DDCE0: the rest of class 0x19 (contacts, update, control, screen elements),
// the world (class 0x6C) and its script functions. Its .data runs from 0x275600 to the zeroed
// globals g_currentWorld to g_levelImageTailBytes that close it; its .rodata is the pairs of
// FillPickupDropPool (0x24DC98 to 0x24DCA8). Its end is an edge retail proves. Its start is a choice:
// the cut after path_follower_helpers.cpp (that file's head), which no boundary signal shows. It reads
// g_pathFollowerTallyGoal and g_nitroCooldown, which path_follower.cpp defines. Its name is ours, after its largest
// family, the world and its script functions; it opens with the rest of the path follower.
#include "common.h"
#include "sound_volume_channel.h"
#include "class_id.h"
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
#include "functions/climbable.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/pickup.h"
#include "functions/script_builtins.h"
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
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "quadratic_curve.h"
#include "path_race.h"
#include "agent_state.h"
#include "attachment.h"
#include "playing_sound.h"
#include "range_record.h"
#include "timed_object.h"
#include "world_listed_object.h"
#include "state_walker.h"
#include "key_record.h"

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
    void Blend(f32 firstWeight, const BlendRange& first, f32 secondWeight, const BlendRange& second)
    {
        lo = firstWeight * first.lo + secondWeight * second.lo;
        hi = firstWeight * first.hi + secondWeight * second.hi;
    }
};
struct RangeClamp {
    f32 lo;
    f32 hi;
    f32 Clamp(f32 value)
    {
        if (value < lo)
            return lo;
        if (hi < value)
            return hi;
        return value;
    }
};

// The four key/value slots after offset 0x44 of a level entry (SetEntrySlotValue, GetEntrySlotValue).
struct EntrySlot { s32 key; s32 value; };
struct EntrySlotTable { u8 pad[0x44]; EntrySlot slots[4]; };

struct ActiveFollowerChild { ActiveFollowerFn* vtbl; };

struct __attribute__((aligned(16))) CurveSample { s32 v[4]; };
struct __attribute__((packed)) PackedCurveColor { s32 v; };
struct CurveFrame { CurveSample pts[10]; PackedCurveColor c; };

struct __attribute__((aligned(16))) ClipPoint { f32 x, y, z, w; };
struct __attribute__((packed)) PackedColor { s32 v; };
struct SegmentEnd { f32 x, y, z; };
struct SegmentFrame { ClipPoint buf[4]; PackedColor tmp; };

// How many copies FillPickupDropPool makes of the first object of a class.
struct ClassCopyCount { s32 classId; s32 count; };

// The path follower's sounds.
#define SOUND_NITRO_BOOST 0x5A              // a nitro is spent
#define SOUND_NITRO_REFUSED 0x73            // Square with no nitro, or too soon after the last

// What Square sends the walker of a tally-kind follower to [inference: its attack].
#define PATH_FOLLOWER_WALKER_KEY_SQUARE 0x485

// The masked collider (its id) whose breaking (OBJECT_NOTIFY_MASKED_BROKEN) scores one for a
// tally-kind follower's side.
#define TALLY_NOTICE_KIND 0x426

// The most markers a path follower keeps (PathFollower::markers).
#define PATH_FOLLOWER_MAX_MARKERS 16

// The bodies a world holds before IsWorldBodyLimitReached refuses colliders.
#define WORLD_BODY_LIMIT 0xF7

extern u8 g_markStacks[];
extern s32 g_switchedColliderCount;
extern ColoredTriangleSet* g_coloredTriangleSet;
extern f32 g_stepScale;
extern s32 g_waitingSequenceCount;
extern SegmentEnd g_projectionScale;
extern SegmentEnd g_projectionOffset;
extern s32 g_movieChecksumFailed;
extern float g_nitroCooldown;
extern s32 g_pathFollowerTallyGoal;
extern u8 g_frameClearPacket[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void SetMusicParam(s32 index, s32 value);
void ReadBackMusicParam(s32 index, s32 unused);
void UpdateColliderBounds(Collider* self);
void SetWorldActiveFollower(World* self, void* follower);
void SetPathFollowerMode(PathFollower* self, s32 mode);
void SetIopChannel2Setting(World* self, s32 a, s32 b);
void InitContactTables(World* self);
void SetWorldGravityZ(World* self, f32 z);
s32 GetMusicParam(s32 index);
void StopAllSoundsAndWait(void);
Quadword AddWeightedVectors(Quadword firstWeight, Quadword first, Quadword secondWeight, Quadword second);
SoundLevelEntry* PushSoundLevel(s32 level);
void RemoveSoundLevelAndRecompute(SoundLevelEntry* entry);
void SetPauseMenuLayerPage(PauseMenu* self, s32 mode, s32 value);
s32 HasStreamVoice(void);
void SetVolumeChannelFactor(s32 row, s32 column, f32 value);
void AppendQueuedCall(World* self, void* code, void* arg, s32 secondArg, s32 thirdArg);
s32 EnsureSoundBankLoaded(s32 bank);
void SilenceLevelMusic(void);
void LoadLevelMusic(KeyRecord* self);
void StartLevelMusic(void* self);
void StartWorldSoundEntries(World* self);
#ifdef VERSION_EU
extern char g_emptyText[];
#endif

f32 g_pushVelocity[4] = { 2000.0f, 0.0f, 2000.0f, 0.0f };
f32 g_pushVelocityShare = 0.5f;
f32 g_pushSpinScale = 0.00200000009f;
f32 g_pathFollowerGripMinSpeed = 800.0f;
f32 g_wheelAttachRamp[4] = { 2000.0f, 0.0f, 0.150000006f, 0.0f };
#ifdef VERSION_EU
// PAL only: the text table, a wide string per entry (LoadTextTable, GetTextTableEntry).
s32* g_textTableEntries = 0;
#endif
// One word: PAL puts g_textTableEntries just before it and the next vector's alignment after it.
s32 g_coneVolumeMask = 1;
Vec4 g_coneVolumeColor = { 0.0f, 255.0f, 255.0f, 0.0f };
f32 g_coneVolumeFirstAngle = 0;
f32 g_coneVolumeSecondLevel = 255.0f;
f32 g_coneVolumeSecondAngle = 240.0f;
f32 g_coneVolumeThirdLevel = 0;
f32 g_coneVolumeThirdAngle = 180.0f;
Vec4 g_coneVolumeDirection = { -0.2f, 0.3f, -1.0f, 0.0f };
f32 g_coneVolumePosition[4] = { 100.0f, -150.0f, 500.0f, 0.0f };
f32 g_coneVolumeMode1Range[2] = { 500.0f, 2500.0f };
f32 g_coneVolumeMode2Range[2] = { 500.0f, 2500.0f };
f32 g_coneVolumeMode3Range[2] = { 500.0f, 2500.0f };
#ifdef VERSION_EU
// PAL only: the record GetLoadedKeyRecord returns for an id past the loaded ones.
KeyRecord g_emptyKeyRecord = { 0 };
#endif
Vec4 g_clipVolumePlanes[6] = {
    { 1.0f, 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f },
    { 0.0f, -1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f, 1.0f }
};
World* g_currentWorld = 0;
u32 g_scriptStreamExtras = 0;
// The level's image data and its header (ReadLevelFileHeader, ReadLevelImageData).
u8* g_levelImageData = 0;
#ifdef VERSION_EU
// PAL only: the text table's entries (LoadTextTable sets it, GetTextTableEntry bounds by it).
s32 g_textTableCount = 0;
#endif
s32 g_levelImageDataWanted = 0;
s32 g_levelImageDataSize = 0;
s32 g_levelImageDataKey = 0;
s32 g_levelImageTailBytes = 0;
#ifdef VERSION_EU
// PAL only: the 14 key records LoadWorld reads from the world's stream (GetLoadedKeyRecord).
const char* g_loadedKeyRecords[14] = { 0 };
#endif

// The key the race's walker heads for, or the one it stands at when it heads for none.
static inline s32 GetRaceWalkerKey(StateWalker* walker)
{
    s32 key;
    GetStateWalkerTargetKey(walker, &key);
    if (key == -1) {
        GetStateWalkerCurrentKey(walker, &key);
    }
    return key;
}

// Class 0x19, after its update: for each contact of the follower with a body it has not pushed
// yet, gives that body a push (g_pushVelocity turned into the follower's frame plus a share of the
// follower's own velocity) and a spin from it, and records it as pushed; then gives the contacts
// back to the world's pool. A pushed vehicle notes the time, a pushed guard is hurt.
void ProcessPathFollowerContacts(PathFollower* self)
{
    Vec4 push;
    Vec4 spin;
    if (self->contacts == 0) {
        return;
    }
    for (BodyContact* contact = self->contacts; contact != 0; contact = contact->next) {
        s32 otherEnd = contact->end[0].body == (Collider*)self;
        Collider* other = contact->end[otherEnd].body;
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
        if ((u32)self->pushedCount < sizeof(self->pushed) / sizeof(self->pushed[0])) {
            self->pushed[self->pushedCount++] = other;
        }
        if (IsObjectOfKind(other, CLASS_PATH_FOLLOWER)) {
            ((PathFollower*)other)->pushedTime = g_gameClock.time;
        } else if (IsObjectOfKind(other, CLASS_AGENT)) {
            ChangeAgentState((Agent*)other, AGENT_STATE_HURT, 0);
        }
    }
    FreePooledContactChain(self->world, self->contacts);
    self->contacts = 0;
}

// Class 0x19's per-frame update: updates it as a switched collider; following its path (mode 1)
// it sets its pace, moves along the path and aims its heading, idle (mode 0) it wants no speed;
// in every mode its sound, steering, wheel particles, markers and contacts. Notes when it is
// upright, and outside idle clears its root's rest count.
void UpdatePathFollower(PathFollower* self, f32 dt)
{
    s32 markerPassed = 0;
    UpdateSwitchedCollider(self, dt);
    if (self->mode != PATH_FOLLOWER_MODE_PATH) {
        if (self->mode < PATH_FOLLOWER_MODE_PAD) {
            if (self->mode == PATH_FOLLOWER_MODE_IDLE) {
                self->targetSpeed = 0;
            }
        }
    } else {
        UpdatePathFollowerPace(self);
        AdvancePathFollowerAlongPath(self, &markerPassed);
        ComputePathFollowerHeadingTarget(self);
    }
    UpdatePathFollowerSound(self, dt);
    SteerPathFollower(self);
    EmitPathFollowerWheelParticles(self);
    AdvancePathFollowerEntry(self, markerPassed);
    ProcessPathFollowerContacts(self);
    // Upright: its up axis more than 60 degrees above the horizontal
    if (self->rot.r[2].z > 0.5f) {
        self->uprightTime = g_gameTime;
    }
    if (self->mode != PATH_FOLLOWER_MODE_IDLE) {
        ResetRootRestFrames(self);
    }
}

// Class 0x19's pad control: the heading from the stick, and driven by the pad (mode 2) the
// speed from the stick and Square's action by kind; a zone's speed limit; then the contest by
// kind: a race's place among the vehicles, or a tally contest's end.
void ControlPathFollower(PathFollower* self, PadRecord* pad, f32 dt)
{
    // The heading: toward the stick (camera-relative), or kept as it is; the path drives it in
    // mode 1
    if (self->mode != PATH_FOLLOWER_MODE_PATH) {
        if (0.0f < pad->stickMagnitude) {
            ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->targetHeading);
        } else {
            self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
        }
    }
    // Driven by the pad: the speed from the stick (cut when the movie checksum failed), and Square
    // for the kind's action
    if (self->mode == PATH_FOLLOWER_MODE_PAD) {
        self->targetSpeed = self->maxSpeed * pad->stickMagnitude;
        if (g_movieChecksumFailed != 0) {
            self->targetSpeed = self->targetSpeed * 0.4f;
        }
        if ((pad->pressed & PAD_BUTTON_SQUARE) != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
            switch (self->kind) {
            case PATH_FOLLOWER_KIND_RACE:
                // A nitro, at most one per g_nitroCooldown; with none, a refusal sound
                if (self->nitros > 0 && g_nitroCooldown < g_gameTime - self->nitroTime) {
                    UseNitro(self);
                    StartSoundEffect(SOUND_NITRO_BOOST, 0, 0, 0, 0.0f, 0.0f, 2.0f, -0.25f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(SOUND_NITRO_REFUSED, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                }
                break;
            case PATH_FOLLOWER_KIND_TALLY:
                // Its walker's Square state; it may push every body again
                if (self->walkerGraph != 0) {
                    SetStateWalkerTarget(self->walker, PATH_FOLLOWER_WALKER_KEY_SQUARE);
                    self->pushedCount = 0;
                }
                break;
            case PATH_FOLLOWER_KIND_PLAIN:  // a plain follower has no action
                break;
            }
        }
    }
    HandleStepSequenceSkipButtons(self, pad);
    // A zone limits the speed
    if (self->activeZone != 0) {
        self->targetSpeed = self->activeZone->maxSpeed <? self->targetSpeed;
    }
    // The contest, by kind
    switch (self->kind) {
    // A race: while it is on, the place from the vehicles ahead, changed at most twice a second
    case PATH_FOLLOWER_KIND_RACE: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, 0);
        if (graph != 0) {
            s32 key = GetRaceWalkerKey((StateWalker*)graph->walkers.head);
            if (key <= RACE_KEY_RIVAL_FINISHED) {
                if (key >= RACE_KEY_RACING && 0.5f < g_gameClock.time - self->placeChangeTime && self->path != 0) {
                    PathFollower* vehicles[16];
                    s32 vehicleCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, CLASS_PATH_FOLLOWER, 0, 16, vehicles);
                    s32 place = 1;
                    for (s32 i = 0; i < vehicleCount; i++) {
                        if (self != vehicles[i] && IsPathFollowerAhead(vehicles[i], self) != 0) {
                            place++;
                        }
                    }
                    if (place != self->place || vehicleCount != self->placeCount) {
                        self->place = place;
                        self->placeCount = vehicleCount;
                        self->placeChangeTime = g_gameClock.time;
                    }
                }
            }
        }
        break;
    }
    // A tally contest: the first tally to reach the goal wins the race; the second loses it and
    // raises the assist level
    case PATH_FOLLOWER_KIND_TALLY: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, 0);
        if (graph != 0) {
            StateWalker* walker = (StateWalker*)graph->walkers.head;
            if (GetRaceWalkerKey(walker) == RACE_KEY_RACING) {
                if (g_firstTallyCaption.own >= g_pathFollowerTallyGoal) {
                    SetStateWalkerTarget(walker, RACE_KEY_WON);
                } else if (g_secondTallyCaption.own >= g_pathFollowerTallyGoal) {
                    SetStateWalkerTarget(walker, RACE_KEY_LOST);
                    RaiseAssistForFailure(&g_assistController, 1.0f);
                }
            }
        }
        break;
    }
    case PATH_FOLLOWER_KIND_PLAIN:  // nor a contest
        break;
    }
}

// Class 0x19's screen elements, each frame: a race shows its nitro, lap and place captions
// while the race is on, a tally contest its two tallies, either only while menus and fades are
// clear; the others are hidden.
void UpdatePathFollowerScreenElements(PathFollower* self)
{
    s32 showRace = 0;
    s32 showTally = 0;
    switch (self->kind) {
    case PATH_FOLLOWER_KIND_RACE: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, 0);
        if (graph != 0) {
            s32 key = GetRaceWalkerKey((StateWalker*)graph->walkers.head);
            if (key <= RACE_KEY_RIVAL_FINISHED) {
                if (key >= RACE_KEY_RACING) {
                    showRace = AreMenusAndFadeClear();
                }
            }
        }
        break;
    }
    case PATH_FOLLOWER_KIND_TALLY:
        showTally = AreMenusAndFadeClear();
        break;
    }
    if (showRace != 0) {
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

// A wheel's radius: the front pair (wheels 0, 1) and the rear pair (2, 3) have their own.
static inline f32 WheelRadius(PathFollower* self, s32 frontPair)
{
    return frontPair ? self->frontWheelRadius : self->rearWheelRadius;
}

// Class 0x19's collision with another collider. Ground for its wheels (colliderFlags bit 55, or a
// player-flagged class): each wheel sweeps a segment from its start point to its rest position,
// both lowered by its radius, the start drawn back by one radius more, and keeps its lowest hit of
// the frame; the ground hit may be a child group (which starts its delay) or a mass-scaling
// collider (which takes the follower's weight). Anything else meets the follower's contact mesh.
void CollidePathFollowerWithObject(PathFollower* self, Collider* other, s32 faceCount, FaceTreeNode* faceList, FaceTreeNode* cursor)
{
    if ((other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) != 0 || (other->desc->flags & CLASS_FLAG_PLAYER_FLAGGED_COLLIDER) != 0) {
        for (u32 i = 0; i < 4; i++) {
            FollowerObjectSlot* wheel = &self->wheels[i];
            s32 frontPair = (s32)i < 2;
            Vec4 from;
            Vec4 to;
            Vec4 radiusSplat;
            ColliderSpan hit;
            // The sweep, in world space: from the start point to the rest position, at the
            // bottom of the wheel
            from = wheel->startPoint->pos;
            from.z = from.z - (frontPair ? self->frontWheelRadius : self->rearWheelRadius);
            TransformPointBetweenFrames(self, 0, &from, &from);
            to = wheel->obj->initialPos;
            to.z = to.z - (frontPair ? self->frontWheelRadius : self->rearWheelRadius);
            TransformPointBetweenFrames(self, 0, &to, &to);
            // The start drawn back, away from the end, by the radius
            u128* fromQuad = &Vu0::Q(from);
            u128 start = *fromQuad;
            f32 radius = WheelRadius(self, frontPair);
            u128 back = Vu0::Sub(Vu0::Q(from), Vu0::Q(to));
            Vu0::Q(radiusSplat) = Vu0::FromFloat(radius);
            *fromQuad = Vu0::MulAddX(start, Vu0::DivX(back, Vu0::Sqrt(Vu0::Dot(back, back))), Vu0::Q(radiusSplat));
            if (CollectColliderSpansInTree(other, cursor, &from, &to, 1, &hit) > 0 && hit.time[0] > 0.0f) {
                // Keep the wheel's lowest contact of this frame, with the ground's motion there
                if (wheel->contactStamp != self->contactStamp + 1 || IsLowerAlong(wheel->contactPoint, hit.q[0], self->rot.r[2])) {
                    wheel->contactStamp = self->contactStamp + 1;
                    wheel->contactPoint = hit.q[0];
                    wheel->contactDirection = hit.q[2];
                    ComputeObjectMotionInFrame(other, 0, &wheel->contactPoint, &wheel->contactVelocity, 0, 0, 0);
                }
                // A child group touched starts its delay; a mass-scaling collider that accepts the
                // follower takes its weight (and its anchor presets)
                if (other->id != 1) {
                    if ((other->desc->flags & CLASS_FLAG_CHILD_GROUP) != 0) {
                        if (((ChildGroupObject*)other)->contactMode == 0) {
                            StartChildGroupDelay((ChildGroupObject*)other, 0.0f);
                        }
                    } else if (IsObjectOfKind(other, CLASS_MASS_SCALING_COLLIDER) != 0 && ((MassScalingCollider*)other)->busy == 0 && IsObjectAccepted((MaskedCollider*)other, self) != 0) {
                        MassScalingCollider* scaler = (MassScalingCollider*)other;
                        if (scaler->linearAnchorPreset != -1) {
                            SetColliderLinearAnchorPreset(other, scaler->linearAnchorPreset);
                        }
                        if (scaler->angularAnchorPreset != -1) {
                            SetColliderAngularAnchorPreset(other, scaler->angularAnchorPreset);
                        }
                        f32 mass = other->mass;
                        scaler->busy = 1;
                        scaler->cur = self;
                        other->mass = mass * scaler->scale;
                    }
                }
            }
        }
    // Anything else meets the follower's contact mesh: a sphere against it, or mesh against mesh
    } else if (self->contactMesh != 0 && IsObjectAttached(self->contactMesh) != 0) {
        if ((other->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            Collider* mesh = self->contactMesh;
            AddMeshContacts(other, other->sphereRadius, &other->worldPos, mesh, mesh->tree.count, mesh->tree.nodes, 0, &self->contacts);
        } else if (faceList != 0) {
            CreateMeshPairContacts(self->contactMesh, other, faceCount, faceList, cursor, &self->contacts);
        }
    }
}

extern f32 g_contactSideSigns[];

// A path follower's contact values: no grip against a body locked to its own; a floor (its
// normal, signed by the side, pointing up past 0.7) grips fully while moving fast, else slides.
void ComputePathFollowerContactValue(PathFollower* self, BodyContact* contact, s32 index)
{
    if ((contact->end[1 - index].body->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) == 0) {
        contact->friction = 0.15f;
        contact->bounce = 0.5f;
    } else {
        if (contact->normal.z * g_contactSideSigns[index] > 0.7f) {
            s32 fast = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) > g_pathFollowerGripMinSpeed;
            if (fast) {
                contact->friction = 1.0f;
                contact->bounce = 0.15f;
                return;
            }
        }
        contact->friction = contact->bounce = 0.0f;
    }
}

// out = a times b, row by row, each row built in a scratch matrix first.
static inline void MulMatInto(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 product;
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Vu0::Q(row0) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    product.r[0] = row0;
    out->r[0] = product.r[0];
    Vu0::Q(row1) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    product.r[1] = row1;
    out->r[1] = product.r[1];
    Vu0::Q(row2) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    product.r[2] = row2;
    out->r[2] = product.r[2];
}

// Class 0x19's attachment frames: updates them as a placed object's, then places and turns each of
// its four wheels: advances its spin, sets it on its contact point (raised by the wheel radius)
// when it touched the ground this frame or eases it back toward its rest position, and turns it
// by the steering (front pair only) and the spin; a wheel's second object follows it.
void UpdatePathFollowerAttachmentFrames(PathFollower* self, ParentFrame* frame)
{
    UpdateAttachmentFrames(self, frame);
    for (u32 i = 0; i < 4; i++) {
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
            Vu0::Q(wheel->placedPos) = ApproachPointWithRamp(Vu0::Q(wheel->placedPos), Vu0::Q(wheel->obj->initialPos), g_gameClock.dt, (RampProfile*)g_wheelAttachRamp, 0);
        }
        // Its turn: the steering about the vertical (front pair) and the spin about its axle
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
        f32 axisLength[3];
        ScaledTransform transform;
        Vec4 pos;
        Mat3 rot;
        for (s32 i = 0; i < 3; i++) {
            Vu0::StoreX(axisLength[i], Vu0::Length(Vu0::Q(self->worldRot.r[i])));
        }
        BuildPlacedObjectTransform(self, (Quad16*)scale, &transform);
        RotateMatrixUpright(&self->worldRot, 0, &rot);
        f32 scaleX = axisLength[2] >? axisLength[0];
        f32 scaleY = axisLength[2] >? axisLength[1];
        Vu0::Q(rot.r[0]) = Vu0::MulX(Vu0::Q(rot.r[0]), Vu0::Scalar(scaleX));
        Vu0::Q(rot.r[1]) = Vu0::MulX(Vu0::Q(rot.r[1]), Vu0::Scalar(scaleY));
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
            DrawBeamBetweenPoints(self->frontBeam, (PlacedObject*)viewer, &wheelPoints[0], &wheelPoints[1], 1.0f, scale != 0 ? scale->outerFade : 1.0f);
        }
        if (self->rearBeam != 0) {
            DrawBeamBetweenPoints(self->rearBeam, (PlacedObject*)viewer, &wheelPoints[2], &wheelPoints[3], 1.0f, scale != 0 ? scale->outerFade : 1.0f);
        }
    }
}

// Class 0x19's bounds: the collider's, grown to hold a sphere of the wheel's radius around each of
// the four wheels' rest positions.
void UpdatePathFollowerBounds(PathFollower* self)
{
    UpdateColliderBounds(self);
    for (u32 i = 0; i < 4; i++) {
        FollowerObjectSlot* wheel = &self->wheels[i];
        if (wheel->obj != 0) {
            Vec4 center = wheel->obj->initialPos;
            TransformPointBetweenFrames(self, 0, &center, &center);
            ExpandColliderBoundsBySphere(self, &center, WheelRadius(self, (s32)i < 2));
        }
    }
}

// Class 0x19's effect start: handed to its partner (its patrol clip cleared first, then the partner's
// own slot 82), or with no partner started as a switched collider's.
void StartPathFollowerEffect(PathFollower* self, s32 mode, PlacedObject* other)
{
    if (self->partner != 0) {
        SetAgentPatrolClip(self->partner, 0);
        FollowerEffectTarget* partner = (FollowerEffectTarget*)self->partner;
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

// Class 0x19's activation, after the switched collider's: once active (the vehicle the player
// drives) the race captions follow its nitros, lap and place, and it becomes the world's active
// follower; deactivated while driven by the pad, it goes idle.
void HandlePathFollowerActivation(PathFollower* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active != 0) {
        g_nitroCountCaption.target = &self->nitros;
        g_raceLapCaption.target = &self->lap;
        g_raceLapCaption.limit = &self->lapCount;
        g_racePlaceCaption.target = &self->place;
        g_racePlaceCaption.limit = &self->placeCount;
        SetWorldActiveFollower(self->world, self);
    } else {
        if (self->mode == PATH_FOLLOWER_MODE_PAD) {
            SetPathFollowerMode(self, PATH_FOLLOWER_MODE_IDLE);
        }
    }
}

// Class 0x19's notifications, after the switched collider's: a tally notice scores one for the
// first tally when it is this follower's own, else for the second, while neither has reached
// the goal.
void HandlePathFollowerNotification(PathFollower* self, s32 code, CountedNotice* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code == OBJECT_NOTIFY_MASKED_BROKEN && rec->kind == TALLY_NOTICE_KIND) {
        if (g_firstTallyCaption.own < g_pathFollowerTallyGoal && g_secondTallyCaption.own < g_pathFollowerTallyGoal) {
            if (rec->link->owner == self) {
                g_firstTallyCaption.own++;
            } else {
                g_secondTallyCaption.own++;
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
            Vec4 loc;
            GetObjectWorldPosition((BaseObject*)marker->item, &loc);
            PathCurve* itemCurve = self->path->curve;
            if (itemCurve->vt->findNearestPoint) itemCurve->vt->findNearestPoint(itemCurve, &loc, 0, 0, 0, 0, &marker->pathLength);
        }
    }
}

// The property setter of class 0x19's second path (object_host_functions.cpp): sets the path and takes the
// time on its curve nearest the follower.
void SetPathFollowerSecondPath(PathFollower* self, PathCurveObject* path)
{
    self->sidePath = path;
    PathCurve* curve = path->curve;
    if (curve->vt->findNearestPoint != 0) {
        Vec4 nearest;
        curve->vt->findNearestPoint(curve, &self->pos, 0, &nearest, 0, &self->sidePathTime, 0);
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
    s32 index = self->markerCount;
    if ((u32)index >= PATH_FOLLOWER_MAX_MARKERS) {
        return;
    }
    self->markerCount = index + 1;
    PathMarker* marker = &self->markers[index];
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
        if (curve->vt->findNearestPoint != 0) {
            curve->vt->findNearestPoint(curve, &at, 0, 0, 0, 0, &marker->pathLength);
        }
    }
}

// Adds an object as an active marker (kind 1, at most 16) with two floats and two words of
// parameters.
void AddPathFollowerActiveEntry(PathFollower* self, void* item, f32 x, f32 y, s32 b, s32 c)
{
    if (item && (u32)self->markerCount < PATH_FOLLOWER_MAX_MARKERS) {
        PathMarker* marker = &self->markers[self->markerCount];
        self->markerCount++;
        marker->item = item;
        marker->kind = 1;
        marker->x = x;
        marker->y = y;
        marker->b = b;
        marker->c = c;
    }
}

// Changes the follower's mode (recording the time of the change); mode 2 also makes it the
// active switched collider.
void SetPathFollowerMode(PathFollower* self, s32 mode)
{
    if (mode != self->mode) {
        self->mode = mode;
        self->modeTime = g_gameClock.time;
        if (mode == PATH_FOLLOWER_MODE_PAD && self != GetActiveSwitchedCollider()) {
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
    // The pace: the blend weight from the level's assist level (through the follower's curve,
    // clamped to 0..1), the two ends and their ranges blended by it, the blended end clamped to
    // the blended range
    f32 curveValue = ((QuadraticCurve*)&self->paceBlendCurve)->Eval(g_currentLevel->assistLevel);
    f32 low = g_unitRange.lo;
    f32 high = g_unitRange.hi;
    f32 weight;
    if (curveValue < low)
        weight = low;
    else if (high < curveValue)
        weight = high;
    else
        weight = curveValue;
    f32 firstWeight = 1.0f - weight;
    u8* firstEnd = self->firstEnd;
    u8* secondEnd = self->secondEnd;
    u8* blendedEnd = self->blendedEnd;
    // Each operand is stored by its helper and passed by value
    Quadword firstWeightQuad, firstEndQuad, secondWeightQuad, secondEndQuad;
    Quadword firstWeightArg, firstEndArg, secondWeightArg, secondEndArg;
    StoreFloatAsQuadword((u128*)&firstWeightQuad, firstWeight);
    firstWeightArg = firstWeightQuad;
    CopyQuadword((u128*)&firstEndQuad, firstEnd);
    firstEndArg = firstEndQuad;
    StoreFloatAsQuadword((u128*)&secondWeightQuad, weight);
    secondWeightArg = secondWeightQuad;
    CopyQuadword((u128*)&secondEndQuad, secondEnd);
    secondEndArg = secondEndQuad;
    StoreQuadword((u128*)blendedEnd, AddWeightedVectors(firstWeightArg, firstEndArg, secondWeightArg, secondEndArg));
    ((BlendRange*)&self->paceMin)->Blend(firstWeight, *(BlendRange*)&self->firstRangeLo, weight, *(BlendRange*)&self->secondRangeLo);
    f32 pace = ((RangeClamp*)&self->paceMin)->Clamp(*(f32*)blendedEnd);
    self->paceTarget = pace;
    self->pace = pace;
}

LINKER_REMNANT(func_001DB448);

// The sum of two vectors, each scaled by the x of its weight.
Quadword AddWeightedVectors(Quadword firstWeight, Quadword first, Quadword secondWeight, Quadword second)
{
    return Vu0::MulXSum(first, firstWeight, second, secondWeight);
}

// Sets up the world's 0x200 hash lists, each linked through its objects' word at 0xC (the world
// class's set-up, through CreateTypedRecord in pose_source.cpp).
void InitWorldHashLists(World* self)
{
    for (u32 i = 0; i < sizeof(self->hashLists) / sizeof(ObjectList); i++) {
        SetListLinkOffset(&self->hashLists[i], 0xC);
    }
}

// Sets up a world's memory: the two big buffers, the contact tables and the many fixed-size slot
// pools (each by its slot size and count), then the world's lists and default values.
void InitWorldPools(World* self)
{
    InitObject(self);
    SetIopChannel2Setting(self, 0, 0);
    // Buffers, contact tables and the slot pools, each by its slot size and count
    self->sweepAxes = (u8*)AllocateFrontMemory(0x4800);
    self->tablePairFlags = (u8*)AllocateZeroedFrontMemory(0x10000);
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
    SetListLinkOffset(&self->rootObjects, offsetof(BaseObject, next));
    SetListLinkOffset(&self->rootPlacedObjects, offsetof(PlacedObject, rootListLink));
    SetListLinkOffset(&self->steppedRootObjects, offsetof(PlacedObject, rootListLink));
    SetListLinkOffset((ObjectList*)&self->activeRoots, offsetof(PlacedObject, activeRootLink));
    SetListLinkOffset((ObjectList*)&self->updatedObjects, offsetof(Collider, updatedLink));
    SetListLinkOffset(&self->bodies, offsetof(Collider, bodyLink));
    SetListLinkOffset(&self->animationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->listedAnimationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset((ObjectList*)&self->endedAnimationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->walkerHandles, offsetof(StateWalker, worldNext));
    SetListLinkOffset(&self->soundRecords, offsetof(PlayingSound, link));
    SetListLinkOffset(&self->soundLevelEntries, 0x4);
    SetListLinkOffset(&self->coneVolumes, 0x410);
    SetListLinkOffset(&self->rangeRecords, offsetof(RangeRecord, next));
    SetListLinkOffset(&self->delayedMessages, 0x64);
    SetListLinkOffset(&self->objectGroups, 0x2DC);
    SetListLinkOffset(&self->objectCyclers, 0x5DC);
    SetListLinkOffset(&self->pickupList, offsetof(Pickup, nextPickup));
    SetListLinkOffset(&self->objectGatherers, 0x600);
    SetListLinkOffset(&self->gatherTargets, 0x90);
    SetListLinkOffset(&self->pooledObjects, 0x56C);
    SetListLinkOffset(&self->spirePoints, 0x50);
    SetListLinkOffset(&self->rails, offsetof(Rail, link));
    SetListLinkOffset(&self->listedKeepObjects, offsetof(ListedKeepObject, link));
    SetListLinkOffset(&self->lasers, offsetof(Laser, listNext));
    SetListLinkOffset(&self->registeredListedObjects, offsetof(WorldListedObject, next));
    SetListLinkOffset(&self->unregisteredListedObjects, offsetof(WorldListedObject, next));
    SetListLinkOffset(&self->worldClockNodes, 0xC);
    SetListLinkOffset(&self->stepClockNodes, 0xC);
    SetListLinkOffset(&self->listedAgents, offsetof(WorldListedAgent, listLink));
    SetListLinkOffset(&self->runningColorFades, 0x34);
    // Defaults: gravity (lighter under the low-gravity code; InitCollider gives it to each collider,
    // but the player sets his own, class 0x3D zeroes its own and the level can override any), the
    // fill color, the sound bank, the timers and the world's value
    SetWorldGravityZ(self, (g_buttonCodeFlags & BUTTON_CODE_FLAG_LOW_GRAVITY) ? -900.0f : -1500.0f);
    self->fillRed = 0x10;
    self->fillGreen = 0x10;
    self->fillBlue = 0x40;
    self->lightingParamB = 50.0f;
    self->soundBank = -1;
    self->levelMusic = 0;
    self->deadlineTime = 15.0f;
    self->timerDuration = 180.0f;
    self->value = 1.0f;
    self->valueTarget = 1.0f;
    self->coinsEnabled = 1;
    // Every vault reward usable until the level's script takes one out
    self->allowedVaultRewards = 0xF03FFFFF;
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
        ClearClimbableList();
        ClearObjectLists();
        StopAllSoundsAndWait();
        ResetScreenResources();
        ShutDownScriptValuePools();
        ResetElementStack(&g_elementStack);
        ResetFrontMemory();
        // Drop the coin counter's and the timer's callbacks (onDone and its argument, onWarn and
        // onEnd); the first word of each is written unaligned
        CounterCaption* coinCaption = &g_coinCountCaption;
        TimerElement* timer = &g_timerElement;
        g_camera = 0;
        g_coloredTriangleSet = 0;
        g_stepScale = 1.0f;
        ((PackedWord*)&coinCaption->onDone)->v = 0;
        ((PackedWord*)&timer->onWarn)->v = 0;
        g_waitingSequenceCount = 0;
        coinCaption->doneArg = 0;
        timer->onEnd = 0;
    }
}

// Reads the level file's header, the first two words of its stream (RunPendingWorldLoad calls it
// before LoadWorld): the size of the level's image data, which ends the file (ReadLevelImageData),
// and a key that is only compared. It allocates the image data's buffer at once, the first front
// allocation after ResetFrontMemory, so the buffer lands at the same address on every load.
// readImageData says whether to read the image data this time. RunPendingWorldLoad passes whether
// the level changes: when the same level loads again, the data of the last load is still in that
// buffer, and the sector stream stops requesting the disc that many bytes early
// (g_levelImageTailBytes: the packed bytes the refills had not yet handed over when the last load's
// ReadLevelImageData began, the file from about the image data on), taking them off the load
// progress too. Another kind of stream reads the data again when the key differs from the last
// one's. The buffer is taken here, before the rest of the file, because the image and palette
// records LoadScreenResources reads hold addresses inside it.
void ReadLevelFileHeader(s32 readImageData, BufferedStream* self)
{
    s32 size;
    s32 key;
    if (self->mode == BUFFERED_STREAM_MODE_SECTORS) {
        if (readImageData == 0) {
            ReduceBufferedStreamBytesLeft(self, g_levelImageTailBytes);
            self->bytesToRead -= g_levelImageTailBytes;
        }
        size = ReadBufferedS32(self);
        key = ReadBufferedS32(self);
    } else {
        size = ReadBufferedS32(self);
        key = ReadBufferedS32(self);
        if (key != g_levelImageDataKey) readImageData = 1;
        if (readImageData == 0) {
            s32 left = self->bytesToRead - g_levelImageTailBytes;
            self->bytesToRead = (readImageData < left) ? left : 0;
        }
    }
    u8* data = (u8*)AllocateFrontMemory(size);
    g_levelImageDataKey = key;
    g_levelImageDataSize = size;
    g_levelImageData = data;
    g_levelImageDataWanted = readImageData;
}

// The end of a world load (LoadWorld, after the objects): when ReadLevelFileHeader asked for it,
// notes the packed bytes the refills have not yet handed over (g_levelImageTailBytes, for the next
// load of the same level), skips to the next multiple of 16 and reads the level's image data, the
// pixels and colors the image and palette records (LoadImageRecordsA, LoadImageRecordsB) point
// into.
void ReadLevelImageData(BufferedStream* self)
{
    if (g_levelImageDataWanted != 0) {
        g_levelImageTailBytes = self->bytesToRead;
        AlignBufferedStreamPosition(self, 0x10);
        ReadBufferedStreamBytes(self, g_levelImageDataSize, g_levelImageData);
    }
}

// Sets the world's gravity vector to (0, 0, z).
void SetWorldGravityZ(World* self, f32 z)
{
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, z);
}

// For the script built-ins: sets the level music's parameter index to value (SetMusicParam).
void SetMusicParamBuiltin(void* self, s32 index, s32 value)
{
    SetMusicParam(index, value);
}

// For the script built-ins: the level music's parameter index (GetMusicParam).
s32 GetMusicParamBuiltin(void* unused, s32 index)
{
    return GetMusicParam(index);
}

// For the script built-ins: reads the level music's parameter index back (ReadBackMusicParam).
void ReadBackMusicParamBuiltin(void* unused, s32 index, s32 ignored)
{
    ReadBackMusicParam(index, ignored);
}

// Whether the world may not take one more body: true for a collider class (descriptor flag 2) once
// the world holds WORLD_BODY_LIMIT bodies, unless the object matches the asker's id (matchesId,
// zone_collider.cpp).
s32 IsWorldBodyLimitReached(World* self, BaseObject* obj, u32 matchesId)
{
    return (obj->desc->flags & CLASS_FLAG_COLLIDER) && self->bodyCount >= WORLD_BODY_LIMIT && matchesId == 0;
}

// Takes an attach record from the world's pool, zeroed.
ColliderAttachment* TakeAttachRecord(World* self)
{
    void* record = TakePoolSlot(&self->attachRecordPool);
    FillMemory(record, 0, sizeof(ColliderAttachment));
    return (ColliderAttachment*)record;
}

// Gives a chain of attach records (linked through nextOwn) back to the world's attach pool.
void ReleaseAttachRecords(World* self, ColliderAttachment* record)
{
    while (record != 0) {
        ColliderAttachment* next = record->nextOwn;
        PushFreeSlot(&self->attachRecordPool, record);
        record = next;
    }
}

// Takes a call record (a QueuedCall, or another 0x14-byte callback record) from the world's pool,
// zeroed.
void* TakeCallRecord(World* self)
{
    void* record = TakePoolSlot(&self->queuedCallPool);
    FillMemory(record, 0, sizeof(QueuedCall));
    return record;
}

// Gives a chain of call records back to the world's call-record pool.
void ReleaseCallRecords(World* self, QueuedCall* node)
{
    while (node != 0) {
        QueuedCall* next = node->next;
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

// Removes the queued calls that match: the mask's QueuedCallMatch bits say which of the call's
// code, arg and two keys must equal the arguments given (object teardown removes an object's calls
// by arg).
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
            bit = QUEUED_CALL_MATCH_CODE;
            while (bit < QUEUED_CALL_MATCH_THIRD_ARG << 1) {
                if (mask & bit) {
                    switch (bit) {
                    case QUEUED_CALL_MATCH_CODE:
                        if (cur->code != code) goto keep;
                        break;
                    case QUEUED_CALL_MATCH_ARG:
                        if (cur->arg != arg) goto keep;
                        break;
                    case QUEUED_CALL_MATCH_SECOND_ARG:
                        if (cur->secondArg != secondArg) goto keep;
                        break;
                    case QUEUED_CALL_MATCH_THIRD_ARG:
                        if (cur->thirdArg != thirdArg) goto keep;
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
        keep:
            prev = cur;
        advance:
            cur = next;
        } while (cur != 0);
    }
    ReleaseCallRecords(self, removed);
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
        ReleaseCallRecords(self, node);
    }
}

// Runs the world's delayed script calls (each frame, with the elapsed time): the script variable
// scheduledCallsKey holds a list of entries (time left, expression); each entry's time is reduced by
// elapsed, and the ones that have run out are evaluated (in the world's scope) and dropped from
// the list, which is stored back. UpdateWorld runs it, on frames whose time step is not zero, after
// the objects' updates and before RunQueuedCalls, which runs the event handlers queued this frame.
void RunDueDelayedScriptCalls(World* self, f32 elapsed)
{
    ScriptValue calls;
    ScriptValue lastResult;
    MarkPoolLiveEnds((MarkStacks*)g_markStacks);
    LookupScriptVariable(self->scriptScope, self->scheduledCallsKey, 0, &calls);
    if (calls.tag != SCRIPT_TAG_LIST) {
        return;
    }
    // Count each entry down; run the ones that are due and blank them
    ScriptValueNode* node;
    s32 anyDue = 0;
    for (node = calls.node; node; node = node->next) {
        ScriptValueNode* timeLeft = node->value.node;   // the entry: its time, then its expression
        f32 remaining = timeLeft->value.f - elapsed;
        if (remaining <= 0.0f) {
            anyDue = 1;
            lastResult = EvalScriptExpression(timeLeft->next, self->scriptScope);
            SetScriptValueTag(&node->value, SCRIPT_TAG_EMPTY_LIST);
        } else {
            SetScriptValueFloat(&timeLeft->value, remaining);
        }
    }
    if (!anyDue) {
        return;
    }
    // Drop the blanked entries and store the list back
    LookupScriptVariable(self->scriptScope, self->scheduledCallsKey, 0, &calls);
    ScriptValueNode* head = calls.node;
    ScriptValueNode* prev = 0;
    for (node = calls.node; node; node = node->next) {
        if (node->value.tag == SCRIPT_TAG_LIST) {
            prev = node;
        } else if (prev) {
            prev->next = node->next;
        } else {
            head = node->next;
        }
    }
    if (head != calls.node) {
        if (head) {
            SetScriptValueChain(&calls, head);
        } else {
            SetScriptValueTag(&calls, SCRIPT_TAG_EMPTY_LIST);
        }
        AssignScriptVariable(self->scriptScope, self->scheduledCallsKey, &calls);
    }
}

// Takes a touch node (an object a collider touched, UpdateTouchingParts) from the world's pool,
// zeroed.
TouchedObjectLink* AllocateTouchNode(World* self)
{
    void* node = TakePoolSlot(&self->touchNodePool);
    FillMemory(node, 0, sizeof(TouchedObjectLink));
    return (TouchedObjectLink*)node;
}

// Gives a chain of touch nodes back to the world's touch-node pool.
void FreeTouchNodes(World* self, TouchedObjectLink* node)
{
    while (node != 0) {
        TouchedObjectLink* next = node->next;
        PushFreeSlot(&self->touchNodePool, node);
        node = next;
    }
}

// Makes total-1 copies of the source object (CreateObjectCopy; the source itself is the first of
// the total) in a freshly allocated array and records the array and count as the world's next
// clone batch, which PopSpawnedClone hands out.
void PushCloneBatch(World* self, void* source, s32 total)
{
    CloneBatch batch;
    batch.count = total - 1;
    if (batch.count > 0) {
        batch.values = (PlacedObject**)AllocateFrontMemory(batch.count * sizeof(PlacedObject*));
        for (s32 i = 0; i < batch.count; i++) {
            batch.values[i] = (PlacedObject*)CreateObjectCopy((BaseObject*)source, self, 0);
        }
    }
    self->cloneBatches[self->cloneBatchCount++] = batch;
}

// Pops and gives back the last copy of the world's clone batch number index (PushCloneBatch).
PlacedObject* PopSpawnedClone(World* self, s32 index)
{
    CloneBatch* batch = &self->cloneBatches[index];
    batch->count--;
    return batch->values[batch->count];
}

// A list walk's frame (as ListFrame) that pushes itself and pops itself when it goes.
struct ColliderListWalker {
    ObjectList* list;
    s32* cur;
    s32 step;
    ColliderListWalker* prev;
    ColliderListWalker(ObjectList* walked)
    {
        list = walked;
        cur = (s32*)&walked->head;
        step = walked->offset;
        prev = (ColliderListWalker*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~ColliderListWalker() { g_activeListFrames = (ListFrame*)prev; }
    // The next object of the list (0 at the end); its link field is step bytes in
    s32 Next()
    {
        s32 object = *cur;
        cur = (s32*)(object + step);
        return object;
    }
};

// Collects the world's colliders whose bounding boxes touch the box between corner and
// otherCorner, apart from skip and those the filter callback refuses, into a back-memory array
// (*out), and gives their count. Gives none when skip is marked untouchable.
void GatherCollidersInBox(World* world, Collider* skip, Vec4* corner, Vec4* otherCorner, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * sizeof(Collider*);
    ColliderListWalker walk((ObjectList*)&world->updatedObjects);
    Collider** cursor = *out = (Collider**)AllocateBackMemory(size);
    // Nothing when the querying collider is itself untouchable
    if (skip == 0 || ((skip->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) == 0 && (skip->root03()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) == 0)) {
        Vec4 lo;
        Vec4 hi;
        ScopeMarker scope;
        Vu0::Q(lo) = Vu0::Min(Vu0::Q(*corner), Vu0::Q(*otherCorner));
        Vu0::Q(hi) = Vu0::Max(Vu0::Q(*corner), Vu0::Q(*otherCorner));
        Collider* body;
        // Each body whose box meets the box and that may touch skip both ways: its queried parts
        while ((body = (Collider*)walk.Next()) != 0) {
            if (body == skip) {
                continue;
            }
            if (body->boundsMin.x > hi.x || body->boundsMax.x < lo.x || body->boundsMin.y > hi.y || body->boundsMax.y < lo.y ||
                body->boundsMin.z > hi.z || body->boundsMax.z < lo.z) {
                continue;
            }
            if (body->root03()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
                continue;
            }
            if (skip != 0) {
                if (skip->desc03()->ignoresContact(skip, body) != 0) {
                    continue;
                }
                if (body->desc03()->ignoresContact(body, skip) != 0) {
                    continue;
                }
            }
            for (Collider* part = (Collider*)body->parts.head; part != 0; part = (Collider*)part->partLink.next) {
                if (filter != 0) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if ((part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
    *count = cursor - *out;
}

// Collects the world's colliders whose bounding sphere touches the sphere (center, radius), apart
// from skip and those the filter callback refuses, into a back-memory array (*out), and gives their
// count. Gives none when skip is marked untouchable.
void GatherCollidersInSphere(World* world, Collider* skip, f32 radius, Vec4* center, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * sizeof(Collider*);
    ColliderListWalker walk((ObjectList*)&world->updatedObjects);
    Collider** cursor = *out = (Collider**)AllocateBackMemory(size);
    // Nothing when the querying collider is itself untouchable
    if (skip == 0 || ((skip->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) == 0 && (skip->root03()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) == 0)) {
        Collider* body;
        // Each body whose sphere meets the sphere and that may touch skip both ways: its queried
        // parts
        while ((body = (Collider*)walk.Next()) != 0) {
            if (body == skip) {
                continue;
            }
            Vec4 offset;
            ScopeMarker scope;
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*center), Vu0::Q(body->worldPos));
            f32 distanceSquared = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
            f32 reach = radius + body->outerRadius;
            if (reach * reach < distanceSquared) {
                continue;
            }
            if (body->root03()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
                continue;
            }
            if (skip != 0) {
                if (skip->desc03()->ignoresContact(skip, body) != 0) {
                    continue;
                }
                if (body->desc03()->ignoresContact(body, skip) != 0) {
                    continue;
                }
            }
            for (Collider* part = (Collider*)body->parts.head; part != 0; part = (Collider*)part->partLink.next) {
                if (filter != 0) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if ((part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
    *count = cursor - *out;
}

// Removes a contact table from the doubly linked list whose head is *head.
void UnlinkContactTable(BodyContactTable* table, BodyContactTable** head)
{
    BodyContactTable* before;
    if (table->next == 0) {
        before = table->prev;
    } else {
        table->next->prev = table->prev;
        before = table->prev;
    }
    if (before != 0) {
        before->next = table->next;
    } else {
        *head = table->next;
    }
}

// Allocates the world's WORLD_CONTACT_TABLE_COUNT contact tables (one per body that has contacts)
// and links them all into the free list.
#define WORLD_CONTACT_TABLE_COUNT 0x100
void InitContactTables(World* self)
{
    void* tables = AllocateZeroedFrontMemory(WORLD_CONTACT_TABLE_COUNT * sizeof(BodyContactTable));
    self->tables = (BodyContactTable*)tables;
    self->freeTables = (BodyContactTable*)tables;
    for (s32 i = 0; i < WORLD_CONTACT_TABLE_COUNT; i++) {
        BodyContactTable* table = &self->tables[i];
        table->prev = (i < 1) ? 0 : table - 1;
        table->next = (i >= WORLD_CONTACT_TABLE_COUNT - 1) ? 0 : table + 1;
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
BodyContactTable* TakeContactTable(World* world, Collider* body)
{
    BodyContactTable* table = world->freeTables;
    UnlinkContactTable(table, &world->freeTables);
    PushContactTable(table, &world->usedTables);
    table->owner = body;
    return table;
}

// Frees a body's contact table: for each row (the contacts with one other body) it unlinks the
// other body's mirror row, frees the pooled contact chain (resetting the try count of both bodies'
// roots unless they are marked COLLIDER_FLAG_TREE_LOCKED) and returns both rows to the pool; then it
// clears the table's pair flags and puts it back on the free list.
void ReleaseContactTable(World* world, BodyContactTable* table)
{
    // Each row: unlink the other body's mirror row and free the contacts between the two bodies
    ContactRow* row = table->head;
    if (row != 0) {
        FreeListPool* rowPool = &world->contactRowPool;
        do {
            ContactRow* next = row->next;
            ContactRow* mirror = UnlinkContactRow(world, &row->other->contacts->head, table);
            if (row->head != 0) {
                FreePooledContactChain(world, row->head);
                if (!(row->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                    ResetRootRestFrames(row->other);
                }
                if (!(mirror->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                    ResetRootRestFrames(mirror->other);
                }
            }
            mirror->head = 0;
            row->head = 0;
            PushFreeSlot(rowPool, row);
            PushFreeSlot(rowPool, mirror);
            row = next;
        } while (row != 0);
    }
    // Clear the table's pair flags with every used table (both orders of the pair: the flags are a
    // square of WORLD_CONTACT_TABLE_COUNT rows by as many columns), and put it back on the free list
    table->head = 0;
    BodyContactTable** usedHead = &world->usedTables;
    s32 tableIndex = table - world->tables;
    BodyContactTable* used = *usedHead;
    if (used != 0) {
        do {
            s32 usedIndex = used - world->tables;
            u8* pairFlags = world->tablePairFlags;
            u8* tableRow = &pairFlags[tableIndex * WORLD_CONTACT_TABLE_COUNT];
            u8* usedRow = &pairFlags[usedIndex * WORLD_CONTACT_TABLE_COUNT];
            usedRow[tableIndex] = 0;
            tableRow[usedIndex] = 0;
            used = used->next;
        } while (used != 0);
    }
    table->owner = 0;
    UnlinkContactTable(table, usedHead);
    PushContactTable(table, &world->freeTables);
}

// Gives a default cone volume the shared color, angles and levels.
static inline void SetDefaultConeVolumeLook(ConeVolume* cone)
{
    SetConeVolumeColor(cone, (Quad16*)&g_coneVolumeColor);
    SetConeVolumeFirstAngle(cone, g_coneVolumeFirstAngle);
    SetConeVolumeSecondLevel(cone, g_coneVolumeSecondLevel);
    SetConeVolumeSecondAngle(cone, g_coneVolumeSecondAngle);
    SetConeVolumeThirdLevel(cone, g_coneVolumeThirdLevel);
    SetConeVolumeThirdAngle(cone, g_coneVolumeThirdAngle);
}

// Creates the world's default cone volumes when its stream has none (LoadWorld): one for each bit
// of g_coneVolumeMask, the bit's number as its mode (0 to 3), with the shared color, angles and
// levels; modes 0, 2 and 3 take the shared direction, and from mode 1 on each takes a range of
// its own and the shared position.
void CreateConeVolumes(World* self)
{
    ConeVolume* cone;

    if (g_coneVolumeMask & 1) {
        cone = (ConeVolume*)CreateTypedRecord(CLASS_CONE_VOLUME, self, 0, 0x201, -1);
        SetDefaultConeVolumeLook(cone);
        SetConeVolumeDirection(cone, (Quad16*)&g_coneVolumeDirection);
    }
    if (g_coneVolumeMask & 2) {
        cone = (ConeVolume*)CreateTypedRecord(CLASS_CONE_VOLUME, self, 0, 0x201, -1);
        SetConeVolumeMode(cone, 1);
        SetDefaultConeVolumeLook(cone);
        SetConeVolumeRange(cone, (U64P*)g_coneVolumeMode1Range);
        cone->desc02()->setPosition(cone, (Vec4*)g_coneVolumePosition);
    }
    if (g_coneVolumeMask & 4) {
        cone = (ConeVolume*)CreateTypedRecord(CLASS_CONE_VOLUME, self, 0, 0x201, -1);
        SetConeVolumeMode(cone, 2);
        SetDefaultConeVolumeLook(cone);
        SetConeVolumeDirection(cone, (Quad16*)&g_coneVolumeDirection);
        SetConeVolumeRange(cone, (U64P*)g_coneVolumeMode2Range);
        cone->desc02()->setPosition(cone, (Vec4*)g_coneVolumePosition);
    }
    if (g_coneVolumeMask & 8) {
        cone = (ConeVolume*)CreateTypedRecord(CLASS_CONE_VOLUME, self, 0, 0x201, -1);
        SetConeVolumeMode(cone, 3);
        SetDefaultConeVolumeLook(cone);
        SetConeVolumeDirection(cone, (Quad16*)&g_coneVolumeDirection);
        SetConeVolumeRange(cone, (U64P*)g_coneVolumeMode3Range);
        cone->desc02()->setPosition(cone, (Vec4*)g_coneVolumePosition);
    }
}

// Reads a block count and, when the script stream has its extras, skips all but the first of
// that many blocks (LoadWorld, after the stream's header).
void SkipBufferedBlocks(BufferedStream* self)
{
    s32 count = ReadBufferedU32(self);
    if (g_scriptStreamExtras) {
        for (s32 i = 1; i < count; i++) {
            SkipBufferedBlock(self);
        }
    }
}

#ifdef VERSION_EU
// PAL only: reads the text table (LoadWorld, after SkipBufferedBlocks): a count from the stream, a
// word per entry allocated, and each entry read as a wide string (ReadBufferedWideString). Every
// PAL world holds the whole table of its language (190 strings, the same in every world of that
// language, its characters 16-bit Unicode code points), so loading a world of another language is
// what changes the language of the game's text; the table is allocated in front memory as the
// world loads. pal_text.h names the ids the code uses.
void LoadTextTable(void* stream)
{
    g_textTableCount = ReadBufferedU16((BufferedStream*)stream);
    g_textTableEntries = (s32*)AllocateFrontMemory(g_textTableCount * 4);
    for (s32 i = 0; i < g_textTableCount; i++) {
        ReadBufferedWideString((BufferedStream*)stream, (void**)&g_textTableEntries[i]);
    }
}

// PAL only: returns entry i of the text table when i is in range, otherwise PAL's empty string.
const char* GetTextTableEntry(s32 i)
{
    if (i >= 0 && i < g_textTableCount) {
        return (const char*)g_textTableEntries[i];
    }
    return g_emptyText;
}
#endif

// While a world loads (LoadWorld), fills the pool of spare pickups that breakables and guards drop
// (ScatterPickups): 0x23 copies of the world's first pooled coin and 5 of its first pooled lucky
// charm, each set up and started hidden.
void FillPickupDropPool(World* self)
{
    ClassCopyCount copyCounts[2] = { { CLASS_COIN_PICKUP, 0x23 }, { CLASS_LUCKY_CHARM_PICKUP, 0x5 } };
    u32 i;
    for (i = 0; i < 2; i++) {
        // The first pooled pickup of the class, if the world has one
        Pickup* source;
        for (source = (Pickup*)self->pickupList.head; source != 0; source = source->nextPickup) {
            if (source->notPooled == 0 && source->desc->id == copyCounts[i].classId) {
                break;
            }
        }
        if (source == 0) {
            continue;
        }
        for (s32 k = 0; k < copyCounts[i].count; k++) {
            Pickup* copy = (Pickup*)CreateObjectCopy(source, self, 0);
            copy->initialState = PICKUP_STATE_GONE;    // hidden in the pool until dropped
            if (copy->desc->postLoad != 0) {
                copy->desc->postLoad(copy);
            }
            copy->desc->start(copy);
        }
    }
}

// Loads a level's world from its stream and brings it to a running state (slot 10 of the world's
// class; RunPendingWorldLoad calls it once ReadLevelFileHeader has read the file's first two
// words). In order:
//  1. resets the assist controller and the script value pools; reads the script stream extras
//     byte and the world's sound bank id, then a count of extra blocks (SkipBufferedBlocks skips
//     all but one of them, and only when the extras byte is set);
//  2. creates the camera (CLASS_CAMERA) and the pools of 10 effect owners and 0x28 world-listed
//     objects, taking each pooled one out of its parent's list (slot 3);
//  3. reads the script entry table, the property records, the optional commentary record, the
//     credits text, the optional level music, the screen resources (LoadScreenResources: the
//     palette and image records first) and the tree of objects (ReadSlotObjects), then the image
//     data that ends the file (ReadLevelImageData); PAL also reads its text table after the
//     extra blocks and 14 key records after the level music;
//  4. loads the sound bank if the id is >= 0, silences the level music when the level has it off
//     (musicOn; the end of RunPendingWorldLoad restores it), requests the level music and sends
//     the resident images;
//  5. creates the cone volumes if none were read, sets the fill alpha to 0x80, fills the screen
//     clear packet with the world's color and scales two floats by 1/255 (0.003921569);
//  6. fills the pickup drop pool (FillPickupDropPool), then runs the queued calls, calls method
//     0x0F of every object in the main list (rootObjects) that has one, runs the queued calls
//     again, calls method 0x10 of every object of that list (walked under a ListFrame so the list
//     may change), and runs the queued calls a third time;
//  7. updates the level-entry assist, resumes the element stack, and outside episode 0 (the splash
//     screen, Paris and the hideout), when no map screen is current, moves the front cursor on by
//     0x80000 zeroed bytes;
//  8. places the camera, updates the world's contacts, starts the level music and the
//     world's sound entries.
void LoadWorld(World* self, BufferedStream* stream)
{
    Rgba4 clearColor;
    ListFrame unusedFrame;
    ListFrame frame;
    s32 i;
    // 1. Script state and the stream's header
    ResetAssistForLevel(&g_assistController);
    InitScriptValuePools();
    g_scriptStreamExtras = ReadBufferedU8(stream);
    self->soundBank = ReadBufferedS16(stream);
    SkipBufferedBlocks(stream);
#ifdef VERSION_EU
    LoadTextTable(stream);
#endif
    // 2. The camera and the pooled helper records
    g_camera = (Camera*)CreateTypedRecord(CLASS_CAMERA, self, 0, 4, -1);
    for (i = 0; i < 10; i++) {
        BaseObject* pooled = (BaseObject*)CreateTypedRecord(CLASS_EFFECT_OWNER, self, 0, 0xA, -1);
        pooled->desc->removeFromParent(pooled);
    }
    for (i = 0; i < 0x28; i++) {
        BaseObject* pooled = (BaseObject*)CreateTypedRecord(CLASS_WORLD_LISTED_OBJECT, self, 0, 0xB, -1);
        pooled->desc->removeFromParent(pooled);
    }
    // 3. The world's data
    LoadScriptEntryTable(self, stream);
    ReadPropertyRecords(self, stream);
    ReadOptionalKeyRecord(stream, (u8**)&self->commentaryRecord);
    ReadBufferedString(stream, (u8**)&self->creditsText);
    ReadOptionalKeyRecord(stream, (u8**)&self->levelMusic);
#ifdef VERSION_EU
    for (s32 k = 0; k < 14; k++) {
        ReadOptionalKeyRecord(stream, (u8**)&g_loadedKeyRecords[k]);
    }
#endif
    LoadScreenResources(stream);
    ReadSlotObjects(self, 0, stream);
    ReadLevelImageData(stream);
    // 4. Sounds and the resident images
    if (self->soundBank >= 0) {
        EnsureSoundBankLoaded(self->soundBank);
    }
    if (self->musicOn == 0) {
        SilenceLevelMusic();
    }
    LoadLevelMusic(self->levelMusic);
    SendResidentImages();
    // 5. Cone volumes and lighting defaults
    if (IsListEmpty(&self->coneVolumes) != 0) {
        CreateConeVolumes(self);
    }
    self->fillAlpha = 0x80;
    clearColor = self->fillColor;
    FillScreenColor(g_frameClearPacket, &clearColor, 0);
    // the two lighting parameters are stored as 0 to 255
    self->lightingParamB *= 1.0f / 255.0f;
    self->lightingParamA *= 1.0f / 255.0f;
    // 6. Set every object up and start it, running the calls each step queues
    FillPickupDropPool(self);
    RunQueuedCalls(self);
    for (BaseObject* object = (BaseObject*)self->rootObjects.head; object != 0; object = object->next) {
        if (object->desc->postLoad != 0) {
            object->desc->postLoad(object);
        }
    }
    RunQueuedCalls(self);
    // Start every object, walking under a list frame so that the list may change meanwhile
    ObjectList* list = &self->rootObjects;
    frame.list = list;
    frame.offset = list->offset;
    frame.prev = g_activeListFrames;
    g_activeListFrames = &frame;
    BaseObject* head = *(BaseObject**)frame.list;
    frame.link = (u8*)head + frame.offset;
    BaseObject* object = head;
    while (object != 0) {
        object->desc->start(object);
        BaseObject* next = *(BaseObject**)frame.link;
        frame.link = (u8*)next + frame.offset;
        object = next;
    }
    g_activeListFrames = frame.prev;
    RunQueuedCalls(self);
    // 7. and 8. The assist level, the element stack, the camera and the world's sounds
    ApplyLevelEntryAssist(&g_assistController);
    ResumeElementStackState(&g_elementStack);
    if (g_mapScreenList.current == 0 && g_saveData->episodeIndex != 0) {
        // 512 KiB, zeroed; the address is dropped and nothing finds the block again, so every
        // later front allocation of the level lands above it
        AllocateZeroedFrontMemory(0x80000);
    }
    UpdateCameraLocation(g_camera);
    UpdateWorldContacts(self, 0);
    StartLevelMusic(self->levelMusic);
    StartWorldSoundEntries(self);
}

#ifdef VERSION_EU
// PAL only: returns loaded key record i (one of the 14 LoadWorld reads) for i below 14, else an
// empty record.
const char* GetLoadedKeyRecord(u32 i)
{
    if (i < 0xE) {
        return g_loadedKeyRecords[i];
    }
    return (const char*)&g_emptyKeyRecord;
}
#endif

// Clips a segment (two homogeneous points) against the six planes of the clip volume, moving an
// end that is outside onto the plane (DrawProjectedLine, before the projection). Returns 0 when
// the whole segment is outside, 1 otherwise.
s32 ClipSegmentToPlanes(ClipPoint* ends)
{
    u32 i;
    for (i = 0; i < 6; i++) {
        const Vec4* plane = &g_clipVolumePlanes[i];
        f32 distance[2];
        s32 k;
        for (k = 0; k < 2; k++) {
            distance[k] = ends[k].x * plane->x + ends[k].y * plane->y + ends[k].z * plane->z + ends[k].w * plane->w;
        }
        // Both ends inside this plane: on to the next; both outside: nothing is left
        if (distance[0] >= 0.0f && distance[1] >= 0.0f) {
            continue;
        }
        if (distance[0] < 0.0f && distance[1] < 0.0f) {
            return 0;
        }
        // Move the end outside onto the plane: t is where the segment crosses it, from end 1 to
        // end 0
        f32 t = distance[1] / (distance[1] - distance[0]);
        if (distance[0] >= 0.0f) {
            f32 u = 1.0f - t;
            ends[1].x = t * ends[0].x + u * ends[1].x;
            ends[1].y = t * ends[0].y + u * ends[1].y;
            ends[1].z = t * ends[0].z + u * ends[1].z;
            ends[1].w = t * ends[0].w + u * ends[1].w;
        } else {
            f32 u = 1.0f - t;
            ends[0].x = t * ends[0].x + u * ends[1].x;
            ends[0].y = t * ends[0].y + u * ends[1].y;
            ends[0].z = t * ends[0].z + u * ends[1].z;
            ends[0].w = t * ends[0].w + u * ends[1].w;
        }
    }
    return 1;
}

// Draws a 3D line from from to to in the color color (path debug drawing, path_curve.cpp): both
// ends, with w 1, are taken into clip space by the camera's view-projection matrix, clipped by
// ClipSegmentToPlanes and, if any of the line is left, divided by w, mapped to the screen and
// drawn (DrawLineSegment, with its flag).
void DrawProjectedLine(ClipPoint* from, ClipPoint* to, PackedColor* color, u8* camera, s32 flag)
{
    SegmentFrame frame;   // buf[0..1] the ends in world space, buf[2..3] in clip space
    ClipPoint* clipped = &frame.buf[2];
    ClipPoint* point;
    s32 k;

    // Both ends, with w 1, into clip space by the camera's matrix
    frame.buf[0] = *from;
    frame.buf[0].w = 1.0f;
    frame.buf[1] = *to;
    frame.buf[1].w = 1.0f;
    point = clipped;
    for (k = 0; k < 2; k++) {
        *(UQuadword*)point = TransformVector4(&((Camera*)camera)->viewProjection, *(UQuadword*)(point - 2));
        point++;
    }

    if (ClipSegmentToPlanes(clipped) != 0) {
        // Divide by w and map to the screen
        ClipPoint* screen = clipped;
        for (k = 0; k < 2; k++) {
            f32 inverseW = 1.0f / screen->w;
            screen->x = screen->x * inverseW * g_projectionScale.x + g_projectionOffset.x;
            screen->y = screen->y * inverseW * g_projectionScale.y + g_projectionOffset.y;
            screen->z = screen->z * inverseW * g_projectionScale.z + g_projectionOffset.z;
            screen++;
        }
        frame.tmp = *color;
        // DrawLineSegment takes the screen coordinates' float bits as words
        DrawLineSegment(*(s32*)&frame.buf[2].x, *(s32*)&frame.buf[2].y, *(s32*)&frame.buf[2].z,
                      *(s32*)&frame.buf[3].x, *(s32*)&frame.buf[3].y, *(s32*)&frame.buf[3].z,
                      &frame.tmp, flag);
    }
}

// Draws a curve (two points and their tangents, SampleCurvePoints over duration) as 9 projected
// line segments through 10 samples, in the color color (path debug drawing, path_curve.cpp).
void DrawProjectedCurve(void* start, void* startTangent, void* end, void* endTangent, void* color, u8* camera, s32 unused6, f32 duration)
{
    CurveFrame frame;

    SampleCurvePoints(duration, (const Vec4*)start, (const Vec4*)startTangent, (const Vec4*)end, (const Vec4*)endTangent, 10, (CurvePoint*)frame.pts, 0.0f, duration);
    for (u32 i = 1; i < 10; i++) {
        frame.c = *(PackedCurveColor*)color;
        DrawProjectedLine((ClipPoint*)&frame.pts[i - 1], (ClipPoint*)&frame.pts[i], (PackedColor*)&frame.c, camera, 1);
    }
}

// Sets the world's first lighting parameter and notes the frame it changed in.
void SetWorldLightingParamA(World* self, f32 value)
{
    self->lightingParamA = value;
    g_lightingChangeFrame = g_frameCount;
}

// Sets the world's second lighting parameter and notes the frame it changed in.
void SetWorldLightingParamB(World* self, f32 value)
{
    self->lightingParamB = value;
    g_lightingChangeFrame = g_frameCount;
}

// Sets the world's sound level, forces the previous-level cache to refresh (-100 is a level never
// set), gives the music its full volume back (VOLUME_ROW_SOUND_LEVEL) and sends the rounded level to the IOP.
void SetWorldSoundLevel(void* self, f32 level)
{
    World* world = (World*)self;

    world->soundLevel = level;
    g_previousSoundLevel = -100;
    SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, 1.0f);
    SendIopSoundLevel((s32)(world->soundLevel + 0.5f));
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
// can be started (InitSprintCaption); that the key's and the vault's gate those goals
// the same way is an inference.
s32 IsKeyUnlocked(World* unused, s32 id)
{
    s32 unlocked = 1;
    u32 has = GetLevelFlags(id);
    s32 open = 0;
    if (has & LEVEL_FLAG_KEY) open = (g_currentLevel->flags & LEVEL_FLAG_VISITED) ? unlocked : 0;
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
        // open when none of the needed goals is missing from the done ones
        open = ((needed & (u32)g_currentLevel->flags) ^ needed) < 1;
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
        // open when none of the needed goals is missing from the done ones
        open = ((needed & (u32)g_currentLevel->flags) ^ needed) < 1;
    }
    return open;
}

// Script built-in: stores value under key in the four key/value slots of the level record
// levelId, reusing the slot that already has that key and otherwise the first free one (key 0);
// nothing when all four hold other keys.
void SetEntrySlotValue(void* self, s32 levelId, s32 key, s32 value)
{
    EntrySlotTable* table = (EntrySlotTable*)GetLevelRecord(levelId);
    if (table) {
        EntrySlot* found = 0;
        for (u32 i = 0; i < 4; i++) {
            EntrySlot* slot = &table->slots[i];
            if (found == 0 && slot->key == 0) {
                found = slot;
                continue;
            }
            if (slot->key == key) {
                found = slot;
                break;
            }
        }
        if (found) {
            found->key = key;
            found->value = value;
        }
    }
}

// Script built-in: the value stored under key in the four slots of the level record levelId
// (SetEntrySlotValue), or 0.
s32 GetEntrySlotValue(void* self, s32 levelId, s32 key)
{
    EntrySlotTable* table = (EntrySlotTable*)GetLevelRecord(levelId);
    if (table != 0) {
        EntrySlot* slot = table->slots;
        for (u32 i = 0; i < 4; i++) {
            if (slot->key == key) {
                return slot->value;
            }
            slot++;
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

// Script built-in: picks a random count between minCount and maxCount and, if it is not 0,
// scatters that many coins around center in the current world.
void ScatterRandomCoins(void* unused, s32 minCount, s32 maxCount, void* center)
{
    s32 count = RandomIntInRange(minCount, maxCount);
    if (count != 0) {
        ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, (Vec4*)center, count, 0);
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

// For the script built-ins: sets the current level's extra-life meter, clamped to 0..1.
void SetScriptExtraLifeMeter(void* unused, f32 level)
{
    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, level);
}

// For the script built-ins: the current level's extra-life meter.
void GetScriptExtraLifeMeter(void* unused, f32* out)
{
    *out = g_currentLevel->extraLifeMeter;
}

// Counts one more hold on the scene pad flag; the first hold sets PAD_SELECT_SCENE, which takes the
// pad from the controlled object, the camera and the pause (an in-engine cutscene holds it).
void AcquirePadSelectFlag(World* self)
{
    if (++self->padSelectHolds == 1) {
        SetPadSelectFlags(PAD_SELECT_SCENE);
    }
}

// Drops one hold on the scene pad flag; when the count reaches 0, PAD_SELECT_SCENE is cleared.
void ReleasePadSelectFlag(World* self)
{
    if (--self->padSelectHolds == 0) {
        ClearPadSelectFlags(PAD_SELECT_SCENE);
    }
}

// Whether anything holds the scene pad flag (AcquirePadSelectFlag): guards then do not see Sly and
// hits do not count.
s32 IsPadSelectFlagHeld(World* self) { return self->padSelectHolds > 0; }

// For the script built-ins: whether there is a streamed voice (HasStreamVoice).
void GetHasStreamVoice(void* self, s32* out)
{
    *out = HasStreamVoice();
}

// Sets both the world's value and its target to value, so there is no transition.
void SetWorldValueAndTarget(World* self, f32 value)
{
    self->valueTarget = value;
    self->value = value;
}

// Sets the target the world's value moves toward (StepWorldValueTowardTarget).
void SetWorldValueTarget(World* self, f32 value) { self->valueTarget = value; }

// Ends the active step sequence when it is a framed caption or a cutscene not yet closing, by
// popping its Binocucom screen (EndBinocucomScreen closes it); a conversation's screen is popped by
// the player's own Binocucom state (ControlPlayer).
void PopActiveSequenceElement(World* world)
{
    StepSequence* sequence = g_activeStepSequence;
    if (sequence != 0 && sequence->state != SEQUENCE_STATE_CLOSING) {
        if (sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION || sequence->mode == SEQUENCE_MODE_CUTSCENE) PopStackElement(&g_elementStack);
    }
}

// Stores pageWord as the pause menu's page word and shows page page of its layer.
void ShowPauseMenuPageWith(void* unused, s32 page, s32 pageWord)
{
    // the page word is written unaligned
    PauseMenu* menu = &g_pauseMenuElement;
    ((PackedWord*)&menu->walker)->v = pageWord;
    SetPauseMenuLayerPage(&g_pauseMenuElement, 0, page);
}

// Counts one more hold on the letterbox element; the first hold shows it with a hold time of 0.
void ShowLetterbox(World* self)
{
    if (++self->letterboxHolds == 1) {
        SetScreenElementHoldTime(&g_letterboxElement, 0.0f);
        g_letterboxElement.vt->show(&g_letterboxElement);
    }
}

// Drops one hold on the letterbox element; when the count reaches 0 it is hidden.
void HideLetterbox(World* self)
{
    if (--self->letterboxHolds == 0) {
        g_letterboxElement.vt->hide(&g_letterboxElement);
    }
}

LINKER_REMNANT(func_001DDBF0);

// For the script built-ins: pushes a sound level (PushSoundLevel).
SoundLevelEntry* PushSoundLevelBuiltin(World* self, s32 level)
{
    return PushSoundLevel(level);
}

// For the script built-ins: removes a sound level and recomputes the level in force.
void RemoveSoundLevelBuiltin(World* self, SoundLevelEntry* entry)
{
    RemoveSoundLevelAndRecompute(entry);
}

// Makes an object the world's active follower (NotifyWorldActiveFollower calls it).
void SetWorldActiveFollower(World* self, void* follower)
{
    self->activeFollower = follower;
}

// Calls slot 50 of the active follower's method table, if there is a follower and a method.
void NotifyWorldActiveFollower(World* self)
{
    ActiveFollowerChild* follower = (ActiveFollowerChild*)self->activeFollower;
    if (follower != 0) {
        ActiveFollowerFn method = follower->vtbl[50];
        if (method != 0) {
            method(follower);
        }
    }
}

// Makes reward bit number bit usable again in this world (GetUsableVaultRewards).
void AllowWorldVaultRewardBit(World* self, s32 bit)
{
    self->allowedVaultRewards |= 1 << bit;
}

// Takes reward bit number bit out of what Sly can use in this world (GetUsableVaultRewards).
void DisallowWorldVaultRewardBit(World* self, s32 bit)
{
    self->allowedVaultRewards &= ~(1 << bit);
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
