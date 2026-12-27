// SPDX-License-Identifier: CC0-1.0
// The animations (animation.h): reading them with their events, the players that run them, and what an event
// does to the objects of the scene.
#include "common.h"
#include "scalar_math.h"
#include "class_id.h"
#include "player_state.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "list_walk.h"
#include "placed_object.h"
#include "state_walker.h"
#include "element_stack.h"
#include "opening_credits.h"
#include "world.h"
#include "animation.h"
#include "pose_source.h"
#include "anim_curve.h"
#include "screen_fade.h"
#include "target_binding.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/object_finder.h"
#include "functions/player_command_queue.h"
#include "functions/game_progress.h"
#include "functions/activation_group.h"
#include "functions/opening_credits.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/transform_object.h"
#include "functions/level_exit.h"
#include "functions/camera_shot.h"
#include "functions/pad_input.h"
#include "functions/player.h"
#include "functions/point_object.h"
#include "functions/step_sequence.h"
#include "functions/object_list.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/slot_pool.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/screen_fade.h"
#include "aim_blend_grid.h"
#include "object_message.h"
#include "queued_call.h"
#include "effect_spawner.h"
#include "base_object.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/object_loading.h"
#include "functions/anim_curve.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/arccosine.h"
#include "functions/class_descriptors.h"
#include "functions/float_remainder.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "math_constants.h"
#include "state_graph.h"
#include "libm.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// The file has nothing to set up at startup.
void InitAnimationModule(void) {}

// Sets an animation up, its speed the same at every assist level.
void InitAnimation(Animation* self)
{
    InitObject(self);
    SetListLinkOffset(&self->players, offsetof(AnimationPlayer, animNext));
    self->assistSpeedCurve.Set(1.0f, 0.0f, 0.0f);
    self->assistSpeedLimits.Set(0.0f, 1.0f);
    self->assistSpeed = 1.0f;
}

// Reads a curve's keys, for a kind of curve that has any.
template <class T> static inline void ReadCurveKeys(T* curve, BufferedStream* stream)
{
    if (curve->vt->read) {
        curve->vt->read(curve, stream);
    }
}

// Reads a track: its target, then the curves its flags say it has, each its kind and then its keys. Returns the flags.
static inline s32 ReadAnimationTrack(AnimationTrack* track, BufferedStream* stream)
{
    track->targetId = ReadStreamS16(stream);
    s32 flags = ReadStreamS8(stream);
    if (flags & TRACK_STREAM_POSITION) {
        track->pos = CreatePositionCurve(ReadStreamS8(stream));
        ReadCurveKeys(track->pos, stream);
    }
    if (flags & TRACK_STREAM_ROTATION) {
        track->rot = CreateRotationCurve(ReadStreamS8(stream));
        ReadCurveKeys(track->rot, stream);
    }
    if (flags & TRACK_STREAM_SCALE) {
        track->scale = CreateScaleCurve(ReadStreamS8(stream));
        ReadCurveKeys(track->scale, stream);
    }
    if (flags & TRACK_STREAM_CHAIN_TWIST) {
        track->chainTwist = CreateScalarCurve(ReadStreamS8(stream));
        ReadCurveKeys(track->chainTwist, stream);
    }
    if (flags & TRACK_STREAM_MORPHS) {
        // A curve of weights for each morph; kind -1 leaves a morph without one
        track->morphCount = ReadStreamU8(stream);
        track->morphs = (ScalarCurve**)AllocateZeroedFrontMemory(track->morphCount * sizeof(ScalarCurve*));
        for (s32 j = 0; j < track->morphCount; j++) {
            s32 kind = ReadStreamS8(stream);
            if (kind != -1) {
                track->morphs[j] = CreateScalarCurve(kind);
                ReadCurveKeys(track->morphs[j], stream);
            }
        }
    }
    return flags;
}

// Reads an animation from the level data (docs/DISC.md, "Animations"): its subject, length and
// search roots, its tracks with their curves, its events and its properties. The track of the
// subject's own movement goes last, past the counted ones (rootMotionTrack).
void LoadAnimation(Animation* self, BufferedStream* stream)
{
    AnimationTrack* rootMotionTrack = NULL;
    // The subject's id, the length and the ids of the search roots
    self->subjectId = ReadStreamS16(stream);
    self->length = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
    self->searchRootCount = ReadStreamU16(stream);
    self->searchRootIds = (s32*)AllocateFrontMemory(self->searchRootCount * sizeof(s32));
    for (s32 i = 0; i < self->searchRootCount; i++) {
        self->searchRootIds[i] = ReadStreamS16(stream);
    }
    // The tracks
    self->trackCount = ReadStreamS8(stream);
    self->tracks = (AnimationTrack*)AllocateZeroedFrontMemory(self->trackCount * sizeof(AnimationTrack));
    for (s32 i = 0; i < self->trackCount; i++) {
        AnimationTrack* track = &self->tracks[i];
        s32 flags = ReadAnimationTrack(track, stream);
        if (flags & TRACK_STREAM_ROOT_MOTION) {
            rootMotionTrack = track;
        }
    }
    if (rootMotionTrack) {
        MakeRootMotionTrack(self, rootMotionTrack);
    }
    // The start, timed and end events, then the property records
    ReadAnimationEvents(self, stream, 0, &self->startEventCount, &self->startEvents);
    ReadAnimationEvents(self, stream, 1, &self->timedEventCount, &self->timedEvents);
    ReadAnimationEvents(self, stream, 0, &self->endEventCount, &self->endEvents);
    ReadPropertyRecords(self, stream);
}

// Reads the sound of a sound event, a choice of one id.
static inline void ReadSoundChoice(BufferedStream* stream, SoundChoice* choice)
{
    choice->ids[0] = ReadStreamS16(stream);
    choice->targetId = ReadStreamS16(stream);
    choice->nearRange = ReadStreamS32(stream);
    choice->farRange = ReadStreamS32(stream);
    choice->baseVolume = ReadStreamFloat(stream);
    choice->pitch = ReadStreamFloat(stream);
    choice->dopplerScale = ReadStreamFloat(stream);
    choice->count = 1;
    choice->lastIndex = 0;
}

// Reads the request of a fade that loads a level: the point to arrive at there, then the level's key.
static inline void ReadEventFade(BufferedStream* stream, AnimEvent* event)
{
    event->secondArg.fade = (FadeRequest*)AllocateZeroedFrontMemory(sizeof(FadeRequest));
    event->secondArg.fade->kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    event->secondArg.fade->arrivalPointId = ReadStreamS16(stream);
    event->secondArg.fade->arrivalScopeId = OBJECT_ID_NONE;
    event->secondArg.fade->flags = 0;
    event->secondArg.fade->key = (DiscFileKey*)AllocateZeroedFrontMemory(sizeof(DiscFileKey));
    ReadStreamBytes(stream, sizeof(DiscFileKey), (DiscFileKey*)event->secondArg.fade->key);
}

// Reads which object slows the player down as it falls behind its track, and at what distances.
static inline void ReadEventDrive(BufferedStream* stream, AnimEvent* event)
{
    event->firstArg.drive = (EventDrive*)AllocateZeroedFrontMemory(sizeof(EventDrive));
    event->firstArg.drive->objectId = ReadStreamS16(stream);
    event->firstArg.drive->nearDistance = ReadStreamFloat(stream);
    event->firstArg.drive->farDistance = ReadStreamFloat(stream);
}

// Reads which animation an event starts, on what object, from when and how fast.
static inline void ReadEventAnimationStart(BufferedStream* stream, AnimEvent* event)
{
    event->firstArg.animation = (EventAnimationStart*)AllocateZeroedFrontMemory(sizeof(EventAnimationStart));
    event->firstArg.animation->animationId = ReadStreamS16(stream);
    event->firstArg.animation->objectId = ReadStreamS16(stream);
    event->firstArg.animation->startTime = ReadStreamFloat(stream);
    event->firstArg.animation->speed = ReadStreamFloat(stream);
}

// Reads the spawn message an event sends.
static inline void ReadEventSpawnMessage(BufferedStream* stream, AnimEvent* event)
{
    event->firstArg.spawn = (EventSpawnMessage*)AllocateZeroedFrontMemory(sizeof(EventSpawnMessage));
    event->firstArg.spawn->spawnerId = ReadStreamS16(stream);
    event->firstArg.spawn->targetId = ReadStreamS16(stream);
    event->firstArg.spawn->linkedObjectId = ReadStreamS16(stream);
    event->firstArg.spawn->scale = ReadStreamFloat(stream);
}

