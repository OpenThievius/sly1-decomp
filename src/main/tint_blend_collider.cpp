// SPDX-License-Identifier: CC0-1.0
// Class 0x5E (ChainLink) and class 0x14 (TintBlendCollider), from 0x1DDCE0 to 0x1DFD48. Its .data opens
// with the vector InitChainLink reads (0x275730), just after the zeroed globals that close the
// previous file's, and ends at 0x2758D0, where aim_spot.cpp's starts; its .rodata is the one
// float SetTintBlendColliderState reads (0x24DCA8).
#include "common.h"
#include "render_frame.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "asm_functions.h"
#include "vu0.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "cone_volume.h"
#include "chain_link.h"
#include "world.h"
#include "screen_element.h"
#include "font.h"
#include "globals.h"
#include "game_progress.h"
#include "level_entry.h"
#include "message_body.h"
#include "hit_request.h"
#include "shapes.h"
#include "state_walker.h"
#include "pad_record.h"
#include "camera.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/pad_input.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/player.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/tint_blend_collider.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "attachment.h"

// The links StartTintBlendCollider resolves (ResolveObjectLinks: flags, id, offset), and the word after
// them that aligns the next table.
struct ColliderLink { s32 flags, id, offset; };
struct ColliderLinkTable { ColliderLink e[9]; s32 end; };

// The collider's effect (its frame) and a part's matrix attachment (OwnerSnapshotAttachment:
// the position it is given, here the velocity in the part's frame, and its rotation), as
// ControlTintBlendCollider reads them.
struct TintPart { u8 pad00[0x18]; PlacedObject* frame; };
struct TintBody { u8 pad00[0x20]; Vec4 pos; u8 pad30[0x40 - 0x30]; Mat3 rot; };

struct AttachedEffect { void** vtbl; };

// Descriptor slots called by their index.
typedef void (*LinkTargetFn)(void* self, void* a1, s32 a2);
typedef void (*AttachedEffectFn)(void* self);
typedef s32 (*PrepareHitFn)(void* self, void* a1, void* a2);
typedef void (*OwnerMessageFn)(void* self, void* message);
typedef void (*TintSelfFn)(void* self);

extern s32 g_movieChecksumFailed;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Cosine(f32 x);
void OrthonormalizeMatrix(Mat3* m);

Quad16 g_chainLinkDefaultTipOffset = { 0x42C80000, 0, 0, 0 };
Quad16 g_tintBlendHeadingWeightCurve = { { 0x3F800000, 0, 0, 0 } };
ColliderLinkTable g_tintBlendColliderLinks = { {
    { 0x0, 0x34D, 0x6DC }, { 0x0, 0x350, 0x758 }, { 0x4, 0x60, 0x748 },
    { 0x4, 0x50, 0x750 }, { 0x4, 0x34E, 0x744 }, { 0x2, 0x161, 0x588 },
    { 0x2, 0x162, 0x58C }, { 0x2, 0x163, 0x590 }, { 0x4, 0x160, 0x584 }
    }, 0 };
