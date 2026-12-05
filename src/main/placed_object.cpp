// SPDX-License-Identifier: CC0-1.0
// 0x1233C0 to 0x130168: the state triggers (classes 0x22 and 0x2F), the placed object's set-up,
// update and loading (InitPlacedObject to LoadPlacedObject), its range, sound and colour records, the
// code checksum, the animation players and their events, the id filter object, the sector stream
// reader and three object helpers. Its .rodata runs from 0x2499F0 to 0x249C90, its .data from
// 0x260E70. Its start is an edge retail proves; its end is a choice, the cut before
// curve_segment.cpp made on loop.c's threshold (that file's head), which no boundary signal shows.
// Between the two it could still be several files.
#include "common.h"
#include "player_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "game_clock.h"
#include "list_iter.h"
#include "placed_object.h"
#include "object_event.h"
#include "state_trigger.h"
#include "timed_object.h"
#include "transform_object.h"
#include "state_walker.h"
#include "screen_element.h"
#include "masked_collider.h"
#include "world.h"
#include "animation.h"
#include "attachment.h"
#include "anim_curve.h"
#include "range_record.h"
#include "cursor_animator.h"
#include "sound_record.h"
#include "screen_fade.h"
#include "object_link.h"
#include "target_binding.h"
#include "globals.h"
#include "pad_record.h"
#include "movie_player.h"
#include "object_cycler.h"
#include "paired_object.h"
#include "buffered_stream.h"
#include "ring_params.h"
#include "flag_table.h"
#include "id_lookup_object.h"
#include "key_record.h"
#include "object_pool.h"
#include "script_value.h"
#include "sound_level.h"
#include "effect.h"
#include "texture_render_object.h"
#include "value_list_object.h"
#include "shapes.h"
#include "anim_curve.h"
#include "object_finder.h"
#include "list_walk.h"
#include "model_part.h"
#include "scaled_transform.h"
#include "functions/agent.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/disc_access.h"
#include "functions/effect_spawner.h"
#include "functions/entry_queue.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/iop_file_client.h"
#include "functions/item_column.h"
#include "functions/main_loop.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object_model.h"
#include "functions/player.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/range_record.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/binocucom.h"
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "code_checksum.h"
#include "switched_collider.h"
#include "id_filter_object.h"
#include "aim_blend_grid.h"
#include "object_message.h"
#include "queued_call.h"
#include "stream_reader.h"
#include "key_id.h"
#include "game_progress.h"
#include "base_object.h"
#include "stream_reader_window.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/object_properties.h"
#include "functions/pose_source.h"
#include "functions/script_machine.h"
#include "functions/world.h"
#include "color_quad.h"

struct PackedRampProfile;

// Class ids this file's code asks IsObjectOfKind about or creates (config/us/classes.tsv).
#define CLASS_AGENT 0x08            // Agent: told AddAgentStateTrigger
#define CLASS_COUNTED_OBJECT 0x22   // CountedObject: kept by a state trigger, tells it when done
#define CLASS_TIMED_OBJECT 0x30     // TimedObject: a state trigger's outputs
#define CLASS_AIM_SPOT 0x75         // AimSpot (transform_object.h)
#define CLASS_POINT_OBJECT 0x7E     // point_object.h
#define CLASS_STATE_GRAPH 0x88      // a state trigger's state graph (a child)

// The states of a state trigger (StateTrigger::state; -1 before its first).
enum StateTriggerState {
    STATE_TRIGGER_IDLE = 0,
    STATE_TRIGGER_DONE = 1,     // off for good, its flag-table bit set
    STATE_TRIGGER_ACTIVE = 2,
};
// The states of a state trigger's state graph its walker heads for in each state.
#define STATE_GRAPH_IDLE 0x21A
#define STATE_GRAPH_ACTIVE 0x21F
#define STATE_GRAPH_DONE 0x220
#define SOUND_STATE_TRIGGER_ACTIVE 0x15     // played while active, unless silent
#define SOUND_LEVEL_STATE_TRIGGER 0x6B
// Script events (TriggerScriptEvent) this file's code fires.
#define SCRIPT_EVENT_UPDATE 1
#define SCRIPT_EVENT_ACTIVATED 2
#define SCRIPT_EVENT_DONE 3
#define SCRIPT_EVENT_REGISTERED 4
#define SCRIPT_EVENT_UNREGISTERED 5
#define SCRIPT_EVENT_DONE_AGAIN 0x16  // done, its flag-table bit already set (a later visit [inference])

// Bits of PlacedObject::flags (bit numbers where the code shifts by them, masks otherwise).
#define PLACED_FLAG_SPECIAL_BIT 32                  // SetPlacedObjectSpecialFlag's bit
#define PLACED_FLAG_CAMERA_BIT 36                   // in the camera's object list while attached
#define PLACED_FLAG_CAMERA_OBJECT (1ull << PLACED_FLAG_CAMERA_BIT)
#define PLACED_FLAG_IN_START_LISTS (1ull << 37)     // a root in the world's pendingStarts (and updatedObjects)
#define PLACED_FLAG_FROZEN (1ull << 38)             // its children are frozen too (setFrozen)
#define PLACED_FLAG_ROOT_TAKEN ((u64)1 << 46)       // a root CreateAnimationPlayer has listed already
// Bits of a class descriptor's flags.
#define DESC_FLAG_PLACED 1      // a placed-object kind (moves and updates with its parent)
#define DESC_FLAG_UPDATED 2     // kept in the world's updatedObjects
// Notifications (sendNotification) of attach and detach.
#define NOTIFY_ATTACHED 1
#define NOTIFY_DETACHED 2
#define FADE_DISTANCE_UNSET 3.4028235e+38f  // the largest float: no fade
#define ALL_VISIBILITY_BITS 0x0FFFFFFF

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();
typedef void (*PositionAtFn)(PlacedObject* self, f32 t, Vec4* pos, Vec4* vel);
typedef void (*RotationAtFn)(PlacedObject* self, f32 t, Mat3* rot, Vec4* spin);
// A source of an object's pose (BlendSourceEntry's mover and sub): its first method gives the pose at a
// time and scale, a vector and a second value (SampleAnimationFrameChain).
typedef void (*PoseSampleFn)(void* src, PlacedObject* o, f32 t, f32 scale, s32 z, void* a, Vec4* b);

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels
extern u8 D_002623D8[];
extern const Fn_Table g_trackPoseSourceMethods[10];
extern RangeRecord g_sharedRangeRecord;
extern u8 g_aimSwitchPoseSourceMethods[];
// Tables of functions this file's code reads: a class's methods, or a dispatch table by kind.
extern const Fn_Table g_linkedPoseSourceMethods[10];
extern const Fn_Table g_identityPoseSourceMethods[10];
extern const Fn_Table g_aimPoseSourceBases[26];
extern u8 g_codeChecksumEnd[];
extern u8 g_markStacks[];

AnimationPlayer* NewAnimationPlayer(World* pool);
void CloseStreamReader(StreamReader* self);
s32 IsObjectOfKind(BaseObject* list, s32 key);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void ClearRootTries(PlacedObject* self);
s32 IsVelocityNegligible(void* a);
s32 IsSpinNegligible(void* a);
void ResolveFollowRecordObjects(PlacedObject* self);
void SetAimTarget(PlacedObject* self, void* b);
void StartAnimationFromContext(PlacedObject* self);
void InsertAttachment(PlacedObject* self, Attachment* src);
void ApplyPulsingColorToObjectTree(PlacedObject* self, f32 dt);
void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos,
                   Vec4* outDir);
void CreateAnimationPlayer(Animation* self, BaseObject* alt, s32 npairs, TargetBinding* pairs, s32 flags, AnimationPlayer** out, f32 startTime, f32 speed);
void TransformPointBetweenFrames(PlacedObject* from, PlacedObject* to, Vec4* in, Vec4* out);
void TransformRotationBetweenFrames(PlacedObject* from, PlacedObject* to, Mat3* in, Mat3* out);
void TransformDirectionBetweenFrames(PlacedObject* from, PlacedObject* to, Vec4* in, Vec4* out);
void ComputeObjectMotionInFrame(PlacedObject* self, PlacedObject* top, Vec4* origin, Vec4* vel, Vec4* spin, Vec4* accel, Vec4* spinAccel);
void ConvertVectorsBetweenObjectFrames(BaseObject* vec, BaseObject* motion, void* c, void* inVel, void* inSpin, s32 inAccel, s32 inSpinAccel, u8* outVel, u8* outSpin, s32 outAccel, s32 outSpinAccel);
void SetOrientationSourceMode(PlacedObject* self, s32 value);
void InitRangeRecord(void* self);
void SetRotationRamp(PlacedObject* self, PackedRampProfile* src);
void SetGroupActivityMode(PlacedObject* self, u32 value);
void SetVelocitySpring(PlacedObject* self, Quad16* src);
void SetPositionRamp(PlacedObject* self, PackedRampProfile* src);
void SetPositionSpring(PlacedObject* self, Quad16* value);
extern void SetPositionSourceMode(PlacedObject* self, s32 value);
extern void EnsureBaseAttachment(void*);
extern void SortAttachments(void*);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void MoveAnimationTrackToEnd(Animation* a, AnimationTrack* b);
void ReadAnimationEvents(void* unused, BufferedStream* r, s32 flag, s32* count, AnimEvent** out);
void SetRotationSpring(PlacedObject* self, Quad16* src);
void SetSpinSpring(PlacedObject* self, Quad16* src);
s32 IsReadPending(StreamReader* self);
extern "C" s32 SyncDiscNCommand(s32 mode);
void CommitChunk(StreamReader* self);
void StartLinkedObjectAnimation(Animation* self);
void CreateAnimationPlayerWithoutPresetTargets(Animation* self, BaseObject* alt, f32 startTime, f32 speed, s32 flags, AnimationPlayer** out);
void SeekAnimationPlayer(AnimationPlayer* self, s32 mode, f32 time, f32 speed);
void SetAnimationPlayerSpeed(AnimationPlayer* self, f32 x);
void ApplyListedPoseSources(AnimationPlayer* self, s32 flag);
void SettleListedPoseSources(AnimationPlayer* self);
void RunSeekAnimationEvents(AnimationPlayer* self, Animation* sub, s32* out);
void StopAnimationPlayer(AnimationPlayer* self);
void SeekAnimationEventCursor(AnimationPlayer* self);
extern "C" s32 GetDiscError();
s32 OpenSectorStream(StreamReader *self, s32 sector, s32 size);
void StartChunkRead(StreamReader* self);
void RunAnimationEvent(AnimationPlayer* self, AnimEvent* msg, s32* out);
void NotifyAnimationPlayerCallbacks(AnimationPlayer* self, s32 kind, void* msg);
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 v);
extern "C" f32 FloatRemainder(f32 x, f32 y);
void StartPlacedObject(PlacedObject* self);
s32 IsAccelerationNegligible(void* a);
s32 IsSpinAccelerationNegligible(void* a);
void OrthonormalizeMatrix(Mat3* m);
void BuildCameraFacingMatrix(void* unused0, Camera* cam, s32 unused2, f32* pos, Mat4A* m);
extern "C" f32 Sine(f32 x);
void LoadFollowRecord(PlacedObject* self, void* stream);
BlendSourceEntry* FindEntryByObjectId(Animation* self, BaseObject* key);
void RefineNearestAnimationPathTime(f32 end, f32 radius, AnimationTrack* track, PlacedObject* owner, Vec4* point, f32 t, f32* outT,
                   Vec4* outPos, Vec4* outDir);
extern "C" f32 Arccosine(f32 x);

f32 g_defaultPositionSpring[4] = { 0.0f, 15.0f, 0.0149999997f, 0.0f };
f32 g_defaultVelocitySpring[4] = { 0.0f, 2.5f, 0.00249999994f, 0.0f };
f32 g_defaultRotationSpring[4] = { 0.0f, 15.0f, 1.5f, 0.0f };
f32 g_defaultSpinSpring[4] = { 0.0f, 2.5f, 0.25f, 0.0f };
f32 g_defaultPositionRamp[4] = { 1500.0f, 0.0f, 0.5f, 4500.0f };
f32 g_defaultRotationRamp[4] = { 15.0f, 0.0f, 0.5f, 45.0f };
f32 g_fadeRampProfile[4] = { 2.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_steeringHeadingCurve[4] = { -50.0f, 4.0f, 0.0f, 0.0f };
f32 g_steeringHeadingLimits[4] = { 0.0f, 400.0f, 0.0f, 0.0f };

// An entry of PlacedObject::partStates: its word at +8.
struct PartState { u8 pad[8]; s32 value; };

// Two stores of the set-up written as small inline helpers, the form retail's code has: a value
// passed as an int, and a matrix copied through its own pointer (as each copy's own register).
struct SetupStores {
    static void SetOrientationMode(PlacedObject* o, s32 value) { o->defaultOrientationMode = value; }
    static void Copy(Mat3* dst, const Mat3* src) { *dst = *src; }
};

// What slot 29 tells the object's listeners (kind 3): the position before, and the object.
struct MoveNotice {
    void* self;
    u8 pad[0xC];
    Vec4 q;
};

// A value kept within [lo, hi].
struct ClampRange {
    static f32 Of(f32 x, f32 lo, f32 hi)
    {
        if (x < lo) {
            return lo;
        }
        if (hi < x) {
            return hi;
        }
        return x;
    }
};

struct FindStartAnimation {
    static Animation* Of(PlacedObject* self, AnimationStart* ctx)
    {
        if (ctx->anim != 0) {
            return ctx->anim;
        }
        return (Animation*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, ctx->key, self);
    }
};

struct StartBindingFrame : TargetBinding { u8 pad0[8]; f32 tmp; };

struct TakeFrameLocals {
    u8 a20[16];
    u8 a30[16];
    u8 a40[16];
    u8 a50[16];
    u8 pad60[0x30];
};

// A quadword moved whole (lq/sq), and the frame of the four scaled-spring setters: the
// default profile, the argument as a quadword and their product.
typedef u64 U128 __attribute__((mode(TI)));
struct ScaledSpringFrame { U128 r; U128 a; U128 b; };

// A ramp profile (+0x21C, +0x220) as the setters copy it: four floats at an address they do not
// trust to be aligned.
struct __attribute__((packed)) PackedRampProfile { f32 x, y, z, w; };

struct EulerLocals { f32 tmp[4]; f32 out[4]; u8 pad[0x20]; };

s32 g_checksumMismatch[4];

// The 0xC-byte payload of kinds 21 and 23: the owner id of the attachment the event drives
// (RunAnimationEvent reads it first), then two floats.
struct EventAttachmentDrive { s32 owner; f32 f4; f32 f8; };
// The 0x28-byte record of a kind 0 event (a sound): up to six sound ids, one picked at random
// each time other than the last (RunAnimationEvent), the object it plays on, and its ranges.
struct SoundChoice {
    s16 count;
    s16 ids[6];
    s16 cur;
    s16 target;
    u8 pad12[2];
    s32 nearRange;
    s32 farRange;
    f32 pitch;
    f32 startParam;
    f32 baseVolume;
};

#define F32(x) (*(f32*)&(x))
#define H0(x) (*(s16*)&(x))
#define H2(x) (*((s16*)&(x) + 1))

// An entry of the table at PlacedObject::keyedValues (f2B8 of them): a key and the values it selects.
struct KeyedValues { s32 key; f32* values; };

// Sets an attachment's valueMode and tells whether it changed.
struct SetMode3 {
    static s32 Of(Attachment* a, s32 v) { s32 o = a->valueMode; a->valueMode = v; return o != v; }
};

struct ListWalkNextPlaced {
    static PlacedObject* Of(ListFrame* it)
    {
        PlacedObject* obj = *(PlacedObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct NextAttachment {
    static Attachment* Of(ListFrame* it)
    {
        Attachment* node = *(Attachment**)it->link;
        it->link = (u8*)node + it->offset;
        return node;
    }
};

ColorRecord g_colorPresets[4] = {
    { { 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x42F00000, 0x433E0000, 0x42E60000, 0x00000000, 0x42F00000, 0x433E0000, 0x42700000, 0x00000000, 0x40000000, 0x00000000, 0x00000000, 0x00000000 } },
    { { 0x00000001, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x437F0000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000, 0x00000000, 0x00000000 } },
    { { 0x00000002, 0x00000000, 0x00000000, 0x00000000, 0x42F00000, 0x437F0000, 0x437F0000, 0x00000000, 0x42F00000, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000, 0x00000000, 0x00000000 } },
    { { 0x00000003, 0x00000000, 0x00000000, 0x00000000, 0x43700000, 0x437F0000, 0x437F0000, 0x00000000, 0x43700000, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000, 0x00000000, 0x00000000 } }
};

ColorRecord g_defaultColorRecord[2] = {
    { { 0x00000004, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x437F0000, 0x437F0000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000, 0x00000000, 0x00000000 } },
    { { 0x00000005, 0x00000000, 0x00000000, 0x00000000, 0x43960000, 0x437F0000, 0x437F0000, 0x00000000, 0x43960000, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000, 0x00000000, 0x00000000 } }
};

// RunAnimationEvent's stop flag and the script event's argument, side by side in the frame.
struct EndEventLocals { s32 stop; s32 eventArg; };

struct EventObjectPair {
    s32 animationId;
    s32 targetId;
    s32 f8;
    f32 fC;
};
union EventScratch {
    SlotMessage req;
    Vec4U v[3];
    void* p[3];
    s32 w[3];
};

// the node keeps the inline setter of its second mode byte that retail's code calls (see NOTES.md)
struct TrackAttachment : TrackFollowAttachment {
    void SetMode(s32 mode) { rotationMode = mode; }
};

struct FalloffRange { u32 field0; f32 minimum; f32 maximum; };
struct RangeFalloffOwner { u8 pad0[8]; FalloffRange* range; };

// The bitfields make `n->f10 = n->f11 = 3` store from two registers, as retail does.
struct TrackAttachmentBits {
    u8 pad0[0x10]; s32 mode0 : 8; s32 mode1 : 8; s32 mode2 : 8; s32 mode3 : 8; s32 key;
    u8 pad1[0x1C - 0x18]; AnimationPlayer* player;
    u8 pad2[0x28 - 0x20]; s32 index;
};

// Slot 76 of a counted object (class 0x22): unless it holds its count, tells its state trigger
// one more of its objects is done, then runs the masked collider's activation handling.
void ReleaseCountedObject(CountedObject* object)
{
    if (!object->hold)
        CountStateTriggerDone(object->counter);
    HandleMaskedColliderActivation(object);
}

// Sets the state trigger a counted object tells when it is done (ResolveStateTriggerObjects).
void SetCountedObjectCounter(CountedObject* object, StateTrigger* trigger)
{
    object->counter = trigger;
}

// Slot 0 (set-up) of a state trigger: a collider with no state yet (-1) and its own bit of the
// flag table, which remembers that it was done.
void InitStateTrigger(StateTrigger* self)
{
    InitCollider(self);
    self->state = -1;
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
}

// Slot 16 (start) of a state trigger: queues ResolveStateTriggerObjects for once every object is
// started, starts it as a placed object, and makes its first child of the state graph class its
// state graph, which gets a walker and is started.
void StartStateTrigger(StateTrigger* self)
{
    ListFrame it;
    AppendQueuedCall(self->world, (void*)ResolveStateTriggerObjects, self, 0, 0);
    StartPlacedObject(self);
    ListWalkBegin::Of(&it, &self->children);
    BaseObject* child;
    while ((child = ListWalkNextBase::Of(&it)) != 0) {
        if (IsObjectOfKind(child, CLASS_STATE_GRAPH) != 0) {
            if (self->stateGraph == 0) {
                self->stateGraph = child;
            }
        }
    }
    if (self->stateGraph != 0) {
        self->walker = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 1);
        ResolveAndStartObject((BaseObject*)self->stateGraph);
    }
    g_activeListFrames = it.prev;
}

// Slot 9 (copy) of a state trigger: copies the collider but keeps its own flag-table bit.
void CopyStateTrigger(StateTrigger* self, StateTrigger* src)
{
    s32 flagIndex = self->flagIndex;
    CopyCollider(self, src);
    self->flagIndex = flagIndex;
}

// Slot 17 (per-frame update) of a state trigger: an active trigger with a timeout goes back to
// idle once it has passed; once every counted object is done it is done for good; and while it is
// active and Sly is in a key scene, each counted object handles its activation (its slot 72).
void UpdateStateTrigger(StateTrigger* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->state == STATE_TRIGGER_ACTIVE && self->timeout != 0.0f) {
        if (self->timeout < g_gameClock.time - self->stateTime) {
            SetStateTriggerState(self, STATE_TRIGGER_IDLE);
            return;
        }
    }
    if (self->countedIdCount > 0) {
        if (self->done == self->countedIdCount) {
            SetStateTriggerState(self, STATE_TRIGGER_DONE);
            return;
        }
    }
    if (self->state != STATE_TRIGGER_ACTIVE) {
        return;
    }
    if (g_player->state != PLAYER_STATE_KEY_SCENE) {
        return;
    }
    for (s32 i = 0; i < self->countedIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->countedIds[i], self);
        if (found != 0 && IsObjectOfKind(found, CLASS_COUNTED_OBJECT) != 0) {
            CountedObject* counted = (CountedObject*)found;
            counted->desc20()->handleActivation(counted);
        }
    }
}

// The call StartStateTrigger queues: finds the objects of the trigger's three id lists, keeping
// the counted objects found (each told this trigger is its counter), the timed objects as its
// outputs (each told the trigger) and telling each agent; then starts done when its flag-table bit
// says it was done before, else idle.
void ResolveStateTriggerObjects(StateTrigger* self)
{
    s32 kept = 0;
    s32 i;
    for (i = 0; i < self->countedIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->countedIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_COUNTED_OBJECT)) {
            SetCountedObjectCounter((CountedObject*)found, self);
            kept++;
        }
    }
    self->countedIdCount = kept;
    for (i = 0; i < self->itemIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->itemIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_TIMED_OBJECT)) {
            s32 slot = self->outCount;
            self->outItems[slot] = (TimedObject*)found;
            self->outCount = slot + 1;
            ((TimedObject*)found)->desc30()->setTrigger((TimedObject*)found, self);
        }
    }
    for (i = 0; i < self->agentIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->agentIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_AGENT)) {
            AddAgentStateTrigger((Agent*)found, self);
        }
    }
    if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        SetStateTriggerState(self, STATE_TRIGGER_DONE);
    } else {
        SetStateTriggerState(self, STATE_TRIGGER_IDLE);
    }
}