// Reads one of an animation's event lists: a count, then for each event its kind, its time in a
// timed list, and the values its kind takes. Sounds at the same time are merged into one choice.
void ReadAnimationEvents(Animation* self, BufferedStream* stream, s32 timed, s32* count, AnimEvent** out)
{
    *count = ReadStreamS8(stream);
    *out = (AnimEvent*)AllocateZeroedFrontMemory(*count * sizeof(AnimEvent));
    for (s32 i = 0; i < *count; i++) {
        AnimEvent* event = &(*out)[i];
        // Each event: its kind, its time when the list is timed, and its kind's arguments
        event->kind = ReadStreamS8(stream);
        if (timed) {
            event->time.f = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
        }
        switch (event->kind) {
        case ANIM_EVENT_START_VOICE:
        case ANIM_EVENT_QUEUE_MOVIE:
            ReadOptionalDiscFileKey(stream, &event->firstArg.fileKey);
            break;
        case ANIM_EVENT_PLAY_SOUND: {
            SoundChoice choice;
            s32 merged = 0;
            ReadSoundChoice(stream, &choice);
            // The sound's id joins the nearest earlier sound event at the same time, and this event is dropped (dropped
            // too, without its id, when that one already holds six).
            // Bug: the time is read before j is tested, so a search that runs off the start of the list reads just
            // ahead of it. It ends there either way, so this does no harm.
            for (s32 j = i - 1;; j--) {
                AnimEvent* earlier = &(*out)[j];
                if (earlier->time.f != event->time.f || j < 0) {
                    break;
                }
                if (earlier->kind != ANIM_EVENT_PLAY_SOUND) {
                    continue;
                }
                // Drop this event: the next one is read into its slot
                (*count)--;
                i--;
                merged = 1;
                SoundChoice* joined = earlier->firstArg.sound;
                if (joined->count >= SOUND_CHOICE_ID_CAPACITY) {
                    break; // full: the id is lost
                }
                joined->ids[joined->count++] = choice.ids[0];
                break;
            }
            if (!merged) {
                event->firstArg.sound = (SoundChoice*)AllocateFrontMemory(sizeof(SoundChoice));
                *event->firstArg.sound = choice;
            }
            break;
        }
        case ANIM_EVENT_SET_TIME_AND_SPEED:
        case ANIM_EVENT_SET_TIME_AND_SPEED_ALT:
            event->firstArg.f = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
            event->secondArg.f = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_SCRIPTED_ON:
        case ANIM_EVENT_SCRIPTED_OFF:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamU8(stream);
            break;
        case ANIM_EVENT_SET_COLLIDER_ANCHORS:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.h.lo = ReadStreamS8(stream);
            event->secondArg.h.hi = ReadStreamS8(stream);
            break;
        case ANIM_EVENT_DRIVE_POSITION:
        case ANIM_EVENT_DRIVE_ROTATION:
            ReadEventDrive(stream, event);
            break;
        case ANIM_EVENT_SCREEN_FADE:
        case ANIM_EVENT_FADE_SKIP:
            event->firstArg.h.lo = ReadStreamS16(stream);
            ReadEventFade(stream, event);
            break;
        case ANIM_EVENT_LEVEL_EXIT:
            event->firstArg.i = ReadStreamU8(stream);
            event->secondArg.i = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_START_ANIMATION:
            ReadEventAnimationStart(stream, event);
            break;
        case ANIM_EVENT_VIBRATION:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->firstArg.h.hi = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_NOTIFY_OBJECT:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamS16(stream); // the value it is told
            break;
        case ANIM_EVENT_TRIGGER_STEP_SEQUENCE:
        case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
        case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER:
        case ANIM_EVENT_SELF_DRIVEN_ON:
        case ANIM_EVENT_SELF_DRIVEN_OFF:
        case ANIM_EVENT_UNDRIVE_POSITION:
        case ANIM_EVENT_UNDRIVE_ROTATION:
        case ANIM_EVENT_SCALE_ON:
        case ANIM_EVENT_SCALE_OFF:
        case ANIM_EVENT_MORPHS_ON:
        case ANIM_EVENT_MORPHS_OFF:
        case ANIM_EVENT_APPLY_TRACK_POSITION:
        case ANIM_EVENT_APPLY_TRACK_ROTATION:
        case ANIM_EVENT_MARKER:
        case ANIM_EVENT_OBJECT_CALLBACK:
        case ANIM_EVENT_BIND_PLAYER_COMMANDS:
            event->firstArg.i = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_SCRIPT_EVENT:
            event->firstArg.i = ReadStreamU16(stream);
            break;
        case ANIM_EVENT_SELECT_MORPH_PRESET:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamS16(stream); // the preset's key
            break;
        case ANIM_EVENT_DESTROY_STATE_WALKER:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_SEND_SPAWN_MESSAGE:
            ReadEventSpawnMessage(stream, event);
            break;
        case ANIM_EVENT_SHOW_OBJECT:
        case ANIM_EVENT_HIDE_OBJECT:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.f = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_CREATE_STATE_WALKER:
        case ANIM_EVENT_SHOW_CREDITS:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->firstArg.h.hi = ReadStreamS16(stream);
            event->secondArg.h.lo = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_POST_CREDIT_LINE:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->firstArg.h.hi = ReadStreamS16(stream);
#ifdef VERSION_EU
            // The caption's text id
            event->secondArg.i = ReadStreamS16(stream);
#else
            ReadStreamString(stream, &event->secondArg.caption);
#endif
            break;
        case ANIM_EVENT_SET_SPEED:
        case ANIM_EVENT_START_TIMER:
        case ANIM_EVENT_SET_WORLD_BRIGHTNESS:
        case ANIM_EVENT_SET_WORLD_BRIGHTNESS_TARGET:
            event->firstArg.f = ReadStreamFloat(stream);
            break;
        }
    }
}

// Copies an animation.
void CopyAnimation(Animation* self, Animation* src)
{
    CopyObjectData(self, src);
}

// Starts an animation: works out its players' speed factor for the level's assist level (which
// rises as the player fails), and plays it on its subject if it starts by itself.
void StartAnimation(Animation* self)
{
    StartObject(self);
    f32 speed = self->assistSpeedCurve.Eval(g_currentLevel->assistLevel);
    self->assistSpeed = ClampBetween(speed, self->assistSpeedLimits.lo, self->assistSpeedLimits.hi);
    if (self->autoStart) {
        AppendQueuedCallOnce(self->world, (QueuedCallFn)PlayAutoStartAnimation, self, 0, 0);
    }
}

// Plays an animation that starts by itself on its subject, if it has one, attached or not.
void PlayAutoStartAnimation(Animation* self)
{
    BaseObject* object;
    if (self->subjectId != OBJECT_ID_NONE) {
        object = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->subjectId, self);
        if (!object) {
            object = FindNearestObjectEvenUnattached(self, self->subjectId);
        }
    } else {
        object = NULL;
    }
    AnimationPlayer* player;
    CreateAnimationPlayerForObject(self, object, 0.0f, 1.0f, 0, &player);
}

// Returns the object at the top of an object's tree.
static inline PlacedObject* FindObjectRoot(PlacedObject* object)
{
    PlacedObject* root = object->root;
    if (!root) {
        root = object;
        while (root->parent) {
            root = root->parent;
        }
    }
    return root;
}

// Adds the root of a target's tree to the player's roots, once, while there is room.
static inline void AddAnimationPlayerRoot(AnimationPlayer* player, PlacedObject* target)
{
    PlacedObject* root = FindObjectRoot(target);
    if (!(root->flags & PLACED_FLAG_ROOT_TAKEN) && player->roots.count < ARRAY_COUNT(player->rootStore)) {
        root->flags |= PLACED_FLAG_ROOT_TAKEN;
        player->roots.objects[player->roots.count++] = root;
    }
}

// Sets how the target of a counted track follows it, in position and rotation, where the track has their curves.
static inline void ChooseTrackFollowModes(TrackPoseSource* follower, AnimationTrack* track, s32 flags)
{
    if (flags & ANIMATION_PLAYER_FOLLOW_CURVES) {
        follower->positionMode = follower->rotationMode = POSE_SOURCE_MODE_RAMP;
    } else {
        ChoosePoseSourceModes(follower);
    }
    if (!track->pos) {
        follower->positionMode = POSE_SOURCE_MODE_UNSET;
    }
    if (!track->rot && !track->chainTwist) {
        follower->rotationMode = POSE_SOURCE_MODE_UNSET;
    }
}

// Plays an animation for object from startTime. Each track drives the object bound to its target's
// id, else the nearest of that id to object (or to the animation), else one below the animation's
// search roots, else one out of the tree. The start events run at once.
void CreateAnimationPlayer(Animation* self, BaseObject* object, s32 bindingCount, TargetBinding* bindings, s32 flags,
                           AnimationPlayer** out, f32 startTime, f32 speed)
{
    World* world = self->world;
    AnimationPlayer* player = NewAnimationPlayer(world);
    if (out) {
        *out = player;
    }
    player->time = startTime;
    player->anim = self;
    player->object = object;
    player->speedScale = self->speedScale;
    SetAnimationPlayerSpeed(player, speed);
    AppendToList(&self->players, player);
    if (self->frameStepClock) {
        AppendToList(&world->stepClockAnimationPlayers, player);
    } else {
        AppendToList(&world->animationPlayers, player);
    }
    // The search roots, looked up around object (or the animation)
    PushBackMemoryMark();
    BaseObject* scope = object ? object : self;
    PlacedObject** searchRoots = (PlacedObject**)AllocateBackMemory(self->searchRootCount * sizeof(PlacedObject*));
    s32 i;
    for (i = 0; i < self->searchRootCount; i++) {
        searchRoots[i] = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, self->searchRootIds[i], scope);
    }
    // Each track, the root motion track too: its target, from the bindings, by id around scope, under
    // each search root, or out of the tree
    s32 count = self->trackCount + (self->rootMotionTrack != NULL);
    for (s32 k = 0; k < count; k++) {
        AnimationTrack* track = &self->tracks[k];
        s32 key = track->targetId;
        PlacedObject* target;
        s32 j;
        for (j = 0; j < bindingCount; j++) {
            if (key == bindings[j].key) {
                target = bindings[j].object;
                goto haveTarget;
            }
        }
        target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, key, scope);
        if (!target) {
            for (i = 0; i < self->searchRootCount; i++) {
                target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_DESCENDANTS, key, searchRoots[i]);
                if (target) {
                    break;
                }
            }
            if (!target) {
                target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, key, scope);
                if (!target) {
                    continue;
                }
            }
        }
    haveTarget:
        // A pose source by which the track poses the target; the root motion track gives only scale and
        // morphs, and needs none without them
        TrackPoseSource* follower = (TrackPoseSource*)CreateTrackPoseSource(target);
        follower->trackIndex = k;
        follower->player = player;
        follower->key = self->sortKey;
        if (k >= self->trackCount) {
            if (!track->scale && !track->morphs) {
                PushFreeSlot(&self->world->poseSourcePool, follower);
                continue;
            }
        } else {
            ChooseTrackFollowModes(follower, track, flags);
        }
        if (track->scale) {
            follower->scaleMode = POSE_SOURCE_MODE_SNAP;
        }
        if (track->morphs) {
            follower->morphMode = POSE_SOURCE_MODE_SNAP;
        }
        AppendToList(&player->followers, follower);
        InsertPoseSource(target, follower);
        AddAnimationPlayerRoot(player, target);
    }
    PopBackMemoryMark();
    // The roots start and freeze together from now on; then the start events
    for (s32 j = 0; j < player->roots.count; j++) {
        player->roots.objects[j]->flags &= ~PLACED_FLAG_ROOT_TAKEN;
    }
    RegisterActivationGroup(world, &player->roots);
    if (self->padSelect) {
        SetAnimationPlayerPadSelect(player, 1);
    }
    s32 stopRequested = 0;
    for (s32 e = 0; e < self->startEventCount; e++) {
        RunAnimationEvent(player, &self->startEvents[e], &stopRequested);
    }
    ApplyAnimationPlayerPoseSources(player, flags & ANIMATION_PLAYER_FORCE_POSES);
    if (flags & ANIMATION_PLAYER_SEEK_EVENTS) {
        RunSeekAnimationEvents(player, self, &stopRequested);
    } else {
        SeekAnimationEventCursor(player);
    }
    void* arg = &player;
    TriggerScriptEvent(self, SCRIPT_EVENT_ANIMATION_STARTED, 1, &arg);
}

