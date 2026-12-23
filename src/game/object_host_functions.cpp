// SPDX-License-Identifier: CC0-1.0
// The properties of the game's classes (g_objectPropertyDescriptors) and the script functions that
// serve as their methods. A script function gets the object and its arguments as script values:
// it reads the arguments into locals by their kinds (StoreScriptArgumentsVa), makes the call and
// returns its result, or SCRIPT_TAG_NOTHING. It is named after what it calls, with FromScript at the end.
#include "common.h"
#include "object_property.h"
#include "property_descriptor.h"
#include "script_value.h"
#include "shapes.h"
#include "base_object.h"
#include "placed_object.h"
#include "collider.h"
#include "contactless_collider.h"
#include "cone_guard.h"
#include "flashlight_guard.h"
#include "hacking_avatar.h"
#include "hover_blaster.h"
#include "muggshot_boss.h"
#include "murray.h"
#include "mz_ruby_boss.h"
#include "panda_king_boss.h"
#include "player.h"
#include "swamp_skiff.h"
#include "turret.h"
#include "turret_van.h"
#include "vault.h"
#include "liquid_volume.h"
#include "breakable.h"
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
#include "aim_spot.h"
#include "transform_object.h"
#include "triggered_effect.h"
#include "level_exit.h"
#include "animation.h"
#include "state_graph.h"
#include "aim_blend_grid.h"
#include "object_finder.h"
#include "object_pool.h"
#include "oscillator.h"
#include "player_command_queue.h"
#include "alarm.h"
#include "assist_controller.h"
#include "pose_source.h"
#include "sky_dome.h"
#include "camera_zone.h"
#include "chain_link.h"
#include "chest_hunt_manager.h"
#include "submarine.h"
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
#include "sound_params.h"
#include "state_walker.h"
#include "debris.h"
#include "treasure_chest.h"
#include "world.h"
#include "class_id.h"
#include "pickup.h"
#include "screen_fade.h"
#include "player_state.h"
#include "functions/turret.h"
#include "functions/base_object.h"
#include "functions/light.h"
#include "functions/camera.h"
#include "functions/explosive.h"
#include "functions/collider.h"
#include "functions/player_command_queue.h"
#include "functions/signal_repeater.h"
#include "functions/activation_group.h"
#include "functions/chicken_hunt.h"
#include "functions/hacking_avatar.h"
#include "functions/turret_van.h"
#include "functions/explosive_shot.h"
#include "functions/bee.h"
#include "functions/collectible.h"
#include "functions/vault.h"
#include "functions/aim_blend_grid.h"
#include "functions/object_pool.h"
#include "functions/panda_king_boss.h"
#include "functions/object_properties.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/transform_object.h"
#include "functions/arrival_point.h"
#include "functions/level_exit.h"
#include "functions/camera_shot.h"
#include "functions/contact_hazard.h"
#include "functions/chest_hunt.h"
#include "functions/explosive_hat.h"
#include "functions/robo_falcon.h"
#include "functions/player.h"
#include "functions/power_up.h"
#include "functions/player_climb.h"
#include "functions/point_graph.h"
#include "functions/murray.h"
#include "functions/point_object.h"
#include "functions/dart.h"
#include "functions/step_sequence.h"
#include "functions/assist_controller.h"
#include "functions/sound_system.h"
#include "functions/caption_speaker.h"
#include "functions/conveyor_belt.h"
#include "functions/state_walker.h"
#include "functions/flashlight_guard.h"
#include "functions/controllable.h"
#include "functions/carmelita.h"
#include "functions/security_device.h"
#include "functions/hover_blaster.h"
#include "functions/character.h"
#include "functions/mz_ruby_boss.h"
#include "functions/liquid_volume.h"
#include "functions/patrol_stop.h"
#include "functions/muggshot_boss.h"
#include "functions/clockwerk_boss.h"
#include "functions/switch.h"
#include "functions/breakable.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/effect_spawner.h"
#include "functions/triggered_effect.h"
#include "functions/screen_flash.h"
#include "functions/flashlight_beam.h"
#include "functions/placed_object.h"
#include "functions/alarm.h"
#include "functions/animation.h"
#include "functions/teleport_volume.h"
#include "functions/object_class.h"
#include "functions/world.h"
#include "functions/vehicle_update.h"
#include "functions/world_builtins.h"
#include "functions/script_value.h"

// The enumeration an ARG_ENUM property takes its values from, in the low bits of its type.
enum ScriptEnumKind {
    ENUM_ANCHOR_PRESET = 0x00,              // the linear and angular anchor presets of a collider
    ENUM_ANIMATION_END_MODE = 0x02,         // Animation::endMode
    ENUM_SWITCH_KIND = 0x09,                // SwitchKind
    ENUM_SCREEN_FADE_STYLE = 0x0A,          // ScreenFadeStyle
    ENUM_FOLLOW_CAMERA_MODE = 0x0C,         // FollowCameraMode bits
    ENUM_CAMERA_ZONE_STATE = 0x0D,          // CameraZoneState
    ENUM_POSE_SOURCE_MODE = 0x0E,           // the position, orientation and aim source modes
    ENUM_SURFACE_KIND = 0x0F,               // SurfaceKind
    ENUM_SWING_FACING = 0x11,               // SwingFacing
    ENUM_EFFECT_KIND = 0x13,                // EffectKind
    ENUM_EFFECT_SYSTEM = 0x14,              // SpawnEffectParams::exclusiveSystem
    ENUM_SPAWN_EFFECT_MODE = 0x15,          // SpawnOutput::effectMode
    ENUM_SPAWN_SHAPE_KIND = 0x16,           // SpawnShapeKind
    ENUM_SPAWN_DIRECTION_MODE = 0x17,       // SpawnDirectionMode
    ENUM_SWIRL_MODE = 0x18,                 // SpawnMotion::swirlMode
    ENUM_ANCHOR_MOTION_MODE = 0x19,         // AnchorMotionMode
    ENUM_LIGHT_KIND = 0x1A,                 // LightKind
    ENUM_HIT_KIND = 0x1C,                   // HitKind
    ENUM_ATTACK_KIND = 0x1F,                // AttackKind bits
    ENUM_COLLIDER_PART_MODE = 0x21,         // Collider::partMode
    ENUM_SNEAK_MODE = 0x23,                 // PLAYER_CONTEXT_MODE_SNEAK or _SNEAK_REVERSED
    ENUM_CAMERA_CLASS = 0x24,               // a collider's camera class
    ENUM_AGENT_STATE = 0x25,                // AgentState
    ENUM_EXPLOSIVE_CONTACT_MODE = 0x27,     // ExplosiveContactMode
    ENUM_EXPLOSIVE_POSE_MODE = 0x28,        // ExplosivePoseMode
    ENUM_ALARM_STATE = 0x29,                // AlarmState
    ENUM_SECURITY_ALARM_MODE = 0x2B,        // SecurityDevice::alarmMode
    ENUM_SECURITY_DEVICE_STATE = 0x2C,      // SecurityDeviceState
    ENUM_LASER_SENSING = 0x2D,              // Laser::testsPlayerAlone
    ENUM_SEARCHLIGHT_ZAP_STEP = 0x2E,       // SearchlightZapStep
    ENUM_FRAME_RANGE_MODE = 0x2F,           // FrameRange::mode
    ENUM_AIM_BLEND_GRID_UNUSED = 0x30,      // AimBlendGrid::unusedWordProperty
    ENUM_DART_STATE = 0x31,                 // DartState
    ENUM_DEBRIS_STATE = 0x32,               // DebrisState
    ENUM_CHEST_HUNT_VARIANT = 0x33,         // ChestHuntManager::variant
    ENUM_SPAWNER_MODE = 0x34,               // SpawnerMode
    ENUM_PARTICLE_MOTION_MODE = 0x35,       // SpawnParticleParams::motionMode
    ENUM_PARTICLE_SPRITE_KIND = 0x36,       // SpawnParticleParams::spriteKind
    ENUM_TURN_DIRECTION = 0x37,             // SpawnParticleParams::fixedTurnDirection
    ENUM_POOL_HEADING_FLAGS = 0x39,         // ObjectPoolHeadingFlag bits
    ENUM_RAT_STATE = 0x3A,                  // RatState
    ENUM_BEE_MODE = 0x3B,                   // BeeMode
    ENUM_BEE_STATE = 0x3C,                  // BeeState
    ENUM_POOL_ENTRY_HOLD = 0x3E,            // ObjectPool::holdsEntry
    ENUM_EXIT_KEY_SOURCE = 0x3F,            // LevelExit::keySource
    ENUM_OUTLINE_PULSE_PRESET = 0x40,       // the index of a color preset
    ENUM_BREAK_RADIUS_KIND = 0x42,          // BreakRadiusKind
    ENUM_EVENT_FLAGS = 0x43,                // the event flags of the attacks an object answers to
    ENUM_CURVE_OPEN_ENDS = 0x44,            // SneakCurve::openEnds
    ENUM_CAMERA_ZONE_TURN_AXIS = 0x45,      // CameraZone::turnAxisOverride
    ENUM_POOL_AIM_MODE = 0x46,              // ObjectPoolAimMode
    ENUM_STEP_SEQUENCE_STATE = 0x47,        // StepSequence::state
    ENUM_PICKUP_STATE = 0x49,               // PickupState
    ENUM_ATTACK_PATTERN_PICK_MODE = 0x4A,   // AttackPatternPickMode
    ENUM_CARMELITA_SHOT_KIND = 0x4B,        // CarmelitaAttackPattern::shotKind
    ENUM_ANIMATION_START_MODE = 0x4C,       // AnimationStart::mode
    ENUM_PATROL_RETURN_MODE = 0x4E,         // AgentPatrolReturnMode
    ENUM_HOVER_BLASTER_STATE = 0x4F,        // HoverBlasterState
    ENUM_TURRET_VAN_MODE = 0x50,            // TurretVan::turretMode
    ENUM_CAMERA_VIEW_MODE = 0x51,           // TargetCameraMode
    ENUM_PATH_DIRECTION = 0x52,             // ClimbFlip and ClimbDrive, the way along a path
    ENUM_VEHICLE_MODE = 0x57,               // Vehicle::mode
    ENUM_VEHICLE_KIND = 0x58,               // Vehicle::kind
    ENUM_TRIGGER_MODE = 0x5B,               // TriggerMode
    ENUM_SCREEN_FLASH_MODE = 0x5C,          // ScreenFlash::mode
    ENUM_CLOCKWERK_BOSS_MODE = 0x5E,        // ClockwerkBossMode
    ENUM_CLOCKWERK_HEAD_STATE = 0x5F,       // ClockwerkHeadState
    ENUM_GROUP_ACTIVITY_MODE = 0x64,        // an object's group activity mode
    ENUM_FLASHLIGHT_SIGHT_FLAGS = 0x65,     // FlashlightSightFlag bits
    ENUM_HIT_PHASE = 0x66,                  // HitPhase
    ENUM_HACKING_AVATAR_STATE = 0x67,       // HackingAvatar::state
    ENUM_LEVEL_EXIT_STATE = 0x68            // LevelExitState
};

// Filled at startup by RegisterObjectProperties.
PropertyDescriptor g_objectPropertyDescriptors[OBJECT_PROPERTY_COUNT];

ScriptValue IsObjectOfKindFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kind;
    s32 kinds[] = { ARG_CLASS_KIND };
    result = StoreScriptArgumentsVa(1, args, kinds, &kind);
    SetScriptValueBool(&result, IsObjectOfKind(obj, kind));
    return result;
}

// The object loads and starts, then is taken out of play.
ScriptValue QueueObjectRemovalAtStartFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    QueueObjectRemovalAtStart(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Takes the object out of play.
ScriptValue RemoveObjectFromParentListFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->desc->removeFromParent(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Puts the object into play.
ScriptValue AddObjectToParentListFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->desc->addToParent(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Returns a copy of the object in the given world, under the given parent.
ScriptValue CreateObjectCopyFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_OBJECT };
    World* world;
    PlacedObject* parent;
    result = StoreScriptArgumentsVa(2, args, kinds, &world, &parent);
    SetScriptValueObject(&result, CreateObjectCopy(obj, world, parent));
    return result;
}

ScriptValue ReparentObjectFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    BaseObject* parent;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &parent);
    obj->desc->reparent(obj, parent);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue IsObjectDescendantOfFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    BaseObject* ancestor;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &ancestor);
    SetScriptValueBool(&result, IsObjectDescendantOf(obj, ancestor));
    return result;
}

ScriptValue MatchesObjectIdFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    SetScriptValueBool(&result, MatchesObjectId(obj, id));
    return result;
}

ScriptValue SetCustomObjectPropertyBoolFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_BOOL };
    s32 property;
    s32 value;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &value);
    SetCustomObjectPropertyBool(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetCustomObjectPropertyIntFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_INT };
    s32 property;
    s32 value;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &value);
    SetCustomObjectPropertyInt(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetCustomObjectPropertyFloatFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_FLOAT };
    s32 property;
    f32 value;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &value);
    SetCustomObjectPropertyFloat(obj, property, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetCustomObjectPropertyQuadraticFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_QUADRATIC };
    PaddedQuadratic quadratic;
    s32 property;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &quadratic);
    SetCustomObjectPropertyQuadratic(obj, property, &quadratic);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetCustomObjectPropertyPairFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_PAIR };
    ScriptFloatPair pair;
    s32 property;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &pair);
    SetCustomObjectPropertyPair(obj, property, &pair);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// An id is kept as an int.
ScriptValue SetCustomObjectPropertyIdFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_ID };
    s32 property;
    s32 id;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &id);
    SetCustomObjectPropertyId(obj, property, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetCustomObjectPropertyVectorFromScript(BaseObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_PROPERTY_ID, ARG_VECTOR };
    Vec4 vector;
    s32 property;
    result = StoreScriptArgumentsVa(2, args, kinds, &property, &vector);
    SetCustomObjectPropertyVector(obj, property, &vector);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue InvalidateObjectLightingFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    InvalidateObjectLighting(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ClearAimHoldFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearAimHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetAimHoldFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetAimHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Sets how the object aims along its velocity (SetVelocityAim).
ScriptValue SetVelocityAimFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_FLOAT, ARG_FLOAT, ARG_ENUM };
    f32 tiltScale;
    f32 sampleTime;
    s32 rotationMode;
    result = StoreScriptArgumentsVa(3, args, kinds, &tiltScale, &sampleTime, &rotationMode);
    SetVelocityAim(obj, rotationMode, tiltScale, sampleTime);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetObjectScrollScaleFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_FLOAT, ARG_FLOAT };
    f32 scaleU;
    f32 scaleV;
    result = StoreScriptArgumentsVa(2, args, kinds, &scaleU, &scaleV);
    SetObjectScrollScale(obj, scaleU, scaleV);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Sets the crossfade of the object's textures and its descendants'.
ScriptValue SetObjectTreeCrossfadeRatioFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 ratio;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &ratio);
    SetObjectTreeCrossfadeRatio(obj, ratio);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Replaces the sound the object is playing.
ScriptValue PlayObjectSoundFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_SOUND_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_PAIR };
    ValueRange interval;
    s32 soundId;
    f32 farRange, nearRange, volume;
    result = StoreScriptArgumentsVa(5, args, kinds, &soundId, &farRange, &nearRange, &volume, &interval);
    PlayObjectSound(obj, soundId, &interval, farRange, nearRange, volume);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue StopObjectSoundFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopObjectSound(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue FadeInPlacedObjectFromScript(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 time;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &time);
    FadeInPlacedObject(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// A time of 0 takes a second (FadeOutPlacedObject).
ScriptValue FadeOutPlacedObjectFromScript(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 time;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &time);
    FadeOutPlacedObject(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Returns the object's state walker on the state graph of this id, or on any for -1.
ScriptValue FindObjectStateWalkerFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 graphId;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &graphId);
    SetScriptValueObject(&result, FindObjectStateWalker(obj, graphId));
    return result;
}

// Returns the object's player of the animation of this id, or of any for -1.
ScriptValue FindObjectAnimationPlayerFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 animationId;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &animationId);
    SetScriptValueObject(&result, FindObjectAnimationPlayer(obj, animationId));
    return result;
}

// Returns the animation player that poses the object or the nearest of its parents that has one.
ScriptValue FindDrivingAnimationPlayerFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueObject(&result, FindDrivingAnimationPlayer(obj));
    return result;
}

ScriptValue CopyPlacedObjectFrameFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    PlacedObject* other;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &other);
    obj->descriptor()->copyFrameFrom(obj, other);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetFollowObjectsFromScript(PlacedObject* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_OBJECT };
    PlacedObject* positionTarget;
    PlacedObject* rotationTarget;
    result = StoreScriptArgumentsVa(2, args, kinds, &positionTarget, &rotationTarget);
    SetFollowObjects(obj, positionTarget, rotationTarget);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetColliderLedgeClassFromScript(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 ledgeClass;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &ledgeClass);
    SetColliderLedgeClass(obj, ledgeClass);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue IsPointInsideColliderFromScript(Collider* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Vec4 point;
    s32 kinds[] = { ARG_VECTOR };
    result = StoreScriptArgumentsVa(1, args, kinds, &point);
    SetScriptValueBool(&result, IsPointInsideCollider(obj, &point));
    return result;
}

