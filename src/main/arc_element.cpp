// SPDX-License-Identifier: CC0-1.0
// From 0x1E5378 to 0x1E88D0: the player-linked collider, the arc (a screen element of 57 points on
// a half circle, with its outline and ticks) and the grey colour its static initialiser builds.
// Its name is ours, after the arc, which holds most of its code.
#include "common.h"
#include "world.h"
#include "game_clock.h"
#include "switched_collider.h"
#include "asm_func.h"
#include "fpu.h"
#include "list_iter.h"
#include "packet_writer.h"
#include "screen_element.h"
#include "message_body.h"
#include "shapes.h"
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
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/binocucom.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/sound_system.h"
#include "gs_registers.h"
#include "agent_state.h"

// A screen element position as the GIF's 12.4 fixed-point coordinates: the drawing area starts
// at 1728 by 1936, and y is scaled by 1/2.2 to the screen's lines.
#define GIF_SCREEN_X(x) ((s32)(((x) + 1728.0f) * 16.0f))
#define GIF_SCREEN_Y(y) ((s32)(((y) * 0.45454547f + 1936.0f) * 16.0f))

// The arc: 57 points down a half circle of radius 62.7.
#define ARC_POINT_COUNT 57
#define ARC_RADIUS 62.7f

// The objects the player-linked collider looks for; an object's class id is also its search id.
enum ObjectClassId {
    OBJECT_CLASS_PLAYER = 0x07,
    OBJECT_CLASS_AGENT = 0x08,      // the guards
    OBJECT_CLASS_AGENT_0E = 0x0E,   // a kind of agent the sight shows red too [inference: unnamed]
};

// The player-linked collider's links: its agent's charm anchor and the three charm displays after it.
#define PLAYER_LINKED_CHARM_ANCHOR_ID 0x160
#define PLAYER_LINKED_FIRST_CHARM_DISPLAY_ID 0x161
#define PLAYER_LINKED_CHARM_DISPLAY_COUNT 3
#define PLAYER_LINKED_ID_LIMIT 0x11 // the linked ids it keeps (its table is 0x40 bytes)

// The keys of the player-linked collider's state walker and the messages it reacts to.
enum PlayerLinkedKey {
    PLAYER_LINKED_KEY_OFF = 0x358,          // switched off
    PLAYER_LINKED_KEY_AIMING = 0x359,       // switched on, the sight up
    PLAYER_LINKED_KEY_FIRE = 0x35A,         // the pool's chosen object is launched
    PLAYER_LINKED_MESSAGE_LAUNCH = 0x35B,   // from the walker's animation: launch now
    PLAYER_LINKED_MESSAGE_ARM = 0x15E,      // from the agent's animation: pressArmed set
    PLAYER_LINKED_MESSAGE_DISARM = 0x15F,   // from the agent's animation: pressArmed cleared
};
#define PLAYER_LINKED_NOTIFY_MARKER 0x13    // the notification of an animation marker (ANIM_EVENT_MARKER)
#define PLAYER_LINKED_FIRE_BUTTONS (PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)

// BinocucomScreen::reticlePalette: the sight's colours by what it aims at.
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

// A view of the vertices that starts one vertex before the first (0x254): through it, the fields
// of the vertex i are at 0x2C more (x at 0x2C, y at 0x34, the colours at 0x3C and 0x40, the
// brightness at 0x44 and 0x48, the rates from 0x4C), and the previous vertex's next place is at
// 0x04 and 0x0C.
struct ArcPointStep {
    u8 pad0[4];
    f32 previousNextX;
    u8 pad1[4];
    f32 previousNextY;
    u8 pad2[0x2C - 0x10];
    f32 x;
    u8 pad3[4];
    f32 y;
    u8 pad4[4];
    u32 colorA;
    u32 colorB;
    f32 level;
    f32 target;
    f32 rateA;
    f32 rateB;
    f32 rateC;
};

// What an arc holds (HeldItemSparkle::current): the camera zoom it is seen at, where on the screen it
// stands (a depth and the fractions of the arc's box), its offset from the point found, and its
// point in the special object's frame.
struct ArcHeld : PlacedObject {
    u8 pad2D0[0x2D4 - 0x2D0];
    f32 zoom;               // 0x2D4
    f32 depth;              // 0x2D8
    f32 u;                  // 0x2DC
    f32 v;                  // 0x2E0
    u8 pad2E4[0x2F0 - 0x2E4];
    Vec4 offset;           // 0x2F0: in the camera's frame
    Vec4 point;            // 0x300: in the special object's frame
};

// A placement handed to slot 36: a matrix with its translation and a scale.
struct ArcPlacement {
    Vec4 rows[4];
    f32 scaleX;
    f32 scaleY;
};

// The deferred request QueueArcDraw queues: the arc at 0x60.
struct ArcDrawRequest {
    u8 pad00[0x60];
    HeldItemSparkle* arc;         // 0x60
};

// The request queued for each of the arc's draws: the function, its count and the arc.
struct ArcQueueRequest {
    void (*fn)(ArcDrawRequest* request); // 0x00
    s32 f04;                // 0x04
    s32 count;              // 0x08
    u8 pad0C[0x60 - 0x0C];
    HeldItemSparkle* arc;         // 0x60
    u8 pad64[0x80 - 0x64];
};

extern u8 g_arcGreyColor[8];
extern f32 g_arcSpriteRange[2];
extern Rgba4 g_binocucomBlue;
extern Rgba4 g_binocucomDarkBlue;
extern u8 g_coneVolumeColor[];
extern f32 g_coneVolumeFirstAngle;
extern f32 g_coneVolumeSecondLevel;
extern f32 g_coneVolumeSecondAngle;
extern f32 g_coneVolumeThirdLevel;
extern f32 g_coneVolumeThirdAngle;

