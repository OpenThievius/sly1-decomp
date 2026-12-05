// SPDX-License-Identifier: CC0-1.0
// Class 0x30 (descriptor g_timedObjectClass, 0x5D0 bytes), a collidable object with a small state machine
// (a state at +0x558, the time it was entered at +0x55C, a descriptor hook that picks the next
// state), and the three classes under it: 0x31 (g_timedGroupClass, 0xB10 bytes: a group of child
// objects), 0x32 (g_sequencedObjectClass, 0x5F0 bytes) and 0x33 (g_blinkObjectClass, 0x620 bytes: three frame
// ranges and a blink). Written for this project from what retail's code does
// (config/us/classes.tsv; src/main/timed_object.cpp).
//
// Their fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef TIMED_OBJECT_H
#define TIMED_OBJECT_H

#include "collider.h"
struct BufferedStream;

struct TimedObject;
struct StateTrigger;
struct CursorAnimator;

// The track player FindTrackPlayer returns (an AnimationPlayer, attachment.h), as StopTrackPlayer
// and UpdateTimedObject reach into it: its speed, held and zeroed (as an integer) while the player
// is in state 4, then given back.
struct TrackPlayer {
    u8 pad00[0x18];
    union {
        s32 w;
        f32 f;
    } speed;                // 0x18: AnimationPlayer::speed
};

// TimedObject::state. An object comes in over beginDuration, waits armed for an accepted
// object, is tripped by one, and goes out over its end duration; an object whose `repeating`
// is set runs the same four steps as states 4 to 7. Off is the resting state it restarts from.
enum TimedObjectState {
    TIMED_STATE_NONE = -1,          // at set-up
    TIMED_STATE_BEGIN = 0,
    TIMED_STATE_ARMED = 1,
    TIMED_STATE_TRIPPED = 2,
    TIMED_STATE_ENDING = 3,
    TIMED_STATE_REPEAT_BEGIN = 4,
    TIMED_STATE_REPEAT_ARMED = 5,
    TIMED_STATE_REPEAT_TRIPPED = 6,
    TIMED_STATE_REPEAT_ENDING = 7,
    TIMED_STATE_OFF = 8,
};

// SequencedObject::substate, the steps of its repeat-tripped state: the object shrinks, its beam
// reaches the player (who is burnt), then it grows back.
enum SequencedSubstate {
    SEQUENCED_SUBSTATE_NONE = -1,
    SEQUENCED_SUBSTATE_SHRINK = 0,
    SEQUENCED_SUBSTATE_BEAM = 1,
    SEQUENCED_SUBSTATE_GROW = 2,
};

// Class 0x30's descriptor: 0x03's slots, then six more (slot n at 0x10 + 4n; slot 72 is empty in
// 0x30).
struct TimedObjectDescriptor : ColliderDescriptor {
    void (*chooseNextState)(TimedObject* self, s32* state);  // 0x130: slot 72, pick the next state (ChooseTimedGroupState, ChooseSequencedObjectState, ChooseBlinkObjectState)
    void (*setMode)(TimedObject* self, s32 flag);            // 0x134: slot 73 (SetTimedGroupMode, SetSequencedObjectMode, SetBlinkObjectMode)
    void (*requestEnd)(TimedObject* self);                   // 0x138: slot 74, go to the states that time out into the end (RequestTimedGroupEnd, ...)
    void (*finish)(TimedObject* self);                       // 0x13C: slot 75, move on to the closing state (FinishTimedGroup, ...)
    void (*setTrigger)(TimedObject* self, StateTrigger* trigger); // 0x140: slot 76, keep the trigger at +0x550 (SetTimedObjectTarget; ResolveStateTriggerObjects)
    void (*enterState)(TimedObject* self, s32 state);        // 0x144: slot 77, enter a state (EnterTimedObjectState and its subclasses')
};