// Plays an animation for object, its tracks' targets found by id; the player goes to *out.
void CreateAnimationPlayerForObject(Animation* self, BaseObject* object, f32 startTime, f32 speed, s32 flags,
                                    AnimationPlayer** out)
{
    CreateAnimationPlayer(self, object, 0, NULL, flags, out, startTime, speed);
}

// CreateAnimationPlayerForObject returning the player.
AnimationPlayer* NewAnimationPlayerForObject(Animation* self, BaseObject* object, f32 startTime, f32 speed, s32 flags)
{
    AnimationPlayer* player;
    CreateAnimationPlayer(self, object, 0, NULL, flags, &player, startTime, speed);
    return player;
}

// The animation's player that was started for object, or null.
AnimationPlayer* FindAnimationPlayerForObject(Animation* self, BaseObject* object)
{
    ListFrame frame;
    for (AnimationPlayer* player = (AnimationPlayer*)self->players.head; player; player = player->animNext) {
        if (player->object == object) {
            return player;
        }
    }
    return NULL;
}

// Seeks the animation's player for object, started first if there is none; the player goes to *out
// unless that is null.
void FindOrCreateAnimationPlayerAndSeek(Animation* self, BaseObject* object, s32 seekMode, s32 flags, AnimationPlayer** out,
                                        f32 time, f32 speed)
{
    AnimationPlayer* found;
    AnimationPlayer** player = out ? out : &found;
    found = FindAnimationPlayerForObject(self, object);
    if (found) {
        *player = found;
    } else {
        CreateAnimationPlayerForObject(self, object, 0.0f, 1.0f, flags, player);
    }
    SeekAnimationPlayer(*player, seekMode, time, speed);
}

// FindOrCreateAnimationPlayerAndSeek returning the player.
AnimationPlayer* FindOrCreateSeekedAnimationPlayer(Animation* self, BaseObject* object, s32 seekMode, s32 flags, f32 time,
                                                   f32 speed)
{
    AnimationPlayer* player;
    FindOrCreateAnimationPlayerAndSeek(self, object, seekMode, flags, &player, time, speed);
    return player;
}

// Stops the player in *out, if any, and starts one of anim, if any, in its place.
void ReplaceAnimationPlayer(Animation* anim, BaseObject* object, s32 flags, AnimationPlayer** out, f32 startTime, f32 speed)
{
    StopAndClearAnimationPlayer(out);
    if (anim) {
        CreateAnimationPlayerForObject(anim, object, startTime, speed, flags, out);
    }
}

// Whether one of the animation's timed events fades the screen.
s32 HasAnimationScreenFade(Animation* self)
{
    for (s32 i = 0; i < self->timedEventCount; i++) {
        if (self->timedEvents[i].kind == ANIM_EVENT_SCREEN_FADE) {
            return 1;
        }
    }
    return 0;
}

// The time at which the path the animation gives owner is nearest to a point: sampled every tenth
// of its length (at least 0.5 s), then refined. For an owner whose track has no position curve it is time 0,
// at the owner's position.
// Bug: an owner without a counted track, such as one moved by the root motion track, is read through a null track.
void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos,
                                  Vec4* outDir)
{
    Vec4 sampled;
    f32 limit = self->length;
    f32 step = MaxF(limit * 0.1f, 0.5f);
    // Without a position curve the owner stays where it is
    AnimationTrack* track = FindAnimationTrackForObject(self, owner);
    if (!track->pos) {
        if (outT) {
            *outT = 0.0f;
        }
        if (outPos) {
            *outPos = owner->pos;
        }
        if (outDir) {
            *outDir = g_zeroVector;
        }
        return;
    }
    // The best of start and of a sample every step from 0 up to, but not at, the length
    track->pos->vt->evaluate(track->pos, owner, start, 1.0f, 0, &sampled, NULL);
    f32 bestT = start;
    f32 t = 0.0f;
    f32 best = Vu0::DistanceSquared(sampled, *point);
    while (t < limit) {
        track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &sampled, NULL);
        f32 dist = Vu0::DistanceSquared(sampled, *point);
        if (dist < best) {
            best = dist;
            bestT = t;
        }
        t = MinF(limit, t + step);
    }
    RefineNearestAnimationPathTime(self->length, F32_MAX, track, owner, point, bestT, outT, outPos, outDir);
}

