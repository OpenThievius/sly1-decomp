// SPDX-License-Identifier: CC0-1.0
// CLASS_ANIMATION (descriptor g_animationClass, 0xB0 bytes), an animation, and
// CLASS_BLEND_ANIMATION (0xD0) under it.
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef ANIMATION_H
#define ANIMATION_H

#include "base_object.h"
#include "anim_curve.h"
#include "quadratic_curve.h"

struct BufferedStream;  // the level stream an animation is read from (ReadStreamS16 and friends)
struct FadeRequest;     // screen_fade.h
struct KeyRecord;       // key_record.h

// A track (28 bytes, LoadAnimation): the id of the object it poses and one curve for each part of
// that object's local pose (in its parent's frame) the flags select: position 0x1, rotation 0x2
// (Euler angles), scale 0x4, the chain twist 0x8 and the morph channel weights 0x10. A player
// binds each track to its object through a pose source (GetTrackPosition and the functions after
// it). Each curve is made by its kind (CreatePositionCurve and the others, anim_curve.h) and reads
// itself from the stream (its read slot).
struct AnimationTrack {
    s32 target;             // the id of the object it poses
    PositionCurve* pos;
    RotationCurve* rot;
    ScaleCurve* scale;
    ScalarCurve* chainTwist; // the twist of the object's two-segment chain (LinkRecord::angle, only
                            // with LINK_TWO_SEGMENT_CHAIN): SolveTwoBoneChain turns the bent chain by
                            // it about the line from its upper joint to the target (the bend itself
                            // comes from the segment lengths). GetTrackValue gives it,
                            // ApplyPoseSourceRotation moves the link toward it with the rotation, and
                            // a blend mixes it as an angle (EvaluateAngleBlendCurve)
    s32 morphCount;
    ScalarCurve** morph;    // one scalar curve per morph channel, or 0 (PlacedObjectModel::currentValues)
};

// The payloads ReadAnimationEvents reads into front memory for the kinds whose arguments do not fit
// a word (AnimEvent::firstArg), and RunAnimationEvent reads.

// The 0xC-byte payload of kinds 21 and 23: the owner id of the attachment the event drives, then
// the distance range over which the player slows down as the driven object strays from its track
// (GetRangeFalloffScale).
struct EventAttachmentDrive { s32 owner; f32 minimum; f32 maximum; };

// The 0x28-byte record of a kind 0 event (a sound): up to six sound ids, one picked at random
// each time other than the last (RunAnimationEvent), the object it plays on, and its ranges.
#define SOUND_CHOICE_ID_CAPACITY 6
struct SoundChoice {
    s16 count;
    s16 ids[SOUND_CHOICE_ID_CAPACITY];
    s16 cur;
    s16 target;
    s32 nearRange;
    s32 farRange;
    f32 pitch;
    f32 startParam;
    f32 baseVolume;
};

// The 0x10-byte payload of kinds 28 and 48: two object ids, then for kind 28 the start time and
// speed of the animation it starts, for kind 48 a linked object's id and the request's scale.
struct EventObjectPair {
    s32 animationId;
    s32 targetId;
    union {
        f32 startTime;      // kind 28
        s32 linkedId;       // kind 48
    };
    f32 speed;
};

