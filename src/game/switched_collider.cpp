// SPDX-License-Identifier: CC0-1.0
// The switched collider, the list of up to 16 of them and the active one, showing a
// step sequence on the Binocucom screen, the step skipping it drives, and the static initializer
// (ConstructSwitchedColliderDefaults).
#include "common.h"
#include "game_clock.h"
#include "button_code.h"
#include "asm_functions.h"
#include "switched_collider.h"
#include "shapes.h"
#include "world.h"
#include "step_sequence.h"
#include "screen_element.h"
#include "element_stack.h"
#include "globals.h"
#include "camera.h"
#include "game_progress.h"
#include "pad_record.h"
#include "effect.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "object_message.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/matrix.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/step_sequence.h"
#include "functions/sound_system.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/effect.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/player.h"
#include "functions/screen_element_set.h"
#include "functions/switched_collider.h"

// The list of switched colliders: at most this many.
#define SWITCHED_COLLIDER_LIST_MAX 16

// The marker of the key animation that gives the life of the key effect (EFFECT_KIND_DELAYED)
// StartSwitchedColliderEffect makes for KEY_EFFECT_MODE_COLLECTED.
#define SWITCHED_KEY_EFFECT_MARKER 0x13F

// The animation of charmLossObject that FinishSwitchedCollider plays (its id).
#define SWITCHED_CHARM_LOSS_ANIMATION_ID 0x18C

// The skip buttons of a running step sequence (L1 and R1), and the routing bit under which the
// skip reads the live pad.
#define STEP_SKIP_BUTTONS (PAD_BUTTON_L1 | PAD_BUTTON_R1)

// How far apart along a segment EmitSwitchedColliderTrailPoints sends its points to the world's
// trail sink (WORLD_KEYED_TRAIL_SINK [inference]), and the message kind it sends them as.
#define TRAIL_POINT_SPACING 5.0f
#define TRAIL_POINT_MESSAGE_KIND 4

static inline s32 ClampInt(s32 v, s32 lo, s32 hi)
{
    if (v < lo) return lo;
    if (hi < v) return hi;
    return v;
}

RampProfileHead g_followZRamp = { 1000.0f, 10.0f, 1.0f };
s32 g_activeSwitchedCollider = -1;
SpawnEffectParams g_switchedEffectParams = { EFFECT_KIND_SPINNING, -1, { 0 }, { 1.0f, 2.0f, 0.0f }, { 1.0f, 2.0f }, NULL, NULL, NULL, 1, 0.0f, { 0 } };

// The default data block GetActiveSwitchedColliderData gives, as the eight quadwords of a
// SwitchedColliderData: all zero but keyTrailPoint, the zero vector.
struct SwitchedColliderDefaults {
    Quad16 q[8];
};

typedef char check_SwitchedColliderDefaults[sizeof(SwitchedColliderDefaults) == sizeof(SwitchedColliderData) ? 1 : -1];

// Built by the file's static initializer (ConstructSwitchedColliderDefaults, made from these two
// brace initializers, as each copies a vector from a global).
static SwitchedColliderDefaults g_defaultSwitchedColliderData = { {
    { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } },
    { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, *(Quad16*)&g_zeroVector, { { 0, 0, 0, 0 } }
} };
// The spawn block of the Lucky Charm a hit costs when the collider has no charm-loss object
// (FinishSwitchedCollider): one spinning effect (g_switchedEffectParams, EFFECT_KIND_SPINNING) at a speed of 1000
// to 1200 on a ring of one direction at angle 0 about the z axis, with jitter 0.5, accelerated by
// (0, 0, -1750) a second and dragged by -0.5, living 2 s and fading out (opacity 1 - t).
EffectSpawnData g_switchedEffectBlock = {
    { 1000.0f, 1200.0f }, 1.0f, { 0 }, { 0.0f, 0.0f, -1750.0f }, -0.5f, 0.0f, { 0 }, *(Quad16*)&g_unitZVector, 0,
    { 0.0f, 0.0f }, 1, 0.5f, 2.0f, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0 }, { 1.0f, -1.0f, 0.0f }
};
s32 g_switchedColliderCount;
SwitchedCollider* g_switchedColliders[SWITCHED_COLLIDER_LIST_MAX];