f32 g_tintSpringCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
f32 g_tintPositionSpringScale[1] = { 6.0f };
f32 g_tintRotationSpringScale = 3.0f;
Vec4 g_reachCurve = { 0.0f, 0.0f, 800.0f, 0.0f };
f32 g_reachRange[4] = { 0.0f, 800.0f, 0.0f, 0.0f };
f32 g_tintLeanCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_leanTiltFactor[4] = { 0.150000006f, 0.0f, 0.0f, 0.0f };
f32 D_00275820[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_tintBodyLeanFactor[4] = { -0.200000003f, 0.0f, 0.0f, 0.0f };
f32 g_tintSpeedInfluenceCurve[4] = { 0.0f, 0.00124999997f, 0.0f, 0.0f };
f32 g_tintStickInfluenceCurve[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
f32 g_tintSpeedInfluenceGain = 15.0f;
f32 g_tintStickInfluenceGain = 10.0f;
Vec4 g_tintBlendTimeCurve = { 1.0f, 0.0f, -0.75f, 0.0f };
f32 g_tintBlendPulseCurve[4] = { 0.699999988f, 0.300000012f, 0.0f, 0.0f };
f32 g_tintEffectImpulseScale = 0.5f;
f32 g_tintLaunchSpeed = 700.0f;
f32 g_tintLaunchLift = 650.0f;
f32 g_tintPushSpeedWithSpare = 650.0f;
f32 g_tintPushSpeed = 300.0f;
f32 g_tintBodyPushSpeed = 400.0f;
f32 g_tintBodyPushLift = -100.0f;
f32 g_tintBodySpinSpeed = 5.0f;
f32 D_002758B0[4] = { 1.5f, 0.0f, 0.0f, 0.0f };
f32 D_002758C0[4] = { 0.0f, 2.0f, 0.0f, 0.0f };

// Initialises the placed object and sets its tip offset (100 along x).
void InitChainLink(ChainLink* self)
{
    InitPlacedObject(self);
    self->tipOffset = g_chainLinkDefaultTipOffset;
}

// The start method of a chain link: starts the placed object and, unless its parent is a link
// (the head of a chain starts the chain), counts the links (each link's first child of the class),
// allocates the 0x40-byte step of each link (its object, position, length and the next link's
// offset) and the extra step of the tip; with fewer than two links and headSwings clear the chain
// is dropped.
void StartChainLink(ChainLink* self)
{
    PlacedObject* p;
    BaseObject* c;
    ChainStep* step;

    StartPlacedObject(self);
    if (self->parent != 0 && IsObjectOfKind(self->parent, 0x5E) != 0) {
        return;
    }
    // Count the links down the chain, each the first link among its object's children.
    p = self;
    if (self != 0) {
        do {
            self->stepCount++;
            c = (BaseObject*)p->children.head;
            while (c != 0 && IsObjectOfKind(c, 0x5E) == 0) {
                c = c->next;
            }
            p = (PlacedObject*)c;
        } while (c != 0);
    }
    if (self->stepCount < 2 && self->headSwings == 0) {
        self->stepCount = 0;
        return;
    }
    // One step per link and one for the tip: each link's object, position, length and the offset
    // of the next link (the tip offset for the last).
    self->stepCount++;
    self->steps = (ChainStep*)AllocateZeroedFrontMemory(self->stepCount << 6);
    step = self->steps;
    p = self;
    if (self != 0) {
        do {
            ((ChainLink*)p)->head = self;
            step->node = p;
            step->pos = p->worldPos;
            *(u32*)&step->length = Vu0::ToBits(Vu0::Length(Vu0::Q(p->pos)));
            c = (BaseObject*)p->children.head;
            while (c != 0 && IsObjectOfKind(c, 0x5E) == 0) {
                c = c->next;
            }
            p = (PlacedObject*)c;
            if (c != 0) {
                step->restOffset = p->pos;
            } else {
                step->restOffset = *(Vec4*)&self->tipOffset;
            }
            step++;
        } while (c != 0);
    }
    TransformPointBetweenFrames(step[-1].node, 0, &step[-1].restOffset, &step->pos);
    step->length = step[-1].length;
}

// The clock's dt, read through the clock's address.
static inline const f32& ClockDt(const GameClock* clock) { return clock->dt; }
// The product a b of two rotations, returned (g++'s named return value, so that the rows are
// stored where the caller's temporary is, with no address register). b's rows are read through a
// pointer (mul_rotation.h's Indexed forms: retail's `lqc2 0x30(v0); addiu v0, v0, 0x30; lqc2
// 0x10(v0)`); rows 0 and 1 store the result before the row local, row 2 after, as retail's P3 and
// else-branch products do (P1 and P2 order theirs either way).
static inline Mat3 MulRotationValue(const Mat3& a, const Mat3& b) return r
{
    const u128* p = (const u128*)&a;
    u128 row0 = p[0];
    u128 row1 = p[1];
    u128 row2 = p[2];
    const u128* q = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = *(u128*)&r.r[0] = Vu0::RotateRows(row0, row1, row2, q[0]);
    Vu0::Q(y) = *(u128*)&r.r[1] = Vu0::RotateRows(row0, row1, row2, q[1]);
    *(u128*)&r.r[2] = Vu0::Q(z) = Vu0::RotateRows(row0, row1, row2, q[2]);
}

// The same with b's rows read through Vu0::Q, which CSE folds into frame offsets: the R * M
// product, whose b is the frame's M (through a pointer the rows are read via the hoisted &M and the
// stores fall between them).
static inline Mat3 MulRotationValue2(const Mat3& a, const Mat3& b) return r
{
    const u128* p = (const u128*)&a;
    u128 row0 = p[0];
    u128 row1 = p[1];
    u128 row2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    *(u128*)&r.r[0] = Vu0::Q(x) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[0]));
    *(u128*)&r.r[1] = Vu0::Q(y) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[1]));
    *(u128*)&r.r[2] = Vu0::Q(z) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[2]));
}

