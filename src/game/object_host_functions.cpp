// SPDX-License-Identifier: CC0-1.0
// The script host functions on objects (each a tag 0x21 function taking its object, the argument
// count and the arguments) and FillObjectPropertyTable, which fills the property records of
// g_objectPropertyDescriptors with them and the property setters.
#include "common.h"
#include "property_descriptor.h"
#include "script_value.h"
#include "shapes.h"
#include "base_object.h"
#include "placed_object.h"
#include "collider.h"
#include "contactless_collider.h"
#include "switched_collider.h"
#include "liquid_volume.h"
#include "masked_collider.h"
#include "switch.h"
#include "trigger_volume.h"
#include "collectible.h"
#include "security_device.h"
#include "contact_hazard.h"
#include "explosive.h"
#include "carmelita.h"
#include "clockwerk_boss.h"
#include "decoy.h"
#include "camera_shot.h"
#include "effect_spawner.h"
#include "patrol_stop.h"
#include "step_sequence.h"
#include "camera.h"
#include "transform_object.h"
#include "level_exit.h"
#include "animation.h"
#include "state_graph.h"
#include "aim_blend_grid.h"
#include "object_pool.h"
#include "oscillator.h"
#include "entry_queue.h"
#include "alarm.h"
#include "assist_controller.h"
#include "attachment.h"
#include "sky_dome.h"
#include "camera_zone.h"
#include "chain_link.h"
#include "chest_hunt_manager.h"
#include "chicken_hunt.h"
#include "clockwerk_head.h"
#include "screen_flash.h"
#include "light.h"
#include "crab.h"
#include "carmelita_attack_pattern.h"
#include "teleport_volume.h"
#include "caption_speaker.h"
#include "barrel.h"
#include "bee.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "dart.h"
#include "rat.h"
#include "conveyor_belt.h"
#include "sound_record.h"
#include "state_walker.h"
#include "debris.h"
#include "treasure_chest.h"
#include "world.h"
#include "class_id.h"
#include "functions/turret.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/explosive.h"
#include "functions/collider.h"
#include "functions/entry_queue.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/chicken_hunt.h"
#include "functions/hacking_avatar.h"
#include "functions/turret_van.h"
#include "functions/movie_player.h"
#include "functions/bee.h"
#include "functions/collectible.h"
#include "functions/vault.h"
#include "functions/aim_blend_grid.h"
#include "functions/object_pool.h"
#include "functions/panda_king_boss.h"
#include "functions/object_properties.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/chest_hunt.h"
#include "functions/explosive_hat.h"
#include "functions/robo_falcon.h"
#include "functions/player.h"
#include "functions/power_up.h"
#include "functions/player_climb.h"
#include "functions/point_graph.h"
#include "functions/murray.h"
#include "functions/climbable.h"
#include "functions/dart.h"
#include "functions/step_sequence.h"
#include "functions/assist_controller.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/state_walker.h"
#include "functions/flashlight_guard.h"
#include "functions/switched_collider.h"
#include "functions/carmelita.h"
#include "functions/security_device.h"
#include "functions/hover_blaster.h"
#include "functions/turning_collider.h"
#include "functions/mz_ruby_boss.h"
#include "functions/liquid_volume.h"
#include "functions/patrol_stop.h"
#include "functions/muggshot_boss.h"
#include "functions/clockwerk_boss.h"
#include "functions/switch.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/effect_spawner.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/value.h"
#include "pickup.h"
#include "screen_fade.h"
#include "player_state.h"

// The value set of an ARG_WORD property, in the low bits of its type (ARG_WORD | WORD_SET_*).
// The game's code reads only the ARG_WORD bit, so each set is named for the field or setter its
// properties hold, and for that field's own enum where it has one [inference].
enum WordSet {
    WORD_SET_ANCHOR_PRESET = 0x00,          // a collider's linear and angular anchor presets
    WORD_SET_ANIMATION_END_MODE = 0x02,     // Animation::endMode (ANIM_END_*)
    WORD_SET_SWITCH_KIND = 0x09,            // SwitchKind
    WORD_SET_SCREEN_FADE_STYLE = 0x0A,      // ScreenFadeStyle (LevelExit::exitFadeStyle)
    WORD_SET_FOLLOW_CAMERA_MODE = 0x0C,     // FollowCameraMode bits (CameraZone::orbitFlags)
    WORD_SET_CAMERA_ZONE_STATE = 0x0D,      // CameraZoneState
    WORD_SET_POSE_SOURCE_MODE = 0x0E,       // the position, orientation and aim source modes
    WORD_SET_SURFACE_KIND = 0x0F,           // SetColliderSurfaceKind
    WORD_SET_SWING_FACING = 0x11,           // SwingFacing
    WORD_SET_EFFECT_KIND = 0x13,            // EffectKind: a spawn record's effect and trail kinds
    WORD_SET_EFFECT_OWNER = 0x14,           // EffectSpawnerRecord::ownerExclusive
    WORD_SET_SPAWN_EFFECT_MODE = 0x15,      // SpawnOutput::effectMode
    WORD_SET_SPAWN_SHAPE_KIND = 0x16,       // SpawnShapeKind
    WORD_SET_SPAWN_DIRECTION_MODE = 0x17,   // SpawnDirectionMode
    WORD_SET_ANCHOR_MOTION_MODE = 0x19,     // AnchorMotionMode
    WORD_SET_LIGHT_KIND = 0x1A,             // LightKind
    WORD_SET_HIT_KIND = 0x1C,               // HitKind
    WORD_SET_ATTACK_KIND = 0x1F,            // AttackKind bits
    WORD_SET_COLLIDER_PART_MODE = 0x21,     // Collider::partMode
    WORD_SET_SNEAK_MODE = 0x23,             // PLAYER_CONTEXT_MODE_SNEAK or _SNEAK_REVERSED
    WORD_SET_CAMERA_CLASS = 0x24,           // SetColliderCameraClass
    WORD_SET_AGENT_STATE = 0x25,            // AgentState
    WORD_SET_EXPLOSIVE_CONTACT_MODE = 0x27, // ExplosiveContactMode
    WORD_SET_EXPLOSIVE_POSE_MODE = 0x28,    // ExplosivePoseMode
    WORD_SET_ALARM_STATE = 0x29,            // AlarmState
    WORD_SET_SECURITY_ALARM_MODE = 0x2B,    // SecurityDevice::alarmMode
    WORD_SET_SECURITY_DEVICE_STATE = 0x2C,  // SecurityDeviceState
    WORD_SET_LASER_SENSING = 0x2D,          // Laser::sensesPlayer
    WORD_SET_SEARCHLIGHT_ZAP_STEP = 0x2E,   // SearchlightZapStep
    WORD_SET_FRAME_RANGE_MODE = 0x2F,       // FrameRange::mode
    WORD_SET_DART_STATE = 0x31,             // DartState
    WORD_SET_DEBRIS_STATE = 0x32,           // DebrisState
    WORD_SET_CHEST_HUNT_VARIANT = 0x33,     // ChestHuntManager::entryVariant
    WORD_SET_SPAWNER_MODE = 0x34,           // SpawnerMode
    WORD_SET_PARTICLE_MOTION_MODE = 0x35,   // SpawnParticleParams::motionMode
    WORD_SET_PARTICLE_SPRITE_KIND = 0x36,   // SpawnParticleParams::spriteKind
    WORD_SET_TURN_DIRECTION = 0x37,         // EffectSpawnerRecord::fixedTurnDirection
    WORD_SET_POOL_HEADING = 0x39,           // ObjectPool::heading
    WORD_SET_RAT_STATE = 0x3A,              // RatState
    WORD_SET_BEE_MODE = 0x3B,               // BeeMode
    WORD_SET_BEE_STATE = 0x3C,              // BeeState
    WORD_SET_POOL_ENTRY_HOLD = 0x3E,        // ObjectPool::holdsEntry
    WORD_SET_EXIT_FLAG_SOURCE = 0x3F,       // LevelExit::flagSource
    WORD_SET_COLOR_PRESET = 0x40,           // GetColorPreset, SetColorPreset
    WORD_SET_MASKED_RADIUS_KIND = 0x42,     // MaskedRadiusKind
    WORD_SET_EVENT_FLAGS = 0x43,            // the melee, cane, dive, jump attack, projectile and dive landing event flags
    WORD_SET_CURVE_OPEN_ENDS = 0x44,        // TargetCurve::openEnds
    WORD_SET_CAMERA_ZONE_AXIS_MODE = 0x45,  // CameraZone::axisMode
    WORD_SET_POOL_AIM_MODE = 0x46,          // ObjectPoolAimMode
    WORD_SET_STEP_SEQUENCE_STATE = 0x47,    // StepSequence::state
    WORD_SET_PICKUP_STATE = 0x49,           // PickupState
    WORD_SET_ENTRY_PICK_MODE = 0x4A,        // EntryPickMode
    WORD_SET_ATTACK_FOLLOWER_MODE = 0x4B,   // CarmelitaAttackPattern::followerMode
    WORD_SET_ANIMATION_START_MODE = 0x4C,   // AnimationStart::mode
    WORD_SET_PATROL_RETURN_MODE = 0x4E,     // AgentPatrolReturnMode
    WORD_SET_HOVER_BLASTER_STATE = 0x4F,    // HoverBlasterState
    WORD_SET_TURRET_VAN_MODE = 0x50,        // TurretVan::walkerMode
    WORD_SET_CAMERA_TARGET_MODE = 0x51,     // the modes of the camera's target controller stack (Turret::cameraMode)
    WORD_SET_PATH_DIRECTION = 0x52,         // the way along a path: Climbable::climbFlip, PathMoveMode
    WORD_SET_PATH_FOLLOWER_MODE = 0x57,     // PathFollower::mode
    WORD_SET_PATH_FOLLOWER_KIND = 0x58,     // PathFollower::kind
    WORD_SET_ZONE_MODE = 0x5B,              // ZoneMode
    WORD_SET_SCREEN_FLASH_MODE = 0x5C,      // ScreenFlash::mode
    WORD_SET_CLOCKWERK_BOSS_MODE = 0x5E,    // ClockwerkBossMode
    WORD_SET_CLOCKWERK_HEAD_STATE = 0x5F,   // ClockwerkHeadState
    WORD_SET_GROUP_ACTIVITY_MODE = 0x64,    // GetGroupActivityMode, SetGroupActivityMode
    WORD_SET_FLASHLIGHT_SIGHT_FLAGS = 0x65, // FlashlightSightFlag bits
    WORD_SET_HIT_PHASE = 0x66,              // HitPhase (the switched collider's getHitPhase)
    WORD_SET_HACKING_AVATAR_STATE = 0x67,   // HackingAvatar::state
    WORD_SET_LEVEL_EXIT_STATE = 0x68        // LevelExitState
};

// The shared shape of every script function below: the result starts as what
// StoreScriptArgumentsVa gives back after reading the arguments, then the function does its work
// (one that gives nothing back tags the result SCRIPT_TAG_NOTHING) and returns the result.

// The kinds a property's arguments are read as (StoreScriptArgumentsVa's third argument): one word per
// argument, copied from the file's constants into the frame as one block.
struct Kinds2 { s32 k[2]; };
struct Kinds3 { s32 k[3]; };
struct Kinds4 { s32 k[4]; };
struct Kinds5 { s32 k[5]; };
struct Kinds6 { s32 k[6]; };
// A signature stored one word longer than the arguments it is read for (its 0 is padding).
struct PaddedKinds3 { Kinds3 kinds; s32 padding; };
struct PaddedKinds5 { Kinds5 kinds; s32 padding; };