// An event of an animation's three lists (ReadAnimationEvents reads them): its time, its kind, and two
// words whose meaning the kind gives (RunAnimationEvent runs it). A payload too large for a word is
// read into front memory and the word points to it, its type chosen by the kind.
struct AnimEvent {
    union {
        f32 f;              // the time, in seconds
        s32 i;
    } time;
    s32 kind;
    union {
        s32 i;
        f32 f;
        SoundChoice* sound;         // ANIM_EVENT_PLAY_SOUND
        EventAttachmentDrive* drive; // ANIM_EVENT_DRIVE_POSITION, ANIM_EVENT_DRIVE_ROTATION
        EventObjectPair* pair;      // ANIM_EVENT_START_ANIMATION, ANIM_EVENT_SEND_REQUEST
        KeyRecord* keyRecord;       // ANIM_EVENT_START_VOICE, ANIM_EVENT_QUEUE_MOVIE (ReadOptionalKeyRecord; 0 for none)
        struct {
            s16 lo;
            s16 hi;
        } h;
    } firstArg;
    union {
        s32 i;
        f32 f;
        FadeRequest* fade;          // ANIM_EVENT_SCREEN_FADE, ANIM_EVENT_FADE_SKIP
        char* caption;              // ANIM_EVENT_POST_CAPTION: the text PostItemColumnEntry posts: in US the string
                                    // (ReadStreamString), in PAL the text id read into i, which PostItemColumnEntry
                                    // looks up (GetTextTableEntry)
        struct {
            s16 lo;
            s16 hi;
        } h;
    } secondArg;
};

// The stream gives times as counts of 1/60 s ticks.
#define ANIMATION_SECONDS_PER_TICK (1.0f / 60.0f)

// The bits of a track's flag byte in the stream (LoadAnimation): which curves follow, and the
// track that goes last.
enum AnimationTrackStreamFlag {
    TRACK_STREAM_POSITION = 0x01,
    TRACK_STREAM_ROTATION = 0x02,
    TRACK_STREAM_SCALE = 0x04,
    TRACK_STREAM_CHAIN_TWIST = 0x08,
    TRACK_STREAM_MORPHS = 0x10,
    TRACK_STREAM_MOVE_TO_END = 0x20,
};