// Steps the chain of links (once per frame): each link after the first is a point with a
// velocity and a fixed length. Gravity is added, then in sub-steps each link is bent back to within
// maxBend of the one before it, damped by drag, pulled by the bend stiffness, moved and set back to
// its length; at the end each link's object is turned along its segment.
void SimulateChain(ChainLink* self)
{
    typedef Vu0::Vec Vec;
    if (self->frameStamp == g_frameCount) {
        return;
    }
    self->frameStamp = g_frameCount;
    UpdateLinkConstraint(self);
    if (self->steps == 0) {
        return;
    }
    s32 first = self->headSwings != 0 ? 1 : 2;
    if (self->steps[first - 1].node->orientationAttachment != 0) {
        self->resync = 1;
        return;
    }
    s32 i;
    ChainStep* step;
    ChainStep* prev;
    Vec4 a;
    Vec4 d;
    Vec4 axis;
    Vec4 b;
    Vec4 c;
    // After a move: take the links' positions and motion from their objects again.
    if (self->resync != 0) {
        for (i = 0; i < self->stepCount - 1; i++) {
            step = &self->steps[i];
            step->pos = step->node->worldPos;
        }
        TransformPointBetweenFrames(step[-1].node, 0, &step[-1].restOffset, &step->pos);
        for (i = 0; i < self->stepCount - 1; i++) {
            ComputeObjectMotionInFrame(step->node, 0, &step[1].pos, &step[1].vel, 0, 0, 0);
        }
        self->resync = 0;
    }
    // The fixed head (and the second point, when the head does not swing) follow the object.
    step = self->steps;
    step->pos = self->worldPos;
    ComputeObjectMotionInFrame(self, 0, &step->pos, &step->vel, 0, 0, 0);
    if (self->headSwings == 0) {
        step++;
        TransformPointBetweenFrames(self, 0, &step[-1].restOffset, &step->pos);
        ComputeObjectMotionInFrame(self, 0, &step->pos, &step->vel, 0, 0, 0);
    }
    // Gravity on the free links.
    for (i = first; i < self->stepCount; i++) {
        step = &self->steps[i];
        *(Vec*)&step->vel = Vu0::MulAddX(Vec::Of(step->vel), Vec::Of(self->gravity), Vec::ScalarAt(ClockDt(&g_gameClock)));
    }
    f32 h = ClockDt(&g_gameClock) / (f32)self->iterations;
    s32 k;
    for (k = 0; k < self->iterations; k++) {
        // The direction the first free link bends from.
        if (self->headSwings != 0) {
            *(Vec*)&d = Vu0::RotateUntied(self->initialRot, Vec::Of(self->steps[0].restOffset));
            if (self->parent != 0) {
                *(Vec*)&d = Vu0::RotateUntied(((PlacedObject*)self->parent)->worldRot, Vec::Of(d));
            }
        } else {
            *(Vec*)&d = Vu0::Sub(Vec::Of(self->steps[1].pos), Vec::Of(self->steps[0].pos));
        }
        // Each link: bent back within maxBend of the one before, damped, pulled straight by the
        // bend stiffness, and moved.
        for (i = first; i < self->stepCount; i++) {
            step = &self->steps[i];
            prev = &self->steps[i - 1];
            *(Vec*)&a = Vu0::Sub(Vec::Of(step->pos), Vec::Of(prev->pos));
            *(Vec*)&b = Vu0::Sub(Vec::Of(step->vel), Vec::Of(prev->vel));
            f32 angle = ComputeAngleBetweenVectors(&a, &d, &axis);
            if (self->maxBend < angle) {
                Mat3 r;
                BuildAxisAngleMatrix(&axis, angle - self->maxBend, &r);
                *(Vec*)&a = Vu0::Rotate(r, Vec::Of(a));
                *(Vec*)&step->pos = Vu0::Add(Vec::Of(prev->pos), Vec::Of(a));
            }
            f32 one = 1.0f;
            f32 rel = -self->relDrag * h;
            rel = one <? rel;
            f32 drag = -self->drag * h;
            drag = one <? drag;
            f32 bend = self->bendStiffness * angle * h;
            *(Vec*)&c = Vu0::Cross(Vec::Of(axis), Vec::Of(a));
            *(Vec*)&step->vel = Vu0::MulAddX3(Vec::Of(step->vel), Vec::Scalar(rel), Vec::Of(b), Vec::Scalar(drag),
                                             Vec::Of(step->vel), Vec::Scalar(bend), Vec::Of(c));
            *(Vec*)&step->pos = Vu0::MulAddX(Vec::Of(step->pos), Vec::Of(step->vel), Vec::Scalar(h));
            d = a;
        }
        // Then set each link back to its length; along the segment it moves as the link before.
        for (i = first; i < self->stepCount; i++) {
            step = &self->steps[i];
            prev = &self->steps[i - 1];
            Vec diff = Vu0::Sub(Vec::Of(step->pos), Vec::Of(prev->pos));
            *(Vec*)&axis = diff;
            *(Vec*)&axis = Vu0::NormalizeOr(diff, Vec::Of(g_unitXVector));
            *(Vec*)&step->pos = Vu0::MulAddX(Vec::Of(prev->pos), Vec::Of(axis), Vec::ScalarAt(step->length));
            Vec4 along;
            Vec4 rest;
            SplitVectorAlongAxis(&prev->vel, &axis, &along, 0);
            SplitVectorAlongAxis(&step->vel, &axis, 0, &rest);
            *(Vec*)&step->vel = Vu0::Add(Vec::Of(along), Vec::Of(rest));
        }
    }
    Vec4 v;
    Mat3 R;
    Mat3 M;
    Mat3 m;
    // Turn each link's object along its segment, down the chain from the head's frame.
    if (self->headSwings != 0) {
        if (self->parent != 0) {
            m = ((PlacedObject*)self->parent)->worldRot;
        } else {
            m = g_identityMatrix;
        }
    } else {
        m = self->worldRot;
    }
    for (i = first - 1; i < self->stepCount - 1; i++) {
        step = &self->steps[i];
        *(Vec*)&a = Vu0::Sub(Vec::Of(step[1].pos), Vec::Of(step->pos));
        LinkRecord* rec = step->node->linkRecord;
        if (rec != 0) {
            M = MulRotationValue(MulRotationValue(MulRotationValue(m, rec->m[1]), step->node->initialRot),
                                 step->node->linkRecord->m[0]);
        } else {
            M = MulRotationValue(m, step->node->initialRot);
        }
        *(Vec*)&v = Vu0::Rotate(M, Vec::Of(step->restOffset));
        BuildRotationBetweenVectors(&v, &a, (f32*)&R);
        M = MulRotationValue2(R, M);
        OrthonormalizeMatrix(&M);
        step->node->worldRot = M;
        step->node->rot = MultiplyByTransposedMatrix3x3(m, M);
        m = M;
    }
    PlacedObject* last = self->steps[first - 1].node;
    if (last->desc->recomputeFrame != 0) {
        last->desc->recomputeFrame(last);
    }
}

