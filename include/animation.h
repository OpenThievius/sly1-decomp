// SPDX-License-Identifier: CC0-1.0
// Animations (CLASS_ANIMATION) and the blends of them the game makes (CLASS_BLEND_ANIMATION): tracks that
// move objects by curves (anim_curve.h), and events run on the way. An animation player (AnimationPlayer,
// pose_source.h) plays one, giving each object a pose source for its track.
#ifndef ANIMATION_H
#define ANIMATION_H

#include "base_object.h"
#include "anim_curve.h"
#include "quadratic_curve.h"
#include "value_range.h"

struct BufferedStream;
struct FadeRequest;     // screen_fade.h
struct DiscFileKey;       // disc_file_key.h

// The level data gives times in ticks.
#define ANIMATION_SECONDS_PER_TICK (1.0f / 60.0f)

// The curves of one object's pose; null for a part the track leaves alone.
struct AnimationTrack {
    s32 targetId;
    PositionCurve* pos;
    RotationCurve* rot;
    ScaleCurve* scale;
    ScalarCurve* chainTwist;    // the twist of the object's two-segment chain (LinkRecord::chainTwist)
    s32 morphCount;
    ScalarCurve** morphs;       // the weight of each morph channel of its model
};

// The flags of a track in the level data: the curves that follow, in this order.
enum AnimationTrackStreamFlag {
    TRACK_STREAM_POSITION = 0x01,
    TRACK_STREAM_ROTATION = 0x02,
    TRACK_STREAM_SCALE = 0x04,
    TRACK_STREAM_CHAIN_TWIST = 0x08,
    TRACK_STREAM_MORPHS = 0x10,
    TRACK_STREAM_ROOT_MOTION = 0x20,    // Animation::rootMotionTrack
};

// ---------------------------------------------------------------------------------------------
// The events. Their arguments that do not fit in the two words of an AnimEvent are in a record of their own.

// ANIM_EVENT_DRIVE_POSITION and ANIM_EVENT_DRIVE_ROTATION: the player slows down as this object falls behind
// its track, from nearDistance on, the most at farDistance.
struct EventDrive {
    s32 objectId;
    f32 nearDistance;
    f32 farDistance;
};

// ANIM_EVENT_PLAY_SOUND: sounds to play one of, never the same twice running unless it is the only one.
#define SOUND_CHOICE_ID_CAPACITY 6
struct SoundChoice {
    s16 count;
    s16 ids[SOUND_CHOICE_ID_CAPACITY];
    s16 lastIndex;
    s16 targetId;           // the object it comes from, -1 for the player's
    s32 nearRange;
    s32 farRange;
    f32 pitch;
    f32 dopplerScale;
    f32 baseVolume;
};

// ANIM_EVENT_START_ANIMATION.
struct EventAnimationStart {
    s32 animationId;
    s32 objectId;           // to play it on, or none
    f32 startTime;
    f32 speed;
};

// ANIM_EVENT_SEND_SPAWN_MESSAGE: has an effect spawner spawn at a target, or for none at its parent or itself.
struct EventSpawnMessage {
    s32 spawnerId;
    s32 targetId;
    s32 linkedObjectId;     // the message's linkedObject
    f32 scale;
};

