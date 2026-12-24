// SPDX-License-Identifier: CC0-1.0
// The placed object (placed_object.h): its set-up, frame, motion, drawing, copying and loading, its
// projector, pose sources, sound and outline pulse.
#include "common.h"
#include "object_motion.h"
#include "scalar_math.h"
#include "class_id.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "list_walk.h"
#include "placed_object.h"
#include "normalize.h"
#include "scaled_quadword.h"
#include "object_event.h"
#include "attack_kind.h"
#include "aim_spot.h"
#include "state_walker.h"
#include "opening_credits.h"
#include "world.h"
#include "animation.h"
#include "pose_source.h"
#include "texture_projector.h"
#include "material.h"
#include "sound_params.h"
#include "object_link.h"
#include "target_binding.h"
#include "camera.h"
#include "bee.h"
#include "crab.h"
#include "script_value.h"
#include "shapes.h"
#include "object_finder.h"
#include "model_part.h"
#include "model_part_request.h"
#include "faded_transform.h"
#include "visibility_area_tree.h"
#include "functions/material.h"
#include "functions/slot_pool.h"
#include "functions/material_animator.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/crossfade_animator.h"
#include "functions/object_fade.h"
#include "functions/object_finder.h"
#include "functions/draw_requests.h"
#include "functions/target_aim_pose_source.h"
#include "functions/matrix.h"
#include "functions/activation_group.h"
#include "functions/placed_object_model.h"
#include "functions/object_list.h"
#include "functions/shadow_caster.h"
#include "functions/texture_projector.h"
#include "functions/sound_system.h"
#include "functions/math_helpers.h"
#include "functions/visibility_area_tree.h"
#include "player.h"
#include "queued_call.h"
#include "game_progress.h"
#include "base_object.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/object_properties.h"
#include "functions/pose_source.h"
#include "functions/object_loading.h"
#include "functions/world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/class_descriptors.h"
#include "functions/float_remainder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/render_frame.h"
#include "functions/sine.h"
#include "math_constants.h"
#include "state_graph.h"
#include "libm.h"
#include "level_data_ids.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "gs_registers.h"

TextureProjector g_defaultProjector;

SpringGains g_defaultPositionSpring = { { 0.0f, 15.0f, 0.015f, 0.0f } };
SpringGains g_defaultVelocitySpring = { { 0.0f, 2.5f, 0.0025f, 0.0f } };
SpringGains g_defaultRotationSpring = { { 0.0f, 15.0f, 1.5f, 0.0f } };
SpringGains g_defaultSpinSpring = { { 0.0f, 2.5f, 0.25f, 0.0f } };
RampProfile g_defaultPositionRamp = { 1500.0f, 0.0f, 0.5f, 4500.0f };
RampProfile g_defaultRotationRamp = { 15.0f, 0.0f, 0.5f, 45.0f };
RampProfile g_fadeRampProfile = { 2.0f, 0.0f, 0.1f, 0.0f };
PaddedQuadratic g_defaultFollowSpeedCurve = { { -50.0f, 4.0f, 0.0f } };
ValueRange g_defaultFollowSpeedLimits = { 0.0f, 400.0f };

// { preset, high color, low color, period }; the colors are hue, saturation and value
OutlinePulse g_outlinePulsePresets[OUTLINE_PULSE_PRESET_COUNT] = {
    { 0, { 120.0f, 190.0f, 115.0f, 0.0f }, { 120.0f, 190.0f, 60.0f, 0.0f }, 2.0f },
    { 1, { 0.0f, 0.0f, 255.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 2, { 120.0f, 255.0f, 255.0f, 0.0f }, { 120.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 3, { 240.0f, 255.0f, 255.0f, 0.0f }, { 240.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 4, { 0.0f, 255.0f, 255.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 5, { 300.0f, 255.0f, 255.0f, 0.0f }, { 300.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
};

// Motion below these does not count, in units and radians a second, and a second squared.
#define NEGLIGIBLE_SPEED 2.0f
#define NEGLIGIBLE_SPIN 0.02f
#define NEGLIGIBLE_ACCEL 5.0f
#define NEGLIGIBLE_SPIN_ACCEL 0.05f

// The most frames between an object and the one its motion is worked out relative to; nothing checks it.
#define FRAME_CHAIN_CAPACITY 16

// The size of the world's shadow cone: its radius and its height.
#define SHADOW_CONE_SIZE 100.0f

// The length of a beam's model.
#define BEAM_MODEL_LENGTH 100.0f

// ComputeFollowSteering: an object has arrived this close to a target slower than the speed, and moves again once
// the target is farther than the last or faster.
#define FOLLOW_ARRIVE_DISTANCE 25.0f
#define FOLLOW_ARRIVE_SPEED 10.0f
#define FOLLOW_LEAVE_DISTANCE 50.0f

// Whether a velocity is too small to move an object.
s32 IsVelocityNegligible(const Vec4* velocity)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*velocity), Vu0::Q(*velocity))) < NEGLIGIBLE_SPEED * NEGLIGIBLE_SPEED;
}

// Whether a spin is too small to turn an object.
s32 IsSpinNegligible(const Vec4* spin)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*spin), Vu0::Q(*spin))) < NEGLIGIBLE_SPIN * NEGLIGIBLE_SPIN;
}

// Whether an acceleration is too small to matter.
s32 IsAccelerationNegligible(const Vec4* acceleration)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*acceleration), Vu0::Q(*acceleration))) < NEGLIGIBLE_ACCEL * NEGLIGIBLE_ACCEL;
}

// Whether an angular acceleration is too small to matter.
s32 IsSpinAccelerationNegligible(const Vec4* acceleration)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*acceleration), Vu0::Q(*acceleration))) < NEGLIGIBLE_SPIN_ACCEL * NEGLIGIBLE_SPIN_ACCEL;
}

// Sets a placed object up: its lists, the culling modes of a root or a child, no fade, every
// visibility bit, the default springs and ramps, and identity rotations.
void InitPlacedObject(PlacedObject* self)
{
    SetListLinkOffset(&self->children, offsetof(BaseObject, next));
    SetListLinkOffset(&self->cluster, offsetof(PlacedObject, clusterLink));
    // A child is culled by its parent; a root culls itself
    if (self->parent) {
        self->visibilityMaskMode = PLACED_VISIBILITY_MASK_KEPT;
        self->areaCullMode = PLACED_AREA_CULL_NONE;
    } else {
        self->visibilityMaskMode = PLACED_VISIBILITY_MASK_QUERIED;
        self->areaCullMode = PLACED_AREA_CULL_WHOLE;
    }
    InitObject(self);
    self->outerFadeDistance = FADE_DISTANCE_UNSET;
    self->visibilityMask = VISIBILITY_ALL_AREAS;
    self->innerFadeDistance = FADE_DISTANCE_UNSET;
    self->defaultPositionMode = self->defaultRotationMode = POSE_SOURCE_MODE_UNSET;
    self->positionSpring = &g_defaultPositionSpring;
    self->velocitySpring = &g_defaultVelocitySpring;
    self->rotationSpring = &g_defaultRotationSpring;
    self->spinSpring = &g_defaultSpinSpring;
    self->positionRamp = &g_defaultPositionRamp;
    self->rotationRamp = &g_defaultRotationRamp;
    self->surfaceKind = SURFACE_KIND_DEFAULT;
    CopyMat3(&self->rot, &g_identityMatrix);
    CopyMat3(&self->worldRot, &g_identityMatrix);
    CopyMat3(&self->initialRot, &g_identityMatrix);
    SetListLinkOffset(&self->poseSources, offsetof(PoseSource, link));
}

// An object enters the live tree: it registers in the world, attaches its children and tells its
// listeners.
void AttachPlacedObject(PlacedObject* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->children);
    self->desc->registerInWorld(self);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        child->desc->attach(child);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_ATTACHED, self);
    EndListWalk(&it);
}

// Puts the object in the world. A root goes in the world's lists (one of its own for an object on
// the frame-step clock) and starts a cluster, merged with those of its activation groups; a child
// shares its parent's root and is frozen with it. The pose is then taken from the pose sources that
// drive it, and the script is told.
void RegisterPlacedObject(PlacedObject* self)
{
    RegisterObject(self);
    World* world = self->world;
    if (!self->parent) {
        self->root = self;
        if (self->frameStepClock) {
            AppendToList(&world->stepClockRoots, self);
        } else {
            AppendToList(&world->rootPlacedObjects, self);
            self->flags |= PLACED_FLAG_IN_ACTIVE_LISTS;
            AppendToList(&world->activeRoots, self);
            if (self->desc->flags & CLASS_FLAG_COLLIDER) {
                AppendToList(&world->updatedObjects, self);
            }
            // A cluster of its own at first, then merged with those of its activation groups' members
            s32 i = self->activationGroupCount;
            self->clusterOwner = self;
            self->cluster.head = self->cluster.tail = self;
            while (--i >= 0) {
                MergeActivationGroup(world, self->activationGroups[i]);
            }
        }
    } else {
        self->root = self->parent->root;
        if ((self->parent->flags & PLACED_FLAG_FROZEN) && self->desc->setFrozen) {
            self->desc->setFrozen(self, 1);
        }
    }
    if (self->positionSource) {
        Vec4 pos;
        Vec4 velocity;
        self->positionSource->vt->getPosition(self->positionSource, 0.0f, &pos, &velocity);
        self->descriptor()->setPosition(self, &pos);
        self->descriptor()->setVelocity(self, &velocity);
    }
    if (self->rotationSource) {
        Mat3 rot;
        Vec4 spin;
        self->rotationSource->vt->getRotation(self->rotationSource, 0.0f, &rot, &spin);
        self->descriptor()->setRotation(self, &rot);
        self->descriptor()->setSpin(self, &spin);
    }
    if (self->flags & PLACED_FLAG_CAMERA_TRACKED) {
        AddCameraTrackedObject(g_camera, self);
    }
    if (self->projector) {
        AppendToList(&self->world->projectors, self->projector);
    }
    RecomputeObjectFrame(self);
    TriggerScriptEvent(self, SCRIPT_EVENT_REGISTERED, 0, NULL);
    ResetRootRestFrames(self);
}

// An object leaves the live tree: it unregisters from the world, detaches its children and tells
// its listeners.
void DetachPlacedObject(PlacedObject* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->children);
    self->desc->unregisterFromWorld(self);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        child->desc->detach(child);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_DETACHED, self);
    EndListWalk(&it);
}

// Takes the object out of the world, undoing RegisterPlacedObject: a root leaves the world's lists
// and its cluster, the camera stops tracking it, its projector leaves the world's list, it is unfrozen, and
// the script is told.
void UnregisterPlacedObject(PlacedObject* self)
{
    UnregisterObject(self);
    World* world = self->world;
    if (!self->parent) {
        if (self->frameStepClock) {
            RemoveFromList(&world->stepClockRoots, self);
        } else {
            RemoveFromList(&world->rootPlacedObjects, self);
            if (self->flags & PLACED_FLAG_IN_ACTIVE_LISTS) {
                self->flags &= ~PLACED_FLAG_IN_ACTIVE_LISTS;
                RemoveFromList(&world->activeRoots, self);
                if (self->desc->flags & CLASS_FLAG_COLLIDER) {
                    RemoveFromList(&world->updatedObjects, self);
                }
            }
            DissolveObjectCluster(world, self->clusterOwner);
            self->clusterOwner = NULL;
            ClearList(&self->cluster);
        }
    }
    if (self->flags & PLACED_FLAG_CAMERA_TRACKED) {
        RemoveCameraTrackedObject(g_camera, self);
    }
    if (self->projector) {
        RemoveFromList(&self->world->projectors, self->projector);
    }
    if ((self->flags & PLACED_FLAG_FROZEN) && self->desc->setFrozen) {
        self->desc->setFrozen(self, 0);
    }
    ResetRootRestFrames(self);
    self->root = NULL;
    TriggerScriptEvent(self, SCRIPT_EVENT_UNREGISTERED, 0, NULL);
}

// Saves the object's pose as its initial frame: its position, and its rotation without the link
// record's fixed offsets, also as Euler angles.
void SavePlacedObjectInitialFrame(PlacedObject* self)
{
    self->initialPos = self->pos;
    self->initialRot = self->rot;
    self->descriptor()->removeFrameOffsetFromPose(self, &self->initialRot);
    ConvertMatrixToEulerAngles(&self->initialRot, &self->initialAngles);
}

// Moves the object under a new parent (or none) while keeping its world position, rotation,
// velocity and spin. A root culls itself and a child is culled by its parent, so the culling modes
// change when it becomes one or the other.
void ReparentPlacedObject(PlacedObject* self, BaseObject* parent)
{
    PlacedObject* newParent = (PlacedObject*)parent;
    Vec4 pos;
    Vec4 vel;
    Vec4 spin;
    Mat3 rot;
    Vec4 localVel;
    Vec4 localSpin;
    Vec4 parentVel;
    Vec4 parentSpin;
    if (self->parent == newParent) {
        return;
    }
    // Its world pose and motion, the motion relative to the world
    pos = self->worldPos;
    rot = self->worldRot;
    if (self->parent) {
        ComputeObjectMotionInFrame(self, NULL, &self->worldPos, &vel, &spin, NULL, NULL);
    } else {
        vel = self->velocity;
        spin = self->spin;
    }
    // Out of the old parent; the pose into the new parent's frame, the motion relative to it
    self->desc->removeFromParent(self);
    TransformPointBetweenFrames(NULL, newParent, &pos, &self->pos);
    TransformRotationBetweenFrames(NULL, newParent, &rot, &self->rot);
    if (newParent) {
        ComputeObjectMotionInFrame(newParent, NULL, &self->worldPos, &parentVel, &parentSpin, NULL, NULL);
        Vu0::Q(vel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(parentVel));
        Vu0::Q(spin) = Vu0::Sub(Vu0::Q(spin), Vu0::Q(parentSpin));
    }
    TransformDirectionBetweenFrames(NULL, newParent, &vel, &localVel);
    self->descriptor()->setVelocity(self, &localVel);
    TransformDirectionBetweenFrames(NULL, newParent, &spin, &localSpin);
    self->descriptor()->setSpin(self, &localSpin);
    // A root culls itself, a child is culled by its parent (unless set otherwise)
    if ((newParent == NULL) != (self->parent == NULL)) {
        if (!newParent) {
            self->visibilityMaskMode = PLACED_VISIBILITY_MASK_QUERIED;
            if (self->areaCullMode != PLACED_AREA_CULL_PER_PART) {
                self->areaCullMode = PLACED_AREA_CULL_WHOLE;
            }
            if (self->fadeCullMode != PLACED_FADE_CULL_PER_PART) {
                self->fadeCullMode = PLACED_FADE_CULL_WHOLE;
            }
        } else {
            self->visibilityMaskMode = PLACED_VISIBILITY_MASK_KEPT;
            if (self->areaCullMode != PLACED_AREA_CULL_PER_PART) {
                self->areaCullMode = PLACED_AREA_CULL_NONE;
            }
            if (self->fadeCullMode != PLACED_FADE_CULL_PER_PART) {
                if (self->fadeCullMode != PLACED_FADE_CULL_WHOLE || self->outerFadeDistance == DEFAULT_OUTER_FADE_DISTANCE) {
                    self->fadeCullMode = PLACED_FADE_CULL_NONE;
                }
            }
        }
    }
    SavePlacedObjectInitialFrame(self);
    self->parent = newParent;
    self->desc->addToParent(self);
}