struct TimedObject : Collider {
    StateTrigger* trigger;  // 0x550: set by slot 76; slot 77 tells it when the state goes from 1 to 2
    s32 repeating;          // 0x554: 0 at set-up
    s32 state;              // 0x558: -1 at set-up
    f32 stateStartTime;     // 0x55C: the time the state was entered
    s32 initialState;       // 0x560: the state slot 77 is called with when the object is set up
    ObjectIdList acceptedObjectIds; // 0x564: object ids (AddTimedObjectAcceptedObjectId)
    ObjectIdList excludedObjectIds; // 0x578: object ids (AddTimedObjectExcludedObjectId)
    ObjectIdList acceptedClassIds; // 0x58C: class ids (AddTimedObjectAcceptedClassId)
    ObjectIdList excludedClassIds; // 0x5A0: class ids (AddTimedObjectExcludedClassId)
    s32 acceptsAll;         // 0x5B4: when set, every object is accepted (IsObjectInAcceptLists)
    f32 beginDuration;      // 0x5B8
    f32 endDuration;        // 0x5BC
    s32 triggerHeld;        // 0x5C0
    void* sound;            // 0x5C4: a sound (StartSoundEffect starts it, StopSoundRecord stops it)
    TrackPlayer* heldTrack; // 0x5C8
    f32 heldValue;          // 0x5CC: the value kept out of f5C8's record

    const TimedObjectDescriptor* desc30() const { return (const TimedObjectDescriptor*)desc; }
};

// A group of 0x31: a child object and the objects it was cloned from the first group for.
struct TimedGroupEntry {
    BaseObject* obj;        // 0x00
    s32 value;              // 0x04
};

struct TimedGroupChild {
    BaseObject* child;      // 0x00
    f32 riseScale;          // 0x04: the scale of the group's ramp (ComputeTimedGroupRamp)
    f32 fallScale;          // 0x08: the same in the falling states 3 and 7
    union {
        s32 fC;         // 0xC
        Collider* hit;  // 0xC: the object the group's line hit (UpdateTimedGroup)
    };
    Vec4 hitPoint;          // 0x10: where the group's line hit an object
    s32 hitSegment;         // 0x20: index of the line segment that was hit
    s32 count;              // 0x24
    TimedGroupEntry items[5]; // 0x28
};

// 0x31: slot 9 (CloneTimedGroupEntries) clones the first group's entries into every other group; the
// objects are kept in the world's list at +0x1CA8 (link at 0xAF0).
struct TimedGroup : TimedObject {
    s32 sensesPlayer;       // 0x5D0: loaded (property 0x28C); 1, its line's segments are tested against the player unless he is invisible (ChooseTimedGroupState)
    s32 groupCount;         // 0x5D4
    u8 pad5D8[0x5E0 - 0x5D8];
    TimedGroupChild groups[16]; // 0x5E0
    s32 widestCurveCount;   // 0xAE0
    PlacedObject* firstBeamObject; // 0xAE4: the beam object drawn in states 0 to 3
    PlacedObject* secondBeamObject; // 0xAE8: the beam object drawn in states 4 to 7
    f32 repeatEndDuration;  // 0xAEC
    TimedGroup* listNext;   // 0xAF0: the link in the world's list at +0x1CA8
    u8 padAF4[0xAF8 - 0xAF4];
    s32 inList;             // 0xAF8: 1 while it is in the list
    f32 nextStepTime;       // 0xAFC
    s32 playerAccepted;     // 0xB00
    f32 fade;               // 0xB04: 1.0 at set-up
    f32 fadeRate;           // 0xB08
    u8 padB0C[0xB10 - 0xB0C];
};

// 0x32: two object ids it resolves at load (g_sequencedObjectLinks: +0x5D0 and +0x5D4), a state of its own
// at +0x5D8 (EnterSequencedSubstate) and three times.
struct SequencedObject : TimedObject {
    Collider* phaseObject;  // 0x5D0
    PlacedObject* beamObject; // 0x5D4: the object the beam to the player is drawn with (DrawBeamBetweenPoints); the world's keyed object 11 by default
    s32 substate;           // 0x5D8: -1 at set-up
    f32 substateStartTime;  // 0x5DC: the time it was entered
    f32 substate0Duration;  // 0x5E0
    f32 substate1Duration;  // 0x5E4
    f32 substate2Duration;  // 0x5E8
    u8 pad5EC[0x5F0 - 0x5EC];
};

// A range of frames (SetBlinkObjectFrame): the first and the last, the time it takes, and how it
// loops (0 around, 1 back and forth).
struct FrameRange {
    s32 first;              // 0x00: -1 at set-up
    s32 last;               // 0x04: -1 at set-up
    f32 duration;           // 0x08
    s32 mode;               // 0x0C
};