// Marks the chain for a resync when this link is its head (it was moved), and copies the other
// object's frame.
void CopyChainLinkFrame(ChainLink* self, PlacedObject* other)
{
    if (self->head == self) {
        self->resync = 1;
    }
    CopyPlacedObjectFrame(self, other);
}

// Initialises the turning collider, takes its heading from its rotation, builds the heading
// matrix, sets state -1 and a tint start time far in the past (-10).
void InitTintBlendCollider(TintBlendCollider* self)
{
    f32 f;

    InitTurningCollider(self);
    f = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->heading = f;
    BuildAxisAngleMatrix(&g_unitZVector, f, &self->headingMatrix);
    self->state = -1;
    self->tintStartTime = -10.0f;
    (*(Quad16*)&self->headingWeightCurve) = g_tintBlendHeadingWeightCurve;
}

// The start method of the tint collider: starts the turning collider, resolves its nine links and
// its followed mesh, attaches matrix attachments to its two linked objects, makes its state walker
// and enters state 0, or state 1 when f73C or the player is missing. Retail's code stores literal
// 1s (no local holds the 1), tests one `||` condition and compares g_player as a pointer.
void StartTintBlendCollider(TintBlendCollider* self)
{
    TintBlendCollider* s = self;
    s32 flag;

    StartTurningCollider(self);
    ResolveObjectLinks(self, 9, (ObjectLink*)&g_tintBlendColliderLinks);
    ((LinkTargetFn)s->desc03()->copyMeshesInFrame)(self, s->followedMesh, 1);
    AddMatrixAttachment((PlacedObject*)s->primaryPart, 5, (Attachment**)&s->primaryPartAttachment);
    ((u8*)s->primaryPartAttachment)[0x10] = 1;
    ((u8*)s->primaryPartAttachment)[0x11] = 1;
    ((AttachedEffectFn)((AttachedEffect*)s->primaryPart)->vtbl[47])(s->primaryPart);
    AddMatrixAttachment((PlacedObject*)s->secondaryPart, 5, (Attachment**)&s->secondaryPartAttachment);
    ((u8*)s->secondaryPartAttachment)[0x11] = 1;
    ((AttachedEffectFn)((AttachedEffect*)s->secondaryPart)->vtbl[47])(s->secondaryPart);
    s->walker = (StateWalker*)CreateStateWalker((StateGraph*)s->walkerGraph, self, -1, 1);
    if (s->f73C == 0 || g_player == 0) {
        flag = 1;
    } else {
        flag = 0;
    }
    SetTintBlendColliderState(self, flag);
    s->data.pickupReachObject = self;
    s->data.pickupReachRadius = 150.0f;
}

// The collider's per-frame update: the turning collider's, resets its orientation when an
// attachment drives it, sends the contacts it holds to their claiming owners (method 0x47, then
// slot 80) and frees them, sets the springs of its attached object from a curve of the time since
// the tint began, and ends the tint two seconds after the state left 2.
void UpdateTintBlendCollider(TintBlendCollider* self, f32 dt)
{
    HitRequest loc;
    f32 springScale;
    BodyContact* contact;
    Collider* owner;
    s32 v;
    s32 idx;

    UpdateTurningCollider(self, dt);
    if (HasAnimationDrivenAttachment(self) != 0) {
        ResetTintBlendColliderOrientation(self);
    }
    // The contacts held this frame knock back the colliders that claim them.
    BodyContact* head = ((BodyContact*)self->heldContacts);
    if (head != 0) {
        contact = head;
        do {
            idx = (contact->end[0].body != self);
            owner = contact->end[1 - idx].part;
            while (owner != 0 && owner->partMode == 0) {
                owner = (Collider*)owner->parent;
            }
            if (owner != 0) {
                v = owner->partMode;
                if (v == 1 || v == 4) {
                    InitHitRequest(&loc, HIT_KIND_KNOCKBACK, owner);
                    while (owner != 0) {
                        if (((PrepareHitFn)owner->desc03()->prepareHit)(owner, contact, &loc)) {
                            break;
                        }
                        owner = (Collider*)owner->parent;
                    }
                    ((OwnerMessageFn*)self->desc)[80](self, &loc);
                }
            }
            contact = contact->next;
        } while (contact != 0);
        FreePooledContactChain(self->world, ((BodyContact*)self->heldContacts));
        self->heldContacts = 0;
    }
    // The attached part's springs, by the time since the tint began.
    {
        f32 d = g_gameClock.time - self->tintStartTime;
        f32 x = g_tintSpringCurve[0] + d * (g_tintSpringCurve[1] + d * g_tintSpringCurve[2]);
        f32 c0 = ((f32*)&g_unitRange)[0];
        f32 c1 = ((f32*)&g_unitRange)[1];
        if (x < c0) {
            springScale = c0;
        } else if (c1 < x) {
            springScale = c1;
        } else {
            springScale = x;
        }
    }
    SetScaledPositionSpring((PlacedObject*)self->primaryPart, springScale * g_tintPositionSpringScale[0]);
    SetScaledRotationSpring((PlacedObject*)self->primaryPart, springScale * g_tintRotationSpringScale);
    if (self->tinted != 0 && self->state != 2) {
        f32 e = g_gameClock.time - self->tintFadeTime;
        if (2.0f < e) {
            self->tinted = 0;
        }
    }
}