// Takes the object out of an intermediate frame: its pose and motion, given relative to frame,
// become relative to the world, and the result is its new initial pose.
void ReframePlacedObject(PlacedObject* self, PlacedObject* frame)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 vel;
    Vec4 spin;
    Vec4 newVel;
    Vec4 newSpin;
    TransformPointBetweenFrames(frame, NULL, &self->pos, &pos);
    self->descriptor()->setPosition(self, &pos);
    TransformRotationBetweenFrames(frame, NULL, &self->rot, &rot);
    self->descriptor()->setRotation(self, &rot);
    ComputeObjectMotionInFrame(frame->parent, NULL, &pos, &frameVel, &frameSpin, NULL, NULL);
    TransformDirectionBetweenFrames(frame, NULL, &self->velocity, &vel);
    TransformDirectionBetweenFrames(frame, NULL, &self->spin, &spin);
    Vu0::Set(newVel, Vu0::Add(Vu0::Q(frameVel), Vu0::Q(vel)));
    Vu0::Set(newSpin, Vu0::Add(Vu0::Q(frameSpin), Vu0::Q(spin)));
    self->descriptor()->setVelocity(self, &newVel);
    self->descriptor()->setSpin(self, &newSpin);
    // The initial angles stay
    self->initialPos = self->pos;
    self->initialRot = self->rot;
}

// After loading: resolves the ids of the link record and of the aim's target, saves the initial
// frame, binds the model's bones and does the same for each child.
void PostLoadPlacedObject(PlacedObject* self)
{
    ListFrame frame;
    ResolveLinkRecordObjects(self);
    SavePlacedObjectInitialFrame(self);
    TargetAimPoseSource* aim = self->targetAimSource;
    if (aim && aim->targetId != OBJECT_ID_NONE) {
        BaseObject* target = FindNearestObjectById(self->world, aim->targetId, self);
        if (target) {
            SetAimTarget(self, target);
        }
    }
    BindModelBones(&self->model, self);
    for (BaseObject* child = (BaseObject*)self->children.head; child; child = child->next) {
        if (child->desc->postLoad) {
            child->desc->postLoad(child);
        }
    }
}

// Starts the object's sound with its own ranges, volume and pitch.
static inline void StartOwnSound(PlacedObject* self)
{
    SoundParams* sound = self->soundParams;
    StartSoundEffect(sound->soundId, &sound->sound, self, NULL, sound->farRange, sound->nearRange, sound->baseVolume,
                     sound->pitch, sound->dopplerScale, &sound->interval, NULL);
}

// Starts a placed object once its world is loaded: its start animation, its model, its projector
// (sized by the bounding radius when it has no size of its own), its sound, then its children. The
// objects its start-removal list names are started and taken out of the tree.
void StartPlacedObject(PlacedObject* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->children);
    StartObject(self);
    if (self->animationStart && (self->animationStart->anim || self->animationStart->key != OBJECT_ID_NONE)) {
        AppendQueuedCall(self->world, (QueuedCallFn)PlayStartAnimation, self, 0, 0);
    }
    StartPlacedObjectModel(&self->model, self);
    if (self->projector) {
        if (!HasTextureProjectorSize(self->projector)) {
            SetTextureProjectorNearHalfWidth(self->projector, self->boundRadius);
            SetTextureProjectorFarHalfWidth(self->projector, self->boundRadius * 0.5f);
        }
        if (self->projector->shadowCasterId != OBJECT_ID_NONE) {
            self->projector->shadowCaster =
                (ShadowCaster*)FindNearestObjectById(self->world, self->projector->shadowCasterId, self);
            if (self->projector->shadowCaster) {
                BuildShadowPackets(self->projector->shadowCaster, self->projector);
            }
        }
        PrepareTextureProjector(self->projector);
    }
    // Its sound, unless it has none
    if (self->soundParams && self->soundParams->soundId == SOUND_EFFECT_NONE) {
        self->soundParams = NULL;
    }
    if (self->soundParams) {
        StartOwnSound(self);
    }
    if (self->model.morphWeightCount) {
        self->morphSources = (PoseSource**)AllocateZeroedFrontMemory(self->model.morphWeightCount * sizeof(PoseSource*));
    }
    // The objects its start-removal list names (itself included): started when attached, then out
    // of their parents
    for (StartRemovalNode* node = self->removedAtStart; node; node = node->next) {
        BaseObject* removed;
        if (MatchesObjectId(self, node->id)) {
            removed = self;
        } else {
            removed = FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, node->id, self);
            if (!removed) {
                continue;
            }
        }
        if (IsObjectAttached(removed) && removed != self) {
            removed->desc->start(removed);
        }
        removed->desc->removeFromParent(removed);
    }
    self->removedAtStart = NULL;
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        child->desc->start(child);
    }
    EndListWalk(&it);
}

// The animation a start record names: its own, or the nearest one of its key.
static inline Animation* FindStartAnimation(PlacedObject* self, AnimationStart* start)
{
    if (start->anim) {
        return start->anim;
    }
    return (Animation*)FindNearestObjectEvenUnattached(self, start->key);
}

// Starts the animation the object's start record names, from a time given in seconds, as a fraction
// of its length, or where the animation's path is nearest to the object.
void PlayStartAnimation(PlacedObject* self)
{
    AnimationStart* start = self->animationStart;
    Animation* anim = FindStartAnimation(self, start);
    if (!anim) {
        return;
    }
    TargetBinding binding;
    f32 startTime;
    switch (start->mode) {
    case ANIMATION_START_AT_TIME:
        startTime = start->value;
        break;
    case ANIMATION_START_AT_FRACTION:
        startTime = ClampBetween(start->value, 0.0f, 1.0f) * anim->length;
        break;
    case ANIMATION_START_AT_POSITION:
        FindNearestAnimationPathTime(anim, self, 0.0f, &self->pos, &startTime, NULL, NULL);
        break;
    default:
        return;
    }
    binding.key = anim->subjectId;
    binding.object = self;
    CreateAnimationPlayer(anim, self, 1, &binding, 0, NULL, startTime, start->speedScale);
}

// Resolves an object's table of links: finds the object of each id and, as its flags say, stores it
// in self, starts it and takes it out of the tree, and makes self its listener.
void ResolveObjectLinks(BaseObject* self, s32 count, ObjectLink* links)
{
    World* world = self->world;
    for (s32 i = 0; i < count; i++) {
        ObjectLink* link = &links[i];
        s32 findFlags = (link->flags & OBJECT_LINK_SEARCH_WORLD) ? OBJECT_SEARCH_WORLD : OBJECT_SEARCH_DESCENDANTS;
        if (link->flags & OBJECT_LINK_SEARCH_UNATTACHED) {
            findFlags |= OBJECT_SEARCH_UNATTACHED;
        }
        BaseObject* found = FindFirstObjectById(world, findFlags, link->id, self);
        if (found) {
            if (!(link->flags & OBJECT_LINK_NO_STORE)) {
                *(void**)((u8*)self + link->offset) = found;
            }
            if (!(link->flags & OBJECT_LINK_NO_START)) {
                StartAndDetachObject(found);
            }
            if (link->flags & OBJECT_LINK_LISTEN) {
                AddObjectListener(found, self);
            }
        }
    }
}

// Updates an object and, while it stays attached, each placed object below it.
void UpdateObjectTree(PlacedObject* self, f32 dt)
{
    ListFrame it;
    if (self->desc->update) {
        self->desc->update(self, dt);
    }
    if (!IsObjectAttached(self)) {
        return;
    }
    BeginListWalk(&it, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            UpdateObjectTree((PlacedObject*)child, dt);
        }
    }
    EndListWalk(&it);
}

// Updates a placed object each frame: its model's animators, its projector, its outline's pulse,
// its pose sources and its script.
void UpdatePlacedObject(PlacedObject* self, f32 dt)
{
    UpdateModelAnimators(&self->model, self, dt);
    if (self->projector) {
        UpdateTextureProjector(self->projector, dt);
    }
    if (self->outlinePulse) {
        UpdateOutlinePulse(self, dt);
    }
    ListFrame it;
    BeginListWalk(&it, &self->poseSources);
    PoseSource* source;
    while ((source = NextInList<PoseSource>(&it))) {
        if (source->vt->update) {
            source->vt->update(source, dt);
        }
    }
    EndListWalk(&it);
    void* arg = &dt;
    TriggerScriptEvent(self, SCRIPT_EVENT_UPDATE, 1, &arg);
}

// Makes each part of the object's model collect its lights again when it is next drawn.
void InvalidateObjectLighting(PlacedObject* self)
{
    for (s32 i = 0; i < self->model.partCount; i++) {
        ModelPartState* state = &self->model.partStates[i];
        state->lightFrame = -1;
    }
}

// Recomputes the world frame after the pose changes.
void RecomputePlacedObjectFrame(PlacedObject* self)
{
    if (self->desc->computeWorldFrame) {
        self->desc->computeWorldFrame(self);
    }
}

// Sets the object's world rotation to a product (MulRotation, mul_rotation.h).
static inline void SetWorldRotationToProduct(PlacedObject* self, const Mat3& a, const Mat3& b)
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    const u128* bRows = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vec4 w;    // unused
    Vu0::Q(x) = Vu0::RotateRows(a0, a1, a2, bRows[0]);
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(a0, a1, a2, bRows[1]);
    r.r[1] = y;
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, bRows[2]);
    self->worldRot = r;
}

// Computes the object's world position and rotation from its pose in its parent's frame (or the
// followed object's, as its link record says), then what depends on them: a root's visibility mask,
// its projector, its children's world frames, and the link constraint of a two-segment chain, due
// again at both ends.
void ComputePlacedObjectWorldFrame(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (link && (link->flags & LINK_FOLLOWS_FRAME)) {
        PlacedObject* frame = (link->flags & LINK_FOLLOW_POSITION) ? link->followed : self->parent;
        if (frame) {
            Vu0::Q(self->worldPos) = Vu0::Add(Vu0::Rotate(frame->worldRot, Vu0::Q(self->pos)), Vu0::Q(frame->worldPos));
        } else {
            self->worldPos = self->pos;
        }
        link = self->linkRecord;
        frame = (link->flags & LINK_FOLLOW_ROTATION) ? link->followed : self->parent;
        if (frame) {
            SetWorldRotationToProduct(self, frame->worldRot, self->rot);
        } else {
            self->worldRot = self->rot;
        }
    } else {
        PlacedObject* parent = self->parent;
        if (parent) {
            Vu0::Q(self->worldPos) = Vu0::Add(Vu0::Rotate(parent->worldRot, Vu0::Q(self->pos)), Vu0::Q(parent->worldPos));
            MulRotationInto(&self->worldRot, parent->worldRot, self->rot);
        } else {
            self->worldPos = self->pos;
            self->worldRot = self->rot;
        }
    }
    s32 maskMode = self->visibilityMaskMode;
    if (maskMode == PLACED_VISIBILITY_MASK_QUERIED) {
        if (self->world->visibilityAreaTree) {
            FindVisibilityAreasOfSphere(self->world->visibilityAreaTree, self->boundRadius, &self->worldPos, &self->visibilityMask);
        } else {
            self->visibilityMask = VISIBILITY_ALL_AREAS;
        }
    }
    if (self->projector) {
        SetTextureProjectorPosition(self->projector, &self->worldPos);
        // One that throws a light turns with the object: it points down the object's own z axis
        if (self->projector->image && self->projector->image->kind == MATERIAL_KIND_PROJECTED_LIGHT) {
            Vec4 dir;
            Vu0::Q(dir) = Vu0::Negate(Vu0::Q(self->worldRot.r[2]));
            SetTextureProjectorDirection(self->projector, &dir);
            SetTextureProjectorUp(self->projector, &self->worldRot.r[1]);
        }
    }
    for (BaseObject* child = (BaseObject*)self->children.head; child; child = child->next) {
        if (child->desc->computeWorldFrame) {
            child->desc->computeWorldFrame(child);
        }
    }
    LinkRecord* chain = self->linkRecord;
    if (chain && (chain->flags & (LINK_RESOLVED | LINK_TWO_SEGMENT_CHAIN)) == (LINK_RESOLVED | LINK_TWO_SEGMENT_CHAIN)) {
        chain->upperSegment->linkRecord->chainDirty = 1;
        chain->lowerSegment->linkRecord->chainDirty = 1;
    }
}

// Nothing to prepare before a move; classes that apply forces override it.
void BeginPlacedObjectMove(PlacedObject* self, f32 dt)
{
}

// True when the pose source gives the pose itself: it exists and is not self-driven.
#define POSE_FROM_SOURCE(source, mode) ((source) != NULL && (source)->mode != POSE_SOURCE_MODE_SELF_DRIVEN)

// Moves the object over a frame. The position and rotation come from its pose sources, or are
// integrated from its velocity, acceleration and spin; then each placed child moves. parentMoved: a
// parent has moved, and will recompute this object's frame. The integration takes the game clock's dt, not the
// argument.
void MovePlacedObject(PlacedObject* self, f32 dt, s32 parentMoved)
{
    PoseSource* positionSource = self->positionSource;
    PoseSource* rotationSource = self->rotationSource;
    s32 moved = parentMoved;
    // Unless both pose sources give the pose, the step's forces are gathered first
    if (!POSE_FROM_SOURCE(positionSource, positionMode) || !POSE_FROM_SOURCE(rotationSource, rotationMode)) {
        Vu0::Q(self->spinAcceleration) = Vu0::Q(self->acceleration) = Vu0::Zero();
        self->descriptor()->stepBeforeMove(self, g_gameClock.dt);
    }
    // The position: from its pose source, or p += v dt + a dt^2 / 2 and v += a dt
    if (POSE_FROM_SOURCE(positionSource, positionMode)) {
        ApplyPoseSourcePosition(positionSource);
        moved = 1;
    } else if (!IsVelocityNegligible(&self->velocity) || !IsAccelerationNegligible(&self->acceleration)) {
        moved = 1;
        Vu0::Q(self->pos) = Vu0::MulAddX2(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(g_gameClock.dt),
                                          Vu0::Q(self->acceleration), Vu0::Scalar(g_gameClock.dt * (g_gameClock.dt * 0.5f)));
        Vu0::Q(self->velocity) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->acceleration),
                                              Vu0::LoadScalar(g_gameClock.dt));
    }
    // The rotation: from its pose source, or turned by the mean of the old and new spin over dt
    if (POSE_FROM_SOURCE(rotationSource, rotationMode)) {
        ApplyPoseSourceRotation(rotationSource);
        moved = 1;
    } else if (!IsSpinNegligible(&self->spin) || !IsSpinAccelerationNegligible(&self->spinAcceleration)) {
        Vec4 oldSpin;
        Vec4 turn;
        Mat3 turnRotation;
        oldSpin = self->spin;
        Vu0::Q(self->spin) = Vu0::MulAddX(Vu0::Q(self->spin), Vu0::Q(self->spinAcceleration),
                                          Vu0::LoadScalar(g_gameClock.dt));
        moved = 1;
        Vu0::Q(turn) = Vu0::MulXSum(Vu0::Q(oldSpin), Vu0::Scalar(g_gameClock.dt * 0.5f), Vu0::Q(self->spin),
                                    Vu0::Scalar(g_gameClock.dt * 0.5f));
        BuildRotationFromVector(&turn, &turnRotation);
        MulRotationInto(&self->rot, turnRotation, self->rot);
        OrthonormalizeMatrix(&self->rot);
    }
    // Move the placed children; anything moved recomputes the frame unless the caller will
    ListFrame it;
    BeginListWalk(&it, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            PlacedObject* placed = (PlacedObject*)child;
            placed->descriptor()->move(placed, dt, moved);
        }
    }
    if (moved && !parentMoved) {
        RecomputeObjectFrame(self);
    }
    EndListWalk(&it);
}