// What an event does (RunAnimationEvent), and its arguments. "The object" is named by an id in firstArg. When
// the player runs backward the two kinds of a pair swap for showing an object, camera controllers, the pad
// select, SELF_DRIVEN and SCRIPTED, and not for the other pairs.
enum AnimEventKind {
    ANIM_EVENT_PLAY_SOUND = 0,              // firstArg: a SoundChoice
    ANIM_EVENT_STOP_SOUND = 1,              // stops the player's looping sound
    ANIM_EVENT_RESTORE_MUSIC = 2,
    ANIM_EVENT_SILENCE_MUSIC = 3,
    ANIM_EVENT_SET_TIME_AND_SPEED = 4,      // firstArg: the player's new time, secondArg: its speed
    ANIM_EVENT_SET_SPEED = 5,
    ANIM_EVENT_TRIGGER_STEP_SEQUENCE = 6,
    ANIM_EVENT_SET_TIME_AND_SPEED_ALT = 7,  // the same as ANIM_EVENT_SET_TIME_AND_SPEED
    ANIM_EVENT_STOP_PLAYER = 8,
    ANIM_EVENT_SHOW_OBJECT = 9,             // secondArg: the seconds to fade in, 0 for at once
    ANIM_EVENT_HIDE_OBJECT = 10,
    ANIM_EVENT_HOLD_AT_TIME = 11,           // stops the player at the event
    ANIM_EVENT_PUSH_CAMERA_CONTROLLER = 12, // the object: a camera shot
    ANIM_EVENT_REMOVE_CAMERA_CONTROLLER = 13,
    ANIM_EVENT_PAD_SELECT_ON = 14,          // SetAnimationPlayerPadSelect
    ANIM_EVENT_PAD_SELECT_OFF = 15,
    ANIM_EVENT_SET_COLLIDER_ANCHORS = 16,   // secondArg: the linear and the angular one's mode, -1 to keep it
    ANIM_EVENT_SELF_DRIVEN_ON = 17,         // the object steers after its track itself (POSE_SOURCE_MODE_SELF_DRIVEN)
    ANIM_EVENT_SELF_DRIVEN_OFF = 18,
    ANIM_EVENT_SCRIPTED_ON = 19,            // takes Sly out of the player's hands; secondArg: set to pose the objects now
    ANIM_EVENT_SCRIPTED_OFF = 20,
    ANIM_EVENT_DRIVE_POSITION = 21,         // firstArg: an EventDrive
    ANIM_EVENT_UNDRIVE_POSITION = 22,
    ANIM_EVENT_DRIVE_ROTATION = 23,         // firstArg: an EventDrive
    ANIM_EVENT_UNDRIVE_ROTATION = 24,
    ANIM_EVENT_SCREEN_FADE = 25,            // secondArg: a FadeRequest, to load a level
    ANIM_EVENT_FADE_SKIP = 26,              // the fade for a player who skips the scene
    ANIM_EVENT_LEVEL_EXIT = 27,
    ANIM_EVENT_START_ANIMATION = 28,        // firstArg: an EventAnimationStart
    ANIM_EVENT_SCALE_ON = 29,               // whether the object's track gives its scale
    ANIM_EVENT_SCALE_OFF = 30,
    ANIM_EVENT_MORPHS_ON = 31,              // and its morph channel weights
    ANIM_EVENT_MORPHS_OFF = 32,
    ANIM_EVENT_START_TIMER = 33,
    ANIM_EVENT_STOP_TIMER = 34,
    ANIM_EVENT_APPLY_TRACK_POSITION = 35,   // puts the object at its track's position at once
    ANIM_EVENT_APPLY_TRACK_ROTATION = 36,
    ANIM_EVENT_VIBRATION = 37,              // shakes the controller
    ANIM_EVENT_NOTIFY_OBJECT = 38,          // OBJECT_NOTIFY_ANIMATION_MESSAGE; secondArg: its value
    ANIM_EVENT_MARKER = 39,                 // firstArg: its key; OBJECT_NOTIFY_ANIMATION_MARKER to the player's object
                                            // and listeners
    ANIM_EVENT_SCRIPT_EVENT = 40,           // SCRIPT_EVENT_ANIMATION_SCRIPT
    ANIM_EVENT_OBJECT_CALLBACK = 41,        // OBJECT_NOTIFY_ANIMATION_OBJECT to the player's object and listeners
    ANIM_EVENT_WAIT_FOR_VOICE = 42,         // holds the player here until the voice line asked for has started
    ANIM_EVENT_STOP_VOICE = 43,
    ANIM_EVENT_START_VOICE = 44,            // firstArg: a DiscFileKey
    ANIM_EVENT_SELECT_MORPH_PRESET = 45,    // secondArg: the preset's key
    ANIM_EVENT_CREATE_STATE_WALKER = 46,    // firstArg: the ids of a state graph and an object; secondArg: the state
    ANIM_EVENT_DESTROY_STATE_WALKER = 47,   // firstArg: the graph's id, secondArg: the object's
    ANIM_EVENT_SEND_SPAWN_MESSAGE = 48,     // firstArg: an EventSpawnMessage
    ANIM_EVENT_SHOW_LETTERBOX = 49,
    ANIM_EVENT_HIDE_LETTERBOX = 50,
    ANIM_EVENT_QUEUE_MOVIE = 51,            // firstArg: a DiscFileKey
    ANIM_EVENT_SHOW_CREDITS = 52,           // the opening credits
    ANIM_EVENT_HIDE_CREDITS = 53,
    ANIM_EVENT_POST_CREDIT_LINE = 54,
    ANIM_EVENT_ENTER_MEMORY_CARD_CHECK = 55, // puts the element stack in its memory card state
    ANIM_EVENT_ENTER_TITLE = 56,            // and in its title state
    ANIM_EVENT_SET_WORLD_BRIGHTNESS = 57,
    ANIM_EVENT_SET_WORLD_BRIGHTNESS_TARGET = 58,
    ANIM_EVENT_BIND_PLAYER_COMMANDS = 59,   // the object: a queue of commands for Sly
};