// Initializes the collider, points pickupReachObject at itself, sets pickupReachActive to 1 and enables it.
void InitSwitchedCollider(SwitchedCollider* self)
{
    InitCollider(self);
    self->data.pickupReachObject = self;
    self->data.pickupReachActive = 1;
    SetSwitchedColliderEnabled(self, 1);
}

// Copies the collider and, if the copy is not enabled, sets it enabled and then disabled again, so
// that it ends up off the list.
void CopySwitchedCollider(SwitchedCollider* self, SwitchedCollider* src)
{
    CopyCollider(self, src);
    if (self->enabled != 0) {
        return;
    }
    self->enabled = 1;
    SetSwitchedColliderEnabled(self, 0);
}

// The notification handler: after the placed object's handling, being left stops the collider's
// playing sound, and an object it listens to going away is taken out of its effect list (its slot
// is cleared).
void HandleSwitchedColliderNotification(SwitchedCollider* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    switch (kind) {
    case OBJECT_NOTIFY_CONTACT_ENDED:
        StopSoundRecord(self->playingSound, 0);
        break;
    case OBJECT_NOTIFY_EFFECT_ENDED: {
        s32 i;
        for (i = 0; i < self->data.effectCount; i++) {
            if (self->data.effects[i] == msg) {
                self->data.effects[i] = NULL;
                break;
            }
        }
        break;
    }
    }
}

// The activation handler: made the active collider (activator set) it remembers its position as the
// focus point and pushes the camera's follow controller (CAMERA_KEY_FOLLOW) for itself; no longer
// active, it removes its camera controllers of keys CAMERA_KEY_FOLLOW to CAMERA_KEY_TARGET.
void HandleSwitchedColliderActivation(SwitchedCollider* self, void* activator)
{
    if (activator != NULL) {
        self->focusPoint = self->worldPos;
        PushCameraController(g_camera, CAMERA_KEY_FOLLOW, &g_camera->followController, self, NULL);
        return;
    }
    for (s32 key = CAMERA_KEY_FOLLOW; key <= CAMERA_KEY_TARGET; key++) {
        RemoveCameraControllers(g_camera, CAMERA_MATCH_KEY | CAMERA_MATCH_TARGET, key, NULL, self, NULL);
    }
}

// Captures the collider's pose for the camera; unless it holds its focus, eases the pose's focus z
// toward the collider's z while the camera is not snapping, and keeps the pose's focus as the
// collider's focus point.
void CaptureSwitchedColliderPose(SwitchedCollider* self, u8* out, f32 dt)
{
    ColliderPose* pose = (ColliderPose*)out;
    CaptureColliderPose(self, pose);
    if (self->holdFocus != 0) {
        pose->position = self->focusPoint;
        return;
    }
    if (g_camera->snapping == 0) {
        pose->position.z = ApproachValueWithRamp(self->focusPoint.z, self->worldPos.z, dt, &g_followZRamp, NULL);
    }
    self->focusPoint = pose->position;
}

// Always 1: the base collider does not hold the camera.
s32 IsSwitchedColliderCameraFree(SwitchedCollider* self)
{
    return 1;
}

// Makes the collider the active one unless it already is.
void ActivateSwitchedColliderUnlessActive(void* self)
{
    if (self != GetActiveSwitchedCollider()) ActivateSwitchedCollider(self);
}

// A request is blocked while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the pad-select flag is held.
s32 IsSwitchedColliderImmuneToHit(SwitchedCollider* self, s32 kind)
{
    if ((g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) || IsPadSelectFlagHeld(self->world)) return 1;
    return 0;
}

// Always refuses a request (0); the subclasses override it.
s32 ApplyHitToSwitchedCollider(SwitchedCollider* self, void* hit)
{
    return 0;
}

// Always HIT_PHASE_NONE in the base class.
s32 HasSwitchedColliderAcceptedRequest(SwitchedCollider* self)
{
    return HIT_PHASE_NONE;
}

