// SPDX-License-Identifier: CC0-1.0
// The state graphs and their walkers (state_walker.h): reading a graph, finding the way to a target state,
// and walking an object there edge by edge.
#include "common.h"
#include "list_iter.h"
#include "state_graph.h"
#include "world.h"
#include "pose_source.h"
#include "state_walker.h"
#include "animation.h"
#include "queued_call.h"
#include "camera.h"
#include "base_object.h"
#include "game_clock.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/animation.h"
#include "functions/object_list.h"
#include "functions/state_walker.h"
#include "functions/slot_pool.h"
#include "functions/math_helpers.h"
#include "functions/heap.h"
#include "functions/object_loading.h"
#include "functions/world.h"
#include "functions/class_descriptors.h"
#include "functions/object_finder.h"

// StateEdge::flags.
#define STATE_EDGE_FLAG_TWO_WAY 0x1     // can be walked from its end to its start too, its animation backwards
#define STATE_EDGE_FLAG_CUT_SHORT 0x2   // a new target ends it at once (SetStateWalkerTarget)

// Reads a state graph: its states, its edges, its property records and the animation object of each
// edge that has one.
void LoadStateGraph(StateGraph* self, BufferedStream* stream)
{
    s32 j;
    SetListLinkOffset(&self->walkers, offsetof(StateWalker, next));
    // The states, then their next targets turned from keys into indexes.
    self->stateCount = ReadStreamU8(stream);
    self->states = (GraphState*)AllocateFrontMemory(self->stateCount * sizeof(GraphState));
    for (s32 i = 0; i < self->stateCount; i++) {
        GraphState* state = &self->states[i];
        state->key = ReadStreamS16(stream);
        state->nextTarget = ReadStreamS16(stream);
    }
    for (s32 i = 0; i < self->stateCount; i++) {
        GraphState* state = &self->states[i];
        if (state->nextTarget != STATE_WALKER_KEY_NONE) {
            state->nextTarget = FindGraphStateIndexOrZero(self, state->nextTarget);
        }
    }
    // The edges, which know only whether they have an animation until the objects are read.
    self->edgeCount = ReadStreamU8(stream);
    self->edges = (StateEdge*)AllocateFrontMemory(self->edgeCount * sizeof(StateEdge));
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        edge->hasAnimation = ReadStreamS8(stream);
        edge->from = FindGraphStateIndexOrZero(self, ReadStreamS16(stream));
        edge->to = FindGraphStateIndexOrZero(self, ReadStreamS16(stream));
        edge->flags = ReadStreamS32(stream);
        edge->weight = ReadStreamFloat(stream);
    }
    ReadPropertyRecords(self, stream);
    ReadStreamS16(stream);  // not used
    // The animation object of each edge that has one.
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        if (edge->hasAnimation) {
            s32 classId = ReadStreamS16(stream);
            s32 id = ReadStreamS16(stream);
            s32 scriptEntry = ReadStreamS16(stream);
            Animation* anim = (Animation*)CreateObject(classId, self->world, self->parent, id, scriptEntry);
            edge->anim = anim;
            anim->desc->load(anim, stream);
            StartAndDetachObject(anim);
        }
    }
}

// Starts the graph and, if it makes its first walker itself, queues that.
void StartStateGraph(StateGraph* self)
{
    StartObject(self);
    if (self->createsWalker != 0) {
        AppendQueuedCall(self->world, (QueuedCallFn)CreateInitialStateWalker, self, 0, 0);
    }
}

// Creates the graph's first walker, for the object the graph's first animation is about.
void CreateInitialStateWalker(StateGraph* self)
{
    Animation* anim = NULL;
    for (s32 i = 0; i < self->edgeCount && !anim; i++) {
        anim = self->edges[i].anim;
    }
    BaseObject* object;
    if (self->edgeCount > 0 && anim && anim->subjectId != OBJECT_ID_NONE) {
        object = FindNearestObjectById(self->world, anim->subjectId, self);
    } else {
        object = NULL;
    }
    CreateStateWalker(self, object, STATE_WALKER_KEY_NONE, 0);
}

