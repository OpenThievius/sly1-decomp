// SPDX-License-Identifier: CC0-1.0
// From 0x1E5378 to 0x1E5E70: the turret (class 0x16), the fixed launcher aimed through the
// Binocucom's turret sight. It has no .rodata (its constants are in the code); its .data is its
// link table g_turretLinks (0x275B28 to 0x275B4C).
// Evidence: it starts where on_off_object.cpp's static initializer ends that file.
// Choice: its end, the cut from portrait_arc.cpp, is by role (2026-12-10); no signal shows it.
// Neither file has .rodata, each one's .data is read only by its own functions (g_turretLinks by
// StartTurret, the arc's two globals by CreateArcLight and WriteArcPointVertices), and the 4
// zero bytes before the arc's 8-aligned g_arcGrayColor are there whether or not a file starts at
// it. By the data the cut could be at any function start from 0x1E55D0 (after StartTurret) to
// 0x1E6188 (CreateArcLight); it is at 0x1E5E70, where the turret's methods end and the arc's begin.
// Its name is ours, after the class.
#include "common.h"
#include "class_id.h"
#include "world.h"
#include "switched_collider.h"
#include "screen_element.h"
#include "message_body.h"
#include "camera.h"
#include "state_walker.h"
#include "object_pool.h"
#include "vu0.h"
#include "pad_record.h"
#include "object_finder.h"
#include "object_link.h"
#include "globals.h"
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
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/binocucom.h"
#include "functions/element_stack.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "agent_state.h"
#include "screen_to_gs.h"

// The turret's links: its agent's charm anchor and the three charm displays after it.
#define TURRET_CHARM_ANCHOR_ID 0x160
#define TURRET_FIRST_CHARM_DISPLAY_ID 0x161
#define TURRET_CHARM_DISPLAY_COUNT 3
#define TURRET_ID_LIMIT 0x11 // the linked ids it keeps (one more than its 0x40-byte tables hold)
#define TURRET_TABLE_SIZE 0x40

// The keys of the turret's state walker and the messages it reacts to.
enum TurretKey {
    TURRET_KEY_OFF = 0x358,          // switched off
    TURRET_KEY_AIMING = 0x359,       // switched on, the sight up
    TURRET_KEY_FIRE = 0x35A,         // the pool's chosen object is launched
    TURRET_MESSAGE_LAUNCH = 0x35B,   // from the walker's animation: launch now
    TURRET_MESSAGE_ARM = 0x15E,      // from the agent's animation: pressArmed set
    TURRET_MESSAGE_DISARM = 0x15F,   // from the agent's animation: pressArmed cleared
};
#define TURRET_FIRE_BUTTONS (PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)

// BinocucomScreen::reticlePalette: the sight's colors by what it aims at.
enum ReticlePalette {
    RETICLE_PALETTE_BLUE = 0,       // nothing of note
    RETICLE_PALETTE_YELLOW = 1,     // a guard or one of the linked objects
    RETICLE_PALETTE_RED = 2,        // the player or an agent of class 0x0E
};

struct SpanHit {
    Vec4 point;
    u8 pad10[0x60];
};

struct ZeroPair { s32 lo; s32 hi; };

void AimTurret(Turret* self);
void FireTurret(Turret* self);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Class slot Init of the turret, the fixed launcher aimed through the Binocucom's turret sight and
// fired with Cross or Square (ControlTurret): the switched collider's defaults, camera mode 1
// (whose Up follows the pause menu's "Turrets" choice, GAME_OPTION_INVERT_TURRET), the tables of
// linked objects and their ids, and how far the camera may turn from the collider's own heading in
// mode 2 (yaw +-1.5, pitch +-0.7).
void InitTurret(Turret* self)
{
    InitSwitchedCollider(self);
    self->cameraMode = 1;
    self->linkedObjects = (BaseObject**)AllocateFrontMemory(TURRET_TABLE_SIZE);
    self->linkedIds = (s32*)AllocateFrontMemory(TURRET_TABLE_SIZE);
    self->yawMin = -1.5f;
    self->yawMax = 1.5f;
    self->pitchMin = -0.7f;
    self->pitchMax = 0.7f;
}

// Appends an object id (from the level's set-up) to the collider's linked ids, up to
// TURRET_ID_LIMIT of them; StartTurret resolves them.
void AddTurretLinkedId(Turret* self, void* id)
{
    s32 count = self->linkedCount;
    if (count < TURRET_ID_LIMIT) {
        self->linkedIds[count] = (s32)id;
        self->linkedCount = count + 1;
    }
}