// AccumulateFrameChain for a moment ahead: the position, rotation, velocity and spin self is to have relative
// to top in lead seconds, from what each object between them expects for itself. Any output may be null.
void ComputeObjectFrameAhead(PlacedObject* self, PlacedObject* top, f32 lead, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    PlacedObject* chain[FRAME_CHAIN_CAPACITY];
    Vec4 sumPos;
    Vec4 sumVel;
    Vec4 sumSpin;
    Mat3 sumRot;
    Mat3 levelRot;
    Vec4 levelPos;
    Vec4 levelVel;
    Vec4 levelSpin;
    s32 depth = 0;
    // The chain from self up to top, then down it, composing each object's pose and motion
    while (self != top) {
        chain[depth++] = self;
        LinkRecord* rec = self->linkRecord;
        if (rec && (rec->flags & LINK_FOLLOWS_FRAME)) {
            self = rec->followed;
        } else {
            self = self->parent;
        }
    }
    sumRot = g_identityMatrix;
    sumPos = g_zeroVector;
    sumVel = g_zeroVector;
    sumSpin = g_zeroVector;
    for (depth--; depth >= 0; depth--) {
        self = chain[depth];
        if (pos || vel) {
            // position += R p; velocity += R v + spin x (R p)
            self->descriptor()->getPositionAhead(self, lead, &levelPos, &levelVel);
            Vu0::Q(levelPos) = Vu0::RotateXyz(sumRot, Vu0::Q(levelPos));
            Vu0::Q(sumPos) = Vu0::Add(Vu0::Q(sumPos), Vu0::Q(levelPos));
            if (vel) {
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Add(Vu0::Q(sumVel), Vu0::Rotate(sumRot, Vu0::Q(levelVel))),
                                          Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(levelPos)));
            }
        }
        self->descriptor()->getRotationAhead(self, lead, &levelRot, &levelSpin);
        if (spin || vel) {
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Rotate(sumRot, Vu0::Q(levelSpin)));
        }
        sumRot = MulRotation(sumRot, levelRot);
    }
    if (pos) {
        *pos = sumPos;
    }
    if (rot) {
        *rot = sumRot;
    }
    if (vel) {
        *vel = sumVel;
    }
    if (spin) {
        *spin = sumSpin;
    }
}

// Converts a position, rotation, velocity and spin from self's frame to top's as the frames are to be in
// lead seconds. Any may be null.
void TransformStateAhead(PlacedObject* self, PlacedObject* top, f32 lead, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    Mat3 frameRot;
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 offset;
    ComputeObjectFrameAhead(self, top, lead, (pos || vel) ? &framePos : NULL, &frameRot, vel ? &frameVel : NULL,
                             (spin || vel) ? &frameSpin : NULL);
    // pos' = P + R pos; vel' = V + R vel + W x (R pos); spin' = W + R spin; rot' = R rot
    if (pos || vel) {
        if (pos) {
            Vu0::Q(offset) = Vu0::Rotate(frameRot, Vu0::Q(*pos));
            Vu0::Q(*pos) = Vu0::Add(Vu0::Q(framePos), Vu0::Q(offset));
        } else {
            offset = g_zeroVector;
        }
    }
    if (vel) {
        Vu0::Q(*vel) = Vu0::Add(Vu0::Add(Vu0::Q(frameVel), Vu0::Rotate(frameRot, Vu0::Q(*vel))),
                                Vu0::Cross(Vu0::Q(frameSpin), Vu0::Q(offset)));
    }
    if (spin) {
        Vu0::Q(*spin) = Vu0::Add(Vu0::Q(frameSpin), Vu0::Rotate(frameRot, Vu0::Q(*spin)));
    }
    if (rot) {
        *rot = MulRotation(frameRot, *rot);
    }
}

// Builds the transform to draw the object with: src when there is one, or the object's own world
// frame without fades.
void BuildPlacedObjectTransform(PlacedObject* self, FadedTransform* src, FadedTransform* dst)
{
    if (src) {
        if (src != dst) {
            *dst = *src;
        }
    } else {
        BuildScaledTransformMatrix(&self->worldPos, &self->worldRot, &g_unitScale, &dst->matrix);
        dst->outerFade = dst->innerFade = 1.0f;
    }
}

// Queues the object's drop shadow: the world's shadow cone (a disk of SHADOW_CONE_SIZE radius
// with its tip that far below), placed at the object, upright, and scaled to the shadow's radius and depth.
void QueueObjectShadow(PlacedObject* self, Camera* camera, FadedTransform* transform)
{
    Vec4 scale;
    FadedTransform shadow;
    Vu0::Q(scale) = Vu0::FromFloats(self->shadowRadiusScale, self->shadowRadiusScale, self->shadowDepthScale);
    BuildPlacedObjectTransform(self, transform, &shadow);
    BuildScaledTransformMatrix((const Vec4*)shadow.matrix.m[3], &g_identityMatrix, &scale, &shadow.matrix);
    PlacedObject* cone = (PlacedObject*)self->world->keyedObjects[WORLD_KEYED_SHADOW_CONE];
    if (cone) {
        cone->descriptor()->queueModelParts(cone, camera, &shadow);
    }
}

// Gets the inverse of the scale a pose source gives.
static inline void GetInverseScale(PoseSource* source, Mat3* inverse)
{
    source->vt->getScaleMatrix(source, inverse);
    inverse->r[0].x = 1.0f / inverse->r[0].x;
    inverse->r[1].y = 1.0f / inverse->r[1].y;
    inverse->r[2].z = 1.0f / inverse->r[2].z;
}

// Stores a transform's rotation without its scale: the product with inverseScale, the inverse of that scale.
static inline void RemoveScaleFromRotation(Mat3* out, const Mat3& inverseScale, const Mat4A& transform)
{
    const u128* p = (const u128*)&inverseScale;
    u128 a0 = p[0];
    u128 a1 = p[1];
    u128 a2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vec4 w;    // unused
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(transform.m[0]));
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(transform.m[1]));
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(transform.m[2]));
    *out = r;
}

// Draws the object, its placed children and its drop shadow for the camera, with a transform (null: the
// object's own frame). A hidden object, one outside the camera's areas, or one that culls as a whole and
// lies outside the camera's planes or beyond its draw distance is not drawn. The transform is faded by
// distance and by a fade in or out, and scaled by the pose source that gives a scale.
void DrawPlacedObjectTree(PlacedObject* self, Camera* camera, FadedTransform* transform)
{
    FadedTransform faded;
    if (self->hidden) {
        return;
    }
    if (self->areaCullMode == PLACED_AREA_CULL_WHOLE && (self->visibilityMask & camera->areaMask) != camera->areaMask) {
        return;
    }
    if (self->fadeCullMode == PLACED_FADE_CULL_WHOLE) {
        f32 fade;
        Vec4* position = transform ? (Vec4*)transform->matrix.m[3] : &self->worldPos;
        u128 toObject = Vu0::Sub(Vu0::Q(*position), Vu0::Q(camera->position));
        u128 radius = Vu0::Scalar(self->boundRadius);
        u128 toDrawn = toObject;    // set again below, but not read there
        if (!IsSphereInFrustum(camera, toDrawn, radius)) {
            return;
        }
        if (!ComputeCameraDistanceFade(camera, toDrawn, &fade, self->boundRadius, self->outerFadeDistance)) {
            return;
        }
        if (fade != 1.0f) {
            BuildPlacedObjectTransform(self, transform, &faded);
            transform = &faded;
            faded.outerFade *= fade;
            toDrawn = Vu0::Sub(Vu0::Q(transform->matrix.m[3]), Vu0::Q(camera->position));
        }
        if (self->innerFadeDistance < self->outerFadeDistance) {
            if (!ComputeCameraDistanceFade(camera, toObject, &fade, self->boundRadius, self->innerFadeDistance)) {
                fade = 0.0f;
            }
            if (fade != 1.0f) {
                BuildPlacedObjectTransform(self, transform, &faded);
                transform = &faded;
                faded.innerFade *= fade;
                toDrawn = Vu0::Sub(Vu0::Q(transform->matrix.m[3]), Vu0::Q(camera->position));
            }
        }
    }
    if (self->objectFade) {
        BuildPlacedObjectTransform(self, transform, &faded);
        transform = &faded;
        faded.outerFade *= self->objectFade->level;
    }
    if (transform) {
        LinkRecord* link = self->linkRecord;
        // Not scaled with its parent: the parent's scale is taken out again
        if (link && (link->flags & LINK_OWN_DRAW_MATRIX) && link->unscaleByParent) {
            PlacedObject* parent = self->parent;
            if (parent) {
                PoseSource* source = parent->scaleSource;
                if (source && parent->linkRecord && (parent->linkRecord->flags & LINK_OWN_DRAW_MATRIX)) {
                    Mat3 unscale;
                    Mat3 rot;
                    GetInverseScale(source, &unscale);
                    BuildPlacedObjectTransform(self, transform, &faded);
                    RemoveScaleFromRotation(&rot, unscale, faded.matrix);
                    BuildMatrixFromRotationAndTranslation((const Vec4*)faded.matrix.m[3], &rot, &faded.matrix);
                    transform = &faded;
                }
            }
        }
    }
    PoseSource* source = self->scaleSource;
    if (source) {
        Mat3 scale;
        Mat4A scaling;
        source->vt->getScaleMatrix(source, &scale);
        BuildMatrixFromRotationAndTranslation(&g_zeroVector, &scale, &scaling);
        BuildPlacedObjectTransform(self, transform, &faded);
        faded.matrix = MultiplyMatrices(faded.matrix, scaling);
        transform = &faded;
    }
    self->descriptor()->draw(self, camera, transform);
    if (!transform) {
        for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
            if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                child->descriptor()->drawTree(child, camera, NULL);
            }
        }
    } else {
        for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
            if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                FadedTransform childTransform;
                Mat4A childMatrix;
                FadedTransform toOwnFrame;
                if (child->linkRecord && (child->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
                    BuildMatrixFromRotationAndTranslation(&child->worldPos, &child->worldRot, &childMatrix);
                    InvertRigidTransform(&self->worldPos, &self->worldRot, &toOwnFrame.matrix);
                    childTransform.matrix = MultiplyMatrices(MultiplyMatrices(transform->matrix, toOwnFrame.matrix), childMatrix);
                } else {
                    BuildMatrixFromRotationAndTranslation(&child->pos, &child->rot, &childMatrix);
                    childTransform.matrix = MultiplyMatrices(transform->matrix, childMatrix);
                }
                childTransform.outerFade = transform->outerFade;
                childTransform.innerFade = transform->innerFade;
                child->descriptor()->drawTree(child, camera, &childTransform);
            }
        }
    }
    if (self->shadowRadiusScale > 0.0f) {
        QueueObjectShadow(self, camera, transform);
    }
}

// Draws the object's model, keeping the transform in the link record for the objects linked to it.
void DrawPlacedObject(PlacedObject* self, Camera* camera, FadedTransform* transform)
{
    self->descriptor()->updateLinkConstraint(self);
    if (self->linkRecord && (self->linkRecord->flags & LINK_OWN_DRAW_MATRIX)) {
        if (transform) {
            self->linkRecord->hasDrawMatrix = 1;
            self->linkRecord->drawMatrix = transform->matrix;
        } else {
            self->linkRecord->hasDrawMatrix = 0;
        }
    }
    self->descriptor()->queueModelParts(self, camera, transform);
}

// Moves a part's fade toward half while the part obstructs the camera's view (until fadeUntil), or back to whole.
static inline void StepPartFade(ModelPartState* state)
{
    f32 goal = g_gameClock.elapsed < state->fadeUntil ? 0.5f : 1.0f;
    if (goal != state->fade) {
        state->fade = ApproachValueWithRamp(state->fade, goal, g_gameClock.dt, &g_fadeRampProfile.ramp, NULL);
    }
}

// Sets the weight of each of the model's morph channels, from the pose source that gives it or as the level data does.
static inline void UpdateMorphWeights(PlacedObject* self)
{
    if (self->morphSources) {
        for (s32 index = 0; index < self->model.morphWeightCount; index++) {
            if (self->morphSources[index]) {
                ApplyPoseSourceMorphWeight(self->morphSources[index], index);
            } else {
                self->model.morphWeights[index] = self->model.defaultMorphWeights[index];
            }
        }
    }
}

// Queues a part's request, its transform turned for it alone by the part's extra matrix and to face the camera.
static inline void QueueModelPart(PlacedObject* self, Camera* camera, const ModelPart* part, ModelPartRequest* request)
{
    if (part->matrix || part->cameraFacing) {
        Mat4A saved = request->transform.matrix;
        if (part->matrix) {
            request->transform.matrix = MultiplyMatrices(request->transform.matrix, *part->matrix);
        }
        if (part->cameraFacing) {
            BuildCameraFacingMatrix(self, camera, part->cameraFacing, &request->pos, &request->transform.matrix);
        }
        QueueDeferredRequest((DeferredRequest*)request);
        request->transform.matrix = saved;
    } else {
        QueueDeferredRequest((DeferredRequest*)request);
    }
}

// Queues a draw request for each visible part of the object's model. A part is skipped when its
// areas hide it from the camera, its sphere is outside the camera's planes, or its fades leave
// nothing of it. The bone matrices and morph weights are brought up to date only when some part is
// drawn.
void QueuePlacedObjectModelParts(PlacedObject* self, Camera* camera, FadedTransform* src)
{
    ModelPartRequest request;
    ModelPartState* state = NULL;
    s32 drawn = 0;
    FillMemory(&request, 0, sizeof(request));
    BuildPlacedObjectTransform(self, src, &request.transform);
    request.callback = DrawModelPart;
    request.obj = self;
    request.model = &self->model;
    f32 baseOuterFade = request.transform.outerFade;
    f32 baseInnerFade = request.transform.innerFade;
    // Each part: its state, its position, its culling and fades, then its request
    for (s32 i = 0; i < self->model.partCount; i++) {
        ModelPart* part = &self->model.parts[i];
        request.part = part;
        if (self->model.partStates) {
            state = request.state = &self->model.partStates[i];
            if (self->areaCullMode == PLACED_AREA_CULL_PER_PART && (state->areaMask & camera->areaMask) != camera->areaMask) {
                continue;
            }
        }
        // A shared mesh is already in world space
        if (self->flags & PLACED_FLAG_MESH_SHARED) {
            request.pos = part->pos;
        } else {
            TransformByMatrixWithW(&request.transform.matrix, &part->pos, 1.0f, &request.pos);
        }
        u128 toPart = Vu0::Sub(Vu0::Q(request.pos), Vu0::Q(camera->position));
        // Culled by the camera planes; culling per part also fades by distance, the whole part and then
        // its outlines
        if (self->fadeCullMode == PLACED_FADE_CULL_PER_PART) {
            f32 fade;
            if (!IsSphereInFrustum(camera, toPart, part->radius)) {
                continue;
            }
            if (!ComputeCameraDistanceFade(camera, toPart, &fade, part->radius, part->outerFadeDistance)) {
                continue;
            }
            request.transform.outerFade = baseOuterFade * fade;
            // Bug: a part whose outlines have no shorter range than the part keeps the outline fade of the part before
            // it.
            if (part->outlineCount && part->innerFadeDistance < part->outerFadeDistance) {
                if (!ComputeCameraDistanceFade(camera, toPart, &fade, part->radius, part->innerFadeDistance)) {
                    request.transform.innerFade = 0.0f;
                } else {
                    request.transform.innerFade = baseInnerFade * fade;
                }
            }
        } else {
            if (!src && !IsSphereInFrustum(camera, toPart, Vu0::LoadScalar(part->radius))) {
                continue;
            }
            request.transform.outerFade = baseOuterFade;
            request.transform.innerFade = baseInnerFade;
        }
        // A facing fade: by how squarely the part's axis points at the camera, through its cubic
        if (part->angleFade) {
            Vec4 axis;
            FadedTransform* transform = &request.transform;
            Vu0::Set(axis, Vu0::NormalizeOr(Vu0::RotateXyz(transform->matrix, Vu0::Vec::Of(part->angleFade->axis)),
                                            Vu0::Vec::Of(g_zeroVector)));
            f32 facing = fabsf(Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(axis), Vu0::Q(g_camera->forward))));
            request.transform.outerFade *= ClampToRange(&g_unitRange, part->angleFade->cubic.Eval(facing));
        }
        if (state) {
            StepPartFade(state);
            request.transform.outerFade *= state->fade;
        }
        if (request.transform.outerFade <= 0.0f) {
            continue;
        }
        drawn = 1;
        SetModelPartDepth(&request, part, toPart);
        request.group = part->drawGroup;
        request.transform.innerFade *= request.transform.outerFade;
        // A partly faded part is drawn with the translucent ones
        if (request.transform.outerFade != 1.0f) {
            switch (request.group) {
            case DRAW_GROUP_PARTS:
            case DRAW_GROUP_SORTED_PARTS:
            case DRAW_GROUP_PARTS_LATE:
            case DRAW_GROUP_SORTED_PARTS_LATE:
                request.group = DRAW_GROUP_TRANSLUCENT;
                break;
            case DRAW_GROUP_OUTLINES:
            case DRAW_GROUP_OUTLINES_LATE:
                request.group = DRAW_GROUP_TRANSLUCENT_ALTERNATE;
                break;
            }
        }
        CallFollowObject(part->animator, self, &request);
        QueueModelPart(self, camera, part, &request);
    }
    if (drawn) {
        self->descriptor()->updateBoneMatrices(self, src);
        UpdateMorphWeights(self);
    }
}