// Creates a walker on a state graph for an object, in the state with key startKey
// (STATE_WALKER_KEY_NONE for the graph's first, not told to the script), and starts its first edge.
StateWalker* CreateStateWalker(StateGraph* self, BaseObject* object, s32 startKey, s32 playFlags)
{
    StateWalker* walker = (StateWalker*)PopZeroedFreeSlot(&self->world->stateWalkerPool);
    walker->object = object;
    walker->desc = &g_stateWalkerClass;
    walker->playFlags = playFlags;
    walker->speed = 1.0f;
    walker->graph = self;
    walker->nextState = STATE_WALKER_STATE_NONE;
    AppendToList(&self->world->stateWalkers, walker);
    AppendToList(&self->walkers, walker);
    if (startKey != STATE_WALKER_KEY_NONE) {
        s32 state = FindGraphStateIndexOrZero(self, startKey);
        walker->targetState = walker->currentState = state;
        NotifyStateWalkerChange(walker, STATE_WALKER_STATE_NONE, state);
    }
    StartNextStateWalkerEdge(walker);
    StateWalker** walkerArg = &walker;
    TriggerScriptEvent(self, SCRIPT_EVENT_WALKER_CREATED, 1, &walkerArg);
    return walker;
}

// Returns the graph's walker that drives object, or null.
StateWalker* FindStateWalkerForObject(StateGraph* self, BaseObject* object)
{
    ListFrame frame;
    for (StateWalker* node = (StateWalker*)self->walkers.head; node; node = node->next) {
        if (node->object == object) {
            return node;
        }
    }
    return NULL;
}

// Returns the index of the graph's state with a key, or STATE_WALKER_STATE_NONE.
s32 FindGraphStateIndex(StateGraph* self, s32 key)
{
    for (s32 i = 0; i < self->stateCount; i++) {
        if (self->states[i].key == key) {
            return i;
        }
    }
    return STATE_WALKER_STATE_NONE;
}

// Returns the index of the graph's state with a key, or 0 when there is none.
s32 FindGraphStateIndexOrZero(StateGraph* self, s32 key)
{
    s32 index = FindGraphStateIndex(self, key);
    return index < 0 ? 0 : index;
}

// Returns the key of the graph's state with an index.
u32 GetGraphStateKey(StateGraph* self, s32 index)
{
    return self->states[index].key;
}

// Stops a walker's animation and puts the walker back in the world's pool.
void DestroyStateWalker(StateWalker* self)
{
    StateGraph* graph = self->graph;
    StopAndClearAnimationPlayer(&self->animationPlayer);
    ReleaseCallRecords(self->graph->world, (QueuedCall*)self->listeners);
    self->listeners = NULL;
    RemoveFromList(&self->graph->walkers, self);
    RemoveFromList(&self->graph->world->stateWalkers, self);
    PushFreeSlot(&self->graph->world->stateWalkerPool, self);
    TriggerScriptEvent(graph, SCRIPT_EVENT_WALKER_DESTROYED, 0, NULL);
}

