// SPDX-License-Identifier: CC0-1.0
// Class 0x65 (descriptor g_stepSequenceClass, 0x340 bytes), a placed object (under 0x02) that runs a
// list of steps (docs/DISC.md, "Events"): LoadStepSequence loads the common block, then the step
// list (ReadSequenceSteps reads the count and the steps into 0x2DC and 0x2E0). A small state
// machine (UpdateStepSequence, every frame) moves it between idle, waiting, playing and finished.
// Written for this project from what retail's code does (config/us/classes.tsv).
//
// Its methods also use the base classes' fields (include/base_object.h, include/placed_object.h): the id at
// 0x08 and the flags word at 0x2C8.
#ifndef STEP_SEQUENCE_H
#define STEP_SEQUENCE_H

#include "placed_object.h"

struct StepSequence;
struct AnimationPlayer;  // an animation's player (attachment.h)
struct IdLinkedObject;   // id_linked_object.h

// The entry GetActiveSwitchedCollider returns; its slot at 0x154 gives the state of the controls.
struct StepSequenceHost;
struct VtEnt65 {
    u8 pad[0x154];
    void (*getInteractFlags)(void* o, StepSequence* self, s32* q); // 0x154: slot 81 of the switched collider's descriptor (SwitchedColliderDescriptor::getInteractFlags): the two flags of the controls (UpdateStepSequence)
    void (*receiveNode)(StepSequenceHost* o, void* value);    // 0x158: slot 82 (SwitchedColliderDescriptor::receiveNode): shows a step's text (ShowStepSequenceText)
};
struct StepSequenceHost { VtEnt65* vt; };

// A step (0x28 bytes): ReadSequenceSteps reads `type` and then, by type, the words after it
// (0 and 7: an optional block at +4; 1, 2: two shorts; 3: two floats, two bytes, a string at
// +0x14 and four shorts; 4: a short). SkipRemainingSteps plays them; TestStepWaitConditions looks ahead.
struct SequenceStep {
    s32 type;               // 0x00
    s32 w4;                 // 0x04
    s32 w8;                 // 0x08
    s32 wC;                 // 0x0C
    s32 w10;                // 0x10
    s32 w14[1];             // 0x14
    s32 w18;                // 0x18
    s32 w1C;                // 0x1C
    s32 w20;                // 0x20
    s32 w24;                // 0x24
};

typedef char check_SequenceStep[sizeof(SequenceStep) == 0x28 ? 1 : -1];

struct StepSequence : PlacedObject {
    s32 mode;            // 0x2D0: 1 and 2 are set by SetStepSequenceModeOne and SetStepSequenceCameraMode
    s32 state;           // 0x2D4: the state machine's state (0 to 6)
    f32 stateTime;            // 0x2D8: when the state was entered
    s32 stepCount;           // 0x2DC: number of steps (written by ReadSequenceSteps)
    void* steps;         // 0x2E0: the steps (written by ReadSequenceSteps)
    s32 stepIndex;            // 0x2E4: the step being played
    s32 waitFlags;          // 0x2E8: the conditions a step still waits for
    s32 waitKey;            // 0x2EC: which button or condition the key wait is for
    IdLinkedObject* leftSpeaker;  // 0x2F0: the caption speaker of the left arc (g_leftArcElement's target; a type 1 message)
    IdLinkedObject* rightSpeaker; // 0x2F4: that of the right arc (g_rightArcElement's; a type 2 message)
    AnimationPlayer* animationPlayer;  // 0x2F8: the player StopAnimationPlayer ends (HandleStepSequenceMessage reads its animation);
                            // cleared when message 6 brings it back (HandleStepSequenceNotification)
    f32 waitDeadline;       // 0x2FC: the time the timer wait ends
    s32 cameraAnchorId;          // 0x300: -1 at load; else the id of the object the target camera controller is anchored to (SetStepSequenceState, HandleStepSequenceMessage)
    void* playedSlot;        // 0x304: the word that records the sequence as played: the level's indexed target slot
                            // playedSlotIndex (GetIndexedTargetSlot), else ownPlayedSlot; set to 1 when it plays
                            // (SetStepSequenceState), read to allow the skip (ControlPlayer, ChooseStepSequenceState)
    u8 ownPlayedSlot[4];      // 0x308: the word used when the level has no slot (StartStepSequence)
    s32 playedSlotIndex;           // 0x30C: -1 at load; then the sequence's own id (StartStepSequence)
    s32 extraTargetCount;   // 0x310: the entries of extraTargets
    void* extraTargets[4];  // 0x314: up to four extra target slots
    s32 startPending;       // 0x324: set when the sequence should start as soon as it can
    s32 otherSkipBlocked;   // 0x328
    s32 buttonSkipBlocked;  // 0x32C
    s32 dimsVolume;         // 0x330
    u8 pad334[0x340 - 0x334];
};

typedef char check_StepSequence[sizeof(StepSequence) == 0x340 ? 1 : -1];

// An object of class 0x65 or none: SkipRemainingSteps and HandleStepSequenceSkipButtons read its fields.
extern StepSequence* g_activeStepSequence;
// The step sequence a button press moves to state 1, or none (ControlPlayer, HandleStepSequenceSkipButtons);
// no C defines it.
extern StepSequence* g_playerStepSequence;

void InitStepSequence(StepSequence* self);                          // 0x65 slot 0
void LoadStepSequence(StepSequence* self, void* arg);               // 0x65 slot 10
void HandleStepSequenceNotification(StepSequence* self, s32 mode, void* value);     // 0x65 slot 13
void StartStepSequence(StepSequence* self);                          // 0x65 slot 16
void UpdateStepSequence(StepSequence* self, f32 dt);                          // 0x65 slot 17

#endif