// Draws the object's model as a flat beam from one point to another, its width across the line of
// sight. Nothing is drawn when the beam points straight at the viewer.
void DrawBeamBetweenPoints(PlacedObject* self, Camera* camera, Vec4* from, Vec4* to, f32 width, f32 fade)
{
    Mat3 basis;
    Vec4 toStart;
    FadedTransform out;
    Vu0::Q(basis.r[2]) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    Vu0::Q(toStart) = Vu0::Sub(Vu0::Q(*from), Vu0::Q(camera->position));
    Vu0::Q(basis.r[1]) = Vu0::Cross(Vu0::Q(toStart), Vu0::Q(basis.r[2]));
    f32 len = NormalizeVector(basis.r[1], g_zeroVector);
    // The third axis completes the basis
    if (len > 0.01f) {
        Vu0::Q(basis.r[0]) = Vu0::Cross(Vu0::Q(basis.r[1]), Vu0::Q(basis.r[2]));
        Vu0::Q(basis.r[0]) = Vu0::Normalize(Vu0::Q(basis.r[0]));
        Vu0::Q(basis.r[1]) = Vu0::MulX(Vu0::Q(basis.r[1]), Vu0::Scalar(width));
        Vu0::Q(basis.r[2]) = Vu0::MulX(Vu0::Q(basis.r[2]), Vu0::Scalar(1.0f / BEAM_MODEL_LENGTH));
        BuildMatrixFromRotationAndTranslation(from, &basis, &out.matrix);
        out.outerFade = out.innerFade = fade;
        self->descriptor()->queueModelParts(self, camera, &out);
    }
}

// Gives the object an outline color of its own (RGBA).
static inline void GiveOutlineColor(PlacedObject* self, u32 rgba)
{
    self->model.outlineColorWord = rgba;
    self->model.outlineFlags |= MODEL_OUTLINE_OWN_COLOR;
}

// Gives the object and the placed objects below it an outline color of their own (RGBA).
void SetObjectTreeOutlineColor(PlacedObject* self, u32 rgba)
{
    ListFrame frame;
    GiveOutlineColor(self, rgba);
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreeOutlineColor(child, rgba);
        }
    }
}

// Gives the object alone an outline color of its own (RGBA).
void SetObjectOutlineColor(PlacedObject* self, u32 rgba)
{
    GiveOutlineColor(self, rgba);
}

// Pulses the outline color of the object and the objects below it between the pulse's two colors,
// given as hue (degrees), saturation and value (0 to 255).
void UpdateOutlinePulse(PlacedObject* self, f32 dt)
{
    Vec4 hsv;
    OutlinePulse* pulse = self->outlinePulse;
    f32 blend = Sine(FloatRemainder(g_gameClock.time, pulse->period) * TWO_PI / pulse->period) * 0.5f + 0.5f;
    Vu0::Q(hsv) = Vu0::Add(Vu0::MulX(Vu0::Q(pulse->highColor), Vu0::Scalar(blend)),
                           Vu0::MulX(Vu0::Q(pulse->lowColor), Vu0::Scalar(1.0f - blend)));
    Vec4 rgb;
    Rgba color;
    ConvertHsv255ToRgb255(&hsv, &rgb);
    color.r = (s32)rgb.x;
    color.g = (s32)rgb.y;
    color.b = (s32)rgb.z;
    color.a = GS_ALPHA_ONE;
    SetObjectTreeOutlineColor(self, color.word);
}

// Hands every model part of the object and of its placed children to the portrait window that shows
// it: they are drawn in the portrait group and lit by the window's light.
void SetObjectTreePortraitWindow(PlacedObject* self, PortraitWindow* window)
{
    ListFrame frame;
    for (s32 i = 0; i < self->model.partCount; i++) {
        ModelPart* part = &self->model.parts[i];
        part->drawGroup = DRAW_GROUP_PORTRAIT;
        part->portraitWindow = window;
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreePortraitWindow(child, window);
        }
    }
}

// Gives the object a fade if it has none, full when the object is attached and empty otherwise.
void EnsureObjectFade(PlacedObject* self)
{
    if (!self->objectFade) {
        self->objectFade = AddObjectFade(self);
        if (IsObjectAttached(self)) {
            self->objectFade->level = 1.0f;
        } else {
            self->objectFade->level = 0.0f;
        }
    }
}

// Fades the object in over time seconds, attaching it first when it is out of the tree.
// Bug: for a time of 0 the rate covers what is left of the fade in a second (StepObjectFade), not at once.
void FadeInPlacedObject(PlacedObject* self, f32 time)
{
    if (!IsObjectAttached(self) || self->objectFade) {
        EnsureObjectFade(self);
        self->desc->addToParent(self);
        if (time == 0.0f) {
            self->objectFade->rate = MaxF(0.0f, 1.0f - self->objectFade->level + 0.0001f);
        } else {
            self->objectFade->rate = 1.0f / time;
        }
    }
}

// Fades the object out over time seconds.
// Bug: a time of 0 takes a second, as in FadeInPlacedObject.
void FadeOutPlacedObject(PlacedObject* self, f32 time)
{
    if (IsObjectAttached(self)) {
        EnsureObjectFade(self);
        if (time == 0.0f) {
            self->objectFade->rate = MinF(0.0f, -self->objectFade->level - 0.0001f);
        } else {
            self->objectFade->rate = -1.0f / time;
        }
    }
}

// Turns a model part's matrix, about its position pos, to face the camera (a billboard): first its
// x axis onto the camera's backward direction, then its z axis, flattened across the view, onto the
// camera's up. object and facing are unused.
void BuildCameraFacingMatrix(PlacedObject* object, Camera* camera, s32 facing, const Vec4* pos, Mat4A* matrix)
{
    Vec4 back;
    Mat3 rot;
    Mat4A turn;
    Mat4A offset;
    Vu0::Q(back) = Vu0::Negate(Vu0::Q(camera->forward));
    BuildShortestArcRotation((const Vec4*)matrix, &back, &rot);
    offset = *matrix;
    offset.m[3][0] -= pos->x;
    offset.m[3][1] -= pos->y;
    offset.m[3][2] -= pos->z;
    BuildMatrixFromRotationAndTranslation(&g_zeroVector, &rot, &turn);
    *matrix = MultiplyMatrices(turn, offset);
    Vec4 across;
    Vu0::Q(across) = Vu0::PartAcross(Vu0::Q(matrix->m[2]), Vu0::Q(back));
    BuildShortestArcRotation(&across, &camera->up, &rot);
    BuildMatrixFromRotationAndTranslation(pos, &rot, &turn);
    *matrix = MultiplyMatrices(turn, *matrix);
}

// Copies a placed object with its children.
void ClonePlacedObject(PlacedObject* self, PlacedObject* src)
{
    ListFrame it;
    BeginListWalk(&it, &src->children);
    self->desc->copyFrom(self, src);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        CreateObjectCopy(child, self->world, self);
    }
    if ((self->desc->flags & CLASS_FLAG_COLLIDER) && !self->parent) {
        UpdateAnchorModeFlags((Collider*)self);
    }
    EndListWalk(&it);
}

// Gives a copied object its own copy of a spring, unless it is the shared default.
static inline void CopyOwnSpring(SpringGains** spring, SpringGains* defaultSpring)
{
    if (*spring != defaultSpring) {
        *spring = (SpringGains*)CopyToFrontMemory(sizeof(SpringGains), *spring);
    }
}

// Copies a placed object without its children. The copy keeps its own place in the tree and in the
// world's lists, and gets its own link record, rest and aim pose sources, projector, sound, outline pulse and
// springs. Ramps other than the defaults stay shared with src.
// Bug: until the copy is started it shares morphSources too, and choosing its pose sources here clears them for src.
// morphPresetSource and objectFade stay shared, so a morph preset or a fade of the one works on the other's.
void CopyPlacedObject(PlacedObject* self, PlacedObject* src)
{
    // What belongs to the copy itself: its place in the lists, its cluster, root and pose sources
    PlacedObject* savedClusterOwner = self->clusterOwner;
    PlacedObject* savedRoot = self->root;
    ListLink savedRootListLink = self->rootListLink;
    bool savedInActiveLists = self->inActiveLists;
    ListLink savedActiveRootLink = self->activeRootLink;
    ListLink savedClusterLink = self->clusterLink;
    ObjectList savedCluster = self->cluster;
    ObjectList savedPoseSources = self->poseSources;
    CopyObjectData(self, src);
    CopyPlacedObjectModel(&self->model, self, &src->model);
    if (self->linkRecord) {
        self->linkRecord = (LinkRecord*)CopyToFrontMemory(sizeof(LinkRecord), self->linkRecord);
    }
    // Put them back; the copy has no children of its own yet
    ClearList(&self->children);
    self->rootListLink = savedRootListLink;
    self->activeRootLink = savedActiveRootLink;
    self->clusterLink = savedClusterLink;
    self->cluster = savedCluster;
    self->clusterOwner = savedClusterOwner;
    self->root = savedRoot;
    self->inActiveLists = savedInActiveLists;
    self->poseSources = savedPoseSources;
    self->descriptor()->chooseActivePoseSources(self);
    // Its own copies of the pose sources and records of src
    if (src->restPoseSource) {
        self->restPoseSource = ClonePoseSource(src->restPoseSource, self->world, self);
        InsertPoseSource(self, self->restPoseSource);
    }
    if (src->targetAimSource) {
        self->targetAimSource = (TargetAimPoseSource*)ClonePoseSource(src->targetAimSource, self->world, self);
        InsertPoseSource(self, self->targetAimSource);
    }
    if (src->velocityAimSource) {
        self->velocityAimSource = (VelocityAimPoseSource*)ClonePoseSource(src->velocityAimSource, self->world, self);
        InsertPoseSource(self, self->velocityAimSource);
    }
    if (src->projector) {
        TextureProjector* projector = (TextureProjector*)TakePoolSlot(&self->world->projectorPool);
        CopyMemory(projector, src->projector, sizeof(TextureProjector));
        ClearListLinks((ListLink*)&projector->next);
        self->projector = projector;
        AppendToList(&self->world->projectors, projector);
    }
    if (src->soundParams) {
        self->soundParams = (SoundParams*)CopyToFrontMemory(sizeof(SoundParams), src->soundParams);
    }
    if (src->outlinePulse) {
        self->outlinePulse = (OutlinePulse*)CopyToFrontMemory(sizeof(OutlinePulse), src->outlinePulse);
    }
    if ((self->flags & PLACED_FLAG_CAMERA_TRACKED) && IsObjectAttached(self)) {
        AddCameraTrackedObject(g_camera, self);
    }
    // Springs other than the defaults are its own too
    CopyOwnSpring(&self->positionSpring, &g_defaultPositionSpring);
    CopyOwnSpring(&self->velocitySpring, &g_defaultVelocitySpring);
    CopyOwnSpring(&self->rotationSpring, &g_defaultRotationSpring);
    CopyOwnSpring(&self->spinSpring, &g_defaultSpinSpring);
}

// Starts the object's sound when it is attached during play; at load StartPlacedObject does.
void HandlePlacedObjectNotification(PlacedObject* self, s32 kind, void* arg)
{
    if (kind == OBJECT_NOTIFY_ATTACHED) {
        if (self->soundParams && g_gameClock.time != 0.0f && !self->soundParams->sound) {
            StartOwnSound(self);
        }
    }
}

// Sets the position (in the parent's frame) and tells the listeners the world position before.
void SetPlacedObjectPosition(PlacedObject* self, const Vec4* pos)
{
    MoveNotice notice;
    notice.before = self->worldPos;
    notice.object = self;
    self->pos = *pos;
    RecomputeObjectFrame(self);
    if (self->positionSource) {
        UnsettlePoseSource(self->positionSource);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_MOVED, &notice);
}

// Sets the rotation (in the parent's frame) and tells the listeners.
void SetPlacedObjectRotation(PlacedObject* self, const Mat3* rot)
{
    self->rot = *rot;
    RecomputeObjectFrame(self);
    if (self->rotationSource) {
        UnsettlePoseSource(self->rotationSource);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_ROTATED, self);
}

// Sets the velocity, which wakes the object when it is not negligible.
void SetPlacedObjectVelocity(PlacedObject* self, const Vec4* velocity)
{
    self->velocity = *velocity;
    if (self->positionSource) {
        UnsettlePoseSource(self->positionSource);
    }
    if (!IsVelocityNegligible(velocity)) {
        ResetRootRestFrames(self);
    }
}

// Sets the velocity from three floats.
void SetPlacedObjectVelocityFromFloats(PlacedObject* self, f32 x, f32 y, f32 z)
{
    Vec4 velocity;
    velocity.x = x;
    velocity.y = y;
    velocity.z = z;
    self->descriptor()->setVelocity(self, &velocity);
}

// Sets the spin, which wakes the object when it is not negligible.
void SetPlacedObjectSpin(PlacedObject* self, const Vec4* spin)
{
    self->spin = *spin;
    if (self->rotationSource) {
        UnsettlePoseSource(self->rotationSource);
    }
    if (!IsSpinNegligible(spin)) {
        ResetRootRestFrames(self);
    }
}

// Sets the spin from three floats.
void SetPlacedObjectSpinFromFloats(PlacedObject* self, f32 x, f32 y, f32 z)
{
    Vec4 spin;
    spin.x = x;
    spin.y = y;
    spin.z = z;
    self->descriptor()->setSpin(self, &spin);
}

// Sets the velocity from a vector in the object's own frame.
void SetPlacedObjectLocalVelocity(PlacedObject* self, const Vec4* localVel)
{
    Vec4 velocity;
    Vu0::Q(velocity) = Vu0::Rotate(self->rot, Vu0::Q(*localVel));
    self->descriptor()->setVelocity(self, &velocity);
}

// The velocity in the object's own frame.
void GetPlacedObjectLocalVelocity(PlacedObject* self, Vec4* out)
{
    Vu0::Q(*out) = Vu0::RotateTransposed(self->rot, Vu0::Q(self->velocity));
}