// The animation's first marker event with the key, or null.
AnimEvent* FindAnimationMarkerEvent(Animation* self, s32 key)
{
    s32 i;
    AnimEvent* event;
    for (i = 0; i < self->startEventCount; i++) {
        event = &self->startEvents[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    for (i = 0; i < self->timedEventCount; i++) {
        event = &self->timedEvents[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    for (i = 0; i < self->endEventCount; i++) {
        event = &self->endEvents[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    return NULL;
}

// The time of the animation's marker with the key, or 0.
f32 GetAnimationMarkerTime(Animation* self, s32 key)
{
    AnimEvent* marker = FindAnimationMarkerEvent(self, key);
    return marker ? marker->time.f : 0.0f;
}

// The counted track of the animation that poses the object, or null.
AnimationTrack* FindAnimationTrackForObject(Animation* self, BaseObject* object)
{
    for (s32 i = 0; i < self->trackCount; i++) {
        AnimationTrack* track = &self->tracks[i];
        if (MatchesObjectId(object, track->targetId)) {
            return track;
        }
    }
    return NULL;
}

// An object's frame in another's: its position and rotation, and how both change.
struct MotionFrame {
    Vec4 pos;
    Vec4 vel;
    Vec4 spin;
    Mat3 rot;
};

// Writes one entry of a chain's frames, each part where it is asked for.
static inline void StoreChainFrame(s32 depth, const MotionFrame& frame, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    if (pos) {
        pos[depth] = frame.pos;
    }
    if (rot) {
        rot[depth] = frame.rot;
    }
    if (vel) {
        vel[depth] = frame.vel;
    }
    if (spin) {
        spin[depth] = frame.spin;
    }
}

// AccumulateFrameChain with the poses an animation gives at time t, played at a speed: an object no track
// poses keeps its current one, and objects that follow another are left out.
void SampleAnimationFrameChain(Animation* self, f32 t, f32 speed, PlacedObject* object, PlacedObject* top, s32 depthCount,
                               Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    typedef Vu0::Vec Vec;
    PlacedObject* chain[16];
    MotionFrame frame;
    MotionFrame local;
    Mat3 nextRot;
    f32 curveSpeed = speed * (self->speedScale * self->assistSpeed);
    // The chain from the object up to top, without the objects that follow others
    // Bug: nothing checks the room, so an object more than 16 below top is written past the end of chain.
    s32 depth = 0;
    while (object != top) {
        if (!object->linkRecord || !(object->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
            chain[depth++] = object;
        }
        object = object->parent;
    }
    // The depths above the chain get top's own frame
    frame.pos = g_zeroVector;
    frame.rot = g_identityMatrix;
    frame.vel = g_zeroVector;
    frame.spin = g_zeroVector;
    while (depth < depthCount) {
        depthCount--;
        StoreChainFrame(depthCount, frame, pos, rot, vel, spin);
    }
    // Then down the chain from top: each object's pose from its track (or its current one), composed
    // into the frame of the ones above
    for (depth--; depth >= 0; depth--) {
        object = chain[depth];
        AnimationTrack* track = FindAnimationTrackForObject(self, object);
        PositionCurve* positionCurve;
        RotationCurve* rotationCurve;
        if (track) {
            positionCurve = track->pos;
            rotationCurve = track->rot;
        } else {
            positionCurve = NULL;
            rotationCurve = NULL;
        }
        if (pos || vel) {
            if (positionCurve) {
                positionCurve->vt->evaluate(positionCurve, object, t, curveSpeed, 0, &local.pos, &local.vel);
            } else {
                local.pos = object->pos;
                local.vel = object->velocity;
            }
        }
        if (rotationCurve) {
            rotationCurve->vt->evaluate(rotationCurve, object, t, curveSpeed, 0, &local.rot, &local.spin);
        } else {
            local.rot = object->rot;
            local.spin = object->spin;
        }
        if (pos || vel) {
            Vec4 offset;
            Vu0::Q(offset) = Vu0::RotateXyz(frame.rot, Vec::Of(local.pos)).q;
            Vu0::Q(frame.pos) = Vu0::Add(Vec::Of(frame.pos), Vec::Of(offset)).q;
            if (vel) {
                Vec4 rotatedVel;
                Vec4 spinVel;
                Vu0::Q(rotatedVel) = Vu0::Rotate(frame.rot, Vec::Of(local.vel)).q;
                Vu0::Q(frame.vel) = Vu0::Add(Vec::Of(frame.vel), Vec::Of(rotatedVel)).q;
                Vu0::Q(spinVel) = Vu0::Cross(Vec::Of(frame.spin), Vec::Of(offset)).q;
                Vu0::Q(frame.vel) = Vu0::Add(Vec::Of(frame.vel), Vec::Of(spinVel)).q;
            }
        }
        if (spin || vel) {
            Vec4 rotatedSpin;
            Vu0::Q(rotatedSpin) = Vu0::Rotate(frame.rot, Vec::Of(local.spin)).q;
            Vu0::Q(frame.spin) = Vu0::Add(Vec::Of(frame.spin), Vec::Of(rotatedSpin)).q;
        }
        // The object's rotation in top's frame
        nextRot = MulRotation(frame.rot, local.rot);
        frame.rot = nextRot;
        if (depth < depthCount) {
            StoreChainFrame(depth, frame, pos, rot, vel, spin);
        }
    }
}

// The objects the animation's object callback events name, looked up from scope: their number, and an
// array of them in back memory. Either output may be null.
void GatherAnimationEventObjects(Animation* self, BaseObject* scope, s32* outCount, BaseObject*** outObjects)
{
    s32 found = 0;
    s32 i;
    for (i = 0; i < self->timedEventCount; i++) {
        if (self->timedEvents[i].kind == ANIM_EVENT_OBJECT_CALLBACK) {
            found++;
        }
    }
    if (outCount) {
        *outCount = found;
    }
    // Then look each one's object up
    if (outObjects) {
        BaseObject** objects = (BaseObject**)AllocateBackMemory(found * sizeof(BaseObject*));
        *outObjects = objects;
        s32 count = 0;
        for (i = 0; i < self->timedEventCount; i++) {
            AnimEvent* event = &self->timedEvents[i];
            if (event->kind == ANIM_EVENT_OBJECT_CALLBACK) {
                objects[count++] = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                         event->firstArg.i, scope);
            }
        }
    }
}

// Moves a track past the animation's counted tracks, as its rootMotionTrack: players take only its scale and
// morph weights, and the object's own movement reads its position and rotation.
void MakeRootMotionTrack(Animation* self, AnimationTrack* track)
{
    AnimationTrack moved = *track;
    s32 index = track - self->tracks;
    self->trackCount--;
    if (index < self->trackCount) {
        MoveMemory(track, track + 1, (self->trackCount - index) * sizeof(AnimationTrack));
    }
    track = &self->tracks[self->trackCount];
    *track = moved;
    self->rootMotionTrack = track;
}

// Makes the object's track the animation's rootMotionTrack, unless it has one.
void MakeObjectRootMotionTrack(Animation* self, BaseObject* owner)
{
    if (!self->rootMotionTrack) {
        AnimationTrack* track = FindAnimationTrackForObject(self, owner);
        if (track) {
            MakeRootMotionTrack(self, track);
        }
    }
}

// Loading a blend animation does nothing: they are made by code (BuildCombinedBlendAnimation).
void SkipBlendAnimationLoad(BlendAnimation* self, BufferedStream* stream) {}

// Starting one does nothing.
void SkipBlendAnimationStart() {}

// Copying one does nothing.
void SkipBlendAnimationCopy(BlendAnimation* self, BlendAnimation* src) {}

// Takes an animation player from the world's pool.
AnimationPlayer* NewAnimationPlayer(World* world)
{
    AnimationPlayer* player = (AnimationPlayer*)PopZeroedFreeSlot(&world->animationPlayerPool);
    player->desc = &g_animationPlayerClass;
    SetListLinkOffset(&player->followers, offsetof(TrackPoseSource, playerLink));
    player->roots.objects = player->rootStore;
    return player;
}

// Sets whether the player keeps the pad from play while the animation runs: it takes or drops a hold on
// PAD_SELECT_SCENE.
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 on)
{
    if (on == self->padSelect) {
        return;
    }
    if (on) {
        AcquirePadSelectFlag(g_currentWorld);
    } else {
        ReleasePadSelectFlag(g_currentWorld);
    }
    self->padSelect = on;
}

// Moves the player's event cursor to its time: the first event not before it, or playing backwards
// the one after the last event not after it.
void SeekAnimationEventCursor(AnimationPlayer* self)
{
    Animation* anim = self->anim;
    s32 i;
    if (anim->timedEventCount == 0) {
        return;
    }
    if (self->speed >= 0.0f) {
        i = 0;
        if (anim->timedEventCount > 0) {
            AnimEvent* events = anim->timedEvents;
            for (i = 0; i < anim->timedEventCount; i++) {
                if (events[i].time.f >= self->time) {
                    break;
                }
            }
        }
        self->nextEventIndex = i;
    } else {
        for (i = anim->timedEventCount - 1; i >= 0; i--) {
            AnimEvent* event = &anim->timedEvents[i];
            if (event->time.f <= self->time) {
                break;
            }
        }
        self->nextEventIndex = i + 1;
    }
}

// The pose source in the player's list whose owner matches the id, or null.
TrackPoseSource* FindAnimationPlayerPoseSource(AnimationPlayer* self, s32 ownerId)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        if (MatchesObjectId(follower->owner, ownerId)) {
            return follower;
        }
    }
    return NULL;
}

// Returns the object from which most ids of a player's events are looked up: the one it plays on, or the animation
// without one.
static inline BaseObject* GetEventScope(AnimationPlayer* self)
{
    return self->object ? self->object : self->anim;
}

// The same, for where the animation is at hand.
static inline BaseObject* GetEventScope(AnimationPlayer* self, Animation* anim)
{
    return self->object ? self->object : anim;
}

// Returns the object an event names by an id, the nearest to scope, attached or not, or null.
static inline BaseObject* FindEventObject(World* world, BaseObject* scope, s32 id)
{
    return FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, id, scope);
}

// Whether an event of an on/off pair turns its thing on. Passed backwards, each of the two does the other's work.
static inline s32 TurnsEventOn(AnimEvent* event, s32 onKind, s32 reversed)
{
    s32 on = event->kind == onKind;
    if (reversed) {
        on = !on;
    }
    return on;
}

// Returns one of a sound event's sounds, at random but never the last one again when there are more.
static inline s32 ChooseEventSound(AnimEvent* event)
{
    s32 index;
    if (event->firstArg.sound->count < 2) {
        index = 0;
    } else {
        s32 skip = RandomIntInRange(0, event->firstArg.sound->count - 2);
        index = (event->firstArg.sound->lastIndex + skip + 1) % event->firstArg.sound->count;
        event->firstArg.sound->lastIndex = index;
    }
    return event->firstArg.sound->ids[index];
}

// Plays a sound event from its object, or without a place in the scene when there is no object. The player keeps
// hold of a looping sound, and starts no second one.
static inline void PlayEventSound(AnimationPlayer* self, World* world, AnimEvent* event)
{
    s32 soundId = ChooseEventSound(event);
    if (soundId == SOUND_EFFECT_NONE) {
        return;
    }
    s32 looping = IsSoundEntryLooping(soundId);
    if (self->sound && looping) {
        return;
    }
    BaseObject* target;
    if (event->firstArg.sound->targetId != OBJECT_ID_NONE) {
        target = FindEventObject(world, GetEventScope(self), event->firstArg.sound->targetId);
    } else {
        target = self->object;
    }
    if (target) {
        StartSoundEffect(soundId, looping ? &self->sound : NULL, (PlacedObject*)target, NULL,
                         (f32)event->firstArg.sound->farRange, (f32)event->firstArg.sound->nearRange,
                         event->firstArg.sound->baseVolume, event->firstArg.sound->pitch,
                         event->firstArg.sound->dopplerScale, NULL, NULL);
        if (looping && self->sound) {
            target->desc->sendNotification(target, OBJECT_NOTIFY_SOUND_STARTED, self->sound);
        }
    } else {
        PlaySoundEffectWithHandle(soundId, looping ? &self->sound : NULL);
    }
}

// Shows or hides an object, at once or fading over some seconds.
static inline void ShowEventObject(PlacedObject* target, s32 show, f32 fadeSeconds)
{
    if (fadeSeconds != 0.0f) {
        if (show) {
            FadeInPlacedObject(target, fadeSeconds);
        } else {
            FadeOutPlacedObject(target, fadeSeconds);
        }
    } else if (show) {
        target->desc->addToParent(target);
    } else {
        target->desc->removeFromParent(target);
    }
}

// Sets the modes of a collider's anchors as an event says.
static inline void SetEventColliderAnchors(AnimationPlayer* self, World* world, AnimEvent* event)
{
    BaseObject* scope = GetEventScope(self);
    Collider* target = (Collider*)FindEventObject(world, scope, event->firstArg.i);
    if (target) {
        // A negative mode keeps the anchor's own
        s32 linear = event->secondArg.h.lo < 0 ? target->linearAnchor.mode : event->secondArg.h.lo;
        s32 angular = event->secondArg.h.hi < 0 ? target->angularAnchor.mode : event->secondArg.h.hi;
        SetColliderAnchors(target, linear, NULL, angular, NULL);
    }
}

// Starts or ends the slowing of the player by the distance of an object from its track, in position or in rotation. The
// player goes on watching the object while either is left.
static inline void SetDriveFalloff(AnimationPlayer* self, AnimEvent* event)
{
    s32 key;
    if (event->kind == ANIM_EVENT_DRIVE_POSITION || event->kind == ANIM_EVENT_DRIVE_ROTATION) {
        key = event->firstArg.drive->objectId;
    } else {
        key = event->firstArg.i;
    }
    TrackPoseSource* source = FindAnimationPlayerPoseSource(self, key);
    if (!source) {
        return;
    }
    switch (event->kind) {
    case ANIM_EVENT_DRIVE_POSITION:
        self->driven = source;
        self->positionFalloff = event;
        break;
    case ANIM_EVENT_UNDRIVE_POSITION:
        self->positionFalloff = NULL;
        if (!self->rotationFalloff) {
            self->driven = NULL;
        }
        break;
    case ANIM_EVENT_DRIVE_ROTATION:
        self->driven = source;
        self->rotationFalloff = event;
        break;
    case ANIM_EVENT_UNDRIVE_ROTATION:
        self->rotationFalloff = NULL;
        if (!self->positionFalloff) {
            self->driven = NULL;
        }
        break;
    }
}

// Plays the animation an event names, on the object it names if any. Both are looked up from the animation's parent.
static inline void StartEventAnimation(Animation* anim, World* world, AnimEvent* event)
{
    Animation* started = (Animation*)FindNearestObjectById(world, event->firstArg.animation->animationId, anim->parent);
    BaseObject* object;
    if (event->firstArg.animation->objectId != OBJECT_ID_NONE) {
        object = FindNearestObjectById(anim->world, event->firstArg.animation->objectId, anim->parent);
    } else {
        object = NULL;
    }
    if (started) {
        CreateAnimationPlayerForObject(started, object, event->firstArg.animation->startTime,
                                       event->firstArg.animation->speed, 0, NULL);
    }
}

// Has the pose source an event names give its track's scale or morph weights, or stop giving them. When that changes
// something, the object chooses its pose sources again.
static inline void SetEventTrackPart(AnimationPlayer* self, Animation* anim, AnimEvent* event)
{
    TrackPoseSource* source = FindAnimationPlayerPoseSource(self, event->firstArg.i);
    s32 changed = 0;
    if (source) {
        AnimationTrack* track = &anim->tracks[source->trackIndex];
        switch (event->kind) {
        case ANIM_EVENT_SCALE_ON:
            if (track->scale) {
                changed = source->scaleMode == POSE_SOURCE_MODE_UNSET || source->scaleMode == POSE_SOURCE_MODE_END_OF_CHAIN;
                source->scaleMode = POSE_SOURCE_MODE_SNAP;
            }
            break;
        case ANIM_EVENT_SCALE_OFF:
            if (track->scale) {
                changed = source->scaleMode != POSE_SOURCE_MODE_UNSET;
                source->scaleMode = POSE_SOURCE_MODE_UNSET;
            }
            break;
        case ANIM_EVENT_MORPHS_ON:
            if (track->morphs) {
                changed = source->morphMode == POSE_SOURCE_MODE_UNSET || source->morphMode == POSE_SOURCE_MODE_END_OF_CHAIN;
                source->morphMode = POSE_SOURCE_MODE_SNAP;
            }
            break;
        case ANIM_EVENT_MORPHS_OFF:
            if (track->morphs) {
                changed = source->morphMode != POSE_SOURCE_MODE_UNSET;
                source->morphMode = POSE_SOURCE_MODE_UNSET;
            }
            break;
        }
    }
    if (changed) {
        source->owner->descriptor()->chooseActivePoseSources(source->owner);
    }
}

// Sends an event's value to the object it names, or to the player's own.
static inline void NotifyEventObject(AnimationPlayer* self, World* world, AnimEvent* event)
{
    BaseObject* target;
    if (event->firstArg.i == OBJECT_ID_NONE) {
        target = self->object;
    } else {
        target = FindNearestObjectById(world, event->firstArg.i, self->object);
    }
    if (!target) {
        return;
    }
    ObjectNotice notice;
    notice.value = event->secondArg.i;
    notice.player = self;
    target->desc->sendNotification(target, OBJECT_NOTIFY_ANIMATION_MESSAGE, &notice);
}

// Sends an object toward a state of a state graph, with a new walker if the graph has none for it.
static inline void StartEventStateWalker(AnimationPlayer* self, World* world, AnimEvent* event)
{
    BaseObject* scope = GetEventScope(self);
    StateGraph* graph = (StateGraph*)FindEventObject(world, scope, event->firstArg.h.lo);
    if (!graph) {
        return;
    }
    BaseObject* walked = FindEventObject(world, scope, event->firstArg.h.hi);
    StateWalker* walker = FindStateWalkerForObject(graph, walked);
    if (!walker) {
        walker = CreateStateWalker(graph, walked, event->secondArg.h.lo, ANIMATION_PLAYER_FOLLOW_CURVES);
    }
    SetStateWalkerTarget(walker, event->secondArg.h.lo);
}

// Ends the walk of an object through a state graph, if it is on one.
static inline void EndEventStateWalker(AnimationPlayer* self, World* world, AnimEvent* event)
{
    StateWalker* walker = NULL;
    BaseObject* scope = GetEventScope(self);
    StateGraph* graph = (StateGraph*)FindNearestObjectById(world, event->firstArg.i, scope);
    if (graph) {
        walker = FindStateWalkerForObject(graph, FindNearestObjectById(world, event->secondArg.i, scope));
    }
    if (walker) {
        DestroyStateWalker(walker);
    }
}

// Gives a spawn message its target: a placed object itself, or the point where another object is.
static inline void SetSpawnMessageTarget(ObjectMessage* message, BaseObject* target)
{
    if (IsObjectOfKind(target, CLASS_PLACED_OBJECT)) {
        message->owner = (PlacedObject*)target;
        message->flags |= SPAWN_MESSAGE_TARGET;
    } else if (IsObjectOfKind(target, CLASS_POINT_OBJECT)) {
        message->flags |= SPAWN_MESSAGE_POINT;
        ConvertPositionToWorld(target, &message->point);
    } else if (IsObjectOfKind(target, CLASS_TRANSFORM_OBJECT)) {
        message->flags |= SPAWN_MESSAGE_POINT;
        GetObjectWorldPosition(target, &message->point);
    }
}

// Has an effect spawner spawn as an event says: at the event's target, or without one at the spawner's parent, or at
// the spawner itself when it has no parent in the scene.
static inline void SendEventSpawnMessage(World* world, EventSpawnMessage* spawn, BaseObject* scope)
{
    BaseObject* spawner = FindEventObject(world, scope, spawn->spawnerId);
    if (!spawner) {
        return;
    }
    ObjectMessage message;
    message.flags = 0;
    if (spawn->targetId != OBJECT_ID_NONE) {
        BaseObject* target = FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, spawn->targetId, scope);
        if (target) {
            SetSpawnMessageTarget(&message, target);
        }
    }
    if (!message.flags) {
        if (spawner->parent && IsObjectAttached(spawner->parent)) {
            message.flags |= SPAWN_MESSAGE_TARGET;
            message.owner = spawner->parent;
        } else {
            message.flags |= SPAWN_MESSAGE_POINT;
            GetObjectWorldPosition(spawner, &message.point);
        }
    }
    if (spawn->linkedObjectId != OBJECT_ID_NONE) {
        Collider* linked = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, spawn->linkedObjectId, scope);
        if (linked) {
            message.linkedObject = linked;
            message.flags |= SPAWN_MESSAGE_LINKED_OBJECT;
        }
    }
    if (spawn->scale != 1.0f) {
        message.flags |= SPAWN_MESSAGE_SCALE | SPAWN_MESSAGE_EFFECT_SCALE;
        message.scale = spawn->scale;
    }
    spawner->desc->receiveMessage(spawner, &message);
}

