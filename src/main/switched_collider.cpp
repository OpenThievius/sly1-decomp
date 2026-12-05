// SPDX-License-Identifier: CC0-1.0
// The file from 0x1921A8 to 0x193210 (its .data from 0x269BC0, its .bss from 0x604700): the
// switched collider (class 0x05), the list of up to 16 of
// them and the active one, showing a step sequence on the Binocucom screen, the step skipping it drives, and the static
// initialiser (ConstructSwitchedColliderDefaults, its _GLOBAL_$I$ ConstructSwitchedColliderDefaultsAtStartup in retail's constructor list). Its
// .data provably starts at 0x269BC0: the global before it, g_targetVectors, is a
// list head of 0xC bytes like every other (include/globals.h), so g_followZRamp (f32[3], aligned to
// 8) would follow it at 0x269BB8 in one file; retail has 8 more bytes of zeros and puts it on 16,
// the linker's padding before a new file's .data (aligned to 16 by EffectSpawnData's vectors). Its start in
// the code is a choice: any function start from 0x191FD8 to 0x192380 (point_graph.cpp says why);
// the cut is at 0x1921A8, the first switched collider function. Its name is ours, after the class.
#include "common.h"
#include "game_clock.h"
#include "button_code.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "contactless_collider.h"
#include "object_link.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "point_graph_object.h"
#include "world.h"
#include "step_sequence.h"
#include "screen_element.h"
#include "globals.h"
#include "game_progress.h"
#include "pad_record.h"
#include "effect.h"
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
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/effect.h"

// The two interaction flags GetSwitchedColliderInteractFlags gives, as UpdateStepSequence reads them.
struct InteractFlags {
    s32 keepRunning;        // 0x00: clear, a running step sequence in state 5 goes to state 6
    s32 allowStart;         // 0x04: set, a pending step sequence may start
};

// The notifications HandleSwitchedColliderNotification acts on (slot 13's kind).
enum SwitchedColliderNotice {
    SWITCHED_NOTIFY_LEFT_COLLIDER = 0xB,   // left by the object (as PLAYER_NOTIFY_LEFT_COLLIDER)
    SWITCHED_NOTIFY_LISTENED_GONE = 0x10,  // msg, an object it listens to (its key effect), is going away [inference]
};

// The list of switched colliders: at most this many.
#define SWITCHED_COLLIDER_LIST_MAX 16

// The key effect StartSwitchedColliderEffect makes in mode 0: its class, and the marker of the
// key animation that gives its life.
#define SWITCHED_KEY_EFFECT_CLASS 0x1A
#define SWITCHED_KEY_EFFECT_MARKER 0x13F

// The animation of charmLossObject that FinishSwitchedCollider plays (its id).
#define SWITCHED_CHARM_LOSS_ANIMATION_ID 0x18C

// The skip buttons of a running step sequence (L1 and R1), and the routing bit under which the
// skip reads the live pad.
#define STEP_SKIP_BUTTONS (PAD_BUTTON_L1 | PAD_BUTTON_R1)
#define PAD_ROUTING_STEP_SKIP 4

// Where EmitSwitchedColliderTrailPoints sends its points (the world's slot object 29, the trail
// sink [inference]), how far apart along a segment, and the message kind it sends them as.
#define WORLD_SLOT_TRAIL_SINK 29
#define TRAIL_POINT_SPACING 5.0f
#define TRAIL_POINT_MESSAGE_KIND 4

// The parameters SpawnEffectsAt is given (found0, word 0x28, set by the caller): the spawn record's tail from
// its effect kind on (0x1B0, effect_spawner.cpp's SpawnEffectParams).
struct EffectSpawnParams { s32 effectKind, trailKind, f8, fC; f32 curve0, curve1; s32 curve2, f1C; f32 scaleMin, scaleMax; s32 found0, found1, found2, ownerFlag, f38, f3C; };

// This file's functions.
s32 FindSwitchedColliderIndex(void* obj);
void ActivateSwitchedColliderIndex(s32 index);
void AddToSwitchedColliderList(void* self);
void AddToSwitchedColliderList(SwitchedCollider* self);
void RemoveFromSwitchedColliderList(SwitchedCollider* self);
void* GetActiveSwitchedCollider();
void SetSwitchedColliderEnabled(SwitchedCollider* self, s32 value);
void ActivateSwitchedCollider(void* value);
void EmitSwitchedColliderTrailPoints(SwitchedCollider* self);
void StartSwitchedColliderEffect(SwitchedCollider* self, s32 mode, PlacedObject* other);