// Moves self to other's world position and rotation, with its velocity and spin and, for two
// two-segment chains, its angle. Each placed child follows other's child of the same id.
void CopyPlacedObjectFrame(PlacedObject* self, PlacedObject* other)
{
    Vec4 pos;
    Vec4 vel;
    Vec4 spin;
    Mat4A rot;
    TransformPointBetweenFrames(NULL, self->parent, &other->worldPos, &pos);
    TransformRotationBetweenFrames(NULL, self->parent, &other->worldRot, (Mat3*)&rot);
    ConvertMotionBetweenObjectFrames(other->parent, self->parent, &other->worldPos, &other->velocity,
                                     &other->spin, NULL, NULL, &vel, &spin, NULL, NULL);
    self->descriptor()->setPosition(self, &pos);
    self->descriptor()->setRotation(self, (Mat3*)&rot);
    self->descriptor()->setVelocity(self, &vel);
    self->descriptor()->setSpin(self, &spin);
    if (self->linkRecord && (self->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)
        && other->linkRecord && (other->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        self->linkRecord->chainTwist = other->linkRecord->chainTwist;
        self->linkRecord->chainTwistRate = other->linkRecord->chainTwistRate;
    }
    // Each placed child copies the frame of other's child with its id, unless its link record
    // gives its frame
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (!(child->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            continue;
        }
        PlacedObject* match = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_CHILDREN, child->id, other);
        if (!match || !(match->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            continue;
        }
        if (child->linkRecord && (child->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
            continue;
        }
        child->descriptor()->copyFrameFrom(child, match);
    }
}

// The motion of a world point as the frames from self up to top carry it, in top's frame:
// its velocity (each level's own, plus the point's orbit around it), the summed spin, its
// acceleration (each level's own, plus the centripetal and tangential terms) and the summed angular
// acceleration. Any output may be null.
void ComputeObjectMotionInFrame(PlacedObject* self, PlacedObject* top, Vec4* point, Vec4* vel, Vec4* spin, Vec4* accel,
                                Vec4* spinAccel)
{
    PlacedObject* chain[FRAME_CHAIN_CAPACITY];
    Vec4 sumSpin;
    Vec4 sumSpinAccel;
    if (vel) {
        Vu0::Q(*vel) = Vu0::Zero();
    }
    if (accel) {
        Vu0::Q(*accel) = Vu0::Zero();
    }
    Vu0::Q(sumSpin) = Vu0::Zero();
    Vu0::Q(sumSpinAccel) = Vu0::Zero();
    // The chain from self up to top, through the followed object of one that follows another
    PlacedObject* link = self;
    PlacedObject** cursor = chain;
    while (link != top) {
        *cursor++ = link;
        link = GetFrameObject(link, LINK_FOLLOWS_FRAME);
    }
    PlacedObject* prev = NULL;
    // Down from the top: sum the spins and their accelerations, and add each level's motion of the
    // point
    for (cursor--; cursor >= chain; cursor--) {
        link = *cursor;
        if (vel || spin || accel) {
            Vec4 levelSpin;
            TransformDirectionBetweenFrames(prev, top, &link->spin, &levelSpin);
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Q(levelSpin));
        }
        if (spinAccel || accel) {
            Vec4 levelSpinAccel;
            TransformDirectionBetweenFrames(prev, top, &link->spinAcceleration, &levelSpinAccel);
            Vu0::Q(sumSpinAccel) = Vu0::Add(Vu0::Q(sumSpinAccel), Vu0::Q(levelSpinAccel));
        }
        if (vel || accel) {
            Vec4 offset;
            Vec4 orbitVel;
            Vec4* at = cursor > chain ? &cursor[-1]->worldPos : point;
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*at), Vu0::Q(link->worldPos));
            TransformDirectionBetweenFrames(NULL, top, &offset, &offset);
            Vu0::Q(orbitVel) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(offset));
            if (vel) {
                Vec4 levelVel;
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(orbitVel));
                TransformDirectionBetweenFrames(prev, top, &link->velocity, &levelVel);
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(levelVel));
            }
            if (accel) {
                Vec4 levelAccel;
                Vec4 centripetal;
                Vec4 tangential;
                Vu0::Q(centripetal) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(orbitVel));
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(centripetal));
                Vu0::Q(tangential) = Vu0::Cross(Vu0::Q(sumSpinAccel), Vu0::Q(offset));
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(tangential));
                TransformDirectionBetweenFrames(prev, top, &link->acceleration, &levelAccel);
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(levelAccel));
            }
        }
        prev = link;
    }
    if (spin) {
        *spin = sumSpin;
    }
    if (spinAccel) {
        *spinAccel = sumSpinAccel;
    }
}

// Composes the position, rotation, velocity and spin of each frame from self up to top (through a
// followed object instead of the parent, for a link record that says so). Each output, which may be
// null, is an array of depthCount entries: entry 0 is self relative to top, the next its parent,
// and those past the chain top itself.
void AccumulateFrameChain(PlacedObject* self, PlacedObject* top, s32 depthCount, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    PlacedObject* chain[FRAME_CHAIN_CAPACITY];
    Vec4 sumPos;
    Vec4 sumVel;
    Vec4 sumSpin;
    Mat3 sumRot;
    Mat3 nextRot;
    s32 depth = 0;
    while (self != top) {
        chain[depth++] = self;
        self = GetFrameObject(self, LINK_FOLLOWS_FRAME);
    }
    sumPos = g_zeroVector;
    sumRot = g_identityMatrix;
    sumVel = g_zeroVector;
    sumSpin = g_zeroVector;
    // Depths beyond the chain hold the top's own frame
    while (depth < depthCount) {
        depthCount--;
        if (pos) {
            pos[depthCount] = sumPos;
        }
        if (rot) {
            rot[depthCount] = sumRot;
        }
        if (vel) {
            vel[depthCount] = sumVel;
        }
        if (spin) {
            spin[depthCount] = sumSpin;
        }
    }
    // Down from the top: position += R p, velocity += R v + spin x (R p), spin += R w, R = R r;
    // each depth asked for is stored
    for (depth--; depth >= 0; depth--) {
        self = chain[depth];
        if (pos || vel) {
            Vec4 levelPos;
            Vu0::Q(levelPos) = Vu0::RotateXyz(sumRot, Vu0::Q(self->pos));
            Vu0::Q(sumPos) = Vu0::Add(Vu0::Q(sumPos), Vu0::Q(levelPos));
            if (vel) {
                Vec4 levelVel;
                Vec4 orbitVel;
                Vu0::Q(levelVel) = Vu0::Rotate(sumRot, Vu0::Q(self->velocity));
                Vu0::Q(orbitVel) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(levelPos));
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Q(sumVel), Vu0::Q(levelVel));
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Q(sumVel), Vu0::Q(orbitVel));
            }
        }
        if (spin || vel) {
            Vec4 levelSpin;
            Vu0::Q(levelSpin) = Vu0::Rotate(sumRot, Vu0::Q(self->spin));
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Q(levelSpin));
        }
        nextRot = MulRotationDirect(sumRot, self->rot);
        sumRot = nextRot;
        if (depth < depthCount) {
            if (pos) {
                pos[depth] = sumPos;
            }
            if (rot) {
                rot[depth] = sumRot;
            }
            if (vel) {
                vel[depth] = sumVel;
            }
            if (spin) {
                spin[depth] = sumSpin;
            }
        }
        IgnoreVector(&sumPos);  // does nothing
    }
}

// Converts a position, rotation, velocity and spin from self's frame to that of its ancestor top.
// Any may be null.
void TransformStateToAncestorFrame(PlacedObject* self, PlacedObject* top, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    Mat3 frameRot;
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    // The frame from self up to top, then each value through it
    AccumulateFrameChain(self, top, 1, (pos || vel) ? &framePos : NULL, &frameRot, vel ? &frameVel : NULL,
                         (spin || vel) ? &frameSpin : NULL);
    if (pos || vel) {
        Vec4 offset;
        if (pos) {
            Vu0::Q(offset) = Vu0::Rotate(frameRot, Vu0::Q(*pos));
            Vu0::Q(*pos) = Vu0::Add(Vu0::Q(framePos), Vu0::Q(offset));
        } else {
            offset = g_zeroVector;
        }
        if (vel) {
            Vec4 turnedVel;
            Vec4 orbitVel;
            Vu0::Q(turnedVel) = Vu0::Rotate(frameRot, Vu0::Q(*vel));
            Vu0::Q(orbitVel) = Vu0::Cross(Vu0::Q(frameSpin), Vu0::Q(offset));
            Vu0::Q(frameVel) = Vu0::Add(Vu0::Q(frameVel), Vu0::Q(turnedVel));
            Vu0::Q(*vel) = Vu0::Add(Vu0::Q(frameVel), Vu0::Q(orbitVel));
        }
    }
    if (spin) {
        Vec4 turnedSpin;
        Vu0::Q(turnedSpin) = Vu0::Rotate(frameRot, Vu0::Q(*spin));
        Vu0::Q(*spin) = Vu0::Add(Vu0::Q(frameSpin), Vu0::Q(turnedSpin));
    }
    if (rot) {
        Mat3 turned;
        turned = MulRotation(frameRot, *rot);
        *rot = turned;
    }
}

// Converts a point from one object's frame to another's (null: the world).
void TransformPointBetweenFrames(PlacedObject* from, PlacedObject* to, const Vec4* in, Vec4* out)
{
    Vec4 world;
    Vec4 local;
    if (from != to) {
        if (from) {
            Vu0::Q(world) = Vu0::Rotate(from->worldRot, Vu0::Q(*in));
            Vu0::Q(world) = Vu0::Add(Vu0::Q(from->worldPos), Vu0::Q(world));
            in = &world;
        }
        if (to) {
            Vu0::Q(local) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(to->worldPos));
            Vu0::Q(*out) = Vu0::RotateTransposed(to->worldRot, Vu0::Q(local));
            return;
        }
    }
    *out = *in;
}

// Converts a direction from one object's frame to another's (null: the world).
void TransformDirectionBetweenFrames(PlacedObject* from, PlacedObject* to, const Vec4* in, Vec4* out)
{
    Vec4 world;
    Vec4 local;
    if (from != to) {
        if (from) {
            Vu0::Q(world) = Vu0::Rotate(from->worldRot, Vu0::Q(*in));
            in = &world;
        }
        if (to) {
            Vu0::Q(local) = Vu0::RotateTransposed(to->worldRot, Vu0::Q(*in));
            *out = local;
            return;
        }
    }
    *out = *in;
}

// Converts a rotation from one object's frame to another's (null: the world).
void TransformRotationBetweenFrames(PlacedObject* from, PlacedObject* to, Mat3* in, Mat3* out)
{
    Mat3 world;
    Mat3 local;
    if (from != to) {
        if (from) {
            MulRotationInto(&world, from->worldRot, *in);
            in = &world;
        }
        if (to) {
            local = ComputeRotationInFrame(to->worldRot, *in);
            *out = local;
            return;
        }
    }
    *out = *in;
}

// Whether the pose source that gives the position or the rotation is self-driven: the object
// steers after it instead of being placed by it.
s32 HasSelfDrivenPoseSource(PlacedObject* self)
{
    PoseSource* source = self->positionSource;
    if (source && source->positionMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        return 1;
    }
    source = self->rotationSource;
    if (source && source->rotationMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        return 1;
    }
    return 0;
}

// Releases the self-driven pose sources that give the object's position and rotation.
void ReleaseSelfDrivenPoseSources(PlacedObject* self)
{
    while (self->positionSource && self->positionSource->positionMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        self->positionSource->vt->release(self->positionSource, 0);
    }
    while (self->rotationSource && self->rotationSource->rotationMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        self->rotationSource->vt->release(self->rotationSource, 0);
    }
}

// Converts a direction from one object's frame to another's. Does nothing when in is null.
static inline void TransformIfGiven(PlacedObject* from, PlacedObject* to, const Vec4* in, Vec4* out)
{
    if (in) {
        TransformDirectionBetweenFrames(from, to, in, out);
    }
}

// Adds a term to a sum, unless wanted is null.
static inline void AddIfWanted(const Vec4* wanted, Vec4& sum, const Vec4& term)
{
    if (wanted) {
        Vu0::Q(sum) = Vu0::Add(Vu0::Q(sum), Vu0::Q(term));
    }
}

// Takes a term from a sum, unless wanted is null.
static inline void SubtractIfWanted(const Vec4* wanted, Vec4& sum, const Vec4& term)
{
    if (wanted) {
        Vu0::Q(sum) = Vu0::Sub(Vu0::Q(sum), Vu0::Q(term));
    }
}

// Converts the motion of a world point (velocity, spin, acceleration and angular acceleration) from
// one object's frame to another's (null: the world), through their common ancestor: from's own
// motion at the point is added and to's is taken away. An output may be null, and then its input too.
void ConvertMotionBetweenObjectFrames(PlacedObject* from, PlacedObject* to, Vec4* point, Vec4* inVel, Vec4* inSpin,
                                      Vec4* inAccel, Vec4* inSpinAccel, Vec4* outVel, Vec4* outSpin, Vec4* outAccel,
                                      Vec4* outSpinAccel)
{
    Vec4 vel;
    Vec4 spin;
    Vec4 accel;
    Vec4 spinAccel;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 frameAccel;
    Vec4 frameSpinAccel;
    PlacedObject* root = FindCommonAncestor(from, to);
    // Each vector into the common ancestor's frame
    TransformIfGiven(from, root, inVel, &vel);
    TransformIfGiven(from, root, inSpin, &spin);
    TransformIfGiven(from, root, inAccel, &accel);
    TransformIfGiven(from, root, inSpinAccel, &spinAccel);
    // Plus from's motion at the point, less to's
    if (from) {
        ComputeObjectMotionInFrame(from, root, point, inVel ? &frameVel : NULL, inSpin ? &frameSpin : NULL,
                                   inAccel ? &frameAccel : NULL, inSpinAccel ? &frameSpinAccel : NULL);
        AddIfWanted(inVel, vel, frameVel);
        AddIfWanted(inSpin, spin, frameSpin);
        AddIfWanted(inAccel, accel, frameAccel);
        AddIfWanted(inSpinAccel, spinAccel, frameSpinAccel);
    }
    if (to) {
        ComputeObjectMotionInFrame(to, root, point, outVel ? &frameVel : NULL, outSpin ? &frameSpin : NULL,
                                   outAccel ? &frameAccel : NULL, outSpinAccel ? &frameSpinAccel : NULL);
        SubtractIfWanted(outVel, vel, frameVel);
        SubtractIfWanted(outSpin, spin, frameSpin);
        SubtractIfWanted(outAccel, accel, frameAccel);
        SubtractIfWanted(outSpinAccel, spinAccel, frameSpinAccel);
    }
    // Then into to's frame
    if (outVel) {
        TransformDirectionBetweenFrames(root, to, &vel, outVel);
    }
    if (outSpin) {
        TransformDirectionBetweenFrames(root, to, &spin, outSpin);
    }
    if (outAccel) {
        TransformDirectionBetweenFrames(root, to, &accel, outAccel);
    }
    if (outSpinAccel) {
        TransformDirectionBetweenFrames(root, to, &spinAccel, outSpinAccel);
    }
}

// Where a position source puts an object, and how fast it moves there; without one, where the object is, at rest.
static inline void GetTargetPosition(PlacedObject* self, PoseSource* source, Vec4* pos, Vec4* velocity)
{
    if (source) {
        source->vt->getPosition(source, 0.0f, pos, velocity);
    } else {
        *pos = self->pos;
        *velocity = g_zeroVector;
    }
}

// The same for a rotation source: the rotation it gives an object, and how it spins.
static inline void GetTargetRotation(PlacedObject* self, PoseSource* source, Mat3* rot, Vec4* spin)
{
    if (source) {
        source->vt->getRotation(source, 0.0f, rot, spin);
    } else {
        *rot = self->rot;
        *spin = g_zeroVector;
    }
}