// Switches the trigger to a new state (a StateTriggerState) and records the time. Leaving the
// active state ends its sound, sound level and targets' walkers; each state then sends the state
// graph's walker to its own state and tells the outputs. D_002623D8 counts the active triggers.
void SetStateTriggerState(StateTrigger* self, s32 state)
{
    s32 previous = self->state;
    if (previous == state) {
        return;
    }
    // Leaving the active state: its sound, sound level and targets' walkers end
    switch (previous) {
    case STATE_TRIGGER_IDLE:
    case STATE_TRIGGER_DONE:
        break;
    case STATE_TRIGGER_ACTIVE:
        StopSoundRecord((PlayingSound*)self->sound, 0);
        ReleaseSoundLevel((SoundLevelEntry*)self->soundLevel);
        SetGatheredWalkerTargets(self->world, self->targetEntryCount, (ZoneTargetEntry*)self->targetEntries, self, 0);
        if (state == STATE_TRIGGER_DONE) {
            ReleaseCounterRef((RefCounted*)D_002623D8);
        }
        break;
    }
    self->state = state;
    self->stateTime = g_gameClock.time;
    switch (state) {
    case STATE_TRIGGER_IDLE:
        if (self->walker != 0) {
            SetStateWalkerTarget(self->walker, STATE_GRAPH_IDLE);
        }
        ResetStateTriggerOutputModes(self);
        break;
    case STATE_TRIGGER_DONE:
        // The walker jumps to its state; the script hears whether it was done before
        if (self->walker != 0) {
            TeleportStateWalker(self->walker, STATE_GRAPH_DONE);
        }
        EndStateTriggerOutputs(self);
        if (TestFlagTableBit(&g_flagTable, self->flagIndex) != 0) {
            TriggerScriptEvent(self, SCRIPT_EVENT_DONE_AGAIN, 0, 0);
        } else {
            TriggerScriptEvent(self, SCRIPT_EVENT_DONE, 0, 0);
        }
        SetFlagTableBit(&g_flagTable, self->flagIndex);
        break;
    case STATE_TRIGGER_ACTIVE:
        if (self->walker != 0) {
            SetStateWalkerTarget(self->walker, STATE_GRAPH_ACTIVE);
        }
        if (self->silent == 0) {
            StartSoundEffect(SOUND_STATE_TRIGGER_ACTIVE, (PlayingSound**)&self->sound, self, 0, 8000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        self->soundLevel = PushSoundLevel(SOUND_LEVEL_STATE_TRIGGER);
        FinishStateTriggerOutputs(self);
        SetGatheredWalkerTargets(self->world, self->targetEntryCount, (ZoneTargetEntry*)self->targetEntries, self, 1);
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
        IncrementCounter((Counter*)D_002623D8);
        break;
    }
}

// Sets the trigger's state from a message's mode: 0 activates it, 1 makes it idle, 2 done; other
// modes do nothing.
void SetStateTriggerStateFromMessage(StateTrigger* self, s32 mode)
{
    s32 state;
    switch (mode) {
    case 0: state = STATE_TRIGGER_ACTIVE; break;
    case 1: state = STATE_TRIGGER_IDLE; break;
    case 2: state = STATE_TRIGGER_DONE; break;
    default: return;
    }
    SetStateTriggerState(self, state);
}

// Counts one more of the trigger's counted objects done (ReleaseCountedObject calls it).
void CountStateTriggerDone(StateTrigger* self)
{
    self->done++;
}

// Going idle: each output with no initial state of its own (-1) is set back to mode 0 (its slot
// 73, when it has one).
void ResetStateTriggerOutputModes(StateTrigger* self)
{
    for (s32 i = 0; i < self->outCount; i++) {
        TimedObject* output = self->outItems[i];
        if (output->initialState == -1 && output->desc30()->setMode != 0) {
            output->desc30()->setMode(output, 0);
        }
    }
}

// Done: asks each output to end (its slot 74, when it has one).
void EndStateTriggerOutputs(StateTrigger* self)
{
    s32 i;
    for (i = 0; i < self->outCount; i++) {
        TimedObject* output = self->outItems[i];
        void (*requestEnd)(TimedObject*) = output->desc30()->requestEnd;
        if (requestEnd != 0) {
            requestEnd(output);
        }
    }
}

// Activated: tells each output to finish (its slot 75, when it has one).
void FinishStateTriggerOutputs(StateTrigger* self)
{
    s32 i;
    for (i = 0; i < self->outCount; i++) {
        TimedObject* output = self->outItems[i];
        void (*finish)(TimedObject*) = output->desc30()->finish;
        if (finish != 0) {
            finish(output);
        }
    }
}

// Appends the id of a counted object, while there is room (4).
void AddStateTriggerCountedId(StateTrigger* self, s32 id)
{
    u32 count = self->countedIdCount;
    if (count < 4) {
        self->countedIds[count] = id;
        self->countedIdCount = count + 1;
    }
}

// Appends the id of an output (a timed object), while there is room (16).
void AddStateTriggerItemId(StateTrigger* self, s32 id)
{
    u32 count = self->itemIdCount;
    if (count < 16) {
        self->itemIds[count] = id;
        self->itemIdCount = count + 1;
    }
}

// Appends the id of an agent to tell, while there is room (6).
void AddStateTriggerAgentId(StateTrigger* self, s32 id)
{
    u32 count = self->agentIdCount;
    if (count < 6) {
        self->agentIds[count] = id;
        self->agentIdCount = count + 1;
    }
}

// Adds or updates an entry of the walker targets the trigger sets when active (8 at most): in
// state onState, the object id's walker goes to state (key selects the entry).
void AddStateTriggerTableEntry(StateTrigger* self, s32 onState, s32 id, s32 key, s32 state)
{
    UpsertKeyedEntry((ZoneTargetEntry*)self->targetEntries, 8, &self->targetEntryCount,
              onState, id, key, state);
}

// Appends each output to the script list being built; false as soon as one is refused.
s32 TestStateTriggerItemsAccepted(StateTrigger* self, void* list)
{
    s32 i;
    for (i = 0; i < self->outCount; i++) {
        if (AppendPropertyToScriptList((ScriptListBuilder*)list, &self->outItems[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

ASM_FUNC(func_00123DC0);

ASM_FUNC(func_00123E00);

ASM_FUNC(func_00123E48);

ASM_FUNC(func_00123E88);

// Slot 0 (set-up) of a placed object: its lists linked through their members' own links, the
// culling modes of a root or a child, no fade, every visibility bit, the default springs and ramps
// and identity rotations.
void InitPlacedObject(PlacedObject* self)
{
    SetListLinkOffset(&self->children, 0x1C);      // BaseObject::next
    SetListLinkOffset(&self->linkList, 0x58);      // PlacedObject::linkListEntry
    // A child is culled by its parent; a root culls itself
    if (self->parent != 0) {
        self->visibilityMaskMode = 1;
        self->areaCullMode = 0;
    } else {
        self->visibilityMaskMode = 2;
        self->areaCullMode = 2;
    }
    InitObject(self);
    self->fadeDistanceFar = FADE_DISTANCE_UNSET;
    self->visibilityMask = ALL_VISIBILITY_BITS;
    self->fadeDistanceNear = FADE_DISTANCE_UNSET;
    SetupStores::SetOrientationMode(self, -1);
    self->defaultPositionMode = -1;
    self->positionSpring = (u8*)g_defaultPositionSpring;
    self->velocitySpring = (u8*)g_defaultVelocitySpring;
    self->rotationSpring = (u8*)g_defaultRotationSpring;
    self->spinSpring = (u8*)g_defaultSpinSpring;
    self->positionRamp = (u8*)g_defaultPositionRamp;
    self->rotationRamp = (u8*)g_defaultRotationRamp;
    self->surfaceKind = 0;
    SetupStores::Copy(&self->rot, &g_identityMatrix);
    SetupStores::Copy(&self->worldRot, &g_identityMatrix);
    SetupStores::Copy(&self->initialRot, &g_identityMatrix);
    SetListLinkOffset(&self->attachments, 8);      // Attachment::link
}

// Slot 4 (attach) of a placed object, when it enters the live tree: registers it in the world
// (slot 6), attaches each child and tells its listeners it is attached.
void AttachPlacedObject(PlacedObject* self)
{
    ListFrame it;
    ListWalkBegin::Of(&it, &self->children);
    self->desc->registerInWorld(self);
    BaseObject* child;
    while ((child = ListWalkNextBase::Of(&it)) != 0) {
        child->desc->attach(child);
    }
    self->desc->sendNotification(self, NOTIFY_ATTACHED, self);
    g_activeListFrames = (ListFrame*)it.prev;
}

// Slot 6 (register in the world) of a placed object, run by AttachPlacedObject. A root goes in the
// world's lists (one of its own for an object with a frame-step clock) and heads its link list; a
// child shares its parent's root and is frozen with it. Then the pose is seeded from the position
// and orientation attachments, the camera and range record take it, its world frame is computed
// and the script hears it is registered.
void RegisterPlacedObject(PlacedObject* self)
{
    Vec4 pos;
    Vec4 rate;
    Mat3 rot;
    RegisterObject(self);
    World* world = self->world;
    if (!self->parent) {
        self->root = self;
        if (self->frameStepClock) {
            AppendToList(&world->steppedRootObjects, self);
        } else {
            AppendToList(&world->rootPlacedObjects, self);
            self->flags |= PLACED_FLAG_IN_START_LISTS;
            AppendToList((ObjectList*)&world->pendingStarts, self);
            if (self->desc->flags & DESC_FLAG_UPDATED) AppendToList((ObjectList*)&world->updatedObjects, self);
            // Alone in its link list at first, then merged with the members of its link groups
            s32 group = self->linkGroupCount;
            self->linkListOwner = self;
            self->linkList.tail = self;
            group--;
            self->linkList.head = self;
            for (; group >= 0; group--) MergeObjectGroupMembers(world, self->linkGroups[group]);
        }
    } else {
        self->root = ((PlacedObject*)self->parent)->root;
        if (((PlacedObject*)self->parent)->flags & PLACED_FLAG_FROZEN) {
            if (self->desc->setFrozen) self->desc->setFrozen(self, 1);
        }
    }
    if (self->positionAttachment) {
        self->positionAttachment->vt->getPos(self->positionAttachment, 0.0f, &pos, &rate);
        self->desc02()->setPosition(self, &pos);
        self->desc02()->setVelocity(self, &rate);
    }
    if (self->orientationAttachment) {
        self->orientationAttachment->vt->getRot(self->orientationAttachment, 0.0f, &rot, &pos);
        self->desc02()->setRotation(self, &rot);
        self->desc02()->setSpin(self, &pos);
    }
    if (self->flags & PLACED_FLAG_CAMERA_OBJECT) AddCameraObject(g_camera, self);
    if (self->rangeRecord) AppendToList(&self->world->rangeRecords, self->rangeRecord);
    if (self->desc->recomputeFrame) self->desc->recomputeFrame(self);
    TriggerScriptEvent(self, SCRIPT_EVENT_REGISTERED, 0, 0);
    ClearRootTries(self);
}

// Slot 5 (detach) of a placed object, when it leaves the live tree: unregisters it from the world
// (slot 7), detaches each child and tells its listeners it is detached.
void DetachPlacedObject(PlacedObject* self)
{
    ListFrame it;
    ListWalkBegin::Of(&it, &self->children);
    self->desc->unregisterFromWorld(self);
    BaseObject* child;
    while ((child = ListWalkNextBase::Of(&it)) != 0) {
        child->desc->detach(child);
    }
    self->desc->sendNotification(self, NOTIFY_DETACHED, self);
    g_activeListFrames = (ListFrame*)it.prev;
}

// Slot 7 (unregister from the world) of a placed object, run by DetachPlacedObject: undoes
// RegisterPlacedObject. A root leaves the world's lists and gives its link list back; the camera
// and range record drop it, it is unfrozen, and the script hears it is unregistered.
void UnregisterPlacedObject(PlacedObject* self)
{
    UnregisterObject(self);
    World* world = self->world;
    if (self->parent == 0) {
        if (self->frameStepClock != 0) {
            RemoveFromList((ObjectList*)&world->steppedRootObjects, self);
        } else {
            RemoveFromList((ObjectList*)&world->rootPlacedObjects, self);
            u64 flags = self->flags;
            if ((flags & PLACED_FLAG_IN_START_LISTS) != 0) {
                self->flags = flags & ~PLACED_FLAG_IN_START_LISTS;
                RemoveFromList((ObjectList*)&world->pendingStarts, self);
                if ((self->desc->flags & DESC_FLAG_UPDATED) != 0) {
                    RemoveFromList((ObjectList*)&world->updatedObjects, self);
                }
            }
            DissolveObjectLinkList(world, (PlacedObject*)self->linkListOwner);
            self->linkListOwner = 0;
            ClearList(&self->linkList);
        }
    }
    if ((self->flags & PLACED_FLAG_CAMERA_OBJECT) != 0) {
        RemoveCameraObject(g_camera, self);
    }
    if (self->rangeRecord != 0) {
        RemoveFromList((ObjectList*)&self->world->rangeRecords, self->rangeRecord);
    }
    if ((self->flags & PLACED_FLAG_FROZEN) != 0) {
        void (*setFrozen)(BaseObject* self, s32 on) = self->desc->setFrozen;
        if (setFrozen != 0) {
            setFrozen(self, 0);
        }
    }
    ClearRootTries(self);
    self->root = 0;
    TriggerScriptEvent(self, SCRIPT_EVENT_UNREGISTERED, 0, 0);
}

// Saves the object's pose as its initial frame: its position, its rotation without the frame
// offset its class adds (slot removeFrameOffsetFromPose), and that rotation's Euler angles.
void SavePlacedObjectInitialFrame(PlacedObject* self)
{
    self->initialPos = self->pos;
    self->initialRot.r[0] = self->rot.r[0];
    self->initialRot.r[1] = self->rot.r[1];
    self->initialRot.r[2] = self->rot.r[2];
    self->desc02()->removeFrameOffsetFromPose(self, &self->initialRot);
    MatrixToEulerAngles((Mat4*)&self->initialRot, (Vec3*)&self->initialAngles);
}

// Moves the object under a new parent (or none) while keeping its world position, orientation,
// velocity and spin: they are converted into the new parent's frame and given to the object's
// setters. Switching between root and non-root also changes its draw-culling modes.
void ReparentPlacedObject(PlacedObject* self, BaseObject* parent)
{
    Vec4 pos;
    Vec4 vel;
    Vec4 spin;
    Mat3 rot;
    Vec4 localVel;
    Vec4 localSpin;
    Vec4 parentVel;
    Vec4 parentSpin;
    // Both branches point these at vel and spin; retail's code keeps the pointers apart
    Vec4* velIn;
    Vec4* spinIn;
    if (self->parent == parent) {
        return;
    }
    // Its world pose and motion, the motion relative to the world
    pos = self->worldPos;
    rot.r[0] = self->worldRot.r[0];
    rot.r[1] = self->worldRot.r[1];
    rot.r[2] = self->worldRot.r[2];
    if (self->parent != 0) {
        ComputeObjectMotionInFrame(self, 0, &self->worldPos, &vel, &spin, 0, 0);
        velIn = &vel;
        spinIn = &spin;
    } else {
        vel = self->velocity;
        spin = self->angularVelocity;
        velIn = &vel;
        spinIn = &spin;
    }
    // Out of the old parent; the pose into the new parent's frame, the motion relative to it
    self->desc->removeFromParent(self);
    TransformPointBetweenFrames(0, (PlacedObject*)parent, &pos, &self->pos);
    TransformRotationBetweenFrames(0, (PlacedObject*)parent, &rot, &self->rot);
    if (parent != 0) {
        ComputeObjectMotionInFrame((PlacedObject*)parent, 0, &self->worldPos, &parentVel, &parentSpin, 0, 0);
        Vu0::Q(vel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(parentVel));
        Vu0::Q(spin) = Vu0::Sub(Vu0::Q(spin), Vu0::Q(parentSpin));
    }
    TransformDirectionBetweenFrames(0, (PlacedObject*)parent, velIn, &localVel);
    self->desc02()->setVelocity(self, &localVel);
    TransformDirectionBetweenFrames(0, (PlacedObject*)parent, spinIn, &localSpin);
    self->desc02()->setSpin(self, &localSpin);
    // A root culls itself, a child is culled by its parent (unless set otherwise)
    if ((parent == 0) != (self->parent == 0)) {
        if (parent == 0) {
            self->visibilityMaskMode = 2;
            if (self->areaCullMode != 1) {
                self->areaCullMode = 2;
            }
            if (self->fadeCullMode != 1) {
                self->fadeCullMode = 2;
            }
        } else {
            self->visibilityMaskMode = 1;
            if (self->areaCullMode != 1) {
                self->areaCullMode = 0;
            }
            if (self->fadeCullMode != 1) {
                if (self->fadeCullMode != 2 || self->fadeDistanceFar == 1.0e10f) {
                    self->fadeCullMode = 0;
                }
            }
        }
    }
    SavePlacedObjectInitialFrame(self);
    self->parent = parent;
    self->desc->addToParent(self);
}

// Takes the object out of an intermediate frame: its position, rotation, velocity and spin, given
// relative to frame, become relative to frame's parent (adding that parent's motion) through its
// setters, and the result is kept as its initial position and rotation.
void ReframePlacedObject(PlacedObject* self, BaseObject* frame)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 vel;
    Vec4 spin;
    Vec4 sums[2];       // the velocity and the spin in the new frame
    TransformPointBetweenFrames((PlacedObject*)frame, 0, &self->pos, &pos);
    self->desc02()->setPosition(self, &pos);
    TransformRotationBetweenFrames((PlacedObject*)frame, 0, &self->rot, &rot);
    self->desc02()->setRotation(self, &rot);
    ComputeObjectMotionInFrame((PlacedObject*)frame->parent, 0, &pos, &frameVel, &frameSpin, 0, 0);
    TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &self->velocity, &vel);
    TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &self->angularVelocity, &spin);
    Vu0::Set(sums[0], Vu0::Add(Vu0::Q(frameVel), Vu0::Q(vel)));
    Vu0::Set(sums[1], Vu0::Add(Vu0::Q(frameSpin), Vu0::Q(spin)));
    self->desc02()->setVelocity(self, &sums[0]);
    self->desc02()->setSpin(self, &sums[1]);
    self->initialPos = self->pos;
    self->initialRot.r[0] = self->rot.r[0];
    self->initialRot.r[1] = self->rot.r[1];
    self->initialRot.r[2] = self->rot.r[2];
}

// Slot 15 (after loading) of a placed object: resolves its follow record, saves its initial frame,
// finds its aim attachment's target by id, binds its attachments' targets and runs each child's
// own slot 15.
void PostLoadPlacedObject(PlacedObject* self)
{
    ListFrame unused;   // never used: retail's frame has its room
    ResolveFollowRecordObjects(self);
    SavePlacedObjectInitialFrame(self);
    AimAttachment* aim = self->aimAttachment;
    if (aim != 0 && aim->targetId != -1) {
        void* target = FindFirstObjectByIdMode4(self->world, aim->targetId, self);
        if (target != 0) {
            SetAimTarget(self, target);
        }
    }
    BindAttachmentTargets((AttachmentTargets*)self->model, self);
    for (BaseObject* child = (BaseObject*)self->children.head; child != 0; child = child->next) {
        void (*postLoad)(BaseObject* self) = child->desc->postLoad;
        if (postLoad != 0) {
            postLoad(child);
        }
    }
}

// Slot 16 (start) of a placed object, once its world is loaded: starts it as an object, queues the
// start of its animation, starts its attachments, sets its range record up (its ranges from the
// bounding radius when unset, its texture object), starts its sound, allocates its indexed
// attachment slots, starts and detaches the objects its start keys name, and starts its children.
void StartPlacedObject(PlacedObject* self)
{
    ListFrame it;
    StartKeyNode* key;
    BaseObject* keyed;
    ListWalkBegin::Of(&it, &self->children);
    StartObject(self);
    if (self->animationStart != 0) {
        if (self->animationStart->anim != 0 || self->animationStart->key != -1) {
            AppendQueuedCall(self->world, (void*)StartAnimationFromContext, self, 0, 0);
        }
    }
    StartAttachments((AttachmentBlock*)self->model, self);
    if (self->rangeRecord != 0) {
        if (HasRangeRecordRanges(self->rangeRecord) == 0) {
            StoreRangeRecordNear(self->rangeRecord, self->boundRadius);
            StoreRangeRecordFar(self->rangeRecord, self->boundRadius * 0.5f);
        }
        if ((self->rangeRecord)->textureObjectId != -1) {
            (self->rangeRecord)->textureObject = FindFirstObjectByIdMode4(self->world, (self->rangeRecord)->textureObjectId, self);
            if ((self->rangeRecord)->textureObject != 0) {
                BuildTexturePackets((TextureRenderObject*)((self->rangeRecord)->textureObject), self->rangeRecord);
            }
        }
        PrepareRangeRecord(self->rangeRecord);
    }
    // Its sound, unless it has none (id -1)
    if (self->soundRecord != 0) {
        if (self->soundRecord->soundId == -1) {
            self->soundRecord = 0;
        }
        if (self->soundRecord != 0) {
            SoundRecord* sound = self->soundRecord;
            StartSoundEffect(sound->soundId, (PlayingSound**)&sound->soundWord, self, 0, sound->outerRange, sound->innerRange, sound->baseVolume, sound->pitch, sound->startParam, (f32*)&sound->b14, 0);
        }
    }
    if (self->valueCount != 0) {
        self->indexedAttachments = (void**)AllocateZeroedFrontMemory(self->valueCount * sizeof(void*));
    }
    // The objects its keys name (itself included): started when attached, then out of their parents
    for (key = self->keys; key != 0; key = key->next) {
        if (MatchesObjectId(self, key->key) != 0) {
            keyed = self;
        } else {
            keyed = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP, key->key, self);
            if (keyed == 0) {
                continue;
            }
        }
        if (IsObjectAttached(keyed) != 0 && keyed != self) {
            keyed->desc->start(keyed);
        }
        keyed->desc->removeFromParent(keyed);
    }
    self->keys = 0;
    BaseObject* child;
    while ((child = ListWalkNextBase::Of(&it)) != 0) {
        child->desc->start(child);
    }
    g_activeListFrames = it.prev;
}

// Starts the animation the object's start record names, from a time given in seconds, as a
// fraction of its length, or as the nearest point of its path to the object
// (AnimationStart::mode). StartPlacedObject queues it.
void StartAnimationFromContext(PlacedObject* self)
{
    AnimationStart* start = self->animationStart;
    Animation* anim = FindStartAnimation::Of(self, start);
    if (anim == 0) {
        return;
    }
    StartBindingFrame binding;  // the object bound to the animation, and the start time
    switch (start->mode) {
    case 0:
        binding.tmp = start->value;
        break;
    case 1:
        binding.tmp = ClampRange::Of(start->value, 0.0f, 1.0f) * anim->length;
        break;
    case 2:
        FindNearestAnimationPathTime(anim, self, 0.0f, &self->pos, &binding.tmp, 0, 0);
        break;
    default:
        return;
    }
    binding.key = anim->id;
    binding.object = self;
    CreateAnimationPlayer(anim, self, 1, &binding, 0, 0, binding.tmp, start->speedScale);
}

// Resolves an object's table of links (ObjectLink) when it is set up: each finds the object of an
// id and, as its flags say, stores it in self, starts it and makes self its listener.
void ResolveObjectLinks(BaseObject* self, s32 count, ObjectLink* links)
{
    World* world = self->world;
    if (count <= 0) {
        return;
    }
    ObjectLink* link = links;
    s32 left = count;
    do {
        u32 flags = link->flags;
        s32 findFlags = (flags & OBJECT_LINK_SEARCH_WORLD) ? OBJECT_SEARCH_WORLD : OBJECT_SEARCH_GROUP;
        if (flags & OBJECT_LINK_SEARCH_UNATTACHED) {
            findFlags |= OBJECT_SEARCH_UNATTACHED;
        }
        void* found = FindFirstObjectById(world, findFlags, link->id, self);
        if (found) {
            if (!(link->flags & OBJECT_LINK_NO_STORE)) {
                // address arithmetic over a variable index
                *(void**)((u8*)self + link->offset) = found;
            }
            if (!(link->flags & OBJECT_LINK_NO_START)) {
                ResolveAndStartObject((BaseObject*)found);
            }
            if (link->flags & OBJECT_LINK_LISTEN) {
                AddObjectListener((BaseObject*)found, self);
            }
        }
        left--;
        link++;
    } while (left != 0);
}

// Slot 17 (per-frame update) of an object and, while it stays attached, of each child of a
// placed-object class, down the tree (the world's update of its root objects).
void UpdateObjectTree(void* object, f32 dt)
{
    PlacedObject* self = (PlacedObject*)object;
    ListFrame it;
    f32 frameTime = dt;
    void (*update)(BaseObject* self, f32 dt) = self->desc->update;
    if (update != 0) {
        update(self, dt);
    }
    if (IsObjectAttached(self) == 0) {
        return;
    }
    ListWalkBegin::Of(&it, &self->children);
    BaseObject* child;
    while ((child = ListWalkNextBase::Of(&it)) != 0) {
        if ((child->desc->flags & DESC_FLAG_PLACED) != 0) {
            UpdateObjectTree(child, frameTime);
        }
    }
    g_activeListFrames = it.prev;
}

// Slot 17 (per-frame update) of a placed object: steps its attachments' animators and its range
// record, pulses its colour, runs each attachment's own update, and gives the script the frame
// time (script event 1).
void UpdatePlacedObject(PlacedObject* self, f32 dt)
{
    UpdateAttachments((AnimatorOwner*)self->model, self, dt);
    if (self->rangeRecord != 0) {
        UpdateRangeRecord(self->rangeRecord, dt);
    }
    if (self->colorRecord != 0) {
        ApplyPulsingColorToObjectTree(self, dt);
    }
    ListFrame it;
    ListWalkBegin::Of(&it, &self->attachments);
    Attachment* attachment;
    while ((attachment = NextAttachment::Of(&it)) != 0) {
        if (attachment->vt->update != 0) {
            attachment->vt->update(attachment, dt);
        }
    }
    g_activeListFrames = (ListFrame*)it.prev;
    void* args[1];
    args[0] = &dt;
    TriggerScriptEvent(self, SCRIPT_EVENT_UPDATE, 1, args);
}

// Sets the value of each of the object's draw part states (0x28 bytes each) to -1.
void ClearObjectRecordValues(PlacedObject* self)
{
    for (s32 i = 0; i < self->drawPartCount; i++) {
        // address arithmetic over a variable index
        PartState* part = (PartState*)((u8*)self->partStates + i * 0x28);
        part->value = -1;
    }
}

// Slot 18 (after the pose changes) of a placed object: recomputes its world frame (its slot 19,
// when it has one).
void RecomputePlacedObjectFrame(PlacedObject* self)
{
    void (*computeWorldFrame)(BaseObject* self) = self->desc->computeWorldFrame;
    if (computeWorldFrame != 0) {
        computeWorldFrame(self);
    }
}

// The product a b into the object's world matrix (worldRot), written through the object: b's rows
// read by index (MulRotationRowsIndexed), each result row stored to its vector local and to the
// matrix local. The helper's frame is 16 bytes bigger than the other products': g++ saves an
// inline function as RTL before optimising it and gives each call one stack temporary of that
// saved frame's size (integrate.c), so a vector local declared after the matrix and never used
// still takes its 16 bytes above r in each call's frame (retail's 160-byte frame, its unused
// 0x60..0x70). Here it is the fourth row, w, which a rotation product leaves unset.
static inline void MulRotationIntoWorld(PlacedObject* self, const Mat3& a, const Mat3& b)
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    const u128* bRows = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vec4 w;    // the fourth row: never set (see above)
    Vu0::Q(x) = Vu0::RotateRows(a0, a1, a2, bRows[0]);
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(a0, a1, a2, bRows[1]);
    r.r[1] = y;
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, bRows[2]);
    self->worldRot = r;
}

// Slot 19 (compute the world frame) of a placed object, after its pose or its parent's changed:
// its world position and rotation from its local pose in its parent's frame (or the followed
// object's, as its link record says). Then a root's visibility mask, its range record's position
// (and direction, for a directed one), its children's world frames, and a due mark on both ends
// of a resolved two-segment chain.
void ComputePlacedObjectWorldFrame(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    PlacedObject* frame;
    if (link != 0 && (link->flags & LINK_FOLLOWS_FRAME) != 0) {
        frame = (link->flags & LINK_FOLLOW_POSITION) ? (PlacedObject*)link->followed : (PlacedObject*)self->parent;
        if (frame != 0) {
            Vu0::Q(self->worldPos) = Vu0::Add(Vu0::Rotate(frame->worldRot, Vu0::Q(self->pos)), Vu0::Q(frame->worldPos));
        } else {
            self->worldPos = self->pos;
        }
        link = self->linkRecord;
        frame = (link->flags & LINK_FOLLOW_ROTATION) ? (PlacedObject*)link->followed : (PlacedObject*)self->parent;
        if (frame != 0) {
            MulRotationIntoWorld(self, frame->worldRot, self->rot);
        } else {
            self->worldRot = self->rot;
        }
    } else {
        PlacedObject* parent = (PlacedObject*)self->parent;
        if (parent != 0) {
            Vu0::Q(self->worldPos) = Vu0::Add(Vu0::Rotate(parent->worldRot, Vu0::Q(self->pos)), Vu0::Q(parent->worldPos));
            MulRotationIntoWorld(self, parent->worldRot, self->rot);
        } else {
            self->worldPos = self->pos;
            self->worldRot = self->rot;
        }
    }
    u32 maskMode = self->visibilityMaskMode;
    if (maskMode == 2) {
        if (self->world->valueListObject != 0) {
            QueryValueListMask((ValueListObject*)self->world->valueListObject, self->boundRadius, (u128*)&self->worldPos, &self->visibilityMask);
        } else {
            self->visibilityMask = ALL_VISIBILITY_BITS;
        }
    }
    if (self->rangeRecord != 0) {
        SetRangeRecordPosition(self->rangeRecord, &self->worldPos);
        // A directed range record (its anim record's kind 3) faces along -z and takes the y axis
        if (self->rangeRecord->link != 0 && *(u8*)self->rangeRecord->link == 3) {
            Vec4 dir;
            Vu0::Q(dir) = Vu0::MulX(Vu0::Q(self->worldRot.r[2]), Vu0::Scalar(-1.0f));
            SetRangeRecordDirection(self->rangeRecord, &dir);
            StoreRangeRecordVector(self->rangeRecord, (Quad16*)&self->worldRot.r[1]);
        }
    }
    for (BaseObject* child = (BaseObject*)self->children.head; child != 0; child = child->next) {
        if (child->desc->computeWorldFrame != 0) {
            child->desc->computeWorldFrame(child);
        }
    }
    LinkRecord* chain = self->linkRecord;
    if (chain != 0 && (chain->flags & (LINK_RESOLVED | LINK_TWO_SEGMENT_CHAIN)) == (LINK_RESOLVED | LINK_TWO_SEGMENT_CHAIN)) {
        ((PlacedObject*)chain->linkParent)->linkRecord->second = (BaseObject*)1;
        ((PlacedObject*)chain->chainEnd)->linkRecord->second = (BaseObject*)1;
    }
}

// Slot 32 (begin a move) of a placed object: nothing to do; classes that keep state per move
// override it.
void BeginPlacedObjectMove(PlacedObject* self)
{
    (void)self;
}

// Pose modes of an attachment (Attachment::positionMode, rotationMode) the functions below test.
enum {
    POSE_MODE_ANIMATED = 5,      // driven by an animation track: the object moves itself meanwhile [inference]
};
// True when the attachment gives the pose itself: it exists and is not animation-driven.
#define POSE_FROM_ATTACHMENT(attachment, mode) ((attachment) != 0 && (attachment)->mode != POSE_MODE_ANIMATED)

// PlacedObject's move method: advances the object by one step of dt. The position and rotation
// come from its attachments, or are integrated from velocity, acceleration and spin over the
// frame; then each placed child moves. When anything moved and the caller (parentMoved: nonzero when a
// parent already moved) will not recompute the frame, the object's recomputeFrame runs.
void MovePlacedObject(PlacedObject* self, f32 dt, s32 parentMoved)
{
    Attachment* positionSource = self->positionAttachment;
    Attachment* rotationSource = self->orientationAttachment;
    s32 moved = parentMoved;
    // Unless both attachments give the pose, the step's forces are gathered first
    if (!POSE_FROM_ATTACHMENT(positionSource, positionMode) || !POSE_FROM_ATTACHMENT(rotationSource, rotationMode)) {
        Vu0::Q(self->angularAcceleration) = Vu0::Q(self->acceleration) = Vu0::Zero();
        ((void (*)(PlacedObject*, f32))self->desc02()->stepBeforeMove)(self, g_frameDt);
    }
    // The position: from its attachment, or p += v dt + a dt^2 / 2 and v += a dt
    if (POSE_FROM_ATTACHMENT(positionSource, positionMode)) {
        ApplyPoseSourcePosition((TrackFollowAttachment*)positionSource);
        moved = 1;
    } else if (IsVelocityNegligible(&self->velocity) == 0 || IsAccelerationNegligible(&self->acceleration) == 0) {
        moved = 1;
        GameClock* clock = &g_gameClock;
        Vu0::Q(self->pos) = Vu0::MulAddX2(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(clock->dt), Vu0::Q(self->acceleration), Vu0::Scalar(clock->dt * (clock->dt * 0.5f)));
        Vu0::Q(self->velocity) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->acceleration), Vu0::ScalarAt(clock->dt));
    }
    // The rotation: from its attachment, or turned by the mean of the old and new spin over dt
    if (POSE_FROM_ATTACHMENT(rotationSource, rotationMode)) {
        ApplyPoseSourceRotation(rotationSource);
        moved = 1;
    } else if (IsSpinNegligible(&self->angularVelocity) == 0 || IsSpinAccelerationNegligible(&self->angularAcceleration) == 0) {
        GameClock* clock = &g_gameClock;
        Vec4 oldSpin;
        Vec4 turn;
        Mat3 turnRotation;
        Vu0::Q(oldSpin) = Vu0::Q(self->angularVelocity);
        Vu0::Q(self->angularVelocity) = Vu0::MulAddX(Vu0::Q(self->angularVelocity), Vu0::Q(self->angularAcceleration), Vu0::ScalarAt(clock->dt));
        moved = 1;
        Vu0::Q(turn) = Vu0::MulXSum(Vu0::Q(oldSpin), Vu0::Scalar(clock->dt * 0.5f), Vu0::Q(self->angularVelocity), Vu0::Scalar(clock->dt * 0.5f));
        BuildRotationFromVector(&turn, (Mat3*)&turnRotation);
        MulRotationIntoRot(self, turnRotation, self->rot);
        OrthonormalizeMatrix(&self->rot);
    }
    // Move the placed children; anything moved recomputes the frame unless the caller will
    ListFrame it;
    ListWalkBegin::Of(&it, &self->children);
    BaseObject* child;
    while ((child = ListWalkNextBase::Of(&it)) != 0) {
        if ((child->desc->flags & DESC_FLAG_PLACED) != 0) {
            child->desc->move(child, dt, moved);
        }
    }
    if (moved != 0) {
        if (parentMoved == 0) {
            if (self->desc->recomputeFrame != 0) {
                self->desc->recomputeFrame(self);
            }
        }
    }
    g_activeListFrames = (ListFrame*)it.prev;
}

// Like AccumulateFrameChain, but each object's position and rotation come from its own methods
// (getPositionAt, getRotationAt) evaluated at time t. Gives the combined position, rotation,
// velocity and spin of self relative to top (any output may be null).
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void ComputeObjectFrameAtTime(PlacedObject* self, PlacedObject* top, f32 t, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    PlacedObject* chain[16];
    Vec4 sumPos;
    Vec4 sumVel;
    Vec4 sumSpin;
    Mat3 sumRot;
    Mat3 levelRot;
    Vec4 levelPos;
    Vec4 levelVel;
    Vec4 levelSpin;
    s32 depth = 0;
    // The chain from self up to top, then down it, composing each object's pose and motion at t
    while (self != top) {
        chain[depth] = self;
        depth++;
        LinkRecord* rec = self->linkRecord;
        if (rec != 0 && (rec->flags & LINK_FOLLOWS_FRAME)) {
            self = (PlacedObject*)rec->followed;
        } else {
            self = (PlacedObject*)self->parent;
        }
    }
    sumRot = g_identityMatrix;
    sumPos = g_zeroVector;
    sumVel = g_zeroVector;
    sumSpin = g_zeroVector;
    for (depth--; depth >= 0; depth--) {
        PlacedObject* level = self = chain[depth];
        if (pos != 0 || vel != 0) {
            // position += R p; velocity += R v + spin x (R p)
            ((PositionAtFn)level->desc02()->getPositionAt)(level, t, &levelPos, &levelVel);
            Vu0::Q(levelPos) = Vu0::RotateUntied(sumRot, Vu0::Q(levelPos));
            Vu0::Q(sumPos) = Vu0::Add(Vu0::Q(sumPos), Vu0::Q(levelPos));
            if (vel != 0) {
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Add(Vu0::Q(sumVel), Vu0::Rotate(sumRot, Vu0::Q(levelVel))), Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(levelPos)));
            }
        }
        ((RotationAtFn)level->desc02()->getRotationAt)(level, t, &levelRot, &levelSpin);
        if (spin != 0 || vel != 0) {
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Rotate(sumRot, Vu0::Q(levelSpin)));
        }
        MulRotation(&sumRot, sumRot, levelRot);
    }
    if (pos != 0) {
        *pos = sumPos;
    }
    if (rot != 0) {
        *rot = sumRot;
    }
    if (vel != 0) {
        *vel = sumVel;
    }
    if (spin != 0) {
        *spin = sumSpin;
    }
}

// Converts a position, rotation, velocity and spin from self's frame to top's frame as they are at
// time t, using ComputeObjectFrameAtTime (any argument may be null).
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void TransformPointAtTime(PlacedObject* self, PlacedObject* top, f32 t, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    Mat3 frameRot;
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 offset;
    ComputeObjectFrameAtTime(self, top, t, (pos != 0 || vel != 0) ? &framePos : 0, &frameRot, vel != 0 ? &frameVel : 0, (spin != 0 || vel != 0) ? &frameSpin : 0);
    // pos' = P + R pos; vel' = V + R vel + W x (R pos); spin' = W + R spin; rot' = R rot
    if (pos != 0 || vel != 0) {
        if (pos != 0) {
            Vu0::Q(offset) = Vu0::Rotate(frameRot, Vu0::Q(*pos));
            Vu0::Q(*pos) = Vu0::Add(Vu0::Q(framePos), Vu0::Q(offset));
        } else {
            offset = g_zeroVector;
        }
    }
    if (vel != 0) {
        Vu0::Q(*vel) = Vu0::Add(Vu0::Add(Vu0::Q(frameVel), Vu0::Rotate(frameRot, Vu0::Q(*vel))), Vu0::Cross(Vu0::Q(frameSpin), Vu0::Q(offset)));
    }
    if (spin != 0) {
        Vu0::Q(*spin) = Vu0::Add(Vu0::Q(frameSpin), Vu0::Rotate(frameRot, Vu0::Q(*spin)));
    }
    if (rot != 0) {
        MulRotation(rot, frameRot, *rot);
    }
}

// Gives the transform to draw: the one passed in (copied unless it is dst itself) or the object's
// own position and rotation with fades of 1.
void BuildPlacedObjectTransform(PlacedObject* self, Quad16* src, ScaledTransform* dst)
{
    if (src != 0) {
        if (src != (Quad16*)dst) {
            *dst = *(ScaledTransform*)src;
        }
    } else {
        BuildScaledTransformMatrix((f32*)&self->worldPos, (float (*)[4])&self->worldRot, (f32*)&g_unitScale, (float (*)[4])dst);
        dst->innerFade = 1.0f;
        dst->outerFade = 1.0f;
    }
}

// Builds the object's transform with its x/y and z scales and gives it to the world's hook object
// (keyed object 17) to queue through its queueModelParts, when there is one. ApplyPlacedObjectTransform
// calls it for an object with a positive xyScale.
void SubmitScaledPlacedObjectTransform(PlacedObject* self, void* cam, Quad16* src)
{
    Quad16 scale;
    ScaledTransform scaled;
    Vu0::Q(scale) = Vu0::FromFloats(self->xyScale, self->xyScale, self->zScale);
    BuildPlacedObjectTransform(self, src, &scaled);
    BuildScaledTransformMatrix((f32*)&scaled.q[3], (float (*)[4])&g_identityMatrix, (f32*)&scale, (float (*)[4])&scaled);
    PlacedObject* hook = (PlacedObject*)self->world->keyedObjects[17];
    if (hook != 0) {
        hook->desc02()->queueModelParts(hook, cam, &scaled);
    }
}

// PlacedObject's slot 36 (0xA0), the base draw: the culling by the camera's planes and the
// distance fades (into the transform's two scales), the world node's level, the parent's
// unscaling, the attachment's matrix, slot 37, then each child drawn with its transform. The
// child's matrix is MultiplyMatrices by value, nested where the child is relative to its parent:
// the outer call's return slot is a temporary whose address the call and the copy into ct use,
// so loop.c moves it (retail's s7).
//
// The offset from the camera is in two variables, offset and its copy q. Retail spills offset (the vsub's
// output reload, 0x1C0, read again for the second fade call) and holds q in $vf6 for the plane
// test and the first fade call (`lqc2 $vf6,448(sp)`, `qmfc2 a1,$vf6`). cse keeps a copy only
// while it is its class's first register: q has to be named after offset's last use, and its
// equivalence has to end between the two calls (docs/toolchain/cse.md, "A copy that must
// outlive its source"). The two assignments to q marked DEAD below do that and nothing else:
// each recomputes the offset from the rebuilt transform, as the statement that sets offset does, and
// is never read, so flow deletes it. No live form was found (docs/toolchain/cse.md lists what
// was tried: an inline's by-value parameter, a reference to a temporary, a record, one variable
// recomputed), and the maintainer allowed these two dead stores for this function on
// 2026-11-12 (AGENTS.md).
s32 ComputeCameraDistanceFade(Camera* self, u128 offset, f32* fade, f32 radius, f32 x);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The parent's rotation, its scale divided out, times the transform's (MulRotationRowsX), with
// the fourth row w that MulRotationIntoWorld's frame shows: never set, it makes the saved frame
// 112 bytes, and the child walk's locals sit after it (docs/TOOLCHAIN.md, "Stack slots").
static inline void MulRotationRowsXW(Mat3* out, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0];
    u128 a1 = p[1];
    u128 a2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vec4 w;    // the fourth row: never set
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
    *out = r;
}

