// SPDX-License-Identifier: CC0-1.0
// The descriptors of the properties that scripts read and write and level files load
// (g_objectPropertyDescriptors, by ObjectProperty) and the lists of them each class has.
#ifndef PROPERTY_DESCRIPTOR_H
#define PROPERTY_DESCRIPTOR_H

#include "common.h"

struct ScriptValue;
struct BaseObjectDescriptor;    // base_object.h

// Returns the object that holds a property's field; forWrite is set when the caller will change it.
typedef void* (*PropertyTargetFn)(void* obj, s32 forWrite);
#define PROPERTY_TARGET_READ 0
#define PROPERTY_TARGET_WRITE 1

// A property's setter, a function or a method slot, called as the type of its value wants: stores the value in
// the object, or in the target its PropertyTargetFn returns.
typedef void (*PropertySetterFn)(void* obj, s32 value);
typedef void (*PropertyFloatSetterFn)(void* obj, f32 value);
typedef void (*PropertyPayloadSetterFn)(void* obj, void* payload);  // of the kinds with a payload, and of ARG_OBJECT

// The kind of a property's value (PropertyDescriptor::type) and of a script function's argument
// (StoreScriptArguments).
enum ScriptArgKind {
    ARG_BOOL = 0,
    ARG_FLOAT = 1,
    ARG_VECTOR = 2,         // a Vec4, three floats in a level file
    ARG_VECTOR4 = 3,        // four floats, loaded only
    ARG_MATRIX = 4,         // a Mat3; in a level file three floats, the rotation's axis times its angle
    ARG_INT = 5,
    ARG_ID = 6,             // an object's or event's id, or another key
    ARG_CLASS_KIND = 7,     // a ClassId
    ARG_RESERVED_8 = 8,     // the reserved kinds: ints that no property has
    ARG_QUADRATIC = 9,      // the three coefficients of a quadratic curve, 16 bytes
    ARG_PAIR = 10,          // two floats, mostly a range
    ARG_TRIPLE = 11,        // three floats
    ARG_RAMP_PROFILE = 12,  // a RampProfile, loaded only
    ARG_COLOR = 13,         // an Rgba, loaded only
    ARG_SOUND_ID = 14,
    ARG_LEVEL = 15,         // a level's id
    ARG_RESERVED_16 = 16,
    ARG_RESERVED_17 = 17,
    ARG_FUNCTION = 18,      // a script function that returns nothing
    ARG_RESERVED_19 = 19,
    ARG_PROPERTY_ID = 20,   // a custom property's id
    ARG_ENUM = 0x1000,      // a value or flags of an enumeration, which the low bits name (ScriptEnumKind)
    ARG_OBJECT = 0x2000,    // a pointer to an object of the class in the low bits, a ClassId
    ARG_LIST = -0x7FFFFFFF - 1 // the sign bit: a list of values of the kind in the other bits
};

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

// The bits of a ScriptArgKind that tell the plain kinds, ARG_ENUM and ARG_OBJECT apart, without ARG_LIST.
#define ARG_KIND_FAMILY(kind) (((kind) & ~ARG_LIST) >> 12)

// PropertyDescriptor::flags: how scripts read the property (GET), how they write it (SET), how a
// level file's record loads it (LOAD), and where its field is. Without FIELD or FUNCTION the access
// goes through the method at an offset in the object's class descriptor.
enum PropertyFlag {
    PROP_CALLABLE = 0x1,        // reading returns a function the script can call: method on the object
    PROP_GET_FIELD = 0x2,       // getter is the field's offset
    PROP_GET_FUNCTION = 0x4,    // getter is a function
    PROP_SET_FIELD = 0x10,      // putter is the field's offset
    PROP_SET_FUNCTION = 0x20,   // putter is a function
    PROP_SET_METHOD = 0x40,     // putter is a method slot's offset
    PROP_LOAD_FIELD = 0x80,     // loader is the field's offset
    PROP_LOAD_FUNCTION = 0x100, // loader is a function
    PROP_LOAD_CALL = 0x400,     // the record holds argCount values, given to loadCall as script values
    PROP_CLASS_DEFAULT = 0x800, // a new object starts with value (ApplyObjectClassDefaults)
    PROP_IN_TARGET = 0x1000     // the field is in the object that target returns
};

struct PropertyDescriptor {
    s32 type;                   // ScriptArgKind
    u32 flags;                  // PropertyFlag bits, which say what the words below hold
    union {
        u8 value[4];            // the class default, as a level file's record holds it
        s32 intValue;
        f32 floatValue;
    };
    union {
        ScriptValue (*loadCall)(void* obj, s32 n, ScriptValue* args);
        sptr getter;
    };
    sptr method;
    union {
        s32 argCount;           // the arguments of method or loadCall
        sptr putter;
    };
    sptr loader;
    PropertyTargetFn target;
};

typedef char check_PropertyDescriptor[sizeof(PropertyDescriptor) == 0x20 ? 1 : -1];

// Returns the method at an offset in an object's class descriptor. PropertyDescriptor holds such offsets.
inline void* GetClassMethod(const BaseObjectDescriptor* desc, sptr offset)
{
    return *(void**)((u8*)desc + offset);
}

// Returns the object that holds a property of obj: the one its descriptor finds, or obj itself.
inline void* GetPropertyTarget(void* obj, const PropertyDescriptor* desc, s32 forWrite)
{
    return (desc->flags & PROP_IN_TARGET) ? desc->target(obj, forWrite) : obj;
}

// Returns a property's field in the object that holds it. offset is the descriptor's getter, putter or loader, read
// once that object is found.
inline void* GetPropertyField(void* obj, const PropertyDescriptor* desc, const sptr& offset, s32 forWrite)
{
    if (desc->flags & PROP_IN_TARGET) {
        return (char*)desc->target(obj, forWrite) + offset;
    }
    return (char*)obj + offset;
}

// Property ids from this one up are not in the registry: they are the custom properties that scripts
// give an object (BaseObject::customProperties).
#define PROPERTY_CUSTOM_ID_FIRST 0x495

// One property in a class's list: the id is the key a script passes (GetObjectProperty,
// UpdateObjectProperty), below PROPERTY_CUSTOM_ID_FIRST; ids from there up are the custom properties
// scripts give an object. An id is a property's name: classes that are not related can each have a
// property of the same id. A level file names a descriptor by its index (an ObjectProperty) instead.
struct PropertyEntry {
    s32 id;
    PropertyDescriptor* prop;       // in g_objectPropertyDescriptors
};

// A class's properties, its parents' among them, sorted by id (FindPropertyDescriptor).
struct PropertyList {
    s32 count;
    const PropertyEntry* entries;
};

// One property list per class id (class_id.h), CLASS_STATE_WALKER_METHODS the last.
#define PROPERTY_LIST_COUNT 148
#define SCRIPT_EVENT_ARG_KIND_COUNT 50

struct PropertyRegistry {
    PropertyList lists[PROPERTY_LIST_COUNT];    // by class id
    s32 reserved;
    const PropertyList* allLists;               // unused
    // Each script event's argument kinds (ScriptArgKind), the object that raises it first;
    // g_scriptEventArgKindOffsets says where each event's start.
    s32 eventArgKinds[SCRIPT_EVENT_ARG_KIND_COUNT];
};

#endif
