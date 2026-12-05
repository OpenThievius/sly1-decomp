// SPDX-License-Identifier: CC0-1.0
// The file from 0x18F988 to 0x1921A8 (its .rodata from 0x24B5E0, its .data from 0x269B50): the
// box collider (class 0x49), the seeking agent (class 0x0E), the point graph and its searches, the
// screen owner, the target vectors (class 0x70) and the point objects. It starts at an exact edge
// (movie_player.cpp's end) and could itself be several files. Its end in the code is a choice:
// switched_collider.cpp's .data provably starts at 0x269BC0 (that file says why), and this file's
// last global, g_targetVectors (g_targetVectors, read by UnregisterTargetVector at 0x191FA0), ends
// before it, so any function start from 0x191FD8 to 0x192380 (CaptureSwitchedColliderPose, the
// first reader of 0x269BC0) can begin the next file. The cut is at 0x1921A8, where the switched
// collider's functions begin. Its name is ours, after its largest family, the point graph and its
// searches.
#include "common.h"
#include "game_clock.h"
#include "hit_request.h"
#include "hit_kind.h"
#include "button_code.h"
#include "transform_object.h"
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
#include "pad_record.h"
#include "effect.h"
#include "vu0.h"
#include "object_message.h"
#include "object_finder.h"
#include "model_part.h"
#include "plane_node.h"
#include "spr_transfer.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/pooled_object.h"
#include "functions/point_graph.h"
#include "functions/pose_source.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/agent.h"
#include "object_event.h"
#include "dma_channel.h"

// One of the two scratchpad transfer buffers (object_properties.cpp): the blocks StartToSprChain sent.
#include "spr_block.h"

// The object a seeking agent of kind 0x10 keeps at 0xC2C: a method table, and at 0x618 the object
// pool IsObjectInPool looks a request's source up in [inference: a PlayerLinkedCollider, whose
// pool is at 0x618].
typedef void (*ChildFn)(void* self);
struct SeekPartner {
    ChildFn* vtbl;
    u8 pad04[0x618 - 0x04];
    void* pool;             // 0x618: an ObjectPool (IsObjectInPool, ApplyHitToSeekingAgent)
};

// Notification 0x13: its source and an id.
struct SourceNotice { s32 f_0; u8 pad4[4]; s32 f_8; };

// The request queued for a part: the part drawer, the depth and group, the transform and the
// fades, the part's centre, the object and the part.
struct __attribute__((aligned(16))) PartRequest {
    void* callback;         // 0x00: DrawModelPart
    f32 depth;              // 0x04
    s32 group;              // 0x08: the part's, 0xD or 0xE while it fades
    u8 pad0C[4];
    Mat4A m;                // 0x10
    f32 fade;               // 0x50
    f32 fade2;              // 0x54
    u8 pad58[8];
    Vec4 at;                // 0x60
    PlacedObject* owner;    // 0x70
    void* state;            // 0x74: the owner's record at +0x22C
    ModelPart* part;        // 0x78
    ModelPartState* partState; // 0x7C
};

extern "C" void* CopyBytes(void* dst, const void* src, s32 n);
extern "C" void SyncDataCache(s32 a);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void MeasurePointGraphEdges(PointGraph* m);
s32 ComputeCameraDistanceFade(Camera* self, u128 d, f32* fade, f32 radius, f32 x);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

f32 g_pointFadeRamp[4] = { 2.0f, 0.0f, 0.1f, 0.0f };
ObjectLink g_pointGraphLinks[2] = { { 0x20, 0x167, 0x59C }, { 0x20, 0x168, 0x5A0 } };
f32 g_turnAngleSearchOrder[11] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f, 2.0f, -2.0f, 2.5f, -2.5f };
s32 g_screenOwner = 0;
TargetVectorList g_targetVectors = { 0 };

// Initialises the collider, sets flag bit 43 of its flags and its anchors (3, 0, 3, 0).
void InitContactlessCollider(ContactlessCollider* self)
{
    InitCollider(self);
    self->colliderFlags |= (u64)0x8000 << 28;
    SetColliderAnchors(self, 3, 0, 3, 0);
}

// Queues a draw request (DrawModelPart) for each model part of the object that the camera can see,
// without the per-part masks of QueuePlacedObjectModelParts: the parts and their states are
// streamed through the scratchpad in blocks of 0x34, each part is culled against the camera planes
// and gets its distance fades.
void QueueModelPartDraws(PlacedObject* self, Camera* cam)
{
    PartRequest rec;
    s32 i = 0;
    s32 n;
    u32 views = cam->areaMask;
    FillMemory(&rec, 0, 0x80);
    n = 0x34;
    rec.callback = (void*)DrawModelPart;
    rec.state = self->model;
    rec.owner = self;
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &rec.m);
    if (self->drawPartCount <= 0x33) {
        n = self->drawPartCount;
    }
    StartToSprChain(n * 0x70, self->drawParts, n * 0x28, self->partStates, 0, 0);
    // Each block: wait for it in the scratchpad and start fetching the next one meanwhile.
    while (i < self->drawPartCount) {
        WaitDmaChannel(g_toSprChannel, 0, 0);
        s32 next = i + n;
        g_sprTransferIndex = 1 - g_sprTransferIndex;
        g_sprTransfers[g_sprTransferIndex].state = 2;
        s32 rest = self->drawPartCount - next;
        s32 m = 0x34;
        if (rest <= 0x33) {
            m = rest;
        }
        StartToSprChain(m * 0x70, (u8*)self->drawParts + next * 0x70, m * 0x28, (u8*)self->partStates + next * 0x28, 0, 0);
        ModelPart* parts = (ModelPart*)SprBlock::Of(0);
        ModelPartState* states = (ModelPartState*)SprBlock::Of(1);
        // Each part this view can see: inside the camera planes and not faded out.
        for (s32 j = 0; j < n; j++) {
            ModelPartState* st = &states[j];
            if ((st->mask & views) != views) {
                continue;
            }
            ModelPart* part = &parts[j];
            u128 ones = Vu0::Ones();
            u128 d = Vu0::Sub(Vu0::Q(part->pos), Vu0::Q(cam->position));
            f32 radius = part->radius;
            u32 signs = Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), d, ones, Vu0::Scalar(radius)) ^ 0xF0;
            if (signs != 0) {
                continue;
            }
            if (!ComputeCameraDistanceFade(cam, d, &rec.fade, radius, part->outerFadeDistance)) {
                continue;
            }
            if (part->nmorphs != 0) {
                if (part->innerFadeDistance < part->outerFadeDistance) {
                    if (!ComputeCameraDistanceFade(cam, d, &rec.fade2, part->radius, part->innerFadeDistance)) {
                        rec.fade2 = 0.0f;
                    }
                } else {
                    rec.fade2 = 1.0f;
                }
            }
            // The part's own fade: toward half until st->until, then back to full.
            f32 target = 1.0f;
            if (g_gameClock.elapsed < st->until) {
                target = 0.5f;
            }
            if (target != st->fade) {
                ModelPartState* home = (ModelPartState*)((u8*)self->partStates + (j + i) * 0x28);
                f32 a = ApproachValueWithRamp(st->fade, target, g_gameClock.dt, (RampProfile*)g_pointFadeRamp, 0);
                st->fade = a;
                home->fade = a;
            }
            rec.fade *= st->fade;
            if (rec.fade <= 0.0f) {
                continue;
            }
            rec.part = (ModelPart*)((u8*)self->drawParts + (j + i) * 0x70);
            rec.partState = (ModelPartState*)((u8*)self->partStates + (j + i) * 0x28);
            rec.at = part->pos;
            if (part->dist != 3.4028235e+38f) {
                rec.depth = part->dist;
            } else {
                rec.depth = Vu0::ToFloat(Vu0::Dot(d, d));
            }
            // A part fading out draws with the see-through groups.
            rec.group = part->kind;
            rec.fade2 *= rec.fade;
            if (rec.fade < 1.0f) {
                switch (rec.group) {
                case 3:
                case 4:
                case 7:
                case 8:
                    rec.group = 0xD;
                    break;
                case 5:
                case 9:
                    rec.group = 0xE;
                    break;
                }
            }
            if (part->animator != 0) {
                AnimFollow adjust = part->animator->methods->followObject;
                if (adjust != 0) {
                    adjust(part->animator, self, &rec);
                }
            }
            if (part->matrix != 0) {
                rec.m = MultiplyMatrices(rec.m, *(Mat4A*)part->matrix);
            }
            if (part->cameraFacing != 0) {
                BuildCameraFacingMatrix(self, cam, part->cameraFacing, (f32*)&rec.at, &rec.m);
            }
            QueueDeferredRequest((DeferredRequest*)&rec);
            if (part->matrix != 0 || part->cameraFacing != 0) {
                rec.m = g_identityMatrix4.m;
            }
        }
        i = next;
        n = m;
    }
}