// Has the object an event names steer after its track itself, or no longer.
static inline void SetEventSelfDriven(AnimationPlayer* self, AnimEvent* event, s32 reversed)
{
    TrackPoseSource* source = FindAnimationPlayerPoseSource(self, event->firstArg.i);
    if (source) {
        // The same rule as TurnsEventOn.
        if ((event->kind == ANIM_EVENT_SELF_DRIVEN_ON) == !reversed) {
            source->positionMode = source->rotationMode = POSE_SOURCE_MODE_SELF_DRIVEN;
        } else {
            ChoosePoseSourceModes(source);
        }
    }
}

// Tells the player's object and listeners of a marker.
static inline void NotifyEventMarker(AnimationPlayer* self, AnimEvent* event)
{
    ObjectNotice notice;
    notice.time = event->time.f;
    notice.code = event->firstArg.i;
    notice.player = self;
    NotifyAnimationPlayerCallbacks(self, OBJECT_NOTIFY_ANIMATION_MARKER, &notice);
}

// Starts or stops the view of the camera shot an event names.
static inline void SetEventCameraShot(AnimationPlayer* self, World* world, AnimEvent* event, s32 reversed)
{
    s32 push = TurnsEventOn(event, ANIM_EVENT_PUSH_CAMERA_CONTROLLER, reversed);
    CameraShot* shot = (CameraShot*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, event->firstArg.i, self->anim);
    if (shot) {
        if (push) {
            StartCameraShotView(shot);
        } else {
            StopCameraShotView(shot);
        }
    }
}

// Hands Sly over to the animation, and poses the animation's objects at once if the event asks for that; or gives him
// back to the pad.
static inline void SetEventScripted(AnimationPlayer* self, AnimEvent* event, s32 scripted)
{
    SetPlayerScripted(g_player, scripted);
    if (scripted && event->secondArg.i) {
        ApplyAnimationPlayerPoseSources(self, 1);
    }
}