// PlacedObject's applyTransform method: draws the object and its placed children for the camera
// with transform xf (null: the object's own frame). It gives up when the object is hidden (flags
// bit 32), outside its visibility mask, or its bounding sphere is outside the camera planes; it
// scales a copy of the transform by the far and near distance fades and the ramp node's level,
// takes the parent's scale out and the matrix attachment in, draws, then recurses into children.
void ApplyPlacedObjectTransform(PlacedObject* self, Camera* cam, ScaledTransform* xf)
{
    ScaledTransform faded;
    if (self->flags & ((u64)0x8000 << 17)) {
        return;
    }
    if ((self->flags & 0xC000000) == 0x8000000) {
        if ((self->visibilityMask & cam->areaMask) != cam->areaMask) {
            return;
        }
    }
    if ((self->flags & 0x30000000) == 0x20000000) {
        Vec4 radius;
        f32 fade;
        Vec4* p = &self->worldPos;
        if (xf != 0) {
            p = (Vec4*)&xf->q[3];
        }
        u128 offset = Vu0::Sub(Vu0::Q(*p), Vu0::Q(*(Vec4*)cam->position));
        u128 ones = Vu0::Ones();
        Vu0::Q(radius) = Vu0::FromFloat(self->boundRadius);
        u128 q = offset;
        if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), q, ones, Vu0::Q(radius)) ^ 0xF0) != 0) {
            return;
        }
        if (ComputeCameraDistanceFade(cam, q, &fade, self->boundRadius, self->fadeDistanceFar) == 0) {
            return;
        }
        if (fade != 1.0f) {
            BuildPlacedObjectTransform(self, (Quad16*)xf, &faded);
            xf = &faded;
            faded.outerFade *= fade;
            // DEAD: ends q's equivalence with offset before the second call (see above).
            q = Vu0::Sub(Vu0::Q(*(Vec4*)&xf->q[3]), Vu0::Q(*(Vec4*)cam->position));
        }
        if (self->fadeDistanceNear < self->fadeDistanceFar) {
            if (ComputeCameraDistanceFade(cam, offset, &fade, self->boundRadius, self->fadeDistanceNear) == 0) {
                fade = 0.0f;
            }
            if (fade != 1.0f) {
                BuildPlacedObjectTransform(self, (Quad16*)xf, &faded);
                xf = &faded;
                faded.innerFade *= fade;
                // DEAD: names q after offset's last use (see above).
                q = Vu0::Sub(Vu0::Q(*(Vec4*)&xf->q[3]), Vu0::Q(*(Vec4*)cam->position));
            }
        }
    }
    if (self->rampNode != 0) {
        BuildPlacedObjectTransform(self, (Quad16*)xf, &faded);
        xf = &faded;
        faded.outerFade *= self->rampNode->level;
    }
    if (xf != 0) {
        LinkRecord* rec = self->linkRecord;
        if (rec != 0 && (rec->flags & LINK_OWN_DRAW_QUADS) && rec->unscaleByParent != 0) {
            PlacedObject* parent = (PlacedObject*)self->parent;
            if (parent != 0) {
                Attachment* attachment = (Attachment*)parent->matrixAttachment;
                if (attachment != 0 && parent->linkRecord != 0 && (parent->linkRecord->flags & LINK_OWN_DRAW_QUADS)) {
                    Mat3 m;
                    Mat3 rot;
                    attachment->vt->getMatrix(attachment, &m);
                    m.r[0].x = 1.0f / m.r[0].x;
                    m.r[1].y = 1.0f / m.r[1].y;
                    m.r[2].z = 1.0f / m.r[2].z;
                    BuildPlacedObjectTransform(self, (Quad16*)xf, &faded);
                    MulRotationRowsXW(&rot, m, *(Mat3*)&faded);
                    BuildMatrixFromRotationAndTranslation((const Vec4*)&faded.q[3], (const Mat3*)&rot, (Mat4A*)&faded);
                    xf = &faded;
                }
            }
        }
    }
    Attachment* attachment = (Attachment*)self->matrixAttachment;
    if (attachment != 0) {
        Mat3 m;
        Mat4A attached;
        attachment->vt->getMatrix(attachment, &m);
        BuildMatrixFromRotationAndTranslation((const Vec4*)&g_zeroVector, (const Mat3*)&m, (Mat4A*)&attached);
        BuildPlacedObjectTransform(self, (Quad16*)xf, &faded);
        *(Mat4A*)&faded = MultiplyMatrices(*(Mat4A*)&faded, attached);
        xf = &faded;
    }
    self->desc02()->draw(self, cam, xf);
    PlacedObject* child = (PlacedObject*)self->children.head;
    if (xf == 0) {
        for (; child != 0; child = (PlacedObject*)child->next) {
            if (child->desc->flags & DESC_FLAG_PLACED) {
                child->desc02()->applyTransform(child, cam, 0);
            }
        }
    } else {
        for (; child != 0; child = (PlacedObject*)child->next) {
            if (child->desc->flags & DESC_FLAG_PLACED) {
                ScaledTransform ct;
                Mat4A childMatrix;
                ScaledTransform inv;
                if (child->linkRecord != 0 && (child->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
                    BuildMatrixFromRotationAndTranslation((const Vec4*)&child->worldPos, (const Mat3*)&child->worldRot, (Mat4A*)&childMatrix);
                    InvertRigidTransform(&self->worldPos, &self->worldRot, (Quad16*)&inv);
                    *(Mat4A*)&ct = MultiplyMatrices(MultiplyMatrices(*(Mat4A*)xf, *(Mat4A*)&inv), childMatrix);
                } else {
                    BuildMatrixFromRotationAndTranslation((const Vec4*)&child->pos, (const Mat3*)&child->rot, (Mat4A*)&childMatrix);
                    *(Mat4A*)&ct = MultiplyMatrices(*(Mat4A*)xf, childMatrix);
                }
                ct.outerFade = xf->outerFade;
                ct.innerFade = xf->innerFade;
                child->desc02()->applyTransform(child, cam, &ct);
            }
        }
    }
    if (0.0f < self->xyScale) {
        SubmitScaledPlacedObjectTransform(self, cam, (Quad16*)xf);
    }
}

// PlacedObject's draw method: updates the link constraint, keeps the draw matrix in the link
// record when it holds one (LINK_OWN_DRAW_QUADS; hasDrawQuads says whether there was a matrix),
// then queues the model parts with it.
void DrawPlacedObject(PlacedObject* self, void* cam, void* matrix)
{
    Quad16* src = (Quad16*)matrix;
    self->desc02()->updateLinkConstraint(self);
    LinkRecord* rec = self->linkRecord;
    if (rec != 0 && (rec->flags & LINK_OWN_DRAW_QUADS) != 0) {
        if (src != 0) {
            rec->hasDrawQuads = 1;
            LinkRecord* kept = self->linkRecord;
            kept->quads[0] = src[0];
            kept->quads[1] = src[1];
            kept->quads[2] = src[2];
            kept->quads[3] = src[3];
        } else {
            rec->hasDrawQuads = 0;
        }
    }
    self->desc02()->queueModelParts(self, cam, src);
}

// The 0x80-byte request QueuePlacedObjectModelParts queues for each part it draws (DrawModelPart).
struct __attribute__((aligned(16))) ModelPartRequest {
    void* fn;               // 0x00
    f32 dist;               // 0x04
    s32 kind;               // 0x08
    u8 pad0C[0x10 - 0x0C];
    ScaledTransform block;  // 0x10
    Vec4 pos;               // 0x60
    PlacedObject* obj;      // 0x70
    void* sub;              // 0x74
    ModelPart* part;        // 0x78
    ModelPartState* state;  // 0x7C
};

// PlacedObject's queueModelParts method: queues one draw request (DrawModelPart) for each visible
// model part of the object, with the object's transform (src, or its own frame). A part is skipped
// when its area state hides it from the camera, its sphere is outside the camera planes, or its
// fades (distance, facing, the state's dimming) leave nothing. When any part is queued, the
// attachment frames and indexed values are brought up to date.
void QueuePlacedObjectModelParts(PlacedObject* self, Camera* cam, Quad16* src)
{
    ModelPartRequest request;
    ModelPartState* state = 0;
    s32 drawn = 0;
    FillMemory(&request, 0, 0x80);
    BuildPlacedObjectTransform(self, src, &request.block);
    request.fn = (void*)DrawModelPart;
    request.obj = self;
    request.sub = self->model;
    f32 baseOuterFade = request.block.outerFade;
    f32 baseInnerFade = request.block.innerFade;
    // Each part: its area state, its position, its culling and fades, then its request
    for (s32 i = 0; i < self->drawPartCount; i++) {
        ModelPart* part = &((ModelPart*)self->drawParts)[i];
        request.part = part;
        if (self->partStates != 0) {
            state = request.state = &((ModelPartState*)self->partStates)[i];
            if (self->areaCullMode == 1 && (state->mask & cam->areaMask) != (u32)cam->areaMask) {
                continue;
            }
        }
        // Where the part is: fixed (flags bit 33), or its offset through the transform
        if (self->flags & 0x200000000ULL) {
            request.pos = part->pos;
        } else {
            TransformByMatrixWithW((const Quad16*)&request.block, (const Vec4*)part, 1.0f, (Vec4*)&request.pos);
        }
        u128 toPart = Vu0::Sub(Vu0::Q(request.pos), Vu0::Q(cam->position));
        // Culled by the camera planes (PlaneSigns gives 0xF0 for a sphere inside all four);
        // fadeCullMode 1 also fades by distance, outer fade first, then the morphs' inner fade
        if (self->fadeCullMode == 1) {
            Vec4 radiusVec;
            f32 fade;
            f32 radius = part->radius;
            u128 ones = Vu0::Ones();
            Vu0::Q(radiusVec) = Vu0::FromFloat(radius);
            if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), toPart, ones, Vu0::Q(radiusVec)) ^ 0xF0) != 0) {
                continue;
            }
            if (ComputeCameraDistanceFade(cam, toPart, &fade, radius, part->outerFadeDistance) == 0) {
                continue;
            }
            request.block.outerFade = baseOuterFade * fade;
            if (part->nmorphs != 0) {
                if (part->innerFadeDistance < part->outerFadeDistance) {
                    if (ComputeCameraDistanceFade(cam, toPart, &fade, part->radius, part->innerFadeDistance) == 0) {
                        request.block.innerFade = 0.0f;
                    } else {
                        request.block.innerFade = baseInnerFade * fade;
                    }
                }
            }
        } else {
            if (src == 0) {
                Vec4 radiusVec;
                u128 ones = Vu0::Ones();
                Vu0::Q(radiusVec) = Vu0::FromFloatAt(part->radius);
                if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), toPart, ones, Vu0::Q(radiusVec)) ^ 0xF0) != 0) {
                    continue;
                }
            }
            request.block.outerFade = baseOuterFade;
            request.block.innerFade = baseInnerFade;
        }
        // A facing fade: by how squarely the part's axis points at the camera, through its cubic
        if (part->fade != 0) {
            Vec4 axis;
            ScaledTransform* transform = &request.block;
            u128 zero = Vu0::Q(g_zeroVector);
            u128 facingAxis = Vu0::Rotate(*transform, Vu0::Q(part->fade->axis));
            u128 len = Vu0::Length(facingAxis);
            if (Vu0::ToFloatMoved(len) < 0.0001f) {
                facingAxis = zero;
            } else {
                facingAxis = Vu0::DivX(facingAxis, len);
            }
            Vu0::Set(axis, facingAxis);
            // ToFloatMoved: the mtc1 is the asm (cost 1), so abs.s issues the cycle after it,
            // ahead of the cubic's loads (ToFloat's mtc1 is reload's, with a latency of 2).
            f32 facing = __builtin_fabsf(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(axis), Vu0::Q(g_camera->rotation))));
            request.block.outerFade = request.block.outerFade * ClampToRange(&g_unitRange, part->fade->cubic.Eval(facing));
        }
        // The area state dims the part to half while its time lasts, ramping between the two
        if (state != 0) {
            f32 goal = 1.0f;
            if (g_gameClock.elapsed < state->until) {
                goal = 0.5f;
            }
            if (goal != state->fade) {
                state->fade = ApproachValueWithRamp(state->fade, goal, g_gameClock.dt, (RampProfile*)g_fadeRampProfile, 0);
            }
            request.block.outerFade = request.block.outerFade * state->fade;
        }
        if (request.block.outerFade <= 0.0f) {
            continue;
        }
        // Sorted by its own distance, or (FLT_MAX: none) by its squared distance from the camera
        drawn = 1;
        if (part->dist != 3.402823466e+38f) {
            request.dist = part->dist;
        } else {
            request.dist = Vu0::ToFloat(Vu0::Dot(toPart, toPart));
        }
        request.kind = part->kind;
        request.block.innerFade = request.block.innerFade * request.block.outerFade;
        s32 kind = request.kind;
        // A partly faded part draws with a blended kind: 3, 4, 7, 8 become 13, 5 and 9 become 14 [inference]
        if (request.block.outerFade != 1.0f) {
            switch (kind) {
            case 3:
            case 4:
            case 7:
            case 8:
                request.kind = 0xD;
                break;
            case 5:
            case 9:
                request.kind = 0xE;
                break;
            }
        }
        CursorAnimator* animator = part->animator;
        if (animator != 0 && animator->methods->followObject != 0) {
            animator->methods->followObject(animator, self, &request);
        }
        // An extra matrix or a camera-facing turn applies to this request only
        if (part->matrix != 0 || part->cameraFacing != 0) {
            Mat4A saved = *(Mat4A*)&request.block;
            if (part->matrix != 0) {
                *(Mat4A*)&request.block = MultiplyMatrices(*(Mat4A*)&request.block, *(Mat4A*)part->matrix);
            }
            if (part->cameraFacing != 0) {
                BuildCameraFacingMatrix(self, cam, part->cameraFacing, (f32*)&request.pos, (Mat4A*)&request.block);
            }
            QueueDeferredRequest((DeferredRequest*)&request);
            *(Mat4A*)&request.block = saved;
        } else {
            QueueDeferredRequest((DeferredRequest*)&request);
        }
    }
    if (drawn != 0) {
        self->desc02()->updateAttachmentFrames(self, src);
        if (self->indexedAttachments != 0) {
            for (s32 index = 0; index < self->valueCount; index++) {
                if (self->indexedAttachments[index] != 0) {
                    ApplyPoseSourceIndexedValue((Attachment*)self->indexedAttachments[index], index);
                } else {
                    self->currentValues[index] = (self->defaultValues)[index];
                }
            }
        }
    }
}

// Draws a flat beam (the object's model) from one point to another: a basis whose long axis is the
// span scaled by 0.01 and whose width axis, scaled by width, lies across the line of sight from the
// viewer; queued with the fade. Nothing is drawn when the span lies along the line of sight.
void DrawBeamBetweenPoints(PlacedObject* self, PlacedObject* viewer, Vec4* from, Vec4* to, f32 width, f32 fade)
{
    Mat3 basis;
    Vec4 toStart;
    ScaledTransform out;
    const Vec4* fallback = &g_zeroVector;
    Vu0::Q(basis.r[2]) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    Vu0::Q(toStart) = Vu0::Sub(Vu0::Q(*from), Vu0::Q(*(Vec4*)&viewer->pendingStartLink));
    u128 side = Vu0::Cross(Vu0::Q(toStart), Vu0::Q(basis.r[2]));
    Vu0::Q(basis.r[1]) = side;
    u128 len = Vu0::Length(side);
    if (Vu0::ToFloat(len) < 0.0001f) {
        basis.r[1] = *fallback;
    } else {
        Vu0::Q(basis.r[1]) = Vu0::DivX(side, len);
    }
    // The model's length axis is 100 units, so 0.01 of the span [inference]; the third axis
    // completes the basis
    f32 minLen = 0.01f;
    if (minLen < Vu0::ToFloatMoved(len)) {
        u128 across = Vu0::Cross(Vu0::Q(basis.r[1]), Vu0::Q(basis.r[2]));
        Vu0::Q(basis.r[0]) = across;
        Vu0::Q(basis.r[0]) = Vu0::DivX(across, Vu0::Length(across));
        Vu0::Q(basis.r[1]) = Vu0::MulX(Vu0::Q(basis.r[1]), Vu0::Scalar(width));
        Vu0::Q(basis.r[2]) = Vu0::MulX(Vu0::Q(basis.r[2]), Vu0::Scalar(minLen));
        BuildMatrixFromRotationAndTranslation((const Vec4*)from, (const Mat3*)&basis, (Mat4A*)&out);
        out.innerFade = fade;
        out.outerFade = fade;
        self->desc02()->queueModelParts(self, viewer, &out);
    }
}

// Tints the object and its placed-object descendants: stores the RGBA colour value in each one's
// recordValue and sets recordFlags bit 2 (a tint is set). The tinting colliders call it every frame
// (ApplyPulsingColorToObjectTree, clockwerk_boss.cpp, tint_blend_collider.cpp ...).
// The ListFrame is never used: retail's frame has room for one.
void SetObjectTreeRecordValue(PlacedObject* object, u32 value)
{
    ListFrame frame;
    PlacedObject* child = (PlacedObject*)object->children.head;
    object->recordValue = value;
    object->recordFlags |= 2;
    while (child != 0) {
        if ((child->desc->flags & DESC_FLAG_PLACED) != 0)
            SetObjectTreeRecordValue(child, value);
        child = (PlacedObject*)child->next;
    }
}

// The same tint for the object alone (a script property's putter, object_host_functions.cpp).
void SetObjectRecordValue(PlacedObject* object, u32 value)
{
    object->recordValue = value;
    object->recordFlags |= 2;
}

// Pulses the object's tint: blends the colour record's two colours by a sine of the game time
// (period colors->factor seconds), converts the result from hue/saturation/value to RGB with
// alpha 0x80 (opaque on the PS2's scale), and tints the object tree with it.
void ApplyPulsingColorToObjectTree(PlacedObject* self, f32 dt)
{
    Vec4 hsv;
    ColorRecord* colors = self->colorRecord;
    // blend = 1/2 + sin(2 pi (time mod period) / period) / 2, from 0 to 1
    f32 blend = Sine(FloatRemainder(g_gameClock.time, colors->factor) * 6.2831855f / colors->factor) * 0.5f + 0.5f;
    Vu0::Q(hsv) = Vu0::Add(Vu0::MulX(Vu0::Q(colors->firstColor), Vu0::Scalar(blend)), Vu0::MulX(Vu0::Q(colors->secondColor), Vu0::Scalar(1.0f - blend)));
    f32 rgb[4];
    u8 color[4];
    ConvertHsv255ToRgb255((ColorQuad*)&hsv, rgb);
    color[0] = (s32)rgb[0];
    color[1] = (s32)rgb[1];
    color[2] = (s32)rgb[2];
    color[3] = 0x80;
    SetObjectTreeRecordValue(self, *(u32*)color);
}

// Gives every model part of the object and of its placed-object children to the sparkle that has
// taken hold of the object: draw kind 2, lit by the sparkle's sprite (DrawModelPart).
void SetObjectTreeRecordsValue(PlacedObject* object, void* sparkle)
{
    ListFrame frame;    // never used: retail's frame has room for one
    for (s32 i = 0; i < object->drawPartCount; i++) {
        // address arithmetic over a variable index (a ModelPart is 0x70 bytes)
        ModelPart* record = (ModelPart*)((u8*)object->drawParts + i * 0x70);
        record->kind = 2;
        record->sparkle = (HeldItemSparkle*)sparkle;
    }
    PlacedObject* child = (PlacedObject*)object->children.head;
    while (child != 0) {
        if ((child->desc->flags & DESC_FLAG_PLACED) != 0)
            SetObjectTreeRecordsValue(child, sparkle);
        child = (PlacedObject*)child->next;
    }
}

// Gives the object a node in the world (the ramp node) if it has none, at level 1 when the object
// is attached and 0 otherwise.
void EnsureObjectWorldNode(PlacedObject* self)
{
    if (self->rampNode == 0) {
        self->rampNode = AddObjectNodeToWorld(self);
        if (IsObjectAttached(self) != 0) {
            self->rampNode->level = 1.0f;
        } else {
            self->rampNode->level = 0.0f;
        }
    }
}

// Starts fading the object in (its ramp node's rate becomes 1/time, or enough to reach level 1
// within a frame when time is 0), adding it to its parent's list first when it is not attached
// or is already fading.
// Each arm stores the rate itself: with one store after the join, GCSE copies the node pointer
// into a pseudo for it, and that copy, scheduled between the level's load and its use, gives the
// level the longer span in local-alloc and the constant takes $f1 first.
void FadeInPlacedObject(Collider* self, f32 time)
{
    if (!IsObjectAttached(self) || self->rampNode != 0) {
        EnsureObjectWorldNode(self);
        self->desc->addToParent(self);
        if (time == 0.0f) {
            f32 zero = 0.0f;
            self->rampNode->rate = zero >? 1.0f - self->rampNode->level + 0.0001f;
        } else {
            self->rampNode->rate = 1.0f / time;
        }
    }
}

// Starts fading the object out: its ramp node's rate becomes -1/time (a rate that clears it within
// a frame when time is 0).
void FadeOutPlacedObject(Collider* self, f32 time)
{
    if (IsObjectAttached(self)) {
        EnsureObjectWorldNode(self);
        f32 rate;
        if (time == 0.0f) {
            f32 zero = 0.0f;
            rate = zero <? -self->rampNode->level - 0.0001f;
        } else {
            rate = -1.0f / time;
        }
        self->rampNode->rate = rate;
    }
}

// Turns a camera-facing model part's matrix to face the camera (a billboard): first the part's
// first axis onto the camera's backward direction, about its position pos, then its third axis,
// flattened across the view, onto the camera's up row. QueuePlacedObjectModelParts calls it.
// scratch (k), the vector the second rotation starts from, is written as a quadword at its own address:
// a store through Vu0::Q or Set leaves the address in a pseudo that CSE keeps in a saved register
// for the later &scratch, where retail forms it again for the call. Each product is a matrix made where
// it is declared, so MultiplyMatrices builds it in place; the first lives in its own block, and
// the second takes its stack slot, as retail's frame shows.
void BuildCameraFacingMatrix(void* unused0, Camera* cam, s32 unused2, f32* pos, Mat4A* matrix)
{
    Vec4 back;
    Mat3 rot;
    Mat4A rotation4;
    Mat4A offset;
    Vec4 scratch;
    *(u128*)&scratch = Vu0::FromFloat(-1.0f);
    Vu0::Q(back) = Vu0::MulX(Vu0::Q(cam->rotation), *(u128*)&scratch);
    BuildShortestArcRotation((const Vec4*)matrix, &back, &rot);
    offset = *matrix;
    offset.m[3][0] -= pos[0];
    offset.m[3][1] -= pos[1];
    offset.m[3][2] -= pos[2];
    BuildMatrixFromRotationAndTranslation((const Vec4*)&g_zeroVector, (const Mat3*)&rot, (Mat4A*)&rotation4);
    {
        Mat4A product = MultiplyMatrices(rotation4, offset);
        *matrix = product;
        *(u128*)&scratch = Vu0::Sub(Vu0::Q(product.m[2]), Vu0::MulX(Vu0::Q(back), Vu0::Dot(Vu0::Q(product.m[2]), Vu0::Q(back))));
    }
    BuildShortestArcRotation(&scratch, (const Vec4*)&cam->rotationRow2, &rot);
    BuildMatrixFromRotationAndTranslation((const Vec4*)pos, (const Mat3*)&rot, (Mat4A*)&rotation4);
    Mat4A product = MultiplyMatrices(rotation4, *matrix);
    *matrix = product;
}

// Copy method: lets the object copy from its owner (method 9), creates a copy of each of the
// owner's children under it, and, for a collider-flagged root (flag 2, no parent), updates its
// anchor-mode flags.
void ClonePlacedObject(PlacedObject* self, PlacedObject* owner)
{
    ListFrame it;
    ListWalkBegin::Of(&it, &owner->children);
    self->desc->copyFrom(self, owner);
    BaseObject* obj = ListWalkNextBase::Of(&it);
    while (obj != 0) {
        (void)CreateObjectCopy(obj, self->world, self);
        obj = ListWalkNextBase::Of(&it);
    }
    if ((self->desc->flags & 2) && self->parent == 0) {
        UpdateAnchorModeFlags((Collider*)self);
    }
    g_activeListFrames = (ListFrame*)it.prev;
}

// Makes self a copy of src: the data is copied, then self's own list links, parent and root, flags
// bit 37 and children list are put back. Attachments, the link record and the range record are
// cloned, and the model's attachment block is copied.
void CopyPlacedObject(PlacedObject* self, PlacedObject* src)
{
    // What belongs to self and not to the data: its list links, link list, root and attachments
    PlacedObject* savedLinkListOwner = self->linkListOwner;
    PlacedObject* savedRoot = self->root;
    ObjectListLink savedRootListLink = self->rootListLink;
    u64 savedFlagBit = (self->flags >> 37) & 1;
    ObjectListLink savedPendingStartLink = self->pendingStartLink;
    ObjectListLink savedLinkListEntry = self->linkListEntry;
    ObjectList savedLinkList = self->linkList;
    ObjectList savedAttachments = self->attachments;
    CopyObjectData(self, src);
    CopyAttachmentBlock((AttachmentCopy*)self->model, self, src->model);
    if (self->linkRecord) {
        self->linkRecord = (LinkRecord*)CopyToFrontMemory(0xC0, self->linkRecord);
    }
    // Put them back; the copy has no children of its own yet
    ClearList(&self->children);
    self->rootListLink = savedRootListLink;
    self->pendingStartLink = savedPendingStartLink;
    self->linkListEntry = savedLinkListEntry;
    self->linkList = savedLinkList;
    self->linkListOwner = savedLinkListOwner;
    self->root = savedRoot;
    self->flags = (self->flags & ~(1ULL << 37)) | ((u64)savedFlagBit << 37);
    self->attachments = savedAttachments;
    self->desc02()->chooseActiveAttachments(self);
    // Its own copies of the source's attachments and records
    if (src->baseAttachment) {
        self->baseAttachment = ClonePoseSource(src->baseAttachment, self->world, self);
        InsertAttachment(self, self->baseAttachment);
    }
    if (src->aimAttachment) {
        self->aimAttachment = (AimAttachment*)ClonePoseSource(src->aimAttachment, self->world, self);
        InsertAttachment(self, self->aimAttachment);
    }
    if (src->ownValueAttachment) {
        self->ownValueAttachment = (TiltValueAttachment*)ClonePoseSource(src->ownValueAttachment, self->world, self);
        InsertAttachment(self, self->ownValueAttachment);
    }
    if (src->rangeRecord) {
        u8* record = (u8*)TakePoolSlot(&self->world->rangeRecordPool);
        CopyMemory(record, src->rangeRecord, 0x2E0);
        ClearListLinks((ListLink*)&((RangeRecord*)record)->next);
        self->rangeRecord = (RangeRecord*)record;
        AppendToList(&self->world->rangeRecords, record);
    }
    if (src->soundRecord) {
        self->soundRecord = (SoundRecord*)CopyToFrontMemory(0x24, src->soundRecord);
    }
    if (src->colorRecord) {
        self->colorRecord = (ColorRecord*)CopyToFrontMemory(0x40, src->colorRecord);
    }
    if (self->flags & (1ULL << 36)) {
        if (IsObjectAttached(self)) {
            AddCameraObject(g_camera, self);
        }
    }
    // Springs other than the defaults are its own too
    if (self->positionSpring != (u8*)g_defaultPositionSpring) self->positionSpring = (u8*)CopyToFrontMemory(0x10, self->positionSpring);
    if (self->velocitySpring != (u8*)g_defaultVelocitySpring) self->velocitySpring = (u8*)CopyToFrontMemory(0x10, self->velocitySpring);
    if (self->rotationSpring != (u8*)g_defaultRotationSpring) self->rotationSpring = (u8*)CopyToFrontMemory(0x10, self->rotationSpring);
    if (self->spinSpring != (u8*)g_defaultSpinSpring) self->spinSpring = (u8*)CopyToFrontMemory(0x10, self->spinSpring);
}

// On notification 1 (attached), starts the object's sound if it has a record, is not yet playing
// and the game time is not 0.
void HandlePlacedObjectNotification(PlacedObject* self, s32 mode, void* msg)
{
    if (mode == 1) {
        SoundRecord* sound = self->soundRecord;
        if (sound != 0) {
            if (g_gameClock.time != 0.0f) {
                if (sound->soundWord == 0) {
                    StartSoundEffect(sound->soundId, (PlayingSound**)&sound->soundWord, self, 0, sound->outerRange, sound->innerRange, sound->baseVolume, sound->pitch, sound->startParam, (f32*)&sound->b14, 0);
                }
            }
        }
    }
}

// Stores the position, runs the moved method (0x12), settles the position attachment's modes and
// sends notification 3 with the old position.
void SetPlacedObjectPosition(PlacedObject* self, Vec4* src)
{
    MoveNotice f;
    f.q = self->worldPos;
    f.self = self;
    self->pos = *src;
    if (self->desc->recomputeFrame != 0) {
        self->desc->recomputeFrame(self);
    }
    if (self->positionAttachment != 0) {
        SettlePoseSourceModes(self->positionAttachment);
    }
    self->desc->sendNotification(self, 3, &f);
}

LINKER_REMNANT(func_00127468);

// Stores the rotation, runs the moved method (0x12), settles the orientation attachment's modes and
// sends notification 4.
void SetPlacedObjectRotation(PlacedObject* self, Mat3* src)
{
    self->rot = *src;
    if (self->desc->recomputeFrame)
        self->desc->recomputeFrame(self);
    if (self->orientationAttachment)
        SettlePoseSourceModes(self->orientationAttachment);
    self->desc->sendNotification(self, 4, self);
}

// Stores the velocity, settles the position attachment's modes and, when the velocity is not
// negligible, clears the root tries.
void SetPlacedObjectVelocity(PlacedObject* self, Vec4* src)
{
    self->velocity = *src;
    if (self->positionAttachment != 0) {
        SettlePoseSourceModes(self->positionAttachment);
    }
    if (IsVelocityNegligible(src) == 0) {
        ClearRootTries(self);
    }
}

// Sets the velocity from three floats through method 0x20.
void SetPlacedObjectVelocityFromFloats(ObjectCycler* self, f32 x, f32 y, f32 z)
{
    Vec3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    self->desc02()->setVelocity(self, (Vec4*)&v);
}

// Stores the spin, settles the orientation attachment's modes and, when the spin is not negligible,
// clears the root tries.
void SetPlacedObjectSpin(PlacedObject* self, Vec4* src)
{
    self->angularVelocity = *src;
    if (self->orientationAttachment != 0) {
        SettlePoseSourceModes(self->orientationAttachment);
    }
    if (IsSpinNegligible(src) == 0) {
        ClearRootTries(self);
    }
}

// Sets the spin from three floats through method 0x21.
void SetPlacedObjectSpinFromFloats(PairedObject* self, f32 x, f32 y, f32 z)
{
    f32 v[3];
    v[0] = x;
    v[1] = y;
    v[2] = z;
    self->desc02()->setSpin(self, (Vec4*)v);
}

// Sets the velocity from a vector in the object's own frame, rotated into world space, through
// method 0x20.
void SetPlacedObjectLocalVelocity(PlacedObject* self, const Vec4* localVel)
{
    Vec4 v;
    Vu0::Q(v) = Vu0::Rotate(self->rot, Vu0::Q(*localVel));
    self->desc02()->setVelocity(self, &v);
}

ASM_FUNC(func_00127678);

// PlacedObject's copyFrameFrom method: makes self take other's world position, rotation,
// velocity and spin, converted into self's parent frame (through the setters, so attachments and
// notifications follow), and the link chain's angle when both link records drive a two-segment
// chain. Then each placed child takes the frame of other's child with the same id.
// TakeFrameLocals holds the four results: retail's frame lays them out so.
void CopyPlacedObjectFrame(PlacedObject* self, PlacedObject* other)
{
    TakeFrameLocals L;
    TransformPointBetweenFrames(0, (PlacedObject*)self->parent, &other->worldPos, (Vec4*)L.a20);
    TransformRotationBetweenFrames(0, (PlacedObject*)self->parent, &other->worldRot, (Mat3*)L.a50);
    ConvertVectorsBetweenObjectFrames(other->parent, self->parent, &other->worldPos, &other->velocity, &other->angularVelocity, 0, 0, L.a30, L.a40, 0, 0);
    self->desc02()->setPosition(self, (Vec4*)L.a20);
    self->desc02()->setRotation(self, (Mat3*)L.a50);
    self->desc02()->setVelocity(self, (Vec4*)L.a30);
    self->desc02()->setSpin(self, (Vec4*)L.a40);
    LinkRecord* ownRecord = self->linkRecord;
    if (ownRecord != 0 && (ownRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        LinkRecord* otherRecord = other->linkRecord;
        if (otherRecord != 0 && (otherRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
            ownRecord->angle = otherRecord->angle;
            self->linkRecord->angleSlope = other->linkRecord->angleSlope;
        }
    }
    // Each placed child copies the frame of other's child with its id, unless its link record
    // gives its frame
    PlacedObject* child = (PlacedObject*)self->children.head;
    if (child != 0) {
        do {
            if ((child->desc->flags ^ DESC_FLAG_PLACED) & DESC_FLAG_PLACED)
                continue;
            PlacedObject* match = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_CHILDREN, child->id, other);
            if (match == 0)
                continue;
            if ((match->desc->flags ^ DESC_FLAG_PLACED) & DESC_FLAG_PLACED)
                continue;
            if (child->linkRecord != 0 && (child->linkRecord->flags & LINK_FOLLOWS_FRAME))
                continue;
            child->desc02()->copyFrameFrom(child, match);
        } while ((child = (PlacedObject*)child->next) != 0);
    }
}

// The motion of the point origin carried by the frame chain from self up to top, in top's frame:
// its velocity (vel: each level's own velocity plus the point's orbit sumSpin x offset), the
// chain's summed angular velocity (spin), the point's acceleration (accel: each level's own
// acceleration plus the centripetal sumSpin x orbit and tangential sumSpinAccel x offset terms)
// and the summed angular acceleration (spinAccel); any output may be null.
void ComputeObjectMotionInFrame(PlacedObject* self, PlacedObject* top, Vec4* origin, Vec4* vel, Vec4* spin, Vec4* accel, Vec4* spinAccel)
{
    PlacedObject* chain[16];
    Vec4 sumSpin;
    Vec4 sumSpinAccel;
    Vec4 vec;
    Vec4 orbitVel;
    Vec4 levelVec;
    Vec4 centripetal;
    Vec4 tangential;
    u128 zero = Vu0::Zero();
    if (vel != 0) {
        Vu0::Q(*vel) = zero;
    }
    if (accel != 0) {
        Vu0::Q(*accel) = zero;
    }
    Vu0::Q(sumSpin) = zero;
    Vu0::Q(sumSpinAccel) = zero;
    // The chain from self up to top (LINK_FOLLOWS_FRAME: through the followed object)
    PlacedObject* link = self;
    PlacedObject** cursor = chain;
    while (link != top) {
        *cursor = link;
        cursor++;
        LinkRecord* rec = link->linkRecord;
        if (rec != 0 && (rec->flags & LINK_FOLLOWS_FRAME)) {
            link = (PlacedObject*)rec->followed;
        } else {
            link = (PlacedObject*)link->parent;
        }
    }
    PlacedObject* prev = 0;
    // Down from the top: sum the angular velocities and accelerations, and add each level's
    // motion of the point
    for (cursor--; cursor >= chain; cursor--) {
        link = *cursor;
        if (vel != 0 || spin != 0 || accel != 0) {
            TransformDirectionBetweenFrames(prev, top, &link->angularVelocity, &vec);
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Q(vec));
        }
        if (spinAccel != 0 || accel != 0) {
            TransformDirectionBetweenFrames(prev, top, &link->angularAcceleration, &vec);
            Vu0::Q(sumSpinAccel) = Vu0::Add(Vu0::Q(sumSpinAccel), Vu0::Q(vec));
        }
        if (vel != 0 || accel != 0) {
            Vec4* at = cursor > chain ? &cursor[-1]->worldPos : origin;
            Vu0::Q(vec) = Vu0::Sub(Vu0::Q(*at), Vu0::Q(link->worldPos));
            TransformDirectionBetweenFrames(0, top, &vec, &vec);
            Vu0::Q(orbitVel) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(vec));
            if (vel != 0) {
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(orbitVel));
                TransformDirectionBetweenFrames(prev, top, &link->velocity, &levelVec);
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(levelVec));
            }
            if (accel != 0) {
                Vu0::Q(centripetal) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(orbitVel));
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(centripetal));
                Vu0::Q(tangential) = Vu0::Cross(Vu0::Q(sumSpinAccel), Vu0::Q(vec));
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(tangential));
                TransformDirectionBetweenFrames(prev, top, &link->acceleration, &levelVec);
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(levelVec));
            }
        }
        prev = link;
    }
    if (spin != 0) {
        *spin = sumSpin;
    }
    if (spinAccel != 0) {
        *spinAccel = sumSpinAccel;
    }
}