// Recomputes the steering heading and pitch for this frame, stores the heading, rebuilds the
// yaw-pitch matrix and sets the heading velocity to (-speed, 0, 0).
void ResetTintBlendColliderOrientation(TintBlendCollider* self)
{
    f32 heading, pitch, speed;
    ComputeObjectSteeringHeading(g_frameDt, self->heading, self, 0, 0, &heading, &pitch, &speed);
    self->heading = heading;
    BuildYawPitchMatrix(heading, pitch, &self->headingMatrix);
    Vu0::Q(self->headingVelocity) = Vu0::FromFloats(-speed, 0.0f, 0.0f);
}

// Finishes the switched collider and returns it to state 1.
void FinishTintBlendColliderRequest(TintBlendCollider* self)
{
    FinishSwitchedCollider(self);
    SetTintBlendColliderState(self, 1);
}

// A tuning curve at z: poly[0] + poly[1] z + poly[2] z^2.
static inline f32 Quadratic(const f32* poly, f32 z)
{
    return poly[0] + z * (poly[1] + z * poly[2]);
}

// The rows of m, each turned by r, returned by value (g++'s named return value).
static inline Mat3 RotatedRows(const Mat3& r, const Mat3& m) return out
{
    const u128* q = (const u128*)&m;
    Mat3 t;
    Vu0::Q(t.r[0]) = Vu0::RotateUntied(r, q[0]);
    out.r[0] = t.r[0];
    Vu0::Q(t.r[1]) = Vu0::RotateUntied(r, q[1]);
    out.r[1] = t.r[1];
    Vu0::Q(t.r[2]) = Vu0::RotateUntied(r, q[2]);
    out.r[2] = t.r[2];
}

// Slot 0x134: the collider under the pad. It follows the state walker's keys, turns to the
// stick's heading through the camera, leans and reaches by the stick's deflection (the tuning
// curves at g_reachCurve to g_tintStickInfluenceGain), sets its orientation and its effect's body rotation,
// and blends the body's velocity towards the stick.
void ControlTintBlendCollider(TintBlendCollider* self, f32 dt, PadRecord* pad)
{
    Vec4 offset;
    Vec4 axis;
    Mat3 tilt;
    Mat3 turn;
    Mat3 m;
    Mat3 rot;
    s32 cur;
    s32 tgt;
    f32 stick;
    if (HasAnimationDrivenAttachment(self) != 0) {
        return;
    }
    GetStateWalkerCurrentKey(self->walker, &cur);
    GetStateWalkerTargetKey(self->walker, &tgt);
    if (self->state == 2) {
        if (cur == 0x352) {
            ((TintSelfFn*)self->desc)[84](self);
        } else if (self->pressArmed != 0 && 0.7f < pad->secondStickMagnitude) {
            ((TintSelfFn*)self->desc)[84](self);
            TeleportStateWalker((StateWalker*)self->walker, 0x352);
            GetStateWalkerCurrentKey(self->walker, &cur);
            GetStateWalkerTargetKey(self->walker, &tgt);
        }
    }
    if ((u32)(cur - 0x352) >= 2) {
        return;
    }
    if (tgt != -1 && tgt != 0x352 && tgt != 0x353) {
        return;
    }
    HandleStepSequenceSkipButtons(self, pad);
    if (IsTopCameraController(&g_camera->baseController) == 0 && 0.7f < pad->secondStickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 1, &self->heading);
        if (__builtin_fabsf(WrapAngle(self->heading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x))) < 0.5f && g_movieChecksumFailed == 0) {
            SetStateWalkerTarget((StateWalker*)self->walker, 0x353);
        }
    } else {
        SetStateWalkerTarget((StateWalker*)self->walker, 0x352);
    }
    ComputeCameraRelativeStickHeading(g_camera, pad, 0, &stick);
    f32 reach = ((ValueRange*)g_reachRange)->Clamp(Quadratic(&g_reachCurve.x, pad->stickMagnitude));
    ComputePolarOffset((Vec3*)&offset, stick + 3.14159274f, reach, 0.0f);
    ComputePolarOffset((Vec3*)&axis, stick, 1.0f, 0.0f);
    Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(axis));
    f32 lean = g_unitRange.Limit(Quadratic(g_tintLeanCurve, pad->stickMagnitude));
    BuildAxisAngleMatrix(&axis, g_leanTiltFactor[0] * lean, &tilt);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &turn);
    // Row 0 is stored after rows 1 and 2: the six stores of this block tie in sched1 and go in
    // the order they are written (docs/toolchain/sched1.md, "Argument moves held back").
    u128 row0 = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[0]));
    Vu0::Q(self->headingMatrix.r[1]) = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[1]));
    Vu0::Q(self->headingMatrix.r[2]) = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[2]));
    Vu0::Q(self->headingMatrix.r[0]) = row0;
    m = self->headingMatrix;
    Vu0::Q(self->headingVelocity) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(offset));
    rot = m;
    // The second curve's amount, computed and never used: the call below takes the first
    // one's. Retail's data has the curve (D_00275820, the same shape as g_tintLeanCurve) between
    // the two scales and no code reads it; the statement leaves no instruction, but its
    // clamp's test ends the block here, which holds the call's arguments back behind the
    // stores, and its sums are scheduled among the rows' loads (docs/toolchain/sched1.md,
    // "Argument moves held back").
    f32 lean2 = g_unitRange.Limit(Quadratic(D_00275820, pad->stickMagnitude));
    BuildAxisAngleMatrix(&axis, g_tintBodyLeanFactor[0] * lean, &m);
    PlacedObject* frame = ((TintPart*)self->primaryPart)->frame;
    rot = MultiplyByTransposedMatrix3x3(frame->worldRot, RotatedRows(m, frame->worldRot));
    ((TintBody*)self->primaryPartAttachment)->rot = rot;
    ((TintBody*)self->secondaryPartAttachment)->rot = rot;
    f32 speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
    f32 k;
    if (0.0f < speed) {
        k = g_tintSpeedInfluenceGain * g_unitRange.Clamp(Quadratic(g_tintSpeedInfluenceCurve, speed)) / speed;
    } else {
        k = 0.0f;
    }
    f32 w = g_tintStickInfluenceGain * g_unitRange.Clamp(Quadratic(g_tintStickInfluenceCurve, pad->stickMagnitude));
    ComputePolarOffset((Vec3*)&axis, stick, 1.0f, 0.0f);
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(k), Vu0::Q(axis), Vu0::Scalar(w));
    Vu0::Q(((TintBody*)self->primaryPartAttachment)->pos) = Vu0::RotateTransposedMembers(((TintPart*)self->primaryPart)->frame->worldRot, Vu0::Q(vel));
    if (self->f73C != 0 && g_player != 0 && (pad->flags & 0x40)) {
        ClearPadPressedBits(pad, 0x40);
        SetTintBlendColliderState(self, 0);
    }
}