// Works out how an object steers toward the pose its pose sources give: the heading, pitch (null: it
// follows on the ground) and speed toward the target. The speed grows with the distance by a
// quadratic (curve, clamped to limits; null for the defaults) and the target's own velocity is
// added. Once there the object takes the target's heading and pitch, or keeps currentHeading when no
// source gives a rotation. dt is unused.
void ComputeFollowSteering(f32 dt, f32 currentHeading, PlacedObject* self, PaddedQuadratic* curve, ValueRange* limits,
                           f32* heading, f32* pitch, f32* speed)
{
    Vec4 offset;
    Vec4 pull;
    Vec4 direction;
    Vec4 targetPos;
    Vec4 targetVel;
    Vec4 targetSpin;
    Mat3 targetRot;
    if (!curve) {
        curve = &g_defaultFollowSpeedCurve;
    }
    if (!limits) {
        limits = &g_defaultFollowSpeedLimits;
    }
    PoseSource* rotationSource = self->rotationSource;
    GetTargetPosition(self, self->positionSource, &targetPos, &targetVel);
    GetTargetRotation(self, rotationSource, &targetRot, &targetSpin);
    Vu0::Set(offset, Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(self->pos)));
    if (!pitch) {
        offset.z = 0.0f;
    }
    f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(offset)));
    f32 targetSpeed = Vu0::ToFloat(Vu0::Length(Vu0::Q(targetVel)));
    switch (self->followState) {
    case FOLLOW_MOVING:
        if (distance < FOLLOW_ARRIVE_DISTANCE && targetSpeed < FOLLOW_ARRIVE_SPEED) {
            self->followState = FOLLOW_ARRIVED;
        }
        break;
    case FOLLOW_ARRIVED:
        if (distance > FOLLOW_LEAVE_DISTANCE || targetSpeed > FOLLOW_ARRIVE_SPEED) {
            self->followState = FOLLOW_MOVING;
        }
        break;
    }
    // Moving: head along the pull toward the target (a clamped curve of the distance) plus its
    // velocity; arrived: along the pose source's rotation, or keep the heading
    switch (self->followState) {
    case FOLLOW_MOVING:
        if (distance > 0.0001f) {
            f32 pullSpeed = limits->Limit(curve->Eval(distance));
            Vu0::Q(pull) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(pullSpeed / distance));
        } else {
            Vu0::Q(pull) = Vu0::Zero();
        }
        Vu0::Q(direction) = Vu0::Add(Vu0::Q(pull), Vu0::Q(targetVel));
        ConvertOffsetToSpherical(&direction, NULL, heading, pitch, speed);
        break;
    case FOLLOW_ARRIVED:
        if (rotationSource) {
            ConvertOffsetToSpherical(&targetRot.r[0], NULL, heading, pitch, NULL);
        } else {
            *heading = currentHeading;
            if (pitch) {
                *pitch = 0.0f;
            }
        }
        *speed = 0.0f;
        break;
    }
}

// Lists the object's children for a script; false once the list refuses one.
s32 ListObjectChildren(PlacedObject* self, ScriptListBuilder* builder)
{
    ListFrame walk;
    BeginListWalk(&walk, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&walk))) {
        if (!AppendValueToScriptList(builder, &child)) {
            EndListWalk(&walk);
            return 0;
        }
    }
    EndListWalk(&walk);
    return 1;
}

// Creates a pose source driven by an animation track for the object.
PoseSource* CreateTrackPoseSource(BaseObject* owner)
{
    return CreatePoseSource(owner->world, (PlacedObject*)owner, &g_trackPoseSourceMethods);
}

// Reads the part of the level data every placed object has (docs/DISC.md, "Objects").
void LoadPlacedObject(PlacedObject* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    self->visibilityMaskMode = ReadStreamU8(stream);
    self->areaCullMode = ReadStreamU8(stream);
    self->fadeCullMode = ReadStreamU8(stream);
    self->visibilityMask = ReadStreamU32(stream);
    self->outerFadeDistance = ReadStreamFloat(stream);
    self->innerFadeDistance = ReadStreamFloat(stream);
    self->extentRadius = ReadStreamFloat(stream);
    self->boundRadius = ReadStreamFloat(stream);
    // An unset outer distance is as good as none; an unset inner one is no farther than the outer
    if (self->outerFadeDistance == FADE_DISTANCE_UNSET) {
        self->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
    }
    if (self->innerFadeDistance == FADE_DISTANCE_UNSET) {
        self->innerFadeDistance = Lesser(self->outerFadeDistance, DEFAULT_INNER_FADE_DISTANCE);
    }
    ReadPropertyRecords(self, stream);
    ReadPlacedObjectModel(&self->model, stream, self);
    LoadLinkRecord(self, stream);
    RecomputeObjectFrame(self);
    self->morphPresetCount = ReadStreamU8(stream);
    self->morphPresets = (MorphPreset*)AllocateFrontMemory(self->morphPresetCount * sizeof(MorphPreset));
    for (s32 i = 0; i < self->morphPresetCount; i++) {
        MorphPreset* preset = &self->morphPresets[i];
        preset->key = ReadStreamS16(stream);
        preset->values = (f32*)AllocateFrontMemory(self->model.morphWeightCount * sizeof(f32));
        for (s32 j = 0; j < self->model.morphWeightCount; j++) {
            preset->values[j] = ReadStreamFloat(stream);
        }
    }
    LoadChildObjects(self->world, self, stream);
}

// Reads the object's link record, when it has one: a flag word, then the parts the flags select. The object
// followed is found at once, among its ancestors; the others are kept by id until ResolveLinkRecordObjects.
void LoadLinkRecord(PlacedObject* self, BufferedStream* stream)
{
    s32 flags = ReadStreamU32(stream);
    if (flags) {
        LinkRecord* record = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        self->linkRecord = record;
        record->flags = flags;

        CopyMat3(&record->innerRotation, &g_identityMatrix);
        CopyMat3(&record->outerRotation, &g_identityMatrix);
        if (flags & LINK_INNER_ROTATION) {
            ReadStreamRotation(stream, &record->innerRotation);
        }
        if (flags & LINK_OUTER_ROTATION) {
            ReadStreamRotation(stream, &record->outerRotation);
        }
        if (flags & LINK_FOLLOWS_FRAME) {
            s32 id = ReadStreamS16(stream);
            if (id != OBJECT_ID_NONE) {
                record->followed = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_ANCESTORS, id, self);
            }
        }
        if (flags & LINK_CHAIN_SEGMENT) {
            record->chainOwnerId = ReadStreamS16(stream);
        }
        if (flags & LINK_TWO_SEGMENT_CHAIN) {
            record->lowerSegmentId = ReadStreamS16(stream);
            ReadStreamVector3(stream, &record->chainTarget);
            ReadStreamVector3(stream, &record->chainTipOffset);
            record->chainTwist = record->restChainTwist = WrapAngle(ReadStreamFloat(stream));
            record->chainFlags = 0;
        }
        if (flags & LINK_EYE) {
            record->eyeCenterId = ReadStreamS16(stream);
            record->gazeTargetId = ReadStreamS16(stream);
        }
        if (flags & LINK_OWN_DRAW_MATRIX) {
            record->unscaleByParent = ReadStreamU8(stream);
        }
    }
}

// Turns the ids of the link record into objects once every object is loaded.
void ResolveLinkRecordObjects(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (!link) {
        return;
    }
    link->flags |= LINK_RESOLVED;
    if (link->flags & LINK_CHAIN_SEGMENT) {
        link->chainOwner = (PlacedObject*)FindNearestObjectById(self->world, link->chainOwnerId, self);
        link->chainDirty = 1;
    }
    if (link->flags & LINK_TWO_SEGMENT_CHAIN) {
        link->lowerSegment = (PlacedObject*)FindNearestObjectById(self->world, link->lowerSegmentId, self);
        link->upperSegment = link->lowerSegment->parent;
        link->chainTop = FindCommonAncestor(self, link->upperSegment);
    }
    if (link->flags & LINK_EYE) {
        link->eyeCenter = FindNearestObjectById(self->world, link->eyeCenterId, self);
        link->gazeTarget = FindNearestObjectById(self->world, link->gazeTargetId, self);
    }
}

// Applies the link record's two fixed rotations to a pose source's pose: the inner one turns the
// rotation in the object's own frame, the outer one the rotation and the spin in the parent's. Either
// output may be null.
void ApplyObjectFrameOffsetToPose(PlacedObject* self, Mat3* rotation, Vec4* spin)
{
    LinkRecord* link = self->linkRecord;
    if (link) {
        if ((link->flags & LINK_INNER_ROTATION) && rotation) {
            Mat3 result;
            MulRotationInto(&result, *rotation, link->innerRotation);
            *rotation = result;
        }
        if (link->flags & LINK_OUTER_ROTATION) {
            if (rotation) {
                Mat3 result;
                result = MulRotation(link->outerRotation, *rotation);
                *rotation = result;
            }
            if (spin) {
                Vec4 turned;
                Vu0::Q(turned) = Vu0::Rotate(link->outerRotation, Vu0::Q(*spin));
                *spin = turned;
            }
        }
    }
}

// Takes the link record's two fixed rotations out of a rotation again.
void RemoveObjectFrameOffsetFromPose(PlacedObject* self, Mat3* rotation)
{
    LinkRecord* link = self->linkRecord;
    if (link) {
        if (link->flags & LINK_INNER_ROTATION) {
            Mat3 result;
            Mat3 product;
            Vu0::MulTransposed(product, link->innerRotation, *rotation);
            result = product;
            *rotation = result;
        }
        if (link->flags & LINK_OUTER_ROTATION) {
            Mat3 result;
            result = ComputeRotationInFrame(link->outerRotation, *rotation);
            *rotation = result;
        }
    }
}

// Stores a velocity given in the object's own frame, without waking the object as
// SetPlacedObjectLocalVelocity does.
void StorePlacedObjectLocalVelocity(PlacedObject* self, const Vec4* localVel)
{
    Vu0::Q(self->velocity) = Vu0::Rotate(self->rot, Vu0::Q(*localVel));
}

// Stores a spin given in the object's own frame, without waking the object.
void StorePlacedObjectLocalSpin(PlacedObject* self, const Vec4* localSpin)
{
    Vu0::Q(self->spin) = Vu0::Rotate(self->rot, Vu0::Q(*localSpin));
}

// The object's start record, made with no animation if it has none.
AnimationStart* EnsureAnimationStart(PlacedObject* self)
{
    if (!self->animationStart) {
        self->animationStart = (AnimationStart*)AllocateZeroedFrontMemory(sizeof(AnimationStart));
        self->animationStart->key = OBJECT_ID_NONE;
        self->animationStart->mode = ANIMATION_START_AT_TIME;
        self->animationStart->value = 0.0f;
        self->animationStart->speedScale = 1.0f;
    }
    return self->animationStart;
}

// Sets the radius of the object's drop shadow; it has none at 0.
void SetObjectShadowRadius(PlacedObject* self, f32 radius)
{
    self->shadowRadiusScale = radius * (1.0f / SHADOW_CONE_SIZE);
}

// The radius of the object's drop shadow.
void GetObjectShadowRadius(PlacedObject* self, f32* out)
{
    *out = self->shadowRadiusScale * SHADOW_CONE_SIZE;
}

// Sets how far below the object its drop shadow reaches.
void SetObjectShadowDepth(PlacedObject* self, f32 depth)
{
    self->shadowDepthScale = depth * (1.0f / SHADOW_CONE_SIZE);
}

// How far below the object its drop shadow reaches.
void GetObjectShadowDepth(PlacedObject* self, f32* out)
{
    *out = self->shadowDepthScale * SHADOW_CONE_SIZE;
}

// The object's projector, made if it has none.
TextureProjector* EnsureProjector(PlacedObject* self)
{
    if (!self->projector) {
        self->projector = (TextureProjector*)PopZeroedFreeSlot(&self->world->projectorPool);
        InitTextureProjector(self->projector);
        AppendToList(&self->world->projectors, self->projector);
    }
    return self->projector;
}

// Gives the object a projector, or takes it away.
void SetProjectorPresent(PlacedObject* self, s32 present)
{
    if (present) {
        EnsureProjector(self);
    } else if (self->projector) {
        RemoveFromList(&self->world->projectors, self->projector);
        AppendToList(&g_releasedProjectors, self->projector);
        self->projector = NULL;
    }
}

// Sets the image the object's projector casts, by its key.
void SetProjectorImage(PlacedObject* self, s32 key)
{
    SetTextureProjectorImage(EnsureProjector(self), key);
}

// Sets the projector's half-width at its near distance.
void SetProjectorNearHalfWidth(PlacedObject* self, f32 halfWidth)
{
    SetTextureProjectorNearHalfWidth(EnsureProjector(self), halfWidth);
}

// Sets the projector's half-width at its far distance.
void SetProjectorFarHalfWidth(PlacedObject* self, f32 halfWidth)
{
    SetTextureProjectorFarHalfWidth(EnsureProjector(self), halfWidth);
}

// Sets the distance the projection starts at.
void SetProjectorNearDistance(PlacedObject* self, f32 distance)
{
    SetTextureProjectorNearDistance(EnsureProjector(self), distance);
}

// Sets the distance the projection ends at.
void SetProjectorFarDistance(PlacedObject* self, f32 distance)
{
    SetTextureProjectorFarDistance(EnsureProjector(self), distance);
}

// Sets the projector's half-widths from the full angle of its cone, in degrees.
void SetProjectorAngle(PlacedObject* self, f32 degrees)
{
    SetTextureProjectorAngle(EnsureProjector(self), degrees);
}

// Sets the direction the top of the projected image faces.
void SetProjectorUp(PlacedObject* self, Vec4* up)
{
    SetTextureProjectorUp(EnsureProjector(self), up);
}

// Sets the id of the object whose rendered texture is projected.
void SetProjectorShadowCasterId(PlacedObject* self, s32 shadowCasterId)
{
    EnsureProjector(self)->shadowCasterId = shadowCasterId;
}

// The object's projector, or one with the default values when it has none.
TextureProjector* GetProjector(PlacedObject* self)
{
    if (self->projector) {
        return self->projector;
    }
    InitTextureProjector(&g_defaultProjector);
    return &g_defaultProjector;
}

// Whether the object has a projector.
void GetProjectorPresent(PlacedObject* self, s32* out)
{
    *out = self->projector != NULL;
}

// The key of the image the projector casts, or OBJECT_ID_NONE.
void GetProjectorImage(PlacedObject* self, s32* out)
{
    if (self->projector && self->projector->image) {
        *out = self->projector->image->key;
    } else {
        *out = OBJECT_ID_NONE;
    }
}

// The projector's half-width at its near distance.
void GetProjectorNearHalfWidth(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->nearHalfWidth;
}

// The projector's half-width at its far distance.
void GetProjectorFarHalfWidth(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->farHalfWidth;
}

// The distance the projection starts at.
void GetProjectorNearDistance(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->nearDistance;
}

// The distance the projection ends at.
void GetProjectorFarDistance(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->farDistance;
}

// The full angle of the projector's cone, in degrees.
void GetProjectorAngle(PlacedObject* self, f32* out)
{
    TextureProjector* projector = GetProjector(self);
    *out = 2.0f * (ArctangentOfRatio(projector->nearHalfWidth / projector->nearDistance, 1.0f) * DEGREES_PER_RADIAN);
}

// The direction the top of the projected image faces.
void GetProjectorUp(PlacedObject* self, Vec4* out)
{
    *out = GetProjector(self)->up;
}

// The object's rotation, without its link record's fixed offsets, as Euler angles in degrees.
void GetRotationDegrees(PlacedObject* self, f32* out)
{
    Mat3 rotation;
    rotation = self->rot;
    self->descriptor()->removeFrameOffsetFromPose(self, &rotation);
    ConvertMatrixToEulerAngles(&rotation, (Vec4*)out);
    for (s32 i = 0; i < 3; i++) {
        out[i] *= DEGREES_PER_RADIAN;
    }
}

// Sets the object's rotation from Euler angles in degrees, adding its link record's fixed offsets.
void SetRotationDegrees(PlacedObject* self, f32* degrees)
{
    Vec4 radians;
    Mat3 rotation;
    for (s32 i = 0; i < 3; i++) {
        radians[i] = degrees[i] * RADIANS_PER_DEGREE;
    }
    BuildEulerRotationMatrix(&radians, &rotation);
    self->descriptor()->applyFrameOffsetToPose(self, &rotation, NULL);
    self->descriptor()->setRotation(self, &rotation);
}

// Creates the object's rest pose source and inserts it, if it has none.
void EnsureRestPoseSource(PlacedObject* self)
{
    if (!self->restPoseSource) {
        self->restPoseSource = CreatePoseSource(self->world, self, &g_restPoseSourceMethods);
        InsertPoseSource(self, self->restPoseSource);
    }
}

// Creates the object's aim pose source and inserts it, if it has none.
void EnsureTargetAimSource(PlacedObject* self)
{
    if (!self->targetAimSource) {
        self->targetAimSource = (TargetAimPoseSource*)CreatePoseSource(self->world, self, &g_targetAimPoseSourceMethods);
        InsertPoseSource(self, self->targetAimSource);
    }
}