struct ClampInt {
    static s32 Of(s32 v, s32 lo, s32 hi)
    {
        if (v < lo) return lo;
        if (hi < v) return hi;
        return v;
    }
};

f32 g_followZRamp[3] = { 1000.0f, 10.0f, 1.0f };
s32 g_activeSwitchedCollider = -1;
EffectSpawnParams g_switchedEffectParams = { 0x18, -1, 0, 0, 1.0f, 2.0f, 0, 0, 1.0f, 2.0f, 0, 0, 0, 1, 0, 0 };
// Built by the file's static initialiser (ConstructSwitchedColliderDefaults, which the compiler makes from these two
// brace initialisers): a vector member copied from a global makes an initialiser run at run
// time, into a temporary that is then copied whole. Both stay where retail has them: the static
// in .bss, the global with the uninitialised ones at the end of .data.
// The default one is a SwitchedColliderData built through its first member, an EffectSpawnData.
static SwitchedColliderData g_defaultSwitchedColliderData = { { {
    { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { { 0, 0, 0, 0 } }, 0.0f, 0.0f, 0.0f, 0,
    { 0.0f, 0.0f, 0.0f }, *(Quad16*)&g_zeroVector, { 0.0f, 0.0f, 0.0f }
} } };
EffectSpawnData g_switchedEffectBlock = {
    { 1000.0f, 1200.0f, 1.0f }, { 0.0f, 0.0f, -1750.0f }, { -0.5f, 0.0f, 0.0f }, *(Quad16*)&g_unitZVector, 0.0f, 0.0f, 0.0f, 1,
    { 0.5f, 2.0f, 0.0f }, { { 0, 0, 0, 0 } }, { 1.0f, -1.0f, 0.0f }
};
s32 g_switchedColliderCount;
void* g_switchedColliders[SWITCHED_COLLIDER_LIST_MAX];

// Initialises the collider, points pickupReachObject at itself, sets pickupReachActive to 1 and enables it.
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

// Slot 13: after the placed object's handling, being left stops the collider's playing sound, and
// an object it listens to going away is taken out of its effect list (its slot is cleared).
void HandleSwitchedColliderNotification(SwitchedCollider* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    switch (kind) {
    case SWITCHED_NOTIFY_LEFT_COLLIDER:
        StopSoundRecord(self->playingSound, 0);
        break;
    case SWITCHED_NOTIFY_LISTENED_GONE: {
        s32 i;
        for (i = 0; i < self->data.effectCount; i++) {
            if (self->data.effects[i] == msg) {
                self->data.effects[i] = 0;
                break;
            }
        }
        break;
    }
    }
}

// Slot 72: made the active collider (activator set) it remembers its position as the focus point
// and pushes the camera's on-off controller (key 1) for itself; no longer active, it removes its
// camera controllers of keys 1 to 6.
void HandleSwitchedColliderActivation(SwitchedCollider* self, void* activator)
{
    if (activator != 0) {
        self->focusPoint = self->worldPos;
        PushCameraController(g_camera, 1, &g_camera->onOffController, self, 0);
        return;
    }
    for (s32 key = 1; key < 7; key++) {
        RemoveCameraControllers(g_camera, CAMERA_MATCH_KEY | CAMERA_MATCH_TARGET, key, 0, self, 0);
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
        *(Quad16*)&pose->position = *(Quad16*)&self->focusPoint;
        return;
    }
    Camera* camera = g_camera;
    if (camera->snapping == 0) {
        pose->position.z = ApproachValueWithRamp(self->focusPoint.z, self->worldPos.z, dt, (RampProfile*)g_followZRamp, 0);
    }
    *(Quad16*)&self->focusPoint = *(Quad16*)&pose->position;
}

// Always 1: the base collider does not hold the camera.
s32 IsSwitchedColliderCameraFree(void)
{
    return 1;
}

// Makes the collider the active one unless it already is.
void ActivateSwitchedColliderUnlessActive(void* self)
{
    if (self != GetActiveSwitchedCollider()) ActivateSwitchedCollider(self);
}

// A request is blocked while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the pad-select flag is held.
s32 IsSwitchedColliderImmuneToHit(SwitchedCollider* self)
{
    if ((g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) || IsPadSelectFlagHeld(self->world)) return 1;
    return 0;
}

// Always refuses a request (0); the subclasses override it.
s32 ApplyHitToSwitchedCollider(SwitchedCollider* self)
{
    return 0;
}

// Always 0 in the base class.
s32 HasSwitchedColliderAcceptedRequest(void)
{
    return 0;
}

// Stores the collider's hit phase (slot 77, getHitPhase, called with out) in *out.
void StoreSwitchedColliderAccepted(SwitchedCollider* self, s32* out)
{
    *out = ((s32 (*)(SwitchedCollider*, s32*))self->desc05()->getHitPhase)(self, out);
}

// Slot 78: starts the collider's key effect for a mode. In mode 0 (with a key animation) it creates
// the key effect at the other object, listens to it, gives it the animation's marker time as its
// life, the first trail source, the other's world gravity and the other as its source, and goes to
// mode 1; mode 1 goes to mode 2.
void StartSwitchedColliderEffect(SwitchedCollider* self, s32 mode, PlacedObject* other)
{
    switch (mode) {
    case 0:
        if (self->data.keyAnimation == 0)
            return;
        {
            Effect* effect = (Effect*)CreateEffect(SWITCHED_KEY_EFFECT_CLASS, 0);
            self->data.effects[0] = effect;
            self->data.effectCount = 1;
            if (effect != 0) {
                void (*init)(Effect* self, void* pos, f32 scale, s32 flags) = effect->vt->init;
                init(effect, (u8*)&other->worldPos, 1.0f, 0);
                AddEffectListener(effect, self);
                f32 life = GetAnimationMarkerTime((Animation*)self->data.keyAnimation, SWITCHED_KEY_EFFECT_MARKER);
                effect->life = life;
                effect->objectBits = (s32)self->data.trailSources[0];
                effect->acceleration = other->world->gravity;
                effect->source = other;
            }
        }
        self->desc05()->setMode(self, 1);
        break;
    case 1:
        self->desc05()->setMode(self, 2);
        break;
    }
}

ASM_FUNC(func_001925C0);

// The active collider (the global active index into the list), or 0 when none is active.
void* GetActiveSwitchedCollider()
{
    s32 index = g_activeSwitchedCollider;
    if (index < 0) return 0;
    return g_switchedColliders[index];
}

// The active switched collider, else the player when it is enabled, else the first of the list,
// else 0.
void* GetCurrentSwitchedCollider(void)
{
    void* current = GetActiveSwitchedCollider();
    if (current == 0) {
        Player* player = g_player;
        if (player != 0) {
            s32 enabled = player->enabled;
            if (enabled != 0) current = player;
        }
    }
    if (current == 0 && g_switchedColliderCount != 0) {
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
    if (self->parent != 0) return;
    if (!IsObjectAttached(self)) return;
    if (FindSwitchedColliderIndex(self) >= 0) return;
    s32 count = g_switchedColliderCount;
    if ((u32)count < SWITCHED_COLLIDER_LIST_MAX) {
        g_switchedColliders[count] = self;
        g_switchedColliderCount = count + 1;
    } else if (self->id == 5 && g_player == 0) {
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
    MoveMemory(&g_switchedColliders[index], &g_switchedColliders[index + 1], (count - index) * sizeof(void*) - sizeof(void*));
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
// COLLIDER_FLAG_ACTIVE_SWITCHED and has its handleActivation (slot 72) called with 0, and the new
// one gets the flag and the call with 1, each told the other.
void ActivateSwitchedColliderIndex(s32 index)
{
    typedef void (*ActivationHook)(SwitchedCollider* self, s32 mode, SwitchedCollider* other);
    if (index == g_activeSwitchedCollider)
        return;
    // Each call reads the list slot again (the flag store may have changed it), as retail does.
    if (g_activeSwitchedCollider >= 0) {
        SwitchedCollider** slot = (SwitchedCollider**)&g_switchedColliders[g_activeSwitchedCollider];
        (*slot)->colliderFlags &= ~COLLIDER_FLAG_ACTIVE_SWITCHED;
        const SwitchedColliderDescriptor* desc = (*slot)->desc05();
        SwitchedCollider* next = index >= 0 ? (SwitchedCollider*)g_switchedColliders[index] : 0;
        ((ActivationHook)desc->handleActivation)(*slot, 0, next);
    }
    s32 old = g_activeSwitchedCollider;
    g_activeSwitchedCollider = index;
    if (index >= 0) {
        SwitchedCollider** slot = (SwitchedCollider**)&g_switchedColliders[index];
        (*slot)->colliderFlags |= COLLIDER_FLAG_ACTIVE_SWITCHED;
        const SwitchedColliderDescriptor* desc = (*slot)->desc05();
        SwitchedCollider* prev = old >= 0 ? (SwitchedCollider*)g_switchedColliders[old] : 0;
        ((ActivationHook)desc->handleActivation)(*slot, 1, prev);
    }
}

LINKER_REMNANT(func_00192988);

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

// The data block at 0x580 of the active collider, or the default block when none is active.
SwitchedColliderData* GetActiveSwitchedColliderData()
{
    SwitchedCollider* active = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (active) return &active->data;
    return &g_defaultSwitchedColliderData;
}

// Gives back both interact flags set to 1.
void GetSwitchedColliderInteractFlags(void*, void*, InteractFlags* out)
{
    out->allowStart = 1;
    out->keepRunning = 1;
}

// Shows a step sequence on the Binocucom screen: stores it as the screen's sequence and pushes
// the screen on the element stack.
void ShowSequenceOnBinocucomScreen(SwitchedCollider* self, void* value)
{
    // Retail stores the pointer unaligned (swl/swr): PtrP is a packed pointer; a plain field store is one sw.
    BinocucomScreen* screen = &g_binocucomScreen;
    ((PtrP*)&screen->sequence)->v = value;
    PushStackElement(&g_elementStack, &g_binocucomScreen);
}

// Skip handling for step sequences: unless a camera controller is on top, pressing L1 or R1 on the
// routed pad while the active sequence is running (its skip allowed and its line played) skips its
// remaining steps; otherwise, pressing them on this pad sets the player's own sequence waiting.
// The pressed bits are then cleared.
void HandleStepSequenceSkipButtons(void* self, PadRecord* pad)
{
    if (IsTopCameraController(&g_camera->baseController) != 0)
        return;
    PadRecord* routedPad = (g_padRouting & PAD_ROUTING_STEP_SKIP) ? &g_padRecord : &g_blankPadRecord;
    StepSequence* sequence = g_activeStepSequence;
    if (sequence != 0 && sequence->state == SEQUENCE_STATE_RUNNING && sequence->buttonSkipBlocked == 0
        && (routedPad->flags & STEP_SKIP_BUTTONS) != 0 && *(s32*)sequence->playedSlot != 0) {
        SkipRemainingSteps(sequence);
    } else if ((pad->flags & STEP_SKIP_BUTTONS) != 0 && g_playerStepSequence != 0) {
        SetStepSequenceState(g_playerStepSequence, SEQUENCE_STATE_WAITING);
    }
    ClearPadPressedBits(pad, STEP_SKIP_BUTTONS);
}

// Per-frame update of a switched collider: updates it as a collider, then shows the charm display
// for the save's lucky charm count (0 to 2; slot 2, addToParent) unless the collider is hidden, and
// takes the others away (slot 3, removeFromParent); in key scene modes 1 and 3 it emits trail
// points.
void UpdateSwitchedCollider(SwitchedCollider* self, f32 dt)
{
    UpdateCollider(self, dt);

    s32 charms = g_saveData->luckyCharms;
    s32 shown = ClampInt::Of(charms, 0, 2);

    for (s32 i = 0; i < 3; i++) {
        BaseObject* display = self->data.charmDisplays[i];
        if ((self->flags & PLACED_OBJECT_FLAG_HIDDEN) == 0 && i == shown) {
            if (display != 0) {
                display->desc->addToParent(display);
            }
        } else {
            if (display != 0) {
                display->desc->removeFromParent(display);
            }
        }
    }

    if (self->keySceneMode == 1 || self->keySceneMode == 3) {
        EmitSwitchedColliderTrailPoints(self);
    }
}

// Slot 80: recovers from a hit. Takes one lucky charm (not below 0) unless the Infinite Lucky
// Charms code is on, then, when it has a charm-loss object, drops that object at the charm
// anchor's frame, still, and plays its charm-loss animation; otherwise spawns an effect at the
// anchor carrying the second charm display.
void FinishSwitchedCollider(SwitchedCollider* self)
{
    // Lose a lucky charm. The floor compares with the flag test's zero (retail's `slt` against
    // the andi result); `charms > 0 ? charms : 0` loads a fresh 0 and changes the code.
    s32 infinite = g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS;
    if (infinite == 0) {
        s32 charms = g_saveData->luckyCharms - 1;
        g_saveData->luckyCharms = infinite < charms ? charms : 0;
    }

    // Show the loss: the charm-loss object dropped at the anchor and animated, or an effect.
    PlacedObject* lossObject = self->charmLossObject;
    if (lossObject != 0) {
        Mat3 upright;
        lossObject->desc->addToParent(lossObject);
        lossObject->desc->reparent(lossObject, 0);
        RotateMatrixUpright(&self->data.charmAnchor->worldRot, 0, &upright);
        lossObject->desc02()->setPosition(lossObject, &self->data.charmAnchor->worldPos);
        lossObject->desc02()->setRotation(lossObject, &upright);
        lossObject->desc02()->setVelocity(lossObject, (Vec4*)&g_zeroVector);
        lossObject->desc02()->setSpin(lossObject, (Vec4*)&g_zeroVector);
        void* animation = (void*)FindFirstObjectById(self->world, 1, SWITCHED_CHARM_LOSS_ANIMATION_ID, lossObject);
        if (animation != 0) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, lossObject, 0.0f, 1.0f, 0, 0);
        }
    } else {
        s32 charmDisplay = (s32)self->data.charmDisplays[1];
        if (charmDisplay != 0) {
            g_switchedEffectParams.found0 = charmDisplay;
            SpawnEffectsAt((Quad16*)&self->data.charmAnchor->worldPos, (Quad16*)&g_unitZVector, 1, (SpawnTail*)&g_switchedEffectParams, (SpawnBlock*)&g_switchedEffectBlock, 0, 0);
        }
    }
}

// A trail node of a switched collider's list at 0x5AC: when it was laid and the segment it spans.
struct TrailNode {
    u8 pad00[0x18];
    f32 time;               // 0x18
    u8 pad1C[0x80 - 0x1C];
    Vec4 segmentEnd;       // 0x80: where its segment ends (the trail points' `to`)
    Vec4 segmentStart;     // 0x90: where it starts (`from`)
};

// Sends the world's trail sink a message for each point along the segments to the attached trail
// source (or along the laid trail nodes), one every TRAIL_POINT_SPACING units. The segment loop's size decides what loop.c moves out: with
// the vectors as Vu0::Vec values and the walk a `for` from step to 1.0, pass 1 sees 82 insns and
// moves only the guard's 1.0 (jump.c's copy, life 2), pass 2 sees 79 and moves 0.0001; 5.0
// stays, as retail's (docs/TOOLCHAIN.md, "Loops").
void EmitSwitchedColliderTrailPoints(SwitchedCollider* self)
{
    Vec4 from[9];
    Vec4 to[9];
    SlotMessage msg;
    Vec4 segmentStart;
    Vec4 segmentEnd;
    BaseObject* sink = self->world->keyedObjects[WORLD_SLOT_TRAIL_SINK];
    s32 count;
    if (sink != 0) {
        // The points come from the first attached trail source (from the last point sent), or
        // else from every trail node already laid.
        PlacedObject* target = 0;
        PlacedObject** sources = self->data.trailSources;
        for (u32 k = 0; k < 4; k++) {
            if (sources[k] != 0 && IsObjectAttached(sources[k]) != 0) {
                target = sources[k];
                break;
            }
        }
        if (target != 0) {
            // One segment, from the last point sent (from the source itself when none was, the
            // point still at the origin) to the source.
            count = 1;
            s32 noPointYet = 0;
            if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(self->data.keyTrailPoint))) < 0.0001f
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
                TrailNode* node = (TrailNode*)self->data.effects[k];
                if (node != 0 && g_gameClock.time >= node->time) {
                    from[count] = node->segmentStart;
                    to[count] = node->segmentEnd;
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
                *(Vu0::Vec*)&msg.vb = Vu0::MulXSum(Vu0::Vec::Of(segmentStart), Vu0::Vec::Scalar(1.0f - t), Vu0::Vec::Of(segmentEnd), Vu0::Vec::Scalar(t));
                sink->desc->receiveMessage(sink, &msg);
            }
            *(Vu0::Vec*)&msg.vb = Vu0::Vec::Of(segmentEnd);
            sink->desc->receiveMessage(sink, &msg);
            self->data.keyTrailPoint = segmentEnd;
        }
    }
}

// Slot 83: the collider stands for itself.
void* GetSwitchedColliderTarget(SwitchedCollider* self)
{
    return self;
}

// The file's static initialiser (ConstructSwitchedColliderDefaults) and its _GLOBAL_$I$ (ConstructSwitchedColliderDefaultsAtStartup) follow: the
// compiler makes them from g_defaultSwitchedColliderData's and g_switchedEffectBlock's initialisers (config/us/generated.tsv).