// Applies the base activation and clears the tinted flag when the collider is deactivated.
void SetTintBlendColliderTracked(TintBlendCollider* self, void* p)
{
    HandleSwitchedColliderActivation(self, p);
    if (p == 0) {
        self->tinted = 0;
    }
}

struct UnitClamp {
    static f32 Of(f32 v, f32 lo, f32 hi)
    {
        return v < lo ? lo : (hi < v ? hi : v);
    }
};

// Draws the collider with its tint colour set: while tinted, the base colour is blended toward a
// fixed colour by the product of two curves, one of the time since the tint faded, the other of a
// cosine that pulses 10 times a second from the time the tint started; untinted it is the base
// colour. The colour is set on the object's tree record and the placed object's transform applied.
void ApplyTintBlendColliderTint(TintBlendCollider* self, void* cam, void* xf)
{
    Rgba4 out;
    Rgba4 col;
    f32 t;
    if (!(self->flags & 0x100000000UL)) {
        *(u32*)&col = 0x800000A0;
        if (self->tinted != 0) {
            if (self->state != 2) {
                t = (g_gameClock.time - self->tintFadeTime) * 0.5f;
            } else {
                t = 0.0f;
            }
            f32 r = Cosine((g_gameClock.time - self->tintStartTime) * 10.0f);
            f32 a = g_tintBlendTimeCurve.x + t * (g_tintBlendTimeCurve.y + t * g_tintBlendTimeCurve.z);
            a = UnitClamp::Of(a, ((f32*)&g_unitRange)[0], ((f32*)&g_unitRange)[1]);
            f32 b = g_tintBlendPulseCurve[0] + r * (g_tintBlendPulseCurve[1] + r * g_tintBlendPulseCurve[2]);
            b = UnitClamp::Of(b, ((f32*)&g_unitRange)[0], ((f32*)&g_unitRange)[1]);
            f32 k = a * b;
            f32 inv = 1.0f - k;
            out.r = (s32)(inv * g_defaultModelColor.r + k * col.r);
            out.g = (s32)(inv * g_defaultModelColor.g + k * col.g);
            out.b = (s32)(inv * g_defaultModelColor.b + k * col.b);
            out.a = g_defaultModelColor.a;
        } else {
            out = g_defaultModelColor.color;
        }
        SetObjectTreeRecordValue(self, *(u32*)&out);
        ApplyPlacedObjectTransform(self, (Camera*)cam, (ScaledTransform*)xf);
    }
}