// Chooses which of the object's pose sources gives each part of its pose: the first one whose mode for the
// part is set. When the position or rotation source changes, the object is no longer at rest, and is to
// reach the new source again.
void ChooseActivePoseSources(PlacedObject* self)
{
    PoseSource* positionSource = NULL;
    PoseSource* rotationSource = NULL;
    PoseSource* scaleSource = NULL;
    s32 i;
    // For each morph channel, the first that gives its weight: a track only those it has curves for
    if (self->morphSources) {
        FillMemory(self->morphSources, 0, self->model.morphWeightCount * sizeof(PoseSource*));
    }
    for (PoseSource* source = (PoseSource*)self->poseSources.head; source; source = source->link.next) {
        if (!positionSource && source->positionMode != POSE_SOURCE_MODE_UNSET) {
            positionSource = source;
        }
        if (!rotationSource && source->rotationMode != POSE_SOURCE_MODE_UNSET) {
            rotationSource = source;
        }
        if (!scaleSource && source->scaleMode != POSE_SOURCE_MODE_UNSET) {
            scaleSource = source;
        }
        if (source->morphMode == POSE_SOURCE_MODE_UNSET) {
            continue;
        }
        if (source->vt == &g_trackPoseSourceMethods) {
            TrackPoseSource* follower = (TrackPoseSource*)source;
            AnimationTrack* track = &follower->player->anim->tracks[follower->trackIndex];
            for (i = 0; i < track->morphCount; i++) {
                if (track->morphs[i] && !self->morphSources[i]) {
                    self->morphSources[i] = source;
                }
            }
        } else {
            for (i = 0; i < self->model.morphWeightCount; i++) {
                if (!self->morphSources[i]) {
                    self->morphSources[i] = source;
                }
            }
        }
    }
    // The end of the chain means none
    if (positionSource && positionSource->positionMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
        positionSource = NULL;
    }
    if (rotationSource && rotationSource->rotationMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
        rotationSource = NULL;
    }
    if (scaleSource && scaleSource->scaleMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
        scaleSource = NULL;
    }
    if (self->morphSources) {
        for (i = 0; i < self->model.morphWeightCount; i++) {
            if (self->morphSources[i] && self->morphSources[i]->morphMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
                self->morphSources[i] = NULL;
            }
        }
    }
    self->scaleSource = scaleSource;
    if (positionSource != self->positionSource || rotationSource != self->rotationSource) {
        ResetRootRestFrames(self);
        if (positionSource != self->positionSource) {
            self->positionSource = positionSource;
            if (positionSource) {
                UnsettlePoseSource(positionSource);
            }
        }
        if (rotationSource != self->rotationSource) {
            self->rotationSource = rotationSource;
            if (rotationSource) {
                UnsettlePoseSource(rotationSource);
            }
        }
    }
}

// Puts a pose source in the object's list, which is ordered by key (highest first), ahead of those of an equal key.
static inline void InsertPoseSourceByKey(PlacedObject* self, PoseSource* source)
{
    PoseSource* before = (PoseSource*)self->poseSources.head;
    while (before && before->key > source->key) {
        before = before->link.next;
    }
    InsertBeforeInList(&self->poseSources, before, source);
}

// Inserts the pose source into the object's list by its key, then lets the class choose its active pose sources again.
void InsertPoseSource(PlacedObject* self, PoseSource* source)
{
    ListFrame frame;
    InsertPoseSourceByKey(self, source);
    self->descriptor()->chooseActivePoseSources(self);
}

#define MAX_SORTED_POSE_SOURCES 20

// Re-inserts the object's pose sources into its list so they are ordered by key, largest first
// (equal keys stay in their old order); then lets the class choose its active pose sources again.
void SortPoseSources(PlacedObject* self)
{
    ListFrame walk;
    PoseSource* taken[MAX_SORTED_POSE_SOURCES];
    s32 n = 0;
    PoseSource* source;
    // Take every pose source out of the list...
    BeginListWalk(&walk, &self->poseSources);
    while ((source = NextInList<PoseSource>(&walk))) {
        taken[n++] = source;
        RemoveFromList(&self->poseSources, source);
    }
    // ...and put them back, last first, each before the first one of a key not above its own
    while (--n >= 0) {
        source = taken[n];
        InsertPoseSourceByKey(self, source);
    }
    self->descriptor()->chooseActivePoseSources(self);
    EndListWalk(&walk);
}

// The animation player on the game's clock started for the object: of the animation animationId, or any for
// OBJECT_ID_NONE. Null when there is none.
AnimationPlayer* FindObjectAnimationPlayer(PlacedObject* self, s32 animationId)
{
    ListFrame frame;
    for (AnimationPlayer* player = (AnimationPlayer*)self->world->animationPlayers.head; player; player = player->next) {
        if (player->object == self && (animationId == OBJECT_ID_NONE || MatchesObjectId(player->anim, animationId))) {
            return player;
        }
    }
    return NULL;
}

// The state walker of the object: on the graph of graphId, or any for OBJECT_ID_NONE. Null when
// there is none.
StateWalker* FindObjectStateWalker(PlacedObject* self, s32 graphId)
{
    ListFrame frame;
    for (StateWalker* walker = (StateWalker*)self->world->stateWalkers.head; walker; walker = walker->worldNext) {
        if (walker->object == self && (graphId == OBJECT_ID_NONE || MatchesObjectId(walker->graph, graphId))) {
            return walker;
        }
    }
    return NULL;
}

// The animation player that poses the object or the nearest object above it that one poses, or
// null.
AnimationPlayer* FindDrivingAnimationPlayer(PlacedObject* object)
{
    for (; object; object = object->parent) {
        if (object->positionSource && object->positionSource->vt == &g_trackPoseSourceMethods) {
            return ((TrackPoseSource*)object->positionSource)->player;
        }
        if (object->rotationSource && object->rotationSource->vt == &g_trackPoseSourceMethods) {
            return ((TrackPoseSource*)object->rotationSource)->player;
        }
    }
    return NULL;
}

// Adds a pose source to the object that offsets the pose of the next one down the list. It goes to *out,
// for the caller to set the offset, which is none at first.
void AddOffsetPoseSource(PlacedObject* self, s32 key, StoredPoseSource** out)
{
    if (self) {
        StoredPoseSource* source = (StoredPoseSource*)CreatePoseSource(self->world, self, &g_offsetPoseSourceMethods);
        source->key = key;
        InsertPoseSource(self, source);
        *out = source;
    }
}

// Whether the object and every placed object below it have a negligible velocity and spin.
s32 IsObjectTreeAtRest(PlacedObject* self)
{
    if (!IsVelocityNegligible(&self->velocity) || !IsSpinNegligible(&self->spin)) {
        return 0;
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if ((child->desc->flags & CLASS_FLAG_PLACED_OBJECT) && !IsObjectTreeAtRest(child)) {
            return 0;
        }
    }
    return 1;
}

// The object moved: its root is no longer at rest.
void ResetRootRestFrames(PlacedObject* self)
{
    if (self->root) {
        self->root->restFrames = 0;
    }
}

// Stores gains in one of an object's springs. The object gets its own copy the first time; until then it shares the
// default.
static inline void StoreOwnSpring(SpringGains** spring, SpringGains* defaultSpring, const SpringGains* gains)
{
    if (*spring == defaultSpring) {
        *spring = (SpringGains*)AllocateFrontMemory(sizeof(SpringGains));
    }
    **spring = *gains;
}

// The same for one of its ramps.
static inline void StoreOwnRamp(RampProfile** ramp, RampProfile* defaultRamp, const RampProfile* profile)
{
    if (*ramp == defaultRamp) {
        *ramp = (RampProfile*)AllocateFrontMemory(sizeof(RampProfile));
    }
    **ramp = *profile;
}

// Makes out a ramp with its speeds and acceleration times scale.
static inline void ScaleRampSpeeds(RampProfile* out, const RampProfile& profile, f32 scale)
{
    out->ramp.maxSpeed = profile.ramp.maxSpeed * scale;
    out->ramp.endSpeed = profile.ramp.endSpeed * scale;
    out->ramp.rampTime = profile.ramp.rampTime;
    out->maxAccel = profile.maxAccel * scale;
}

// Sets the position spring to the default one times scale.
void SetScaledPositionSpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultPositionSpring);
    SetPositionSpring(self, &gains);
}

// Sets the position spring.
void SetPositionSpring(PlacedObject* self, SpringGains* gains)
{
    StoreOwnSpring(&self->positionSpring, &g_defaultPositionSpring, gains);
}

// Sets the velocity spring to the default one times scale.
void SetScaledVelocitySpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultVelocitySpring);
    SetVelocitySpring(self, &gains);
}

// Sets the velocity spring.
void SetVelocitySpring(PlacedObject* self, SpringGains* gains)
{
    StoreOwnSpring(&self->velocitySpring, &g_defaultVelocitySpring, gains);
}

// Sets the rotation spring to the default one times scale.
void SetScaledRotationSpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultRotationSpring);
    SetRotationSpring(self, &gains);
}

// Sets the rotation spring.
void SetRotationSpring(PlacedObject* self, SpringGains* gains)
{
    StoreOwnSpring(&self->rotationSpring, &g_defaultRotationSpring, gains);
}

// Sets the spin spring to the default one times scale.
void SetScaledSpinSpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultSpinSpring);
    SetSpinSpring(self, &gains);
}

// Sets the spin spring.
void SetSpinSpring(PlacedObject* self, SpringGains* gains)
{
    StoreOwnSpring(&self->spinSpring, &g_defaultSpinSpring, gains);
}

// Sets the position ramp to the default one with its speeds and acceleration times scale.
void SetScaledPositionRamp(PlacedObject* self, f32 scale)
{
    RampProfile profile;
    ScaleRampSpeeds(&profile, g_defaultPositionRamp, scale);
    SetPositionRamp(self, &profile);
}

// Sets the position ramp's largest acceleration to scale times the one that spans its speeds in its
// ramp time.
void SetPositionRampAccelScale(PlacedObject* self, f32 scale)
{
    RampProfile profile = *self->positionRamp;
    profile.maxAccel = scale * (profile.ramp.maxSpeed - profile.ramp.endSpeed) / profile.ramp.rampTime;
    SetPositionRamp(self, &profile);
}

// Sets the position ramp.
void SetPositionRamp(PlacedObject* self, RampProfile* profile)
{
    StoreOwnRamp(&self->positionRamp, &g_defaultPositionRamp, profile);
}

// Sets the rotation ramp to the default one with its speeds and acceleration times scale.
void SetScaledRotationRamp(PlacedObject* self, f32 scale)
{
    RampProfile profile;
    ScaleRampSpeeds(&profile, g_defaultRotationRamp, scale);
    SetRotationRamp(self, &profile);
}

// Sets the rotation ramp's largest acceleration, as SetPositionRampAccelScale.
void SetRotationRampAccelScale(PlacedObject* self, f32 scale)
{
    RampProfile profile = *self->rotationRamp;
    profile.maxAccel = scale * (profile.ramp.maxSpeed - profile.ramp.endSpeed) / profile.ramp.rampTime;
    SetRotationRamp(self, &profile);
}

// Sets the rotation ramp.
void SetRotationRamp(PlacedObject* self, RampProfile* profile)
{
    StoreOwnRamp(&self->rotationRamp, &g_defaultRotationRamp, profile);
}

// Sets the mode a new position source of the object's is given.
void SetDefaultPositionMode(PlacedObject* self, s8 mode)
{
    self->defaultPositionMode = mode;
}

// Sets the mode a new rotation source of the object's is given.
void SetDefaultRotationMode(PlacedObject* self, s8 mode)
{
    self->defaultRotationMode = mode;
}

// Pulls the object back to its own place on its position spring, or not: the rest pose source's
// position mode.
void SetRestPositionEnabled(PlacedObject* self, s32 enabled)
{
    SetRestPositionMode(self, enabled ? POSE_SOURCE_MODE_SPRING : POSE_SOURCE_MODE_UNSET);
}

// Keeps the object's activation group running wherever the camera is, or not.
void SetGroupAlwaysActive(PlacedObject* self, s32 enabled)
{
    SetGroupActivityMode(self, enabled ? PLACED_GROUP_MODE_FORCE_ON : PLACED_GROUP_MODE_NEAR_CAMERA);
}

// Sets how the object's activation group decides it is active (a PlacedGroupMode).
void SetGroupActivityMode(PlacedObject* self, u32 mode)
{
    self->groupMode = mode;
}

// Reads how the object's activation group decides it is active (a PlacedGroupMode).
void GetGroupActivityMode(PlacedObject* self, u32* out)
{
    *out = self->groupMode;
}

// Sets the rest pose source's position mode (creating it if needed) and lets the class choose its
// active pose sources again.
void SetRestPositionMode(PlacedObject* self, s32 mode)
{
    EnsureRestPoseSource(self);
    self->restPoseSource->positionMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Turns the object back to its own rotation on its rotation spring, or not: the rest pose source's
// rotation mode.
void SetRestRotationEnabled(PlacedObject* self, s32 enabled)
{
    SetRestRotationMode(self, enabled ? POSE_SOURCE_MODE_SPRING : POSE_SOURCE_MODE_UNSET);
}

// Sets the rest pose source's rotation mode (creating it if needed) and lets the class choose its
// active pose sources again.
void SetRestRotationMode(PlacedObject* self, s32 mode)
{
    EnsureRestPoseSource(self);
    self->restPoseSource->rotationMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Sets the rest pose source's key (creating it if needed) and sorts the object's pose sources
// again.
void SetRestPoseSourceKey(PlacedObject* self, s32 key)
{
    EnsureRestPoseSource(self);
    self->restPoseSource->key = key;
    SortPoseSources(self);
}

// Sets the aim pose source's rotation mode (creating it if needed; a ramp is stored as a ramp
// that holds, never settled) and lets the class choose its active pose sources again.
void SetAimRotationMode(PlacedObject* self, s32 mode)
{
    EnsureTargetAimSource(self);
    if (mode == POSE_SOURCE_MODE_RAMP) {
        mode = POSE_SOURCE_MODE_RAMP_HOLD;
    }
    self->targetAimSource->rotationMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Sets the aim pose source's range (creating the pose source if needed).
void SetAimRange(PlacedObject* self, f32 range)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->aimRange = range;
}

// The aim pose source's range, 0 when the object has none.
void GetAimRange(PlacedObject* self, f32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->aimRange : 0.0f;
}

// Sets the aim pose source's yaw curve (creating the pose source if needed).
void SetAimYawCurve(PlacedObject* self, PaddedQuadratic* curve)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->yaw.curve = *curve;
}

// The aim pose source's yaw curve, or a zero one when the object has none.
void GetAimYawCurve(PlacedObject* self, PaddedQuadratic* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->yaw.curve : &g_zeroCurve);
}

// Sets the aim pose source's yaw limits (creating the pose source if needed).
void SetAimYawLimits(PlacedObject* self, ValueRange* limits)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->yaw.limits = *limits;
}

// The aim pose source's yaw limits, or the unit range when the object has none.
void GetAimYawLimits(PlacedObject* self, ValueRange* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->yaw.limits : &g_unitRange);
}

// Sets the aim pose source's pitch curve (creating the pose source if needed).
void SetAimPitchCurve(PlacedObject* self, PaddedQuadratic* curve)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->pitch.curve = *curve;
}

// The aim pose source's pitch curve, or a zero one when the object has none.
void GetAimPitchCurve(PlacedObject* self, PaddedQuadratic* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->pitch.curve : &g_zeroCurve);
}

// Sets the aim pose source's pitch limits (creating the pose source if needed).
void SetAimPitchLimits(PlacedObject* self, ValueRange* limits)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->pitch.limits = *limits;
}

// The aim pose source's pitch limits, or the unit range when the object has none.
void GetAimPitchLimits(PlacedObject* self, ValueRange* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->pitch.limits : &g_unitRange);
}