// Composes the position, rotation, velocity and spin of every frame from self up to top (following
// a link record's followed object for LINK_FOLLOWS_FRAME, otherwise the parent), writing each depth's
// accumulated value to the arrays at index 0..depthCount-1 (any may be null). work0..2 are reused
// for each step's terms, and rotCopy is never read: retail's frame has these slots.
void AccumulateFrameChain(PlacedObject* self, PlacedObject* top, s32 depthCount, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    PlacedObject* chain[16];
    Vec4 sumPos;
    Vec4 sumVel;
    Vec4 sumSpin;
    Mat3 sumRot;
    Mat3 rotCopy;
    Vec4 work0;
    Vec4 work1;
    Vec4 work2;
    Mat3 product;
    s32 depth = 0;
    while (self != top) {
        chain[depth] = self;
        depth++;
        LinkRecord* rec = self->linkRecord;
        if (rec != 0 && (rec->flags & LINK_FOLLOWS_FRAME)) {
            self = (PlacedObject*)rec->followed;
        } else {
            self = (PlacedObject*)self->parent;
        }
    }
    sumPos = g_zeroVector;
    sumRot = g_identityMatrix;
    sumVel = g_zeroVector;
    sumSpin = g_zeroVector;
    // Depths beyond the chain hold the top's own frame
    while (depth < depthCount) {
        depthCount--;
        if (pos != 0) {
            pos[depthCount] = sumPos;
        }
        if (rot != 0) {
            rot[depthCount] = sumRot;
        }
        if (vel != 0) {
            vel[depthCount] = sumVel;
        }
        if (spin != 0) {
            spin[depthCount] = sumSpin;
        }
    }
    // Down from the top: position += R p, velocity += R v + spin x (R p), spin += R w, R = R r;
    // each depth asked for is stored
    for (depth--; depth >= 0; depth--) {
        self = chain[depth];
        if (pos != 0 || vel != 0) {
            Vu0::Q(work0) = Vu0::RotateUntied(sumRot, Vu0::Q(self->pos));
            Vu0::Q(sumPos) = Vu0::Add(Vu0::Q(sumPos), Vu0::Q(work0));
            if (vel != 0) {
                Vu0::Q(work1) = Vu0::Rotate(sumRot, Vu0::Q(self->velocity));
                Vu0::Q(work2) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(work0));
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Q(sumVel), Vu0::Q(work1));
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Q(sumVel), Vu0::Q(work2));
            }
        }
        if (spin != 0 || vel != 0) {
            Vu0::Q(work0) = Vu0::Rotate(sumRot, Vu0::Q(self->angularVelocity));
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Q(work0));
        }
        const u128* levelRot = (const u128*)&self->rot;
        u128 row0 = Vu0::Q(sumRot.r[0]);
        u128 row1 = Vu0::Q(sumRot.r[1]);
        u128 row2 = Vu0::Q(sumRot.r[2]);
        Vu0::Q(work0) = Vu0::RotateRows(row0, row1, row2, levelRot[0]);
        product.r[0] = work0;
        Vu0::Q(work1) = Vu0::RotateRows(row0, row1, row2, levelRot[1]);
        product.r[1] = work1;
        Vu0::Q(work2) = Vu0::Q(product.r[2]) = Vu0::RotateRows(row0, row1, row2, levelRot[2]);
        rotCopy = product;
        sumRot = product;
        if (depth < depthCount) {
            if (pos != 0) {
                pos[depth] = sumPos;
            }
            if (rot != 0) {
                rot[depth] = sumRot;
            }
            if (vel != 0) {
                vel[depth] = sumVel;
            }
            if (spin != 0) {
                spin[depth] = sumSpin;
            }
        }
        IgnoreStackLocal(&sumPos);
    }
}

// Converts a position, rotation, velocity and spin given in self's frame into the frame of the
// ancestor top (any may be null), using AccumulateFrameChain for the frame between them: positions
// are rotated and offset, velocities also get the spin-times-offset term.
void TransformStateToAncestorFrame(PlacedObject* self, PlacedObject* top, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    Mat3 frameRot;
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Mat3 work;
    // The frame from self up to top, then each value through it
    AccumulateFrameChain(self, top, 1, (pos != 0 || vel != 0) ? &framePos : 0, &frameRot, vel != 0 ? &frameVel : 0,
                  (spin != 0 || vel != 0) ? &frameSpin : 0);
    if (pos != 0 || vel != 0) {
        if (pos != 0) {
            Vu0::Q(work.r[0]) = Vu0::Rotate(frameRot, Vu0::Q(*pos));
            Vu0::Q(*pos) = Vu0::Add(Vu0::Q(framePos), Vu0::Q(work.r[0]));
        } else {
            work.r[0] = g_zeroVector;
        }
    }
    if (vel != 0) {
        Vu0::Q(work.r[1]) = Vu0::Rotate(frameRot, Vu0::Q(*vel));
        Vu0::Q(work.r[2]) = Vu0::Cross(Vu0::Q(frameSpin), Vu0::Q(work.r[0]));
        Vu0::Q(frameVel) = Vu0::Add(Vu0::Q(frameVel), Vu0::Q(work.r[1]));
        Vu0::Q(*vel) = Vu0::Add(Vu0::Q(frameVel), Vu0::Q(work.r[2]));
    }
    if (spin != 0) {
        Vu0::Q(work.r[0]) = Vu0::Rotate(frameRot, Vu0::Q(*spin));
        Vu0::Q(*spin) = Vu0::Add(Vu0::Q(frameSpin), Vu0::Q(work.r[0]));
    }
    if (rot != 0) {
        MulRotation(&work, frameRot, *rot);
        *rot = work;
    }
}

// The point in from's frame (the world's for none) in to's frame: through from's rotation and
// position, then less to's position and through the transpose of to's rotation.
void TransformPointBetweenFrames(PlacedObject* from, PlacedObject* to, Vec4* in, Vec4* out)
{
    Vec4 world;
    Vec4 local;
    if (from != to) {
        if (from != 0) {
            Vu0::Q(world) = Vu0::Rotate(from->worldRot, Vu0::Q(*in));
            Vu0::Q(world) = Vu0::Add(Vu0::Q(from->worldPos), Vu0::Q(world));
            in = &world;
        }
        if (to != 0) {
            Vu0::Q(local) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(to->worldPos));
            Vu0::Q(*out) = Vu0::RotateTransposed(to->worldRot, Vu0::Q(local));
            return;
        }
    }
    *out = *in;
}

// The direction in from's frame (the world's for none) in to's frame: through from's rotation,
// then through the transpose of to's.
void TransformDirectionBetweenFrames(PlacedObject* from, PlacedObject* to, Vec4* in, Vec4* out)
{
    Vec4 world;
    Vec4 local;
    if (from != to) {
        if (from != 0) {
            Vu0::Q(world) = Vu0::Rotate(from->worldRot, Vu0::Q(*in));
            in = &world;
        }
        if (to != 0) {
            Vu0::Q(local) = Vu0::RotateTransposed(to->worldRot, Vu0::Q(*in));
            *out = local;
            return;
        }
    }
    *out = *in;
}

// The rotation in from's frame (the world's for none) in to's frame: through from's rotation,
// then the product with the transpose of to's.
void TransformRotationBetweenFrames(PlacedObject* from, PlacedObject* to, Mat3* in, Mat3* out)
{
    Mat3 world;
    Mat3 local;
    if (from != to) {
        if (from != 0) {
            MulRotationRows(&world, from->worldRot, *in);
            in = &world;
        }
        if (to != 0) {
            local = MultiplyByTransposedMatrix3x3(to->worldRot, *in);
            *out = local;
            return;
        }
    }
    *out = *in;
}

// True when the position attachment is in mode 5 or the orientation attachment is
// (animation-driven).
s32 HasAnimationDrivenAttachment(SwitchedCollider *self)
{
    Attachment *source = self->positionAttachment;
    if (source != 0 && source->positionMode == POSE_MODE_ANIMATED) {
        return 1;
    }
    source = self->orientationAttachment;
    if (source != 0) {
        if (source->rotationMode == POSE_MODE_ANIMATED) {
            return 1;
        }
    }
    return 0;
}

// Releases every position and orientation attachment of the player that is in mode 5 (driven by an
// animation), one at a time from the front of each list.
void ReleaseAnimationDrivenAttachments(Player* self)
{
    Attachment* positionSource = self->positionAttachment;
    if (positionSource != 0 && positionSource->positionMode == POSE_MODE_ANIMATED) {
        do {
            positionSource->vt->release(positionSource, 0);
            positionSource = self->positionAttachment;
        } while (positionSource != 0 && positionSource->positionMode == POSE_MODE_ANIMATED);
    }
    Attachment* rotationSource = self->orientationAttachment;
    if (rotationSource != 0 && rotationSource->rotationMode == POSE_MODE_ANIMATED) {
        do {
            rotationSource->vt->release(rotationSource, 0);
            rotationSource = self->orientationAttachment;
        } while (rotationSource != 0 && rotationSource->rotationMode == POSE_MODE_ANIMATED);
    }
}

// Converts the motion vectors of a point from frame from to frame to (null: the world) through
// their common ancestor: each given vector (velocity, spin, acceleration, spin acceleration) is
// rotated into the ancestor, from's own motion at point is added, to's motion there is taken
// away, and the result is rotated into to. A null vector is skipped. CopyPlacedObjectFrame uses
// it for the velocity and the spin. The parameter types are those the callers' declarations need.
void ConvertVectorsBetweenObjectFrames(BaseObject* from, BaseObject* to, void* point, void* inVel, void* inSpin, s32 inAccel, s32 inSpinAccel, u8* outVel, u8* outSpin, s32 outAccel, s32 outSpinAccel)
{
    Vec4 vec[4];
    Vec4 motion[4];
    BaseObject* root = FindCommonAncestor(from, to);
    // Each vector into the common ancestor's frame
    if (inVel != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)from, (PlacedObject*)root, (Vec4*)inVel, &vec[0]);
    }
    if (inSpin != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)from, (PlacedObject*)root, (Vec4*)inSpin, &vec[1]);
    }
    if (inAccel != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)from, (PlacedObject*)root, (Vec4*)inAccel, &vec[2]);
    }
    if (inSpinAccel != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)from, (PlacedObject*)root, (Vec4*)inSpinAccel, &vec[3]);
    }
    // Plus from's motion at the point, less to's
    if (from != 0) {
        ComputeObjectMotionInFrame((PlacedObject*)from, (PlacedObject*)root, (Vec4*)point, inVel != 0 ? &motion[0] : 0, inSpin != 0 ? &motion[1] : 0, inAccel != 0 ? &motion[2] : 0, inSpinAccel != 0 ? &motion[3] : 0);
        if (inVel != 0) {
            Vu0::Q(vec[0]) = Vu0::Add(Vu0::Q(vec[0]), Vu0::Q(motion[0]));
        }
        if (inSpin != 0) {
            Vu0::Q(vec[1]) = Vu0::Add(Vu0::Q(vec[1]), Vu0::Q(motion[1]));
        }
        if (inAccel != 0) {
            Vu0::Q(vec[2]) = Vu0::Add(Vu0::Q(vec[2]), Vu0::Q(motion[2]));
        }
        if (inSpinAccel != 0) {
            Vu0::Q(vec[3]) = Vu0::Add(Vu0::Q(vec[3]), Vu0::Q(motion[3]));
        }
    }
    if (to != 0) {
        ComputeObjectMotionInFrame((PlacedObject*)to, (PlacedObject*)root, (Vec4*)point, outVel != 0 ? &motion[0] : 0, outSpin != 0 ? &motion[1] : 0, outAccel != 0 ? &motion[2] : 0, outSpinAccel != 0 ? &motion[3] : 0);
        if (outVel != 0) {
            Vu0::Q(vec[0]) = Vu0::Sub(Vu0::Q(vec[0]), Vu0::Q(motion[0]));
        }
        if (outSpin != 0) {
            Vu0::Q(vec[1]) = Vu0::Sub(Vu0::Q(vec[1]), Vu0::Q(motion[1]));
        }
        if (outAccel != 0) {
            Vu0::Q(vec[2]) = Vu0::Sub(Vu0::Q(vec[2]), Vu0::Q(motion[2]));
        }
        if (outSpinAccel != 0) {
            Vu0::Q(vec[3]) = Vu0::Sub(Vu0::Q(vec[3]), Vu0::Q(motion[3]));
        }
    }
    // Then into to's frame
    if (outVel != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)root, (PlacedObject*)to, &vec[0], (Vec4*)outVel);
    }
    if (outSpin != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)root, (PlacedObject*)to, &vec[1], (Vec4*)outSpin);
    }
    if (outAccel != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)root, (PlacedObject*)to, &vec[2], (Vec4*)outAccel);
    }
    if (outSpinAccel != 0) {
        TransformDirectionBetweenFrames((PlacedObject*)root, (PlacedObject*)to, &vec[3], (Vec4*)outSpinAccel);
    }
}

// The follow state ComputeObjectSteeringHeading keeps in PlacedObject::followState.
enum {
    FOLLOW_MOVING = 0,   // heading for the target
    FOLLOW_ARRIVED = 1,  // close to a slow target: holding its orientation
};

// Works out where an object steers to follow its attachments' pose (agent.cpp, player.cpp and
// tint_blend_collider.cpp call it every frame): the heading, pitch (null: a flat follow) and speed
// toward the target, a speed that grows with the distance by the curve (a quadratic, clamped to
// limits; both default to g_steeringHeadingCurve and g_steeringHeadingLimits), plus the target's
// own velocity. Once arrived it takes the target's orientation, or keeps currentHeading. dt is
// unused.
void ComputeObjectSteeringHeading(f32 dt, f32 currentHeading, PlacedObject* self, f32* curve, f32* limits, f32* heading, f32* pitch, f32* speed)
{
    Vec4 offset;
    Vec4 pull;
    Vec4 direction;
    Vec4 targetPos;
    Vec4 targetVel;
    Vec4 targetSpin;
    Mat3 targetRot;
    if (curve == 0) {
        curve = g_steeringHeadingCurve;
    }
    if (limits == 0) {
        limits = g_steeringHeadingLimits;
    }
    // Where the attachments would put the object, and how fast
    Attachment* posSource = self->positionAttachment;
    Attachment* rotSource = self->orientationAttachment;
    if (posSource != 0) {
        posSource->vt->getPos(posSource, 0.0f, &targetPos, &targetVel);
    } else {
        targetPos = self->pos;
        targetVel = g_zeroVector;
    }
    if (rotSource != 0) {
        rotSource->vt->getRot(rotSource, 0.0f, &targetRot, &targetSpin);
    } else {
        targetRot = self->rot;
        targetSpin = g_zeroVector;
    }
    Vu0::Set(offset, Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(self->pos)));
    if (pitch == 0) {
        offset.z = 0.0f;
    }
    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(offset)));
    f32 targetSpeed = Vu0::ToFloat(Vu0::Length(Vu0::Q(targetVel)));
    // Arrived once within 25 and slower than 10; moving again beyond 50 or above 10
    switch (self->followState) {
    case FOLLOW_MOVING:
        if (distance < 25.0f) {
            if (targetSpeed < 10.0f) {
                self->followState = FOLLOW_ARRIVED;
            }
        }
        break;
    case FOLLOW_ARRIVED:
        if (50.0f < distance || 10.0f < targetSpeed) {
            self->followState = FOLLOW_MOVING;
        }
        break;
    }
    // Moving: head along the pull toward the target (a clamped curve of the distance) plus its
    // velocity; arrived: along the attachment's rotation, or keep the heading
    switch (self->followState) {
    case FOLLOW_MOVING: {
        // speed = curve[0] + curve[1] offset + curve[2] offset^2, clamped
        if (0.0001f < distance) {
            f32 pullSpeed = ClampRange::Of(curve[0] + distance * (curve[1] + distance * curve[2]), limits[0], limits[1]);
            Vu0::Q(pull) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(pullSpeed / distance));
        } else {
            Vu0::Q(pull) = Vu0::Zero();
        }
        Vu0::Q(direction) = Vu0::Add(Vu0::Q(pull), Vu0::Q(targetVel));
        ConvertOffsetToSpherical(&direction, 0, heading, pitch, speed);
        break;
    }
    case FOLLOW_ARRIVED:
        if (rotSource != 0) {
            ConvertOffsetToSpherical((Vec4*)&targetRot, 0, heading, pitch, 0);
            *speed = 0.0f;
        } else {
            *heading = currentHeading;
            if (pitch != 0) {
                *pitch = 0.0f;
            }
            *speed = 0.0f;
        }
        break;
    }
}

// Script-list "accepts" test over the object's children: appends each child to the list being
// built and gives false as soon as one is refused, true when all are taken.
s32 TestChildrenAccepted(PlacedObject* self, ScriptListBuilder* builder)
{
    ListFrame walk;
    ListWalkBegin::Of(&walk, (ObjectList*)&self->children);
    PlacedObject* child;
    for (child = ListWalkNextPlaced::Of(&walk); child != 0; child = ListWalkNextPlaced::Of(&walk)) {
        if (AppendPropertyToScriptList(builder, &child) == 0) {
            g_activeListFrames = (ListFrame*)walk.prev;
            return 0;
        }
    }
    g_activeListFrames = (ListFrame*)walk.prev;
    return 1;
}

// Creates a track pose source (an attachment driven by an animation track) for the object.
Attachment* CreateTrackAttachment(BaseObject* item)
{
    return CreatePoseSource(item->world, (PlacedObject*)item, (const AttachmentMethods*)g_trackPoseSourceMethods);
}

// One baked value row of a placed object (PlacedObject::keyedValues): an id and one float per value.
struct BakedRow {
    s32 id;
    f32* values;
};

// The fade distances a placed object loads with (FADE_DISTANCE_UNSET at the file's top: none).
#define DEFAULT_FADE_DISTANCE_FAR 10000000000.0f
#define DEFAULT_FADE_DISTANCE_NEAR 2000.0f

// Reads the object's saved data (class load slot): rotation, position, three culling mode bytes,
// visibility mask, far and near fade distances, bounding radius, property records, model, follow
// record, per-id baked value rows and slot objects.
void LoadPlacedObject(PlacedObject* self, void* r)
{
    BufferedStream* stream = (BufferedStream*)r;
    ReadBufferedRotation3(stream, (u8*)&self->rot);
    ReadBufferedVector3(stream, &self->pos);
    self->visibilityMaskMode = ReadBufferedU8(stream);
    self->areaCullMode = ReadBufferedU8(stream);
    self->fadeCullMode = ReadBufferedU8(stream);
    self->visibilityMask = ReadBufferedU32(stream);
    self->fadeDistanceFar = ReadBufferedFloat(stream);
    self->fadeDistanceNear = ReadBufferedFloat(stream);
    self->f2A4 = ReadBufferedFloat(stream);
    self->boundRadius = ReadBufferedFloat(stream);
    // An unset far fade is 1e10; an unset near one is 2000 or the far one, whichever is lower
    if (self->fadeDistanceFar == FADE_DISTANCE_UNSET) {
        self->fadeDistanceFar = DEFAULT_FADE_DISTANCE_FAR;
    }
    if (self->fadeDistanceNear == FADE_DISTANCE_UNSET) {
        f32 far = self->fadeDistanceFar;
        f32 near = DEFAULT_FADE_DISTANCE_NEAR;
        self->fadeDistanceNear = near <? far;
    }
    ReadPropertyRecords((Animation*)self, stream);
    ReadPlacedObjectModel((ModelRecord*)self->model, r, self);
    LoadFollowRecord(self, r);
    if (self->desc->recomputeFrame != 0) {
        self->desc->recomputeFrame(self);
    }
    // The baked value rows: an id and a value for each of the object's values
    self->keyedValueCount = ReadBufferedU8(stream);
    BakedRow* rows = (BakedRow*)AllocateFrontMemory(self->keyedValueCount * sizeof(BakedRow));
    self->keyedValues = rows;
    for (s32 i = 0; i < self->keyedValueCount; i++) {
        BakedRow* row = &((BakedRow*)self->keyedValues)[i];
        row->id = ReadBufferedS16(stream);
        row->values = (f32*)AllocateFrontMemory(self->valueCount * sizeof(f32));
        for (s32 j = 0; j < self->valueCount; j++) {
            row->values[j] = ReadBufferedFloat(stream);
        }
    }
    ReadSlotObjects(self->world, self, r);
}

// Bytes LoadFollowRecord allocates for a LinkRecord (more than the record's own size).
#define LINK_RECORD_ALLOC_SIZE 0xC0

// Reads the object's follow (link) record (from LoadPlacedObject): a flag word, and if it is
// non-zero a zeroed record holding the two fixed rotations, the object followed (by id, or a raw
// index ResolveFollowRecordObjects turns into the object) and the other values the flags say are
// present.
void LoadFollowRecord(PlacedObject* self, void* r)
{
    BufferedStream* stream = (BufferedStream*)r;
    s32 flags = ReadBufferedU32(stream);
    if (flags) {
        LinkRecord* record = (LinkRecord*)AllocateZeroedFrontMemory(LINK_RECORD_ALLOC_SIZE);
        self->linkRecord = record;
        record->flags = flags;

        u8* second = (u8*)&record->m[1];
        record->m[0] = g_identityMatrix;
        *(Mat3*)second = g_identityMatrix;
        if (flags & LINK_FIRST_OFFSET) ReadBufferedRotation3(stream, (u8*)&record->m[0]);
        if (flags & LINK_SECOND_OFFSET) ReadBufferedRotation3(stream, second);
        if (flags & LINK_FOLLOWS_FRAME) {
            s32 id = ReadBufferedS16(stream);
            if (id != -1) {
                record->followed = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_FLAGGED, id, self);
            }
        }
        if (flags & LINK_FOLLOW) {
            record->followed = (BaseObject*)ReadBufferedS16(stream);
        }
        if (flags & LINK_TWO_SEGMENT_CHAIN) {
            record->chainEnd = (BaseObject*)ReadBufferedS16(stream);
            ReadBufferedVector3(stream, &record->quads[0]);
            ReadBufferedVector3(stream, &record->quads[1]);
            f32 angle = WrapAngle(ReadBufferedFloat(stream));
            record->linkFlags = 0;
            record->initialAngle = angle;
            record->angle = angle;
        }
        if (flags & LINK_PAIR) {
            record->followed = (BaseObject*)ReadBufferedS16(stream);
            record->second = (BaseObject*)ReadBufferedS16(stream);
        }
        if (flags & LINK_OWN_DRAW_QUADS) {
            record->unscaleByParent = ReadBufferedU8(stream);
        }
    }
}

// After loading (PostLoadPlacedObject), turns the object ids stored in the link record into
// objects: the followed object, the chain's end with its parent and the ancestor it shares with
// this object, or the pair; marks the record resolved.
void ResolveFollowRecordObjects(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (link == 0) return;
    s32 flags = link->flags | LINK_RESOLVED;
    link->flags = flags;
    if (flags & LINK_FOLLOW) {
        link->followed = (BaseObject*)FindFirstObjectByIdMode4(self->world, (s32)link->followed, self);
        link->second = (BaseObject*)1; // the link constraint is due
    }
    if (link->flags & LINK_TWO_SEGMENT_CHAIN) {
        BaseObject* chainEnd = (BaseObject*)FindFirstObjectByIdMode4(self->world, (s32)link->chainEnd, self);
        link->chainEnd = chainEnd;
        s32 chainParent = (s32)chainEnd->parent;
        link->linkParent = chainParent;
        link->chainTop = FindCommonAncestor(self, (BaseObject*)chainParent);
    }
    if (link->flags & LINK_PAIR) {
        link->followed = (BaseObject*)FindFirstObjectByIdMode4(self->world, (s32)link->followed, self);
        link->second = (BaseObject*)FindFirstObjectByIdMode4(self->world, (s32)link->second, self);
    }
}

// Class slot applyFrameOffsetToPose: applies the link record's two fixed offsets to a pose. The
// first rotation multiplies the rotation; the second is applied to both the rotation and the
// offset vector. Either pointer may be 0; nothing happens without a link record.
void ApplyObjectFrameOffsetToPose(PlacedObject* self, Mat3* rotation, Vec4* offset)
{
    LinkRecord* link = self->linkRecord;
    if (link != 0) {
        Mat3 result;
        if ((link->flags & LINK_FIRST_OFFSET) && rotation != 0) {
            MulRotationRows(&result, *rotation, *(Mat3*)link);
            *rotation = result;
        }
        if (link->flags & LINK_SECOND_OFFSET) {
            if (rotation != 0) {
                MulRotationRowsX(&result, link->m[1], *rotation);
                *rotation = result;
            }
            if (offset != 0) {
                Vu0::Q(result.r[0]) = Vu0::Rotate(link->m[1], Vu0::Q(*offset));
                *offset = result.r[0];
            }
        }
    }
}

// Class slot removeFrameOffsetFromPose, the inverse of ApplyObjectFrameOffsetToPose for a rotation:
// multiplies it by the transpose of each fixed offset the link record has.
// (MultiplyByTransposedMatrix3x3 returns its 3x3 matrix by value: retail's `daddu v0, a0`.)
void RemoveObjectFrameOffsetFromPose(PlacedObject* self, Mat3* rotation)
{
    Mat3 result;
    LinkRecord* link = self->linkRecord;
    if (link != 0) {
        if (link->flags & LINK_FIRST_OFFSET) {
            Mat3 product;
            Vu0::MulTransposed(product, *(Mat3*)link, *rotation);
            result = product;
            *rotation = result;
        }
        if (link->flags & LINK_SECOND_OFFSET) {
            result = MultiplyByTransposedMatrix3x3(*(Mat3*)&link->m[1], *rotation);
            *rotation = result;
        }
    }
}

ASM_FUNC(func_001290B8);

ASM_FUNC(func_001290E0);

// Gives the object its 0x14-byte animation start record (no key, mode 0, speed scale 1) if it has
// none, and gives it back.
AnimationStart* EnsureTimerRecord(PlacedObject* self)
{
    if (self->animationStart == 0) {
        AnimationStart* start = (AnimationStart*)AllocateZeroedFrontMemory(sizeof(AnimationStart));
        self->animationStart = start;
        start->key = -1;
        self->animationStart->mode = 0;
        self->animationStart->value = 0;
        self->animationStart->speedScale = 1.0f;
    }
    return self->animationStart;
}

// Sets the x/y scale from a percentage (stored as a fraction, percent / 100).
void SetPlacedObjectScaleXY(PlacedObject* self, f32 percent)
{
    self->xyScale = percent * 0.01f;
}

// Gives the x/y scale as a percentage.
void GetPlacedObjectScaleXY(PlacedObject* self, f32* out)
{
    *out = self->xyScale * 100.0f;
}

// Sets the z scale from a percentage (stored as a fraction).
void SetPlacedObjectScaleZ(PlacedObject* self, f32 percent)
{
    self->zScale = percent * 0.01f;
}

// Gives the z scale as a percentage.
void GetPlacedObjectScaleZ(PlacedObject* self, f32* out)
{
    *out = self->zScale * 100.0f;
}

// Gives the object a range record from the world's pool, initialised and on the world's range
// record list, if it has none; gives it back.
void* EnsureRangeRecord(PlacedObject* self)
{
    if (self->rangeRecord == 0) {
        void* record = PopZeroedFreeSlot(&self->world->rangeRecordPool);
        self->rangeRecord = (RangeRecord*)record;
        InitRangeRecord(record);
        AppendToList(&self->world->rangeRecords, self->rangeRecord);
    }
    return self->rangeRecord;
}

// Present: makes sure the object has a range record; absent: takes it out of the world's list and
// queues it on the deferred-release list.
void SetRangeRecordPresent(PlacedObject* self, s32 present)
{
    if (present != 0) {
        EnsureRangeRecord((PlacedObject*)self);
        return;
    }
    if (self->rangeRecord == 0) {
        return;
    }
    RemoveFromList(&self->world->rangeRecords, self->rangeRecord);
    AppendToList(&g_deferredReleaseListC, self->rangeRecord);
    self->rangeRecord = 0;
}

// Links the object's range record (made if needed) to the record for key.
void SetRangeRecordKey(void* self, s32 key)
{
    LinkRangeRecord((RangeRecord*)EnsureRangeRecord((PlacedObject*)self), key);
}

// Sets the range record's near range (made if needed).
void SetRangeRecordNear(void* self, f32 range)
{
    StoreRangeRecordNear((RangeRecord*)EnsureRangeRecord((PlacedObject*)self), range);
}

// Sets the range record's far range (made if needed).
void SetRangeRecordFar(PlacedObject* self, f32 range)
{
    StoreRangeRecordFar((RangeRecord*)EnsureRangeRecord(self), range);
}

// Sets the range record's inner distance (made if needed).
void SetRangeRecordInner(PlacedObject* self, f32 distance)
{
    StoreRangeRecordInner((RangeRecord*)EnsureRangeRecord(self), distance);
}

// Sets the range record's outer distance (made if needed).
void SetRangeRecordOuter(PlacedObject* self, f32 distance)
{
    StoreRangeRecordOuter((RangeRecord*)EnsureRangeRecord(self), distance);
}

// Sets the near and far ranges of the range record from a cone angle in degrees
// (ScaleRangeRecordByAngle).
void SetRangeRecordInnerAndOuter(PlacedObject* self, f32 degrees)
{
    ScaleRangeRecordByAngle((RangeRecord*)EnsureRangeRecord(self), degrees);
}

// Stores the range record's vector (made if needed).
void SetRangeRecordVector(void* self, void* vector)
{
    StoreRangeRecordVector((RangeRecord*)EnsureRangeRecord((PlacedObject*)self), (Quad16*)vector);
}

// Stores the id of the range record's texture object (made if needed).
void SetRangeRecordCode(void* self, s32 textureObjectId)
{
    ((RangeRecord*)EnsureRangeRecord((PlacedObject*)self))->textureObjectId = textureObjectId;
}

// The object's range record or, when it has none, a shared default one (re-initialised each time).
RangeRecord* GetRangeRecord(PlacedObject* self)
{
    if (self->rangeRecord != 0) return self->rangeRecord;
    InitRangeRecord(&g_sharedRangeRecord);
    return &g_sharedRangeRecord;
}

// Whether the object has a range record.
void GetRangeRecordPresent(PlacedObject* self, s32* out)
{
    *out = self->rangeRecord != 0;
}

// Gives the key of the range record's link, or -1 when it has no record or link.
void GetRangeRecordKeyValue(PlacedObject* self, s32* out)
{
    RangeRecord* record = self->rangeRecord;
    if (record != 0) {
        AnimRecord* link = record->link;
        if (link != 0) {
            *out = link->key;
            return;
        }
    }
    *out = -1;
}

// Gives the range record's near range (the default record's when the object has none).
void GetRangeRecordNear(void* self, f32* out)
{
    RangeRecord* record = GetRangeRecord((PlacedObject*)self);
    *out = record->nearRange;
}

// Gives the range record's far range (default record when none).
void GetRangeRecordFar(void* self, f32* out)
{
    *out = GetRangeRecord((PlacedObject*)self)->farRange;
}

// Gives the range record's inner distance (default record when none).
void GetRangeRecordInner(void* self, f32* out)
{
    *out = GetRangeRecord((PlacedObject*)self)->innerDistance;
}

// Gives the range record's outer distance (default record when none).
void GetRangeRecordOuter(PlacedObject* self, f32* out)
{
    *out = GetRangeRecord(self)->outerDistance;
}

#define DEGREES_PER_RADIAN 57.295776f
#define RADIANS_PER_DEGREE 0.017453294f

// Gives the full angle in degrees of the cone the range record's near range and inner distance
// make: twice atan(near / inner).
void GetRangeRecordAngle(void* self, f32* out)
{
    RangeRecord* record = GetRangeRecord((PlacedObject*)self);
    f32 halfAngle = ArctangentOfRatio(record->nearRange / record->innerDistance, 1.0f) * DEGREES_PER_RADIAN;
    *out = halfAngle + halfAngle;
}

// Gives the range record's vector (default record when none).
void GetRangeRecordVector(void* self, Vec4* out)
{
    *out = GetRangeRecord((PlacedObject*)self)->upHint;
}

// Gives the object's rotation, without its link record's fixed offsets, as three Euler angles in
// degrees.
void GetRotationDegrees(PlacedObject* self, f32* out)
{
    Vec4 rotation[3];
    rotation[0] = self->rot.r[0];
    rotation[1] = self->rot.r[1];
    rotation[2] = self->rot.r[2];
    self->desc02()->removeFrameOffsetFromPose(self, rotation);
    MatrixToEulerAngles((Mat4*)rotation, (Vec3*)out);
    // Radians to degrees for the three angles (retail's count-down loop)
    s32 n = 2;
    f32* angle = out;
    do {
        n--;
        *angle = *angle * DEGREES_PER_RADIAN;
        angle++;
    } while (n >= 0);
}