// Stores the collider's hit phase (its getHitPhase method, called with out) in *out.
void StoreSwitchedColliderAccepted(SwitchedCollider* self, s32* out)
{
    *out = ((s32 (*)(SwitchedCollider*, s32*))self->descriptor()->getHitPhase)(self, out);
}

// The startEffect method: starts the collider's key scene for a KeyEffectMode. For
// KEY_EFFECT_MODE_COLLECTED (with a key animation) it creates the key effect at the other object,
// listens to it, gives it the animation's marker time as its life, the first trail source, the
// other's world gravity and the other as its source, and goes to KEY_SCENE_MODE_COLLECTING;
// KEY_EFFECT_MODE_KEY_EFFECT goes to KEY_SCENE_MODE_KEY_EFFECT.
void StartSwitchedColliderEffect(SwitchedCollider* self, s32 mode, PlacedObject* other)
{
    switch (mode) {
    case KEY_EFFECT_MODE_COLLECTED:
        if (self->data.keyAnimation == NULL)
            return;
        {
            Effect* effect = CreateEffect(EFFECT_KIND_DELAYED, NULL);
            self->data.effects[0] = effect;
            self->data.effectCount = 1;
            if (effect != NULL) {
                effect->vt->init(effect, &other->worldPos, 1.0f, NULL);
                AddEffectListener(effect, self);
                effect->life = GetAnimationMarkerTime(self->data.keyAnimation, SWITCHED_KEY_EFFECT_MARKER);
                effect->object = self->data.trailSources[0];
                effect->acceleration = other->world->gravity;
                effect->source = other;
            }
        }
        self->descriptor()->setMode(self, KEY_SCENE_MODE_COLLECTING);
        break;
    case KEY_EFFECT_MODE_KEY_EFFECT:
        self->descriptor()->setMode(self, KEY_SCENE_MODE_KEY_EFFECT);
        break;
    }
}

// The setMode method: sets the key scene's mode (a KeySceneMode); entering
// KEY_SCENE_MODE_COLLECTING or KEY_SCENE_MODE_UNLOCKING clears the key trail's last point.
void SetSwitchedColliderMode(SwitchedCollider* self, s32 mode)
{
    if (self->keySceneMode != mode) {
        self->keySceneMode = mode;
        if (mode == KEY_SCENE_MODE_COLLECTING || mode == KEY_SCENE_MODE_UNLOCKING) {
            Vu0::Q(self->data.keyTrailPoint) = Vu0::Zero();
        }
    }
}

// The active collider (the global active index into the list), or 0 when none is active.
SwitchedCollider* GetActiveSwitchedCollider()
{
    s32 index = g_activeSwitchedCollider;
    if (index < 0) return NULL;
    return g_switchedColliders[index];
}

// The active switched collider, else the player when it is enabled, else the first of the list,
// else 0.
SwitchedCollider* GetCurrentSwitchedCollider(void)
{
    SwitchedCollider* current = GetActiveSwitchedCollider();
    if (current == NULL && g_player != NULL && g_player->enabled != 0) {
        current = g_player;
    }
    if (current == NULL && g_switchedColliderCount != 0) {
        current = g_switchedColliders[0];
    }
    return current;
}

// The index of obj in the global list of switched colliders, or -1.
s32 FindSwitchedColliderIndex(void* obj)
{
    s32 i;
    for (i = 0; i < g_switchedColliderCount; i++) {
        if (obj == g_switchedColliders[i]) {
            return i;
        }
    }
    return -1;
}

// Adds an enabled, parentless, attached collider to the global list of switched colliders
// (SWITCHED_COLLIDER_LIST_MAX at most) unless it is already there; when the list is full, the
// collider with id 5 takes slot 0 while there is no player.
void AddToSwitchedColliderList(SwitchedCollider* self)
{
    if (self->enabled == 0) return;
    if (self->parent != NULL) return;
    if (!IsObjectAttached(self)) return;
    if (FindSwitchedColliderIndex(self) >= 0) return;
    s32 count = g_switchedColliderCount;
    if ((u32)count < SWITCHED_COLLIDER_LIST_MAX) {
        g_switchedColliders[count] = self;
        g_switchedColliderCount = count + 1;
    } else if (self->id == 5 && g_player == NULL) {
        g_switchedColliders[0] = self;
    }
}