// Class slot Start: starts the placed object, resolves its links, creates its state walker, then
// finds the object it stands for, the object of id OBJECT_ID_PARTNER in its nearest group level
// (with that object's charm anchor and charm displays), or else serves the player, resolves its
// linked ids to objects and takes its base heading from its rotation.
void StartTurret(Turret* self)
{
    BaseObject* linked;
    s32 i;
    s32 resolved;
    SeekingAgent* agent;

    StartPlacedObject(self);
    ResolveObjectLinks(self, 3, g_turretLinks);
    self->stateWalker = CreateStateWalker(self->stateGraph, self, -1, 1);
    // The object it stands for (OBJECT_ID_PARTNER in the nearest group level), taken as a seeking
    // agent though nothing checks its class, with its charm anchor and three charm displays; without
    // one it serves the player
    agent = (SeekingAgent*)FindNearestObjectById(g_currentWorld, OBJECT_ID_PARTNER, self);
    if (agent != 0) {
        self->target = agent;
        self->agent = agent;
        agent->partner = self;
        self->data.pickupReachObject = agent;
        self->data.charmAnchor = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, TURRET_CHARM_ANCHOR_ID, agent);
        for (i = 0; i < TURRET_CHARM_DISPLAY_COUNT; i++) {
            self->data.charmDisplays[i] = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, i + TURRET_FIRST_CHARM_DISPLAY_ID, agent);
        }
        self->data.pickupReachRadius = 300.0f;
        agent->desc->addListener(agent, self);
    } else {
        self->target = g_player;
    }

    // The linked ids, resolved to their objects (an id that finds nothing is tried again, without
    // end)
    resolved = 0;
    while (resolved < self->linkedCount) {
        linked = FindNearestObjectById(self->world, self->linkedIds[resolved], self);
        if (linked != 0) {
            self->linkedObjects[resolved] = linked;
            resolved++;
        }
    }
    self->linkedCount = resolved;
    VectorToAngles(&self->worldRot.r[0], &self->baseYaw, &self->basePitch);
}

// Class slot Update: updates the switched collider; while the object it stands for (that agent,
// else the player) is hurt, up to 8 other agents of the world that are not defeated taunt, and the
// pickup reach is off; otherwise the reach is on.
void UpdateTurret(Turret* self, f32 dt)
{
    void* guards[8];
    s32 found;
    s32 i;

    UpdateSwitchedCollider(self, dt);
    SwitchedCollider* target = self->target;
    if (target != 0) {
        if (target->desc05()->getHitPhase(target)) {
            found = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_AGENT, 0, 8, guards);
            for (i = 0; i < found; i++) {
                void* guard = guards[i];
                if (guard != self->target && ((Agent*)guard)->state != AGENT_STATE_DEFEATED) {
                    ChangeAgentState((Agent*)guard, AGENT_STATE_TAUNT, 0);
                }
            }
            self->data.pickupReachActive = 0;
        } else {
            self->data.pickupReachActive = 1;
        }
    }
}

// Class slot Control, while the turret is the active switched collider, which the player controls
// [inference: Sly at a blasting station, or Carmelita with her pistol]: aims at what the sight
// points to, fires on Cross or Square, then lets an attached player with an entry queue run its
// own control with an empty pad, so that Sly keeps following the scripted entries the queue
// gives while the pad works the turret [inference: A Temporary Truce].
void ControlTurret(Turret* self, void* pad, f32 dt)
{
    PadRecord emptyPad;

    AimTurret(self);
    if (((PadRecord*)pad)->pressed & TURRET_FIRE_BUTTONS) {
        ClearPadPressedBits((PadRecord*)pad, TURRET_FIRE_BUTTONS);
        FireTurret(self);
    }
    if (g_player != 0 && g_player->entryQueue != 0 && IsObjectAttached(g_player)) {
        FillMemory(&emptyPad, 0, sizeof(emptyPad));
        Player* player = g_player;
        if (player->desc05()->control != 0) {
            player->desc05()->control(player, dt, &emptyPad);
        }
    }
}