// Initialises the agent with fadesOut and pushTurnFraction cleared.
void InitSeekingAgent(SeekingAgent* self)
{
    InitAgent(self);
    self->fadesOut = 0;
    self->pushTurnFraction = 0.0f;
}

// Starts the agent, resolves its links and five clips (ids 0xEF, 0x16C, 0x16D, 0x16A and 0x16B:
// remove, hurt and their alternates).
void StartSeekingAgent(SeekingAgent* self)
{
    StartAgent(self);
    ResolveObjectLinks(self, 2, g_pointGraphLinks);
    self->data.keyAnimation = ResolveAgentClip(self, 0xEF);
    self->removeClip = (Animation*)ResolveAgentClip(self, 0x16C);
    self->hurtClip = (Animation*)ResolveAgentClip(self, 0x16D);
    self->removeClipAlt = (Animation*)ResolveAgentClip(self, 0x16A);
    self->hurtClipAlt = (Animation*)ResolveAgentClip(self, 0x16B);
}

// Called when the agent moves to a new state: sets up what the state needs (state 4 clears the
// target and object count, state 0x10 picks the hurt clip by the request kind, and so on) and then
// starts the animation clip (clipOverride, unless the state picks its own).
void EnterSeekingAgentState(SeekingAgent* self, s32 evt, Animation* clipOverride)
{
    Animation* clip = clipOverride;
    switch (self->state) {
    // Return: forget the target and the objects.
    case 4:
        self->stateTarget = 0;
        self->objectCount = 0;
        break;
    // Hurt and defeated: their clips, by the request kind; defeated also leaves its squad.
    case 0x10:
        if (self->requestKind == 4) {
            clip = self->hurtClipAlt;
        } else {
            clip = self->hurtClip;
        }
        break;
    case 0xB:
        if (self->requestKind == 4) {
            clip = self->removeClipAlt;
        } else {
            clip = self->removeClip;
        }
        if (self->squad != 0) {
            RemoveGuardSquadMember((GuardSquad*)self->squad, self);
        }
        break;
    }
    EnterAgentState(self, evt, clip);
    s32 kind = self->state;
    if (kind == 0xB || kind == 0x10) {
        self->contactsDisabled = 0;
    }
}

// After the agent's own leave handling: leaving state 0x10 calls the partner's method 0x54; leaving
// state 8 calls the agent's method 0x4F when keySceneMode is 1.
void LeaveSeekingAgentState(SeekingAgent* self, s32 mode)
{
    LeaveAgentState(self, mode);
    s32 kind = self->state;
    if (kind != 8) {
        if (kind == 0x10) {
            SeekPartner* child = ((SeekPartner*)self->partner);
            if (child != 0) {
                child->vtbl[0x54](child);
            }
        }
    } else {
        if (self->keySceneMode == 1) {
            self->desc05()->setMode(self, 0);
        }
    }
}