// Sets the object's rotation from three Euler angles in degrees, adding back its link record's
// fixed offsets, through the class's rotation setter.
void SetRotationDegrees(PlacedObject* self, f32* degrees)
{
    EulerLocals l;
    f32* rotation = l.out;
    f32* radians = l.tmp;
    f32 toRadians = RADIANS_PER_DEGREE;
    s32 n = 2;
    do {
        *radians = *degrees * toRadians;
        n--;
        degrees++;
        radians++;
    } while (n >= 0);
    BuildEulerRotationMatrix(l.tmp, rotation);
    self->desc02()->applyFrameOffsetToPose(self, (Mat3*)rotation, 0);
    self->desc02()->setRotation(self, (Mat3*)rotation);
}

// Creates the object's base attachment (an owner pose source) and inserts it, if it has none.
void EnsureBaseAttachment(PlacedObject* self)
{
    if (self->baseAttachment == 0) {
        Attachment* attachment = CreatePoseSource(self->world, self, &g_ownerPoseSourceMethods);
        self->baseAttachment = attachment;
        InsertAttachment(self, attachment);
    }
}

// Creates the object's aim attachment (an aim-switch pose source) and inserts it, if it has none.
void EnsureAimAttachment(PlacedObject* self)
{
    if (self->aimAttachment == 0) {
        AimAttachment* attachment = (AimAttachment*)CreatePoseSource(self->world, self, (const AttachmentMethods*)g_aimSwitchPoseSourceMethods);
        self->aimAttachment = attachment;
        InsertAttachment(self, attachment);
    }
}

// Chooses which of the object's attachments drive it: the first one with a position mode, an
// orientation mode and a matrix mode set (ignoring mode 0), plus one per value slot. When the
// position or orientation attachment changes it clears the root tries and settles the new
// attachment's modes.
void ChooseActiveAttachments(PlacedObject* self)
{
    Attachment* matrixSource = 0;
    Attachment* rotationSource = 0;
    Attachment* positionSource = 0;
    s32 i;
    // The first attachment that sets each mode, and for each value slot the first that sets it
    // (a track only for the slots its morph curves fill)
    if (self->indexedAttachments) FillMemory(self->indexedAttachments, 0, self->valueCount << 2);
    for (Attachment* attachment = (Attachment*)self->attachments.head; attachment != 0; attachment = attachment->link.next) {
        if (positionSource == 0) if (attachment->positionMode != -1) positionSource = attachment;
        if (rotationSource == 0) if (attachment->rotationMode != -1) rotationSource = attachment;
        if (matrixSource == 0) if (attachment->matrixMode != -1) matrixSource = attachment;
        if (attachment->valueMode == -1) continue;
        if (attachment->vt == (const AttachmentMethods*)g_trackPoseSourceMethods) {
            AnimationTrack* track = &((TrackFollowAttachment*)attachment)->player->anim->tracks[((TrackFollowAttachment*)attachment)->index];
            for (i = 0; i < track->morphCount; i++) {
                if (track->morph[i] != 0) {
                    if (self->indexedAttachments[i] == 0) self->indexedAttachments[i] = attachment;
                }
            }
        } else {
            for (i = 0; i < self->valueCount; i++) {
                if (self->indexedAttachments[i] == 0) self->indexedAttachments[i] = attachment;
            }
        }
    }
    // Mode 0 means none
    if (positionSource && positionSource->positionMode == 0) positionSource = 0;
    if (rotationSource && rotationSource->rotationMode == 0) rotationSource = 0;
    if (matrixSource && matrixSource->matrixMode == 0) matrixSource = 0;
    if (self->indexedAttachments) {
        for (i = 0; i < self->valueCount; i++) {
            if (self->indexedAttachments[i] != 0) {
                if (((Attachment*)self->indexedAttachments[i])->valueMode == 0) self->indexedAttachments[i] = 0;
            }
        }
    }
    // A new position or orientation source has its modes settled
    self->matrixAttachment = matrixSource;
    if (positionSource != self->positionAttachment || rotationSource != self->orientationAttachment) {
        ClearRootTries(self);
        if (positionSource != self->positionAttachment) {
            self->positionAttachment = positionSource;
            if (positionSource) SettlePoseSourceModes(positionSource);
        }
        if (rotationSource != self->orientationAttachment) {
            self->orientationAttachment = rotationSource;
            if (rotationSource) SettlePoseSourceModes(rotationSource);
        }
    }
}

// Inserts the attachment into the object's list, which is ordered by key (highest first, after
// those of equal key), then lets the class choose its active attachments again.
void InsertAttachment(PlacedObject* self, Attachment* attachment)
{
    ListFrame frame;
    Attachment* before = (Attachment*)self->attachments.head;
    if (before != 0 && before->key > attachment->key) {
        before = before->link.next;
        while (before != 0 && before->key > attachment->key) {
            before = before->link.next;
        }
    }
    InsertBeforeInList(&self->attachments, before, attachment);
    self->desc02()->chooseActiveAttachments(self);
}

#define MAX_SORTED_ATTACHMENTS 20

// Re-inserts the object's attachments into its list so they are ordered by key, largest first
// (equal keys stay in their old order); then lets the class choose its active attachments again.
void SortAttachments(PlacedObject* self)
{
    ListFrame walk;
    Attachment* taken[MAX_SORTED_ATTACHMENTS];
    s32 n = 0;
    Attachment* attachment;
    // Take every attachment out of the list...
    ListWalkBegin::Of(&walk, &self->attachments);
    for (attachment = NextAttachment::Of(&walk); attachment != 0; attachment = NextAttachment::Of(&walk)) {
        taken[n] = attachment;
        RemoveFromList((ObjectList*)&self->attachments, attachment);
        n++;
    }
    // ...and put them back, last first, each before the first one of a key not above its own
    while (--n >= 0) {
        Attachment* before = (Attachment*)self->attachments.head;
        attachment = taken[n];
        while (before != 0 && before->key > attachment->key) before = before->link.next;
        InsertBeforeInList(&self->attachments, before, attachment);
    }
    self->desc02()->chooseActiveAttachments(self);
    g_activeListFrames = (ListFrame*)walk.prev;
}

// The world's animation player for the object: any one when key is -1, else the one whose
// animation matches the id; 0 when none.
AnimationPlayer* FindObjectAnimationPlayer(PlacedObject* self, s32 key)
{
    ListFrame frame;
    AnimationPlayer* player = (AnimationPlayer*)self->world->animationPlayers.head;
    while (player != 0) {
        if (player->object == self) {
            if (key == -1) return player;
            if (MatchesObjectId(player->anim, key) != 0) return player;
        }
        player = player->next;
    }
    return 0;
}

// The world's state walker for the object: any one when key is -1, else the one whose owner
// matches the id; 0 when none.
StateWalker* FindObjectHandle(PlacedObject* self, s32 key)
{
    ListFrame frame;
    StateWalker* walker = (StateWalker*)self->world->walkerHandles.head;

    while (walker != 0) {
        if (walker->object == self) {
            if (key == -1) return walker;
            if (MatchesObjectId((BaseObject*)walker->owner, key) != 0) return walker;
        }
        walker = walker->worldNext;
    }
    return 0;
}

// Walks up from the object through its parents to the first one whose position or orientation is
// driven by an animation track, and gives back that track's animation player; 0 if none.
AnimationPlayer* FindTrackPlayer(PlacedObject* node)
{
    while (node != 0) {
        Attachment* source = node->positionAttachment;
        if (source != 0 && source->vt == (const AttachmentMethods*)g_trackPoseSourceMethods) {
            return ((TrackFollowAttachment*)source)->player;
        }
        source = node->orientationAttachment;
        if (source != 0 && source->vt == (const AttachmentMethods*)g_trackPoseSourceMethods) {
            return ((TrackFollowAttachment*)source)->player;
        }
        node = (PlacedObject*)node->parent;
    }
    return 0;
}

// Creates an identity-matrix pose source for the object with the given sort key, inserts it into
// the object's attachments and gives it back in *out.
void AddMatrixAttachment(PlacedObject* self, s32 key, Attachment** out)
{
    Attachment* attachment;

    if (self != 0) {
        attachment = CreatePoseSource(self->world, self, (const AttachmentMethods*)g_identityPoseSourceMethods);
        attachment->key = key;
        InsertAttachment(self, attachment);
        *out = attachment;
    }
}

// True when the object's velocity and spin are negligible and so are those of all its placed-object
// children, recursively.
s32 IsObjectTreeAtRest(UpdatedObject* self)
{
    UpdatedObject* child;
    if (IsVelocityNegligible(&((PlacedObject*)self)->velocity) == 0) return 0;
    if (IsSpinNegligible(&((PlacedObject*)self)->angularVelocity) == 0) return 0;
    for (child = (UpdatedObject*)self->firstChild; child != 0; child = (UpdatedObject*)child->nextSibling) {
        if ((child->vtable->f8 & 1) != 0) {
            if (IsObjectTreeAtRest(child) == 0) return 0;
        }
    }
    return 1;
}

// Resets the try count of the object's root, if it has one.
void ClearRootTries(PlacedObject* self)
{
    if (self->root != 0) self->root->tries = 0;
}

// Fills frame->r with the default spring at defaults scaled by scale, component by component, for
// the SetScaled*Spring setters.
static inline void ScaleDefaultSpring(ScaledSpringFrame* frame, const void* defaults, f32 scale)
{
    StoreFloatAsQuadword(&frame->a, scale);
    U128 scaleSplat = frame->a;
    CopyQuadword((u128*)&frame->b, (u8*)defaults);
    (void)StoreQuadword((u128*)&frame->r, ScaleQuadword(scaleSplat, frame->b));
}

// Sets the position spring to the default one (g_defaultPositionSpring) with every component
// multiplied by scale.
void SetScaledPositionSpring(PlacedObject* self, f32 scale)
{
    ScaledSpringFrame frame;
    ScaleDefaultSpring(&frame, g_defaultPositionSpring, scale);
    SetPositionSpring(self, (Quad16*)&frame.r);
}

// Stores the position spring; its own 16-byte copy on first use, as SetPositionRamp.
void SetPositionSpring(PlacedObject* self, Quad16* value)
{
    if (self->positionSpring == (u8*)g_defaultPositionSpring)
        self->positionSpring = (u8*)AllocateFrontMemory(16);
    *(Quad16*)self->positionSpring = *value;
}

// Sets the velocity spring to the default one (g_defaultVelocitySpring) with every component
// multiplied by scale.
void SetScaledVelocitySpring(PlacedObject* self, f32 scale)
{
    ScaledSpringFrame frame;
    ScaleDefaultSpring(&frame, g_defaultVelocitySpring, scale);
    SetVelocitySpring(self, (Quad16*)&frame.r);
}

// Stores the velocity spring (own copy on first use).
void SetVelocitySpring(PlacedObject* self, Quad16* src)
{
    if (self->velocitySpring == (u8*)g_defaultVelocitySpring) self->velocitySpring = (u8*)AllocateFrontMemory(16);
    *(Quad16*)self->velocitySpring = *src;
}

// Sets the rotation spring to the default one (g_defaultRotationSpring) with every component
// multiplied by scale.
void SetScaledRotationSpring(PlacedObject* self, f32 scale)
{
    ScaledSpringFrame frame;
    ScaleDefaultSpring(&frame, g_defaultRotationSpring, scale);
    SetRotationSpring(self, (Quad16*)&frame.r);
}

// Stores the rotation spring (own copy on first use).
void SetRotationSpring(PlacedObject* self, Quad16* src)
{
    if (self->rotationSpring == (u8*)g_defaultRotationSpring) self->rotationSpring = (u8*)AllocateFrontMemory(16);
    *(Quad16*)self->rotationSpring = *src;
}

// Sets the spin spring to the default one (g_defaultSpinSpring) with every component
// multiplied by scale.
void SetScaledSpinSpring(PlacedObject* self, f32 scale)
{
    ScaledSpringFrame frame;
    ScaleDefaultSpring(&frame, g_defaultSpinSpring, scale);
    SetSpinSpring(self, (Quad16*)&frame.r);
}

// Stores the spin spring (own copy on first use).
void SetSpinSpring(PlacedObject* self, Quad16* src)
{
    if (self->spinSpring == (u8*)g_defaultSpinSpring) self->spinSpring = (u8*)AllocateFrontMemory(16);
    *(Quad16*)self->spinSpring = *src;
}

// Sets the position ramp to the default one (g_defaultPositionRamp) with its first, second and fourth values
// multiplied by scale.
void SetScaledPositionRamp(PlacedObject* self, f32 scale)
{
    Vec4U ramp;
    ramp.x = g_defaultPositionRamp[0] * scale;
    ramp.y = g_defaultPositionRamp[1] * scale;
    ramp.z = g_defaultPositionRamp[2];
    ramp.w = g_defaultPositionRamp[3] * scale;
    SetPositionRamp(self, (PackedRampProfile*)&ramp);
}

// Recomputes the position ramp's fourth value as scale * (x - y) / z of the ramp and stores it.
void SetPositionRampAccelScale(PlacedObject* self, f32 scale)
{
    PackedRampProfile ramp = *(PackedRampProfile*)self->positionRamp;
    ramp.w = scale * (ramp.x - ramp.y) / ramp.z;
    SetPositionRamp(self, &ramp);
}

// Stores the ramp profile used for the object's position; the object gets its own 16-byte copy the
// first time (it points to a shared default until then).
void SetPositionRamp(PlacedObject* self, PackedRampProfile* src)
{
    if (self->positionRamp == (u8*)g_defaultPositionRamp) {
        self->positionRamp = (u8*)AllocateFrontMemory(16);
    }
    *(PackedRampProfile*)self->positionRamp = *src;
}

// Sets the rotation ramp to the default one (g_defaultRotationRamp) with its first, second and
// fourth values multiplied by scale.
void SetScaledRotationRamp(void* self, f32 scale)
{
    f32 ramp[4];
    f32* defaults = (f32*)g_defaultRotationRamp;
    ramp[0] = defaults[0] * scale;
    ramp[1] = defaults[1] * scale;
    ramp[2] = defaults[2];
    ramp[3] = defaults[3] * scale;
    SetRotationRamp((PlacedObject*)self, (PackedRampProfile*)ramp);
}

// Recomputes the rotation ramp's fourth value as scale * (x - y) / z of the ramp and stores it.
void SetRotationRampAccelScale(PlacedObject* self, f32 scale)
{
    PackedRampProfile ramp;
    ramp = *(PackedRampProfile*)self->rotationRamp;
    ramp.w = scale * (ramp.x - ramp.y) / ramp.z;
    SetRotationRamp(self, &ramp);
}

// Stores the ramp profile used for the object's rotation; own 16-byte copy on first use, as
// SetPositionRamp.
void SetRotationRamp(PlacedObject* self, PackedRampProfile* src)
{
    if (self->rotationRamp == (u8*)g_defaultRotationRamp) {
        self->rotationRamp = (u8*)AllocateFrontMemory(0x10);
    }
    *(PackedRampProfile*)self->rotationRamp = *src;
}

// Stores the default position mode (byte at 0x2C9).
void SetDefaultPositionMode(void* self, s8 value) { ((PlacedObject*)self)->defaultPositionMode = value; }

// Stores the default orientation mode (byte at 0x2CA).
void SetDefaultOrientationMode(void* self, s8 value) { ((PlacedObject*)self)->defaultOrientationMode = value; }

// Sets the base attachment's position mode to 1 when enabled is non-zero and to -1 (unset) otherwise.
void SetPositionSourceEnabled(void* self, s32 enabled) { SetPositionSourceMode((PlacedObject*)self, enabled ? 1 : -1); }

// Sets the group activity mode to 1 when enabled is non-zero and to 0 otherwise.
void SetGroupActivityModeEnabled(void* self, s32 enabled)
{
    SetGroupActivityMode((PlacedObject*)self, enabled != 0);
}

// The two-bit group activity mode in the object's flags.
#define GROUP_ACTIVITY_SHIFT 40
#define GROUP_ACTIVITY_MASK 3

// Stores the low two bits of mode as the object's group activity mode.
void SetGroupActivityMode(PlacedObject* self, u32 mode)
{
    self->flags = (self->flags & ~((u64)GROUP_ACTIVITY_MASK << GROUP_ACTIVITY_SHIFT))
                | ((u64)(mode & GROUP_ACTIVITY_MASK) << GROUP_ACTIVITY_SHIFT);
}

// Gives the object's two-bit group activity mode.
void GetGroupActivityMode(PlacedObject* self, u32* out)
{
    u32 mode = (u32)(self->flags >> GROUP_ACTIVITY_SHIFT);
    mode &= GROUP_ACTIVITY_MASK;
    *out = mode;
}

// Sets the base attachment's position mode (creating it if needed) and lets the class choose its
// active attachments again.
void SetPositionSourceMode(PlacedObject* self, s32 mode)
{
    EnsureBaseAttachment(self);
    self->baseAttachment->positionMode = mode;
    self->desc02()->chooseActiveAttachments(self);
}

// Sets the base attachment's orientation mode to 1 when enabled is non-zero and to -1 (unset)
// otherwise.
void SetOrientationSourceEnabled(void* self, s32 enabled)
{
    SetOrientationSourceMode((PlacedObject*)self, enabled != 0 ? 1 : -1);
}

// Sets the base attachment's orientation mode (creating it if needed) and lets the class choose
// its active attachments again.
void SetOrientationSourceMode(PlacedObject* self, s32 mode)
{
    EnsureBaseAttachment(self);
    self->baseAttachment->rotationMode = mode;
    self->desc02()->chooseActiveAttachments(self);
}

// Sets the base attachment's key (creating it if needed) and sorts the object's attachments again.
void SetBaseAttachmentSortKey(PlacedObject* self, s32 key)
{
    EnsureBaseAttachment(self);
    self->baseAttachment->key = key;
    SortAttachments(self);
}

// Sets the aim attachment's orientation mode (creating it if needed; mode 3 is stored as 9) and
// lets the class choose its active attachments again.
void SetAimOrientationMode(PlacedObject* self, s32 mode)
{
    EnsureAimAttachment(self);
    if (mode == 3) mode = 9;
    self->aimAttachment->rotationMode = mode;
    self->desc02()->chooseActiveAttachments(self);
}

// Stores the aim attachment's range (creating the attachment if needed).
void SetAimRange(PlacedObject* self, f32 range)
{
    EnsureAimAttachment(self);
    self->aimAttachment->aimRange = range;
}

// Gives the aim attachment's range, 0 when the object has none.
void GetAimRange(PlacedObject* self, f32* out)
{
    f32 range = 0.0f;
    if (self->aimAttachment != 0) range = self->aimAttachment->aimRange;
    *out = range;
}

// Stores the aim attachment's yaw curve vector (creating the attachment if needed).
void SetAimYawCurve(PlacedObject* self, Vec4* src)
{
    EnsureAimAttachment(self);
    self->aimAttachment->yawCurve = *src;
}

// Gives the aim attachment's yaw curve vector, or zero when the object has none.
void GetAimYawCurve(PlacedObject* self, Quad16* out)
{
    Quad16* src = self->aimAttachment != 0 ? (Quad16*)&self->aimAttachment->yawCurve : &g_zeroQuad;
    *out = *src;
}

// Stores the aim attachment's yaw limits (creating the attachment if needed).
void SetAimYawLimits(PlacedObject* self, U64P* src)
{
    EnsureAimAttachment(self);
    self->aimAttachment->yawLimits = *src;
}

// Gives the aim attachment's yaw limits, or the default unit range when the object has none.
void GetAimYawLimits(PlacedObject* self, U64P* out)
{
    U64P* src = self->aimAttachment != 0 ? (U64P*)&self->aimAttachment->yawLimits : (U64P*)&g_unitRange;
    *out = *src;
}

// Stores the aim attachment's pitch curve vector (creating the attachment if needed).
void SetAimPitchCurve(PlacedObject* self, Vec4* src)
{
    EnsureAimAttachment(self);
    self->aimAttachment->pitchCurve = *src;
}

// Gives the aim attachment's pitch curve vector, or zero when the object has none.
void GetAimPitchCurve(PlacedObject* self, Quad16* out)
{
    Quad16* src = self->aimAttachment != 0 ? (Quad16*)&self->aimAttachment->pitchCurve : &g_zeroQuad;
    *out = *src;
}

// Stores the aim attachment's pitch limits (creating the attachment if needed).
void SetAimPitchLimits(PlacedObject* self, U64P* src)
{
    EnsureAimAttachment(self);
    self->aimAttachment->pitchLimits = *src;
}

// Gives the aim attachment's pitch limits, or the default unit range when the object has none.
void GetAimPitchLimits(PlacedObject* self, U64P* out)
{
    U64P* src = self->aimAttachment != 0 ? (U64P*)&self->aimAttachment->pitchLimits : (U64P*)&g_unitRange;
    *out = *src;
}

// Stores the aim attachment's near key (creating the attachment if needed).
void SetAimNearKey(PlacedObject* self, s32 key)
{
    EnsureAimAttachment(self);
    self->aimAttachment->nearKey = key;
}

// Gives the aim attachment's near key, 0 when the object has none.
void GetAimNearKey(PlacedObject* self, s32* out)
{
    s32 key = 0;
    if (self->aimAttachment != 0) key = self->aimAttachment->nearKey;
    *out = key;
}

// Stores the aim attachment's far key (creating the attachment if needed).
void SetAimFarKey(PlacedObject* self, s32 key)
{
    EnsureAimAttachment(self);
    self->aimAttachment->farKey = key;
}

// Gives the aim attachment's far key, 0 when the object has none.
void GetAimFarKey(PlacedObject* self, s32* out)
{
    s32 key = 0;
    if (self->aimAttachment != 0) {
        key = self->aimAttachment->farKey;
    }
    *out = key;
}

// Stores the id of the aim attachment's target (which PostLoadPlacedObject resolves).
void SetAimTargetId(PlacedObject* self, s32 id)
{
    EnsureAimAttachment(self);
    self->aimAttachment->targetId = id;
}

// Gives the id of the aim attachment's target, -1 when the object has none.
void GetAimTargetId(PlacedObject* self, s32* out)
{
    s32 id = -1;
    if (self->aimAttachment != 0) {
        id = self->aimAttachment->targetId;
    }
    *out = id;
}

// Makes target the aim attachment's target, with no offset.
void SetAimTarget(PlacedObject* self, void* target)
{
    AssignAimTarget(self->aimAttachment, target, (Vec4*)&g_zeroVector);
}

// Gives the object the aim attachment currently targets (resolved from its id), in *out.
void GetAimTarget(PlacedObject* self, void** out)
{
    *out = ResolveAimTarget(self->aimAttachment);
}

// Clears the aim attachment's hold flag.
void ClearAimHold(PlacedObject* self)
{
    self->aimAttachment->hold = 0;
}

// Sets the aim attachment's hold flag.
void SetAimHold(PlacedObject* self)
{
    self->aimAttachment->hold = 1;
}

// Creates the object's own tilt value attachment on first use (and inserts it in the attachment
// list), then sets its mode, tilt scale and sample time and lets the class choose its active
// attachments again.
void SetValueAttachment(PlacedObject* self, s32 rotationMode, f32 tiltScale, f32 sampleTime)
{
    if (self->ownValueAttachment == 0) {
        TiltValueAttachment* created = (TiltValueAttachment*)CreatePoseSource(self->world, self, (const AttachmentMethods*)g_aimPoseSourceBases);
        self->ownValueAttachment = created;
        InsertAttachment(self, created);
    }
    self->ownValueAttachment->rotationMode = rotationMode;
    self->ownValueAttachment->tiltScale = tiltScale;
    self->ownValueAttachment->sampleTime = sampleTime;
    self->desc02()->chooseActiveAttachments(self);
}

#define AIM_SPOT_ID 0x22A   // the id of a placed object's own aim spot (class CLASS_AIM_SPOT)

// The object's aim spot: the first of its children (unattached ones too) with the aim spot id, or
// a new aim spot with that id.
AimSpot* FindOrCreateAimSpot(PlacedObject* self)
{
    void* found = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_CHILDREN, AIM_SPOT_ID, self);
    if (found != 0) {
        return (AimSpot*)found;
    }
    return (AimSpot*)CreateTypedRecord(CLASS_AIM_SPOT, self->world, self, AIM_SPOT_ID, -1);
}

// Sets the attack mask of the object's aim spot (made if needed), unless mask is -1.
void SetAimSpotAttackMask(PlacedObject* self, s32 mask)
{
    AimSpot* spot = FindOrCreateAimSpot(self);
    if (mask != -1) {
        spot->attackMask = mask;
    }
}

// Sets the radius of the object's aim spot (made if needed).
void SetAimSpotRadius(void* self, f32 radius)
{
    FindOrCreateAimSpot((PlacedObject*)self)->radius = radius;
}

// Enables or disables the object's aim spot (made if needed).
void SetAimSpotEnabled(void* self, s32 enabled)
{
    AimSpot* spot = FindOrCreateAimSpot((PlacedObject*)self);
    spot->enabled = enabled;
}

// PlacedObjectElement::kind of the animators below.
#define ELEMENT_KIND_CROSSFADE 5
#define ELEMENT_KIND_SCROLL 6

// Sets the scroll scale of every scroll animator element of the object.
void SetElementsScrollScale(PlacedObject* self, f32 scaleU, f32 scaleV)
{
    for (s32 i = 0; i < self->elemCount; i++) {
        PlacedObjectElement* element = self->elems[i];
        if (element->kind == ELEMENT_KIND_SCROLL) SetScrollScale((ScrollAnimator*)element, scaleU, scaleV);
    }
}

// Sets the crossfade ratio of every crossfade animator element of the object and, recursively, of
// its placed-object children.
void SetCrossfadeRatioDeep(PlacedObject* self, f32 ratio)
{
    ListFrame frame;
    for (s32 i = 0; i < self->elemCount; i++) {
        PlacedObjectElement* element = self->elems[i];
        if (element->kind == ELEMENT_KIND_CROSSFADE) SetCrossfadeRatio((CrossfadeAnimator*)element, ratio);
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & 1) SetCrossfadeRatioDeep(child, ratio);
    }
}

// Gives the object a sound record with default parameters if it has none.
void EnsureSoundRecord(PlacedObject* self)
{
    if (self->soundRecord == 0) InitSoundParams(&self->soundRecord);
}

// Stores the sound id of the object's sound record (made if needed) without restarting the sound.
void SetSoundRecordId(PlacedObject* self, s32 soundId)
{
    EnsureSoundRecord(self);
    self->soundRecord->soundId = soundId;
}

// Stops the object's sound, changes the sound record's id and starts the sound again with the
// record's ranges, volume and pitch.
void RestartSoundWithId(PlacedObject* self, s32 soundId)
{
    EnsureSoundRecord(self);
    StopSoundRecord((PlayingSound*)self->soundRecord->sound, 0);
    self->soundRecord->soundId = soundId;
    SoundRecord* record = self->soundRecord;
    StartSoundEffect(record->soundId, (PlayingSound**)&record->sound, self, 0, record->outerRange, record->innerRange, record->baseVolume, record->pitch, record->startParam, (f32*)&record->b14, 0);
}

// Gives the sound's id, -1 when the object has no sound record.
void GetSoundRecordId(PlacedObject* self, s32* out)
{
    s32 soundId = -1;
    if (self->soundRecord != 0) soundId = self->soundRecord->soundId;
    *out = soundId;
}

// Stores the sound's outer range (sound record made if needed).
void SetSoundOuterRange(PlacedObject* self, f32 range)
{
    EnsureSoundRecord(self);
    self->soundRecord->outerRange = range;
}

// Gives the sound's outer range, 3000 when the object has no sound record.
void GetSoundOuterRange(PlacedObject* self, f32* out)
{
    SoundRecord* record = self->soundRecord;
    f32 range = 3000.0f;
    if (record != 0) range = record->outerRange;
    *out = range;
}

// Stores the sound's inner range (sound record made if needed).
void SetSoundInnerRange(PlacedObject* self, f32 range)
{
    EnsureSoundRecord(self);
    self->soundRecord->innerRange = range;
}

// Stores the pair of values at 0x14 of the object's sound record (made if needed).
void SetSoundRecordPair(PlacedObject* self, U64P* pair)
{
    EnsureSoundRecord(self);
    self->soundRecord->b14 = *pair;
}

// Gives the sound's inner range, 300 when the object has no sound record.
void GetSoundInnerRange(PlacedObject* self, f32* out)
{
    SoundRecord* record = self->soundRecord;
    f32 range = 300.0f;
    if (record != 0) range = record->innerRange;
    *out = range;
}

// Stores the sound's base volume (sound record made if needed).
void SetSoundRecordScale(PlacedObject* self, f32 volume)
{
    EnsureSoundRecord(self);
    self->soundRecord->baseVolume = volume;
}

// Stores the sound's start parameter (sound record made if needed).
void SetSoundStartParam(PlacedObject* self, f32 value)
{
    EnsureSoundRecord(self);
    self->soundRecord->startParam = value;
}

// Gives the sound's start parameter, 0 when the object has no sound record.
void GetSoundStartParam(PlacedObject* self, f32* out)
{
    f32 value = 0.0f;
    if (self->soundRecord != 0) {
        value = self->soundRecord->startParam;
    }
    *out = value;
}

// Changes the volume of the object's sound while it is playing.
void SetPlayingSoundVolume(PlacedObject* self, f32 volume)
{
    SoundRecord* record = self->soundRecord;
    if (record != 0) {
        void* sound = record->sound;
        if (sound != 0) {
            SetSoundRecordVolume((PlayingSound*)sound, volume);
        }
    }
}

// Gives the sound's base volume, 1 when the object has no sound record.
void GetSoundRecordScale(PlacedObject* self, f32* out)
{
    f32 volume = 1.0f;
    if (self->soundRecord != 0) {
        volume = self->soundRecord->baseVolume;
    }
    *out = volume;
}

// Stores the sound's start pitch (sound record made if needed).
void SetSoundStartPitch(PlacedObject* self, f32 pitch)
{
    EnsureSoundRecord(self);
    self->soundRecord->pitch = pitch;
}

// Changes the pitch of the object's sound while it is playing.
void SetPlayingSoundPitch(PlacedObject* self, f32 pitch)
{
    SoundRecord* record = self->soundRecord;
    if (record != 0) {
        if (record->sound != 0) SetSoundRecordPitch((PlayingSound*)record->sound, pitch);
    }
}

// Gives the sound's start pitch, 0 when the object has no sound record.
void GetSoundStartPitch(PlacedObject* self, f32* out)
{
    f32 pitch = 0.0f;
    if (self->soundRecord != 0) {
        pitch = self->soundRecord->pitch;
    }
    *out = pitch;
}

// Gives the pair at 0x14 of the sound record, or (-1, -1) when the object has none.
void GetSoundRecordPair(PlacedObject* self, U64P* out)
{
    SoundRecord* record = self->soundRecord;
    if (record != 0) {
        *out = record->b14;
    } else {
        f32* pair = (f32*)out;
        pair[0] = -1.0f;
        pair[1] = -1.0f;
    }
}

// Sets the object's sound record (sound id, outer and inner range, base volume and the pair at
// 0x14), stops any sound that is playing and starts it again with the new values.
void StartSoundWithParams(PlacedObject* self, s32 soundId, U64P* pair, f32 outerRange, f32 innerRange, f32 volume)
{
    EnsureSoundRecord(self);
    self->soundRecord->soundId = soundId;
    self->soundRecord->outerRange = outerRange;
    self->soundRecord->innerRange = innerRange;
    self->soundRecord->baseVolume = volume;
    self->soundRecord->b14 = *pair;
    StopSoundRecord((PlayingSound*)self->soundRecord->sound, 0);
    SoundRecord* record = self->soundRecord;
    StartSoundEffect(record->soundId, (PlayingSound**)&record->sound, self, 0, record->outerRange, record->innerRange, record->baseVolume, record->pitch, record->startParam, (f32*)&record->b14, 0);
}

// Stops the object's sound if it has a sound record.
void StopPlayingSound(PlacedObject* self)
{
    SoundRecord* record = self->soundRecord;
    if (record != 0) StopSoundRecord((PlayingSound*)record->sound, 0);
}

// Gives the object a colour record, copied from the default record with no preset, if it has none.
void EnsureColorRecord(void* object)
{
    PlacedObject* self = (PlacedObject*)object;
    if (!self->colorRecord) {
        self->colorRecord = (ColorRecord*)AllocateFrontMemory(sizeof(ColorRecord));
        *self->colorRecord = g_defaultColorRecord[0];
        self->colorRecord->preset = -1;
    }
}

// Sets the colour record's preset (record made if needed) and, unless it is -1, loads the record
// from that preset.
void SetColorPreset(PlacedObject* self, s32 preset)
{
    EnsureColorRecord(self);
    self->colorRecord->preset = preset;
    ColorRecord* record = self->colorRecord;
    s32 index = record->preset;
    if (index != -1) *record = g_colorPresets[index];
}

// Gives the colour record's preset, -1 when the object has no record.
void GetColorPreset(PlacedObject* self, s32* out) { *out = self->colorRecord ? *(s32*)self->colorRecord : -1; }

// Stores the colour record's first colour (made if needed).
void SetColorRecordFirstColor(PlacedObject* self, Quad16* input)
{
    EnsureColorRecord(self);
    *(Quad16*)&self->colorRecord->firstColor = *input;
}

// Gives the colour record's first colour (zero when the object has no record).
void GetColorRecordFirstColor(PlacedObject* self, Quad16* out)
{
    u8* color = self->colorRecord ? (u8*)&self->colorRecord->firstColor : (u8*)&g_zeroVector;
    *out = *(Quad16*)color;
}

// Stores the colour record's second colour (made if needed).
void SetColorRecordSecondColor(PlacedObject* self, Quad16* input)
{
    EnsureColorRecord(self);
    *(Quad16*)&self->colorRecord->secondColor = *input;
}