void ChoosePlayerLinkedColliderTarget(PlayerLinkedCollider* self);
void AdvancePlayerLinkedColliderWalker(PlayerLinkedCollider* self);
void WriteArcOutlineVertices(HeldItemSparkle* self, PacketWriter* buf, s32 a);
void WriteArcPointVertices(HeldItemSparkle* self, PacketWriter* buf);
void WriteArcTickVertices(HeldItemSparkle* self, PacketWriter* buf);
void DrawArcOutlinePacket(ArcDrawRequest* request);
void DrawArcTickPacket(ArcDrawRequest* request);
void SetArcSpecialObject(HeldItemSparkle* self, void* special);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Class slot Init of the player-linked collider (a turret the player aims through the Binocucom
// sight [inference]): the switched collider's defaults, camera mode 1, the tables of linked objects
// and their ids, and how far the camera may turn from the collider's own heading (yaw +-1.5,
// pitch +-0.7).
void InitPlayerLinkedCollider(PlayerLinkedCollider* self)
{
    InitSwitchedCollider(self);
    self->cameraMode = 1;
    self->linkedObjects = AllocateFrontMemory(0x40);
    self->linkedIds = AllocateFrontMemory(0x40);
    self->yawMin = -1.5f;
    self->yawMax = 1.5f;
    self->pitchMin = -0.7f;
    self->pitchMax = 0.7f;
}

// Appends an object id (from the level's set-up) to the collider's linked ids, up to
// PLAYER_LINKED_ID_LIMIT of them; StartPlayerLinkedCollider resolves them.
void AddPlayerLinkedColliderId(PlayerLinkedCollider* self, void* id)
{
    s32 count = self->linkedCount;
    if (count < PLAYER_LINKED_ID_LIMIT) {
        ((void**)self->linkedIds)[count] = id;
        self->linkedCount = count + 1;
    }
}

// Class slot Start: starts the placed object, resolves its links, creates its state walker, then
// finds the agent it belongs to (with that agent's charm anchor and charm displays) or else serves
// the player, resolves its linked ids to objects and takes its base heading from its rotation.
void StartPlayerLinkedCollider(PlayerLinkedCollider* self)
{
    void* linked;
    s32 i;
    s32 resolved;
    void* agent;

    StartPlacedObject(self);
    ResolveObjectLinks(self, 3, g_playerLinkedColliderLinks);
    self->stateWalker = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 1);
    // The agent it belongs to (the nearest object of id 7), with its charm anchor and three charm
    // displays; without one it serves the player
    agent = FindFirstObjectByIdMode4(g_currentWorld, OBJECT_CLASS_PLAYER, self);
    if (agent != 0) {
        self->target = agent;
        self->agent = agent;
        ((SeekingAgent*)agent)->partner = self;
        self->data.pickupReachObject = (PlacedObject*)agent;
        self->data.charmAnchor = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP, PLAYER_LINKED_CHARM_ANCHOR_ID, agent);
        for (i = 0; i < PLAYER_LINKED_CHARM_DISPLAY_COUNT; i++) {
            self->data.charmDisplays[i] = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP, i + PLAYER_LINKED_FIRST_CHARM_DISPLAY_ID, agent);
        }
        self->data.pickupReachRadius = 300.0f;
        ((SeekingAgent*)agent)->desc->addListener((SeekingAgent*)agent, self);
    } else {
        self->target = g_player;
    }

    // The linked ids, resolved to their objects (an id that finds nothing is tried again, without
    // end, as retail does)
    resolved = 0;
    while (resolved < self->linkedCount) {
        linked = FindFirstObjectByIdMode4(self->world, ((s32*)self->linkedIds)[resolved], self);
        if (linked != 0) {
            ((void**)self->linkedObjects)[resolved] = linked;
            resolved++;
        }
    }
    self->linkedCount = resolved;
    VectorToAngles((Vec3*)&self->worldRot, &self->baseYaw, &self->basePitch);
}

// Class slot Update: updates the switched collider; while the object it stands for is hurt, every
// other guard of the world (up to 8) that is not defeated taunts, and the pickup reach is off;
// otherwise the reach is on.
void UpdatePlayerLinkedCollider(PlayerLinkedCollider* self, f32 dt)
{
    void* guards[8];
    s32 found;
    s32 i;

    UpdateSwitchedCollider(self, dt);
    SwitchedCollider* target = (SwitchedCollider*)self->target;
    if (target != 0) {
        if (target->desc05()->getHitPhase(target)) {
            found = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, OBJECT_CLASS_AGENT, 0, 8, guards);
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

// Class slot Control, while the player is linked to it: aims at what the sight points to, fires on
// cross or square, then lets an attached player run its own control with an empty pad.
void ControlPlayerLinkedCollider(PlayerLinkedCollider* self, void* pad, f32 dt)
{
    u8 emptyPad[0xC4];
    Player* player;

    ChoosePlayerLinkedColliderTarget(self);
    if (((PadRecord*)pad)->flags & PLAYER_LINKED_FIRE_BUTTONS) {
        ClearPadPressedBits((PadRecord*)pad, PLAYER_LINKED_FIRE_BUTTONS);
        AdvancePlayerLinkedColliderWalker(self);
    }
    player = g_player;
    if (player != 0) {
        if (player->entryQueue != 0) {
            if (IsObjectAttached(player)) {
                FillMemory(emptyPad, 0, 0xC4);
                player = g_player;
                if (player->desc05()->control != 0) {
                    player->desc05()->control(player, dt, (PadRecord*)emptyPad);
                }
            }
        }
    }
}

// Called when the collider is switched on (on non-zero) or off. On: pushes the Binocucom screen in
// its turret sight and the camera's target controller (anchored on cameraAnchor, taking the
// collider's rotation when useOwnRotation is set) and walks to PLAYER_LINKED_KEY_AIMING. Off: the
// reverse, walking to PLAYER_LINKED_KEY_OFF.
void HandlePlayerLinkedColliderActivation(PlayerLinkedCollider* self, u8* on)
{
    HandleSwitchedColliderActivation(self, on);
    if (on != 0) {
        g_camera->targetController.zoomDivisor = 100.0f;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_TURRET_SIGHT);
        g_camera->targetController.anchorObject = (void*)self->cameraAnchor;
        if (self->useOwnRotation != 0) {
            *(Quad16*)g_camera->rotation = *(Quad16*)&self->worldRot.r[0];
            *(Quad16*)g_camera->rotationRow1 = *(Quad16*)&self->worldRot.r[1];
            *(Quad16*)g_camera->rotationRow2 = *(Quad16*)&self->worldRot.r[2];
        }
        PushCameraController(g_camera, 6, &g_camera->targetController, self, 0);
        PushStackValue(&g_camera->targetController, self->cameraMode);
        SetStateWalkerTarget(self->stateWalker, PLAYER_LINKED_KEY_AIMING);
    } else {
        g_camera->targetController.zoomDivisor = 10.0f;
        PopStackElement(&g_elementStack);
        RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, self, 0);
        PopStackValue(&g_camera->targetController);
        SetStateWalkerTarget(self->stateWalker, PLAYER_LINKED_KEY_OFF);
    }
}