// Updates the agent's goal point from its state: in state 7 (when flag is set) it takes the
// position of the first attached object of its list; the other states choose it in their own way.
void UpdateSeekingAgentGoal(SeekingAgent* self, s32 flag)
{
    s32 goal[4];

    switch (self->state) {
    // Notice: head for the first of its objects still attached.
    case 7:
        if (flag != 0) {
            s32 i;
            void** slot;
            for (i = 0, slot = self->objects; i < self->objectCount; slot++, i++) {
                void* n = *slot;
                if (IsObjectAttached((BaseObject*)n) != 0) {
                    SetAgentGoalPoint(self, &((PlacedObject*)n)->worldPos);
                    break;
                }
            }
        }
        break;
    // Return: to its walk target (or stay) unless a patrol clip leads it.
    case 4:
        if (self->mainClip == 0) {
            if (self->walkTarget != 0) {
                GetObjectWorldPosition((BaseObject*)self->walkTarget, (Vec4*)goal);
                SetAgentGoalPoint(self, (Vec4*)goal);
            } else {
                SetAgentGoalPoint(self, &self->worldPos);
            }
        } else {
            UpdateAgentGoal(self, flag);
        }
        break;
    // Chase and face target: the state's target.
    case 12:
    case 13:
        if (self->stateTarget != 0) {
            GetObjectWorldPosition((BaseObject*)self->stateTarget, (Vec4*)goal);
            SetAgentGoalPoint(self, (Vec4*)goal);
        }
        break;
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Per-frame state handling of a seeking agent, by its state: state 7 turns toward the goal point,
// state 2 goes on with the general agent update when it has a main player, and the other states run
// their own checks and moves.
void UpdateSeekingAgentState(SeekingAgent* self)
{
    Vec4 heading;
    Vec4 second;
    Vec4 third;
    f32 a;

    switch (self->state) {
    // Notice: face the goal.
    case 7:
        FaceAgentTowardGoalPoint(self);
        break;
    // Idle: face along the walk target, or toward the active collider.
    case 2:
        if (self->mainPlayer != 0) {
            UpdateAgentState(self);
            break;
        }
        if (self->walkTarget != 0) {
            GetObjectWorldRotation((BaseObject*)self->walkTarget, (Mat3*)&heading);
            a = ArctangentOfRatio(heading.y, heading.x);
            SetAgentFacingAngles(self, a, 0.0f);
        } else {
            SwitchedCollider* other = (SwitchedCollider*)GetActiveSwitchedCollider();
            if (other == 0 || other == self) {
                break;
            }
            Vu0::Q(heading) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
            a = ArctangentOfRatio(heading.y, heading.x);
            SetAgentFacingAngles(self, a, 0.0f);
        }
        break;
    // Face target: face along the target.
    case 13:
        if (self->stateTarget == 0) {
            break;
        }
        GetObjectWorldRotation((BaseObject*)self->stateTarget, (Mat3*)&heading);
        a = ArctangentOfRatio(heading.y, heading.x);
        SetAgentFacingAngles(self, a, 0.0f);
        break;
    // Lose target, while its key animation plays: face the camera.
    case 8:
        if (*(void**)((u8*)self->statePlayer + 8) != self->data.keyAnimation) {
            break;
        }
        Vu0::Q(heading) = Vu0::Sub(Vu0::Q(*(Vec4*)g_camera->position), Vu0::Q(self->worldPos));
        a = ArctangentOfRatio(heading.y, heading.x);
        SetAgentFacingAngles(self, a, 0.0f);
        break;
    // Defeated and hurt, held by a partner: face away from the partner, turned by a set angle.
    case 11:
    case 16:
        if (self->requestInPool == 0) {
            break;
        }
        Vu0::Q(heading) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(((PlacedObject*)self->partner)->worldPos));
        a = ArctangentOfRatio(heading.y, heading.x);
        if (self->state == 0x10) {
            a = WrapAngle(a + 4.0f);
        } else {
            a = WrapAngle(a + 4.7f);
        }
        SetAgentFacingAngles(self, a, 0.0f);
        break;
    default:
        UpdateAgentState(self);
        break;
    }
}

// Blocked while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the pad-select flag is held, else as the agent's
// own test decides.
s32 IsSeekingAgentImmuneToHit(SeekingAgent* self, s32 kind)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) {
        return 1;
    }
    if (IsPadSelectFlagHeld(self->world) == 0) {
        return IsAgentImmuneToHit(self, kind);
    }
    return 1;
}

// Refuses a request that method 0x4B blocks; otherwise records its kind and whether the requester
// (for kind 0) is in the partner's object pool, then lets the agent accept it.
s32 ApplyHitToSeekingAgent(SeekingAgent* self, HitRequest* request)
{
    if (self->desc05()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    self->requestInPool = 0;
    self->requestKind = request->kind;
    if (request->kind == HIT_KIND_KNOCKBACK && request->source != 0) {
        if (IsObjectInPool((ObjectPool*)((SeekPartner*)self->partner)->pool, (BaseObject*)request->source)) {
            self->requestInPool = 1;
        }
    }
    return ApplyHitToAgent(self, request);
}

// Sets hitsLeft to 1 when Sly has a lucky charm (HasLuckyCharm) and the request was not from the pool, else 0; runs
// the agent's event handling and, if it took the event, notifies the agent's method 0x0E with kind
// 0x17 and the event's source. Returns 1 when handled.
s32 HandleSeekingAgentObjectEvent(SeekingAgent* self, ObjectEvent* ev)
{
    HitNotice args;
    if (HasLuckyCharm() != 0 && self->requestInPool == 0) {
        self->hitsLeft = 1;
    } else {
        self->hitsLeft = 0;
    }
    if (HandleAgentObjectEvent(self, ev) == 0) {
        return 0;
    }
    args.receiver = self;
    args.source = ev->source;
    self->desc->sendNotification(self, 0x17, &args);
    return 1;
}

// True when the agent has a target state and at least one of its objects is attached; agents (kind
// 8) in state 0xB, and non-kind-9 ones in state 0xA, do not count.
s32 HasAttachedSeekingTarget(SeekingAgent* self)
{
    s32 i;
    if (self->stateTarget != 0) {
        for (i = 0; i < self->objectCount; i++) {
            Agent* n = (Agent*)self->objects[i];
            if (IsObjectOfKind(n, 8) != 0) {
                s32 k = n->state;
                if (k == 0xB) {
                    continue;
                }
                if (IsObjectOfKind(n, 9) == 0 && k == 0xA) {
                    continue;
                }
            }
            if (IsObjectAttached(n) != 0) {
                break;
            }
        }
        if (i < self->objectCount) {
            return 1;
        }
        self->stateTarget = 0;
    }
    return 0;
}

// Always false in this class.
s32 CanSeekingAgentAttackTarget(void)
{
    return 0;
}

// Appends an attached object to the agent's list of up to 4 objects unless it is a kind-8 object in
// state 0xB; gives 1 when added.
s32 AddSeekingAgentObject(SeekingAgent* self, Agent* item)
{
    if (item != 0 && IsObjectAttached(item) != 0) {
        if (IsObjectOfKind(item, 8) == 0 || item->state != 0xB) {
            s32 n = self->objectCount;
            if ((u32)n < 4) {
                self->objects[n] = item;
                self->objectCount = n + 1;
                return 1;
            }
        }
    }
    return 0;
}

// Stores the agent's state target.
void SetSeekingAgentStateTarget(SeekingAgent* self, void* value)
{
    self->stateTarget = value;
}

// Stores the agent's walk target.
void SetSeekingAgentTarget(SeekingAgent* self, void* value)
{
    self->walkTarget = value;
}

// Starts the switched collider's effect; with flag 0 also changes the agent to state 8 (clip keyAnimation).
void StartSeekingAgentEffect(SeekingAgent* self, s32 flag, PlacedObject* extra)
{
    StartSwitchedColliderEffect(self, flag, extra);
    if (flag == 0) {
        ChangeAgentState(self, 8, self->data.keyAnimation);
    }
}

// Slot 77 of the seeking agent (class 0x0E): 1 while hurt, 2 once defeated, else 0.
s32 GetSeekingAgentStateKind(SeekingAgent* self)
{
    switch (self->state) {
    case 0x10: return 1;
    case 0xB: return 2;
    }
    return 0;
}

// Handles the agent's notification and, for kind 0x13 from the agent's state player with code
// 0x53A, calls LoseLife.
void HandleSeekingAgentNotification(SeekingAgent* self, s32 code, SourceNotice* req)
{
    HandleAgentNotification(self, code, (AgentNotification*)req);
    if (code == 0x13) {
        if (req->f_0 == (s32)self->statePlayer) {
            if (req->f_8 == 0x53A) {
                LoseLife();
            }
        }
    }
}

// An untagged plane-tree child (low bit clear) is another node: gives it; a tagged child gives 0.
u32 GetNeighbourFace(u32 x)
{
    return (x & 1) ? 0 : x;
}

// A tagged plane-tree child (low bit set) is a triangle: gives it with the tag cleared; an untagged
// child gives 0.
s32 GetNeighbourTriangle(s32 value)
{
    if (value & 1) return value & -2;
    return 0;
}

// A node of the binary tree over the point graph's triangles: a plane (normal and offset) and
// the two sides. A side with its low bit set is a triangle (GetNeighbourTriangle), otherwise
// another node.

// Walks a plane tree from node with point p: on the side p lies (more than 1e-4 above the node's
// plane or not), a tagged child gives its triangle (GetNeighbourTriangle) and an untagged one is
// descended into; 0 when the walk ends without a triangle.
s32 FindPointGraphTriangle(PlaneNode* node, Vec4* p)
{
    while (node != 0) {
        f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*p), Vu0::Q(node->normal))) - node->offset;
        if (d > 1e-4f) {
            s32 t = GetNeighbourTriangle(node->above);
            if (t != 0) {
                return t;
            }
            node = (PlaneNode*)node->above;
        } else {
            s32 t = GetNeighbourTriangle(node->below);
            if (t != 0) {
                return t;
            }
            node = (PlaneNode*)node->below;
        }
    }
    return 0;
}