// Called when the collider is switched on (on non-zero) or off. On: pushes the Binocucom screen in
// its turret sight and the camera's target controller (anchored on cameraAnchor, taking the
// collider's rotation when useOwnRotation is set) and walks to TURRET_KEY_AIMING. Off: the
// reverse, walking to TURRET_KEY_OFF.
void HandleTurretActivation(Turret* self, u8* on)
{
    HandleSwitchedColliderActivation(self, on);
    if (on != 0) {
        g_camera->targetController.maxMagnification = 100.0f;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_TURRET_SIGHT);
        g_camera->targetController.anchorObject = (BaseObject*)self->cameraAnchor;
        if (self->useOwnRotation != 0) {
            g_camera->rotationMatrix = self->worldRot;
        }
        PushCameraController(g_camera, CAMERA_KEY_TARGET, &g_camera->targetController, self, 0);
        PushStackValue(&g_camera->targetController, self->cameraMode);
        SetStateWalkerTarget(self->stateWalker, TURRET_KEY_AIMING);
    } else {
        g_camera->targetController.maxMagnification = 10.0f;
        PopStackElement(&g_elementStack);
        RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_KEY_TARGET, &g_camera->targetController, self, 0);
        PopStackValue(&g_camera->targetController);
        SetStateWalkerTarget(self->stateWalker, TURRET_KEY_OFF);
    }
}

// The filter of the colliders the sight's ray may hit (AimTurret): not one with flag bit 43, not
// the collider's own parts, not an object already in its pool, and not one for which either side's
// ignoresContact with the pool's chosen object is nonzero.
s32 IsTurretSightCandidate(Turret* self, Collider* node)
{
    Collider* nodeRoot;
    Collider* chosen;

    if (node->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        return 0;
    }
    if ((void*)node->root == (void*)self) {
        return 0;
    }
    if (IsObjectInPool(self->pool, node) != 0) {
        return 0;
    }
    nodeRoot = node->root03();
    chosen = (Collider*)self->pool->chosenObject;
    if (nodeRoot->desc03()->ignoresContact(nodeRoot, chosen) != 0 || chosen->desc03()->ignoresContact(chosen, nodeRoot) != 0) {
        return 0;
    }
    return 1;
}

// Each control step while an object of the pool is chosen: casts the ray through the sight's
// crosshair, aims the pool at the first collider it hits (or at the ray's far end), colors the
// crosshair by what it hits and turns the pool's launcher toward the aim point.
void AimTurret(Turret* self)
{
    if (HasObjectPoolChoice(self->pool) != 0) {
        ObjectPool* pool = self->pool;
        ObjectPoolLaunch* launch = &pool->launch;
        ObjectPoolTarget* target = &pool->target;
        ObjectPoolHeading* heading = &pool->heading;
        f32 centerX;
        f32 centerY;
        Vec4 nearScreen;
        Vec4 farScreen;
        Vec4 rayStart;
        Vec4 rayEnd;
        Collider** colliders;
        s32 colliderCount;

        // The ray through the crosshair, from depth 10 to 80000: the center in -1..1 screen units
        GetBinocucomReticleCenter(&g_binocucomScreen, &centerX, &centerY);
        Vu0::Set(nearScreen, Vu0::FromFloats(centerX * SCREEN_TO_PROJECTION_X - 1.0f, 1.0f - centerY * SCREEN_TO_PROJECTION_Y, 10.0f));
        Vu0::Set(farScreen, Vu0::FromFloats(centerX * SCREEN_TO_PROJECTION_X - 1.0f, 1.0f - centerY * SCREEN_TO_PROJECTION_Y, 80000.0f));
        UnprojectCameraPoint(g_camera, &nearScreen.x, &rayStart);
        UnprojectCameraPoint(g_camera, &farScreen.x, &rayEnd);
        Vec4 aimPoint;
        SpanHit hit;
        // The nearest collider along it is the aim; the crosshair turns red on the player or an
        // agent of class 0x0E, yellow on a guard or one of the linked objects (or their parts)
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, 0, &rayStart, &rayEnd, (s32 (*)(void*, Collider*))IsTurretSightCandidate, self, &colliderCount, &colliders);
        Collider* found = FindNearestSpanObject(0, &rayStart, &rayEnd, colliderCount, colliders, (ColliderSpan*)&hit);
        if (found != 0 && found->id != 1) {
            target->frameObject = found;
            TransformPointBetweenFrames(0, found, &hit.point, &pool->target.point);
            aimPoint = hit.point;
            if (IsObjectOfKind(found->root, CLASS_SEEKING_AGENT) != 0 || IsObjectOfKind(found->root, CLASS_PLAYER) != 0) {
                g_binocucomScreen.reticlePalette = RETICLE_PALETTE_RED;
            } else if (IsObjectOfKind(found->root, CLASS_AGENT) != 0) {
                g_binocucomScreen.reticlePalette = RETICLE_PALETTE_YELLOW;
            } else {
                // Climb from the hit part toward the root until one of the linked objects
                BaseObject* part = found;
                while (part != 0) {
                    s32 i;
                    for (i = 0; i < self->linkedCount; i++) {
                        if (self->linkedObjects[i] == part) {
                            break;
                        }
                    }
                    if (i < self->linkedCount) {
                        break;
                    }
                    part = part->parent;
                }
                if (part != 0) {
                    g_binocucomScreen.reticlePalette = RETICLE_PALETTE_YELLOW;
                } else {
                    g_binocucomScreen.reticlePalette = RETICLE_PALETTE_BLUE;
                }
            }
        } else {
            // Nothing hit: aim at the ray's far end
            target->frameObject = 0;
            target->point = rayEnd;
            g_binocucomScreen.reticlePalette = RETICLE_PALETTE_BLUE;
            aimPoint = rayEnd;
        }
        PopBackMemoryMark();
        // Turn the pool's launcher toward the aim point
        Vec4 launchPos;
        Mat3 launchRot;
        Vec4 toAim;
        GetObjectPoolLaunchTransform(launch, &launchPos, launchRot.r, 0);
        Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
        heading->yaw = ArctangentOfRatio(toAim.y, toAim.x);
        heading->pitch = ArctangentOfRatio(toAim.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toAim), Vu0::Q(toAim)))));
    }
}