// Gives the colour record's second colour (zero when the object has no record).
void GetColorRecordSecondColor(PlacedObject* self, Quad16* out)
{
    u8* color = self->colorRecord ? (u8*)&self->colorRecord->secondColor : (u8*)&g_zeroVector;
    *out = *(Quad16*)color;
}

// Stores the colour record's factor (made if needed).
void SetColorRecordFactor(PlacedObject* self, f32 value)
{
    EnsureColorRecord(self);
    self->colorRecord->factor = value;
}

// Gives the colour record's factor, 0 when the object has no record.
void GetColorRecordFactor(PlacedObject* self, f32* out)
{
    f32 factor = 0.0f;
    ColorRecord* record = self->colorRecord;
    if (record != 0) factor = record->factor;
    *out = factor;
}

// The script properties of an object's event-flag bytes (PlacedObject::eventFlagsByAttack, by
// AttackEventSlot). This one sets the three the player's attached hitboxes use: the cane's, Dive's
// and the jump attack's.
void SetMeleeEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = flags;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = flags;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = flags;
}

// The melee slots' flags, as the cane's byte holds them.
void GetMeleeEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
}

// Sets the cane's event-flag byte.
void SetCaneEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = flags;
}

// The cane's event-flag byte.
void GetCaneEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
}

// Sets Dive's event-flag byte.
void SetDiveEventFlags(PlacedObject* self, u8 flags) { self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = flags; }

// Dive's event-flag byte.
void GetDiveEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE];
}

// Sets the jump attack's event-flag byte.
void SetJumpAttackEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = flags;
}

// The jump attack's event-flag byte.
void GetJumpAttackEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK];
}

// Sets the projectiles' event-flag byte.
void SetProjectileEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = flags;
}

// The projectiles' event-flag byte.
void GetProjectileEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE];
}

// Sets the event-flag byte of Dive Collection's landing.
void SetDiveLandingEventFlags(PlacedObject* self, u8 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING] = flags;
}

// The event-flag byte of Dive Collection's landing.
void GetDiveLandingEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING];
}

// Slot 45 of class 0x02: takes an event that has any flags.
s32 HasObjectEventFlags(PlacedObject* self, ObjectEvent* event)
{
    return event->eventFlags != 0;
}

// Selects the baked per-key value row whose key equals key (-1 switches the values off) on the
// object's keyed-value attachment, creating and inserting that attachment on first use.
void SelectValueEntryByKey(PlacedObject* self, s32 key)
{
    s32 callVt = 0;
    s32 i;
    OwnerPointerAttachment* st;

    // -1 switches the values off; a key found drives them from its row, through a pose source
    // made on first use
    if (key == -1) {
        st = self->keyedValueAttachment;
        if (st != 0) {
            callVt = SetMode3::Of(st, -1);
        }
    } else {
        for (i = 0; i < self->keyedValueCount; i++) {
            if (((KeyedValues*)self->keyedValues)[i].key == key) {
                break;
            }
        }
        if (i < self->keyedValueCount) {
            if (self->keyedValueAttachment == 0) {
                self->keyedValueAttachment = (OwnerPointerAttachment*)CreatePoseSource(self->world, self, (const AttachmentMethods*)(((u8*)g_linkedPoseSourceMethods)));
                InsertAttachment(self, self->keyedValueAttachment);
            }
            callVt = SetMode3::Of(self->keyedValueAttachment, 3);
            self->keyedValueAttachment->count = &self->valueCount;
            self->keyedValueAttachment->values = ((KeyedValues*)self->keyedValues)[i].values;
        }
    }
    if (callVt != 0) {
        self->desc02()->chooseActiveAttachments(self);
    }
}

// Sets or clears flag bit 36 (tracked by the camera) and, if the object is attached, adds it to or
// removes it from the camera's object list. Does nothing when the flag already has the requested
// value.
void SetObjectCameraTracked(PlacedObject* self, s32 flag)
{
    u64 wanted = flag != 0;
    u64 untracked = ((self->flags >> PLACED_FLAG_CAMERA_BIT) ^ 1) & 1;
    if (wanted != untracked) {
        return;
    }
    u64 trackedBit = (u64)(flag & 1) << PLACED_FLAG_CAMERA_BIT;
    self->flags = (self->flags & ~((u64)1 << PLACED_FLAG_CAMERA_BIT)) | trackedBit;
    if (IsObjectAttached(self) == 0) {
        return;
    }
    if (flag != 0) {
        AddCameraObject(g_camera, self);
    } else {
        RemoveCameraObject(g_camera, self);
    }
}

// Sets the frame-step clock flag; on an attached root object it is taken off the tree and put back
// on around the change (methods 3 and 2).
void SetPlacedObjectFrameStepClock(PlacedObject* self, s32 flag)
{
    // Nothing to do when the flag already has the requested value
    if ((0 < (u32)flag) != (self->frameStepClock == 0)) {
        return;
    }
    if (IsObjectAttached(self) != 0 && self->parent == 0) {
        self->desc->removeFromParent(self);
        self->frameStepClock = flag;
        self->desc->addToParent(self);
    } else {
        self->frameStepClock = flag;
    }
}

// Sets or clears flag bit 32 of the object.
void SetPlacedObjectSpecialFlag(PlacedObject* self, s32 on)
{
    if (on != 0) {
        self->flags |= (u64)1 << PLACED_FLAG_SPECIAL_BIT;
    } else {
        self->flags &= ~((u64)1 << PLACED_FLAG_SPECIAL_BIT);
    }
}

// Gives flag bit 32 of the object as 0 or 1.
void GetPlacedObjectSpecialFlag(PlacedObject* self, s32* out)
{
    if ((self->flags & ((u64)1 << PLACED_FLAG_SPECIAL_BIT)) != 0) {
        *out = 1;
    } else {
        *out = 0;
    }
}

// Sets the two objects the follow record follows, one for position and one for rotation (0xC flags;
// the parent when one equals it), allocating the record if needed. The object's local pose is then
// recomputed in the new frames, keeping its world pose.
void SetFollowObjects(PlacedObject* self, void* positionTarget, void* rotationTarget)
{
    void* parent = self->parent;
    if (positionTarget == parent || rotationTarget == parent || positionTarget == rotationTarget) {
        if (positionTarget != 0 || rotationTarget != 0) {
            if (self->linkRecord == 0) {
                self->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(0xC0);
            }
        }
        // Retail stores both targets in the same field and, for a target that is the parent, keeps
        // only that bit (& rather than & ~): written as it does it.
        LinkRecord* record = self->linkRecord;
        if (positionTarget != self->parent) {
            record->followed = (BaseObject*)positionTarget;
            record->flags = record->flags | LINK_FOLLOW_POSITION;
        } else {
            record->flags = record->flags & LINK_FOLLOW_POSITION;
        }
        if (rotationTarget != self->parent) {
            record->followed = (BaseObject*)rotationTarget;
            record->flags = record->flags | LINK_FOLLOW_ROTATION;
        } else {
            record->flags = record->flags & LINK_FOLLOW_ROTATION;
        }
        TransformPointBetweenFrames(0, (PlacedObject*)positionTarget, &self->worldPos, &self->pos);
        TransformRotationBetweenFrames(0, (PlacedObject*)rotationTarget, &self->worldRot, &self->rot);
    }
}

LINKER_REMNANT(func_0012B6A0);

// Initialises an object that checksums the game's code: the range from 0x100018 to the end, an
// initial CRC of 0xFFFFFFFF and the 256-entry CRC-32 table for the polynomial 0xEDB88320.
#define CODE_CHECKSUM_START 0x100018     // the first address checksummed
#define CRC32_POLYNOMIAL 0xEDB88320       // the reflected CRC-32 polynomial
#define CODE_CHECKSUM_WORDS_PER_FRAME 64

void InitCodeChecksum(CodeChecksum* self)
{
    u32 crc;
    InitPlacedObject(self);
    self->start = CODE_CHECKSUM_START;
    self->end = g_codeChecksumEnd;
    self->crc = 0xFFFFFFFF;
    // The table entry of each byte value: its CRC after eight shifts
    for (s32 byte = 0; byte < 256; byte++) {
        crc = (u32)byte;
        s32 bitsLeft = 7;
        do {
            if (crc & 1) {
                crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        } while (--bitsLeft >= 0);
        self->table[byte] = crc;
    }
}

// Per-frame step of a CRC-32 over a block of memory, table driven: 64 words per call, until none
// remain. If the final CRC is non-zero it sets a mismatch flag and sends script event 2.
void UpdateCodeChecksum(CodeChecksum* self, f32 dt)
{
    if (self->remaining != 0) {
        s32 bytesLeft = self->remaining;
        u32* cursor = self->cursor;
        u32 crc = self->crc;
        // a byte pointer with the offsets scaled by hand: indexing the u32 table changes the code
        u8* table = (u8*)self->table;
        s32 words = 0;
        // 64 words a frame, a byte at a time (low byte first) through the table
        if (bytesLeft > 0) {
            do {
                u32 word = *cursor;
                words++;
                bytesLeft -= 4;
                crc = *(u32*)(table + (((crc ^ word) & 0xFF) << 2)) ^ (crc >> 8);
                crc = *(u32*)(table + (((crc ^ (word >> 8)) & 0xFF) << 2)) ^ (crc >> 8);
                crc = *(u32*)(table + (((crc ^ (word >> 16)) & 0xFF) << 2)) ^ (crc >> 8);
                crc = *(u32*)(table + (((crc ^ (word >> 24)) & 0xFF) << 2)) ^ (crc >> 8);
                cursor++;
                if (words >= CODE_CHECKSUM_WORDS_PER_FRAME) break;
            } while (bytesLeft > 0);
        }
        self->cursor = cursor;
        self->crc = crc;
        self->remaining = bytesLeft;
        // Done: a CRC other than 0 means the code was changed
        if (bytesLeft == 0 && crc != 0) {
            g_checksumMismatch[0] = 1;
            TriggerScriptEvent(self, 2, 0, 0);
        }
    }
}

// Empty: the module has no set-up of its own.
void InitPlacedObjectModule(void) {}

// Initialises an animation: the link offset of its player list (0x3C, AnimationPlayer::animNext)
// and its kinematic value at 1 (velocity and acceleration 0), limits 0 and 1 and output 1.
void InitAnimation(Animation* self)
{
    InitObject(self);
    SetListLinkOffset((ObjectList*)&self->players, 0x3C);
    MotionState* kin = &self->kin;
    kin->pos = 1.0f;
    kin->vel = 0.0f;
    kin->acc = 0.0f;
    self->lo = 0.0f;
    self->hi = 1.0f;
    self->out = 1.0f;
}

// Reads an animation from the stream: id, length (16-bit, 1/60 s ticks), the target ids, then each
// track's target and flag bits that say which position, rotation, scale and weight curves it has.
// Each curve is created by its type byte and reads its own keys.
void LoadAnimation(Animation* self, BufferedStream* stream)
{
    s32 k;
    AnimationTrack* lastTrack = 0;
    AnimationTrack* track;
    PositionCurve* positionCurve;
    RotationCurve* rotationCurve;
    ScaleCurve* scaleCurve;
    WeightCurve* weightCurve;
    s32 i;
    s32 j;
    s32 value;
    s32 flags;

    // The id, the length and the target ids
    value = ReadBufferedS16(stream);
    self->id = value;
    value = ReadBufferedS16(stream);
    self->length = (f32)value * ANIMATION_SECONDS_PER_TICK;
    value = ReadBufferedU16(stream);
    self->targetCount = value;
    self->targets = (s32*)AllocateFrontMemory(value * sizeof(s32));
    for (k = 0; k < self->targetCount; k++) {
        self->targets[k] = ReadBufferedS16(stream);
    }
    // Each track: its target and the curves its flags say it has, each made by its type and
    // reading its own keys
    value = ReadBufferedS8(stream);
    self->trackCount = value;
    self->tracks = (AnimationTrack*)AllocateZeroedFrontMemory(value * sizeof(AnimationTrack));
    for (i = 0; i < self->trackCount; i++) {
        track = &self->tracks[i];
        track->target = ReadBufferedS16(stream);
        flags = ReadBufferedS8(stream);
        if (flags & TRACK_STREAM_POSITION) {
            positionCurve = CreatePositionCurve(ReadBufferedS8(stream));
            track->pos = positionCurve;
            if (positionCurve->vt->read) positionCurve->vt->read(positionCurve, stream);
        }
        if (flags & TRACK_STREAM_ROTATION) {
            rotationCurve = CreateRotationCurve(ReadBufferedS8(stream));
            track->rot = rotationCurve;
            if (rotationCurve->vt->read) rotationCurve->vt->read(rotationCurve, stream);
        }
        if (flags & TRACK_STREAM_SCALE) {
            scaleCurve = CreateScaleCurve(ReadBufferedS8(stream));
            track->scale = scaleCurve;
            if (scaleCurve->vt->read) scaleCurve->vt->read(scaleCurve, stream);
        }
        if (flags & TRACK_STREAM_WEIGHT) {
            weightCurve = CreateWeightCurve(ReadBufferedS8(stream));
            track->weight = weightCurve;
            if (weightCurve->vt->read) weightCurve->vt->read(weightCurve, stream);
        }
        if (flags & TRACK_STREAM_MORPHS) {
            // One weight curve per morph channel; type -1 leaves the channel without one
            track->morphCount = ReadBufferedU8(stream);
            track->morph = (WeightCurve**)AllocateZeroedFrontMemory(track->morphCount * sizeof(WeightCurve*));
            for (j = 0; j < track->morphCount; j++) {
                value = ReadBufferedS8(stream);
                if (value != -1) {
                    track->morph[j] = CreateWeightCurve(value);
                    weightCurve = track->morph[j];
                    if (weightCurve->vt->read) weightCurve->vt->read(weightCurve, stream);
                }
            }
        }
        // The track flagged to go last
        lastTrack = (flags & TRACK_STREAM_MOVE_TO_END) ? track : lastTrack;
    }
    if (lastTrack != 0) MoveAnimationTrackToEnd(self, lastTrack);
    // The start, timed and end events, then the property records
    ReadAnimationEvents(self, stream, 0, &self->startCount, &self->startList);
    ReadAnimationEvents(self, stream, 1, &self->timedCount, &self->timedList);
    ReadAnimationEvents(self, stream, 0, &self->endCount, &self->endList);
    ReadPropertyRecords(self, stream);
}

// Reads an animation's event list from the stream: a count, then per event a kind byte, a time
// (16-bit, 1/60 s ticks, when the list is timed) and a kind-specific payload. A sound event joins
// its id to the nearest earlier sound event at the same time, whose SoundChoice then holds several.
void ReadAnimationEvents(void* animation, BufferedStream* stream, s32 timed, s32* count, AnimEvent** out)
{
    AnimEvent* event;
    s32 i;
    s32 merged;
    *count = ReadBufferedS8(stream);
    *out = (AnimEvent*)AllocateZeroedFrontMemory(*count * 16);
    for (i = 0; i < *count; i++) {
        event = &(*out)[i];
        // Each event: its kind, its time when the list is timed, and its kind's payload
        event->kind = ReadBufferedS8(stream);
        if (timed) event->time.f = (f32)ReadBufferedS16(stream) * ANIMATION_SECONDS_PER_TICK;
        switch (event->kind) {
        case ANIM_EVENT_OPEN_KEY_RECORD:
        case ANIM_EVENT_QUEUE_MOVIE:
            ReadOptionalBufferedBlock(stream, (u8**)&event->firstArg.i);
            break;
        case ANIM_EVENT_PLAY_SOUND: {
            SoundChoice choice;
            SoundChoice* joined;
            s32 j;
            s32 previous;
            AnimEvent* earlier;
            merged = 0;
            // A sound: its id joins the nearest earlier sound event at the same time and this
            // event is dropped (dropped too, without its id, when that one already holds six)
            choice.ids[0] = ReadBufferedS16(stream);
            choice.target = ReadBufferedS16(stream);
            choice.nearRange = ReadBufferedS32(stream);
            choice.farRange = ReadBufferedS32(stream);
            choice.baseVolume = ReadBufferedFloat(stream);
            choice.pitch = ReadBufferedFloat(stream);
            choice.startParam = ReadBufferedFloat(stream);
            choice.count = 1;
            choice.cur = 0;
            // The search for that earlier event, written with retail's jumps: the loops that say it
            // plainly change the register allocation and the block order.
            previous = i - 1;
            do {
                j = previous;
                goto test;
            join:
                joined->ids[joined->count++] = choice.ids[0];
                goto done;
            } while (0);
        test:
            earlier = &(*out)[j];
            if (earlier->time.f != event->time.f) goto done;
            if (j < 0) goto done;
            if (earlier->kind != ANIM_EVENT_PLAY_SOUND) {
                j--;
                goto test;
            }
            *count = *count - 1;
            i = previous;
            merged = 1;
            joined = (SoundChoice*)earlier->firstArg.i;
            if (joined->count < 6) goto join;
        done:
            if (!merged) {
                event->firstArg.i = (s32)AllocateFrontMemory(0x28);
                *(SoundChoice*)event->firstArg.i = choice;
            }
            break;
        }
        case ANIM_EVENT_SET_TIME_AND_SPEED:
        case ANIM_EVENT_SET_TIME_AND_SPEED_2:
            event->firstArg.f = (f32)ReadBufferedS16(stream) * ANIMATION_SECONDS_PER_TICK;
            event->secondArg.f = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_SCRIPTED_ON:
        case ANIM_EVENT_SCRIPTED_OFF:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedU8(stream);
            break;
        case ANIM_EVENT_SET_COLLIDER_ANCHORS:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.h.lo = ReadBufferedS8(stream);
            event->secondArg.h.hi = ReadBufferedS8(stream);
            break;
        // The payloads below are reached through the event at each store, as retail reloads them
        // after every read call
        case ANIM_EVENT_DRIVE_POSITION:
        case ANIM_EVENT_DRIVE_ROTATION:
            event->firstArg.i = (s32)AllocateZeroedFrontMemory(0xC);
            ((EventAttachmentDrive*)event->firstArg.i)->owner = ReadBufferedS16(stream);
            ((EventAttachmentDrive*)event->firstArg.i)->f4 = ReadBufferedFloat(stream);
            ((EventAttachmentDrive*)event->firstArg.i)->f8 = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_SCREEN_FADE:
        case ANIM_EVENT_FADE_SKIP:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->secondArg.i = (s32)AllocateZeroedFrontMemory(0x14);
            // A level load: the fade request to the arrival key, with its 32 bytes of text
            ((FadeRequest*)event->secondArg.i)->kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            ((FadeRequest*)event->secondArg.i)->arrivalKeyA = ReadBufferedS16(stream);
            ((FadeRequest*)event->secondArg.i)->arrivalKeyB = -1;
            ((FadeRequest*)event->secondArg.i)->flags = 0;
            ((FadeRequest*)event->secondArg.i)->text = (u8*)AllocateZeroedFrontMemory(0x20);
            ReadBufferedStreamBytes(stream, 0x20, ((FadeRequest*)event->secondArg.i)->text);
            break;
        case ANIM_EVENT_LEVEL_EXIT:
            event->firstArg.i = ReadBufferedU8(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_START_ANIMATION:
            event->firstArg.i = (s32)AllocateZeroedFrontMemory(0x10);
            ((EventObjectPair*)event->firstArg.i)->animationId = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->targetId = ReadBufferedS16(stream);
            F32(((EventObjectPair*)event->firstArg.i)->f8) = ReadBufferedFloat(stream);
            ((EventObjectPair*)event->firstArg.i)->fC = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_PAD_RECORD_PATTERN:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->firstArg.h.hi = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_CHOOSE_STEP_STATE:
        case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
        case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER:
        case ANIM_EVENT_FREEZE_ATTACHMENT:
        case ANIM_EVENT_RELEASE_ATTACHMENT:
        case ANIM_EVENT_UNDRIVE_POSITION:
        case ANIM_EVENT_UNDRIVE_ROTATION:
        case ANIM_EVENT_SCALE_ON:
        case ANIM_EVENT_SCALE_OFF:
        case ANIM_EVENT_MORPHS_ON:
        case ANIM_EVENT_MORPHS_OFF:
        case ANIM_EVENT_APPLY_TRACK_POSITION:
        case ANIM_EVENT_APPLY_TRACK_ROTATION:
        case ANIM_EVENT_MARKER:
        case ANIM_EVENT_OBJECT_CALLBACK:
        case ANIM_EVENT_BIND_ENTRY_QUEUE:
            event->firstArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_SCRIPT_EVENT:
            event->firstArg.i = ReadBufferedU16(stream);
            break;
        case ANIM_EVENT_NOTIFY_OBJECT:
        case ANIM_EVENT_SELECT_VALUE_ENTRY:
        case ANIM_EVENT_DESTROY_STATE_WALKER:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_SEND_REQUEST:
            event->firstArg.i = (s32)AllocateZeroedFrontMemory(0x10);
            ((EventObjectPair*)event->firstArg.i)->animationId = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->targetId = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->f8 = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->fC = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_SHOW_OBJECT:
        case ANIM_EVENT_HIDE_OBJECT:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.f = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_CREATE_STATE_WALKER:
        case ANIM_EVENT_RESIZE_CAPTIONS:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->firstArg.h.hi = ReadBufferedS16(stream);
            event->secondArg.h.lo = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_POST_CAPTION:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->firstArg.h.hi = ReadBufferedS16(stream);
            ReadBufferedString(stream, (u8**)&event->secondArg.i);
            break;
        case ANIM_EVENT_SET_SPEED:
        case ANIM_EVENT_START_TIMER:
        case ANIM_EVENT_SET_WORLD_VALUE:
        case ANIM_EVENT_SET_WORLD_VALUE_TARGET:
            event->firstArg.f = ReadBufferedFloat(stream);
            break;
        }
    }
}

// Copy method of an animation: copies the object data.
void CopyAnimation(Animation* self, Animation* src)
{
    CopyObjectData(self, src);
}

// Starts the object, then computes its output as position + t*(velocity + t*acceleration) at the
// level's assist level, clamped to its low and high limits; when enabled, queues StartLinkedObjectAnimation
// for it.
void StartClampedKinematicValue(Animation* self)
{
    StartObject(self);
    MotionState* kin = &self->kin;
    f32 assist = g_currentLevel->assistLevel;
    f32 value = kin->pos + assist * (kin->vel + assist * kin->acc);
    f32 lo = self->lo;
    f32 hi = self->hi;
    if (value < lo) {
        value = lo;
    } else if (hi < value) {
        value = hi;
    }
    self->out = value;
    if (self->enabled) {
        AppendQueuedCallOnce(self->world, (void*)StartLinkedObjectAnimation, self, 0, 0);
    }
}

// Finds the object the animation names (an object with its id in class 4 or, failing that, 0x104)
// and starts a player of the animation for it, without preset targets.
void StartLinkedObjectAnimation(Animation* self)
{
    s32 newPlayer[4];
    BaseObject* object;
    if (self->id != -1) {
        object = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->id, self);
        if (object == 0) {
            object = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->id, self);
        }
    } else {
        object = 0;
    }
    CreateAnimationPlayerWithoutPresetTargets(self, object, 0.0f, 1.0f, 0, (AnimationPlayer**)newPlayer);
}

// CreateAnimationPlayer's flags.
#define ANIMATION_PLAYER_FOLLOW_CURVES 1  // the track attachments take mode 3 instead of choosing theirs
#define ANIMATION_PLAYER_SEEK_EVENTS 2    // run the timed events up to startTime (RunSeekAnimationEvents)
#define ANIMATION_PLAYER_SETTLE_POSES 4   // ApplyListedPoseSources's flag
#define ANIMATION_PLAYER_MAX_ROOTS 32     // the roots array's room

// Makes a player for the animation starting at startTime with the given speed, and links it into
// the animation's list and the world's (listed or unlisted) player list. Each target of its tracks
// is then resolved to an object, from the explicit key/object bindings first, otherwise by
// searching the world by id. Runs the start events and sends script event 9 with the player.
void CreateAnimationPlayer(Animation* self, BaseObject* object, s32 bindingCount, TargetBinding* bindings, s32 flags, AnimationPlayer** out, f32 startTime, f32 speed)
{
    s32 stopRequested;
    AnimationPlayer* player;
    AnimationPlayer** heldPlayer;
    World* world = self->world;
    player = NewAnimationPlayer(world);
    if (out != 0) *out = player;
    player->time = startTime;
    player->anim = self;
    player->object = object;
    player->speedScale = self->speedScale;
    SetAnimationPlayerSpeed(player, speed);
    AppendToList((ObjectList*)self->players, player);
    if (self->listedInWorld != 0) {
        AppendToList(&world->listedAnimationPlayers, player);
    } else {
        AppendToList(&world->animationPlayers, player);
    }
    // The objects the animation targets, looked up around object (or the animation)
    PushBackMemoryMark();
    BaseObject* scope;
    if (object == 0) scope = self; else scope = object;
    PlacedObject** targetObjects = (PlacedObject**)AllocateBackMemory(self->targetCount * sizeof(PlacedObject*));
    s32 i;
    for (i = 0; i < self->targetCount; i++) {
        targetObjects[i] = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, self->targets[i], scope);
    }
    // Each track (and the moved one): its target object, from the preset bindings, by id around scope,
    // under each targeted object, or anywhere
    s32 count = self->trackCount + (self->movedTrack != 0);
    for (s32 k = 0; k < count; k++) {
        AnimationTrack* track = &self->tracks[k];
        s32 key = track->target;
        PlacedObject* target;
        s32 j;
        for (j = 0; j < bindingCount; j++) {
            if (key == bindings[j].key) {
                target = (PlacedObject*)bindings[j].object;
                goto found;
            }
        }
        target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, key, scope);
        if (target == 0) {
            for (i = 0; i < self->targetCount; i++) {
                target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_GROUP, key, targetObjects[i]);
                if (target != 0) break;
            }
            if (target == 0) {
                target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, key, scope);
                if (target == 0) continue;
            }
        }
    found:  // a preset binding jumps here; the plain if/else form changes the code
        // A track attachment drives the target: position and rotation by the track's curves (mode
        // 3 with flag 1), scale and morphs when it has them; the moved track only for those two
        TrackAttachmentBits* follower = (TrackAttachmentBits*)CreateTrackAttachment(target);
        follower->index = k;
        follower->player = player;
        follower->key = self->key;
        if (k >= self->trackCount) {
            if (track->scale == 0 && track->morph == 0) {
                PushFreeSlot((FreeListPool*)&self->world->attachmentPool, (Attachment*)follower);
                continue;
            }
        } else {
            if (flags & ANIMATION_PLAYER_FOLLOW_CURVES) {
                follower->mode0 = follower->mode1 = 3;
            } else {
                ChoosePoseSourceModes((Attachment*)follower);
            }
            if (track->pos == 0) follower->mode0 = -1;
            if (track->rot == 0 && track->weight == 0) follower->mode1 = -1;
        }
        if (track->scale != 0) follower->mode2 = 2;
        if (track->morph != 0) follower->mode3 = 2;
        AppendToList((ObjectList*)&player->followers, follower);
        InsertAttachment(target, (Attachment*)follower);
        // Each target's root once in the player's roots (bit 46 marks those taken)
        PlacedObject* root = target->root;
        if (root == 0) {
            root = target;
            while (root->parent != 0) root = (PlacedObject*)root->parent;
        }
        if (!(root->flags & PLACED_FLAG_ROOT_TAKEN)) {
            if ((u32)player->rootCount < ANIMATION_PLAYER_MAX_ROOTS) {
                root->flags |= PLACED_FLAG_ROOT_TAKEN;
                ((PlacedObject**)player->roots)[player->rootCount++] = root;
            }
        }
    }
    PopBackMemoryMark();
    // Clear the marks, group the roots, run the start events and set the event cursor
    for (s32 j = 0; j < player->rootCount; j++) {
        ((PlacedObject**)player->roots)[j]->flags &= ~PLACED_FLAG_ROOT_TAKEN;
    }
    RegisterObjectGroup(world, (FoundList*)player->rootGroup);
    if (self->padSelect != 0) SetAnimationPlayerPadSelect(player, 1);
    stopRequested = 0;
    for (s32 e = 0; e < self->startCount; e++) {
        RunAnimationEvent(player, &self->startList[e], &stopRequested);
    }
    ApplyListedPoseSources(player, flags & ANIMATION_PLAYER_SETTLE_POSES);
    if (flags & ANIMATION_PLAYER_SEEK_EVENTS) {
        RunSeekAnimationEvents(player, self, &stopRequested);
    } else {
        SeekAnimationEventCursor(player);
    }
    heldPlayer = &player;
    TriggerScriptEvent(self, 9, 1, &heldPlayer);  // script event 9: a player started
}

// CreateAnimationPlayer with no preset target lists (0, 0).
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void CreateAnimationPlayerWithoutPresetTargets(Animation* self, BaseObject* alt, f32 startTime, f32 speed, s32 flags, AnimationPlayer** out)
{
    CreateAnimationPlayer(self, alt, 0, 0, flags, out, startTime, speed);
}

// CreateAnimationPlayer with no preset targets, giving the new player back instead of through a
// pointer.
AnimationPlayer* CreateAnimationPlayerReturned(Animation* self, BaseObject* owner, f32 startTime, f32 speed, s32 flags)
{
    AnimationPlayer* player;
    CreateAnimationPlayer(self, owner, 0, 0, flags, &player, startTime, speed);
    return player;
}

// The player of the animation's list whose object is key; 0 when none.
AnimationPlayer* FindAnimationPlayerByScope(Animation* self, BaseObject* key)
{
    ListFrame frame;  // unused: it gives the 16-byte stack frame retail sets up
    AnimationPlayer* node = *(AnimationPlayer**)self->players;
    if (node != 0) {
        do {
            if (node->object == key) {
                return node;
            }
            node = node->animNext;
        } while (node != 0);
    }
    return 0;
}

// Finds the animation's player for key (or makes one, without preset targets) and seeks it to the
// given positions; the player goes to *out when out is set.
void FindOrCreateAnimationPlayerAndSeek(void* self, BaseObject* key, s32 seekMode, s32 flags, void** out, f32 time, f32 speed)
{
    void* found;
    void** player = out ? out : &found;
    found = FindAnimationPlayerByScope((Animation*)self, key);
    if (found) {
        *player = found;
    } else {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)self, key, 0.0f, 1.0f, flags, (AnimationPlayer**)player);
    }
    SeekAnimationPlayer((AnimationPlayer*)*player, seekMode, time, speed);
}

// FindOrCreateAnimationPlayerAndSeek giving the player back.
void* FindOrCreateSeekedAnimationPlayer(void* self, BaseObject* key, s32 seekMode, s32 flags, f32 time, f32 speed)
{
    void* player;
    FindOrCreateAnimationPlayerAndSeek(self, key, seekMode, flags, &player, time, speed);
    return player;
}

// Stops and clears *out's player and, if anim is non-null, creates a new player for it without
// preset targets.
void ReplaceAnimationPlayer(Animation* anim, BaseObject* owner, s32 flags, AnimationPlayer** out, f32 startTime, f32 speed)
{
    if (*out != 0) {
        StopAnimationPlayer(*out);
        *out = 0;
    }
    if (anim != 0) {
        CreateAnimationPlayerWithoutPresetTargets(anim, owner, startTime, speed, flags, out);
    }
}

// True when any of the animation's timed events is a screen fade (kind 0x19).
// The kind is read through a byte pointer: a field access here changes retail's code.
s32 HasAnimationEventKind19(Animation* self)
{
    s32 n = self->timedCount;
    if (n > 0) {
        s32 i = 0;
        u8* kind = (u8*)&self->timedList->kind;
        do {
            i++;
            if (*(s32*)kind == ANIM_EVENT_SCREEN_FADE) return 1;
            kind += sizeof(AnimEvent);
        } while (i < n);
    }
    return 0;
}

// The time on an animation's path for the owner nearest the point: the curve of the owner's track
// sampled from 0 to the length in steps of a tenth of it (at least 0.5), then refined from the best
// time with RefineNearestAnimationPathTime. With no track, the owner's position, time 0 and the default direction.
void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos,
                   Vec4* outDir)
{
    Vec4 sampled;
    f32 limit = self->length;
    f32 tenth = limit * 0.1f;
    f32 step = tenth >? 0.5f;
    AnimationTrack* track = (AnimationTrack*)FindEntryByObjectId((Animation*)self, owner);
    if (track->pos == 0) {
        if (outT != 0) {
            *outT = 0.0f;
        }
        if (outPos != 0) {
            *outPos = owner->pos;
        }
        if (outDir != 0) {
            *outDir = g_zeroVector;
        }
        return;
    }
    // Sample the path every step from 0 to the length, starting from the distance at start
    track->pos->vt->eval(track->pos, owner, start, 1.0f, 0, &sampled, 0);
    f32 bestT = start;
    f32 t = 0.0f;
    u128 startOffset = Vu0::Sub(Vu0::Q(sampled), Vu0::Q(*point));
    f32 best = Vu0::ToFloat(Vu0::Dot(startOffset, startOffset));
    if (t < limit) {
        do {
            track->pos->vt->eval(track->pos, owner, t, 1.0f, 0, &sampled, 0);
            u128 offset = Vu0::Sub(Vu0::Q(sampled), Vu0::Q(*point));
            f32 dist = Vu0::ToFloat(Vu0::Dot(offset, offset));
            if (dist < best) {
                best = dist;
                bestT = t;
            }
            t = limit <? t + step;
        } while (t < limit);
    }
    RefineNearestAnimationPathTime(self->length, 3.40282347e+38f, track, owner, point, bestT, outT, outPos, outDir);
}