// AnimEvent::kind: what RunAnimationEvent does with the event (its comment gives each in full).
// The paired on/off kinds swap when a player runs backwards over a timed event.
enum AnimEventKind {
    ANIM_EVENT_PLAY_SOUND = 0,              // firstArg: a SoundChoice
    ANIM_EVENT_STOP_SOUND = 1,
    ANIM_EVENT_RESTORE_MUSIC = 2,
    ANIM_EVENT_SILENCE_MUSIC = 3,
    ANIM_EVENT_SET_TIME_AND_SPEED = 4,      // firstArg: time, secondArg: speed
    ANIM_EVENT_SET_SPEED = 5,
    ANIM_EVENT_TRIGGER_STEP_SEQUENCE = 6,
    ANIM_EVENT_SET_TIME_AND_SPEED_2 = 7,    // as 4
    ANIM_EVENT_STOP_PLAYER = 8,
    ANIM_EVENT_SHOW_OBJECT = 9,             // secondArg: a fade time, or 0
    ANIM_EVENT_HIDE_OBJECT = 10,
    ANIM_EVENT_HOLD_AT_TIME = 11,
    ANIM_EVENT_PUSH_CAMERA_CONTROLLER = 12,
    ANIM_EVENT_REMOVE_CAMERA_CONTROLLER = 13,
    ANIM_EVENT_PAD_SELECT_ON = 14,
    ANIM_EVENT_PAD_SELECT_OFF = 15,
    ANIM_EVENT_SET_COLLIDER_ANCHORS = 16,
    ANIM_EVENT_FREEZE_ATTACHMENT = 17,      // mode 5
    ANIM_EVENT_RELEASE_ATTACHMENT = 18,
    ANIM_EVENT_SCRIPTED_ON = 19,            // the player's state 11
    ANIM_EVENT_SCRIPTED_OFF = 20,
    ANIM_EVENT_DRIVE_POSITION = 21,         // firstArg: an EventAttachmentDrive
    ANIM_EVENT_UNDRIVE_POSITION = 22,
    ANIM_EVENT_DRIVE_ROTATION = 23,         // firstArg: an EventAttachmentDrive
    ANIM_EVENT_UNDRIVE_ROTATION = 24,
    ANIM_EVENT_SCREEN_FADE = 25,            // secondArg: a FadeRequest
    ANIM_EVENT_FADE_SKIP = 26,
    ANIM_EVENT_LEVEL_EXIT = 27,
    ANIM_EVENT_START_ANIMATION = 28,        // firstArg: an EventObjectPair
    ANIM_EVENT_SCALE_ON = 29,
    ANIM_EVENT_SCALE_OFF = 30,
    ANIM_EVENT_MORPHS_ON = 31,
    ANIM_EVENT_MORPHS_OFF = 32,
    ANIM_EVENT_START_TIMER = 33,
    ANIM_EVENT_STOP_TIMER = 34,
    ANIM_EVENT_APPLY_TRACK_POSITION = 35,
    ANIM_EVENT_APPLY_TRACK_ROTATION = 36,
    ANIM_EVENT_PAD_RECORD_PATTERN = 37,
    ANIM_EVENT_NOTIFY_OBJECT = 38,          // notification 0x12
    ANIM_EVENT_MARKER = 39,                 // firstArg: a key; callbacks 0x13
    ANIM_EVENT_SCRIPT_EVENT = 40,           // script event 0xA
    ANIM_EVENT_OBJECT_CALLBACK = 41,        // firstArg: an object id; callbacks 0x15
    ANIM_EVENT_WAIT_FOR_VOICE = 42,
    ANIM_EVENT_STOP_VOICE = 43,
    ANIM_EVENT_START_VOICE = 44,            // firstArg: a key record read from the stream, its voice line (StartStreamVoice)
    ANIM_EVENT_SELECT_VALUE_ENTRY = 45,
    ANIM_EVENT_CREATE_STATE_WALKER = 46,
    ANIM_EVENT_DESTROY_STATE_WALKER = 47,
    ANIM_EVENT_SEND_REQUEST = 48,           // firstArg: an EventObjectPair
    ANIM_EVENT_SHOW_LETTERBOX = 49,         // ShowLetterbox
    ANIM_EVENT_HIDE_LETTERBOX = 50,         // HideLetterbox
    ANIM_EVENT_QUEUE_MOVIE = 51,            // firstArg: a block read from the stream
    ANIM_EVENT_RESIZE_CAPTIONS = 52,
    ANIM_EVENT_CLEAR_CAPTIONS = 53,
    ANIM_EVENT_POST_CAPTION = 54,
    ANIM_EVENT_ENTER_MEMORY_CARD_CHECK = 55, // the element stack into its memory card state (the front end's level, at boot)
    ANIM_EVENT_ENTER_TITLE = 56,            // the element stack into its title state, resuming to it
    ANIM_EVENT_SET_WORLD_BRIGHTNESS = 57,        // the value and its target
    ANIM_EVENT_SET_WORLD_BRIGHTNESS_TARGET = 58,
    ANIM_EVENT_BIND_PLAYER_COMMANDS = 59,
};

// An animation's end mode (Animation::endMode): what a player does past either end.
enum AnimationEndMode {
    ANIM_END_HOLD = 0,      // stop at the end
    ANIM_END_LOOP = 1,      // wrap around
    ANIM_END_PING_PONG = 2, // bounce back, reversing the speed
};

// SeekAnimationPlayer's modes: what the time is measured from.
enum AnimationSeekMode {
    ANIM_SEEK_ABSOLUTE = 0,           // the time itself
    ANIM_SEEK_RELATIVE = 1,           // from the current time
    ANIM_SEEK_FROM_END = 2,           // from the animation's length
    ANIM_SEEK_FROM_END_WITH_EVENTS = 3, // the same, running the seek events passed
};