// The pending impulse of a tint-blend collider: its frame vector, taken into the attached
// effect's frame and scaled by g_tintEffectImpulseScale, comes off the effect's velocity; then the collider's
// own step, with the flag passed through.
void ApplyTintBlendColliderPendingImpulse(TintBlendCollider* self, s32 moved)
{
    Vec4 local;
    Vec4 k;
    u128 s = Vu0::FromFloatAt(g_tintEffectImpulseScale);
    PlacedObject* effect = (PlacedObject*)self->primaryPart;
    Vu0::Q(local) = Vu0::RotateTransposed(((PlacedObject*)effect->parent)->worldRot, Vu0::Q(self->pendingLinear));
    u128 v = Vu0::Q(effect->velocity);
    Vu0::Q(k) = s;
    Vu0::Q(effect->velocity) = Vu0::Sub(v, Vu0::MulX(Vu0::Q(local), s));
    ApplyColliderPendingImpulse(self, moved);
}

// Whether a request is refused: mode 5, states 0, 2 or 3, an object already tinted or a held
// pad-select flag.
s32 IsTintBlendColliderImmuneToHit(TintBlendCollider* self, s32 mode)
{
    if (mode == HIT_KIND_PIT || self->state == 2 || self->state == 0 || self->state == 3 || self->tinted != 0 || IsPadSelectFlagHeld(self->world) != 0) return 1;
    return 0;
}

// After a tint request, sends the other collider (a player) off along this collider's horizontal
// velocity with a fixed speed and vertical speed, faces it back along that direction and puts it in
// state 4 sub-state 0x2B.
void ContinueTintBlendColliderRequest(TintBlendCollider* self, TintBlendCollider* other)
{
    Vec4 d = self->velocity;
    d.z = 0.0f;
    u128& q = Vu0::Q(d);
    Vec4 k;
    u128 n = Vu0::NormalizeOr(q, Vu0::Q(g_unitXVector));
    Vu0::Q(k) = Vu0::FromFloatAt(g_tintLaunchSpeed);
    f32 z = g_tintLaunchLift;
    q = Vu0::MulX(n, Vu0::Q(k));
    d.z = z;
    other->desc02()->setVelocity(other, &d);
    other->heading = WrapAngle(ArctangentOfRatio(d.y, d.x) + 3.1415927f);
    TurnColliderTowardHeading(other);
    SetPlayerState((Player*)other, 4, 0x2B);
}

// The collider's answer to a request: refused (0) when method 0x4B says so; otherwise it takes the
// tint when a count allows (HasLuckyCharm), clears the root's state bits and, for a request of mode
// 0 that has a reply, calls it and throws the collider and its attached object away from its
// horizontal heading with fixed speeds and a spin.
s32 ApplyHitToTintBlendCollider(TintBlendCollider* self, HitRequest* req)
{
    if (self->desc05()->isImmuneToHit(self, req->kind)) {
        return 0;
    }
    if (HasLuckyCharm()) {
        self->tinted = 1;
    }
    self->tintStartTime = g_gameClock.time;
    ClearRootObjectStateBits(self->world, self, 7);
    // A knockback with a reply: throw the collider and its part away along its heading.
    if (req->kind == HIT_KIND_KNOCKBACK && req->onHit != 0) {
        req->onHit(req->context, self);
        {
        Vec4 dir;
        Vec4 v;
        Vec4 w;
        const Vec4* fb = &g_unitXVector;
        dir = self->velocity;
        dir.z = 0.0f;
        u128 len = Vu0::Length(Vu0::Q(dir));
        if (Vu0::ToFloatMoved(len) < 0.0001f) {
            dir = *fb;
        } else {
            Vu0::Set(dir, Vu0::DivX(Vu0::Q(dir), len));
        }
        if (HasLuckyCharm()) {
            Vu0::Set(v, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintPushSpeedWithSpare)));
        } else {
            Vu0::Set(v, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintPushSpeed)));
        }
        self->desc02()->setVelocity(self, &v);
        Vu0::Set(v, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintBodyPushSpeed)));
        v.z = g_tintBodyPushLift;
        TransformDirectionBetweenFrames(0, (PlacedObject*)(((PlacedObject*)self->primaryPart)->parent), &v, &v);
        ((PlacedObject*)self->primaryPart)->desc02()->setVelocity((PlacedObject*)self->primaryPart, &v);
        Vu0::Set(dir, Vu0::FromFloats(-dir.y, dir.x, 0.0f));
        Vu0::Set(w, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintBodySpinSpeed)));
        TransformDirectionBetweenFrames(0, (PlacedObject*)(((PlacedObject*)self->primaryPart)->parent), &w, &w);
        ((PlacedObject*)self->primaryPart)->desc02()->setSpin((PlacedObject*)self->primaryPart, &w);
}
    }
    HitRequestOrNotice msg;
    // With a charm it is only tinted (state 2); without, Sly is put back in and knocked away
    // (state 3).
    if (HasLuckyCharm() || g_player == 0) {
        SetTintBlendColliderState(self, 2);
    } else {
        g_player->desc->addToParent(g_player);
        g_player->desc02()->copyFrameFrom(g_player, (PlacedObject*)self->playerFrameObject);
        ((BaseObject*)self->playerFrameObject)->desc->removeFromParent((BaseObject*)self->playerFrameObject);
        ActivateSwitchedCollider(g_player);
        SetTintBlendColliderState(self, 3);
        InitHitRequest(&msg.request, HIT_KIND_KNOCKBACK, self);
        msg.request.onHit = (void (*)(void*, void*))ContinueTintBlendColliderRequest;
        g_player->desc05()->applyHit(g_player, &msg.request);
        self->partMode = 3;
    }
    msg.notice.receiver = self;
    msg.notice.source = req->source;
    self->desc->sendNotification(self, 0x17, &msg.notice);
    return 1;
}