// On the fire buttons: once the walker has settled on TURRET_KEY_AIMING and the pool has an
// object chosen, walks on to TURRET_KEY_FIRE.
void FireTurret(Turret* self)
{
    s32 currentKey;
    s32 targetKey;
    GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
    GetStateWalkerTargetKey(self->stateWalker, &targetKey);
    if (currentKey == TURRET_KEY_AIMING && targetKey == currentKey) {
        if (HasObjectPoolChoice(self->pool) != 0) {
            SetStateWalkerTarget(self->stateWalker, TURRET_KEY_FIRE);
        }
    }
}

// Class slot handleNotification: passes it to the switched collider and, for an animation marker,
// launches the pool's chosen object on the walker animation's LAUNCH marker, or sets and clears
// pressArmed on the agent animation's ARM and DISARM markers.
void HandleTurretNotification(Turret* self, s32 kind, MessageBody* message)
{
    HandleSwitchedColliderNotification(self, kind, message);
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER) {
        StateWalker* walker = self->stateWalker;
        s32 source = message->sourceId;
        if (source == (s32)walker->player) {
            if (message->code == TURRET_MESSAGE_LAUNCH) {
                LaunchChosenPoolObject(self->pool, 1);
            }
        } else if (self->agent != 0 && source == (s32)(self->agent)->statePlayer) {
            switch (message->code) {
            case TURRET_MESSAGE_ARM:
                self->pressArmed = 1;
                break;
            case TURRET_MESSAGE_DISARM:
                self->pressArmed = 0;
                break;
            }
        }
    }
}

// Slot 56 (ignoresContact): what the ordinary collider test ignores, and also any object of its
// pool (what it launches).
s32 TestTurretIgnoresContact(Turret* self, void* other)
{
    if (TestCollidersIgnoreContact(self, (Collider*)other)) {
        return 1;
    }
    if (self->pool != 0) {
        if (IsObjectInPool(self->pool, (BaseObject*)other) != 0) {
            return 1;
        }
    }
    return 0;
}

// Class slot startEffect: through its agent's startEffect when it has an agent, else as a
// switched collider's.
void StartTurretEffect(Turret* self, s32 mode, PlacedObject* other)
{
    if (self->agent != 0) {
        self->agent->desc05()->startEffect(self->agent, mode, other);
    } else {
        StartSwitchedColliderEffect(self, mode, other);
    }
}

// Class slot getInteractFlags: none; this collider never interacts.
void GetTurretInteractFlags(Turret* self, void* other, ZeroPair* out)
{
    out->lo = 0;
    out->hi = 0;
}

// Class slot getTarget: the object it stands for, or the collider itself when it has none.
void* GetTurretTarget(Turret* self) { return self->target ? self->target : self; }

ObjectLink g_turretLinks[3] = { { 0, 0x356, 0x618 }, { 0, 0x357, 0x610 }, { 2, 0x35C, 0x61C } };