// The filter of the colliders the sight's ray may hit (ChoosePlayerLinkedColliderTarget): not one
// with flag bit 43, not the collider's own parts, not an object already in its pool, and not one
// that may not touch the pool's chosen object (testMayContact, either way round).
s32 IsPlayerLinkedColliderCandidate(PlayerLinkedCollider* self, Collider* node)
{
    Collider* nodeRoot;
    Collider* chosen;

    if (node->colliderFlags & (1ULL << 43)) {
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
    if (nodeRoot->desc03()->testMayContact(nodeRoot, chosen) != 0 || chosen->desc03()->testMayContact(chosen, nodeRoot) != 0) {
        return 0;
    }
    return 1;
}

// Each control step while an object of the pool is chosen: casts the ray through the sight's
// crosshair, aims the pool at the first collider it hits (or at the ray's far end), colours the
// crosshair by what it hits and turns the pool's launcher toward the aim point.
void ChoosePlayerLinkedColliderTarget(PlayerLinkedCollider* self)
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

        // The ray through the crosshair, from depth 10 to 80000: the centre in -1..1 screen units
        // (2/640 across, 2/492.8 down)
        GetBinocucomReticleCenter(&g_binocucomScreen, &centerX, &centerY);
        Vu0::Set(nearScreen, Vu0::FromFloats(centerX * 0.003125f - 1.0f, 1.0f - centerY * 0.0040584416f, 10.0f));
        Vu0::Set(farScreen, Vu0::FromFloats(centerX * 0.003125f - 1.0f, 1.0f - centerY * 0.0040584416f, 80000.0f));
        UnprojectCameraPoint(g_camera, (f32*)&nearScreen, &rayStart);
        UnprojectCameraPoint(g_camera, (f32*)&farScreen, &rayEnd);
        Vec4 aimPoint;
        SpanHit hit;
        // The nearest collider along it is the aim; the crosshair turns red on the player or an
        // agent of class 0x0E, yellow on a guard or one of the linked objects (or their parts)
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, 0, &rayStart, &rayEnd, (s32 (*)(void*, Collider*))IsPlayerLinkedColliderCandidate, self, &colliderCount, &colliders);
        Collider* found = FindNearestSpanObject(0, &rayStart, &rayEnd, colliderCount, colliders, (ColliderSpan*)&hit);
        if (found != 0 && found->id != 1) {
            target->frameObject = found;
            TransformPointBetweenFrames(0, found, &hit.point, &pool->target.point);
            aimPoint = hit.point;
            if (IsObjectOfKind(found->root, OBJECT_CLASS_AGENT_0E) != 0 || IsObjectOfKind(found->root, OBJECT_CLASS_PLAYER) != 0) {
                g_binocucomScreen.reticlePalette = RETICLE_PALETTE_RED;
            } else if (IsObjectOfKind(found->root, OBJECT_CLASS_AGENT) != 0) {
                g_binocucomScreen.reticlePalette = RETICLE_PALETTE_YELLOW;
            } else {
                // Climb from the hit part toward the root until one of the linked objects
                u8* part = (u8*)found;
                while (part != 0) {
                    s32 i;
                    for (i = 0; i < self->linkedCount; i++) {
                        if (((u8**)self->linkedObjects)[i] == part) {
                            break;
                        }
                    }
                    if (i < self->linkedCount) {
                        break;
                    }
                    part = (u8*)((BaseObject*)part)->parent;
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

// On the fire buttons: once the walker has settled on PLAYER_LINKED_KEY_AIMING and the pool has an
// object chosen, walks on to PLAYER_LINKED_KEY_FIRE.
void AdvancePlayerLinkedColliderWalker(PlayerLinkedCollider* self)
{
    s32 currentKey;
    s32 targetKey;
    GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
    GetStateWalkerTargetKey(self->stateWalker, &targetKey);
    if (currentKey == PLAYER_LINKED_KEY_AIMING && targetKey == currentKey) {
        if (HasObjectPoolChoice(self->pool) != 0) {
            SetStateWalkerTarget(self->stateWalker, PLAYER_LINKED_KEY_FIRE);
        }
    }
}

// Class slot HandleNotification: passes it to the switched collider and, for an animation marker,
// launches the pool's chosen object on the walker animation's LAUNCH marker, or sets and clears
// pressArmed on the agent animation's ARM and DISARM markers.
void HandlePlayerLinkedColliderNotification(PlayerLinkedCollider* self, s32 kind, MessageBody* message)
{
    HandleSwitchedColliderNotification(self, kind, message);
    if (kind == PLAYER_LINKED_NOTIFY_MARKER) {
        StateWalker* walker = self->stateWalker;
        s32 source = message->sourceId;
        if (source == (s32)walker->player) {
            if (message->code == PLAYER_LINKED_MESSAGE_LAUNCH) {
                LaunchChosenPoolObject(self->pool, 1);
            }
        } else if (((Agent*)self->agent) != 0 && source == (s32)((Agent*)self->agent)->statePlayer) {
            s32 code = message->code;
            switch (code) {
            case PLAYER_LINKED_MESSAGE_ARM:
                self->pressArmed = 1;
                break;
            case PLAYER_LINKED_MESSAGE_DISARM:
                self->pressArmed = 0;
                break;
            }
        }
    }
}

// Class slot TestMayContact: the ordinary collider test, and also any object of its pool (what it
// launches).
s32 TestPlayerLinkedColliderMayContact(PlayerLinkedCollider* self, void* other)
{
    if (TestCollidersMayContact(self, (Collider*)other)) {
        return 1;
    }
    if (self->pool != 0) {
        s32 inPool = IsObjectInPool(self->pool, (BaseObject*)other);
        if (inPool != 0) {
            return 1;
        }
    }
    return 0;
}

// Class slot StartEffect: through its agent's startEffect when it has an agent, else as a
// switched collider's.
void StartPlayerLinkedColliderEffect(PlayerLinkedCollider* self, s32 mode, PlacedObject* other)
{
    if (self->agent != 0) {
        ((SwitchedCollider*)self->agent)->desc05()->startEffect((SwitchedCollider*)self->agent, mode, other);
    } else {
        StartSwitchedColliderEffect(self, mode, other);
    }
}

// Class slot GetInteractFlags: none; this collider never interacts.
void GetPlayerLinkedColliderInteractFlags(PlayerLinkedCollider* self, void* other, ZeroPair* out)
{
    out->lo = 0;
    out->hi = 0;
}

// Class slot GetTarget: the object it stands for, or the collider itself when it has none.
void* GetPlayerLinkedColliderTarget(PlayerLinkedCollider* self) { return self->target ? self->target : self; }

// Class slot Init of the two arcs of the Binocucom's sight (left SCREEN_ELEMENT_LEFT_ARC, right
// SCREEN_ELEMENT_RIGHT_ARC, mirror images): a 160 by 125.4 (twice the radius) box, the edge the arc
// stands against and its centre, the 57 points down the half circle and the rates of their flicker.
void InitArcPoints(HeldItemSparkle* self, s32 kind)
{
    self->w = 160.0f;
    self->h = 125.4f;
    self->lineLen = self->lineLen2 = 3.3000002f;
    InitScreenElement(self, kind);
    // Which way the half circle bulges: the left arc stands against its box's left edge with its
    // centre one radius in from the right, the right arc the other way round
    f32 sign;
    if (kind == SCREEN_ELEMENT_LEFT_ARC) {
        self->edgeTo = 0.0f;
        self->edgeFrom = self->w - ARC_RADIUS;
        sign = 1.0f;
    } else {
        self->edgeTo = self->w;
        self->edgeFrom = ARC_RADIUS;
        sign = -1.0f;
    }
    // The 57 points down the unit half circle (y from -1 to 1), alternately dark and grey at
    // alpha 0x30, each with random flicker rates (livelier for the left arc); each point is also
    // the previous one's next
    f32 step = 1.0f / ARC_POINT_COUNT;
    s32 i = 0;
    u32 dim = 0x30000000;
    s32 special = SCREEN_ELEMENT_LEFT_ARC;
    ArcPointStep* view;
    for (view = (ArcPointStep*)(self->pts - 1); i < ARC_POINT_COUNT; i++) {
        f32 t = (f32)i * step;
        f32 y = t + t - 1.0f;
        view->y = y;
        view->x = sign * Fpu::Sqrt(1.0f - y * y);
        view->colorA = view->colorB = (i & 1) ? dim : 0x30808080;
        view->level = view->target = 0.0f;
        if (self->index == special) {
            view->rateA = RandomFloatInRange(0.6f, 0.8f);
            view->rateB = RandomFloatInRange(0.4f, 0.6f);
            view->rateC = RandomFloatInRange(0.05f, 0.2f);
        } else {
            view->rateA = RandomFloatInRange(0.3f, 0.4f);
            view->rateB = RandomFloatInRange(0.2f, 0.3f);
            view->rateC = RandomFloatInRange(0.1f, 0.4f);
        }
        if (i != 0) {
            view->previousNextY = view->y;
            view->previousNextX = view->x;
        }
        // address arithmetic: one SparklePoint on; walking a SparklePoint* `previous` (with
        // previous + 1 or previous[1] for the point) gives other code
        view = (ArcPointStep*)((u8*)view + sizeof(SparklePoint));
    }
    // The last point leads to the bottom of the circle
    self->pts[ARC_POINT_COUNT - 1].nextY = 1.0f;
    self->pts[ARC_POINT_COUNT - 1].nextX = 0.0f;
    // The rates of the pulse that runs along the arc
    if (self->index == SCREEN_ELEMENT_LEFT_ARC) {
        self->pulseA = RandomFloatInRange(1.0f, 1.4f);
        self->pulseB = RandomFloatInRange(0.6f, 0.8f);
        self->pulseC = RandomFloatInRange(0.1f, 0.2f);
    } else {
        self->pulseA = RandomFloatInRange(0.5f, 0.7f);
        self->pulseB = RandomFloatInRange(0.2f, 0.3f);
        self->pulseC = RandomFloatInRange(0.3f, 0.5f);
    }
}

// Class slot SetupText of the arcs: makes the arc's sprite, a cone volume (class 0x51) in mode 1
// with the shared cone volume colour, angles and levels and the arcs' range, kept out of the world
// until the arc shows it.
void CreateArcSprite(HeldItemSparkle* self)
{
    SetupScreenElementText(self);
    self->sprite = CreateTypedRecord(0x51, g_currentWorld, 0, 0x201, -1);
    SetConeVolumeMode((ConeVolume*)self->sprite, 1);
    SetConeVolumeColor((ConeVolume*)self->sprite, (Quad16*)g_coneVolumeColor);
    SetConeVolumeFirstAngle((ConeVolume*)self->sprite, g_coneVolumeFirstAngle);
    SetConeVolumeSecondLevel((ConeVolume*)self->sprite, g_coneVolumeSecondLevel);
    SetConeVolumeSecondAngle((ConeVolume*)self->sprite, g_coneVolumeSecondAngle);
    SetConeVolumeThirdLevel((ConeVolume*)self->sprite, g_coneVolumeThirdLevel);
    SetConeVolumeThirdAngle((ConeVolume*)self->sprite, g_coneVolumeThirdAngle);
    SetConeVolumeRange((ConeVolume*)self->sprite, (U64P*)g_arcSpriteRange);
    SetConeVolumeValue((ConeVolume*)self->sprite, 1);
    ((BaseObject*)self->sprite)->desc->removeFromParent((BaseObject*)self->sprite);
}

// The first and one-past-last of the arc's points that are shown: the middle `size` (0 to 1) of
// them.
void GetArcVisibleRange(HeldItemSparkle* self, s32* first, s32* last)
{
    s32 shown = (s32)(self->size * ARC_POINT_COUNT);
    s32 start = (ARC_POINT_COUNT - shown) / 2;
    *first = start;
    *last = start + shown;
}

// Writes the vertices of the arc's backing at depth `depth` (DrawArcOutlinePacket): while the
// Binocucom shows a cutscene caption, the element's whole box; otherwise a strip between the arc's
// edge and the shown part of its half circle, one row per point.
void WriteArcOutlineVertices(HeldItemSparkle* self, PacketWriter* packet, s32 depth)
{
    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        f32 top = self->shownY;
        f32 left = self->shownX;
        s32 gsLeft = GIF_SCREEN_X(left);
        s32 gsTop = GIF_SCREEN_Y(top);
        AddGifXyzfNoDrawEntry(packet, gsLeft, gsTop, depth, 0);
        AddGifXyzfNoDrawEntry(packet, gsLeft, GIF_SCREEN_Y(top + self->h), depth, 0);
        AddGifXyzfEntry(packet, GIF_SCREEN_X(left + self->w), gsTop, depth, 0);
        AddGifXyzfEntry(packet, GIF_SCREEN_X(left + self->w), GIF_SCREEN_Y(top + self->h), depth, 0);
    } else {
        s32 range[2];
        GetArcVisibleRange(self, &range[0], &range[1]);
        if (range[0] != range[1]) {
            f32 centerY = self->y + ARC_RADIUS;
            f32 edgeX = self->x + self->edgeTo;
            f32 centerX = self->x + self->edgeFrom;
            s32 gsEdgeX, gsY, i;
            f32 pointX;
            // The first row: the edge and the first shown point
            gsY = GIF_SCREEN_Y(centerY + self->pts[range[0]].y * ARC_RADIUS);
            gsEdgeX = GIF_SCREEN_X(edgeX);
            pointX = centerX + self->pts[range[0]].x * ARC_RADIUS;
            AddGifXyzfNoDrawEntry(packet, gsEdgeX, gsY, depth, 0);
            AddGifXyzfNoDrawEntry(packet, GIF_SCREEN_X(pointX), gsY, depth, 0);
            // Then a row for each shown point's next one
            for (i = range[0]; i < range[1]; i++) {
                SparklePoint* point = &self->pts[i];
                pointX = centerX + point->nextX * ARC_RADIUS;
                // the edge converted again for each row: reusing gsEdgeX changes retail's code
                s32 rowEdgeX = GIF_SCREEN_X(edgeX);
                gsY = GIF_SCREEN_Y(centerY + point->nextY * ARC_RADIUS);
                AddGifXyzfEntry(packet, rowEdgeX, gsY, depth, 0);
                AddGifXyzfEntry(packet, GIF_SCREEN_X(pointX), gsY, depth, 0);
            }
        }
    }
}

// One channel of a colour taken `amount` (0 to 1) of the way from `from` to `to`, rounding toward
// `to` (the 0.999).
struct ColorLerp {
    static u8 Of(s32 from, s32 to, f32 amount)
    {
        if (from == to) return to;
        if (from < to) return from + (s32)(amount * ((f32)to + 0.999f - (f32)from));
        return to + (s32)((1.0f - amount) * ((f32)from + 0.999f - (f32)to));
    }
};

// Writes the arc's points (DrawArcTickPacket): a quad from the arc's edge to each shown point,
// its colour taken from the point's own toward grey by its level, then sparkle dots scattered at
// random over each point's span, more the brighter the point.
void WriteArcPointVertices(HeldItemSparkle* self, PacketWriter* buf)
{
    s32 first, last;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    f32 centerX = self->x + self->edgeFrom;
    f32 centerY = self->y + ARC_RADIUS;
    f32 edgeX = self->x + self->edgeTo;
    // A blended strip quad from the edge to each point: its colour, then four corners
    BeginGifTag(buf, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    for (s32 i = first; i < last; i++) {
        SparklePoint* point = &self->pts[i];
        f32 pointX = centerX + point->x * ARC_RADIUS;
        f32 nextX = centerX + point->nextX * ARC_RADIUS;
        f32 pointY = centerY + point->y * ARC_RADIUS;
        f32 nextY = centerY + point->nextY * ARC_RADIUS;
        Rgba4 color;
        {
            Rgba4 from = *(Rgba4*)&point->colorB;
            Rgba4 to = *(Rgba4*)g_arcGreyColor;
            f32 amount = point->level;
            Rgba4 mixed;
            mixed.r = ColorLerp::Of(from.r, to.r, amount);
            mixed.g = ColorLerp::Of(from.g, to.g, amount);
            mixed.b = ColorLerp::Of(from.b, to.b, amount);
            mixed.a = ColorLerp::Of(from.a, to.a, amount);
            color = mixed;
        }
        AddGifRgbaEntry(buf, *(u32*)&color);
        s32 gsEdgeX = GIF_SCREEN_X(edgeX);
        s32 gsPointY = GIF_SCREEN_Y(pointY);
        AddGifXyzfEntry(buf, gsEdgeX, gsPointY, 0, 0);
        AddGifXyzfEntry(buf, GIF_SCREEN_X(pointX), gsPointY, 0, 0);
        s32 gsNextY = GIF_SCREEN_Y(nextY);
        AddGifXyzfEntry(buf, gsEdgeX, gsNextY, 0, 0);
        AddGifXyzfEntry(buf, GIF_SCREEN_X(nextX), gsNextY, 0, 0);
    }
    // Then the sparkles: black at alpha 0x80, as points (primitive 0)
    BeginGifTag(buf, 0, 1, GIF_REG_RGBAQ);
    AddGifRgbaEntry(buf, 0x80000000);
    BeginGifTag(buf, 0, 1, GIF_REG_XYZF2);
    for (s32 i = first; i < last; i++) {
        SparklePoint* point = &self->pts[i];
        s32 sparkles = (s32)(point->level * 3.999f) + 2;
        if (sparkles != 0) {
            // Each over the box between the edge, the point and its next one
            f32 pointX = centerX + point->x * ARC_RADIUS;
            f32 nextX = centerX + point->nextX * ARC_RADIUS;
            // GNU minimum and maximum: the ternaries alone, or in another order, change retail's code
            f32 left = nextX <? (edgeX < pointX ? edgeX : pointX);
            f32 right = nextX >? (pointX < edgeX ? edgeX : pointX);
            f32 pointY = centerY + point->y * ARC_RADIUS;
            f32 nextY = centerY + point->nextY * ARC_RADIUS;
            for (s32 j = 0; j < sparkles; j++) {
                f32 x = RandomFloatInRange(left, right);
                f32 y = RandomFloatInRange(pointY, nextY);
                AddGifXyzfEntry(buf, GIF_SCREEN_X(x), GIF_SCREEN_Y(y), 0, 0);
            }
        }
    }
}

struct FadeClamp {
    static f32 Of(f32 x, f32 lo, f32 hi)
    {
        if (x < lo) return lo;
        if (hi < x) return hi;
        return x;
    }
};

// HeldItemSparkle::fade and HeldItemSparkle::phase.
enum ArcFade { ARC_FADE_IN = 0, ARC_FADE_OUT = 1 };
enum ArcPhase { ARC_PHASE_GROWING = 0, ARC_PHASE_FULL = 1, ARC_PHASE_SHRINKING = 2, ARC_PHASE_GONE = 3 };

// The arc grows and shrinks in 0.2 s; the tick colour fades in the same time.
#define ARC_GROW_RATE 5.0f
#define ARC_SOUND_GROW 0x8C
#define ARC_SOUND_SHRINK 0x8D

// The flag (bit 32 of PlacedObject::flags) an arc sets on the object it holds and on its special
// object, and clears when it lets them go [inference: drawn by the arc, not by the world].
#define ARC_HELD_OBJECT_FLAG (1ULL << 32)

// The GS settings of the arc's packets. Each test passes every pixel (the depth test always, the
// alpha test never with what it writes picked by the fail mode).
#define ARC_TEST_DRAW_ALL GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
#define ARC_TEST_COLOR_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define ARC_TEST_DEPTH_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
// Depth only, and only where the destination's alpha bit is set
#define ARC_TEST_DEPTH_ONLY_MARKED GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 1, 1, 1, GS_ZTEST_ALWAYS)
// (0 - 0) * Ad + Cd: the colour stays, only the source's alpha is written
#define ARC_ALPHA_KEEP_COLOR GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_DEST, GS_BLEND_DEST)
#define ARC_SCISSOR_FULL_SCREEN GS_SCISSOR(0, 639, 0, 223)
enum { ARC_DEPTH_NEAREST = 0x0FFFFFF0 };
// The screen, in the units of a screen element
#define ARC_SCREEN_WIDTH 640.0f
#define ARC_SCREEN_HEIGHT 492.80002f
// From element units to pixels: x is already in pixels, y has 224 lines for 492.8 units
#define ARC_PIXEL_X_SCALE 0.003125f         // 2 / 640, to the -1..1 of the projection
#define ARC_PIXEL_Y_SCALE 0.00405844161f    // 2 / 492.8
#define ARC_LINES_PER_UNIT 0.45454547f

// Writes the arc's ticks: one blended strip, its colour g_binocucomBlue toward
// g_binocucomDarkBlue by the fade (in 0.2 s since fadeSince), from a flat cap at the edge by the
// first visible point, a tick pointing out from each visible point, to a cap past the last.
void WriteArcTickVertices(HeldItemSparkle* self, PacketWriter* buf)
{
    Rgba4 tickColor;
    f32 amount;
    switch (self->fade) {
    case ARC_FADE_IN:
        amount = FadeClamp::Of((g_elapsedTime - self->fadeSince) * ARC_GROW_RATE, 0.0f, 1.0f);
        break;
    case ARC_FADE_OUT:
        amount = FadeClamp::Of(1.0f - (g_elapsedTime - self->fadeSince) * ARC_GROW_RATE, 0.0f, 1.0f);
        break;
    }
    BeginGifTag(buf, 0, 1, GIF_REG_RGBAQ);
    {
        Rgba4 from = g_binocucomBlue;
        Rgba4 to = g_binocucomDarkBlue;
        Rgba4 mixed;
        mixed.r = ColorLerp::Of(from.r, to.r, amount);
        mixed.g = ColorLerp::Of(from.g, to.g, amount);
        mixed.b = ColorLerp::Of(from.b, to.b, amount);
        mixed.a = ColorLerp::Of(from.a, to.a, amount);
        tickColor = mixed;
    }
    AddGifRgbaEntry(buf, *(u32*)&tickColor);
    BeginGifTag(buf, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 1, GIF_REG_XYZF2);
    f32 centerX = self->x + self->edgeFrom;
    f32 centerY = self->y + ARC_RADIUS;
    f32 edgeX = self->x + self->edgeTo;
    s32 first, last;
    GetArcVisibleRange(self, &first, &last);
    // The first cap: from the edge to the first point, as tall as a tick
    SparklePoint* point = &self->pts[first];
    f32 tickLength = self->lineLen;
    f32 innerX = centerX + point->x * ARC_RADIUS;
    f32 outerX = centerX + (tickLength + ARC_RADIUS) * point->x;
    f32 innerY = centerY + point->y * ARC_RADIUS;
    f32 outerY = innerY - tickLength;
    AddGifXyzfEntry(buf, GIF_SCREEN_X(edgeX), GIF_SCREEN_Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, GIF_SCREEN_X(edgeX), GIF_SCREEN_Y(outerY), 0, 0);
    AddGifXyzfEntry(buf, GIF_SCREEN_X(innerX), GIF_SCREEN_Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, GIF_SCREEN_X(outerX), GIF_SCREEN_Y(outerY), 0, 0);
    // A tick from each point straight out from the centre
    for (s32 i = first; i < last; i++) {
        point = &self->pts[i];
        innerX = centerX + point->x * ARC_RADIUS;
        innerY = centerY + point->y * ARC_RADIUS;
        outerX = centerX + (self->lineLen + ARC_RADIUS) * point->x;
        outerY = centerY + (self->lineLen + ARC_RADIUS) * point->y;
        AddGifXyzfEntry(buf, GIF_SCREEN_X(innerX), GIF_SCREEN_Y(innerY), 0, 0);
        AddGifXyzfEntry(buf, GIF_SCREEN_X(outerX), GIF_SCREEN_Y(outerY), 0, 0);
    }
    // The last cap: from the place after the last point back to the edge
    innerX = centerX + point->nextX * ARC_RADIUS;
    innerY = centerY + point->nextY * ARC_RADIUS;
    outerY = innerY + self->lineLen;
    outerX = centerX + (self->lineLen + ARC_RADIUS) * point->nextX;
    AddGifXyzfEntry(buf, GIF_SCREEN_X(innerX), GIF_SCREEN_Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, GIF_SCREEN_X(outerX), GIF_SCREEN_Y(outerY), 0, 0);
    AddGifXyzfEntry(buf, GIF_SCREEN_X(edgeX), GIF_SCREEN_Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, GIF_SCREEN_X(edgeX), GIF_SCREEN_Y(outerY), 0, 0);
}

// The arc element's draw: when the menus allow it, sets the colour-only test and the usual blend,
// then writes the arc's points and ticks to the GS packet.
void DrawArc(HeldItemSparkle* self)
{
    PacketWriter* gs = &g_gsPacketWriter;
    if (IsArcDrawAllowed()) {
        BeginGifTag(gs, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(gs, GS_TEST_1, ARC_TEST_COLOR_ONLY);
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        WriteArcPointVertices(self, gs);
        WriteArcTickVertices(self, gs);
    }
}

// Sets the arc's fade direction and notes when it changed (WriteArcTickVertices fades from then).
void SetArcFade(HeldItemSparkle* self, s32 fade)
{
    if (fade != self->fade) {
        self->fade = fade;
        self->fadeSince = g_elapsedTime;
    }
}

// Takes hold of the arc's target: the object held so far goes back out of its parent's list
// (unless, in a cutscene caption, it is the special object), and the target goes into it, gets
// the arc as its tree records' value (not in a cutscene caption) and the arc's flag.
void ApplyArcTarget(HeldItemSparkle* self)
{
    PlacedObject* held = (PlacedObject*)self->current;
    if ((PlacedObject*)self->target == held) {
        return;
    }
    if (held != 0) {
        if (!(g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION && held == (PlacedObject*)self->special)) {
            held->desc->removeFromParent(held);
        }
    }
    self->current = self->target;
    if (self->current != 0) {
        ((PlacedObject*)self->current)->desc->addToParent((PlacedObject*)self->current);
        if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            SetObjectTreeRecordsValue((PlacedObject*)self->current, self);
        }
        ((PlacedObject*)self->current)->flags |= ARC_HELD_OBJECT_FLAG;
    }
}

// Changes the arc's phase and notes when. Growing plays its sound and flares every point (full
// level, easing toward a faint random target at fixed speeds); shrinking plays its sound; full
// sets the size to 1; gone sets it to 0 and takes hold of the target.
void SetArcPhase(HeldItemSparkle* self, s32 phase)
{
    if (phase == self->phase) {
        return;
    }
    switch (phase) {
    case ARC_PHASE_GROWING: {
        StartSoundEffect(ARC_SOUND_GROW, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        for (s32 i = 0; i < ARC_POINT_COUNT; i++) {
            SparklePoint* point = &self->pts[i];
            point->level = 1.0f;
            point->target = RandomFloatInRange(0.0f, 0.05f);
            point->rateA = 1.0f;
            point->rateB = 0.6f;
            point->rateC = 0.2f;
        }
        break;
    }
    case ARC_PHASE_SHRINKING:
        StartSoundEffect(ARC_SOUND_SHRINK, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case ARC_PHASE_FULL:
        self->size = 1.0f;
        break;
    case ARC_PHASE_GONE:
        self->size = 0.0f;
        ApplyArcTarget(self);
        break;
    }
    self->phase = phase;
    self->phaseSince = g_gameClock.elapsed;
}

// Sets the arc's screen element mode. Coming out of hidden it takes its place and size: the whole
// screen in a cutscene caption, otherwise 160 by 125.4 raised by 20. Shown outside a cutscene
// caption it starts gone (the phase reset first so the change takes).
void SetArcMode(HeldItemSparkle* self, s32 mode)
{
    s32 oldMode = self->mode;
    SetScreenElementMode(self, mode);
    if (oldMode == mode) return;
    if (oldMode == SCREEN_ELEMENT_MODE_HIDDEN) {
        if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            self->place->dy = 0.0f;
            SetScreenElementSize(self, 640.0f, 360.0f);
        } else {
            self->place->dy = -20.0f;
            SetScreenElementSize(self, 160.0f, 125.4f);
        }
    }
    if (mode != SCREEN_ELEMENT_MODE_SHOWN) return;
    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) return;
    self->phase = -1;
    SetArcPhase(self, ARC_PHASE_GONE);
}

// Per-frame update of the arc: picks its mode and phase from the objects it has (a held one, a
// target) and the Binocucom screen, grows or shrinks it, and outside a cutscene caption runs a
// pulse along it that brightens the point it reaches while every point eases back toward a faint
// random level. The left arc's pulse and points are livelier.
void UpdateArc(HeldItemSparkle* self)
{
    UpdateScreenElementSlide(self);
    s32 mode = self->mode;
    s32 phase = self->phase;
    switch (mode)
    {
    // Hidden: shown at once with a held object, sliding in for a target while the Binocucom
    // screen shows
    case SCREEN_ELEMENT_MODE_HIDDEN:
        if (self->current != 0)
        {
            mode = SCREEN_ELEMENT_MODE_SHOWN;
        }
        else if (self->target != 0)
        {
            mode = g_binocucomScreen.mode != SCREEN_ELEMENT_MODE_HIDDEN;
        }
        break;
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        phase = ARC_PHASE_GONE;
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        switch (phase)
        {
        case ARC_PHASE_GROWING:
        {
            f32 size = self->size + g_gameClock.step * ARC_GROW_RATE;
            self->size = size;
            if (1.0f <= size)
            {
                self->size = 1.0f;
                phase = ARC_PHASE_FULL;
            }
            break;
        }
        case ARC_PHASE_SHRINKING:
        {
            f32 size = self->size - g_gameClock.step * ARC_GROW_RATE;
            self->size = size;
            if (size <= 0.0f)
            {
                self->size = 0.0f;
                phase = ARC_PHASE_GONE;
            }
            break;
        }
        // Gone: grows again for a new target, else slides out
        case ARC_PHASE_GONE:
            if (self->target != 0)
            {
                phase = ARC_PHASE_GROWING;
            }
            else
            {
                mode = SCREEN_ELEMENT_MODE_SLIDING_OUT;
            }
            break;
        }
        if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION)
        {
            // The pulse runs from 0 to its target; there it starts again at 1 with new speeds
            self->pulse = ApproachValueWithRamp(self->pulse, self->pulseTarget, g_gameClock.step, (RampProfile*)&self->pulseA, 0);
            if (AreFloatsNearlyEqual(self->pulse, self->pulseTarget, 1e-4f) != 0)
            {
                self->pulse = 1.0f;
                if (self->index == SCREEN_ELEMENT_LEFT_ARC)
                {
                    self->pulseA = RandomFloatInRange(1.0f, 1.4f);
                    self->pulseB = RandomFloatInRange(0.6f, 0.8f);
                    self->pulseC = RandomFloatInRange(0.1f, 0.2f);
                }
                else
                {
                    self->pulseA = RandomFloatInRange(0.5f, 0.7f);
                    self->pulseB = RandomFloatInRange(0.2f, 0.3f);
                    self->pulseC = RandomFloatInRange(0.3f, 0.5f);
                }
            }
            // Brighten the point under the pulse (twice as much on the left arc)
            // (just under the point count, so a pulse of 1 lands on the last point)
            s32 pulsePoint = (s32)(self->pulse * 56.999f);
            f32 boost = RandomFloatInRange(0.1f, 0.2f);
            if (self->index == SCREEN_ELEMENT_LEFT_ARC)
            {
                boost = boost + boost;
            }
            self->pts[pulsePoint].level = FadeClamp::Of(self->pts[pulsePoint].level + boost, 0.0f, 1.0f);
            // Each point eases toward its target; one that got there picks new speeds and a new
            // faint target
            for (s32 i = 0; i < ARC_POINT_COUNT; i++)
            {
                SparklePoint* point = &self->pts[i];
                if (AreFloatsNearlyEqual(point->level, point->target, 1e-4f) != 0)
                {
                    if (self->index == SCREEN_ELEMENT_LEFT_ARC)
                    {
                        point->rateA = RandomFloatInRange(0.6f, 0.8f);
                        point->rateB = RandomFloatInRange(0.4f, 0.6f);
                        point->rateC = RandomFloatInRange(0.05f, 0.2f);
                    }
                    else
                    {
                        point->rateA = RandomFloatInRange(0.3f, 0.4f);
                        point->rateB = RandomFloatInRange(0.2f, 0.3f);
                        point->rateC = RandomFloatInRange(0.1f, 0.4f);
                    }
                    point->target = RandomFloatInRange(0.0f, 0.05f);
                }
                else
                {
                    point->level = ApproachValueWithRamp(point->level, point->target, g_gameClock.step, (RampProfile*)&point->rateA, 0);
                }
            }
        }
        break;
    }
    self->vt->setMode(self, mode);
    SetArcPhase(self, phase);
}

// A request cleared. Through the inline the request's address is a constant at each use, formed
// again at each call (addiu a0,sp,N), as retail does; FillMemory(&request, ..) directly leaves it
// in a saved register across the calls (docs/TOOLCHAIN.md,
// "Frame addresses and a constant's copy in the arc's frame").
static inline void ClearArcQueueRequest(ArcQueueRequest* request)
{
    FillMemory(request, 0, sizeof(*request));
}

// Draws the object the arc holds, a 3D portrait in the arc's box: in a cutscene caption only for
// a full arc fading out, otherwise once the menus are closed, and never while no point shows. The
// object stands where the arc's box shows it (unprojected at its own depth and zoom), turned
// toward a point 20 up and 150 to the side of the camera (the left arc's on the other side,
// moved by its stick in a conversation), or in a cutscene caption placed in the special object's
// frame. Outside a cutscene caption the draw sits between the outline packet and the tick packet,
// and the camera's zoom is put back after.
void QueueArcDraw(HeldItemSparkle* self)
{
    Vec4 screen;
    Vec4 world;
    Vec4 aim;
    Vec4 dir;
    Mat3 basis;
    ArcPlacement place;
    s32 first;
    s32 last;
    f32 zoom;
    f32 zoomGoal;

    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        if (self->fade != ARC_FADE_OUT) {
            return;
        }
        if (self->phase != ARC_PHASE_FULL) {
            return;
        }
    } else if (!AreArcMenusClosed()) {
        return;
    }
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    // Draw the held object at its own zoom
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        zoom = g_camera->zoom;
        zoomGoal = g_camera->zoomGoal;
        SnapCameraZoom(g_camera, ((ArcHeld*)self->current)->zoom);
    }
    // The held object's place in the arc's box, unprojected at its depth
    {
        ArcHeld* held = (ArcHeld*)self->current;
        f32 screenX = ((1.0f - held->u) * self->x + held->u * (self->x + self->w)) * ARC_PIXEL_X_SCALE - 1.0f;
        f32 screenY = 1.0f - ((1.0f - held->v) * self->y + held->v * (self->y + self->h)) * ARC_PIXEL_Y_SCALE;
        Vu0::Q(screen) = Vu0::FromFloats(screenX, screenY, held->depth);
        UnprojectCameraPoint(g_camera, (f32*)&screen, &world);
    }
    // Turn it toward a point beside the camera (moved by the arc's stick in a conversation, by the
    // square of the stick for a fine touch near the centre), or place it in the special object's frame
    {
        f32 side = 150.0f;
        f32 height = 20.0f;
        switch (g_binocucomScreen.state) {
        case BINOCUCOM_STATE_CONVERSATION:
            if (self->index == SCREEN_ELEMENT_LEFT_ARC) {
                side = __builtin_fabsf(g_padRecord.stickX) * g_padRecord.stickX * 150.0f + side;
                height = __builtin_fabsf(g_padRecord.stickY) * g_padRecord.stickY * 150.0f + height;
            } else {
                side = __builtin_fabsf(g_padRecord.secondStickX) * g_padRecord.secondStickX * -150.0f + side;
                height = __builtin_fabsf(g_padRecord.secondStickY) * g_padRecord.secondStickY * 150.0f + height;
            }
            // fall through
        case BINOCUCOM_STATE_FRAMED_CAPTION: {
            Camera* camera;
            if (self->index == SCREEN_ELEMENT_LEFT_ARC) {
                side = -side;
            }
            camera = g_camera;
            Vu0::Q(aim) = Vu0::Add(Vu0::Vec::Of(camera->position).q, Vu0::MulX(Vu0::Q(camera->rotationRow2), Vu0::Scalar(height)));
            Vu0::Q(aim) = Vu0::Add(Vu0::Q(aim), Vu0::MulX(Vu0::Q(camera->rotationRow1), Vu0::Scalar(side)));
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(aim), Vu0::Q(world));
            BuildBasisFromXAndZHint(&dir, (const Vec4*)&camera->rotationRow2, &basis);
            BuildMatrixFromRotationAndTranslation(&world, &basis, (Mat4A*)&place);
            // Its sprite at the aim point plus the held object's offset turned into the camera's frame
            Vec4 pos;
            Vu0::Q(pos) = Vu0::Add(Vu0::Q(aim), Vu0::Rotate(*(Mat3*)&g_camera->rotation, Vu0::Q(((ArcHeld*)self->current)->offset)));
            ((PlacedObject*)self->sprite)->desc02()->setPosition((PlacedObject*)self->sprite, &pos);
            break;
        }
        case BINOCUCOM_STATE_CUTSCENE_CAPTION: {
            PlacedObject* special = (PlacedObject*)self->special;
            Vec4 pos;
            // No special object: nothing to place it by, so nothing is drawn. The goto joins the
            // zoom restore retail re-tests (a return here drops that test)
            if (special == 0) {
                goto done;
            }
            BuildMatrixFromRotationAndTranslation(&special->worldPos, &special->worldRot, (Mat4A*)&place);
            TransformPointBetweenFrames((PlacedObject*)self->special, 0, &((ArcHeld*)self->current)->point, &pos);
            ((PlacedObject*)self->sprite)->desc02()->setPosition((PlacedObject*)self->sprite, &pos);
            break;
        }
        }
    }
    // Queue the outline packet, draw the held object (its flag lifted for the draw), then queue
    // the tick packet
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        ArcQueueRequest request;
        ClearArcQueueRequest(&request);
        request.count = 2;
        request.fn = DrawArcOutlinePacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
    ((ArcHeld*)self->current)->flags &= ~ARC_HELD_OBJECT_FLAG;
    place.scaleX = place.scaleY = 1.0f;
    ((ArcHeld*)self->current)->desc02()->applyTransform((ArcHeld*)self->current, g_camera, &place);
    ((ArcHeld*)self->current)->flags |= ARC_HELD_OBJECT_FLAG;
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        ArcQueueRequest request;
        ClearArcQueueRequest(&request);
        request.count = 2;
        request.fn = DrawArcTickPacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
