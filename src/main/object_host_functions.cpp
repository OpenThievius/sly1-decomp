// SPDX-License-Identifier: CC0-1.0
// 0x1000C8 to 0x112698 (.rodata from 0x248D80, .data from 0x2505D8): the script host functions
// on objects (each a tag 0x21 function taking its object, the argument count and the arguments)
// and FillObjectPropertyTable (func_00109488), which fills the property records of D_002505D8,
// this file's .data, with them and the property setters. Named after what it holds.
#include "common.h"
#include "asm_func.h"
#include "property_descriptor.h"
#include "script_value.h"
#include "shapes.h"
#include "base_object.h"
#include "placed_object.h"
#include "collider.h"
#include "switched_collider.h"
#include "attached_set.h"
#include "masked_collider.h"
#include "trigger_zone.h"
#include "zone_collider.h"
#include "object_set.h"
#include "timed_object.h"
#include "contact_tracker.h"
#include "child_group_object.h"
#include "target_follower.h"
#include "clockwerk_boss.h"
#include "counted_collider.h"
#include "lookup_object.h"
#include "effect_spawner.h"
#include "state_walker_group.h"
#include "scaling_volume.h"
#include "state_reset_object.h"
#include "step_sequence.h"
#include "camera.h"
#include "transform_object.h"
#include "object_sub_group.h"
#include "animation.h"
#include "state_graph.h"
#include "aim_blend_grid.h"
#include "object_pool.h"
#include "oscillator.h"
#include "entry_queue.h"
#include "mz_ruby_timeline.h"
#include "functions/arc_element.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/entry_queue.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/chicken_hunt.h"
#include "functions/hit_count_collider.h"
#include "functions/mode_walker.h"
#include "functions/movie_player.h"
#include "functions/object_cycler.h"
#include "functions/object_gatherer.h"
#include "functions/object_host_functions.h"
#include "functions/object_pool.h"
#include "functions/object_properties.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pair_controller.h"
#include "functions/path_follower.h"
#include "functions/path_speed_collider.h"
#include "functions/player.h"
#include "functions/player_mode.h"
#include "functions/player_path.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/target_follower.h"
#include "functions/timed_object.h"
#include "functions/tint_blend_collider.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/muggshot_boss.h"
#include "functions/clockwerk_boss.h"
#include "functions/zone_collider.h"
struct Animation;
struct MzRubyTimeline;
struct Agent;
struct SeekingAgent;
struct ColorFade;


// Types other files define, named by the parameters of their functions declared here.
struct InteractTarget;

// The kinds a property's arguments are read as (func_001C23B0's fourth argument): one word per
// argument, copied from the file's .rodata into the frame as one block.
struct Kinds2 { s32 k[2]; };
struct Kinds3 { s32 k[3]; };
struct Kinds4 { s32 k[4]; };
struct Kinds5 { s32 k[5]; };
struct Kinds6 { s32 k[6]; };


void SetStateTriggerStateFromMessage(StateTrigger* object, s32 mode);
void AddStateTriggerTableEntry(StateTrigger* object, s32 a1, s32 a2, s32 a3, s32 a4);
void ClearObjectRecordValues(PlacedObject* records);
void FadeInPlacedObject(Collider* self, f32 time);
void FadeOutPlacedObject(Collider* self, f32 time);
void* FindObjectAnimationPlayer(PlacedObject* self, s32 key);
void* FindObjectHandle(PlacedObject* self, s32 key);
void* FindTrackPlayer(PlacedObject* node);
void ClearAimHold(PlacedObject* self);
void SetAimHold(PlacedObject* self);
void SetValueAttachment(PlacedObject* self, s32 a, f32 x, f32 y);
void SetElementsScrollScale(PlacedObject* self, f32 a, f32 b);
void SetCrossfadeRatioDeep(PlacedObject* self, f32 value);
void StartSoundWithParams(PlacedObject* self, s32 value, U64P* src, f32 x, f32 y, f32 z);
void StopPlayingSound(PlacedObject* self);
void SetFollowObjects(PlacedObject* self, void* a1, void* a2);
AnimationPlayer* CreateAnimationPlayerReturned(Animation* self, BaseObject* owner, f32 fa, f32 fb, s32 flags);
void* FindOrCreateSeekedAnimationPlayer(void* self, BaseObject* key, s32 a2, s32 a3, f32 fa, f32 fb);
f32 GetAnimationMarkerTime(Animation* self, s32 key);
void StopAnimationPlayer(AnimationPlayer* self);
void ReleasePlayerAttachment(void* a0, s32 owner, s32 how);
void SeekAnimationPlayer(AnimationPlayer* self, s32 a, f32 x, f32 y);
struct ObjectGatherer;
void ApplyListedPoseSources(AnimationPlayer* a0, s32 flag);
s32 IsObjectOfKind(BaseObject* list, s32 key);
void AddSpawnRangeEntry(EffectSpawner* self, s32 a, s32 b, f32 x, f32 y, f32 z, f32 w);
void SetEffectSpawnerActiveFor(EffectSpawner* self, f32 f);
void SetEffectSpawnerActiveForever(EffectSpawner* self);
void SetEffectSpawnerInactive(EffectSpawner* self);
void SendEmptyMessage(MemberObject* a0);
void SendTwoVectorMessage(MemberObject* a0, s32 a1, s32 a2, Quad16* a3, Quad16* a4, f32 x, f32 y);
void AddRecordMemberRangeEntry(RecordMember* self, s32 a, s32 b, f32 x, f32 y, f32 z, f32 w);
void StartColorFade(ColorFade* a0);
s32 IsPointInsideObjectFaces(ScalingVolume* self, void* point);
void ForceAgentState(Agent* self, s32 mode, void* value);
void SetAgentStateClipId(Agent* self, s32 index, s32 value);
void SetAgentStateClip(Agent* self, s32 a, s32 b);
void* GetAgentStateClip(Agent* self, s32 index);
void AddAgentExtraClip(Agent* self, s32 a, s32 b);
void SetAgentSecondaryClipId(Agent* p, s32 a, s32 b);
void AddAgentAttackPart(Agent* self, s32 a, s32 b);
struct TargetVector;
void AddAgentClipGroup(Agent* self, s32 a1, s32 a2, s32 a3, s32 a4);
void SetAgentMainClip(Agent* self, void* value);
void AddPathFollowerEntry(PathFollower* self, void* item);
void AddPathFollowerActiveEntry(PathFollower* item, void* a, f32 x, f32 y, s32 b, s32 c);
void ResetPathFollower(PathFollower* st);
void SetCachedVoiceParamBuiltin(void* self, s32 a, s32 b);
s32 GetCachedVoiceParamBuiltin(void*,s32);
void RefreshCachedVoiceParamBuiltin(void* unused, s32 a1, s32 a2);
s32 IsLevelVisited(void* self, s32 obj);
s32 IsKeyFound(void* self, s32 obj);
s32 IsVaultOpened(void* self, s32 obj);
s32 IsSprintBeaten(void* self, s32 obj);
s32 IsKeyUnlocked(World* a0, s32 a1);
s32 IsVaultUnlocked(void* x, s32 v);
s32 IsSprintUnlocked(void* x, s32 v);
void SetEntrySlotValue(void* self, s32 obj, s32 key, s32 value);
s32 GetEntrySlotValue(void* self, s32 obj, s32 key);
s32 IsEpisodeVisited(void* x, s32 v);
s32 IsBossBeaten(void* self, s32 index);
s32 RecomputeSaveCompletion(void* self);
void ScatterRandomCoins(void* unused, s32 a, s32 b, void* c);
void AcquirePadSelectFlag(World* a0);
void ReleasePadSelectFlag(World* self);
void PopActiveSequenceElement(World* world);
void ShowPauseMenuPageWith(void* unused, s32 a1, s32 a2);
void ShowCountedScreenElement(World* self);
void HideCountedScreenElement(World* self);
s32 PushSoundLevelBuiltin(void* self, s32 p);
void RemoveSoundLevelBuiltin(void* unused, void* p);
void SetWorldFlagBit(World* self, s32 bit);
void ClearWorldFlagBit(World* self, s32 bit);


// The file's .rodata: the argument signatures its functions copy, in retail's order.
extern const s32 g_createScriptObjectCopyArgKinds[2] = { 0x2000, 0x2000 };
extern const s32 g_setScriptExtraObjectPropertyBoolArgKinds[2] = { 0x14, 0 };
extern const s32 g_setScriptExtraObjectPropertyIntArgKinds[2] = { 0x14, 5 };
extern const s32 g_setScriptExtraObjectPropertyFloatArgKinds[2] = { 0x14, 1 };
extern const s32 g_setScriptExtraObjectPropertyVectorBArgKinds[2] = { 0x14, 9 };
extern const s32 g_setScriptExtraObjectPropertyPairArgKinds[2] = { 0x14, 10 };
extern const s32 g_setScriptExtraObjectPropertyWordArgKinds[2] = { 0x14, 6 };
extern const s32 g_setScriptExtraObjectPropertyVectorAArgKinds[2] = { 0x14, 2 };
extern const s32 g_setScriptValueAttachmentArgKinds[4] = { 1, 1, 0x1000, 0 };
extern const s32 g_setScriptElementsScrollScaleArgKinds[2] = { 1, 1 };
extern const s32 g_startScriptSoundWithParamsArgKinds[6] = { 14, 1, 1, 1, 10, 0 };
extern const s32 g_setScriptTransformObjectKeyedValueArgKinds[4] = { 0, 6, 6, 6 };
extern const s32 g_createScriptAnimationPlayerArgKinds[4] = { 0x2000, 1, 1, 0x1000 };
extern const s32 g_findOrCreateScriptSeekedAnimationPlayerArgKinds[6] = { 0x2000, 0x1000, 1, 1, 0x1000, 0 };
extern const s32 g_seekScriptAnimationPlayerArgKinds[4] = { 0x1000, 1, 1, 0 };
extern const Kinds2 g_releaseScriptPlayerAttachmentArgKinds = { { 6, 0x1000 } };
extern const s32 g_addScriptSpawnRangeEntryArgKinds[6] = { 6, 6, 1, 1, 1, 1 };
extern const s32 g_sendScriptHoldingMemberTwoVectorMessageArgKinds[6] = { 0x1000, 0x2000, 2, 2, 1, 1 };
extern const s32 g_createScriptStateWalkerArgKinds[4] = { 0x2000, 6, 0x1000, 0 };
extern const s32 g_scatterScriptRandomCoinsArgKinds[4] = { 5, 5, 2, 0 };
extern const s32 g_setScriptIopChannel2SettingArgKinds[2] = { 0x1000, 5 };
extern const s32 g_setScriptEntrySlotValueArgKinds[4] = { 15, 6, 5, 0 };
extern const Kinds2 g_getScriptEntrySlotValueArgKinds = { { 0xF, 6 } };
extern const Kinds2 g_showScriptPauseMenuPageWithArgKinds = { { 0x1000, 0x2000 } };
extern const s32 g_setScriptCachedVoiceParamArgKinds[2] = { 5, 5 };
extern const s32 g_refreshScriptCachedVoiceParamArgKinds[2] = { 5, 0 };
extern const s32 g_setScriptCameraControllerSettingsArgKinds[4] = { 0x2000, 1, 1, 0 };
extern const s32 g_testScriptSphereInCameraViewArgKinds[4] = { 2, 1, 1, 0 };
extern const s32 g_setScriptAgentStateClipIdArgKinds[2] = { 0x1000, 6 };
extern const s32 g_addScriptAgentClipGroupArgKinds[4] = { 6, 6, 6, 6 };
extern const s32 g_setScriptAimBlendGridVectorArgKinds[4] = { 1, 1, 1, 0 };
extern const s32 g_addScriptObjectPoolEntryArgKinds[4] = { 6, 5, 0, 0 };
extern const s32 g_setScriptObjectPoolEntryCountArgKinds[2] = { 6, 5 };
extern const s32 g_addScriptOscillatorEntryVectorAArgKinds[4] = { 1, 1, 1, 1 };
extern const s32 g_addScriptPathFollowerActiveEntryArgKinds[6] = { 0x2000, 1, 1, 0x2000, 0x2000, 0 };
extern const s32 g_setScriptPathSpeedColliderPathArgKinds[2] = { 0x2000, 1 };
extern const s32 g_addScriptQueueEntryKind4ArgKinds[2] = { 6, 1 };
extern const s32 g_addScriptQueueEntryKind5ArgKinds[4] = { 6, 0x1000, 0x1000, 0 };
extern const s32 g_addScriptQueueEntryKind6ArgKinds[4] = { 6, 1, 0, 0 };
extern const s32 g_addScriptQueueEntryKind8ArgKinds[4] = { 6, 0x1000, 0, 0 };
extern const s32 g_addScriptQueueEntryKind9ArgKinds[2] = { 6, 0 };
extern const s32 g_addScriptMzRubyBossSyncedPlayerArgKinds[2] = { 0x2000, 5 };
extern const s32 g_appendScriptMzRubyTimelineNoteArgKinds[4] = { 5, 1, 0x1000, 0 };
extern const s32 g_appendScriptMzRubyTimelineScriptEventArgKinds[4] = { 5, 1, 6, 0 };
extern const s32 g_appendScriptMzRubyTimelineResponseStartArgKinds[2] = { 5, 1 };
extern const s32 g_setScriptPandaKingBossValuesArgKinds[4] = { 0x2000, 0x2000, 0x2000, 0 };
extern const s32 g_takeScriptCountedColliderTouchArgKinds[2] = { 0x2000, 0 };

// The file's .data: the property descriptors, filled at startup by func_00109488.
PropertyDescriptor g_objectPropertyDescriptors[1179];