// Finds the graph triangle that contains point p by walking the plane tree from node: each plane
// sends the walk above or below (both when the point is within 1.0 of the plane) and a neighbouring
// triangle is returned as soon as one is found; 0 when none.
s32 FindPointGraphTriangleWithin(PlaneNode* node, Vec4* p)
{
    while (node != 0) {
        f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*p), Vu0::Q(node->normal))) - node->offset;
        if (!(d < -1.0f)) {
            s32 t;
            if (d > 1.0f) {
                t = GetNeighbourTriangle(node->above);
                if (t != 0) {
                    return t;
                }
                node = (PlaneNode*)node->above;
                continue;
            }
            t = GetNeighbourTriangle(node->above);
            if (t != 0) {
                return t;
            }
            t = FindPointGraphTriangleWithin((PlaneNode*)node->above, p);
            if (t != 0) {
                return t;
            }
        }
        {
            s32 t = GetNeighbourTriangle(node->below);
            if (t != 0) {
                return t;
            }
            node = (PlaneNode*)node->below;
        }
    }
    return 0;
}

// 0 for a value above 1, 1 for below -1, 2 for within [-1, 1].
s32 ClassifyAgainstUnitRange(f32 value)
{
    if (value > 1.0f) return 0;
    if (value < -1.0f) return 1;
    return 2;
}

// An entry of the tree walk of CollectSegmentSpansInPlaneTree: a node still to test (0 once a side ends), the
// node whose triangle the part reached (0 when it left the tree) and where along the segment the
// part starts. A part that reached a triangle becomes a span.
struct SegmentWalkEntry {
    PlaneNode* node;
    s32 leaf;
    f32 t;
};

// The point at t along the segment from a to b.
struct SegmentPoint {
    static u128 At(const Vec4& a, const Vec4& b, f32 t)
    {
        return Vu0::MulXSum(Vu0::Q(a), Vu0::Scalar(1.0f - t), Vu0::Q(b), Vu0::Scalar(t));
    }
};

// Walks a plane tree along the segment a to b and collects, up to max, the spans (entry and exit)
// of the segment inside the tree's solid leaves into spans; returns how many. A 32-entry stack
// holds the far sides still to visit.
s32 CollectSegmentSpansInPlaneTree(PlaneNode* root, Vec4* a, Vec4* b, s32 max, ColliderSpan* spans)
{
    SegmentWalkEntry cur;
    SegmentWalkEntry stack[32];
    SegmentWalkEntry* top;
    ColliderSpan* span;
    ColliderSpan* last;

    span = spans;
    last = 0;
    top = stack;
    cur.node = root;
    cur.leaf = 0;
    cur.t = 0.0f;
    top->node = 0;
    top->leaf = 0;
    top->t = 1.0f;
    for (;;) {
        // A side ended: a part that reached a triangle becomes a span (joined to the last one when
        // they touch); then take the next far side from the stack.
        while (cur.node == 0) {
            if (cur.leaf != 0) {
                if (last != 0 && cur.t == last->time[1]) {
                    Vu0::Q(last->q[1]) = SegmentPoint::At(*a, *b, top->t);
                    last->time[1] = top->t;
                } else {
                    if (span - spans >= max) {
                        return max;
                    }
                    last = span++;
                    last->spanKind = 3;
                    Vu0::Q(last->q[0]) = SegmentPoint::At(*a, *b, cur.t);
                    Vu0::Q(last->q[1]) = SegmentPoint::At(*a, *b, top->t);
                    last->time[0] = cur.t;
                    last->time[1] = top->t;
                }
            }
            if (top <= stack) {
                return span - spans;
            }
            cur = *top;
            top--;
        }
        // Where both ends lie against this node's plane (within 1 counts as on it).
        f32 d0 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*a), Vu0::Q(cur.node->normal))) - cur.node->offset;
        f32 d1 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*b), Vu0::Q(cur.node->normal))) - cur.node->offset;
        s32 c0 = ClassifyAgainstUnitRange(d0);
        s32 c1 = ClassifyAgainstUnitRange(d1);
        // Wholly below (or touching): the below side.
        if ((c0 == 1 && c1 != 0) || (c1 == 1 && c0 != 0)) {
            cur.leaf = (s32)cur.node;
            cur.node = (PlaneNode*)GetNeighbourFace(cur.node->below);
        } else if ((c0 == 0 && c1 != 1) || (c1 == 0 && c0 != 1)) {
            // Wholly above: the above side, a triangle or a node.
            if (GetNeighbourTriangle(cur.node->above) != 0) {
                cur.leaf = (s32)cur.node;
                cur.node = 0;
            } else {
                cur.node = (PlaneNode*)cur.node->above;
                cur.leaf = 0;
            }
        } else if (c0 == 2 && c1 == 2) {
            // Along the plane: the below side.
            cur.leaf = (s32)cur.node;
            cur.node = (PlaneNode*)GetNeighbourFace(cur.node->below);
        } else {
            // Crossing it: split at the crossing, the far part onto the stack.
            f32 cut = d0 / (d0 - d1);
            f32 e0 = d1 * cur.t + (1.0f - cur.t) * d0;
            f32 e1 = d1 * top->t + (1.0f - top->t) * d0;
            if (cur.t < cut && cut < top->t) {
                top++;
                top->t = cut;
                if (e0 <= 0.0f) {
                    if (GetNeighbourTriangle(cur.node->above) != 0) {
                        top->leaf = (s32)cur.node;
                        top->node = 0;
                    } else {
                        top->node = (PlaneNode*)cur.node->above;
                        top->leaf = 0;
                    }
                } else {
                    top->leaf = (s32)cur.node;
                    top->node = (PlaneNode*)GetNeighbourFace(cur.node->below);
                }
            }
            if (e0 < 0.0f || (e0 == 0.0f && e1 <= 0.0f)) {
                cur.leaf = (s32)cur.node;
                cur.node = (PlaneNode*)GetNeighbourFace(cur.node->below);
            } else {
                if (GetNeighbourTriangle(cur.node->above) != 0) {
                    cur.leaf = (s32)cur.node;
                    cur.node = 0;
                } else {
                    cur.node = (PlaneNode*)cur.node->above;
                    cur.leaf = 0;
                }
            }
        }
    }
}