// Runs one event of the animation (AnimEventKind says what each does). Most ids are looked up from the
// player's object, or from the animation without one. Some of the paired kinds do the opposite when
// passed backwards. *stop is set to 1 when the player must not run further events.
void RunAnimationEvent(AnimationPlayer* self, AnimEvent* event, s32* stop)
{
    Animation* anim = self->anim;
    World* world = anim->world;

    s32 reversed = self->speed < 0.0f && event >= anim->timedEvents && event < &anim->timedEvents[anim->timedEventCount];
    switch (event->kind) {
    case ANIM_EVENT_WAIT_FOR_VOICE:
        if (CheckStreamVoicePending()) {
            self->time = ClampBetween(event->time.f, 0.0f, anim->length);
            self->nextEventIndex--;
            *stop = 1;
        }
        break;
    case ANIM_EVENT_START_VOICE:
        StartStreamVoice(event->firstArg.fileKey);
        break;
    case ANIM_EVENT_STOP_VOICE:
        StopStreamVoice();
        break;
    case ANIM_EVENT_PLAY_SOUND:
        PlayEventSound(self, world, event);
        break;
    case ANIM_EVENT_STOP_SOUND:
        if (self->sound) {
            EndPlayingSound(self->sound, 0);
        }
        break;
    case ANIM_EVENT_RESTORE_MUSIC:
        RestoreLevelMusic();
        break;
    case ANIM_EVENT_SILENCE_MUSIC:
        SilenceLevelMusic();
        break;
    case ANIM_EVENT_HOLD_AT_TIME:
        self->time = ClampBetween(event->time.f, 0.0f, anim->length);
        self->speed = 0.0f;
        break;
    case ANIM_EVENT_SET_TIME_AND_SPEED:
    case ANIM_EVENT_SET_TIME_AND_SPEED_ALT:
        self->time = event->firstArg.f;
        SetAnimationPlayerSpeed(self, event->secondArg.f);
        SeekAnimationEventCursor(self);
        UnsettleAnimationPlayerPoseSources(self);
        break;
    case ANIM_EVENT_SET_SPEED:
        SetAnimationPlayerSpeed(self, event->firstArg.f);
        break;
    case ANIM_EVENT_TRIGGER_STEP_SEQUENCE: {
        StepSequence* sequence = (StepSequence*)FindEventObject(world, GetEventScope(self, anim), event->firstArg.i);
        if (sequence) {
            TriggerStepSequence(sequence);
        }
        break;
    }
    case ANIM_EVENT_STOP_PLAYER:
        StopAnimationPlayer(self);
        *stop = 1;
        break;
    case ANIM_EVENT_SHOW_OBJECT:
    case ANIM_EVENT_HIDE_OBJECT: {
        s32 show = TurnsEventOn(event, ANIM_EVENT_SHOW_OBJECT, reversed);
        PlacedObject* target = (PlacedObject*)FindEventObject(world, GetEventScope(self, anim), event->firstArg.i);
        if (target) {
            ShowEventObject(target, show, event->secondArg.f);
        }
        break;
    }
    case ANIM_EVENT_SET_COLLIDER_ANCHORS:
        SetEventColliderAnchors(self, world, event);
        break;
    case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
    case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER:
        SetEventCameraShot(self, world, event, reversed);
        break;
    case ANIM_EVENT_PAD_SELECT_ON:
    case ANIM_EVENT_PAD_SELECT_OFF:
        SetAnimationPlayerPadSelect(self, TurnsEventOn(event, ANIM_EVENT_PAD_SELECT_ON, reversed));
        break;
    case ANIM_EVENT_SCRIPTED_ON:
    case ANIM_EVENT_SCRIPTED_OFF:
        SetEventScripted(self, event, TurnsEventOn(event, ANIM_EVENT_SCRIPTED_ON, reversed));
        break;
    case ANIM_EVENT_SELF_DRIVEN_ON:
    case ANIM_EVENT_SELF_DRIVEN_OFF:
        SetEventSelfDriven(self, event, reversed);
        break;
    case ANIM_EVENT_DRIVE_POSITION:
    case ANIM_EVENT_UNDRIVE_POSITION:
    case ANIM_EVENT_DRIVE_ROTATION:
    case ANIM_EVENT_UNDRIVE_ROTATION:
        SetDriveFalloff(self, event);
        break;
    case ANIM_EVENT_SCREEN_FADE:
        StartScreenFade(&g_screenFade, event->secondArg.fade, event->firstArg.h.lo);
        break;
    case ANIM_EVENT_FADE_SKIP:
        SetFadeSkipRequest(&g_screenFade, event->secondArg.fade, event->firstArg.h.lo);
        break;
    case ANIM_EVENT_LEVEL_EXIT:
        // Not from an episode's first level while Sly is still collecting its key
        if (g_player && g_player->state == PLAYER_STATE_KEY_SCENE && g_player->subState == PLAYER_SUBSTATE_KEY_COLLECTED
            && g_currentLevel == g_currentEpisode->levels) {
            return;
        }
        BeginLevelExit(event->firstArg.i, event->secondArg.i);
        break;
    case ANIM_EVENT_START_TIMER:
        ShowTimer(&g_timerElement, event->firstArg.f);
        StartTimerCounting(&g_timerElement);
        break;
    case ANIM_EVENT_STOP_TIMER:
        StopTimer(&g_timerElement);
        break;
    case ANIM_EVENT_START_ANIMATION:
        StartEventAnimation(anim, world, event);
        break;
    case ANIM_EVENT_SCALE_ON:
    case ANIM_EVENT_SCALE_OFF:
    case ANIM_EVENT_MORPHS_ON:
    case ANIM_EVENT_MORPHS_OFF:
        SetEventTrackPart(self, anim, event);
        break;
    case ANIM_EVENT_APPLY_TRACK_POSITION:
    case ANIM_EVENT_APPLY_TRACK_ROTATION: {
        TrackPoseSource* source = FindAnimationPlayerPoseSource(self, event->firstArg.i);
        if (!source) {
            break;
        }
        AnimationTrack* track = &anim->tracks[source->trackIndex];
        PlacedObject* object = source->owner;
        if (event->kind == ANIM_EVENT_APPLY_TRACK_POSITION) {
            Vec4 position;
            Vec4 velocity;
            track->pos->vt->evaluate(track->pos, object, event->time.f, self->speed, 0, &position, &velocity);
            object->descriptor()->setPosition(object, &position);
            object->descriptor()->setVelocity(object, &velocity);
        } else {
            Mat3 rotation;
            Vec4 spin;
            track->rot->vt->evaluate(track->rot, object, event->time.f, self->speed, 0, &rotation, &spin);
            object->descriptor()->setRotation(object, &rotation);
            object->descriptor()->setSpin(object, &spin);
        }
        break;
    }
    case ANIM_EVENT_VIBRATION:
        StartPadRecordPattern(&g_padRecord, event->firstArg.h.hi, (f32)event->firstArg.h.lo * ANIMATION_SECONDS_PER_TICK);
        break;
    case ANIM_EVENT_NOTIFY_OBJECT:
        NotifyEventObject(self, world, event);
        break;
    case ANIM_EVENT_MARKER:
        NotifyEventMarker(self, event);
        break;
    case ANIM_EVENT_SCRIPT_EVENT: {
        void* args[2];
        args[0] = &self;
        args[1] = &event->firstArg;
        TriggerScriptEvent(self->anim, SCRIPT_EVENT_ANIMATION_SCRIPT, 2, args);
        break;
    }
    case ANIM_EVENT_OBJECT_CALLBACK: {
        if (!self->object) {
            break;
        }
        BaseObject* target = FindEventObject(world, self->object, event->firstArg.i);
        if (!target) {
            break;
        }
        ObjectNotice notice;
        notice.reached = (PlacedObject*)target;
        notice.eventTime = event->time.f;
        notice.player = self;
        NotifyAnimationPlayerCallbacks(self, OBJECT_NOTIFY_ANIMATION_OBJECT, &notice);
        break;
    }
    case ANIM_EVENT_SELECT_MORPH_PRESET: {
        PlacedObject* target = (PlacedObject*)FindEventObject(world, self->object, event->firstArg.i);
        if (target) {
            SelectMorphPreset(target, event->secondArg.i);
        }
        break;
    }
    case ANIM_EVENT_CREATE_STATE_WALKER:
        StartEventStateWalker(self, world, event);
        break;
    case ANIM_EVENT_DESTROY_STATE_WALKER:
        EndEventStateWalker(self, world, event);
        break;
    case ANIM_EVENT_SEND_SPAWN_MESSAGE:
        SendEventSpawnMessage(world, event->firstArg.spawn, GetEventScope(self, anim));
        break;
    case ANIM_EVENT_SHOW_LETTERBOX:
        ShowLetterbox(world);
        break;
    case ANIM_EVENT_HIDE_LETTERBOX:
        HideLetterbox(world);
        break;
    case ANIM_EVENT_QUEUE_MOVIE:
        QueueMovie(&g_moviePlayer, event->firstArg.fileKey);
        break;
    case ANIM_EVENT_SHOW_CREDITS:
        g_openingCredits.vt->setClock(&g_openingCredits, &self->time);
        ShowOpeningCredits(&g_openingCredits, event->secondArg.h.lo, (f32)event->firstArg.h.lo, (f32)event->firstArg.h.hi);
        break;
    case ANIM_EVENT_HIDE_CREDITS:
        g_openingCredits.vt->setClock(&g_openingCredits, NULL);
        HideOpeningCredits(&g_openingCredits);
        break;
    case ANIM_EVENT_POST_CREDIT_LINE:
        PostOpeningCreditsLine(&g_openingCredits, event->firstArg.h.lo, event->secondArg.caption,
                               (f32)event->firstArg.h.hi / 256.0f);
        break;
    case ANIM_EVENT_ENTER_MEMORY_CARD_CHECK:
        g_elementStack.resumeState = ELEMENT_STACK_MEMORY_CARD;
        SetElementStackState(&g_elementStack, ELEMENT_STACK_MEMORY_CARD);
        break;
    case ANIM_EVENT_ENTER_TITLE:
        g_elementStack.resumeState = ELEMENT_STACK_TITLE;
        SetElementStackState(&g_elementStack, ELEMENT_STACK_TITLE);
        break;
    case ANIM_EVENT_SET_WORLD_BRIGHTNESS:
        SetWorldBrightness(world, event->firstArg.f);
        break;
    case ANIM_EVENT_SET_WORLD_BRIGHTNESS_TARGET:
        SetWorldBrightnessTarget(world, event->firstArg.f);
        break;
    case ANIM_EVENT_BIND_PLAYER_COMMANDS: {
        PlayerCommandQueue* queue = (PlayerCommandQueue*)FindEventObject(world, GetEventScope(self, anim), event->firstArg.i);
        if (queue) {
            BindPlayerCommandQueue(queue, g_player);
        }
        break;
    }
    }
}

