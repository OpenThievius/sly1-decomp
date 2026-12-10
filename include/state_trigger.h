// SPDX-License-Identifier: CC0-1.0
// Class 0x2F (descriptor g_stateTriggerClass, 0x6C0 bytes): a collision object with three states (0, 1, 2)
// that watches lists of other objects: the ones it keeps (countedIds), the ones it asks for in
// state 2 (itemIds), the ones it found and tells (outItems) and a last list of ids (agentIds).
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
#ifndef STATE_TRIGGER_H
#define STATE_TRIGGER_H

#include "collider.h"
struct StateGraph;      // state_graph.h

struct TimedObject;     // class 0x30 (timed_object.h)
struct PlayingSound;
struct SoundLevelEntry;
struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

struct StateTrigger : Collider {
    s32 state;              // 0x550: SetStateTriggerState (-1 at set-up)
    f32 stateTime;          // 0x554: the clock when the state changed (g_gameTime)
    StateGraph* stateGraph; // 0x558: the first child of kind 0x88 (StartStateTrigger)
    StateWalker* walker;    // 0x55C: a handle CreateStateWalker makes for stateGraph
    f32 timeout;            // 0x560: in state 2, how long before the state falls to 0
    s32 countedIdCount;     // 0x564: the ids at countedIds whose objects (kind 0x22) it keeps
    s32 countedIds[4];      // 0x568: AddStateTriggerCountedId appends
    s32 itemIdCount;        // 0x578
    s32 itemIds[16];        // 0x57C: AddStateTriggerItemId appends; objects of kind 0x30 are put in outItems
    s32 outCount;           // 0x5BC
    TimedObject* outItems[16]; // 0x5C0: the objects found (kind 0x30); the state changes tell them
    s32 agentIdCount;       // 0x600
    s32 agentIds[6];        // 0x604: AddStateTriggerAgentId appends; objects of kind 8 are told AddAgentStateTrigger
    s32 done;               // 0x61C: counted up by CountStateTriggerDone; state 1 follows when it equals countedIdCount
    PlayingSound* sound;    // 0x620: handed to StopSoundRecord when state 2 ends
    SoundLevelEntry* soundLevel; // 0x624: handed to ReleaseSoundLevel when state 2 ends
    s32 silent;             // 0x628: set, entering state 2 does not start sound 0x15
    s32 targetEntryCount;   // 0x62C: the entries of targetEntries (UpsertKeyedEntry)
    u8 targetEntries[0x6B0 - 0x630]; // 0x630: SetGatheredWalkerTargets and UpsertKeyedEntry work on it
    s32 flagIndex;          // 0x6B0: an id of the table at g_flagTable (TakeFlagTableIndex)
    u8 pad6B4[0x6C0 - 0x6B4];
};

typedef char check_StateTrigger[sizeof(StateTrigger) == 0x6C0 ? 1 : -1];

void InitStateTrigger(StateTrigger* self);                            // slot 0
void CopyStateTrigger(StateTrigger* self, StateTrigger* src);         // slot 9
void StartStateTrigger(StateTrigger* self);                           // slot 16
void UpdateStateTrigger(StateTrigger* self, f32 dt);                  // slot 17
void ResolveStateTriggerObjects(StateTrigger* self);                  // the callback StartStateTrigger queues
void SetStateTriggerState(StateTrigger* self, s32 mode);              // sets the state
void SetStateTriggerStateFromMessage(StateTrigger* self, s32 mode);   // sets the state from a message's mode
void CountStateTriggerDone(StateTrigger* self);                       // one more object done
void ResetStateTriggerOutputModes(StateTrigger* self);
void EndStateTriggerOutputs(StateTrigger* self);
void FinishStateTriggerOutputs(StateTrigger* self);
void AddStateTriggerCountedId(StateTrigger* self, s32 value);
void AddStateTriggerItemId(StateTrigger* self, s32 value);
void AddStateTriggerAgentId(StateTrigger* self, s32 value);
s32 TestStateTriggerItemsAccepted(StateTrigger* self, void* arg);

#endif
