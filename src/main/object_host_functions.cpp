// SPDX-License-Identifier: CC0-1.0
// 0x1000C8 to 0x112698 (.rodata from 0x248D80, .data from 0x2505D8): the script host functions
// on objects (each a tag 0x21 function taking its object, the argument count and the arguments)
// and FillObjectPropertyTable, which fills the property records of g_objectPropertyDescriptors,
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
#include "functions/agent.h"
#include "functions/effect_spawner.h"
#include "functions/placed_object.h"

// The shared shape of every script function below: construct the result, store the arguments
// (StoreScriptArgumentsVa) and move what it gives back into the result, do the work (a function
// that gives nothing back tags the result SCRIPT_TAG_NOTHING), then copy the result out to the
// caller's place. DestroyScriptValue's second argument is GCC's in-charge flag, SCRIPT_VALUE_LOCAL
// for a local (script_value.h).
#define SCRIPT_VALUE_LOCAL 2

// The kinds a property's arguments are read as (StoreScriptArgumentsVa's fourth argument): one word per
// argument, copied from the file's .rodata into the frame as one block.
struct Kinds2 { s32 k[2]; };
struct Kinds3 { s32 k[3]; };
struct Kinds4 { s32 k[4]; };
struct Kinds5 { s32 k[5]; };
struct Kinds6 { s32 k[6]; };
// A signature stored one word longer than the arguments it is read for (its 0 is padding).
struct PaddedKinds3 { Kinds3 kinds; s32 padding; };
struct PaddedKinds5 { Kinds5 kinds; s32 padding; };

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

// The getters, setters and target functions of other files that FillObjectPropertyTable names,
// declared as their files define them.
void StorePlacedObjectLocalVelocity();
void StorePlacedObjectLocalSpin();
void GetPlacedObjectLocalVelocity();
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
void SetPathFollowerPath(PathFollower* self, PathCurveObject* arg);
void SetPathFollowerSecondPath(u8* self, PathCurveObject* obj);
void SetPathFollowerMode(PathFollower* self, s32 mode);

