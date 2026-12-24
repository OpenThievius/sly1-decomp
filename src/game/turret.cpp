// SPDX-License-Identifier: CC0-1.0
// The turret, a fixed launcher from which Sly covers Murray in some levels (Carmelita covers Sly in A
// Temporary Truce). It is aimed through the binocucom.
#include "common.h"
#include "class_id.h"
#include "murray.h"
#include "player.h"
#include "turret.h"
#include "binocucom.h"
#include "object_message.h"
#include "camera.h"
#include "camera_controller.h"
#include "state_walker.h"
#include "object_pool.h"
#include "step_sequence.h"
#include "vu0.h"
#include "pad_record.h"
#include "object_finder.h"
#include "object_link.h"
#include "pose_source.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/binocucom.h"
#include "functions/element_stack.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/object_finder.h"
#include "functions/memory_set.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/turret.h"
#include "agent_state.h"
#include "screen_to_gs.h"
#include "level_data_ids.h"

#define TURRET_FIRE_BUTTONS (PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)
#define TURRET_MAX_MAGNIFICATION 100.0f
// How near Murray a pickup must come to be collected.
#define TURRET_PICKUP_REACH_RADIUS 300.0f
// How far from the camera the ray through the reticle starts and ends.
#define TURRET_RAY_START_DEPTH 10.0f
#define TURRET_RAY_END_DEPTH 80000.0f

void InitTurret(Turret* self)
{
    InitControllable(self);
    self->cameraMode = TARGET_CAMERA_MODE_KEEP_IN_VIEW;
    self->highlightObjects = (BaseObject**)AllocateFrontMemory(TURRET_HIGHLIGHT_CAPACITY * sizeof(BaseObject*));
    self->highlightIds = (s32*)AllocateFrontMemory(TURRET_HIGHLIGHT_CAPACITY * sizeof(s32));
    self->yawRange.Set(-1.5f, 1.5f);
    self->pitchRange.Set(-0.7f, 0.7f);
}

void AddTurretHighlightId(Turret* self, s32 id)
{
    // Bug: takes one more than there is room for.
    if (self->highlightCount <= TURRET_HIGHLIGHT_CAPACITY) {
        self->highlightIds[self->highlightCount++] = id;
    }
}

// Finds what it covers: Murray, whose charms are then the ones that count, or the player.
void StartTurret(Turret* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_turretLinks), g_turretLinks);
    self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, ANIMATION_PLAYER_FOLLOW_CURVES);
    Murray* murray = (Murray*)FindNearestObjectById(g_currentWorld, OBJECT_ID_PARTNER, self);
    if (murray) {
        self->covered = murray;
        self->coveredAgent = murray;
        murray->turret = self;
        self->collector.pickupReachObject = murray;
        self->collector.charmAnchor = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS,
                                                                         CHARM_ANCHOR_ID, murray);
        for (s32 i = 0; i < CHARM_DISPLAY_COUNT; i++) {
            self->collector.charmDisplays[i] =
                (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS,
                                                   i + CHARM_DISPLAY0_ID, murray);
        }
        self->collector.pickupReachRadius = TURRET_PICKUP_REACH_RADIUS;
        murray->desc->addListener(murray, self);
    } else {
        self->covered = g_player;
    }

    // Bug: never ends if an id is not found.
    s32 resolved = 0;
    while (resolved < self->highlightCount) {
        BaseObject* object = FindNearestObjectById(self->world, self->highlightIds[resolved], self);
        if (object) {
            self->highlightObjects[resolved++] = object;
        }
    }
    self->highlightCount = resolved;
    ConvertVectorToAngles(&self->worldRot.r[0], &self->baseYaw, &self->basePitch);
}

// While the character it covers is hurt or down, the guards taunt and he collects nothing.
void UpdateTurret(Turret* self, f32 dt)
{
    UpdateControllable(self, dt);
    Controllable* covered = self->covered;
    if (covered) {
        if (covered->descriptor()->getHitPhase(covered)) {
            Agent* guards[8];
            s32 found = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_AGENT, NULL, ARRAY_COUNT(guards), guards);
            for (s32 i = 0; i < found; i++) {
                Agent* guard = guards[i];
                if (guard != self->covered && guard->state != AGENT_STATE_DEFEATED) {
                    ChangeAgentState(guard, AGENT_STATE_TAUNT, NULL);
                }
            }
            self->collector.pickupReachActive = 0;
        } else {
            self->collector.pickupReachActive = 1;
        }
    }
}