// A straight path between the two points is free (0) only when it crosses the plane tree as one span running
// the whole segment (times 0 to 1); any other result blocks it (1).
s32 IsPointPathShortcutBlocked(void* tree, Vec4* from, Vec4* to)
{
    ColliderSpan out[2];
    switch (CollectSegmentSpansInPlaneTree((PlaneNode*)tree, from, to, 2, out)) {
    case 0:
        return 1;
    case 1:
        if (out[0].time[0] == 0.0f && out[0].time[1] == 1.0f) {
            return 0;
        }
        return 1;
    case 2:
        return 1;
    }
    return 1;
}

// The index of the 32-byte graph point at address x in the graph's point array.
s32 GetPointGraphItemIndex(PointGraph* p, s32 x) { return (x - (s32)p->points) >> 5; }

struct SearchLink {
    GraphPoint* a;
    GraphPoint* b;
    f32 length;
};

struct SearchNode {
    GraphPoint* point;
    f32 score;
    f32 cost;
    SearchNode* parent;
    s32 depth;
    SearchNode* next;
};

// Whether a point's seen flag was set, setting it.
static inline s32 Test(s32* slot)
{
    if (*slot == 0) {
        *slot = 1;
        return 0;
    }
    return 1;
}

// Whether p was already reached by the search (marking it reached); the goal is never marked.
static inline s32 WasSearched(PointGraph* graph, s32* seen, GraphPoint* p, GraphPoint* goal)
{
    if (p == goal) return 0;
    return Test(&seen[GetPointGraphItemIndex(graph, (s32)p)]);
}

// The shortest path through the point graph from one point to another (A*: the open list kept
// sorted by cost plus straight distance), written back to front into outPath.
void SearchPointGraph(PointGraph* graph, GraphPoint* from, GraphPoint* goal, s32 unused, s32* outCount, GraphPoint** outPath)
{
    SearchNode start;
    SearchNode* open;
    PushBackMemoryMark();
    s32* seen = (s32*)AllocateZeroedBackMemory(graph->pointCount << 2);
    open = 0;
    SearchNode* cur = &start;
    outPath[0] = from;
    start.point = from;
    start.cost = 0.0f;
    start.parent = 0;
    start.depth = 1;
    u128 d = Vu0::Sub(Vu0::Q(*(Vec4*)from), Vu0::Q(*(Vec4*)goal));
    start.score = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
    if (from != goal) {
        // Expand the cheapest open node: queue each neighbour not reached yet, sorted by score,
        // until the goal comes off the list.
        do {
            GraphPoint* here = cur->point;
            for (s32 i = 0; i < here->linkCount; i++) {
                SearchLink* link = (SearchLink*)here->links[i];
                GraphPoint* other = link->a;
                if (other == here) other = link->b;
                if (WasSearched(graph, seen, other, goal)) continue;
                SearchNode* node = (SearchNode*)AllocateBackMemory(sizeof(SearchNode));
                node->point = other;
                f32 cost = cur->cost + link->length;
                node->cost = cost;
                u128 e = Vu0::Sub(Vu0::Q(*(Vec4*)here), Vu0::Q(*(Vec4*)goal));
                node->parent = cur;
                node->score = cost + Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(e, e)));
                node->depth = cur->depth + 1;
                SearchNode** pp = &open;
                SearchNode* c = open;
                while (c != 0 && !(node->score < c->score)) {
                    pp = &c->next;
                    c = c->next;
                }
                node->next = c;
                *pp = node;
            }
            cur = open;
            if (cur == 0) break;
            open = cur->next;
        } while (cur->point != goal);
    }
    // Walk back from the goal through the parents to write the path.
    if (cur != 0) {
        *outCount = cur->depth;
        while (cur != 0) {
            outPath[cur->depth - 1] = cur->point;
            cur = cur->parent;
        }
    } else {
        *outCount = 0;
    }
    PopBackMemoryMark();
}