done:
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        SnapCameraZoom(g_camera, zoom);
        g_camera->zoomGoal = zoomGoal;
    }
}

// Draw callback of the arc's outline, queued before the held object: skips an empty visible
// range, sends the camera's matrices at the held object's zoom when the camera's differs, then
// over the element's box clipped to the screen sets the scissor, clears the depth to the nearest
// and the alpha to 0 while keeping the colour, and writes the outline's depth alone
// [inference: a mask the held object is drawn through].
void DrawArcOutlinePacket(ArcDrawRequest* request)
{
    PacketWriter buf;
    s32 first, last;
    HeldItemSparkle* self = request->arc;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        if (AreFloatsNearlyEqual(g_camera->zoom, ((ArcHeld*)self->current)->zoom, 1e-4f) == 0) {
            f32 zoom = g_camera->zoom;
            f32 zoomGoal = g_camera->zoomGoal;
            SnapCameraZoom(g_camera, ((ArcHeld*)self->current)->zoom);
            WriteCameraMatricesPacket(g_camera);
            SnapCameraZoom(g_camera, zoom);
            g_camera->zoomGoal = zoomGoal;
        }
    }
    PushBackMemoryMark();
    InitGifPacket(&buf);
    AllocateTempPacketBuffer(&buf, 0x100);
    f32 zero = 0.0f;
    f32 right = ARC_SCREEN_WIDTH;
    f32 bottom = ARC_SCREEN_HEIGHT;
    f32 left = zero >? self->x;
    f32 top = zero >? self->y;
    f32 boxRight = right <? self->x + self->w;
    f32 boxBottom = bottom <? self->y + self->h;
    // The scissor, in pixels and lines
    BeginGifTag(&buf, 0, 1, GIF_REG_AD);
    s32 pixelLeft = (s32)left;
    s32 pixelRight = (s32)boxRight - 1;
    top *= ARC_LINES_PER_UNIT;
    boxBottom *= ARC_LINES_PER_UNIT;
    s32 lineTop = (s32)top;
    s32 lineBottom = (s32)boxBottom - 1;
    AddGifRegisterWrite(&buf, GS_SCISSOR_1, GS_SCISSOR(pixelLeft, pixelRight, lineTop, lineBottom));
    // A sprite over the box: the nearest depth everywhere, alpha 0 with the colour kept
    BeginGifTag(&buf, GS_PRIM_SPRITE, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DRAW_ALL);
    AddGifRegisterWrite(&buf, GS_ALPHA_1, ARC_ALPHA_KEEP_COLOR);
    AddGifRgbaEntry(&buf, 0);
    AddGifXyzfEntry(&buf, GIF_SCREEN_X(left), (s32)((top + 1936.0f) * 16.0f), ARC_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&buf, GIF_SCREEN_X(boxRight), (s32)((boxBottom + 1936.0f) * 16.0f), ARC_DEPTH_NEAREST, 0);
    // The outline as a strip that writes depth only
    BeginGifTag(&buf, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY);
    BeginGifTag(&buf, GS_PRIM_TRIANGLE_STRIP, 1, GIF_REG_XYZF2);
    WriteArcOutlineVertices(self, &buf, 0);
    EndGifPacket(&buf);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifDirectFromWriter(&g_vifPacketWriter, &buf);
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}