// Removes the collider from the global list, deactivating it first if it is the active one, closing
// the gap and keeping the active index pointing at the same entry.
void RemoveFromSwitchedColliderList(SwitchedCollider* self)
{
    s32 index = FindSwitchedColliderIndex(self);
    if (index < 0) return;
    if (index == g_activeSwitchedCollider) ActivateSwitchedColliderIndex(-1);
    s32 count = g_switchedColliderCount;
    MoveMemory(&g_switchedColliders[index], &g_switchedColliders[index + 1], (count - index) * sizeof(g_switchedColliders[0]) - sizeof(g_switchedColliders[0]));
    if (index < g_activeSwitchedCollider) g_activeSwitchedCollider--;
    g_switchedColliderCount--;
}

// Registers the collider as a collider and adds it to the switched list.
void RegisterSwitchedCollider(SwitchedCollider* self)
{
    RegisterCollider(self);
    AddToSwitchedColliderList(self);
}

// Unregisters the collider and removes it from the switched list.
void UnregisterSwitchedCollider(SwitchedCollider* self)
{
    UnregisterCollider(self);
    RemoveFromSwitchedColliderList(self);
}

// Makes the switched collider with this index the active one (-1 for none): the old one loses
// COLLIDER_FLAG_ACTIVE_SWITCHED and has its activation handler called with 0, and the new
// one gets the flag and the call with 1, each told the other.
void ActivateSwitchedColliderIndex(s32 index)
{
    typedef void (*ActivationHook)(SwitchedCollider* self, s32 mode, SwitchedCollider* other);
    if (index == g_activeSwitchedCollider)
        return;
    // Each call reads the list slot again, as the flag store goes through it.
    if (g_activeSwitchedCollider >= 0) {
        SwitchedCollider** slot = &g_switchedColliders[g_activeSwitchedCollider];
        (*slot)->colliderFlags &= ~COLLIDER_FLAG_ACTIVE_SWITCHED;
        const SwitchedColliderDescriptor* desc = (*slot)->descriptor();
        SwitchedCollider* next = index >= 0 ? g_switchedColliders[index] : NULL;
        ((ActivationHook)desc->handleActivation)(*slot, 0, next);
    }
    s32 old = g_activeSwitchedCollider;
    g_activeSwitchedCollider = index;
    if (index >= 0) {
        SwitchedCollider** slot = &g_switchedColliders[index];
        (*slot)->colliderFlags |= COLLIDER_FLAG_ACTIVE_SWITCHED;
        const SwitchedColliderDescriptor* desc = (*slot)->descriptor();
        SwitchedCollider* prev = old >= 0 ? g_switchedColliders[old] : NULL;
        ((ActivationHook)desc->handleActivation)(*slot, 1, prev);
    }
}

// Changes the enabled flag, adding the collider to the global list when it turns on and removing it
// when it turns off.
void SetSwitchedColliderEnabled(SwitchedCollider* self, s32 value)
{
    if (self->enabled == value) return;
    self->enabled = value;
    if (value) AddToSwitchedColliderList(self);
    else RemoveFromSwitchedColliderList(self);
}

// Makes the collider the active one (by its index in the list; -1 if it is not in it).
void ActivateSwitchedCollider(void* value)
{
    ActivateSwitchedColliderIndex(FindSwitchedColliderIndex(value));
}

// The data block (SwitchedCollider::data) of the active collider, or the default block when none
// is active.
SwitchedColliderData* GetActiveSwitchedColliderData()
{
    SwitchedCollider* active = GetActiveSwitchedCollider();
    if (active) return &active->data;
    return (SwitchedColliderData*)&g_defaultSwitchedColliderData;
}

// Gives back both interact flags set to 1.
void GetSwitchedColliderInteractFlags(SwitchedCollider* self, void* other, s32* out)
{
    out[1] = 1;
    out[0] = 1;
}