struct BlinkObject : TimedObject {
    FrameRange animB;       // 0x5D0
    FrameRange animC;       // 0x5E0
    FrameRange animA;       // 0x5F0
    s32 blinkFrame;         // 0x600: -1 at set-up
    f32 blinkRate;          // 0x604
    f32 blinkDuration;      // 0x608
    f32 restartDelay;       // 0x60C
    CursorAnimator* blinkAnimator; // 0x610: the frame-run animator of PlacedObject's list at 0x280 that SetBlinkObjectFrame steps
    f32 savedStartTime;     // 0x614
    s32 resuming;           // 0x618
    u8 pad61C[0x620 - 0x61C];
};

typedef char check_Desc30[sizeof(TimedObjectDescriptor) == 0x148 ? 1 : -1];
typedef char check_TimedObject[sizeof(TimedObject) == 0x5D0 ? 1 : -1];
typedef char check_TimedGroupChild[sizeof(TimedGroupChild) == 0x50 ? 1 : -1];
typedef char check_TimedGroup[sizeof(TimedGroup) == 0xB10 ? 1 : -1];
typedef char check_SequencedObject[sizeof(SequencedObject) == 0x5F0 ? 1 : -1];
typedef char check_FrameRange[sizeof(FrameRange) == 0x10 ? 1 : -1];
typedef char check_BlinkObject[sizeof(BlinkObject) == 0x620 ? 1 : -1];

// The methods (config/us/classes.tsv); a slot's function takes its class's object.
void InitTimedObject(TimedObject* self);                            // 0x30 slot 0
void UpdateTimedObject(TimedObject* self, f32 dt);                  // 0x30 slot 17
void SetTimedObjectTarget(TimedObject* self, void* value);          // 0x30 slot 76
void EnterTimedObjectState(TimedObject* self, s32 state);           // 0x30 slot 77
void InitTimedGroup(TimedGroup* self);                              // 0x31 slot 0
void LoadTimedGroup(TimedGroup* self, BufferedStream* stream);      // 0x31 slot 10
void CloneTimedGroupEntries(TimedGroup* self);                      // 0x31 slot 16
void UpdateTimedGroup(TimedGroup* self, f32 dt);                    // 0x31 slot 17
void SetStaggeredColliderFrozen(TimedGroup* self, s32 p);           // 0x31 slot 20
void SetTimedGroupMode(TimedGroup* self, s32 flag);                 // 0x31 slot 73
void RequestTimedGroupEnd(TimedGroup* self);                        // 0x31 slot 74
void FinishTimedGroup(TimedGroup* self);                            // 0x31 slot 75
void EnterTimedGroupState(TimedGroup* self, s32 state);             // 0x31 slot 77
void InitSequencedObject(SequencedObject* self);                    // 0x32 slot 0
void SetupSequencedObject(SequencedObject* self);                   // 0x32 slot 16
void UpdateSequencedObject(SequencedObject* self, f32 dt);          // 0x32 slot 17
s32 TestSequencedObjectMayContact();                                // 0x32 slot 56
void SetSequencedObjectMode(SequencedObject* self, s32 flag);       // 0x32 slot 73
void RequestSequencedObjectEnd(SequencedObject* self);              // 0x32 slot 74
void FinishSequencedObject(SequencedObject* self);                  // 0x32 slot 75
void EnterSequencedObjectState(SequencedObject* self, s32 state);   // 0x32 slot 77
void InitBlinkObject(BlinkObject* self);                            // 0x33 slot 0
void SetupBlinkObject(BlinkObject* self);                           // 0x33 slot 16
void UpdateBlinkObject(BlinkObject* self, f32 dt);                  // 0x33 slot 17
void SetBlinkObjectMode(BlinkObject* self, s32 flag);               // 0x33 slot 73
void RequestBlinkObjectEnd(BlinkObject* self);                      // 0x33 slot 74
void FinishBlinkObject(BlinkObject* self);                          // 0x33 slot 75
void EnterBlinkObjectState(BlinkObject* self, s32 state);           // 0x33 slot 77

#endif