// Draw callback queued after the held object: over the element's box clipped to the screen it
// draws three sprites that put back what the outline packet changed [inference]: depth 0, then the
// nearest depth where the alpha bit is set, then alpha 0x80 with the colour kept; then the scissor
// goes back to the whole screen. Nothing is drawn when no point shows.
void DrawArcTickPacket(ArcDrawRequest* request)
{
    PacketWriter buf;
    s32 first, last;
    HeldItemSparkle* self = request->arc;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    PushBackMemoryMark();
    InitGifPacket(&buf);
    AllocateTempPacketBuffer(&buf, 0x200);
    f32 zero = 0.0f;
    f32 right = ARC_SCREEN_WIDTH;
    f32 bottom = ARC_SCREEN_HEIGHT;
    f32 left = zero >? self->x;
    f32 top = zero >? self->y;
    f32 boxRight = right <? self->x + self->w;
    f32 boxBottom = bottom <? self->y + self->h;
    BeginGifTag(&buf, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY);
    s32 gsLeft = GIF_SCREEN_X(left);
    s32 gsTop = GIF_SCREEN_Y(top);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, 0, 0);
    s32 gsRight = GIF_SCREEN_X(boxRight);
    s32 gsBottom = GIF_SCREEN_Y(boxBottom);
    AddGifXyzfEntry(&buf, gsRight, gsBottom, 0, 0);
    BeginGifTag(&buf, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY_MARKED);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, ARC_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&buf, gsRight, gsBottom, ARC_DEPTH_NEAREST, 0);
    BeginGifTag(&buf, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_COLOR_ONLY);
    AddGifRegisterWrite(&buf, GS_ALPHA_1, ARC_ALPHA_KEEP_COLOR);
    AddGifRgbaEntry(&buf, 0x80000000);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, 0, 0);
    AddGifXyzfEntry(&buf, gsRight, gsBottom, 0, 0);
    BeginGifTag(&buf, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&buf, GS_SCISSOR_1, ARC_SCISSOR_FULL_SCREEN);
    EndGifPacket(&buf);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifDirectFromWriter(&g_vifPacketWriter, &buf);
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}