// Shows a step sequence on the Binocucom screen: stores it as the screen's sequence and pushes
// the screen on the element stack.
void ShowSequenceOnBinocucomScreen(SwitchedCollider* self, void* value)
{
    BinocucomScreen* screen = &g_binocucomScreen;
    ((PtrP*)&screen->sequence)->v = value;
    PushStackElement(&g_elementStack, &g_binocucomScreen);
}

// Skip handling for step sequences: unless the base camera controller is on top, L1 or R1 on the
// routed pad while the active sequence runs (played before and not buttonSkipBlocked) skips its
// remaining steps; otherwise L1/R1 on this pad replays the sequence the replay prompt offers
// (g_replayPromptElement.owner, SEQUENCE_STATE_WAITING). The pressed bits are then cleared.
void HandleStepSequenceSkipButtons(void* self, PadRecord* pad)
{
    if (IsTopCameraController(&g_camera->baseController))
        return;
    PadRecord* routedPad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
    StepSequence* sequence = g_binocucomScreen.sequence;
    if (sequence != NULL && sequence->state == SEQUENCE_STATE_RUNNING && sequence->buttonSkipBlocked == 0
        && (routedPad->pressed & STEP_SKIP_BUTTONS) != 0 && *sequence->playedSlot != 0) {
        SkipRemainingSteps(sequence);
    } else if ((pad->pressed & STEP_SKIP_BUTTONS) != 0 && g_replayPromptElement.owner != NULL) {
        SetStepSequenceState(g_replayPromptElement.owner, SEQUENCE_STATE_WAITING);
    }
    ClearPadPressedBits(pad, STEP_SKIP_BUTTONS);
}

// Per-frame update of a switched collider: updates it as a collider, then shows the charm display
// for the save's lucky charm count (0 to 2; addToParent) unless the collider is hidden, and
// takes the others away (removeFromParent); in KEY_SCENE_MODE_COLLECTING and
// KEY_SCENE_MODE_UNLOCKING it emits trail points.
void UpdateSwitchedCollider(SwitchedCollider* self, f32 dt)
{
    UpdateCollider(self, dt);

    s32 shown = ClampInt(g_saveData->luckyCharms, 0, 2);

    for (s32 i = 0; i < 3; i++) {
        BaseObject* display = self->data.charmDisplays[i];
        if ((self->flags & PLACED_FLAG_HIDDEN) == 0 && i == shown) {
            if (display != NULL) {
                display->desc->addToParent(display);
            }
        } else {
            if (display != NULL) {
                display->desc->removeFromParent(display);
            }
        }
    }

    if (self->keySceneMode == KEY_SCENE_MODE_COLLECTING || self->keySceneMode == KEY_SCENE_MODE_UNLOCKING) {
        EmitSwitchedColliderTrailPoints(self);
    }
}

// The hit recovery: recovers from a hit. Takes one lucky charm (not below 0) unless the Infinite
// Lucky Charms code is on, then, when it has a charm-loss object, drops that object at the charm
// anchor's frame, still, and plays its charm-loss animation; otherwise spawns an effect at the
// anchor carrying the second charm display.
void FinishSwitchedCollider(SwitchedCollider* self)
{
    // Lose a lucky charm.
    s32 infinite = g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS;
    if (infinite == 0) {
        s32 charms = g_saveData->luckyCharms - 1;
        g_saveData->luckyCharms = infinite < charms ? charms : 0;
    }

    // Show the loss: the charm-loss object dropped at the anchor and animated, or an effect.
    PlacedObject* lossObject = self->charmLossObject;
    if (lossObject != NULL) {
        Mat3 upright;
        lossObject->desc->addToParent(lossObject);
        lossObject->desc->reparent(lossObject, NULL);
        RotateMatrixUpright(&self->data.charmAnchor->worldRot, NULL, &upright);
        lossObject->descriptor()->setPosition(lossObject, &self->data.charmAnchor->worldPos);
        lossObject->descriptor()->setRotation(lossObject, &upright);
        lossObject->descriptor()->setVelocity(lossObject, &g_zeroVector);
        lossObject->descriptor()->setSpin(lossObject, &g_zeroVector);
        void* animation = (void*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, SWITCHED_CHARM_LOSS_ANIMATION_ID, lossObject);
        if (animation != NULL) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, lossObject, 0.0f, 1.0f, 0, NULL);
        }
    } else {
        PlacedObject* charmDisplay = self->data.charmDisplays[1];
        if (charmDisplay != NULL) {
            g_switchedEffectParams.shownObject = charmDisplay;
            SpawnEffectsAt(&self->data.charmAnchor->worldPos, &g_unitZVector, 1, &g_switchedEffectParams, &g_switchedEffectBlock, NULL, NULL);
        }
    }
}

