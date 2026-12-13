// SPDX-License-Identifier: CC0-1.0
// Class 0x83 (descriptor g_animationClass, 0xB0 bytes), an animation, and class 0x84 (0xD0) under it.
// Written for this project from what retail's code does (matching/config/us/classes.tsv, docs/DISC.md
// "Animations").
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its retail offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef ANIMATION_H
#define ANIMATION_H

#include "base_object.h"
#include "anim_curve.h"
#include "quadratic_curve.h"

struct BufferedStream;  // the level stream an animation is read from (ReadBufferedS16 and friends)
struct FadeRequest;     // screen_fade.h
struct KeyRecord;       // key_record.h

// A track (28 bytes, LoadAnimation): the id of the object it poses and one curve for each part of
// that object's local pose (in its parent's frame) the flags select: position 0x1, rotation 0x2
// (Euler angles), scale 0x4, the chain twist 0x8 and the morph channel weights 0x10. A player
// binds each track to its object through a pose source (GetTrackPosition and the functions after
// it). Each curve is made by its kind (CreatePositionCurve and the others, anim_curve.h) and reads
// itself from the stream (its read slot).
struct AnimationTrack {
    s32 target;             // 0x00: the id of the object it poses
    PositionCurve* pos;     // 0x04
    RotationCurve* rot;     // 0x08
    ScaleCurve* scale;      // 0x0C
    ScalarCurve* chainTwist; // 0x10: the twist of the object's two-segment chain (LinkRecord::angle, only
                            // with LINK_TWO_SEGMENT_CHAIN): SolveTwoBoneChain turns the bent chain by
                            // it about the line from its upper joint to the target (the bend itself
                            // comes from the segment lengths). GetTrackValue gives it,
                            // ApplyPoseSourceRotation moves the link toward it with the rotation, and
                            // a blend mixes it as an angle (EvaluateAngleBlendCurve)
    s32 morphCount;         // 0x14
    ScalarCurve** morph;    // 0x18: one scalar curve per morph channel, or 0 (PlacedObject::currentValues)
};

// The payloads ReadAnimationEvents reads into front memory for the kinds whose arguments do not fit
// a word (AnimEvent::firstArg), and RunAnimationEvent reads.

// The 0xC-byte payload of kinds 21 and 23: the owner id of the attachment the event drives, then
// the distance range over which the player slows down as the driven object strays from its track
// (GetRangeFalloffScale).
struct EventAttachmentDrive { s32 owner; f32 minimum; f32 maximum; };

// The 0x28-byte record of a kind 0 event (a sound): up to six sound ids, one picked at random
// each time other than the last (RunAnimationEvent), the object it plays on, and its ranges.
struct SoundChoice {
    s16 count;              // 0x00
    s16 ids[6];             // 0x02
    s16 cur;                // 0x0E
    s16 target;             // 0x10
    u8 pad12[2];            // 0x12
    s32 nearRange;          // 0x14
    s32 farRange;           // 0x18
    f32 pitch;              // 0x1C
    f32 startParam;         // 0x20
    f32 baseVolume;         // 0x24
};

// The 0x10-byte payload of kinds 28 and 48: two object ids, then for kind 28 the start time and
// speed of the animation it starts, for kind 48 a linked object's id and the request's scale.
struct EventObjectPair {
    s32 animationId;        // 0x00
    s32 targetId;           // 0x04
    union {
        f32 startTime;      // 0x08: kind 28
        s32 linkedId;       // 0x08: kind 48
    };
    f32 speed;              // 0x0C
};