// Sets the state the walker heads for (by key, STATE_WALKER_KEY_NONE for none). It finishes the
// edge it is on first, unless that edge may be cut short.
void SetStateWalkerTarget(StateWalker* self, s32 key)
{
    s32 target = key != STATE_WALKER_KEY_NONE ? FindGraphStateIndexOrZero(self->graph, key) : STATE_WALKER_STATE_NONE;
    if (target == self->targetState) {
        return;
    }
    self->targetState = target;
    if (self->edge && (self->edge->flags & STATE_EDGE_FLAG_CUT_SHORT)) {
        CommitStateWalkerArrival(self);
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
    if (!self->animationPlayer) {
        StartNextStateWalkerEdge(self);
    }
}

// Returns the key of the graph's state with an index, or STATE_WALKER_KEY_NONE for none.
static inline s32 GetStateKeyOrNone(StateWalker* walker, s32 state)
{
    if (state >= 0) {
        return walker->graph->states[state].key;
    }
    return STATE_WALKER_KEY_NONE;
}

// Sets *out to the key of the state the walker is heading for, or to STATE_WALKER_KEY_NONE.
void GetStateWalkerTargetKey(StateWalker* self, s32* out)
{
    *out = GetStateKeyOrNone(self, self->targetState);
}

// Sets *out to the key of the state the walker is in, or to STATE_WALKER_KEY_NONE.
void GetStateWalkerCurrentKey(StateWalker* self, s32* out)
{
    *out = GetStateKeyOrNone(self, self->currentState);
}

// Sets *out to the key of the state the walker is moving to along its current edge, or to
// STATE_WALKER_KEY_NONE.
void GetStateWalkerNextKey(StateWalker* self, s32* out)
{
    *out = GetStateKeyOrNone(self, self->nextState);
}

// Sets the speed the walker's animations play at.
// Bug: on an edge walked backward this makes the animation play forward, back to where the walk along the edge
// began, since the speed is not negated.
void SetStateWalkerSpeed(StateWalker* self, f32 speed)
{
    self->speed = speed;
    if (self->animationPlayer) {
        SetAnimationPlayerSpeed(self->animationPlayer, speed);
    }
}

// Puts the walker at once in the state with that key, then starts its next edge; does nothing when
// it is already there and heading nowhere else.
void TeleportStateWalker(StateWalker* self, s32 key)
{
    s32 state = FindGraphStateIndexOrZero(self->graph, key);
    if (self->currentState == state && (self->targetState == state || self->targetState == STATE_WALKER_STATE_NONE)) {
        return;
    }
    NotifyStateWalkerChange(self, self->currentState, state);
    self->currentState = self->targetState = state;
    self->nextState = STATE_WALKER_STATE_NONE;
    StartNextStateWalkerEdge(self);
}

// Plays an animation, if there is one, on the walker's object; its end sends the walker on.
static inline void PlayStateWalkerAnimation(StateWalker* self, Animation* anim, f32 startTime, f32 rate)
{
    if (anim) {
        CreateAnimationPlayerForObject(anim, self->object, startTime, rate, self->playFlags, &self->animationPlayer);
        if (self->animationPlayer) {
            AddAnimationPlayerCallback(self->animationPlayer, (NotificationFn)HandleStateWalkerAnimationEnd, self);
        }
    }
}

// Puts the walker on an edge from the state current and plays its animation on the walker's object, backwards when the
// edge is walked from its end. The edge has an animation. The animation of the edge before stops.
static inline void PlayStateWalkerEdge(StateWalker* self, StateEdge* edge, s32 current)
{
    f32 startTime;
    f32 rate;
    if (edge->from == current) {
        self->nextState = edge->to;
        startTime = 0.0f;
        rate = self->speed;
    } else {
        self->nextState = edge->from;
        startTime = edge->anim->length;
        rate = -self->speed;
    }
    AnimationPlayer* oldPlayer = self->animationPlayer;
    self->edge = edge;
    self->animationPlayer = NULL;
    PlayStateWalkerAnimation(self, edge->anim, startTime, rate);
    if (oldPlayer) {
        ApplyAnimationPlayerPoseSources(oldPlayer, 0);
        StopAnimationPlayer(oldPlayer);
    }
}

// Takes the walker off its edge and stops its animation.
static inline void StopStateWalkerEdge(StateWalker* self)
{
    self->edge = NULL;
    if (self->animationPlayer) {
        ApplyAnimationPlayerPoseSources(self->animationPlayer, 0);
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
}

// Starts a state walker on the next edge toward its target state. A breadth-first search over the
// edges (two-way edges both ways) finds the shortest paths, and the walker picks among the edges on
// them at random by weight. It takes edges without an animation at once and stops at the first that
// has one, which then plays. With no path to the target, or no target, it stands still.
void StartNextStateWalkerEdge(StateWalker* self)
{
    StateGraph* graph = self->graph;
    PushBackMemoryMark();
    // At the target already: go on to the state's next target.
    if (self->targetState == self->currentState) {
        self->targetState = graph->states[self->targetState].nextTarget;
    }
    s32 target = self->targetState;
    if (target != STATE_WALKER_STATE_NONE) {
        // Breadth-first: number each state with its distance in steps from the current one, -1 for not reached, until
        // the target is. An edge from the current state to itself counts as one step. level is the number being given,
        // here and in the second numbering below.
        s32 current = self->currentState;
        s32* distance = (s32*)AllocateBackMemory(graph->stateCount * sizeof(s32));
        s32 j;
        StateEdge* edge;
        for (s32 i = 0; i < graph->stateCount; i++) {
            distance[i] = (i == current) ? 0 : -1;
        }
        s32 level;
        for (level = 1;; level++) {
            s32 changed = 0;
            for (j = 0; j < graph->edgeCount; j++) {
                edge = &graph->edges[j];
                if (distance[edge->from] == level - 1 && distance[edge->to] < 0) {
                    distance[edge->to] = level;
                    changed = 1;
                }
                if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->to] == level - 1
                    && distance[edge->from] < 0) {
                    distance[edge->from] = level;
                    changed = 1;
                }
            }
            if (level == 1) {
                for (j = 0; j < graph->edgeCount; j++) {
                    edge = &graph->edges[j];
                    if (edge->from == current && edge->to == current) {
                        distance[current] = 1;
                        changed = 1;
                    }
                }
            }
            if (!changed || distance[target] > 0) {
                break;
            }
        }
        if (distance[target] < 0) {
            self->targetState = STATE_WALKER_STATE_NONE;
        } else {
            // Number the states on the shortest paths once more, on from the target: level goes up by one with each
            // step back from it, and ends as the number of the states next to the current one. No other state may keep
            // the target's own number.
            for (s32 i = 0; i < graph->stateCount; i++) {
                if (i != target && distance[i] == level) {
                    distance[i] = -1;
                }
            }
            for (s32 step = level; step > 1; step--) {
                level++;
                for (j = 0; j < graph->edgeCount; j++) {
                    edge = &graph->edges[j];
                    if (distance[edge->to] == level - 1 && distance[edge->from] == step - 1) {
                        distance[edge->from] = level;
                    }
                    if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->from] == level - 1
                        && distance[edge->to] == step - 1) {
                        distance[edge->to] = level;
                    }
                }
            }
            // Step along the paths, down from level, picking among the edges to that number at random by weight. An
            // edge without an animation is taken at once.
            StateEdge** candidates = (StateEdge**)AllocateBackMemory(graph->edgeCount * sizeof(StateEdge*));
            StateEdge* chosen;
            s32 i;
            for (;;) {
                s32 candidateCount = 0;
                for (j = 0; j < graph->edgeCount; j++) {
                    edge = &graph->edges[j];
                    if (distance[edge->to] == level && edge->from == current) {
                        candidates[candidateCount++] = edge;
                    } else if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->from] == level
                               && edge->to == current) {
                        candidates[candidateCount++] = edge;
                    }
                }
                f32 totalWeight = 0.0f;
                for (i = 0; i < candidateCount; i++) {
                    totalWeight += candidates[i]->weight;
                }
                // Bug: with weights that are all 0 no edge is picked, and candidates is read past its last one.
                f32 pick = RandomFloatInRange(0.0f, totalWeight);
                for (i = 0; i < candidateCount; i++) {
                    pick -= candidates[i]->weight;
                    if (pick < 0.0f) {
                        break;
                    }
                }
                chosen = candidates[i];
                if (chosen->anim) {
                    break;
                }
                if (chosen->from == current) {
                    NotifyStateWalkerChange(self, self->currentState, chosen->to);
                    self->currentState = current = chosen->to;
                } else {
                    NotifyStateWalkerChange(self, self->currentState, chosen->from);
                    self->currentState = current = chosen->from;
                }
                if (current == target) {
                    StartNextStateWalkerEdge(self);
                    PopBackMemoryMark();
                    return;
                }
                level--;
            }
            PlayStateWalkerEdge(self, chosen, current);
            goto done;
        }
    }
    StopStateWalkerEdge(self);