// Extracts the contacts by part mode into its list at +0x740, then collects the turning
// collider's contacts.
void CollectTintBlendColliderContacts(TintBlendCollider* self)
{
    ExtractContactsByPartMode(self, (BodyContact**)&self->heldContacts);
    CollectTurningColliderContacts(self);
}

// The contact (BodyContact) the slot fills: its friction (0x94) and its bounce (0x98), cleared as an
// integer.
struct TintBlendOutput { u8 pad0[0x94]; f32 contactValue; s32 bounce; };

typedef s32 (*TintBlendTestFn)(void* self, void* out, s32 end);

// Sets the contact's value: when the class's method 56 says so, a quadratic ramp in the time
// since the tint started, clamped to the unit range and scaled by a constant; otherwise 0.
void ComputeTintBlendColliderContactValue(TintBlendCollider* self, void* out, s32 end)
{
    TintBlendCollider* obj = self;
    TintBlendOutput* o = (TintBlendOutput*)out;

    if (((TintBlendTestFn)obj->desc06()->isGroundContact)(self, out, end)) {
        f32 d = g_gameTime - obj->tintStartTime;
        f32 lo = ((f32*)&g_unitRange)[0];
        f32 hi = ((f32*)&g_unitRange)[1];
        f32 v = D_002758C0[0] + d * (D_002758C0[1] + d * D_002758C0[2]);
        f32 r;
        if (v < lo) {
            r = lo;
        } else if (hi < v) {
            r = hi;
        } else {
            r = v;
        }
        f32 k = D_002758B0[0];
        o->bounce = 0;
        o->contactValue = r * k;
    } else {
        o->contactValue = 0.0f;
        o->bounce = 0;
    }
}

// Tracks the walker: notification 0x13 from its player sets f738 to 1 for message 0x15E and 0
// for 0x15F (0x14 only reads the walker's keys), then the base handling runs.
void HandleTintBlendColliderNotification(TintBlendCollider* self, s32 code, MessageBody* rec)
{
    s32 loc[2];

    // 0x14, the walker changed: its keys are read and not used.
    if (code != 0x13) {
        if (code == 0x14) {
            if (rec == (MessageBody*)self->walker) {
                GetStateWalkerCurrentKey((StateWalker*)rec, &loc[0]);
                GetStateWalkerTargetKey(self->walker, &loc[1]);
            }
        }
    } else {
        // 0x13 from the walker's player: messages 0x15E and 0x15F arm and disarm the press.
        StateWalker* dev = self->walker;
        s32 key = rec->sourceId;
        if (dev != 0 && key == (s32)dev->player) {
            s32 kind = rec->code;
            if (kind != 0x15E) {
                if (kind == 0x15F) {
                    self->pressArmed = 0;
                }
            } else {
                self->pressArmed = 1;
            }
        }
    }
    HandleSwitchedColliderNotification(self, code, rec);
}

// 1 while the collider is tinted, else 0.
s32 GetTintBlendColliderRequestPhase(TintBlendCollider* self)
{
    return self->tinted != 0;
}

// Changes the collider's state: leaving state 2 or 3 stamps the tint fade time; entering 0 or 1
// sets the walker's target (0x351, 0x352), and 2 or 3 teleport it to 0x354 or 0x355 (state 3 also
// sets partMode) with the fade time held; states 0, 2 and 3 clear the heading velocity and face
// along the heading.
void SetTintBlendColliderState(TintBlendCollider* self, s32 mode)
{
    s32 old = self->state;
    if (mode != old) {
        // Leaving a hit state (2, 3): the tint starts to fade.
        switch (old) {
        case 2:
            self->tintFadeTime = g_gameClock.time;
            break;
        case 3:
            self->partMode = 0;
            self->tintFadeTime = g_gameClock.time;
            break;
        }
        // 0 and 1 walk the walker to their keys (0x351, 0x352); the hit states 2 (with a charm)
        // and 3 (without one, Sly is thrown off) jump it to theirs, the tint held.
        switch (mode) {
        case 0:
            SetStateWalkerTarget((StateWalker*)self->walker, 0x351);
            break;
        case 1:
            SetStateWalkerTarget((StateWalker*)self->walker, 0x352);
            break;
        case 2:
            TeleportStateWalker((StateWalker*)self->walker, 0x354);
            self->tintFadeTime = 3.40282347e+38f;
            break;
        case 3:
            TeleportStateWalker((StateWalker*)self->walker, 0x355);
            self->partMode = mode;
            self->tintFadeTime = 3.40282347e+38f;
            break;
        }
        // Only state 1 can be hit and reached: it alone keeps its heading velocity and its
        // pickup reach.
        switch (mode) {
        case 0:
        case 2:
        case 3:
            self->headingVelocity = g_zeroVector;
            BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->headingMatrix);

            self->data.pickupReachActive = 0;
            break;
        default:
            self->data.pickupReachActive = 1;
            break;
        }
        self->state = mode;
        self->stateTime = g_gameClock.time;
    }
}