// Searches an animation's start, timed and end event lists, in that order, for the first marker
// event (kind 0x27) with the given key; 0 when there is none.
AnimEvent* FindAnimationMarkerEvent(Animation* self, s32 key)
{
    s32 i;
    AnimEvent* event;
    for (i = 0; i < self->startCount; i++) {
        event = &self->startList[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    for (i = 0; i < self->timedCount; i++) {
        event = &self->timedList[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    for (i = 0; i < self->endCount; i++) {
        event = &self->endList[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    return 0;
}

// The time of the animation's marker event for key, or 0 when there is none.
f32 GetAnimationMarkerTime(Animation* self, s32 key)
{
    AnimEvent* marker = FindAnimationMarkerEvent(self, key);
    f32 time = 0.0f;
    if (marker != 0) {
        time = marker->time.f;
    }
    return time;
}

// The track of the animation whose target matches the object id, or 0.
BlendSourceEntry* FindEntryByObjectId(Animation* self, BaseObject* key)
{
    for (s32 i = 0; i < self->trackCount; i++) {
        BlendSourceEntry* track = (BlendSourceEntry*)&self->tracks[i];
        if (MatchesObjectId(key, track->key) != 0) {
            return track;
        }
    }
    return 0;
}

// Fills per-depth arrays (position, rotation, velocity, spin; any may be null) of the frame chain
// from o up to top at animation time t, composing each ancestor's pose, scaled by the player's
// speed factors. Ancestors whose link record has flags 0xC are skipped.
void SampleAnimationFrameChain(Animation* self, f32 t, f32 scale, PlacedObject* object, PlacedObject* top, s32 depthCount, Vec4* pos, Mat3* rot,
                   Vec4* vel, Vec4* spin)
{
    typedef Vu0::Vec Vec;
    PlacedObject* chain[16];
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Mat3 frameRot;
    Vec4 localPos;
    Vec4 localVel;
    Vec4 localSpin;
    Mat3 localRot;
    Mat3 nextRot;
    f32 speed = scale * (self->speedScale * self->out);
    // The chain from the object up to top, without the objects that follow others
    s32 depth = 0;
    while (object != top) {
        if (object->linkRecord == 0 || (object->linkRecord->flags & (LINK_FOLLOW_POSITION | LINK_FOLLOW_ROTATION)) == 0) {
            chain[depth++] = object;
        }
        object = (PlacedObject*)object->parent;
    }
    // The depths above the chain get top's own frame
    framePos = g_zeroVector;
    frameRot = g_identityMatrix;
    frameVel = g_zeroVector;
    frameSpin = g_zeroVector;
    while (depth < depthCount) {
        depthCount--;
        if (pos != 0) {
            pos[depthCount] = framePos;
        }
        if (rot != 0) {
            rot[depthCount] = frameRot;
        }
        if (vel != 0) {
            vel[depthCount] = frameVel;
        }
        if (spin != 0) {
            spin[depthCount] = frameSpin;
        }
    }
    // Then down the chain from top: each object's pose from its track (or its current one), composed
    // into the frame of the ones above
    for (depth--; depth >= 0; depth--) {
        object = chain[depth];
        BlendSourceEntry* track = (BlendSourceEntry*)FindEntryByObjectId(self, object);
        void* positionSource;
        void* rotationSource;
        if (track != 0) {
            positionSource = track->mover;
            rotationSource = track->sub;
        } else {
            positionSource = 0;
            rotationSource = 0;
        }
        if (pos != 0 || vel != 0) {
            if (positionSource != 0) {
                (*(PoseSampleFn*)*(void**)positionSource)(positionSource, object, t, speed, 0, &localPos, &localVel);
            } else {
                localPos = object->pos;
                localVel = object->velocity;
            }
        }
        if (rotationSource != 0) {
            (*(PoseSampleFn*)*(void**)rotationSource)(rotationSource, object, t, speed, 0, &localRot, &localSpin);
        } else {
            localRot = object->rot;
            localSpin = object->angularVelocity;
        }
        if (pos != 0 || vel != 0) {
            Vec4 offset;
            Vu0::Q(offset) = Vu0::RotateUntied(frameRot, Vec::Of(localPos)).q;
            Vu0::Q(framePos) = Vu0::Add(Vec::Of(framePos), Vec::Of(offset)).q;
            if (vel != 0) {
                Vec4 rotatedVel;
                Vec4 spinVel;
                Vu0::Q(rotatedVel) = Vu0::Rotate(frameRot, Vec::Of(localVel)).q;
                Vu0::Q(frameVel) = Vu0::Add(Vec::Of(frameVel), Vec::Of(rotatedVel)).q;
                Vu0::Q(spinVel) = Vu0::Cross(Vec::Of(frameSpin), Vec::Of(offset)).q;
                Vu0::Q(frameVel) = Vu0::Add(Vec::Of(frameVel), Vec::Of(spinVel)).q;
            }
        }
        if (spin != 0 || vel != 0) {
            Vec4 rotatedSpin;
            Vu0::Q(rotatedSpin) = Vu0::Rotate(frameRot, Vec::Of(localSpin)).q;
            Vu0::Q(frameSpin) = Vu0::Add(Vec::Of(frameSpin), Vec::Of(rotatedSpin)).q;
        }
        // The product of the rotations, written out here rather than through MulRotation: its
        // matrix takes the freed slots of the rotated vectors above and its rows come after
        // them, which an inline's frame (one temporary for all its locals) does not give.
        {
            Mat3 product;
            Vec4 row0;
            Vec4 row1;
            Vec4 row2;
            Vu0::Q(row0) = Vu0::RotateUntied(frameRot, Vu0::Q(localRot.r[0]));
            product.r[0] = row0;
            Vu0::Q(row1) = Vu0::RotateUntied(frameRot, Vu0::Q(localRot.r[1]));
            product.r[1] = row1;
            Vu0::Q(row2) = Vu0::RotateUntied(frameRot, Vu0::Q(localRot.r[2]));
            product.r[2] = row2;
            nextRot = product;
        }
        frameRot = nextRot;
        if (depth < depthCount) {
            if (pos != 0) {
                pos[depth] = framePos;
            }
            if (rot != 0) {
                rot[depth] = frameRot;
            }
            if (vel != 0) {
                vel[depth] = frameVel;
            }
            if (spin != 0) {
                spin[depth] = frameSpin;
            }
        }
    }
}

// Finds the objects named by the animation's object-callback timed events (kind 0x29): counts them into *outCount
// and, if outArr is given, fills a back-memory array with each one looked up by id in the world.
void GatherAnimationEventObjects(Animation* self, BaseObject* ctx, s32* outCount, BaseObject*** outArr)
{
    s32 found = 0;
    s32 i;
    u8* kind;
    // Count the object-callback events (the kind read through a byte pointer: a field access
    // here changes retail's code)
    if (self->timedCount > 0) {
        i = self->timedCount;
        kind = (u8*)&self->timedList->kind;
        do {
            if (*(s32*)kind == ANIM_EVENT_OBJECT_CALLBACK) found++;
            kind += sizeof(AnimEvent);
        } while (--i != 0);
    }
    if (outCount != 0) {
        *outCount = found;
    }
    // Then look each one's object up
    if (outArr != 0) {
        BaseObject** objects = (BaseObject**)AllocateBackMemory(found * sizeof(BaseObject*));
        *outArr = objects;
        i = 0;
        if (i < self->timedCount) {
            BaseObject** out = objects;
            do {
                AnimEvent* event = (AnimEvent*)(i * sizeof(AnimEvent) + (u8*)self->timedList);
                if (event->kind == ANIM_EVENT_OBJECT_CALLBACK) {
                    *out = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, ctx);
                    out++;
                }
                i++;
            } while (i < self->timedCount);
        }
    }
}

// Moves the track to the end of the animation's track array (after the counted tracks), shifting
// the later ones down, and records it as the animation's movedTrack.
void MoveAnimationTrackToEnd(Animation* self, AnimationTrack* track)
{
    AnimationTrack moved = *track;
    s32 index = track - self->tracks;
    self->trackCount = self->trackCount - 1;
    if (index < self->trackCount) {
        MoveMemory(track, track + 1, (self->trackCount - index) * sizeof(AnimationTrack));
    }
    track = self->tracks + self->trackCount;

    *track = moved;
    self->movedTrack = track;
}

// Moves the owner's track to the end of the animation's list, unless a track was already moved.
void MoveObjectAnimationTrackToEnd(Animation* self, BaseObject* owner)
{
    if (self->movedTrack == 0) {
        void* track = FindEntryByObjectId((Animation*)self, owner);
        if (track) MoveAnimationTrackToEnd(self, (AnimationTrack*)track);
    }
}

// Empty load method: an animation player is not read from a stream.
void SkipAnimationPlayerLoad(AnimationPlayer* self, BufferedStream* stream) {}

// Empty start method.
void SkipAnimationPlayerStart() {}

// Empty copy method.
void SkipAnimationPlayerCopy(AnimationPlayer* self, AnimationPlayer* src) {}

// Takes a cleared animation player from the world's pool and sets its methods, the link offset of
// its list (0x20) and its roots pointer.
AnimationPlayer* NewAnimationPlayer(World* world)
{
    AnimationPlayer* player = (AnimationPlayer*)PopZeroedFreeSlot(&world->animationPlayerPool);

    player->vt = &g_animationPlayerMethods;
    SetListLinkOffset(&player->followers, 0x20);  // the followers' playerLink
    player->roots = (u8*)player->pad64;

    return player;
}

// Sets the player's pad-select state; the world's pad-select flag is acquired when it turns on and
// released when it turns off.
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 on)
{
    if (on == self->padSelect) {
        return;
    }
    if (on != 0) {
        AcquirePadSelectFlag(g_currentWorld);
    } else {
        ReleasePadSelectFlag(g_currentWorld);
    }
    self->padSelect = (s8)on;
}

// Puts the player's timed-event cursor (nextEventIndex) at the first event not before the current
// time (or, when playing backwards, just after the last one not after it).
void SeekAnimationEventCursor(AnimationPlayer* self)
{
    Animation* anim = self->anim;
    s32 count = anim->timedCount;
    s32 i;
    if (count == 0) {
        return;
    }
    if (self->speed >= 0.0f) {
        i = 0;
        if (count > 0) {
            AnimEvent* events = anim->timedList;
            for (i = 0; i < anim->timedCount; i++) {
                if (events[i].time.f >= self->time) {
                    break;
                }
            }
        }
        self->nextEventIndex = i;
    } else {
        for (i = count - 1; i >= 0; i--) {
            AnimEvent* event = &anim->timedList[i];
            if (event->time.f <= self->time) {
                break;
            }
        }
        self->nextEventIndex = i + 1;
    }
}

// The attachment in the player's list whose owner matches the id; 0 when none.
TrackFollowAttachment* FindPlayerAttachmentByOwner(AnimationPlayer* self, s32 owner)
{
    ListFrame frame;  // unused: it gives the 16-byte stack frame retail sets up
    TrackFollowAttachment* follower = (TrackFollowAttachment*)self->followers.head;
    while (follower) {
        if (MatchesObjectId(follower->owner, owner)) return follower;
        follower = (TrackFollowAttachment*)follower->playerLink.lo;
    }
    return 0;
}

LINKER_REMNANT(func_0012D5C8);

// Runs one event of an animation player (self) as its time passes the event, switched on the
// event's kind. Objects named by an id are searched in the world under the player's object (or
// the animation). `reversed` is set when the player runs backwards over a timed event, which flips
// the on/off sense of the paired kinds below. *out = 1 asks the caller to stop stepping.
// 0 plays a sound chosen at random from a SoundChoice (never the same twice, skipped while a
// looping one is still playing), at a target object or with default ranges; 1 stops that sound; 2 / 3 restore /
// silence volume channel 2; 4 and 7 set the time and speed, then re-seek the event cursor and
// settle the pose sources; 5 sets the speed; 6 chooses a step sequence's state; 8 stops the player
// (*out = 1); 9 / 10 show / hide an object, with a fade if a time is given; 11 jumps to a time and
// stops (speed 0); 12 / 13 push / remove an object's camera controller; 14 / 15 set the player's
// pad select; 16 sets a collider's two anchor modes; 17 / 18 set an attachment to mode 5 or
// restore its modes; 19 / 20 switch the player to / from state 11 (applying pose sources);
// 21 to 24 set or clear the driven attachment's position or rotation falloff; 25 / 26 start / save a
// screen fade; 27 starts a level exit unless the player is already in one; 33 / 34 start / stop
// the timer; 28 starts another animation on an object pair; 29 to 32 set a track's scale or morph
// mode (2 on, -1 off) and notify the object when it changed; 35 / 36 evaluate a track's position
// or rotation at a time and apply it; 37 starts a pad record pattern; 38 to 41 send callbacks
// (0x12, 0x13, 0x15) or script event 0xA to an object or the player's listeners; 42 holds the
// player while a streamed voice is pending (time = event time, counter f20 stepped back); 43 stops
// the streamed voice; 44 opens a key record; 45 selects a value entry by key; 46 / 47 create /
// destroy a state walker between two objects; 48 starts a request on an object (anchored to an
// owner or a world position, with optional extra object and scale, method 0x1B); 49 / 50 show /
// hide the counted screen element; 51 queues a movie; 52 to 54 resize, clear, or post to the
// stacked caption group; 55 / 56 set the element stack state 0 / 1; 57 / 58 set the world's value
// with / without its target; 59 binds an entry queue to the player.
void RunAnimationEvent(AnimationPlayer* self, AnimEvent* event, s32* out)
{
    EventScratch scratch;
    s32 reversed = 0;
    Animation* anim = self->anim;
    World* world = anim->world;

    if (self->speed < 0.0f && event >= anim->timedList) {
        reversed = event < &anim->timedList[anim->timedCount];
    }
    switch (event->kind) {
    case ANIM_EVENT_WAIT_FOR_VOICE:
        if (CheckStreamVoicePending() != 0) {
            self->time = ClampRange::Of(event->time.f, 0.0f, anim->length);
            self->nextEventIndex--;
            *out = 1;
        }
        break;
    case ANIM_EVENT_OPEN_KEY_RECORD:
        OpenKeyRecord((KeyRecord*)event->firstArg.p);
        break;
    case ANIM_EVENT_STOP_VOICE:
        StopStreamVoice();
        break;
    case ANIM_EVENT_PLAY_SOUND: {
// The event's sound choice, read from the event at each use: retail reloads the pointer
// after every call, which a local copy does not give.
#define SOUND_CHOICE ((SoundChoice*)event->firstArg.p)
        s32 choice;
        s32 busy;
        s32 id;
        Collider* target;
        if (SOUND_CHOICE->count < 2) {
            choice = 0;
        } else {
            s32 skip = RandomIntInRange(0, SOUND_CHOICE->count - 2);
            choice = (SOUND_CHOICE->cur + skip + 1) % SOUND_CHOICE->count;
            SOUND_CHOICE->cur = choice;
        }
        id = SOUND_CHOICE->ids[choice];
        if (id == -1) {
            return;
        }
        busy = IsSoundEntryLooping(id);
        if (self->sound != 0 && busy != 0) {
            return;
        }
        if (SOUND_CHOICE->target != -1) {
            target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, SOUND_CHOICE->target, self->object ? self->object : (void*)self->anim);
        } else {
            target = (Collider*)self->object;
        }
        if (target != 0) {
            StartSoundEffect(id, busy ? (PlayingSound**)&self->sound : 0, target, 0, (f32)SOUND_CHOICE->farRange, (f32)SOUND_CHOICE->nearRange, SOUND_CHOICE->baseVolume,
                          SOUND_CHOICE->pitch, SOUND_CHOICE->startParam, 0, 0);
            if (busy && self->sound != 0) {
                target->desc->sendNotification(target, 8, self->sound);
            }
        } else {
            StartSoundEffect(id, busy ? (PlayingSound**)&self->sound : 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
#undef SOUND_CHOICE
        break;
    }
    case ANIM_EVENT_STOP_SOUND:
        if (self->sound != 0) {
            StopSoundRecord((PlayingSound*)self->sound, 0);
        }
        break;
    case ANIM_EVENT_RESTORE_VOLUME_CHANNEL_2:
        RestoreVolumeChannel2();
        break;
    case ANIM_EVENT_SILENCE_VOLUME_CHANNEL_2:
        SilenceVolumeChannel2();
        break;
    case ANIM_EVENT_HOLD_AT_TIME:
        self->time = ClampRange::Of(event->time.f, 0.0f, anim->length);
        self->speed = 0.0f;
        break;
    case ANIM_EVENT_SET_TIME_AND_SPEED:
    case ANIM_EVENT_SET_TIME_AND_SPEED_2:
        self->time = event->firstArg.f;
        SetAnimationPlayerSpeed(self, event->secondArg.f);
        SeekAnimationEventCursor(self);
        SettleListedPoseSources(self);
        break;
    case ANIM_EVENT_SET_SPEED:
        SetAnimationPlayerSpeed(self, event->firstArg.f);
        break;
    case ANIM_EVENT_CHOOSE_STEP_STATE: {
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self->object ? self->object : (void*)anim);
        if (target != 0) {
            ChooseStepSequenceState((StepSequence*)target);
        }
        break;
    }
    case ANIM_EVENT_STOP_PLAYER:
        StopAnimationPlayer(self);
        *out = 1;
        break;
    case ANIM_EVENT_SHOW_OBJECT:
    case ANIM_EVENT_HIDE_OBJECT: {
        s32 on = event->kind == ANIM_EVENT_SHOW_OBJECT;
        if (reversed) {
            on = !on;
        }
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self->object ? self->object : (void*)anim);
        if (target == 0) {
            return;
        }
        if (event->secondArg.f != 0.0f) {
            if (on) {
                FadeInPlacedObject(target, event->secondArg.f);
            } else {
                FadeOutPlacedObject(target, event->secondArg.f);
            }
        } else {
            if (on) {
                target->desc->addToParent(target);
            } else {
                target->desc->removeFromParent(target);
            }
        }
        break;
    }
    case ANIM_EVENT_SET_COLLIDER_ANCHORS: {
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self->object ? self->object : (void*)self->anim);
        if (target != 0) {
            SetColliderAnchors(target, event->secondArg.h.lo < 0 ? target->linearAnchorMode : event->secondArg.h.lo, 0, event->secondArg.h.hi < 0 ? target->angularAnchorMode : event->secondArg.h.hi, 0);
        }
        break;
    }
    case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
    case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER: {
        s32 on = event->kind == ANIM_EVENT_PUSH_CAMERA_CONTROLLER;
        LookupObject* target;
        if (reversed) {
            on = !on;
        }
        target = (LookupObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, event->firstArg.i, self->anim);
        if (target != 0) {
            if (on) {
                PushObjectCameraController(target);
            } else {
                RemoveObjectCameraController(target);
            }
        }
        break;
    }
    case ANIM_EVENT_PAD_SELECT_ON:
    case ANIM_EVENT_PAD_SELECT_OFF:
    {
        s32 on = event->kind == ANIM_EVENT_PAD_SELECT_ON;
        if (reversed) {
            on = !on;
        }
        SetAnimationPlayerPadSelect(self, on);
    }
        break;
    case ANIM_EVENT_SCRIPTED_ON:
    case ANIM_EVENT_SCRIPTED_OFF: {
        s32 on = event->kind == ANIM_EVENT_SCRIPTED_ON;
        if (reversed) {
            on = !on;
        }
        SetPlayerScripted(g_player, on);
        if (on && event->secondArg.i != 0) {
            ApplyListedPoseSources(self, 1);
        }
        break;
    }
    case ANIM_EVENT_FREEZE_ATTACHMENT:
    case ANIM_EVENT_RELEASE_ATTACHMENT: {
        TrackAttachment* attachment = (TrackAttachment*)FindPlayerAttachmentByOwner(self, event->firstArg.i);
        if (attachment != 0) {
            if ((event->kind != ANIM_EVENT_FREEZE_ATTACHMENT) != !reversed) {
                attachment->SetMode(5);
                attachment->positionMode = 5;
            } else {
                ChoosePoseSourceModes(attachment);
            }
        }
        break;
    }
    case ANIM_EVENT_DRIVE_POSITION:
    case ANIM_EVENT_UNDRIVE_POSITION:
    case ANIM_EVENT_DRIVE_ROTATION:
    case ANIM_EVENT_UNDRIVE_ROTATION: {
        TrackAttachment* attachment;
        s32 key;
        if (event->kind == ANIM_EVENT_DRIVE_POSITION || event->kind == ANIM_EVENT_DRIVE_ROTATION) {
            key = *(s32*)event->firstArg.p;
        } else {
            key = event->firstArg.i;
        }
        attachment = (TrackAttachment*)FindPlayerAttachmentByOwner(self, key);
        if (attachment == 0) {
            break;
        }
        switch (event->kind) {
        case ANIM_EVENT_DRIVE_POSITION:
            self->driven = attachment;
            self->positionFalloff = event;
            break;
        case ANIM_EVENT_UNDRIVE_POSITION:
            self->positionFalloff = 0;
            if (self->rotationFalloff == 0) {
                self->driven = 0;
            }
            break;
        case ANIM_EVENT_DRIVE_ROTATION:
            self->driven = attachment;
            self->rotationFalloff = event;
            break;
        case ANIM_EVENT_UNDRIVE_ROTATION:
            self->rotationFalloff = 0;
            if (self->positionFalloff == 0) {
                self->driven = 0;
            }
            break;
        }
        break;
    }
    case ANIM_EVENT_SCREEN_FADE:
        StartScreenFade(&g_screenFade, (FadeRequest*)event->secondArg.i, event->firstArg.h.lo);
        break;
    case ANIM_EVENT_FADE_SKIP:
        SetFadeSkipRequest(&g_screenFade, (FadeRequestBlock*)event->secondArg.i, event->firstArg.h.lo);
        break;
    case ANIM_EVENT_LEVEL_EXIT: {
        Player* player = g_player;
        if (player != 0 && player->state == PLAYER_STATE_KEY_SCENE && player->subState == PLAYER_SUBSTATE_KEY_COLLECTED && g_currentLevel == g_currentEpisode->levels) {
            return;
        }
        BeginLevelExit(event->firstArg.i, event->secondArg.i);
        break;
    }
    case ANIM_EVENT_START_TIMER:
        StartTimer(&g_timerElement, event->firstArg.f);
        StartTimerCounting(&g_timerElement);
        break;
    case ANIM_EVENT_STOP_TIMER:
        StopTimer(&g_timerElement);
        break;
    case ANIM_EVENT_START_ANIMATION: {
        Collider* animation = (Collider*)FindFirstObjectByIdMode4(world, ((EventObjectPair*)event->firstArg.p)->animationId, anim->parent);
        Collider* object;
        if (((EventObjectPair*)event->firstArg.p)->targetId != -1) {
            object = (Collider*)FindFirstObjectByIdMode4(anim->world, ((EventObjectPair*)event->firstArg.p)->targetId, anim->parent);
        } else {
            object = 0;
        }
        if (animation != 0) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, object, *(f32*)&((EventObjectPair*)event->firstArg.p)->f8, ((EventObjectPair*)event->firstArg.p)->fC, 0, 0);
        }
        break;
    }
    case ANIM_EVENT_SCALE_ON:
    case ANIM_EVENT_SCALE_OFF:
    case ANIM_EVENT_MORPHS_ON:
    case ANIM_EVENT_MORPHS_OFF: {
        TrackAttachment* attachment = (TrackAttachment*)FindPlayerAttachmentByOwner(self, event->firstArg.i);
        u8 changed = 0;
        if (attachment != 0) {
            AnimationTrack* track = &anim->tracks[attachment->index];
            switch (event->kind) {
            case ANIM_EVENT_SCALE_ON:
                if (track->scale != 0) {
                    u8 previous = attachment->matrixMode;
                    attachment->matrixMode = 2;
                    changed = (u8)(previous + 1) < 2;
                }
                break;
            case ANIM_EVENT_SCALE_OFF:
                if (track->scale != 0) {
                    s8 previous = attachment->matrixMode;
                    attachment->matrixMode = -1;
                    changed = previous != -1;
                }
                break;
            case ANIM_EVENT_MORPHS_ON:
                if (track->morph != 0) {
                    u8 previous = attachment->valueMode;
                    attachment->valueMode = 2;
                    changed = (u8)(previous + 1) < 2;
                }
                break;
            case ANIM_EVENT_MORPHS_OFF:
                if (track->morph != 0) {
                    s8 previous = attachment->valueMode;
                    attachment->valueMode = -1;
                    changed = previous != -1;
                }
                break;
            }
        }
        if (changed) {
            attachment->owner->desc02()->chooseActiveAttachments(attachment->owner);
        }
        break;
    }
    case ANIM_EVENT_APPLY_TRACK_POSITION:
    case ANIM_EVENT_APPLY_TRACK_ROTATION: {
        TrackAttachment* attachment = (TrackAttachment*)FindPlayerAttachmentByOwner(self, event->firstArg.i);
        if (attachment == 0) {
            break;
        }
        AnimationTrack* track = &anim->tracks[attachment->index];
        PlacedObject* object = attachment->owner;
        if (event->kind == ANIM_EVENT_APPLY_TRACK_POSITION) {
            track->pos->vt->eval(track->pos, object, event->time.f, self->speed, 0, &scratch.v[0], &scratch.v[1]);
            object->desc02()->setPosition(object, (Vec4*)&scratch.v[0]);
            object->desc02()->setVelocity(object, (Vec4*)&scratch.v[1]);
        } else {
            track->rot->vt->eval(track->rot, object, 0, &scratch.v[2], &scratch.v[0], event->time.f, self->speed);
            object->desc02()->setRotation(object, (Mat3*)&scratch.v[2]);
            object->desc02()->setSpin(object, (Vec4*)&scratch.v[0]);
        }
        break;
    }
    case ANIM_EVENT_PAD_RECORD_PATTERN:
        StartPadRecordPattern(&g_padRecord, event->firstArg.h.hi, (f32)event->firstArg.h.lo * 0.016666668f);
        break;
    case ANIM_EVENT_NOTIFY_OBJECT: {
        Collider* target;
        if (event->firstArg.i == -1) {
            target = (Collider*)self->object;
        } else {
            target = (Collider*)FindFirstObjectByIdMode4(world, event->firstArg.i, self->object);
        }
        if (target == 0) {
            break;
        }
        scratch.p[1] = (void*)event->secondArg.i;
        scratch.p[0] = self;
        target->desc->sendNotification(target, 0x12, scratch.p);
        break;
    }
    case ANIM_EVENT_MARKER: {
        *(f32*)&scratch.w[1] = event->time.f;
        scratch.w[2] = event->firstArg.i;
        scratch.p[0] = self;
        NotifyAnimationPlayerCallbacks(self, 0x13, scratch.w);
        break;
    }
    case ANIM_EVENT_SCRIPT_EVENT: {
        scratch.p[1] = &event->firstArg;
        scratch.p[0] = &self;
        TriggerScriptEvent(self->anim, 0xA, 2, scratch.p);
        break;
    }
    case ANIM_EVENT_OBJECT_CALLBACK: {
        Collider* target;
        if (self->object == 0) {
            break;
        }
        target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self->object);
        if (target == 0) {
            break;
        }
        scratch.p[1] = target;
        *(f32*)&scratch.w[2] = event->time.f;
        scratch.p[0] = self;
        NotifyAnimationPlayerCallbacks(self, 0x15, scratch.w);
        break;
    }
    case ANIM_EVENT_SELECT_VALUE_ENTRY: {
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self->object);
        if (target != 0) {
            SelectValueEntryByKey(target, event->secondArg.i);
        }
        break;
    }
    case ANIM_EVENT_CREATE_STATE_WALKER: {
        void* scope = self->object ? self->object : (void*)self->anim;
        Collider* graph = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.h.lo, scope);
        Collider* walked;
        void* walker;
        if (graph == 0) {
            break;
        }
        walked = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.h.hi, scope);
        walker = FindListNodeByKey((StateGraph*)graph, walked);
        if (walker == 0) {
            walker = CreateStateWalker((StateGraph*)graph, walked, event->secondArg.h.lo, 1);
        }
        SetStateWalkerTarget((StateWalker*)walker, event->secondArg.h.lo);
        break;
    }
    case ANIM_EVENT_DESTROY_STATE_WALKER: {
        void* walker = 0;
        void* scope = self->object;
        if (scope == 0) {
            scope = self->anim;
        }
        Collider* graph = (Collider*)FindFirstObjectByIdMode4(world, event->firstArg.i, scope);
        if (graph != 0) {
            walker = FindListNodeByKey((StateGraph*)graph, (Collider*)FindFirstObjectByIdMode4(world, event->secondArg.i, scope));
        }
        if (walker != 0) {
            DestroyStateWalker((StateWalker*)walker);
        }
        break;
    }
    case ANIM_EVENT_SEND_REQUEST: {
        EventObjectPair* pair = (EventObjectPair*)event->firstArg.p;
        void* scope = self->object ? self->object : (void*)anim;
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, pair->animationId, scope);
        if (target == 0) {
            break;
        }
        scratch.req.flags = 0;
        if (pair->targetId != -1) {
            Collider* source = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, pair->targetId, scope);
            if (source != 0) {
                if (IsObjectOfKind(source, 2) != 0) {
                    scratch.req.owner = source;
                    scratch.req.flags |= 1;
                } else if (IsObjectOfKind(source, 0x7E) != 0) {
                    scratch.req.flags |= 4;
                    ConvertPositionToWorld(source, (Vec4*)&scratch.req.qb);
                } else if (IsObjectOfKind(source, 0x73) != 0) {
                    scratch.req.flags |= 4;
                    GetObjectWorldPosition(source, (Vec4*)&scratch.req.qb);
                }
            }
        }
        if (scratch.req.flags == 0) {
            if (target->parent != 0 && IsObjectAttached(target->parent) != 0) {
                scratch.req.flags |= 1;
                scratch.req.owner = target->parent;
            } else {
                scratch.req.flags |= 4;
                GetObjectWorldPosition(target, (Vec4*)&scratch.req.qb);
            }
        }
        if (pair->f8 != -1) {
            Collider* source = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, pair->f8, scope);
            if (source != 0) {
                scratch.req.linkedObject = source;
                scratch.req.flags |= 0x20;
            }
        }
        if (pair->fC != 1.0f) {
            scratch.req.flags |= 0x18;
            scratch.req.scale = pair->fC;
        }
        target->desc->receiveMessage(target, &scratch.req);
        break;
    }
    case ANIM_EVENT_SHOW_COUNTED_ELEMENT:
        ShowCountedScreenElement(world);
        break;
    case ANIM_EVENT_HIDE_COUNTED_ELEMENT:
        HideCountedScreenElement(world);
        break;
    case ANIM_EVENT_QUEUE_MOVIE:
        QueueMovie(&g_moviePlayer, (void*)event->firstArg.i);
        break;
    case ANIM_EVENT_RESIZE_CAPTIONS:
        g_stackedCaptionGroup.vt->setClock(&g_stackedCaptionGroup, &self->time);
        ResizeItemColumn(&g_stackedCaptionGroup, event->secondArg.h.lo, (f32)event->firstArg.h.lo, (f32)event->firstArg.h.hi);
        break;
    case ANIM_EVENT_CLEAR_CAPTIONS:
        g_stackedCaptionGroup.vt->setClock(&g_stackedCaptionGroup, 0);
        ClearItemColumn(&g_stackedCaptionGroup);
        break;
    case ANIM_EVENT_POST_CAPTION:
        PostItemColumnEntry(&g_stackedCaptionGroup, event->firstArg.h.lo, (char*)event->secondArg.i, (f32)event->firstArg.h.hi * 0.00390625f);
        break;
    case ANIM_EVENT_ELEMENT_STACK_STATE_0:
    {
        ElementStack* stack = &g_elementStack;
        ((U32P*)&stack->resumeState)->v = 0;
        SetElementStackState(stack, 0);
    }
        break;
    case ANIM_EVENT_ELEMENT_STACK_STATE_1:
    {
        ElementStack* stack = &g_elementStack;
        stack->resumeState = 1;
        SetElementStackState(stack, 1);
    }
        break;
    case ANIM_EVENT_SET_WORLD_VALUE:
        SetWorldValueAndTarget(world, event->firstArg.f);
        break;
    case ANIM_EVENT_SET_WORLD_VALUE_TARGET:
        SetWorldValueTarget(world, event->firstArg.f);
        break;
    case ANIM_EVENT_BIND_ENTRY_QUEUE: {
        EntryQueue* target = (EntryQueue*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self->object ? self->object : (void*)anim);
        if (target != 0) {
            BindEntryQueueToObject(target, g_player);
        }
        break;
    }
    }
}

// Animation event kind 8 stops the player (RunAnimationEvent).
#define ANIM_EVENT_STOP 8

// An animation's end mode (Animation::endMode): what a player does past either end.
enum AnimationEndMode {
    ANIM_END_HOLD = 0,      // stop at the end
    ANIM_END_LOOP = 1,      // wrap around
    ANIM_END_PING_PONG = 2, // bounce back, reversing the speed
};

// Notification kinds an animation player sends its object and callbacks.
enum AnimationPlayerNotice {
    ANIM_NOTICE_ENDED = 5,   // reached the end in hold mode
    ANIM_NOTICE_STOPPED = 6, // StopAnimationPlayer
    ANIM_NOTICE_LOOPED = 7,  // wrapped around in loop mode
};

// SeekAnimationPlayer's modes: what the time is measured from.
enum AnimationSeekMode {
    ANIM_SEEK_ABSOLUTE = 0,           // the time itself
    ANIM_SEEK_RELATIVE = 1,           // from the current time
    ANIM_SEEK_FROM_END = 2,           // from the animation's length
    ANIM_SEEK_FROM_END_WITH_EVENTS = 3, // the same, running the seek events passed
};

// Times closer than this count as equal; speeds below it as stopped.
#define ANIM_TIME_EPSILON 0.0001f