// Sets the object the arc points at (a first target clears the Binocucom screen's text). In a
// cutscene caption the arc takes hold of it at once: shown and full with a target, hidden and
// gone without one (its special object let go too), fading in either way. Otherwise a growing or
// full arc shrinks, and takes hold once gone (SetArcPhase).
void SetArcTarget(HeldItemSparkle* self, void* target)
{
    if (target == self->target) return;
    if (self->target == 0) {
        g_binocucomScreen.vt->setText(&g_binocucomScreen, 0);
    }
    self->target = target;
    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        ApplyArcTarget(self);
        if (self->target != 0) {
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_SHOWN);
            SetArcPhase(self, ARC_PHASE_FULL);
            SetArcFade(self, ARC_FADE_IN);
        } else {
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
            SetArcPhase(self, ARC_PHASE_GONE);
            SetArcFade(self, ARC_FADE_IN);
            SetArcSpecialObject(self, 0);
        }
    } else {
        s32 phase = self->phase;
        // Only a growing or full arc shrinks (one condition, or a ==/|| test, reorders the branches)
        if (phase >= ARC_PHASE_SHRINKING) return;
        if (phase < ARC_PHASE_GROWING) return;
        SetArcPhase(self, ARC_PHASE_SHRINKING);
    }
}

// Replaces the arc's special object (the one a cutscene caption places the held object by),
// moving the arc's flag from the old one to the new one.
void SetArcSpecialObject(HeldItemSparkle* self, void* special)
{
    PlacedObject* old = (PlacedObject*)self->special;
    if (old != 0) {
        old->flags &= ~ARC_HELD_OBJECT_FLAG;
    }
    self->special = special;
    if (special != 0) {
        ((PlacedObject*)special)->flags |= ARC_HELD_OBJECT_FLAG;
    }
}