// The file's constants: the argument signatures its functions copy, in the order they are used.
extern const Kinds2 g_createScriptObjectCopyArgKinds = { { ARG_OBJECT, ARG_OBJECT } };
extern const Kinds2 g_setScriptExtraObjectPropertyBoolArgKinds = { { ARG_PROPERTY_ID, ARG_BOOL } };
extern const Kinds2 g_setScriptExtraObjectPropertyIntArgKinds = { { ARG_PROPERTY_ID, ARG_INT } };
extern const Kinds2 g_setScriptExtraObjectPropertyFloatArgKinds = { { ARG_PROPERTY_ID, ARG_FLOAT } };
extern const Kinds2 g_setScriptExtraObjectPropertyQuadraticArgKinds = { { ARG_PROPERTY_ID, ARG_QUADRATIC } };
extern const Kinds2 g_setScriptExtraObjectPropertyPairArgKinds = { { ARG_PROPERTY_ID, ARG_PAIR } };
extern const Kinds2 g_setScriptExtraObjectPropertyWordArgKinds = { { ARG_PROPERTY_ID, ARG_ID } };
extern const Kinds2 g_setScriptExtraObjectPropertyVectorArgKinds = { { ARG_PROPERTY_ID, ARG_VECTOR } };
extern const PaddedKinds3 g_setScriptValueAttachmentArgKinds = { { { ARG_FLOAT, ARG_FLOAT, ARG_WORD } }, 0 };
extern const Kinds2 g_setScriptElementsScrollScaleArgKinds = { { ARG_FLOAT, ARG_FLOAT } };
extern const PaddedKinds5 g_startScriptSoundWithParamsArgKinds = { { { ARG_SOUND_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_PAIR } }, 0 };
extern const Kinds4 g_setScriptTransformObjectKeyedValueArgKinds = { { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID } };
extern const Kinds4 g_createScriptAnimationPlayerArgKinds = { { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT, ARG_WORD } };
extern const PaddedKinds5 g_findOrCreateScriptSeekedAnimationPlayerArgKinds = { { { ARG_OBJECT, ARG_WORD, ARG_FLOAT, ARG_FLOAT, ARG_WORD } }, 0 };
extern const PaddedKinds3 g_seekScriptAnimationPlayerArgKinds = { { { ARG_WORD, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const Kinds2 g_releaseScriptPlayerAttachmentArgKinds = { { ARG_ID, ARG_WORD } };
extern const Kinds6 g_addScriptSpawnRangeEntryArgKinds = { { ARG_ID, ARG_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT } };
extern const Kinds6 g_sendScriptHoldingMemberTwoVectorMessageArgKinds = { { ARG_WORD, ARG_OBJECT, ARG_VECTOR, ARG_VECTOR, ARG_FLOAT, ARG_FLOAT } };
extern const PaddedKinds3 g_createScriptStateWalkerArgKinds = { { { ARG_OBJECT, ARG_ID, ARG_WORD } }, 0 };
extern const PaddedKinds3 g_scatterScriptRandomCoinsArgKinds = { { { ARG_INT, ARG_INT, ARG_VECTOR } }, 0 };
extern const Kinds2 g_setScriptIopChannel2SettingArgKinds = { { ARG_WORD, ARG_INT } };
extern const PaddedKinds3 g_setScriptEntrySlotValueArgKinds = { { { ARG_LEVEL, ARG_ID, ARG_INT } }, 0 };
extern const Kinds2 g_getScriptEntrySlotValueArgKinds = { { ARG_LEVEL, ARG_ID } };
extern const Kinds2 g_showScriptPauseMenuPageWithArgKinds = { { ARG_WORD, ARG_OBJECT } };
extern const Kinds2 g_setScriptMusicParamArgKinds = { { ARG_INT, ARG_INT } };
extern const Kinds2 g_readBackScriptMusicParamArgKinds = { { ARG_INT, ARG_BOOL } };
extern const PaddedKinds3 g_setScriptCameraControllerSettingsArgKinds = { { { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const PaddedKinds3 g_testScriptSphereInCameraViewArgKinds = { { { ARG_VECTOR, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const Kinds2 g_setScriptAgentStateClipIdArgKinds = { { ARG_WORD, ARG_ID } };
extern const Kinds4 g_addScriptAgentClipGroupArgKinds = { { ARG_ID, ARG_ID, ARG_ID, ARG_ID } };
extern const PaddedKinds3 g_setScriptAimBlendGridVectorArgKinds = { { { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT } }, 0 };
extern const Kinds4 g_addScriptObjectPoolEntryArgKinds = { { ARG_ID, ARG_INT, ARG_BOOL, ARG_BOOL } };
extern const Kinds2 g_setScriptObjectPoolEntryCountArgKinds = { { ARG_ID, ARG_INT } };
extern const Kinds4 g_addScriptWobbleOctaveArgKinds = { { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT } };
extern const PaddedKinds5 g_addScriptPathFollowerActiveEntryArgKinds = { { { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT, ARG_OBJECT, ARG_OBJECT } }, 0 };
extern const Kinds2 g_setScriptRoboFalconPathArgKinds = { { ARG_OBJECT, ARG_FLOAT } };
extern const Kinds2 g_addScriptQueueWaitEntryArgKinds = { { ARG_ID, ARG_FLOAT } };
extern const Kinds4 g_addScriptQueueJumpEntryArgKinds = { { ARG_ID, ARG_WORD, ARG_WORD, ARG_BOOL } };
extern const PaddedKinds3 g_addScriptQueueWalkToNodeEntryArgKinds = { { { ARG_ID, ARG_FLOAT, ARG_BOOL } }, 0 };
extern const PaddedKinds3 g_addScriptQueueMoveEntryArgKinds = { { { ARG_ID, ARG_WORD, ARG_BOOL } }, 0 };
extern const Kinds2 g_addScriptQueuePlayAnimationEntryArgKinds = { { ARG_ID, ARG_BOOL } };
extern const Kinds2 g_addScriptMzRubyBossSyncedPlayerArgKinds = { { ARG_OBJECT, ARG_INT } };
extern const PaddedKinds3 g_appendScriptMzRubyTimelineNoteArgKinds = { { { ARG_INT, ARG_FLOAT, ARG_WORD } }, 0 };
extern const PaddedKinds3 g_appendScriptMzRubyTimelineScriptEventArgKinds = { { { ARG_INT, ARG_FLOAT, ARG_ID } }, 0 };
extern const Kinds2 g_appendScriptMzRubyTimelineResponseStartArgKinds = { { ARG_INT, ARG_FLOAT } };
extern const PaddedKinds3 g_setScriptPandaKingBossValuesArgKinds = { { { ARG_OBJECT, ARG_OBJECT, ARG_OBJECT } }, 0 };
extern const Kinds2 g_takeScriptDecoyHitArgKinds = { { ARG_OBJECT, ARG_BOOL } };

// The file's data: the property descriptors, filled at startup by FillObjectPropertyTable.
PropertyDescriptor g_objectPropertyDescriptors[1179];

// Script function: whether the object is of the given kind (class or one of its parents), as a
// bool.
ScriptValue TestScriptObjectOfKind(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 kind;
    kinds = ARG_CLASS_KIND;
    result = StoreScriptArgumentsVa(1, args, &kinds, &kind);
    SetScriptValueBool(&result, IsObjectOfKind(obj, kind));
    return result;
}

// Script function: puts the object's key on its owner's list (QueueObjectRemovalAtStart).
ScriptValue QueueScriptObjectRemovalAtStart(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    QueueObjectRemovalAtStart(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: calls the object's class method 3 (taking it out of play).
ScriptValue RemoveScriptObjectFromParentList(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->desc->removeFromParent(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: calls the object's class method 2 (putting it into play).
ScriptValue AddScriptObjectToParentList(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->desc->addToParent(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: makes a copy of the object in the given world under the given parent, and
// gives the new object back as a pointer value.
ScriptValue CreateScriptObjectCopy(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    World* world;
    PlacedObject* parent;
    kinds = g_createScriptObjectCopyArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &world, &parent);
    SetScriptValueObject(&result, CreateObjectCopy(obj, world, parent));
    return result;
}

// Script function: calls the object's class reparent method to move it under the given parent.
ScriptValue ReparentScriptObject(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    BaseObject* parent;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &parent);
    obj->desc->reparent(obj, parent);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: whether the object is the given object or lies under it, as a bool.
ScriptValue TestScriptObjectDescendantOf(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    BaseObject* ancestor;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &ancestor);
    SetScriptValueBool(&result, IsObjectDescendantOf(obj, ancestor));
    return result;
}

// Script function: whether the object's id (or its alias id) is the given id, as a bool.
ScriptValue TestScriptObjectIdMatch(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 id;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &id);
    SetScriptValueBool(&result, MatchesObjectId(obj, id));
    return result;
}

// Script function: sets the extra property (id, bool) on the object.
ScriptValue SetScriptExtraObjectPropertyBool(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 property;
    s32 value;
    kinds = g_setScriptExtraObjectPropertyBoolArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &value);
    SetExtraObjectPropertyBool(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the extra property (id, int) on the object.
ScriptValue SetScriptExtraObjectPropertyInt(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 property;
    s32 value;
    kinds = g_setScriptExtraObjectPropertyIntArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &value);
    SetExtraObjectPropertyInt(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the extra property (id, float) on the object.
ScriptValue SetScriptExtraObjectPropertyFloat(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 property;
    f32 value;
    kinds = g_setScriptExtraObjectPropertyFloatArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &value);
    SetExtraObjectPropertyFloat(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads an index and a quadratic from the arguments and stores the quadratic as that
// extra property of the object (SetExtraObjectPropertyQuadratic); gives back the void script value.
ScriptValue SetScriptExtraObjectPropertyQuadratic(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    Quad16 vec;
    s32 property;
    kinds = g_setScriptExtraObjectPropertyQuadraticArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &vec);
    SetExtraObjectPropertyQuadratic(obj, property, &vec);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads an index and a vector from the arguments and stores its pair payload as that
// extra property of the object (SetExtraObjectPropertyPair); gives back the void script value.
ScriptValue SetScriptExtraObjectPropertyPair(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    Quad16 vec;
    s32 property;
    kinds = g_setScriptExtraObjectPropertyPairArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &vec);
    SetExtraObjectPropertyPair(obj, property, &vec);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the extra property (id, word) on the object, stored as an int.
ScriptValue SetScriptExtraObjectPropertyWord(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 property;
    s32 value;
    kinds = g_setScriptExtraObjectPropertyWordArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &value);
    SetExtraObjectPropertyWord(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads an index and a vector from the arguments and stores it as that extra
// property of the object (SetExtraObjectPropertyVector); gives back the void script value.
ScriptValue SetScriptExtraObjectPropertyVector(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    Quad16 vec;
    s32 property;
    kinds = g_setScriptExtraObjectPropertyVectorArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &property, &vec);
    SetExtraObjectPropertyVector(obj, property, &vec);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the value of each of the placed object's part records to -1.
ScriptValue ClearScriptObjectRecordValues(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearObjectRecordValues(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: clears the hold flag of the object's aim attachment.
ScriptValue ClearScriptAimHold(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearAimHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the hold flag of the object's aim attachment.
ScriptValue SetScriptAimHold(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetAimHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads a mode, two floats (x, y) and passes them to SetValueAttachment, which
// creates the object's own value attachment on first use and stores mode, x and y in it.
ScriptValue SetScriptValueAttachment(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    f32 tiltScale;
    f32 sampleTime;
    s32 mode;
    kinds = g_setScriptValueAttachmentArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &tiltScale, &sampleTime, &mode);
    SetValueAttachment(obj, mode, tiltScale, sampleTime);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the scroll scale (x, y) of the object's scrolling elements (those of kind
// 6).
ScriptValue SetScriptElementsScrollScale(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    f32 x;
    f32 y;
    kinds = g_setScriptElementsScrollScaleArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &x, &y);
    SetElementsScrollScale(obj, x, y);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the crossfade ratio of the object's crossfade elements and, recursively,
// of its children's.
ScriptValue SetScriptCrossfadeRatioDeep(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 ratio;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &ratio);
    SetCrossfadeRatioDeep(obj, ratio);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: starts a sound on the object from a sound id, three floats (outer range, inner
// range, base volume) and a vector (StartSoundWithParams), replacing the sound it was playing.
ScriptValue StartScriptSoundWithParams(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds5 kinds;
    ValueRange pair;
    s32 soundId;
    f32 outerRange, innerRange, baseVolume;
    kinds = g_startScriptSoundWithParamsArgKinds.kinds;
    result = StoreScriptArgumentsVa(5, args, &kinds, &soundId, &outerRange, &innerRange, &baseVolume, &pair);
    StartSoundWithParams(obj, soundId, &pair, outerRange, innerRange, baseVolume);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: stops the sound the object is playing, if any.
ScriptValue StopScriptPlayingSound(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopPlayingSound(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: fades the placed object in over the given time in seconds.
ScriptValue FadeInScriptPlacedObject(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 time;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &time);
    FadeInPlacedObject(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: fades the placed object out over the given time in seconds (at once when it is
// 0).
ScriptValue FadeOutScriptPlacedObject(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 time;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &time);
    FadeOutPlacedObject(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: finds the state walker of the object (with the given owner id, or any for -1)
// and gives it back as a pointer value.
ScriptValue FindScriptObjectHandle(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 ownerId;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &ownerId);
    SetScriptValueObject(&result, FindObjectHandle(obj, ownerId));
    return result;
}

// Script function: finds the animation player of the object (for the given animation id, or any
// for -1) and gives it back as a pointer value.
ScriptValue FindScriptObjectAnimationPlayer(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 key;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &key);
    SetScriptValueObject(&result, FindObjectAnimationPlayer(obj, key));
    return result;
}

// Script function: looks from the object up through its parents for a position or orientation
// attachment that is a track pose source and gives back its animation player.
ScriptValue FindScriptTrackPlayer(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueObject(&result, FindTrackPlayer(obj));
    return result;
}

// Script function: calls the placed object's class copyFrameFrom method to copy the frame of the
// other placed object.
ScriptValue CopyScriptPlacedObjectFrame(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    PlacedObject* other;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &other);
    obj->descriptor()->copyFrameFrom(obj, other);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the two objects the placed object follows (its position follower and its
// rotation follower).
ScriptValue SetScriptFollowObjects(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    PlacedObject* positionFollower;
    PlacedObject* rotationFollower;
    kinds = g_createScriptObjectCopyArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &positionFollower, &rotationFollower);
    SetFollowObjects(obj, positionFollower, rotationFollower);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the collider's ledge class (SetColliderLedgeClass) to the given value.
ScriptValue SetScriptColliderLedgeClass(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 value;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &value);
    SetColliderLedgeClass(obj, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: whether the point lies inside the collider (IsPointInsideCollider).
ScriptValue TestScriptPointInsideCollider(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Vec4 point;
    s32 kinds;
    kinds = ARG_VECTOR;
    result = StoreScriptArgumentsVa(1, args, &kinds, &point);
    SetScriptValueBool(&result, IsPointInsideCollider(obj, &point));
    return result;
}

// Script call: reads four integers (a flag, two keys and a value) and upserts that entry in the
// transform object's keyed table (SetTransformObjectKeyedValue).
ScriptValue SetScriptTransformObjectKeyedValue(TransformObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &flag, &id, &key, &state);
    SetTransformObjectKeyedValue(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: places the player, or only the camera when there is none, at the arrival point
// (PlaceAtArrivalPoint).
ScriptValue PlaceScriptAtArrivalPoint(TransformSet* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PlaceAtArrivalPoint(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: starts the finish of the object's sub group (StartLevelExitFinish).
ScriptValue StartScriptLevelExitFinish(LevelExit* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StartLevelExitFinish(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: creates an animation player for an owner object from two floats and a flags word
// (CreateAnimationPlayerReturned) and gives the player back as the script's result.
ScriptValue CreateScriptAnimationPlayer(Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    BaseObject* owner;
    f32 startTime;
    f32 speed;
    s32 flags;
    kinds = g_createScriptAnimationPlayerArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &owner, &startTime, &speed, &flags);
    SetScriptValueObject(&result, CreateAnimationPlayerReturned(obj, owner, startTime, speed, flags));
    return result;
}

// Script call: finds the animation player of a key object or creates one, seeks it with the two
// floats given, and gives the player back as the script's result.
ScriptValue FindOrCreateScriptSeekedAnimationPlayer(Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds5 kinds;
    BaseObject* key;
    s32 mode;
    f32 time;
    f32 speed;
    s32 flags;
    kinds = g_findOrCreateScriptSeekedAnimationPlayerArgKinds.kinds;
    result = StoreScriptArgumentsVa(5, args, &kinds, &key, &mode, &time, &speed, &flags);
    SetScriptValueObject(&result, FindOrCreateSeekedAnimationPlayer(obj, key, mode, flags, time, speed));
    return result;
}

// Script function: gives the time of the animation's marker with the given key as a float (0 if
// it has none).
ScriptValue GetScriptAnimationMarkerTime(Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 key;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &key);
    SetScriptValueFloat(&result, GetAnimationMarkerTime(obj, key));
    return result;
}

// Script call: moves an animation player's time by a mode, a time and a speed
// (SeekAnimationPlayer): mode 0 is absolute, 1 relative to the current time, 2 and 3 relative to
// the animation's length.
ScriptValue SeekScriptAnimationPlayer(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 mode;
    f32 time;
    f32 speed;
    kinds = g_seekScriptAnimationPlayerArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &mode, &time, &speed);
    SeekAnimationPlayer(obj, mode, time, speed);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: stops the animation player (StopAnimationPlayer).
ScriptValue StopScriptAnimationPlayer(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopAnimationPlayer(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: applies every pose source on the animation player's list, with the given flag.
ScriptValue ApplyScriptListedPoseSources(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 flag;
    kinds = ARG_INT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &flag);
    ApplyListedPoseSources(obj, flag);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: finds the animation player's attachment of the given owner and releases it in
// the given way.
ScriptValue ReleaseScriptPlayerAttachment(void* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 owner;
    s32 how;
    kinds = g_releaseScriptPlayerAttachmentArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &owner, &how);
    ReleasePlayerAttachment(obj, owner, how);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: forgets the liquid volume's return points (ClearLiquidVolumeTrackedNodes).
ScriptValue ClearScriptLiquidVolumeTrackedNodes(LiquidVolume* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearLiquidVolumeTrackedNodes(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: calls the masked collider's class handleActivation method.
ScriptValue HandleScriptMaskedColliderActivation(MaskedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->descriptor()->handleActivation(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads four integers and sets that walker target of the switch's zone record
// (SetSwitchWalkerTarget).
ScriptValue SetScriptSwitchWalkerTarget(Switch* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &flag, &id, &key, &state);
    SetSwitchWalkerTarget(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads four integers and sets that walker target of the trigger volume's zone record
// (SetTriggerVolumeWalkerTarget).
ScriptValue SetScriptTriggerVolumeWalkerTarget(TriggerVolume* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &flag, &id, &key, &state);
    SetTriggerVolumeWalkerTarget(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: makes the switched collider the active one unless it already is.
ScriptValue ActivateScriptSwitchedColliderUnlessActive(SwitchedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ActivateSwitchedColliderUnlessActive(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: asks the switched collider's class (its isImmuneToHit method) whether the
// given request is blocked, and gives the answer as a bool.
ScriptValue TestScriptImmuneToHit(SwitchedCollider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 request;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &request);
    SetScriptValueBool(&result, obj->descriptor()->isImmuneToHit(obj, request));
    return result;
}

// Script function: sets the alarm's state from a message (AlarmMessage): 0 sounds it, 1 silences
// it (idle), 2 disables it; others are ignored.
ScriptValue SetScriptAlarmStateFromMessage(Alarm* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 message;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &message);
    SetAlarmStateFromMessage(obj, message);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads four integers and upserts them as an entry of the alarm's walker targets, at
// most 8 (AddAlarmWalkerTarget).
ScriptValue AddScriptAlarmWalkerTarget(Alarm* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &flag, &id, &key, &state);
    AddAlarmWalkerTarget(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the security device's alarm mode (0 idle, 1 alarm) and arms it, through
// its class's setAlarmMode method when the class has it.
ScriptValue SetScriptSecurityDeviceAlarmMode(SecurityDevice* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 mode;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &mode);
    void (*setAlarmMode)(SecurityDevice*, s32) = obj->descriptor()->setAlarmMode;
    if (setAlarmMode != NULL) {
        setAlarmMode(obj, mode);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: shuts the security device down through its class's shutDown method, when the
// class has it.
ScriptValue ShutDownScriptSecurityDevice(SecurityDevice* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    void (*shutDown)(SecurityDevice*) = obj->descriptor()->shutDown;
    if (shutDown != NULL) {
        shutDown(obj);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the laser's fade rate so a fade in takes the given time in seconds.
ScriptValue SetScriptLaserFadeInTime(Laser* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 time;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &time);
    SetLaserFadeInTime(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the laser's fade rate so a fade out takes the given time in seconds.
ScriptValue SetScriptLaserFadeOutTime(Laser* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 time;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &time);
    SetLaserFadeOutTime(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: holds the effect spawner (it spawns nothing) for the given time in seconds from now.
ScriptValue HoldScriptEffectSpawnerFor(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 time;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &time);
    HoldEffectSpawnerFor(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: stops the effect spawner until it is resumed (StopEffectSpawner).
ScriptValue StopScriptEffectSpawner(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopEffectSpawner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: resumes the effect spawner, ending any hold (ResumeEffectSpawner).
ScriptValue ResumeScriptEffectSpawner(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResumeEffectSpawner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads two integers and four floats and adds them as a range entry to the effect
// spawner's own spawn record (AddSpawnRangeEntry).
ScriptValue AddScriptSpawnRangeEntry(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    s32 fromId, toId;
    f32 radiusStart, widthStart, radiusEnd, widthEnd;
    kinds = g_addScriptSpawnRangeEntryArgKinds;
    result = StoreScriptArgumentsVa(6, args, &kinds, &fromId, &toId, &radiusStart, &widthStart, &radiusEnd, &widthEnd);
    AddSpawnRangeEntry(obj, fromId, toId, radiusStart, widthStart, radiusEnd, widthEnd);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads two integers and four floats and adds them as a range entry to the record
// member's spawn record (AddRecordMemberRangeEntry); same arguments as AddScriptSpawnRangeEntry.
ScriptValue AddScriptRecordMemberRangeEntry(RecordMember* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    s32 fromId, toId;
    f32 radiusStart, widthStart, radiusEnd, widthEnd;
    kinds = g_addScriptSpawnRangeEntryArgKinds;
    result = StoreScriptArgumentsVa(6, args, &kinds, &fromId, &toId, &radiusStart, &widthStart, &radiusEnd, &widthEnd);
    AddRecordMemberRangeEntry(obj, fromId, toId, radiusStart, widthStart, radiusEnd, widthEnd);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sends an empty (cleared 0x50 byte) message to the object through its class's
// receiveMessage method; used for a HoldingMember object.
ScriptValue SendScriptHoldingMemberEmptyMessage(HoldingMember* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SendEmptyMessage(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads two integers, two vectors and two floats and sends them as a two-vector
// message to the member object (SendTwoVectorMessage); the same arguments as SendScriptMemberGroupTwoVectorMessage.
ScriptValue SendScriptHoldingMemberTwoVectorMessage(HoldingMember* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    Quad16 firstVector;
    Quad16 secondVector;
    s32 kind;
    PlacedObject* owner;
    f32 scale;
    f32 radius;

    kinds = g_sendScriptHoldingMemberTwoVectorMessageArgKinds;
    result = StoreScriptArgumentsVa(6, args, &kinds, &kind, &owner, &firstVector, &secondVector, &scale, &radius);
    SendTwoVectorMessage(obj, kind, owner, &firstVector, &secondVector, scale, radius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sends an empty (cleared 0x50 byte) message to the object through its class's
// receiveMessage method; used for a CLASS_GROUP_MEMBERS object.
ScriptValue SendScriptMemberGroupEmptyMessage(MemberGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SendEmptyMessage(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads two integers, two vectors and two floats and sends them as a two-vector
// message to the member group (SendTwoVectorMessage); the same arguments as SendScriptHoldingMemberTwoVectorMessage.
ScriptValue SendScriptMemberGroupTwoVectorMessage(MemberGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds6 kinds;
    Quad16 firstVector;
    Quad16 secondVector;
    s32 kind;
    PlacedObject* owner;
    f32 scale;
    f32 radius;

    kinds = g_sendScriptHoldingMemberTwoVectorMessageArgKinds;
    result = StoreScriptArgumentsVa(6, args, &kinds, &kind, &owner, &firstVector, &secondVector, &scale, &radius);
    SendTwoVectorMessage(obj, kind, owner, &firstVector, &secondVector, scale, radius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: creates a state walker on a state graph from an object, a start entry id and a
// player flags word (CreateStateWalker) and gives the walker back as the script's result.
ScriptValue CreateScriptStateWalker(StateGraph* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    void* object;
    s32 startKey;
    s32 playerFlags;
    kinds = g_createScriptStateWalkerArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &object, &startKey, &playerFlags);
    SetScriptValueObject(&result, CreateStateWalker(obj, object, startKey, playerFlags));
    return result;
}

// Script function: destroys the state walker, stopping its animation player and taking it off its
// lists.
ScriptValue DestroyScriptStateWalker(StateWalker* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DestroyStateWalker(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: scatters a random number of objects (between the two integers) around a point
// given as a vector (ScatterRandomCoins).
ScriptValue ScatterScriptRandomCoins(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Quad4 point;
    s32 fewest;
    s32 most;
    kinds = g_scatterScriptRandomCoinsArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &fewest, &most, &point);
    ScatterRandomCoins(obj, fewest, most, &point);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the IOP channel 2 setting (index, value) as the world's only one.
ScriptValue SetScriptIopChannel2Setting(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 value;
    kinds = g_setScriptIopChannel2SettingArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &value);
    SetIopChannel2Setting(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds an IOP channel 2 setting (index, value) to the world's list, which holds
// up to four.
ScriptValue PushScriptIopChannel2Setting(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 value;
    kinds = g_setScriptIopChannel2SettingArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &value);
    PushIopChannel2Setting(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: removes the last IOP channel 2 setting of the world's list and applies the one
// before it (nothing when only one is left).
ScriptValue PopScriptIopChannel2Setting(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PopIopChannel2Setting(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: whether the given level has been visited (bit 0x1 of its save word), as a bool.
ScriptValue IsScriptLevelVisited(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsLevelVisited(obj, level));
    return result;
}

// Script function: whether the given level's vault key has been found (bit 0x2 of its save word,
// all its clue bottles collected [inference]), as a bool.
ScriptValue IsScriptKeyFound(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsKeyFound(obj, level));
    return result;
}

// Script function: whether the given level's vault has been opened (bit 0x4 of its save word), as a
// bool.
ScriptValue IsScriptVaultOpened(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsVaultOpened(obj, level));
    return result;
}

// Script function: whether the given level's Master Thief Sprint has been beaten (bit 0x8 of its
// save word), as a bool.
ScriptValue IsScriptSprintBeaten(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsSprintBeaten(obj, level));
    return result;
}

// Script function: whether the entry has a one-bit requirement (its flag 2) and the current entry
// has bit 1 set, as a bool.
ScriptValue IsScriptKeyUnlocked(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsKeyUnlocked(obj, level));
    return result;
}

// Script function: whether the entry has a two-bit requirement (its flag 4) and the current entry
// has all of its two low bits set, as a bool.
ScriptValue IsScriptVaultUnlocked(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsVaultUnlocked(obj, level));
    return result;
}

// Script function: whether the entry has a three-bit requirement (its flag 8) and the current
// entry has all of its three low bits set, as a bool.
ScriptValue IsScriptSprintUnlocked(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_LEVEL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueBool(&result, IsSprintUnlocked(obj, level));
    return result;
}

// Script call: sets a value in one of the four slots of a level entry's slot table, keyed by the
// middle argument (SetEntrySlotValue).
ScriptValue SetScriptEntrySlotValue(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 entry;
    s32 key;
    s32 value;
    kinds = g_setScriptEntrySlotValueArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &entry, &key, &value);
    SetEntrySlotValue(obj, entry, key, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: gives the value of the slot with the given key in a level entry's four slots
// (0 if none).
ScriptValue GetScriptEntrySlotValue(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 entry;
    s32 key;
    kinds = g_getScriptEntrySlotValueArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &entry, &key);
    SetScriptValueInt(&result, GetEntrySlotValue(obj, entry, key));
    return result;
}

// Script function: whether an episode has been visited (IsEpisodeVisited), as a bool.
ScriptValue IsScriptEpisodeVisited(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 episode;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &episode);
    SetScriptValueBool(&result, IsEpisodeVisited(obj, episode));
    return result;
}

// Script function: whether an episode's boss is beaten (IsBossBeaten), as a bool.
ScriptValue IsScriptBossBeaten(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 episode;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &episode);
    SetScriptValueBool(&result, IsBossBeaten(obj, episode));
    return result;
}

// Script function: gives the save data's completion percentage as an int.
ScriptValue RecomputeScriptSaveCompletion(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueInt(&result, RecomputeSaveCompletion(obj));
    return result;
}

// Script function: pops the element stack when a step sequence is active and in mode 1 or 2 (and
// not in state 4).
ScriptValue PopScriptActiveSequenceElement(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PopActiveSequenceElement(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: shows the pause menu's page with the given layer page and value.
ScriptValue ShowScriptPauseMenuPageWith(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 page;
    s32 value;
    kinds = g_showScriptPauseMenuPageWithArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &page, &value);
    ShowPauseMenuPageWith(obj, page, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds one hold on the letterbox screen element, which is shown by the first
// hold.
ScriptValue ShowScriptLetterbox(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ShowLetterbox(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: removes one hold on the letterbox screen element, which is hidden when none is
// left.
ScriptValue HideScriptLetterbox(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    HideLetterbox(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: pushes a sound level and gives back its handle as an int.
ScriptValue PushScriptSoundLevel(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 level;
    kinds = ARG_INT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &level);
    SetScriptValueInt(&result, (s32)PushSoundLevelBuiltin(obj, level));
    return result;
}

// Script function: removes the sound level whose handle PushScriptSoundLevel gave, and recomputes
// the level.
ScriptValue RemoveScriptSoundLevel(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    SoundLevelEntry* handle; // the handle PushScriptSoundLevel gave the script as an integer
    kinds = ARG_INT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &handle);
    RemoveSoundLevelBuiltin(obj, handle);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets a parameter of the level music (index, value).
ScriptValue SetScriptMusicParam(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 value;
    kinds = g_setScriptMusicParamArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &value);
    SetMusicParamBuiltin(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: gives the level music's parameter with the given index, as last set or read,
// as an int.
ScriptValue GetScriptMusicParam(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 index;
    kinds = ARG_INT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &index);
    SetScriptValueInt(&result, GetMusicParamBuiltin(obj, index));
    return result;
}

// Script function: reads a parameter of the level music back from the IOP (index, and a word it
// passes on unused).
ScriptValue ReadBackScriptMusicParam(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 value;
    kinds = g_readBackScriptMusicParamArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &value);
    ReadBackMusicParamBuiltin(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds one hold on the pad select flag (flag 2), which is set by the first hold.
ScriptValue AcquireScriptPadSelectFlag(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AcquirePadSelectFlag(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: removes one hold on the pad select flag (flag 2), which is cleared when none
// is left.
ScriptValue ReleaseScriptPadSelectFlag(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ReleasePadSelectFlag(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: takes vault reward bit number n out of what Sly can use in this world.
ScriptValue DisallowScriptVaultRewardBit(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 bit;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &bit);
    DisallowWorldVaultRewardBit(obj, bit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: makes vault reward bit number n usable again in this world.
ScriptValue AllowScriptVaultRewardBit(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 bit;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &bit);
    AllowWorldVaultRewardBit(obj, bit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: pushes a value on the camera's control stack.
ScriptValue PushScriptCameraStackValue(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 value;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &value);
    PushCameraStackValue(obj, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: pops the camera's control stack and gives the value as an int.
ScriptValue PopScriptCameraStackValue(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueInt(&result, PopCameraStackValue(obj));
    return result;
}

// Script function: gives the top value of the camera's control stack as an int without popping
// it.
ScriptValue PeekScriptCameraStackValue(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueInt(&result, PeekCameraStackValue(obj));
    return result;
}

// Script call: sets the camera controller's value and two float settings, the second being a size
// override (SetCameraControllerSettings).
ScriptValue SetScriptCameraControllerSettings(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    PlacedObject* keptObject;
    f32 distanceFactor;
    f32 sizeOverride;
    kinds = g_setScriptCameraControllerSettingsArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &keptObject, &distanceFactor, &sizeOverride);
    SetCameraControllerSettings(obj, keptObject, distanceFactor, sizeOverride);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: starts a camera shake (StartCameraShake).
ScriptValue StartScriptCameraShake(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StartCameraShake(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: asks the camera to snap, with mode 0.
ScriptValue RequestScriptPlainCameraSnap(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    RequestPlainCameraSnap(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: tests a sphere (a point vector, a radius and a fade distance) against the camera's
// view planes and its draw distance, and gives back a boolean script value (IsSphereInCameraView).
ScriptValue TestScriptSphereInCameraView(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Vec4 center;
    f32 radius;
    f32 fadeDistance;
    kinds = g_testScriptSphereInCameraViewArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &center, &radius, &fadeDistance);
    SetScriptValueBool(&result, IsSphereInCameraView(obj, &center, radius, fadeDistance));
    return result;
}

// Script function: hands the camera to the camera shot (PushObjectCameraController), unless it
// already holds it.
ScriptValue PushScriptObjectCameraController(CameraShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PushObjectCameraController(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: takes the camera back from the camera shot (RemoveObjectCameraController), if
// it holds it.
ScriptValue RemoveScriptObjectCameraController(CameraShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    RemoveObjectCameraController(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: forgets the contact hazard's return points (ClearTrackedNodes).
ScriptValue ClearScriptTrackedNodes(ContactHazard* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearTrackedNodes(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: collects the clue bottle (CallCollectClueBottle).
ScriptValue CollectScriptClueBottle(ClueBottle* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    CallCollectClueBottle(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the clip id of the agent's state slot (index, id), if the index is a
// valid slot.
ScriptValue SetScriptAgentStateClipId(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 id;
    kinds = g_setScriptAgentStateClipIdArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &id);
    SetAgentStateClipId(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the agent's state slot (index, id) and looks up the clip for it (none for
// -1).
ScriptValue SetScriptAgentStateClip(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 id;
    kinds = g_setScriptAgentStateClipIdArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &id);
    SetAgentStateClip(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: gives the clip of the agent's state slot with the given index as a pointer
// value (0 for an invalid slot).
ScriptValue GetScriptAgentStateClip(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 index;
    kinds = ARG_WORD;
    result = StoreScriptArgumentsVa(1, args, &kinds, &index);
    SetScriptValueObject(&result, GetAgentStateClip(obj, index));
    return result;
}

// Script call: reads four integers and appends them as a clip group of the agent
// (AddAgentClipGroup, at most 8).
ScriptValue AddScriptAgentClipGroup(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 firstClip;
    s32 secondClip;
    s32 thirdClip;
    s32 fourthClip;
    kinds = g_addScriptAgentClipGroupArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &firstClip, &secondClip, &thirdClip, &fourthClip);
    AddAgentClipGroup(obj, firstClip, secondClip, thirdClip, fourthClip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a mesh key (key, message kind) to the agent, which holds up to four.
ScriptValue AddScriptAgentAttackPart(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 key;
    s32 messageKind;
    kinds = g_releaseScriptPlayerAttachmentArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &key, &messageKind);
    AddAgentAttackPart(obj, key, messageKind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds an extra clip (mask, id) to the agent, which holds up to four.
ScriptValue AddScriptAgentExtraClip(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 mask;
    s32 id;
    kinds = g_setScriptAgentStateClipIdArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &mask, &id);
    AddAgentHitClip(obj, mask, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: forces the agent into a state (mode, value); a mode of -1 ends the forcing.
ScriptValue ForceScriptAgentState(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 mode;
    void* value;
    kinds = g_showScriptPauseMenuPageWithArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &mode, &value);
    ForceAgentState(obj, mode, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the id of the agent's secondary clip slot (index, id), if the index is
// valid.
ScriptValue SetScriptAgentSecondaryClipId(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 id;
    kinds = g_setScriptAgentStateClipIdArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &id);
    SetAgentSecondaryClipId(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: calls the agent's class leapToPathPoint method, which launches a leap at its
// next path point.
ScriptValue LeapScriptAgentToPathPoint(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->descriptor()->leapToPathPoint(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the agent's patrol clip, stopping the animation player of the old one.
ScriptValue SetScriptAgentPatrolClip(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    void* clip;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &clip);
    SetAgentPatrolClip(obj, clip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the id of the flashlight guard's look entry (index, id).
ScriptValue SetScriptFlashlightGuardLookId(FlashlightGuard* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 id;
    kinds = g_setScriptAgentStateClipIdArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &id);
    SetFlashlightGuardLookId(obj, index, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: starts the explosive's blast delay of the given number of seconds
// (StartExplosiveCountdown).
ScriptValue StartScriptExplosiveCountdown(Explosive* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 seconds;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &seconds);
    StartExplosiveCountdown(obj, seconds);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: applies the explosive's blast (DetonateExplosive).
ScriptValue DetonateScriptExplosive(Explosive* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DetonateExplosive(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: launches the player toward a target vector on a ballistic path (LaunchPlayerOnArc);
// the two floats are the launch angle and the scale of his steering in the air.
ScriptValue LaunchScriptPlayerOnArc(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Quad4 target;
    f32 angle;
    f32 speedScale;
    kinds = g_testScriptSphereInCameraViewArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &target, &angle, &speedScale);
    LaunchPlayerOnArc(obj, &target, angle, speedScale);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: when the player is in state 3 or 7, releases it to state 2
// (DropPlayerFromHold).
ScriptValue DropScriptPlayerFromHold(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DropPlayerFromHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: does nothing with its argument; the player is not changed.
ScriptValue IgnoreScriptPlayerArgument(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 ignored;
    kinds = ARG_BOOL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &ignored);
    IgnorePlayerArgument(obj, ignored);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: binds the player to the given path object (GrabClimbable), a climbable target
// vector by the fields it reads (the class is not checked) [inference].
ScriptValue SetScriptPlayerPath(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    Climbable* path;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &path);
    GrabClimbable(obj, path);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: puts the player into state 11 when the flag is set and into state 0 when it is
// clear.
ScriptValue SetScriptPlayerScripted(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 scripted;
    kinds = ARG_BOOL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &scripted);
    SetPlayerScripted(obj, scripted);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: when the value changes, seeks the animation of every class 0x105 object to its
// start (value nonzero) or its end (value 0).
ScriptValue SetScriptStunActive(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 active;
    kinds = ARG_BOOL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &active);
    SetStunActive(obj, active);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: drops the player's explosive hat, the Mine power-up (DropPlayerExplosiveHat).
ScriptValue DropScriptPlayerExplosiveHat(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DropPlayerExplosiveHat(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: queues the other object as the player's walker activation, unless the player
// is in state 9 or the other's state walker is not at (and not heading elsewhere from) key 0x22E.
ScriptValue QueueScriptPlayerWalkerActivation(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    KeyLock* other;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &other);
    QueuePlayerWalkerActivation(obj, other);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: queues the target as the player's first activation, unless the player is in
// state 9 or the target's mode is not 0.
ScriptValue QueueScriptPlayerFirstActivation(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    Pickup* target;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &target);
    QueuePlayerFirstActivation(obj, target);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: queues the target as the player's second activation, under the same conditions
// as the first.
ScriptValue QueueScriptPlayerSecondActivation(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    Pickup* target;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &target);
    QueuePlayerSecondActivation(obj, target);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: sets the aim blend grid's blend vector from three floats (SetAimBlendGridVector).
ScriptValue SetScriptAimBlendGridVector(AimBlendGrid* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    f32 x;
    f32 y;
    f32 z;
    kinds = g_setScriptAimBlendGridVectorArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &x, &y, &z);
    SetAimBlendGridVector(obj, x, y, z);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: sets the aim blend grid's blend vector from three floats and marks that a second
// vector is present (SetAimBlendGridVectorFlagged).
ScriptValue SetScriptAimBlendGridVectorFlagged(AimBlendGrid* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    f32 x;
    f32 y;
    f32 z;
    kinds = g_setScriptAimBlendGridVectorArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &x, &y, &z);
    SetAimBlendGridVectorFlagged(obj, x, y, z);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: clears the holder's count of collected items and its flag.
ScriptValue ResetScriptCollectedItems(DartShooter* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetCollectedItems(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: hands the given object to the holder's RecordCollectedItem: the player sets
// its playerTouched flag, and a rat (CLASS_RAT) goes on its list of items.
ScriptValue CollectScriptItem(DartShooter* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    BaseObject* item;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &item);
    RecordCollectedItem(obj, item);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds an id to the explosive shot's first list, which holds up to four.
ScriptValue AddScriptShotIgnoredId(ExplosiveShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 id;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &id);
    AddShotIgnoredId(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a kind to the explosive shot's second list, which holds up to four.
ScriptValue AddScriptShotIgnoredKind(ExplosiveShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 kind;
    kinds = ARG_CLASS_KIND;
    result = StoreScriptArgumentsVa(1, args, &kinds, &kind);
    AddShotIgnoredKind(obj, kind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads four integers and upserts them as an entry of the patrol stop's table of
// walker targets (AddPatrolStopWalkerTarget).
ScriptValue AddScriptPatrolStopWalkerTarget(PatrolStop* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 flag;
    s32 id;
    s32 key;
    s32 state;
    kinds = g_setScriptTransformObjectKeyedValueArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &flag, &id, &key, &state);
    AddPatrolStopWalkerTarget(obj, flag, id, key, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: makes Carmelita the current one (SetCurrentCarmelita).
ScriptValue SetScriptCurrentCarmelita(Carmelita* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetCurrentCarmelita(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: clears the current Carmelita (ClearCurrentCarmelita).
ScriptValue ClearScriptCurrentCarmelita(Carmelita* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearCurrentCarmelita(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads an id, a count and two flag bits and adds them as an item of the object pool
// (AddObjectPoolEntry).
ScriptValue AddScriptObjectPoolEntry(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 id;
    s32 entryCount;
    s32 firstFlag;
    s32 secondFlag;
    kinds = g_addScriptObjectPoolEntryArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &id, &entryCount, &firstFlag, &secondFlag);
    AddObjectPoolEntry(obj, id, entryCount, firstFlag, secondFlag);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets flag 2 (enabled) on the pool entry with the given key.
ScriptValue EnableScriptObjectPoolEntry(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 key;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &key);
    EnableObjectPoolEntry(obj, key);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: clears flag 2 (enabled) on the pool entry with the given key.
ScriptValue DisableScriptObjectPoolEntry(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 key;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &key);
    DisableObjectPoolEntry(obj, key);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the count of the pool entry with the given key, limited to its total.
ScriptValue SetScriptObjectPoolEntryCount(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 id;
    s32 entryCount;
    kinds = g_setScriptObjectPoolEntryCountArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &id, &entryCount);
    SetObjectPoolEntryCount(obj, id, entryCount);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: has the object pool pick the next item to release (ChooseObjectPoolItem).
ScriptValue ChooseScriptObjectPoolItem(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ChooseObjectPoolItem(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: releases the pool's chosen object (LaunchChosenPoolObject), aimed at the pool's
// target when the bool argument is set, and gives back whether it was launched.
ScriptValue ReleaseScriptObjectPoolItem(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 aimAtTarget;
    kinds = ARG_BOOL;
    result = StoreScriptArgumentsVa(1, args, &kinds, &aimAtTarget);
    s32 launched = LaunchChosenPoolObject(obj, aimAtTarget);
    SetScriptValueBool(&result, launched);
    return result;
}

// Script function: clears the pool's placement record and sets its matrix to the identity.
ScriptValue ResetScriptObjectPoolLaunch(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetObjectPoolLaunch(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: resets the pool's release record to its defaults (cleared, with a scale of 1
// and a distance limit of 20000).
ScriptValue ResetScriptObjectPoolTarget(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetObjectPoolTarget(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: clears the pool's heading record.
ScriptValue ClearScriptObjectPoolHeading(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearObjectPoolHeading(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: makes the step sequence a framed caption (SEQUENCE_MODE_FRAMED_CAPTION).
ScriptValue SetScriptStepSequenceFramedCaptionMode(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetStepSequenceFramedCaptionMode(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: makes the step sequence an in-engine cutscene (SEQUENCE_MODE_CUTSCENE).
ScriptValue SetScriptStepSequenceCutsceneMode(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetStepSequenceCutsceneMode(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds the played flag `kind` of the level `key` to the step sequence's extra
// played slots (at most four), any of which counts it as played.
ScriptValue AddScriptStepSequencePlayedSlot(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 key;
    u32 kind;
    kinds = g_getScriptEntrySlotValueArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &key, &kind);
    AddStepSequencePlayedSlot(obj, key, kind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: triggers the step sequence (TriggerStepSequence).
ScriptValue TriggerScriptStepSequence(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TriggerStepSequence(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: puts the step sequence back to idle unless it is waiting or running.
ScriptValue ResetScriptStepSequence(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetStepSequence(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: queues the key lock as the player's walker activation, when there is
// a player.
ScriptValue QueueScriptWalkerActivationOnPlayer(KeyLock* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    QueueWalkerActivationOnPlayer(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a wave entry (along the X axis until its properties say otherwise) to the
// oscillator and makes it the current one.
ScriptValue AddScriptOscillatorWave(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AddOscillatorWave(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a wobble entry (turning about Y, tilted about Z) to the oscillator and
// makes it the current one.
ScriptValue AddScriptOscillatorWobble(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AddOscillatorWobble(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads four floats and appends them as an octave (weight, frequency, offset,
// damping) to the turn-angle noise of the oscillator's current wobble (AddWobbleTurnOctave).
ScriptValue AddScriptWobbleTurnOctave(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    kinds = g_addScriptWobbleOctaveArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &x, &y, &z, &w);
    AddWobbleTurnOctave(obj, x, y, z, w);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads four floats and appends them as an octave to the tilt-angle noise of the
// oscillator's current wobble (AddWobbleTiltOctave).
ScriptValue AddScriptWobbleTiltOctave(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    kinds = g_addScriptWobbleOctaveArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &x, &y, &z, &w);
    AddWobbleTiltOctave(obj, x, y, z, w);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: takes the next phase of the world 2 boss: lowers the gauge count, changes the
// agent state to the phase's and sets the walker target.
ScriptValue AdvanceScriptMuggshotBossPhase(MuggshotBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AdvanceMuggshotBossPhase(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a key to the vault's reaction record number index, which holds up to four
// keys.
ScriptValue AddScriptVaultReactionKey(Vault* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 index;
    s32 key;
    kinds = g_setScriptAgentStateClipIdArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &index, &key);
    AddVaultReactionKey(obj, index, key);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds an object to the path follower's list of 16 markers; a null object is
// ignored.
ScriptValue AddScriptPathFollowerEntry(PathFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    PlacedObject* marker;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &marker);
    AddPathFollowerEntry(obj, marker);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: reads a zone object, its grip and top speed and its two emitters and appends them as an
// active marker of the path follower (AddPathFollowerActiveEntry, at most 16).
ScriptValue AddScriptPathFollowerActiveEntry(PathFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds5 kinds;
    void* item;
    f32 grip;
    f32 maxSpeed;
    s32 firstEmitter;
    s32 secondEmitter;
    kinds = g_addScriptPathFollowerActiveEntryArgKinds.kinds;
    result = StoreScriptArgumentsVa(5, args, &kinds, &item, &grip, &maxSpeed, &firstEmitter, &secondEmitter);
    AddPathFollowerActiveEntry(obj, item, grip, maxSpeed, firstEmitter, secondEmitter);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: puts the path follower back at its start (ResetPathFollower).
ScriptValue ResetScriptPathFollower(PathFollower* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetPathFollower(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: whether the point, taken into the object's frame, lies inside its face tree.
ScriptValue TestScriptPointAgainstObjectShape(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Quad4 vec;
    s32 kinds;
    kinds = ARG_VECTOR;
    result = StoreScriptArgumentsVa(1, args, &kinds, &vec);
    SetScriptValueBool(&result, TestPointAgainstObjectShape(obj, &vec));
    return result;
}

// Script function: whether the point lies inside the flashlight beam's face tree
// (IsPointInsideObjectFaces).
ScriptValue TestScriptPointInsideFaceTreeObject(FlashlightBeam* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Quad4 vec;
    s32 kinds;
    kinds = ARG_VECTOR;
    result = StoreScriptArgumentsVa(1, args, &kinds, &vec);
    SetScriptValueBool(&result, IsPointInsideObjectFaces(obj, &vec));
    return result;
}

// Script function: adds an agent to Murray's list of four objects when it is attached
// (and, if it is of kind 8, not in state 0xB), and gives whether it was added.
ScriptValue AddScriptMurrayObject(Murray* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    Agent* agent;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &agent);
    SetScriptValueBool(&result, AddMurrayObject(obj, agent));
    return result;
}

// Script function: builds the speed table of a path curve for the given time
// (BuildPathSpeedProfile).
ScriptValue SetScriptRoboFalconPath(RoboFalcon* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    PathCurveObject* path;
    f32 duration;
    kinds = g_setScriptRoboFalconPathArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &path, &duration);
    BuildPathSpeedProfile(obj, path, duration);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: resets the entry queue (ResetEntryQueue).
ScriptValue ResetScriptEntryQueue(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetEntryQueue(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: binds the entry queue to the given player (BindEntryQueueToObject).
ScriptValue BindScriptEntryQueueToObject(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    Player* player;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &player);
    BindEntryQueueToObject(obj, player);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: unbinds the entry queue from its player (UnbindEntryQueue).
ScriptValue UnbindScriptEntryQueue(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    UnbindEntryQueue(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_FIND_OBJECT entry (an object) to the entry queue.
ScriptValue AddScriptQueueFindObjectEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 id;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &id);
    AddQueueFindObjectEntry(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_PLACE_PLAYER entry (an arrival point or node) to the entry queue.
ScriptValue AddScriptQueuePlacePlayerEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 id;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &id);
    AddQueuePlacePlayerEntry(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_LOOK_AT_NODE entry (a node to aim at) to the entry queue.
ScriptValue AddScriptQueueLookAtNodeEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 id;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &id);
    AddQueueLookAtNodeEntry(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_SCRIPT_EVENT entry (a script event value) to the entry queue.
ScriptValue AddScriptQueueScriptEventEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 event;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &event);
    AddQueueScriptEventEntry(obj, event);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_FORCE_CAMERA_ZONE entry (a camera zone to force) to the entry queue.
ScriptValue AddScriptQueueForceCameraZoneEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 id;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &id);
    AddQueueForceCameraZoneEntry(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_WAIT entry to the entry queue (an integer and the time).
ScriptValue AddScriptQueueWaitEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 id;
    f32 time;
    kinds = g_addScriptQueueWaitEntryArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &id, &time);
    AddQueueWaitEntry(obj, id, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: adds a QUEUE_ENTRY_JUMP entry to the entry queue from four integers
// (AddQueueJumpEntry).
ScriptValue AddScriptQueueJumpEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds4 kinds;
    s32 id;
    s32 velocityMode;
    s32 landHard;
    s32 noWait;
    kinds = g_addScriptQueueJumpEntryArgKinds;
    result = StoreScriptArgumentsVa(4, args, &kinds, &id, &velocityMode, &landHard, &noWait);
    AddQueueJumpEntry(obj, id, velocityMode, landHard, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: adds a QUEUE_ENTRY_WALK_TO_NODE entry to the entry queue from two integers and a float
// (AddQueueWalkToNodeEntry).
ScriptValue AddScriptQueueWalkToNodeEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 id;
    f32 value;
    s32 noWait;
    kinds = g_addScriptQueueWalkToNodeEntryArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &id, &value, &noWait);
    AddQueueWalkToNodeEntry(obj, id, noWait, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: adds a QUEUE_ENTRY_FOLLOW_AIM_CURVE entry to the entry queue from two integers and a
// float (AddQueueFollowAimCurveEntry).
ScriptValue AddScriptQueueFollowAimCurveEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 id;
    f32 value;
    s32 noWait;
    kinds = g_addScriptQueueWalkToNodeEntryArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &id, &value, &noWait);
    AddQueueFollowAimCurveEntry(obj, id, noWait, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: adds a QUEUE_ENTRY_MOVE entry to the entry queue from three integers
// (AddQueueMoveEntry).
ScriptValue AddScriptQueueMoveEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 id;
    s32 action;
    s32 noWait;
    kinds = g_addScriptQueueMoveEntryArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &id, &action, &noWait);
    AddQueueMoveEntry(obj, id, action, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_PLAY_ANIMATION entry (object, flag) to the entry queue.
ScriptValue AddScriptQueuePlayAnimationEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 id;
    s32 noWait;
    kinds = g_addScriptQueuePlayAnimationEntryArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &id, &noWait);
    AddQueuePlayAnimationEntry(obj, id, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_CLOCK_SCALE entry (a game clock scale) to the entry queue.
ScriptValue AddScriptQueueClockScaleEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    f32 clockScale;
    kinds = ARG_FLOAT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &clockScale);
    AddQueueClockScaleEntry(obj, clockScale);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds a QUEUE_ENTRY_WAIT_LEAP_END entry (wait for the leap to end) to the entry queue.
ScriptValue AddScriptQueueWaitLeapEndEntry(EntryQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AddQueueWaitLeapEndEntry(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: starts the screen flash, noting the time and adding it to the world's
// runningScreenFlashes; nothing if it is already running.
ScriptValue StartScriptScreenFlash(ScreenFlash* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StartScreenFlash(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: plays the world 5 boss's target animation on its target player.
ScriptValue PlayScriptClockwerkBossHitAnimation(ClockwerkBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PlayClockwerkBossHitAnimation(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sets the world 5 boss's target to the first object of class 0x101 with the
// given id, or to none for -1.
ScriptValue SetScriptClockwerkBossHitAnimation(ClockwerkBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    s32 targetId;
    kinds = ARG_ID;
    result = StoreScriptArgumentsVa(1, args, &kinds, &targetId);
    SetClockwerkBossHitAnimation(obj, targetId);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: places the collider at its anchor point and gives it the anchor's velocity
// vector (through its class's setPosition and setVelocity methods).
ScriptValue PlaceScriptJetpackAtAnchor(Jetpack* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PlaceJetpackAtAnchor(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: stores the timeline the world 3 boss is to start next.
ScriptValue SetScriptMzRubyBossPendingTimeline(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    MzRubyTimeline* timeline;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &timeline);
    SetMzRubyBossPendingTimeline(obj, timeline);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: ends the timeline the world 3 boss holds and forgets it.
ScriptValue EndScriptMzRubyBossTimeline(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    EndMzRubyBossTimeline(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: adds an animation player and its beat count to the list of the world 3 boss's
// players.
ScriptValue AddScriptMzRubyBossSyncedPlayer(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    AnimationPlayer* player;
    s32 beats;
    kinds = g_addScriptMzRubyBossSyncedPlayerArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &player, &beats);
    AddMzRubyBossSyncedPlayer(obj, player, beats);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: removes the animation player's entry from the world 3 boss's list.
ScriptValue RemoveScriptMzRubyBossEntry(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    AnimationPlayer* player;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &player);
    RemoveMzRubyBossSyncedPlayer(obj, player);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: lowers the gauge count, sets the boss's hits left to 2 and makes the bar jump
// to its target fill.
ScriptValue DecrementScriptMzRubyBossGauge(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DecrementMzRubyBossGauge(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: appends a MZ_RUBY_TIMELINE_NOTE entry (a time and a value) to the world 3 timeline
// (AppendMzRubyTimelineNote).
ScriptValue AppendScriptMzRubyTimelineNote(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 bar;
    f32 beat;
    s32 value;
    kinds = g_appendScriptMzRubyTimelineNoteArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &bar, &beat, &value);
    AppendMzRubyTimelineNote(obj, bar, beat, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: appends a MZ_RUBY_TIMELINE_SCRIPT_EVENT entry (a time and a value) to the world 3
// timeline (AppendMzRubyTimelineScriptEvent).
ScriptValue AppendScriptMzRubyTimelineScriptEvent(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    s32 bar;
    f32 beat;
    s32 value;
    kinds = g_appendScriptMzRubyTimelineScriptEventArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &bar, &beat, &value);
    AppendMzRubyTimelineScriptEvent(obj, bar, beat, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: appends a MZ_RUBY_TIMELINE_RESPONSE_START entry (a time) to the world 3 timeline.
ScriptValue AppendScriptMzRubyTimelineResponseStart(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 bar;
    f32 beat;
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &bar, &beat);
    AppendMzRubyTimelineResponseStart(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: appends a MZ_RUBY_TIMELINE_RESPONSE_END entry (a time) to the world 3 timeline.
ScriptValue AppendScriptMzRubyTimelineResponseEnd(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 bar;
    f32 beat;
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &bar, &beat);
    AppendMzRubyTimelineResponseEnd(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: appends a MZ_RUBY_TIMELINE_CALL_START entry (a time) to the world 3 timeline.
ScriptValue AppendScriptMzRubyTimelineCallStart(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 bar;
    f32 beat;
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &bar, &beat);
    AppendMzRubyTimelineCallStart(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: appends a MZ_RUBY_TIMELINE_CALL_END entry (a time) to the world 3 timeline.
ScriptValue AppendScriptMzRubyTimelineCallEnd(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    s32 bar;
    f32 beat;
    kinds = g_appendScriptMzRubyTimelineResponseStartArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &bar, &beat);
    AppendMzRubyTimelineCallEnd(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script call: stores three animations in the world 4 boss object (SetPandaKingBossValues).
ScriptValue SetScriptPandaKingBossValues(PandaKingBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds3 kinds;
    Animation* hitAnimation;
    Animation* altHitAnimation;
    Animation* thirdHitAnimation;
    kinds = g_setScriptPandaKingBossValuesArgKinds.kinds;
    result = StoreScriptArgumentsVa(3, args, &kinds, &hitAnimation, &altHitAnimation, &thirdHitAnimation);
    SetPandaKingBossValues(obj, hitAnimation, altHitAnimation, thirdHitAnimation);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: sends the hacking avatar (through its class's applyHit method) a request from
// the given object, which pushes the requester away from the sender.
ScriptValue SendScriptHackingAvatarRequest(HackingAvatar* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    BaseObject* requester;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &requester);
    SendHackingAvatarRequest(obj, requester);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: appends the object to the hacking avatar's list of place points.
ScriptValue AddScriptHackingAvatarPlacePoint(HackingAvatar* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    BaseObject* placePoint;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &placePoint);
    AddHackingAvatarPlacePoint(obj, placePoint);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: puts the item back into play at one of the collider's place points
// (PlaceHackingAvatarItem).
ScriptValue AddScriptHackingAvatarItem(HackingAvatar* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds;
    PlacedObject* item;
    kinds = ARG_OBJECT;
    result = StoreScriptArgumentsVa(1, args, &kinds, &item);
    PlaceHackingAvatarItem(obj, item);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script function: the decoy takes a hit (the hitter and whether it is forced); it counts its hits
// down and goes away when none are left or the hit is forced (TakeDecoyHit).
ScriptValue TakeScriptDecoyHit(Decoy* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Kinds2 kinds;
    void* hitter;
    s32 forced;
    kinds = g_takeScriptDecoyHitArgKinds;
    result = StoreScriptArgumentsVa(2, args, &kinds, &hitter, &forced);
    TakeDecoyHit(obj, hitter, forced);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Fills the 1,179 property descriptors of g_objectPropertyDescriptors that the scripts see, one
// after another: the kind of value, the flags, then what the flags ask for (a field's offset or a
// function for reading, the script built-in, the same for writing, the field's offset, the
// function that finds the object holding the field), and last the default value. An entry
// stores only the fields it uses; the table starts as zeros. Called once from pose_source.cpp's
// start-up.
void FillObjectPropertyTable()
{
    PropertyDescriptor* p = g_objectPropertyDescriptors;

    // The table runs family by family; each comment names what the entries after it serve, by
    // the functions they name (entries with only an offset belong with their neighbors).
    // Every object: class and kind tests, parent lists, copies, ids, extra script properties.
    p->type = ARG_CLASS_KIND; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectClassId; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptObjectOfKind; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = (sptr)QueueScriptObjectRemovalAtStart; p->method = (sptr)RemoveScriptObjectFromParentList; p->argCount = 0; p++;
    p->type = ARG_PAIR; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)QueueObjectRemovalIfAssistInRange; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptObjectToParentList; p->argCount = 0; p++;
    p->type = ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CreateScriptObjectCopy; p->argCount = 2; p++;
    p->type = ARG_OBJECT | CLASS_WORLD; p->flags = PROP_GET_FIELD; p->getter = offsetof(BaseObject, world); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectAttached; p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD; p->getter = offsetof(BaseObject, parent); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReparentScriptObject; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptObjectDescendantOf; p->argCount = 1; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD; p->getter = offsetof(BaseObject, id); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectAliasId; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptObjectIdMatch; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyBool; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyInt; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyFloat; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyQuadratic; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyPair; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyWord; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptExtraObjectPropertyVector; p->method = 0; p->argCount = 2; p++;
    // Placed objects: local velocity and spin, timer records, frozen state, frame fields,
    // rotation, scale and range records.
    p->type = ARG_VECTOR; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)StorePlacedObjectLocalVelocity; p++;
    p->type = ARG_VECTOR; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)StorePlacedObjectLocalSpin; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = offsetof(AnimationStart, key); p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = offsetof(AnimationStart, value); p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = offsetof(AnimationStart, speedScale); p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_WORD | WORD_SET_ANIMATION_START_MODE; p->flags = PROP_LOAD_FIELD | PROP_IN_TARGET; p->offset = offsetof(AnimationStart, mode); p->target = (PropertyTarget)EnsureTimerRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptObjectRecordValues; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetPlacedObjectFrozen; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = offsetof(PlacedObject, pos); p->putter = offsetof(PlacedObjectDescriptor, setPosition); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PlacedObject, initialPos); p->putter = offsetof(PlacedObject, initialPos); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD; p->getter = offsetof(PlacedObject, worldPos); p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = offsetof(PlacedObject, rot); p->putter = offsetof(PlacedObjectDescriptor, setRotation); p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PlacedObject, initialRot); p->putter = offsetof(PlacedObject, initialRot); p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD; p->getter = offsetof(PlacedObject, worldRot); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRotationDegrees; p->putter = (sptr)SetRotationDegrees; p->offset = (sptr)SetRotationDegrees; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetPlacedObjectLocalVelocity; p->putter = (sptr)SetPlacedObjectLocalVelocity; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = offsetof(PlacedObject, angularVelocity); p->putter = offsetof(PlacedObjectDescriptor, setSpin); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD; p->getter = offsetof(PlacedObject, acceleration); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD; p->getter = offsetof(PlacedObject, angularAcceleration); p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD; p->getter = offsetof(PlacedObject, root); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetPlacedObjectScaleXY; p->putter = (sptr)SetPlacedObjectScaleXY; p->offset = (sptr)SetPlacedObjectScaleXY; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetPlacedObjectScaleZ; p->putter = (sptr)SetPlacedObjectScaleZ; p->offset = (sptr)SetPlacedObjectScaleZ; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordPresent; p->putter = (sptr)SetRangeRecordPresent; p->offset = (sptr)SetRangeRecordPresent; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordKeyValue; p->putter = (sptr)SetRangeRecordKey; p->offset = (sptr)SetRangeRecordKey; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordNear; p->putter = (sptr)SetRangeRecordNear; p->offset = (sptr)SetRangeRecordNear; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordFar; p->putter = (sptr)SetRangeRecordFar; p->offset = (sptr)SetRangeRecordFar; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordInner; p->putter = (sptr)SetRangeRecordInner; p->offset = (sptr)SetRangeRecordInner; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordOuter; p->putter = (sptr)SetRangeRecordOuter; p->offset = (sptr)SetRangeRecordOuter; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordAngle; p->putter = (sptr)SetRangeRecordInnerAndOuter; p->offset = (sptr)SetRangeRecordInnerAndOuter; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetRangeRecordVector; p->putter = (sptr)SetRangeRecordVector; p->offset = (sptr)SetRangeRecordVector; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetRangeRecordCode; p++;
    // Group activity, and pose sources: position and orientation sources, springs and ramps.
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetGroupActivityModeEnabled; p->offset = (sptr)SetGroupActivityModeEnabled; p++;
    p->type = ARG_WORD | WORD_SET_GROUP_ACTIVITY_MODE; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetGroupActivityMode; p->putter = (sptr)SetGroupActivityMode; p->offset = (sptr)SetGroupActivityMode; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPositionSourceEnabled; p++;
    p->type = ARG_WORD | WORD_SET_POSE_SOURCE_MODE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetPositionSourceMode; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledPositionSpring; p->offset = (sptr)SetScaledPositionSpring; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetPositionSpring; p->offset = (sptr)SetPositionSpring; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledVelocitySpring; p->offset = (sptr)SetScaledVelocitySpring; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetVelocitySpring; p->offset = (sptr)SetVelocitySpring; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetOrientationSourceEnabled; p++;
    p->type = ARG_WORD | WORD_SET_POSE_SOURCE_MODE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetOrientationSourceMode; p++;
    p->type = ARG_INT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetBaseAttachmentSortKey; p->offset = (sptr)SetBaseAttachmentSortKey; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledRotationSpring; p->offset = (sptr)SetScaledRotationSpring; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetRotationSpring; p->offset = (sptr)SetRotationSpring; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledSpinSpring; p->offset = (sptr)SetScaledSpinSpring; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetSpinSpring; p->offset = (sptr)SetSpinSpring; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledPositionRamp; p->offset = (sptr)SetScaledPositionRamp; p++;
    p->type = ARG_RAMP_PROFILE; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetPositionRamp; p->offset = (sptr)SetPositionRamp; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetScaledRotationRamp; p->offset = (sptr)SetScaledRotationRamp; p++;
    p->type = ARG_RAMP_PROFILE; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetRotationRamp; p->offset = (sptr)SetRotationRamp; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetPositionRampAccelScale; p->offset = (sptr)SetPositionRampAccelScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetRotationRampAccelScale; p->offset = (sptr)SetRotationRampAccelScale; p++;
    p->type = ARG_WORD | WORD_SET_POSE_SOURCE_MODE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetDefaultPositionMode; p++;
    p->type = ARG_WORD | WORD_SET_POSE_SOURCE_MODE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetDefaultOrientationMode; p++;
    p->type = ARG_VECTOR4_A; p->flags = 0; p++;
    // Aims: mode, range, yaw and pitch curves and limits, keys, target, hold; aim spots.
    p->type = ARG_WORD | WORD_SET_POSE_SOURCE_MODE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetAimOrientationMode; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimRange; p->putter = (sptr)SetAimRange; p->offset = (sptr)SetAimRange; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimYawCurve; p->putter = (sptr)SetAimYawCurve; p->offset = (sptr)SetAimYawCurve; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimYawLimits; p->putter = (sptr)SetAimYawLimits; p->offset = (sptr)SetAimYawLimits; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimPitchCurve; p->putter = (sptr)SetAimPitchCurve; p->offset = (sptr)SetAimPitchCurve; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimPitchLimits; p->putter = (sptr)SetAimPitchLimits; p->offset = (sptr)SetAimPitchLimits; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimNearKey; p->putter = (sptr)SetAimNearKey; p->offset = (sptr)SetAimNearKey; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimFarKey; p->putter = (sptr)SetAimFarKey; p->offset = (sptr)SetAimFarKey; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAimTargetId; p->offset = (sptr)SetAimTargetId; p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetAimTarget; p->putter = (sptr)SetAimTarget; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptAimHold; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAimHold; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptValueAttachment; p->argCount = 3; p++;
    p->type = ARG_LIST | ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)TestChildrenAccepted; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptElementsScrollScale; p->argCount = 2; p++;
    p->type = ARG_WORD | WORD_SET_ATTACK_KIND; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetAimSpotAttackMask; p->offset = (sptr)SetAimSpotAttackMask; p++;
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetAimSpotRadius; p->offset = (sptr)SetAimSpotRadius; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetAimSpotEnabled; p->offset = (sptr)SetAimSpotEnabled; p++;
    // Crossfade ratios, record values, color records and sound records.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCrossfadeRatioDeep; p->argCount = 1; p++;
    p->type = ARG_INT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetObjectOutlineColor; p->offset = (sptr)SetObjectOutlineColor; p++;
    p->type = ARG_INT; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)SetObjectTreeOutlineColor; p++;
    p->type = ARG_WORD | WORD_SET_COLOR_PRESET; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorPreset; p->putter = (sptr)SetColorPreset; p->offset = (sptr)SetColorPreset; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorRecordFirstColor; p->putter = (sptr)SetColorRecordFirstColor; p->offset = (sptr)SetColorRecordFirstColor; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorRecordSecondColor; p->putter = (sptr)SetColorRecordSecondColor; p->offset = (sptr)SetColorRecordSecondColor; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColorRecordFactor; p->putter = (sptr)SetColorRecordFactor; p->offset = (sptr)SetColorRecordFactor; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundRecordId; p->putter = (sptr)RestartSoundWithId; p->offset = (sptr)SetSoundRecordId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundOuterRange; p->offset = (sptr)SetSoundOuterRange; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundInnerRange; p->offset = (sptr)SetSoundInnerRange; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundRecordScale; p->putter = (sptr)SetPlayingSoundVolume; p->offset = (sptr)SetSoundRecordScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundStartPitch; p->putter = (sptr)SetPlayingSoundPitch; p->offset = (sptr)SetSoundStartPitch; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundRecordPair; p->offset = (sptr)SetSoundRecordPair; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptSoundWithParams; p->argCount = 5; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StopScriptPlayingSound; p->argCount = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetSoundStartParam; p->offset = (sptr)SetSoundStartParam; p++;
    // Attack event flags, value entries, fades, frame clocks, animation players and camera
    // tracking of placed objects.
    p->type = ARG_WORD | WORD_SET_EVENT_FLAGS; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetMeleeEventFlags; p->putter = (sptr)SetMeleeEventFlags; p->offset = (sptr)SetMeleeEventFlags; p++;
    p->type = ARG_WORD | WORD_SET_EVENT_FLAGS; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetCaneEventFlags; p->putter = (sptr)SetCaneEventFlags; p->offset = (sptr)SetCaneEventFlags; p++;
    p->type = ARG_WORD | WORD_SET_EVENT_FLAGS; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetDiveEventFlags; p->putter = (sptr)SetDiveEventFlags; p->offset = (sptr)SetDiveEventFlags; p++;
    p->type = ARG_WORD | WORD_SET_EVENT_FLAGS; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetJumpAttackEventFlags; p->putter = (sptr)SetJumpAttackEventFlags; p->offset = (sptr)SetJumpAttackEventFlags; p++;
    p->type = ARG_WORD | WORD_SET_EVENT_FLAGS; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetProjectileEventFlags; p->putter = (sptr)SetProjectileEventFlags; p->offset = (sptr)SetProjectileEventFlags; p++;
    p->type = ARG_WORD | WORD_SET_EVENT_FLAGS; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetDiveLandingEventFlags; p->putter = (sptr)SetDiveLandingEventFlags; p->offset = (sptr)SetDiveLandingEventFlags; p++;
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)SelectValueEntryByKey; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FadeInScriptPlacedObject; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FadeOutScriptPlacedObject; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FUNCTION; p->getter = offsetof(PlacedObject, frameStepClock); p->offset = (sptr)SetPlacedObjectFrameStepClock; p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindScriptObjectHandle; p->argCount = 1; p++;
    p->type = ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindScriptObjectAnimationPlayer; p->argCount = 1; p++;
    p->type = ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindScriptTrackPlayer; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetObjectCameraTracked; p->offset = (sptr)SetObjectCameraTracked; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CopyScriptPlacedObjectFrame; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetPlacedObjectSpecialFlag; p->putter = (sptr)SetPlacedObjectSpecialFlag; p->offset = (sptr)SetPlacedObjectSpecialFlag; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptFollowObjects; p->argCount = 2; p++;
    // Colliders: mass, surface kind, anchors, radius, flag bits, contacts and point tests.
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Collider, mass); p->putter = (sptr)SetColliderMass; p++;
    p->type = ARG_WORD | WORD_SET_SURFACE_KIND; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderSurfaceKind; p->offset = (sptr)SetColliderSurfaceKind; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Collider, gravity); p->putter = offsetof(Collider, gravity); p->offset = offsetof(Collider, gravity); p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)ResetColliderAnchors; p++;
    p->type = ARG_WORD | WORD_SET_ANCHOR_PRESET; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderLinearAnchorPreset; p->offset = (sptr)SetColliderLinearAnchorPreset; p++;
    p->type = ARG_WORD | WORD_SET_ANCHOR_PRESET; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderAngularAnchorPreset; p->offset = (sptr)SetColliderAngularAnchorPreset; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetColliderOverrideRadius; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Collider, pushFactor); p->putter = offsetof(Collider, pushFactor); p->offset = offsetof(Collider, pushFactor); p->floatValue = 0.5f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Collider, dragFactor); p->putter = offsetof(Collider, dragFactor); p->offset = offsetof(Collider, dragFactor); p->floatValue = 1.0f; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderIgnoresLocked; p->offset = (sptr)SetColliderIgnoresLocked; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetColliderLoadedOption; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderGravityDisabled; p->offset = (sptr)SetColliderGravityDisabled; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderTreeContactsDropped; p->offset = (sptr)SetColliderTreeContactsDropped; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderContactsDropped; p->offset = (sptr)SetColliderContactsDropped; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetColliderKindContactsDropped; p->offset = (sptr)SetColliderKindContactsDropped; p++;
    p->type = ARG_LIST | ARG_OBJECT | CLASS_COLLIDER; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)CollectContactingPartsToScriptList; p++;
    p->type = ARG_WORD | WORD_SET_COLLIDER_PART_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Collider, partMode); p->putter = offsetof(Collider, partMode); p->offset = offsetof(Collider, partMode); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD; p->getter = offsetof(Collider, outerRadius); p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_CLASS; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetColliderCameraClass; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptColliderLedgeClass; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptPointInsideCollider; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetColliderSkipsTargetMemo; p->putter = (sptr)SetColliderSkipsTargetMemo; p->offset = (sptr)SetColliderSkipsTargetMemo; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(TransformObject, pos); p->putter = offsetof(TransformObject, pos); p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(TransformObject, rot); p->putter = offsetof(TransformObject, rot); p++;
    // World position and rotation, keyed values, arrival points, exits.
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectWorldPosition; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetObjectWorldRotation; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(TransformSet, arrivalVelocity); p->putter = offsetof(TransformSet, arrivalVelocity); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TransformSet, arrivalVelocity.x); p->putter = offsetof(TransformSet, arrivalVelocity.x); p->offset = offsetof(TransformSet, arrivalVelocity.x); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TransformSet, arrivalVelocity.y); p->putter = offsetof(TransformSet, arrivalVelocity.y); p->offset = offsetof(TransformSet, arrivalVelocity.y); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TransformSet, arrivalVelocity.z); p->putter = offsetof(TransformSet, arrivalVelocity.z); p->offset = offsetof(TransformSet, arrivalVelocity.z); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TransformSet, isFallback); p->offset = offsetof(TransformSet, isFallback); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TransformSet, isMapArrival); p->offset = offsetof(TransformSet, isMapArrival); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TransformSet, arrivalId); p->putter = offsetof(TransformSet, arrivalId); p->offset = offsetof(TransformSet, arrivalId); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(TransformSet, headingOffset); p->putter = (sptr)StoreValueAndMarkSet; p->offset = (sptr)StoreValueAndMarkSet; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptTransformObjectKeyedValue; p->argCount = 4; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlaceScriptAtArrivalPoint; p->argCount = 0; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, defaultFadeValue); p->putter = offsetof(LevelExit, defaultFadeValue); p->offset = offsetof(LevelExit, defaultFadeValue); p->intValue = -1; p++;
    p->type = ARG_WORD | WORD_SET_EXIT_FLAG_SOURCE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, flagSource); p->putter = offsetof(LevelExit, flagSource); p->offset = offsetof(LevelExit, flagSource); p->intValue = -1; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, flaggedFadeValue); p->putter = offsetof(LevelExit, flaggedFadeValue); p->offset = offsetof(LevelExit, flaggedFadeValue); p->intValue = -1; p++;
    p->type = ARG_WORD | WORD_SET_SCREEN_FADE_STYLE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, exitFadeStyle); p->putter = offsetof(LevelExit, exitFadeStyle); p->offset = offsetof(LevelExit, exitFadeStyle); p->intValue = SCREEN_FADE_STYLE_QUICK; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, nearWaitTime); p->putter = offsetof(LevelExit, nearWaitTime); p->offset = offsetof(LevelExit, nearWaitTime); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, selected); p->putter = offsetof(LevelExit, selected); p->offset = offsetof(LevelExit, selected); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, requiresKey); p->putter = offsetof(LevelExit, requiresKey); p->offset = offsetof(LevelExit, requiresKey); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, finishesTimedRun); p->putter = offsetof(LevelExit, finishesTimedRun); p->offset = offsetof(LevelExit, finishesTimedRun); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, exitsLevel); p->putter = offsetof(LevelExit, exitsLevel); p->offset = offsetof(LevelExit, exitsLevel); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LevelExit, nearCheck); p->putter = offsetof(LevelExit, nearCheck); p->offset = offsetof(LevelExit, nearCheck); p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LevelExit, fadeDelay); p->putter = offsetof(LevelExit, fadeDelay); p->offset = offsetof(LevelExit, fadeDelay); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptLevelExitFinish; p->argCount = 0; p++;
    p->type = ARG_WORD | WORD_SET_LEVEL_EXIT_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(LevelExit, state); p->putter = (sptr)SetLevelExitState; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PointObject, pos); p->putter = offsetof(PointObject, pos); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)ConvertPositionToWorld; p++;
    p->type = ARG_WORD | WORD_SET_ANIMATION_END_MODE; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Animation, endMode); p->intValue = ANIM_END_HOLD; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Animation, autoStart); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Animation, padSelect); p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Animation, key); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Animation, speedScale); p->putter = offsetof(Animation, speedScale); p->offset = offsetof(Animation, speedScale); p->floatValue = 1.0f; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Animation, assistSpeedCurve); p++;
    p->type = ARG_PAIR; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Animation, assistSpeedMin); p++;
    // Animations: players, markers, speeds, sort keys, seeks and pose sources.
    p->type = ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CreateScriptAnimationPlayer; p->argCount = 4; p++;
    p->type = ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)FindOrCreateScriptSeekedAnimationPlayer; p->argCount = 5; p++;
    p->type = ARG_FLOAT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptAnimationMarkerTime; p->argCount = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD; p->getter = offsetof(Animation, length); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Animation, frameStepClock); p->offset = offsetof(Animation, frameStepClock); p++;
    p->type = ARG_OBJECT | CLASS_ANIMATION; p->flags = PROP_GET_FIELD; p->getter = offsetof(AnimationPlayer, anim); p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD; p->getter = offsetof(AnimationPlayer, object); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD; p->getter = offsetof(AnimationPlayer, time); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(AnimationPlayer, speed); p->putter = (sptr)SetAnimationPlayerSpeed; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(AnimationPlayer, speedScale); p->putter = (sptr)SetAnimationPlayerSpeedScale; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(AnimationPlayer, sortKey); p->putter = (sptr)SetAttachmentSortKeys; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(AnimationPlayer, padSelect); p->putter = (sptr)SetAnimationPlayerPadSelect; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SeekScriptAnimationPlayer; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StopScriptAnimationPlayer; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ApplyScriptListedPoseSources; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReleaseScriptPlayerAttachment; p->argCount = 2; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LiquidVolume, splashes); p->putter = offsetof(LiquidVolume, splashes); p->offset = offsetof(LiquidVolume, splashes); p->intValue = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LiquidVolume, drownsPlayer); p->putter = offsetof(LiquidVolume, drownsPlayer); p->offset = offsetof(LiquidVolume, drownsPlayer); p->intValue = 1; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LiquidVolume, flowVelocity); p->putter = offsetof(LiquidVolume, flowVelocity); p->offset = offsetof(LiquidVolume, flowVelocity); p++;
    // Liquid volumes: tracked keys and nodes.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION | PROP_IN_TARGET; p->offset = (sptr)AddTrackedKey; p->target = (PropertyTarget)GetLiquidVolumeTrackedNodes; p++;
    p->type = ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)AddTrackedNode; p->target = (PropertyTarget)GetLiquidVolumeTrackedNodes; p++;
    p->type = ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)RemoveTrackedNode; p->target = (PropertyTarget)GetLiquidVolumeTrackedNodes; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptLiquidVolumeTrackedNodes; p->argCount = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LiquidVolume, trackedNodes.unusedProperty); p->putter = offsetof(LiquidVolume, trackedNodes.unusedProperty); p->offset = offsetof(LiquidVolume, trackedNodes.unusedProperty); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LiquidVolume, trackedNodes.dropsPlayer); p->putter = offsetof(LiquidVolume, trackedNodes.dropsPlayer); p->offset = offsetof(LiquidVolume, trackedNodes.dropsPlayer); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LiquidVolume, splashSoundEnabled); p->putter = offsetof(LiquidVolume, splashSoundEnabled); p->offset = offsetof(LiquidVolume, splashSoundEnabled); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LiquidVolume, splashBurstEnabled); p->putter = offsetof(LiquidVolume, splashBurstEnabled); p->offset = offsetof(LiquidVolume, splashBurstEnabled); p++;
    // Masked colliders: keys, accepted ids and kinds, activation, hold and sounds.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddIgnoredMaskedChild; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddFlungMaskedChild; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddHiddenAtRestMaskedChild; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAtRestMaskedChild; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(MaskedCollider, keep); p->putter = offsetof(MaskedCollider, keep); p->offset = offsetof(MaskedCollider, keep); p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, impulseScale); p->putter = offsetof(MaskedCollider, impulseScale); p->offset = offsetof(MaskedCollider, impulseScale); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(MaskedCollider, matchKey); p->intValue = -1; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, scaleMin); p->putter = offsetof(MaskedCollider, scaleMin); p->offset = offsetof(MaskedCollider, scaleMin); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(MaskedCollider, spread); p->putter = offsetof(MaskedCollider, spread); p->offset = offsetof(MaskedCollider, spread); p->floatValue = 300.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(MaskedCollider, spin); p->putter = offsetof(MaskedCollider, spin); p->offset = offsetof(MaskedCollider, spin); p->floatValue = 3.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAcceptedObjectId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAcceptedKind; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddMaskedColliderListEntry; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAcceptsPlayer; p->putter = (sptr)SetAcceptsPlayer; p->offset = (sptr)SetAcceptsPlayer; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetAcceptsFlaggedObjects; p->putter = (sptr)SetAcceptsFlaggedObjects; p->offset = (sptr)SetAcceptsFlaggedObjects; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, hitLimit); p->putter = offsetof(MaskedCollider, hitLimit); p->offset = offsetof(MaskedCollider, hitLimit); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)HandleScriptMaskedColliderActivation; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(MaskedCollider, hold); p->putter = (sptr)SetObjectHold; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, allowsDebrisContacts); p->putter = offsetof(MaskedCollider, allowsDebrisContacts); p->offset = offsetof(MaskedCollider, allowsDebrisContacts); p++;
    p->type = ARG_WORD | WORD_SET_MASKED_RADIUS_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(MaskedCollider, radiusKind); p->putter = offsetof(MaskedCollider, radiusKind); p->offset = offsetof(MaskedCollider, radiusKind); p->intValue = MASKED_RADIUS_OUTER; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, releaseScale); p->putter = offsetof(MaskedCollider, releaseScale); p->offset = offsetof(MaskedCollider, releaseScale); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, coinDropCount); p->putter = offsetof(MaskedCollider, coinDropCount); p->offset = offsetof(MaskedCollider, coinDropCount); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, scatterPoint); p->putter = offsetof(MaskedCollider, scatterPoint); p->offset = offsetof(MaskedCollider, scatterPoint); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, coinDropKeepsCountdowns); p->putter = offsetof(MaskedCollider, coinDropKeepsCountdowns); p->offset = offsetof(MaskedCollider, coinDropKeepsCountdowns); p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, soundId); p->putter = offsetof(SoundRecord, soundId); p->offset = offsetof(SoundRecord, soundId); p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, outerRange); p->putter = offsetof(SoundRecord, outerRange); p->offset = offsetof(SoundRecord, outerRange); p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, innerRange); p->putter = offsetof(SoundRecord, innerRange); p->offset = offsetof(SoundRecord, innerRange); p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, baseVolume); p->putter = offsetof(SoundRecord, baseVolume); p->offset = offsetof(SoundRecord, baseVolume); p->target = (PropertyTarget)GetMaskedColliderSoundParams; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(MaskedCollider, receiverKey); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MaskedCollider, quiet); p->putter = offsetof(MaskedCollider, quiet); p->offset = offsetof(MaskedCollider, quiet); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ContactBreakable, scale); p->putter = offsetof(ContactBreakable, scale); p->offset = offsetof(ContactBreakable, scale); p++;
    p->type = ARG_WORD | WORD_SET_ANCHOR_PRESET; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ContactBreakable, linearAnchorPreset); p->putter = offsetof(ContactBreakable, linearAnchorPreset); p->offset = offsetof(ContactBreakable, linearAnchorPreset); p++;
    p->type = ARG_WORD | WORD_SET_ANCHOR_PRESET; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ContactBreakable, angularAnchorPreset); p->putter = offsetof(ContactBreakable, angularAnchorPreset); p->offset = offsetof(ContactBreakable, angularAnchorPreset); p++;
    p->type = ARG_OBJECT | CLASS_COLLIDER; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ContactBreakable, cur); p->putter = offsetof(ContactBreakable, cur); p++;
    p->type = ARG_WORD | WORD_SET_HIT_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(LandMine, hitKind); p->putter = offsetof(LandMine, hitKind); p->offset = offsetof(LandMine, hitKind); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Debris, param); p->putter = offsetof(Debris, param); p->offset = offsetof(Debris, param); p->floatValue = 1.5f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Debris, limit); p->putter = offsetof(Debris, limit); p->offset = offsetof(Debris, limit); p->floatValue = 10.0f; p++;
    // Debris, switches and trigger volumes: queues, included and excluded ids and kinds,
    // modes.
    p->type = ARG_WORD | WORD_SET_DEBRIS_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(Debris, state); p->putter = (sptr)SetDebrisState; p->offset = (sptr)SetDebrisState; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Debris, acceptAll); p->putter = offsetof(Debris, acceptAll); p->offset = offsetof(Debris, acceptAll); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendSwitchFirstQueue; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendSwitchSecondQueue; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSwitchIncludedId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSwitchExcludedId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSwitchIncludedKind; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSwitchExcludedKind; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Switch, zone.duration); p->putter = offsetof(Switch, zone.duration); p->offset = offsetof(Switch, zone.duration); p->floatValue = 1.0f; p++;
    p->type = ARG_WORD | WORD_SET_SWITCH_KIND; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Switch, kind); p->intValue = SWITCH_KIND_SLIDER; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Switch, zone.clipSpeed); p->floatValue = 1.0f; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Switch, zone.silent); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Switch, zone.reversed); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Switch, zone.staysActive); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Switch, zone.persistent); p->intValue = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptSwitchWalkerTarget; p->argCount = 4; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Switch, zone.sequenceId); p++;
    p->type = ARG_WORD | WORD_SET_ZONE_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Switch, zone.mode); p->putter = (sptr)SetSwitchMode; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendTriggerVolumeFirstQueue; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendTriggerVolumeSecondQueue; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(TriggerVolume, zone.duration); p->putter = offsetof(TriggerVolume, zone.duration); p->offset = offsetof(TriggerVolume, zone.duration); p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(TriggerVolume, zone.clipSpeed); p->floatValue = 1.0f; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(TriggerVolume, zone.silent); p->intValue = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(TriggerVolume, zone.reversed); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(TriggerVolume, zone.persistent); p->intValue = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(TriggerVolume, timedModeNext); p->putter = offsetof(TriggerVolume, timedModeNext); p->offset = offsetof(TriggerVolume, timedModeNext); p->intValue = 1; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTriggerVolumeWatchedId; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)SetScriptTriggerVolumeWalkerTarget; p->argCount = 4; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(TriggerVolume, reportInside); p->putter = offsetof(TriggerVolume, reportInside); p->offset = offsetof(TriggerVolume, reportInside); p->intValue = 0; p++;
    p->type = ARG_LIST | ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)ListTriggerVolumeInside; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(TriggerVolume, zone.sequenceId); p++;
    p->type = ARG_WORD | WORD_SET_ZONE_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(TriggerVolume, zone.mode); p->putter = (sptr)SetTriggerVolumeMode; p++;
    // Switched colliders, activation groups' ids, collectibles and alarms.
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(SwitchedCollider, enabled); p->putter = (sptr)SetSwitchedColliderEnabled; p->offset = (sptr)SetSwitchedColliderEnabled; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ActivateScriptSwitchedColliderUnlessActive; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptImmuneToHit; p->argCount = 1; p++;
    p->type = ARG_WORD | WORD_SET_HIT_PHASE; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)StoreSwitchedColliderAccepted; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddLookupId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(Collectible, reachBonus); p->floatValue = 100.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddCollectibleKey; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Collectible, hasScreenFadeMember); p->putter = offsetof(Collectible, hasScreenFadeMember); p->offset = offsetof(Collectible, hasScreenFadeMember); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAlarmBoxId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAlarmDeviceId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddAlarmGuardId; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Alarm, silent); p->putter = offsetof(Alarm, silent); p->offset = offsetof(Alarm, silent); p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Alarm, resetDelay); p->putter = offsetof(Alarm, resetDelay); p->offset = offsetof(Alarm, resetDelay); p->intValue = 0; p++;
    p->type = ARG_WORD | WORD_SET_ALARM_STATE; p->flags = PROP_GET_FIELD; p->getter = offsetof(Alarm, state); p++;
    p->type = ARG_LIST | ARG_OBJECT | CLASS_SECURITY_DEVICE; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)ListAlarmDevices; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAlarmStateFromMessage; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptAlarmWalkerTarget; p->argCount = 4; p++;
    p->type = ARG_OBJECT | CLASS_ALARM; p->flags = PROP_GET_FIELD; p->getter = offsetof(AlarmBox, alarm); p++;
    // Security devices and lasers; teleport volumes.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSecurityDeviceAcceptedObjectId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSecurityDeviceExcludedObjectId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSecurityDeviceAcceptedClassId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSecurityDeviceExcludedClassId; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SecurityDevice, acceptsAll); p->putter = offsetof(SecurityDevice, acceptsAll); p->offset = offsetof(SecurityDevice, acceptsAll); p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SecurityDevice, beginDuration); p->putter = offsetof(SecurityDevice, beginDuration); p->offset = offsetof(SecurityDevice, beginDuration); p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SecurityDevice, endDuration); p->putter = offsetof(SecurityDevice, endDuration); p->offset = offsetof(SecurityDevice, endDuration); p->floatValue = 1.0f; p++;
    p->type = ARG_WORD | WORD_SET_SECURITY_DEVICE_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SecurityDevice, initialState); p->putter = offsetof(SecurityDevice, initialState); p->offset = offsetof(SecurityDevice, initialState); p->intValue = SECURITY_DEVICE_STATE_ARMED; p++;
    p->type = ARG_OBJECT | CLASS_ALARM; p->flags = PROP_GET_FIELD; p->getter = offsetof(SecurityDevice, alarm); p++;
    p->type = ARG_WORD | WORD_SET_SECURITY_DEVICE_STATE; p->flags = PROP_GET_FIELD; p->getter = offsetof(SecurityDevice, state); p++;
    p->type = ARG_WORD | WORD_SET_SECURITY_ALARM_MODE; p->flags = PROP_GET_FIELD; p->getter = offsetof(SecurityDevice, alarmMode); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(SecurityDevice, keptOff); p->putter = offsetof(SecurityDevice, keptOff); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptSecurityDeviceAlarmMode; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ShutDownScriptSecurityDevice; p->argCount = 0; p++;
    p->type = ARG_WORD | WORD_SET_LASER_SENSING; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Laser, sensesPlayer); p->putter = offsetof(Laser, sensesPlayer); p->offset = offsetof(Laser, sensesPlayer); p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Laser, alarmEndDuration); p->putter = offsetof(Laser, alarmEndDuration); p->offset = offsetof(Laser, alarmEndDuration); p->floatValue = 0.25f; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptLaserFadeInTime; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptLaserFadeOutTime; p->argCount = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Searchlight, shrinkDuration); p->putter = offsetof(Searchlight, shrinkDuration); p->offset = offsetof(Searchlight, shrinkDuration); p->floatValue = 0.25f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Searchlight, beamDuration); p->putter = offsetof(Searchlight, beamDuration); p->offset = offsetof(Searchlight, beamDuration); p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Searchlight, growDuration); p->putter = offsetof(Searchlight, growDuration); p->offset = offsetof(Searchlight, growDuration); p->floatValue = 0.75f; p++;
    p->type = ARG_WORD | WORD_SET_SEARCHLIGHT_ZAP_STEP; p->flags = PROP_GET_FIELD; p->getter = offsetof(Searchlight, zapStep); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, armedFrames); p->putter = offsetof(FloorSensor, armedFrames); p->offset = offsetof(FloorSensor, armedFrames); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, armedFrames.last); p->putter = offsetof(FloorSensor, armedFrames.last); p->offset = offsetof(FloorSensor, armedFrames.last); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, armedFrames.duration); p->putter = offsetof(FloorSensor, armedFrames.duration); p->offset = offsetof(FloorSensor, armedFrames.duration); p++;
    p->type = ARG_WORD | WORD_SET_FRAME_RANGE_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(FloorSensor, armedFrames.mode); p->putter = offsetof(FloorSensor, armedFrames.mode); p->offset = offsetof(FloorSensor, armedFrames.mode); p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, alarmFrames); p->putter = offsetof(FloorSensor, alarmFrames); p->offset = offsetof(FloorSensor, alarmFrames); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, alarmFrames.last); p->putter = offsetof(FloorSensor, alarmFrames.last); p->offset = offsetof(FloorSensor, alarmFrames.last); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, alarmFrames.duration); p->putter = offsetof(FloorSensor, alarmFrames.duration); p->offset = offsetof(FloorSensor, alarmFrames.duration); p++;
    p->type = ARG_WORD | WORD_SET_FRAME_RANGE_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(FloorSensor, alarmFrames.mode); p->putter = offsetof(FloorSensor, alarmFrames.mode); p->offset = offsetof(FloorSensor, alarmFrames.mode); p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, offFrames); p->putter = offsetof(FloorSensor, offFrames); p->offset = offsetof(FloorSensor, offFrames); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, offFrames.last); p->putter = offsetof(FloorSensor, offFrames.last); p->offset = offsetof(FloorSensor, offFrames.last); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, offFrames.duration); p->putter = offsetof(FloorSensor, offFrames.duration); p->offset = offsetof(FloorSensor, offFrames.duration); p++;
    p->type = ARG_WORD | WORD_SET_FRAME_RANGE_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(FloorSensor, offFrames.mode); p->putter = offsetof(FloorSensor, offFrames.mode); p->offset = offsetof(FloorSensor, offFrames.mode); p->intValue = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FloorSensor, blinkFrame); p->putter = offsetof(FloorSensor, blinkFrame); p->offset = offsetof(FloorSensor, blinkFrame); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(FloorSensor, blinkRate); p->putter = offsetof(FloorSensor, blinkRate); p->offset = offsetof(FloorSensor, blinkRate); p->floatValue = 8.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(FloorSensor, armedDuration); p->putter = offsetof(FloorSensor, armedDuration); p->offset = offsetof(FloorSensor, armedDuration); p->floatValue = 2.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(FloorSensor, restartDelay); p->putter = offsetof(FloorSensor, restartDelay); p->offset = offsetof(FloorSensor, restartDelay); p->floatValue = 2.0f; p++;
    p->type = ARG_WORD | WORD_SET_SWING_FACING; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, swingFacing); p->offset = offsetof(HookSpot, swingFacing); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, unusedProperty); p->putter = offsetof(HookSpot, unusedProperty); p->offset = offsetof(HookSpot, unusedProperty); p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, grabSound); p->putter = offsetof(HookSpot, grabSound); p->offset = offsetof(HookSpot, grabSound); p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, releaseSound); p->putter = offsetof(HookSpot, releaseSound); p->offset = offsetof(HookSpot, releaseSound); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, linkOffset); p->putter = offsetof(HookSpot, linkOffset); p->offset = offsetof(HookSpot, linkOffset); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, skipsTargetMemo); p->putter = offsetof(HookSpot, skipsTargetMemo); p->offset = offsetof(HookSpot, skipsTargetMemo); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HookSpot, maxHeightAbove); p->putter = offsetof(HookSpot, maxHeightAbove); p->offset = offsetof(HookSpot, maxHeightAbove); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTeleportVolumeId; p++;
    p->type = ARG_CLASS_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTeleportVolumeClassId; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(TeleportVolume, acceptsListed); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(TeleportVolume, id); p++;
    // Effect spawners: limit, continuity, activity, and the fields of their own spawn record.
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(EffectSpawner, remaining); p->putter = (sptr)SetEffectSpawnerLimit; p->offset = (sptr)SetEffectSpawnerLimit; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(EffectSpawner, triggered); p->putter = (sptr)SetEffectSpawnerTriggered; p->offset = (sptr)SetEffectSpawnerTriggered; p++;
    p->type = ARG_WORD | WORD_SET_SPAWNER_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawner, mode); p->putter = offsetof(EffectSpawner, mode); p->offset = offsetof(EffectSpawner, mode); p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawner, rateRange); p->putter = offsetof(EffectSpawner, rateRange); p->offset = offsetof(EffectSpawner, rateRange); p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawner, targetCount); p->putter = offsetof(EffectSpawner, targetCount); p->offset = offsetof(EffectSpawner, targetCount); p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawner, chance); p->putter = offsetof(EffectSpawner, chance); p->offset = offsetof(EffectSpawner, chance); p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawner, holdTime); p->putter = offsetof(EffectSpawner, holdTime); p->offset = offsetof(EffectSpawner, holdTime); p->target = (PropertyTarget)MarkEffectSpawnerChanged; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetEffectSpawnerEnabled; p->putter = (sptr)SetEffectSpawnerEnabled; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, scaleByVolume); p->offset = offsetof(EffectSpawner, scaleByVolume); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, targetId); p->offset = offsetof(EffectSpawner, targetId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, objectId); p->offset = offsetof(EffectSpawner, objectId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, colliderId); p->offset = offsetof(EffectSpawner, colliderId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, hitMarkId); p->offset = offsetof(EffectSpawner, hitMarkId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, sharedId); p->offset = offsetof(EffectSpawner, sharedId); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)HoldScriptEffectSpawnerFor; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StopScriptEffectSpawner; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResumeScriptEffectSpawner; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetEffectSpawnerHeld; p++;
    p->type = ARG_WORD | WORD_SET_SPAWN_SHAPE_KIND; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.kind); p->offset = offsetof(EffectSpawnerRecord, shape.kind); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.point); p->offset = offsetof(EffectSpawnerRecord, shape.point); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.box[0]); p->offset = offsetof(EffectSpawnerRecord, shape.box[0]); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.box[1]); p->offset = offsetof(EffectSpawnerRecord, shape.box[1]); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EffectSpawner, linkSourceId); p->offset = offsetof(EffectSpawner, linkSourceId); p++;
    p->type = ARG_WORD | WORD_SET_SPAWN_DIRECTION_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.directionMode); p->putter = offsetof(EffectSpawnerRecord, shape.directionMode); p->offset = offsetof(EffectSpawnerRecord, shape.directionMode); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.direction); p->putter = offsetof(EffectSpawnerRecord, shape.direction); p->offset = offsetof(EffectSpawnerRecord, shape.direction); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.direction); p->putter = offsetof(EffectSpawnerRecord, shape.direction); p->offset = offsetof(EffectSpawnerRecord, shape.direction); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.direction); p->putter = offsetof(EffectSpawnerRecord, shape.direction); p->offset = offsetof(EffectSpawnerRecord, shape.direction); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.jitter); p->putter = offsetof(EffectSpawnerRecord, shape.jitter); p->offset = offsetof(EffectSpawnerRecord, shape.jitter); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_ANCHOR_MOTION_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.anchorMotionMode); p->putter = offsetof(EffectSpawnerRecord, shape.anchorMotionMode); p->offset = offsetof(EffectSpawnerRecord, shape.anchorMotionMode); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.speed); p->putter = offsetof(EffectSpawnerRecord, spawn.speed); p->offset = offsetof(EffectSpawnerRecord, spawn.speed); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.flatten); p->putter = offsetof(EffectSpawnerRecord, spawn.flatten); p->offset = offsetof(EffectSpawnerRecord, spawn.flatten); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.acceleration); p->putter = offsetof(EffectSpawnerRecord, spawn.acceleration); p->offset = offsetof(EffectSpawnerRecord, spawn.acceleration); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.drag); p->putter = offsetof(EffectSpawnerRecord, spawn.drag); p->offset = offsetof(EffectSpawnerRecord, spawn.drag); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.swirlRate); p->putter = offsetof(EffectSpawnerRecord, spawn.swirlRate); p->offset = offsetof(EffectSpawnerRecord, spawn.swirlRate); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.swirlAxis); p->putter = offsetof(EffectSpawnerRecord, spawn.swirlAxis); p->offset = offsetof(EffectSpawnerRecord, spawn.swirlAxis); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | 0x18; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.swirlMode); p->putter = offsetof(EffectSpawnerRecord, spawn.swirlMode); p->offset = offsetof(EffectSpawnerRecord, spawn.swirlMode); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.ringSpan); p->putter = offsetof(EffectSpawnerRecord, spawn.ringSpan); p->offset = offsetof(EffectSpawnerRecord, spawn.ringSpan); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.ringSize); p->putter = offsetof(EffectSpawnerRecord, spawn.ringSize); p->offset = offsetof(EffectSpawnerRecord, spawn.ringSize); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.ringJitter); p->putter = offsetof(EffectSpawnerRecord, spawn.ringJitter); p->offset = offsetof(EffectSpawnerRecord, spawn.ringJitter); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.life); p->putter = offsetof(EffectSpawnerRecord, spawn.life); p->offset = offsetof(EffectSpawnerRecord, spawn.life); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.travelTime); p->putter = offsetof(EffectSpawnerRecord, spawn.travelTime); p->offset = offsetof(EffectSpawnerRecord, spawn.travelTime); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.age); p->putter = offsetof(EffectSpawnerRecord, spawn.age); p->offset = offsetof(EffectSpawnerRecord, spawn.age); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.opacityCurve); p->putter = offsetof(EffectSpawnerRecord, spawn.opacityCurve); p->offset = offsetof(EffectSpawnerRecord, spawn.opacityCurve); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_SPAWN_EFFECT_MODE; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effectMode); p->offset = offsetof(EffectSpawnerRecord, output.effectMode); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_EFFECT_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetEffectSpawnerKind; p++;
    p->type = ARG_WORD | WORD_SET_EFFECT_KIND; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.trailKind); p->offset = offsetof(EffectSpawnerRecord, output.effects.trailKind); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.scaleRange); p->putter = offsetof(EffectSpawnerRecord, output.effects.scaleRange); p->offset = offsetof(EffectSpawnerRecord, output.effects.scaleRange); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.sizeCurve); p->putter = offsetof(EffectSpawnerRecord, output.effects.sizeCurve); p->offset = offsetof(EffectSpawnerRecord, output.effects.sizeCurve); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_EFFECT_OWNER; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.ownerExclusive); p->offset = offsetof(EffectSpawnerRecord, output.effects.ownerExclusive); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.boundsMargin); p->putter = offsetof(EffectSpawnerRecord, output.effects.boundsMargin); p->offset = offsetof(EffectSpawnerRecord, output.effects.boundsMargin); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.textureKey); p->offset = offsetof(EffectSpawnerRecord, output.particles.textureKey); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.sizeCurve); p->putter = offsetof(EffectSpawnerRecord, output.particles.sizeCurve); p->offset = offsetof(EffectSpawnerRecord, output.particles.sizeCurve); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.frameCurve); p->putter = offsetof(EffectSpawnerRecord, output.particles.frameCurve); p->offset = offsetof(EffectSpawnerRecord, output.particles.frameCurve); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.colorWeightCurve); p->putter = offsetof(EffectSpawnerRecord, output.particles.colorWeightCurve); p->offset = offsetof(EffectSpawnerRecord, output.particles.colorWeightCurve); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.framesOverLife); p->putter = offsetof(EffectSpawnerRecord, output.particles.framesOverLife); p->offset = offsetof(EffectSpawnerRecord, output.particles.framesOverLife); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.frameCycleTime); p->putter = offsetof(EffectSpawnerRecord, output.particles.frameCycleTime); p->offset = offsetof(EffectSpawnerRecord, output.particles.frameCycleTime); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.randomFirstFrame); p->putter = offsetof(EffectSpawnerRecord, output.particles.randomFirstFrame); p->offset = offsetof(EffectSpawnerRecord, output.particles.randomFirstFrame); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_PARTICLE_MOTION_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.motionMode); p->putter = offsetof(EffectSpawnerRecord, output.particles.motionMode); p->offset = offsetof(EffectSpawnerRecord, output.particles.motionMode); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.memberId); p->offset = offsetof(EffectSpawnerRecord, output.particles.memberId); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_PARTICLE_SPRITE_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.spriteKind); p->putter = offsetof(EffectSpawnerRecord, output.particles.spriteKind); p->offset = offsetof(EffectSpawnerRecord, output.particles.spriteKind); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.stretchScale); p->putter = offsetof(EffectSpawnerRecord, output.particles.stretchScale); p->offset = offsetof(EffectSpawnerRecord, output.particles.stretchScale); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_TURN_DIRECTION; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.fixedTurnDirection); p->putter = offsetof(EffectSpawnerRecord, output.particles.fixedTurnDirection); p->offset = offsetof(EffectSpawnerRecord, output.particles.fixedTurnDirection); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.turnRateRange); p->putter = offsetof(EffectSpawnerRecord, output.particles.turnRateRange); p->offset = offsetof(EffectSpawnerRecord, output.particles.turnRateRange); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.randomAngle); p->putter = offsetof(EffectSpawnerRecord, output.particles.randomAngle); p->offset = offsetof(EffectSpawnerRecord, output.particles.randomAngle); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptSpawnRangeEntry; p->method = 0; p->argCount = 6; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, kindFlag); p->offset = offsetof(EffectSpawnerRecord, kindFlag); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, placedMode); p->offset = offsetof(EffectSpawnerRecord, placedMode); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, targetId); p->offset = offsetof(EffectSpawnerRecord, targetId); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, messageRate); p->offset = offsetof(EffectSpawnerRecord, messageRate); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, radius); p->offset = offsetof(EffectSpawnerRecord, radius); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, bounce); p->offset = offsetof(EffectSpawnerRecord, bounce); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, friction); p->offset = offsetof(EffectSpawnerRecord, friction); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, kindFlag); p->offset = offsetof(EffectSpawnerRecord, kindFlag); p->target = (PropertyTarget)GetOwnSpawnRecord; p++;
    // Record members, holding members and member groups: their own spawn records, sound
    // parameters and messages.
    p->type = ARG_WORD | WORD_SET_SPAWN_SHAPE_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.kind); p->putter = offsetof(EffectSpawnerRecord, shape.kind); p->offset = offsetof(EffectSpawnerRecord, shape.kind); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.point); p->putter = offsetof(EffectSpawnerRecord, shape.point); p->offset = offsetof(EffectSpawnerRecord, shape.point); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.box[0]); p->putter = offsetof(EffectSpawnerRecord, shape.box[0]); p->offset = offsetof(EffectSpawnerRecord, shape.box[0]); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.box[1]); p->putter = offsetof(EffectSpawnerRecord, shape.box[1]); p->offset = offsetof(EffectSpawnerRecord, shape.box[1]); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(RecordMember, targetId); p->offset = offsetof(RecordMember, targetId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(RecordMember, memberTargetId); p->offset = offsetof(RecordMember, memberTargetId); p++;
    p->type = ARG_WORD | WORD_SET_SPAWN_DIRECTION_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.directionMode); p->putter = offsetof(EffectSpawnerRecord, shape.directionMode); p->offset = offsetof(EffectSpawnerRecord, shape.directionMode); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.direction); p->putter = offsetof(EffectSpawnerRecord, shape.direction); p->offset = offsetof(EffectSpawnerRecord, shape.direction); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.direction); p->putter = offsetof(EffectSpawnerRecord, shape.direction); p->offset = offsetof(EffectSpawnerRecord, shape.direction); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.direction); p->putter = offsetof(EffectSpawnerRecord, shape.direction); p->offset = offsetof(EffectSpawnerRecord, shape.direction); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.jitter); p->putter = offsetof(EffectSpawnerRecord, shape.jitter); p->offset = offsetof(EffectSpawnerRecord, shape.jitter); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_ANCHOR_MOTION_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, shape.anchorMotionMode); p->putter = offsetof(EffectSpawnerRecord, shape.anchorMotionMode); p->offset = offsetof(EffectSpawnerRecord, shape.anchorMotionMode); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.speed); p->putter = offsetof(EffectSpawnerRecord, spawn.speed); p->offset = offsetof(EffectSpawnerRecord, spawn.speed); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.flatten); p->putter = offsetof(EffectSpawnerRecord, spawn.flatten); p->offset = offsetof(EffectSpawnerRecord, spawn.flatten); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.ringSpan); p->putter = offsetof(EffectSpawnerRecord, spawn.ringSpan); p->offset = offsetof(EffectSpawnerRecord, spawn.ringSpan); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.ringSize); p->putter = offsetof(EffectSpawnerRecord, spawn.ringSize); p->offset = offsetof(EffectSpawnerRecord, spawn.ringSize); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.ringJitter); p->putter = offsetof(EffectSpawnerRecord, spawn.ringJitter); p->offset = offsetof(EffectSpawnerRecord, spawn.ringJitter); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.travelTime); p->putter = offsetof(EffectSpawnerRecord, spawn.travelTime); p->offset = offsetof(EffectSpawnerRecord, spawn.travelTime); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptRecordMemberRangeEntry; p->method = 0; p->argCount = 6; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoldingMember, countMin); p->putter = offsetof(HoldingMember, countMin); p->offset = offsetof(HoldingMember, countMin); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoldingMember, firstFoundId); p->offset = offsetof(HoldingMember, firstFoundId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoldingMember, thirdFoundId); p->offset = offsetof(HoldingMember, thirdFoundId); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoldingMember, secondFoundId); p->offset = offsetof(HoldingMember, secondFoundId); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoldingMember, delay); p->putter = offsetof(HoldingMember, delay); p->offset = offsetof(HoldingMember, delay); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoldingMember, chained); p->putter = offsetof(HoldingMember, chained); p->offset = offsetof(HoldingMember, chained); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.acceleration); p->putter = offsetof(EffectSpawnerRecord, spawn.acceleration); p->offset = offsetof(EffectSpawnerRecord, spawn.acceleration); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.drag); p->putter = offsetof(EffectSpawnerRecord, spawn.drag); p->offset = offsetof(EffectSpawnerRecord, spawn.drag); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.swirlRate); p->putter = offsetof(EffectSpawnerRecord, spawn.swirlRate); p->offset = offsetof(EffectSpawnerRecord, spawn.swirlRate); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.swirlAxis); p->putter = offsetof(EffectSpawnerRecord, spawn.swirlAxis); p->offset = offsetof(EffectSpawnerRecord, spawn.swirlAxis); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | 0x18; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.swirlMode); p->putter = offsetof(EffectSpawnerRecord, spawn.swirlMode); p->offset = offsetof(EffectSpawnerRecord, spawn.swirlMode); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.life); p->putter = offsetof(EffectSpawnerRecord, spawn.life); p->offset = offsetof(EffectSpawnerRecord, spawn.life); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.age); p->putter = offsetof(EffectSpawnerRecord, spawn.age); p->offset = offsetof(EffectSpawnerRecord, spawn.age); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, spawn.opacityCurve); p->putter = offsetof(EffectSpawnerRecord, spawn.opacityCurve); p->offset = offsetof(EffectSpawnerRecord, spawn.opacityCurve); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_SPAWN_EFFECT_MODE; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effectMode); p->offset = offsetof(EffectSpawnerRecord, output.effectMode); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_EFFECT_KIND; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetOwnedSpawnRecordKind; p++;
    p->type = ARG_WORD | WORD_SET_EFFECT_KIND; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.trailKind); p->offset = offsetof(EffectSpawnerRecord, output.effects.trailKind); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.scaleRange); p->putter = offsetof(EffectSpawnerRecord, output.effects.scaleRange); p->offset = offsetof(EffectSpawnerRecord, output.effects.scaleRange); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.sizeCurve); p->putter = offsetof(EffectSpawnerRecord, output.effects.sizeCurve); p->offset = offsetof(EffectSpawnerRecord, output.effects.sizeCurve); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_EFFECT_OWNER; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.ownerExclusive); p->offset = offsetof(EffectSpawnerRecord, output.effects.ownerExclusive); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.effects.boundsMargin); p->putter = offsetof(EffectSpawnerRecord, output.effects.boundsMargin); p->offset = offsetof(EffectSpawnerRecord, output.effects.boundsMargin); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.textureKey); p->offset = offsetof(EffectSpawnerRecord, output.particles.textureKey); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.sizeCurve); p->putter = offsetof(EffectSpawnerRecord, output.particles.sizeCurve); p->offset = offsetof(EffectSpawnerRecord, output.particles.sizeCurve); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.frameCurve); p->putter = offsetof(EffectSpawnerRecord, output.particles.frameCurve); p->offset = offsetof(EffectSpawnerRecord, output.particles.frameCurve); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.colorWeightCurve); p->putter = offsetof(EffectSpawnerRecord, output.particles.colorWeightCurve); p->offset = offsetof(EffectSpawnerRecord, output.particles.colorWeightCurve); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.framesOverLife); p->putter = offsetof(EffectSpawnerRecord, output.particles.framesOverLife); p->offset = offsetof(EffectSpawnerRecord, output.particles.framesOverLife); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.frameCycleTime); p->putter = offsetof(EffectSpawnerRecord, output.particles.frameCycleTime); p->offset = offsetof(EffectSpawnerRecord, output.particles.frameCycleTime); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.randomFirstFrame); p->putter = offsetof(EffectSpawnerRecord, output.particles.randomFirstFrame); p->offset = offsetof(EffectSpawnerRecord, output.particles.randomFirstFrame); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_PARTICLE_MOTION_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.motionMode); p->putter = offsetof(EffectSpawnerRecord, output.particles.motionMode); p->offset = offsetof(EffectSpawnerRecord, output.particles.motionMode); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.memberId); p->offset = offsetof(EffectSpawnerRecord, output.particles.memberId); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_PARTICLE_SPRITE_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.spriteKind); p->putter = offsetof(EffectSpawnerRecord, output.particles.spriteKind); p->offset = offsetof(EffectSpawnerRecord, output.particles.spriteKind); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.stretchScale); p->putter = offsetof(EffectSpawnerRecord, output.particles.stretchScale); p->offset = offsetof(EffectSpawnerRecord, output.particles.stretchScale); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_WORD | WORD_SET_TURN_DIRECTION; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.fixedTurnDirection); p->putter = offsetof(EffectSpawnerRecord, output.particles.fixedTurnDirection); p->offset = offsetof(EffectSpawnerRecord, output.particles.fixedTurnDirection); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.turnRateRange); p->putter = offsetof(EffectSpawnerRecord, output.particles.turnRateRange); p->offset = offsetof(EffectSpawnerRecord, output.particles.turnRateRange); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, output.particles.randomAngle); p->putter = offsetof(EffectSpawnerRecord, output.particles.randomAngle); p->offset = offsetof(EffectSpawnerRecord, output.particles.randomAngle); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, kindFlag); p->offset = offsetof(EffectSpawnerRecord, kindFlag); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, placedMode); p->offset = offsetof(EffectSpawnerRecord, placedMode); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, soundId); p->putter = offsetof(SoundRecord, soundId); p->offset = offsetof(SoundRecord, soundId); p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, outerRange); p->putter = offsetof(SoundRecord, outerRange); p->offset = offsetof(SoundRecord, outerRange); p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, innerRange); p->putter = offsetof(SoundRecord, innerRange); p->offset = offsetof(SoundRecord, innerRange); p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, baseVolume); p->putter = offsetof(SoundRecord, baseVolume); p->offset = offsetof(SoundRecord, baseVolume); p->target = (PropertyTarget)GetOrCreateSoundParams; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptHoldingMemberEmptyMessage; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptHoldingMemberTwoVectorMessage; p->argCount = 6; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, targetId); p->offset = offsetof(EffectSpawnerRecord, targetId); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, messageRate); p->offset = offsetof(EffectSpawnerRecord, messageRate); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, radius); p->offset = offsetof(EffectSpawnerRecord, radius); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, bounce); p->offset = offsetof(EffectSpawnerRecord, bounce); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, friction); p->offset = offsetof(EffectSpawnerRecord, friction); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(EffectSpawnerRecord, kindFlag); p->offset = offsetof(EffectSpawnerRecord, kindFlag); p->target = (PropertyTarget)GetOwnedSpawnRecord; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptMemberGroupEmptyMessage; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptMemberGroupTwoVectorMessage; p->argCount = 6; p++;
    // Lights.
    p->type = ARG_WORD | WORD_SET_LIGHT_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(Light, mode); p->putter = (sptr)SetLightKind; p->offset = (sptr)SetLightKind; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, hsv); p->putter = (sptr)SetLightColor; p->offset = offsetof(Light, hsv); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, secondLevel); p->putter = (sptr)SetLightSecondLevel; p->offset = offsetof(Light, secondLevel); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, thirdLevel); p->putter = (sptr)SetLightThirdLevel; p->offset = offsetof(Light, thirdLevel); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, firstAngle); p->putter = (sptr)SetLightFirstAngle; p->offset = offsetof(Light, firstAngle); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, secondAngle); p->putter = (sptr)SetLightSecondAngle; p->offset = offsetof(Light, secondAngle); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, thirdAngle); p->putter = (sptr)SetLightThirdAngle; p->offset = offsetof(Light, thirdAngle); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(Light, givenDirection); p->putter = (sptr)SetLightDirection; p->offset = (sptr)SetLightDirection; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(Light, value); p->putter = (sptr)SetLightValue; p->offset = (sptr)SetLightValue; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(Light, value); p->putter = (sptr)SetLightValue; p->offset = (sptr)SetLightValue; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Light, sortKey); p->putter = offsetof(Light, sortKey); p->offset = offsetof(Light, sortKey); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, range); p->putter = (sptr)SetLightRange; p->offset = offsetof(Light, range); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, outerAngle); p->putter = (sptr)SetLightOuterAngle; p->offset = offsetof(Light, outerAngle); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, innerAngle); p->putter = (sptr)SetLightInnerAngle; p->offset = offsetof(Light, innerAngle); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Light, upVector); p->putter = (sptr)SetLightUpVector; p->offset = offsetof(Light, upVector); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetLightSecondLevel; p->putter = (sptr)SetLightOuterLevels; p->offset = (sptr)SetLightOuterLevels; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetLightColorRgb; p->putter = (sptr)SetLightColorRgb; p->offset = (sptr)SetLightColorRgb; p++;
    p->type = ARG_BOOL; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_FLOAT; p->flags = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(StateGraph, armed); p++;
    // State walkers.
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CreateScriptStateWalker; p->argCount = 3; p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD; p->getter = offsetof(StateWalker, object); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetStateWalkerTargetKey; p->putter = (sptr)SetStateWalkerTarget; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetStateWalkerCurrentKey; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetStateWalkerNextKey; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(StateWalker, speed); p->putter = (sptr)SetStateWalkerSpeed; p++;
    p->type = ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(StateWalker, player); p++;
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)TeleportStateWalker; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DestroyScriptStateWalker; p->argCount = 0; p++;
    p->type = ARG_OBJECT | CLASS_STATE_GRAPH; p->flags = PROP_GET_FIELD; p->getter = offsetof(StateWalker, owner); p++;
    p->type = ARG_BOOL; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(World, musicOn); p->intValue = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(World, musicVolume); p->floatValue = 1.0f; p++;
    // The world: lighting, the current camera, sound levels, values, the assist controller, coins
    // and extra lives, world sounds and IOP channel settings.
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(World, lightingParamA); p->putter = (sptr)SetWorldLightingParamA; p->offset = offsetof(World, lightingParamA); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(World, lightingParamB); p->putter = (sptr)SetWorldLightingParamB; p->offset = offsetof(World, lightingParamB); p++;
    p->type = ARG_NONE; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(World, fillColor); p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SnapCurrentCameraFieldOfView; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraNearDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFarDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogNear; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogFar; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogStrength; p++;
    p->type = ARG_NONE; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraFogColor; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetCurrentCameraDistanceScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(World, deadlineTime); p->putter = offsetof(World, deadlineTime); p->offset = offsetof(World, deadlineTime); p->floatValue = 15.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(World, timerDuration); p->putter = offsetof(World, timerDuration); p->offset = offsetof(World, timerDuration); p->floatValue = 180.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(World, soundLevel); p->putter = (sptr)SetWorldSoundLevel; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(World, value); p->putter = (sptr)SetWorldValueAndTarget; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(World, valueTarget); p->putter = (sptr)SetWorldValueTarget; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(AssistController, bonusCoinsMin); p->putter = offsetof(AssistController, bonusCoinsMin); p->offset = offsetof(AssistController, bonusCoinsMin); p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(AssistController, bonusCoinsMax); p->putter = offsetof(AssistController, bonusCoinsMax); p->offset = offsetof(AssistController, bonusCoinsMax); p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(AssistController, coinsMin); p->putter = offsetof(AssistController, coinsMin); p->offset = offsetof(AssistController, coinsMin); p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(AssistController, coinsMax); p->putter = offsetof(AssistController, coinsMax); p->offset = offsetof(AssistController, coinsMax); p->target = (PropertyTarget)GetAssistController; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ScatterScriptRandomCoins; p->argCount = 3; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetScriptAssistLevel; p->putter = (sptr)SetScriptAssistLevel; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetScriptExtraLifeMeter; p->putter = (sptr)SetScriptExtraLifeMeter; p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)AddWorldSoundEntry; p->offset = (sptr)AddWorldSoundEntry; p++;
    p->type = ARG_PAIR; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetLastWorldSoundEntryDistance; p->offset = (sptr)SetLastWorldSoundEntryDistance; p++;
    p->type = ARG_PAIR; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)SetLastWorldSoundEntryInterval; p->offset = (sptr)SetLastWorldSoundEntryInterval; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptIopChannel2Setting; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptIopChannel2Setting; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PopScriptIopChannel2Setting; p->argCount = 0; p++;
    // The saved game (levels, episodes, keys, vaults, sprints, completion), screen elements, the
    // pause menu, voices, sound levels, pad select, world flags, lives and charms.
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptLevelVisited; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptKeyFound; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptVaultOpened; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptSprintBeaten; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptKeyUnlocked; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptVaultUnlocked; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptSprintUnlocked; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptEntrySlotValue; p->argCount = 3; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptEntrySlotValue; p->argCount = 2; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptEpisodeVisited; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IsScriptBossBeaten; p->argCount = 1; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RecomputeScriptSaveCompletion; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetHasStreamVoice; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PopScriptActiveSequenceElement; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ShowScriptPauseMenuPageWith; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ShowScriptLetterbox; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)HideScriptLetterbox; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(World, coinsEnabled); p->putter = offsetof(World, coinsEnabled); p->offset = offsetof(World, coinsEnabled); p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptSoundLevel; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RemoveScriptSoundLevel; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptMusicParam; p->argCount = 2; p++;
    p->type = ARG_INT; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptMusicParam; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReadBackScriptMusicParam; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AcquireScriptPadSelectFlag; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReleaseScriptPadSelectFlag; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)DisallowScriptVaultRewardBit; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AllowScriptVaultRewardBit; p->argCount = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetSavedLuckyCharms; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetSavedLives; p++;
    // Cameras: placement, zoom, clip and fog, value stack, snaps, view tests and camera shots.
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, position); p->putter = (sptr)SetCameraPosition; p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, rotationMatrix); p->putter = (sptr)SetCameraOrientation; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, fieldOfView); p->putter = (sptr)SnapCameraFieldOfView; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Camera, fieldOfViewGoal); p->putter = offsetof(Camera, fieldOfViewGoal); p++;
    p->type = ARG_RAMP_PROFILE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Camera, fieldOfViewRamp); p->putter = offsetof(Camera, fieldOfViewRamp); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, nearDistance); p->putter = (sptr)SetCameraNearDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, farDistance); p->putter = (sptr)SetCameraFarDistance; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, fogNear); p->putter = (sptr)SetCameraFogNear; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, fogFar); p->putter = (sptr)SetCameraFogFar; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, fogStrength); p->putter = (sptr)SetCameraFogStrength; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Camera, distanceScale); p->putter = (sptr)SetCameraDistanceScale; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptCameraStackValue; p->argCount = 1; p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_TARGET_MODE; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PopScriptCameraStackValue; p->argCount = 0; p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_TARGET_MODE; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PeekScriptCameraStackValue; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCameraControllerSettings; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptCameraShake; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RequestScriptPlainCameraSnap; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptSphereInCameraView; p->argCount = 3; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(CameraShot, id); p++;
    p->type = ARG_VECTOR; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(CameraShot, anchor); p++;
    p->type = ARG_VECTOR; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(CameraShot, forwardHint); p++;
    p->type = ARG_VECTOR; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(CameraShot, upHint); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PushScriptObjectCameraController; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RemoveScriptObjectCameraController; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(SkyDome, followHeight); p->putter = offsetof(SkyDome, followHeight); p->offset = offsetof(SkyDome, followHeight); p++;
    p->type = ARG_WORD | WORD_SET_HIT_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ContactHazard, rec.hitKind); p->putter = offsetof(ContactHazard, rec.hitKind); p->offset = offsetof(ContactHazard, rec.hitKind); p++;
    // Hazards' return points, flagged object ids and clue bottles.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION | PROP_IN_TARGET; p->offset = (sptr)AddTrackedKey; p->target = (PropertyTarget)GetHazardReturnPoints; p++;
    p->type = ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)AddTrackedNode; p->target = (PropertyTarget)GetHazardReturnPoints; p++;
    p->type = ARG_OBJECT | CLASS_OBJECT; p->flags = PROP_SET_FUNCTION | PROP_IN_TARGET; p->putter = (sptr)RemoveTrackedNode; p->target = (PropertyTarget)GetHazardReturnPoints; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptTrackedNodes; p->argCount = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ContactHazard, rec.unusedProperty); p->putter = offsetof(ContactHazard, rec.unusedProperty); p->offset = offsetof(ContactHazard, rec.unusedProperty); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ContactHazard, rec.dropsPlayer); p->putter = offsetof(ContactHazard, rec.dropsPlayer); p->offset = offsetof(ContactHazard, rec.dropsPlayer); p++;
    p->type = ARG_WORD | WORD_SET_ATTACK_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(AimSpot, attackMask); p->putter = offsetof(AimSpot, attackMask); p->offset = offsetof(AimSpot, attackMask); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(AimSpot, radius); p->putter = offsetof(AimSpot, radius); p->offset = offsetof(AimSpot, radius); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(AimSpot, enabled); p->putter = offsetof(AimSpot, enabled); p->offset = offsetof(AimSpot, enabled); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSignalRepeaterTriggerId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddSignalRepeaterAnimationId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetSignalRepeaterArrivalId; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CollectScriptClueBottle; p->argCount = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ClueBottle, halfCycle); p->putter = offsetof(ClueBottle, halfCycle); p->offset = offsetof(ClueBottle, halfCycle); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetClueBottleFound; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(ConveyorBelt, speed); p->putter = (sptr)SetConveyorBeltSpeed; p->offset = (sptr)SetConveyorBeltSpeed; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(TargetPoint, circleRadius); p->putter = offsetof(TargetPoint, circleRadius); p->offset = offsetof(TargetPoint, circleRadius); p->floatValue = 50.0f; p++;
    p->type = ARG_WORD | WORD_SET_SNEAK_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(TargetPoint, sneakMode); p->putter = offsetof(TargetPoint, sneakMode); p->offset = offsetof(TargetPoint, sneakMode); p->intValue = PLAYER_CONTEXT_MODE_SNEAK; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetPoint, sneakUsesCameraZone); p->putter = offsetof(TargetPoint, sneakUsesCameraZone); p->offset = offsetof(TargetPoint, sneakUsesCameraZone); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(TargetPoint, targetId); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetPoint, revealsPlayer); p->putter = offsetof(TargetPoint, revealsPlayer); p->offset = offsetof(TargetPoint, revealsPlayer); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetPoint, maxHeightAbove); p->putter = offsetof(TargetPoint, maxHeightAbove); p->offset = offsetof(TargetPoint, maxHeightAbove); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetPoint, skipsTargetMemo); p->putter = offsetof(TargetPoint, skipsTargetMemo); p->offset = offsetof(TargetPoint, skipsTargetMemo); p++;
    p->type = ARG_WORD | WORD_SET_SNEAK_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(TargetCurve, sneakMode); p->putter = offsetof(TargetCurve, sneakMode); p->offset = offsetof(TargetCurve, sneakMode); p->intValue = PLAYER_CONTEXT_MODE_SNEAK; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetCurve, sneakUsesCameraZone); p->putter = offsetof(TargetCurve, sneakUsesCameraZone); p->offset = offsetof(TargetCurve, sneakUsesCameraZone); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(TargetCurve, targetId); p++;
    p->type = ARG_WORD | WORD_SET_CURVE_OPEN_ENDS; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetCurve, openEnds); p->putter = offsetof(TargetCurve, openEnds); p->offset = offsetof(TargetCurve, openEnds); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetCurve, revealsPlayer); p->putter = offsetof(TargetCurve, revealsPlayer); p->offset = offsetof(TargetCurve, revealsPlayer); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetCurve, maxHeightAbove); p->putter = offsetof(TargetCurve, maxHeightAbove); p->offset = offsetof(TargetCurve, maxHeightAbove); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TargetCurve, skipsTargetMemo); p->putter = offsetof(TargetCurve, skipsTargetMemo); p->offset = offsetof(TargetCurve, skipsTargetMemo); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Barrel, ringRadius); p->putter = offsetof(Barrel, ringRadius); p->offset = offsetof(Barrel, ringRadius); p->floatValue = 50.0f; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Barrel, heldLimit); p->putter = offsetof(Barrel, heldLimit); p->offset = offsetof(Barrel, heldLimit); p->intValue = 10; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Barrel, maxHeightAbove); p->putter = offsetof(Barrel, maxHeightAbove); p->offset = offsetof(Barrel, maxHeightAbove); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Climbable, sideAxis); p->putter = offsetof(Climbable, sideAxis); p->offset = offsetof(Climbable, sideAxis); p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Climbable, grabSound); p->putter = offsetof(Climbable, grabSound); p->offset = offsetof(Climbable, grabSound); p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Climbable, releaseSound); p->putter = offsetof(Climbable, releaseSound); p->offset = offsetof(Climbable, releaseSound); p++;
    p->type = ARG_WORD | WORD_SET_PATH_DIRECTION; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Climbable, climbFlip); p->putter = offsetof(Climbable, climbFlip); p->offset = offsetof(Climbable, climbFlip); p++;
    p->type = ARG_FUNCTION; p->flags = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Climbable, skipsTargetMemo); p->putter = offsetof(Climbable, skipsTargetMemo); p->offset = offsetof(Climbable, skipsTargetMemo); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Climbable, steerGuideId); p++;
    p->type = ARG_OBJECT | CLASS_PATH_CURVE_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Climbable, steerGuide); p->putter = offsetof(Climbable, steerGuide); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Climbable, maxHeightAbove); p->putter = offsetof(Climbable, maxHeightAbove); p->offset = offsetof(Climbable, maxHeightAbove); p++;
    // Agents: paths, attack angles, state clips, targets, squads; flashlight guards.
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Agent, pathGraphId); p->putter = (sptr)SetAgentPathGraphId; p->offset = offsetof(Agent, pathGraphId); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, attackRange); p->putter = offsetof(Agent, attackRange); p->offset = offsetof(Agent, attackRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, attackCooldownMin); p->putter = offsetof(Agent, attackCooldownMin); p->offset = offsetof(Agent, attackCooldownMin); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FUNCTION; p->getter = offsetof(Agent, attackAngleLimit); p->putter = offsetof(Agent, attackAngleLimit); p->offset = (sptr)SetAgentAttackAngleDegrees; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAgentStateClipId; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAgentStateClip; p->argCount = 2; p++;
    p->type = ARG_OBJECT | CLASS_ANIMATION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)GetScriptAgentStateClip; p->argCount = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, fadeDelay); p->putter = offsetof(Agent, fadeDelay); p->offset = offsetof(Agent, fadeDelay); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptAgentClipGroup; p->method = 0; p->argCount = 4; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptAgentAttackPart; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptAgentExtraClip; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ForceScriptAgentState; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAgentSecondaryClipId; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, hitsLeft); p->putter = offsetof(Agent, hitsLeft); p->offset = offsetof(Agent, hitsLeft); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, hurtSteers); p->putter = offsetof(Agent, hurtSteers); p->offset = offsetof(Agent, hurtSteers); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)LeapScriptAgentToPathPoint; p->argCount = 0; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, leapFractionRange); p->putter = offsetof(Agent, leapFractionRange); p->offset = offsetof(Agent, leapFractionRange); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, facingHeld); p->putter = offsetof(Agent, facingHeld); p->offset = offsetof(Agent, facingHeld); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, secondaryTargetKey); p->putter = offsetof(Agent, secondaryTargetKey); p->offset = offsetof(Agent, secondaryTargetKey); p++;
    p->type = ARG_OBJECT | CLASS_COLLIDER; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)StoreAgentTarget; p->putter = (sptr)SetAgentSecondaryTarget; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, repicksSecondaryTarget); p->putter = offsetof(Agent, repicksSecondaryTarget); p->offset = offsetof(Agent, repicksSecondaryTarget); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, usesPitch); p->putter = offsetof(Agent, usesPitch); p->offset = offsetof(Agent, usesPitch); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, pitchAimLift); p->putter = offsetof(Agent, pitchAimLift); p->offset = offsetof(Agent, pitchAimLift); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, chaseTurnCoefficients); p->putter = offsetof(Agent, chaseTurnCoefficients); p->offset = offsetof(Agent, chaseTurnCoefficients); p++;
    p->type = ARG_WORD | WORD_SET_PATROL_RETURN_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, patrolReturnMode); p->putter = offsetof(Agent, patrolReturnMode); p->offset = offsetof(Agent, patrolReturnMode); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptAgentPatrolClip; p->argCount = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, coinDropCount); p->putter = offsetof(Agent, coinDropCount); p->offset = offsetof(Agent, coinDropCount); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, coinDropOffset); p->putter = offsetof(Agent, coinDropOffset); p->offset = offsetof(Agent, coinDropOffset); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, coinDropKeepsCountdowns); p->putter = offsetof(Agent, coinDropKeepsCountdowns); p->offset = offsetof(Agent, coinDropKeepsCountdowns); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetAgentMemberGroupId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetAgentProjectilePoolId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Agent, startPhase); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, pushTurnFraction); p->putter = offsetof(Agent, pushTurnFraction); p->offset = offsetof(Agent, pushTurnFraction); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, fadesOut); p->putter = offsetof(Agent, fadesOut); p->offset = offsetof(Agent, fadesOut); p++;
    p->type = ARG_WORD | WORD_SET_AGENT_STATE; p->flags = PROP_GET_FIELD; p->getter = offsetof(Agent, state); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, ignoresAttackGrace); p->putter = offsetof(Agent, ignoresAttackGrace); p->offset = offsetof(Agent, ignoresAttackGrace); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)IsAgentNearPathEnd; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, tauntDelayRange); p->putter = offsetof(Agent, tauntDelayRange); p->offset = offsetof(Agent, tauntDelayRange); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, turnsToPush); p->putter = offsetof(Agent, turnsToPush); p->offset = offsetof(Agent, turnsToPush); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, groundFriction); p->putter = offsetof(Agent, groundFriction); p->offset = offsetof(Agent, groundFriction); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, requestsBlocked); p->putter = offsetof(Agent, requestsBlocked); p->offset = offsetof(Agent, requestsBlocked); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Agent, alignsToFloor); p->putter = offsetof(Agent, alignsToFloor); p->offset = offsetof(Agent, alignsToFloor); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddGuardSquadMemberId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddGuardSquadSearchSpotId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, reachRadius); p->putter = offsetof(FlashlightGuard, reachRadius); p->offset = offsetof(FlashlightGuard, reachRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, reachHeight); p->putter = offsetof(FlashlightGuard, reachHeight); p->offset = offsetof(FlashlightGuard, reachHeight); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, closeRadius); p->putter = offsetof(FlashlightGuard, closeRadius); p->offset = offsetof(FlashlightGuard, closeRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, closeHeight); p->putter = offsetof(FlashlightGuard, closeHeight); p->offset = offsetof(FlashlightGuard, closeHeight); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, closeZoneId); p->putter = offsetof(FlashlightGuard, closeZoneId); p->offset = offsetof(FlashlightGuard, closeZoneId); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(FlashlightGuard, beamId); p++;
    p->type = ARG_OBJECT | CLASS_FLASHLIGHT_BEAM; p->flags = PROP_GET_FIELD; p->getter = offsetof(FlashlightGuard, beam); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptFlashlightGuardLookId; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, alwaysSees); p->putter = offsetof(FlashlightGuard, alwaysSees); p->offset = offsetof(FlashlightGuard, alwaysSees); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, blinded); p->putter = offsetof(FlashlightGuard, blinded); p->offset = offsetof(FlashlightGuard, blinded); p++;
    p->type = ARG_WORD | WORD_SET_FLASHLIGHT_SIGHT_FLAGS; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, sightFlags); p->putter = offsetof(FlashlightGuard, sightFlags); p->offset = offsetof(FlashlightGuard, sightFlags); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(FlashlightGuard, bindingKey); p->putter = offsetof(FlashlightGuard, bindingKey); p->offset = offsetof(FlashlightGuard, bindingKey); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddFlashlightGuardExcludedId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(TurningCollider, probeDepth); p->floatValue = 35.0f; p++;
    // Turning colliders and explosives.
    p->type = ARG_FLOAT; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->putter = (sptr)ScaleTurningColliderRamp; p->offset = (sptr)ScaleTurningColliderRamp; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(TurningCollider, gravityScale); p->putter = (sptr)SetTurningColliderGravityScale; p->offset = (sptr)SetTurningColliderGravityScale; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, blastRadius); p->putter = offsetof(Explosive, blastRadius); p->offset = offsetof(Explosive, blastRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, playerBlastRadius); p->putter = offsetof(Explosive, playerBlastRadius); p->offset = offsetof(Explosive, playerBlastRadius); p++;
    p->type = ARG_WORD | WORD_SET_EXPLOSIVE_CONTACT_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, contactMode); p->putter = offsetof(Explosive, contactMode); p->offset = offsetof(Explosive, contactMode); p++;
    p->type = ARG_WORD | WORD_SET_EXPLOSIVE_POSE_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, poseMode); p->putter = offsetof(Explosive, poseMode); p->offset = offsetof(Explosive, poseMode); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, contactBlast); p->putter = offsetof(Explosive, contactBlast); p->offset = offsetof(Explosive, contactBlast); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, pushStrength); p->putter = offsetof(Explosive, pushStrength); p->offset = offsetof(Explosive, pushStrength); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, maxMass); p->putter = offsetof(Explosive, maxMass); p->offset = offsetof(Explosive, maxMass); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, massRange); p->putter = offsetof(Explosive, massRange); p->offset = offsetof(Explosive, massRange); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, blastStrength); p->putter = offsetof(Explosive, blastStrength); p->offset = offsetof(Explosive, blastStrength); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)StartScriptExplosiveCountdown; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DetonateScriptExplosive; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, announceBlast); p->putter = offsetof(Explosive, announceBlast); p->offset = offsetof(Explosive, announceBlast); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, selectable); p->putter = offsetof(Explosive, selectable); p->offset = offsetof(Explosive, selectable); p++;
    p->type = ARG_WORD | WORD_SET_HIT_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, hitKind); p->putter = offsetof(Explosive, hitKind); p->offset = offsetof(Explosive, hitKind); p++;
    p->type = ARG_SOUND_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, soundId); p->putter = offsetof(SoundRecord, soundId); p->offset = offsetof(SoundRecord, soundId); p->target = (PropertyTarget)GetExplosiveBlastSound; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, outerRange); p->putter = offsetof(SoundRecord, outerRange); p->offset = offsetof(SoundRecord, outerRange); p->target = (PropertyTarget)GetExplosiveBlastSound; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, innerRange); p->putter = offsetof(SoundRecord, innerRange); p->offset = offsetof(SoundRecord, innerRange); p->target = (PropertyTarget)GetExplosiveBlastSound; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(SoundRecord, baseVolume); p->putter = offsetof(SoundRecord, baseVolume); p->offset = offsetof(SoundRecord, baseVolume); p->target = (PropertyTarget)GetExplosiveBlastSound; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, settleSpeed); p->putter = offsetof(Explosive, settleSpeed); p->offset = offsetof(Explosive, settleSpeed); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Explosive, tracksAimSpots); p->offset = offsetof(Explosive, tracksAimSpots); p++;
    // The player: ground, hold, paths, scripted control, stun, explosive hat, probes, walker
    // activation, aim blend grid.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)LaunchScriptPlayerOnArc; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DropScriptPlayerFromHold; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)IgnoreScriptPlayerArgument; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Player, trailEnabled); p->putter = offsetof(Player, trailEnabled); p->offset = offsetof(Player, trailEnabled); p++;
    p->type = ARG_WORD | WORD_SET_PATH_DIRECTION; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Player, padSelectMode); p->putter = (sptr)SetPlayerPadSelectMode; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPlayerPath; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPlayerScripted; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptStunActive; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DropScriptPlayerExplosiveHat; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Player, binocucomBlocked); p->putter = offsetof(Player, binocucomBlocked); p->offset = offsetof(Player, binocucomBlocked); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(Player, probeContactsDisabled); p->putter = (sptr)SetPlayerProbeContactsDisabled; p->offset = offsetof(Player, probeContactsDisabled); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptPlayerWalkerActivation; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptPlayerFirstActivation; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptPlayerSecondActivation; p->argCount = 1; p++;
    p->type = ARG_WORD | 0x30; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(AimBlendGrid, unusedWordProperty); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(AimBlendGrid, rootObjectId); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(AimBlendGrid, sampledObjectId); p++;
    p->type = ARG_WORD | WORD_SET_ATTACK_KIND; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(AimBlendGrid, attackMask); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAimBlendGridVector; p->method = 0; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptAimBlendGridVectorFlagged; p->method = 0; p->argCount = 3; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, wanderRadius); p->putter = offsetof(Rat, wanderRadius); p->offset = offsetof(Rat, wanderRadius); p->floatValue = 500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, wanderSpeed); p->putter = offsetof(Rat, wanderSpeed); p->offset = offsetof(Rat, wanderSpeed); p->floatValue = 500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, wanderFrameStep); p->putter = offsetof(Rat, wanderFrameStep); p->offset = offsetof(Rat, wanderFrameStep); p->floatValue = 15.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, fleeSpeed); p->putter = offsetof(Rat, fleeSpeed); p->offset = offsetof(Rat, fleeSpeed); p->floatValue = 1000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, wanderFrameStep); p->putter = offsetof(Rat, wanderFrameStep); p->offset = offsetof(Rat, wanderFrameStep); p->floatValue = 15.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, neighborRadius); p->putter = offsetof(Rat, neighborRadius); p->offset = offsetof(Rat, neighborRadius); p->floatValue = 3000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Rat, idleTimeMin); p->putter = offsetof(Rat, idleTimeMin); p->offset = offsetof(Rat, idleTimeMin); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rat, upwardPush); p->putter = offsetof(Rat, upwardPush); p->offset = offsetof(Rat, upwardPush); p->floatValue = 300.0f; p++;
    p->type = ARG_WORD | WORD_SET_RAT_STATE; p->flags = PROP_GET_FIELD; p->getter = offsetof(Rat, state); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Rat, coinDropCount); p->putter = offsetof(Rat, coinDropCount); p->offset = offsetof(Rat, coinDropCount); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Rat, coinDropKeepsCountdowns); p->putter = offsetof(Rat, coinDropKeepsCountdowns); p->offset = offsetof(Rat, coinDropKeepsCountdowns); p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(ChainLink, bendStiffness); p->floatValue = 50.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(ChainLink, drag); p->floatValue = 25.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(ChainLink, relDrag); p->intValue = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(ChainLink, maxBend); p->floatValue = 3.5f; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(ChainLink, iterations); p->intValue = 1; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChainLink, gravity); p->putter = offsetof(ChainLink, gravity); p->offset = offsetof(ChainLink, gravity); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChainLink, headSwings); p->putter = offsetof(ChainLink, headSwings); p->offset = offsetof(ChainLink, headSwings); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChainLink, tipOffset); p->putter = offsetof(ChainLink, tipOffset); p->offset = offsetof(ChainLink, tipOffset); p++;
    // Chest hunt managers.
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetChestHuntChestTemplateId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetChestHuntCrabTemplateId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetChestHuntSubmarineId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetChestHuntTargetId; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendChestHuntTubeId; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, chestLimit.value[0]); p->putter = offsetof(TuningBlends, chestLimit.value[0]); p->offset = offsetof(TuningBlends, chestLimit.value[0]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, chestLimit.value[1]); p->offset = offsetof(TuningBlends, chestLimit.value[1]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, chestLimit.q); p->putter = offsetof(TuningBlends, chestLimit.q); p->offset = offsetof(TuningBlends, chestLimit.q); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabLimit.value[0]); p->putter = offsetof(TuningBlends, crabLimit.value[0]); p->offset = offsetof(TuningBlends, crabLimit.value[0]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabLimit.value[1]); p->offset = offsetof(TuningBlends, crabLimit.value[1]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabLimit.q); p->putter = offsetof(TuningBlends, crabLimit.q); p->offset = offsetof(TuningBlends, crabLimit.q); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, chestDelay.value[0]); p->putter = offsetof(TuningBlends, chestDelay.value[0]); p->offset = offsetof(TuningBlends, chestDelay.value[0]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, chestDelay.value[2]); p->putter = offsetof(TuningBlends, chestDelay.value[2]); p->offset = offsetof(TuningBlends, chestDelay.value[2]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, chestDelay.q); p->putter = offsetof(TuningBlends, chestDelay.q); p->offset = offsetof(TuningBlends, chestDelay.q); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabDelay.value[0]); p->putter = offsetof(TuningBlends, crabDelay.value[0]); p->offset = offsetof(TuningBlends, crabDelay.value[0]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabDelay.value[2]); p->putter = offsetof(TuningBlends, crabDelay.value[2]); p->offset = offsetof(TuningBlends, crabDelay.value[2]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabDelay.q); p->putter = offsetof(TuningBlends, crabDelay.q); p->offset = offsetof(TuningBlends, crabDelay.q); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabSpeed.value[0]); p->putter = offsetof(TuningBlends, crabSpeed.value[0]); p->offset = offsetof(TuningBlends, crabSpeed.value[0]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabSpeed.value[1]); p->putter = offsetof(TuningBlends, crabSpeed.value[1]); p->offset = offsetof(TuningBlends, crabSpeed.value[1]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabSpeed.q); p->putter = offsetof(TuningBlends, crabSpeed.q); p->offset = offsetof(TuningBlends, crabSpeed.q); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabTurn.value[0]); p->putter = offsetof(TuningBlends, crabTurn.value[0]); p->offset = offsetof(TuningBlends, crabTurn.value[0]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabTurn.value[1]); p->putter = offsetof(TuningBlends, crabTurn.value[1]); p->offset = offsetof(TuningBlends, crabTurn.value[1]); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(TuningBlends, crabTurn.q); p->putter = offsetof(TuningBlends, crabTurn.q); p->offset = offsetof(TuningBlends, crabTurn.q); p->target = (PropertyTarget)GetChestHuntManagerPose; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, spawnCenter); p->putter = offsetof(ChestHuntManager, spawnCenter); p->offset = offsetof(ChestHuntManager, spawnCenter); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, innerRadius); p->putter = offsetof(ChestHuntManager, innerRadius); p->offset = offsetof(ChestHuntManager, innerRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, spawnRadius); p->putter = offsetof(ChestHuntManager, spawnRadius); p->offset = offsetof(ChestHuntManager, spawnRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, offsetRadius); p->putter = offsetof(ChestHuntManager, offsetRadius); p->offset = offsetof(ChestHuntManager, offsetRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, yScale); p->putter = offsetof(ChestHuntManager, yScale); p->offset = offsetof(ChestHuntManager, yScale); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, spawnHeight); p->putter = offsetof(ChestHuntManager, spawnHeight); p->offset = offsetof(ChestHuntManager, spawnHeight); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, chestTotal); p->offset = offsetof(ChestHuntManager, chestTotal); p++;
    p->type = ARG_WORD | WORD_SET_CHEST_HUNT_VARIANT; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, entryVariant); p->offset = offsetof(ChestHuntManager, entryVariant); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, poseIndex); p->putter = offsetof(ChestHuntManager, poseIndex); p->offset = offsetof(ChestHuntManager, poseIndex); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChestHuntManager, assistCurve); p->putter = offsetof(ChestHuntManager, assistCurve); p->offset = offsetof(ChestHuntManager, assistCurve); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Submarine, speedScale); p->putter = offsetof(Submarine, speedScale); p->offset = offsetof(Submarine, speedScale); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Crab, offsetWaitMin); p->putter = offsetof(Crab, offsetWaitMin); p->offset = offsetof(Crab, offsetWaitMin); p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(TreasureChest, hitLimit); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TreasureChest, hitInterval); p->putter = offsetof(TreasureChest, hitInterval); p->offset = offsetof(TreasureChest, hitInterval); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TreasureChest, recoverDelay); p->putter = offsetof(TreasureChest, recoverDelay); p->offset = offsetof(TreasureChest, recoverDelay); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(TreasureChest, scalePoly); p->putter = offsetof(TreasureChest, scalePoly); p->offset = offsetof(TreasureChest, scalePoly); p++;
    // Darts, collected items, shots and patrol stops.
    p->type = ARG_WORD | WORD_SET_DART_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Dart, state); p->putter = (sptr)SetDartState; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Dart, flightSpeed); p->putter = offsetof(Dart, flightSpeed); p->offset = offsetof(Dart, flightSpeed); p->floatValue = 2500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Dart, throwEventValue); p->putter = offsetof(Dart, throwEventValue); p->offset = offsetof(Dart, throwEventValue); p->floatValue = 20.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Dart, landEventValue); p->putter = offsetof(Dart, landEventValue); p->offset = offsetof(Dart, landEventValue); p->floatValue = 30.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Dart, fadeOutTime); p->putter = offsetof(Dart, fadeOutTime); p->offset = offsetof(Dart, fadeOutTime); p->floatValue = 1.5f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Dart, delay); p->putter = offsetof(Dart, delay); p->offset = offsetof(Dart, delay); p->floatValue = 10.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(DartShooter, templateId); p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(DartShooter, objectCount); p->intValue = 5; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(DartShooter, acquireDelay); p->putter = offsetof(DartShooter, acquireDelay); p->offset = offsetof(DartShooter, acquireDelay); p->floatValue = 1.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(DartShooter, throwHeight); p->putter = offsetof(DartShooter, throwHeight); p->offset = offsetof(DartShooter, throwHeight); p->floatValue = 20.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddDartShooterItem; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptCollectedItems; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)CollectScriptItem; p->argCount = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(ExplosiveShot, initialSpeed); p->putter = offsetof(ExplosiveShot, initialSpeed); p->offset = offsetof(ExplosiveShot, initialSpeed); p->floatValue = 800.0f; p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ExplosiveShot, anchorObject); p->putter = offsetof(ExplosiveShot, anchorObject); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ExplosiveShot, anchorOffset); p->putter = offsetof(ExplosiveShot, anchorOffset); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ExplosiveShot, ready); p->putter = offsetof(ExplosiveShot, ready); p->offset = offsetof(ExplosiveShot, ready); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptShotIgnoredId; p->method = 0; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptShotIgnoredKind; p->method = 0; p->argCount = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SteeredShot, glideSpeed); p->putter = offsetof(SteeredShot, glideSpeed); p->offset = offsetof(SteeredShot, glideSpeed); p->floatValue = 2000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SteeredShot, turnRate); p->putter = offsetof(SteeredShot, turnRate); p->offset = offsetof(SteeredShot, turnRate); p->floatValue = 5000.0f; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(SteeredShot, goalVelocity); p->putter = offsetof(SteeredShot, goalVelocity); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(SteeredShot, glideSpeed); p->putter = offsetof(SteeredShot, glideSpeed); p->offset = offsetof(SteeredShot, glideSpeed); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SteeredShot, turnRate); p->putter = offsetof(SteeredShot, turnRate); p->offset = offsetof(SteeredShot, turnRate); p->floatValue = 1500.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(SteeredShot, bankScale); p->putter = offsetof(SteeredShot, bankScale); p->offset = offsetof(SteeredShot, bankScale); p->floatValue = 1.0f; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(SteeredShot, goalVelocity); p->putter = offsetof(SteeredShot, goalVelocity); p->offset = offsetof(SteeredShot, goalVelocity); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(LeapTargetPoint, radius); p->putter = offsetof(LeapTargetPoint, radius); p->offset = offsetof(LeapTargetPoint, radius); p->floatValue = 100.0f; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->offset = offsetof(LeapTargetPoint, targetId); p->intValue = -1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PatrolStop, stateDuration); p->putter = offsetof(PatrolStop, stateDuration); p->offset = offsetof(PatrolStop, stateDuration); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PatrolStop, groupId); p->offset = offsetof(PatrolStop, groupId); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptPatrolStopWalkerTarget; p->method = 0; p->argCount = 4; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ConeGuard, leashDistance); p->putter = offsetof(ConeGuard, leashDistance); p->offset = offsetof(ConeGuard, leashDistance); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ConeGuard, leashHeight); p->putter = offsetof(ConeGuard, leashHeight); p->offset = offsetof(ConeGuard, leashHeight); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ConeGuard, zoneId); p++;
    p->type = ARG_OBJECT | CLASS_ZONE_SHAPE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ConeGuard, zone); p->putter = offsetof(ConeGuard, zone); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ConeGuard, nearRange); p->putter = offsetof(ConeGuard, nearRange); p->offset = offsetof(ConeGuard, nearRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ConeGuard, farAngle); p->putter = offsetof(ConeGuard, farAngle); p->offset = offsetof(ConeGuard, farAngle); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ConeGuard, sightZoneId); p++;
    p->type = ARG_OBJECT | CLASS_ZONE_SHAPE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ConeGuard, sightZone); p->putter = offsetof(ConeGuard, sightZone); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ConeGuard, launched); p->putter = offsetof(ConeGuard, launched); p->offset = offsetof(ConeGuard, launched); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ConeGuard, disabled); p->putter = offsetof(ConeGuard, disabled); p->offset = offsetof(ConeGuard, disabled); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings); p->putter = offsetof(CameraZone, cameraSettings); p->offset = offsetof(CameraZone, cameraSettings); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.orbitPoly); p->putter = offsetof(CameraZone, cameraSettings.orbitPoly); p->offset = offsetof(CameraZone, cameraSettings.orbitPoly); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.orbitRange); p->putter = offsetof(CameraZone, cameraSettings.orbitRange); p->offset = offsetof(CameraZone, cameraSettings.orbitRange); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.orbitPoly[4]); p->putter = offsetof(CameraZone, cameraSettings.orbitPoly[4]); p->offset = offsetof(CameraZone, cameraSettings.orbitPoly[4]); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.orbitRange[2]); p->putter = offsetof(CameraZone, cameraSettings.orbitRange[2]); p->offset = offsetof(CameraZone, cameraSettings.orbitRange[2]); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.orbitPoly[8]); p->putter = offsetof(CameraZone, cameraSettings.orbitPoly[8]); p->offset = offsetof(CameraZone, cameraSettings.orbitPoly[8]); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.orbitRange[4]); p->putter = offsetof(CameraZone, cameraSettings.orbitRange[4]); p->offset = offsetof(CameraZone, cameraSettings.orbitRange[4]); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, frameAngleStepLimit); p->putter = offsetof(CameraZone, frameAngleStepLimit); p->offset = offsetof(CameraZone, frameAngleStepLimit); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.screenOffsetX); p->putter = offsetof(CameraZone, cameraSettings.screenOffsetX); p->offset = offsetof(CameraZone, cameraSettings.screenOffsetX); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.screenOffsetY); p->putter = offsetof(CameraZone, cameraSettings.screenOffsetY); p->offset = offsetof(CameraZone, cameraSettings.screenOffsetY); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.lookAheadBlend); p->putter = offsetof(CameraZone, cameraSettings.lookAheadBlend); p->offset = offsetof(CameraZone, cameraSettings.lookAheadBlend); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.turnRate); p->putter = offsetof(CameraZone, cameraSettings.turnRate); p->offset = offsetof(CameraZone, cameraSettings.turnRate); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.followSpeed); p->putter = offsetof(CameraZone, cameraSettings.followSpeed); p->offset = offsetof(CameraZone, cameraSettings.followSpeed); p++;
    // Camera zones and followers.
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(CameraZone, cameraSettings.lookScaleX); p->putter = (sptr)SetCameraZoneLookScale; p->offset = (sptr)SetCameraZoneLookScale; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.lookScaleX); p->putter = offsetof(CameraZone, cameraSettings.lookScaleX); p->offset = offsetof(CameraZone, cameraSettings.lookScaleX); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, usesCylindricalFrame); p->putter = offsetof(CameraZone, usesCylindricalFrame); p->offset = offsetof(CameraZone, usesCylindricalFrame); p++;
    p->type = ARG_WORD | WORD_SET_FOLLOW_CAMERA_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, orbitFlags); p->putter = offsetof(CameraZone, orbitFlags); p->offset = offsetof(CameraZone, orbitFlags); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, holdEnabled); p->putter = offsetof(CameraZone, holdEnabled); p->offset = offsetof(CameraZone, holdEnabled); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, limitEnabled); p->putter = offsetof(CameraZone, limitEnabled); p->offset = offsetof(CameraZone, limitEnabled); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, controllerKindBase); p->putter = offsetof(CameraZone, controllerKindBase); p->offset = offsetof(CameraZone, controllerKindBase); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, updatesInAir); p->putter = offsetof(CameraZone, updatesInAir); p->offset = offsetof(CameraZone, updatesInAir); p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_ZONE_AXIS_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, axisMode); p->putter = offsetof(CameraZone, axisMode); p->offset = offsetof(CameraZone, axisMode); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, holdRampTime); p->putter = offsetof(CameraZone, holdRampTime); p->offset = offsetof(CameraZone, holdRampTime); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, holdSpeed); p->putter = offsetof(CameraZone, holdSpeed); p->offset = offsetof(CameraZone, holdSpeed); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, limitRampTime); p->putter = offsetof(CameraZone, limitRampTime); p->offset = offsetof(CameraZone, limitRampTime); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, limitSpeed); p->putter = offsetof(CameraZone, limitSpeed); p->offset = offsetof(CameraZone, limitSpeed); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, snapsCamera); p->putter = offsetof(CameraZone, snapsCamera); p->offset = offsetof(CameraZone, snapsCamera); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, zoomOverride); p->putter = offsetof(CameraZone, zoomOverride); p->offset = offsetof(CameraZone, zoomOverride); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, skipsGeometryPush); p->putter = offsetof(CameraZone, skipsGeometryPush); p->offset = offsetof(CameraZone, skipsGeometryPush); p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(CameraZone, lookAtObject); p->putter = offsetof(CameraZone, lookAtObject); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, leadCurve); p->putter = offsetof(CameraZone, leadCurve); p->offset = offsetof(CameraZone, leadCurve); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, leadRange); p->putter = offsetof(CameraZone, leadRange); p->offset = offsetof(CameraZone, leadRange); p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_ZONE_STATE; p->flags = PROP_GET_FIELD; p->getter = offsetof(CameraZone, onOffState); p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_ZONE_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, forcedState); p->putter = (sptr)SetCameraZoneForcedState; p->offset = offsetof(CameraZone, forcedState); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.springStiffness); p->putter = offsetof(CameraZone, cameraSettings.springStiffness); p->offset = offsetof(CameraZone, cameraSettings.springStiffness); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CameraZone, cameraSettings.springDamping); p->putter = offsetof(CameraZone, cameraSettings.springDamping); p->offset = offsetof(CameraZone, cameraSettings.springDamping); p++;
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->putter = (sptr)FollowObjectById; p->offset = offsetof(Carmelita, followedObjectId); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptCurrentCarmelita; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptCurrentCarmelita; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Carmelita, voiceEnabled); p->putter = offsetof(Carmelita, voiceEnabled); p->offset = offsetof(Carmelita, voiceEnabled); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Carmelita, soundFarRange); p->putter = offsetof(Carmelita, soundFarRange); p->offset = offsetof(Carmelita, soundFarRange); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Carmelita, soundNearRange); p->putter = offsetof(Carmelita, soundNearRange); p->offset = offsetof(Carmelita, soundNearRange); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Carmelita, stepHalted); p->putter = offsetof(Carmelita, stepHalted); p->offset = offsetof(Carmelita, stepHalted); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(CarmelitaPerchZone, anchorId); p++;
    p->type = ARG_OBJECT | CLASS_POINT_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(CarmelitaPerchZone, anchor); p->putter = offsetof(CarmelitaPerchZone, anchor); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(CarmelitaPerchZone, tuneObjectId); p++;
    p->type = ARG_OBJECT | CLASS_CARMELITA_ATTACK_PATTERN; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(CarmelitaPerchZone, tuneObject); p->putter = offsetof(CarmelitaPerchZone, tuneObject); p++;
    p->type = ARG_WORD | WORD_SET_ENTRY_PICK_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, pickMode); p->putter = offsetof(CarmelitaAttackPattern, pickMode); p->offset = offsetof(CarmelitaAttackPattern, pickMode); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, launchInterval); p->putter = offsetof(CarmelitaAttackPattern, launchInterval); p->offset = offsetof(CarmelitaAttackPattern, launchInterval); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, flightTime); p->putter = offsetof(CarmelitaAttackPattern, flightTime); p->offset = offsetof(CarmelitaAttackPattern, flightTime); p++;
    p->type = ARG_WORD | WORD_SET_ATTACK_FOLLOWER_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, followerMode); p->putter = offsetof(CarmelitaAttackPattern, followerMode); p->offset = offsetof(CarmelitaAttackPattern, followerMode); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, speedChangeFraction); p->putter = offsetof(CarmelitaAttackPattern, speedChangeFraction); p->offset = offsetof(CarmelitaAttackPattern, speedChangeFraction); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, endSpeedRatio); p->putter = offsetof(CarmelitaAttackPattern, endSpeedRatio); p->offset = offsetof(CarmelitaAttackPattern, endSpeedRatio); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, launchAngle); p->putter = offsetof(CarmelitaAttackPattern, launchAngle); p->offset = offsetof(CarmelitaAttackPattern, launchAngle); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, launchSpeed); p->putter = offsetof(CarmelitaAttackPattern, launchSpeed); p->offset = offsetof(CarmelitaAttackPattern, launchSpeed); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CarmelitaAttackPattern, dropSpeed); p->putter = offsetof(CarmelitaAttackPattern, dropSpeed); p->offset = offsetof(CarmelitaAttackPattern, dropSpeed); p++;
    // Object pools.
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptObjectPoolEntry; p->method = 0; p->argCount = 4; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ObjectPoolShare, shared); p->offset = offsetof(ObjectPoolShare, shared); p->target = (PropertyTarget)GetObjectPoolShare; p++;
    p->type = ARG_WORD | WORD_SET_POOL_ENTRY_HOLD; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, holdsEntry); p->putter = offsetof(ObjectPool, holdsEntry); p->offset = offsetof(ObjectPool, holdsEntry); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, entryIndex); p->putter = offsetof(ObjectPool, entryIndex); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)EnableScriptObjectPoolEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DisableScriptObjectPoolEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptObjectPoolEntryCount; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ChooseScriptObjectPoolItem; p->argCount = 0; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ReleaseScriptObjectPoolItem; p->argCount = 1; p++;
    p->type = ARG_OBJECT | CLASS_COLLIDER; p->flags = PROP_GET_FIELD; p->getter = offsetof(ObjectPool, chosenObject); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptObjectPoolLaunch; p->argCount = 0; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ObjectPool, launchSourceId); p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, launch.placedObject); p->putter = offsetof(ObjectPool, launch.placedObject); p++;
    p->type = ARG_OBJECT | CLASS_POINT_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, launch); p->putter = offsetof(ObjectPool, launch); p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, launch.frameObject); p->putter = offsetof(ObjectPool, launch.frameObject); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, launch.pos); p->putter = offsetof(ObjectPool, launch.pos); p->offset = offsetof(ObjectPool, launch.pos); p++;
    p->type = ARG_MATRIX; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, launch.rot); p->putter = offsetof(ObjectPool, launch.rot); p->offset = offsetof(ObjectPool, launch.rot); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, launch.velocity); p->putter = offsetof(ObjectPool, launch.velocity); p->offset = offsetof(ObjectPool, launch.velocity); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, launch.spin); p->putter = offsetof(ObjectPool, launch.spin); p->offset = offsetof(ObjectPool, launch.spin); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, launch.spinRange); p->putter = offsetof(ObjectPool, launch.spinRange); p->offset = offsetof(ObjectPool, launch.spinRange); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, launch.lifetime); p->putter = offsetof(ObjectPool, launch.lifetime); p->offset = offsetof(ObjectPool, launch.lifetime); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptObjectPoolTarget; p->argCount = 0; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, targetId); p->putter = offsetof(ObjectPool, targetId); p->offset = offsetof(ObjectPool, targetId); p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, target); p->putter = offsetof(ObjectPool, target); p++;
    p->type = ARG_OBJECT | CLASS_AIM_SPOT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, target.aimSpot); p->putter = offsetof(ObjectPool, target.aimSpot); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.point); p->putter = offsetof(ObjectPool, target.point); p->offset = offsetof(ObjectPool, target.point); p++;
    p->type = ARG_WORD | WORD_SET_POOL_AIM_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.aimMode); p->putter = offsetof(ObjectPool, target.aimMode); p->offset = offsetof(ObjectPool, target.aimMode); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.leadPolynomial); p->putter = offsetof(ObjectPool, target.leadPolynomial); p->offset = offsetof(ObjectPool, target.leadPolynomial); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.leadPolynomial); p->putter = offsetof(ObjectPool, target.leadPolynomial); p->offset = offsetof(ObjectPool, target.leadPolynomial); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.leadTime); p->putter = offsetof(ObjectPool, target.leadTime); p->offset = offsetof(ObjectPool, target.leadTime); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.reachPolynomial); p->putter = offsetof(ObjectPool, target.reachPolynomial); p->offset = offsetof(ObjectPool, target.reachPolynomial); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, target.reachRange); p->putter = offsetof(ObjectPool, target.reachRange); p->offset = offsetof(ObjectPool, target.reachRange); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ClearScriptObjectPoolHeading; p->argCount = 0; p++;
    p->type = ARG_WORD | WORD_SET_POOL_HEADING; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, heading); p->putter = offsetof(ObjectPool, heading); p->offset = offsetof(ObjectPool, heading); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ObjectPool, headingSourceId); p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ObjectPool, heading.object); p->putter = offsetof(ObjectPool, heading.object); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, heading.pitch); p->putter = offsetof(ObjectPool, heading.pitch); p->offset = offsetof(ObjectPool, heading.pitch); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, heading.yaw); p->putter = offsetof(ObjectPool, heading.yaw); p->offset = offsetof(ObjectPool, heading.yaw); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ObjectPool, heading.speed); p->putter = offsetof(ObjectPool, heading.speed); p->offset = offsetof(ObjectPool, heading.speed); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ObjectPool, frameId); p++;
    p->type = ARG_OBJECT | CLASS_PLACED_OBJECT; p->flags = PROP_GET_FIELD; p->getter = offsetof(ObjectPool, launchFrame); p++;
    p->type = ARG_WORD | WORD_SET_BEE_MODE; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Bee, mode); p->offset = offsetof(Bee, mode); p->intValue = BEE_MODE_LOOP; p++;
    p->type = ARG_WORD | WORD_SET_BEE_STATE; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Bee, startState); p->offset = offsetof(Bee, startState); p->intValue = BEE_STATE_FLY; p++;
    // Bees and step sequences.
    p->type = ARG_WORD | WORD_SET_BEE_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Bee, state); p->putter = (sptr)SetBeeState; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, targetRadiusRange); p->putter = offsetof(Bee, targetRadiusRange); p->offset = offsetof(Bee, targetRadiusRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, targetHeightRange); p->putter = offsetof(Bee, targetHeightRange); p->offset = offsetof(Bee, targetHeightRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, tangentRadiusRange); p->putter = offsetof(Bee, tangentRadiusRange); p->offset = offsetof(Bee, tangentRadiusRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, tangentHeightRange); p->putter = offsetof(Bee, tangentHeightRange); p->offset = offsetof(Bee, tangentHeightRange); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Bee, swapKind); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Bee, swapTail); p->putter = offsetof(Bee, swapTail); p->offset = offsetof(Bee, swapTail); p->floatValue = 0.8f; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, checkDelay); p->putter = offsetof(Bee, checkDelay); p->offset = offsetof(Bee, checkDelay); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Bee, stepInterval); p->putter = offsetof(Bee, stepInterval); p->offset = offsetof(Bee, stepInterval); p->floatValue = 0.02f; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, holdExtraRange); p->putter = offsetof(Bee, holdExtraRange); p->offset = offsetof(Bee, holdExtraRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, advanceDelayRange); p->putter = offsetof(Bee, advanceDelayRange); p->offset = offsetof(Bee, advanceDelayRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, wrapDelayRange); p->putter = offsetof(Bee, wrapDelayRange); p->offset = offsetof(Bee, wrapDelayRange); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, messageIntervalRange); p->putter = offsetof(Bee, messageIntervalRange); p->offset = offsetof(Bee, messageIntervalRange); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Bee, triggerDistance); p->putter = offsetof(Bee, triggerDistance); p->offset = offsetof(Bee, triggerDistance); p->floatValue = 300.0f; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, coinDropCount); p->putter = offsetof(Bee, coinDropCount); p->offset = offsetof(Bee, coinDropCount); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Bee, coinDropKeepsCountdowns); p->putter = offsetof(Bee, coinDropKeepsCountdowns); p->offset = offsetof(Bee, coinDropKeepsCountdowns); p++;
    p->type = ARG_WORD | WORD_SET_STEP_SEQUENCE_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(StepSequence, state); p->putter = (sptr)SetStepSequenceState; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(StepSequence, cameraAnchorId); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(StepSequence, startPending); p->putter = offsetof(StepSequence, startPending); p->offset = offsetof(StepSequence, startPending); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(StepSequence, interruptBlocked); p->putter = offsetof(StepSequence, interruptBlocked); p->offset = offsetof(StepSequence, interruptBlocked); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(StepSequence, buttonSkipBlocked); p->putter = offsetof(StepSequence, buttonSkipBlocked); p->offset = offsetof(StepSequence, buttonSkipBlocked); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptStepSequenceFramedCaptionMode; p->method = 0; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)SetScriptStepSequenceCutsceneMode; p->method = 0; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptStepSequencePlayedSlot; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TriggerScriptStepSequence; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptStepSequence; p->argCount = 0; p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(StepSequence, playedSlotIndex); p->putter = offsetof(StepSequence, playedSlotIndex); p->offset = offsetof(StepSequence, playedSlotIndex); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION; p->getter = (sptr)GetStepSequencePlayed; p->putter = (sptr)SetStepSequencePlayed; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(StepSequence, dimsVolume); p->offset = offsetof(StepSequence, dimsVolume); p++;
    p->type = ARG_ID; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Pickup, idleKey); p->putter = offsetof(Pickup, idleKey); p->offset = offsetof(Pickup, idleKey); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Pickup, walkerTimeOffset); p->putter = offsetof(Pickup, walkerTimeOffset); p->offset = offsetof(Pickup, walkerTimeOffset); p++;
    p->type = ARG_WORD | WORD_SET_PICKUP_STATE; p->flags = PROP_GET_FIELD | PROP_SET_METHOD; p->getter = offsetof(Pickup, state); p->putter = offsetof(PickupDescriptor, setState); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Pickup, notPooled); p->putter = offsetof(Pickup, notPooled); p->offset = offsetof(Pickup, notPooled); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Pickup, countRate); p->putter = offsetof(Pickup, countRate); p->offset = offsetof(Pickup, countRate); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Pickup, collectible); p->putter = offsetof(Pickup, collectible); p->offset = offsetof(Pickup, collectible); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CoinPickup, lifetimeMin); p->putter = offsetof(CoinPickup, lifetimeMin); p->offset = offsetof(CoinPickup, lifetimeMin); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ExtraLifePickup, lifetimeMin); p->putter = offsetof(ExtraLifePickup, lifetimeMin); p->offset = offsetof(ExtraLifePickup, lifetimeMin); p++;
    p->type = ARG_BOOL; p->flags = 0; p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, color); p->putter = offsetof(CaptionSpeaker, color); p->offset = offsetof(CaptionSpeaker, color); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, arcZoom); p->putter = offsetof(CaptionSpeaker, arcZoom); p->offset = offsetof(CaptionSpeaker, arcZoom); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, closeUpDistance); p->putter = offsetof(CaptionSpeaker, closeUpDistance); p->offset = offsetof(CaptionSpeaker, closeUpDistance); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, arcBoxU); p->putter = offsetof(CaptionSpeaker, arcBoxU); p->offset = offsetof(CaptionSpeaker, arcBoxU); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, arcBoxV); p->putter = offsetof(CaptionSpeaker, arcBoxV); p->offset = offsetof(CaptionSpeaker, arcBoxV); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, arcOffset); p->putter = offsetof(CaptionSpeaker, arcOffset); p->offset = offsetof(CaptionSpeaker, arcOffset); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, arcPoint); p->putter = offsetof(CaptionSpeaker, arcPoint); p->offset = offsetof(CaptionSpeaker, arcPoint); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, closeUpScreenX); p->putter = offsetof(CaptionSpeaker, closeUpScreenX); p->offset = offsetof(CaptionSpeaker, closeUpScreenX); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, closeUpScreenY); p->putter = offsetof(CaptionSpeaker, closeUpScreenY); p->offset = offsetof(CaptionSpeaker, closeUpScreenY); p++;
    // Object links, key locks and oscillators.
    p->type = ARG_ID; p->flags = PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->putter = (sptr)SetObjectLinkId; p->offset = offsetof(CaptionSpeaker, linkId); p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, closeUpOffset); p->putter = offsetof(CaptionSpeaker, closeUpOffset); p->offset = offsetof(CaptionSpeaker, closeUpOffset); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(CaptionSpeaker, closeUpRoll); p->putter = offsetof(CaptionSpeaker, closeUpRoll); p->offset = offsetof(CaptionSpeaker, closeUpRoll); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddKeyLockId; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)QueueScriptWalkerActivationOnPlayer; p->argCount = 0; p++;
    p->type = ARG_INT; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)SetKeyLockMaskBit; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptOscillatorWave; p->method = 0; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptOscillatorWobble; p->method = 0; p->argCount = 0; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, waveAxis); p->putter = offsetof(OscillatorEntry, waveAxis); p->offset = offsetof(OscillatorEntry, waveAxis); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = (sptr)GetOscillatorWavelength; p->putter = (sptr)SetOscillatorWavelength; p->offset = (sptr)SetOscillatorWavelength; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, frequency); p->putter = offsetof(OscillatorEntry, frequency); p->offset = offsetof(OscillatorEntry, frequency); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, phaseOffset); p->putter = offsetof(OscillatorEntry, phaseOffset); p->offset = offsetof(OscillatorEntry, phaseOffset); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, cosineA); p->putter = offsetof(OscillatorEntry, cosineA); p->offset = offsetof(OscillatorEntry, cosineA); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, sineA); p->putter = offsetof(OscillatorEntry, sineA); p->offset = offsetof(OscillatorEntry, sineA); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, cosineB); p->putter = offsetof(OscillatorEntry, cosineB); p->offset = offsetof(OscillatorEntry, cosineB); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, sineB); p->putter = offsetof(OscillatorEntry, sineB); p->offset = offsetof(OscillatorEntry, sineB); p->target = (PropertyTarget)GetCurrentOscillatorWave; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, turnAxis); p->putter = offsetof(OscillatorEntry, turnAxis); p->offset = offsetof(OscillatorEntry, turnAxis); p->target = (PropertyTarget)GetCurrentOscillatorWobble; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, angleNoise); p->putter = offsetof(OscillatorEntry, angleNoise); p->offset = offsetof(OscillatorEntry, angleNoise); p->target = (PropertyTarget)GetCurrentOscillatorWobble; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, angleNoise.bias); p->putter = offsetof(OscillatorEntry, angleNoise.bias); p->offset = offsetof(OscillatorEntry, angleNoise.bias); p->target = (PropertyTarget)GetCurrentOscillatorWobble; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptWobbleTurnOctave; p->method = 0; p->argCount = 4; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, tiltAxis); p->putter = offsetof(OscillatorEntry, tiltAxis); p->offset = offsetof(OscillatorEntry, tiltAxis); p->target = (PropertyTarget)GetCurrentOscillatorWobble; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, tiltNoise); p->putter = offsetof(OscillatorEntry, tiltNoise); p->offset = offsetof(OscillatorEntry, tiltNoise); p->target = (PropertyTarget)GetCurrentOscillatorWobble; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(OscillatorEntry, tiltNoise.bias); p->putter = offsetof(OscillatorEntry, tiltNoise.bias); p->offset = offsetof(OscillatorEntry, tiltNoise.bias); p->target = (PropertyTarget)GetCurrentOscillatorWobble; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptWobbleTiltOctave; p->method = 0; p->argCount = 4; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD; p->getter = offsetof(Oscillator, entryCount); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Oscillator, currentEntry); p->putter = offsetof(Oscillator, currentEntry); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MuggshotBoss, disabled); p->putter = offsetof(MuggshotBoss, disabled); p->offset = offsetof(MuggshotBoss, disabled); p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(MuggshotBoss, walker); p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(MuggshotBoss, returnObject); p->putter = offsetof(MuggshotBoss, returnObject); p->offset = offsetof(MuggshotBoss, returnObject); p++;
    // Muggshot's boss phases, hover blasters, turrets, vault reactions and
    // the chicken hunt.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AdvanceScriptMuggshotBossPhase; p->argCount = 0; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)GetMuggshotBossLevelFactor; p++;
    p->type = ARG_WORD | WORD_SET_HOVER_BLASTER_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(HoverBlaster, state); p->putter = (sptr)SetHoverBlasterState; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HoverBlaster, parkable); p->putter = offsetof(HoverBlaster, parkable); p->offset = offsetof(HoverBlaster, parkable); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(SpirePoint, maxHeightAbove); p->putter = offsetof(SpirePoint, maxHeightAbove); p->offset = offsetof(SpirePoint, maxHeightAbove); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(SpirePoint, skipsTargetMemo); p->putter = offsetof(SpirePoint, skipsTargetMemo); p->offset = offsetof(SpirePoint, skipsTargetMemo); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Rail, slides); p->putter = offsetof(Rail, slides); p->offset = offsetof(Rail, slides); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rail, slideSpeedLimit); p->putter = offsetof(Rail, slideSpeedLimit); p->offset = offsetof(Rail, slideSpeedLimit); p->floatValue = 1000.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_CLASS_DEFAULT; p->getter = offsetof(Rail, slideGravityScale); p->putter = offsetof(Rail, slideGravityScale); p->offset = offsetof(Rail, slideGravityScale); p->floatValue = 2.0f; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Rail, maxHeightAbove); p->putter = offsetof(Rail, maxHeightAbove); p->offset = offsetof(Rail, maxHeightAbove); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Rail, skipsTargetMemo); p->putter = offsetof(Rail, skipsTargetMemo); p->offset = offsetof(Rail, skipsTargetMemo); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Rail, steerGuideId); p++;
    p->type = ARG_OBJECT | CLASS_PATH_CURVE_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Rail, steerGuide); p->putter = offsetof(Rail, steerGuide); p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(Turret, stateWalker); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Turret, useOwnRotation); p->putter = offsetof(Turret, useOwnRotation); p->offset = offsetof(Turret, useOwnRotation); p++;
    p->type = ARG_WORD | WORD_SET_CAMERA_TARGET_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Turret, cameraMode); p->putter = offsetof(Turret, cameraMode); p->offset = offsetof(Turret, cameraMode); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Turret, lookFromKeptObject); p->putter = offsetof(Turret, lookFromKeptObject); p->offset = offsetof(Turret, lookFromKeptObject); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AddTurretLinkedId; p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Turret, pitchMin); p->putter = offsetof(Turret, pitchMin); p->offset = offsetof(Turret, pitchMin); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Turret, yawMin); p->putter = offsetof(Turret, yawMin); p->offset = offsetof(Turret, yawMin); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Vault, combination); p->putter = offsetof(Vault, combination); p->offset = offsetof(Vault, combination); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)AddScriptVaultReactionKey; p->method = 0; p->argCount = 2; p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Vault, triggerId); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(Vault, extraId); p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Vault, seatsPlayer); p->putter = offsetof(Vault, seatsPlayer); p->offset = offsetof(Vault, seatsPlayer); p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(SwampSkiff, timeLimit); p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(SwampSkiff, carryWalker); p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(SwampSkiff, stageWalker); p++;
    p->type = ARG_VECTOR; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ContactlessCollider, unusedVector); p++;
    p->type = ARG_FLOAT; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ContactlessCollider, unusedFloat); p++;
    p->type = ARG_PAIR; p->flags = PROP_LOAD_FIELD; p->offset = offsetof(ContactlessCollider, unusedPair); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChickenHuntManager, chickenGoal); p->putter = offsetof(ChickenHuntManager, chickenGoal); p->offset = offsetof(ChickenHuntManager, chickenGoal); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChickenHuntManager, timeLimit); p->putter = offsetof(ChickenHuntManager, timeLimit); p->offset = offsetof(ChickenHuntManager, timeLimit); p++;
    p->type = ARG_ID; p->flags = PROP_LOAD_FUNCTION; p->offset = (sptr)AppendChickenHuntSpawn; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, maxChickensFrom); p->putter = offsetof(ChickenHuntParams, maxChickensFrom); p->offset = offsetof(ChickenHuntParams, maxChickensFrom); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, maxChickensTo); p->putter = offsetof(ChickenHuntParams, maxChickensTo); p->offset = offsetof(ChickenHuntParams, maxChickensTo); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, maxChickensCurve); p->putter = offsetof(ChickenHuntParams, maxChickensCurve); p->offset = offsetof(ChickenHuntParams, maxChickensCurve); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, roosterTrigger); p->putter = offsetof(ChickenHuntParams, roosterTrigger); p->offset = offsetof(ChickenHuntParams, roosterTrigger); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, delayFrom); p->putter = offsetof(ChickenHuntParams, delayFrom); p->offset = offsetof(ChickenHuntParams, delayFrom); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, delayTo); p->putter = offsetof(ChickenHuntParams, delayTo); p->offset = offsetof(ChickenHuntParams, delayTo); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, delayCurve); p->putter = offsetof(ChickenHuntParams, delayCurve); p->offset = offsetof(ChickenHuntParams, delayCurve); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, waitFrom); p->putter = offsetof(ChickenHuntParams, waitFrom); p->offset = offsetof(ChickenHuntParams, waitFrom); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, waitTo); p->putter = offsetof(ChickenHuntParams, waitTo); p->offset = offsetof(ChickenHuntParams, waitTo); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, waitCurve); p->putter = offsetof(ChickenHuntParams, waitCurve); p->offset = offsetof(ChickenHuntParams, waitCurve); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, roosterSpeedFrom); p->putter = offsetof(ChickenHuntParams, roosterSpeedFrom); p->offset = offsetof(ChickenHuntParams, roosterSpeedFrom); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, roosterSpeedTo); p->putter = offsetof(ChickenHuntParams, roosterSpeedTo); p->offset = offsetof(ChickenHuntParams, roosterSpeedTo); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, roosterSpeedCurve); p->putter = offsetof(ChickenHuntParams, roosterSpeedCurve); p->offset = offsetof(ChickenHuntParams, roosterSpeedCurve); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, chickenSpeedFrom); p->putter = offsetof(ChickenHuntParams, chickenSpeedFrom); p->offset = offsetof(ChickenHuntParams, chickenSpeedFrom); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, chickenSpeedTo); p->putter = offsetof(ChickenHuntParams, chickenSpeedTo); p->offset = offsetof(ChickenHuntParams, chickenSpeedTo); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD | PROP_IN_TARGET; p->getter = offsetof(ChickenHuntParams, chickenSpeedCurve); p->putter = offsetof(ChickenHuntParams, chickenSpeedCurve); p->offset = offsetof(ChickenHuntParams, chickenSpeedCurve); p->target = (PropertyTarget)GetChickenHuntParams; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChickenHuntManager, editedSet); p->putter = offsetof(ChickenHuntManager, editedSet); p->offset = offsetof(ChickenHuntManager, editedSet); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ChickenHuntManager, assistCurve); p->putter = offsetof(ChickenHuntManager, assistCurve); p->offset = offsetof(ChickenHuntManager, assistCurve); p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(ChickenHuntManager, stageWalker); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Chicken, gaugeValue); p->putter = offsetof(Chicken, gaugeValue); p->offset = offsetof(Chicken, gaugeValue); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, frontWheelRadius); p->putter = offsetof(PathFollower, frontWheelRadius); p->offset = offsetof(PathFollower, frontWheelRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, rearWheelRadius); p->putter = offsetof(PathFollower, rearWheelRadius); p->offset = offsetof(PathFollower, rearWheelRadius); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, maxSpeed); p->putter = offsetof(PathFollower, maxSpeed); p->offset = offsetof(PathFollower, maxSpeed); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, sideLimit); p->putter = offsetof(PathFollower, sideLimit); p->offset = offsetof(PathFollower, sideLimit); p++;
    // Path followers, shape and face tree tests, Murray, point graphs, fire
    // slugs and turret vans.
    p->type = ARG_OBJECT | CLASS_PATH_CURVE_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(PathFollower, path); p->putter = (sptr)SetPathFollowerPath; p++;
    p->type = ARG_OBJECT | CLASS_PATH_CURVE_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(PathFollower, sidePath); p->putter = (sptr)SetPathFollowerSecondPath; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, lapCount); p->putter = offsetof(PathFollower, lapCount); p->offset = offsetof(PathFollower, lapCount); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptPathFollowerEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptPathFollowerActiveEntry; p->argCount = 5; p++;
    p->type = ARG_OBJECT | CLASS_POINT_GRAPH_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PathFollower, pathGraph); p->putter = offsetof(PathFollower, pathGraph); p++;
    p->type = ARG_WORD | WORD_SET_PATH_FOLLOWER_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(PathFollower, mode); p->putter = (sptr)SetPathFollowerMode; p->offset = (sptr)SetPathFollowerMode; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)ResetScriptPathFollower; p->argCount = 0; p++;
    p->type = ARG_WORD | WORD_SET_PATH_FOLLOWER_KIND; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, kind); p->putter = offsetof(PathFollower, kind); p->offset = offsetof(PathFollower, kind); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, lapCount); p->putter = offsetof(PathFollower, lapCount); p->offset = offsetof(PathFollower, lapCount); p++;
    p->type = ARG_OBJECT | CLASS_MEMBER_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PathFollower, firstEmitter); p->putter = offsetof(PathFollower, firstEmitter); p++;
    p->type = ARG_OBJECT | CLASS_MEMBER_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PathFollower, secondEmitter); p->putter = offsetof(PathFollower, secondEmitter); p++;
    p->type = ARG_OBJECT | CLASS_EFFECT_SPAWNER; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PathFollower, nitroEffect); p->putter = offsetof(PathFollower, nitroEffect); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, grip); p->putter = offsetof(PathFollower, grip); p->offset = offsetof(PathFollower, grip); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, nitros); p->putter = offsetof(PathFollower, nitros); p->offset = offsetof(PathFollower, nitros); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, firstEnd); p->putter = offsetof(PathFollower, firstEnd); p->offset = offsetof(PathFollower, firstEnd); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, firstRange); p->putter = offsetof(PathFollower, firstRange); p->offset = offsetof(PathFollower, firstRange); p++;
    p->type = ARG_QUADRATIC; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, secondEnd); p->putter = offsetof(PathFollower, secondEnd); p->offset = offsetof(PathFollower, secondEnd); p++;
    p->type = ARG_PAIR; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(PathFollower, secondRange); p->putter = offsetof(PathFollower, secondRange); p->offset = offsetof(PathFollower, secondRange); p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptPointAgainstObjectShape; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TestScriptPointInsideFaceTreeObject; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptMurrayObject; p->argCount = 1; p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Murray, stateTarget); p->putter = (sptr)SetMurrayStateTarget; p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(Murray, walkTarget); p->putter = (sptr)SetMurrayTarget; p++;
    p->type = ARG_VECTOR; p->flags = PROP_GET_FUNCTION; p->getter = (sptr)PickRandomPointOnPointGraph; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(RoboFalcon, ramp); p->putter = offsetof(RoboFalcon, ramp); p->offset = offsetof(RoboFalcon, ramp); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(RoboFalcon, ramp.ramp.endSpeed); p->putter = offsetof(RoboFalcon, ramp.ramp.endSpeed); p->offset = offsetof(RoboFalcon, ramp.ramp.endSpeed); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(RoboFalcon, ramp.ramp.rampTime); p->putter = offsetof(RoboFalcon, ramp.ramp.rampTime); p->offset = offsetof(RoboFalcon, ramp.ramp.rampTime); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(RoboFalcon, ramp.maxAccel); p->putter = offsetof(RoboFalcon, ramp.maxAccel); p->offset = offsetof(RoboFalcon, ramp.maxAccel); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptRoboFalconPath; p->argCount = 2; p++;
    p->type = ARG_WORD | WORD_SET_TURRET_VAN_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(TurretVan, walkerMode); p->putter = (sptr)SetTurretVanMode; p++;
    // Entry queues and their entries by kind; screen flashes.
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)ResetScriptEntryQueue; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)BindScriptEntryQueueToObject; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)UnbindScriptEntryQueue; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueFindObjectEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueuePlacePlayerEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueLookAtNodeEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueScriptEventEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueForceCameraZoneEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueWaitEntry; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueJumpEntry; p->argCount = 4; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueWalkToNodeEntry; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueFollowAimCurveEntry; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueMoveEntry; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueuePlayAnimationEntry; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueClockScaleEntry; p->argCount = 1; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(EntryQueue, takesPadSelect); p->putter = offsetof(EntryQueue, takesPadSelect); p->offset = offsetof(EntryQueue, takesPadSelect); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AddScriptQueueWaitLeapEndEntry; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)StartScriptScreenFlash; p->argCount = 0; p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, startColor); p->putter = offsetof(ScreenFlash, startColor); p->offset = offsetof(ScreenFlash, startColor); p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, holdColor); p->putter = offsetof(ScreenFlash, holdColor); p->offset = offsetof(ScreenFlash, holdColor); p++;
    p->type = ARG_NONE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, endColor); p->putter = offsetof(ScreenFlash, endColor); p->offset = offsetof(ScreenFlash, endColor); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, fadeInTime); p->putter = offsetof(ScreenFlash, fadeInTime); p->offset = offsetof(ScreenFlash, fadeInTime); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, fadeOutTime); p->putter = offsetof(ScreenFlash, fadeOutTime); p->offset = offsetof(ScreenFlash, fadeOutTime); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, holdTime); p->putter = offsetof(ScreenFlash, holdTime); p->offset = offsetof(ScreenFlash, holdTime); p++;
    p->type = ARG_WORD | WORD_SET_SCREEN_FLASH_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ScreenFlash, mode); p->putter = offsetof(ScreenFlash, mode); p->offset = offsetof(ScreenFlash, mode); p++;
    p->type = ARG_OBJECT | CLASS_COLLIDER; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(ClockwerkBoss, weakPoint); p->putter = offsetof(ClockwerkBoss, weakPoint); p++;
    // Clockwerk, the jetpack, Mz. Ruby's rhythm timeline and the Panda King.
    p->type = ARG_WORD | WORD_SET_CLOCKWERK_BOSS_MODE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(ClockwerkBoss, mode); p->putter = (sptr)SetClockwerkBossMode; p++;
    p->type = ARG_BOOL; p->flags = PROP_SET_FUNCTION; p->putter = (sptr)SetClockwerkBossLookEnabled; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlayScriptClockwerkBossHitAnimation; p->argCount = 0; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptClockwerkBossHitAnimation; p->argCount = 1; p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Jetpack, steerX); p->putter = offsetof(Jetpack, steerX); p->offset = offsetof(Jetpack, steerX); p++;
    p->type = ARG_FLOAT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(Jetpack, steerY); p->putter = offsetof(Jetpack, steerY); p->offset = offsetof(Jetpack, steerY); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)PlaceScriptJetpackAtAnchor; p->argCount = 0; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(ClockwerkHead, hitsLeft); p->putter = offsetof(ClockwerkHead, hitsLeft); p->offset = offsetof(ClockwerkHead, hitsLeft); p++;
    p->type = ARG_WORD | WORD_SET_CLOCKWERK_HEAD_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FIELD; p->getter = offsetof(ClockwerkHead, state); p->putter = (sptr)SetClockwerkHeadState; p->offset = offsetof(ClockwerkHead, state); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(MzRubyBoss, tempo); p->putter = (sptr)SetMzRubyBossTempo; p->offset = (sptr)SetMzRubyBossTempo; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION | PROP_LOAD_FUNCTION; p->getter = offsetof(MzRubyBoss, responseDelayBeats); p->putter = (sptr)SetMzRubyBossResponseDelay; p->offset = (sptr)SetMzRubyBossResponseDelay; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptMzRubyBossPendingTimeline; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)EndScriptMzRubyBossTimeline; p->argCount = 0; p++;
    p->type = ARG_OBJECT | CLASS_STATE_WALKER_METHODS; p->flags = PROP_GET_FIELD; p->getter = offsetof(MzRubyBoss, walker); p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(MzRubyBoss, faceObject); p->putter = offsetof(MzRubyBoss, faceObject); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptMzRubyBossSyncedPlayer; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)RemoveScriptMzRubyBossEntry; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)DecrementScriptMzRubyBossGauge; p->argCount = 0; p++;
    p->type = ARG_OBJECT | CLASS_TRANSFORM_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(MzRubyDodgeCollider, frameAnchor); p->putter = offsetof(MzRubyDodgeCollider, frameAnchor); p++;
    p->type = ARG_OBJECT | CLASS_ENTRY_QUEUE; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(MzRubyDodgeCollider, entryQueue); p->putter = offsetof(MzRubyDodgeCollider, entryQueue); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineNote; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineScriptEvent; p->argCount = 3; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineResponseStart; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineResponseEnd; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineCallStart; p->argCount = 2; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)AppendScriptMzRubyTimelineCallEnd; p->argCount = 2; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PandaKingBoss, hitCount); p->putter = offsetof(PandaKingBoss, hitCount); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SetScriptPandaKingBossValues; p->argCount = 3; p++;
    p->type = ARG_BOOL; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(PandaKingBoss, seesTarget); p->putter = offsetof(PandaKingBoss, seesTarget); p++;
    // Hit-count colliders and decoys.
    p->type = ARG_WORD | WORD_SET_HACKING_AVATAR_STATE; p->flags = PROP_GET_FIELD | PROP_SET_FUNCTION; p->getter = offsetof(HackingAvatar, state); p->putter = (sptr)SetHackingAvatarState; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)SendScriptHackingAvatarRequest; p->argCount = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HackingAvatar, collectedCount); p->putter = offsetof(HackingAvatar, collectedCount); p->offset = offsetof(HackingAvatar, collectedCount); p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD | PROP_LOAD_FIELD; p->getter = offsetof(HackingAvatar, hitsLeft); p->putter = offsetof(HackingAvatar, hitsLeft); p->offset = offsetof(HackingAvatar, hitsLeft); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptHackingAvatarPlacePoint; p->argCount = 1; p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)AddScriptHackingAvatarItem; p->argCount = 1; p++;
    p->type = ARG_INT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Decoy, hitsLeft); p->putter = offsetof(Decoy, hitsLeft); p++;
    p->type = ARG_OBJECT | CLASS_MEMBER_OBJECT; p->flags = PROP_GET_FIELD | PROP_SET_FIELD; p->getter = offsetof(Decoy, spentListener); p->putter = offsetof(Decoy, spentListener); p++;
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)TakeScriptDecoyHit; p->argCount = 2;
}