// Sends the world's trail sink a message for each point along the segments to the attached trail
// source (or along the laid trail nodes), one every TRAIL_POINT_SPACING units.
void EmitSwitchedColliderTrailPoints(SwitchedCollider* self)
{
    Vec4 from[9];
    Vec4 to[9];
    SlotMessage msg;
    Vec4 segmentStart;
    Vec4 segmentEnd;
    BaseObject* sink = self->world->keyedObjects[WORLD_KEYED_TRAIL_SINK];
    s32 count;
    if (sink != NULL) {
        // The points come from the first attached trail source (from the last point sent), or
        // else from every trail node already laid.
        PlacedObject* target = NULL;
        PlacedObject** sources = self->data.trailSources;
        for (u32 k = 0; k < 4; k++) {
            if (sources[k] != NULL && IsObjectAttached(sources[k])) {
                target = sources[k];
                break;
            }
        }
        if (target != NULL) {
            // One segment, from the last point sent (from the source itself when none was, the
            // point still at the origin) to the source.
            count = 1;
            s32 noPointYet = 0;
            if (__builtin_fabsf(Vu0::ToFloatFromGpr(Vu0::Q(self->data.keyTrailPoint))) < 0.0001f
                && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(self->data.keyTrailPoint))) < 0.0001f
                && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(self->data.keyTrailPoint))) < 0.0001f) {
                noPointYet = 1;
            }
            if (noPointYet) {
                from[0] = target->worldPos;
            } else {
                from[0] = self->data.keyTrailPoint;
            }
            to[0] = target->worldPos;
        } else {
            count = 0;
            for (s32 k = 0; k < self->data.effectCount; k++) {
                Effect* node = self->data.effects[k];
                if (node != NULL && g_gameClock.time >= node->start) {
                    from[count] = node->prevPos;
                    to[count] = node->pos;
                    count++;
                }
            }
        }
        // A message for every TRAIL_POINT_SPACING units along each segment, and one at its end.
        msg.kind = TRAIL_POINT_MESSAGE_KIND;
        for (s32 i = 0; i < count; i++) {
            segmentStart = from[i];
            segmentEnd = to[i];
            f32 length = Vu0::Distance(segmentStart, segmentEnd);
            f32 step;
            if (length < 0.0001f) {
                step = 1.0f;
            } else {
                step = TRAIL_POINT_SPACING / length;
            }
            for (f32 t = step; t < 1.0f; t += step) {
                Vu0::Q(msg.vb) = Vu0::MulXSum(Vu0::Vec::Of(segmentStart), Vu0::Vec::Scalar(1.0f - t), Vu0::Vec::Of(segmentEnd), Vu0::Vec::Scalar(t)).q;
                sink->desc->receiveMessage(sink, &msg);
            }
            Vu0::V(msg.vb) = Vu0::Vec::Of(segmentEnd);
            sink->desc->receiveMessage(sink, &msg);
            self->data.keyTrailPoint = segmentEnd;
        }
    }
}

// The target method: the collider stands for itself.
SwitchedCollider* GetSwitchedColliderTarget(SwitchedCollider* self)
{
    return self;
}

// The file's static initializer (ConstructSwitchedColliderDefaults) and its startup caller
// (ConstructSwitchedColliderDefaultsAtStartup) come from g_defaultSwitchedColliderData's and
// g_switchedEffectBlock's initializers.