// Resets the arc element: no size, nothing held or targeted, gone.
void ResetArc(HeldItemSparkle* self)
{
    ResetScreenElement(self);
    self->size = 0;
    self->current = 0;
    self->target = 0;
    self->phase = ARC_PHASE_GONE;
}

// The static initialiser of g_arcGreyColor (the compiler's form: called with initialize 1 and
// priority 0xFFFF): its first four bytes become 0x80, a mid grey at full PS2 alpha.
#define ARC_GREY_LEVEL 0x80
void ConstructGreyColor(s32 initialize, u32 priority)
{
    if (priority == 0xFFFF && initialize) {
        g_arcGreyColor[0] = ARC_GREY_LEVEL;
        g_arcGreyColor[1] = ARC_GREY_LEVEL;
        g_arcGreyColor[2] = ARC_GREY_LEVEL;
        g_arcGreyColor[3] = ARC_GREY_LEVEL;
    }
}

// The startup constructor: builds the arc's grey colour.
void ConstructGreyColorAtStartup(void)
{
    ConstructGreyColor(1, 0xFFFF);
}

ObjectLink g_playerLinkedColliderLinks[3] = { { 0, 0x356, 0x618 }, { 0, 0x357, 0x610 }, { 2, 0x35C, 0x61C } };
u8 g_arcGreyColor[8] = { 0 };
f32 g_arcSpriteRange[2] = { 500.0f, 2500.0f };