// Works the turret with the pad. When it is Sly who is covered, he goes on by himself, with an empty pad, along
// the places his command queue gives.
void ControlTurret(Turret* self, PadRecord* pad, f32 dt)
{
    AimTurret(self);
    if (pad->pressed & TURRET_FIRE_BUTTONS) {
        ClearPadPressedBits(pad, TURRET_FIRE_BUTTONS);
        FireTurret(self);
    }
    if (g_player && g_player->commandQueue && IsObjectAttached(g_player)) {
        PadRecord emptyPad;
        FillMemory(&emptyPad, 0, sizeof(emptyPad));
        if (g_player->descriptor()->control) {
            g_player->descriptor()->control(g_player, &emptyPad, dt);
        }
    }
}

// Puts up the turret sight and hands the camera over to the turret, or takes both away.
void HandleTurretActivation(Turret* self, s32 active)
{
    HandleControllableActivation(self, active);
    if (active) {
        g_camera->targetController.maxMagnification = TURRET_MAX_MAGNIFICATION;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_TURRET_SIGHT);
        g_camera->targetController.anchorObject = self->cameraAnchor;
        if (self->alignsCamera != 0) {
            g_camera->rotationMatrix = self->worldRot;
        }
        PushCameraController(g_camera, CAMERA_PRIORITY_TARGET, &g_camera->targetController, self, NULL);
        PushTargetCameraMode(&g_camera->targetController, self->cameraMode);
        SetStateWalkerTarget(self->stateWalker, TURRET_KEY_AIMING);
    } else {
        g_camera->targetController.maxMagnification = TARGET_CAMERA_MAX_MAGNIFICATION;
        PopStackElement(&g_elementStack);
        RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_PRIORITY_TARGET, &g_camera->targetController, self, NULL);
        PopTargetCameraMode(&g_camera->targetController);
        SetStateWalkerTarget(self->stateWalker, TURRET_KEY_OFF);
    }
}

// Returns whether a shot can hit the collider.
s32 IsTurretSightTarget(Turret* self, Collider* collider)
{
    if (collider->partUntouchable) {
        return 0;
    }
    if (collider->root == self) {
        return 0;
    }
    if (IsObjectInPool(self->pool, collider)) {
        return 0;
    }
    Collider* body = collider->body();
    Collider* shot = self->pool->chosenObject;
    if (body->descriptor()->ignoresContact(body, shot) != 0 || shot->descriptor()->ignoresContact(shot, body) != 0) {
        return 0;
    }
    return 1;
}

// Returns which of the turret's objects to highlight this object is or belongs to, or null.
static inline BaseObject* FindTurretHighlight(Turret* self, BaseObject* object)
{
    BaseObject* part;
    for (part = object; part; part = part->parent) {
        s32 i = 0;
        while (i < self->highlightCount && self->highlightObjects[i] != part) {
            i++;
        }
        if (i < self->highlightCount) {
            break;
        }
    }
    return part;
}

// Colors the reticle by the collider under it: red on Murray and the player, who must not be hit, yellow on a guard or
// an object to highlight, blue on anything else.
static inline void SetTurretReticlePalette(Turret* self, Collider* found)
{
    if (IsObjectOfKind(found->root, CLASS_MURRAY) || IsObjectOfKind(found->root, CLASS_PLAYER)) {
        g_binocucomScreen.reticlePalette = RETICLE_PALETTE_RED;
    } else if (IsObjectOfKind(found->root, CLASS_AGENT)) {
        g_binocucomScreen.reticlePalette = RETICLE_PALETTE_YELLOW;
    } else if (FindTurretHighlight(self, found)) {
        g_binocucomScreen.reticlePalette = RETICLE_PALETTE_YELLOW;
    } else {
        g_binocucomScreen.reticlePalette = RETICLE_PALETTE_BLUE;
    }
}