// Times closer than this count as equal; speeds below it as stopped.
#define ANIM_TIME_EPSILON 0.0001f

// Catches up after a jump to a new time: of the events passed, runs those that leave a lasting state, the
// markers and the starts of other animations, and stays at a stop event (*stop set to 1).
void RunSeekAnimationEvents(AnimationPlayer* self, Animation* anim, s32* stop)
{
    f32 limit = self->time + ANIM_TIME_EPSILON;
    if (anim->timedEventCount == 0) {
        return;
    }
    while (self->nextEventIndex < anim->timedEventCount && anim->timedEvents[self->nextEventIndex].time.f < limit) {
        AnimEvent* event = &anim->timedEvents[self->nextEventIndex++];
        switch (event->kind) {
        case ANIM_EVENT_STOP_PLAYER:
            self->time = event->time.f;
            self->speed = 0.0f;
            *stop = 1;
            return;
        case ANIM_EVENT_SHOW_OBJECT:
        case ANIM_EVENT_HIDE_OBJECT:
        case ANIM_EVENT_PAD_SELECT_ON:
        case ANIM_EVENT_PAD_SELECT_OFF:
        case ANIM_EVENT_SET_COLLIDER_ANCHORS:
        case ANIM_EVENT_SELF_DRIVEN_ON:
        case ANIM_EVENT_SELF_DRIVEN_OFF:
        case ANIM_EVENT_START_ANIMATION:
        case ANIM_EVENT_MARKER:
            RunAnimationEvent(self, event, stop);
            break;
        }
    }
}

// Runs the timed events between the event cursor and the player's time, in the direction it plays,
// until one sets *stop.
void RunAnimationEventsToTime(AnimationPlayer* self, Animation* anim, s32* stop)
{
    if (anim->timedEventCount == 0) {
        return;
    }
    for (;;) {
        // The next event is behind the time (or at it, playing forward): run it and step forward
        if (self->nextEventIndex < anim->timedEventCount) {
            if (anim->timedEvents[self->nextEventIndex].time.f < self->time
                || (self->time == anim->timedEvents[self->nextEventIndex].time.f && self->speed > 0.0f)) {
                RunAnimationEvent(self, &anim->timedEvents[self->nextEventIndex++], stop);
                if (*stop) {
                    return;
                }
                continue;
            }
        }
        // The previous event is ahead of the time (or at it, playing backward): step back and run it
        if (self->nextEventIndex <= 0) {
            return;
        }
        if (self->time < anim->timedEvents[self->nextEventIndex - 1].time.f
            || (self->time == anim->timedEvents[self->nextEventIndex - 1].time.f && self->speed < 0.0f)) {
            self->nextEventIndex--;
            RunAnimationEvent(self, &anim->timedEvents[self->nextEventIndex], stop);
            if (*stop) {
                return;
            }
            continue;
        }
        return;
    }
}

// Gives an ended animation player back to the world's pool.
void RecycleEndedAnimationPlayer(AnimationPlayer* player)
{
    RemoveFromList(&g_currentWorld->endedAnimationPlayers, player);
    PushFreeSlot(&g_currentWorld->animationPlayerPool, player);
}

// Ends an animation player: runs the end events, tells its listeners and the animation's script,
// and releases what it holds. The player itself is freed later (RecycleEndedAnimationPlayer).
void StopAnimationPlayer(AnimationPlayer* self)
{
    Animation* anim = self->anim;
    World* world = anim->world;
    // The end events and the callbacks, then out of every list
    for (s32 i = 0; i < anim->endEventCount; i++) {
        s32 stop = 0;
        RunAnimationEvent(self, &anim->endEvents[i], &stop);
    }
    NotifyAnimationPlayerCallbacks(self, OBJECT_NOTIFY_ANIMATION_STOPPED, self);
    ReleaseCallRecords(world, (QueuedCall*)self->callbacks);
    self->callbacks = NULL;
    UnregisterActivationGroup(world, &self->roots);
    SetAnimationPlayerPadSelect(self, 0);
    RemoveQueuedCalls(world, QUEUED_CALL_MATCH_ARG, NULL, self, -1, 0);
    RemoveFromList(&anim->players, self);
    if (anim->frameStepClock) {
        RemoveFromList(&world->stepClockAnimationPlayers, self);
    } else {
        RemoveFromList(&world->animationPlayers, self);
    }
    AppendToList(&world->endedAnimationPlayers, self);
    // Release the pose sources the player drives
    ListWalk walk(&self->followers);
    for (PoseSource* follower = NextInList<PoseSource>(&walk); follower; follower = NextInList<PoseSource>(&walk)) {
        follower->vt->release(follower, RELEASE_CONSTRAIN_ALL);
    }
    if (self->sound) {
        DetachPlayingSoundHandle(&self->sound);
    }
    BaseObject** object = &self->object;
    TriggerScriptEvent(anim, SCRIPT_EVENT_ANIMATION_STOPPED, 1, &object);
}

// Releases the player's pose source of the owner with the id, if it has one (flags: PoseSourceReleaseFlag).
void ReleaseAnimationPlayerPoseSource(AnimationPlayer* player, s32 ownerId, s32 flags)
{
    PoseSource* follower = FindAnimationPlayerPoseSource(player, ownerId);
    if (follower) {
        follower->vt->release(follower, flags);
    }
}

// How fast a player runs with its driven object at a distance from where the animation wants it: at
// full speed within the event's near distance, slowing to 0.15 of it at its far distance.
f32 GetDriveFalloffScale(AnimEvent* event, f32 distance)
{
    EventDrive* range = event->firstArg.drive;
    f32 scale;
    if (distance < range->nearDistance) {
        scale = 1.0f;
    } else if (range->farDistance <= distance) {
        scale = 0.15f;
    } else {
        // From 0.15 at the far distance up to 1 at the near one
        scale = (distance - range->farDistance) / (range->nearDistance - range->farDistance);
        scale = scale * 0.85f + 0.15f;
    }
    return scale;
}

// Brings a time past either end of the animation back by its end mode: held at the end, wrapped
// around, or bounced back with the speed reversed. True when the time was past an end, or at the last one.
s32 ApplyAnimationLoopMode(AnimationPlayer* self, f32* time, f32* speed)
{
    s32 outside = 0;
    Animation* anim = self->anim;
    f32 now = *time;
    f32 length = anim->length;
    if (length <= now) {
        // Past the end: hold there, wrap or bounce back
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            if (length < now) {
                *time = length;
                *speed = 0.0f;
            }
            break;
        case ANIM_END_LOOP:
            *time = FloatRemainder(now, length);
            break;
        case ANIM_END_PING_PONG: {
            // A round trip lasts twice the length; on its way back the time mirrors
            f32 roundTrip = 2.0f * length;
            s32 onWayBack = 1;
            if (roundTrip <= now) {
                *time = FloatRemainder(now, roundTrip);
                if (*time < anim->length) {
                    onWayBack = 0;
                }
                *speed = fabsf(*speed);
            }
            if (onWayBack) {
                *time = roundTrip - *time;
                *speed = -*speed;
            }
            break;
        }
        }
        outside = 1;
    } else if (now < 0.0f) {
        // Before the start: the same, the other way
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            *time = 0.0f;
            *speed = 0.0f;
            break;
        case ANIM_END_LOOP:
            *time = WrapModulo(now, length);
            break;
        case ANIM_END_PING_PONG:
            now = -now;
            if (now <= length) {
                *time = now;
                *speed = -*speed;
            } else {
                f32 roundTrip = 2.0f * length;
                *speed = fabsf(*speed);
                *time = WrapModulo(*time, roundTrip);
                if (anim->length <= *time) {
                    *time = roundTrip - *time;
                    *speed = -*speed;
                }
            }
            break;
        }
        outside = 1;
    }
    return outside;
}

// Takes what is left of a player's delay out of a time step.
static inline void TakeAnimationDelay(AnimationPlayer* self, f32* dt)
{
    if (self->delay > 0.0f) {
        self->delay -= *dt;
        if (self->delay <= 0.0f) {
            *dt = -self->delay;
            self->delay = 0.0f;
        } else {
            *dt = 0.0f;
        }
    }
}