// Script function: whether the object is of the given kind (class or one of its parents), as a
// bool.
ScriptValue* TestScriptObjectOfKind(ScriptValue* ret, void* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 7;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsObjectOfKind((BaseObject*)obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: puts the object's key on its owner's list (AddObjectKeyToOwner).
ScriptValue* AddScriptObjectKeyToOwner(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddObjectKeyToOwner(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the object's class method 3 (taking it out of play).
ScriptValue* RemoveScriptObjectFromParentList(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    obj->desc->m03(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the object's class method 2 (putting it into play).
ScriptValue* AddScriptObjectToParentList(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    obj->desc->m02(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: makes a copy of the object in the given world under the given parent, and
// gives the new object back as a pointer value.
ScriptValue* CreateScriptObjectCopy(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    World* o1;
    BaseObject* o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_createScriptObjectCopyArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValuePointerB(&q, CreateObjectCopy(obj, o1, o2));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the object's class method 0x15 to move it under the given parent.
ScriptValue* ReparentScriptObject(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    BaseObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    obj->desc->m15(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the object is the given object or lies under it, as a bool.
ScriptValue* TestScriptObjectDescendantOf(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    BaseObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 flag = IsObjectDescendantOf(obj, out);
    SetScriptValueBool(&q, flag);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the object's id (or its alias id) is the given id, as a bool.
ScriptValue* TestScriptObjectIdMatch(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 flag = MatchesObjectId(obj, out);
    SetScriptValueBool(&q, flag);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the extra property (id, bool) on the object.
ScriptValue* SetScriptExtraObjectPropertyBool(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyBoolArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetExtraObjectPropertyBool(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the extra property (id, int) on the object.
ScriptValue* SetScriptExtraObjectPropertyInt(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyIntArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetExtraObjectPropertyInt(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the extra property (id, float) on the object.
ScriptValue* SetScriptExtraObjectPropertyFloat(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 a;
    f32 b;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyFloatArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &a, &b);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetExtraObjectPropertyFloat(obj, a, b);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads an index and a vector from the arguments and stores the vector as that extra
// property of the object (SetExtraObjectPropertyVectorB); gives back the void script value.
ScriptValue* SetScriptExtraObjectPropertyVectorB(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    Quad16 vec;
    ScriptValue t;
    s32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyVectorBArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetExtraObjectPropertyVectorB(obj, out, &vec);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads an index and a vector from the arguments and stores its pair payload as that
// extra property of the object (SetExtraObjectPropertyPair); gives back the void script value.
ScriptValue* SetScriptExtraObjectPropertyPair(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    Quad16 vec;
    ScriptValue t;
    s32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyPairArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetExtraObjectPropertyPair(obj, out, &vec);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the extra property (id, word) on the object, stored as an int.
ScriptValue* SetScriptExtraObjectPropertyWord(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyWordArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetExtraObjectPropertyWord(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads an index and a vector from the arguments and stores it as that extra
// property of the object in the A form (SetExtraObjectPropertyVectorA); gives back the void
// script value.
ScriptValue* SetScriptExtraObjectPropertyVectorA(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    Quad16 vec;
    ScriptValue t;
    s32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptExtraObjectPropertyVectorAArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetExtraObjectPropertyVectorA(obj, out, &vec);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the value of each of the placed object's part records to -1.
ScriptValue* ClearScriptObjectRecordValues(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearObjectRecordValues(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the hold flag of the object's aim attachment.
ScriptValue* ClearScriptAimHold(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearAimHold(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the hold flag of the object's aim attachment.
ScriptValue* SetScriptAimHold(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAimHold(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads a mode, two floats (x, y) and passes them to SetValueAttachment, which
// creates the object's own value attachment on first use and stores mode, x and y in it.
ScriptValue* SetScriptValueAttachment(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    f32 o0;
    f32 o1;
    s32 o2;
    Kinds3* np;
    f32* o0p;
    f32* o1p;
    s32* o2p;
    InitScriptValue(&q);
    np = &kinds;
    o0p = &o0;
    o1p = &o1;
    o2p = &o2;
    kinds = *(Kinds3*)&g_setScriptValueAttachmentArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, np, o0p, o1p, o2p);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetValueAttachment(obj, o2, o0, o1);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the scroll scale (x, y) of the object's scrolling elements (those of kind
// 6).
ScriptValue* SetScriptElementsScrollScale(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    f32 x;
    f32 y;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptElementsScrollScaleArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &x, &y);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetElementsScrollScale(obj, x, y);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the crossfade ratio of the object's crossfade elements and, recursively,
// of its children's.
ScriptValue* SetScriptCrossfadeRatioDeep(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 f0;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &f0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetCrossfadeRatioDeep(obj, f0);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: starts a sound on the object from a sound id, three floats (outer range, inner
// range, base volume) and a vector (StartSoundWithParams), replacing the sound it was playing.
ScriptValue* StartScriptSoundWithParams(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds5 kinds;
    Quad16 vec;
    ScriptValue t;
    s32 i0;
    f32 f0, f1, f2;
    InitScriptValue(&q);
    kinds = *(Kinds5*)&g_startScriptSoundWithParamsArgKinds;
    StoreScriptArgumentsVa(&t, 5, args, &kinds, &i0, &f0, &f1, &f2, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    StartSoundWithParams(obj, i0, (U64P*)&vec, f0, f1, f2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: stops the sound the object is playing, if any.
ScriptValue* StopScriptPlayingSound(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    StopPlayingSound(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: fades the placed object in over the given time in seconds.
ScriptValue* FadeInScriptPlacedObject(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 f0;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &f0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    FadeInPlacedObject((Collider*)obj, f0);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: fades the placed object out over the given time in seconds (at once when it is
// 0).
ScriptValue* FadeOutScriptPlacedObject(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 f0;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &f0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)FadeOutPlacedObject((Collider*)obj, f0);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: finds the state walker of the object (with the given owner id, or any for -1)
// and gives it back as a pointer value.
ScriptValue* FindScriptObjectHandle(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValuePointerB(&q, FindObjectHandle(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: finds the animation player of the object (for the given animation id, or any
// for -1) and gives it back as a pointer value.
ScriptValue* FindScriptObjectAnimationPlayer(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 y;
    InitScriptValue(&q);
    s32* px = &kinds;
    s32* py = &y;
    *px = 6;
    StoreScriptArgumentsVa(&t, 1, args, px, py);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValuePointerB(&q, FindObjectAnimationPlayer(obj, y));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: looks from the object up through its parents for a position or orientation
// attachment that is a track pose source and gives back its animation player.
ScriptValue* FindScriptTrackPlayer(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValuePointerB(&q, FindTrackPlayer(obj));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the placed object's class method 0x1F to copy the frame of the other
// placed object.
ScriptValue* CopyScriptPlacedObjectFrame(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    PlacedObject* y;
    InitScriptValue(&q);
    s32* px = &kinds;
    PlacedObject** py = &y;
    *px = 0x2000;
    (void)StoreScriptArgumentsVa(&t, 1, args, px, py);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    obj->desc02()->m1F(obj, y);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the two objects the placed object follows (its position follower and its
// rotation follower).
ScriptValue* SetScriptFollowObjects(ScriptValue* ret, PlacedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    BaseObject* o1;
    BaseObject* o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_createScriptObjectCopyArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetFollowObjects(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the four bits of the collider's flags starting at bit 36 to the given
// value.
ScriptValue* SetScriptColliderFlagNibble36(ScriptValue* ret, Collider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 y;
    InitScriptValue(&q);
    s32* px = &kinds;
    s32* py = &y;
    *px = 0x1000;
    (void)StoreScriptArgumentsVa(&t, 1, args, px, py);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetColliderFlagNibble36(obj, y);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the point lies inside the collider (IsPointInsideCollider).
ScriptValue* TestScriptPointInsideCollider(ScriptValue* ret, Collider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Quad4 vec;
    ScriptValue t;
    s32 kinds;
    InitScriptValue(&q);
    kinds = 2;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 r = IsPointInsideCollider(obj, (Vec4*)&vec);
    SetScriptValueBool(&q, r);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four integers (a flag, two keys and a value) and upserts that entry in the
// transform object's keyed table (SetTransformObjectKeyedValue).
ScriptValue* SetScriptTransformObjectKeyedValue(ScriptValue* ret, TransformObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 r = SetTransformObjectKeyedValue(obj, o0, o1, o2, o3);
    (void)r;
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: places the player, or only the camera when there is none, at the arrival point
// (PlaceAtArrivalPoint).
ScriptValue* PlaceScriptAtArrivalPoint(ScriptValue* ret, TransformObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PlaceAtArrivalPoint((TransformSet*)obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: starts the finish of the object's sub group (StartObjectSubGroupFinish).
ScriptValue* StartScriptObjectSubGroupFinish(ScriptValue* ret, ObjectSubGroup* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    StartObjectSubGroupFinish(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: creates an animation player for an owner object from two floats and a flags word
// (CreateAnimationPlayerReturned) and gives the player back as the script's result.
ScriptValue* CreateScriptAnimationPlayer(ScriptValue* ret, Animation* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    BaseObject* o0;
    f32 o1;
    f32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)&g_createScriptAnimationPlayerArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    void* r = CreateAnimationPlayerReturned(obj, o0, o1, o2, o3);
    SetScriptValuePointerB(&q, r);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: finds the animation player of a key object or creates one, seeks it with the two
// floats given, and gives the player back as the script's result.
ScriptValue* FindOrCreateScriptSeekedAnimationPlayer(ScriptValue* ret, Animation* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds5 kinds;
    ScriptValue t;
    BaseObject* o1;
    s32 o2;
    f32 o3;
    f32 o4;
    s32 o5;
    InitScriptValue(&q);
    kinds = *(Kinds5*)&g_findOrCreateScriptSeekedAnimationPlayerArgKinds;
    (void)StoreScriptArgumentsVa(&t, 5, args, &kinds, &o1, &o2, &o3, &o4, &o5);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValuePointerB(&q, FindOrCreateSeekedAnimationPlayer(obj, o1, o2, o5, o3, o4));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: gives the time of the animation's marker with the given key as a float (0 if
// it has none).
ScriptValue* GetScriptAnimationMarkerTime(ScriptValue* ret, Animation* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 v;
    InitScriptValue(&q);
    kinds = 6;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &v);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    f32 r = GetAnimationMarkerTime(obj, v);
    SetScriptValueFloat(&q, r);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: moves an animation player's time by a mode, a time and a speed
// (SeekAnimationPlayer): mode 0 is absolute, 1 relative to the current time, 2 and 3 relative to
// the animation's length.
ScriptValue* SeekScriptAnimationPlayer(ScriptValue* ret, AnimationPlayer* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o0;
    f32 o1;
    f32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)&g_seekScriptAnimationPlayerArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SeekAnimationPlayer(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: stops the animation player (StopAnimationPlayer).
ScriptValue* StopScriptAnimationPlayer(ScriptValue* ret, void* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    StopAnimationPlayer((AnimationPlayer*)obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: applies every pose source on the animation player's list, with the given flag.
ScriptValue* ApplyScriptListedPoseSources(ScriptValue* ret, void* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 5;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ApplyListedPoseSources((AnimationPlayer*)obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: finds the animation player's attachment of the given owner and releases it in
// the given way.
ScriptValue* ReleaseScriptPlayerAttachment(ScriptValue* ret, void* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = g_releaseScriptPlayerAttachmentArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)ReleasePlayerAttachment(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the found flag of the attached set's tracked nodes.
ScriptValue* ClearScriptAttachedSetTrackedNodes(ScriptValue* ret, AttachedSet* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearAttachedSetTrackedNodes(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the masked collider's class method 0x48 (its activation).
ScriptValue* HandleScriptMaskedColliderActivation(ScriptValue* ret, MaskedCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    obj->desc20()->m48(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four integers and sets that entry of the trigger zone's zone table
// (SetTriggerZoneEntry).
ScriptValue* SetScriptTriggerZoneEntry(ScriptValue* ret, TriggerZone* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetTriggerZoneEntry(obj, o0, o1, o2, o3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four integers and sets that entry of the zone collider's zone table
// (SetZoneColliderEntry).
ScriptValue* SetScriptZoneColliderEntry(ScriptValue* ret, ZoneCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetZoneColliderEntry(obj, o0, o1, o2, o3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: makes the switched collider the active one unless it already is.
ScriptValue* ActivateScriptSwitchedColliderUnlessActive(ScriptValue* ret, SwitchedCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ActivateSwitchedColliderUnlessActive(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: asks the switched collider's class (method 0x4B) whether the given request is
// blocked, and gives the answer as a bool.
ScriptValue* TestScriptImmuneToHit(ScriptValue* ret, SwitchedCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 flag = obj->desc05()->m4B(obj, out);
    SetScriptValueBool(&q, flag);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the state trigger's state from a message value, mapping 0, 1 and 2 to its
// states 2, 0 and 1 and ignoring others.
ScriptValue* SetScriptStateTriggerStateFromMessage(ScriptValue* ret, StateTrigger* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetStateTriggerStateFromMessage(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four integers and upserts them as an entry of the state trigger's table of
// at most 8 entries (AddStateTriggerTableEntry).
ScriptValue* AddScriptStateTriggerTableEntry(ScriptValue* ret, StateTrigger* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddStateTriggerTableEntry(obj, o0, o1, o2, o3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the timed object's class method 0x49 with the given mode, when the class
// has it.
ScriptValue* SetScriptTimedObjectMode(ScriptValue* ret, TimedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    void (*fn)(TimedObject*, s32) = obj->desc30()->m49;
    if (fn != 0) {
        fn(obj, out);
    }
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the timed object's class method 0x4A (ending it) when the class has it.
ScriptValue* RequestScriptTimedObjectEnd(ScriptValue* ret, TimedObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    void (*fn)(TimedObject*) = obj->desc30()->m4A;
    if (fn != 0) {
        fn(obj);
    }
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the timed group's fade rate so a fade in takes the given time in seconds.
ScriptValue* SetScriptTimedGroupFadeInTime(ScriptValue* ret, TimedGroup* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 out;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetTimedGroupFadeInTime(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the timed group's fade rate so a fade out takes the given time in
// seconds.
ScriptValue* SetScriptTimedGroupFadeOutTime(ScriptValue* ret, TimedGroup* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 out;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetTimedGroupFadeOutTime(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: keeps the effect spawner active for the given time in seconds from now.
ScriptValue* SetScriptEffectSpawnerActiveFor(ScriptValue* ret, EffectSpawner* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 out;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetEffectSpawnerActiveFor(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: keeps the effect spawner active with no end (SetEffectSpawnerActiveForever).
ScriptValue* SetScriptEffectSpawnerActiveForever(ScriptValue* ret, EffectSpawner* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetEffectSpawnerActiveForever(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: ends the effect spawner's activity (its end time becomes -1).
ScriptValue* SetScriptEffectSpawnerInactive(ScriptValue* ret, EffectSpawner* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetEffectSpawnerInactive(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads two integers and four floats and adds them as a range entry to the effect
// spawner's own spawn record (AddSpawnRangeEntry).
ScriptValue* AddScriptSpawnRangeEntry(ScriptValue* ret, EffectSpawner* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds6 kinds;
    ScriptValue t;
    s32 i0, i1;
    f32 f0, f1, f2, f3;
    InitScriptValue(&q);
    kinds = *(Kinds6*)&g_addScriptSpawnRangeEntryArgKinds;
    (void)StoreScriptArgumentsVa(&t, 6, args, &kinds, &i0, &i1, &f0, &f1, &f2, &f3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddSpawnRangeEntry(obj, i0, i1, f0, f1, f2, f3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads two integers and four floats and adds them as a range entry to the record
// member's spawn record (AddRecordMemberRangeEntry); same arguments as AddScriptSpawnRangeEntry.
ScriptValue* AddScriptRecordMemberRangeEntry(ScriptValue* ret, RecordMember* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds6 kinds;
    ScriptValue t;
    s32 i0, i1;
    f32 f0, f1, f2, f3;
    InitScriptValue(&q);
    kinds = *(Kinds6*)&g_addScriptSpawnRangeEntryArgKinds;
    (void)StoreScriptArgumentsVa(&t, 6, args, &kinds, &i0, &i1, &f0, &f1, &f2, &f3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddRecordMemberRangeEntry(obj, i0, i1, f0, f1, f2, f3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sends an empty (cleared 0x50 byte) message to the object through its class
// method 0x1B; used for the object of class 0xC7A.
ScriptValue* SendScriptHoldingMemberEmptyMessage(ScriptValue* ret, HoldingMember* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SendEmptyMessage(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads two integers, two vectors and two floats and sends them as a two-vector
// message to the member object (SendTwoVectorMessage); same arguments as the C78 version.
ScriptValue* SendScriptHoldingMemberTwoVectorMessage(ScriptValue* ret, HoldingMember* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds6 kinds;
    Quad4 vec0;
    Quad4 vec1;
    ScriptValue t;
    s32 i0;
    s32 i1;
    f32 f0;
    f32 f1;

    InitScriptValue(&q);
    s32* pi0 = &i0;
    s32* pi1 = &i1;
    kinds = *(Kinds6*)&g_sendScriptHoldingMemberTwoVectorMessageArgKinds;
    (void)StoreScriptArgumentsVa(&t, 6, args, &kinds, pi0, pi1, &vec0, &vec1, &f0, &f1);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SendTwoVectorMessage(obj, i0, i1, (Quad16*)&vec0, (Quad16*)&vec1, f0, f1);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sends an empty (cleared 0x50 byte) message to the object through its class
// method 0x1B; used for the object of class 0xC78.
ScriptValue* SendScriptMemberGroupEmptyMessage(ScriptValue* ret, MemberGroup* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SendEmptyMessage(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads two integers, two vectors and two floats and sends them as a two-vector
// message to the member group (SendTwoVectorMessage); same arguments as the C7A version.
ScriptValue* SendScriptMemberGroupTwoVectorMessage(ScriptValue* ret, MemberGroup* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds6 kinds;
    Quad4 vec0;
    Quad4 vec1;
    ScriptValue t;
    s32 i0;
    s32 i1;
    f32 f0;
    f32 f1;

    InitScriptValue(&q);
    kinds = *(Kinds6*)&g_sendScriptHoldingMemberTwoVectorMessageArgKinds;
    (void)StoreScriptArgumentsVa(&t, 6, args, &kinds, &i0, &i1, &vec0, &vec1, &f0, &f1);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SendTwoVectorMessage(obj, i0, i1, (Quad16*)&vec0, (Quad16*)&vec1, f0, f1);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: creates a state walker on a state graph from an object, a start entry id and a
// player flags word (CreateStateWalker) and gives the walker back as the script's result.
ScriptValue* CreateScriptStateWalker(ScriptValue* ret, StateGraph* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds3*)&g_createScriptStateWalkerArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    void* v = CreateStateWalker(obj, (void*)o1, o2, o3);
    SetScriptValuePointerB(&q, v);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: destroys the state walker, stopping its animation player and taking it off its
// lists.
ScriptValue* DestroyScriptStateWalker(ScriptValue* ret, void* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    DestroyStateWalker((StateWalker*)obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: scatters a random number of objects (between the two integers) around a point
// given as a vector (ScatterRandomCoins).
ScriptValue* ScatterScriptRandomCoins(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    Quad4 vec;
    ScriptValue t;
    s32 a;
    s32 b;
    InitScriptValue(&q);
    kinds = *(Kinds3*)&g_scatterScriptRandomCoinsArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &a, &b, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ScatterRandomCoins(obj, a, b, &vec);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the IOP channel 2 setting (index, value) as the world's only one.
ScriptValue* SetScriptIopChannel2Setting(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptIopChannel2SettingArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetIopChannel2Setting(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an IOP channel 2 setting (index, value) to the world's list, which holds
// up to four.
ScriptValue* PushScriptIopChannel2Setting(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_setScriptIopChannel2SettingArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)PushIopChannel2Setting(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: removes the last IOP channel 2 setting of the world's list and applies the one
// before it (nothing when only one is left).
ScriptValue* PopScriptIopChannel2Setting(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PopIopChannel2Setting(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether bit 0x1 of the level entry's word is set, as a bool.
ScriptValue* IsScriptLevelVisited(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsLevelVisited(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether bit 0x2 of the level entry's word is set, as a bool.
ScriptValue* IsScriptKeyFound(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsKeyFound(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether bit 0x4 of the level entry's word is set, as a bool.
ScriptValue* IsScriptVaultOpened(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsVaultOpened(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether bit 0x8 of the level entry's word is set, as a bool.
ScriptValue* IsScriptSprintBeaten(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsSprintBeaten(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the entry has a one-bit requirement (its flag 2) and the current entry
// has bit 1 set, as a bool.
ScriptValue* IsScriptKeyUnlocked(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsKeyUnlocked(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the entry has a two-bit requirement (its flag 4) and the current entry
// has all of its two low bits set, as a bool.
ScriptValue* IsScriptVaultUnlocked(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsVaultUnlocked(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the entry has a three-bit requirement (its flag 8) and the current
// entry has all of its three low bits set, as a bool.
ScriptValue* IsScriptSprintUnlocked(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0xF;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsSprintUnlocked(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: sets a value in one of the four slots of a level entry's slot table, keyed by the
// middle argument (SetEntrySlotValue).
ScriptValue* SetScriptEntrySlotValue(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds3*)&g_setScriptEntrySlotValueArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetEntrySlotValue(obj, o1, o2, o3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: gives the value of the slot with the given key in a level entry's four slots
// (0 if none).
ScriptValue* GetScriptEntrySlotValue(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_getScriptEntrySlotValueArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 r = GetEntrySlotValue(obj, out1, out2);
    SetScriptValueInt(&q, r);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether an episode has been visited (IsEpisodeVisited), as a bool.
ScriptValue* IsScriptEpisodeVisited(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsEpisodeVisited(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether an episode's boss is beaten (IsBossBeaten), as a bool.
ScriptValue* IsScriptBossBeaten(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsBossBeaten(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: gives the save data's completion percentage as an int.
ScriptValue* RecomputeScriptSaveCompletion(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueInt(&q, RecomputeSaveCompletion(obj));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: pops the element stack when a step sequence is active and in mode 1 or 2 (and
// not in state 4).
ScriptValue* PopScriptActiveSequenceElement(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PopActiveSequenceElement(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: shows the pause menu's page with the given layer page and value.
ScriptValue* ShowScriptPauseMenuPageWith(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_showScriptPauseMenuPageWithArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ShowPauseMenuPageWith(obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds one hold on the letterbox screen element, which is shown by the first
// hold.
ScriptValue* ShowScriptCountedScreenElement(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ShowCountedScreenElement(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: removes one hold on the letterbox screen element, which is hidden when none is
// left.
ScriptValue* HideScriptCountedScreenElement(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    HideCountedScreenElement(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: pushes a sound level and gives back its handle as an int.
ScriptValue* PushScriptSoundLevel(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 5;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 v = PushSoundLevelBuiltin(obj, out);
    SetScriptValueInt(&q, v);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: removes the sound level whose handle PushScriptSoundLevel gave, and recomputes
// the level.
ScriptValue* RemoveScriptSoundLevel(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    void* out; // the handle PushScriptSoundLevel gave the script as an integer
    InitScriptValue(&q);
    kinds = 0x5;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    RemoveSoundLevelBuiltin(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets a cached voice parameter (index, value).
ScriptValue* SetScriptCachedVoiceParam(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptCachedVoiceParamArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetCachedVoiceParamBuiltin(obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: gives the cached voice parameter with the given index as an int.
ScriptValue* GetScriptCachedVoiceParam(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 5;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 v = GetCachedVoiceParamBuiltin(obj, out);
    SetScriptValueInt(&q, v);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: refreshes a cached voice parameter (index, value).
ScriptValue* RefreshScriptCachedVoiceParam(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    Kinds2* pp;
    s32* o1;
    s32* o2;
    InitScriptValue(&q);
    pp = &kinds;
    o1 = &out1;
    o2 = &out2;
    kinds = *(Kinds2*)g_refreshScriptCachedVoiceParamArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, pp, o1, o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    RefreshCachedVoiceParamBuiltin(obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds one hold on the pad select flag (flag 2), which is set by the first hold.
ScriptValue* AcquireScriptPadSelectFlag(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AcquirePadSelectFlag(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: removes one hold on the pad select flag (flag 2), which is cleared when none
// is left.
ScriptValue* ReleaseScriptPadSelectFlag(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ReleasePadSelectFlag(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears bit number n of the world's flag bits.
ScriptValue* ClearScriptWorldFlagBit(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearWorldFlagBit(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets bit number n of the world's flag bits.
ScriptValue* SetScriptWorldFlagBit(ScriptValue* ret, World* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetWorldFlagBit(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: pushes a value on the camera's control stack.
ScriptValue* PushScriptCameraStackValue(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PushCameraStackValue(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: pops the camera's control stack and gives the value as an int.
ScriptValue* PopScriptCameraStackValue(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueInt(&q, PopCameraStackValue(obj));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: gives the top value of the camera's control stack as an int without popping
// it.
ScriptValue* PeekScriptCameraStackValue(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 v = PeekCameraStackValue(obj);
    SetScriptValueInt(&q, v);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: sets the camera controller's value and two float settings, the second being a size
// override (SetCameraControllerSettings).
ScriptValue* SetScriptCameraControllerSettings(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o0;
    f32 o1;
    f32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_setScriptCameraControllerSettingsArgKinds;
    StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetCameraControllerSettings(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: records the current game time as the camera's swing start time.
ScriptValue* RecordScriptCameraTimestamp(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    RecordCameraTimestamp(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: asks the camera to snap, with mode 0.
ScriptValue* RequestScriptPlainCameraSnap(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    RequestPlainCameraSnap(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: tests a sphere (a point vector, a radius and a second float) against the camera's
// view planes and gives back a boolean script value (IsSphereInCameraView).
ScriptValue* TestScriptSphereInCameraView(ScriptValue* ret, Camera* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    Quad4 vec;
    ScriptValue t;
    f32 fx;
    f32 fy;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_testScriptSphereInCameraViewArgKinds;
    StoreScriptArgumentsVa(&t, 3, args, &kinds, &vec, &fx, &fy);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsSphereInCameraView(obj, (Vec4*)&vec, fx, fy));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: pushes a camera controller (kind 7) for the object unless it already has one.
ScriptValue* PushScriptObjectCameraController(ScriptValue* ret, LookupObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PushObjectCameraController(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: removes the camera controllers (0xB and kind 7) the object pushed, if it has
// one.
ScriptValue* RemoveScriptObjectCameraController(ScriptValue* ret, LookupObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    RemoveObjectCameraController(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the found flag of the contact tracker's record.
ScriptValue* ClearScriptTrackedNodes(ScriptValue* ret, ContactTracker* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearTrackedNodes(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: collects the clue bottle (CallCollectClueBottle).
ScriptValue* CollectScriptClueBottle(ScriptValue* ret, ClueBottle* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    CallCollectClueBottle(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the clip id of the agent's state slot (index, id), if the index is a
// valid slot.
ScriptValue* SetScriptAgentStateClipId(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAgentStateClipId((Agent*)obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the agent's state slot (index, id) and looks up the clip for it (none for
// -1).
ScriptValue* SetScriptAgentStateClip(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptAgentStateClipIdArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAgentStateClip(obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: gives the clip of the agent's state slot with the given index as a pointer
// value (0 for an invalid slot).
ScriptValue* GetScriptAgentStateClip(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x1000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValuePointerB(&q, GetAgentStateClip(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four integers and appends them as a clip group of the agent
// (AddAgentClipGroup, at most 8).
ScriptValue* AddScriptAgentClipGroup(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_addScriptAgentClipGroupArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddAgentClipGroup(obj, o0, o1, o2, o3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a mesh key (key, message kind) to the agent, which holds up to four.
ScriptValue* AddScriptAgentAttackPart(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)&g_releaseScriptPlayerAttachmentArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddAgentAttackPart(obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an extra clip (mask, id) to the agent, which holds up to four.
ScriptValue* AddScriptAgentExtraClip(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 out1;
    s32 out2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &out1, &out2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddAgentExtraClip(obj, out1, out2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: forces the agent into a state (mode, value); a mode of -1 ends the forcing.
ScriptValue* ForceScriptAgentState(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    void* o2;
    InitScriptValue(&q);
    kinds = g_showScriptPauseMenuPageWithArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ForceAgentState(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the id of the agent's secondary clip slot (index, id), if the index is
// valid.
ScriptValue* SetScriptAgentSecondaryClipId(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    Kinds2* kp;
    s32* o1p;
    s32* o2p;
    InitScriptValue(&q);
    kp = &kinds;
    o1p = &o1;
    o2p = &o2;
    kinds = *(Kinds2*)g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, kp, o1p, o2p);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAgentSecondaryClipId(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: calls the agent's class method 0x61, which steers it along its path.
ScriptValue* SteerScriptAgentAlongPath(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ((void (*)(void*))obj->desc08()->m61)(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the agent's main clip, stopping the animation player of the old one.
ScriptValue* SetScriptAgentMainClip(ScriptValue* ret, Agent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    void* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAgentMainClip(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the id of the flashlight guard's look entry (index, id).
ScriptValue* SetScriptFlashlightAgentLookId(ScriptValue* ret, FlashlightAgent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetFlashlightAgentLookId(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: starts the child group's blast delay of the given number of seconds
// (StartChildGroupDelay).
ScriptValue* StartScriptChildGroupDelay(ScriptValue* ret, ChildGroupObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 out;
    InitScriptValue(&q);
    kinds = 1;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)StartChildGroupDelay(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: applies the child group's blast (ApplyChildGroupRepulsion).
ScriptValue* StepScriptChildGroupObject(ScriptValue* ret, ChildGroupObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ApplyChildGroupRepulsion(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: launches the player toward a target vector on a ballistic path and sets its jump
// state (PlacePlayerOnGround); the two floats are the launch angle and a jump-speed scale.
ScriptValue* PlaceScriptPlayerOnGround(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    Quad4 vec;
    ScriptValue t;
    f32 fx;
    f32 fy;
    Kinds3* kp;
    Quad4* vecp;
    f32* fxp;
    f32* fyp;
    InitScriptValue(&q);
    kp = &kinds;
    vecp = &vec;
    fxp = &fx;
    fyp = &fy;
    kinds = *(Kinds3*)g_testScriptSphereInCameraViewArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, kp, vecp, fxp, fyp);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PlacePlayerOnGround(obj, &vec, fx, fy);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: when the player is in state 3 or 7, releases it to state 2
// (DropPlayerFromHold).
ScriptValue* DropScriptPlayerFromHold(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    DropPlayerFromHold(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: does nothing with its argument; the player is not changed.
ScriptValue* IgnoreScriptPlayerArgument(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    IgnorePlayerArgument(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: binds the player to the given path object (SetPlayerPath), a climbable target
// vector by the fields it reads (the class is not checked) [inference].
ScriptValue* SetScriptPlayerPath(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    TargetVector* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetPlayerPath(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: puts the player into state 11 when the flag is set and into state 0 when it is
// clear.
ScriptValue* SetScriptPlayerScripted(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetPlayerScripted(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: when the value changes, seeks the animation of every class 0x105 object to its
// start (value nonzero) or its end (value 0).
ScriptValue* SetScriptStunActive(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetStunActive(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: puts the player's stand-in object into play (SwapInPlayerStandIn).
ScriptValue* SwapInScriptPlayerStandIn(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SwapInPlayerStandIn(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: queues the other object as the player's walker activation, unless the player
// is in state 9 or the other's state walker is not at (and not heading elsewhere from) key 0x22E.
ScriptValue* QueueScriptPlayerWalkerActivation(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    StateWalkerGroup* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)QueuePlayerWalkerActivation(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: queues the target as the player's first activation, unless the player is in
// state 9 or the target's mode is not 0.
ScriptValue* QueueScriptPlayerFirstActivation(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    InteractTarget* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)QueuePlayerFirstActivation(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: queues the target as the player's second activation, under the same conditions
// as the first.
ScriptValue* QueueScriptPlayerSecondActivation(ScriptValue* ret, Player* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    InteractTarget* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    QueuePlayerSecondActivation(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: sets the aim blend grid's blend vector from three floats (SetAimBlendGridVector).
ScriptValue* SetScriptAimBlendGridVector(ScriptValue* ret, AimBlendGrid* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    f32 o0;
    f32 o1;
    f32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_setScriptAimBlendGridVectorArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAimBlendGridVector(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: sets the aim blend grid's blend vector from three floats and marks that a second
// vector is present (SetAimBlendGridVectorFlagged).
ScriptValue* SetScriptAimBlendGridVectorFlagged(ScriptValue* ret, AimBlendGrid* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    f32 o0;
    f32 o1;
    f32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_setScriptAimBlendGridVectorArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetAimBlendGridVectorFlagged(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the holder's count of collected items and its flag.
ScriptValue* ResetScriptCollectedItems(ScriptValue* ret, PooledHolder* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ResetCollectedItems(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: records that the player collected the given item (RecordCollectedItem): a kind
// 7 object sets a flag, a kind 0x41 object goes on a list of collected items.
ScriptValue* CollectScriptItem(ScriptValue* ret, PooledHolder* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    BaseObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    RecordCollectedItem(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an id to the contact list object's first list, which holds up to four.
ScriptValue* AddScriptContactListId(ScriptValue* ret, ContactListObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddContactListId(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind to the contact list object's second list, which holds up to four.
ScriptValue* AddScriptContactListKind(ScriptValue* ret, ContactListObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 7;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddContactListKind(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four integers and upserts them as an entry of the state reset object's keyed
// table (AddStateResetEntry).
ScriptValue* AddScriptStateResetEntry(ScriptValue* ret, StateResetObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 r = AddStateResetEntry(obj, o0, o1, o2, o3);
    (void)r;
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: makes the target follower the current one (SetCurrentTargetFollower).
ScriptValue* SetScriptCurrentTargetFollower(ScriptValue* ret, TargetFollower* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetCurrentTargetFollower(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the current target follower (ClearCurrentTargetFollower).
ScriptValue* ClearScriptCurrentTargetFollower(ScriptValue* ret, TargetFollower* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearCurrentTargetFollower(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads an id, a count and two flag bits and adds them as an item of the object pool
// (AddObjectPoolEntry).
ScriptValue* AddScriptObjectPoolEntry(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_addScriptObjectPoolEntryArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &o0, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddObjectPoolEntry(obj, o0, o1, o2, o3);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets flag 2 (enabled) on the pool entry with the given key.
ScriptValue* EnableScriptObjectPoolEntry(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    EnableObjectPoolEntry(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears flag 2 (enabled) on the pool entry with the given key.
ScriptValue* DisableScriptObjectPoolEntry(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    DisableObjectPoolEntry(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the count of the pool entry with the given key, limited to its total.
ScriptValue* SetScriptObjectPoolEntryCount(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptObjectPoolEntryCountArgKinds;
    StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetObjectPoolEntryCount(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: has the object pool pick the next item to release (ChooseObjectPoolItem).
ScriptValue* ChooseScriptObjectPoolItem(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ChooseObjectPoolItem(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: releases the pool's chosen object (LaunchChosenPoolObject) and gives back a
// bool.
ScriptValue* ReleaseScriptObjectPoolItem(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    s32 flag = LaunchChosenPoolObject(obj, out);
    SetScriptValueBool(&q, flag);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the pool's placement record (0x80 bytes at 0x60) and sets its matrix to
// the identity.
ScriptValue* ResetScriptObjectPoolLaunch(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ResetObjectPoolLaunch(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: resets the pool's release record to its defaults (cleared, with a scale of 1
// and a distance limit of 20000).
ScriptValue* ResetScriptObjectPoolTarget(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ResetObjectPoolTarget(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: clears the pool's heading record (0x18 bytes at 0x150).
ScriptValue* ClearScriptObjectPoolHeading(ScriptValue* ret, ObjectPool* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ClearObjectPoolHeading(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the step sequence's mode to 1.
ScriptValue* SetScriptStepSequenceModeOne(ScriptValue* ret, StepSequence* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetStepSequenceModeOne(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the step sequence's mode to 2 (the one with the camera).
ScriptValue* SetScriptStepSequenceCameraMode(ScriptValue* ret, StepSequence* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetStepSequenceCameraMode(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a target (level entry key, kind) to the step sequence, which holds up to
// four.
ScriptValue* AddScriptSequenceExtraTarget(ScriptValue* ret, StepSequence* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    u32 o2;
    InitScriptValue(&q);
    kinds = g_getScriptEntrySlotValueArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddSequenceExtraTarget(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: has the step sequence choose the state it starts in (ChooseStepSequenceState).
ScriptValue* ChooseScriptStepSequenceState(ScriptValue* ret, StepSequence* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ChooseStepSequenceState(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the step sequence back to state 0 unless it is in state 1 or 3.
ScriptValue* ResetScriptStepSequence(ScriptValue* ret, StepSequence* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ResetStepSequence(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: queues the state walker group as the player's walker activation, when there is
// a player.
ScriptValue* QueueScriptWalkerActivationOnPlayer(ScriptValue* ret, StateWalkerGroup* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    QueueWalkerActivationOnPlayer(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an entry that oscillates along the X axis to the oscillator and makes it
// the current one.
ScriptValue* AddScriptOscillatorXEntry(ScriptValue* ret, Oscillator* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddOscillatorXEntry(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an entry that oscillates in the Y and Z plane (axes Y and Z) to the
// oscillator and makes it the current one.
ScriptValue* AddScriptOscillatorYZEntry(ScriptValue* ret, Oscillator* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddOscillatorYZEntry(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four floats and appends them as a vector to the A list of the oscillator's
// entry (AddOscillatorEntryVectorA).
ScriptValue* AddScriptOscillatorEntryVectorA(ScriptValue* ret, Oscillator* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_addScriptOscillatorEntryVectorAArgKinds;
    (void)StoreScriptArgumentsVa(&t, 4, args, &kinds, &x, &y, &z, &w);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddOscillatorEntryVectorA(obj, x, y, z, w);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads four floats and appends them as a vector to the B list of the oscillator's
// entry (AddOscillatorEntryVectorB).
ScriptValue* AddScriptOscillatorEntryVectorB(ScriptValue* ret, Oscillator* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_addScriptOscillatorEntryVectorAArgKinds;
    StoreScriptArgumentsVa(&t, 4, args, &kinds, &x, &y, &z, &w);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddOscillatorEntryVectorB(obj, x, y, z, w);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: takes the next phase of the world 2 boss: lowers the gauge count, changes the
// agent state to the phase's and sets the walker target.
ScriptValue* AdvanceScriptMuggshotBossPhase(ScriptValue* ret, MuggshotBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AdvanceMuggshotBossPhase(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a key to record number index (of 0x2C bytes) of the object, which holds
// up to four per record.
ScriptValue* AddScriptVaultReactionKey(ScriptValue* ret, Vault* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddVaultReactionKey(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an object to the path follower's list of 16 markers; a null object is
// ignored.
ScriptValue* AddScriptPathFollowerEntry(ScriptValue* ret, PathFollower* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    BaseObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddPathFollowerEntry(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: reads an item, two floats and two integers and appends them as an active marker of
// the path follower (AddPathFollowerActiveEntry, at most 16).
ScriptValue* AddScriptPathFollowerActiveEntry(ScriptValue* ret, PathFollower* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds5 kinds;
    ScriptValue t;
    void* o1;
    f32 o2;
    f32 o3;
    s32 o4;
    s32 o5;
    InitScriptValue(&q);
    kinds = *(Kinds5*)g_addScriptPathFollowerActiveEntryArgKinds;
    (void)StoreScriptArgumentsVa(&t, 5, args, &kinds, &o1, &o2, &o3, &o4, &o5);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddPathFollowerActiveEntry(obj, o1, o2, o3, o4, o5);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: puts the path follower back at its start (ResetPathFollower).
ScriptValue* ResetScriptPathFollower(ScriptValue* ret, PathFollower* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ResetPathFollower(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the point, taken into the object's frame, lies inside its face tree.
ScriptValue* TestScriptPointAgainstObjectShape(ScriptValue* ret, TransformObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Quad4 vec;
    ScriptValue t;
    s32 kinds;
    InitScriptValue(&q);
    kinds = 2;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, TestPointAgainstObjectShape((ObjectGatherer*)obj, &vec));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: whether the point lies inside the scaling volume's face tree
// (IsPointInsideObjectFaces).
ScriptValue* TestScriptPointInsideFaceTreeObject(ScriptValue* ret, ScalingVolume* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Quad4 vec;
    ScriptValue t;
    s32 kinds;
    InitScriptValue(&q);
    kinds = 2;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &vec);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, IsPointInsideObjectFaces(obj, &vec));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an agent to the seeking agent's list of four objects when it is attached
// (and, if it is of kind 8, not in state 0xB), and gives whether it was added.
ScriptValue* AddScriptSeekingAgentObject(ScriptValue* ret, SeekingAgent* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    Agent* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetScriptValueBool(&q, AddSeekingAgentObject(obj, out));
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: builds the speed table of a path curve for the given time
// (BuildPathSpeedProfile).
ScriptValue* SetScriptPathSpeedColliderPath(ScriptValue* ret, PathSpeedCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    PathCurveObject* a;
    f32 b;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_setScriptPathSpeedColliderPathArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &a, &b);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    BuildPathSpeedProfile(obj, a, b);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: resets the entry queue (ResetEntryQueue).
ScriptValue* ResetScriptEntryQueue(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q, t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    ResetEntryQueue(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: binds the entry queue to the given player (BindEntryQueueToObject).
ScriptValue* BindScriptEntryQueueToObject(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    Player* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    BindEntryQueueToObject(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: unbinds the entry queue from its player (UnbindEntryQueue).
ScriptValue* UnbindScriptEntryQueue(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q, t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    UnbindEntryQueue(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 0 entry (an object) to the entry queue.
ScriptValue* AddScriptQueueEntryKind0(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x6;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind0(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 1 entry (an arrival point or node) to the entry queue.
ScriptValue* AddScriptQueueEntryKind1(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x6;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind1(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 10 entry (a node to aim at) to the entry queue.
ScriptValue* AddScriptQueueEntryKind10(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 0x6;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind10(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 2 entry (a script event value) to the entry queue.
ScriptValue* AddScriptQueueEntryKind2(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)AddQueueEntryKind2(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 3 entry (an on/off object to force) to the entry queue.
ScriptValue* AddScriptQueueEntryKind3(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)AddQueueEntryKind3(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 4 entry, a wait, to the entry queue (an integer and the time).
ScriptValue* AddScriptQueueEntryKind4(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 a;
    f32 b;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_addScriptQueueEntryKind4ArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &a, &b);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind4(obj, a, b);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: adds an entry of kind 5 to the entry queue from four integers
// (AddQueueEntryKind5).
ScriptValue* AddScriptQueueEntryKind5(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds4 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    s32 o3;
    s32 o4;
    InitScriptValue(&q);
    kinds = *(Kinds4*)g_addScriptQueueEntryKind5ArgKinds;
    (void)StoreScriptArgumentsVa(&t, 4, args, &kinds, &o1, &o2, &o3, &o4);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind5(obj, o1, o2, o3, o4);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: adds an entry of kind 6 to the entry queue from two integers and a float
// (AddQueueEntryKind6).
ScriptValue* AddScriptQueueEntryKind6(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o1;
    f32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_addScriptQueueEntryKind6ArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind6(obj, o1, o3, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: adds an entry of kind 7 to the entry queue from two integers and a float
// (AddQueueEntryKind7).
ScriptValue* AddScriptQueueEntryKind7(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o1;
    f32 o2;
    s32 o3;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_addScriptQueueEntryKind6ArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o1, &o2, &o3);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind7(obj, o1, o3, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: adds an entry of kind 8 to the entry queue from three integers
// (AddQueueEntryKind8).
ScriptValue* AddScriptQueueEntryKind8(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o0;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_addScriptQueueEntryKind8ArgKinds;
    StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind8(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 9 entry (object, flag) to the entry queue.
ScriptValue* AddScriptQueueEntryKind9(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_addScriptQueueEntryKind9ArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind9(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 11 entry (a game clock scale) to the entry queue.
ScriptValue* AddScriptQueueEntryKind11(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    f32 out;
    InitScriptValue(&q);
    kinds = 1;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind11(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds a kind 12 entry (wait for the jump sub state) to the entry queue.
ScriptValue* AddScriptQueueEntryKind12(ScriptValue* ret, EntryQueue* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddQueueEntryKind12(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: starts the colour fade, noting the time and adding it to the world's list at
// 0x1CD8; nothing if it is already running.
ScriptValue* StartScriptColorFade(ScriptValue* ret, BaseObject* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    StartColorFade((ColorFade*)obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: plays the world 5 boss's target animation on its target player.
ScriptValue* PlayScriptClockwerkBossHitAnimation(ScriptValue* ret, ClockwerkBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PlayClockwerkBossHitAnimation(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sets the world 5 boss's target to the first object of class 0x101 with the
// given id, or to none for -1.
ScriptValue* SetScriptClockwerkBossHitAnimation(ScriptValue* ret, ClockwerkBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    s32 out;
    InitScriptValue(&q);
    kinds = 6;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetClockwerkBossHitAnimation(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: places the collider at its anchor point and gives it the anchor's velocity
// vector (through its class methods 0x1D and 0x20).
ScriptValue* PlaceScriptJetpackAtAnchor(ScriptValue* ret, Jetpack* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    PlaceJetpackAtAnchor(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: stores the timeline the world 3 boss is to start next.
ScriptValue* SetScriptMzRubyBossPendingTimeline(ScriptValue* ret, MzRubyBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    MzRubyTimeline* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SetMzRubyBossPendingTimeline(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: ends the timeline the world 3 boss holds and forgets it.
ScriptValue* EndScriptMzRubyBossTimeline(ScriptValue* ret, MzRubyBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    EndMzRubyBossTimeline(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: adds an animation player and its beat count to the list of the world 3 boss's
// players.
ScriptValue* AddScriptMzRubyBossSyncedPlayer(ScriptValue* ret, MzRubyBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    AnimationPlayer* o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_addScriptMzRubyBossSyncedPlayerArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AddMzRubyBossSyncedPlayer(obj, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: removes the animation player's entry from the world 3 boss's list.
ScriptValue* RemoveScriptMzRubyBossEntry(ScriptValue* ret, MzRubyBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    AnimationPlayer* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)RemoveMzRubyBossSyncedPlayer(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: lowers the gauge count, sets the boss's hits left to 2 and makes the bar jump
// to its target fill.
ScriptValue* DecrementScriptMzRubyBossGauge(ScriptValue* ret, MzRubyBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    InitScriptValue(&q);
    StoreScriptArgumentsVa(&t, 0, args, 0);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    DecrementMzRubyBossGauge(obj);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: appends an entry of kind 0 (a time and a value) to the world 3 timeline
// (AppendMzRubyTimelineNote).
ScriptValue* AppendScriptMzRubyTimelineNote(ScriptValue* ret, MzRubyTimeline* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o0;
    f32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_appendScriptMzRubyTimelineNoteArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AppendMzRubyTimelineNote(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: appends an entry of kind 1 (a time and a value) to the world 3 timeline
// (AppendMzRubyTimelineScriptEvent).
ScriptValue* AppendScriptMzRubyTimelineScriptEvent(ScriptValue* ret, MzRubyTimeline* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    s32 o0;
    f32 o1;
    s32 o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_appendScriptMzRubyTimelineScriptEventArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AppendMzRubyTimelineScriptEvent(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: appends a kind 2 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineResponseStart(ScriptValue* ret, MzRubyTimeline* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 n;
    f32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_appendScriptMzRubyTimelineResponseStartArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &n, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AppendMzRubyTimelineResponseStart(obj, n, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: appends a kind 3 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineResponseEnd(ScriptValue* ret, MzRubyTimeline* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 n;
    f32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_appendScriptMzRubyTimelineResponseStartArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &n, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AppendMzRubyTimelineResponseEnd(obj, n, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: appends a kind 4 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineCallStart(ScriptValue* ret, MzRubyTimeline* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 n;
    f32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_appendScriptMzRubyTimelineResponseStartArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &n, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AppendMzRubyTimelineCallStart(obj, n, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: appends a kind 5 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineCallEnd(ScriptValue* ret, MzRubyTimeline* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    s32 n;
    f32 out;
    InitScriptValue(&q);
    kinds = *(Kinds2*)g_appendScriptMzRubyTimelineResponseStartArgKinds;
    (void)StoreScriptArgumentsVa(&t, 2, args, &kinds, &n, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    AppendMzRubyTimelineCallEnd(obj, n, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script call: stores three animations in the world 4 boss object (SetPandaKingBossValues).
ScriptValue* SetScriptPandaKingBossValues(ScriptValue* ret, PandaKingBoss* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds3 kinds;
    ScriptValue t;
    Animation* o0;
    Animation* o1;
    Animation* o2;
    InitScriptValue(&q);
    kinds = *(Kinds3*)g_setScriptPandaKingBossValuesArgKinds;
    (void)StoreScriptArgumentsVa(&t, 3, args, &kinds, &o0, &o1, &o2);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    SetPandaKingBossValues(obj, o0, o1, o2);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: sends the hit count collider (through its class's method 0x4C) a request from
// the given object, which pushes the requester away from the sender.
ScriptValue* SendScriptHitCountColliderRequest(ScriptValue* ret, HitCountCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    BaseObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)SendHitCountColliderRequest(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: appends the object to the hit count collider's list of place points.
ScriptValue* AddScriptHitCountColliderId(ScriptValue* ret, HitCountCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    BaseObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)AddHitCountColliderId(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: puts the item back into play at one of the collider's place points
// (PlaceHitCountColliderItem).
ScriptValue* AddScriptHitCountColliderItem(ScriptValue* ret, HitCountCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    ScriptValue t;
    s32 kinds;
    PlacedObject* out;
    InitScriptValue(&q);
    kinds = 0x2000;
    (void)StoreScriptArgumentsVa(&t, 1, args, &kinds, &out);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    (void)PlaceHitCountColliderItem(obj, out);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// Script function: tells the counted collider that a touch was taken (the object and a flag); the
// collider counts it down and sends its message when none are left.
ScriptValue* TakeScriptCountedColliderTouch(ScriptValue* ret, CountedCollider* obj, s32 unused, ScriptValue* args)
{
    ScriptValue q;
    Kinds2 kinds;
    ScriptValue t;
    void* o0;
    s32 o1;
    InitScriptValue(&q);
    (void)StoreScriptArgumentsVa(&t, 2, args, (kinds = *(Kinds2*)g_takeScriptCountedColliderTouchArgKinds, &kinds), &o0, &o1);
    AssignScriptValue(&q, &t);
    DestroyScriptValue(&t, 2);
    TakeCountedColliderTouch(obj, o0, o1);
    SetScriptValueTag(&q, 0x22);
    CopyConstructScriptValue(ret, &q);
    DestroyScriptValue(&q, 2);
    return ret;
}

// FillObjectPropertyTable (func_00109488) fills the 1,179 property descriptors of D_002505D8, one
// after another: the kind of value, the flags, then what the flags ask for (a field's offset or a
// function for reading, the script built-in, the same for writing, the field's offset, the
// function that finds the object holding the field), and last the default value. An entry
// stores only the fields it uses; the table starts as zeros.
//
// The entries are plain assignments, field by field in this order, and a descriptor that reads
// and calls the same function sets both fields in one assignment. That is what retail's code
// shows (docs/toolchain/long-block-constants.md, "The source form of func_00109488"): each
// constant is set just before its store, so the instruction counts that place CSE's flushes
// (every 1,001 insns in a block this long) are those of statements, not of a helper's
// arguments.

// The getters, setters and target functions of other files that the table names, declared as
// their files define them, after the types of theirs that this file does not use otherwise
// (U128 is placed_object.cpp's 128-bit word).
struct ConeVolume;
struct ClockwerkHead;
struct FlaggedObject;
struct ChickenHuntManager;
struct IdFilterObject;
struct IdLinkedObject;
struct IdLookupObject;
struct ObjectCycler;
struct PairController;
struct Pk8_2195;
struct Point2;
struct PointGraphObject;
struct RampProfile;
struct ScaledOffsetObject;
struct ScriptListBuilder;
struct TimedValue;
typedef u64 U128 __attribute__((mode(TI)));

void GetObjectClassId(BaseObject* self, s32* out);
void StorePlacedObjectLocalVelocity();
void StorePlacedObjectLocalSpin();
AnimationStart* EnsureTimerRecord(PlacedObject* self);
void GetRotationDegrees(PlacedObject* self, f32* out);
void SetRotationDegrees(PlacedObject* self, f32* src);
void GetPlacedObjectLocalVelocity();
void SetPlacedObjectLocalVelocity(PlacedObject* self, const Vec4* local);
void GetPlacedObjectScaleXY(PlacedObject* self, f32* out);
void SetPlacedObjectScaleXY(PlacedObject* self, f32 x);
void GetPlacedObjectScaleZ(PlacedObject* self, f32* out);
void SetPlacedObjectScaleZ(PlacedObject* self, f32 x);
void GetRangeRecordPresent(PlacedObject* self, s32* out);
void SetRangeRecordPresent(PlacedObject* self, s32 flag);
void GetRangeRecordKeyValue(PlacedObject* self, s32* out);
void SetRangeRecordKey(void* self, s32 value);
void GetRangeRecordNear(void* self, f32* out);
void SetRangeRecordNear(void* self, f32 x);
void GetRangeRecordFar(void* self, f32* out);
void SetRangeRecordFar(PlacedObject* self, f32 x);
void GetRangeRecordInner(void* self, f32* out);
void SetRangeRecordInner(PlacedObject* self, f32 x);
void GetRangeRecordOuter(PlacedObject* self, f32* out);
void SetRangeRecordOuter(PlacedObject* self, f32 x);
void GetRangeRecordAngle(void* self, f32* out);
void SetRangeRecordInnerAndOuter(PlacedObject* self, f32 x);
void GetRangeRecordVector(void* self, Vec4* out);
void SetRangeRecordVector(void* self, void* src);
void SetRangeRecordCode(void* self, s32 value);
void SetGroupActivityModeEnabled(void* self, s32 a1);
void GetGroupActivityMode(PlacedObject* self, u32* out);
void SetGroupActivityMode(PlacedObject* self, u32 value);
void SetPositionSourceEnabled(void* self, s32 value);
extern void SetPositionSourceMode(PlacedObject* self, s32 value);
void SetScaledPositionSpring(PlacedObject* self, f32 scale);
void SetPositionSpring(PlacedObject* self, Quad16* value);
void SetScaledVelocitySpring(PlacedObject* self, f32 scale);
void SetVelocitySpring(PlacedObject* self, Quad16* src);
void SetOrientationSourceEnabled(void* self, s32 a1);
void SetOrientationSourceMode(PlacedObject* self, s32 value);
void SetBaseAttachmentSortKey(PlacedObject* self, s32 value);
void SetScaledRotationSpring(PlacedObject* self, f32 scale);
void SetRotationSpring(PlacedObject* self, Quad16* src);
void SetScaledSpinSpring(PlacedObject* self, f32 scale);
void SetSpinSpring(PlacedObject* self, Quad16* src);
void SetScaledPositionRamp(PlacedObject* self, f32 scale);
struct PackedRampProfile;
void SetPositionRamp(PlacedObject* self, PackedRampProfile* src);
void SetScaledRotationRamp(void* self, f32 s);
void SetRotationRamp(PlacedObject* self, PackedRampProfile* src);
void SetPositionRampAccelScale(PlacedObject* self, f32 scale);
void SetRotationRampAccelScale(PlacedObject* self, f32 scale);
void SetDefaultPositionMode(void* self, s8 value);
void SetDefaultOrientationMode(void* self, s8 value);
void SetAimOrientationMode(PlacedObject* self, s32 value);
void GetAimRange(PlacedObject* self, f32* out);
void SetAimRange(PlacedObject* self, f32 f);
void GetAimYawCurve(PlacedObject* self, Quad16* out);
void SetAimYawCurve(PlacedObject* self, Vec4* src);
void GetAimYawLimits(PlacedObject* self, U64P* out);
void SetAimYawLimits(PlacedObject* self, Pk8_2195* src);
void GetAimPitchCurve(PlacedObject* self, Quad16* out);
void SetAimPitchCurve(PlacedObject* self, Vec4* src);
void GetAimPitchLimits(PlacedObject* self, U64P* out);
void SetAimPitchLimits(PlacedObject* self, Pk8_2195* src);
void GetAimNearKey(PlacedObject* self, s32* out);
void SetAimNearKey(PlacedObject* self, s32 v);
void GetAimFarKey(PlacedObject* self, s32* out);
void SetAimFarKey(PlacedObject* self, s32 value);
void GetAimTargetId(PlacedObject* self, s32* out);
void SetAimTargetId(PlacedObject* self, s32 value);
void GetAimTarget(PlacedObject* self, void** out);
void SetAimTarget(PlacedObject* self, void* b);
s32 TestChildrenAccepted(PlacedObject* self, ScriptListBuilder* context);
void SetAimSpotAttackMask(PlacedObject* self, s32 value);
void SetAimSpotRadius(void* self, f32 value);
void SetAimSpotEnabled(void* self, s32 value);
void SetObjectRecordValue(PlacedObject* state, u32 value);
void SetObjectTreeRecordValue(PlacedObject* object, u32 value);
void GetColorPreset(PlacedObject* self, s32* out);
void SetColorPreset(PlacedObject* self, s32 a1);
void GetColorRecordFirstColor(PlacedObject* self, Quad16* out);
void SetColorRecordFirstColor(PlacedObject* self, Quad16* input);
void GetColorRecordSecondColor(PlacedObject* self, Quad16* out);
void SetColorRecordSecondColor(PlacedObject* self, Quad16* input);
void GetColorRecordFactor(PlacedObject* self, f32* out);
void SetColorRecordFactor(PlacedObject* self, f32 value);
void GetSoundRecordId(PlacedObject* self, s32* out);
void RestartSoundWithId(PlacedObject* self, s32 value);
void SetSoundRecordId(PlacedObject* self, s32 value);
void GetSoundOuterRange(PlacedObject* self, f32* out);
void SetSoundOuterRange(PlacedObject* self, f32 value);
void GetSoundInnerRange(PlacedObject* self, f32* out);
void SetSoundInnerRange(PlacedObject* self, f32 value);
void GetSoundRecordScale(PlacedObject* self, f32* out);
void SetPlayingSoundVolume(PlacedObject* self, f32 volume);
void SetSoundRecordScale(PlacedObject* self, f32 f);
void GetSoundStartPitch(PlacedObject* self, f32* out);
void SetPlayingSoundPitch(PlacedObject* self, f32 pitch);
void SetSoundStartPitch(PlacedObject* self, f32 f);
void GetSoundRecordPair(PlacedObject* self, U64P* out);
void SetSoundRecordPair(PlacedObject* self, U64P* src);
void GetSoundStartParam(PlacedObject* self, f32* out);
void SetSoundStartParam(PlacedObject* self, f32 value);
void GetMeleeEventFlags(PlacedObject* self, s32* out);
void SetMeleeEventFlags(PlacedObject* self, s32 v);
void GetCaneEventFlags(PlacedObject* self, s32* out);
void SetCaneEventFlags(PlacedObject* self, s32 v);
void GetDiveEventFlags(PlacedObject* self, s32* out);
void SetDiveEventFlags(PlacedObject* self, u8 value);
void GetJumpAttackEventFlags(PlacedObject* self, s32* out);
void SetJumpAttackEventFlags(PlacedObject* self, s32 v);
void GetProjectileEventFlags(PlacedObject* self, s32* out);
void SetProjectileEventFlags(PlacedObject* self, s32 value);
void GetDiveLandingEventFlags(PlacedObject* self, s32* out);
void SetDiveLandingEventFlags(PlacedObject* self, u8 v);
void SelectValueEntryByKey(PlacedObject* self, s32 key);
void SetPlacedObjectFrameStepClock(PlacedObject* self, s32 flag);
void SetObjectCameraTracked(PlacedObject* self, s32 flag);
void GetPlacedObjectSpecialFlag(PlacedObject* ctx, s32* out);
void SetPlacedObjectSpecialFlag(PlacedObject* ctx, s32 on);
void SetAnimationPlayerSpeed(AnimationPlayer* t, f32 x);
void SetAnimationPlayerSpeedScale(AnimationPlayer* self, f32 x);
void SetAttachmentSortKeys(AnimationPlayer* owner, s32 value);
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 v);
struct TimedStateObject;
void AddStateTriggerCountedId(StateTrigger* self, s32 value);
void AddStateTriggerItemId(StateTrigger* self, s32 value);
void AddStateTriggerAgentId(StateTrigger* self, s32 value);
s32 TestStateTriggerItemsAccepted(StateTrigger* self, void* arg);
void AddIdFilterObjectId(IdFilterObject* a0, s32 a1);
void AddIdFilterClassId(IdFilterObject* obj, s32 value);
void SetEffectSpawnerLimit(EffectSpawner* self, s32 a1);
void SetEffectSpawnerContinuous(EffectSpawner* a0, s32 a1);
EffectSpawner* MarkEffectSpawnerChanged(EffectSpawner* self, s32 value);
void GetEffectSpawnerInactive(EffectSpawner* self, s32* out);
void SetEffectSpawnerDisabled(EffectSpawner* self, s32 a1);
void GetEffectSpawnerActive(void* self,s32* out);
void* GetOwnSpawnRecord(EffectSpawner* self, s32 mode);
void SetEffectSpawnerKind(void* a0, s32 a1);
void SetOwnedSpawnRecordKind(void* a0, s32 a1);
s32 GetOrCreateSoundParams(void* self);
void SetConeVolumeVector340(ConeVolume* self, Quad16* src);
void SetWorldLightingParamA(World* self, f32 v);
void SetWorldLightingParamB(World* self, f32 v);
void SetWorldSoundLevel(void* self, f32 x);
void SetWorldValueAndTarget(World* self, f32 v);
void SetWorldValueTarget(World* self, f32 value);
void GetScriptAssistLevel(void* unused, f32* out);
void SetScriptAssistLevel(f32 level);
void GetScriptExtraLifeMeter(void* unused, f32* out);
void SetScriptExtraLifeMeter(void* unused, f32 level);
void GetHasStreamVoice(void* self, s32* out);
void GetSavedLuckyCharms(void* self, s32* out);
void GetSavedLives(void* unused, s32* out);
void SetAgentPathObjectId(Agent* self, s32 index);
void SetAgentAttackAngleDegrees(Agent* self, f32 value);
void StoreAgentTarget(Agent* self, s32* out);
void SetAgentSecondaryTarget(Agent* self, void* value);
void SetAgentMemberGroupId(Agent* self, s32 v);
void SetAgentProjectilePoolId(Agent* self, s32 v);
void IsAgentNearPathEnd(Agent* self, s32* out);
void AddAgentSquadMemberId(AgentSquad* self, s32 value);
void AddAgentSquadSearchSpotId(AgentSquad* self, s32 value);
void SetPathFollowerPath(PathFollower* self, PathCurveObject* arg);
void SetPathFollowerSecondPath(u8* self, PathCurveObject* obj);
void SetPathFollowerMode(PathFollower* self, s32 mode);

// Fills the 1179 property descriptors the scripts see (type, flags and the getter, field offset
// or script function of each), one record after another; called once from pose_source.cpp's
// start-up.
void FillObjectPropertyTable()
{
    PropertyDescriptor* p = g_objectPropertyDescriptors;

    p->type = 7; p->flags = 0x4; p->getter = (sptr)GetObjectClassId; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptObjectOfKind; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = (sptr)AddScriptObjectKeyToOwner; p->f10 = (sptr)RemoveScriptObjectFromParentList; p->putter = 0; p++;
    p->type = 10; p->flags = 0x100; p->offset = (sptr)AddObjectKeyIfLevelInRange; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptObjectToParentList; p->putter = 0; p++;
    p->type = 8193; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)CreateScriptObjectCopy; p->putter = 2; p++;
    p->type = 8300; p->flags = 0x2; p->getter = 20; p++;
    p->type = 0; p->flags = 0x4; p->getter = (sptr)GetObjectAttached; p++;
    p->type = 8194; p->flags = 0x2; p->getter = 24; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ReparentScriptObject; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptObjectDescendantOf; p->putter = 1; p++;
    p->type = 6; p->flags = 0x2; p->getter = 8; p++;
    p->type = 6; p->flags = 0x4; p->getter = (sptr)GetObjectAliasId; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptObjectIdMatch; p->putter = 1; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyBool; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyInt; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyFloat; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyVectorB; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyPair; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyWord; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptExtraObjectPropertyVectorA; p->f10 = 0; p->putter = 2; p++;
    p->type = 2; p->flags = 0x100; p->offset = (sptr)StorePlacedObjectLocalVelocity; p++;
    p->type = 2; p->flags = 0x100; p->offset = (sptr)StorePlacedObjectLocalSpin; p++;
    p->type = 6; p->flags = 0x1080; p->offset = 4; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = 1; p->flags = 0x1080; p->offset = 12; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = 1; p->flags = 0x1080; p->offset = 16; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = 4172; p->flags = 0x1080; p->offset = 8; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ClearScriptObjectRecordValues; p->putter = 0; p++;
    p->type = 0; p->flags = 0x4; p->getter = (sptr)GetPlacedObjectFrozen; p++;
    p->type = 2; p->flags = 0x42; p->getter = 256; p->putter = 132; p++;
    p->type = 2; p->flags = 0x12; p->getter = 400; p->putter = 400; p++;
    p->type = 2; p->flags = 0x2; p->getter = 320; p++;
    p->type = 4; p->flags = 0x42; p->getter = 208; p->putter = 136; p++;
    p->type = 4; p->flags = 0x12; p->getter = 416; p->putter = 416; p++;
    p->type = 4; p->flags = 0x2; p->getter = 272; p++;
    p->type = 2; p->flags = 0x124; p->getter = (sptr)GetRotationDegrees; p->putter = (sptr)SetRotationDegrees; p->offset = (sptr)SetRotationDegrees; p++;
    p->type = 2; p->flags = 0x24; p->getter = (sptr)GetPlacedObjectLocalVelocity; p->putter = (sptr)SetPlacedObjectLocalVelocity; p++;
    p->type = 2; p->flags = 0x42; p->getter = 352; p->putter = 148; p++;
    p->type = 2; p->flags = 0x2; p->getter = 368; p++;
    p->type = 2; p->flags = 0x2; p->getter = 384; p++;
    p->type = 8194; p->flags = 0x2; p->getter = 80; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetPlacedObjectScaleXY; p->putter = (sptr)SetPlacedObjectScaleXY; p->offset = (sptr)SetPlacedObjectScaleXY; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetPlacedObjectScaleZ; p->putter = (sptr)SetPlacedObjectScaleZ; p->offset = (sptr)SetPlacedObjectScaleZ; p++;
    p->type = 0; p->flags = 0x124; p->getter = (sptr)GetRangeRecordPresent; p->putter = (sptr)SetRangeRecordPresent; p->offset = (sptr)SetRangeRecordPresent; p++;
    p->type = 6; p->flags = 0x124; p->getter = (sptr)GetRangeRecordKeyValue; p->putter = (sptr)SetRangeRecordKey; p->offset = (sptr)SetRangeRecordKey; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetRangeRecordNear; p->putter = (sptr)SetRangeRecordNear; p->offset = (sptr)SetRangeRecordNear; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetRangeRecordFar; p->putter = (sptr)SetRangeRecordFar; p->offset = (sptr)SetRangeRecordFar; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetRangeRecordInner; p->putter = (sptr)SetRangeRecordInner; p->offset = (sptr)SetRangeRecordInner; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetRangeRecordOuter; p->putter = (sptr)SetRangeRecordOuter; p->offset = (sptr)SetRangeRecordOuter; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetRangeRecordAngle; p->putter = (sptr)SetRangeRecordInnerAndOuter; p->offset = (sptr)SetRangeRecordInnerAndOuter; p++;
    p->type = 2; p->flags = 0x124; p->getter = (sptr)GetRangeRecordVector; p->putter = (sptr)SetRangeRecordVector; p->offset = (sptr)SetRangeRecordVector; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetRangeRecordCode; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetGroupActivityModeEnabled; p->offset = (sptr)SetGroupActivityModeEnabled; p++;
    p->type = 4196; p->flags = 0x124; p->getter = (sptr)GetGroupActivityMode; p->putter = (sptr)SetGroupActivityMode; p->offset = (sptr)SetGroupActivityMode; p++;
    p->type = 0; p->flags = 0x100; p->offset = (sptr)SetPositionSourceEnabled; p++;
    p->type = 4110; p->flags = 0x100; p->offset = (sptr)SetPositionSourceMode; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetScaledPositionSpring; p->offset = (sptr)SetScaledPositionSpring; p++;
    p->type = 9; p->flags = 0x120; p->putter = (sptr)SetPositionSpring; p->offset = (sptr)SetPositionSpring; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetScaledVelocitySpring; p->offset = (sptr)SetScaledVelocitySpring; p++;
    p->type = 9; p->flags = 0x120; p->putter = (sptr)SetVelocitySpring; p->offset = (sptr)SetVelocitySpring; p++;
    p->type = 0; p->flags = 0x100; p->offset = (sptr)SetOrientationSourceEnabled; p++;
    p->type = 4110; p->flags = 0x100; p->offset = (sptr)SetOrientationSourceMode; p++;
    p->type = 5; p->flags = 0x120; p->putter = (sptr)SetBaseAttachmentSortKey; p->offset = (sptr)SetBaseAttachmentSortKey; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetScaledRotationSpring; p->offset = (sptr)SetScaledRotationSpring; p++;
    p->type = 9; p->flags = 0x120; p->putter = (sptr)SetRotationSpring; p->offset = (sptr)SetRotationSpring; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetScaledSpinSpring; p->offset = (sptr)SetScaledSpinSpring; p++;
    p->type = 9; p->flags = 0x120; p->putter = (sptr)SetSpinSpring; p->offset = (sptr)SetSpinSpring; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetScaledPositionRamp; p->offset = (sptr)SetScaledPositionRamp; p++;
    p->type = 12; p->flags = 0x120; p->putter = (sptr)SetPositionRamp; p->offset = (sptr)SetPositionRamp; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetScaledRotationRamp; p->offset = (sptr)SetScaledRotationRamp; p++;
    p->type = 12; p->flags = 0x120; p->putter = (sptr)SetRotationRamp; p->offset = (sptr)SetRotationRamp; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetPositionRampAccelScale; p->offset = (sptr)SetPositionRampAccelScale; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetRotationRampAccelScale; p->offset = (sptr)SetRotationRampAccelScale; p++;
    p->type = 4110; p->flags = 0x100; p->offset = (sptr)SetDefaultPositionMode; p++;
    p->type = 4110; p->flags = 0x100; p->offset = (sptr)SetDefaultOrientationMode; p++;
    p->type = 3; p->flags = 0x0; p++;
    p->type = 4110; p->flags = 0x100; p->offset = (sptr)SetAimOrientationMode; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetAimRange; p->putter = (sptr)SetAimRange; p->offset = (sptr)SetAimRange; p++;
    p->type = 9; p->flags = 0x124; p->getter = (sptr)GetAimYawCurve; p->putter = (sptr)SetAimYawCurve; p->offset = (sptr)SetAimYawCurve; p++;
    p->type = 10; p->flags = 0x124; p->getter = (sptr)GetAimYawLimits; p->putter = (sptr)SetAimYawLimits; p->offset = (sptr)SetAimYawLimits; p++;
    p->type = 9; p->flags = 0x124; p->getter = (sptr)GetAimPitchCurve; p->putter = (sptr)SetAimPitchCurve; p->offset = (sptr)SetAimPitchCurve; p++;
    p->type = 10; p->flags = 0x124; p->getter = (sptr)GetAimPitchLimits; p->putter = (sptr)SetAimPitchLimits; p->offset = (sptr)SetAimPitchLimits; p++;
    p->type = 5; p->flags = 0x124; p->getter = (sptr)GetAimNearKey; p->putter = (sptr)SetAimNearKey; p->offset = (sptr)SetAimNearKey; p++;
    p->type = 5; p->flags = 0x124; p->getter = (sptr)GetAimFarKey; p->putter = (sptr)SetAimFarKey; p->offset = (sptr)SetAimFarKey; p++;
    p->type = 6; p->flags = 0x104; p->getter = (sptr)GetAimTargetId; p->offset = (sptr)SetAimTargetId; p++;
    p->type = 8194; p->flags = 0x24; p->getter = (sptr)GetAimTarget; p->putter = (sptr)SetAimTarget; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ClearScriptAimHold; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptAimHold; p->putter = 0; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)SetScriptValueAttachment; p->putter = 3; p++;
    p->type = -2147475455; p->flags = 0x4; p->getter = (sptr)TestChildrenAccepted; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptElementsScrollScale; p->putter = 2; p++;
    p->type = 4127; p->flags = 0x120; p->putter = (sptr)SetAimSpotAttackMask; p->offset = (sptr)SetAimSpotAttackMask; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)SetAimSpotRadius; p->offset = (sptr)SetAimSpotRadius; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetAimSpotEnabled; p->offset = (sptr)SetAimSpotEnabled; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptCrossfadeRatioDeep; p->putter = 1; p++;
    p->type = 5; p->flags = 0x120; p->putter = (sptr)SetObjectRecordValue; p->offset = (sptr)SetObjectRecordValue; p++;
    p->type = 5; p->flags = 0x20; p->putter = (sptr)SetObjectTreeRecordValue; p++;
    p->type = 4160; p->flags = 0x124; p->getter = (sptr)GetColorPreset; p->putter = (sptr)SetColorPreset; p->offset = (sptr)SetColorPreset; p++;
    p->type = 2; p->flags = 0x124; p->getter = (sptr)GetColorRecordFirstColor; p->putter = (sptr)SetColorRecordFirstColor; p->offset = (sptr)SetColorRecordFirstColor; p++;
    p->type = 2; p->flags = 0x124; p->getter = (sptr)GetColorRecordSecondColor; p->putter = (sptr)SetColorRecordSecondColor; p->offset = (sptr)SetColorRecordSecondColor; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetColorRecordFactor; p->putter = (sptr)SetColorRecordFactor; p->offset = (sptr)SetColorRecordFactor; p++;
    p->type = 14; p->flags = 0x124; p->getter = (sptr)GetSoundRecordId; p->putter = (sptr)RestartSoundWithId; p->offset = (sptr)SetSoundRecordId; p++;
    p->type = 1; p->flags = 0x104; p->getter = (sptr)GetSoundOuterRange; p->offset = (sptr)SetSoundOuterRange; p++;
    p->type = 1; p->flags = 0x104; p->getter = (sptr)GetSoundInnerRange; p->offset = (sptr)SetSoundInnerRange; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetSoundRecordScale; p->putter = (sptr)SetPlayingSoundVolume; p->offset = (sptr)SetSoundRecordScale; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetSoundStartPitch; p->putter = (sptr)SetPlayingSoundPitch; p->offset = (sptr)SetSoundStartPitch; p++;
    p->type = 10; p->flags = 0x104; p->getter = (sptr)GetSoundRecordPair; p->offset = (sptr)SetSoundRecordPair; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)StartScriptSoundWithParams; p->putter = 5; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)StopScriptPlayingSound; p->putter = 0; p++;
    p->type = 1; p->flags = 0x104; p->getter = (sptr)GetSoundStartParam; p->offset = (sptr)SetSoundStartParam; p++;
    p->type = 4163; p->flags = 0x124; p->getter = (sptr)GetMeleeEventFlags; p->putter = (sptr)SetMeleeEventFlags; p->offset = (sptr)SetMeleeEventFlags; p++;
    p->type = 4163; p->flags = 0x124; p->getter = (sptr)GetCaneEventFlags; p->putter = (sptr)SetCaneEventFlags; p->offset = (sptr)SetCaneEventFlags; p++;
    p->type = 4163; p->flags = 0x124; p->getter = (sptr)GetDiveEventFlags; p->putter = (sptr)SetDiveEventFlags; p->offset = (sptr)SetDiveEventFlags; p++;
    p->type = 4163; p->flags = 0x124; p->getter = (sptr)GetJumpAttackEventFlags; p->putter = (sptr)SetJumpAttackEventFlags; p->offset = (sptr)SetJumpAttackEventFlags; p++;
    p->type = 4163; p->flags = 0x124; p->getter = (sptr)GetProjectileEventFlags; p->putter = (sptr)SetProjectileEventFlags; p->offset = (sptr)SetProjectileEventFlags; p++;
    p->type = 4163; p->flags = 0x124; p->getter = (sptr)GetDiveLandingEventFlags; p->putter = (sptr)SetDiveLandingEventFlags; p->offset = (sptr)SetDiveLandingEventFlags; p++;
    p->type = 6; p->flags = 0x20; p->putter = (sptr)SelectValueEntryByKey; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)FadeInScriptPlacedObject; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)FadeOutScriptPlacedObject; p->putter = 1; p++;
    p->type = 0; p->flags = 0x102; p->getter = 660; p->offset = (sptr)SetPlacedObjectFrameStepClock; p++;
    p->type = 8339; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)FindScriptObjectHandle; p->putter = 1; p++;
    p->type = 8338; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)FindScriptObjectAnimationPlayer; p->putter = 1; p++;
    p->type = 8338; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)FindScriptTrackPlayer; p->putter = 0; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetObjectCameraTracked; p->offset = (sptr)SetObjectCameraTracked; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)CopyScriptPlacedObjectFrame; p->putter = 1; p++;
    p->type = 0; p->flags = 0x124; p->getter = (sptr)GetPlacedObjectSpecialFlag; p->putter = (sptr)SetPlacedObjectSpecialFlag; p->offset = (sptr)SetPlacedObjectSpecialFlag; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptFollowObjects; p->putter = 2; p++;
    p->type = 1; p->flags = 0x22; p->getter = 872; p->putter = (sptr)SetColliderMass; p++;
    p->type = 4111; p->flags = 0x120; p->putter = (sptr)SetColliderSurfaceKind; p->offset = (sptr)SetColliderSurfaceKind; p++;
    p->type = 2; p->flags = 0x92; p->getter = 848; p->putter = 848; p->offset = 848; p++;
    p->type = 0; p->flags = 0x100; p->offset = (sptr)ResetColliderAnchors; p++;
    p->type = 4096; p->flags = 0x120; p->putter = (sptr)SetColliderTurnAnchorPreset; p->offset = (sptr)SetColliderTurnAnchorPreset; p++;
    p->type = 4096; p->flags = 0x120; p->putter = (sptr)SetColliderMoveAnchorPreset; p->offset = (sptr)SetColliderMoveAnchorPreset; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetColliderOverrideRadius; p++;
    p->type = 1; p->flags = 0x892; p->getter = 864; p->putter = 864; p->offset = 864; p->floatValue = 0.5f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 868; p->putter = 868; p->offset = 868; p->floatValue = 1.0f; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetColliderFlagBit47; p->offset = (sptr)SetColliderFlagBit47; p++;
    p->type = 0; p->flags = 0x100; p->offset = (sptr)SetColliderFlagBit48; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetColliderGravityDisabled; p->offset = (sptr)SetColliderGravityDisabled; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetColliderTreeContactsDropped; p->offset = (sptr)SetColliderTreeContactsDropped; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetColliderContactsDropped; p->offset = (sptr)SetColliderContactsDropped; p++;
    p->type = 0; p->flags = 0x120; p->putter = (sptr)SetColliderKindContactsDropped; p->offset = (sptr)SetColliderKindContactsDropped; p++;
    p->type = -2147475453; p->flags = 0x4; p->getter = (sptr)CollectContactingPartsToScriptList; p++;
    p->type = 4129; p->flags = 0x92; p->getter = 1248; p->putter = 1248; p->offset = 1248; p++;
    p->type = 1; p->flags = 0x2; p->getter = 976; p++;
    p->type = 4132; p->flags = 0x100; p->offset = (sptr)SetColliderFlagNibble32; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)SetScriptColliderFlagNibble36; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptPointInsideCollider; p->putter = 1; p++;
    p->type = 0; p->flags = 0x124; p->getter = (sptr)GetColliderFlagBit52; p->putter = (sptr)SetColliderFlagBit52; p->offset = (sptr)SetColliderFlagBit52; p++;
    p->type = 2; p->flags = 0x12; p->getter = 64; p->putter = 64; p++;
    p->type = 4; p->flags = 0x12; p->getter = 80; p->putter = 80; p++;
    p->type = 2; p->flags = 0x4; p->getter = (sptr)GetObjectWorldPosition; p++;
    p->type = 4; p->flags = 0x4; p->getter = (sptr)GetObjectWorldRotation; p++;
    p->type = 2; p->flags = 0x12; p->getter = 128; p->putter = 128; p++;
    p->type = 1; p->flags = 0x92; p->getter = 128; p->putter = 128; p->offset = 128; p++;
    p->type = 1; p->flags = 0x92; p->getter = 132; p->putter = 132; p->offset = 132; p++;
    p->type = 1; p->flags = 0x92; p->getter = 136; p->putter = 136; p->offset = 136; p++;
    p->type = 0; p->flags = 0x82; p->getter = 144; p->offset = 144; p++;
    p->type = 0; p->flags = 0x82; p->getter = 148; p->offset = 148; p++;
    p->type = 6; p->flags = 0x92; p->getter = 176; p->putter = 176; p->offset = 176; p++;
    p->type = 1; p->flags = 0x122; p->getter = 156; p->putter = (sptr)StoreValueAndMarkSet; p->offset = (sptr)StoreValueAndMarkSet; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)SetScriptTransformObjectKeyedValue; p->putter = 4; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PlaceScriptAtArrivalPoint; p->putter = 0; p++;
    p->type = 6; p->flags = 0x892; p->getter = 768; p->putter = 768; p->offset = 768; p->intValue = -1; p++;
    p->type = 4159; p->flags = 0x892; p->getter = 772; p->putter = 772; p->offset = 772; p->intValue = -1; p++;
    p->type = 6; p->flags = 0x892; p->getter = 780; p->putter = 780; p->offset = 780; p->intValue = -1; p++;
    p->type = 4106; p->flags = 0x892; p->getter = 792; p->putter = 792; p->offset = 792; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x892; p->getter = 800; p->putter = 800; p->offset = 800; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x892; p->getter = 720; p->putter = 720; p->offset = 720; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x892; p->getter = 724; p->putter = 724; p->offset = 724; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x892; p->getter = 736; p->putter = 736; p->offset = 736; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x892; p->getter = 728; p->putter = 728; p->offset = 728; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x892; p->getter = 732; p->putter = 732; p->offset = 732; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x92; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)StartScriptObjectSubGroupFinish; p->putter = 0; p++;
    p->type = 4200; p->flags = 0x22; p->getter = 740; p->putter = (sptr)SetObjectSubGroupState; p++;
    p->type = 2; p->flags = 0x12; p->getter = 64; p->putter = 64; p++;
    p->type = 2; p->flags = 0x4; p->getter = (sptr)ConvertPositionToWorld; p++;
    p->type = 4098; p->flags = 0x880; p->offset = 68; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x880; p->offset = 72; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x880; p->offset = 76; p->intValue = 0; p++;
    p->type = 5; p->flags = 0x80; p->offset = 120; p++;
    p->type = 1; p->flags = 0x892; p->getter = 124; p->putter = 124; p->offset = 124; p->floatValue = 1.0f; p++;
    p->type = 9; p->flags = 0x80; p->offset = 128; p++;
    p->type = 10; p->flags = 0x80; p->offset = 144; p++;
    p->type = 8338; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)CreateScriptAnimationPlayer; p->putter = 4; p++;
    p->type = 8338; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)FindOrCreateScriptSeekedAnimationPlayer; p->putter = 5; p++;
    p->type = 1; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)GetScriptAnimationMarkerTime; p->putter = 1; p++;
    p->type = 1; p->flags = 0x2; p->getter = 52; p++;
    p->type = 0; p->flags = 0x82; p->getter = 80; p->offset = 80; p++;
    p->type = 8323; p->flags = 0x2; p->getter = 8; p++;
    p->type = 8194; p->flags = 0x2; p->getter = 12; p++;
    p->type = 1; p->flags = 0x2; p->getter = 20; p++;
    p->type = 1; p->flags = 0x22; p->getter = 24; p->putter = (sptr)SetAnimationPlayerSpeed; p++;
    p->type = 1; p->flags = 0x22; p->getter = 28; p->putter = (sptr)SetAnimationPlayerSpeedScale; p++;
    p->type = 5; p->flags = 0x22; p->getter = 232; p->putter = (sptr)SetAttachmentSortKeys; p++;
    p->type = 0; p->flags = 0x22; p->getter = 36; p->putter = (sptr)SetAnimationPlayerPadSelect; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SeekScriptAnimationPlayer; p->putter = 3; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)StopScriptAnimationPlayer; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ApplyScriptListedPoseSources; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ReleaseScriptPlayerAttachment; p->putter = 2; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1408; p->putter = 1408; p->offset = 1408; p->intValue = 1; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1420; p->putter = 1420; p->offset = 1420; p->intValue = 1; p++;
    p->type = 2; p->flags = 0x92; p->getter = 1392; p->putter = 1392; p->offset = 1392; p++;
    p->type = 6; p->flags = 0x1100; p->offset = (sptr)AddTrackedKey; p->target = (PropertyTarget)GetAttachedSetTrackedNodes; p++;
    p->type = 8193; p->flags = 0x1020; p->putter = (sptr)AddTrackedNode; p->target = (PropertyTarget)GetAttachedSetTrackedNodes; p++;
    p->type = 8193; p->flags = 0x1020; p->putter = (sptr)RemoveTrackedNode; p->target = (PropertyTarget)GetAttachedSetTrackedNodes; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ClearScriptAttachedSetTrackedNodes; p->putter = 0; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1432; p->putter = 1432; p->offset = 1432; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1436; p->putter = 1436; p->offset = 1436; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1412; p->putter = 1412; p->offset = 1412; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1416; p->putter = 1416; p->offset = 1416; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddMaskedColliderKeyKind0; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddMaskedColliderKeyKind1; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddMaskedColliderKeyKind2; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddMaskedColliderKeyKind3; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1660; p->putter = 1660; p->offset = 1660; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1572; p->putter = 1572; p->offset = 1572; p++;
    p->type = 6; p->flags = 0x880; p->offset = 1592; p->intValue = -1; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1576; p->putter = 1576; p->offset = 1576; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1584; p->putter = 1584; p->offset = 1584; p->floatValue = 300.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1588; p->putter = 1588; p->offset = 1588; p->floatValue = 3.0f; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddAcceptedObjectId; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddAcceptedKind; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddMaskedColliderListEntry; p++;
    p->type = 0; p->flags = 0x124; p->getter = (sptr)GetAcceptsPlayer; p->putter = (sptr)SetAcceptsPlayer; p->offset = (sptr)SetAcceptsPlayer; p++;
    p->type = 0; p->flags = 0x124; p->getter = (sptr)GetAcceptsFlaggedObjects; p->putter = (sptr)SetAcceptsFlaggedObjects; p->offset = (sptr)SetAcceptsFlaggedObjects; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1676; p->putter = 1676; p->offset = 1676; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)HandleScriptMaskedColliderActivation; p->putter = 0; p++;
    p->type = 0; p->flags = 0x22; p->getter = 1664; p->putter = (sptr)SetObjectHold; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1684; p->putter = 1684; p->offset = 1684; p++;
    p->type = 4162; p->flags = 0x892; p->getter = 1564; p->putter = 1564; p->offset = 1564; p->intValue = 1; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1568; p->putter = 1568; p->offset = 1568; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1688; p->putter = 1688; p->offset = 1688; p++;
    p->type = 2; p->flags = 0x92; p->getter = 1696; p->putter = 1696; p->offset = 1696; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1712; p->putter = 1712; p->offset = 1712; p++;
    p->type = 14; p->flags = 0x1092; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1556; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1668; p->putter = 1668; p->offset = 1668; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1728; p->putter = 1728; p->offset = 1728; p++;
    p->type = 4096; p->flags = 0x92; p->getter = 1732; p->putter = 1732; p->offset = 1732; p++;
    p->type = 4096; p->flags = 0x92; p->getter = 1736; p->putter = 1736; p->offset = 1736; p++;
    p->type = 8195; p->flags = 0x12; p->getter = 1740; p->putter = 1740; p++;
    p->type = 4124; p->flags = 0x92; p->getter = 1744; p->putter = 1744; p->offset = 1744; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1372; p->putter = 1372; p->offset = 1372; p->floatValue = 1.5f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1368; p->putter = 1368; p->offset = 1368; p->floatValue = 10.0f; p++;
    p->type = 4146; p->flags = 0x122; p->getter = 1360; p->putter = (sptr)SetTimedState; p->offset = (sptr)SetTimedState; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1380; p->putter = 1380; p->offset = 1380; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendTriggerZoneFirstQueue; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendTriggerZoneSecondQueue; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddIncludedId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddExcludedId; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddIncludedKind; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddExcludedKind; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1660; p->putter = 1660; p->offset = 1660; p->floatValue = 1.0f; p++;
    p->type = 4105; p->flags = 0x880; p->offset = 1360; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x880; p->offset = 1644; p->floatValue = 1.0f; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1672; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1676; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1680; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1648; p->intValue = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)SetScriptTriggerZoneEntry; p->putter = 4; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1684; p++;
    p->type = 4187; p->flags = 0x22; p->getter = 1664; p->putter = (sptr)SetTriggerZoneMode; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendZoneColliderFirstQueue; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendZoneColliderSecondQueue; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1768; p->putter = 1768; p->offset = 1768; p->floatValue = 1.0f; p++;
    p->type = 1; p->flags = 0x880; p->offset = 1752; p->floatValue = 1.0f; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1780; p->intValue = 1; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1784; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x880; p->offset = 1756; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1932; p->putter = 1932; p->offset = 1932; p->intValue = 1; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddZoneColliderId; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)SetScriptZoneColliderEntry; p->putter = 4; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1936; p->putter = 1936; p->offset = 1936; p->intValue = 0; p++;
    p->type = -2147475455; p->flags = 0x4; p->getter = (sptr)TestListedEntriesAccepted; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1792; p++;
    p->type = 4187; p->flags = 0x22; p->getter = 1772; p->putter = (sptr)SetZoneColliderMode; p++;
    p->type = 0; p->flags = 0x122; p->getter = 1360; p->putter = (sptr)SetSwitchedColliderEnabled; p->offset = (sptr)SetSwitchedColliderEnabled; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ActivateScriptSwitchedColliderUnlessActive; p->putter = 0; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptImmuneToHit; p->putter = 1; p++;
    p->type = 4198; p->flags = 0x4; p->getter = (sptr)StoreSwitchedColliderAccepted; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddLookupId; p++;
    p->type = 1; p->flags = 0x880; p->offset = 1360; p->floatValue = 100.0f; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddObjectSetKey; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddStateTriggerCountedId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddStateTriggerItemId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddStateTriggerAgentId; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1576; p->putter = 1576; p->offset = 1576; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->intValue = 0; p++;
    p->type = 4137; p->flags = 0x2; p->getter = 1360; p++;
    p->type = -2147475408; p->flags = 0x4; p->getter = (sptr)TestStateTriggerItemsAccepted; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptStateTriggerStateFromMessage; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptStateTriggerTableEntry; p->putter = 4; p++;
    p->type = 8239; p->flags = 0x2; p->getter = 1728; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddTimedObjectAcceptedObjectId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddTimedObjectExcludedObjectId; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddTimedObjectAcceptedClassId; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddTimedObjectExcludedClassId; p++;
    p->type = 0; p->flags = 0x892; p->getter = 1460; p->putter = 1460; p->offset = 1460; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1464; p->putter = 1464; p->offset = 1464; p->floatValue = 1.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1468; p->putter = 1468; p->offset = 1468; p->floatValue = 1.0f; p++;
    p->type = 4140; p->flags = 0x892; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->intValue = 1; p++;
    p->type = 8239; p->flags = 0x2; p->getter = 1360; p++;
    p->type = 4140; p->flags = 0x2; p->getter = 1368; p++;
    p->type = 4139; p->flags = 0x2; p->getter = 1364; p++;
    p->type = 0; p->flags = 0x12; p->getter = 1472; p->putter = 1472; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptTimedObjectMode; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RequestScriptTimedObjectEnd; p->putter = 0; p++;
    p->type = 4141; p->flags = 0x892; p->getter = 1488; p->putter = 1488; p->offset = 1488; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x892; p->getter = 2796; p->putter = 2796; p->offset = 2796; p->floatValue = 0.25f; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptTimedGroupFadeInTime; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptTimedGroupFadeOutTime; p->putter = 1; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1504; p->putter = 1504; p->offset = 1504; p->floatValue = 0.25f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1508; p->putter = 1508; p->offset = 1508; p->floatValue = 1.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1512; p->putter = 1512; p->offset = 1512; p->floatValue = 0.75f; p++;
    p->type = 4142; p->flags = 0x2; p->getter = 1496; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1488; p->putter = 1488; p->offset = 1488; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1492; p->putter = 1492; p->offset = 1492; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1496; p->putter = 1496; p->offset = 1496; p++;
    p->type = 4143; p->flags = 0x892; p->getter = 1500; p->putter = 1500; p->offset = 1500; p->intValue = 0; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1504; p->putter = 1504; p->offset = 1504; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1508; p->putter = 1508; p->offset = 1508; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1512; p->putter = 1512; p->offset = 1512; p++;
    p->type = 4143; p->flags = 0x892; p->getter = 1516; p->putter = 1516; p->offset = 1516; p->intValue = 0; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1520; p->putter = 1520; p->offset = 1520; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1524; p->putter = 1524; p->offset = 1524; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1528; p->putter = 1528; p->offset = 1528; p++;
    p->type = 4143; p->flags = 0x892; p->getter = 1532; p->putter = 1532; p->offset = 1532; p->intValue = 0; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1536; p->putter = 1536; p->offset = 1536; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1540; p->putter = 1540; p->offset = 1540; p->floatValue = 8.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1544; p->putter = 1544; p->offset = 1544; p->floatValue = 2.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1548; p->putter = 1548; p->offset = 1548; p->floatValue = 2.0f; p++;
    p->type = 4113; p->flags = 0x82; p->getter = 160; p->offset = 160; p++;
    p->type = 1; p->flags = 0x92; p->getter = 164; p->putter = 164; p->offset = 164; p++;
    p->type = 14; p->flags = 0x92; p->getter = 168; p->putter = 168; p->offset = 168; p++;
    p->type = 14; p->flags = 0x92; p->getter = 172; p->putter = 172; p->offset = 172; p++;
    p->type = 1; p->flags = 0x92; p->getter = 176; p->putter = 176; p->offset = 176; p++;
    p->type = 0; p->flags = 0x92; p->getter = 184; p->putter = 184; p->offset = 184; p++;
    p->type = 1; p->flags = 0x92; p->getter = 180; p->putter = 180; p->offset = 180; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddIdFilterObjectId; p++;
    p->type = 7; p->flags = 0x100; p->offset = (sptr)AddIdFilterClassId; p++;
    p->type = 0; p->flags = 0x80; p->offset = 1360; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1424; p++;
    p->type = 5; p->flags = 0x122; p->getter = 728; p->putter = (sptr)SetEffectSpawnerLimit; p->offset = (sptr)SetEffectSpawnerLimit; p++;
    p->type = 0; p->flags = 0x122; p->getter = 776; p->putter = (sptr)SetEffectSpawnerContinuous; p->offset = (sptr)SetEffectSpawnerContinuous; p++;
    p->type = 4148; p->flags = 0x1092; p->getter = 724; p->putter = 724; p->offset = 724; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 732; p->putter = 732; p->offset = 732; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 756; p->putter = 756; p->offset = 756; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 744; p->putter = 744; p->offset = 744; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 748; p->putter = 748; p->offset = 748; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = 0; p->flags = 0x24; p->getter = (sptr)GetEffectSpawnerInactive; p->putter = (sptr)SetEffectSpawnerDisabled; p++;
    p->type = 0; p->flags = 0x82; p->getter = 740; p->offset = 740; p++;
    p->type = 6; p->flags = 0x82; p->getter = 760; p->offset = 760; p++;
    p->type = 6; p->flags = 0x82; p->getter = 764; p->offset = 764; p++;
    p->type = 6; p->flags = 0x82; p->getter = 768; p->offset = 768; p++;
    p->type = 6; p->flags = 0x82; p->getter = 772; p->offset = 772; p++;
    p->type = 6; p->flags = 0x82; p->getter = 784; p->offset = 784; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptEffectSpawnerActiveFor; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptEffectSpawnerActiveForever; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptEffectSpawnerInactive; p->putter = 0; p++;
    p->type = 0; p->flags = 0x4; p->getter = (sptr)GetEffectSpawnerActive; p++;
    p->type = 4118; p->flags = 0x1082; p->getter = 16; p->offset = 16; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1082; p->getter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1082; p->getter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1082; p->getter = 48; p->offset = 48; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 6; p->flags = 0x82; p->getter = 780; p->offset = 780; p++;
    p->type = 4119; p->flags = 0x1092; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4121; p->flags = 0x1092; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 168; p->putter = 168; p->offset = 168; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 176; p->putter = 176; p->offset = 176; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 192; p->putter = 192; p->offset = 192; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 196; p->putter = 196; p->offset = 196; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 208; p->putter = 208; p->offset = 208; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4120; p->flags = 0x1092; p->getter = 224; p->putter = 224; p->offset = 224; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 228; p->putter = 228; p->offset = 228; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 5; p->flags = 0x1092; p->getter = 236; p->putter = 236; p->offset = 236; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 240; p->putter = 240; p->offset = 240; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 244; p->putter = 244; p->offset = 244; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 248; p->putter = 248; p->offset = 248; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 256; p->putter = 256; p->offset = 256; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 272; p->putter = 272; p->offset = 272; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4117; p->flags = 0x1082; p->getter = 288; p->offset = 288; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4115; p->flags = 0x100; p->offset = (sptr)SetEffectSpawnerKind; p++;
    p->type = 4115; p->flags = 0x1082; p->getter = 436; p->offset = 436; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 464; p->putter = 464; p->offset = 464; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 448; p->putter = 448; p->offset = 448; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4116; p->flags = 0x1082; p->getter = 484; p->offset = 484; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 488; p->putter = 488; p->offset = 488; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 6; p->flags = 0x1082; p->getter = 308; p->offset = 308; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 320; p->putter = 320; p->offset = 320; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 336; p->putter = 336; p->offset = 336; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 352; p->putter = 352; p->offset = 352; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 0; p->flags = 0x1092; p->getter = 368; p->putter = 368; p->offset = 368; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 372; p->putter = 372; p->offset = 372; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 0; p->flags = 0x1092; p->getter = 376; p->putter = 376; p->offset = 376; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4149; p->flags = 0x1092; p->getter = 304; p->putter = 304; p->offset = 304; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 6; p->flags = 0x1082; p->getter = 392; p->offset = 392; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4150; p->flags = 0x1092; p->getter = 400; p->putter = 400; p->offset = 400; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 404; p->putter = 404; p->offset = 404; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4151; p->flags = 0x1092; p->getter = 408; p->putter = 408; p->offset = 408; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 412; p->putter = 412; p->offset = 412; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 0; p->flags = 0x1092; p->getter = 420; p->putter = 420; p->offset = 420; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptSpawnRangeEntry; p->f10 = 0; p->putter = 6; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 6; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 504; p->offset = 504; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = 4118; p->flags = 0x1092; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 6; p->flags = 0x82; p->getter = 148; p->offset = 148; p++;
    p->type = 6; p->flags = 0x82; p->getter = 152; p->offset = 152; p++;
    p->type = 4119; p->flags = 0x1092; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4121; p->flags = 0x1092; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 168; p->putter = 168; p->offset = 168; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 228; p->putter = 228; p->offset = 228; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 5; p->flags = 0x1092; p->getter = 236; p->putter = 236; p->offset = 236; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 240; p->putter = 240; p->offset = 240; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 248; p->putter = 248; p->offset = 248; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptRecordMemberRangeEntry; p->f10 = 0; p->putter = 6; p++;
    p->type = 10; p->flags = 0x92; p->getter = 164; p->putter = 164; p->offset = 164; p++;
    p->type = 6; p->flags = 0x82; p->getter = 172; p->offset = 172; p++;
    p->type = 6; p->flags = 0x82; p->getter = 180; p->offset = 180; p++;
    p->type = 6; p->flags = 0x82; p->getter = 176; p->offset = 176; p++;
    p->type = 1; p->flags = 0x92; p->getter = 184; p->putter = 184; p->offset = 184; p++;
    p->type = 0; p->flags = 0x92; p->getter = 188; p->putter = 188; p->offset = 188; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 176; p->putter = 176; p->offset = 176; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 192; p->putter = 192; p->offset = 192; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 196; p->putter = 196; p->offset = 196; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 208; p->putter = 208; p->offset = 208; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4120; p->flags = 0x1092; p->getter = 224; p->putter = 224; p->offset = 224; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 244; p->putter = 244; p->offset = 244; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 256; p->putter = 256; p->offset = 256; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 272; p->putter = 272; p->offset = 272; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4117; p->flags = 0x1082; p->getter = 288; p->offset = 288; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4115; p->flags = 0x100; p->offset = (sptr)SetOwnedSpawnRecordKind; p++;
    p->type = 4115; p->flags = 0x1082; p->getter = 436; p->offset = 436; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 464; p->putter = 464; p->offset = 464; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 448; p->putter = 448; p->offset = 448; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4116; p->flags = 0x1082; p->getter = 484; p->offset = 484; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 488; p->putter = 488; p->offset = 488; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 6; p->flags = 0x1082; p->getter = 308; p->offset = 308; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 320; p->putter = 320; p->offset = 320; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 336; p->putter = 336; p->offset = 336; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 352; p->putter = 352; p->offset = 352; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 0; p->flags = 0x1092; p->getter = 368; p->putter = 368; p->offset = 368; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 372; p->putter = 372; p->offset = 372; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 0; p->flags = 0x1092; p->getter = 376; p->putter = 376; p->offset = 376; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4149; p->flags = 0x1092; p->getter = 304; p->putter = 304; p->offset = 304; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 6; p->flags = 0x1082; p->getter = 392; p->offset = 392; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4150; p->flags = 0x1092; p->getter = 400; p->putter = 400; p->offset = 400; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 404; p->putter = 404; p->offset = 404; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 4151; p->flags = 0x1092; p->getter = 408; p->putter = 408; p->offset = 408; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 412; p->putter = 412; p->offset = 412; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 0; p->flags = 0x1092; p->getter = 420; p->putter = 420; p->offset = 420; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 14; p->flags = 0x1092; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SendScriptHoldingMemberEmptyMessage; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SendScriptHoldingMemberTwoVectorMessage; p->putter = 6; p++;
    p->type = 6; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 504; p->offset = 504; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SendScriptMemberGroupEmptyMessage; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SendScriptMemberGroupTwoVectorMessage; p->putter = 6; p++;
    p->type = 4122; p->flags = 0x122; p->getter = 720; p->putter = (sptr)SetConeVolumeMode; p->offset = (sptr)SetConeVolumeMode; p++;
    p->type = 2; p->flags = 0xA2; p->getter = 736; p->putter = (sptr)SetConeVolumeColor; p->offset = 736; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 752; p->putter = (sptr)SetConeVolumeSecondLevel; p->offset = 752; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 756; p->putter = (sptr)SetConeVolumeThirdLevel; p->offset = 756; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 760; p->putter = (sptr)SetConeVolumeFirstAngle; p->offset = 760; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 764; p->putter = (sptr)SetConeVolumeSecondAngle; p->offset = 764; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 768; p->putter = (sptr)SetConeVolumeThirdAngle; p->offset = 768; p++;
    p->type = 2; p->flags = 0x122; p->getter = 784; p->putter = (sptr)SetConeVolumeDirection; p->offset = (sptr)SetConeVolumeDirection; p++;
    p->type = 0; p->flags = 0x122; p->getter = 772; p->putter = (sptr)SetConeVolumeValue; p->offset = (sptr)SetConeVolumeValue; p++;
    p->type = 0; p->flags = 0x122; p->getter = 772; p->putter = (sptr)SetConeVolumeValue; p->offset = (sptr)SetConeVolumeValue; p++;
    p->type = 0; p->flags = 0x92; p->getter = 776; p->putter = 776; p->offset = 776; p++;
    p->type = 10; p->flags = 0xA2; p->getter = 816; p->putter = (sptr)SetConeVolumeRange; p->offset = 816; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 824; p->putter = (sptr)SetConeVolumeOuterAngle; p->offset = 824; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 828; p->putter = (sptr)SetConeVolumeInnerAngle; p->offset = 828; p++;
    p->type = 2; p->flags = 0xA2; p->getter = 832; p->putter = (sptr)SetConeVolumeVector340; p->offset = 832; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetConeVolumeSecondLevel; p->putter = (sptr)SetConeVolumeOuterLevels; p->offset = (sptr)SetConeVolumeOuterLevels; p++;
    p->type = 2; p->flags = 0x124; p->getter = (sptr)GetConeVolumeColorRgb; p->putter = (sptr)SetConeVolumeColorRgb; p->offset = (sptr)SetConeVolumeColorRgb; p++;
    p->type = 0; p->flags = 0x0; p++;
    p->type = 1; p->flags = 0x0; p++;
    p->type = 1; p->flags = 0x0; p++;
    p->type = 1; p->flags = 0x0; p++;
    p->type = 1; p->flags = 0x0; p++;
    p->type = 0; p->flags = 0x80; p->offset = 68; p++;
    p->type = 8339; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)CreateScriptStateWalker; p->putter = 3; p++;
    p->type = 8194; p->flags = 0x2; p->getter = 28; p++;
    p->type = 6; p->flags = 0x24; p->getter = (sptr)GetStateWalkerTargetKey; p->putter = (sptr)SetStateWalkerTarget; p++;
    p->type = 6; p->flags = 0x4; p->getter = (sptr)GetStateWalkerCurrentKey; p++;
    p->type = 6; p->flags = 0x4; p->getter = (sptr)GetStateWalkerNextKey; p++;
    p->type = 1; p->flags = 0x22; p->getter = 56; p->putter = (sptr)SetStateWalkerSpeed; p++;
    p->type = 8338; p->flags = 0x2; p->getter = 36; p++;
    p->type = 6; p->flags = 0x20; p->putter = (sptr)TeleportStateWalker; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)DestroyScriptStateWalker; p->putter = 0; p++;
    p->type = 8328; p->flags = 0x2; p->getter = 24; p++;
    p->type = 0; p->flags = 0x880; p->offset = 7544; p->intValue = 1; p++;
    p->type = 1; p->flags = 0x880; p->offset = 7548; p->floatValue = 1.0f; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 7532; p->putter = (sptr)SetWorldLightingParamA; p->offset = 7532; p++;
    p->type = 1; p->flags = 0xA2; p->getter = 7528; p->putter = (sptr)SetWorldLightingParamB; p->offset = 7528; p++;
    p->type = 13; p->flags = 0x80; p->offset = 7524; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SnapCurrentCameraZoom; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraNearDistance; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraFarDistance; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraFogNear; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraFogFar; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraFogStrength; p++;
    p->type = 13; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraFogColor; p++;
    p->type = 1; p->flags = 0x100; p->offset = (sptr)SetCurrentCameraDistanceScale; p++;
    p->type = 1; p->flags = 0x892; p->getter = 8968; p->putter = 8968; p->offset = 8968; p->floatValue = 15.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 8972; p->putter = 8972; p->offset = 8972; p->floatValue = 180.0f; p++;
    p->type = 1; p->flags = 0x22; p->getter = 8984; p->putter = (sptr)SetWorldSoundLevel; p++;
    p->type = 1; p->flags = 0x22; p->getter = 9036; p->putter = (sptr)SetWorldValueAndTarget; p++;
    p->type = 1; p->flags = 0x22; p->getter = 9040; p->putter = (sptr)SetWorldValueTarget; p++;
    p->type = 5; p->flags = 0x1092; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = 5; p->flags = 0x1092; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = 5; p->flags = 0x1092; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = 5; p->flags = 0x1092; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ScatterScriptRandomCoins; p->putter = 3; p++;
    p->type = 1; p->flags = 0x24; p->getter = (sptr)GetScriptAssistLevel; p->putter = (sptr)SetScriptAssistLevel; p++;
    p->type = 1; p->flags = 0x24; p->getter = (sptr)GetScriptExtraLifeMeter; p->putter = (sptr)SetScriptExtraLifeMeter; p++;
    p->type = 14; p->flags = 0x120; p->putter = (sptr)AddWorldSoundEntry; p->offset = (sptr)AddWorldSoundEntry; p++;
    p->type = 10; p->flags = 0x120; p->putter = (sptr)SetLastWorldSoundEntryFromPoint; p->offset = (sptr)SetLastWorldSoundEntryFromPoint; p++;
    p->type = 10; p->flags = 0x120; p->putter = (sptr)SetLastWorldSoundEntryValues; p->offset = (sptr)SetLastWorldSoundEntryValues; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptIopChannel2Setting; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PushScriptIopChannel2Setting; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PopScriptIopChannel2Setting; p->putter = 0; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptLevelVisited; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptKeyFound; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptVaultOpened; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptSprintBeaten; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptKeyUnlocked; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptVaultUnlocked; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptSprintUnlocked; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptEntrySlotValue; p->putter = 3; p++;
    p->type = 5; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)GetScriptEntrySlotValue; p->putter = 2; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptEpisodeVisited; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IsScriptBossBeaten; p->putter = 1; p++;
    p->type = 5; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RecomputeScriptSaveCompletion; p->putter = 0; p++;
    p->type = 0; p->flags = 0x4; p->getter = (sptr)GetHasStreamVoice; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PopScriptActiveSequenceElement; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ShowScriptPauseMenuPageWith; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ShowScriptCountedScreenElement; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)HideScriptCountedScreenElement; p->putter = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 9044; p->putter = 9044; p->offset = 9044; p++;
    p->type = 5; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PushScriptSoundLevel; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RemoveScriptSoundLevel; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptCachedVoiceParam; p->putter = 2; p++;
    p->type = 5; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)GetScriptCachedVoiceParam; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RefreshScriptCachedVoiceParam; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AcquireScriptPadSelectFlag; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ReleaseScriptPadSelectFlag; p->putter = 0; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)ClearScriptWorldFlagBit; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)SetScriptWorldFlagBit; p->putter = 1; p++;
    p->type = 5; p->flags = 0x4; p->getter = (sptr)GetSavedLuckyCharms; p++;
    p->type = 5; p->flags = 0x4; p->getter = (sptr)GetSavedLives; p++;
    p->type = 2; p->flags = 0x22; p->getter = 64; p->putter = (sptr)SetCameraPosition; p++;
    p->type = 4; p->flags = 0x22; p->getter = 128; p->putter = (sptr)SetCameraOrientation; p++;
    p->type = 1; p->flags = 0x22; p->getter = 452; p->putter = (sptr)SnapCameraZoom; p++;
    p->type = 1; p->flags = 0x12; p->getter = 456; p->putter = 456; p++;
    p->type = 12; p->flags = 0x12; p->getter = 464; p->putter = 464; p++;
    p->type = 1; p->flags = 0x22; p->getter = 484; p->putter = (sptr)SetCameraNearDistance; p++;
    p->type = 1; p->flags = 0x22; p->getter = 488; p->putter = (sptr)SetCameraFarDistance; p++;
    p->type = 1; p->flags = 0x22; p->getter = 504; p->putter = (sptr)SetCameraFogNear; p++;
    p->type = 1; p->flags = 0x22; p->getter = 508; p->putter = (sptr)SetCameraFogFar; p++;
    p->type = 1; p->flags = 0x22; p->getter = 512; p->putter = (sptr)SetCameraFogStrength; p++;
    p->type = 1; p->flags = 0x22; p->getter = 448; p->putter = (sptr)SetCameraDistanceScale; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PushScriptCameraStackValue; p->putter = 1; p++;
    p->type = 4177; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PopScriptCameraStackValue; p->putter = 0; p++;
    p->type = 4177; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PeekScriptCameraStackValue; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptCameraControllerSettings; p->putter = 3; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RecordScriptCameraTimestamp; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RequestScriptPlainCameraSnap; p->putter = 0; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptSphereInCameraView; p->putter = 3; p++;
    p->type = 6; p->flags = 0x80; p->offset = 720; p++;
    p->type = 2; p->flags = 0x80; p->offset = 736; p++;
    p->type = 2; p->flags = 0x80; p->offset = 752; p++;
    p->type = 2; p->flags = 0x80; p->offset = 768; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PushScriptObjectCameraController; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RemoveScriptObjectCameraController; p->putter = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 720; p->putter = 720; p->offset = 720; p++;
    p->type = 4124; p->flags = 0x92; p->getter = 1364; p->putter = 1364; p->offset = 1364; p++;
    p->type = 6; p->flags = 0x1100; p->offset = (sptr)AddTrackedKey; p->target = (PropertyTarget)GetContactTrackerRecord; p++;
    p->type = 8193; p->flags = 0x1020; p->putter = (sptr)AddTrackedNode; p->target = (PropertyTarget)GetContactTrackerRecord; p++;
    p->type = 8193; p->flags = 0x1020; p->putter = (sptr)RemoveTrackedNode; p->target = (PropertyTarget)GetContactTrackerRecord; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ClearScriptTrackedNodes; p->putter = 0; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1372; p->putter = 1372; p->offset = 1372; p++;
    p->type = 4127; p->flags = 0x92; p->getter = 136; p->putter = 136; p->offset = 136; p++;
    p->type = 1; p->flags = 0x92; p->getter = 140; p->putter = 140; p->offset = 140; p++;
    p->type = 0; p->flags = 0x92; p->getter = 144; p->putter = 144; p->offset = 144; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendFlaggedObjectIdB; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendFlaggedObjectIdA; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetFlaggedChildId; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)CollectScriptClueBottle; p->putter = 0; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1448; p->putter = 1448; p->offset = 1448; p++;
    p->type = 0; p->flags = 0x4; p->getter = (sptr)GetClueBottleFound; p++;
    p->type = 1; p->flags = 0x122; p->getter = 1360; p->putter = (sptr)SetOffsetScale; p->offset = (sptr)SetOffsetScale; p++;
    p->type = 1; p->flags = 0x892; p->getter = 92; p->putter = 92; p->offset = 92; p->floatValue = 50.0f; p++;
    p->type = 4131; p->flags = 0x892; p->getter = 88; p->putter = 88; p->offset = 88; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 104; p->putter = 104; p->offset = 104; p++;
    p->type = 6; p->flags = 0x80; p->offset = 96; p++;
    p->type = 0; p->flags = 0x92; p->getter = 108; p->putter = 108; p->offset = 108; p++;
    p->type = 1; p->flags = 0x92; p->getter = 112; p->putter = 112; p->offset = 112; p++;
    p->type = 0; p->flags = 0x92; p->getter = 116; p->putter = 116; p->offset = 116; p++;
    p->type = 4131; p->flags = 0x892; p->getter = 64; p->putter = 64; p->offset = 64; p->intValue = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 76; p->putter = 76; p->offset = 76; p++;
    p->type = 6; p->flags = 0x80; p->offset = 68; p++;
    p->type = 4164; p->flags = 0x92; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = 0; p->flags = 0x92; p->getter = 84; p->putter = 84; p->offset = 84; p++;
    p->type = 1; p->flags = 0x92; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = 0; p->flags = 0x92; p->getter = 92; p->putter = 92; p->offset = 92; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->floatValue = 50.0f; p++;
    p->type = 5; p->flags = 0x892; p->getter = 1380; p->putter = 1380; p->offset = 1380; p->intValue = 10; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1384; p->putter = 1384; p->offset = 1384; p++;
    p->type = 2; p->flags = 0x92; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = 14; p->flags = 0x92; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = 14; p->flags = 0x92; p->getter = 84; p->putter = 84; p->offset = 84; p++;
    p->type = 4178; p->flags = 0x92; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = 18; p->flags = 0x0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 96; p->putter = 96; p->offset = 96; p++;
    p->type = 6; p->flags = 0x80; p->offset = 100; p++;
    p->type = 8302; p->flags = 0x12; p->getter = 104; p->putter = 104; p++;
    p->type = 1; p->flags = 0x92; p->getter = 92; p->putter = 92; p->offset = 92; p++;
    p->type = 6; p->flags = 0xA2; p->getter = 2340; p->putter = (sptr)SetAgentPathObjectId; p->offset = 2340; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1848; p->putter = 1848; p->offset = 1848; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1856; p->putter = 1856; p->offset = 1856; p++;
    p->type = 1; p->flags = 0x112; p->getter = 1868; p->putter = 1868; p->offset = (sptr)SetAgentAttackAngleDegrees; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptAgentStateClipId; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptAgentStateClip; p->putter = 2; p++;
    p->type = 8323; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)GetScriptAgentStateClip; p->putter = 1; p++;
    p->type = 1; p->flags = 0x92; p->getter = 2672; p->putter = 2672; p->offset = 2672; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptAgentClipGroup; p->f10 = 0; p->putter = 4; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptAgentAttackPart; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptAgentExtraClip; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ForceScriptAgentState; p->putter = 2; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptAgentSecondaryClipId; p->f10 = 0; p->putter = 2; p++;
    p->type = 5; p->flags = 0x92; p->getter = 2664; p->putter = 2664; p->offset = 2664; p++;
    p->type = 0; p->flags = 0x92; p->getter = 2668; p->putter = 2668; p->offset = 2668; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SteerScriptAgentAlongPath; p->putter = 0; p++;
    p->type = 10; p->flags = 0x92; p->getter = 2972; p->putter = 2972; p->offset = 2972; p++;
    p->type = 0; p->flags = 0x92; p->getter = 2944; p->putter = 2944; p->offset = 2944; p++;
    p->type = 6; p->flags = 0x92; p->getter = 2892; p->putter = 2892; p->offset = 2892; p++;
    p->type = 8195; p->flags = 0x24; p->getter = (sptr)StoreAgentTarget; p->putter = (sptr)SetAgentSecondaryTarget; p++;
    p->type = 0; p->flags = 0x92; p->getter = 2884; p->putter = 2884; p->offset = 2884; p++;
    p->type = 0; p->flags = 0x92; p->getter = 2844; p->putter = 2844; p->offset = 2844; p++;
    p->type = 1; p->flags = 0x92; p->getter = 2848; p->putter = 2848; p->offset = 2848; p++;
    p->type = 9; p->flags = 0x92; p->getter = 2864; p->putter = 2864; p->offset = 2864; p++;
    p->type = 4174; p->flags = 0x92; p->getter = 2336; p->putter = 2336; p->offset = 2336; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptAgentMainClip; p->putter = 1; p++;
    p->type = 5; p->flags = 0x92; p->getter = 2904; p->putter = 2904; p->offset = 2904; p++;
    p->type = 2; p->flags = 0x92; p->getter = 2912; p->putter = 2912; p->offset = 2912; p++;
    p->type = 0; p->flags = 0x92; p->getter = 2928; p->putter = 2928; p->offset = 2928; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetAgentMemberGroupId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetAgentProjectilePoolId; p++;
    p->type = 1; p->flags = 0x80; p->offset = 2840; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3024; p->putter = 3024; p->offset = 3024; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3028; p->putter = 3028; p->offset = 3028; p++;
    p->type = 4133; p->flags = 0x2; p->getter = 1828; p++;
    p->type = 0; p->flags = 0x92; p->getter = 2752; p->putter = 2752; p->offset = 2752; p++;
    p->type = 0; p->flags = 0x4; p->getter = (sptr)IsAgentNearPathEnd; p++;
    p->type = 10; p->flags = 0x92; p->getter = 3040; p->putter = 3040; p->offset = 3040; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3036; p->putter = 3036; p->offset = 3036; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3048; p->putter = 3048; p->offset = 3048; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3032; p->putter = 3032; p->offset = 3032; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3080; p->putter = 3080; p->offset = 3080; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddAgentSquadMemberId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddAgentSquadSearchSpotId; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3096; p->putter = 3096; p->offset = 3096; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3100; p->putter = 3100; p->offset = 3100; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3104; p->putter = 3104; p->offset = 3104; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3108; p->putter = 3108; p->offset = 3108; p++;
    p->type = 6; p->flags = 0x92; p->getter = 3112; p->putter = 3112; p->offset = 3112; p++;
    p->type = 6; p->flags = 0x80; p->offset = 3088; p++;
    p->type = 8288; p->flags = 0x2; p->getter = 3092; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptFlashlightAgentLookId; p->f10 = 0; p->putter = 2; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3272; p->putter = 3272; p->offset = 3272; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3276; p->putter = 3276; p->offset = 3276; p++;
    p->type = 4197; p->flags = 0x92; p->getter = 3280; p->putter = 3280; p->offset = 3280; p++;
    p->type = 6; p->flags = 0x92; p->getter = 3052; p->putter = 3052; p->offset = 3052; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddFlashlightAgentExcludedId; p++;
    p->type = 1; p->flags = 0x880; p->offset = 1740; p->floatValue = 35.0f; p++;
    p->type = 1; p->flags = 0x120; p->putter = (sptr)ScaleTurningColliderRamp; p->offset = (sptr)ScaleTurningColliderRamp; p++;
    p->type = 1; p->flags = 0x122; p->getter = 1792; p->putter = (sptr)SetTurningColliderGravityScale; p->offset = (sptr)SetTurningColliderGravityScale; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1372; p->putter = 1372; p->offset = 1372; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1376; p->putter = 1376; p->offset = 1376; p++;
    p->type = 4135; p->flags = 0x92; p->getter = 1360; p->putter = 1360; p->offset = 1360; p++;
    p->type = 4136; p->flags = 0x92; p->getter = 1544; p->putter = 1544; p->offset = 1544; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1380; p->putter = 1380; p->offset = 1380; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1384; p->putter = 1384; p->offset = 1384; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1396; p->putter = 1396; p->offset = 1396; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1388; p->putter = 1388; p->offset = 1388; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1472; p->putter = 1472; p->offset = 1472; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)StartScriptChildGroupDelay; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)StepScriptChildGroupObject; p->putter = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1652; p->putter = 1652; p->offset = 1652; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1656; p->putter = 1656; p->offset = 1656; p++;
    p->type = 4124; p->flags = 0x92; p->getter = 1660; p->putter = 1660; p->offset = 1660; p++;
    p->type = 14; p->flags = 0x1092; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = 0; p->flags = 0x82; p->getter = 1668; p->offset = 1668; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PlaceScriptPlayerOnGround; p->putter = 3; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)DropScriptPlayerFromHold; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)IgnoreScriptPlayerArgument; p->putter = 1; p++;
    p->type = 0; p->flags = 0x92; p->getter = 8640; p->putter = 8640; p->offset = 8640; p++;
    p->type = 4178; p->flags = 0x22; p->getter = 10008; p->putter = (sptr)SetPlayerPadSelectMode; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptPlayerPath; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptPlayerScripted; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptStunActive; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SwapInScriptPlayerStandIn; p->putter = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 11220; p->putter = 11220; p->offset = 11220; p++;
    p->type = 0; p->flags = 0xA2; p->getter = 11224; p->putter = (sptr)SetPlayerProbeContactsDisabled; p->offset = 11224; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)QueueScriptPlayerWalkerActivation; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)QueueScriptPlayerFirstActivation; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)QueueScriptPlayerSecondActivation; p->putter = 1; p++;
    p->type = 4144; p->flags = 0x80; p->offset = 68; p++;
    p->type = 6; p->flags = 0x80; p->offset = 52; p++;
    p->type = 6; p->flags = 0x80; p->offset = 56; p++;
    p->type = 4127; p->flags = 0x80; p->offset = 76; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptAimBlendGridVector; p->f10 = 0; p->putter = 3; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptAimBlendGridVectorFlagged; p->f10 = 0; p->putter = 3; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1552; p->putter = 1552; p->offset = 1552; p->floatValue = 500.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1556; p->putter = 1556; p->offset = 1556; p->floatValue = 500.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1520; p->putter = 1520; p->offset = 1520; p->floatValue = 15.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1560; p->putter = 1560; p->offset = 1560; p->floatValue = 1000.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1520; p->putter = 1520; p->offset = 1520; p->floatValue = 15.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1572; p->putter = 1572; p->offset = 1572; p->floatValue = 3000.0f; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1544; p->putter = 1544; p->offset = 1544; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1568; p->putter = 1568; p->offset = 1568; p->floatValue = 300.0f; p++;
    p->type = 4154; p->flags = 0x2; p->getter = 1360; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1636; p->putter = 1636; p->offset = 1636; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1640; p->putter = 1640; p->offset = 1640; p++;
    p->type = 1; p->flags = 0x880; p->offset = 736; p->floatValue = 50.0f; p++;
    p->type = 1; p->flags = 0x880; p->offset = 740; p->floatValue = 25.0f; p++;
    p->type = 1; p->flags = 0x880; p->offset = 744; p->intValue = 0; p++;
    p->type = 1; p->flags = 0x880; p->offset = 748; p->floatValue = 3.5f; p++;
    p->type = 5; p->flags = 0x880; p->offset = 752; p->intValue = 1; p++;
    p->type = 2; p->flags = 0x92; p->getter = 768; p->putter = 768; p->offset = 768; p++;
    p->type = 0; p->flags = 0x92; p->getter = 784; p->putter = 784; p->offset = 784; p++;
    p->type = 2; p->flags = 0x92; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetPairControllerFirstTemplateId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetPairControllerSecondTemplateId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetPairControllerHostId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)SetPairControllerExtraId; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendPairControllerId; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 4; p->offset = 4; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1082; p->getter = 36; p->offset = 36; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 64; p->putter = 64; p->offset = 64; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 72; p->putter = 72; p->offset = 72; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 104; p->putter = 104; p->offset = 104; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 132; p->putter = 132; p->offset = 132; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 144; p->putter = 144; p->offset = 144; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 164; p->putter = 164; p->offset = 164; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 176; p->putter = 176; p->offset = 176; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = 2; p->flags = 0x92; p->getter = 816; p->putter = 816; p->offset = 816; p++;
    p->type = 1; p->flags = 0x92; p->getter = 832; p->putter = 832; p->offset = 832; p++;
    p->type = 1; p->flags = 0x92; p->getter = 836; p->putter = 836; p->offset = 836; p++;
    p->type = 1; p->flags = 0x92; p->getter = 840; p->putter = 840; p->offset = 840; p++;
    p->type = 1; p->flags = 0x92; p->getter = 844; p->putter = 844; p->offset = 844; p++;
    p->type = 1; p->flags = 0x92; p->getter = 848; p->putter = 848; p->offset = 848; p++;
    p->type = 5; p->flags = 0x82; p->getter = 952; p->offset = 952; p++;
    p->type = 4147; p->flags = 0x82; p->getter = 1612; p->offset = 1612; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1568; p->putter = 1568; p->offset = 1568; p++;
    p->type = 9; p->flags = 0x92; p->getter = 976; p->putter = 976; p->offset = 976; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1576; p->putter = 1576; p->offset = 1576; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1412; p->putter = 1412; p->offset = 1412; p++;
    p->type = 5; p->flags = 0x80; p->offset = 1384; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1392; p->putter = 1392; p->offset = 1392; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1388; p->putter = 1388; p->offset = 1388; p++;
    p->type = 9; p->flags = 0x92; p->getter = 1424; p->putter = 1424; p->offset = 1424; p++;
    p->type = 4145; p->flags = 0x22; p->getter = 1360; p->putter = (sptr)SetPooledObjectState; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1368; p->putter = 1368; p->offset = 1368; p->floatValue = 2500.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1372; p->putter = 1372; p->offset = 1372; p->floatValue = 20.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->floatValue = 30.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1380; p->putter = 1380; p->offset = 1380; p->floatValue = 1.5f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1384; p->putter = 1384; p->offset = 1384; p->floatValue = 10.0f; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1728; p++;
    p->type = 5; p->flags = 0x880; p->offset = 1732; p->intValue = 5; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1744; p->putter = 1744; p->offset = 1744; p->floatValue = 1.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1748; p->putter = 1748; p->offset = 1748; p->floatValue = 20.0f; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddPooledHolderItem; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ResetScriptCollectedItems; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)CollectScriptItem; p->putter = 1; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1680; p->putter = 1680; p->offset = 1680; p->floatValue = 800.0f; p++;
    p->type = 8194; p->flags = 0x12; p->getter = 1684; p->putter = 1684; p++;
    p->type = 2; p->flags = 0x12; p->getter = 1696; p->putter = 1696; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1720; p->putter = 1720; p->offset = 1720; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptContactListId; p->f10 = 0; p->putter = 1; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptContactListKind; p->f10 = 0; p->putter = 1; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1776; p->putter = 1776; p->offset = 1776; p->floatValue = 2000.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1780; p->putter = 1780; p->offset = 1780; p->floatValue = 5000.0f; p++;
    p->type = 2; p->flags = 0x12; p->getter = 1792; p->putter = 1792; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1776; p->putter = 1776; p->offset = 1776; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1780; p->putter = 1780; p->offset = 1780; p->floatValue = 1500.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1784; p->putter = 1784; p->offset = 1784; p->floatValue = 1.0f; p++;
    p->type = 2; p->flags = 0x92; p->getter = 1792; p->putter = 1792; p->offset = 1792; p++;
    p->type = 1; p->flags = 0x892; p->getter = 88; p->putter = 88; p->offset = 88; p->floatValue = 100.0f; p++;
    p->type = 6; p->flags = 0x880; p->offset = 92; p->intValue = -1; p++;
    p->type = 1; p->flags = 0x92; p->getter = 728; p->putter = 728; p->offset = 728; p++;
    p->type = 6; p->flags = 0x82; p->getter = 736; p->offset = 736; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptStateResetEntry; p->f10 = 0; p->putter = 4; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3088; p->putter = 3088; p->offset = 3088; p++;
    p->type = 1; p->flags = 0x92; p->getter = 3092; p->putter = 3092; p->offset = 3092; p++;
    p->type = 6; p->flags = 0x80; p->offset = 3096; p++;
    p->type = 8315; p->flags = 0x12; p->getter = 3100; p->putter = 3100; p++;
    p->type = 10; p->flags = 0x92; p->getter = 3104; p->putter = 3104; p->offset = 3104; p++;
    p->type = 10; p->flags = 0x92; p->getter = 3112; p->putter = 3112; p->offset = 3112; p++;
    p->type = 6; p->flags = 0x80; p->offset = 3120; p++;
    p->type = 8315; p->flags = 0x12; p->getter = 3124; p->putter = 3124; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3132; p->putter = 3132; p->offset = 3132; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3136; p->putter = 3136; p->offset = 3136; p++;
    p->type = 1; p->flags = 0x92; p->getter = 752; p->putter = 752; p->offset = 752; p++;
    p->type = 9; p->flags = 0x92; p->getter = 768; p->putter = 768; p->offset = 768; p++;
    p->type = 10; p->flags = 0x92; p->getter = 816; p->putter = 816; p->offset = 816; p++;
    p->type = 9; p->flags = 0x92; p->getter = 784; p->putter = 784; p->offset = 784; p++;
    p->type = 10; p->flags = 0x92; p->getter = 824; p->putter = 824; p->offset = 824; p++;
    p->type = 9; p->flags = 0x92; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = 10; p->flags = 0x92; p->getter = 832; p->putter = 832; p->offset = 832; p++;
    p->type = 1; p->flags = 0x92; p->getter = 912; p->putter = 912; p->offset = 912; p++;
    p->type = 1; p->flags = 0x92; p->getter = 840; p->putter = 840; p->offset = 840; p++;
    p->type = 1; p->flags = 0x92; p->getter = 844; p->putter = 844; p->offset = 844; p++;
    p->type = 1; p->flags = 0x92; p->getter = 848; p->putter = 848; p->offset = 848; p++;
    p->type = 1; p->flags = 0x92; p->getter = 852; p->putter = 852; p->offset = 852; p++;
    p->type = 1; p->flags = 0x92; p->getter = 856; p->putter = 856; p->offset = 856; p++;
    p->type = 1; p->flags = 0x122; p->getter = 864; p->putter = (sptr)SetOnOffObjectBlockValue; p->offset = (sptr)SetOnOffObjectBlockValue; p++;
    p->type = 2; p->flags = 0x92; p->getter = 864; p->putter = 864; p->offset = 864; p++;
    p->type = 0; p->flags = 0x92; p->getter = 896; p->putter = 896; p->offset = 896; p++;
    p->type = 4108; p->flags = 0x92; p->getter = 1044; p->putter = 1044; p->offset = 1044; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1048; p->putter = 1048; p->offset = 1048; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1052; p->putter = 1052; p->offset = 1052; p++;
    p->type = 5; p->flags = 0x92; p->getter = 904; p->putter = 904; p->offset = 904; p++;
    p->type = 0; p->flags = 0x92; p->getter = 900; p->putter = 900; p->offset = 900; p++;
    p->type = 4165; p->flags = 0x92; p->getter = 1072; p->putter = 1072; p->offset = 1072; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1056; p->putter = 1056; p->offset = 1056; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1060; p->putter = 1060; p->offset = 1060; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1064; p->putter = 1064; p->offset = 1064; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1068; p->putter = 1068; p->offset = 1068; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1076; p->putter = 1076; p->offset = 1076; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1080; p->putter = 1080; p->offset = 1080; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1088; p->putter = 1088; p->offset = 1088; p++;
    p->type = 8194; p->flags = 0x12; p->getter = 1092; p->putter = 1092; p++;
    p->type = 9; p->flags = 0x92; p->getter = 1104; p->putter = 1104; p->offset = 1104; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1120; p->putter = 1120; p->offset = 1120; p++;
    p->type = 4109; p->flags = 0x2; p->getter = 916; p++;
    p->type = 4109; p->flags = 0xA2; p->getter = 920; p->putter = (sptr)SetOnOffObjectForcedState; p->offset = 920; p++;
    p->type = 1; p->flags = 0x92; p->getter = 880; p->putter = 880; p->offset = 880; p++;
    p->type = 1; p->flags = 0x92; p->getter = 884; p->putter = 884; p->offset = 884; p++;
    p->type = 6; p->flags = 0xA0; p->putter = (sptr)FollowObjectById; p->offset = 1400; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptCurrentTargetFollower; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ClearScriptCurrentTargetFollower; p->putter = 0; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1472; p->putter = 1472; p->offset = 1472; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1476; p->putter = 1476; p->offset = 1476; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1480; p->putter = 1480; p->offset = 1480; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1496; p->putter = 1496; p->offset = 1496; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1952; p++;
    p->type = 8318; p->flags = 0x12; p->getter = 1956; p->putter = 1956; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1960; p++;
    p->type = 8292; p->flags = 0x12; p->getter = 1964; p->putter = 1964; p++;
    p->type = 4170; p->flags = 0x92; p->getter = 788; p->putter = 788; p->offset = 788; p++;
    p->type = 1; p->flags = 0x92; p->getter = 796; p->putter = 796; p->offset = 796; p++;
    p->type = 1; p->flags = 0x92; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = 4171; p->flags = 0x92; p->getter = 792; p->putter = 792; p->offset = 792; p++;
    p->type = 1; p->flags = 0x92; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = 1; p->flags = 0x92; p->getter = 808; p->putter = 808; p->offset = 808; p++;
    p->type = 1; p->flags = 0x92; p->getter = 812; p->putter = 812; p->offset = 812; p++;
    p->type = 1; p->flags = 0x92; p->getter = 816; p->putter = 816; p->offset = 816; p++;
    p->type = 1; p->flags = 0x92; p->getter = 820; p->putter = 820; p->offset = 820; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptObjectPoolEntry; p->f10 = 0; p->putter = 4; p++;
    p->type = 0; p->flags = 0x1082; p->getter = 4; p->offset = 4; p->target = (PropertyTarget)GetObjectPoolShare; p++;
    p->type = 4158; p->flags = 0x92; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = 5; p->flags = 0x12; p->getter = 68; p->putter = 68; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)EnableScriptObjectPoolEntry; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)DisableScriptObjectPoolEntry; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptObjectPoolEntryCount; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ChooseScriptObjectPoolItem; p->putter = 0; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ReleaseScriptObjectPoolItem; p->putter = 1; p++;
    p->type = 8195; p->flags = 0x2; p->getter = 72; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ResetScriptObjectPoolLaunch; p->putter = 0; p++;
    p->type = 6; p->flags = 0x80; p->offset = 76; p++;
    p->type = 8194; p->flags = 0x12; p->getter = 104; p->putter = 104; p++;
    p->type = 8318; p->flags = 0x12; p->getter = 96; p->putter = 96; p++;
    p->type = 8307; p->flags = 0x12; p->getter = 100; p->putter = 100; p++;
    p->type = 2; p->flags = 0x92; p->getter = 112; p->putter = 112; p->offset = 112; p++;
    p->type = 4; p->flags = 0x92; p->getter = 128; p->putter = 128; p->offset = 128; p++;
    p->type = 2; p->flags = 0x92; p->getter = 176; p->putter = 176; p->offset = 176; p++;
    p->type = 2; p->flags = 0x92; p->getter = 192; p->putter = 192; p->offset = 192; p++;
    p->type = 10; p->flags = 0x92; p->getter = 208; p->putter = 208; p->offset = 208; p++;
    p->type = 1; p->flags = 0x92; p->getter = 216; p->putter = 216; p->offset = 216; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ResetScriptObjectPoolTarget; p->putter = 0; p++;
    p->type = 6; p->flags = 0x92; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = 8194; p->flags = 0x12; p->getter = 224; p->putter = 224; p++;
    p->type = 8309; p->flags = 0x12; p->getter = 228; p->putter = 228; p++;
    p->type = 2; p->flags = 0x92; p->getter = 240; p->putter = 240; p->offset = 240; p++;
    p->type = 4166; p->flags = 0x92; p->getter = 256; p->putter = 256; p->offset = 256; p++;
    p->type = 9; p->flags = 0x92; p->getter = 304; p->putter = 304; p->offset = 304; p++;
    p->type = 9; p->flags = 0x92; p->getter = 304; p->putter = 304; p->offset = 304; p++;
    p->type = 10; p->flags = 0x92; p->getter = 320; p->putter = 320; p->offset = 320; p++;
    p->type = 9; p->flags = 0x92; p->getter = 272; p->putter = 272; p->offset = 272; p++;
    p->type = 10; p->flags = 0x92; p->getter = 288; p->putter = 288; p->offset = 288; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ClearScriptObjectPoolHeading; p->putter = 0; p++;
    p->type = 4153; p->flags = 0x92; p->getter = 336; p->putter = 336; p->offset = 336; p++;
    p->type = 6; p->flags = 0x80; p->offset = 84; p++;
    p->type = 8307; p->flags = 0x12; p->getter = 352; p->putter = 352; p++;
    p->type = 1; p->flags = 0x92; p->getter = 340; p->putter = 340; p->offset = 340; p++;
    p->type = 1; p->flags = 0x92; p->getter = 344; p->putter = 344; p->offset = 344; p++;
    p->type = 1; p->flags = 0x92; p->getter = 348; p->putter = 348; p->offset = 348; p++;
    p->type = 6; p->flags = 0x80; p->offset = 88; p++;
    p->type = 8194; p->flags = 0x2; p->getter = 92; p++;
    p->type = 4155; p->flags = 0x882; p->getter = 1360; p->offset = 1360; p->intValue = 0; p++;
    p->type = 4156; p->flags = 0x882; p->getter = 1376; p->offset = 1376; p->intValue = 0; p++;
    p->type = 4156; p->flags = 0x22; p->getter = 1364; p->putter = (sptr)SetObjectCyclerState; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1552; p->putter = 1552; p->offset = 1552; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1560; p->putter = 1560; p->offset = 1560; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1568; p->putter = 1568; p->offset = 1568; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1576; p->putter = 1576; p->offset = 1576; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1584; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1592; p->putter = 1592; p->offset = 1592; p->floatValue = 0.800000011920929f; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1596; p->putter = 1596; p->offset = 1596; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1604; p->putter = 1604; p->offset = 1604; p->floatValue = 0.019999999552965164f; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1616; p->putter = 1616; p->offset = 1616; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1624; p->putter = 1624; p->offset = 1624; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1632; p->putter = 1632; p->offset = 1632; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1648; p->putter = 1648; p->offset = 1648; p++;
    p->type = 1; p->flags = 0x892; p->getter = 1668; p->putter = 1668; p->offset = 1668; p->floatValue = 300.0f; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1680; p->putter = 1680; p->offset = 1680; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1684; p->putter = 1684; p->offset = 1684; p++;
    p->type = 4167; p->flags = 0x22; p->getter = 724; p->putter = (sptr)SetStepSequenceState; p++;
    p->type = 6; p->flags = 0x80; p->offset = 768; p++;
    p->type = 0; p->flags = 0x92; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = 0; p->flags = 0x92; p->getter = 808; p->putter = 808; p->offset = 808; p++;
    p->type = 0; p->flags = 0x92; p->getter = 812; p->putter = 812; p->offset = 812; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptStepSequenceModeOne; p->f10 = 0; p->putter = 0; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)SetScriptStepSequenceCameraMode; p->f10 = 0; p->putter = 0; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptSequenceExtraTarget; p->f10 = 0; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ChooseScriptStepSequenceState; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ResetScriptStepSequence; p->putter = 0; p++;
    p->type = 6; p->flags = 0x92; p->getter = 780; p->putter = 780; p->offset = 780; p++;
    p->type = 0; p->flags = 0x24; p->getter = (sptr)ReadSequenceTarget; p->putter = (sptr)WriteSequenceTarget; p++;
    p->type = 0; p->flags = 0x82; p->getter = 816; p->offset = 816; p++;
    p->type = 6; p->flags = 0x92; p->getter = 732; p->putter = 732; p->offset = 732; p++;
    p->type = 1; p->flags = 0x92; p->getter = 736; p->putter = 736; p->offset = 736; p++;
    p->type = 4169; p->flags = 0x42; p->getter = 720; p->putter = 204; p++;
    p->type = 0; p->flags = 0x92; p->getter = 820; p->putter = 820; p->offset = 820; p++;
    p->type = 1; p->flags = 0x92; p->getter = 904; p->putter = 904; p->offset = 904; p++;
    p->type = 0; p->flags = 0x92; p->getter = 832; p->putter = 832; p->offset = 832; p++;
    p->type = 10; p->flags = 0x92; p->getter = 912; p->putter = 912; p->offset = 912; p++;
    p->type = 10; p->flags = 0x92; p->getter = 912; p->putter = 912; p->offset = 912; p++;
    p->type = 0; p->flags = 0x0; p++;
    p->type = 13; p->flags = 0x92; p->getter = 720; p->putter = 720; p->offset = 720; p++;
    p->type = 1; p->flags = 0x92; p->getter = 724; p->putter = 724; p->offset = 724; p++;
    p->type = 1; p->flags = 0x92; p->getter = 728; p->putter = 728; p->offset = 728; p++;
    p->type = 1; p->flags = 0x92; p->getter = 732; p->putter = 732; p->offset = 732; p++;
    p->type = 1; p->flags = 0x92; p->getter = 736; p->putter = 736; p->offset = 736; p++;
    p->type = 2; p->flags = 0x92; p->getter = 752; p->putter = 752; p->offset = 752; p++;
    p->type = 2; p->flags = 0x92; p->getter = 768; p->putter = 768; p->offset = 768; p++;
    p->type = 1; p->flags = 0x92; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = 1; p->flags = 0x92; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = 6; p->flags = 0xA0; p->putter = (sptr)SetObjectLinkId; p->offset = 812; p++;
    p->type = 2; p->flags = 0x92; p->getter = 784; p->putter = 784; p->offset = 784; p++;
    p->type = 1; p->flags = 0x92; p->getter = 808; p->putter = 808; p->offset = 808; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddStateWalkerGroupId; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)QueueScriptWalkerActivationOnPlayer; p->putter = 0; p++;
    p->type = 5; p->flags = 0x100; p->offset = (sptr)SetStateWalkerGroupMaskBit; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptOscillatorXEntry; p->f10 = 0; p->putter = 0; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptOscillatorYZEntry; p->f10 = 0; p->putter = 0; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 1; p->flags = 0x124; p->getter = (sptr)GetOscillatorEntryPeriod; p->putter = (sptr)SetOscillatorEntryPeriod; p->offset = (sptr)SetOscillatorEntryPeriod; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 104; p->putter = 104; p->offset = 104; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 108; p->putter = 108; p->offset = 108; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 64; p->putter = 64; p->offset = 64; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 56; p->putter = 56; p->offset = 56; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptOscillatorEntryVectorA; p->f10 = 0; p->putter = 4; p++;
    p->type = 2; p->flags = 0x1092; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = 10; p->flags = 0x1092; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 136; p->putter = 136; p->offset = 136; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptOscillatorEntryVectorB; p->f10 = 0; p->putter = 4; p++;
    p->type = 5; p->flags = 0x2; p->getter = 56; p++;
    p->type = 5; p->flags = 0x12; p->getter = 1744; p->putter = 1744; p++;
    p->type = 0; p->flags = 0x92; p->getter = 3088; p->putter = 3088; p->offset = 3088; p++;
    p->type = 8339; p->flags = 0x2; p->getter = 3600; p++;
    p->type = 8307; p->flags = 0x92; p->getter = 3604; p->putter = 3604; p->offset = 3604; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AdvanceScriptMuggshotBossPhase; p->putter = 0; p++;
    p->type = 1; p->flags = 0x4; p->getter = (sptr)GetMuggshotBossLevelFactor; p++;
    p->type = 4175; p->flags = 0x22; p->getter = 1824; p->putter = (sptr)SetTintBlendColliderState; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1852; p->putter = 1852; p->offset = 1852; p++;
    p->type = 1; p->flags = 0x92; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = 0; p->flags = 0x92; p->getter = 92; p->putter = 92; p->offset = 92; p++;
    p->type = 0; p->flags = 0x92; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = 1; p->flags = 0x892; p->getter = 68; p->putter = 68; p->offset = 68; p->floatValue = 1000.0f; p++;
    p->type = 1; p->flags = 0x892; p->getter = 72; p->putter = 72; p->offset = 72; p->floatValue = 2.0f; p++;
    p->type = 1; p->flags = 0x92; p->getter = 76; p->putter = 76; p->offset = 76; p++;
    p->type = 0; p->flags = 0x92; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = 6; p->flags = 0x80; p->offset = 84; p++;
    p->type = 8302; p->flags = 0x12; p->getter = 88; p->putter = 88; p++;
    p->type = 8339; p->flags = 0x2; p->getter = 1556; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1584; p->putter = 1584; p->offset = 1584; p++;
    p->type = 4177; p->flags = 0x92; p->getter = 1604; p->putter = 1604; p->offset = 1604; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1588; p->putter = 1588; p->offset = 1588; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AddPlayerLinkedColliderId; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1616; p->putter = 1616; p->offset = 1616; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1624; p->putter = 1624; p->offset = 1624; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1600; p->putter = 1600; p->offset = 1600; p++;
    p->type = 18; p->flags = 0x400; p->getter = (sptr)AddScriptVaultReactionKey; p->f10 = 0; p->putter = 2; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1612; p++;
    p->type = 6; p->flags = 0x80; p->offset = 1604; p++;
    p->type = 0; p->flags = 0x92; p->getter = 1620; p->putter = 1620; p->offset = 1620; p++;
    p->type = 1; p->flags = 0x80; p->offset = 1672; p++;
    p->type = 8339; p->flags = 0x2; p->getter = 1556; p++;
    p->type = 8339; p->flags = 0x2; p->getter = 1720; p++;
    p->type = 2; p->flags = 0x80; p->offset = 1360; p++;
    p->type = 1; p->flags = 0x80; p->offset = 1384; p++;
    p->type = 10; p->flags = 0x80; p->offset = 1376; p++;
    p->type = 5; p->flags = 0x92; p->getter = 724; p->putter = 724; p->offset = 724; p++;
    p->type = 1; p->flags = 0x92; p->getter = 728; p->putter = 728; p->offset = 728; p++;
    p->type = 6; p->flags = 0x100; p->offset = (sptr)AppendChickenHuntSpawn; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 64; p->putter = 64; p->offset = 64; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 40; p->putter = 40; p->offset = 40; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 68; p->putter = 68; p->offset = 68; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 76; p->putter = 76; p->offset = 76; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 116; p->putter = 116; p->offset = 116; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 144; p->putter = 144; p->offset = 144; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 1; p->flags = 0x1092; p->getter = 148; p->putter = 148; p->offset = 148; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 9; p->flags = 0x1092; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1680; p->putter = 1680; p->offset = 1680; p++;
    p->type = 9; p->flags = 0x92; p->getter = 1136; p->putter = 1136; p->offset = 1136; p++;
    p->type = 8339; p->flags = 0x2; p->getter = 1068; p++;
    p->type = 5; p->flags = 0x92; p->getter = 3108; p->putter = 3108; p->offset = 3108; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1552; p->putter = 1552; p->offset = 1552; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1556; p->putter = 1556; p->offset = 1556; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1560; p->putter = 1560; p->offset = 1560; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1564; p->putter = 1564; p->offset = 1564; p++;
    p->type = 8302; p->flags = 0x22; p->getter = 2096; p->putter = (sptr)SetPathFollowerPath; p++;
    p->type = 8302; p->flags = 0x22; p->getter = 2120; p->putter = (sptr)SetPathFollowerSecondPath; p++;
    p->type = 5; p->flags = 0x92; p->getter = 2820; p->putter = 2820; p->offset = 2820; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptPathFollowerEntry; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptPathFollowerActiveEntry; p->putter = 5; p++;
    p->type = 8330; p->flags = 0x12; p->getter = 2876; p->putter = 2876; p++;
    p->type = 4183; p->flags = 0x122; p->getter = 2868; p->putter = (sptr)SetPathFollowerMode; p->offset = (sptr)SetPathFollowerMode; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)ResetScriptPathFollower; p->putter = 0; p++;
    p->type = 4184; p->flags = 0x92; p->getter = 2864; p->putter = 2864; p->offset = 2864; p++;
    p->type = 5; p->flags = 0x92; p->getter = 2820; p->putter = 2820; p->offset = 2820; p++;
    p->type = 8311; p->flags = 0x12; p->getter = 2840; p->putter = 2840; p++;
    p->type = 8311; p->flags = 0x12; p->getter = 2844; p->putter = 2844; p++;
    p->type = 8272; p->flags = 0x12; p->getter = 2836; p->putter = 2836; p++;
    p->type = 1; p->flags = 0x92; p->getter = 2152; p->putter = 2152; p->offset = 2152; p++;
    p->type = 5; p->flags = 0x92; p->getter = 2136; p->putter = 2136; p->offset = 2136; p++;
    p->type = 9; p->flags = 0x92; p->getter = 1584; p->putter = 1584; p->offset = 1584; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1600; p->putter = 1600; p->offset = 1600; p++;
    p->type = 9; p->flags = 0x92; p->getter = 1616; p->putter = 1616; p->offset = 1616; p++;
    p->type = 10; p->flags = 0x92; p->getter = 1632; p->putter = 1632; p->offset = 1632; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptPointAgainstObjectShape; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TestScriptPointInsideFaceTreeObject; p->putter = 1; p++;
    p->type = 0; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptSeekingAgentObject; p->putter = 1; p++;
    p->type = 8307; p->flags = 0x22; p->getter = 3112; p->putter = (sptr)SetSeekingAgentStateTarget; p++;
    p->type = 8307; p->flags = 0x22; p->getter = 3108; p->putter = (sptr)SetSeekingAgentTarget; p++;
    p->type = 2; p->flags = 0x4; p->getter = (sptr)PickRandomPointOnPointGraph; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1740; p->putter = 1740; p->offset = 1740; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1744; p->putter = 1744; p->offset = 1744; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1748; p->putter = 1748; p->offset = 1748; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1752; p->putter = 1752; p->offset = 1752; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptPathSpeedColliderPath; p->putter = 2; p++;
    p->type = 4176; p->flags = 0x22; p->getter = 2992; p->putter = (sptr)SetModeWalkerMode; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)ResetScriptEntryQueue; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)BindScriptEntryQueueToObject; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)UnbindScriptEntryQueue; p->putter = 0; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind0; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind1; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind10; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind2; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind3; p->putter = 1; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind4; p->putter = 2; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind5; p->putter = 4; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind6; p->putter = 3; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind7; p->putter = 3; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind8; p->putter = 3; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind9; p->putter = 2; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind11; p->putter = 1; p++;
    p->type = 0; p->flags = 0x92; p->getter = 104; p->putter = 104; p->offset = 104; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AddScriptQueueEntryKind12; p->putter = 0; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)StartScriptColorFade; p->putter = 0; p++;
    p->type = 13; p->flags = 0x92; p->getter = 60; p->putter = 60; p->offset = 60; p++;
    p->type = 13; p->flags = 0x92; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = 13; p->flags = 0x92; p->getter = 68; p->putter = 68; p->offset = 68; p++;
    p->type = 1; p->flags = 0x92; p->getter = 72; p->putter = 72; p->offset = 72; p++;
    p->type = 1; p->flags = 0x92; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = 1; p->flags = 0x92; p->getter = 76; p->putter = 76; p->offset = 76; p++;
    p->type = 4188; p->flags = 0x92; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = 8195; p->flags = 0x12; p->getter = 1544; p->putter = 1544; p++;
    p->type = 4190; p->flags = 0x22; p->getter = 1360; p->putter = (sptr)SetClockwerkBossMode; p++;
    p->type = 0; p->flags = 0x20; p->putter = (sptr)SetClockwerkBossLookEnabled; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PlayScriptClockwerkBossHitAnimation; p->putter = 0; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptClockwerkBossHitAnimation; p->putter = 1; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1788; p->putter = 1788; p->offset = 1788; p++;
    p->type = 1; p->flags = 0x92; p->getter = 1792; p->putter = 1792; p->offset = 1792; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)PlaceScriptJetpackAtAnchor; p->putter = 0; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = 4191; p->flags = 0xA2; p->getter = 1360; p->putter = (sptr)SetClockwerkHeadState; p->offset = 1360; p++;
    p->type = 5; p->flags = 0x122; p->getter = 3164; p->putter = (sptr)SetMzRubyBossTempo; p->offset = (sptr)SetMzRubyBossTempo; p++;
    p->type = 5; p->flags = 0x122; p->getter = 3168; p->putter = (sptr)SetMzRubyBossResponseDelay; p->offset = (sptr)SetMzRubyBossResponseDelay; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptMzRubyBossPendingTimeline; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)EndScriptMzRubyBossTimeline; p->putter = 0; p++;
    p->type = 8339; p->flags = 0x2; p->getter = 3156; p++;
    p->type = 8307; p->flags = 0x12; p->getter = 3144; p->putter = 3144; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptMzRubyBossSyncedPlayer; p->putter = 2; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)RemoveScriptMzRubyBossEntry; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)DecrementScriptMzRubyBossGauge; p->putter = 0; p++;
    p->type = 8307; p->flags = 0x12; p->getter = 1660; p->putter = 1660; p++;
    p->type = 8335; p->flags = 0x12; p->getter = 1576; p->putter = 1576; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AppendScriptMzRubyTimelineNote; p->putter = 3; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AppendScriptMzRubyTimelineScriptEvent; p->putter = 3; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AppendScriptMzRubyTimelineResponseStart; p->putter = 2; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AppendScriptMzRubyTimelineResponseEnd; p->putter = 2; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AppendScriptMzRubyTimelineCallStart; p->putter = 2; p++;
    p->type = 18; p->flags = 0x401; p->getter = p->f10 = (sptr)AppendScriptMzRubyTimelineCallEnd; p->putter = 2; p++;
    p->type = 5; p->flags = 0x12; p->getter = 3088; p->putter = 3088; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SetScriptPandaKingBossValues; p->putter = 3; p++;
    p->type = 0; p->flags = 0x12; p->getter = 3108; p->putter = 3108; p++;
    p->type = 4199; p->flags = 0x22; p->getter = 1552; p->putter = (sptr)SetHitCountColliderState; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)SendScriptHitCountColliderRequest; p->putter = 1; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1680; p->putter = 1680; p->offset = 1680; p++;
    p->type = 5; p->flags = 0x92; p->getter = 1684; p->putter = 1684; p->offset = 1684; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptHitCountColliderId; p->putter = 1; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)AddScriptHitCountColliderItem; p->putter = 1; p++;
    p->type = 5; p->flags = 0x12; p->getter = 1360; p->putter = 1360; p++;
    p->type = 8311; p->flags = 0x12; p->getter = 1368; p->putter = 1368; p++;
    p->type = 18; p->flags = 0x1; p->getter = 0; p->f10 = (sptr)TakeScriptCountedColliderTouch; p->putter = 2;
}