done:
    PopBackMemoryMark();
    CallStateWalkerListeners(self, OBJECT_NOTIFY_WALKER_EDGE_STARTED, self);
}

// Ends the walker's edge: the next state becomes the current one.
void CommitStateWalkerArrival(StateWalker* self)
{
    NotifyStateWalkerChange(self, self->currentState, self->nextState);
    self->currentState = self->nextState;
    self->nextState = STATE_WALKER_STATE_NONE;
}

// Goes on to the next edge when the animation of the walker's edge ends.
void HandleStateWalkerAnimationEnd(StateWalker* self, s32 kind, AnimationPlayer* player)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_ENDED && player == self->animationPlayer) {
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Moves the walker forward by dt seconds, over as many edges as that takes.
// Bug: an edge walked backward starts at its animation's end, so it takes no time here.
void AdvanceStateWalkerTime(StateWalker* self, f32 dt)
{
    while (self->animationPlayer) {
        AnimationPlayer* player = self->animationPlayer;
        f32 edgeTimeLeft = player->anim->length - player->time;
        if (dt < edgeTimeLeft) {
            SeekAnimationPlayer(player, ANIM_SEEK_RELATIVE, dt, 1.0f);
            break;
        }
        dt -= edgeTimeLeft;
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Sends a notification to the walker's object and to each of its listeners.
void CallStateWalkerListeners(StateWalker* self, s32 kind, void* arg)
{
    BaseObject* object = self->object;
    if (object) {
        object->desc->sendNotification(object, kind, arg);
    }
    // Read the next link before the call: a listener may remove itself.
    ObjectCallback* node = self->listeners;
    while (node) {
        ObjectCallback* next = node->next;
        node->fn(node->ctx, kind, arg);
        node = next;
    }
}

// Adds an object whose notification handler is called with each of the walker's notifications.
void AddStateWalkerListener(StateWalker* self, BaseObject* listener)
{
    AddCallbackNode(self->graph->world, &self->listeners, (NotificationFn)listener->desc->handleNotification, listener);
}

// Tells the graph's script that the walker moves between two states, given by index (STATE_WALKER_STATE_NONE for none).
void NotifyStateWalkerChange(StateWalker* self, s32 from, s32 to)
{
    void* args[3];
    s32 fromKey = GetStateKeyOrNone(self, from);
    s32 toKey = GetStateKeyOrNone(self, to);
    args[0] = &self;
    args[1] = &fromKey;
    args[2] = &toKey;
    TriggerScriptEvent(self->graph, SCRIPT_EVENT_STATE_CHANGED, 3, args);
}