// Shortens a path of point indexes in place: keeps the first and last points and each point after
// which the straight shortcut from the last kept point is blocked (IsPointPathShortcutBlocked),
// repeating while it still shortens. *pathLength is the count.
void SimplifyPointPath(void* tree, s32* pathLength, Vec4** path)
{
    s32 count;
    Vec4** out;
    Vec4** end;
    Vec4** last;
    Vec4** base;
    Vec4** q;
    Vec4** p;
    s32 n;
    Vec4* kept;

    last = path;
    base = path;
    p = base + 1;
    q = base + 2;
    PushBackMemoryMark();
    n = *pathLength;
    out = (Vec4**)AllocateBackMemory(n << 2);
    end = base + n;
    out[0] = base[0];
    count = 1;
    // Skip each point the last kept point sees past.
    if (q < end) {
        do {
            if (IsPointPathShortcutBlocked(tree, *last, *q) != 0) {
                kept = *p;
                last = p;
                p = q;
                q++;
                out[count] = kept;
                count++;
            } else {
                p = q;
                q++;
            }
        } while (q < end);
    }
    out[count] = base[n - 1];
    count++;
    // Shortened: try again on the shorter path.
    if (count < n) {
        if (count >= 3) {
            SimplifyPointPath(tree, &count, out);
        }
    }
    CopyMemory(base, out, count * 4);
    *pathLength = count;
    PopBackMemoryMark();
}

// The temporary start and goal points FindPointGraphPath links into the graph: a GraphPoint's
// layout, with its position.
struct PathNode;

struct PathLink {
    PathNode* a;
    PathNode* b;
    f32 length;
};

struct PathNode {
    Vec4 pos;
    s32 count;
    PathLink** links;
    u8 pad18[8];
};

// The smaller of two counts.
static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// A path from start to goal over the point graph, at most maxOut points written to out; its
// count is returned. Each end is placed in its triangle (snapped onto the graph when outside
// it); a shared triangle is the straight path. Otherwise the start becomes a temporary point
// linked to its triangle's corners, the goal one its triangle's corners link to (their counts
// raised for the search and lowered after), and the search's path is simplified.
s32 FindPointGraphPath(PointGraph* graph, Vec4* start, Vec4* goal, s32 maxOut, Vec4* out)
{
    // Place each end in a triangle, snapping it onto the graph first when it is off it.
    Vec4 a;
    Vec4 b;
    PathNode* faces = (PathNode*)graph->faces;
    PathNode** tri0 = (PathNode**)FindPointGraphTriangle((PlaneNode*)faces, start);
    if (tri0 != 0) {
        a = *start;
    } else {
        SnapPointToPointGraph(graph, start, &a);
        tri0 = (PathNode**)FindPointGraphTriangleWithin((PlaneNode*)faces, &a);
    }
    PathNode** tri1 = (PathNode**)FindPointGraphTriangle((PlaneNode*)faces, goal);
    if (tri1 != 0) {
        b = *goal;
    } else {
        SnapPointToPointGraph(graph, goal, &b);
        tri1 = (PathNode**)FindPointGraphTriangleWithin((PlaneNode*)faces, &b);
    }
    if (tri0 == tri1) {
        out[0] = a;
        out[1] = b;
        return 2;
    }
    // Link the start to its triangle's corners, and the goal's corners to the goal, then search.
    PushBackMemoryMark();
    PathNode** path = (PathNode**)AllocateBackMemory(0x200);
    PathNode node1;
    PathLink links1[3];
    PathNode node2;
    PathLink links2[3];
    s32 count;
    PathNode* n1 = &node1;
    node1.pos = a;
    node1.count = 3;
    node1.links = (PathLink**)AllocateBackMemory(12);
    for (s32 i = 0; i < 3; i++) {
        PathLink* l = &links1[i];
        l->a = n1;
        PathNode* c = tri0[i];
        l->b = c;
        u128 d = Vu0::Sub(Vu0::Q(n1->pos), Vu0::Q(c->pos));
        Vu0::StoreX(l->length, Vu0::Sqrt(Vu0::DotXY(d, d)));
        node1.links[i] = l;
    }
    node2.pos = b;
    node2.count = 0;
    node2.links = 0;
    // One counter for both walks of the goal's corners (retail's t0 in each).
    s32 k;
    for (k = 0; k < 3; k++) {
        PathLink* l = &links2[k];
        PathNode* corner = tri1[k];
        l->a = corner;
        l->b = &node2;
        u128 d = Vu0::Sub(Vu0::Q(corner->pos), Vu0::Q(node2.pos));
        Vu0::StoreX(l->length, Vu0::Sqrt(Vu0::DotXY(d, d)));
        corner->links[corner->count++] = l;
    }
    SearchPointGraph(graph, (GraphPoint*)&node1, (GraphPoint*)&node2, 0x80, &count, (GraphPoint**)path);
    if (count >= 3) {
        SimplifyPointPath(graph->faces, &count, (Vec4**)path);
    }
    s32 n = MinOfCounts(maxOut, count);
    for (s32 i = 0; i < n; i++) {
        out[i] = path[i]->pos;
    }
    // Unlink the goal from its corners again.
    for (k = 0; k < 3; k++) {
        tri1[k]->count--;
    }
    PopBackMemoryMark();
    return n;
}

// p, when it is outside every face, moved to the nearest point of the nearest link (each link
// taken at p's height); otherwise p itself. The weighted sum's operands are formed weight, end,
// weight, end, the order retail's stores and loads keep (docs/TOOLCHAIN.md, "A weighted sum's
// operands in insn order").
void SnapPointToPointGraph(PointGraph* self, Vec4* p, Vec4* out)
{
    if (FindPointGraphTriangleWithin((PlaneNode*)self->faces, p) != 0) {
        *out = *p;
        return;
    }
    // Off the graph: the nearest point of the nearest link, measured at p's height.
    f32 best = 3.4028235e38f;
    f32 bestT = -1.0f;
    GraphPoint** nearest = 0;
    for (s32 i = 0; i < self->nA; i++) {
        GraphPoint** link = (GraphPoint**)(self->links + i * 12);
        Vec4 a = *(Vec4*)link[0];
        Vec4 b = *(Vec4*)link[1];
        f32 t;
        f32 d;
        a.z = p->z;
        b.z = p->z;
        MeasurePointToSegment(p, &a, &b, &t, &d);
        if (d < best) {
            bestT = t;
            nearest = link;
            best = d;
        }
    }
    Vec4* b = (Vec4*)nearest[1];
    Vec4* a = (Vec4*)nearest[0];
    Vu0::Vec s = Vu0::Vec::Scalar(1.0f - bestT);
    Vu0::Vec pa = Vu0::Vec::Of(*a);
    Vu0::Vec t = Vu0::Vec::Scalar(bestT);
    Vu0::Vec pb = Vu0::Vec::Of(*b);
    Vu0::Q(*out) = Vu0::MulXSum(pa, s, pb, t).q;
}