// An event of an animation's three lists (ReadAnimationEvents reads them): its time, its kind, and two
// words whose meaning the kind gives (RunAnimationEvent runs it). A payload too large for a word is
// read into front memory and the word points to it, its type chosen by the kind.
struct AnimEvent {
    union {
        f32 f;              // 0x00: the time, in seconds
        s32 i;
    } time;
    s32 kind;               // 0x04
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
    } firstArg;                   // 0x08
    union {
        s32 i;
        f32 f;
        FadeRequest* fade;          // ANIM_EVENT_SCREEN_FADE, ANIM_EVENT_FADE_SKIP
        char* caption;              // ANIM_EVENT_POST_CAPTION: the text PostItemColumnEntry posts: in US the string
                                    // (ReadBufferedString), in PAL the text id read into i, which PostItemColumnEntry
                                    // looks up (GetTextTableEntry)
        struct {
            s16 lo;
            s16 hi;
        } h;
    } secondArg;                   // 0x0C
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
    ANIM_EVENT_SET_WORLD_VALUE = 57,        // the value and its target
    ANIM_EVENT_SET_WORLD_VALUE_TARGET = 58,
    ANIM_EVENT_BIND_ENTRY_QUEUE = 59,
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
// target ids, the tracks and the three event lists (counts and records at 0x54..0x68), then its
// properties (object_host_functions.cpp's descriptors 178 to 189 set the fields from endMode on).
struct Animation : BaseObject {
    f32 length;             // 0x34: seconds (the stream's 1/60 s count times 1/60)
    s32 trackCount;         // 0x38: the tracks the players bind (movedTrack, when set, follows them)
    AnimationTrack* tracks; // 0x3C
    s32 subjectId;          // 0x40: the id of the object it is played on, or -1: an auto-started player is
                            // made for the object of that id (StartLinkedObjectAnimation), a state graph's
                            // first walker too (SpawnInitialStateWalker), and an object starting it binds
                            // the tracks with that target id to itself (StartAnimationFromContext)
    s32 endMode;            // 0x44: ANIM_END_HOLD, ANIM_END_LOOP or ANIM_END_PING_PONG (ApplyAnimationLoopMode)
    s32 autoStart;          // 0x48: set, its start (StartAnimation) queues StartLinkedObjectAnimation, which
                            // plays it from 0 at speed 1
    s32 padSelect;          // 0x4C: its players take the world's pad-select flag (SetAnimationPlayerPadSelect)
    s32 frameStepClock;     // 0x50: set, its players run on the frame-step clock (World::listedAnimationPlayers,
                            // UpdateWorldStepLists), as PlacedObject::frameStepClock; else on the game clock
    s32 startCount;         // 0x54: the list that runs when it starts
    AnimEvent* startList;   // 0x58
    s32 timedCount;         // 0x5C: the timed list
    AnimEvent* timedList;   // 0x60
    s32 endCount;           // 0x64: the list that runs when it ends
    AnimEvent* endList;     // 0x68
    ObjectList players;     // 0x6C: the list of its animation players, linked at their +0x3C (InitAnimation sets the offset; CreateAnimationPlayer appends, StopAnimationPlayer removes, FindAnimationPlayerByScope walks it)
    s32 key;                // 0x78: the sort key a player's track attachments are given (CreateAnimationPlayer):
                            // a higher key comes first in the owner's attachments, so its pose wins;
                            // StartAimBlendGrid makes its blend's 0 one 1
    f32 speedScale;         // 0x7C: 1 by default; handed to each player as its speed scale
    QuadraticCurve assistSpeedCurve; // 0x80: the players' speed factor as a quadratic in the level's assist
                            // level (c[0] + a (c[1] + a c[2]); 1, 0, 0 by default), StartAnimation evaluates it
    u8 pad8C[0x90 - 0x8C];
    f32 assistSpeedMin;     // 0x90: the factor is clamped to these (0 and 1 by default)
    f32 assistSpeedMax;     // 0x94
    f32 assistSpeed;        // 0x98: the factor StartAnimation worked out; every player's speed is its own
                            // times speedScale times this (SetAnimationPlayerSpeed, SampleAnimationFrameChain)
    AnimationTrack* movedTrack; // 0x9C: the track MoveAnimationTrackToEnd moved past the counted ones: the
                            // root motion of the object that plays it (stream flag TRACK_STREAM_MOVE_TO_END,
                            // MoveObjectAnimationTrackToEnd); a player gives it only scale and morphs, and
                            // the agents and the player read its position curve for their own movement
    s32 targetCount;        // 0xA0
    s32* targets;           // 0xA4: ids of objects whose trees the tracks' targets are searched in next
    u8 padA8[0xB0 - 0xA8];
};

// 0x84: the combined blend of several animations, which BuildCombinedBlendAnimation makes (its
// tracks' curves mix the items' curves) and SetBlendItemWeights reweights.
struct BlendAnimation : Animation {
    s32 itemStride;         // 0xB0: the bytes from one item to the next
    s32 itemCount;          // 0xB4
    u8* itemWeights;        // 0xB8: the items, itemCount of them itemStride bytes apart, each a BlendEntry first
                            // (BuildCombinedBlendAnimation's items; SetBlendItemWeights copies new ones in)
    s32 sequenceCount;      // 0xBC
    BlendSequence* sequences; // 0xC0: the key sequences the blend is timed by (BuildCombinedBlendAnimation's keys)
    u8 padC4[0xD0 - 0xC4];
};

typedef char check_AnimEvent[sizeof(AnimEvent) == 0x10 ? 1 : -1];
typedef char check_Animation[sizeof(Animation) == 0xB0 ? 1 : -1];
typedef char check_BlendAnimation[sizeof(BlendAnimation) == 0xD0 ? 1 : -1];
typedef char check_Track83[sizeof(AnimationTrack) == 0x1C ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitAnimation(Animation* self);                      // class 0x83's init method
void CopyAnimation(void);                                 // class 0x83's copy method (the base class's copy)
void LoadAnimation(Animation* self, BufferedStream* stream); // class 0x83's load method
void StartAnimation(Animation* self);                     // class 0x83's start method
void SkipBlendAnimationCopy();                            // class 0x84's copy method (empty)
void SkipBlendAnimationLoad();                            // class 0x84's load method (empty)
void SkipBlendAnimationStart();                           // class 0x84's start method (empty)

#endif