struct AnimEvent {
    union {
        f32 f;                      // seconds; always 0 for the start and end events
        s32 i;
    } time;
    s32 kind;                       // AnimEventKind
    union {
        s32 i;
        f32 f;
        SoundChoice* sound;
        EventDrive* drive;
        EventAnimationStart* animation;
        EventSpawnMessage* spawn;
        DiscFileKey* fileKey;       // or null
        struct {
            s16 lo;
            s16 hi;
        } h;
    } firstArg;
    union {
        s32 i;
        f32 f;
        FadeRequest* fade;
        char* caption;              // the line; in the European version i, the id of its text
        struct {
            s16 lo;
            s16 hi;
        } h;
    } secondArg;
};

// ---------------------------------------------------------------------------------------------
// The animations.

// What a player does at either end of its animation.
enum AnimationEndMode {
    ANIM_END_HOLD = 0,      // stays there
    ANIM_END_LOOP = 1,
    ANIM_END_PING_PONG = 2, // turns back
};

// What the time given to SeekAnimationPlayer is counted from.
enum AnimationSeekMode {
    ANIM_SEEK_ABSOLUTE = 0,
    ANIM_SEEK_RELATIVE = 1,             // the player's time
    ANIM_SEEK_FROM_END = 2,
    ANIM_SEEK_FROM_END_WITH_EVENTS = 3, // the same, running the events passed (RunSeekAnimationEvents)
};

struct Animation : BaseObject {
    f32 length;             // seconds
    s32 trackCount;
    AnimationTrack* tracks;
    s32 subjectId;          // the object it is played on, -1 for none; when another object plays it, that one
                            // takes the subject's track
    s32 endMode;            // AnimationEndMode
    s32 autoStart;          // played as soon as the level starts
    s32 padSelect;          // its players take the world's pad select flag (SetAnimationPlayerPadSelect)
    s32 frameStepClock;     // its players run on the frame-step clock, not the game clock
    s32 startEventCount;
    AnimEvent* startEvents;
    s32 timedEventCount;
    AnimEvent* timedEvents; // in order of time
    s32 endEventCount;
    AnimEvent* endEvents;
    ObjectList players;     // the players playing it (AnimationPlayer::animNext)
    s32 sortKey;            // PoseSource::key of its tracks' pose sources: the highest one's pose is taken
    f32 speedScale;
    QuadraticCurve assistSpeedCurve; // the speed for the level's assist level, given to players who keep failing
    u8 assistReserved[4];
    ValueRange assistSpeedLimits; // the bounds of what the curve gives
    f32 assistSpeed;        // what it gave when the level started; a player's speed is multiplied by it too
    AnimationTrack* rootMotionTrack; // the subject's own track, kept after the counted ones. Its position is
                            // not given to the subject, which moves itself by it (MakeRootMotionTrack); null
                            // when the subject is moved like the other objects
    s32 searchRootCount;
    s32* searchRootIds;     // the objects under which the tracks' targets are looked for
    u8 reserved[8];
};

// A blend of animations (BuildCombinedBlendAnimation).
struct BlendAnimation : Animation {
    s32 itemStride;
    s32 itemCount;
    u8* items;              // a copy of the owner's items, itemStride bytes apart, each a BlendEntry first
    s32 sequenceCount;
    BlendSequence* sequences;
    u8 reserved[12];
};

typedef char check_AnimEvent[sizeof(AnimEvent) == 0x10 ? 1 : -1];
typedef char check_Animation[sizeof(Animation) == 0xB0 ? 1 : -1];
typedef char check_BlendAnimation[sizeof(BlendAnimation) == 0xD0 ? 1 : -1];
typedef char check_AnimationTrack[sizeof(AnimationTrack) == 0x1C ? 1 : -1];

#endif