ScriptValue SetArrivalPointWalkerTargetFromScript(ArrivalPoint* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID };
    s32 isOn;
    s32 id;
    s32 graphId;
    s32 state;
    result = StoreScriptArgumentsVa(4, args, kinds, &isOn, &id, &graphId, &state);
    SetArrivalPointWalkerTarget(obj, isOn, id, graphId, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PlacePlayerAtArrivalPointFromScript(ArrivalPoint* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PlacePlayerAtArrivalPoint(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue TakeLevelExitFromScript(LevelExit* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TakeLevelExit(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue CreateAnimationPlayerFromScript(Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT, ARG_ENUM };
    BaseObject* object;
    f32 startTime;
    f32 speed;
    s32 flags;
    result = StoreScriptArgumentsVa(4, args, kinds, &object, &startTime, &speed, &flags);
    SetScriptValueObject(&result, NewAnimationPlayerForObject(obj, object, startTime, speed, flags));
    return result;
}

ScriptValue FindOrCreateSeekedAnimationPlayerFromScript(Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_ENUM, ARG_FLOAT, ARG_FLOAT, ARG_ENUM };
    BaseObject* object;
    s32 seekMode;
    f32 time;
    f32 speed;
    s32 flags;
    result = StoreScriptArgumentsVa(5, args, kinds, &object, &seekMode, &time, &speed, &flags);
    SetScriptValueObject(&result, FindOrCreateSeekedAnimationPlayer(obj, object, seekMode, flags, time, speed));
    return result;
}

// Returns 0 when the animation has no marker of this key.
ScriptValue GetAnimationMarkerTimeFromScript(Animation* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 key;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &key);
    SetScriptValueFloat(&result, GetAnimationMarkerTime(obj, key));
    return result;
}

// The mode is what the time counts from (SeekAnimationPlayer).
ScriptValue SeekAnimationPlayerFromScript(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_FLOAT, ARG_FLOAT };
    s32 mode;
    f32 time;
    f32 speed;
    result = StoreScriptArgumentsVa(3, args, kinds, &mode, &time, &speed);
    SeekAnimationPlayer(obj, mode, time, speed);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue StopAnimationPlayerFromScript(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopAnimationPlayer(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ApplyAnimationPlayerPoseSourcesFromScript(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 settle;
    s32 kinds[] = { ARG_INT };
    result = StoreScriptArgumentsVa(1, args, kinds, &settle);
    ApplyAnimationPlayerPoseSources(obj, settle);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ReleaseAnimationPlayerPoseSourceFromScript(AnimationPlayer* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ENUM };
    s32 ownerId;
    s32 flags;
    result = StoreScriptArgumentsVa(2, args, kinds, &ownerId, &flags);
    ReleaseAnimationPlayerPoseSource(obj, ownerId, flags);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ClearLiquidVolumeReturnPointsFromScript(LiquidVolume* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearLiquidVolumeReturnPoints(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue BreakOpenBreakableFromScript(Breakable* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->descriptor()->breakOpen(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetSwitchWalkerTargetFromScript(Switch* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID };
    s32 isOn;
    s32 id;
    s32 graphId;
    s32 state;
    result = StoreScriptArgumentsVa(4, args, kinds, &isOn, &id, &graphId, &state);
    SetSwitchWalkerTarget(obj, isOn, id, graphId, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetTriggerVolumeWalkerTargetFromScript(TriggerVolume* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID };
    s32 isOn;
    s32 id;
    s32 graphId;
    s32 state;
    result = StoreScriptArgumentsVa(4, args, kinds, &isOn, &id, &graphId, &state);
    SetTriggerVolumeWalkerTarget(obj, isOn, id, graphId, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ActivateControllableUnlessActiveFromScript(Controllable* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ActivateControllableUnlessActive(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue IsControllableImmuneToHitFromScript(Controllable* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 hitKind;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &hitKind);
    SetScriptValueBool(&result, obj->descriptor()->isImmuneToHit(obj, hitKind));
    return result;
}

// Takes an AlarmMessage.
ScriptValue SetAlarmStateFromMessageFromScript(Alarm* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 message;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &message);
    SetAlarmStateFromMessage(obj, message);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddAlarmWalkerTargetFromScript(Alarm* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID };
    s32 isOn;
    s32 id;
    s32 graphId;
    s32 state;
    result = StoreScriptArgumentsVa(4, args, kinds, &isOn, &id, &graphId, &state);
    AddAlarmWalkerTarget(obj, isOn, id, graphId, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetSecurityDeviceAlarmModeFromScript(SecurityDevice* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 mode;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &mode);
    void (*setAlarmMode)(SecurityDevice*, s32) = obj->descriptor()->setAlarmMode;
    if (setAlarmMode) {
        setAlarmMode(obj, mode);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ShutDownSecurityDeviceFromScript(SecurityDevice* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    void (*shutDown)(SecurityDevice*) = obj->descriptor()->shutDown;
    if (shutDown) {
        shutDown(obj);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetLaserFadeInTimeFromScript(Laser* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 time;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &time);
    SetLaserFadeInTime(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetLaserFadeOutTimeFromScript(Laser* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 time;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &time);
    SetLaserFadeOutTime(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Keeps the spawner from spawning for this many seconds.
ScriptValue HoldEffectSpawnerForFromScript(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 time;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &time);
    HoldEffectSpawnerFor(obj, time);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue StopEffectSpawnerFromScript(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopEffectSpawner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ResumeEffectSpawnerFromScript(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResumeEffectSpawner(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddEffectSpawnerSegmentFromScript(EffectSpawner* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT };
    s32 fromId, toId;
    f32 radiusStart, densityStart, radiusEnd, densityEnd;
    result = StoreScriptArgumentsVa(6, args, kinds, &fromId, &toId, &radiusStart, &densityStart, &radiusEnd, &densityEnd);
    AddEffectSpawnerSegment(obj, fromId, toId, radiusStart, densityStart, radiusEnd, densityEnd);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddEffectSourceSegmentFromScript(EffectSource* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ID, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT };
    s32 fromId, toId;
    f32 radiusStart, densityStart, radiusEnd, densityEnd;
    result = StoreScriptArgumentsVa(6, args, kinds, &fromId, &toId, &radiusStart, &densityStart, &radiusEnd, &densityEnd);
    AddEffectSourceSegment(obj, fromId, toId, radiusStart, densityStart, radiusEnd, densityEnd);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue TriggerEffectFromScript(EffectBurst* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TriggerEffect(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The flags say which of the effect's settings the arguments replace (SpawnMessageFlag).
ScriptValue TriggerEffectWithMessageFromScript(EffectBurst* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_OBJECT, ARG_VECTOR, ARG_VECTOR, ARG_FLOAT, ARG_FLOAT };
    Vec4 direction;
    Vec4 point;
    s32 flags;
    PlacedObject* owner;
    f32 scale;
    f32 radius;

    result = StoreScriptArgumentsVa(6, args, kinds, &flags, &owner, &direction, &point, &scale, &radius);
    TriggerEffectWithMessage(obj, flags, owner, &direction, &point, scale, radius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue TriggerEffectGroupFromScript(TriggeredEffectGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TriggerEffect(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue TriggerEffectGroupWithMessageFromScript(TriggeredEffectGroup* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_OBJECT, ARG_VECTOR, ARG_VECTOR, ARG_FLOAT, ARG_FLOAT };
    Vec4 direction;
    Vec4 point;
    s32 flags;
    PlacedObject* owner;
    f32 scale;
    f32 radius;

    result = StoreScriptArgumentsVa(6, args, kinds, &flags, &owner, &direction, &point, &scale, &radius);
    TriggerEffectWithMessage(obj, flags, owner, &direction, &point, scale, radius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue CreateStateWalkerFromScript(StateGraph* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_ID, ARG_ENUM };
    BaseObject* object;
    s32 startKey;
    s32 playFlags;
    result = StoreScriptArgumentsVa(3, args, kinds, &object, &startKey, &playFlags);
    SetScriptValueObject(&result, CreateStateWalker(obj, object, startKey, playFlags));
    return result;
}

ScriptValue DestroyStateWalkerFromScript(StateWalker* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DestroyStateWalker(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Scatters minCount to maxCount coins around the point.
ScriptValue ScatterRandomCoinsFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_INT, ARG_VECTOR };
    Vec4 center;
    s32 minCount;
    s32 maxCount;
    result = StoreScriptArgumentsVa(3, args, kinds, &minCount, &maxCount, &center);
    ScatterRandomCoins(obj, minCount, maxCount, &center);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Replaces the world's stack of settings with this one.
ScriptValue SetIopChannel2SettingFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_INT };
    s32 index;
    s32 value;
    result = StoreScriptArgumentsVa(2, args, kinds, &index, &value);
    SetIopChannel2Setting(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PushIopChannel2SettingFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_INT };
    s32 index;
    s32 value;
    result = StoreScriptArgumentsVa(2, args, kinds, &index, &value);
    PushIopChannel2Setting(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Goes back to the setting below the top one. The last setting is never removed.
ScriptValue PopIopChannel2SettingFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PopIopChannel2Setting(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue IsLevelVisitedFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsLevelVisited(obj, level));
    return result;
}

// Whether the level's treasure key has been found.
ScriptValue IsKeyFoundFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsKeyFound(obj, level));
    return result;
}

ScriptValue IsVaultOpenedFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsVaultOpened(obj, level));
    return result;
}

// Whether the level's Master Thief Sprint has been beaten.
ScriptValue IsSprintBeatenFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsSprintBeaten(obj, level));
    return result;
}

// Whether a goal of the level is open: here the key, in the next two functions the vault and the sprint. The goals
// open in that order after the visit, but by what is done in the current level (IsKeyUnlocked).
ScriptValue IsKeyUnlockedFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsKeyUnlocked(obj, level));
    return result;
}

ScriptValue IsVaultUnlockedFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsVaultUnlocked(obj, level));
    return result;
}

ScriptValue IsSprintUnlockedFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_LEVEL };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueBool(&result, IsSprintUnlocked(obj, level));
    return result;
}

ScriptValue SetLevelSavedValueFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_LEVEL, ARG_ID, ARG_INT };
    s32 level;
    s32 key;
    s32 value;
    result = StoreScriptArgumentsVa(3, args, kinds, &level, &key, &value);
    SetLevelSavedValue(obj, level, key, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue GetLevelSavedValueFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_LEVEL, ARG_ID };
    s32 level;
    s32 key;
    result = StoreScriptArgumentsVa(2, args, kinds, &level, &key);
    SetScriptValueInt(&result, GetLevelSavedValue(obj, level, key));
    return result;
}

ScriptValue IsEpisodeVisitedFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 episode;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &episode);
    SetScriptValueBool(&result, IsEpisodeVisited(obj, episode));
    return result;
}

ScriptValue IsBossBeatenFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 episode;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &episode);
    SetScriptValueBool(&result, IsBossBeaten(obj, episode));
    return result;
}

// Returns the save's completion percentage.
ScriptValue GetSaveCompletionPercentFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueInt(&result, GetSaveCompletionPercent(obj));
    return result;
}

// Ends the caption or cutscene of the step sequence that is running.
ScriptValue PopActiveSequenceElementFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PopActiveSequenceElement(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The page's answer goes to the state walker.
ScriptValue ShowPauseMenuPageForWalkerFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_OBJECT };
    s32 page;
    StateWalker* walker;
    result = StoreScriptArgumentsVa(2, args, kinds, &page, &walker);
    ShowPauseMenuPageForWalker(obj, page, walker);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The letterbox bars stay as long as anything holds them.
ScriptValue ShowLetterboxFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ShowLetterbox(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue HideLetterboxFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    HideLetterbox(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Returns a handle for RemoveSoundLevelFromScript.
ScriptValue PushSoundLevelFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 level;
    s32 kinds[] = { ARG_INT };
    result = StoreScriptArgumentsVa(1, args, kinds, &level);
    SetScriptValueInt(&result, (s32)PushSoundLevelBuiltin(obj, level));
    return result;
}

ScriptValue RemoveSoundLevelFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    SoundLevelEntry* handle; // the handle PushSoundLevelFromScript returned as an int
    s32 kinds[] = { ARG_INT };
    result = StoreScriptArgumentsVa(1, args, kinds, &handle);
    RemoveSoundLevelBuiltin(obj, handle);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetMusicParamFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_INT };
    s32 index;
    s32 value;
    result = StoreScriptArgumentsVa(2, args, kinds, &index, &value);
    SetMusicParamBuiltin(obj, index, value);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue GetMusicParamFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 index;
    s32 kinds[] = { ARG_INT };
    result = StoreScriptArgumentsVa(1, args, kinds, &index);
    SetScriptValueInt(&result, GetMusicParamBuiltin(obj, index));
    return result;
}

// The second argument is not used.
ScriptValue ReadBackMusicParamFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_BOOL };
    s32 index;
    s32 ignored;
    result = StoreScriptArgumentsVa(2, args, kinds, &index, &ignored);
    ReadBackMusicParamBuiltin(obj, index, ignored);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The flag stays set as long as anything holds it.
ScriptValue AcquirePadSelectFlagFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AcquirePadSelectFlag(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ReleasePadSelectFlagFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ReleasePadSelectFlag(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Keeps Sly from using one of his thief moves in this level.
ScriptValue DisallowVaultRewardFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 bit;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &bit);
    DisallowWorldVaultReward(obj, bit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AllowVaultRewardFromScript(World* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 bit;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &bit);
    AllowWorldVaultReward(obj, bit);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PushCameraViewModeFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 mode;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &mode);
    PushCameraViewMode(obj, mode);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PopCameraViewModeFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueInt(&result, PopCameraViewMode(obj));
    return result;
}

ScriptValue GetCameraViewModeFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetScriptValueInt(&result, GetCameraViewMode(obj));
    return result;
}

ScriptValue SetCameraFramedObjectFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT };
    PlacedObject* framedObject;
    f32 frameFraction;
    f32 framedRadius;
    result = StoreScriptArgumentsVa(3, args, kinds, &framedObject, &frameFraction, &framedRadius);
    SetCameraFramedObject(obj, framedObject, frameFraction, framedRadius);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue StartCameraShakeFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StartCameraShake(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SnapCameraWithoutAngleFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SnapCameraWithoutAngle(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue IsSphereInCameraViewFromScript(Camera* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_VECTOR, ARG_FLOAT, ARG_FLOAT };
    Vec4 center;
    f32 radius;
    f32 fadeDistance;
    result = StoreScriptArgumentsVa(3, args, kinds, &center, &radius, &fadeDistance);
    SetScriptValueBool(&result, IsSphereInCameraView(obj, &center, radius, fadeDistance));
    return result;
}

// Hands the camera to the camera shot.
ScriptValue StartCameraShotViewFromScript(CameraShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StartCameraShotView(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Takes the camera back from the camera shot.
ScriptValue StopCameraShotViewFromScript(CameraShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StopCameraShotView(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ClearHazardReturnPointsFromScript(ContactHazard* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearHazardReturnPoints(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue CollectClueBottleFromScript(ClueBottle* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TakeClueBottle(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetAgentStateClipIdFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_ID };
    s32 state;
    s32 id;
    result = StoreScriptArgumentsVa(2, args, kinds, &state, &id);
    SetAgentStateClipId(obj, state, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetAgentStateClipFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_ID };
    s32 state;
    s32 id;
    result = StoreScriptArgumentsVa(2, args, kinds, &state, &id);
    SetAgentStateClip(obj, state, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue GetAgentStateClipFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 state;
    s32 kinds[] = { ARG_ENUM };
    result = StoreScriptArgumentsVa(1, args, kinds, &state);
    SetScriptValueObject(&result, GetAgentStateClip(obj, state));
    return result;
}

ScriptValue AddAgentClipGroupFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ID, ARG_ID, ARG_ID };
    s32 firstClip;
    s32 secondClip;
    s32 thirdClip;
    s32 fourthClip;
    result = StoreScriptArgumentsVa(4, args, kinds, &firstClip, &secondClip, &thirdClip, &fourthClip);
    AddAgentClipGroup(obj, firstClip, secondClip, thirdClip, fourthClip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddAgentAttackPartFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ENUM };
    s32 id;
    s32 hitKind;
    result = StoreScriptArgumentsVa(2, args, kinds, &id, &hitKind);
    AddAgentAttackPart(obj, id, hitKind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddAgentHitClipFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_ID };
    s32 attackMask;
    s32 id;
    result = StoreScriptArgumentsVa(2, args, kinds, &attackMask, &id);
    AddAgentHitClip(obj, attackMask, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Keeps the agent in a state, playing a clip; a state of -1 lets it choose for itself again.
ScriptValue ForceAgentStateFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_OBJECT };
    s32 state;
    Animation* clip;
    result = StoreScriptArgumentsVa(2, args, kinds, &state, &clip);
    ForceAgentState(obj, state, clip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetAgentStateShapeIdFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_ID };
    s32 state;
    s32 id;
    result = StoreScriptArgumentsVa(2, args, kinds, &state, &id);
    SetAgentStateShapeId(obj, state, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue LeapAgentToPathPointFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    obj->descriptor()->leapToPathPoint(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetAgentPatrolClipFromScript(Agent* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Animation* clip;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &clip);
    SetAgentPatrolClip(obj, clip);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetFlashlightGuardLookTargetIdFromScript(FlashlightGuard* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_ID };
    s32 state;
    s32 id;
    result = StoreScriptArgumentsVa(2, args, kinds, &state, &id);
    SetFlashlightGuardLookTargetId(obj, state, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue StartExplosiveCountdownFromScript(Explosive* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 seconds;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &seconds);
    StartExplosiveCountdown(obj, seconds);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue DetonateExplosiveFromScript(Explosive* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DetonateExplosive(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Throws Sly to the target, leaving at an angle, with his steering in the air scaled.
ScriptValue LaunchPlayerOnArcFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_VECTOR, ARG_FLOAT, ARG_FLOAT };
    Vec4 target;
    f32 angle;
    f32 steerScale;
    result = StoreScriptArgumentsVa(3, args, kinds, &target, &angle, &steerScale);
    LaunchPlayerOnArc(obj, &target, angle, steerScale);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue DropPlayerFromHoldFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DropPlayerFromHold(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Has no effect.
ScriptValue IgnorePlayerArgumentFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 ignored;
    s32 kinds[] = { ARG_BOOL };
    result = StoreScriptArgumentsVa(1, args, kinds, &ignored);
    IgnorePlayerArgument(obj, ignored);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue GrabPlayerClimbableFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Climbable* climbable;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &climbable);
    GrabClimbable(obj, climbable);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetPlayerScriptedFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 scripted;
    s32 kinds[] = { ARG_BOOL };
    result = StoreScriptArgumentsVa(1, args, kinds, &scripted);
    SetPlayerScripted(obj, scripted);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetStunActiveFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 active;
    s32 kinds[] = { ARG_BOOL };
    result = StoreScriptArgumentsVa(1, args, kinds, &active);
    SetStunActive(obj, active);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue DropPlayerExplosiveHatFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    DropPlayerExplosiveHat(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue QueuePlayerKeyLockFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    KeyLock* keyLock;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &keyLock);
    QueuePlayerKeyLock(obj, keyLock);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue QueuePlayerTreasureKeyFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Pickup* treasureKey;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &treasureKey);
    QueuePlayerTreasureKey(obj, treasureKey);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue QueuePlayerPickupFromScript(Player* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Pickup* pickup;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &pickup);
    QueuePlayerPickup(obj, pickup);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetAimBlendGridRestCoordFromScript(AimBlendGrid* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT };
    f32 x;
    f32 y;
    f32 z;
    result = StoreScriptArgumentsVa(3, args, kinds, &x, &y, &z);
    SetAimBlendGridRestCoord(obj, x, y, z);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Sets the rest coordinate instead, and marks that the origin has one of its own (SetAimBlendGridOriginCoord).
ScriptValue SetAimBlendGridOriginCoordFromScript(AimBlendGrid* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT };
    f32 x;
    f32 y;
    f32 z;
    result = StoreScriptArgumentsVa(3, args, kinds, &x, &y, &z);
    SetAimBlendGridOriginCoord(obj, x, y, z);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ClearDartShooterRangeFromScript(DartShooter* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearDartShooterRange(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Called for the player or a rat that comes into range of the dart shooter.
ScriptValue NoteObjectInDartShooterRangeFromScript(DartShooter* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    BaseObject* object;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &object);
    NoteObjectInDartShooterRange(obj, object);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddShotIgnoredIdFromScript(ExplosiveShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    AddShotIgnoredId(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddShotIgnoredKindFromScript(ExplosiveShot* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kind;
    s32 kinds[] = { ARG_CLASS_KIND };
    result = StoreScriptArgumentsVa(1, args, kinds, &kind);
    AddShotIgnoredKind(obj, kind);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddPatrolStopWalkerTargetFromScript(PatrolStop* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_BOOL, ARG_ID, ARG_ID, ARG_ID };
    s32 isOn;
    s32 id;
    s32 graphId;
    s32 state;
    result = StoreScriptArgumentsVa(4, args, kinds, &isOn, &id, &graphId, &state);
    AddPatrolStopWalkerTarget(obj, isOn, id, graphId, state);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetCurrentCarmelitaFromScript(Carmelita* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetCurrentCarmelita(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ClearCurrentCarmelitaFromScript(Carmelita* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearCurrentCarmelita(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddObjectPoolEntryFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_INT, ARG_BOOL, ARG_BOOL };
    s32 id;
    s32 entryCount;
    s32 keepsObjects;
    s32 enabled;
    result = StoreScriptArgumentsVa(4, args, kinds, &id, &entryCount, &keepsObjects, &enabled);
    AddObjectPoolEntry(obj, id, entryCount, keepsObjects, enabled);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue EnableObjectPoolEntryFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    EnableObjectPoolEntry(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue DisableObjectPoolEntryFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    DisableObjectPoolEntry(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Sets how many of the entry's objects can be chosen, at most its total.
ScriptValue SetObjectPoolEntryCountFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_INT };
    s32 id;
    s32 entryCount;
    result = StoreScriptArgumentsVa(2, args, kinds, &id, &entryCount);
    SetObjectPoolEntryCount(obj, id, entryCount);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ChooseObjectPoolItemFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ChoosePoolObject(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Returns whether an object was launched.
ScriptValue LaunchChosenPoolObjectFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 aimAtTarget;
    s32 kinds[] = { ARG_BOOL };
    result = StoreScriptArgumentsVa(1, args, kinds, &aimAtTarget);
    SetScriptValueBool(&result, LaunchChosenPoolObject(obj, aimAtTarget));
    return result;
}

ScriptValue ResetObjectPoolLaunchFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetObjectPoolLaunch(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ResetObjectPoolTargetFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetObjectPoolTarget(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ClearObjectPoolHeadingFromScript(ObjectPool* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ClearObjectPoolHeading(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetStepSequenceFramedCaptionModeFromScript(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetStepSequenceFramedCaptionMode(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetStepSequenceCutsceneModeFromScript(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SetStepSequenceCutsceneMode(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Counts this sequence as played once another one, by its level and played flag, has been.
ScriptValue AddStepSequencePlayedSlotFromScript(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_LEVEL, ARG_ID };
    s32 levelId;
    u32 slotId;
    result = StoreScriptArgumentsVa(2, args, kinds, &levelId, &slotId);
    AddStepSequencePlayedSlot(obj, levelId, slotId);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue TriggerStepSequenceFromScript(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TriggerStepSequence(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Has no effect while the sequence is waiting or running.
ScriptValue ResetStepSequenceFromScript(StepSequence* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetStepSequence(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue TryKeyLockFromScript(KeyLock* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    TryKeyLock(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddOscillatorWaveFromScript(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AddOscillatorWave(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddOscillatorWobbleFromScript(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AddOscillatorWobble(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddWobbleTurnOctaveFromScript(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT };
    f32 weight;
    f32 frequency;
    f32 offset;
    f32 damping;
    result = StoreScriptArgumentsVa(4, args, kinds, &weight, &frequency, &offset, &damping);
    AddWobbleTurnOctave(obj, weight, frequency, offset, damping);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddWobbleTiltOctaveFromScript(Oscillator* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_FLOAT, ARG_FLOAT, ARG_FLOAT, ARG_FLOAT };
    f32 weight;
    f32 frequency;
    f32 offset;
    f32 damping;
    result = StoreScriptArgumentsVa(4, args, kinds, &weight, &frequency, &offset, &damping);
    AddWobbleTiltOctave(obj, weight, frequency, offset, damping);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AdvanceMuggshotBossPhaseFromScript(MuggshotBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AdvanceMuggshotBossPhase(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Adds a line to one of the vault's reactions (VaultReaction).
ScriptValue AddVaultReactionLineFromScript(Vault* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ENUM, ARG_ID };
    s32 reaction;
    s32 lineId;
    result = StoreScriptArgumentsVa(2, args, kinds, &reaction, &lineId);
    AddVaultReactionLine(obj, reaction, lineId);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddVehicleLapMarkerFromScript(Vehicle* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    ZoneShape* marker;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &marker);
    AddVehicleLapMarker(obj, marker);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddVehicleZoneMarkerFromScript(Vehicle* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_FLOAT, ARG_FLOAT, ARG_OBJECT, ARG_OBJECT };
    ZoneShape* zone;
    f32 grip;
    f32 maxSpeed;
    BaseObject* spinEmitter;
    BaseObject* trailEmitter;
    result = StoreScriptArgumentsVa(5, args, kinds, &zone, &grip, &maxSpeed, &spinEmitter, &trailEmitter);
    AddVehicleZoneMarker(obj, zone, grip, maxSpeed, spinEmitter, trailEmitter);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ResetVehicleFromScript(Vehicle* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetVehicle(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue IsPointInsideZoneShapeFromScript(ZoneShape* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Vec4 point;
    s32 kinds[] = { ARG_VECTOR };
    result = StoreScriptArgumentsVa(1, args, kinds, &point);
    SetScriptValueBool(&result, IsPointInsideZoneShape(obj, &point));
    return result;
}

ScriptValue IsPointInFlashlightBeamFromScript(FlashlightBeam* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Vec4 point;
    s32 kinds[] = { ARG_VECTOR };
    result = StoreScriptArgumentsVa(1, args, kinds, &point);
    SetScriptValueBool(&result, IsPointInFlashlightBeam(obj, &point));
    return result;
}

// Returns whether the agent was added to Murray's threats.
ScriptValue AddMurrayThreatFromScript(Murray* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Agent* agent;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &agent);
    SetScriptValueBool(&result, AddMurrayThreat(obj, agent));
    return result;
}

// The robo-falcon flies the path in this many seconds.
ScriptValue SetRoboFalconPathFromScript(RoboFalcon* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_FLOAT };
    PathCurveObject* path;
    f32 duration;
    result = StoreScriptArgumentsVa(2, args, kinds, &path, &duration);
    SetRoboFalconPath(obj, path, duration);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue ResetPlayerCommandQueueFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    ResetPlayerCommandQueue(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue BindPlayerCommandQueueFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    Player* player;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &player);
    BindPlayerCommandQueue(obj, player);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue UnbindPlayerCommandQueueFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    UnbindPlayerCommandQueue(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddFindObjectCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    AddFindObjectCommand(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddPlaceCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    AddPlaceCommand(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddLookAtNodeCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    AddLookAtNodeCommand(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddScriptEventCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 event;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &event);
    AddScriptEventCommand(obj, event);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddForceCameraZoneCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 id;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &id);
    AddForceCameraZoneCommand(obj, id);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddWaitCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_FLOAT };
    s32 id;
    f32 seconds;
    result = StoreScriptArgumentsVa(2, args, kinds, &id, &seconds);
    AddWaitCommand(obj, id, seconds);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddJumpCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ENUM, ARG_ENUM, ARG_BOOL };
    s32 id;
    s32 jump;
    s32 landHard;
    s32 noWait;
    result = StoreScriptArgumentsVa(4, args, kinds, &id, &jump, &landHard, &noWait);
    AddJumpCommand(obj, id, jump, landHard, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddWalkToNodeCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_FLOAT, ARG_BOOL };
    s32 id;
    f32 stickLevel;
    s32 noWait;
    result = StoreScriptArgumentsVa(3, args, kinds, &id, &stickLevel, &noWait);
    AddWalkToNodeCommand(obj, id, noWait, stickLevel);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddFollowClimbCurveCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_FLOAT, ARG_BOOL };
    s32 id;
    f32 stickLevel;
    s32 noWait;
    result = StoreScriptArgumentsVa(3, args, kinds, &id, &stickLevel, &noWait);
    AddFollowClimbCurveCommand(obj, id, noWait, stickLevel);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddMoveCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_ENUM, ARG_BOOL };
    s32 id;
    s32 move;
    s32 noWait;
    result = StoreScriptArgumentsVa(3, args, kinds, &id, &move, &noWait);
    AddMoveCommand(obj, id, move, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddPlayAnimationCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_ID, ARG_BOOL };
    s32 id;
    s32 noWait;
    result = StoreScriptArgumentsVa(2, args, kinds, &id, &noWait);
    AddPlayAnimationCommand(obj, id, noWait);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddClockScaleCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    f32 clockScale;
    s32 kinds[] = { ARG_FLOAT };
    result = StoreScriptArgumentsVa(1, args, kinds, &clockScale);
    AddClockScaleCommand(obj, clockScale);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddWaitLeapEndCommandFromScript(PlayerCommandQueue* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    AddWaitLeapEndCommand(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue StartScreenFlashFromScript(ScreenFlash* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    StartScreenFlash(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PlayClockwerkBossHitAnimationFromScript(ClockwerkBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PlayClockwerkBossHitAnimation(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// An id of -1 sets none.
ScriptValue SetClockwerkBossHitAnimationFromScript(ClockwerkBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 animationId;
    s32 kinds[] = { ARG_ID };
    result = StoreScriptArgumentsVa(1, args, kinds, &animationId);
    SetClockwerkBossHitAnimation(obj, animationId);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PlaceJetpackAtAnchorFromScript(Jetpack* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    PlaceJetpackAtAnchor(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetMzRubyBossPendingTimelineFromScript(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    MzRubyTimeline* timeline;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &timeline);
    SetMzRubyBossPendingTimeline(obj, timeline);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue EndMzRubyBossTimelineFromScript(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    EndMzRubyBossTimeline(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Keeps the animation player in time with the music, its animation lasting this many beats.
ScriptValue AddMzRubyBossSyncedPlayerFromScript(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_INT };
    AnimationPlayer* player;
    s32 beats;
    result = StoreScriptArgumentsVa(2, args, kinds, &player, &beats);
    AddMzRubyBossSyncedPlayer(obj, player, beats);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue RemoveMzRubyBossSyncedPlayerFromScript(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    AnimationPlayer* player;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &player);
    RemoveMzRubyBossSyncedPlayer(obj, player);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SkipMzRubyBossFirstRoundFromScript(MzRubyBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    result = StoreScriptArgumentsVa(0, args, NULL);
    SkipMzRubyBossFirstRound(obj);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AppendMzRubyTimelineNoteFromScript(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_FLOAT, ARG_ENUM };
    s32 bar;
    f32 beat;
    s32 note;
    result = StoreScriptArgumentsVa(3, args, kinds, &bar, &beat, &note);
    AppendMzRubyTimelineNote(obj, bar, beat, note);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AppendMzRubyTimelineScriptEventFromScript(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_FLOAT, ARG_ID };
    s32 bar;
    f32 beat;
    s32 event;
    result = StoreScriptArgumentsVa(3, args, kinds, &bar, &beat, &event);
    AppendMzRubyTimelineScriptEvent(obj, bar, beat, event);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AppendMzRubyTimelineResponseStartFromScript(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_FLOAT };
    s32 bar;
    f32 beat;
    result = StoreScriptArgumentsVa(2, args, kinds, &bar, &beat);
    AppendMzRubyTimelineResponseStart(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AppendMzRubyTimelineResponseEndFromScript(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_FLOAT };
    s32 bar;
    f32 beat;
    result = StoreScriptArgumentsVa(2, args, kinds, &bar, &beat);
    AppendMzRubyTimelineResponseEnd(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AppendMzRubyTimelineCallStartFromScript(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_FLOAT };
    s32 bar;
    f32 beat;
    result = StoreScriptArgumentsVa(2, args, kinds, &bar, &beat);
    AppendMzRubyTimelineCallStart(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AppendMzRubyTimelineCallEndFromScript(MzRubyTimeline* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_INT, ARG_FLOAT };
    s32 bar;
    f32 beat;
    result = StoreScriptArgumentsVa(2, args, kinds, &bar, &beat);
    AppendMzRubyTimelineCallEnd(obj, bar, beat);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue SetPandaKingBossHitAnimationsFromScript(PandaKingBoss* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_OBJECT, ARG_OBJECT };
    Animation* hitAnimation;
    Animation* backhandHitAnimation;
    Animation* jumpAttackHitAnimation;
    result = StoreScriptArgumentsVa(3, args, kinds, &hitAnimation, &backhandHitAnimation, &jumpAttackHitAnimation);
    SetPandaKingBossHitAnimations(obj, hitAnimation, backhandHitAnimation, jumpAttackHitAnimation);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue KnockBackHackingAvatarFromScript(HackingAvatar* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    BaseObject* hitter;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &hitter);
    KnockBackHackingAvatar(obj, hitter);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue AddHackingAvatarPlacePointFromScript(HackingAvatar* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    BaseObject* placePoint;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &placePoint);
    AddHackingAvatarPlacePoint(obj, placePoint);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

ScriptValue PlaceHackingAvatarItemFromScript(HackingAvatar* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    PlacedObject* item;
    s32 kinds[] = { ARG_OBJECT };
    result = StoreScriptArgumentsVa(1, args, kinds, &item);
    PlaceHackingAvatarItem(obj, item);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// A forced hit ends the decoy at once.
ScriptValue TakeDecoyHitFromScript(Decoy* obj, s32 count, ScriptValue* args)
{
    ScriptValue result;
    s32 kinds[] = { ARG_OBJECT, ARG_BOOL };
    PlacedObject* hitter;
    s32 forced;
    result = StoreScriptArgumentsVa(2, args, kinds, &hitter, &forced);
    TakeDecoyHit(obj, hitter, forced);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The macros RegisterObjectProperties lists the properties with: each fills the record at p and
// steps to the next. A property's accesses are given as clauses, each a flag, the member of
// the record it needs and that member's value: how scripts read it (GET_...), how they write it
// (SET_...), how a level file's record loads it (LOAD_...), the object that holds the field
// (IN_TARGET) and the value a new object starts with (DEFAULT_...).
#define GET_FIELD(Class, field) PROP_GET_FIELD, getter, offsetof(Class, field)
#define GET_FUNCTION(function) PROP_GET_FUNCTION, getter, (sptr)function
#define SET_FIELD(Class, field) PROP_SET_FIELD, putter, offsetof(Class, field)
#define SET_FUNCTION(function) PROP_SET_FUNCTION, putter, (sptr)function
#define SET_METHOD(Descriptor, slot) PROP_SET_METHOD, putter, offsetof(Descriptor, slot)
#define LOAD_FIELD(Class, field) PROP_LOAD_FIELD, loader, offsetof(Class, field)
#define LOAD_FUNCTION(function) PROP_LOAD_FUNCTION, loader, (sptr)function
#define IN_TARGET(function) PROP_IN_TARGET, target, (PropertyTargetFn)function
#define DEFAULT_INT(number) PROP_CLASS_DEFAULT, intValue, number
#define DEFAULT_FLOAT(number) PROP_CLASS_DEFAULT, floatValue, number

// Fills one record from a value type and one to four clauses, taken apart by the FILL_... macro.
#define PROPERTY_1(valueType, a) FILL_PROPERTY_1(valueType, a)
#define PROPERTY_2(valueType, a, b) FILL_PROPERTY_2(valueType, a, b)
#define PROPERTY_3(valueType, a, b, c) FILL_PROPERTY_3(valueType, a, b, c)
#define PROPERTY_4(valueType, a, b, c, d) FILL_PROPERTY_4(valueType, a, b, c, d)
#define FILL_PROPERTY_1(valueType, flagA, memberA, a) \
    p->type = valueType; p->flags = flagA; p->memberA = a; p++
#define FILL_PROPERTY_2(valueType, flagA, memberA, a, flagB, memberB, b) \
    p->type = valueType; p->flags = flagA | flagB; p->memberA = a; p->memberB = b; p++
#define FILL_PROPERTY_3(valueType, flagA, memberA, a, flagB, memberB, b, flagC, memberC, c) \
    p->type = valueType; p->flags = flagA | flagB | flagC; p->memberA = a; p->memberB = b; p->memberC = c; p++
#define FILL_PROPERTY_4(valueType, flagA, memberA, a, flagB, memberB, b, flagC, memberC, c, flagD, memberD, d) \
    p->type = valueType; p->flags = flagA | flagB | flagC | flagD; \
    p->memberA = a; p->memberB = b; p->memberC = c; p->memberD = d; p++

// A field of the object that scripts read and write and a level file loads.
#define FIELD_PROPERTY(valueType, Class, field) \
    PROPERTY_3(valueType, GET_FIELD(Class, field), SET_FIELD(Class, field), LOAD_FIELD(Class, field))
// The same with a class default.
#define FIELD_INT_DEFAULT_PROPERTY(valueType, Class, field, number) \
    PROPERTY_4(valueType, GET_FIELD(Class, field), SET_FIELD(Class, field), LOAD_FIELD(Class, field), \
        DEFAULT_INT(number))
#define FIELD_FLOAT_DEFAULT_PROPERTY(valueType, Class, field, number) \
    PROPERTY_4(valueType, GET_FIELD(Class, field), SET_FIELD(Class, field), LOAD_FIELD(Class, field), \
        DEFAULT_FLOAT(number))
// The same for a field of the object that targetFunction returns.
#define TARGET_FIELD_PROPERTY(valueType, targetFunction, Class, field) \
    PROPERTY_4(valueType, GET_FIELD(Class, field), SET_FIELD(Class, field), LOAD_FIELD(Class, field), \
        IN_TARGET(targetFunction))

// A method of the object: a script function of `count` arguments that scripts call.
#define CALLABLE_PROPERTY(resultType, function, count) \
    p->type = resultType; p->flags = PROP_CALLABLE; p->getter = 0; p->method = (sptr)function; \
    p->argCount = count; p++
// A script function that a level file's record calls as the object loads: the record's loadCall, which shares its
// word with getter.
#define LOAD_CALL_PROPERTY(function, count) \
    p->type = ARG_FUNCTION; p->flags = PROP_LOAD_CALL; p->getter = (sptr)function; p->method = 0; \
    p->argCount = count; p++
// A script function for both.
#define CALL_PROPERTY(function, count) \
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; p->getter = p->method = (sptr)function; \
    p->argCount = count; p++
// A different function for each: loadFunction as the object loads, function from scripts.
#define SPLIT_CALL_PROPERTY(loadFunction, function, count) \
    p->type = ARG_FUNCTION; p->flags = PROP_CALLABLE | PROP_LOAD_CALL; \
    p->getter = (sptr)loadFunction; p->method = (sptr)function; p->argCount = count; p++

// A property that nothing can read, write or load.
#define UNUSED_PROPERTY(valueType) p->type = valueType; p->flags = 0; p++

// Registers every property of the game's classes in g_objectPropertyDescriptors, in the order of
// ObjectProperty (object_property.h), at startup. A record keeps zero in what its property does not use.
void RegisterObjectProperties()
{
    PropertyDescriptor* p = g_objectPropertyDescriptors;

    // Every script object
    PROPERTY_1(ARG_CLASS_KIND, GET_FUNCTION(GetObjectClassId));
    CALLABLE_PROPERTY(ARG_BOOL, IsObjectOfKindFromScript, 1);

    // CLASS_OBJECT
    SPLIT_CALL_PROPERTY(QueueObjectRemovalAtStartFromScript, RemoveObjectFromParentListFromScript, 0);
    PROPERTY_1(ARG_PAIR, LOAD_FUNCTION(QueueObjectRemovalIfAssistInRange));
    CALLABLE_PROPERTY(ARG_FUNCTION, AddObjectToParentListFromScript, 0);
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_OBJECT, CreateObjectCopyFromScript, 2);
    PROPERTY_1(ARG_OBJECT | CLASS_WORLD, GET_FIELD(BaseObject, world));
    PROPERTY_1(ARG_BOOL, GET_FUNCTION(GetObjectAttached));
    PROPERTY_1(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(BaseObject, parent));
    CALLABLE_PROPERTY(ARG_FUNCTION, ReparentObjectFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsObjectDescendantOfFromScript, 1);
    PROPERTY_1(ARG_ID, GET_FIELD(BaseObject, id));
    PROPERTY_1(ARG_ID, GET_FUNCTION(GetObjectGroupId));
    CALLABLE_PROPERTY(ARG_BOOL, MatchesObjectIdFromScript, 1);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyBoolFromScript, 2);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyIntFromScript, 2);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyFloatFromScript, 2);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyQuadraticFromScript, 2);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyPairFromScript, 2);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyIdFromScript, 2);
    LOAD_CALL_PROPERTY(SetCustomObjectPropertyVectorFromScript, 2);

    // CLASS_PLACED_OBJECT
    PROPERTY_1(ARG_VECTOR, LOAD_FUNCTION(StorePlacedObjectLocalVelocity));
    PROPERTY_1(ARG_VECTOR, LOAD_FUNCTION(StorePlacedObjectLocalSpin));
    PROPERTY_2(ARG_ID, LOAD_FIELD(AnimationStart, key), IN_TARGET(EnsureAnimationStart));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(AnimationStart, value), IN_TARGET(EnsureAnimationStart));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(AnimationStart, speedScale), IN_TARGET(EnsureAnimationStart));
    PROPERTY_2(ARG_ENUM | ENUM_ANIMATION_START_MODE, LOAD_FIELD(AnimationStart, mode),
        IN_TARGET(EnsureAnimationStart));
    CALLABLE_PROPERTY(ARG_FUNCTION, InvalidateObjectLightingFromScript, 0);
    PROPERTY_1(ARG_BOOL, GET_FUNCTION(GetPlacedObjectFrozen));
    PROPERTY_2(ARG_VECTOR, GET_FIELD(PlacedObject, pos), SET_METHOD(PlacedObjectDescriptor, setPosition));
    PROPERTY_2(ARG_VECTOR, GET_FIELD(PlacedObject, initialPos), SET_FIELD(PlacedObject, initialPos));
    PROPERTY_1(ARG_VECTOR, GET_FIELD(PlacedObject, worldPos));
    PROPERTY_2(ARG_MATRIX, GET_FIELD(PlacedObject, rot), SET_METHOD(PlacedObjectDescriptor, setRotation));
    PROPERTY_2(ARG_MATRIX, GET_FIELD(PlacedObject, initialRot), SET_FIELD(PlacedObject, initialRot));
    PROPERTY_1(ARG_MATRIX, GET_FIELD(PlacedObject, worldRot));
    PROPERTY_3(ARG_VECTOR, GET_FUNCTION(GetRotationDegrees), SET_FUNCTION(SetRotationDegrees),
        LOAD_FUNCTION(SetRotationDegrees));
    PROPERTY_2(ARG_VECTOR, GET_FUNCTION(GetPlacedObjectLocalVelocity), SET_FUNCTION(SetPlacedObjectLocalVelocity));
    PROPERTY_2(ARG_VECTOR, GET_FIELD(PlacedObject, spin), SET_METHOD(PlacedObjectDescriptor, setSpin));
    PROPERTY_1(ARG_VECTOR, GET_FIELD(PlacedObject, acceleration));
    PROPERTY_1(ARG_VECTOR, GET_FIELD(PlacedObject, spinAcceleration));
    PROPERTY_1(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(PlacedObject, root));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetObjectShadowRadius), SET_FUNCTION(SetObjectShadowRadius),
        LOAD_FUNCTION(SetObjectShadowRadius));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetObjectShadowDepth), SET_FUNCTION(SetObjectShadowDepth),
        LOAD_FUNCTION(SetObjectShadowDepth));
    PROPERTY_3(ARG_BOOL, GET_FUNCTION(GetProjectorPresent), SET_FUNCTION(SetProjectorPresent),
        LOAD_FUNCTION(SetProjectorPresent));
    PROPERTY_3(ARG_ID, GET_FUNCTION(GetProjectorImage), SET_FUNCTION(SetProjectorImage),
        LOAD_FUNCTION(SetProjectorImage));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetProjectorNearHalfWidth), SET_FUNCTION(SetProjectorNearHalfWidth),
        LOAD_FUNCTION(SetProjectorNearHalfWidth));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetProjectorFarHalfWidth), SET_FUNCTION(SetProjectorFarHalfWidth),
        LOAD_FUNCTION(SetProjectorFarHalfWidth));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetProjectorNearDistance), SET_FUNCTION(SetProjectorNearDistance),
        LOAD_FUNCTION(SetProjectorNearDistance));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetProjectorFarDistance), SET_FUNCTION(SetProjectorFarDistance),
        LOAD_FUNCTION(SetProjectorFarDistance));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetProjectorAngle), SET_FUNCTION(SetProjectorAngle),
        LOAD_FUNCTION(SetProjectorAngle));
    PROPERTY_3(ARG_VECTOR, GET_FUNCTION(GetProjectorUp), SET_FUNCTION(SetProjectorUp),
        LOAD_FUNCTION(SetProjectorUp));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetProjectorShadowCasterId));
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetGroupAlwaysActive), LOAD_FUNCTION(SetGroupAlwaysActive));
    PROPERTY_3(ARG_ENUM | ENUM_GROUP_ACTIVITY_MODE, GET_FUNCTION(GetGroupActivityMode),
        SET_FUNCTION(SetGroupActivityMode), LOAD_FUNCTION(SetGroupActivityMode));
    PROPERTY_1(ARG_BOOL, LOAD_FUNCTION(SetRestPositionEnabled));
    PROPERTY_1(ARG_ENUM | ENUM_POSE_SOURCE_MODE, LOAD_FUNCTION(SetRestPositionMode));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetScaledPositionSpring), LOAD_FUNCTION(SetScaledPositionSpring));
    PROPERTY_2(ARG_QUADRATIC, SET_FUNCTION(SetPositionSpring), LOAD_FUNCTION(SetPositionSpring));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetScaledVelocitySpring), LOAD_FUNCTION(SetScaledVelocitySpring));
    PROPERTY_2(ARG_QUADRATIC, SET_FUNCTION(SetVelocitySpring), LOAD_FUNCTION(SetVelocitySpring));
    PROPERTY_1(ARG_BOOL, LOAD_FUNCTION(SetRestRotationEnabled));
    PROPERTY_1(ARG_ENUM | ENUM_POSE_SOURCE_MODE, LOAD_FUNCTION(SetRestRotationMode));
    PROPERTY_2(ARG_INT, SET_FUNCTION(SetRestPoseSourceKey), LOAD_FUNCTION(SetRestPoseSourceKey));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetScaledRotationSpring), LOAD_FUNCTION(SetScaledRotationSpring));
    PROPERTY_2(ARG_QUADRATIC, SET_FUNCTION(SetRotationSpring), LOAD_FUNCTION(SetRotationSpring));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetScaledSpinSpring), LOAD_FUNCTION(SetScaledSpinSpring));
    PROPERTY_2(ARG_QUADRATIC, SET_FUNCTION(SetSpinSpring), LOAD_FUNCTION(SetSpinSpring));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetScaledPositionRamp), LOAD_FUNCTION(SetScaledPositionRamp));
    PROPERTY_2(ARG_RAMP_PROFILE, SET_FUNCTION(SetPositionRamp), LOAD_FUNCTION(SetPositionRamp));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetScaledRotationRamp), LOAD_FUNCTION(SetScaledRotationRamp));
    PROPERTY_2(ARG_RAMP_PROFILE, SET_FUNCTION(SetRotationRamp), LOAD_FUNCTION(SetRotationRamp));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetPositionRampAccelScale), LOAD_FUNCTION(SetPositionRampAccelScale));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetRotationRampAccelScale), LOAD_FUNCTION(SetRotationRampAccelScale));
    PROPERTY_1(ARG_ENUM | ENUM_POSE_SOURCE_MODE, LOAD_FUNCTION(SetDefaultPositionMode));
    PROPERTY_1(ARG_ENUM | ENUM_POSE_SOURCE_MODE, LOAD_FUNCTION(SetDefaultRotationMode));
    UNUSED_PROPERTY(ARG_VECTOR4);
    PROPERTY_1(ARG_ENUM | ENUM_POSE_SOURCE_MODE, LOAD_FUNCTION(SetAimRotationMode));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetAimRange), SET_FUNCTION(SetAimRange), LOAD_FUNCTION(SetAimRange));
    PROPERTY_3(ARG_QUADRATIC, GET_FUNCTION(GetAimYawCurve), SET_FUNCTION(SetAimYawCurve),
        LOAD_FUNCTION(SetAimYawCurve));
    PROPERTY_3(ARG_PAIR, GET_FUNCTION(GetAimYawLimits), SET_FUNCTION(SetAimYawLimits),
        LOAD_FUNCTION(SetAimYawLimits));
    PROPERTY_3(ARG_QUADRATIC, GET_FUNCTION(GetAimPitchCurve), SET_FUNCTION(SetAimPitchCurve),
        LOAD_FUNCTION(SetAimPitchCurve));
    PROPERTY_3(ARG_PAIR, GET_FUNCTION(GetAimPitchLimits), SET_FUNCTION(SetAimPitchLimits),
        LOAD_FUNCTION(SetAimPitchLimits));
    PROPERTY_3(ARG_INT, GET_FUNCTION(GetAimNearKey), SET_FUNCTION(SetAimNearKey), LOAD_FUNCTION(SetAimNearKey));
    PROPERTY_3(ARG_INT, GET_FUNCTION(GetAimFarKey), SET_FUNCTION(SetAimFarKey), LOAD_FUNCTION(SetAimFarKey));
    PROPERTY_2(ARG_ID, GET_FUNCTION(GetAimTargetId), LOAD_FUNCTION(SetAimTargetId));
    PROPERTY_2(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FUNCTION(GetAimTarget), SET_FUNCTION(SetAimTarget));
    CALLABLE_PROPERTY(ARG_FUNCTION, ClearAimHoldFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetAimHoldFromScript, 0);
    CALL_PROPERTY(SetVelocityAimFromScript, 3);
    PROPERTY_1(ARG_LIST | ARG_OBJECT | CLASS_OBJECT, GET_FUNCTION(ListObjectChildren));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetObjectScrollScaleFromScript, 2);
    PROPERTY_2(ARG_ENUM | ENUM_ATTACK_KIND, SET_FUNCTION(SetAimSpotAttackMask),
        LOAD_FUNCTION(SetAimSpotAttackMask));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetAimSpotRadius), LOAD_FUNCTION(SetAimSpotRadius));
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetAimSpotEnabled), LOAD_FUNCTION(SetAimSpotEnabled));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetObjectTreeCrossfadeRatioFromScript, 1);
    PROPERTY_2(ARG_INT, SET_FUNCTION(SetObjectOutlineColor), LOAD_FUNCTION(SetObjectOutlineColor));
    PROPERTY_1(ARG_INT, SET_FUNCTION(SetObjectTreeOutlineColor));
    PROPERTY_3(ARG_ENUM | ENUM_OUTLINE_PULSE_PRESET, GET_FUNCTION(GetOutlinePulsePreset), SET_FUNCTION(SetOutlinePulsePreset),
        LOAD_FUNCTION(SetOutlinePulsePreset));
    PROPERTY_3(ARG_VECTOR, GET_FUNCTION(GetOutlinePulseHighColor), SET_FUNCTION(SetOutlinePulseHighColor),
        LOAD_FUNCTION(SetOutlinePulseHighColor));
    PROPERTY_3(ARG_VECTOR, GET_FUNCTION(GetOutlinePulseLowColor), SET_FUNCTION(SetOutlinePulseLowColor),
        LOAD_FUNCTION(SetOutlinePulseLowColor));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetOutlinePulsePeriod), SET_FUNCTION(SetOutlinePulsePeriod),
        LOAD_FUNCTION(SetOutlinePulsePeriod));
    PROPERTY_3(ARG_SOUND_ID, GET_FUNCTION(GetObjectSoundId), SET_FUNCTION(ChangeObjectSound),
        LOAD_FUNCTION(SetObjectSoundId));
    PROPERTY_2(ARG_FLOAT, GET_FUNCTION(GetObjectSoundFarRange), LOAD_FUNCTION(SetObjectSoundFarRange));
    PROPERTY_2(ARG_FLOAT, GET_FUNCTION(GetObjectSoundNearRange), LOAD_FUNCTION(SetObjectSoundNearRange));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetObjectSoundVolume), SET_FUNCTION(SetObjectPlayingSoundVolume),
        LOAD_FUNCTION(SetObjectSoundVolume));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetObjectSoundPitch), SET_FUNCTION(SetObjectPlayingSoundPitch),
        LOAD_FUNCTION(SetObjectSoundPitch));
    PROPERTY_2(ARG_PAIR, GET_FUNCTION(GetObjectSoundInterval), LOAD_FUNCTION(SetObjectSoundInterval));
    CALLABLE_PROPERTY(ARG_FUNCTION, PlayObjectSoundFromScript, 5);
    CALLABLE_PROPERTY(ARG_FUNCTION, StopObjectSoundFromScript, 0);
    PROPERTY_2(ARG_FLOAT, GET_FUNCTION(GetObjectSoundDopplerScale), LOAD_FUNCTION(SetObjectSoundDopplerScale));
    PROPERTY_3(ARG_ENUM | ENUM_EVENT_FLAGS, GET_FUNCTION(GetMeleeEventFlags), SET_FUNCTION(SetMeleeEventFlags),
        LOAD_FUNCTION(SetMeleeEventFlags));
    PROPERTY_3(ARG_ENUM | ENUM_EVENT_FLAGS, GET_FUNCTION(GetCaneEventFlags), SET_FUNCTION(SetCaneEventFlags),
        LOAD_FUNCTION(SetCaneEventFlags));
    PROPERTY_3(ARG_ENUM | ENUM_EVENT_FLAGS, GET_FUNCTION(GetDiveEventFlags), SET_FUNCTION(SetDiveEventFlags),
        LOAD_FUNCTION(SetDiveEventFlags));
    PROPERTY_3(ARG_ENUM | ENUM_EVENT_FLAGS, GET_FUNCTION(GetJumpAttackEventFlags),
        SET_FUNCTION(SetJumpAttackEventFlags), LOAD_FUNCTION(SetJumpAttackEventFlags));
    PROPERTY_3(ARG_ENUM | ENUM_EVENT_FLAGS, GET_FUNCTION(GetProjectileEventFlags),
        SET_FUNCTION(SetProjectileEventFlags), LOAD_FUNCTION(SetProjectileEventFlags));
    PROPERTY_3(ARG_ENUM | ENUM_EVENT_FLAGS, GET_FUNCTION(GetDiveLandingEventFlags),
        SET_FUNCTION(SetDiveLandingEventFlags), LOAD_FUNCTION(SetDiveLandingEventFlags));
    PROPERTY_1(ARG_ID, SET_FUNCTION(SelectMorphPreset));
    CALLABLE_PROPERTY(ARG_FUNCTION, FadeInPlacedObjectFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, FadeOutPlacedObjectFromScript, 1);
    PROPERTY_2(ARG_BOOL, GET_FIELD(PlacedObject, frameStepClock), LOAD_FUNCTION(SetPlacedObjectFrameStepClock));
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, FindObjectStateWalkerFromScript, 1);
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS, FindObjectAnimationPlayerFromScript, 1);
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS, FindDrivingAnimationPlayerFromScript, 0);
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetObjectCameraTracked), LOAD_FUNCTION(SetObjectCameraTracked));
    CALLABLE_PROPERTY(ARG_FUNCTION, CopyPlacedObjectFrameFromScript, 1);
    PROPERTY_3(ARG_BOOL, GET_FUNCTION(GetPlacedObjectHidden), SET_FUNCTION(SetPlacedObjectHidden),
        LOAD_FUNCTION(SetPlacedObjectHidden));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetFollowObjectsFromScript, 2);

    // CLASS_COLLIDER
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Collider, mass), SET_FUNCTION(SetColliderMass));
    PROPERTY_2(ARG_ENUM | ENUM_SURFACE_KIND, SET_FUNCTION(SetColliderSurfaceKind),
        LOAD_FUNCTION(SetColliderSurfaceKind));
    FIELD_PROPERTY(ARG_VECTOR, Collider, gravity);
    PROPERTY_1(ARG_BOOL, LOAD_FUNCTION(LockColliderAnchors));
    PROPERTY_2(ARG_ENUM | ENUM_ANCHOR_PRESET, SET_FUNCTION(SetColliderLinearAnchorPreset),
        LOAD_FUNCTION(SetColliderLinearAnchorPreset));
    PROPERTY_2(ARG_ENUM | ENUM_ANCHOR_PRESET, SET_FUNCTION(SetColliderAngularAnchorPreset),
        LOAD_FUNCTION(SetColliderAngularAnchorPreset));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetColliderSphereRadius));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Collider, buoyancyFactor, 0.5f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Collider, dragFactor, 1.0f);
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetColliderIgnoresLocked), LOAD_FUNCTION(SetColliderIgnoresLocked));
    PROPERTY_1(ARG_BOOL, LOAD_FUNCTION(SetColliderUnusedFlag));
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetColliderGravityDisabled), LOAD_FUNCTION(SetColliderGravityDisabled));
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetColliderBodyUntouchable), LOAD_FUNCTION(SetColliderBodyUntouchable));
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetColliderPartUntouchable), LOAD_FUNCTION(SetColliderPartUntouchable));
    PROPERTY_2(ARG_BOOL, SET_FUNCTION(SetColliderSweepDisabled), LOAD_FUNCTION(SetColliderSweepDisabled));
    PROPERTY_1(ARG_LIST | ARG_OBJECT | CLASS_COLLIDER, GET_FUNCTION(CollectContactingPartsToScriptList));
    FIELD_PROPERTY(ARG_ENUM | ENUM_COLLIDER_PART_MODE, Collider, partMode);
    PROPERTY_1(ARG_FLOAT, GET_FIELD(Collider, outerRadius));
    PROPERTY_1(ARG_ENUM | ENUM_CAMERA_CLASS, LOAD_FUNCTION(SetColliderCameraClass));
    CALL_PROPERTY(SetColliderLedgeClassFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsPointInsideColliderFromScript, 1);
    PROPERTY_3(ARG_BOOL, GET_FUNCTION(GetColliderUnsafePlace), SET_FUNCTION(SetColliderUnsafePlace),
        LOAD_FUNCTION(SetColliderUnsafePlace));

    // CLASS_TRANSFORM_OBJECT
    PROPERTY_2(ARG_VECTOR, GET_FIELD(TransformObject, pos), SET_FIELD(TransformObject, pos));
    PROPERTY_2(ARG_MATRIX, GET_FIELD(TransformObject, rot), SET_FIELD(TransformObject, rot));
    PROPERTY_1(ARG_VECTOR, GET_FUNCTION(GetObjectWorldPosition));
    PROPERTY_1(ARG_MATRIX, GET_FUNCTION(GetObjectWorldRotation));

    // CLASS_ARRIVAL_POINT
    PROPERTY_2(ARG_VECTOR, GET_FIELD(ArrivalPoint, arrivalVelocity), SET_FIELD(ArrivalPoint, arrivalVelocity));
    FIELD_PROPERTY(ARG_FLOAT, ArrivalPoint, arrivalVelocity.x);
    FIELD_PROPERTY(ARG_FLOAT, ArrivalPoint, arrivalVelocity.y);
    FIELD_PROPERTY(ARG_FLOAT, ArrivalPoint, arrivalVelocity.z);
    PROPERTY_2(ARG_BOOL, GET_FIELD(ArrivalPoint, isFallback), LOAD_FIELD(ArrivalPoint, isFallback));
    PROPERTY_2(ARG_BOOL, GET_FIELD(ArrivalPoint, isMapArrival), LOAD_FIELD(ArrivalPoint, isMapArrival));
    FIELD_PROPERTY(ARG_ID, ArrivalPoint, arrivalId);
    PROPERTY_3(ARG_FLOAT, GET_FIELD(ArrivalPoint, headingOffset), SET_FUNCTION(SetArrivalPointHeadingOffset),
        LOAD_FUNCTION(SetArrivalPointHeadingOffset));
    CALL_PROPERTY(SetArrivalPointWalkerTargetFromScript, 4);
    CALLABLE_PROPERTY(ARG_FUNCTION, PlacePlayerAtArrivalPointFromScript, 0);

    // CLASS_LEVEL_EXIT
    FIELD_INT_DEFAULT_PROPERTY(ARG_ID, LevelExit, arrivalPointId, OBJECT_ID_NONE);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_EXIT_KEY_SOURCE, LevelExit, keySource, LEVEL_EXIT_KEY_NONE);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ID, LevelExit, keyFoundArrivalPointId, OBJECT_ID_NONE);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_SCREEN_FADE_STYLE,
        LevelExit, exitFadeStyle, SCREEN_FADE_STYLE_QUICK);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, LevelExit, armDelay, 0.0f);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LevelExit, isDefaultExit, 0);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LevelExit, requiresKey, 0);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LevelExit, finishesSprint, 0);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LevelExit, usesDefaultExit, 0);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LevelExit, announcesDestination, 0);
    FIELD_PROPERTY(ARG_FLOAT, LevelExit, fadeDelay);
    CALLABLE_PROPERTY(ARG_FUNCTION, TakeLevelExitFromScript, 0);
    PROPERTY_2(ARG_ENUM | ENUM_LEVEL_EXIT_STATE, GET_FIELD(LevelExit, state), SET_FUNCTION(SetLevelExitState));

    // CLASS_POINT_OBJECT
    PROPERTY_2(ARG_VECTOR, GET_FIELD(PointObject, pos), SET_FIELD(PointObject, pos));
    PROPERTY_1(ARG_VECTOR, GET_FUNCTION(ConvertPositionToWorld));

    // CLASS_ANIMATION
    PROPERTY_2(ARG_ENUM | ENUM_ANIMATION_END_MODE, LOAD_FIELD(Animation, endMode), DEFAULT_INT(ANIM_END_HOLD));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(Animation, autoStart), DEFAULT_INT(0));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(Animation, padSelect), DEFAULT_INT(0));
    PROPERTY_1(ARG_INT, LOAD_FIELD(Animation, sortKey));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Animation, speedScale, 1.0f);
    PROPERTY_1(ARG_QUADRATIC, LOAD_FIELD(Animation, assistSpeedCurve));
    PROPERTY_1(ARG_PAIR, LOAD_FIELD(Animation, assistSpeedMin));
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS, CreateAnimationPlayerFromScript, 4);
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS, FindOrCreateSeekedAnimationPlayerFromScript, 5);
    CALLABLE_PROPERTY(ARG_FLOAT, GetAnimationMarkerTimeFromScript, 1);
    PROPERTY_1(ARG_FLOAT, GET_FIELD(Animation, length));
    PROPERTY_2(ARG_BOOL, GET_FIELD(Animation, frameStepClock), LOAD_FIELD(Animation, frameStepClock));

    // CLASS_ANIMATION_PLAYER_METHODS
    PROPERTY_1(ARG_OBJECT | CLASS_ANIMATION, GET_FIELD(AnimationPlayer, anim));
    PROPERTY_1(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(AnimationPlayer, object));
    PROPERTY_1(ARG_FLOAT, GET_FIELD(AnimationPlayer, time));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(AnimationPlayer, speed), SET_FUNCTION(SetAnimationPlayerSpeed));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(AnimationPlayer, speedScale), SET_FUNCTION(SetAnimationPlayerSpeedScale));
    PROPERTY_2(ARG_INT, GET_FIELD(AnimationPlayer, sortKey), SET_FUNCTION(SetAnimationPlayerSortKey));
    PROPERTY_2(ARG_BOOL, GET_FIELD(AnimationPlayer, padSelect), SET_FUNCTION(SetAnimationPlayerPadSelect));
    CALLABLE_PROPERTY(ARG_FUNCTION, SeekAnimationPlayerFromScript, 3);
    CALLABLE_PROPERTY(ARG_FUNCTION, StopAnimationPlayerFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, ApplyAnimationPlayerPoseSourcesFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, ReleaseAnimationPlayerPoseSourceFromScript, 2);

    // CLASS_LIQUID_VOLUME
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LiquidVolume, splashes, 1);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, LiquidVolume, drownsPlayer, 1);
    FIELD_PROPERTY(ARG_VECTOR, LiquidVolume, flowVelocity);
    PROPERTY_2(ARG_ID, LOAD_FUNCTION(AddHazardReturnPointId), IN_TARGET(GetLiquidVolumeReturnPoints));
    PROPERTY_2(ARG_OBJECT | CLASS_OBJECT, SET_FUNCTION(AddHazardReturnPoint), IN_TARGET(GetLiquidVolumeReturnPoints));
    PROPERTY_2(ARG_OBJECT | CLASS_OBJECT, SET_FUNCTION(RemoveHazardReturnPoint), IN_TARGET(GetLiquidVolumeReturnPoints));
    CALLABLE_PROPERTY(ARG_FUNCTION, ClearLiquidVolumeReturnPointsFromScript, 0);
    FIELD_PROPERTY(ARG_FLOAT, LiquidVolume, returnPoints.unusedProperty);
    FIELD_PROPERTY(ARG_BOOL, LiquidVolume, returnPoints.dropsPlayer);
    FIELD_PROPERTY(ARG_BOOL, LiquidVolume, splashSoundEnabled);
    FIELD_PROPERTY(ARG_BOOL, LiquidVolume, splashBurstEnabled);

    // CLASS_BREAKABLE
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddIgnoredBreakableContent));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddFlungBreakableContent));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddHiddenAtRestBreakableContent));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddAtRestBreakableContent));
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, Breakable, staysWhenBroken, 0);
    FIELD_PROPERTY(ARG_FLOAT, Breakable, knockScale);
    PROPERTY_2(ARG_ID, LOAD_FIELD(Breakable, alwaysReleasedId), DEFAULT_INT(OBJECT_ID_NONE));
    FIELD_PROPERTY(ARG_PAIR, Breakable, outwardScaleMin);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Breakable, flingSpeed, 300.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Breakable, flingSpin, 3.0f);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddBreakerId));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddBreakerKind));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddBreakableAttackerKind));
    PROPERTY_3(ARG_BOOL, GET_FUNCTION(GetBreakableByPlayer), SET_FUNCTION(SetBreakableByPlayer),
        LOAD_FUNCTION(SetBreakableByPlayer));
    PROPERTY_3(ARG_BOOL, GET_FUNCTION(GetBreakableByExplosives), SET_FUNCTION(SetBreakableByExplosives),
        LOAD_FUNCTION(SetBreakableByExplosives));
    FIELD_PROPERTY(ARG_INT, Breakable, hitsToBreak);
    CALLABLE_PROPERTY(ARG_FUNCTION, BreakOpenBreakableFromScript, 0);
    PROPERTY_2(ARG_BOOL, GET_FIELD(Breakable, broken), SET_FUNCTION(SetBreakableBroken));
    FIELD_PROPERTY(ARG_BOOL, Breakable, debrisIgnoresDebris);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_BREAK_RADIUS_KIND,
        Breakable, breakRadiusKind, BREAK_RADIUS_OUTER);
    FIELD_PROPERTY(ARG_FLOAT, Breakable, breakEffectScale);
    FIELD_PROPERTY(ARG_INT, Breakable, coinDropCount);
    FIELD_PROPERTY(ARG_VECTOR, Breakable, coinDropPoint);
    FIELD_PROPERTY(ARG_BOOL, Breakable, coinDropSkipsAssist);
    TARGET_FIELD_PROPERTY(ARG_SOUND_ID, GetBreakSoundParams, SoundParams, soundId);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetBreakSoundParams, SoundParams, farRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetBreakSoundParams, SoundParams, nearRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetBreakSoundParams, SoundParams, baseVolume);
    PROPERTY_1(ARG_ID, LOAD_FIELD(Breakable, breakEffectId));
    FIELD_PROPERTY(ARG_BOOL, Breakable, staysIntact);

    // CLASS_CONTACT_BREAKABLE
    FIELD_PROPERTY(ARG_FLOAT, ContactBreakable, touchedMassScale);
    FIELD_PROPERTY(ARG_ENUM | ENUM_ANCHOR_PRESET, ContactBreakable, linearAnchorPreset);
    FIELD_PROPERTY(ARG_ENUM | ENUM_ANCHOR_PRESET, ContactBreakable, angularAnchorPreset);
    PROPERTY_2(ARG_OBJECT | CLASS_COLLIDER, GET_FIELD(ContactBreakable, toucher), SET_FIELD(ContactBreakable, toucher));

    // CLASS_LAND_MINE
    FIELD_PROPERTY(ARG_ENUM | ENUM_HIT_KIND, LandMine, hitKind);

    // CLASS_DEBRIS
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Debris, fadeTime, 1.5f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Debris, maxFlightTime, 10.0f);
    PROPERTY_3(ARG_ENUM | ENUM_DEBRIS_STATE, GET_FIELD(Debris, state), SET_FUNCTION(SetDebrisState),
        LOAD_FUNCTION(SetDebrisState));
    FIELD_PROPERTY(ARG_BOOL, Debris, ignoresDebris);

    // CLASS_SWITCH
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSwitchOnClipId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSwitchOffClipId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSwitchIncludedId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSwitchExcludedId));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddSwitchIncludedKind));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddSwitchExcludedKind));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Switch, trigger.duration, 1.0f);
    PROPERTY_2(ARG_ENUM | ENUM_SWITCH_KIND, LOAD_FIELD(Switch, kind), DEFAULT_INT(SWITCH_KIND_SLIDER));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(Switch, trigger.clipSpeed), DEFAULT_FLOAT(1.0f));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(Switch, trigger.silent), DEFAULT_INT(0));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(Switch, trigger.reversed), DEFAULT_INT(0));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(Switch, trigger.staysOn), DEFAULT_INT(0));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(Switch, trigger.persistent), DEFAULT_INT(1));
    CALL_PROPERTY(SetSwitchWalkerTargetFromScript, 4);
    PROPERTY_1(ARG_ID, LOAD_FIELD(Switch, trigger.sequenceId));
    PROPERTY_2(ARG_ENUM | ENUM_TRIGGER_MODE, GET_FIELD(Switch, trigger.mode), SET_FUNCTION(SetSwitchMode));

    // CLASS_TRIGGER_VOLUME
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddTriggerVolumeOnClipId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddTriggerVolumeOffClipId));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, TriggerVolume, trigger.duration, 1.0f);
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(TriggerVolume, trigger.clipSpeed), DEFAULT_FLOAT(1.0f));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(TriggerVolume, trigger.silent), DEFAULT_INT(1));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(TriggerVolume, trigger.reversed), DEFAULT_INT(0));
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(TriggerVolume, trigger.persistent), DEFAULT_INT(0));
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, TriggerVolume, turnsOnAgain, 1);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddTriggerVolumeWatchedId));
    CALL_PROPERTY(SetTriggerVolumeWalkerTargetFromScript, 4);
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, TriggerVolume, reportsInside, 0);
    PROPERTY_1(ARG_LIST | ARG_OBJECT | CLASS_OBJECT, GET_FUNCTION(ListTriggerVolumeInside));
    PROPERTY_1(ARG_ID, LOAD_FIELD(TriggerVolume, trigger.sequenceId));
    PROPERTY_2(ARG_ENUM | ENUM_TRIGGER_MODE, GET_FIELD(TriggerVolume, trigger.mode),
        SET_FUNCTION(SetTriggerVolumeMode));

    // CLASS_CONTROLLABLE
    PROPERTY_3(ARG_BOOL, GET_FIELD(Controllable, enabled), SET_FUNCTION(SetControllableEnabled),
        LOAD_FUNCTION(SetControllableEnabled));
    CALLABLE_PROPERTY(ARG_FUNCTION, ActivateControllableUnlessActiveFromScript, 0);
    CALLABLE_PROPERTY(ARG_BOOL, IsControllableImmuneToHitFromScript, 1);
    PROPERTY_1(ARG_ENUM | ENUM_HIT_PHASE, GET_FUNCTION(StoreControllableHitPhase));

    // CLASS_ACTIVATION_GROUP
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddActivationGroupId));

    // CLASS_COLLECTIBLE
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(Collectible, reachBonus), DEFAULT_FLOAT(100.0f));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddCollectibleAnimationId));
    FIELD_PROPERTY(ARG_BOOL, Collectible, hasScreenFade);

    // CLASS_ALARM
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddAlarmBoxId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddAlarmDeviceId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddAlarmGuardId));
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, Alarm, silent, 0);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Alarm, resetDelay, 0.0f);
    PROPERTY_1(ARG_ENUM | ENUM_ALARM_STATE, GET_FIELD(Alarm, state));
    PROPERTY_1(ARG_LIST | ARG_OBJECT | CLASS_SECURITY_DEVICE, GET_FUNCTION(ListAlarmDevices));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetAlarmStateFromMessageFromScript, 1);
    CALL_PROPERTY(AddAlarmWalkerTargetFromScript, 4);

    // CLASS_ALARM_BOX
    PROPERTY_1(ARG_OBJECT | CLASS_ALARM, GET_FIELD(AlarmBox, alarm));

    // CLASS_SECURITY_DEVICE
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSecurityDeviceAcceptedObjectId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSecurityDeviceExcludedObjectId));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddSecurityDeviceAcceptedClassId));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddSecurityDeviceExcludedClassId));
    FIELD_INT_DEFAULT_PROPERTY(ARG_BOOL, SecurityDevice, acceptsAll, 0);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SecurityDevice, beginDuration, 1.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SecurityDevice, endDuration, 1.0f);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_SECURITY_DEVICE_STATE,
        SecurityDevice, initialState, SECURITY_DEVICE_STATE_ARMED);
    PROPERTY_1(ARG_OBJECT | CLASS_ALARM, GET_FIELD(SecurityDevice, alarm));
    PROPERTY_1(ARG_ENUM | ENUM_SECURITY_DEVICE_STATE, GET_FIELD(SecurityDevice, state));
    PROPERTY_1(ARG_ENUM | ENUM_SECURITY_ALARM_MODE, GET_FIELD(SecurityDevice, alarmMode));
    PROPERTY_2(ARG_BOOL, GET_FIELD(SecurityDevice, keptOff), SET_FIELD(SecurityDevice, keptOff));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetSecurityDeviceAlarmModeFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, ShutDownSecurityDeviceFromScript, 0);

    // CLASS_LASER
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_LASER_SENSING, Laser, testsPlayerAlone, 0);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Laser, alarmEndDuration, 0.25f);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetLaserFadeInTimeFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetLaserFadeOutTimeFromScript, 1);

    // CLASS_SEARCHLIGHT
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Searchlight, shrinkDuration, 0.25f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Searchlight, beamDuration, 1.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Searchlight, growDuration, 0.75f);
    PROPERTY_1(ARG_ENUM | ENUM_SEARCHLIGHT_ZAP_STEP, GET_FIELD(Searchlight, zapStep));

    // CLASS_FLOOR_SENSOR
    FIELD_PROPERTY(ARG_INT, FloorSensor, armedFrames.first);
    FIELD_PROPERTY(ARG_INT, FloorSensor, armedFrames.last);
    FIELD_PROPERTY(ARG_FLOAT, FloorSensor, armedFrames.duration);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_FRAME_RANGE_MODE, FloorSensor, armedFrames.mode, FRAME_RANGE_MODE_LOOP);
    FIELD_PROPERTY(ARG_INT, FloorSensor, alarmFrames.first);
    FIELD_PROPERTY(ARG_INT, FloorSensor, alarmFrames.last);
    FIELD_PROPERTY(ARG_FLOAT, FloorSensor, alarmFrames.duration);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_FRAME_RANGE_MODE, FloorSensor, alarmFrames.mode, FRAME_RANGE_MODE_LOOP);
    FIELD_PROPERTY(ARG_INT, FloorSensor, offFrames.first);
    FIELD_PROPERTY(ARG_INT, FloorSensor, offFrames.last);
    FIELD_PROPERTY(ARG_FLOAT, FloorSensor, offFrames.duration);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_FRAME_RANGE_MODE, FloorSensor, offFrames.mode, FRAME_RANGE_MODE_LOOP);
    FIELD_PROPERTY(ARG_INT, FloorSensor, blinkFrame);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, FloorSensor, blinkRate, 8.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, FloorSensor, armedDuration, 2.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, FloorSensor, restartDelay, 2.0f);

    // CLASS_HOOK_SPOT
    PROPERTY_2(ARG_ENUM | ENUM_SWING_FACING, GET_FIELD(HookSpot, swingFacing), LOAD_FIELD(HookSpot, swingFacing));
    FIELD_PROPERTY(ARG_FLOAT, HookSpot, unusedProperty);
    FIELD_PROPERTY(ARG_SOUND_ID, HookSpot, grabSound);
    FIELD_PROPERTY(ARG_SOUND_ID, HookSpot, releaseSound);
    FIELD_PROPERTY(ARG_FLOAT, HookSpot, tipOvershoot);
    FIELD_PROPERTY(ARG_BOOL, HookSpot, isUnsafePlace);
    FIELD_PROPERTY(ARG_FLOAT, HookSpot, maxHeightAbove);

    // CLASS_TELEPORT_VOLUME
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddTeleportVolumeObjectId));
    PROPERTY_1(ARG_CLASS_KIND, LOAD_FUNCTION(AddTeleportVolumeClassId));
    PROPERTY_1(ARG_BOOL, LOAD_FIELD(TeleportVolume, ignoresListed));
    PROPERTY_1(ARG_ID, LOAD_FIELD(TeleportVolume, destinationId));

    // CLASS_EFFECT_SPAWNER
    PROPERTY_3(ARG_INT, GET_FIELD(EffectSpawner, remaining), SET_FUNCTION(SetEffectSpawnerLimit),
        LOAD_FUNCTION(SetEffectSpawnerLimit));
    PROPERTY_3(ARG_BOOL, GET_FIELD(EffectSpawner, triggered), SET_FUNCTION(SetEffectSpawnerTriggered),
        LOAD_FUNCTION(SetEffectSpawnerTriggered));
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_SPAWNER_MODE, MarkEffectSpawnerChanged, EffectSpawner, mode);
    TARGET_FIELD_PROPERTY(ARG_PAIR, MarkEffectSpawnerChanged, EffectSpawner, rateRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, MarkEffectSpawnerChanged, EffectSpawner, targetCount);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, MarkEffectSpawnerChanged, EffectSpawner, chance);
    TARGET_FIELD_PROPERTY(ARG_PAIR, MarkEffectSpawnerChanged, EffectSpawner, holdTime);
    PROPERTY_2(ARG_BOOL, GET_FUNCTION(GetEffectSpawnerEnabled), SET_FUNCTION(SetEffectSpawnerEnabled));
    PROPERTY_2(ARG_BOOL, GET_FIELD(EffectSpawner, scaleByVolume), LOAD_FIELD(EffectSpawner, scaleByVolume));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSpawner, targetId), LOAD_FIELD(EffectSpawner, targetId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSpawner, shownObjectId), LOAD_FIELD(EffectSpawner, shownObjectId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSpawner, colliderId), LOAD_FIELD(EffectSpawner, colliderId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSpawner, hitMarkId), LOAD_FIELD(EffectSpawner, hitMarkId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSpawner, sharedId), LOAD_FIELD(EffectSpawner, sharedId));
    CALLABLE_PROPERTY(ARG_FUNCTION, HoldEffectSpawnerForFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, StopEffectSpawnerFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, ResumeEffectSpawnerFromScript, 0);
    PROPERTY_1(ARG_BOOL, GET_FUNCTION(GetEffectSpawnerHeld));
    PROPERTY_3(ARG_ENUM | ENUM_SPAWN_SHAPE_KIND, GET_FIELD(SpawnSettings, shape.kind),
        LOAD_FIELD(SpawnSettings, shape.kind), IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_VECTOR, GET_FIELD(SpawnSettings, shape.point), LOAD_FIELD(SpawnSettings, shape.point),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_VECTOR, GET_FIELD(SpawnSettings, shape.box[0]),
        LOAD_FIELD(SpawnSettings, shape.box[0]), IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_VECTOR, GET_FIELD(SpawnSettings, shape.box[1]),
        LOAD_FIELD(SpawnSettings, shape.box[1]), IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSpawner, pathCurveId), LOAD_FIELD(EffectSpawner, pathCurveId));
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_SPAWN_DIRECTION_MODE,
        GetEffectSpawnerSettings, SpawnSettings, shape.directionMode);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSpawnerSettings, SpawnSettings, shape.direction);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSpawnerSettings, SpawnSettings, shape.direction);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSpawnerSettings, SpawnSettings, shape.direction);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, shape.jitter);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_ANCHOR_MOTION_MODE,
        GetEffectSpawnerSettings, SpawnSettings, shape.anchorMotionMode);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, motion.speed);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, motion.flatten);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSpawnerSettings, SpawnSettings, motion.acceleration);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, motion.drag);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, motion.swirlRate);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSpawnerSettings, SpawnSettings, motion.swirlAxis);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_SWIRL_MODE, GetEffectSpawnerSettings, SpawnSettings, motion.swirlMode);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, motion.ringSpan);
    TARGET_FIELD_PROPERTY(ARG_INT, GetEffectSpawnerSettings, SpawnSettings, motion.ringSize);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, motion.ringJitter);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, motion.life);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, motion.travelTime);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, motion.age);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSpawnerSettings, SpawnSettings, motion.opacityCurve);
    PROPERTY_3(ARG_ENUM | ENUM_SPAWN_EFFECT_MODE, GET_FIELD(SpawnSettings, output.effectMode),
        LOAD_FIELD(SpawnSettings, output.effectMode), IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_1(ARG_ENUM | ENUM_EFFECT_KIND, LOAD_FUNCTION(SetEffectSpawnerEffectKind));
    PROPERTY_3(ARG_ENUM | ENUM_EFFECT_KIND, GET_FIELD(SpawnSettings, output.effects.trailKind),
        LOAD_FIELD(SpawnSettings, output.effects.trailKind), IN_TARGET(GetEffectSpawnerSettings));
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, output.effects.scaleRange);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSpawnerSettings, SpawnSettings, output.effects.sizeCurve);
    PROPERTY_3(ARG_ENUM | ENUM_EFFECT_SYSTEM, GET_FIELD(SpawnSettings, output.effects.exclusiveSystem),
        LOAD_FIELD(SpawnSettings, output.effects.exclusiveSystem), IN_TARGET(GetEffectSpawnerSettings));
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, output.effects.boundsMargin);
    PROPERTY_3(ARG_ID, GET_FIELD(SpawnSettings, output.particles.materialKey),
        LOAD_FIELD(SpawnSettings, output.particles.materialKey), IN_TARGET(GetEffectSpawnerSettings));
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSpawnerSettings, SpawnSettings, output.particles.sizeCurve);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSpawnerSettings, SpawnSettings, output.particles.frameCurve);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSpawnerSettings, SpawnSettings, output.particles.colorWeightCurve);
    TARGET_FIELD_PROPERTY(ARG_BOOL, GetEffectSpawnerSettings, SpawnSettings, output.particles.framesOverLife);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, output.particles.frameCycleTime);
    TARGET_FIELD_PROPERTY(ARG_BOOL, GetEffectSpawnerSettings, SpawnSettings, output.particles.randomFirstFrame);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_PARTICLE_MOTION_MODE,
        GetEffectSpawnerSettings, SpawnSettings, output.particles.motionMode);
    PROPERTY_3(ARG_ID, GET_FIELD(SpawnSettings, output.particles.endSourceId),
        LOAD_FIELD(SpawnSettings, output.particles.endSourceId), IN_TARGET(GetEffectSpawnerSettings));
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_PARTICLE_SPRITE_KIND,
        GetEffectSpawnerSettings, SpawnSettings, output.particles.spriteKind);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSpawnerSettings, SpawnSettings, output.particles.stretchScale);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_TURN_DIRECTION,
        GetEffectSpawnerSettings, SpawnSettings, output.particles.fixedTurnDirection);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSpawnerSettings, SpawnSettings, output.particles.turnRateRange);
    TARGET_FIELD_PROPERTY(ARG_BOOL, GetEffectSpawnerSettings, SpawnSettings, output.particles.randomAngle);
    LOAD_CALL_PROPERTY(AddEffectSpawnerSegmentFromScript, 6);
    PROPERTY_3(ARG_BOOL, GET_FIELD(SpawnSettings, strikes), LOAD_FIELD(SpawnSettings, strikes),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_BOOL, GET_FIELD(SpawnSettings, bounces), LOAD_FIELD(SpawnSettings, bounces),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_ID, GET_FIELD(SpawnSettings, trailEffectId), LOAD_FIELD(SpawnSettings, trailEffectId),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, trailRate), LOAD_FIELD(SpawnSettings, trailRate),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, radius), LOAD_FIELD(SpawnSettings, radius),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, bounce), LOAD_FIELD(SpawnSettings, bounce),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, friction), LOAD_FIELD(SpawnSettings, friction),
        IN_TARGET(GetEffectSpawnerSettings));
    PROPERTY_3(ARG_BOOL, GET_FIELD(SpawnSettings, facesCamera), LOAD_FIELD(SpawnSettings, facesCamera),
        IN_TARGET(GetEffectSpawnerSettings));

    // CLASS_EFFECT_SOURCE
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_SPAWN_SHAPE_KIND, GetEffectSourceSettings, SpawnSettings, shape.kind);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, shape.point);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, shape.box[0]);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, shape.box[1]);
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSource, targetId), LOAD_FIELD(EffectSource, targetId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectSource, pathCurveId), LOAD_FIELD(EffectSource, pathCurveId));
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_SPAWN_DIRECTION_MODE,
        GetEffectSourceSettings, SpawnSettings, shape.directionMode);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, shape.direction);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, shape.direction);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, shape.direction);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, shape.jitter);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_ANCHOR_MOTION_MODE,
        GetEffectSourceSettings, SpawnSettings, shape.anchorMotionMode);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, motion.speed);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, motion.flatten);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, motion.ringSpan);
    TARGET_FIELD_PROPERTY(ARG_INT, GetEffectSourceSettings, SpawnSettings, motion.ringSize);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, motion.ringJitter);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, motion.travelTime);
    LOAD_CALL_PROPERTY(AddEffectSourceSegmentFromScript, 6);

    // CLASS_EFFECT_BURST
    FIELD_PROPERTY(ARG_PAIR, EffectBurst, countMin);
    PROPERTY_2(ARG_ID, GET_FIELD(EffectBurst, shownObjectId), LOAD_FIELD(EffectBurst, shownObjectId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectBurst, colliderId), LOAD_FIELD(EffectBurst, colliderId));
    PROPERTY_2(ARG_ID, GET_FIELD(EffectBurst, hitMarkId), LOAD_FIELD(EffectBurst, hitMarkId));
    FIELD_PROPERTY(ARG_FLOAT, EffectBurst, delay);
    FIELD_PROPERTY(ARG_BOOL, EffectBurst, keepsSystems);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, motion.acceleration);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, motion.drag);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, motion.swirlRate);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetEffectSourceSettings, SpawnSettings, motion.swirlAxis);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_SWIRL_MODE, GetEffectSourceSettings, SpawnSettings, motion.swirlMode);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, motion.life);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, motion.age);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSourceSettings, SpawnSettings, motion.opacityCurve);
    PROPERTY_3(ARG_ENUM | ENUM_SPAWN_EFFECT_MODE, GET_FIELD(SpawnSettings, output.effectMode),
        LOAD_FIELD(SpawnSettings, output.effectMode), IN_TARGET(GetEffectSourceSettings));
    PROPERTY_1(ARG_ENUM | ENUM_EFFECT_KIND, LOAD_FUNCTION(SetEffectSourceEffectKind));
    PROPERTY_3(ARG_ENUM | ENUM_EFFECT_KIND, GET_FIELD(SpawnSettings, output.effects.trailKind),
        LOAD_FIELD(SpawnSettings, output.effects.trailKind), IN_TARGET(GetEffectSourceSettings));
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, output.effects.scaleRange);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSourceSettings, SpawnSettings, output.effects.sizeCurve);
    PROPERTY_3(ARG_ENUM | ENUM_EFFECT_SYSTEM, GET_FIELD(SpawnSettings, output.effects.exclusiveSystem),
        LOAD_FIELD(SpawnSettings, output.effects.exclusiveSystem), IN_TARGET(GetEffectSourceSettings));
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, output.effects.boundsMargin);
    PROPERTY_3(ARG_ID, GET_FIELD(SpawnSettings, output.particles.materialKey),
        LOAD_FIELD(SpawnSettings, output.particles.materialKey), IN_TARGET(GetEffectSourceSettings));
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSourceSettings, SpawnSettings, output.particles.sizeCurve);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSourceSettings, SpawnSettings, output.particles.frameCurve);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetEffectSourceSettings, SpawnSettings, output.particles.colorWeightCurve);
    TARGET_FIELD_PROPERTY(ARG_BOOL, GetEffectSourceSettings, SpawnSettings, output.particles.framesOverLife);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, output.particles.frameCycleTime);
    TARGET_FIELD_PROPERTY(ARG_BOOL, GetEffectSourceSettings, SpawnSettings, output.particles.randomFirstFrame);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_PARTICLE_MOTION_MODE,
        GetEffectSourceSettings, SpawnSettings, output.particles.motionMode);
    PROPERTY_3(ARG_ID, GET_FIELD(SpawnSettings, output.particles.endSourceId),
        LOAD_FIELD(SpawnSettings, output.particles.endSourceId), IN_TARGET(GetEffectSourceSettings));
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_PARTICLE_SPRITE_KIND,
        GetEffectSourceSettings, SpawnSettings, output.particles.spriteKind);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetEffectSourceSettings, SpawnSettings, output.particles.stretchScale);
    TARGET_FIELD_PROPERTY(ARG_ENUM | ENUM_TURN_DIRECTION,
        GetEffectSourceSettings, SpawnSettings, output.particles.fixedTurnDirection);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetEffectSourceSettings, SpawnSettings, output.particles.turnRateRange);
    TARGET_FIELD_PROPERTY(ARG_BOOL, GetEffectSourceSettings, SpawnSettings, output.particles.randomAngle);
    PROPERTY_3(ARG_BOOL, GET_FIELD(SpawnSettings, strikes), LOAD_FIELD(SpawnSettings, strikes),
        IN_TARGET(GetEffectSourceSettings));
    PROPERTY_3(ARG_BOOL, GET_FIELD(SpawnSettings, bounces), LOAD_FIELD(SpawnSettings, bounces),
        IN_TARGET(GetEffectSourceSettings));
    TARGET_FIELD_PROPERTY(ARG_SOUND_ID, EnsureEffectBurstSound, SoundParams, soundId);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, EnsureEffectBurstSound, SoundParams, farRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, EnsureEffectBurstSound, SoundParams, nearRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, EnsureEffectBurstSound, SoundParams, baseVolume);
    CALLABLE_PROPERTY(ARG_FUNCTION, TriggerEffectFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, TriggerEffectWithMessageFromScript, 6);
    PROPERTY_3(ARG_ID, GET_FIELD(SpawnSettings, trailEffectId), LOAD_FIELD(SpawnSettings, trailEffectId),
        IN_TARGET(GetEffectSourceSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, trailRate), LOAD_FIELD(SpawnSettings, trailRate),
        IN_TARGET(GetEffectSourceSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, radius), LOAD_FIELD(SpawnSettings, radius),
        IN_TARGET(GetEffectSourceSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, bounce), LOAD_FIELD(SpawnSettings, bounce),
        IN_TARGET(GetEffectSourceSettings));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(SpawnSettings, friction), LOAD_FIELD(SpawnSettings, friction),
        IN_TARGET(GetEffectSourceSettings));
    PROPERTY_3(ARG_BOOL, GET_FIELD(SpawnSettings, facesCamera), LOAD_FIELD(SpawnSettings, facesCamera),
        IN_TARGET(GetEffectSourceSettings));

    // CLASS_TRIGGERED_EFFECT_GROUP
    CALLABLE_PROPERTY(ARG_FUNCTION, TriggerEffectGroupFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, TriggerEffectGroupWithMessageFromScript, 6);

    // CLASS_LIGHT
    PROPERTY_3(ARG_ENUM | ENUM_LIGHT_KIND, GET_FIELD(Light, kind), SET_FUNCTION(SetLightKind),
        LOAD_FUNCTION(SetLightKind));
    PROPERTY_3(ARG_VECTOR, GET_FIELD(Light, hsv), SET_FUNCTION(SetLightColor), LOAD_FIELD(Light, hsv));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, midLevel), SET_FUNCTION(SetLightMidLevel),
        LOAD_FIELD(Light, midLevel));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, darkLevel), SET_FUNCTION(SetLightDarkLevel),
        LOAD_FIELD(Light, darkLevel));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, brightAngle), SET_FUNCTION(SetLightBrightAngle),
        LOAD_FIELD(Light, brightAngle));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, midAngle), SET_FUNCTION(SetLightMidAngle),
        LOAD_FIELD(Light, midAngle));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, darkAngle), SET_FUNCTION(SetLightDarkAngle),
        LOAD_FIELD(Light, darkAngle));
    PROPERTY_3(ARG_VECTOR, GET_FIELD(Light, propertyDirection), SET_FUNCTION(SetLightDirection),
        LOAD_FUNCTION(SetLightDirection));
    PROPERTY_3(ARG_BOOL, GET_FIELD(Light, dynamic), SET_FUNCTION(SetLightDynamic), LOAD_FUNCTION(SetLightDynamic));
    PROPERTY_3(ARG_BOOL, GET_FIELD(Light, dynamic), SET_FUNCTION(SetLightDynamic), LOAD_FUNCTION(SetLightDynamic));
    FIELD_PROPERTY(ARG_BOOL, Light, skipsSkinned);
    PROPERTY_3(ARG_PAIR, GET_FIELD(Light, range), SET_FUNCTION(SetLightRange), LOAD_FIELD(Light, range));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, outerAngle), SET_FUNCTION(SetLightOuterAngle),
        LOAD_FIELD(Light, outerAngle));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Light, innerAngle), SET_FUNCTION(SetLightInnerAngle),
        LOAD_FIELD(Light, innerAngle));
    PROPERTY_3(ARG_VECTOR, GET_FIELD(Light, upVector), SET_FUNCTION(SetLightUpVector), LOAD_FIELD(Light, upVector));
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetLightMidLevel), SET_FUNCTION(SetLightMidAndDarkLevels),
        LOAD_FUNCTION(SetLightMidAndDarkLevels));
    PROPERTY_3(ARG_VECTOR, GET_FUNCTION(GetLightColorRgb), SET_FUNCTION(SetLightColorRgb),
        LOAD_FUNCTION(SetLightColorRgb));
    UNUSED_PROPERTY(ARG_BOOL);
    UNUSED_PROPERTY(ARG_FLOAT);
    UNUSED_PROPERTY(ARG_FLOAT);
    UNUSED_PROPERTY(ARG_FLOAT);
    UNUSED_PROPERTY(ARG_FLOAT);

    // CLASS_STATE_GRAPH
    PROPERTY_1(ARG_BOOL, LOAD_FIELD(StateGraph, createsWalker));
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, CreateStateWalkerFromScript, 3);

    // CLASS_STATE_WALKER_METHODS
    PROPERTY_1(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(StateWalker, object));
    PROPERTY_2(ARG_ID, GET_FUNCTION(GetStateWalkerTargetKey), SET_FUNCTION(SetStateWalkerTarget));
    PROPERTY_1(ARG_ID, GET_FUNCTION(GetStateWalkerCurrentKey));
    PROPERTY_1(ARG_ID, GET_FUNCTION(GetStateWalkerNextKey));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(StateWalker, speed), SET_FUNCTION(SetStateWalkerSpeed));
    PROPERTY_1(ARG_OBJECT | CLASS_ANIMATION_PLAYER_METHODS, GET_FIELD(StateWalker, animationPlayer));
    PROPERTY_1(ARG_ID, SET_FUNCTION(TeleportStateWalker));
    CALLABLE_PROPERTY(ARG_FUNCTION, DestroyStateWalkerFromScript, 0);
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_GRAPH, GET_FIELD(StateWalker, graph));

    // CLASS_WORLD
    PROPERTY_2(ARG_BOOL, LOAD_FIELD(World, musicOn), DEFAULT_INT(1));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(World, musicVolume), DEFAULT_FLOAT(1.0f));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(World, ambientMidLevel), SET_FUNCTION(SetWorldAmbientMidLevel),
        LOAD_FIELD(World, ambientMidLevel));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(World, ambientDarkLevel), SET_FUNCTION(SetWorldAmbientDarkLevel),
        LOAD_FIELD(World, ambientDarkLevel));
    PROPERTY_1(ARG_COLOR, LOAD_FIELD(World, fillColor));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SnapCurrentCameraFieldOfView));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetCurrentCameraNearDistance));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetCurrentCameraFarDistance));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetCurrentCameraFogNear));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetCurrentCameraFogFar));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetCurrentCameraFogStrength));
    PROPERTY_1(ARG_COLOR, LOAD_FUNCTION(SetCurrentCameraFogColor));
    PROPERTY_1(ARG_FLOAT, LOAD_FUNCTION(SetCurrentCameraDistanceScale));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, World, hourglassVanishTime, 15.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, World, sprintDuration, 180.0f);
    PROPERTY_2(ARG_FLOAT, GET_FIELD(World, soundLevel), SET_FUNCTION(SetWorldSoundLevel));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(World, brightness), SET_FUNCTION(SetWorldBrightness));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(World, brightnessTarget), SET_FUNCTION(SetWorldBrightnessTarget));
    TARGET_FIELD_PROPERTY(ARG_INT, GetAssistController, AssistController, bonusCoinsMin);
    TARGET_FIELD_PROPERTY(ARG_INT, GetAssistController, AssistController, bonusCoinsMax);
    TARGET_FIELD_PROPERTY(ARG_INT, GetAssistController, AssistController, coinsMin);
    TARGET_FIELD_PROPERTY(ARG_INT, GetAssistController, AssistController, coinsMax);
    CALLABLE_PROPERTY(ARG_FUNCTION, ScatterRandomCoinsFromScript, 3);
    PROPERTY_2(ARG_FLOAT, GET_FUNCTION(GetAssistLevelBuiltin), SET_FUNCTION(SetAssistLevelBuiltin));
    PROPERTY_2(ARG_FLOAT, GET_FUNCTION(GetExtraLifeMeter), SET_FUNCTION(SetExtraLifeMeter));
    PROPERTY_2(ARG_SOUND_ID, SET_FUNCTION(AddWorldSoundEntry), LOAD_FUNCTION(AddWorldSoundEntry));
    PROPERTY_2(ARG_PAIR, SET_FUNCTION(SetLastWorldSoundEntryDistance), LOAD_FUNCTION(SetLastWorldSoundEntryDistance));
    PROPERTY_2(ARG_PAIR, SET_FUNCTION(SetLastWorldSoundEntryInterval), LOAD_FUNCTION(SetLastWorldSoundEntryInterval));
    LOAD_CALL_PROPERTY(SetIopChannel2SettingFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, PushIopChannel2SettingFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, PopIopChannel2SettingFromScript, 0);
    CALLABLE_PROPERTY(ARG_BOOL, IsLevelVisitedFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsKeyFoundFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsVaultOpenedFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsSprintBeatenFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsKeyUnlockedFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsVaultUnlockedFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsSprintUnlockedFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetLevelSavedValueFromScript, 3);
    CALLABLE_PROPERTY(ARG_INT, GetLevelSavedValueFromScript, 2);
    CALLABLE_PROPERTY(ARG_BOOL, IsEpisodeVisitedFromScript, 1);
    CALLABLE_PROPERTY(ARG_BOOL, IsBossBeatenFromScript, 1);
    CALLABLE_PROPERTY(ARG_INT, GetSaveCompletionPercentFromScript, 0);
    PROPERTY_1(ARG_BOOL, GET_FUNCTION(GetStreamVoicePresent));
    CALLABLE_PROPERTY(ARG_FUNCTION, PopActiveSequenceElementFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, ShowPauseMenuPageForWalkerFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, ShowLetterboxFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, HideLetterboxFromScript, 0);
    FIELD_PROPERTY(ARG_BOOL, World, coinsEnabled);
    CALLABLE_PROPERTY(ARG_INT, PushSoundLevelFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, RemoveSoundLevelFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetMusicParamFromScript, 2);
    CALLABLE_PROPERTY(ARG_INT, GetMusicParamFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, ReadBackMusicParamFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, AcquirePadSelectFlagFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, ReleasePadSelectFlagFromScript, 0);
    CALL_PROPERTY(DisallowVaultRewardFromScript, 1);
    CALL_PROPERTY(AllowVaultRewardFromScript, 1);
    PROPERTY_1(ARG_INT, GET_FUNCTION(GetSavedLuckyCharms));
    PROPERTY_1(ARG_INT, GET_FUNCTION(GetSavedLives));

    // CLASS_CAMERA
    PROPERTY_2(ARG_VECTOR, GET_FIELD(Camera, position), SET_FUNCTION(SetCameraPosition));
    PROPERTY_2(ARG_MATRIX, GET_FIELD(Camera, rotationMatrix), SET_FUNCTION(SetCameraOrientation));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, fieldOfView), SET_FUNCTION(SnapCameraFieldOfView));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, fieldOfViewGoal), SET_FIELD(Camera, fieldOfViewGoal));
    // Bug: scripts can neither read nor write a ramp profile, so this property has no effect.
    PROPERTY_2(ARG_RAMP_PROFILE, GET_FIELD(Camera, fieldOfViewRamp), SET_FIELD(Camera, fieldOfViewRamp));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, nearDistance), SET_FUNCTION(SetCameraNearDistance));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, farDistance), SET_FUNCTION(SetCameraFarDistance));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, fogNear), SET_FUNCTION(SetCameraFogNear));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, fogFar), SET_FUNCTION(SetCameraFogFar));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, fogStrength), SET_FUNCTION(SetCameraFogStrength));
    PROPERTY_2(ARG_FLOAT, GET_FIELD(Camera, distanceScale), SET_FUNCTION(SetCameraDistanceScale));
    CALLABLE_PROPERTY(ARG_FUNCTION, PushCameraViewModeFromScript, 1);
    CALLABLE_PROPERTY(ARG_ENUM | ENUM_CAMERA_VIEW_MODE, PopCameraViewModeFromScript, 0);
    CALLABLE_PROPERTY(ARG_ENUM | ENUM_CAMERA_VIEW_MODE, GetCameraViewModeFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetCameraFramedObjectFromScript, 3);
    CALLABLE_PROPERTY(ARG_FUNCTION, StartCameraShakeFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, SnapCameraWithoutAngleFromScript, 0);
    CALLABLE_PROPERTY(ARG_BOOL, IsSphereInCameraViewFromScript, 3);

    // CLASS_CAMERA_SHOT
    PROPERTY_1(ARG_ID, LOAD_FIELD(CameraShot, lookTargetId));
    PROPERTY_1(ARG_VECTOR, LOAD_FIELD(CameraShot, anchor));
    PROPERTY_1(ARG_VECTOR, LOAD_FIELD(CameraShot, forwardHint));
    PROPERTY_1(ARG_VECTOR, LOAD_FIELD(CameraShot, upHint));
    CALLABLE_PROPERTY(ARG_FUNCTION, StartCameraShotViewFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, StopCameraShotViewFromScript, 0);

    // CLASS_SKY_DOME
    FIELD_PROPERTY(ARG_BOOL, SkyDome, followHeight);

    // CLASS_CONTACT_HAZARD
    FIELD_PROPERTY(ARG_ENUM | ENUM_HIT_KIND, ContactHazard, returnPoints.hitKind);
    PROPERTY_2(ARG_ID, LOAD_FUNCTION(AddHazardReturnPointId), IN_TARGET(GetHazardReturnPoints));
    PROPERTY_2(ARG_OBJECT | CLASS_OBJECT, SET_FUNCTION(AddHazardReturnPoint), IN_TARGET(GetHazardReturnPoints));
    PROPERTY_2(ARG_OBJECT | CLASS_OBJECT, SET_FUNCTION(RemoveHazardReturnPoint), IN_TARGET(GetHazardReturnPoints));
    CALLABLE_PROPERTY(ARG_FUNCTION, ClearHazardReturnPointsFromScript, 0);
    FIELD_PROPERTY(ARG_FLOAT, ContactHazard, returnPoints.unusedProperty);
    FIELD_PROPERTY(ARG_BOOL, ContactHazard, returnPoints.dropsPlayer);

    // CLASS_AIM_SPOT
    FIELD_PROPERTY(ARG_ENUM | ENUM_ATTACK_KIND, AimSpot, attackMask);
    FIELD_PROPERTY(ARG_FLOAT, AimSpot, radius);
    FIELD_PROPERTY(ARG_BOOL, AimSpot, enabled);

    // CLASS_SIGNAL_REPEATER
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSignalRepeaterTriggerId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddSignalRepeaterAnimationId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetSignalRepeaterArrivalId));

    // CLASS_CLUE_BOTTLE
    CALLABLE_PROPERTY(ARG_FUNCTION, CollectClueBottleFromScript, 0);
    FIELD_PROPERTY(ARG_FLOAT, ClueBottle, halfCycle);
    PROPERTY_1(ARG_BOOL, GET_FUNCTION(GetClueBottleFound));

    // CLASS_CONVEYOR_BELT
    PROPERTY_3(ARG_FLOAT, GET_FIELD(ConveyorBelt, speed), SET_FUNCTION(SetConveyorBeltSpeed),
        LOAD_FUNCTION(SetConveyorBeltSpeed));

    // CLASS_SNEAK_POINT
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SneakPoint, circleRadius, 50.0f);
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_SNEAK_MODE, SneakPoint, sneakMode, PLAYER_CONTEXT_MODE_SNEAK);
    FIELD_PROPERTY(ARG_BOOL, SneakPoint, sneakUsesCameraZone);
    PROPERTY_1(ARG_ID, LOAD_FIELD(SneakPoint, cameraZoneId));
    FIELD_PROPERTY(ARG_BOOL, SneakPoint, revealsPlayer);
    FIELD_PROPERTY(ARG_FLOAT, SneakPoint, maxHeightAbove);
    FIELD_PROPERTY(ARG_BOOL, SneakPoint, isUnsafePlace);

    // CLASS_SNEAK_CURVE
    FIELD_INT_DEFAULT_PROPERTY(ARG_ENUM | ENUM_SNEAK_MODE, SneakCurve, sneakMode, PLAYER_CONTEXT_MODE_SNEAK);
    FIELD_PROPERTY(ARG_BOOL, SneakCurve, sneakUsesCameraZone);
    PROPERTY_1(ARG_ID, LOAD_FIELD(SneakCurve, cameraZoneId));
    FIELD_PROPERTY(ARG_ENUM | ENUM_CURVE_OPEN_ENDS, SneakCurve, openEnds);
    FIELD_PROPERTY(ARG_BOOL, SneakCurve, revealsPlayer);
    FIELD_PROPERTY(ARG_FLOAT, SneakCurve, maxHeightAbove);
    FIELD_PROPERTY(ARG_BOOL, SneakCurve, isUnsafePlace);

    // CLASS_BARREL
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Barrel, ringRadius, 50.0f);
    FIELD_INT_DEFAULT_PROPERTY(ARG_INT, Barrel, maxDarts, 10);
    FIELD_PROPERTY(ARG_FLOAT, Barrel, maxHeightAbove);

    // CLASS_CLIMBABLE
    FIELD_PROPERTY(ARG_VECTOR, Climbable, frontAxis);
    FIELD_PROPERTY(ARG_SOUND_ID, Climbable, grabSound);
    FIELD_PROPERTY(ARG_SOUND_ID, Climbable, releaseSound);
    FIELD_PROPERTY(ARG_ENUM | ENUM_PATH_DIRECTION, Climbable, climbFlip);
    UNUSED_PROPERTY(ARG_FUNCTION);
    FIELD_PROPERTY(ARG_BOOL, Climbable, isUnsafePlace);
    PROPERTY_1(ARG_ID, LOAD_FIELD(Climbable, steerGuideId));
    PROPERTY_2(ARG_OBJECT | CLASS_PATH_CURVE_OBJECT, GET_FIELD(Climbable, steerGuide),
        SET_FIELD(Climbable, steerGuide));
    FIELD_PROPERTY(ARG_FLOAT, Climbable, maxHeightAbove);

    // CLASS_AGENT
    PROPERTY_3(ARG_ID, GET_FIELD(Agent, pathGraphId), SET_FUNCTION(SetAgentPathGraphId),
        LOAD_FIELD(Agent, pathGraphId));
    FIELD_PROPERTY(ARG_PAIR, Agent, attackRange);
    FIELD_PROPERTY(ARG_PAIR, Agent, attackCooldownRange);
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Agent, attackAngleLimit), SET_FIELD(Agent, attackAngleLimit),
        LOAD_FUNCTION(SetAgentAttackAngleDegrees));
    LOAD_CALL_PROPERTY(SetAgentStateClipIdFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetAgentStateClipFromScript, 2);
    CALLABLE_PROPERTY(ARG_OBJECT | CLASS_ANIMATION, GetAgentStateClipFromScript, 1);
    FIELD_PROPERTY(ARG_FLOAT, Agent, fadeDelay);
    LOAD_CALL_PROPERTY(AddAgentClipGroupFromScript, 4);
    LOAD_CALL_PROPERTY(AddAgentAttackPartFromScript, 2);
    LOAD_CALL_PROPERTY(AddAgentHitClipFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, ForceAgentStateFromScript, 2);
    LOAD_CALL_PROPERTY(SetAgentStateShapeIdFromScript, 2);
    FIELD_PROPERTY(ARG_INT, Agent, hitsLeft);
    FIELD_PROPERTY(ARG_BOOL, Agent, hurtSteers);
    CALLABLE_PROPERTY(ARG_FUNCTION, LeapAgentToPathPointFromScript, 0);
    FIELD_PROPERTY(ARG_PAIR, Agent, leapFractionRange);
    FIELD_PROPERTY(ARG_BOOL, Agent, facingHeld);
    FIELD_PROPERTY(ARG_ID, Agent, assignedTargetId);
    PROPERTY_2(ARG_OBJECT | CLASS_COLLIDER, GET_FUNCTION(StoreAgentTarget), SET_FUNCTION(AssignAgentTarget));
    FIELD_PROPERTY(ARG_BOOL, Agent, repicksAssignedTarget);
    FIELD_PROPERTY(ARG_BOOL, Agent, flies);
    FIELD_PROPERTY(ARG_FLOAT, Agent, pitchAimLift);
    FIELD_PROPERTY(ARG_QUADRATIC, Agent, chaseSpeedCurve);
    FIELD_PROPERTY(ARG_ENUM | ENUM_PATROL_RETURN_MODE, Agent, patrolReturnMode);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetAgentPatrolClipFromScript, 1);
    FIELD_PROPERTY(ARG_INT, Agent, coinDropCount);
    FIELD_PROPERTY(ARG_VECTOR, Agent, coinDropOffset);
    FIELD_PROPERTY(ARG_BOOL, Agent, coinDropSkipsAssist);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetAgentHitEffectId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetAgentProjectilePoolId));
    PROPERTY_1(ARG_FLOAT, LOAD_FIELD(Agent, startPhase));
    FIELD_PROPERTY(ARG_FLOAT, Agent, hitTurnFraction);
    FIELD_PROPERTY(ARG_BOOL, Agent, fadesOut);
    PROPERTY_1(ARG_ENUM | ENUM_AGENT_STATE, GET_FIELD(Agent, state));
    FIELD_PROPERTY(ARG_BOOL, Agent, ignoresAttackGrace);
    PROPERTY_1(ARG_BOOL, GET_FUNCTION(StoreAgentNearPathEnd));
    FIELD_PROPERTY(ARG_PAIR, Agent, tauntDelayRange);
    FIELD_PROPERTY(ARG_BOOL, Agent, facesHits);
    FIELD_PROPERTY(ARG_FLOAT, Agent, groundFriction);
    FIELD_PROPERTY(ARG_BOOL, Agent, immuneToHits);
    FIELD_PROPERTY(ARG_BOOL, Agent, alignsToFloor);

    // CLASS_GUARD_SQUAD
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddGuardSquadMemberId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddGuardSquadSearchSpotId));

    // CLASS_FLASHLIGHT_GUARD
    FIELD_PROPERTY(ARG_FLOAT, FlashlightGuard, reachRadius);
    FIELD_PROPERTY(ARG_FLOAT, FlashlightGuard, reachHeight);
    FIELD_PROPERTY(ARG_FLOAT, FlashlightGuard, sneakMusicRadius);
    FIELD_PROPERTY(ARG_FLOAT, FlashlightGuard, sneakMusicHeight);
    FIELD_PROPERTY(ARG_ID, FlashlightGuard, sneakMusicZoneId);
    PROPERTY_1(ARG_ID, LOAD_FIELD(FlashlightGuard, beamId));
    PROPERTY_1(ARG_OBJECT | CLASS_FLASHLIGHT_BEAM, GET_FIELD(FlashlightGuard, beam));
    LOAD_CALL_PROPERTY(SetFlashlightGuardLookTargetIdFromScript, 2);
    FIELD_PROPERTY(ARG_BOOL, FlashlightGuard, alwaysSees);
    FIELD_PROPERTY(ARG_BOOL, FlashlightGuard, blinded);
    FIELD_PROPERTY(ARG_ENUM | ENUM_FLASHLIGHT_SIGHT_FLAGS, FlashlightGuard, sightFlags);
    FIELD_PROPERTY(ARG_ID, FlashlightGuard, clipBinding.key);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddFlashlightGuardSeeThroughId));

    // CLASS_CHARACTER
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(Character, probeDepth), DEFAULT_FLOAT(35.0f));
    PROPERTY_2(ARG_FLOAT, SET_FUNCTION(SetCharacterTurnRampScale), LOAD_FUNCTION(SetCharacterTurnRampScale));
    PROPERTY_3(ARG_FLOAT, GET_FIELD(Character, gravityScale), SET_FUNCTION(SetCharacterGravityScale),
        LOAD_FUNCTION(SetCharacterGravityScale));

    // CLASS_EXPLOSIVE
    FIELD_PROPERTY(ARG_FLOAT, Explosive, blastRadius);
    FIELD_PROPERTY(ARG_FLOAT, Explosive, playerBlastRadius);
    FIELD_PROPERTY(ARG_ENUM | ENUM_EXPLOSIVE_CONTACT_MODE, Explosive, contactMode);
    FIELD_PROPERTY(ARG_ENUM | ENUM_EXPLOSIVE_POSE_MODE, Explosive, poseMode);
    FIELD_PROPERTY(ARG_BOOL, Explosive, contactBlast);
    FIELD_PROPERTY(ARG_FLOAT, Explosive, pushStrength);
    FIELD_PROPERTY(ARG_FLOAT, Explosive, maxMass);
    FIELD_PROPERTY(ARG_PAIR, Explosive, massRange);
    FIELD_PROPERTY(ARG_FLOAT, Explosive, blastEffectScale);
    CALLABLE_PROPERTY(ARG_FUNCTION, StartExplosiveCountdownFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, DetonateExplosiveFromScript, 0);
    FIELD_PROPERTY(ARG_BOOL, Explosive, announceBlast);
    FIELD_PROPERTY(ARG_BOOL, Explosive, selectable);
    FIELD_PROPERTY(ARG_ENUM | ENUM_HIT_KIND, Explosive, hitKind);
    TARGET_FIELD_PROPERTY(ARG_SOUND_ID, GetExplosiveBlastSound, SoundParams, soundId);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetExplosiveBlastSound, SoundParams, farRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetExplosiveBlastSound, SoundParams, nearRange);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetExplosiveBlastSound, SoundParams, baseVolume);
    FIELD_PROPERTY(ARG_FLOAT, Explosive, settleSpeed);
    PROPERTY_2(ARG_BOOL, GET_FIELD(Explosive, tracksAimSpots), LOAD_FIELD(Explosive, tracksAimSpots));

    // CLASS_PLAYER
    CALLABLE_PROPERTY(ARG_FUNCTION, LaunchPlayerOnArcFromScript, 3);
    CALLABLE_PROPERTY(ARG_FUNCTION, DropPlayerFromHoldFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, IgnorePlayerArgumentFromScript, 1);
    FIELD_PROPERTY(ARG_BOOL, Player, trailEnabled);
    PROPERTY_2(ARG_ENUM | ENUM_PATH_DIRECTION, GET_FIELD(Player, climbDrive),
        SET_FUNCTION(SetPlayerClimbDrive));
    CALLABLE_PROPERTY(ARG_FUNCTION, GrabPlayerClimbableFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetPlayerScriptedFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetStunActiveFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, DropPlayerExplosiveHatFromScript, 0);
    FIELD_PROPERTY(ARG_BOOL, Player, binocucomBlocked);
    PROPERTY_3(ARG_BOOL, GET_FIELD(Player, probeContactsDisabled), SET_FUNCTION(SetPlayerProbeContactsDisabled),
        LOAD_FIELD(Player, probeContactsDisabled));
    CALLABLE_PROPERTY(ARG_FUNCTION, QueuePlayerKeyLockFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, QueuePlayerTreasureKeyFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, QueuePlayerPickupFromScript, 1);

    // CLASS_AIM_BLEND_GRID
    PROPERTY_1(ARG_ENUM | ENUM_AIM_BLEND_GRID_UNUSED, LOAD_FIELD(AimBlendGrid, unusedWordProperty));
    PROPERTY_1(ARG_ID, LOAD_FIELD(AimBlendGrid, rootObjectId));
    PROPERTY_1(ARG_ID, LOAD_FIELD(AimBlendGrid, aimedObjectId));
    PROPERTY_1(ARG_ENUM | ENUM_ATTACK_KIND, LOAD_FIELD(AimBlendGrid, attackMask));
    LOAD_CALL_PROPERTY(SetAimBlendGridRestCoordFromScript, 3);
    LOAD_CALL_PROPERTY(SetAimBlendGridOriginCoordFromScript, 3);

    // CLASS_RAT
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, wanderRadius, 500.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, wanderSpeed, 500.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, wanderFrameDistance, 15.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, fleeSpeed, 1000.0f);
    // Bug: sets the wandering step again, not fleeFrameDistance.
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, wanderFrameDistance, 15.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, neighborRadius, 3000.0f);
    FIELD_PROPERTY(ARG_FLOAT, Rat, idleTimeMin);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rat, hopSpeed, 300.0f);
    PROPERTY_1(ARG_ENUM | ENUM_RAT_STATE, GET_FIELD(Rat, state));
    FIELD_PROPERTY(ARG_INT, Rat, coinDropCount);
    FIELD_PROPERTY(ARG_BOOL, Rat, coinDropSkipsAssist);

    // CLASS_CHAIN_LINK
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(ChainLink, bendStiffness), DEFAULT_FLOAT(50.0f));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(ChainLink, drag), DEFAULT_FLOAT(25.0f));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(ChainLink, relativeDrag), DEFAULT_FLOAT(0.0f));
    PROPERTY_2(ARG_FLOAT, LOAD_FIELD(ChainLink, maxBend), DEFAULT_FLOAT(3.5f));
    PROPERTY_2(ARG_INT, LOAD_FIELD(ChainLink, iterations), DEFAULT_INT(1));
    FIELD_PROPERTY(ARG_VECTOR, ChainLink, gravity);
    FIELD_PROPERTY(ARG_BOOL, ChainLink, headSwings);
    FIELD_PROPERTY(ARG_VECTOR, ChainLink, tipOffset);

    // CLASS_CHEST_HUNT_MANAGER
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetChestHuntChestTemplateId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetChestHuntCrabTemplateId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetChestHuntSubmarineId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(SetChestHuntKeyHolderId));
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddChestHuntTubeId));
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChestHuntTuning, ChestHuntTuning, chestLimit.from);
    PROPERTY_3(ARG_FLOAT, GET_FIELD(ChestHuntTuning, chestLimit.to), LOAD_FIELD(ChestHuntTuning, chestLimit.to),
        IN_TARGET(GetChestHuntTuning));
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChestHuntTuning, ChestHuntTuning, chestLimit.curve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChestHuntTuning, ChestHuntTuning, crabLimit.from);
    PROPERTY_3(ARG_FLOAT, GET_FIELD(ChestHuntTuning, crabLimit.to), LOAD_FIELD(ChestHuntTuning, crabLimit.to),
        IN_TARGET(GetChestHuntTuning));
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChestHuntTuning, ChestHuntTuning, crabLimit.curve);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetChestHuntTuning, ChestHuntTuning, chestDelay.from);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetChestHuntTuning, ChestHuntTuning, chestDelay.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChestHuntTuning, ChestHuntTuning, chestDelay.curve);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetChestHuntTuning, ChestHuntTuning, crabDelay.from);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetChestHuntTuning, ChestHuntTuning, crabDelay.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChestHuntTuning, ChestHuntTuning, crabDelay.curve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChestHuntTuning, ChestHuntTuning, crabSpeed.from);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChestHuntTuning, ChestHuntTuning, crabSpeed.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChestHuntTuning, ChestHuntTuning, crabSpeed.curve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChestHuntTuning, ChestHuntTuning, crabTurn.from);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChestHuntTuning, ChestHuntTuning, crabTurn.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChestHuntTuning, ChestHuntTuning, crabTurn.curve);
    FIELD_PROPERTY(ARG_VECTOR, ChestHuntManager, arenaCenter);
    FIELD_PROPERTY(ARG_FLOAT, ChestHuntManager, innerRadius);
    FIELD_PROPERTY(ARG_FLOAT, ChestHuntManager, chestDropRadius);
    FIELD_PROPERTY(ARG_FLOAT, ChestHuntManager, roamRadius);
    FIELD_PROPERTY(ARG_FLOAT, ChestHuntManager, arenaStretchY);
    FIELD_PROPERTY(ARG_FLOAT, ChestHuntManager, chestDropHeight);
    PROPERTY_2(ARG_INT, GET_FIELD(ChestHuntManager, chestTotal), LOAD_FIELD(ChestHuntManager, chestTotal));
    PROPERTY_2(ARG_ENUM | ENUM_CHEST_HUNT_VARIANT, GET_FIELD(ChestHuntManager, variant),
        LOAD_FIELD(ChestHuntManager, variant));
    FIELD_PROPERTY(ARG_INT, ChestHuntManager, editedTuning);
    FIELD_PROPERTY(ARG_QUADRATIC, ChestHuntManager, assistCurve);

    // CLASS_SUBMARINE
    FIELD_PROPERTY(ARG_FLOAT, Submarine, topSpeed);

    // CLASS_CRAB
    FIELD_PROPERTY(ARG_PAIR, Crab, roamWait);

    // CLASS_TREASURE_CHEST
    PROPERTY_1(ARG_INT, LOAD_FIELD(TreasureChest, hitLimit));
    FIELD_PROPERTY(ARG_FLOAT, TreasureChest, hitInterval);
    FIELD_PROPERTY(ARG_FLOAT, TreasureChest, recoverDelay);
    FIELD_PROPERTY(ARG_QUADRATIC, TreasureChest, bubbleRateCurve);

    // CLASS_DART
    PROPERTY_2(ARG_ENUM | ENUM_DART_STATE, GET_FIELD(Dart, state), SET_FUNCTION(SetDartState));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Dart, flightSpeed, 2500.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Dart, fireEffectPercent, 20.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Dart, landEffectPercent, 30.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Dart, fadeOutTime, 1.5f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Dart, fadeDelay, 10.0f);

    // CLASS_DART_SHOOTER
    PROPERTY_1(ARG_ID, LOAD_FIELD(DartShooter, templateDartId));
    PROPERTY_2(ARG_INT, LOAD_FIELD(DartShooter, dartCount), DEFAULT_INT(5));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, DartShooter, fireDelay, 1.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, DartShooter, fireHeight, 20.0f);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddDartShooterRatId));
    CALLABLE_PROPERTY(ARG_FUNCTION, ClearDartShooterRangeFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, NoteObjectInDartShooterRangeFromScript, 1);

    // CLASS_EXPLOSIVE_SHOT
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, ExplosiveShot, initialSpeed, 800.0f);
    PROPERTY_2(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(ExplosiveShot, anchorObject),
        SET_FIELD(ExplosiveShot, anchorObject));
    PROPERTY_2(ARG_VECTOR, GET_FIELD(ExplosiveShot, anchorOffset), SET_FIELD(ExplosiveShot, anchorOffset));
    FIELD_PROPERTY(ARG_BOOL, ExplosiveShot, facesVelocity);
    LOAD_CALL_PROPERTY(AddShotIgnoredIdFromScript, 1);
    LOAD_CALL_PROPERTY(AddShotIgnoredKindFromScript, 1);

    // CLASS_STRAIGHT_SHOT
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SteeredShot, glideSpeed, 2000.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SteeredShot, maxAcceleration, 5000.0f);
    PROPERTY_2(ARG_VECTOR, GET_FIELD(SteeredShot, goalVelocity), SET_FIELD(SteeredShot, goalVelocity));

    // CLASS_HOMING_SHOT
    FIELD_PROPERTY(ARG_FLOAT, SteeredShot, flightTime);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SteeredShot, maxAcceleration, 1500.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, SteeredShot, bankScale, 1.0f);
    FIELD_PROPERTY(ARG_VECTOR, SteeredShot, goalVelocity);

    // CLASS_LEAP_TARGET_POINT
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, LeapTargetPoint, radius, 100.0f);
    PROPERTY_2(ARG_ID, LOAD_FIELD(LeapTargetPoint, passThroughColliderId), DEFAULT_INT(OBJECT_ID_NONE));

    // CLASS_PATROL_STOP
    FIELD_PROPERTY(ARG_FLOAT, PatrolStop, stateDuration);
    PROPERTY_2(ARG_ID, GET_FIELD(PatrolStop, groupId), LOAD_FIELD(PatrolStop, groupId));
    LOAD_CALL_PROPERTY(AddPatrolStopWalkerTargetFromScript, 4);

    // CLASS_CONE_GUARD
    FIELD_PROPERTY(ARG_FLOAT, ConeGuard, leashDistance);
    FIELD_PROPERTY(ARG_FLOAT, ConeGuard, leashHeight);
    PROPERTY_1(ARG_ID, LOAD_FIELD(ConeGuard, leashZoneId));
    PROPERTY_2(ARG_OBJECT | CLASS_ZONE_SHAPE, GET_FIELD(ConeGuard, leashZone), SET_FIELD(ConeGuard, leashZone));
    FIELD_PROPERTY(ARG_PAIR, ConeGuard, nearRange);
    FIELD_PROPERTY(ARG_PAIR, ConeGuard, farAngle);
    PROPERTY_1(ARG_ID, LOAD_FIELD(ConeGuard, sightZoneId));
    PROPERTY_2(ARG_OBJECT | CLASS_ZONE_SHAPE, GET_FIELD(ConeGuard, sightZone), SET_FIELD(ConeGuard, sightZone));
    FIELD_PROPERTY(ARG_BOOL, ConeGuard, launched);
    FIELD_PROPERTY(ARG_BOOL, ConeGuard, disabled);

    // CLASS_CAMERA_ZONE
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.distance);
    FIELD_PROPERTY(ARG_QUADRATIC, CameraZone, cameraSettings.placementCurves[0]);
    FIELD_PROPERTY(ARG_PAIR, CameraZone, cameraSettings.placementRanges[0]);
    FIELD_PROPERTY(ARG_QUADRATIC, CameraZone, cameraSettings.placementCurves[1]);
    FIELD_PROPERTY(ARG_PAIR, CameraZone, cameraSettings.placementRanges[1]);
    FIELD_PROPERTY(ARG_QUADRATIC, CameraZone, cameraSettings.placementCurves[2]);
    FIELD_PROPERTY(ARG_PAIR, CameraZone, cameraSettings.placementRanges[2]);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, frameAngleLagLimit);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.screenOffsetX);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.screenOffsetY);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.lookAheadBlend);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.turnRate);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.followSpeed);
    PROPERTY_3(ARG_FLOAT, GET_FIELD(CameraZone, cameraSettings.lookScaleX), SET_FUNCTION(SetCameraZoneLookScale),
        LOAD_FUNCTION(SetCameraZoneLookScale));
    FIELD_PROPERTY(ARG_VECTOR, CameraZone, cameraSettings.lookScaleX);
    FIELD_PROPERTY(ARG_BOOL, CameraZone, usesCylindricalFrame);
    FIELD_PROPERTY(ARG_ENUM | ENUM_FOLLOW_CAMERA_MODE, CameraZone, allowedModes);
    FIELD_PROPERTY(ARG_BOOL, CameraZone, enterDriftEnabled);
    FIELD_PROPERTY(ARG_BOOL, CameraZone, returnDriftEnabled);
    FIELD_PROPERTY(ARG_INT, CameraZone, controllerPriority);
    FIELD_PROPERTY(ARG_BOOL, CameraZone, updatesInAir);
    FIELD_PROPERTY(ARG_ENUM | ENUM_CAMERA_ZONE_TURN_AXIS, CameraZone, turnAxisOverride);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, enterDriftRampTime);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, enterDriftSpeed);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, returnDriftRampTime);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, returnDriftSpeed);
    FIELD_PROPERTY(ARG_BOOL, CameraZone, snapsCamera);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, fieldOfViewOverride);
    FIELD_PROPERTY(ARG_BOOL, CameraZone, skipsGeometryPush);
    PROPERTY_2(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(CameraZone, lookAtObject),
        SET_FIELD(CameraZone, lookAtObject));
    FIELD_PROPERTY(ARG_QUADRATIC, CameraZone, leadCurve);
    FIELD_PROPERTY(ARG_PAIR, CameraZone, leadRange);
    PROPERTY_1(ARG_ENUM | ENUM_CAMERA_ZONE_STATE, GET_FIELD(CameraZone, state));
    PROPERTY_3(ARG_ENUM | ENUM_CAMERA_ZONE_STATE, GET_FIELD(CameraZone, forcedState),
        SET_FUNCTION(SetCameraZoneForcedState), LOAD_FIELD(CameraZone, forcedState));
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.springStiffness);
    FIELD_PROPERTY(ARG_FLOAT, CameraZone, cameraSettings.springDamping);

    // CLASS_CARMELITA
    PROPERTY_2(ARG_ID, SET_FUNCTION(PutCarmelitaInPerchZone), LOAD_FIELD(Carmelita, perchZoneId));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetCurrentCarmelitaFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, ClearCurrentCarmelitaFromScript, 0);
    FIELD_PROPERTY(ARG_BOOL, Carmelita, barksEnabled);
    FIELD_PROPERTY(ARG_FLOAT, Carmelita, barkFarRange);
    FIELD_PROPERTY(ARG_FLOAT, Carmelita, barkNearRange);
    FIELD_PROPERTY(ARG_BOOL, Carmelita, turningDisabled);

    // CLASS_CARMELITA_PERCH_ZONE
    PROPERTY_1(ARG_ID, LOAD_FIELD(CarmelitaPerchZone, perchId));
    PROPERTY_2(ARG_OBJECT | CLASS_POINT_OBJECT, GET_FIELD(CarmelitaPerchZone, perch),
        SET_FIELD(CarmelitaPerchZone, perch));
    PROPERTY_1(ARG_ID, LOAD_FIELD(CarmelitaPerchZone, attackPatternId));
    PROPERTY_2(ARG_OBJECT | CLASS_CARMELITA_ATTACK_PATTERN, GET_FIELD(CarmelitaPerchZone, attackPattern),
        SET_FIELD(CarmelitaPerchZone, attackPattern));

    // CLASS_CARMELITA_ATTACK_PATTERN
    FIELD_PROPERTY(ARG_ENUM | ENUM_ATTACK_PATTERN_PICK_MODE, CarmelitaAttackPattern, pickMode);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, shotInterval);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, flightTime);
    FIELD_PROPERTY(ARG_ENUM | ENUM_CARMELITA_SHOT_KIND, CarmelitaAttackPattern, shotKind);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, speedChangeFraction);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, endSpeedRatio);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, launchAngle);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, riseSpeed);
    FIELD_PROPERTY(ARG_FLOAT, CarmelitaAttackPattern, dropSpeed);

    // CLASS_OBJECT_POOL
    LOAD_CALL_PROPERTY(AddObjectPoolEntryFromScript, 4);
    PROPERTY_3(ARG_BOOL, GET_FIELD(ObjectPoolShare, shared), LOAD_FIELD(ObjectPoolShare, shared),
        IN_TARGET(GetObjectPoolShare));
    FIELD_PROPERTY(ARG_ENUM | ENUM_POOL_ENTRY_HOLD, ObjectPool, holdsEntry);
    PROPERTY_2(ARG_INT, GET_FIELD(ObjectPool, entryIndex), SET_FIELD(ObjectPool, entryIndex));
    CALLABLE_PROPERTY(ARG_FUNCTION, EnableObjectPoolEntryFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, DisableObjectPoolEntryFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetObjectPoolEntryCountFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, ChooseObjectPoolItemFromScript, 0);
    CALLABLE_PROPERTY(ARG_BOOL, LaunchChosenPoolObjectFromScript, 1);
    PROPERTY_1(ARG_OBJECT | CLASS_COLLIDER, GET_FIELD(ObjectPool, chosenObject));
    CALLABLE_PROPERTY(ARG_FUNCTION, ResetObjectPoolLaunchFromScript, 0);
    PROPERTY_1(ARG_ID, LOAD_FIELD(ObjectPool, launchSourceId));
    PROPERTY_2(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(ObjectPool, launch.placedObject),
        SET_FIELD(ObjectPool, launch.placedObject));
    PROPERTY_2(ARG_OBJECT | CLASS_POINT_OBJECT, GET_FIELD(ObjectPool, launch.pointObject),
        SET_FIELD(ObjectPool, launch.pointObject));
    PROPERTY_2(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, GET_FIELD(ObjectPool, launch.frameObject),
        SET_FIELD(ObjectPool, launch.frameObject));
    FIELD_PROPERTY(ARG_VECTOR, ObjectPool, launch.pos);
    FIELD_PROPERTY(ARG_MATRIX, ObjectPool, launch.rot);
    FIELD_PROPERTY(ARG_VECTOR, ObjectPool, launch.velocity);
    FIELD_PROPERTY(ARG_VECTOR, ObjectPool, launch.spin);
    FIELD_PROPERTY(ARG_PAIR, ObjectPool, launch.spinRange);
    FIELD_PROPERTY(ARG_FLOAT, ObjectPool, launch.lifetime);
    CALLABLE_PROPERTY(ARG_FUNCTION, ResetObjectPoolTargetFromScript, 0);
    FIELD_PROPERTY(ARG_ID, ObjectPool, targetId);
    PROPERTY_2(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(ObjectPool, target.frameObject),
        SET_FIELD(ObjectPool, target.frameObject));
    PROPERTY_2(ARG_OBJECT | CLASS_AIM_SPOT, GET_FIELD(ObjectPool, target.aimSpot),
        SET_FIELD(ObjectPool, target.aimSpot));
    FIELD_PROPERTY(ARG_VECTOR, ObjectPool, target.point);
    FIELD_PROPERTY(ARG_ENUM | ENUM_POOL_AIM_MODE, ObjectPool, target.aimMode);
    FIELD_PROPERTY(ARG_QUADRATIC, ObjectPool, target.leadCurve);
    FIELD_PROPERTY(ARG_QUADRATIC, ObjectPool, target.leadCurve);
    FIELD_PROPERTY(ARG_PAIR, ObjectPool, target.leadTime);
    FIELD_PROPERTY(ARG_QUADRATIC, ObjectPool, target.reachCurve);
    FIELD_PROPERTY(ARG_PAIR, ObjectPool, target.reachRange);
    CALLABLE_PROPERTY(ARG_FUNCTION, ClearObjectPoolHeadingFromScript, 0);
    FIELD_PROPERTY(ARG_ENUM | ENUM_POOL_HEADING_FLAGS, ObjectPool, heading.flags);
    PROPERTY_1(ARG_ID, LOAD_FIELD(ObjectPool, headingSourceId));
    PROPERTY_2(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, GET_FIELD(ObjectPool, heading.frameObject),
        SET_FIELD(ObjectPool, heading.frameObject));
    FIELD_PROPERTY(ARG_FLOAT, ObjectPool, heading.pitch);
    FIELD_PROPERTY(ARG_FLOAT, ObjectPool, heading.yaw);
    FIELD_PROPERTY(ARG_FLOAT, ObjectPool, heading.speed);
    PROPERTY_1(ARG_ID, LOAD_FIELD(ObjectPool, frameId));
    PROPERTY_1(ARG_OBJECT | CLASS_PLACED_OBJECT, GET_FIELD(ObjectPool, launchFrame));

    // CLASS_BEE
    PROPERTY_3(ARG_ENUM | ENUM_BEE_MODE, GET_FIELD(Bee, mode), LOAD_FIELD(Bee, mode), DEFAULT_INT(BEE_MODE_BUZZ));
    PROPERTY_3(ARG_ENUM | ENUM_BEE_STATE, GET_FIELD(Bee, startState), LOAD_FIELD(Bee, startState),
        DEFAULT_INT(BEE_STATE_FLY));
    PROPERTY_2(ARG_ENUM | ENUM_BEE_STATE, GET_FIELD(Bee, state), SET_FUNCTION(SetBeeState));
    FIELD_PROPERTY(ARG_PAIR, Bee, targetRadiusRange);
    FIELD_PROPERTY(ARG_PAIR, Bee, targetHeightRange);
    FIELD_PROPERTY(ARG_PAIR, Bee, targetSpeedRange);
    FIELD_PROPERTY(ARG_PAIR, Bee, targetClimbSpeedRange);
    PROPERTY_1(ARG_ID, LOAD_FIELD(Bee, endFrameId));
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Bee, endFrameShare, 0.8f);
    FIELD_PROPERTY(ARG_PAIR, Bee, landingCheckDelayRange);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Bee, flyFrameInterval, 0.02f);
    FIELD_PROPERTY(ARG_PAIR, Bee, perchTimeRange);
    FIELD_PROPERTY(ARG_PAIR, Bee, perchFrameDelayRange);
    FIELD_PROPERTY(ARG_PAIR, Bee, perchRestDelayRange);
    FIELD_PROPERTY(ARG_PAIR, Bee, spawnIntervalRange);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Bee, scareDistance, 300.0f);
    FIELD_PROPERTY(ARG_INT, Bee, coinDropCount);
    FIELD_PROPERTY(ARG_BOOL, Bee, coinDropSkipsAssist);

    // CLASS_STEP_SEQUENCE
    PROPERTY_2(ARG_ENUM | ENUM_STEP_SEQUENCE_STATE, GET_FIELD(StepSequence, state),
        SET_FUNCTION(SetStepSequenceState));
    PROPERTY_1(ARG_ID, LOAD_FIELD(StepSequence, cameraAnchorId));
    FIELD_PROPERTY(ARG_BOOL, StepSequence, startPending);
    FIELD_PROPERTY(ARG_BOOL, StepSequence, interruptBlocked);
    FIELD_PROPERTY(ARG_BOOL, StepSequence, buttonSkipBlocked);
    LOAD_CALL_PROPERTY(SetStepSequenceFramedCaptionModeFromScript, 0);
    LOAD_CALL_PROPERTY(SetStepSequenceCutsceneModeFromScript, 0);
    LOAD_CALL_PROPERTY(AddStepSequencePlayedSlotFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, TriggerStepSequenceFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, ResetStepSequenceFromScript, 0);
    FIELD_PROPERTY(ARG_ID, StepSequence, playedSlotIndex);
    PROPERTY_2(ARG_BOOL, GET_FUNCTION(GetStepSequencePlayed), SET_FUNCTION(SetStepSequencePlayed));
    PROPERTY_2(ARG_BOOL, GET_FIELD(StepSequence, dimsVolume), LOAD_FIELD(StepSequence, dimsVolume));

    // CLASS_PICKUP
    FIELD_PROPERTY(ARG_ID, Pickup, idleKey);
    FIELD_PROPERTY(ARG_FLOAT, Pickup, walkerTimeOffset);
    PROPERTY_2(ARG_ENUM | ENUM_PICKUP_STATE, GET_FIELD(Pickup, state), SET_METHOD(PickupDescriptor, setState));
    FIELD_PROPERTY(ARG_BOOL, Pickup, notPooled);
    FIELD_PROPERTY(ARG_FLOAT, Pickup, countRate);
    FIELD_PROPERTY(ARG_BOOL, Pickup, collectible);

    // CLASS_COIN_PICKUP
    FIELD_PROPERTY(ARG_PAIR, CoinPickup, lifetime);

    // CLASS_EXTRA_LIFE_PICKUP
    FIELD_PROPERTY(ARG_PAIR, ExtraLifePickup, lifetime);

    // CLASS_SPRINT_HOURGLASS
    UNUSED_PROPERTY(ARG_BOOL);

    // CLASS_CAPTION_SPEAKER
    FIELD_PROPERTY(ARG_COLOR, CaptionSpeaker, color);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, portraitFieldOfView);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, portraitDistance);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, portraitPlace.x);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, portraitPlace.y);
    FIELD_PROPERTY(ARG_VECTOR, CaptionSpeaker, portraitLightOffset);
    FIELD_PROPERTY(ARG_VECTOR, CaptionSpeaker, closeUpLightOffset);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, closeUpScreenX);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, closeUpScreenY);
    PROPERTY_2(ARG_ID, SET_FUNCTION(SetCaptionSpeakerStateGraph), LOAD_FIELD(CaptionSpeaker, stateGraphId));
    FIELD_PROPERTY(ARG_VECTOR, CaptionSpeaker, closeUpOffset);
    FIELD_PROPERTY(ARG_FLOAT, CaptionSpeaker, closeUpRoll);

    // CLASS_KEY_LOCK
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddKeyLockPadlockId));
    CALLABLE_PROPERTY(ARG_FUNCTION, TryKeyLockFromScript, 0);
    PROPERTY_1(ARG_INT, LOAD_FUNCTION(SetKeyLockNumber));

    // CLASS_OSCILLATOR
    LOAD_CALL_PROPERTY(AddOscillatorWaveFromScript, 0);
    LOAD_CALL_PROPERTY(AddOscillatorWobbleFromScript, 0);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetCurrentOscillatorWave, OscillatorEntry, waveAxis);
    PROPERTY_3(ARG_FLOAT, GET_FUNCTION(GetOscillatorWavelength), SET_FUNCTION(SetOscillatorWavelength),
        LOAD_FUNCTION(SetOscillatorWavelength));
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetCurrentOscillatorWave, OscillatorEntry, frequency);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetCurrentOscillatorWave, OscillatorEntry, phaseOffset);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetCurrentOscillatorWave, OscillatorEntry, positionCosine);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetCurrentOscillatorWave, OscillatorEntry, positionSine);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetCurrentOscillatorWave, OscillatorEntry, texCoordCosine);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetCurrentOscillatorWave, OscillatorEntry, texCoordSine);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetCurrentOscillatorWobble, OscillatorEntry, turnAxis);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetCurrentOscillatorWobble, OscillatorEntry, angleNoise.lo);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetCurrentOscillatorWobble, OscillatorEntry, angleNoise.bias);
    LOAD_CALL_PROPERTY(AddWobbleTurnOctaveFromScript, 4);
    TARGET_FIELD_PROPERTY(ARG_VECTOR, GetCurrentOscillatorWobble, OscillatorEntry, tiltAxis);
    TARGET_FIELD_PROPERTY(ARG_PAIR, GetCurrentOscillatorWobble, OscillatorEntry, tiltNoise.lo);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetCurrentOscillatorWobble, OscillatorEntry, tiltNoise.bias);
    LOAD_CALL_PROPERTY(AddWobbleTiltOctaveFromScript, 4);
    PROPERTY_1(ARG_INT, GET_FIELD(Oscillator, entryCount));
    PROPERTY_2(ARG_INT, GET_FIELD(Oscillator, currentEntry), SET_FIELD(Oscillator, currentEntry));

    // CLASS_MUGGSHOT_BOSS
    FIELD_PROPERTY(ARG_BOOL, MuggshotBoss, disabled);
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, GET_FIELD(MuggshotBoss, walker));
    FIELD_PROPERTY(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, MuggshotBoss, returnObject);
    CALLABLE_PROPERTY(ARG_FUNCTION, AdvanceMuggshotBossPhaseFromScript, 0);
    PROPERTY_1(ARG_FLOAT, GET_FUNCTION(GetMuggshotBossAssistFactor));

    // CLASS_HOVER_BLASTER
    PROPERTY_2(ARG_ENUM | ENUM_HOVER_BLASTER_STATE, GET_FIELD(HoverBlaster, state),
        SET_FUNCTION(SetHoverBlasterState));
    FIELD_PROPERTY(ARG_BOOL, HoverBlaster, parkable);

    // CLASS_SPIRE_POINT
    FIELD_PROPERTY(ARG_FLOAT, SpirePoint, maxHeightAbove);
    FIELD_PROPERTY(ARG_BOOL, SpirePoint, isUnsafePlace);

    // CLASS_RAIL
    FIELD_PROPERTY(ARG_BOOL, Rail, slides);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rail, slideSpeedLimit, 1000.0f);
    FIELD_FLOAT_DEFAULT_PROPERTY(ARG_FLOAT, Rail, slideGravityScale, 2.0f);
    FIELD_PROPERTY(ARG_FLOAT, Rail, maxHeightAbove);
    FIELD_PROPERTY(ARG_BOOL, Rail, isUnsafePlace);
    PROPERTY_1(ARG_ID, LOAD_FIELD(Rail, steerGuideId));
    PROPERTY_2(ARG_OBJECT | CLASS_PATH_CURVE_OBJECT, GET_FIELD(Rail, steerGuide), SET_FIELD(Rail, steerGuide));

    // CLASS_TURRET
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, GET_FIELD(Turret, stateWalker));
    FIELD_PROPERTY(ARG_BOOL, Turret, alignsCamera);
    FIELD_PROPERTY(ARG_ENUM | ENUM_CAMERA_VIEW_MODE, Turret, cameraMode);
    FIELD_PROPERTY(ARG_BOOL, Turret, looksAtFramedObject);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddTurretHighlightId));
    FIELD_PROPERTY(ARG_PAIR, Turret, pitchRange);
    FIELD_PROPERTY(ARG_PAIR, Turret, yawRange);

    // CLASS_VAULT
    FIELD_PROPERTY(ARG_INT, Vault, combination);
    LOAD_CALL_PROPERTY(AddVaultReactionLineFromScript, 2);
    PROPERTY_1(ARG_ID, LOAD_FIELD(Vault, approachZoneId));
    PROPERTY_1(ARG_ID, LOAD_FIELD(Vault, combinationLineId));
    FIELD_PROPERTY(ARG_BOOL, Vault, startsOnApproach);

    // CLASS_SWAMP_SKIFF
    PROPERTY_1(ARG_FLOAT, LOAD_FIELD(SwampSkiff, timeLimit));
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, GET_FIELD(SwampSkiff, flamethrowerWalker));
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, GET_FIELD(SwampSkiff, stageWalker));

    // CLASS_CONTACTLESS_COLLIDER
    PROPERTY_1(ARG_VECTOR, LOAD_FIELD(ContactlessCollider, unusedVector));
    PROPERTY_1(ARG_FLOAT, LOAD_FIELD(ContactlessCollider, unusedFloat));
    PROPERTY_1(ARG_PAIR, LOAD_FIELD(ContactlessCollider, unusedPair));

    // CLASS_CHICKEN_HUNT_MANAGER
    FIELD_PROPERTY(ARG_INT, ChickenHuntManager, chickenGoal);
    FIELD_PROPERTY(ARG_FLOAT, ChickenHuntManager, timeLimit);
    PROPERTY_1(ARG_ID, LOAD_FUNCTION(AddChickenHuntSpawn));
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, maxChickens.from);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, maxChickens.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChickenHuntTuning, ChickenHuntTuning, maxChickens.curve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, roosterTrigger);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, chickenDelay.from);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, chickenDelay.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChickenHuntTuning, ChickenHuntTuning, chickenDelay.curve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, roosterDelayFrom);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, roosterDelayTo);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChickenHuntTuning, ChickenHuntTuning, roosterDelayCurve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, roosterSpeed.from);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, roosterSpeed.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChickenHuntTuning, ChickenHuntTuning, roosterSpeed.curve);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, chickenSpeed.from);
    TARGET_FIELD_PROPERTY(ARG_FLOAT, GetChickenHuntTuning, ChickenHuntTuning, chickenSpeed.to);
    TARGET_FIELD_PROPERTY(ARG_QUADRATIC, GetChickenHuntTuning, ChickenHuntTuning, chickenSpeed.curve);
    FIELD_PROPERTY(ARG_INT, ChickenHuntManager, editedTuning);
    FIELD_PROPERTY(ARG_QUADRATIC, ChickenHuntManager, assistCurve);
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, GET_FIELD(ChickenHuntManager, stageWalker));

    // CLASS_CHICKEN_AGENT
    FIELD_PROPERTY(ARG_INT, Chicken, countValue);

    // CLASS_VEHICLE
    FIELD_PROPERTY(ARG_FLOAT, Vehicle, frontWheelRadius);
    FIELD_PROPERTY(ARG_FLOAT, Vehicle, rearWheelRadius);
    FIELD_PROPERTY(ARG_FLOAT, Vehicle, maxSpeed);
    FIELD_PROPERTY(ARG_FLOAT, Vehicle, sideLimit);
    PROPERTY_2(ARG_OBJECT | CLASS_PATH_CURVE_OBJECT, GET_FIELD(Vehicle, path),
        SET_FUNCTION(SetVehiclePath));
    PROPERTY_2(ARG_OBJECT | CLASS_PATH_CURVE_OBJECT, GET_FIELD(Vehicle, racingLine),
        SET_FUNCTION(SetVehicleRacingLine));
    FIELD_PROPERTY(ARG_INT, Vehicle, lapCount);
    CALLABLE_PROPERTY(ARG_FUNCTION, AddVehicleLapMarkerFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, AddVehicleZoneMarkerFromScript, 5);
    PROPERTY_2(ARG_OBJECT | CLASS_POINT_GRAPH_OBJECT, GET_FIELD(Vehicle, pathGraph),
        SET_FIELD(Vehicle, pathGraph));
    PROPERTY_3(ARG_ENUM | ENUM_VEHICLE_MODE, GET_FIELD(Vehicle, mode),
        SET_FUNCTION(SetVehicleMode), LOAD_FUNCTION(SetVehicleMode));
    CALLABLE_PROPERTY(ARG_FUNCTION, ResetVehicleFromScript, 0);
    FIELD_PROPERTY(ARG_ENUM | ENUM_VEHICLE_KIND, Vehicle, kind);
    FIELD_PROPERTY(ARG_INT, Vehicle, lapCount);
    PROPERTY_2(ARG_OBJECT | CLASS_TRIGGERED_EFFECT, GET_FIELD(Vehicle, spinEmitter),
        SET_FIELD(Vehicle, spinEmitter));
    PROPERTY_2(ARG_OBJECT | CLASS_TRIGGERED_EFFECT, GET_FIELD(Vehicle, trailEmitter),
        SET_FIELD(Vehicle, trailEmitter));
    PROPERTY_2(ARG_OBJECT | CLASS_EFFECT_SPAWNER, GET_FIELD(Vehicle, nitroEffect),
        SET_FIELD(Vehicle, nitroEffect));
    FIELD_PROPERTY(ARG_FLOAT, Vehicle, grip);
    FIELD_PROPERTY(ARG_INT, Vehicle, nitros);
    FIELD_PROPERTY(ARG_QUADRATIC, Vehicle, basePaces.hard.curve);
    FIELD_PROPERTY(ARG_PAIR, Vehicle, basePaces.hard.range);
    FIELD_PROPERTY(ARG_QUADRATIC, Vehicle, basePaces.easy.curve);
    FIELD_PROPERTY(ARG_PAIR, Vehicle, basePaces.easy.range);

    // CLASS_ZONE_SHAPE
    CALLABLE_PROPERTY(ARG_BOOL, IsPointInsideZoneShapeFromScript, 1);

    // CLASS_FLASHLIGHT_BEAM
    CALLABLE_PROPERTY(ARG_BOOL, IsPointInFlashlightBeamFromScript, 1);

    // CLASS_MURRAY
    CALLABLE_PROPERTY(ARG_BOOL, AddMurrayThreatFromScript, 1);
    PROPERTY_2(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, GET_FIELD(Murray, coverSpot),
        SET_FUNCTION(SetMurrayCoverSpot));
    PROPERTY_2(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, GET_FIELD(Murray, walkTarget), SET_FUNCTION(SetMurrayWalkTarget));

    // CLASS_POINT_GRAPH_OBJECT
    PROPERTY_1(ARG_VECTOR, GET_FUNCTION(PickRandomPointOnPointGraph));

    // CLASS_ROBO_FALCON
    FIELD_PROPERTY(ARG_FLOAT, RoboFalcon, ramp.ramp.maxSpeed);
    FIELD_PROPERTY(ARG_FLOAT, RoboFalcon, ramp.ramp.endSpeed);
    FIELD_PROPERTY(ARG_FLOAT, RoboFalcon, ramp.ramp.rampTime);
    FIELD_PROPERTY(ARG_FLOAT, RoboFalcon, ramp.maxAccel);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetRoboFalconPathFromScript, 2);

    // CLASS_TURRET_VAN
    PROPERTY_2(ARG_ENUM | ENUM_TURRET_VAN_MODE, GET_FIELD(TurretVan, turretMode), SET_FUNCTION(SetTurretVanMode));

    // CLASS_PLAYER_COMMAND_QUEUE
    CALL_PROPERTY(ResetPlayerCommandQueueFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, BindPlayerCommandQueueFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, UnbindPlayerCommandQueueFromScript, 0);
    CALL_PROPERTY(AddFindObjectCommandFromScript, 1);
    CALL_PROPERTY(AddPlaceCommandFromScript, 1);
    CALL_PROPERTY(AddLookAtNodeCommandFromScript, 1);
    CALL_PROPERTY(AddScriptEventCommandFromScript, 1);
    CALL_PROPERTY(AddForceCameraZoneCommandFromScript, 1);
    CALL_PROPERTY(AddWaitCommandFromScript, 2);
    CALL_PROPERTY(AddJumpCommandFromScript, 4);
    CALL_PROPERTY(AddWalkToNodeCommandFromScript, 3);
    CALL_PROPERTY(AddFollowClimbCurveCommandFromScript, 3);
    CALL_PROPERTY(AddMoveCommandFromScript, 3);
    CALL_PROPERTY(AddPlayAnimationCommandFromScript, 2);
    CALL_PROPERTY(AddClockScaleCommandFromScript, 1);
    FIELD_PROPERTY(ARG_BOOL, PlayerCommandQueue, takesPad);
    CALL_PROPERTY(AddWaitLeapEndCommandFromScript, 0);

    // CLASS_SCREEN_FLASH
    CALL_PROPERTY(StartScreenFlashFromScript, 0);
    FIELD_PROPERTY(ARG_COLOR, ScreenFlash, startColor);
    FIELD_PROPERTY(ARG_COLOR, ScreenFlash, holdColor);
    FIELD_PROPERTY(ARG_COLOR, ScreenFlash, endColor);
    FIELD_PROPERTY(ARG_FLOAT, ScreenFlash, fadeInTime);
    FIELD_PROPERTY(ARG_FLOAT, ScreenFlash, fadeOutTime);
    FIELD_PROPERTY(ARG_FLOAT, ScreenFlash, holdTime);
    FIELD_PROPERTY(ARG_ENUM | ENUM_SCREEN_FLASH_MODE, ScreenFlash, mode);

    // CLASS_CLOCKWERK_BOSS
    PROPERTY_2(ARG_OBJECT | CLASS_COLLIDER, GET_FIELD(ClockwerkBoss, weakPoint), SET_FIELD(ClockwerkBoss, weakPoint));
    PROPERTY_2(ARG_ENUM | ENUM_CLOCKWERK_BOSS_MODE, GET_FIELD(ClockwerkBoss, mode),
        SET_FUNCTION(SetClockwerkBossMode));
    PROPERTY_1(ARG_BOOL, SET_FUNCTION(SetClockwerkBossLookEnabled));
    CALLABLE_PROPERTY(ARG_FUNCTION, PlayClockwerkBossHitAnimationFromScript, 0);
    CALLABLE_PROPERTY(ARG_FUNCTION, SetClockwerkBossHitAnimationFromScript, 1);

    // CLASS_JETPACK
    FIELD_PROPERTY(ARG_FLOAT, Jetpack, steerX);
    FIELD_PROPERTY(ARG_FLOAT, Jetpack, steerY);
    CALLABLE_PROPERTY(ARG_FUNCTION, PlaceJetpackAtAnchorFromScript, 0);

    // CLASS_CLOCKWERK_HEAD
    FIELD_PROPERTY(ARG_INT, ClockwerkHead, hitsLeft);
    PROPERTY_3(ARG_ENUM | ENUM_CLOCKWERK_HEAD_STATE, GET_FIELD(ClockwerkHead, state),
        SET_FUNCTION(SetClockwerkHeadState), LOAD_FIELD(ClockwerkHead, state));

    // CLASS_MZ_RUBY_BOSS
    PROPERTY_3(ARG_INT, GET_FIELD(MzRubyBoss, tempo), SET_FUNCTION(SetMzRubyBossTempo),
        LOAD_FUNCTION(SetMzRubyBossTempo));
    PROPERTY_3(ARG_INT, GET_FIELD(MzRubyBoss, responseDelayBeats), SET_FUNCTION(SetMzRubyBossResponseDelay),
        LOAD_FUNCTION(SetMzRubyBossResponseDelay));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetMzRubyBossPendingTimelineFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, EndMzRubyBossTimelineFromScript, 0);
    PROPERTY_1(ARG_OBJECT | CLASS_STATE_WALKER_METHODS, GET_FIELD(MzRubyBoss, walker));
    PROPERTY_2(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, GET_FIELD(MzRubyBoss, standPoint),
        SET_FIELD(MzRubyBoss, standPoint));
    CALLABLE_PROPERTY(ARG_FUNCTION, AddMzRubyBossSyncedPlayerFromScript, 2);
    CALLABLE_PROPERTY(ARG_FUNCTION, RemoveMzRubyBossSyncedPlayerFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, SkipMzRubyBossFirstRoundFromScript, 0);

    // CLASS_MZ_RUBY_DODGE_COLLIDER
    PROPERTY_2(ARG_OBJECT | CLASS_TRANSFORM_OBJECT, GET_FIELD(MzRubyDodgeCollider, frameAnchor),
        SET_FIELD(MzRubyDodgeCollider, frameAnchor));
    PROPERTY_2(ARG_OBJECT | CLASS_PLAYER_COMMAND_QUEUE, GET_FIELD(MzRubyDodgeCollider, commandQueue),
        SET_FIELD(MzRubyDodgeCollider, commandQueue));

    // CLASS_MZ_RUBY_TIMELINE
    CALL_PROPERTY(AppendMzRubyTimelineNoteFromScript, 3);
    CALL_PROPERTY(AppendMzRubyTimelineScriptEventFromScript, 3);
    CALL_PROPERTY(AppendMzRubyTimelineResponseStartFromScript, 2);
    CALL_PROPERTY(AppendMzRubyTimelineResponseEndFromScript, 2);
    CALL_PROPERTY(AppendMzRubyTimelineCallStartFromScript, 2);
    CALL_PROPERTY(AppendMzRubyTimelineCallEndFromScript, 2);

    // CLASS_PANDA_KING_BOSS
    PROPERTY_2(ARG_INT, GET_FIELD(PandaKingBoss, hitCount), SET_FIELD(PandaKingBoss, hitCount));
    CALLABLE_PROPERTY(ARG_FUNCTION, SetPandaKingBossHitAnimationsFromScript, 3);
    PROPERTY_2(ARG_BOOL, GET_FIELD(PandaKingBoss, seesTarget), SET_FIELD(PandaKingBoss, seesTarget));

    // CLASS_HACKING_AVATAR
    PROPERTY_2(ARG_ENUM | ENUM_HACKING_AVATAR_STATE, GET_FIELD(HackingAvatar, state),
        SET_FUNCTION(SetHackingAvatarState));
    CALLABLE_PROPERTY(ARG_FUNCTION, KnockBackHackingAvatarFromScript, 1);
    FIELD_PROPERTY(ARG_INT, HackingAvatar, codesCollected);
    FIELD_PROPERTY(ARG_INT, HackingAvatar, hitsLeft);
    CALLABLE_PROPERTY(ARG_FUNCTION, AddHackingAvatarPlacePointFromScript, 1);
    CALLABLE_PROPERTY(ARG_FUNCTION, PlaceHackingAvatarItemFromScript, 1);

    // CLASS_DECOY
    PROPERTY_2(ARG_INT, GET_FIELD(Decoy, hitsLeft), SET_FIELD(Decoy, hitsLeft));
    PROPERTY_2(ARG_OBJECT | CLASS_TRIGGERED_EFFECT, GET_FIELD(Decoy, spentEffect), SET_FIELD(Decoy, spentEffect));
    CALLABLE_PROPERTY(ARG_FUNCTION, TakeDecoyHitFromScript, 2);
}