// The file's .rodata: the argument signatures its functions copy, in retail's order.
extern const Kinds2 g_createScriptObjectCopyArgKinds = { { ARG_OBJECT, ARG_OBJECT } };
extern const Kinds2 g_setScriptExtraObjectPropertyBoolArgKinds = { { ARG_PROPERTY_ID, ARG_BOOL } };
extern const Kinds2 g_setScriptExtraObjectPropertyIntArgKinds = { { ARG_PROPERTY_ID, ARG_INT } };
extern const Kinds2 g_setScriptExtraObjectPropertyFloatArgKinds = { { ARG_PROPERTY_ID, ARG_FLOAT } };
extern const Kinds2 g_setScriptExtraObjectPropertyVectorBArgKinds = { { ARG_PROPERTY_ID, ARG_VECTOR_B } };
extern const Kinds2 g_setScriptExtraObjectPropertyPairArgKinds = { { ARG_PROPERTY_ID, ARG_PAIR } };
extern const Kinds2 g_setScriptExtraObjectPropertyWordArgKinds = { { ARG_PROPERTY_ID, ARG_ID } };
extern const Kinds2 g_setScriptExtraObjectPropertyVectorAArgKinds = { { ARG_PROPERTY_ID, ARG_VECTOR_A } };
extern const PaddedKinds3 g_setScriptValueAttachmentArgKinds = { { { ARG_FLOAT, ARG_FLOAT, ARG_WORD } }, 0 };
extern const Kinds2 g_setScriptElementsScrollScaleArgKinds = { { ARG_FLOAT, ARG_FLOAT } };
extern const PaddedKinds5 g_startScriptSoundWithParamsArgKinds = { { { ARG_SOUND_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_PAIR } }, 0 };
extern const Kinds4 g_setScriptTransformObjectKeyedValueArgKinds = { { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID } };
extern const Kinds4 g_createScriptAnimationPlayerArgKinds = { { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT, ARG_WORD } };
extern const PaddedKinds5 g_findOrCreateScriptSeekedAnimationPlayerArgKinds = { { { ARG_OBJECT, ARG_WORD, ARG_FLOAT, ARG_FLOAT, ARG_WORD } }, 0 };
extern const PaddedKinds3 g_seekScriptAnimationPlayerArgKinds = { { { ARG_WORD, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const Kinds2 g_releaseScriptPlayerAttachmentArgKinds = { { ARG_ID, ARG_WORD } };
extern const Kinds6 g_addScriptSpawnRangeEntryArgKinds = { { ARG_ID, ARG_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT } };
extern const Kinds6 g_sendScriptHoldingMemberTwoVectorMessageArgKinds = { { ARG_WORD, ARG_OBJECT, ARG_VECTOR_A, ARG_VECTOR_A, ARG_FLOAT, ARG_FLOAT } };
extern const PaddedKinds3 g_createScriptStateWalkerArgKinds = { { { ARG_OBJECT, ARG_ID, ARG_WORD } }, 0 };
extern const PaddedKinds3 g_scatterScriptRandomCoinsArgKinds = { { { ARG_INT, ARG_INT, ARG_VECTOR_A } }, 0 };
extern const Kinds2 g_setScriptIopChannel2SettingArgKinds = { { ARG_WORD, ARG_INT } };
extern const PaddedKinds3 g_setScriptEntrySlotValueArgKinds = { { { ARG_LEVEL, ARG_ID, ARG_INT } }, 0 };
extern const Kinds2 g_getScriptEntrySlotValueArgKinds = { { ARG_LEVEL, ARG_ID } };
extern const Kinds2 g_showScriptPauseMenuPageWithArgKinds = { { ARG_WORD, ARG_OBJECT } };
extern const Kinds2 g_setScriptCachedVoiceParamArgKinds = { { ARG_INT, ARG_INT } };
extern const Kinds2 g_refreshScriptCachedVoiceParamArgKinds = { { ARG_INT, ARG_BOOL } };
extern const PaddedKinds3 g_setScriptCameraControllerSettingsArgKinds = { { { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const PaddedKinds3 g_testScriptSphereInCameraViewArgKinds = { { { ARG_VECTOR_A, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const Kinds2 g_setScriptAgentStateClipIdArgKinds = { { ARG_WORD, ARG_ID } };
extern const Kinds4 g_addScriptAgentClipGroupArgKinds = { { ARG_ID, ARG_ID, ARG_ID, ARG_ID } };
extern const PaddedKinds3 g_setScriptAimBlendGridVectorArgKinds = { { { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const Kinds4 g_addScriptObjectPoolEntryArgKinds = { { ARG_ID, ARG_INT, ARG_BOOL, ARG_BOOL } };
extern const Kinds2 g_setScriptObjectPoolEntryCountArgKinds = { { ARG_ID, ARG_INT } };
extern const Kinds4 g_addScriptOscillatorEntryVectorAArgKinds = { { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT } };
extern const PaddedKinds5 g_addScriptPathFollowerActiveEntryArgKinds = { { { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT, ARG_OBJECT, ARG_OBJECT } }, 0 };
extern const Kinds2 g_setScriptPathSpeedColliderPathArgKinds = { { ARG_OBJECT, ARG_FLOAT } };
extern const Kinds2 g_addScriptQueueEntryKind4ArgKinds = { { ARG_ID, ARG_FLOAT } };
extern const Kinds4 g_addScriptQueueEntryKind5ArgKinds = { { ARG_ID, ARG_WORD, ARG_WORD, ARG_BOOL } };
extern const PaddedKinds3 g_addScriptQueueEntryKind6ArgKinds = { { { ARG_ID, ARG_FLOAT, ARG_BOOL } }, 0 };
extern const PaddedKinds3 g_addScriptQueueEntryKind8ArgKinds = { { { ARG_ID, ARG_WORD, ARG_BOOL } }, 0 };
extern const Kinds2 g_addScriptQueueEntryKind9ArgKinds = { { ARG_ID, ARG_BOOL } };
extern const Kinds2 g_addScriptMzRubyBossSyncedPlayerArgKinds = { { ARG_OBJECT, ARG_INT } };
extern const PaddedKinds3 g_appendScriptMzRubyTimelineNoteArgKinds = { { { ARG_INT, ARG_FLOAT, ARG_WORD } }, 0 };
extern const PaddedKinds3 g_appendScriptMzRubyTimelineScriptEventArgKinds = { { { ARG_INT, ARG_FLOAT, ARG_ID } }, 0 };
extern const Kinds2 g_appendScriptMzRubyTimelineResponseStartArgKinds = { { ARG_INT, ARG_FLOAT } };
extern const PaddedKinds3 g_setScriptPandaKingBossValuesArgKinds = { { { ARG_OBJECT, ARG_OBJECT, ARG_OBJECT } }, 0 };
extern const Kinds2 g_takeScriptCountedColliderTouchArgKinds = { { ARG_OBJECT, ARG_BOOL } };

// The file's .data: the property descriptors, filled at startup by FillObjectPropertyTable.
PropertyDescriptor g_objectPropertyDescriptors[1179];

// Script function: whether the object is of the given kind (class or one of its parents), as a
// bool.
ScriptValue* TestScriptObjectOfKind(ScriptValue* ret, void* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 kind;
    InitScriptValue(&result);
    kinds = ARG_CLASS_KIND;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &kind);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsObjectOfKind((BaseObject*)obj, kind));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: puts the object's key on its owner's list (AddObjectKeyToOwner).
ScriptValue* AddScriptObjectKeyToOwner(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddObjectKeyToOwner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the object's class method 3 (taking it out of play).
ScriptValue* RemoveScriptObjectFromParentList(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    obj->desc->removeFromParent(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the object's class method 2 (putting it into play).
ScriptValue* AddScriptObjectToParentList(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    obj->desc->addToParent(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: makes a copy of the object in the given world under the given parent, and
// gives the new object back as a pointer value.
ScriptValue* CreateScriptObjectCopy(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    World* world;
    BaseObject* parent;
    InitScriptValue(&result);
    kinds = g_createScriptObjectCopyArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &world, &parent);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValuePointerB(&result, CreateObjectCopy(obj, world, parent));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the object's class method 0x15 to move it under the given parent.
ScriptValue* ReparentScriptObject(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    BaseObject* parent;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &parent);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    obj->desc->reparent(obj, parent);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the object is the given object or lies under it, as a bool.
ScriptValue* TestScriptObjectDescendantOf(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    BaseObject* ancestor;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &ancestor);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 isDescendant = IsObjectDescendantOf(obj, ancestor);
    SetScriptValueBool(&result, isDescendant);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the object's id (or its alias id) is the given id, as a bool.
ScriptValue* TestScriptObjectIdMatch(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 id;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 matches = MatchesObjectId(obj, id);
    SetScriptValueBool(&result, matches);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the extra property (id, bool) on the object.
ScriptValue* SetScriptExtraObjectPropertyBool(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 property;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyBoolArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetExtraObjectPropertyBool(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the extra property (id, int) on the object.
ScriptValue* SetScriptExtraObjectPropertyInt(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 property;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyIntArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetExtraObjectPropertyInt(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the extra property (id, float) on the object.
ScriptValue* SetScriptExtraObjectPropertyFloat(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 property;
    f32 value;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyFloatArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetExtraObjectPropertyFloat(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads an index and a vector from the arguments and stores the vector as that extra
// property of the object (SetExtraObjectPropertyVectorB); gives back the void script value.
ScriptValue* SetScriptExtraObjectPropertyVectorB(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    Quad16 vec;
    ScriptValue stored;
    s32 property;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyVectorBArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &vec);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetExtraObjectPropertyVectorB(obj, property, &vec);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads an index and a vector from the arguments and stores its pair payload as that
// extra property of the object (SetExtraObjectPropertyPair); gives back the void script value.
ScriptValue* SetScriptExtraObjectPropertyPair(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    Quad16 vec;
    ScriptValue stored;
    s32 property;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyPairArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &vec);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetExtraObjectPropertyPair(obj, property, &vec);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the extra property (id, word) on the object, stored as an int.
ScriptValue* SetScriptExtraObjectPropertyWord(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 property;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyWordArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetExtraObjectPropertyWord(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads an index and a vector from the arguments and stores it as that extra
// property of the object in the A form (SetExtraObjectPropertyVectorA); gives back the void
// script value.
ScriptValue* SetScriptExtraObjectPropertyVectorA(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    Quad16 vec;
    ScriptValue stored;
    s32 property;
    InitScriptValue(&result);
    kinds = g_setScriptExtraObjectPropertyVectorAArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &property, &vec);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetExtraObjectPropertyVectorA(obj, property, &vec);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the value of each of the placed object's part records to -1.
ScriptValue* ClearScriptObjectRecordValues(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearObjectRecordValues(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the hold flag of the object's aim attachment.
ScriptValue* ClearScriptAimHold(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearAimHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the hold flag of the object's aim attachment.
ScriptValue* SetScriptAimHold(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAimHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads a mode, two floats (x, y) and passes them to SetValueAttachment, which
// creates the object's own value attachment on first use and stores mode, x and y in it.
ScriptValue* SetScriptValueAttachment(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    f32 tiltScale;
    f32 sampleTime;
    s32 mode;
    InitScriptValue(&result);
    kinds = g_setScriptValueAttachmentArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 3, args, &kinds, &tiltScale, &sampleTime, &mode);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetValueAttachment(obj, mode, tiltScale, sampleTime);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the scroll scale (x, y) of the object's scrolling elements (those of kind
// 6).
ScriptValue* SetScriptElementsScrollScale(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    f32 x;
    f32 y;
    InitScriptValue(&result);
    kinds = g_setScriptElementsScrollScaleArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &x, &y);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetElementsScrollScale(obj, x, y);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the crossfade ratio of the object's crossfade elements and, recursively,
// of its children's.
ScriptValue* SetScriptCrossfadeRatioDeep(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 ratio;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &ratio);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetCrossfadeRatioDeep(obj, ratio);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: starts a sound on the object from a sound id, three floats (outer range, inner
// range, base volume) and a vector (StartSoundWithParams), replacing the sound it was playing.
ScriptValue* StartScriptSoundWithParams(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds5 kinds;
    Quad16 vec;
    ScriptValue stored;
    s32 soundId;
    f32 outerRange, innerRange, baseVolume;
    InitScriptValue(&result);
    kinds = g_startScriptSoundWithParamsArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 5, args, &kinds, &soundId, &outerRange, &innerRange, &baseVolume, &vec);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    StartSoundWithParams(obj, soundId, (U64P*)&vec, outerRange, innerRange, baseVolume);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: stops the sound the object is playing, if any.
ScriptValue* StopScriptPlayingSound(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    StopPlayingSound(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: fades the placed object in over the given time in seconds.
ScriptValue* FadeInScriptPlacedObject(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 time;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &time);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    FadeInPlacedObject((Collider*)obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: fades the placed object out over the given time in seconds (at once when it is
// 0).
ScriptValue* FadeOutScriptPlacedObject(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 time;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &time);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)FadeOutPlacedObject((Collider*)obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: finds the state walker of the object (with the given owner id, or any for -1)
// and gives it back as a pointer value.
ScriptValue* FindScriptObjectHandle(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 ownerId;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &ownerId);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValuePointerB(&result, FindObjectHandle(obj, ownerId));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: finds the animation player of the object (for the given animation id, or any
// for -1) and gives it back as a pointer value.
ScriptValue* FindScriptObjectAnimationPlayer(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 key;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &key);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValuePointerB(&result, FindObjectAnimationPlayer(obj, key));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: looks from the object up through its parents for a position or orientation
// attachment that is a track pose source and gives back its animation player.
ScriptValue* FindScriptTrackPlayer(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValuePointerB(&result, FindTrackPlayer(obj));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the placed object's class method 0x1F to copy the frame of the other
// placed object.
ScriptValue* CopyScriptPlacedObjectFrame(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    PlacedObject* other;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &other);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    obj->desc02()->copyFrameFrom(obj, other);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the two objects the placed object follows (its position follower and its
// rotation follower).
ScriptValue* SetScriptFollowObjects(ScriptValue* ret, PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    BaseObject* positionFollower;
    BaseObject* rotationFollower;
    InitScriptValue(&result);
    kinds = g_createScriptObjectCopyArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &positionFollower, &rotationFollower);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetFollowObjects(obj, positionFollower, rotationFollower);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the four bits of the collider's flags starting at bit 36 to the given
// value.
ScriptValue* SetScriptColliderFlagNibble36(ScriptValue* ret, Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 value;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetColliderFlagNibble36(obj, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the point lies inside the collider (IsPointInsideCollider).
ScriptValue* TestScriptPointInsideCollider(ScriptValue* ret, Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Quad4 point;
    ScriptValue stored;
    s32 kinds;
    InitScriptValue(&result);
    kinds = ARG_VECTOR_A;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &point);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 inside = IsPointInsideCollider(obj, (Vec4*)&point);
    SetScriptValueBool(&result, inside);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four integers (a flag, two keys and a value) and upserts that entry in the
// transform object's keyed table (SetTransformObjectKeyedValue).
ScriptValue* SetScriptTransformObjectKeyedValue(ScriptValue* ret, TransformObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    InitScriptValue(&result);
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &flag, &id, &key, &state);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetTransformObjectKeyedValue(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: places the player, or only the camera when there is none, at the arrival point
// (PlaceAtArrivalPoint).
ScriptValue* PlaceScriptAtArrivalPoint(ScriptValue* ret, TransformObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PlaceAtArrivalPoint((TransformSet*)obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: starts the finish of the object's sub group (StartObjectSubGroupFinish).
ScriptValue* StartScriptObjectSubGroupFinish(ScriptValue* ret, ObjectSubGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    StartObjectSubGroupFinish(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: creates an animation player for an owner object from two floats and a flags word
// (CreateAnimationPlayerReturned) and gives the player back as the script's result.
ScriptValue* CreateScriptAnimationPlayer(ScriptValue* ret, Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    BaseObject* owner;
    f32 startTime;
    f32 speed;
    s32 flags;
    InitScriptValue(&result);
    kinds = g_createScriptAnimationPlayerArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &owner, &startTime, &speed, &flags);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    void* player = CreateAnimationPlayerReturned(obj, owner, startTime, speed, flags);
    SetScriptValuePointerB(&result, player);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: finds the animation player of a key object or creates one, seeks it with the two
// floats given, and gives the player back as the script's result.
ScriptValue* FindOrCreateScriptSeekedAnimationPlayer(ScriptValue* ret, Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds5 kinds;
    ScriptValue stored;
    BaseObject* key;
    s32 mode;
    f32 time;
    f32 speed;
    s32 flags;
    InitScriptValue(&result);
    kinds = g_findOrCreateScriptSeekedAnimationPlayerArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 5, args, &kinds, &key, &mode, &time, &speed, &flags);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValuePointerB(&result, FindOrCreateSeekedAnimationPlayer(obj, key, mode, flags, time, speed));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: gives the time of the animation's marker with the given key as a float (0 if
// it has none).
ScriptValue* GetScriptAnimationMarkerTime(ScriptValue* ret, Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 key;
    InitScriptValue(&result);
    kinds = ARG_ID;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &key);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    f32 time = GetAnimationMarkerTime(obj, key);
    SetScriptValueFloat(&result, time);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: moves an animation player's time by a mode, a time and a speed
// (SeekAnimationPlayer): mode 0 is absolute, 1 relative to the current time, 2 and 3 relative to
// the animation's length.
ScriptValue* SeekScriptAnimationPlayer(ScriptValue* ret, AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 mode;
    f32 time;
    f32 speed;
    InitScriptValue(&result);
    kinds = g_seekScriptAnimationPlayerArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 3, args, &kinds, &mode, &time, &speed);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SeekAnimationPlayer(obj, mode, time, speed);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: stops the animation player (StopAnimationPlayer).
ScriptValue* StopScriptAnimationPlayer(ScriptValue* ret, void* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    StopAnimationPlayer((AnimationPlayer*)obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: applies every pose source on the animation player's list, with the given flag.
ScriptValue* ApplyScriptListedPoseSources(ScriptValue* ret, void* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 flag;
    InitScriptValue(&result);
    kinds = ARG_INT;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &flag);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ApplyListedPoseSources((AnimationPlayer*)obj, flag);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: finds the animation player's attachment of the given owner and releases it in
// the given way.
ScriptValue* ReleaseScriptPlayerAttachment(ScriptValue* ret, void* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 owner;
    s32 how;
    InitScriptValue(&result);
    kinds = g_releaseScriptPlayerAttachmentArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &owner, &how);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)ReleasePlayerAttachment(obj, owner, how);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the found flag of the attached set's tracked nodes.
ScriptValue* ClearScriptAttachedSetTrackedNodes(ScriptValue* ret, AttachedSet* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearAttachedSetTrackedNodes(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the masked collider's class method 0x48 (its activation).
ScriptValue* HandleScriptMaskedColliderActivation(ScriptValue* ret, MaskedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    obj->desc20()->handleActivation(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four integers and sets that entry of the trigger zone's zone table
// (SetTriggerZoneEntry).
ScriptValue* SetScriptTriggerZoneEntry(ScriptValue* ret, TriggerZone* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    InitScriptValue(&result);
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &flag, &id, &key, &state);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetTriggerZoneEntry(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four integers and sets that entry of the zone collider's zone table
// (SetZoneColliderEntry).
ScriptValue* SetScriptZoneColliderEntry(ScriptValue* ret, ZoneCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    InitScriptValue(&result);
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &flag, &id, &key, &state);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetZoneColliderEntry(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: makes the switched collider the active one unless it already is.
ScriptValue* ActivateScriptSwitchedColliderUnlessActive(ScriptValue* ret, SwitchedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ActivateSwitchedColliderUnlessActive(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: asks the switched collider's class (method 0x4B) whether the given request is
// blocked, and gives the answer as a bool.
ScriptValue* TestScriptImmuneToHit(ScriptValue* ret, SwitchedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 request;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &request);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 blocked = obj->desc05()->isImmuneToHit(obj, request);
    SetScriptValueBool(&result, blocked);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the state trigger's state from a message value, mapping 0, 1 and 2 to its
// states 2, 0 and 1 and ignoring others.
ScriptValue* SetScriptStateTriggerStateFromMessage(ScriptValue* ret, StateTrigger* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 message;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &message);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetStateTriggerStateFromMessage(obj, message);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four integers and upserts them as an entry of the state trigger's table of
// at most 8 entries (AddStateTriggerTableEntry).
ScriptValue* AddScriptStateTriggerTableEntry(ScriptValue* ret, StateTrigger* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    InitScriptValue(&result);
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &flag, &id, &key, &state);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddStateTriggerTableEntry(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the timed object's class method 0x49 with the given mode, when the class
// has it.
ScriptValue* SetScriptTimedObjectMode(ScriptValue* ret, TimedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 mode;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &mode);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    void (*setMode)(TimedObject*, s32) = obj->desc30()->setMode;
    if (setMode != 0) {
        setMode(obj, mode);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the timed object's class method 0x4A (ending it) when the class has it.
ScriptValue* RequestScriptTimedObjectEnd(ScriptValue* ret, TimedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    void (*requestEnd)(TimedObject*) = obj->desc30()->requestEnd;
    if (requestEnd != 0) {
        requestEnd(obj);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the timed group's fade rate so a fade in takes the given time in seconds.
ScriptValue* SetScriptTimedGroupFadeInTime(ScriptValue* ret, TimedGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 time;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &time);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetTimedGroupFadeInTime(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the timed group's fade rate so a fade time takes the given time in
// seconds.
ScriptValue* SetScriptTimedGroupFadeOutTime(ScriptValue* ret, TimedGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 time;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &time);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetTimedGroupFadeOutTime(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: holds the effect spawner (it spawns nothing) for the given time in seconds from now.
ScriptValue* HoldScriptEffectSpawnerFor(ScriptValue* ret, EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 time;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &time);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)HoldEffectSpawnerFor(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: stops the effect spawner until it is resumed (StopEffectSpawner).
ScriptValue* StopScriptEffectSpawner(ScriptValue* ret, EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    StopEffectSpawner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: resumes the effect spawner, ending any hold (ResumeEffectSpawner).
ScriptValue* ResumeScriptEffectSpawner(ScriptValue* ret, EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResumeEffectSpawner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads two integers and four floats and adds them as a range entry to the effect
// spawner's own spawn record (AddSpawnRangeEntry).
ScriptValue* AddScriptSpawnRangeEntry(ScriptValue* ret, EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    ScriptValue stored;
    s32 fromId, toId;
    f32 radiusStart, widthStart, radiusEnd, widthEnd;
    InitScriptValue(&result);
    kinds = g_addScriptSpawnRangeEntryArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 6, args, &kinds, &fromId, &toId, &radiusStart, &widthStart, &radiusEnd, &widthEnd);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddSpawnRangeEntry(obj, fromId, toId, radiusStart, widthStart, radiusEnd, widthEnd);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads two integers and four floats and adds them as a range entry to the record
// member's spawn record (AddRecordMemberRangeEntry); same arguments as AddScriptSpawnRangeEntry.
ScriptValue* AddScriptRecordMemberRangeEntry(ScriptValue* ret, RecordMember* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    ScriptValue stored;
    s32 fromId, toId;
    f32 radiusStart, widthStart, radiusEnd, widthEnd;
    InitScriptValue(&result);
    kinds = g_addScriptSpawnRangeEntryArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 6, args, &kinds, &fromId, &toId, &radiusStart, &widthStart, &radiusEnd, &widthEnd);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddRecordMemberRangeEntry(obj, fromId, toId, radiusStart, widthStart, radiusEnd, widthEnd);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sends an empty (cleared 0x50 byte) message to the object through its class
// method 0x1B; used for the object of class 0xC7A.
ScriptValue* SendScriptHoldingMemberEmptyMessage(ScriptValue* ret, HoldingMember* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SendEmptyMessage(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads two integers, two vectors and two floats and sends them as a two-vector
// message to the member object (SendTwoVectorMessage); same arguments as the C78 version.
ScriptValue* SendScriptHoldingMemberTwoVectorMessage(ScriptValue* ret, HoldingMember* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    Quad4 firstVector;
    Quad4 secondVector;
    ScriptValue stored;
    s32 kind;
    s32 owner;
    f32 scale;
    f32 radius;

    InitScriptValue(&result);
    kinds = g_sendScriptHoldingMemberTwoVectorMessageArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 6, args, &kinds, &kind, &owner, &firstVector, &secondVector, &scale, &radius);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SendTwoVectorMessage(obj, kind, owner, (Quad16*)&firstVector, (Quad16*)&secondVector, scale, radius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sends an empty (cleared 0x50 byte) message to the object through its class
// method 0x1B; used for the object of class 0xC78.
ScriptValue* SendScriptMemberGroupEmptyMessage(ScriptValue* ret, MemberGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SendEmptyMessage(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads two integers, two vectors and two floats and sends them as a two-vector
// message to the member group (SendTwoVectorMessage); same arguments as the C7A version.
ScriptValue* SendScriptMemberGroupTwoVectorMessage(ScriptValue* ret, MemberGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    Quad4 firstVector;
    Quad4 secondVector;
    ScriptValue stored;
    s32 kind;
    s32 owner;
    f32 scale;
    f32 radius;

    InitScriptValue(&result);
    kinds = g_sendScriptHoldingMemberTwoVectorMessageArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 6, args, &kinds, &kind, &owner, &firstVector, &secondVector, &scale, &radius);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SendTwoVectorMessage(obj, kind, owner, (Quad16*)&firstVector, (Quad16*)&secondVector, scale, radius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: creates a state walker on a state graph from an object, a start entry id and a
// player flags word (CreateStateWalker) and gives the walker back as the script's result.
ScriptValue* CreateScriptStateWalker(ScriptValue* ret, StateGraph* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 object;
    s32 startKey;
    s32 playerFlags;
    InitScriptValue(&result);
    kinds = g_createScriptStateWalkerArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 3, args, &kinds, &object, &startKey, &playerFlags);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    void* walker = CreateStateWalker(obj, (void*)object, startKey, playerFlags);
    SetScriptValuePointerB(&result, walker);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: destroys the state walker, stopping its animation player and taking it off its
// lists.
ScriptValue* DestroyScriptStateWalker(ScriptValue* ret, void* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    DestroyStateWalker((StateWalker*)obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: scatters a random number of objects (between the two integers) around a point
// given as a vector (ScatterRandomCoins).
ScriptValue* ScatterScriptRandomCoins(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Quad4 point;
    ScriptValue stored;
    s32 fewest;
    s32 most;
    InitScriptValue(&result);
    kinds = g_scatterScriptRandomCoinsArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 3, args, &kinds, &fewest, &most, &point);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ScatterRandomCoins(obj, fewest, most, &point);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the IOP channel 2 setting (index, value) as the world's only one.
ScriptValue* SetScriptIopChannel2Setting(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptIopChannel2SettingArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetIopChannel2Setting(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an IOP channel 2 setting (index, value) to the world's list, which holds
// up to four.
ScriptValue* PushScriptIopChannel2Setting(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptIopChannel2SettingArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)PushIopChannel2Setting(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: removes the last IOP channel 2 setting of the world's list and applies the one
// before it (nothing when only one is left).
ScriptValue* PopScriptIopChannel2Setting(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PopIopChannel2Setting(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the given level has been visited (bit 0x1 of its save word), as a bool.
ScriptValue* IsScriptLevelVisited(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsLevelVisited(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the given level's vault key has been found (bit 0x2 of its save word,
// all its clue bottles collected [inference]), as a bool.
ScriptValue* IsScriptKeyFound(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsKeyFound(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the given level's vault has been opened (bit 0x4 of its save word), as a
// bool.
ScriptValue* IsScriptVaultOpened(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsVaultOpened(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the given level's Master Thief Sprint has been beaten (bit 0x8 of its
// save word), as a bool.
ScriptValue* IsScriptSprintBeaten(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsSprintBeaten(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the entry has a one-bit requirement (its flag 2) and the current entry
// has bit 1 set, as a bool.
ScriptValue* IsScriptKeyUnlocked(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsKeyUnlocked(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the entry has a two-bit requirement (its flag 4) and the current entry
// has all of its two low bits set, as a bool.
ScriptValue* IsScriptVaultUnlocked(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsVaultUnlocked(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the entry has a three-bit requirement (its flag 8) and the current
// entry has all of its three low bits set, as a bool.
ScriptValue* IsScriptSprintUnlocked(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_LEVEL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsSprintUnlocked(obj, level));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: sets a value in one of the four slots of a level entry's slot table, keyed by the
// middle argument (SetEntrySlotValue).
ScriptValue* SetScriptEntrySlotValue(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 entry;
    s32 key;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptEntrySlotValueArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 3, args, &kinds, &entry, &key, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetEntrySlotValue(obj, entry, key, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: gives the value of the slot with the given key in a level entry's four slots
// (0 if none).
ScriptValue* GetScriptEntrySlotValue(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 entry;
    s32 key;
    InitScriptValue(&result);
    kinds = g_getScriptEntrySlotValueArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &entry, &key);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 slotValue = GetEntrySlotValue(obj, entry, key);
    SetScriptValueInt(&result, slotValue);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether an episode has been visited (IsEpisodeVisited), as a bool.
ScriptValue* IsScriptEpisodeVisited(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 episode;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &episode);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsEpisodeVisited(obj, episode));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether an episode's boss is beaten (IsBossBeaten), as a bool.
ScriptValue* IsScriptBossBeaten(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 episode;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &episode);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsBossBeaten(obj, episode));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: gives the save data's completion percentage as an int.
ScriptValue* RecomputeScriptSaveCompletion(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueInt(&result, RecomputeSaveCompletion(obj));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: pops the element stack when a step sequence is active and in mode 1 or 2 (and
// not in state 4).
ScriptValue* PopScriptActiveSequenceElement(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PopActiveSequenceElement(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: shows the pause menu's page with the given layer page and value.
ScriptValue* ShowScriptPauseMenuPageWith(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 page;
    s32 value;
    InitScriptValue(&result);
    kinds = g_showScriptPauseMenuPageWithArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &page, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ShowPauseMenuPageWith(obj, page, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds one hold on the letterbox screen element, which is shown by the first
// hold.
ScriptValue* ShowScriptCountedScreenElement(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ShowCountedScreenElement(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: removes one hold on the letterbox screen element, which is hidden when none is
// left.
ScriptValue* HideScriptCountedScreenElement(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    HideCountedScreenElement(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: pushes a sound level and gives back its handle as an int.
ScriptValue* PushScriptSoundLevel(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 level;
    InitScriptValue(&result);
    kinds = ARG_INT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &level);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 handle = PushSoundLevelBuiltin(obj, level);
    SetScriptValueInt(&result, handle);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: removes the sound level whose handle PushScriptSoundLevel gave, and recomputes
// the level.
ScriptValue* RemoveScriptSoundLevel(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    void* handle; // the handle PushScriptSoundLevel gave the script as an integer
    InitScriptValue(&result);
    kinds = ARG_INT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &handle);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    RemoveSoundLevelBuiltin(obj, handle);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets a cached voice parameter (index, value).
ScriptValue* SetScriptCachedVoiceParam(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 value;
    InitScriptValue(&result);
    kinds = g_setScriptCachedVoiceParamArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetCachedVoiceParamBuiltin(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: gives the cached voice parameter with the given index as an int.
ScriptValue* GetScriptCachedVoiceParam(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 index;
    InitScriptValue(&result);
    kinds = ARG_INT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &index);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 value = GetCachedVoiceParamBuiltin(obj, index);
    SetScriptValueInt(&result, value);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: refreshes a cached voice parameter (index, value).
ScriptValue* RefreshScriptCachedVoiceParam(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 value;
    InitScriptValue(&result);
    kinds = g_refreshScriptCachedVoiceParamArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    RefreshCachedVoiceParamBuiltin(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds one hold on the pad select flag (flag 2), which is set by the first hold.
ScriptValue* AcquireScriptPadSelectFlag(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AcquirePadSelectFlag(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: removes one hold on the pad select flag (flag 2), which is cleared when none
// is left.
ScriptValue* ReleaseScriptPadSelectFlag(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ReleasePadSelectFlag(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears bit number n of the world's flag bits.
ScriptValue* ClearScriptWorldFlagBit(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 bit;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &bit);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearWorldFlagBit(obj, bit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets bit number n of the world's flag bits.
ScriptValue* SetScriptWorldFlagBit(ScriptValue* ret, World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 bit;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &bit);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetWorldFlagBit(obj, bit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: pushes a value on the camera's control stack.
ScriptValue* PushScriptCameraStackValue(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 value;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PushCameraStackValue(obj, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: pops the camera's control stack and gives the value as an int.
ScriptValue* PopScriptCameraStackValue(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueInt(&result, PopCameraStackValue(obj));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: gives the top value of the camera's control stack as an int without popping
// it.
ScriptValue* PeekScriptCameraStackValue(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 top = PeekCameraStackValue(obj);
    SetScriptValueInt(&result, top);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: sets the camera controller's value and two float settings, the second being a size
// override (SetCameraControllerSettings).
ScriptValue* SetScriptCameraControllerSettings(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 keptObjectBits;
    f32 distanceFactor;
    f32 sizeOverride;
    InitScriptValue(&result);
    kinds = g_setScriptCameraControllerSettingsArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &keptObjectBits, &distanceFactor, &sizeOverride);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetCameraControllerSettings(obj, keptObjectBits, distanceFactor, sizeOverride);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: records the current game time as the camera's swing start time.
ScriptValue* RecordScriptCameraTimestamp(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    RecordCameraTimestamp(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: asks the camera to snap, with mode 0.
ScriptValue* RequestScriptPlainCameraSnap(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    RequestPlainCameraSnap(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: tests a sphere (a point vector, a radius and a second float) against the camera's
// view planes and gives back a boolean script value (IsSphereInCameraView).
ScriptValue* TestScriptSphereInCameraView(ScriptValue* ret, Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Quad4 center;
    ScriptValue stored;
    f32 radius;
    f32 margin;
    InitScriptValue(&result);
    kinds = g_testScriptSphereInCameraViewArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &center, &radius, &margin);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsSphereInCameraView(obj, (Vec4*)&center, radius, margin));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: pushes a camera controller (kind 7) for the object unless it already has one.
ScriptValue* PushScriptObjectCameraController(ScriptValue* ret, LookupObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PushObjectCameraController(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: removes the camera controllers (0xB and kind 7) the object pushed, if it has
// one.
ScriptValue* RemoveScriptObjectCameraController(ScriptValue* ret, LookupObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    RemoveObjectCameraController(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the found flag of the contact tracker's record.
ScriptValue* ClearScriptTrackedNodes(ScriptValue* ret, ContactTracker* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearTrackedNodes(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: collects the clue bottle (CallCollectClueBottle).
ScriptValue* CollectScriptClueBottle(ScriptValue* ret, ClueBottle* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    CallCollectClueBottle(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the clip id of the agent's state slot (index, id), if the index is a
// valid slot.
ScriptValue* SetScriptAgentStateClipId(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 id;
    InitScriptValue(&result);
    kinds = g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAgentStateClipId((Agent*)obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the agent's state slot (index, id) and looks up the clip for it (none for
// -1).
ScriptValue* SetScriptAgentStateClip(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 id;
    InitScriptValue(&result);
    kinds = g_setScriptAgentStateClipIdArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAgentStateClip(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: gives the clip of the agent's state slot with the given index as a pointer
// value (0 for an invalid slot).
ScriptValue* GetScriptAgentStateClip(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 index;
    InitScriptValue(&result);
    kinds = ARG_WORD;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &index);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValuePointerB(&result, GetAgentStateClip(obj, index));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four integers and appends them as a clip group of the agent
// (AddAgentClipGroup, at most 8).
ScriptValue* AddScriptAgentClipGroup(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 firstClip;
    s32 secondClip;
    s32 thirdClip;
    s32 fourthClip;
    InitScriptValue(&result);
    kinds = g_addScriptAgentClipGroupArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &firstClip, &secondClip, &thirdClip, &fourthClip);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddAgentClipGroup(obj, firstClip, secondClip, thirdClip, fourthClip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a mesh key (key, message kind) to the agent, which holds up to four.
ScriptValue* AddScriptAgentAttackPart(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 key;
    s32 messageKind;
    InitScriptValue(&result);
    kinds = g_releaseScriptPlayerAttachmentArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &key, &messageKind);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddAgentAttackPart(obj, key, messageKind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an extra clip (mask, id) to the agent, which holds up to four.
ScriptValue* AddScriptAgentExtraClip(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 mask;
    s32 id;
    InitScriptValue(&result);
    kinds = g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &mask, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddAgentExtraClip(obj, mask, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: forces the agent into a state (mode, value); a mode of -1 ends the forcing.
ScriptValue* ForceScriptAgentState(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 mode;
    void* value;
    InitScriptValue(&result);
    kinds = g_showScriptPauseMenuPageWithArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &mode, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ForceAgentState(obj, mode, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the id of the agent's secondary clip slot (index, id), if the index is
// valid.
ScriptValue* SetScriptAgentSecondaryClipId(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 id;
    InitScriptValue(&result);
    kinds = g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAgentSecondaryClipId(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: calls the agent's class method 0x61, which steers it along its path.
ScriptValue* SteerScriptAgentAlongPath(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ((void (*)(void*))obj->desc08()->steerAlongPath)(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the agent's main clip, stopping the animation player of the old one.
ScriptValue* SetScriptAgentMainClip(ScriptValue* ret, Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    void* clip;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &clip);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAgentMainClip(obj, clip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the id of the flashlight guard's look entry (index, id).
ScriptValue* SetScriptFlashlightGuardLookId(ScriptValue* ret, FlashlightGuard* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 id;
    InitScriptValue(&result);
    kinds = g_setScriptAgentStateClipIdArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetFlashlightGuardLookId(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: starts the child group's blast delay of the given number of seconds
// (StartChildGroupDelay).
ScriptValue* StartScriptChildGroupDelay(ScriptValue* ret, ChildGroupObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 seconds;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &seconds);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)StartChildGroupDelay(obj, seconds);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: applies the child group's blast (ApplyChildGroupRepulsion).
ScriptValue* StepScriptChildGroupObject(ScriptValue* ret, ChildGroupObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ApplyChildGroupRepulsion(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: launches the player toward a target vector on a ballistic path and sets its jump
// state (PlacePlayerOnGround); the two floats are the launch angle and a jump-speed scale.
ScriptValue* PlaceScriptPlayerOnGround(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Quad4 target;
    ScriptValue stored;
    f32 angle;
    f32 speedScale;
    InitScriptValue(&result);
    kinds = g_testScriptSphereInCameraViewArgKinds.kinds;
    (void)StoreScriptArgumentsVa(&stored, 3, args, &kinds, &target, &angle, &speedScale);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PlacePlayerOnGround(obj, &target, angle, speedScale);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: when the player is in state 3 or 7, releases it to state 2
// (DropPlayerFromHold).
ScriptValue* DropScriptPlayerFromHold(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    DropPlayerFromHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: does nothing with its argument; the player is not changed.
ScriptValue* IgnoreScriptPlayerArgument(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 ignored;
    InitScriptValue(&result);
    kinds = ARG_BOOL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &ignored);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    IgnorePlayerArgument(obj, ignored);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: binds the player to the given path object (SetPlayerPath), a climbable target
// vector by the fields it reads (the class is not checked) [inference].
ScriptValue* SetScriptPlayerPath(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    TargetVector* path;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &path);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetPlayerPath(obj, path);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: puts the player into state 11 when the flag is set and into state 0 when it is
// clear.
ScriptValue* SetScriptPlayerScripted(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 scripted;
    InitScriptValue(&result);
    kinds = ARG_BOOL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &scripted);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetPlayerScripted(obj, scripted);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: when the value changes, seeks the animation of every class 0x105 object to its
// start (value nonzero) or its end (value 0).
ScriptValue* SetScriptStunActive(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 active;
    InitScriptValue(&result);
    kinds = ARG_BOOL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &active);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetStunActive(obj, active);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: puts the player's stand-in object into play (SwapInPlayerStandIn).
ScriptValue* SwapInScriptPlayerStandIn(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SwapInPlayerStandIn(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: queues the other object as the player's walker activation, unless the player
// is in state 9 or the other's state walker is not at (and not heading elsewhere from) key 0x22E.
ScriptValue* QueueScriptPlayerWalkerActivation(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    StateWalkerGroup* other;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &other);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)QueuePlayerWalkerActivation(obj, other);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: queues the target as the player's first activation, unless the player is in
// state 9 or the target's mode is not 0.
ScriptValue* QueueScriptPlayerFirstActivation(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    InteractTarget* target;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &target);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)QueuePlayerFirstActivation(obj, target);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: queues the target as the player's second activation, under the same conditions
// as the first.
ScriptValue* QueueScriptPlayerSecondActivation(ScriptValue* ret, Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    InteractTarget* target;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &target);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    QueuePlayerSecondActivation(obj, target);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: sets the aim blend grid's blend vector from three floats (SetAimBlendGridVector).
ScriptValue* SetScriptAimBlendGridVector(ScriptValue* ret, AimBlendGrid* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    f32 x;
    f32 y;
    f32 z;
    InitScriptValue(&result);
    kinds = g_setScriptAimBlendGridVectorArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &x, &y, &z);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAimBlendGridVector(obj, x, y, z);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: sets the aim blend grid's blend vector from three floats and marks that a second
// vector is present (SetAimBlendGridVectorFlagged).
ScriptValue* SetScriptAimBlendGridVectorFlagged(ScriptValue* ret, AimBlendGrid* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    f32 x;
    f32 y;
    f32 z;
    InitScriptValue(&result);
    kinds = g_setScriptAimBlendGridVectorArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &x, &y, &z);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetAimBlendGridVectorFlagged(obj, x, y, z);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the holder's count of collected items and its flag.
ScriptValue* ResetScriptCollectedItems(ScriptValue* ret, PooledHolder* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResetCollectedItems(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: records that the player collected the given item (RecordCollectedItem): a kind
// 7 object sets a flag, a kind 0x41 object goes on a list of collected items.
ScriptValue* CollectScriptItem(ScriptValue* ret, PooledHolder* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    BaseObject* item;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &item);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    RecordCollectedItem(obj, item);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an id to the contact list object's first list, which holds up to four.
ScriptValue* AddScriptContactListId(ScriptValue* ret, ContactListObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 id;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddContactListId(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind to the contact list object's second list, which holds up to four.
ScriptValue* AddScriptContactListKind(ScriptValue* ret, ContactListObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 kind;
    InitScriptValue(&result);
    kinds = ARG_CLASS_KIND;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &kind);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddContactListKind(obj, kind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four integers and upserts them as an entry of the state reset object's keyed
// table (AddStateResetEntry).
ScriptValue* AddScriptStateResetEntry(ScriptValue* ret, StateResetObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    InitScriptValue(&result);
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &flag, &id, &key, &state);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)AddStateResetEntry(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: makes the target follower the current one (SetCurrentTargetFollower).
ScriptValue* SetScriptCurrentTargetFollower(ScriptValue* ret, TargetFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetCurrentTargetFollower(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the current target follower (ClearCurrentTargetFollower).
ScriptValue* ClearScriptCurrentTargetFollower(ScriptValue* ret, TargetFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearCurrentTargetFollower(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads an id, a count and two flag bits and adds them as an item of the object pool
// (AddObjectPoolEntry).
ScriptValue* AddScriptObjectPoolEntry(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 id;
    s32 entryCount;
    s32 firstFlag;
    s32 secondFlag;
    InitScriptValue(&result);
    kinds = g_addScriptObjectPoolEntryArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &id, &entryCount, &firstFlag, &secondFlag);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddObjectPoolEntry(obj, id, entryCount, firstFlag, secondFlag);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets flag 2 (enabled) on the pool entry with the given key.
ScriptValue* EnableScriptObjectPoolEntry(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 key;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &key);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    EnableObjectPoolEntry(obj, key);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears flag 2 (enabled) on the pool entry with the given key.
ScriptValue* DisableScriptObjectPoolEntry(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 key;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &key);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    DisableObjectPoolEntry(obj, key);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the count of the pool entry with the given key, limited to its total.
ScriptValue* SetScriptObjectPoolEntryCount(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 id;
    s32 entryCount;
    InitScriptValue(&result);
    kinds = g_setScriptObjectPoolEntryCountArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &id, &entryCount);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetObjectPoolEntryCount(obj, id, entryCount);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: has the object pool pick the next item to release (ChooseObjectPoolItem).
ScriptValue* ChooseScriptObjectPoolItem(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ChooseObjectPoolItem(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: releases the pool's chosen object (LaunchChosenPoolObject), aimed at the pool's
// target when the bool argument is set, and gives back whether it was launched.
ScriptValue* ReleaseScriptObjectPoolItem(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 aimAtTarget;
    InitScriptValue(&result);
    kinds = ARG_BOOL;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &aimAtTarget);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    s32 launched = LaunchChosenPoolObject(obj, aimAtTarget);
    SetScriptValueBool(&result, launched);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the pool's placement record (0x80 bytes at 0x60) and sets its matrix to
// the identity.
ScriptValue* ResetScriptObjectPoolLaunch(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResetObjectPoolLaunch(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: resets the pool's release record to its defaults (cleared, with a scale of 1
// and a distance limit of 20000).
ScriptValue* ResetScriptObjectPoolTarget(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResetObjectPoolTarget(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: clears the pool's heading record (0x18 bytes at 0x150).
ScriptValue* ClearScriptObjectPoolHeading(ScriptValue* ret, ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ClearObjectPoolHeading(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the step sequence's mode to 1.
ScriptValue* SetScriptStepSequenceModeOne(ScriptValue* ret, StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetStepSequenceModeOne(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the step sequence's mode to 2 (the one with the camera).
ScriptValue* SetScriptStepSequenceCameraMode(ScriptValue* ret, StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetStepSequenceCameraMode(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a target (level entry key, kind) to the step sequence, which holds up to
// four.
ScriptValue* AddScriptSequenceExtraTarget(ScriptValue* ret, StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 key;
    u32 kind;
    InitScriptValue(&result);
    kinds = g_getScriptEntrySlotValueArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &key, &kind);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddSequenceExtraTarget(obj, key, kind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: has the step sequence choose the state it starts in (ChooseStepSequenceState).
ScriptValue* ChooseScriptStepSequenceState(ScriptValue* ret, StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ChooseStepSequenceState(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the step sequence back to state 0 unless it is in state 1 or 3.
ScriptValue* ResetScriptStepSequence(ScriptValue* ret, StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResetStepSequence(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: queues the state walker group as the player's walker activation, when there is
// a player.
ScriptValue* QueueScriptWalkerActivationOnPlayer(ScriptValue* ret, StateWalkerGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    QueueWalkerActivationOnPlayer(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an entry that oscillates along the X axis to the oscillator and makes it
// the current one.
ScriptValue* AddScriptOscillatorXEntry(ScriptValue* ret, Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddOscillatorXEntry(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an entry that oscillates in the Y and Z plane (axes Y and Z) to the
// oscillator and makes it the current one.
ScriptValue* AddScriptOscillatorYZEntry(ScriptValue* ret, Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddOscillatorYZEntry(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four floats and appends them as a vector to the A list of the oscillator's
// entry (AddOscillatorEntryVectorA).
ScriptValue* AddScriptOscillatorEntryVectorA(ScriptValue* ret, Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    InitScriptValue(&result);
    kinds = g_addScriptOscillatorEntryVectorAArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &x, &y, &z, &w);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddOscillatorEntryVectorA(obj, x, y, z, w);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads four floats and appends them as a vector to the B list of the oscillator's
// entry (AddOscillatorEntryVectorB).
ScriptValue* AddScriptOscillatorEntryVectorB(ScriptValue* ret, Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    InitScriptValue(&result);
    kinds = g_addScriptOscillatorEntryVectorAArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &x, &y, &z, &w);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddOscillatorEntryVectorB(obj, x, y, z, w);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: takes the next phase of the world 2 boss: lowers the gauge count, changes the
// agent state to the phase's and sets the walker target.
ScriptValue* AdvanceScriptMuggshotBossPhase(ScriptValue* ret, MuggshotBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AdvanceMuggshotBossPhase(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a key to record number index (of 0x2C bytes) of the object, which holds
// up to four per record.
ScriptValue* AddScriptVaultReactionKey(ScriptValue* ret, Vault* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 index;
    s32 key;
    InitScriptValue(&result);
    kinds = g_setScriptAgentStateClipIdArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &index, &key);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddVaultReactionKey(obj, index, key);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an object to the path follower's list of 16 markers; a null object is
// ignored.
ScriptValue* AddScriptPathFollowerEntry(ScriptValue* ret, PathFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    BaseObject* marker;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &marker);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddPathFollowerEntry(obj, marker);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: reads an item, two floats and two integers and appends them as an active marker of
// the path follower (AddPathFollowerActiveEntry, at most 16).
ScriptValue* AddScriptPathFollowerActiveEntry(ScriptValue* ret, PathFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds5 kinds;
    ScriptValue stored;
    void* item;
    f32 firstValue;
    f32 secondValue;
    s32 firstWord;
    s32 secondWord;
    InitScriptValue(&result);
    kinds = g_addScriptPathFollowerActiveEntryArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 5, args, &kinds, &item, &firstValue, &secondValue, &firstWord, &secondWord);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddPathFollowerActiveEntry(obj, item, firstValue, secondValue, firstWord, secondWord);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: puts the path follower back at its start (ResetPathFollower).
ScriptValue* ResetScriptPathFollower(ScriptValue* ret, PathFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResetPathFollower(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the point, taken into the object's frame, lies inside its face tree.
ScriptValue* TestScriptPointAgainstObjectShape(ScriptValue* ret, TransformObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Quad4 vec;
    ScriptValue stored;
    s32 kinds;
    InitScriptValue(&result);
    kinds = ARG_VECTOR_A;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &vec);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, TestPointAgainstObjectShape((ObjectGatherer*)obj, &vec));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: whether the point lies inside the scaling volume's face tree
// (IsPointInsideObjectFaces).
ScriptValue* TestScriptPointInsideFaceTreeObject(ScriptValue* ret, ScalingVolume* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Quad4 vec;
    ScriptValue stored;
    s32 kinds;
    InitScriptValue(&result);
    kinds = ARG_VECTOR_A;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &vec);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, IsPointInsideObjectFaces(obj, &vec));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an agent to the seeking agent's list of four objects when it is attached
// (and, if it is of kind 8, not in state 0xB), and gives whether it was added.
ScriptValue* AddScriptSeekingAgentObject(ScriptValue* ret, SeekingAgent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    Agent* agent;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &agent);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetScriptValueBool(&result, AddSeekingAgentObject(obj, agent));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: builds the speed table of a path curve for the given time
// (BuildPathSpeedProfile).
ScriptValue* SetScriptPathSpeedColliderPath(ScriptValue* ret, PathSpeedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    PathCurveObject* path;
    f32 levelLimit;
    InitScriptValue(&result);
    kinds = g_setScriptPathSpeedColliderPathArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &path, &levelLimit);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    BuildPathSpeedProfile(obj, path, levelLimit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: resets the entry queue (ResetEntryQueue).
ScriptValue* ResetScriptEntryQueue(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    ResetEntryQueue(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: binds the entry queue to the given player (BindEntryQueueToObject).
ScriptValue* BindScriptEntryQueueToObject(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    Player* player;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &player);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    BindEntryQueueToObject(obj, player);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: unbinds the entry queue from its player (UnbindEntryQueue).
ScriptValue* UnbindScriptEntryQueue(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    UnbindEntryQueue(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 0 entry (an object) to the entry queue.
ScriptValue* AddScriptQueueEntryKind0(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 id;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind0(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 1 entry (an arrival point or node) to the entry queue.
ScriptValue* AddScriptQueueEntryKind1(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 id;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind1(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 10 entry (a node to aim at) to the entry queue.
ScriptValue* AddScriptQueueEntryKind10(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 id;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind10(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 2 entry (a script event value) to the entry queue.
ScriptValue* AddScriptQueueEntryKind2(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 event;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &event);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)AddQueueEntryKind2(obj, event);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 3 entry (an on/off object to force) to the entry queue.
ScriptValue* AddScriptQueueEntryKind3(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 id;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &id);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)AddQueueEntryKind3(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 4 entry, a wait, to the entry queue (an integer and the time).
ScriptValue* AddScriptQueueEntryKind4(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 id;
    f32 time;
    InitScriptValue(&result);
    kinds = g_addScriptQueueEntryKind4ArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &id, &time);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind4(obj, id, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: adds an entry of kind 5 to the entry queue from four integers
// (AddQueueEntryKind5).
ScriptValue* AddScriptQueueEntryKind5(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    ScriptValue stored;
    s32 id;
    s32 velocityMode;
    s32 landHard;
    s32 noWait;
    InitScriptValue(&result);
    kinds = g_addScriptQueueEntryKind5ArgKinds;
    StoreScriptArgumentsVa(&stored, 4, args, &kinds, &id, &velocityMode, &landHard, &noWait);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind5(obj, id, velocityMode, landHard, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: adds an entry of kind 6 to the entry queue from two integers and a float
// (AddQueueEntryKind6).
ScriptValue* AddScriptQueueEntryKind6(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 id;
    f32 value;
    s32 noWait;
    InitScriptValue(&result);
    kinds = g_addScriptQueueEntryKind6ArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &id, &value, &noWait);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind6(obj, id, noWait, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: adds an entry of kind 7 to the entry queue from two integers and a float
// (AddQueueEntryKind7).
ScriptValue* AddScriptQueueEntryKind7(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 id;
    f32 value;
    s32 noWait;
    InitScriptValue(&result);
    kinds = g_addScriptQueueEntryKind6ArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &id, &value, &noWait);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind7(obj, id, noWait, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: adds an entry of kind 8 to the entry queue from three integers
// (AddQueueEntryKind8).
ScriptValue* AddScriptQueueEntryKind8(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 id;
    s32 action;
    s32 noWait;
    InitScriptValue(&result);
    kinds = g_addScriptQueueEntryKind8ArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &id, &action, &noWait);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind8(obj, id, action, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 9 entry (object, flag) to the entry queue.
ScriptValue* AddScriptQueueEntryKind9(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 id;
    s32 noWait;
    InitScriptValue(&result);
    kinds = g_addScriptQueueEntryKind9ArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &id, &noWait);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind9(obj, id, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 11 entry (a game clock scale) to the entry queue.
ScriptValue* AddScriptQueueEntryKind11(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    f32 clockScale;
    InitScriptValue(&result);
    kinds = ARG_FLOAT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &clockScale);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind11(obj, clockScale);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds a kind 12 entry (wait for the jump sub state) to the entry queue.
ScriptValue* AddScriptQueueEntryKind12(ScriptValue* ret, EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddQueueEntryKind12(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: starts the colour fade, noting the time and adding it to the world's list at
// 0x1CD8; nothing if it is already running.
ScriptValue* StartScriptColorFade(ScriptValue* ret, BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    StartColorFade((ColorFade*)obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: plays the world 5 boss's target animation on its target player.
ScriptValue* PlayScriptClockwerkBossHitAnimation(ScriptValue* ret, ClockwerkBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PlayClockwerkBossHitAnimation(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sets the world 5 boss's target to the first object of class 0x101 with the
// given id, or to none for -1.
ScriptValue* SetScriptClockwerkBossHitAnimation(ScriptValue* ret, ClockwerkBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    s32 targetId;
    InitScriptValue(&result);
    kinds = ARG_ID;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &targetId);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetClockwerkBossHitAnimation(obj, targetId);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: places the collider at its anchor point and gives it the anchor's velocity
// vector (through its class methods 0x1D and 0x20).
ScriptValue* PlaceScriptJetpackAtAnchor(ScriptValue* ret, Jetpack* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PlaceJetpackAtAnchor(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: stores the timeline the world 3 boss is to start next.
ScriptValue* SetScriptMzRubyBossPendingTimeline(ScriptValue* ret, MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    MzRubyTimeline* timeline;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &timeline);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)SetMzRubyBossPendingTimeline(obj, timeline);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: ends the timeline the world 3 boss holds and forgets it.
ScriptValue* EndScriptMzRubyBossTimeline(ScriptValue* ret, MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    EndMzRubyBossTimeline(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: adds an animation player and its beat count to the list of the world 3 boss's
// players.
ScriptValue* AddScriptMzRubyBossSyncedPlayer(ScriptValue* ret, MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    AnimationPlayer* player;
    s32 beats;
    InitScriptValue(&result);
    kinds = g_addScriptMzRubyBossSyncedPlayerArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &player, &beats);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddMzRubyBossSyncedPlayer(obj, player, beats);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: removes the animation player's entry from the world 3 boss's list.
ScriptValue* RemoveScriptMzRubyBossEntry(ScriptValue* ret, MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    AnimationPlayer* player;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    StoreScriptArgumentsVa(&stored, 1, args, &kinds, &player);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    (void)RemoveMzRubyBossSyncedPlayer(obj, player);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: lowers the gauge count, sets the boss's hits left to 2 and makes the bar jump
// to its target fill.
ScriptValue* DecrementScriptMzRubyBossGauge(ScriptValue* ret, MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    InitScriptValue(&result);
    StoreScriptArgumentsVa(&stored, 0, args, 0);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    DecrementMzRubyBossGauge(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: appends an entry of kind 0 (a time and a value) to the world 3 timeline
// (AppendMzRubyTimelineNote).
ScriptValue* AppendScriptMzRubyTimelineNote(ScriptValue* ret, MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 bar;
    f32 beat;
    s32 value;
    InitScriptValue(&result);
    kinds = g_appendScriptMzRubyTimelineNoteArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &bar, &beat, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AppendMzRubyTimelineNote(obj, bar, beat, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: appends an entry of kind 1 (a time and a value) to the world 3 timeline
// (AppendMzRubyTimelineScriptEvent).
ScriptValue* AppendScriptMzRubyTimelineScriptEvent(ScriptValue* ret, MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    s32 bar;
    f32 beat;
    s32 value;
    InitScriptValue(&result);
    kinds = g_appendScriptMzRubyTimelineScriptEventArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &bar, &beat, &value);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AppendMzRubyTimelineScriptEvent(obj, bar, beat, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: appends a kind 2 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineResponseStart(ScriptValue* ret, MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 bar;
    f32 beat;
    InitScriptValue(&result);
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &bar, &beat);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AppendMzRubyTimelineResponseStart(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: appends a kind 3 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineResponseEnd(ScriptValue* ret, MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 bar;
    f32 beat;
    InitScriptValue(&result);
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &bar, &beat);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AppendMzRubyTimelineResponseEnd(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: appends a kind 4 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineCallStart(ScriptValue* ret, MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 bar;
    f32 beat;
    InitScriptValue(&result);
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &bar, &beat);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AppendMzRubyTimelineCallStart(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: appends a kind 5 entry (value, time) to the world 3 timeline.
ScriptValue* AppendScriptMzRubyTimelineCallEnd(ScriptValue* ret, MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    s32 bar;
    f32 beat;
    InitScriptValue(&result);
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    StoreScriptArgumentsVa(&stored, 2, args, &kinds, &bar, &beat);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AppendMzRubyTimelineCallEnd(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script call: stores three animations in the world 4 boss object (SetPandaKingBossValues).
ScriptValue* SetScriptPandaKingBossValues(ScriptValue* ret, PandaKingBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    ScriptValue stored;
    Animation* hitAnimation;
    Animation* altHitAnimation;
    Animation* thirdHitAnimation;
    InitScriptValue(&result);
    kinds = g_setScriptPandaKingBossValuesArgKinds.kinds;
    StoreScriptArgumentsVa(&stored, 3, args, &kinds, &hitAnimation, &altHitAnimation, &thirdHitAnimation);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SetPandaKingBossValues(obj, hitAnimation, altHitAnimation, thirdHitAnimation);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: sends the hit count collider (through its class's method 0x4C) a request from
// the given object, which pushes the requester away from the sender.
ScriptValue* SendScriptHitCountColliderRequest(ScriptValue* ret, HitCountCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    BaseObject* requester;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &requester);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    SendHitCountColliderRequest(obj, requester);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: appends the object to the hit count collider's list of place points.
ScriptValue* AddScriptHitCountColliderId(ScriptValue* ret, HitCountCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    BaseObject* placePoint;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &placePoint);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    AddHitCountColliderId(obj, placePoint);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: puts the item back into play at one of the collider's place points
// (PlaceHitCountColliderItem).
ScriptValue* AddScriptHitCountColliderItem(ScriptValue* ret, HitCountCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ScriptValue stored;
    s32 kinds;
    PlacedObject* item;
    InitScriptValue(&result);
    kinds = ARG_OBJECT;
    (void)StoreScriptArgumentsVa(&stored, 1, args, &kinds, &item);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    PlaceHitCountColliderItem(obj, item);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Script function: tells the counted collider that a touch was taken (the object and a flag); the
// collider counts it down and sends its message when none are left.
ScriptValue* TakeScriptCountedColliderTouch(ScriptValue* ret, CountedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    ScriptValue stored;
    void* toucher;
    s32 forced;
    InitScriptValue(&result);
    kinds = g_takeScriptCountedColliderTouchArgKinds;
    (void)StoreScriptArgumentsVa(&stored, 2, args, &kinds, &toucher, &forced);
    AssignScriptValue(&result, &stored);
    DestroyScriptValue(&stored, SCRIPT_VALUE_LOCAL);
    TakeCountedColliderTouch(obj, toucher, forced);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return ret;
}

// Fills the 1,179 property descriptors of g_objectPropertyDescriptors that the scripts see, one
// after another: the kind of value, the flags, then what the flags ask for (a field's offset or a
// function for reading, the script built-in, the same for writing, the field's offset, the
// function that finds the object holding the field), and last the default value. An entry
// stores only the fields it uses; the table starts as zeros. Called once from pose_source.cpp's
// start-up.
//
// The entries are plain assignments, field by field in this order, and a descriptor that reads
// and calls the same function sets both fields in one assignment. That is what retail's code
// shows (docs/toolchain/long-block-constants.md, "The source form of FillObjectPropertyTable"): each
// constant is set just before its store, so the instruction counts that place CSE's flushes
// (every 1,001 insns in a block this long) are those of statements, not of a helper's
// arguments.
void FillObjectPropertyTable()
{
    PropertyDescriptor* p = g_objectPropertyDescriptors;

    // The table runs family by family; each comment names what the entries after it serve, by
    // the functions they name (entries with only an offset belong with their neighbours).
    // Every object: class and kind tests, parent lists, copies, ids, extra script properties.
    p->type = ARG_CLASS_KIND; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectClassId; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptObjectOfKind; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = (sptr)AddScriptObjectKeyToOwner; p->method = (sptr)RemoveScriptObjectFromParentList; p->putter = 0; p++;
    p->type = ARG_PAIR; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddObjectKeyIfLevelInRange; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptObjectToParentList; p->putter = 0; p++;
    p->type = ARG_OBJECT | 0x1; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CreateScriptObjectCopy; p->putter = 2; p++;
    p->type = ARG_OBJECT | 0x6C; p->flags = PROP_GET_FIELD; p->getter = 20; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectAttached; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD; p->getter = 24; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReparentScriptObject; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptObjectDescendantOf; p->putter = 1; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD; p->getter = 8; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectAliasId; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptObjectIdMatch; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyBool; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyInt; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyFloat; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyVectorB; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyPair; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyWord; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyVectorA; p->method = 0; p->putter = 2; p++;
    // Placed objects: local velocity and spin, timer records, frozen state, frame fields,
    // rotation, scale and range records.
    p->type = ARG_VECTOR_A; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)StorePlacedObjectLocalVelocity; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)StorePlacedObjectLocalSpin; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = 4; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = 12; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = 16; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_WORD | 0x4C; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = 8; p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptObjectRecordValues; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetPlacedObjectFrozen; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = 256; p->putter = 132; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 400; p->putter = 400; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD; p->getter = 320; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = 208; p->putter = 136; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 416; p->putter = 416; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD; p->getter = 272; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRotationDegrees; p->putter = (sptr)SetRotationDegrees; p->offset = (sptr)SetRotationDegrees; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetPlacedObjectLocalVelocity; p->putter = (sptr)SetPlacedObjectLocalVelocity; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = 352; p->putter = 148; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD; p->getter = 368; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD; p->getter = 384; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD; p->getter = 80; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetPlacedObjectScaleXY; p->putter = (sptr)SetPlacedObjectScaleXY; p->offset = (sptr)SetPlacedObjectScaleXY; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetPlacedObjectScaleZ; p->putter = (sptr)SetPlacedObjectScaleZ; p->offset = (sptr)SetPlacedObjectScaleZ; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordPresent; p->putter = (sptr)SetRangeRecordPresent; p->offset = (sptr)SetRangeRecordPresent; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordKeyValue; p->putter = (sptr)SetRangeRecordKey; p->offset = (sptr)SetRangeRecordKey; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordNear; p->putter = (sptr)SetRangeRecordNear; p->offset = (sptr)SetRangeRecordNear; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordFar; p->putter = (sptr)SetRangeRecordFar; p->offset = (sptr)SetRangeRecordFar; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordInner; p->putter = (sptr)SetRangeRecordInner; p->offset = (sptr)SetRangeRecordInner; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordOuter; p->putter = (sptr)SetRangeRecordOuter; p->offset = (sptr)SetRangeRecordOuter; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordAngle; p->putter = (sptr)SetRangeRecordInnerAndOuter; p->offset = (sptr)SetRangeRecordInnerAndOuter; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordVector; p->putter = (sptr)SetRangeRecordVector; p->offset = (sptr)SetRangeRecordVector; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetRangeRecordCode; p++;
    // Group activity, and pose sources: position and orientation sources, springs and ramps.
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetGroupActivityModeEnabled; p->offset = (sptr)SetGroupActivityModeEnabled; p++;
    p->type = ARG_WORD | 0x64; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetGroupActivityMode; p->putter = (sptr)SetGroupActivityMode; p->offset = (sptr)SetGroupActivityMode; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPositionSourceEnabled; p++;
    p->type = ARG_WORD | 0xE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPositionSourceMode; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledPositionSpring; p->offset = (sptr)SetScaledPositionSpring; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetPositionSpring; p->offset = (sptr)SetPositionSpring; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledVelocitySpring; p->offset = (sptr)SetScaledVelocitySpring; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetVelocitySpring; p->offset = (sptr)SetVelocitySpring; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetOrientationSourceEnabled; p++;
    p->type = ARG_WORD | 0xE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetOrientationSourceMode; p++;
    p->type = ARG_INT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetBaseAttachmentSortKey; p->offset = (sptr)SetBaseAttachmentSortKey; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledRotationSpring; p->offset = (sptr)SetScaledRotationSpring; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetRotationSpring; p->offset = (sptr)SetRotationSpring; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledSpinSpring; p->offset = (sptr)SetScaledSpinSpring; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetSpinSpring; p->offset = (sptr)SetSpinSpring; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledPositionRamp; p->offset = (sptr)SetScaledPositionRamp; p++;
    p->type = ARG_VECTOR4_B; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetPositionRamp; p->offset = (sptr)SetPositionRamp; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledRotationRamp; p->offset = (sptr)SetScaledRotationRamp; p++;
    p->type = ARG_VECTOR4_B; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetRotationRamp; p->offset = (sptr)SetRotationRamp; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetPositionRampAccelScale; p->offset = (sptr)SetPositionRampAccelScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetRotationRampAccelScale; p->offset = (sptr)SetRotationRampAccelScale; p++;
    p->type = ARG_WORD | 0xE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetDefaultPositionMode; p++;
    p->type = ARG_WORD | 0xE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetDefaultOrientationMode; p++;
    p->type = ARG_VECTOR4_A; p->flags = 0; p++;
    // Aims: mode, range, yaw and pitch curves and limits, keys, target, hold; aim spots.
    p->type = ARG_WORD | 0xE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetAimOrientationMode; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimRange; p->putter = (sptr)SetAimRange; p->offset = (sptr)SetAimRange; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimYawCurve; p->putter = (sptr)SetAimYawCurve; p->offset = (sptr)SetAimYawCurve; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimYawLimits; p->putter = (sptr)SetAimYawLimits; p->offset = (sptr)SetAimYawLimits; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimPitchCurve; p->putter = (sptr)SetAimPitchCurve; p->offset = (sptr)SetAimPitchCurve; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimPitchLimits; p->putter = (sptr)SetAimPitchLimits; p->offset = (sptr)SetAimPitchLimits; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimNearKey; p->putter = (sptr)SetAimNearKey; p->offset = (sptr)SetAimNearKey; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimFarKey; p->putter = (sptr)SetAimFarKey; p->offset = (sptr)SetAimFarKey; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimTargetId; p->offset = (sptr)SetAimTargetId; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetAimTarget; p->putter = (sptr)SetAimTarget; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptAimHold; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAimHold; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptValueAttachment; p->putter = 3; p++;
    p->type = ARG_LIST | ARG_OBJECT | 0x1; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)TestChildrenAccepted; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptElementsScrollScale; p->putter = 2; p++;
    p->type = ARG_WORD | 0x1F; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetAimSpotAttackMask; p->offset = (sptr)SetAimSpotAttackMask; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetAimSpotRadius; p->offset = (sptr)SetAimSpotRadius; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetAimSpotEnabled; p->offset = (sptr)SetAimSpotEnabled; p++;
    // Crossfade ratios, record values, colour records and sound records.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCrossfadeRatioDeep; p->putter = 1; p++;
    p->type = ARG_INT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetObjectRecordValue; p->offset = (sptr)SetObjectRecordValue; p++;
    p->type = ARG_INT; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)SetObjectTreeRecordValue; p++;
    p->type = ARG_WORD | 0x40; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorPreset; p->putter = (sptr)SetColorPreset; p->offset = (sptr)SetColorPreset; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorRecordFirstColor; p->putter = (sptr)SetColorRecordFirstColor; p->offset = (sptr)SetColorRecordFirstColor; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorRecordSecondColor; p->putter = (sptr)SetColorRecordSecondColor; p->offset = (sptr)SetColorRecordSecondColor; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorRecordFactor; p->putter = (sptr)SetColorRecordFactor; p->offset = (sptr)SetColorRecordFactor; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundRecordId; p->putter = (sptr)RestartSoundWithId; p->offset = (sptr)SetSoundRecordId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundOuterRange; p->offset = (sptr)SetSoundOuterRange; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundInnerRange; p->offset = (sptr)SetSoundInnerRange; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundRecordScale; p->putter = (sptr)SetPlayingSoundVolume; p->offset = (sptr)SetSoundRecordScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundStartPitch; p->putter = (sptr)SetPlayingSoundPitch; p->offset = (sptr)SetSoundStartPitch; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundRecordPair; p->offset = (sptr)SetSoundRecordPair; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptSoundWithParams; p->putter = 5; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StopScriptPlayingSound; p->putter = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundStartParam; p->offset = (sptr)SetSoundStartParam; p++;
    // Attack event flags, value entries, fades, frame clocks, animation players and camera
    // tracking of placed objects.
    p->type = ARG_WORD | 0x43; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetMeleeEventFlags; p->putter = (sptr)SetMeleeEventFlags; p->offset = (sptr)SetMeleeEventFlags; p++;
    p->type = ARG_WORD | 0x43; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetCaneEventFlags; p->putter = (sptr)SetCaneEventFlags; p->offset = (sptr)SetCaneEventFlags; p++;
    p->type = ARG_WORD | 0x43; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetDiveEventFlags; p->putter = (sptr)SetDiveEventFlags; p->offset = (sptr)SetDiveEventFlags; p++;
    p->type = ARG_WORD | 0x43; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetJumpAttackEventFlags; p->putter = (sptr)SetJumpAttackEventFlags; p->offset = (sptr)SetJumpAttackEventFlags; p++;
    p->type = ARG_WORD | 0x43; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetProjectileEventFlags; p->putter = (sptr)SetProjectileEventFlags; p->offset = (sptr)SetProjectileEventFlags; p++;
    p->type = ARG_WORD | 0x43; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetDiveLandingEventFlags; p->putter = (sptr)SetDiveLandingEventFlags; p->offset = (sptr)SetDiveLandingEventFlags; p++;
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)SelectValueEntryByKey; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FadeInScriptPlacedObject; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FadeOutScriptPlacedObject; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FUNCTION; p->getter = 660; p->offset = (sptr)SetPlacedObjectFrameStepClock; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindScriptObjectHandle; p->putter = 1; p++;
    p->type = ARG_OBJECT | 0x92; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindScriptObjectAnimationPlayer; p->putter = 1; p++;
    p->type = ARG_OBJECT | 0x92; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindScriptTrackPlayer; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetObjectCameraTracked; p->offset = (sptr)SetObjectCameraTracked; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CopyScriptPlacedObjectFrame; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetPlacedObjectSpecialFlag; p->putter = (sptr)SetPlacedObjectSpecialFlag; p->offset = (sptr)SetPlacedObjectSpecialFlag; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptFollowObjects; p->putter = 2; p++;
    // Colliders: mass, surface kind, anchors, radius, flag bits, contacts and point tests.
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 872; p->putter = (sptr)SetColliderMass; p++;
    p->type = ARG_WORD | 0xF; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderSurfaceKind; p->offset = (sptr)SetColliderSurfaceKind; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 848; p->putter = 848; p->offset = 848; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)ResetColliderAnchors; p++;
    p->type = ARG_WORD | 0x0; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderLinearAnchorPreset; p->offset = (sptr)SetColliderLinearAnchorPreset; p++;
    p->type = ARG_WORD | 0x0; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderAngularAnchorPreset; p->offset = (sptr)SetColliderAngularAnchorPreset; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetColliderOverrideRadius; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 864; p->putter = 864; p->offset = 864; p->floatValue = 0.5f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 868; p->putter = 868; p->offset = 868; p->floatValue = 1.0f; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderFlagBit47; p->offset = (sptr)SetColliderFlagBit47; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetColliderFlagBit48; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderGravityDisabled; p->offset = (sptr)SetColliderGravityDisabled; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderTreeContactsDropped; p->offset = (sptr)SetColliderTreeContactsDropped; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderContactsDropped; p->offset = (sptr)SetColliderContactsDropped; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderKindContactsDropped; p->offset = (sptr)SetColliderKindContactsDropped; p++;
    p->type = ARG_LIST | ARG_OBJECT | 0x3; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)CollectContactingPartsToScriptList; p++;
    p->type = ARG_WORD | 0x21; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1248; p->putter = 1248; p->offset = 1248; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD; p->getter = 976; p++;
    p->type = ARG_WORD | 0x24; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetColliderFlagNibble32; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptColliderFlagNibble36; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptPointInsideCollider; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColliderFlagBit52; p->putter = (sptr)SetColliderFlagBit52; p->offset = (sptr)SetColliderFlagBit52; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 64; p->putter = 64; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 80; p->putter = 80; p++;
    // World position and rotation, keyed values, arrival points, sub-groups.
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectWorldPosition; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectWorldRotation; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 128; p->putter = 128; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 128; p->putter = 128; p->offset = 128; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 132; p->putter = 132; p->offset = 132; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 136; p->putter = 136; p->offset = 136; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 144; p->offset = 144; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 148; p->offset = 148; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 176; p->putter = 176; p->offset = 176; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 156; p->putter = (sptr)StoreValueAndMarkSet; p->offset = (sptr)StoreValueAndMarkSet; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptTransformObjectKeyedValue; p->putter = 4; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlaceScriptAtArrivalPoint; p->putter = 0; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 768; p->putter = 768; p->offset = 768; p->intValue = -1; p++;
    p->type = ARG_WORD | 0x3F; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 772; p->putter = 772; p->offset = 772; p->intValue = -1; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 780; p->putter = 780; p->offset = 780; p->intValue = -1; p++;
    p->type = ARG_WORD | 0xA; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 792; p->putter = 792; p->offset = 792; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 800; p->putter = 800; p->offset = 800; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 720; p->putter = 720; p->offset = 720; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 724; p->putter = 724; p->offset = 724; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 736; p->putter = 736; p->offset = 736; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 728; p->putter = 728; p->offset = 728; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 732; p->putter = 732; p->offset = 732; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptObjectSubGroupFinish; p->putter = 0; p++;
    p->type = ARG_WORD | 0x68; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 740; p->putter = (sptr)SetObjectSubGroupState; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 64; p->putter = 64; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)ConvertPositionToWorld; p++;
    p->type = ARG_WORD | 0x2; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 68; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 72; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 76; p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD; p->offset = 120; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 124; p->putter = 124; p->offset = 124; p->floatValue = 1.0f; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_LOAD_FIELD; p->offset = 128; p++;
    p->type = ARG_PAIR; p->flags = PROP_LOAD_FIELD; p->offset = 144; p++;
    // Animations: players, markers, speeds, sort keys, seeks and pose sources.
    p->type = ARG_OBJECT | 0x92; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CreateScriptAnimationPlayer; p->putter = 4; p++;
    p->type = ARG_OBJECT | 0x92; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindOrCreateScriptSeekedAnimationPlayer; p->putter = 5; p++;
    p->type = ARG_FLOAT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptAnimationMarkerTime; p->putter = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD; p->getter = 52; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 80; p->offset = 80; p++;
    p->type = ARG_OBJECT | 0x83; p->flags = PROP_GET_FIELD; p->getter = 8; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD; p->getter = 12; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD; p->getter = 20; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 24; p->putter = (sptr)SetAnimationPlayerSpeed; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 28; p->putter = (sptr)SetAnimationPlayerSpeedScale; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 232; p->putter = (sptr)SetAttachmentSortKeys; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 36; p->putter = (sptr)SetAnimationPlayerPadSelect; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SeekScriptAnimationPlayer; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StopScriptAnimationPlayer; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ApplyScriptListedPoseSources; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReleaseScriptPlayerAttachment; p->putter = 2; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1408; p->putter = 1408; p->offset = 1408; p->intValue = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1420; p->putter = 1420; p->offset = 1420; p->intValue = 1; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1392; p->putter = 1392; p->offset = 1392; p++;
    // Attached sets: tracked keys and nodes.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION | PROP_IN_TARGET; p->offset = (sptr)AddTrackedKey; p->target = (PropertyTarget)GetAttachedSetTrackedNodes; p++;
    p->type = ARG_OBJECT | 0x1; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)AddTrackedNode; p->target = (PropertyTarget)GetAttachedSetTrackedNodes; p++;
    p->type = ARG_OBJECT | 0x1; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)RemoveTrackedNode; p->target = (PropertyTarget)GetAttachedSetTrackedNodes; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptAttachedSetTrackedNodes; p->putter = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1432; p->putter = 1432; p->offset = 1432; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1436; p->putter = 1436; p->offset = 1436; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1412; p->putter = 1412; p->offset = 1412; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1416; p->putter = 1416; p->offset = 1416; p++;
    // Masked colliders: keys, accepted ids and kinds, activation, hold and sounds.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddMaskedColliderKeyKind0; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddMaskedColliderKeyKind1; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddMaskedColliderKeyKind2; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddMaskedColliderKeyKind3; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1660; p->putter = 1660; p->offset = 1660; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1572; p->putter = 1572; p->offset = 1572; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1592; p->intValue = -1; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1576; p->putter = 1576; p->offset = 1576; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1584; p->putter = 1584; p->offset = 1584; p->floatValue = 300.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1588; p->putter = 1588; p->offset = 1588; p->floatValue = 3.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAcceptedObjectId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAcceptedKind; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddMaskedColliderListEntry; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAcceptsPlayer; p->putter = (sptr)SetAcceptsPlayer; p->offset = (sptr)SetAcceptsPlayer; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAcceptsFlaggedObjects; p->putter = (sptr)SetAcceptsFlaggedObjects; p->offset = (sptr)SetAcceptsFlaggedObjects; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1676; p->putter = 1676; p->offset = 1676; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)HandleScriptMaskedColliderActivation; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1664; p->putter = (sptr)SetObjectHold; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1684; p->putter = 1684; p->offset = 1684; p++;
    p->type = ARG_WORD | 0x42; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1564; p->putter = 1564; p->offset = 1564; p->intValue = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1568; p->putter = 1568; p->offset = 1568; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1688; p->putter = 1688; p->offset = 1688; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1696; p->putter = 1696; p->offset = 1696; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1712; p->putter = 1712; p->offset = 1712; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1556; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1668; p->putter = 1668; p->offset = 1668; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1728; p->putter = 1728; p->offset = 1728; p++;
    p->type = ARG_WORD | 0x0; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1732; p->putter = 1732; p->offset = 1732; p++;
    p->type = ARG_WORD | 0x0; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1736; p->putter = 1736; p->offset = 1736; p++;
    p->type = ARG_OBJECT | 0x3; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1740; p->putter = 1740; p++;
    p->type = ARG_WORD | 0x1C; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1744; p->putter = 1744; p->offset = 1744; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1372; p->putter = 1372; p->offset = 1372; p->floatValue = 1.5f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1368; p->putter = 1368; p->offset = 1368; p->floatValue = 10.0f; p++;
    // Timed states, trigger zones and zone colliders: queues, included and excluded ids and kinds,
    // modes.
    p->type = ARG_WORD | 0x32; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 1360; p->putter = (sptr)SetTimedState; p->offset = (sptr)SetTimedState; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1380; p->putter = 1380; p->offset = 1380; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendTriggerZoneFirstQueue; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendTriggerZoneSecondQueue; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddIncludedId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddExcludedId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddIncludedKind; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddExcludedKind; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1660; p->putter = 1660; p->offset = 1660; p->floatValue = 1.0f; p++;
    p->type = ARG_WORD | 0x9; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1360; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1644; p->floatValue = 1.0f; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1672; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1676; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1680; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1648; p->intValue = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptTriggerZoneEntry; p->putter = 4; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1684; p++;
    p->type = ARG_WORD | 0x5B; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1664; p->putter = (sptr)SetTriggerZoneMode; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendZoneColliderFirstQueue; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendZoneColliderSecondQueue; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1768; p->putter = 1768; p->offset = 1768; p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1752; p->floatValue = 1.0f; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1780; p->intValue = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1784; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1756; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1932; p->putter = 1932; p->offset = 1932; p->intValue = 1; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddZoneColliderId; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptZoneColliderEntry; p->putter = 4; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1936; p->putter = 1936; p->offset = 1936; p->intValue = 0; p++;
    p->type = ARG_LIST | ARG_OBJECT | 0x1; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)TestListedEntriesAccepted; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1792; p++;
    p->type = ARG_WORD | 0x5B; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1772; p->putter = (sptr)SetZoneColliderMode; p++;
    // Switched colliders, lookup ids, object sets and state triggers.
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 1360; p->putter = (sptr)SetSwitchedColliderEnabled; p->offset = (sptr)SetSwitchedColliderEnabled; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ActivateScriptSwitchedColliderUnlessActive; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptImmuneToHit; p->putter = 1; p++;
    p->type = ARG_WORD | 0x66; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)StoreSwitchedColliderAccepted; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddLookupId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1360; p->floatValue = 100.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddObjectSetKey; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddStateTriggerCountedId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddStateTriggerItemId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddStateTriggerAgentId; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1576; p->putter = 1576; p->offset = 1576; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->intValue = 0; p++;
    p->type = ARG_WORD | 0x29; p->flags = PROP_GET_FIELD; p->getter = 1360; p++;
    p->type = ARG_LIST | ARG_OBJECT | 0x30; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)TestStateTriggerItemsAccepted; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptStateTriggerStateFromMessage; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptStateTriggerTableEntry; p->putter = 4; p++;
    p->type = ARG_OBJECT | 0x2F; p->flags = PROP_GET_FIELD; p->getter = 1728; p++;
    // Timed objects and timed groups; id filters.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTimedObjectAcceptedObjectId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTimedObjectExcludedObjectId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTimedObjectAcceptedClassId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTimedObjectExcludedClassId; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1460; p->putter = 1460; p->offset = 1460; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1464; p->putter = 1464; p->offset = 1464; p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1468; p->putter = 1468; p->offset = 1468; p->floatValue = 1.0f; p++;
    p->type = ARG_WORD | 0x2C; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->intValue = 1; p++;
    p->type = ARG_OBJECT | 0x2F; p->flags = PROP_GET_FIELD; p->getter = 1360; p++;
    p->type = ARG_WORD | 0x2C; p->flags = PROP_GET_FIELD; p->getter = 1368; p++;
    p->type = ARG_WORD | 0x2B; p->flags = PROP_GET_FIELD; p->getter = 1364; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1472; p->putter = 1472; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptTimedObjectMode; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RequestScriptTimedObjectEnd; p->putter = 0; p++;
    p->type = ARG_WORD | 0x2D; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1488; p->putter = 1488; p->offset = 1488; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 2796; p->putter = 2796; p->offset = 2796; p->floatValue = 0.25f; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptTimedGroupFadeInTime; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptTimedGroupFadeOutTime; p->putter = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1504; p->putter = 1504; p->offset = 1504; p->floatValue = 0.25f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1508; p->putter = 1508; p->offset = 1508; p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1512; p->putter = 1512; p->offset = 1512; p->floatValue = 0.75f; p++;
    p->type = ARG_WORD | 0x2E; p->flags = PROP_GET_FIELD; p->getter = 1496; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1488; p->putter = 1488; p->offset = 1488; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1492; p->putter = 1492; p->offset = 1492; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1496; p->putter = 1496; p->offset = 1496; p++;
    p->type = ARG_WORD | 0x2F; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1500; p->putter = 1500; p->offset = 1500; p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1504; p->putter = 1504; p->offset = 1504; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1508; p->putter = 1508; p->offset = 1508; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1512; p->putter = 1512; p->offset = 1512; p++;
    p->type = ARG_WORD | 0x2F; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1516; p->putter = 1516; p->offset = 1516; p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1520; p->putter = 1520; p->offset = 1520; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1524; p->putter = 1524; p->offset = 1524; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1528; p->putter = 1528; p->offset = 1528; p++;
    p->type = ARG_WORD | 0x2F; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1532; p->putter = 1532; p->offset = 1532; p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1536; p->putter = 1536; p->offset = 1536; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1540; p->putter = 1540; p->offset = 1540; p->floatValue = 8.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1544; p->putter = 1544; p->offset = 1544; p->floatValue = 2.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1548; p->putter = 1548; p->offset = 1548; p->floatValue = 2.0f; p++;
    p->type = ARG_WORD | 0x11; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 160; p->offset = 160; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 164; p->putter = 164; p->offset = 164; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 168; p->putter = 168; p->offset = 168; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 172; p->putter = 172; p->offset = 172; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 176; p->putter = 176; p->offset = 176; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 184; p->putter = 184; p->offset = 184; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 180; p->putter = 180; p->offset = 180; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddIdFilterObjectId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddIdFilterClassId; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD; p->offset = 1360; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1424; p++;
    // Effect spawners: limit, continuity, activity, and the fields of their own spawn record.
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 728; p->putter = (sptr)SetEffectSpawnerLimit; p->offset = (sptr)SetEffectSpawnerLimit; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 776; p->putter = (sptr)SetEffectSpawnerTriggered; p->offset = (sptr)SetEffectSpawnerTriggered; p++;
    p->type = ARG_WORD | 0x34; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 724; p->putter = 724; p->offset = 724; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 732; p->putter = 732; p->offset = 732; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 756; p->putter = 756; p->offset = 756; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 744; p->putter = 744; p->offset = 744; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 748; p->putter = 748; p->offset = 748; p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetEffectSpawnerEnabled; p->putter = (sptr)SetEffectSpawnerEnabled; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 740; p->offset = 740; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 760; p->offset = 760; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 764; p->offset = 764; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 768; p->offset = 768; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 772; p->offset = 772; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 784; p->offset = 784; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)HoldScriptEffectSpawnerFor; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StopScriptEffectSpawner; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResumeScriptEffectSpawner; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetEffectSpawnerHeld; p++;
    p->type = ARG_WORD | 0x16; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->offset = 16; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 48; p->offset = 48; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 780; p->offset = 780; p++;
    p->type = ARG_WORD | 0x17; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x19; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 168; p->putter = 168; p->offset = 168; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 176; p->putter = 176; p->offset = 176; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 192; p->putter = 192; p->offset = 192; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 196; p->putter = 196; p->offset = 196; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 208; p->putter = 208; p->offset = 208; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x18; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 224; p->putter = 224; p->offset = 224; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 228; p->putter = 228; p->offset = 228; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 236; p->putter = 236; p->offset = 236; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 240; p->putter = 240; p->offset = 240; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 244; p->putter = 244; p->offset = 244; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 248; p->putter = 248; p->offset = 248; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 256; p->putter = 256; p->offset = 256; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 272; p->putter = 272; p->offset = 272; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x15; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 288; p->offset = 288; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x13; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetEffectSpawnerKind; p++;
    p->type = ARG_WORD | 0x13; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 436; p->offset = 436; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 464; p->putter = 464; p->offset = 464; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 448; p->putter = 448; p->offset = 448; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x14; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 484; p->offset = 484; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 488; p->putter = 488; p->offset = 488; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 308; p->offset = 308; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 320; p->putter = 320; p->offset = 320; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 336; p->putter = 336; p->offset = 336; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 352; p->putter = 352; p->offset = 352; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 368; p->putter = 368; p->offset = 368; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 372; p->putter = 372; p->offset = 372; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 376; p->putter = 376; p->offset = 376; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x35; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 304; p->putter = 304; p->offset = 304; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 392; p->offset = 392; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x36; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 400; p->putter = 400; p->offset = 400; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 404; p->putter = 404; p->offset = 404; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x37; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 408; p->putter = 408; p->offset = 408; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 412; p->putter = 412; p->offset = 412; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 420; p->putter = 420; p->offset = 420; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptSpawnRangeEntry; p->method = 0; p->putter = 6; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 504; p->offset = 504; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    // Record members, holding members and member groups: their own spawn records, sound
    // parameters and messages.
    p->type = ARG_WORD | 0x16; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 148; p->offset = 148; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 152; p->offset = 152; p++;
    p->type = ARG_WORD | 0x17; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x19; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 168; p->putter = 168; p->offset = 168; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 228; p->putter = 228; p->offset = 228; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 236; p->putter = 236; p->offset = 236; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 240; p->putter = 240; p->offset = 240; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 248; p->putter = 248; p->offset = 248; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptRecordMemberRangeEntry; p->method = 0; p->putter = 6; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 164; p->putter = 164; p->offset = 164; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 172; p->offset = 172; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 180; p->offset = 180; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 176; p->offset = 176; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 184; p->putter = 184; p->offset = 184; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 188; p->putter = 188; p->offset = 188; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 176; p->putter = 176; p->offset = 176; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 192; p->putter = 192; p->offset = 192; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 196; p->putter = 196; p->offset = 196; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 208; p->putter = 208; p->offset = 208; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x18; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 224; p->putter = 224; p->offset = 224; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 244; p->putter = 244; p->offset = 244; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 256; p->putter = 256; p->offset = 256; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 272; p->putter = 272; p->offset = 272; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x15; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 288; p->offset = 288; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x13; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetOwnedSpawnRecordKind; p++;
    p->type = ARG_WORD | 0x13; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 436; p->offset = 436; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 464; p->putter = 464; p->offset = 464; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 448; p->putter = 448; p->offset = 448; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x14; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 484; p->offset = 484; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 488; p->putter = 488; p->offset = 488; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 308; p->offset = 308; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 320; p->putter = 320; p->offset = 320; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 336; p->putter = 336; p->offset = 336; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 352; p->putter = 352; p->offset = 352; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 368; p->putter = 368; p->offset = 368; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 372; p->putter = 372; p->offset = 372; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 376; p->putter = 376; p->offset = 376; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x35; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 304; p->putter = 304; p->offset = 304; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 392; p->offset = 392; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x36; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 400; p->putter = 400; p->offset = 400; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 404; p->putter = 404; p->offset = 404; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x37; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 408; p->putter = 408; p->offset = 408; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 412; p->putter = 412; p->offset = 412; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 420; p->putter = 420; p->offset = 420; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptHoldingMemberEmptyMessage; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptHoldingMemberTwoVectorMessage; p->putter = 6; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 500; p->offset = 500; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 504; p->offset = 504; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 496; p->offset = 496; p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptMemberGroupEmptyMessage; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptMemberGroupTwoVectorMessage; p->putter = 6; p++;
    // Cone volumes.
    p->type = ARG_WORD | 0x1A; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 720; p->putter = (sptr)SetConeVolumeMode; p->offset = (sptr)SetConeVolumeMode; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 736; p->putter = (sptr)SetConeVolumeColor; p->offset = 736; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 752; p->putter = (sptr)SetConeVolumeSecondLevel; p->offset = 752; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 756; p->putter = (sptr)SetConeVolumeThirdLevel; p->offset = 756; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 760; p->putter = (sptr)SetConeVolumeFirstAngle; p->offset = 760; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 764; p->putter = (sptr)SetConeVolumeSecondAngle; p->offset = 764; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 768; p->putter = (sptr)SetConeVolumeThirdAngle; p->offset = 768; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 784; p->putter = (sptr)SetConeVolumeDirection; p->offset = (sptr)SetConeVolumeDirection; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 772; p->putter = (sptr)SetConeVolumeValue; p->offset = (sptr)SetConeVolumeValue; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 772; p->putter = (sptr)SetConeVolumeValue; p->offset = (sptr)SetConeVolumeValue; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 776; p->putter = 776; p->offset = 776; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 816; p->putter = (sptr)SetConeVolumeRange; p->offset = 816; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 824; p->putter = (sptr)SetConeVolumeOuterAngle; p->offset = 824; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 828; p->putter = (sptr)SetConeVolumeInnerAngle; p->offset = 828; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 832; p->putter = (sptr)SetConeVolumeVector340; p->offset = 832; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetConeVolumeSecondLevel; p->putter = (sptr)SetConeVolumeOuterLevels; p->offset = (sptr)SetConeVolumeOuterLevels; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetConeVolumeColorRgb; p->putter = (sptr)SetConeVolumeColorRgb; p->offset = (sptr)SetConeVolumeColorRgb; p++;
    p->type = ARG_BOOL; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD; p->offset = 68; p++;
    // State walkers.
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CreateScriptStateWalker; p->putter = 3; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD; p->getter = 28; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetStateWalkerTargetKey; p->putter = (sptr)SetStateWalkerTarget; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetStateWalkerCurrentKey; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetStateWalkerNextKey; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 56; p->putter = (sptr)SetStateWalkerSpeed; p++;
    p->type = ARG_OBJECT | 0x92; p->flags = PROP_GET_FIELD; p->getter = 36; p++;
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)TeleportStateWalker; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DestroyScriptStateWalker; p->putter = 0; p++;
    p->type = ARG_OBJECT | 0x88; p->flags = PROP_GET_FIELD; p->getter = 24; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 7544; p->intValue = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 7548; p->floatValue = 1.0f; p++;
    // The world: lighting, the current camera, sound levels, values, the assist controller, coins
    // and extra lives, world sounds and IOP channel settings.
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 7532; p->putter = (sptr)SetWorldLightingParamA; p->offset = 7532; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 7528; p->putter = (sptr)SetWorldLightingParamB; p->offset = 7528; p++;
    p->type = ARG_NONE; p->flags = PROP_LOAD_FIELD; p->offset = 7524; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SnapCurrentCameraZoom; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraNearDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFarDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogNear; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogFar; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogStrength; p++;
    p->type = ARG_NONE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogColor; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraDistanceScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 8968; p->putter = 8968; p->offset = 8968; p->floatValue = 15.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 8972; p->putter = 8972; p->offset = 8972; p->floatValue = 180.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 8984; p->putter = (sptr)SetWorldSoundLevel; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 9036; p->putter = (sptr)SetWorldValueAndTarget; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 9040; p->putter = (sptr)SetWorldValueTarget; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ScatterScriptRandomCoins; p->putter = 3; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetScriptAssistLevel; p->putter = (sptr)SetScriptAssistLevel; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetScriptExtraLifeMeter; p->putter = (sptr)SetScriptExtraLifeMeter; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)AddWorldSoundEntry; p->offset = (sptr)AddWorldSoundEntry; p++;
    p->type = ARG_PAIR; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetLastWorldSoundEntryFromPoint; p->offset = (sptr)SetLastWorldSoundEntryFromPoint; p++;
    p->type = ARG_PAIR; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetLastWorldSoundEntryValues; p->offset = (sptr)SetLastWorldSoundEntryValues; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptIopChannel2Setting; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptIopChannel2Setting; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PopScriptIopChannel2Setting; p->putter = 0; p++;
    // The saved game (levels, episodes, keys, vaults, sprints, completion), screen elements, the
    // pause menu, voices, sound levels, pad select, world flags, lives and charms.
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptLevelVisited; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptKeyFound; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptVaultOpened; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptSprintBeaten; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptKeyUnlocked; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptVaultUnlocked; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptSprintUnlocked; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptEntrySlotValue; p->putter = 3; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptEntrySlotValue; p->putter = 2; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptEpisodeVisited; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptBossBeaten; p->putter = 1; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RecomputeScriptSaveCompletion; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetHasStreamVoice; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PopScriptActiveSequenceElement; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ShowScriptPauseMenuPageWith; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ShowScriptCountedScreenElement; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)HideScriptCountedScreenElement; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 9044; p->putter = 9044; p->offset = 9044; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptSoundLevel; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RemoveScriptSoundLevel; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCachedVoiceParam; p->putter = 2; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptCachedVoiceParam; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RefreshScriptCachedVoiceParam; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AcquireScriptPadSelectFlag; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReleaseScriptPadSelectFlag; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)ClearScriptWorldFlagBit; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptWorldFlagBit; p->putter = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetSavedLuckyCharms; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetSavedLives; p++;
    // Cameras: placement, zoom, clip and fog, value stack, snaps, view tests and object camera
    // controllers.
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 64; p->putter = (sptr)SetCameraPosition; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 128; p->putter = (sptr)SetCameraOrientation; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 452; p->putter = (sptr)SnapCameraZoom; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 456; p->putter = 456; p++;
    p->type = ARG_VECTOR4_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 464; p->putter = 464; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 484; p->putter = (sptr)SetCameraNearDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 488; p->putter = (sptr)SetCameraFarDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 504; p->putter = (sptr)SetCameraFogNear; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 508; p->putter = (sptr)SetCameraFogFar; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 512; p->putter = (sptr)SetCameraFogStrength; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 448; p->putter = (sptr)SetCameraDistanceScale; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptCameraStackValue; p->putter = 1; p++;
    p->type = ARG_WORD | 0x51; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PopScriptCameraStackValue; p->putter = 0; p++;
    p->type = ARG_WORD | 0x51; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PeekScriptCameraStackValue; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCameraControllerSettings; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RecordScriptCameraTimestamp; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RequestScriptPlainCameraSnap; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptSphereInCameraView; p->putter = 3; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 720; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_LOAD_FIELD; p->offset = 736; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_LOAD_FIELD; p->offset = 752; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_LOAD_FIELD; p->offset = 768; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptObjectCameraController; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RemoveScriptObjectCameraController; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 720; p->putter = 720; p->offset = 720; p++;
    p->type = ARG_WORD | 0x1C; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1364; p->putter = 1364; p->offset = 1364; p++;
    // Tracked nodes, flagged object ids and clue bottles.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION | PROP_IN_TARGET; p->offset = (sptr)AddTrackedKey; p->target = (PropertyTarget)GetContactTrackerRecord; p++;
    p->type = ARG_OBJECT | 0x1; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)AddTrackedNode; p->target = (PropertyTarget)GetContactTrackerRecord; p++;
    p->type = ARG_OBJECT | 0x1; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)RemoveTrackedNode; p->target = (PropertyTarget)GetContactTrackerRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptTrackedNodes; p->putter = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1372; p->putter = 1372; p->offset = 1372; p++;
    p->type = ARG_WORD | 0x1F; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 136; p->putter = 136; p->offset = 136; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 140; p->putter = 140; p->offset = 140; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 144; p->putter = 144; p->offset = 144; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendFlaggedObjectIdB; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendFlaggedObjectIdA; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetFlaggedChildId; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CollectScriptClueBottle; p->putter = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1448; p->putter = 1448; p->offset = 1448; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetClueBottleFound; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 1360; p->putter = (sptr)SetOffsetScale; p->offset = (sptr)SetOffsetScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 92; p->putter = 92; p->offset = 92; p->floatValue = 50.0f; p++;
    p->type = ARG_WORD | 0x23; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 88; p->putter = 88; p->offset = 88; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 104; p->putter = 104; p->offset = 104; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 96; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 108; p->putter = 108; p->offset = 108; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 112; p->putter = 112; p->offset = 112; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 116; p->putter = 116; p->offset = 116; p++;
    p->type = ARG_WORD | 0x23; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 64; p->putter = 64; p->offset = 64; p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 76; p->putter = 76; p->offset = 76; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 68; p++;
    p->type = ARG_WORD | 0x44; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 84; p->putter = 84; p->offset = 84; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 92; p->putter = 92; p->offset = 92; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->floatValue = 50.0f; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1380; p->putter = 1380; p->offset = 1380; p->intValue = 10; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1384; p->putter = 1384; p->offset = 1384; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 84; p->putter = 84; p->offset = 84; p++;
    p->type = ARG_WORD | 0x52; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = ARG_FUNCTION; p->flags = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 96; p->putter = 96; p->offset = 96; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 100; p++;
    p->type = ARG_OBJECT | 0x6E; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 104; p->putter = 104; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 92; p->putter = 92; p->offset = 92; p++;
    // Agents: paths, attack angles, state clips, targets, squads; flashlight guards.
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 2340; p->putter = (sptr)SetAgentPathObjectId; p->offset = 2340; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1848; p->putter = 1848; p->offset = 1848; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1856; p->putter = 1856; p->offset = 1856; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FUNCTION; p->getter = 1868; p->putter = 1868; p->offset = (sptr)SetAgentAttackAngleDegrees; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAgentStateClipId; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAgentStateClip; p->putter = 2; p++;
    p->type = ARG_OBJECT | 0x83; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptAgentStateClip; p->putter = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2672; p->putter = 2672; p->offset = 2672; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptAgentClipGroup; p->method = 0; p->putter = 4; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptAgentAttackPart; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptAgentExtraClip; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ForceScriptAgentState; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAgentSecondaryClipId; p->method = 0; p->putter = 2; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2664; p->putter = 2664; p->offset = 2664; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2668; p->putter = 2668; p->offset = 2668; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SteerScriptAgentAlongPath; p->putter = 0; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2972; p->putter = 2972; p->offset = 2972; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2944; p->putter = 2944; p->offset = 2944; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2892; p->putter = 2892; p->offset = 2892; p++;
    p->type = ARG_OBJECT | 0x3; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)StoreAgentTarget; p->putter = (sptr)SetAgentSecondaryTarget; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2884; p->putter = 2884; p->offset = 2884; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2844; p->putter = 2844; p->offset = 2844; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2848; p->putter = 2848; p->offset = 2848; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2864; p->putter = 2864; p->offset = 2864; p++;
    p->type = ARG_WORD | 0x4E; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2336; p->putter = 2336; p->offset = 2336; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAgentMainClip; p->putter = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2904; p->putter = 2904; p->offset = 2904; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2912; p->putter = 2912; p->offset = 2912; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2928; p->putter = 2928; p->offset = 2928; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetAgentMemberGroupId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetAgentProjectilePoolId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD; p->offset = 2840; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3024; p->putter = 3024; p->offset = 3024; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3028; p->putter = 3028; p->offset = 3028; p++;
    p->type = ARG_WORD | 0x25; p->flags = PROP_GET_FIELD; p->getter = 1828; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2752; p->putter = 2752; p->offset = 2752; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)IsAgentNearPathEnd; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3040; p->putter = 3040; p->offset = 3040; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3036; p->putter = 3036; p->offset = 3036; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3048; p->putter = 3048; p->offset = 3048; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3032; p->putter = 3032; p->offset = 3032; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3080; p->putter = 3080; p->offset = 3080; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddGuardSquadMemberId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddGuardSquadSearchSpotId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3096; p->putter = 3096; p->offset = 3096; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3100; p->putter = 3100; p->offset = 3100; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3104; p->putter = 3104; p->offset = 3104; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3108; p->putter = 3108; p->offset = 3108; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3112; p->putter = 3112; p->offset = 3112; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 3088; p++;
    p->type = ARG_OBJECT | 0x60; p->flags = PROP_GET_FIELD; p->getter = 3092; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptFlashlightGuardLookId; p->method = 0; p->putter = 2; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3272; p->putter = 3272; p->offset = 3272; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3276; p->putter = 3276; p->offset = 3276; p++;
    p->type = ARG_WORD | 0x65; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3280; p->putter = 3280; p->offset = 3280; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3052; p->putter = 3052; p->offset = 3052; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddFlashlightGuardExcludedId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1740; p->floatValue = 35.0f; p++;
    // Turning colliders and child groups.
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)ScaleTurningColliderRamp; p->offset = (sptr)ScaleTurningColliderRamp; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 1792; p->putter = (sptr)SetTurningColliderGravityScale; p->offset = (sptr)SetTurningColliderGravityScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1372; p->putter = 1372; p->offset = 1372; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1376; p->putter = 1376; p->offset = 1376; p++;
    p->type = ARG_WORD | 0x27; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1360; p->putter = 1360; p->offset = 1360; p++;
    p->type = ARG_WORD | 0x28; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1544; p->putter = 1544; p->offset = 1544; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1380; p->putter = 1380; p->offset = 1380; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1384; p->putter = 1384; p->offset = 1384; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1396; p->putter = 1396; p->offset = 1396; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1388; p->putter = 1388; p->offset = 1388; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1472; p->putter = 1472; p->offset = 1472; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptChildGroupDelay; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StepScriptChildGroupObject; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1652; p->putter = 1652; p->offset = 1652; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1656; p->putter = 1656; p->offset = 1656; p++;
    p->type = ARG_WORD | 0x1C; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1660; p->putter = 1660; p->offset = 1660; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 8; p->putter = 8; p->offset = 8; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 12; p->putter = 12; p->offset = 12; p->target = (PropertyTarget)GetChildGroupSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 1668; p->offset = 1668; p++;
    // The player: ground, hold, paths, scripted control, stun, stand-in, probes, walker
    // activation, aim blend grid.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlaceScriptPlayerOnGround; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DropScriptPlayerFromHold; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IgnoreScriptPlayerArgument; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 8640; p->putter = 8640; p->offset = 8640; p++;
    p->type = ARG_WORD | 0x52; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 10008; p->putter = (sptr)SetPlayerPadSelectMode; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPlayerPath; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPlayerScripted; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptStunActive; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SwapInScriptPlayerStandIn; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 11220; p->putter = 11220; p->offset = 11220; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 11224; p->putter = (sptr)SetPlayerProbeContactsDisabled; p->offset = 11224; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptPlayerWalkerActivation; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptPlayerFirstActivation; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptPlayerSecondActivation; p->putter = 1; p++;
    p->type = ARG_WORD | 0x30; p->flags = PROP_LOAD_FIELD; p->offset = 68; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 52; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 56; p++;
    p->type = ARG_WORD | 0x1F; p->flags = PROP_LOAD_FIELD; p->offset = 76; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAimBlendGridVector; p->method = 0; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAimBlendGridVectorFlagged; p->method = 0; p->putter = 3; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1552; p->putter = 1552; p->offset = 1552; p->floatValue = 500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1556; p->putter = 1556; p->offset = 1556; p->floatValue = 500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1520; p->putter = 1520; p->offset = 1520; p->floatValue = 15.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1560; p->putter = 1560; p->offset = 1560; p->floatValue = 1000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1520; p->putter = 1520; p->offset = 1520; p->floatValue = 15.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1572; p->putter = 1572; p->offset = 1572; p->floatValue = 3000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1544; p->putter = 1544; p->offset = 1544; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1568; p->putter = 1568; p->offset = 1568; p->floatValue = 300.0f; p++;
    p->type = ARG_WORD | 0x3A; p->flags = PROP_GET_FIELD; p->getter = 1360; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1636; p->putter = 1636; p->offset = 1636; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1640; p->putter = 1640; p->offset = 1640; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 736; p->floatValue = 50.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 740; p->floatValue = 25.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 744; p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 748; p->floatValue = 3.5f; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 752; p->intValue = 1; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 768; p->putter = 768; p->offset = 768; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 784; p->putter = 784; p->offset = 784; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    // Pair controllers.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPairControllerFirstTemplateId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPairControllerSecondTemplateId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPairControllerHostId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPairControllerExtraId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendPairControllerId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->offset = 4; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 36; p->offset = 36; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 64; p->putter = 64; p->offset = 64; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 72; p->putter = 72; p->offset = 72; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 104; p->putter = 104; p->offset = 104; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 132; p->putter = 132; p->offset = 132; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 144; p->putter = 144; p->offset = 144; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 164; p->putter = 164; p->offset = 164; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 176; p->putter = 176; p->offset = 176; p->target = (PropertyTarget)GetPairControllerPose; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 816; p->putter = 816; p->offset = 816; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 832; p->putter = 832; p->offset = 832; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 836; p->putter = 836; p->offset = 836; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 840; p->putter = 840; p->offset = 840; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 844; p->putter = 844; p->offset = 844; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 848; p->putter = 848; p->offset = 848; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 952; p->offset = 952; p++;
    p->type = ARG_WORD | 0x33; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 1612; p->offset = 1612; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1568; p->putter = 1568; p->offset = 1568; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 976; p->putter = 976; p->offset = 976; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1576; p->putter = 1576; p->offset = 1576; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1412; p->putter = 1412; p->offset = 1412; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD; p->offset = 1384; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1392; p->putter = 1392; p->offset = 1392; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1388; p->putter = 1388; p->offset = 1388; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1424; p->putter = 1424; p->offset = 1424; p++;
    // Pooled objects, collected items, contact lists and state resets.
    p->type = ARG_WORD | 0x31; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1360; p->putter = (sptr)SetPooledObjectState; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1368; p->putter = 1368; p->offset = 1368; p->floatValue = 2500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1372; p->putter = 1372; p->offset = 1372; p->floatValue = 20.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1376; p->putter = 1376; p->offset = 1376; p->floatValue = 30.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1380; p->putter = 1380; p->offset = 1380; p->floatValue = 1.5f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1384; p->putter = 1384; p->offset = 1384; p->floatValue = 10.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1728; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 1732; p->intValue = 5; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1744; p->putter = 1744; p->offset = 1744; p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1748; p->putter = 1748; p->offset = 1748; p->floatValue = 20.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddPooledHolderItem; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptCollectedItems; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CollectScriptItem; p->putter = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1680; p->putter = 1680; p->offset = 1680; p->floatValue = 800.0f; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1684; p->putter = 1684; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1696; p->putter = 1696; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1720; p->putter = 1720; p->offset = 1720; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptContactListId; p->method = 0; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptContactListKind; p->method = 0; p->putter = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1776; p->putter = 1776; p->offset = 1776; p->floatValue = 2000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1780; p->putter = 1780; p->offset = 1780; p->floatValue = 5000.0f; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1792; p->putter = 1792; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1776; p->putter = 1776; p->offset = 1776; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1780; p->putter = 1780; p->offset = 1780; p->floatValue = 1500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1784; p->putter = 1784; p->offset = 1784; p->floatValue = 1.0f; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1792; p->putter = 1792; p->offset = 1792; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 88; p->putter = 88; p->offset = 88; p->floatValue = 100.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = 92; p->intValue = -1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 728; p->putter = 728; p->offset = 728; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 736; p->offset = 736; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptStateResetEntry; p->method = 0; p->putter = 4; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3088; p->putter = 3088; p->offset = 3088; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3092; p->putter = 3092; p->offset = 3092; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 3096; p++;
    p->type = ARG_OBJECT | 0x7B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 3100; p->putter = 3100; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3104; p->putter = 3104; p->offset = 3104; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3112; p->putter = 3112; p->offset = 3112; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 3120; p++;
    p->type = ARG_OBJECT | 0x7B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 3124; p->putter = 3124; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3132; p->putter = 3132; p->offset = 3132; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3136; p->putter = 3136; p->offset = 3136; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 752; p->putter = 752; p->offset = 752; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 768; p->putter = 768; p->offset = 768; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 816; p->putter = 816; p->offset = 816; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 784; p->putter = 784; p->offset = 784; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 824; p->putter = 824; p->offset = 824; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 832; p->putter = 832; p->offset = 832; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 912; p->putter = 912; p->offset = 912; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 840; p->putter = 840; p->offset = 840; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 844; p->putter = 844; p->offset = 844; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 848; p->putter = 848; p->offset = 848; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 852; p->putter = 852; p->offset = 852; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 856; p->putter = 856; p->offset = 856; p++;
    // On/off objects and followers.
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 864; p->putter = (sptr)SetOnOffObjectBlockValue; p->offset = (sptr)SetOnOffObjectBlockValue; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 864; p->putter = 864; p->offset = 864; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 896; p->putter = 896; p->offset = 896; p++;
    p->type = ARG_WORD | 0xC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1044; p->putter = 1044; p->offset = 1044; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1048; p->putter = 1048; p->offset = 1048; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1052; p->putter = 1052; p->offset = 1052; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 904; p->putter = 904; p->offset = 904; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 900; p->putter = 900; p->offset = 900; p++;
    p->type = ARG_WORD | 0x45; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1072; p->putter = 1072; p->offset = 1072; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1056; p->putter = 1056; p->offset = 1056; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1060; p->putter = 1060; p->offset = 1060; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1064; p->putter = 1064; p->offset = 1064; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1068; p->putter = 1068; p->offset = 1068; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1076; p->putter = 1076; p->offset = 1076; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1080; p->putter = 1080; p->offset = 1080; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1088; p->putter = 1088; p->offset = 1088; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1092; p->putter = 1092; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1104; p->putter = 1104; p->offset = 1104; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1120; p->putter = 1120; p->offset = 1120; p++;
    p->type = ARG_WORD | 0xD; p->flags = PROP_GET_FIELD; p->getter = 916; p++;
    p->type = ARG_WORD | 0xD; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 920; p->putter = (sptr)SetOnOffObjectForcedState; p->offset = 920; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 880; p->putter = 880; p->offset = 880; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 884; p->putter = 884; p->offset = 884; p++;
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->putter = (sptr)FollowObjectById; p->offset = 1400; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCurrentTargetFollower; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptCurrentTargetFollower; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1472; p->putter = 1472; p->offset = 1472; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1476; p->putter = 1476; p->offset = 1476; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1480; p->putter = 1480; p->offset = 1480; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1496; p->putter = 1496; p->offset = 1496; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1952; p++;
    p->type = ARG_OBJECT | 0x7E; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1956; p->putter = 1956; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1960; p++;
    p->type = ARG_OBJECT | 0x64; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1964; p->putter = 1964; p++;
    p->type = ARG_WORD | 0x4A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 788; p->putter = 788; p->offset = 788; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 796; p->putter = 796; p->offset = 796; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = ARG_WORD | 0x4B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 792; p->putter = 792; p->offset = 792; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 808; p->putter = 808; p->offset = 808; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 812; p->putter = 812; p->offset = 812; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 816; p->putter = 816; p->offset = 816; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 820; p->putter = 820; p->offset = 820; p++;
    // Object pools.
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptObjectPoolEntry; p->method = 0; p->putter = 4; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->offset = 4; p->target = (PropertyTarget)GetObjectPoolShare; p++;
    p->type = ARG_WORD | 0x3E; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 68; p->putter = 68; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)EnableScriptObjectPoolEntry; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DisableScriptObjectPoolEntry; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptObjectPoolEntryCount; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ChooseScriptObjectPoolItem; p->putter = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReleaseScriptObjectPoolItem; p->putter = 1; p++;
    p->type = ARG_OBJECT | 0x3; p->flags = PROP_GET_FIELD; p->getter = 72; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptObjectPoolLaunch; p->putter = 0; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 76; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 104; p->putter = 104; p++;
    p->type = ARG_OBJECT | 0x7E; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 96; p->putter = 96; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 100; p->putter = 100; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 112; p->putter = 112; p->offset = 112; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 128; p->putter = 128; p->offset = 128; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 176; p->putter = 176; p->offset = 176; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 192; p->putter = 192; p->offset = 192; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 208; p->putter = 208; p->offset = 208; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 216; p->putter = 216; p->offset = 216; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptObjectPoolTarget; p->putter = 0; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 224; p->putter = 224; p++;
    p->type = ARG_OBJECT | 0x75; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 228; p->putter = 228; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 240; p->putter = 240; p->offset = 240; p++;
    p->type = ARG_WORD | 0x46; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 256; p->putter = 256; p->offset = 256; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 304; p->putter = 304; p->offset = 304; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 304; p->putter = 304; p->offset = 304; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 320; p->putter = 320; p->offset = 320; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 272; p->putter = 272; p->offset = 272; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 288; p->putter = 288; p->offset = 288; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptObjectPoolHeading; p->putter = 0; p++;
    p->type = ARG_WORD | 0x39; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 336; p->putter = 336; p->offset = 336; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 84; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 352; p->putter = 352; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 340; p->putter = 340; p->offset = 340; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 344; p->putter = 344; p->offset = 344; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 348; p->putter = 348; p->offset = 348; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 88; p++;
    p->type = ARG_OBJECT | 0x2; p->flags = PROP_GET_FIELD; p->getter = 92; p++;
    p->type = ARG_WORD | 0x3B; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1360; p->offset = 1360; p->intValue = 0; p++;
    p->type = ARG_WORD | 0x3C; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1376; p->offset = 1376; p->intValue = 0; p++;
    // Object cyclers and step sequences.
    p->type = ARG_WORD | 0x3C; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1364; p->putter = (sptr)SetObjectCyclerState; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1552; p->putter = 1552; p->offset = 1552; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1560; p->putter = 1560; p->offset = 1560; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1568; p->putter = 1568; p->offset = 1568; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1576; p->putter = 1576; p->offset = 1576; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1584; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1592; p->putter = 1592; p->offset = 1592; p->floatValue = 0.800000011920929f; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1596; p->putter = 1596; p->offset = 1596; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1604; p->putter = 1604; p->offset = 1604; p->floatValue = 0.019999999552965164f; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1616; p->putter = 1616; p->offset = 1616; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1624; p->putter = 1624; p->offset = 1624; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1632; p->putter = 1632; p->offset = 1632; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1648; p->putter = 1648; p->offset = 1648; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 1668; p->putter = 1668; p->offset = 1668; p->floatValue = 300.0f; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1680; p->putter = 1680; p->offset = 1680; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1684; p->putter = 1684; p->offset = 1684; p++;
    p->type = ARG_WORD | 0x47; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 724; p->putter = (sptr)SetStepSequenceState; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 768; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 808; p->putter = 808; p->offset = 808; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 812; p->putter = 812; p->offset = 812; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptStepSequenceModeOne; p->method = 0; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptStepSequenceCameraMode; p->method = 0; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptSequenceExtraTarget; p->method = 0; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ChooseScriptStepSequenceState; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptStepSequence; p->putter = 0; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 780; p->putter = 780; p->offset = 780; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)ReadSequenceTarget; p->putter = (sptr)WriteSequenceTarget; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = 816; p->offset = 816; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 732; p->putter = 732; p->offset = 732; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 736; p->putter = 736; p->offset = 736; p++;
    p->type = ARG_WORD | 0x49; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = 720; p->putter = 204; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 820; p->putter = 820; p->offset = 820; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 904; p->putter = 904; p->offset = 904; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 832; p->putter = 832; p->offset = 832; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 912; p->putter = 912; p->offset = 912; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 912; p->putter = 912; p->offset = 912; p++;
    p->type = ARG_BOOL; p->flags = 0; p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 720; p->putter = 720; p->offset = 720; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 724; p->putter = 724; p->offset = 724; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 728; p->putter = 728; p->offset = 728; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 732; p->putter = 732; p->offset = 732; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 736; p->putter = 736; p->offset = 736; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 752; p->putter = 752; p->offset = 752; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 768; p->putter = 768; p->offset = 768; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 800; p->putter = 800; p->offset = 800; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 804; p->putter = 804; p->offset = 804; p++;
    // Object links, state walker groups and oscillators.
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->putter = (sptr)SetObjectLinkId; p->offset = 812; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 784; p->putter = 784; p->offset = 784; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 808; p->putter = 808; p->offset = 808; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddStateWalkerGroupId; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptWalkerActivationOnPlayer; p->putter = 0; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetStateWalkerGroupMaskBit; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptOscillatorXEntry; p->method = 0; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptOscillatorYZEntry; p->method = 0; p->putter = 0; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetOscillatorEntryPeriod; p->putter = (sptr)SetOscillatorEntryPeriod; p->offset = (sptr)SetOscillatorEntryPeriod; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 104; p->putter = 104; p->offset = 104; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 108; p->putter = 108; p->offset = 108; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 64; p->putter = 64; p->offset = 64; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 80; p->putter = 80; p->offset = 80; p->target = (PropertyTarget)GetOscillatorEntryForPeriod; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 56; p->putter = 56; p->offset = 56; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptOscillatorEntryVectorA; p->method = 0; p->putter = 4; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 136; p->putter = 136; p->offset = 136; p->target = (PropertyTarget)GetOscillatorEntryForVectors; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptOscillatorEntryVectorB; p->method = 0; p->putter = 4; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD; p->getter = 56; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1744; p->putter = 1744; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3088; p->putter = 3088; p->offset = 3088; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_GET_FIELD; p->getter = 3600; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3604; p->putter = 3604; p->offset = 3604; p++;
    // Muggshot's boss phases, tint blend colliders, player-linked colliders, vault reactions and
    // the chicken hunt.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AdvanceScriptMuggshotBossPhase; p->putter = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetMuggshotBossLevelFactor; p++;
    p->type = ARG_WORD | 0x4F; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1824; p->putter = (sptr)SetTintBlendColliderState; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1852; p->putter = 1852; p->offset = 1852; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 92; p->putter = 92; p->offset = 92; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 68; p->putter = 68; p->offset = 68; p->floatValue = 1000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = 72; p->putter = 72; p->offset = 72; p->floatValue = 2.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 76; p->putter = 76; p->offset = 76; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 84; p++;
    p->type = ARG_OBJECT | 0x6E; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 88; p->putter = 88; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_GET_FIELD; p->getter = 1556; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1584; p->putter = 1584; p->offset = 1584; p++;
    p->type = ARG_WORD | 0x51; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1604; p->putter = 1604; p->offset = 1604; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1588; p->putter = 1588; p->offset = 1588; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddPlayerLinkedColliderId; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1616; p->putter = 1616; p->offset = 1616; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1624; p->putter = 1624; p->offset = 1624; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1600; p->putter = 1600; p->offset = 1600; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptVaultReactionKey; p->method = 0; p->putter = 2; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1612; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = 1604; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1620; p->putter = 1620; p->offset = 1620; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD; p->offset = 1672; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_GET_FIELD; p->getter = 1556; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_GET_FIELD; p->getter = 1720; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_LOAD_FIELD; p->offset = 1360; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD; p->offset = 1384; p++;
    p->type = ARG_PAIR; p->flags = PROP_LOAD_FIELD; p->offset = 1376; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 724; p->putter = 724; p->offset = 724; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 728; p->putter = 728; p->offset = 728; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendChickenHuntSpawn; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 0; p->putter = 0; p->offset = 0; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 4; p->putter = 4; p->offset = 4; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 16; p->putter = 16; p->offset = 16; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 64; p->putter = 64; p->offset = 64; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 32; p->putter = 32; p->offset = 32; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 40; p->putter = 40; p->offset = 40; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 48; p->putter = 48; p->offset = 48; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 68; p->putter = 68; p->offset = 68; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 76; p->putter = 76; p->offset = 76; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 96; p->putter = 96; p->offset = 96; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 112; p->putter = 112; p->offset = 112; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 116; p->putter = 116; p->offset = 116; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 128; p->putter = 128; p->offset = 128; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 144; p->putter = 144; p->offset = 144; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 148; p->putter = 148; p->offset = 148; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = 160; p->putter = 160; p->offset = 160; p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1680; p->putter = 1680; p->offset = 1680; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1136; p->putter = 1136; p->offset = 1136; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_GET_FIELD; p->getter = 1068; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 3108; p->putter = 3108; p->offset = 3108; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1552; p->putter = 1552; p->offset = 1552; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1556; p->putter = 1556; p->offset = 1556; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1560; p->putter = 1560; p->offset = 1560; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1564; p->putter = 1564; p->offset = 1564; p++;
    // Path followers, shape and face tree tests, seeking agents, point graphs, path-speed
    // colliders and mode walkers.
    p->type = ARG_OBJECT | 0x6E; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 2096; p->putter = (sptr)SetPathFollowerPath; p++;
    p->type = ARG_OBJECT | 0x6E; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 2120; p->putter = (sptr)SetPathFollowerSecondPath; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2820; p->putter = 2820; p->offset = 2820; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptPathFollowerEntry; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptPathFollowerActiveEntry; p->putter = 5; p++;
    p->type = ARG_OBJECT | 0x8A; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 2876; p->putter = 2876; p++;
    p->type = ARG_WORD | 0x57; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 2868; p->putter = (sptr)SetPathFollowerMode; p->offset = (sptr)SetPathFollowerMode; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptPathFollower; p->putter = 0; p++;
    p->type = ARG_WORD | 0x58; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2864; p->putter = 2864; p->offset = 2864; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2820; p->putter = 2820; p->offset = 2820; p++;
    p->type = ARG_OBJECT | 0x77; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 2840; p->putter = 2840; p++;
    p->type = ARG_OBJECT | 0x77; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 2844; p->putter = 2844; p++;
    p->type = ARG_OBJECT | 0x50; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 2836; p->putter = 2836; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2152; p->putter = 2152; p->offset = 2152; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 2136; p->putter = 2136; p->offset = 2136; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1584; p->putter = 1584; p->offset = 1584; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1600; p->putter = 1600; p->offset = 1600; p++;
    p->type = ARG_VECTOR_B; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1616; p->putter = 1616; p->offset = 1616; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1632; p->putter = 1632; p->offset = 1632; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptPointAgainstObjectShape; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptPointInsideFaceTreeObject; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptSeekingAgentObject; p->putter = 1; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 3112; p->putter = (sptr)SetSeekingAgentStateTarget; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 3108; p->putter = (sptr)SetSeekingAgentTarget; p++;
    p->type = ARG_VECTOR_A; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)PickRandomPointOnPointGraph; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1740; p->putter = 1740; p->offset = 1740; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1744; p->putter = 1744; p->offset = 1744; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1748; p->putter = 1748; p->offset = 1748; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1752; p->putter = 1752; p->offset = 1752; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPathSpeedColliderPath; p->putter = 2; p++;
    p->type = ARG_WORD | 0x50; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 2992; p->putter = (sptr)SetModeWalkerMode; p++;
    // Entry queues and their entries by kind; colour fades.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)ResetScriptEntryQueue; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)BindScriptEntryQueueToObject; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)UnbindScriptEntryQueue; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind0; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind1; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind10; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind2; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind3; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind4; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind5; p->putter = 4; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind6; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind7; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind8; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind9; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind11; p->putter = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 104; p->putter = 104; p->offset = 104; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueEntryKind12; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)StartScriptColorFade; p->putter = 0; p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 60; p->putter = 60; p->offset = 60; p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 64; p->putter = 64; p->offset = 64; p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 68; p->putter = 68; p->offset = 68; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 72; p->putter = 72; p->offset = 72; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 80; p->putter = 80; p->offset = 80; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 76; p->putter = 76; p->offset = 76; p++;
    p->type = ARG_WORD | 0x5C; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 88; p->putter = 88; p->offset = 88; p++;
    p->type = ARG_OBJECT | 0x3; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1544; p->putter = 1544; p++;
    // Clockwerk, the jetpack, Mz. Ruby's rhythm timeline and the Panda King.
    p->type = ARG_WORD | 0x5E; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1360; p->putter = (sptr)SetClockwerkBossMode; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)SetClockwerkBossLookEnabled; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlayScriptClockwerkBossHitAnimation; p->putter = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptClockwerkBossHitAnimation; p->putter = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1788; p->putter = 1788; p->offset = 1788; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1792; p->putter = 1792; p->offset = 1792; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlaceScriptJetpackAtAnchor; p->putter = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1368; p->putter = 1368; p->offset = 1368; p++;
    p->type = ARG_WORD | 0x5F; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = 1360; p->putter = (sptr)SetClockwerkHeadState; p->offset = 1360; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 3164; p->putter = (sptr)SetMzRubyBossTempo; p->offset = (sptr)SetMzRubyBossTempo; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = 3168; p->putter = (sptr)SetMzRubyBossResponseDelay; p->offset = (sptr)SetMzRubyBossResponseDelay; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptMzRubyBossPendingTimeline; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)EndScriptMzRubyBossTimeline; p->putter = 0; p++;
    p->type = ARG_OBJECT | 0x93; p->flags = PROP_GET_FIELD; p->getter = 3156; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 3144; p->putter = 3144; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptMzRubyBossSyncedPlayer; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RemoveScriptMzRubyBossEntry; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DecrementScriptMzRubyBossGauge; p->putter = 0; p++;
    p->type = ARG_OBJECT | 0x73; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1660; p->putter = 1660; p++;
    p->type = ARG_OBJECT | 0x8F; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1576; p->putter = 1576; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineNote; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineScriptEvent; p->putter = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineResponseStart; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineResponseEnd; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineCallStart; p->putter = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineCallEnd; p->putter = 2; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 3088; p->putter = 3088; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPandaKingBossValues; p->putter = 3; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 3108; p->putter = 3108; p++;
    // Hit-count colliders and counted colliders.
    p->type = ARG_WORD | 0x67; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = 1552; p->putter = (sptr)SetHitCountColliderState; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptHitCountColliderRequest; p->putter = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1680; p->putter = 1680; p->offset = 1680; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = 1684; p->putter = 1684; p->offset = 1684; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptHitCountColliderId; p->putter = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptHitCountColliderItem; p->putter = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1360; p->putter = 1360; p++;
    p->type = ARG_OBJECT | 0x77; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = 1368; p->putter = 1368; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TakeScriptCountedColliderTouch; p->putter = 2;
}