// Used when a player jumps to a new time: runs the events up to that time that matter for a seek
// (kinds 9, 10, 14 to 18, 28 and 39), and for the stop event (kind 8) parks the player at that
// event's time with speed 0 and sets *stop.
void RunSeekAnimationEvents(AnimationPlayer* self, Animation* anim, s32* stop)
{
    f32 limit = self->time + ANIM_TIME_EPSILON;
    if (anim->timedCount != 0) {
        while (self->nextEventIndex < anim->timedCount && anim->timedList[self->nextEventIndex].time.f < limit) {
            AnimEvent* event = &anim->timedList[self->nextEventIndex++];
            switch (event->kind) {
            case ANIM_EVENT_STOP:
                self->time = event->time.f;
                self->speed = 0;
                *stop = 1;
                return;
            case 9:
            case 10:
            case 14:
            case 15:
            case 16:
            case 17:
            case 18:
            case 28:
            case 39:
                RunAnimationEvent(self, event, stop);
                break;
            }
        }
    }
}

// Runs the animation's timed events that lie between the player's event index and its current time,
// forward when it plays forward and backward when it plays backward, stepping the index as it goes.
// Stops early when an event sets *stop.
void RunAnimationEventsToTime(AnimationPlayer* self, Animation* anim, s32* stop)
{
    if (anim->timedCount == 0) return;
    for (;;) {
        // The next event is behind the time (or at it, playing forward): run it and step forward
        if (self->nextEventIndex < anim->timedCount) {
            if (anim->timedList[self->nextEventIndex].time.f < self->time || (self->time == anim->timedList[self->nextEventIndex].time.f && 0.0f < self->speed)) {
                AnimEvent* event = &anim->timedList[self->nextEventIndex];
                self->nextEventIndex = self->nextEventIndex + 1;
                RunAnimationEvent(self, event, stop);
                if (*stop != 0) return;
                continue;
            }
        }
        // The previous event is ahead of the time (or at it, playing backward): step back and run it
        if (self->nextEventIndex <= 0) return;
        if (self->time < anim->timedList[self->nextEventIndex - 1].time.f || (self->time == anim->timedList[self->nextEventIndex - 1].time.f && self->speed < 0.0f)) {
            self->nextEventIndex = self->nextEventIndex - 1;
            RunAnimationEvent(self, &anim->timedList[self->nextEventIndex], stop);
            if (*stop != 0) return;
            continue;
        }
        return;
    }
}

// Takes an ended animation player off the current world's ended list and returns it to the
// world's animation player pool.
void ReleaseWorldListEntry(void* player)
{
    RemoveFromList((ObjectList*)&g_currentWorld->endedAnimationPlayers, player);
    PushFreeSlot((FreeListPool*)&g_currentWorld->animationPlayerPool, (Attachment*)player);
}

// Ends an animation player: runs the animation's end events, notifies callbacks, frees its call
// records and sound group, removes it from the animation's and the world's lists, releases its
// attachments and sends script event 0xB.
void StopAnimationPlayer(AnimationPlayer* self)
{
    WordListFrame fr;
    EndEventLocals locals;
    s32 i = 0;
    Animation* anim = self->anim;
    u8* base = (u8*)anim->world;
    // The end events and the callbacks, then out of every list
    for (i = 0; i < anim->endCount; i++) {
        // address arithmetic over a variable index
        AnimEvent* event = (AnimEvent*)((u8*)anim->endList + i * 16);
        locals.stop = 0;
        RunAnimationEvent(self, event, (s32*)&locals);
    }
    NotifyAnimationPlayerCallbacks(self, ANIM_NOTICE_STOPPED, self);
    ReleaseCallRecords((World*)base, (EffectEndHook*)self->callbacks);
    self->callbacks = 0;
    UnregisterObjectGroup((World*)base, (FoundList*)self->rootGroup);
    SetAnimationPlayerPadSelect(self, 0);
    RemoveQueuedCalls((World*)base, 2, 0, self, -1, 0);
    RemoveFromList((ObjectList*)anim->players, self);
    if (anim->listedInWorld != 0) {
        RemoveFromList(&((World*)base)->listedAnimationPlayers, self);
    } else {
        RemoveFromList(&((World*)base)->animationPlayers, self);
    }
    AppendToList((ObjectList*)&((World*)base)->endedAnimationPlayers, self);
    // Release the attachments the player drives
    sptr objectSlot = (sptr)&self->object;
    sptr list = (sptr)&self->followers;
    fr.link = list;
    fr.list = list;
    s32 link = ((ObjectList*)list)->offset;
    fr.prev = (sptr)g_activeListFrames;
    g_activeListFrames = (ListFrame*)&fr;
    fr.offset = link;
    sptr head = *(sptr*)list;
    fr.link = head + fr.offset;
    sptr follower = head;
    if (follower != 0) {
        do {
            Attachment* attachment = (Attachment*)follower;
            attachment->vt->release(attachment, 7);
            sptr next = *(sptr*)fr.link;
            fr.link = next + fr.offset;
            follower = next;
        } while (follower != 0);
    }
    if (self->soundHandle != 0)
        ClearSoundRecordHandle((PlayingSound**)&self->soundHandle);
    locals.eventArg = objectSlot;
    TriggerScriptEvent(anim, 0xB, 1, &locals.eventArg);
    g_activeListFrames = (ListFrame*)fr.prev;
}

// Releases the player's attachment of the given owner (with the given mode), if it has one.
void ReleasePlayerAttachment(void* player, s32 owner, s32 how)
{
    Attachment* follower = FindPlayerAttachmentByOwner((AnimationPlayer*)player, owner);
    if (follower) follower->vt->release(follower, how);
}

// A scale from 1 down to 0.15 for a distance: 1 below the range's minimum, 0.15 from its maximum
// on, linear in between.
f32 GetRangeFalloffScale(RangeFalloffOwner* self, f32 distance)
{
    FalloffRange* range = self->range;
    f32 scale;
    if (distance < range->minimum) {
        scale = 1.0f;
    } else if (range->maximum <= distance) {
        scale = 0.15f;
    } else {
        // 0 at the maximum, 1 at the minimum, mapped onto 0.15..1
        scale = (distance - range->maximum) / (range->minimum - range->maximum);
        scale = scale * 0.85f + 0.15f;
    }
    return scale;
}

// Brings a player's time *time back into the animation's range by its end mode (hold stops at the
// ends, loop wraps, ping-pong bounces, flipping the sign of *speed). Returns 1 when the time was
// past either end.
s32 ApplyAnimationLoopMode(AnimationPlayer* self, f32* time, f32* speed)
{
    s32 outside = 0;
    Animation* anim = self->anim;
    f32 now = *time;
    f32 length = anim->length;
    if (length <= now) {
        // Past the end: hold there, wrap or bounce back
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            if (length < now) {
                *time = length;
                *speed = 0.0f;
            }
            break;
        case ANIM_END_LOOP:
            *time = FloatRemainder(now, length);
            break;
        case ANIM_END_PING_PONG: {
            // A round trip lasts twice the length; on its way back the time mirrors
            f32 roundTrip = length + length;
            s32 onWayBack = 1;
            if (roundTrip <= now) {
                *time = FloatRemainder(now, roundTrip);
                if (*time < anim->length) onWayBack = 0;
                *speed = __builtin_fabsf(*speed);
            }
            if (onWayBack) {
                *time = roundTrip - *time;
                *speed = -*speed;
            }
            break;
        }
        }
        outside = 1;
    } else if (now < 0.0f) {
        // Before the start: the same, the other way
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            *time = 0.0f;
            *speed = 0.0f;
            break;
        case ANIM_END_LOOP:
            *time = WrapModulo(now, length);
            break;
        case ANIM_END_PING_PONG: {
            now = -now;
            if (now <= length) {
                *time = now;
                *speed = -*speed;
            } else {
                f32 roundTrip = length + length;
                *speed = __builtin_fabsf(*speed);
                f32 wrapped = WrapModulo(*time, roundTrip);
                *time = wrapped;
                if (anim->length <= wrapped) {
                    *time = roundTrip - wrapped;
                    *speed = -*speed;
                }
            }
            break;
        }
        }
        outside = 1;
    }
    return outside;
}

// One frame of an animation player. While an attachment that follows it belongs to an object with
// flag bit 38 set (and the world's beatBossLoaded is clear) the player only stops its sound. The
// time advances by dt times the speed, weighted by how near the driven attachment's object is to
// its track's position and orientation (the two falloff ranges), after the delay has used up its
// part of dt; the events up to the new time run, the loop mode is applied (mode 0 ends the player,
// mode 1 loops it), and the events run again. A looping player puts the followers whose curves do
// not close back at their tracks' start.
void UpdateAnimationPlayer(AnimationPlayer* self, f32 dt)
{
    ListFrame frame;
    Animation* anim = self->anim;
    TrackFollowAttachment* follower;
    f32 weight;
    s32 stop;
    s32 looped;
    s32 ended;
    s32 i;

    if (anim->world->beatBossLoaded == 0) {
        for (follower = (TrackFollowAttachment*)self->followers.head; follower != 0; follower = (TrackFollowAttachment*)follower->playerLink.lo) {
            if (follower->owner->flags & ((u64)0x8000 << 23)) {
                StopSoundRecord((PlayingSound*)self->soundHandle, 0);
                return;
            }
        }
    }
    if (__builtin_fabsf(self->speed) < ANIM_TIME_EPSILON) {
        return;
    }
    // Slow down as the driven object strays from its track's position or orientation
    weight = 1.0f;
    if (self->driven != 0) {
        RangeFalloffOwner* near = (RangeFalloffOwner*)self->positionFalloff;
        if (near != 0) {
            follower = (TrackFollowAttachment*)self->driven;
            Vec4 pos;
            Vec4 offset;
            f32 scale;
            follower->vt->getPos(follower, 0.0f, &pos, 0);
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(follower->owner->pos), Vu0::Q(pos));
            if (follower->positionMode == 5) {
                offset.z = 0.0f; // position mode 5 ignores height
            }
            scale = GetRangeFalloffScale(near, Vu0::ToFloat(Vu0::Length(Vu0::Q(offset))));
            if (scale < weight) {
                weight = scale;
            }
        }
        RangeFalloffOwner* turn = (RangeFalloffOwner*)self->rotationFalloff;
        if (turn != 0) {
            follower = (TrackFollowAttachment*)self->driven;
            Mat3 rot;
            Mat3 rel;
            f32 scale;
            follower->vt->getRot(follower, 0.0f, &rot, 0);
            MultiplyMatrices3x3(&follower->owner->rot, &rot, &rel);
            scale = GetRangeFalloffScale(turn, Arccosine(GetMatrixRotationCosine((f32*)&rel)));
            if (scale < weight) {
                weight = scale;
            }
        }
        weight = ClampRange::Of(weight, 0.0f, 1.0f);
        if (weight < ANIM_TIME_EPSILON) {
            return;
        }
    }
    // The delay takes its part of dt first
    if (0.0f < self->delay) {
        f32 left = self->delay - dt;
        self->delay = left;
        if (left <= 0.0f) {
            dt = -left;
            self->delay = 0.0f;
        } else {
            dt = 0.0f;
        }
    }
    // Advance, run the events passed, apply the end mode and run the events again
    self->time = self->time + dt * self->speed * weight;
    stop = 0;
    looped = 0;
    ended = 0;
    RunAnimationEventsToTime(self, anim, &stop);
    if (stop != 0) {
        return;
    }
    if (ApplyAnimationLoopMode(self, &self->time, &self->speed) != 0) {
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            ended = 1;
            break;
        case ANIM_END_LOOP:
            looped = 1;
            self->nextEventIndex = self->speed <= 0.0f ? anim->timedCount : 0;
            break;
        }
    }
    RunAnimationEventsToTime(self, anim, &stop);
    if (stop != 0) {
        return;
    }
    // The roots may move again; a loop puts the followers of open curves back at their start
    for (i = 0; i < self->rootCount; i++) {
        ClearRootTries(((PlacedObject**)self->roots)[i]);
    }
    if (looped != 0) {
        for (follower = (TrackFollowAttachment*)self->followers.head; follower != 0; follower = (TrackFollowAttachment*)follower->playerLink.lo) {
            AnimationTrack* track = &anim->tracks[follower->index];
            if (track->pos != 0 && ((VectorKeyPositionCurve*)track->pos)->closed == 0 && (Attachment*)follower == follower->owner->positionAttachment) {
                Vec4 pos;
                Vec4 vec;
                follower->vt->getPos(follower, 0.0f, &pos, &vec);
                follower->owner->desc02()->setPosition(follower->owner, &pos);
                follower->owner->desc02()->setVelocity(follower->owner, &vec);
            }
            if (track->rot != 0 && ((KeyedRotationCurve*)track->rot)->closed == 0 && (Attachment*)follower == follower->owner->orientationAttachment) {
                Mat3 rot;
                Vec4 vec;
                follower->vt->getRot(follower, 0.0f, &rot, &vec);
                follower->owner->desc02()->setRotation(follower->owner, &rot);
                follower->owner->desc02()->setSpin(follower->owner, &vec);
            }
        }
    }
    if (ended != 0 || looped != 0) {
        NotifyAnimationPlayerCallbacks(self, ended != 0 ? ANIM_NOTICE_ENDED : ANIM_NOTICE_LOOPED, self);
    }
}

// Jumps a player to a time: time is absolute (mode 0), added to the current time (mode 1) or to the
// animation's length (modes 2 and 3), and speed is the new speed. It then runs the seek events (mode 3)
// or moves the event cursor, re-poses the listed attachments and stops the player if an event asked
// for it.
void SeekAnimationPlayer(AnimationPlayer* self, s32 mode, f32 time, f32 speed)
{
    s32 stop = 0;
    f32 target;
    switch (mode) {
    case ANIM_SEEK_ABSOLUTE:
        target = time;
        break;
    case ANIM_SEEK_RELATIVE:
        target = self->time + time;
        break;
    case ANIM_SEEK_FROM_END:
    case ANIM_SEEK_FROM_END_WITH_EVENTS:
        target = self->anim->length + time;
        break;
    }
    // Mode 3 runs the events passed on the way; the others only move the event cursor
    SetAnimationPlayerSpeed(self, speed);
    if (target == self->time) {
        return;
    }
    self->time = target;
    if (mode == ANIM_SEEK_FROM_END_WITH_EVENTS) {
        RunSeekAnimationEvents(self, self->anim, &stop);
    } else {
        SeekAnimationEventCursor(self);
    }
    ApplyListedPoseSources(self, 0);
    SettleListedPoseSources(self);
    if (stop != 0) {
        StopAnimationPlayer(self);
    }
}

// Applies each pose source of the player's list with the given flag.
void ApplyListedPoseSources(AnimationPlayer* self, s32 flag)
{
    ListFrame frame;
    TrackFollowAttachment* follower = (TrackFollowAttachment*)self->followers.head;
    while (follower) {
        ApplyPoseSource(follower, flag);
        follower = (TrackFollowAttachment*)follower->playerLink.lo;
    }
}

// Settles the modes of each pose source of the player's list.
void SettleListedPoseSources(AnimationPlayer* self)
{
    ListFrame frame;
    for (TrackFollowAttachment* follower = (TrackFollowAttachment*)self->followers.head; follower != 0; follower = (TrackFollowAttachment*)follower->playerLink.lo) {
        SettlePoseSourceModes(follower);
    }
}

// The time on a track's position curve, from t on, at which the point is level with the curve:
// where the point's offset from the curve's position turns from ahead of its direction to
// behind it (or back), unless the point is farther than the radius at t. A step of 0.2 either
// way brackets it, halving narrows the bracket to 0.05, and a linear step between its ends
// gives the time. The time, position and direction found are given where asked.
void RefineNearestAnimationPathTime(f32 end, f32 radius, AnimationTrack* track, PlacedObject* owner, Vec4* point, f32 t, f32* outT,
                   Vec4* outPos, Vec4* outDir)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 offset;
    Vec4 loPos;
    Vec4 hiPos;
    Vec4 loDir;
    Vec4 hiDir;
    f32 loT;
    f32 hiT;
    f32 loDot;
    f32 step;
    f32 hiDot;
    f32 dot;
    s32 behind;
    s32 far;

    track->pos->vt->eval(track->pos, owner, t, 1.0f, 0, &pos, &dir);
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
    far = radius * radius < Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
    if (!far) {
        dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
        if (!(__builtin_fabsf(dot) < ANIM_TIME_EPSILON)) {
            // Bracket the crossing with steps of 0.2 toward it
            if (0.0f < dot) {
                loDot = dot;
                Vu0::Q(loPos) = Vu0::Q(pos);
                Vu0::Q(loDir) = Vu0::Q(dir);
                step = 0.2f;
                loT = t;
                behind = 0;
            } else {
                Vu0::Q(hiPos) = Vu0::Q(pos);
                hiDot = dot;
                Vu0::Q(hiDir) = Vu0::Q(dir);
                hiT = t;
                step = -0.2f;
                behind = 1;
            }
            t = ClampRange::Of(t + step, 0.0f, end);
            for (;;) {
                track->pos->vt->eval(track->pos, owner, t, 1.0f, 0, &pos, &dir);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
                dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
                if (behind != 0) {
                    if (0.0f < dot || t == 0.0f) {
                        Vu0::Q(loPos) = Vu0::Q(pos);
                        loT = t;
                        Vu0::Q(loDir) = Vu0::Q(dir);
                        loDot = dot;
                        break;
                    }
                } else if (dot < 0.0f || end - ANIM_TIME_EPSILON < t) {
                    hiT = t;
                    hiDot = dot;
                    Vu0::Q(hiPos) = Vu0::Q(pos);
                    Vu0::Q(hiDir) = Vu0::Q(dir);
                    break;
                }
                t = ClampRange::Of(t + step, 0.0f, end);
            }
            // Halve the bracket down to 0.05
            while (0.05f < hiT - loT) {
                t = (hiT + loT) * 0.5f;
                track->pos->vt->eval(track->pos, owner, t, 1.0f, 0, &pos, &dir);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
                dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
                if (0.0f < dot) {
                    loT = t;
                    loDot = dot;
                    Vu0::Q(loPos) = Vu0::Q(pos);
                    Vu0::Q(loDir) = Vu0::Q(dir);
                } else {
                    Vu0::Q(hiPos) = Vu0::Q(pos);
                    hiT = t;
                    Vu0::Q(hiDir) = Vu0::Q(dir);
                    hiDot = dot;
                }
            }
            // Then a linear step between its ends
            f32 span = hiDot - loDot;
            if (ANIM_TIME_EPSILON < __builtin_fabsf(span)) {
                f32 blend = ClampRange::Of(hiDot / span, 0.0f, 1.0f);
                t = loT * blend + (1.0f - blend) * hiT;
                track->pos->vt->eval(track->pos, owner, t, 1.0f, 0, &pos, &dir);
            } else {
                t = loT;
                pos = loPos;
                dir = loDir;
            }
        }
    }
    if (outT != 0) {
        *outT = t;
    }
    if (outPos != 0) {
        *outPos = pos;
    }
    if (outDir != 0) {
        *outDir = dir;
    }
}

// Sets the playing speed to speed times the player's speed scale times the animation's output.
void SetAnimationPlayerSpeed(AnimationPlayer* self, f32 speed)
{
    self->speed = speed * self->speedScale * self->anim->out;
}

// Changes the speed scale while keeping the playing speed in step: the speed is divided by the old
// scale times the animation's output and set again through SetAnimationPlayerSpeed.
void SetAnimationPlayerSpeedScale(AnimationPlayer* self, f32 scale)
{
    f32 oldFactor = self->speedScale * self->anim->out;
    f32 baseSpeed = self->speed;
    if (oldFactor != 0.0f) {
        baseSpeed = baseSpeed / oldFactor;
    }
    self->speedScale = scale;

    SetAnimationPlayerSpeed(self, baseSpeed);
}

// Gives every attachment of the player's list the sort key and sorts the attachments of its owner
// again.
void SetAttachmentSortKeys(AnimationPlayer* self, s32 sortKey)
{
    ListFrame frame;
    TrackFollowAttachment* follower = (TrackFollowAttachment*)self->followers.head;
    while (follower != 0) {
        follower->key = sortKey;
        SortAttachments(follower->owner);
        follower = (TrackFollowAttachment*)follower->playerLink.lo;
    }
}

// Sends the notification to the player's object and then calls every callback registered on the
// player.
void NotifyAnimationPlayerCallbacks(AnimationPlayer* self, s32 kind, void* msg)
{
    BaseObject* object = (BaseObject*)self->object;
    if (object != 0) {
        object->desc->sendNotification(object, kind, msg);
    }
    QueuedCall* callback = self->callbacks;
    while (callback != 0) {
        QueuedCall* next = callback->next; // the callback may remove itself
        callback->notify(callback->arg, kind, msg);
        callback = next;
    }
}

// Registers a callback (notify and its argument arg) on the player.
void AddAnimationPlayerCallback(AnimationPlayer* self, void* notify, void* arg)
{
    AddCallbackNode(self->anim->world, (ObjectCallback**)&self->callbacks, notify, arg);
}

// Registers on the player the callback taken from the object slot points to, with slot as argument.
void AddAnimationPlayerRecordCallback(AnimationPlayer* self, PlacedObject** slot)
{
    AddCallbackNode(self->anim->world, (ObjectCallback**)&self->callbacks, (void*)(*slot)->pendingStartLink.prev, slot);
}

// Initialises the collider with anchors (3, 0, 3, 0) and no id.
void InitIdFilterObject(IdFilterObject* self)
{
    InitCollider(self);
    SetColliderAnchors(self, 3, 0, 3, 0);
    self->id = -1;
}

// Copies the collider and, for a root object, sets its contact-pair flags.
void CopyIdFilterObject(IdFilterObject* self, IdFilterObject* src)
{
    CopyCollider(self, src);
    if (self->parent == 0) {
        InitContactPairFlags(self->world, self);
    }
}

// IdFilterObject::mode: where the filter puts the objects it catches.
enum IdFilterMode {
    ID_FILTER_INACTIVE = 0,
    ID_FILTER_AT_POINT = 1,  // at its own position, taken from a point child
    ID_FILTER_AT_FOUND = 2,  // at the position of the object its id names
};

// Start of an id filter: either looks up the object its id names, or, with no id, takes the
// position of its single point child as a fixed point (and drops the child).
void StartIdFilterObject(IdFilterObject* self)
{
    StartPlacedObject(self);
    if (self->id != -1) {
        self->found = (PlacedObject*)FindFirstObjectByIdMode4(self->world, self->id, self);
        self->mode = ID_FILTER_AT_FOUND;
        return;
    }
    ListFrame walk;
    ListWalkBegin::Of(&walk, &self->children);
    PlacedObject* child = ListWalkNextPlaced::Of(&walk);
    if (child == 0 || IsObjectOfKind(child, CLASS_POINT_OBJECT) == 0) {
        g_activeListFrames = (ListFrame*)walk.prev;
        return;
    }
    if (ListWalkNextPlaced::Of(&walk) != 0) {
        g_activeListFrames = (ListFrame*)walk.prev; // more than one child
        return;
    }
    TransformPointBetweenFrames(self, 0, (Vec4*)&child->pendingStartLink, &self->pos);
    self->mode = ID_FILTER_AT_POINT;
    child->desc->removeFromParent(child);
    g_activeListFrames = (ListFrame*)walk.prev;
}

// Updates the collider and then, once a pending target exists, zeroes its velocity and spin and
// puts it at the filter's position (mode 1) or at the found object's position in world space (mode
// 2); the target then becomes the placed target.
void UpdateIdFilterObject(IdFilterObject* self, f32 dt)
{
    Quad4 location;
    PlacedObject* target;
    UpdateCollider(self, dt);
    if (self->pendingTarget != 0) {
        self->pendingTarget->desc02()->setVelocity(self->pendingTarget, (Vec4*)&g_zeroVector);
        self->pendingTarget->desc02()->setSpin(self->pendingTarget, (Vec4*)&g_zeroVector);
        switch (self->mode) {
        case ID_FILTER_AT_POINT:
            self->pendingTarget->desc02()->setPosition(self->pendingTarget, &self->pos);
            break;
        case ID_FILTER_AT_FOUND: {
            PlacedObject* found = self->found;
            TransformPointBetweenFrames((PlacedObject*)found->parent, 0, (Vec4*)&found->pendingStartLink, (Vec4*)&location);
            self->pendingTarget->desc02()->setPosition(self->pendingTarget, (Vec4*)&location);
            break;
        }
        }
        target = self->pendingTarget;
        self->pendingTarget = 0;
        self->placedTarget = target;
    }
}

// True when the filter lets key through: always when the two may contact (TestCollidersMayContact),
// else when key is listed (by object id or by class id), or, for a filter that does not accept the
// listed ones (acceptsListed 0), when it is not.
s32 TestIdFilterMatch(IdFilterObject* self, Collider* key)
{
    s32 listed;
    s32 i;
    s32 j;

    if (TestCollidersMayContact(self, key) != 0) {
        return 1;
    }
    for (i = 0; i < self->objectIds.count; i++) {
        if (MatchesObjectId(key, self->objectIds.items[i]) != 0) {
            break;
        }
    }
    if (i < self->objectIds.count) {
        listed = 1;
    } else {
        for (j = 0; j < self->classIds.count; j++) {
            if (IsObjectOfKind(key, self->classIds.items[j]) != 0) {
                break;
            }
        }
        listed = j < self->classIds.count;
    }
    if (self->acceptsListed != 0) {
        return listed;
    }
    return listed ^ 1;
}

// Called when something touches the filter object: fires script events 2 and 0x1D (with the other
// party's data), then, when it has a mode and no pending target, checks the distance from the
// placed target to the filter's location (its own position or a found node's).
// table holds the two parties' 64-byte entries; which is the filter's own one.
void HandleIdFilterObjectContact(IdFilterObject* self, u8* table, s32 which)
{
    Vec4 loc;
    u8* pairEntry;
    TriggerScriptEvent(self, 2, 0, 0);
    pairEntry = table + ((1 - which) << 6) + 4; // into the other party's entry
    TriggerScriptEvent(self, 0x1D, 1, &pairEntry);
    // The other party becomes the pending target, unless the placed target is still within twice
    // its radius of the filter's location: its own position (mode 1) or the found node's (mode 2)
    if (self->mode != 0) {
        if (self->pendingTarget == 0) {
            if (self->placedTarget != 0) {
                s32 close;
                switch (self->mode) {
                case ID_FILTER_AT_POINT:
                    *(Quad16*)&loc = *(Quad16*)&self->pos;
                    break;
                case ID_FILTER_AT_FOUND: {
                    PlacedObject* node = self->found;
                    TransformPointBetweenFrames((PlacedObject*)node->parent, 0, (Vec4*)&node->pendingStartLink, &loc);
                    break;
                }
                }
                f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(self->placedTarget->worldPos), Vu0::Q(loc))));
                close = distance <= ((Collider*)self->placedTarget)->outerRadius * 2.0f;
                if (close) {
                    return;
                }
            }
            // the other party's entry, computed again: keeping it in a local changes the register allocation
            self->pendingTarget = *(PlacedObject**)(table + ((1 - which) << 6));
        }
    }
}

// Appends an object id to the filter's list of object ids.
void AddIdFilterObjectId(IdFilterObject* self, s32 id)
{
    self->objectIds.items[self->objectIds.count++] = id;
}

// Appends a class id to the filter's list of class ids.
void AddIdFilterClassId(IdFilterObject* self, s32 classId) { self->classIds.items[self->classIds.count++] = classId; }

// StreamReader::sourceKind.
enum StreamSourceKind {
    STREAM_SOURCE_CLOSED = -1,
    STREAM_SOURCE_FILE = 0,
    STREAM_SOURCE_DISC = 1,
};

#define STREAM_CHUNK_SIZE 0x4000 // one half of the reader's double buffer
#define DISC_SECTOR_SIZE 2048

// Clears the reader and sets its buffer to the given memory rounded up to 64 bytes, with no file
// handle (-1).
StreamReader* InitStreamReader(StreamReader* self, u8* memory)
{
    self->sector = 0;
    self->buffer = ((sptr)memory + 0x3F) & -64;
    self->fileHandle = -1;
    self->pendingDest = 0;
    self->readyStart = 0;
    self->total = 0;
    self->remaining = 0;
    self->pendingLength = 0;
    self->usedLength = 0;
    self->readyLength = 0;
    return self;
}

// Closes the reader and, when bit 0 of flags is set, frees it.
void DestroyStreamReader(StreamReader* self, s32 flags)
{
    CloseStreamReader(self);
    if (flags & 1) FreeObjectMemory(self);
}

// Opens the sector stream from a pair of (first sector, byte count).
s32 OpenSectorStreamRange(StreamReader* self, KeyId* pair)
{
    return OpenSectorStream(self, pair->first, pair->second);
}

LINKER_REMNANT(func_0012FD98);

// Starts a stream of size bytes of disc data beginning at the given sector and starts reading its
// first chunk; always returns 1.
s32 OpenSectorStream(StreamReader *self, s32 sector, s32 size)
{
    self->sector = sector;
    sptr buffer = self->buffer;
    self->total = size;
    self->remaining = size;
    self->sourceKind = STREAM_SOURCE_DISC;
    self->readyStart = buffer;
    self->readyLength = 0;
    self->usedLength = 0;
    StartChunkRead(self);
    return 1;
}

// Closes the stream's source: the file for kind 0, or the pending disc read (cancelled and
// committed) for kind 1; the kind becomes -1.
void CloseStreamReader(StreamReader* self)
{
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        if (self->fileHandle >= 0) CloseFile(self->fileHandle);
        self->fileHandle = -1;
        break;
    case STREAM_SOURCE_DISC:
        if (IsReadPending(self)) {
            SyncDiscNCommand(0); // wait for the read in flight
            CommitChunk(self);
        }
        self->sector = 0;
        break;
    }
    self->sourceKind = STREAM_SOURCE_CLOSED;
}

// Starts reading the next chunk (at most 0x4000 bytes) of the stream into the half of its buffer
// that is not in use, from a file or from a disc sector by source kind; does nothing while a read
// is pending or nothing remains.
void StartChunkRead(StreamReader* self)
{
    if (IsReadPending(self) != 0) {
        return;
    }
    s32 size = self->remaining;
    if (size == 0) {
        return;
    }
    // A chunk of at most one half into the half of the buffer the ready data is not in
    s32 length = STREAM_CHUNK_SIZE;
    if (!(size >= STREAM_CHUNK_SIZE)) {
        length = size;
    }
    sptr dest = self->buffer;
    if (self->readyStart == dest) {
        dest += STREAM_CHUNK_SIZE;
    }
    self->pendingLength = length;
    self->pendingDest = dest;
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        ReadFile(self->fileHandle, (void*)dest, length);
        break;
    case STREAM_SOURCE_DISC:
        // whole sectors, rounded up
        StartLowLevelDiscReadUntilAccepted(self->sector, (s32)((u32)(length + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE), (void*)dest);
        break;
    }
}

// Whether a chunk read is under way.
s32 IsReadPending(StreamReader* self)
{
    return self->pendingLength != 0;
}

// Checks whether the stream reader's pending chunk read has finished (file control or disc sync, by
// source kind) and returns true when it has; an error from the disc cancels the pending read.
s32 PollChunkRead(StreamReader* self)
{
    s32 ready = 0;
    s32 failed = 0;
    // Only once the ready chunk is used up
    if (self->readyLength == self->usedLength && IsReadPending(self)) {
        switch (self->sourceKind) {
        case STREAM_SOURCE_FILE: {
            s32 status;
            failed = ControlFile(self->fileHandle, 1, (u32*)&status);
            ready = status == 0;
            break;
        }
        case STREAM_SOURCE_DISC:
            ready = SyncDiscNCommand(1) == 0; // 1: poll without waiting
            if (ready) failed = GetDiscError();
            break;
        }
    }
    if (failed) {
        self->pendingLength = 0;
        self->pendingDest = 0;
        ready = 0;
    }
    return ready;
}

// When the pending read has finished, makes its data the ready chunk: advances the sector, lowers
// the remaining count and resets the used length.
void CommitChunk(StreamReader* self)
{
    if (PollChunkRead(self) == 0) {
        return;
    }
    if (self->sourceKind == STREAM_SOURCE_DISC) {
        self->sector += self->pendingLength / DISC_SECTOR_SIZE;
    }
    s32 length = self->pendingLength;
    self->remaining -= length;
    self->readyLength = length;
    self->readyStart = self->pendingDest;
    self->pendingLength = 0;
    self->pendingDest = 0;
    self->usedLength = 0;
}

// Keeps a stream reader going: for a file source starts the next chunk and then commits the
// finished one, for a disc source commits first and then starts.
void PumpStreamReader(StreamReaderWindow* self)
{
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        StartChunkRead((StreamReader*)self);
        CommitChunk((StreamReader*)self);
        break;
    case STREAM_SOURCE_DISC:
        CommitChunk((StreamReader*)self);
        StartChunkRead((StreamReader*)self);
        break;
    }
}

// Counts count more bytes of the window as used.
void ConsumeStreamBytes(StreamReaderWindow* self, s32 count)
{
    self->usedLength += count;
}

// True when classId is the id of the object's class or of any of its parent classes.
s32 IsObjectOfKind(BaseObject* object, s32 classId)
{
    const BaseObjectDescriptor* desc = object->desc;
    while (desc != 0) {
        if (desc->id == classId) {
            return 1;
        }
        desc = (const BaseObjectDescriptor*)desc->parent;
    }
    return 0;
}

// Gives the object a keyed list if it has none and registers it as a root of the mark stacks.
void EnsureKeyedList(BaseObject* self)
{
    if (self->keyedList == 0) {
        void* list = NewKeyedList();
        self->keyedList = list;
        AddMarkRootList((MarkStacks*)g_markStacks, (KeyedScriptValueList*)list);
    }
}

// A property getter (FillObjectPropertyTable installs it): the object's class id.
void GetObjectClassId(BaseObject* self, s32* out)
{
    *out = self->desc->id;
}