// Aims at what is under the reticle, and colors the reticle by it.
void AimTurret(Turret* self)
{
    if (!EnsureObjectPoolChoice(self->pool)) {
        return;
    }
    ObjectPoolLaunch* launch = &self->pool->launch;
    ObjectPoolTarget* target = &self->pool->target;
    ObjectPoolHeading* heading = &self->pool->heading;
    f32 centerX;
    f32 centerY;
    Vec4 nearScreen;
    Vec4 farScreen;
    Vec4 rayStart;
    Vec4 rayEnd;
    Collider** colliders;
    s32 colliderCount;

    // The ray from the camera through the reticle
    GetBinocucomReticleCenter(&g_binocucomScreen, &centerX, &centerY);
    f32 rayX = ScreenToProjectionX(centerX);
    f32 rayY = ScreenToProjectionY(centerY);
    Vu0::Set(nearScreen, Vu0::FromFloats(rayX, rayY, TURRET_RAY_START_DEPTH));
    Vu0::Set(farScreen, Vu0::FromFloats(rayX, rayY, TURRET_RAY_END_DEPTH));
    UnprojectCameraPoint(g_camera, &nearScreen, &rayStart);
    UnprojectCameraPoint(g_camera, &farScreen, &rayEnd);
    Vec4 aimPoint;
    ColliderSpan hit;
    PushBackMemoryMark();
    GatherCollidersInBox(self->world, NULL, &rayStart, &rayEnd, (ColliderFilterFn)IsTurretSightTarget, self,
                         &colliderCount, &colliders);
    Collider* found = FindFirstColliderOnSegment(0, &rayStart, &rayEnd, colliderCount, colliders, &hit);
    if (found && found->id != OBJECT_ID_LEVEL) {
        target->frameObject = found;
        TransformPointBetweenFrames(NULL, found, &hit.point[0], &target->point);
        aimPoint = hit.point[0];
        SetTurretReticlePalette(self, found);
    } else {
        target->frameObject = NULL;
        target->point = rayEnd;
        aimPoint = rayEnd;
        g_binocucomScreen.reticlePalette = RETICLE_PALETTE_BLUE;
    }
    PopBackMemoryMark();
    Vec4 launchPos;
    Mat3 launchRot;
    Vec4 toAim;
    GetObjectPoolLaunchTransform(launch, &launchPos, &launchRot, NULL);
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
    heading->yaw = ArctangentOfRatio(toAim.y, toAim.x);
    heading->pitch = ArctangentOfRatio(toAim.z, Vu0::ToFpuFloat(Vu0::LengthXY(Vu0::Q(toAim))));
}

// Starts a shot once the last one is over. A marker of the firing animation launches it (HandleTurretNotification).
void FireTurret(Turret* self)
{
    s32 currentKey;
    s32 targetKey;
    GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
    GetStateWalkerTargetKey(self->stateWalker, &targetKey);
    if (currentKey == TURRET_KEY_AIMING && targetKey == currentKey && EnsureObjectPoolChoice(self->pool)) {
        SetStateWalkerTarget(self->stateWalker, TURRET_KEY_FIRE);
    }
}

void HandleTurretNotification(Turret* self, s32 kind, ObjectNotice* notice)
{
    HandleControllableNotification(self, kind, notice);
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER) {
        StateWalker* walker = self->stateWalker;
        AnimationPlayer* source = notice->player;
        if (source == walker->animationPlayer) {
            if (notice->code == TURRET_MARKER_FIRE) {
                LaunchChosenPoolObject(self->pool, 1);
            }
        } else if (self->coveredAgent && source == self->coveredAgent->statePlayer) {
            switch (notice->code) {
            case ANIMATION_MARKER_PRESS_ARM:
                self->pressArmed = 1;
                break;
            case ANIMATION_MARKER_PRESS_DISARM:
                self->pressArmed = 0;
                break;
            }
        }
    }
}

// It ignores its own shots.
s32 TestTurretIgnoresContact(Turret* self, Collider* other)
{
    if (TestCollidersIgnoreContact(self, other)) {
        return 1;
    }
    if (self->pool && IsObjectInPool(self->pool, other)) {
        return 1;
    }
    return 0;
}

// The covered agent collects the key.
void StartTurretKeyScene(Turret* self, s32 mode, PlacedObject* other)
{
    if (self->coveredAgent) {
        self->coveredAgent->descriptor()->startKeyScene(self->coveredAgent, mode, other);
    } else {
        StartControllableKeyScene(self, mode, other);
    }
}

// No sequence starts at a turret.
void GetTurretSequencePermissions(Turret* self, StepSequence* sequence, SequencePermissions* permissions)
{
    permissions->canOfferReplay = 0;
    permissions->canStart = 0;
}

Controllable* GetTurretEnemyTarget(Turret* self)
{
    return self->covered ? self->covered : self;
}

ObjectLink g_turretLinks[3] = {
    { 0, TURRET_SHOT_POOL_ID, offsetof(Turret, pool) },
    { 0, TURRET_GRAPH_ID, offsetof(Turret, stateGraph) },
    { OBJECT_LINK_OPTIONAL, TURRET_CAMERA_ANCHOR_ID, offsetof(Turret, cameraAnchor) }
};