// Sets the aim pose source's near key (creating the pose source if needed).
void SetAimNearKey(PlacedObject* self, s32 key)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->nearKey = key;
}

// The aim pose source's near key, 0 when the object has none.
void GetAimNearKey(PlacedObject* self, s32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->nearKey : 0;
}

// Sets the aim pose source's far key (creating the pose source if needed).
void SetAimFarKey(PlacedObject* self, s32 key)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->farKey = key;
}

// The aim pose source's far key, 0 when the object has none.
void GetAimFarKey(PlacedObject* self, s32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->farKey : 0;
}

// Sets the id of the aim pose source's target (which PostLoadPlacedObject resolves).
void SetAimTargetId(PlacedObject* self, s32 id)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->targetId = id;
}

// The id of the aim pose source's target, OBJECT_ID_NONE when the object has none.
void GetAimTargetId(PlacedObject* self, s32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->targetId : OBJECT_ID_NONE;
}

// Aims the object at the center of the target, or with none at what the player controls.
void SetAimTarget(PlacedObject* self, BaseObject* target)
{
    AssignAimTarget(self->targetAimSource, target, &g_zeroVector);
}

// The object aimed at: the target set, or else what the player controls.
void GetAimTarget(PlacedObject* self, BaseObject** out)
{
    *out = ResolveAimTarget(self->targetAimSource);
}

// Lets the aim turn the object again, after SetAimHold.
void ClearAimHold(PlacedObject* self)
{
    self->targetAimSource->hold = 0;
}

// Has the object keep the rotation it has instead of following its aim.
void SetAimHold(PlacedObject* self)
{
    self->targetAimSource->hold = 1;
}

// Creates the object's own velocity-aim pose source on first use (and inserts it in the pose source
// list), then sets its mode, tilt scale and sample time and lets the class choose its active pose
// sources again.
void SetVelocityAim(PlacedObject* self, s32 rotationMode, f32 tiltScale, f32 sampleTime)
{
    if (!self->velocityAimSource) {
        self->velocityAimSource =
            (VelocityAimPoseSource*)CreatePoseSource(self->world, self, &g_velocityAimPoseSourceMethods);
        InsertPoseSource(self, self->velocityAimSource);
    }
    self->velocityAimSource->rotationMode = rotationMode;
    self->velocityAimSource->tiltScale = tiltScale;
    self->velocityAimSource->sampleTime = sampleTime;
    self->descriptor()->chooseActivePoseSources(self);
}

// The object's aim spot: the first of its children (unattached ones too) with the aim spot id, or
// a new aim spot with that id.
AimSpot* FindOrCreateAimSpot(PlacedObject* self)
{
    BaseObject* spot = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_CHILDREN, AIM_SPOT_ID, self);
    if (!spot) {
        spot = CreateObject(CLASS_AIM_SPOT, self->world, self, AIM_SPOT_ID, SCRIPT_ENTRY_NONE);
    }
    return (AimSpot*)spot;
}

// Sets the attack mask of the object's aim spot (made if needed), unless mask is -1.
void SetAimSpotAttackMask(PlacedObject* self, s32 mask)
{
    AimSpot* spot = FindOrCreateAimSpot(self);
    if (mask != -1) {
        spot->attackMask = mask;
    }
}

// Sets the radius of the object's aim spot (made if needed).
void SetAimSpotRadius(PlacedObject* self, f32 radius)
{
    FindOrCreateAimSpot(self)->radius = radius;
}

// Enables or disables the object's aim spot (made if needed).
void SetAimSpotEnabled(PlacedObject* self, s32 enabled)
{
    FindOrCreateAimSpot(self)->enabled = enabled;
}

// Scales the speed of the object's scrolling textures.
void SetObjectScrollScale(PlacedObject* self, f32 scaleU, f32 scaleV)
{
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        MaterialAnimator* animator = self->model.animators[i];
        if (animator->type == ANIMATOR_SCROLL) {
            SetScrollScale((ScrollAnimator*)animator, scaleU, scaleV);
        }
    }
}

// Sets the ratio of the crossfading textures of the object and the placed objects below it.
void SetObjectTreeCrossfadeRatio(PlacedObject* self, f32 ratio)
{
    ListFrame frame;
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        MaterialAnimator* animator = self->model.animators[i];
        if (animator->type == ANIMATOR_CROSSFADE) {
            SetCrossfadeRatio((CrossfadeAnimator*)animator, ratio);
        }
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreeCrossfadeRatio(child, ratio);
        }
    }
}

// Makes the object's sound parameters, with their defaults, if it has none.
void EnsureSoundParams(PlacedObject* self)
{
    if (!self->soundParams) {
        InitSoundParams(&self->soundParams);
    }
}

// Sets the object's sound, without starting it.
void SetObjectSoundId(PlacedObject* self, s32 soundId)
{
    EnsureSoundParams(self);
    self->soundParams->soundId = soundId;
}

// Stops the object's sound and starts another in its place.
void ChangeObjectSound(PlacedObject* self, s32 soundId)
{
    EnsureSoundParams(self);
    EndPlayingSound(self->soundParams->sound, 0);
    self->soundParams->soundId = soundId;
    StartOwnSound(self);
}

// The object's sound, or SOUND_EFFECT_NONE.
void GetObjectSoundId(PlacedObject* self, s32* out)
{
    *out = self->soundParams ? self->soundParams->soundId : SOUND_EFFECT_NONE;
}

// Sets how far the object's sound is heard.
void SetObjectSoundFarRange(PlacedObject* self, f32 range)
{
    EnsureSoundParams(self);
    self->soundParams->farRange = range;
}

// How far the object's sound is heard.
void GetObjectSoundFarRange(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->farRange : SOUND_DEFAULT_FAR_RANGE;
}

// Sets the distance within which the object's sound is at full volume.
void SetObjectSoundNearRange(PlacedObject* self, f32 range)
{
    EnsureSoundParams(self);
    self->soundParams->nearRange = range;
}

// Sets the shortest and longest time between two plays of the object's sound.
void SetObjectSoundInterval(PlacedObject* self, ValueRange* interval)
{
    EnsureSoundParams(self);
    self->soundParams->interval = *interval;
}

// The distance within which the object's sound is at full volume.
void GetObjectSoundNearRange(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->nearRange : SOUND_DEFAULT_NEAR_RANGE;
}

// Sets the volume the object's sound starts at.
void SetObjectSoundVolume(PlacedObject* self, f32 volume)
{
    EnsureSoundParams(self);
    self->soundParams->baseVolume = volume;
}

// Sets the strength of the Doppler effect on the object's sound.
void SetObjectSoundDopplerScale(PlacedObject* self, f32 scale)
{
    EnsureSoundParams(self);
    self->soundParams->dopplerScale = scale;
}

// The strength of the Doppler effect on the object's sound.
void GetObjectSoundDopplerScale(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->dopplerScale : 0.0f;
}

// Changes the volume of the object's sound while it plays.
void SetObjectPlayingSoundVolume(PlacedObject* self, f32 volume)
{
    if (self->soundParams && self->soundParams->sound) {
        SetSoundVolume(self->soundParams->sound, volume);
    }
}

// The volume the object's sound starts at.
void GetObjectSoundVolume(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->baseVolume : 1.0f;
}

// Sets the pitch the object's sound starts at.
void SetObjectSoundPitch(PlacedObject* self, f32 pitch)
{
    EnsureSoundParams(self);
    self->soundParams->pitch = pitch;
}

// Changes the pitch of the object's sound while it plays.
void SetObjectPlayingSoundPitch(PlacedObject* self, f32 pitch)
{
    if (self->soundParams && self->soundParams->sound) {
        SetSoundPitch(self->soundParams->sound, pitch);
    }
}

// The pitch the object's sound starts at.
void GetObjectSoundPitch(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->pitch : 0.0f;
}

// The shortest and longest time between two plays of the object's sound, -1 for none.
void GetObjectSoundInterval(PlacedObject* self, ValueRange* out)
{
    SoundParams* sound = self->soundParams;
    if (sound) {
        *out = sound->interval;
    } else {
        out->lo = -1.0f;
        out->hi = -1.0f;
    }
}

// Starts a sound on the object in place of the one it was playing.
void PlayObjectSound(PlacedObject* self, s32 soundId, ValueRange* interval, f32 farRange, f32 nearRange, f32 volume)
{
    EnsureSoundParams(self);
    self->soundParams->soundId = soundId;
    self->soundParams->farRange = farRange;
    self->soundParams->nearRange = nearRange;
    self->soundParams->baseVolume = volume;
    self->soundParams->interval = *interval;
    EndPlayingSound(self->soundParams->sound, 0);
    StartOwnSound(self);
}

// Stops the object's sound.
void StopObjectSound(PlacedObject* self)
{
    if (self->soundParams) {
        EndPlayingSound(self->soundParams->sound, 0);
    }
}

// Gives the object an outline pulse, a copy of the default preset, if it has none.
void EnsureOutlinePulse(PlacedObject* self)
{
    if (!self->outlinePulse) {
        self->outlinePulse = (OutlinePulse*)AllocateFrontMemory(sizeof(OutlinePulse));
        *self->outlinePulse = g_outlinePulsePresets[OUTLINE_PULSE_PRESET_DEFAULT];
        self->outlinePulse->preset = OUTLINE_PULSE_PRESET_NONE;
    }
}

// Sets the object's outline pulse to a preset (OUTLINE_PULSE_PRESET_NONE keeps its own values).
void SetOutlinePulsePreset(PlacedObject* self, s32 preset)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->preset = preset;
    if (self->outlinePulse->preset != OUTLINE_PULSE_PRESET_NONE) {
        *self->outlinePulse = g_outlinePulsePresets[self->outlinePulse->preset];
    }
}

// The preset of the object's outline pulse, or OUTLINE_PULSE_PRESET_NONE.
void GetOutlinePulsePreset(PlacedObject* self, s32* out)
{
    *out = self->outlinePulse ? self->outlinePulse->preset : OUTLINE_PULSE_PRESET_NONE;
}

// Sets the color at the top of the outline's pulse.
void SetOutlinePulseHighColor(PlacedObject* self, Vec4* hsv)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->highColor = *hsv;
}

// The color at the top of the outline's pulse.
void GetOutlinePulseHighColor(PlacedObject* self, Vec4* out)
{
    *out = *(self->outlinePulse ? &self->outlinePulse->highColor : &g_zeroVector);
}

// Sets the color at the bottom of the outline's pulse.
void SetOutlinePulseLowColor(PlacedObject* self, Vec4* hsv)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->lowColor = *hsv;
}

// The color at the bottom of the outline's pulse.
void GetOutlinePulseLowColor(PlacedObject* self, Vec4* out)
{
    *out = *(self->outlinePulse ? &self->outlinePulse->lowColor : &g_zeroVector);
}

// Sets the period of the outline's pulse, in seconds.
void SetOutlinePulsePeriod(PlacedObject* self, f32 period)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->period = period;
}

// The period of the outline's pulse, in seconds; 0 when there is none.
void GetOutlinePulsePeriod(PlacedObject* self, f32* out)
{
    *out = self->outlinePulse ? self->outlinePulse->period : 0.0f;
}

// Sets what Sly's cane, dive and jump attack do to the object (ObjectEventFlag bits). The functions
// below set and get the flags of one kind of attack.
void SetMeleeEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] =
        self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = flags;
}

// What Sly's melee attacks do to the object, as its cane flags say.
void GetMeleeEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
}

void SetCaneEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = flags;
}

void GetCaneEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
}

void SetDiveEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = flags;
}

void GetDiveEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE];
}

void SetJumpAttackEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = flags;
}

void GetJumpAttackEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK];
}

void SetProjectileEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = flags;
}

void GetProjectileEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE];
}

void SetDiveLandingEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING] = flags;
}

void GetDiveLandingEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING];
}

// A placed object takes any event that does something.
s32 HasObjectEventFlags(PlacedObject* self, ObjectEvent* event)
{
    return event->eventFlags != 0;
}

// Sets a pose source's morph mode; true when it changed.
static inline s32 SetMorphMode(PoseSource* source, s32 mode)
{
    s32 previous = source->morphMode;
    source->morphMode = mode;
    return previous != mode;
}

// Moves the model's morph weights to the preset of a key, or lets go of them for
// MORPH_PRESET_NONE. The pose source that gives the presets is made on first use.
void SelectMorphPreset(PlacedObject* self, s32 key)
{
    s32 changed = 0;
    if (key == MORPH_PRESET_NONE) {
        if (self->morphPresetSource) {
            changed = SetMorphMode(self->morphPresetSource, POSE_SOURCE_MODE_UNSET);
        }
    } else {
        s32 i = 0;
        while (i < self->morphPresetCount && self->morphPresets[i].key != key) {
            i++;
        }
        if (i < self->morphPresetCount) {
            if (!self->morphPresetSource) {
                self->morphPresetSource = (LinkedPoseSource*)CreatePoseSource(self->world, self, &g_linkedPoseSourceMethods);
                InsertPoseSource(self, self->morphPresetSource);
            }
            changed = SetMorphMode(self->morphPresetSource, POSE_SOURCE_MODE_RAMP);
            self->morphPresetSource->morphWeightCount = &self->model.morphWeightCount;
            self->morphPresetSource->morphWeights = self->morphPresets[i].values;
        }
    }
    if (changed) {
        self->descriptor()->chooseActivePoseSources(self);
    }
}

// Adds the object to the camera's tracked objects while it is attached, or removes it.
void SetObjectCameraTracked(PlacedObject* self, s32 tracked)
{
    if (!tracked == !self->cameraTracked) {
        return;
    }
    self->cameraTracked = tracked;
    if (!IsObjectAttached(self)) {
        return;
    }
    if (tracked) {
        AddCameraTrackedObject(g_camera, self);
    } else {
        RemoveCameraTrackedObject(g_camera, self);
    }
}

// Sets whether the object runs on the frame-step clock. An attached root is taken out of the world
// and put back, as the world keeps those in a list of their own.
void SetPlacedObjectFrameStepClock(PlacedObject* self, s32 on)
{
    if (!on == !self->frameStepClock) {
        return;
    }
    if (IsObjectAttached(self) && !self->parent) {
        self->desc->removeFromParent(self);
        self->frameStepClock = on;
        self->desc->addToParent(self);
    } else {
        self->frameStepClock = on;
    }
}

// Hides the object and what is below it, or shows it again.
void SetPlacedObjectHidden(PlacedObject* self, s32 hidden)
{
    if (hidden) {
        self->hidden = 1;
    } else {
        self->hidden = 0;
    }
}

// The object's hidden property.
void GetPlacedObjectHidden(PlacedObject* self, s32* out)
{
    if (self->hidden) {
        *out = 1;
    } else {
        *out = 0;
    }
}

// Makes the object follow one object's position and another's rotation (the parent for none),
// keeping its world pose.
// Bug: both targets share one field, so they work only when equal or when one is the parent, and a target
// that is the parent clears every flag but its own (& where & ~ was meant).
void SetFollowObjects(PlacedObject* self, PlacedObject* positionTarget, PlacedObject* rotationTarget)
{
    if (positionTarget == self->parent || rotationTarget == self->parent || positionTarget == rotationTarget) {
        if ((positionTarget || rotationTarget) && !self->linkRecord) {
            self->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        LinkRecord* record = self->linkRecord;
        if (positionTarget != self->parent) {
            record->followed = positionTarget;
            record->flags |= LINK_FOLLOW_POSITION;
        } else {
            record->flags &= LINK_FOLLOW_POSITION;
        }
        if (rotationTarget != self->parent) {
            record->followed = rotationTarget;
            record->flags |= LINK_FOLLOW_ROTATION;
        } else {
            record->flags &= LINK_FOLLOW_ROTATION;
        }
        TransformPointBetweenFrames(NULL, positionTarget, &self->worldPos, &self->pos);
        TransformRotationBetweenFrames(NULL, rotationTarget, &self->worldRot, &self->rot);
    }
}