// Runs an animation player for a frame. It waits while an object it poses is frozen, but not in Mz. Ruby's
// level, and slows down while its driven object lags behind (GetDriveFalloffScale). The listeners are told when it
// reaches the end of an animation that holds there, and each time around for one that loops, when
// the objects whose curves do not close are put at once where the wrapped time has them. The objects read
// their tracks when they move.
void UpdateAnimationPlayer(AnimationPlayer* self, f32 dt)
{
    ListFrame frame;
    Animation* anim = self->anim;
    TrackPoseSource* follower;

    if (!anim->world->beatBossLoaded) {
        for (follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
            if (follower->owner->flags & PLACED_FLAG_FROZEN) {
                EndPlayingSound(self->sound, 0);
                return;
            }
        }
    }
    if (fabsf(self->speed) < ANIM_TIME_EPSILON) {
        return;
    }
    // Slow down as the driven object strays from its track's position or rotation
    f32 weight = 1.0f;
    if (self->driven) {
        TrackPoseSource* driven;
        AnimEvent* positionFalloff = self->positionFalloff;
        if (positionFalloff) {
            driven = self->driven;
            Vec4 pos;
            Vec4 offset;
            driven->vt->getPosition(driven, 0.0f, &pos, NULL);
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(driven->owner->pos), Vu0::Q(pos));
            if (driven->positionMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
                offset.z = 0.0f; // a self-driven position ignores height
            }
            f32 scale = GetDriveFalloffScale(positionFalloff, Vu0::ToFloat(Vu0::Length(Vu0::Q(offset))));
            if (scale < weight) {
                weight = scale;
            }
        }
        AnimEvent* rotationFalloff = self->rotationFalloff;
        if (rotationFalloff) {
            driven = self->driven;
            Mat3 rot;
            Mat3 rel;
            driven->vt->getRotation(driven, 0.0f, &rot, NULL);
            ComputeTurnBetweenRotations(&driven->owner->rot, &rot, &rel);
            f32 scale = GetDriveFalloffScale(rotationFalloff, Arccosine(GetMatrixRotationCosine(&rel)));
            if (scale < weight) {
                weight = scale;
            }
        }
        weight = ClampBetween(weight, 0.0f, 1.0f);
        if (weight < ANIM_TIME_EPSILON) {
            return;
        }
    }
    TakeAnimationDelay(self, &dt);
    // Advance, run the events passed, apply the end mode and run the events again
    self->time += dt * self->speed * weight;
    s32 stop = 0;
    s32 looped = 0;
    s32 ended = 0;
    RunAnimationEventsToTime(self, anim, &stop);
    if (stop) {
        return;
    }
    if (ApplyAnimationLoopMode(self, &self->time, &self->speed)) {
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            ended = 1;
            break;
        case ANIM_END_LOOP:
            looped = 1;
            self->nextEventIndex = self->speed <= 0.0f ? anim->timedEventCount : 0;
            break;
        }
    }
    RunAnimationEventsToTime(self, anim, &stop);
    if (stop) {
        return;
    }
    // The roots may move again; a loop puts the followers of open curves at once where the wrapped time has them
    for (s32 i = 0; i < self->roots.count; i++) {
        ResetRootRestFrames(self->roots.objects[i]);
    }
    if (looped) {
        for (follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
            AnimationTrack* track = &anim->tracks[follower->trackIndex];
            if (track->pos && !track->pos->closed && follower == follower->owner->positionSource) {
                Vec4 pos;
                Vec4 velocity;
                follower->vt->getPosition(follower, 0.0f, &pos, &velocity);
                follower->owner->descriptor()->setPosition(follower->owner, &pos);
                follower->owner->descriptor()->setVelocity(follower->owner, &velocity);
            }
            if (track->rot && !track->rot->closed && follower == follower->owner->rotationSource) {
                Mat3 rot;
                Vec4 spin;
                follower->vt->getRotation(follower, 0.0f, &rot, &spin);
                follower->owner->descriptor()->setRotation(follower->owner, &rot);
                follower->owner->descriptor()->setSpin(follower->owner, &spin);
            }
        }
    }
    if (ended || looped) {
        NotifyAnimationPlayerCallbacks(self, ended ? OBJECT_NOTIFY_ANIMATION_ENDED : OBJECT_NOTIFY_ANIMATION_LOOPED, self);
    }
}

// Moves a player to a time, measured as the mode says, and sets its speed, posing at once the objects that snap
// to their tracks; the others approach them again. With ANIM_SEEK_FROM_END_WITH_EVENTS, a stop event passed on
// the way stops the player.
void SeekAnimationPlayer(AnimationPlayer* self, s32 mode, f32 time, f32 speed)
{
    s32 stop = 0;
    f32 target;
    switch (mode) {
    case ANIM_SEEK_ABSOLUTE:
        target = time;
        break;
    case ANIM_SEEK_RELATIVE:
        target = self->time + time;
        break;
    case ANIM_SEEK_FROM_END:
    case ANIM_SEEK_FROM_END_WITH_EVENTS:
        target = self->anim->length + time;
        break;
    }
    SetAnimationPlayerSpeed(self, speed);
    if (target == self->time) {
        return;
    }
    self->time = target;
    if (mode == ANIM_SEEK_FROM_END_WITH_EVENTS) {
        RunSeekAnimationEvents(self, self->anim, &stop);
    } else {
        SeekAnimationEventCursor(self);
    }
    ApplyAnimationPlayerPoseSources(self, 0);
    UnsettleAnimationPlayerPoseSources(self);
    if (stop) {
        StopAnimationPlayer(self);
    }
}

// Poses at once the objects that snap to the player's tracks, and with force set all of them.
void ApplyAnimationPlayerPoseSources(AnimationPlayer* self, s32 force)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        ApplyPoseSource(follower, force);
    }
}

// Has the objects of the player's tracks approach them again.
void UnsettleAnimationPlayerPoseSources(AnimationPlayer* self)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        UnsettlePoseSource(follower);
    }
}

// The time near t at which a track's path passes closest to a point: where the point's offset from
// the path turns from ahead of the path's direction to behind it. Steps of 0.2 bracket it, halving
// narrows the bracket to 0.05 and a linear step finds the time. For a point farther than radius at t it is
// t itself.
void RefineNearestAnimationPathTime(f32 end, f32 radius, AnimationTrack* track, PlacedObject* owner, Vec4* point, f32 t,
                                    f32* outT, Vec4* outPos, Vec4* outDir)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 offset;
    // The two ends of the bracket. hiPos and hiDir are not read.
    Vec4 loPos;
    Vec4 hiPos;
    Vec4 loDir;
    Vec4 hiDir;
    f32 loT;
    f32 hiT;
    f32 loDot;
    f32 hiDot;
    track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
    s32 far = radius * radius < Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
    if (!far) {
        f32 dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
        if (!(fabsf(dot) < ANIM_TIME_EPSILON)) {
            // Bracket the crossing with steps of 0.2 toward it
            f32 step;
            s32 behind;
            if (dot > 0.0f) {
                loT = t;
                loDot = dot;
                loPos = pos;
                loDir = dir;
                step = 0.2f;
                behind = 0;
            } else {
                hiT = t;
                hiDot = dot;
                hiPos = pos;
                hiDir = dir;
                step = -0.2f;
                behind = 1;
            }
            t = ClampBetween(t + step, 0.0f, end);
            for (;;) {
                track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
                dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
                if (behind) {
                    if (dot > 0.0f || t == 0.0f) {
                        loT = t;
                        loDot = dot;
                        loPos = pos;
                        loDir = dir;
                        break;
                    }
                } else if (dot < 0.0f || end - ANIM_TIME_EPSILON < t) {
                    hiT = t;
                    hiDot = dot;
                    hiPos = pos;
                    hiDir = dir;
                    break;
                }
                t = ClampBetween(t + step, 0.0f, end);
            }
            // Halve the bracket down to 0.05
            while (hiT - loT > 0.05f) {
                t = (hiT + loT) * 0.5f;
                track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
                dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
                if (dot > 0.0f) {
                    loT = t;
                    loDot = dot;
                    loPos = pos;
                    loDir = dir;
                } else {
                    hiT = t;
                    hiDot = dot;
                    hiPos = pos;
                    hiDir = dir;
                }
            }
            // Then a linear step between its ends
            if (fabsf(hiDot - loDot) > ANIM_TIME_EPSILON) {
                f32 blend = ClampBetween(hiDot / (hiDot - loDot), 0.0f, 1.0f);
                t = loT * blend + (1.0f - blend) * hiT;
                track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
            } else {
                t = loT;
                pos = loPos;
                dir = loDir;
            }
        }
    }
    if (outT) {
        *outT = t;
    }
    if (outPos) {
        *outPos = pos;
    }
    if (outDir) {
        *outDir = dir;
    }
}

// Sets a player's speed, before the player's own scale and the animation's assist factor.
void SetAnimationPlayerSpeed(AnimationPlayer* self, f32 speed)
{
    self->speed = speed * self->speedScale * self->anim->assistSpeed;
}

// Sets a player's speed scale, changing its current speed with it.
void SetAnimationPlayerSpeedScale(AnimationPlayer* self, f32 scale)
{
    f32 oldFactor = self->speedScale * self->anim->assistSpeed;
    f32 baseSpeed = self->speed;
    if (oldFactor != 0.0f) {
        baseSpeed /= oldFactor;
    }
    self->speedScale = scale;
    SetAnimationPlayerSpeed(self, baseSpeed);
}

// Sets the key of each of the player's pose sources and sorts the pose sources of its owner again.
// Bug: the player's own sortKey is not set, so a script always reads it as 0.
void SetAnimationPlayerSortKey(AnimationPlayer* self, s32 sortKey)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        follower->key = sortKey;
        SortPoseSources(follower->owner);
    }
}

// Tells the player's object, then everything that listens to the player.
void NotifyAnimationPlayerCallbacks(AnimationPlayer* self, s32 kind, void* arg)
{
    if (self->object) {
        self->object->desc->sendNotification(self->object, kind, arg);
    }
    ObjectCallback* callback = self->callbacks;
    while (callback) {
        ObjectCallback* next = callback->next; // the callback may remove itself
        callback->fn(callback->ctx, kind, arg);
        callback = next;
    }
}

// Has a function called with the player's notifications, and with ctx.
void AddAnimationPlayerCallback(AnimationPlayer* self, NotificationFn fn, void* ctx)
{
    AddCallbackNode(self->anim->world, &self->callbacks, fn, ctx);
}

// Has an object told of the player's notifications.
void AddAnimationPlayerListener(AnimationPlayer* self, BaseObject* listener)
{
    AddCallbackNode(self->anim->world, &self->callbacks, (NotificationFn)listener->desc->handleNotification, listener);
}