// Reads a point graph from the stream: the object properties, then the counts and arrays of its
// points (0x20 bytes each), links (12 bytes), triangles (12 bytes) and their plane tree.
void LoadPointGraph(PointGraphObject* o, Stream8A* in)
{
    PointGraph* m = &o->graph;
    s32 i;
    s32 j;
    LoadObjectProperties(o, in);
    i = 0;
    o->graph.pointCount = ReadBufferedU16((BufferedStream*)in);
    m->points = (GraphPoint*)AllocateZeroedFrontMemory(o->graph.pointCount << 5);
    m->nA = ReadBufferedU16((BufferedStream*)in);
    m->linkCount = ReadBufferedU16((BufferedStream*)in) + m->nA;
    m->links = (u8*)AllocateZeroedFrontMemory(m->linkCount * 12);
    m->triCount = ReadBufferedU16((BufferedStream*)in);
    m->tris = (u8*)AllocateZeroedFrontMemory(m->triCount * 12);
    // Each point: its position and its links.
    if (o->graph.pointCount > 0) {
        do {
            GraphPoint* v = (GraphPoint*)((u8*)m->points + (i << 5));
            s32 k = i + 1;
            j = 0;
            ReadBufferedVector3((BufferedStream*)in, v);
            v->linkCount = ReadBufferedU8((BufferedStream*)in);
            v->links = (GraphLink**)AllocateFrontMemory((v->linkCount + 1) << 2);
            if (v->linkCount > 0) {
                do {
                    v->links[j] = (GraphLink*)(m->links + ReadBufferedU16((BufferedStream*)in) * 12);
                    j++;
                } while (j < v->linkCount);
            }
            i = k;
        } while (i < m->pointCount);
    }
    // Each link's two points and each triangle's three, as indices.
    {
        s32 e;
        for (e = 0; e < m->linkCount; e++) {
            GraphPoint** p = (GraphPoint**)(m->links + e * 12);
            j = 1;
            do {
                j--;
                *p = (GraphPoint*)((u8*)m->points + (ReadBufferedU16((BufferedStream*)in) << 5));
                p++;
            } while (j >= 0);
        }
        for (e = 0; e < m->triCount; e++) {
            GraphPoint** p = (GraphPoint**)(m->tris + e * 12);
            j = 2;
            do {
                j--;
                *p = (GraphPoint*)((u8*)m->points + (ReadBufferedU16((BufferedStream*)in) << 5));
                p++;
            } while (j >= 0);
        }
    }
    // The plane tree: each face's plane and its two sides (-1 none, another face, or a triangle
    // as -2 - index, tagged with the low bit).
    m->faceCount = ReadBufferedU16((BufferedStream*)in);
    m->faces = (GraphFace*)AllocateZeroedFrontMemory(m->faceCount << 5);
    for (s32 e = 0; e < m->faceCount; e++) {
        s32 a;
        GraphFace* f = (GraphFace*)((u8*)m->faces + (e << 5));
        ReadBufferedVector3((BufferedStream*)in, f);
        f->planeOffset = ReadBufferedFloat((BufferedStream*)in);
        a = ReadBufferedS16((BufferedStream*)in);
        if (a == -1) {
            f->neighbourA = 0;
        } else if (a >= 0) {
            f->neighbourA = (u8*)m->faces + (a << 5);
        } else {
            a += 2;
            a = -a;
            f->neighbourA = (void*)((u32)(m->tris + a * 12) | 1);
        }
        a = ReadBufferedS16((BufferedStream*)in);
        if (a == -1) {
            f->neighbourB = 0;
        } else if (a >= 0) {
            f->neighbourB = (u8*)m->faces + (a << 5);
        } else {
            a += 2;
            a = -a;
            f->neighbourB = (void*)((u32)(m->tris + a * 12) | 1);
        }
    }
    MeasurePointGraphEdges(m);
}

ASM_FUNC(func_001919F8);

// Finds a path through the owner's point graph from start to goal, writing up to maxOut points to
// out.
s32 FindOwnerGraphPath(PointGraphObject* self, Vec4* start, Vec4* goal, s32 maxOut, Vec4* out)
{
    return FindPointGraphPath(&self->graph, start, goal, maxOut, out);
}

// Snaps the point to the owner's point graph.
void SnapPointToOwnerGraph(PointGraphObject* self, Vec4* p, Vec4* out)
{
    SnapPointToPointGraph(&self->graph, p, out);
}

// Collects the spans of the segment from-to that lie in the owner graph's plane tree (up to max).
s32 TestOwnerGraphSpan(PointGraphObject* self, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    return CollectSegmentSpansInPlaneTree((PlaneNode*)self->graph.faces, from, to, max, out);
}

// A matrix copied whole: the call's arguments are its parameters, substituted as constants.
static inline void CopyMatrix(Mat3* d, const Mat3* s) { CopyBytes(d, (void*)s, 0x30); }

// A step fitted to the graph: the step turned about Z by each of eleven angles in turn (none,
// then half a radian more to either side each time) and scaled, the span from the position to
// its end tested against the graph, and the furthest point reached kept (a whole step ends the
// search). The step becomes the way to that point, divided by the scale.
// The scale is made a vector where the turned matrix is scaled, after the matrix's call, and
// again for the division after the loop (Vu0::ScalarMovedReg and Vu0::ScalarMoved, this
// function's own under AGENTS.md's named exception). loop.c leaves the first in the loop: an
// asm with a float operand may trap, and a call has been passed. gcse puts the second at the
// end of the loop's first block, where cse2 makes it a copy of the first: the load before the
// branch on the test's result (docs/toolchain/loops.md, "An asm kept in its loop"). Retail
// stores a copy of the scale beside the scaled matrix (0xF0), which nothing reads.
void FitStepToPointGraph(PointGraphObject* self, f32 scale, Vec4* pos, Vec4* step)
{
    Mat3 turn;
    Vec4 end;
    Vec4 reached;
    ColliderSpan span;
    f32 best = -1.0f;
    for (u32 i = 0; i < 11; i++) {
        Mat3 scaled;
        Vec4 weight;
        Mat3 rows;
        BuildAxisAngleMatrix(&g_unitZVector, g_turnAngleSearchOrder[i], &turn);
        Vu0::Vec k;
        k.q = Vu0::ScalarMovedReg(scale);
        *(Vu0::Vec*)&rows.r[0] = Vu0::MulX(Vu0::Vec::Of(turn.r[0]), k);
        *(Vu0::Vec*)&rows.r[1] = Vu0::MulX(Vu0::Vec::Of(turn.r[1]), k);
        *(Vu0::Vec*)&rows.r[2] = Vu0::MulX(Vu0::Vec::Of(turn.r[2]), k);
        u128 from = Vu0::Q(*pos);
        *(Vu0::Vec*)&weight = k;
        CopyMatrix(&scaled, &rows);
        Vu0::Q(end) = Vu0::Add(from, Vu0::Rotate(scaled, Vu0::Q(*step)));
        if (TestOwnerGraphSpan(self, pos, &end, 1, &span) != 0 && best < span.time[1]) {
            best = span.time[1];
            Vu0::Q(reached) = Vu0::Q(span.q[1]);
            if (1.0f <= best) break;
        }
    }
    Vu0::Q(*step) = Vu0::DivX(Vu0::Sub(Vu0::Q(reached), Vu0::Q(*pos)), Vu0::ScalarMoved(scale));
}

