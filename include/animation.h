// SPDX-License-Identifier: CC0-1.0
// Class 0x83 (descriptor g_animationClass, 0xB0 bytes), an animation, and class 0x84 (0xD0) under it.
// Written for this project from what retail's code does (config/us/classes.tsv, docs/DISC.md
// "Animations").
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its retail offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef ANIMATION_H
#define ANIMATION_H

#include "base_object.h"
#include "anim_curve.h"

struct BufferedStream;  // the level stream an animation is read from (ReadBufferedS16 and friends)

// A track (28 bytes, LoadAnimation): the target and one curve for each property the flags
// select (position 0x1, rotation 0x2, scale 0x4, weight 0x8), and the morph channels (0x10).
// The curves are kind t2196 (anim_curve.h); slot 1 (slot 2 of the rotation curves) reads each from
// the stream.
struct AnimationTrack {
    s32 target;             // 0x00
    PositionCurve* pos;     // 0x04
    RotationCurve* rot;     // 0x08
    ScaleCurve* scale;      // 0x0C
    WeightCurve* weight;    // 0x10
    s32 morphCount;         // 0x14
    WeightCurve** morph;    // 0x18
};

// A value that moves with a speed and an acceleration (StartClampedKinematicValue steps it by the frame time).
struct MotionState {
    f32 pos;                // 0x00
    f32 vel;                // 0x04
    f32 acc;                // 0x08
};

// An event of an animation's three lists (ReadAnimationEvents reads them): its time, its kind, and two
// words whose meaning the kind gives (RunAnimationEvent runs it).
struct AnimEvent {
    union {
        f32 f;              // 0x00: the time, in seconds
        s32 i;
    } time;
    s32 kind;               // 0x04
    union {
        s32 i;
        f32 f;
        void* p;
        struct {
            s16 lo;
            s16 hi;
        } h;
    } firstArg;                   // 0x08
    union {
        s32 i;
        f32 f;
        struct {
            s16 lo;
            s16 hi;
        } h;
    } secondArg;                   // 0x0C
};

// 0x83: an animation. LoadAnimation reads it: the object id, the length in seconds, the target
// ids, the tracks and the three event lists (counts and records at 0x54..0x68).
struct Animation : BaseObject {
    f32 length;             // 0x34: seconds (the stream's 1/60 s count times 1/60)
    s32 trackCount;         // 0x38
    AnimationTrack* tracks; // 0x3C
    s32 id;                 // 0x40
    s32 endMode;            // 0x44
    s32 enabled;            // 0x48: StartClampedKinematicValue queues its callback while set
    s32 padSelect;          // 0x4C
    s32 listedInWorld;      // 0x50
    s32 startCount;         // 0x54: the list that runs when it starts
    AnimEvent* startList;   // 0x58
    s32 timedCount;         // 0x5C: the timed list
    AnimEvent* timedList;   // 0x60
    s32 endCount;           // 0x64: the list that runs when it ends
    AnimEvent* endList;     // 0x68
    u8 players[0x78 - 0x6C]; // 0x6C: the list of its animation players, linked at their +0x3C (InitAnimation sets the offset; CreateAnimationPlayer appends, StopAnimationPlayer removes, FindAnimationPlayerByScope walks it)
    s32 key;                // 0x78: the key a player's track attachments are given (CreateAnimationPlayer);
                            // StartAimBlendGrid makes its blend's 0 one 1
    f32 speedScale;         // 0x7C: handed to the player as its speed scale; with out, a scale of
                            // the poses (SampleAnimationFrameChain)
    MotionState kin;        // 0x80
    u8 pad8C[0x90 - 0x8C];
    f32 lo;                 // 0x90
    f32 hi;                 // 0x94
    f32 out;                // 0x98
    AnimationTrack* movedTrack; // 0x9C: the track MoveAnimationTrackToEnd moved to the end (MoveObjectAnimationTrackToEnd tests it)
    s32 targetCount;        // 0xA0
    s32* targets;           // 0xA4
    u8 padA8[0xB0 - 0xA8];
};

// 0x84: the combined blend of several animations, which BuildCombinedBlendAnimation makes (its
// tracks' curves mix the items' curves) and SetBlendItemWeights reweights.
struct RuntimeAnimation : Animation {
    s32 itemStride;         // 0xB0: the bytes from one item to the next
    s32 itemCount;          // 0xB4
    void* itemWeights;      // 0xB8: the items, itemCount of them (SetBlendItemWeights copies new ones in)
    s32 sequenceCount;      // 0xBC
    BlendSequence* sequences; // 0xC0: the key sequences the blend is timed by (BuildCombinedBlendAnimation's keys)
    u8 padC4[0xD0 - 0xC4];
};

typedef char check_AnimEvent[sizeof(AnimEvent) == 0x10 ? 1 : -1];
typedef char check_Animation[sizeof(Animation) == 0xB0 ? 1 : -1];
typedef char check_RuntimeAnimation[sizeof(RuntimeAnimation) == 0xD0 ? 1 : -1];
typedef char check_Track83[sizeof(AnimationTrack) == 0x1C ? 1 : -1];

// The methods (config/us/classes.tsv); a slot's function takes its class's object.
void InitAnimation(Animation* self);                      // 0x83 slot 0
void CopyAnimation(void);                                 // 0x83 slot 9 (the base class's copy)
void LoadAnimation(Animation* self, BufferedStream* stream); // 0x83 slot 10
void StartClampedKinematicValue(Animation* self);         // 0x83 slot 16
void SkipAnimationPlayerCopy();                           // 0x84 slot 9 (empty)
void SkipAnimationPlayerLoad();                           // 0x84 slot 10 (empty)
void SkipAnimationPlayerStart();                          // 0x84 slot 16 (empty)

#endif