// 0x83: an animation. LoadAnimation reads it: the id of its subject, the length in seconds, the
// target ids, the tracks and the three event lists (startCount .. endList), then its
// properties (object_host_functions.cpp's descriptors 178 to 189 set the fields from endMode on).
struct Animation : BaseObject {
    f32 length;             // seconds (the stream's 1/60 s count times 1/60)
    s32 trackCount;         // the tracks the players bind (movedTrack, when set, follows them)
    AnimationTrack* tracks;
    s32 subjectId;          // the id of the object it is played on, or -1: an auto-started player is
                            // made for the object of that id (StartLinkedObjectAnimation), a state graph's
                            // first walker too (CreateInitialStateWalker), and an object starting it binds
                            // the tracks with that target id to itself (StartAnimationFromContext)
    s32 endMode;            // ANIM_END_HOLD, ANIM_END_LOOP or ANIM_END_PING_PONG (ApplyAnimationLoopMode)
    s32 autoStart;          // set, its start (StartAnimation) queues StartLinkedObjectAnimation, which
                            // plays it from 0 at speed 1
    s32 padSelect;          // its players take the world's pad-select flag (SetAnimationPlayerPadSelect)
    s32 frameStepClock;     // set, its players run on the frame-step clock (World::listedAnimationPlayers,
                            // UpdateWorldStepClock), as PlacedObject::frameStepClock; else on the game clock
    s32 startCount;         // the list that runs when it starts
    AnimEvent* startList;
    s32 timedCount;         // the timed list
    AnimEvent* timedList;
    s32 endCount;           // the list that runs when it ends
    AnimEvent* endList;
    ObjectList players;     // the list of its animation players, linked at AnimationPlayer::animNext (InitAnimation sets the offset; CreateAnimationPlayer appends, StopAnimationPlayer removes, FindAnimationPlayerByScope walks it)
    s32 key;                // the sort key a player's track attachments are given (CreateAnimationPlayer):
                            // a higher key comes first in the owner's attachments, so its pose wins;
                            // StartAimBlendGrid makes its blend's 0 one 1
    f32 speedScale;         // 1 by default; handed to each player as its speed scale
    QuadraticCurve assistSpeedCurve; // the players' speed factor as a quadratic in the level's assist
                            // level (c[0] + a (c[1] + a c[2]); 1, 0, 0 by default), StartAnimation evaluates it
    u8 assistReserved[4];
    f32 assistSpeedMin;     // the factor is clamped to these (0 and 1 by default)
    f32 assistSpeedMax;
    f32 assistSpeed;        // the factor StartAnimation worked out; every player's speed is its own
                            // times speedScale times this (SetAnimationPlayerSpeed, SampleAnimationFrameChain)
    AnimationTrack* movedTrack; // the track MoveAnimationTrackToEnd moved past the counted ones: the
                            // root motion of the object that plays it (stream flag TRACK_STREAM_MOVE_TO_END,
                            // MoveObjectAnimationTrackToEnd); a player gives it only scale and morphs, and
                            // the agents and the player read its position curve for their own movement
    s32 targetCount;
    s32* targets;           // ids of objects whose trees the tracks' targets are searched in next
    u8 reserved[8];
};

// 0x84: the combined blend of several animations, which BuildCombinedBlendAnimation makes (its
// tracks' curves mix the items' curves) and SetBlendItemWeights reweights.
struct BlendAnimation : Animation {
    s32 itemStride;         // the bytes from one item to the next
    s32 itemCount;
    u8* itemWeights;        // the items, itemCount of them itemStride bytes apart, each a BlendEntry first
                            // (BuildCombinedBlendAnimation's items; SetBlendItemWeights copies new ones in)
    s32 sequenceCount;
    BlendSequence* sequences; // the key sequences the blend is timed by (BuildCombinedBlendAnimation's keys)
    u8 reserved[12];
};

typedef char check_AnimEvent[sizeof(AnimEvent) == 0x10 ? 1 : -1];
typedef char check_Animation[sizeof(Animation) == 0xB0 ? 1 : -1];
typedef char check_BlendAnimation[sizeof(BlendAnimation) == 0xD0 ? 1 : -1];
typedef char check_Track83[sizeof(AnimationTrack) == 0x1C ? 1 : -1];

#endif