// A random point on the graph's triangles: one picked by its area, then a point inside it.
void PickRandomPointOnPointGraph(PointGraphObject* self, Vec4* out)
{
    Vec4 e1;
    Vec4 e2;
    GraphTri* t;
    f32 total = 0.0f;
    s32 i;
    // Pick a triangle with odds by its area (twice the area: the cross product's z).
    for (i = 0; i < self->graph.triCount; i++) {
        t = (GraphTri*)(self->graph.tris + i * 12);
        Vu0::Q(e1) = Vu0::Sub(Vu0::Vec::Of(*t->corner[1]), Vu0::Vec::Of(*t->corner[0])).q;
        Vu0::Q(e2) = Vu0::Sub(Vu0::Vec::Of(*t->corner[2]), Vu0::Vec::Of(*t->corner[0])).q;
        total += e1.x * e2.y - e1.y * e2.x;
    }
    f32 r = RandomFloatInRange(0.0f, total);
    for (i = 0; i < self->graph.triCount; i++) {
        t = (GraphTri*)(self->graph.tris + i * 12);
        Vu0::Q(e1) = Vu0::Sub(Vu0::Vec::Of(*t->corner[1]), Vu0::Vec::Of(*t->corner[0])).q;
        Vu0::Q(e2) = Vu0::Sub(Vu0::Vec::Of(*t->corner[2]), Vu0::Vec::Of(*t->corner[0])).q;
        r -= e1.x * e2.y - e1.y * e2.x;
        if (r < 0.0f) {
            break;
        }
    }
    // A uniform point inside it: fold the square's far half back over the triangle.
    f32 u = RandomFloatInRange(0.0f, 1.0f);
    f32 v = RandomFloatInRange(0.0f, 1.0f);
    if (1.0f < u + v) {
        u = 1.0f - u;
        v = 1.0f - v;
    }
    Vu0::Vec su = Vu0::Vec::Scalar(u);
    Vu0::Vec a = Vu0::Vec::Of(*t->corner[0]);
    Vu0::Vec sv = Vu0::Vec::Scalar(v);
    Vu0::Vec b = Vu0::Vec::Of(*t->corner[1]);
    Vu0::Vec sw = Vu0::Vec::Scalar(1.0f - u - v);
    Vu0::Vec c = Vu0::Vec::Of(*t->corner[2]);
    Vu0::Q(*out) = Vu0::MulXSum3(a, su, b, sv, c, sw).q;
}

// Sets the screen's owner and flushes the data cache when it changes.
void SetScreenOwner(s32 value)
{
    if (g_screenOwner != value) {
        SyncDataCache(0);
        g_screenOwner = value;
    }
}

// Sets the screen's owner to none.
void ClearScreenOwner(s32 owner)
{
    g_screenOwner = 0;
}

// Sets the list's link offset to 0x38: the list's nodes are linked through that field.
void SetTargetVectorListLinkOffset()
{
    SetListLinkOffset(&g_targetVectors.list, 0x38);
}

// Empties the global target-vector list.
void ClearTargetVectorList(void)
{
    ClearList(&g_targetVectors.list);
}

// Initialises a target vector object: the unit x vector at 0x40, its grab and release sounds, the
// climb's way chosen by the slope (-1), no height limit and no target id.
void InitTargetVector(TargetVector* self)
{
    InitObject(self);
    self->sideAxis = g_unitXVector;
    self->releaseSound = 9;
    self->grabSound = 8;
    self->climbFlip = -1;
    self->maxHeightAbove = 3.40282347e+38f;
    self->targetId = -1;
}

// Registers the object and appends it to the global target-vector list.
void RegisterTargetVector(TargetVector* self)
{
    RegisterObject(self);
    AppendToList(&g_targetVectors.list, self);
}

// Unregisters the object and removes it from the target-vector list.
void UnregisterTargetVector(TargetVector* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_targetVectors.list, self);
}

// Starts the object and, if it has a target id, finds the first object with that id (class 4) as
// its target.
void StartTargetVector(TargetVector* self)
{
    StartObject(self);
    if (self->targetId != -1) {
        self->target = (PathCurveObject*)FindFirstObjectById(self->world, 4, self->targetId, self);
    }
}

// Copies the object's data from src but keeps the list link of self.
void CopyTargetVector(TargetVector* self, TargetVector* src)
{
    PathCurveObjectLink link;
    link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}

// Reads the point's position (3 floats) from the stream and then its property records.
void LoadPointObject(PointObject* self, void* other)
{
    ReadBufferedVector3((BufferedStream*)other, &self->pos);
    ReadPropertyRecords(self, other);
}

// Gives back the object's position (at 0x40) converted from its parent's frame to world space.
void ConvertPositionToWorld(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames((PlacedObject*)self->parent, 0, (Vec4*)&((TransformObject*)self)->pos, out);
}

// Converts the point's position from its old parent's frame into value's and then reparents it.
void ReparentPointObject(PointObject* self, BaseObject* value)
{
    void* sub = &self->pos;
    TransformPointBetweenFrames((PlacedObject*)self->parent, (PlacedObject*)value, (Vec4*)sub, (Vec4*)sub);
    ReparentObject(self, value);
}

// Converts the point's position, in place, from the frame of other to world space.
void ConvertPointObjectPosition(PointObject* self, void* other)
{
    void* p = &self->pos;
    TransformPointBetweenFrames((PlacedObject*)other, 0, (Vec4*)p, (Vec4*)p);
}

// Loads the point and then reads its text string from the stream.
void LoadTextPointObject(TextPointObject* self, void* other)
{
    LoadPointObject(self, other);
    ReadBufferedString((BufferedStream*)other, &self->text);
}

// Sets the text point's label alpha and label scale (0x54, 0x58) to 0.5.
void ResetTextPointToHalf(TextPointObject* self)
{
    self->labelAlpha = 0.5f;
    self->labelScale = 0.5f;
}
