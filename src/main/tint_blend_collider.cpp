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
#include "player_state.h"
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

// The class of a chain link (IsObjectOfKind).
#define OBJECT_CLASS_CHAIN_LINK 0x5E

// TintBlendCollider::state [inference: the names, from what each state does].
enum TintBlendState {
    TINT_BLEND_STATE_PARKED = 0,    // still and not hittable: Cross while steered (with f73C), or at start with f73C and Sly in the level
    TINT_BLEND_STATE_STEERED = 1,   // Sly steers it with the sticks; the only state a hit lands in
    TINT_BLEND_STATE_HIT = 2,       // hit while Sly has a lucky charm: it only blends red
    TINT_BLEND_STATE_THROWN = 3,    // hit without a charm: Sly is put back in the world and knocked away
};

// The keys of its state walker.
enum TintBlendWalkerKey {
    TINT_WALKER_KEY_PARK = 0x351,   // TINT_BLEND_STATE_PARKED's target
    TINT_WALKER_KEY_STAND = 0x352,  // TINT_BLEND_STATE_STEERED's target, and where it stands while steered
    TINT_WALKER_KEY_MOVE = 0x353,   // steered and moving: the stick points about the way it faces
    TINT_WALKER_KEY_HIT = 0x354,    // TINT_BLEND_STATE_HIT's (teleported to)
    TINT_WALKER_KEY_THROWN = 0x355, // TINT_BLEND_STATE_THROWN's (teleported to)
};

// The notifications HandleTintBlendColliderNotification reads and the one a hit sends, and the
// codes of the walker player's markers (ANIM_MARKER's code) that arm and disarm the second stick.
enum TintBlendNotice {
    TINT_NOTIFY_ANIM_MARKER = 0x13,     // msg->sourceId the animation player, msg->code the marker
    TINT_NOTIFY_WALKER_ARRIVED = 0x14,  // msg is the state walker that reached its key
    TINT_NOTIFY_HIT = 0x17,             // sent to itself when a hit lands
};
#define TINT_MARKER_ARM_PRESS 0x15E
#define TINT_MARKER_DISARM_PRESS 0x15F

// While the hit state lasts, the fade time is held at the largest float (FLT_MAX).
#define TINT_FADE_TIME_HELD 3.40282347e+38f
// The colour it blends toward while tinted (RGBA 0xA0, 0, 0, 0x80: red, as Rgba4 bytes).
#define TINT_BLEND_HIT_COLOR 0x800000A0
// How hard the second stick must be pushed to move it (and to fire the armed press).
#define TINT_STICK_THRESHOLD 0.7f
// Its pickup reach radius.
#define TINT_PICKUP_REACH_RADIUS 150.0f

// The links StartTintBlendCollider resolves (ResolveObjectLinks: flags, id, offset), and the word after
// them that aligns the next table.
struct ColliderLink { s32 flags, id, offset; };
struct ColliderLinkTable { ColliderLink e[9]; s32 end; };

// Descriptor slots whose declared types differ from how these calls pass them.
typedef void (*CopyMeshesFn)(void* self, void* src, s32 flag);
typedef s32 (*PrepareHitFn)(void* self, void* contact, void* hit);
typedef void (*ApplyHitFn)(void* self, void* hit);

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

// Slot 0: initialises the placed object and sets its tip offset (100 along x).
void InitChainLink(ChainLink* self)
{
    InitPlacedObject(self);
    self->tipOffset = g_chainLinkDefaultTipOffset;
}

// Slot 16, the start method of a chain link: starts the placed object and, unless its parent is a
// link (the head of a chain starts the whole chain), counts the links down the chain, allocates a
// ChainStep for each (its object, position, length and the next link's offset) and one more for
// the tip; with fewer than two links and headSwings clear the chain is dropped.
void StartChainLink(ChainLink* self)
{
    PlacedObject* link;
    BaseObject* next;
    ChainStep* step;

    StartPlacedObject(self);
    if (self->parent != 0 && IsObjectOfKind(self->parent, OBJECT_CLASS_CHAIN_LINK) != 0) {
        return;
    }
    // Count the links down the chain, each the first link among its object's children. The sibling
    // walk stays written out twice, the `if` around a do-while is retail's loop shape: a `for`, or
    // an inline helper returning the next link (tried with one and with two variables), moves the
    // register copies.
    link = self;
    if (self != 0) {
        do {
            self->stepCount++;
            next = (BaseObject*)link->children.head;
            while (next != 0 && IsObjectOfKind(next, OBJECT_CLASS_CHAIN_LINK) == 0) {
                next = next->next;
            }
            link = (PlacedObject*)next;
        } while (next != 0);
    }
    if (self->stepCount < 2 && self->headSwings == 0) {
        self->stepCount = 0;
        return;
    }
    // One step per link and one for the tip: each link's object, position, length and the offset
    // of the next link (the tip offset for the last).
    self->stepCount++;
    self->steps = (ChainStep*)AllocateZeroedFrontMemory(self->stepCount * sizeof(ChainStep));
    step = self->steps;
    link = self;
    if (self != 0) {
        do {
            ((ChainLink*)link)->head = self;
            step->node = link;
            step->pos = link->worldPos;
            *(u32*)&step->length = Vu0::ToBits(Vu0::Length(Vu0::Q(link->pos)));
            next = (BaseObject*)link->children.head;
            while (next != 0 && IsObjectOfKind(next, OBJECT_CLASS_CHAIN_LINK) == 0) {
                next = next->next;
            }
            link = (PlacedObject*)next;
            if (next != 0) {
                step->restOffset = link->pos;
            } else {
                step->restOffset = *(Vec4*)&self->tipOffset;
            }
            step++;
        } while (next != 0);
    }
    // The tip: placed at the last link's tip offset, as long as the last link.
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
// velocity and a fixed length. Gravity is added, then in `iterations` sub-steps each link is bent
// back to within maxBend of the one before it, damped by relDrag (against the link before) and
// drag, pulled straight by the bend stiffness, moved and set back to its length; at the end each
// link's object is turned along its segment.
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
    // The first free point: the second when the head swings, else the third (the head's object
    // holds the first two).
    s32 first = self->headSwings != 0 ? 1 : 2;
    if (self->steps[first - 1].node->orientationAttachment != 0) {
        self->resync = 1;
        return;
    }
    s32 i;
    ChainStep* step;
    ChainStep* prev;
    Vec4 segment;
    Vec4 bendFrom;
    Vec4 axis;
    Vec4 relVel;
    Vec4 pull;
    // After a move: take the links' positions and motion from their objects again. (The motion
    // loop reads the same, last, step each time, as retail's does.)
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
    f32 subDt = ClockDt(&g_gameClock) / (f32)self->iterations;
    s32 iteration;
    for (iteration = 0; iteration < self->iterations; iteration++) {
        // The direction the first free link bends from: the head's rest offset in its frame, or
        // the fixed first segment.
        if (self->headSwings != 0) {
            *(Vec*)&bendFrom = Vu0::RotateUntied(self->initialRot, Vec::Of(self->steps[0].restOffset));
            if (self->parent != 0) {
                *(Vec*)&bendFrom = Vu0::RotateUntied(((PlacedObject*)self->parent)->worldRot, Vec::Of(bendFrom));
            }
        } else {
            *(Vec*)&bendFrom = Vu0::Sub(Vec::Of(self->steps[1].pos), Vec::Of(self->steps[0].pos));
        }
        // Each link: bent back within maxBend of the one before, damped, pulled straight by the
        // bend stiffness, and moved.
        for (i = first; i < self->stepCount; i++) {
            step = &self->steps[i];
            prev = &self->steps[i - 1];
            *(Vec*)&segment = Vu0::Sub(Vec::Of(step->pos), Vec::Of(prev->pos));
            *(Vec*)&relVel = Vu0::Sub(Vec::Of(step->vel), Vec::Of(prev->vel));
            f32 angle = ComputeAngleBetweenVectors(&segment, &bendFrom, &axis);
            if (self->maxBend < angle) {
                Mat3 unbend;
                BuildAxisAngleMatrix(&axis, angle - self->maxBend, &unbend);
                *(Vec*)&segment = Vu0::Rotate(unbend, Vec::Of(segment));
                *(Vec*)&step->pos = Vu0::Add(Vec::Of(prev->pos), Vec::Of(segment));
            }
            // The damping factors are capped at 1 (they are negative for a positive drag).
            f32 one = 1.0f;
            f32 relDamp = -self->relDrag * subDt;
            relDamp = one <? relDamp;
            f32 damp = -self->drag * subDt;
            damp = one <? damp;
            f32 bend = self->bendStiffness * angle * subDt;
            *(Vec*)&pull = Vu0::Cross(Vec::Of(axis), Vec::Of(segment));
            *(Vec*)&step->vel = Vu0::MulAddX3(Vec::Of(step->vel), Vec::Scalar(relDamp), Vec::Of(relVel), Vec::Scalar(damp),
                                             Vec::Of(step->vel), Vec::Scalar(bend), Vec::Of(pull));
            *(Vec*)&step->pos = Vu0::MulAddX(Vec::Of(step->pos), Vec::Of(step->vel), Vec::Scalar(subDt));
            bendFrom = segment;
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
    Vec4 restDir;
    Mat3 turn;
    Mat3 linkRot;
    Mat3 frameRot;
    // Turn each link's object along its segment, down the chain from the head's frame: its rest
    // rotation in the frame of the link before (through its link record when it has one), turned
    // so that its rest offset points along the segment.
    if (self->headSwings != 0) {
        if (self->parent != 0) {
            frameRot = ((PlacedObject*)self->parent)->worldRot;
        } else {
            frameRot = g_identityMatrix;
        }
    } else {
        frameRot = self->worldRot;
    }
    for (i = first - 1; i < self->stepCount - 1; i++) {
        step = &self->steps[i];
        *(Vec*)&segment = Vu0::Sub(Vec::Of(step[1].pos), Vec::Of(step->pos));
        LinkRecord* rec = step->node->linkRecord;
        if (rec != 0) {
            linkRot = MulRotationValue(MulRotationValue(MulRotationValue(frameRot, rec->m[1]), step->node->initialRot),
                                       step->node->linkRecord->m[0]);
        } else {
            linkRot = MulRotationValue(frameRot, step->node->initialRot);
        }
        *(Vec*)&restDir = Vu0::Rotate(linkRot, Vec::Of(step->restOffset));
        BuildRotationBetweenVectors(&restDir, &segment, (f32*)&turn);
        linkRot = MulRotationValue2(turn, linkRot);
        OrthonormalizeMatrix(&linkRot);
        step->node->worldRot = linkRot;
        step->node->rot = MultiplyByTransposedMatrix3x3(frameRot, linkRot);
        frameRot = linkRot;
    }
    // Recompute the frames from the first turned link down.
    PlacedObject* firstTurned = self->steps[first - 1].node;
    if (firstTurned->desc->recomputeFrame != 0) {
        firstTurned->desc->recomputeFrame(firstTurned);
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

// Slot 0: initialises the turning collider, takes its heading from its rotation's first row,
// builds the heading matrix, sets no state (-1), a hit time far in the past (-10) and the heading
// weight curve.
void InitTintBlendCollider(TintBlendCollider* self)
{
    f32 heading;

    InitTurningCollider(self);
    heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->heading = heading;
    BuildAxisAngleMatrix(&g_unitZVector, heading, &self->headingMatrix);
    self->state = -1;
    self->tintStartTime = -10.0f;
    (*(Quad16*)&self->headingWeightCurve) = g_tintBlendHeadingWeightCurve;
}

// Slot 16, the start method: starts the turning collider, resolves its nine links and copies its
// followed mesh, gives its two parts matrix attachments (the primary one taking both position and
// rotation from it, the secondary one the rotation) and lets them choose their attachments again,
// makes its state walker, parks it when f73C is set and Sly is in the level (else Sly steers it),
// and makes itself the pickup reach object. Retail's code stores literal 1s (no local holds the
// 1), tests one `||` condition and compares g_player as a pointer.
void StartTintBlendCollider(TintBlendCollider* self)
{
    s32 state;

    StartTurningCollider(self);
    ResolveObjectLinks(self, 9, (ObjectLink*)&g_tintBlendColliderLinks);
    ((CopyMeshesFn)self->desc03()->copyMeshesInFrame)(self, self->followedMesh, 1);
    AddMatrixAttachment(self->primaryPart, 5, (Attachment**)&self->primaryPartAttachment);
    self->primaryPartAttachment->positionMode = 1;
    self->primaryPartAttachment->rotationMode = 1;
    self->primaryPart->desc02()->chooseActiveAttachments(self->primaryPart);
    AddMatrixAttachment(self->secondaryPart, 5, (Attachment**)&self->secondaryPartAttachment);
    self->secondaryPartAttachment->rotationMode = 1;
    self->secondaryPart->desc02()->chooseActiveAttachments(self->secondaryPart);
    self->walker = (StateWalker*)CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 1);
    if (self->f73C == 0 || g_player == 0) {
        state = TINT_BLEND_STATE_STEERED;
    } else {
        state = TINT_BLEND_STATE_PARKED;
    }
    SetTintBlendColliderState(self, state);
    self->data.pickupReachObject = self;
    self->data.pickupReachRadius = TINT_PICKUP_REACH_RADIUS;
}

// Slot 17, the per-frame update: the turning collider's; resets its orientation when an
// attachment drives it; turns each contact it held this frame into a knockback hit on itself
// (the contacted part's first owner of part mode 1 or 4 up the parents fills the hit in, slot 71,
// and slot 76 takes it) and frees them; sets its primary part's springs from a curve of the time
// since the hit; and ends the tint two seconds after the hit state ended.
void UpdateTintBlendCollider(TintBlendCollider* self, f32 dt)
{
    HitRequest hit;
    f32 springScale;
    BodyContact* contact;
    Collider* owner;
    s32 mode;
    s32 selfEnd;

    UpdateTurningCollider(self, dt);
    if (HasAnimationDrivenAttachment(self) != 0) {
        ResetTintBlendColliderOrientation(self);
    }
    // The contacts held this frame knock it back.
    BodyContact* head = ((BodyContact*)self->heldContacts);
    if (head != 0) {
        contact = head;
        do {
            // The other end's part, and up its parents the first with a part mode.
            selfEnd = (contact->end[0].body != self);
            owner = contact->end[1 - selfEnd].part;
            while (owner != 0 && owner->partMode == 0) {
                owner = (Collider*)owner->parent;
            }
            if (owner != 0) {
                mode = owner->partMode;
                if (mode == 1 || mode == 4) {
                    InitHitRequest(&hit, HIT_KIND_KNOCKBACK, owner);
                    while (owner != 0) {
                        if (((PrepareHitFn)owner->desc03()->prepareHit)(owner, contact, &hit)) {
                            break;
                        }
                        owner = (Collider*)owner->parent;
                    }
                    ((ApplyHitFn)self->desc05()->applyHit)(self, &hit);
                }
            }
            contact = contact->next;
        } while (contact != 0);
        FreePooledContactChain(self->world, ((BodyContact*)self->heldContacts));
        self->heldContacts = 0;
    }
    // The primary part's springs, by the time since the hit.
    {
        f32 sinceHit = g_gameClock.time - self->tintStartTime;
        springScale = g_unitRange.Limit(g_tintSpringCurve[0] + sinceHit * (g_tintSpringCurve[1] + sinceHit * g_tintSpringCurve[2]));
    }
    SetScaledPositionSpring(self->primaryPart, springScale * g_tintPositionSpringScale[0]);
    SetScaledRotationSpring(self->primaryPart, springScale * g_tintRotationSpringScale);
    if (self->tinted != 0 && self->state != TINT_BLEND_STATE_HIT) {
        f32 sinceFade = g_gameClock.time - self->tintFadeTime;
        if (2.0f < sinceFade) {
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

// Slot 80: recovers from a hit as a switched collider (a lucky charm lost) and is steered again.
void FinishTintBlendColliderRequest(TintBlendCollider* self)
{
    FinishSwitchedCollider(self);
    SetTintBlendColliderState(self, TINT_BLEND_STATE_STEERED);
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

// Slot 73, control while it is the active collider: in the hit state with a charm, recovers
// (slot 80) once the walker stands again, or at once, back to standing, on an armed press of the
// second stick. While standing or moving: the step skip buttons; the second stick past
// TINT_STICK_THRESHOLD turns its heading the way it points through the camera, and moves it when
// that is within 0.5 of where it faces (stand otherwise). The left stick then reaches its heading
// velocity out behind the stick and leans its heading matrix and its parts by the stick's
// deflection, and blends the primary part's velocity from its own and the stick's. Cross (with
// f73C set and Sly in the level) parks it.
void ControlTintBlendCollider(TintBlendCollider* self, f32 dt, PadRecord* pad)
{
    Vec4 offset;
    Vec4 axis;
    Mat3 tilt;
    Mat3 turn;
    Mat3 lean;
    Mat3 partRot;
    s32 currentKey;
    s32 targetKey;
    f32 stickHeading;
    if (HasAnimationDrivenAttachment(self) != 0) {
        return;
    }
    GetStateWalkerCurrentKey(self->walker, &currentKey);
    GetStateWalkerTargetKey(self->walker, &targetKey);
    if (self->state == TINT_BLEND_STATE_HIT) {
        if (currentKey == TINT_WALKER_KEY_STAND) {
            self->desc05()->finishHit(self);
        } else if (self->pressArmed != 0 && TINT_STICK_THRESHOLD < pad->secondStickMagnitude) {
            self->desc05()->finishHit(self);
            TeleportStateWalker(self->walker, TINT_WALKER_KEY_STAND);
            GetStateWalkerCurrentKey(self->walker, &currentKey);
            GetStateWalkerTargetKey(self->walker, &targetKey);
        }
    }
    if (currentKey != TINT_WALKER_KEY_STAND && currentKey != TINT_WALKER_KEY_MOVE) {
        return;
    }
    if (targetKey != -1 && targetKey != TINT_WALKER_KEY_STAND && targetKey != TINT_WALKER_KEY_MOVE) {
        return;
    }
    HandleStepSequenceSkipButtons(self, pad);
    // Turn with the second stick; move when it points about the way it faces.
    if (IsTopCameraController(&g_camera->baseController) == 0 && TINT_STICK_THRESHOLD < pad->secondStickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 1, &self->heading);
        if (__builtin_fabsf(WrapAngle(self->heading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x))) < 0.5f && g_movieChecksumFailed == 0) {
            SetStateWalkerTarget(self->walker, TINT_WALKER_KEY_MOVE);
        }
    } else {
        SetStateWalkerTarget(self->walker, TINT_WALKER_KEY_STAND);
    }
    // The left stick: a reach behind it, and a lean about the horizontal axis across it.
    ComputeCameraRelativeStickHeading(g_camera, pad, 0, &stickHeading);
    f32 reach = ((ValueRange*)g_reachRange)->Clamp(Quadratic(&g_reachCurve.x, pad->stickMagnitude));
    ComputePolarOffset((Vec3*)&offset, stickHeading + 3.14159274f, reach, 0.0f);
    ComputePolarOffset((Vec3*)&axis, stickHeading, 1.0f, 0.0f);
    Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(axis));
    f32 leanAmount = g_unitRange.Limit(Quadratic(g_tintLeanCurve, pad->stickMagnitude));
    BuildAxisAngleMatrix(&axis, g_leanTiltFactor[0] * leanAmount, &tilt);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &turn);
    // The heading matrix: the heading's turn, tilted. Row 0 is stored after rows 1 and 2: the six
    // stores of this block tie in sched1 and go in the order they are written
    // (docs/toolchain/sched1.md, "Argument moves held back").
    u128 row0 = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[0]));
    Vu0::Q(self->headingMatrix.r[1]) = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[1]));
    Vu0::Q(self->headingMatrix.r[2]) = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[2]));
    Vu0::Q(self->headingMatrix.r[0]) = row0;
    lean = self->headingMatrix;
    Vu0::Q(self->headingVelocity) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(offset));
    partRot = lean;
    // The second curve's amount, computed and never used: the call below takes the first
    // one's. Retail's data has the curve (D_00275820, the same shape as g_tintLeanCurve) between
    // the two scales and no code reads it; the statement leaves no instruction, but its
    // clamp's test ends the block here, which holds the call's arguments back behind the
    // stores, and its sums are scheduled among the rows' loads (docs/toolchain/sched1.md,
    // "Argument moves held back").
    f32 unusedLean = g_unitRange.Limit(Quadratic(D_00275820, pad->stickMagnitude));
    // The parts lean the other way, in their frame's terms.
    BuildAxisAngleMatrix(&axis, g_tintBodyLeanFactor[0] * leanAmount, &lean);
    PlacedObject* frame = (PlacedObject*)self->primaryPart->parent;
    partRot = MultiplyByTransposedMatrix3x3(frame->worldRot, RotatedRows(lean, frame->worldRot));
    self->primaryPartAttachment->rot = partRot;
    self->secondaryPartAttachment->rot = partRot;
    // The primary part's velocity: its own scaled by a curve of its speed, plus the stick's
    // direction scaled by a curve of its deflection.
    f32 speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
    f32 speedWeight;
    if (0.0f < speed) {
        speedWeight = g_tintSpeedInfluenceGain * g_unitRange.Clamp(Quadratic(g_tintSpeedInfluenceCurve, speed)) / speed;
    } else {
        speedWeight = 0.0f;
    }
    f32 stickWeight = g_tintStickInfluenceGain * g_unitRange.Clamp(Quadratic(g_tintStickInfluenceCurve, pad->stickMagnitude));
    ComputePolarOffset((Vec3*)&axis, stickHeading, 1.0f, 0.0f);
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(speedWeight), Vu0::Q(axis), Vu0::Scalar(stickWeight));
    Vu0::Q(self->primaryPartAttachment->pos) = Vu0::RotateTransposedMembers(((PlacedObject*)self->primaryPart->parent)->worldRot, Vu0::Q(vel));
    if (self->f73C != 0 && g_player != 0 && (pad->flags & PAD_BUTTON_CROSS)) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        SetTintBlendColliderState(self, TINT_BLEND_STATE_PARKED);
    }
}

// Slot 72: the switched collider's activation, and no longer active it stops being tinted.
void SetTintBlendColliderTracked(TintBlendCollider* self, void* activator)
{
    HandleSwitchedColliderActivation(self, activator);
    if (activator == 0) {
        self->tinted = 0;
    }
}

// Slot 36, applyTransform: unless hidden, sets its tree record's colour and
// applies the placed object's transform. While tinted the model colour is blended toward
// TINT_BLEND_HIT_COLOR by the product of two curves: one of the time since the hit state ended
// (held at its start while still in it), the other of a cosine pulsing from the hit (10 radians
// a second); untinted it is the model colour.
void ApplyTintBlendColliderTint(TintBlendCollider* self, void* cam, void* xf)
{
    Rgba4 out;
    Rgba4 hitColor;
    f32 sinceFade;
    if (!(self->flags & PLACED_OBJECT_FLAG_HIDDEN)) {
        *(u32*)&hitColor = TINT_BLEND_HIT_COLOR;
        if (self->tinted != 0) {
            if (self->state != TINT_BLEND_STATE_HIT) {
                sinceFade = (g_gameClock.time - self->tintFadeTime) * 0.5f;
            } else {
                sinceFade = 0.0f;
            }
            f32 pulse = Cosine((g_gameClock.time - self->tintStartTime) * 10.0f);
            f32 fade = g_tintBlendTimeCurve.x + sinceFade * (g_tintBlendTimeCurve.y + sinceFade * g_tintBlendTimeCurve.z);
            fade = g_unitRange.Limit(fade);
            f32 pulseAmount = g_tintBlendPulseCurve[0] + pulse * (g_tintBlendPulseCurve[1] + pulse * g_tintBlendPulseCurve[2]);
            pulseAmount = g_unitRange.Limit(pulseAmount);
            f32 blend = fade * pulseAmount;
            f32 keep = 1.0f - blend;
            out.r = (s32)(keep * g_defaultModelColor.r + blend * hitColor.r);
            out.g = (s32)(keep * g_defaultModelColor.g + blend * hitColor.g);
            out.b = (s32)(keep * g_defaultModelColor.b + blend * hitColor.b);
            out.a = g_defaultModelColor.a;
        } else {
            out = g_defaultModelColor.color;
        }
        SetObjectTreeRecordValue(self, *(u32*)&out);
        ApplyPlacedObjectTransform(self, (Camera*)cam, (ScaledTransform*)xf);
    }
}

// The collider's pending impulse: its pending linear impulse, taken into the primary part's frame
// and scaled by g_tintEffectImpulseScale, comes off the part's velocity (the part sways back
// against a push); then the collider's own step, with the flag passed through.
void ApplyTintBlendColliderPendingImpulse(TintBlendCollider* self, s32 moved)
{
    Vec4 local;
    Vec4 scaleVec;
    u128 scale = Vu0::FromFloatAt(g_tintEffectImpulseScale);
    PlacedObject* part = self->primaryPart;
    Vu0::Q(local) = Vu0::RotateTransposed(((PlacedObject*)part->parent)->worldRot, Vu0::Q(self->pendingLinear));
    u128 velocity = Vu0::Q(part->velocity);
    // Retail also stores the scale in a stack vector it never reads (sqc2 $vf6, 16(sp)).
    Vu0::Q(scaleVec) = scale;
    Vu0::Q(part->velocity) = Vu0::Sub(velocity, Vu0::MulX(Vu0::Q(local), scale));
    ApplyColliderPendingImpulse(self, moved);
}

// Slot 75: a hit leaves it alone when it is a fall into a pit, it is not being steered, it is
// still tinted, or the pad-select flag is held.
s32 IsTintBlendColliderImmuneToHit(TintBlendCollider* self, s32 kind)
{
    if (kind == HIT_KIND_PIT || self->state == TINT_BLEND_STATE_HIT || self->state == TINT_BLEND_STATE_PARKED
        || self->state == TINT_BLEND_STATE_THROWN || self->tinted != 0 || IsPadSelectFlagHeld(self->world) != 0) return 1;
    return 0;
}

// The knockback's reply when Sly is thrown off (ApplyHitToTintBlendCollider): sends him off along
// the collider's horizontal velocity at g_tintLaunchSpeed with g_tintLaunchLift upward, faces him
// back the way he came and knocks him back (PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK).
void ContinueTintBlendColliderRequest(TintBlendCollider* self, TintBlendCollider* other)
{
    Vec4 launch = self->velocity;
    launch.z = 0.0f;
    u128& horizontal = Vu0::Q(launch);
    Vec4 speedVec;
    u128 direction = Vu0::NormalizeOr(horizontal, Vu0::Q(g_unitXVector));
    Vu0::Q(speedVec) = Vu0::FromFloatAt(g_tintLaunchSpeed);
    f32 lift = g_tintLaunchLift;
    horizontal = Vu0::MulX(direction, Vu0::Q(speedVec));
    launch.z = lift;
    other->desc02()->setVelocity(other, &launch);
    other->heading = WrapAngle(ArctangentOfRatio(launch.y, launch.x) + 3.1415927f);
    TurnColliderTowardHeading(other);
    SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// Slot 76, taking a hit: refused (0) when it is immune (slot 75). Otherwise it is tinted while Sly
// has a lucky charm, takes the hit time and clears its root's state bits; a knockback with a reply
// calls the reply and throws it along its horizontal heading (faster with a charm) and its
// primary part along and down, spinning. With a charm (or no Sly) it goes to the hit state; without
// one Sly is put back in the world at playerFrameObject, made the active collider and knocked
// away (ContinueTintBlendColliderRequest). Either way it tells itself of the hit.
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
        Vec4 dir;
        Vec4 push;
        Vec4 spin;
        const Vec4* fallback = &g_unitXVector;
        dir = self->velocity;
        dir.z = 0.0f;
        u128 length = Vu0::Length(Vu0::Q(dir));
        if (Vu0::ToFloatMoved(length) < 0.0001f) {
            dir = *fallback;
        } else {
            Vu0::Set(dir, Vu0::DivX(Vu0::Q(dir), length));
        }
        if (HasLuckyCharm()) {
            Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintPushSpeedWithSpare)));
        } else {
            Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintPushSpeed)));
        }
        self->desc02()->setVelocity(self, &push);
        // The part: pushed along and down, in its parent's frame, and spun about the horizontal
        // axis across the heading.
        Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintBodyPushSpeed)));
        push.z = g_tintBodyPushLift;
        TransformDirectionBetweenFrames(0, (PlacedObject*)self->primaryPart->parent, &push, &push);
        self->primaryPart->desc02()->setVelocity(self->primaryPart, &push);
        Vu0::Set(dir, Vu0::FromFloats(-dir.y, dir.x, 0.0f));
        Vu0::Set(spin, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_tintBodySpinSpeed)));
        TransformDirectionBetweenFrames(0, (PlacedObject*)self->primaryPart->parent, &spin, &spin);
        self->primaryPart->desc02()->setSpin(self->primaryPart, &spin);
    }
    HitRequestOrNotice msg;
    if (HasLuckyCharm() || g_player == 0) {
        SetTintBlendColliderState(self, TINT_BLEND_STATE_HIT);
    } else {
        g_player->desc->addToParent(g_player);
        g_player->desc02()->copyFrameFrom(g_player, (PlacedObject*)self->playerFrameObject);
        ((BaseObject*)self->playerFrameObject)->desc->removeFromParent((BaseObject*)self->playerFrameObject);
        ActivateSwitchedCollider(g_player);
        SetTintBlendColliderState(self, TINT_BLEND_STATE_THROWN);
        InitHitRequest(&msg.request, HIT_KIND_KNOCKBACK, self);
        msg.request.onHit = (void (*)(void*, void*))ContinueTintBlendColliderRequest;
        g_player->desc05()->applyHit(g_player, &msg.request);
        self->partMode = 3;
    }
    msg.notice.receiver = self;
    msg.notice.source = req->source;
    self->desc->sendNotification(self, TINT_NOTIFY_HIT, &msg.notice);
    return 1;
}

// Gathers its contacts: those of its parts with a part mode go to heldContacts (the update turns
// them into hits), then the turning collider's.
void CollectTintBlendColliderContacts(TintBlendCollider* self)
{
    ExtractContactsByPartMode(self, (BodyContact**)&self->heldContacts);
    CollectTurningColliderContacts(self);
}

typedef s32 (*GroundContactFn)(void* self, void* contact, s32 end);

// Slot 60: a contact's friction. On ground it stands on (slot 86), a curve of the time since the
// hit clamped to the unit range, times D_002758B0 (1.5); otherwise 0. The bounce is cleared.
void ComputeTintBlendColliderContactValue(TintBlendCollider* self, void* out, s32 end)
{
    BodyContact* contact = (BodyContact*)out;

    if (((GroundContactFn)self->desc06()->isGroundContact)(self, out, end)) {
        f32 sinceHit = g_gameTime - self->tintStartTime;
        f32 grip = g_unitRange.Limit(D_002758C0[0] + sinceHit * (D_002758C0[1] + sinceHit * D_002758C0[2]));
        f32 scale = D_002758B0[0];
        contact->bounce = 0.0f;
        contact->friction = grip * scale;
    } else {
        contact->friction = 0.0f;
        contact->bounce = 0.0f;
    }
}

// Slot 13: the walker player's markers arm (TINT_MARKER_ARM_PRESS) and disarm the press that lets
// the second stick end the hit state (ControlTintBlendCollider); on the walker's arrival its keys
// are read and not used. Then the switched collider's handling.
void HandleTintBlendColliderNotification(TintBlendCollider* self, s32 code, MessageBody* rec)
{
    s32 keys[2];

    if (code != TINT_NOTIFY_ANIM_MARKER) {
        if (code == TINT_NOTIFY_WALKER_ARRIVED) {
            if (rec == (MessageBody*)self->walker) {
                GetStateWalkerCurrentKey((StateWalker*)rec, &keys[0]);
                GetStateWalkerTargetKey(self->walker, &keys[1]);
            }
        }
    } else {
        StateWalker* walker = self->walker;
        s32 source = rec->sourceId;
        if (walker != 0 && source == (s32)walker->player) {
            s32 marker = rec->code;
            if (marker != TINT_MARKER_ARM_PRESS) {
                if (marker == TINT_MARKER_DISARM_PRESS) {
                    self->pressArmed = 0;
                }
            } else {
                self->pressArmed = 1;
            }
        }
    }
    HandleSwitchedColliderNotification(self, code, rec);
}

// Slot 77: hit (1) while it is tinted, else not (0).
s32 GetTintBlendColliderRequestPhase(TintBlendCollider* self)
{
    return self->tinted != 0;
}

// Changes the collider's state: leaving a hit state starts the tint's fade (and the thrown state
// clears its part mode); parked and steered walk the walker to their keys, the hit states jump it
// to theirs with the fade held (thrown also sets part mode 3); every state but steered stops,
// faces along its heading and stops reaching for pickups.
void SetTintBlendColliderState(TintBlendCollider* self, s32 state)
{
    s32 old = self->state;
    if (state != old) {
        switch (old) {
        case TINT_BLEND_STATE_HIT:
            self->tintFadeTime = g_gameClock.time;
            break;
        case TINT_BLEND_STATE_THROWN:
            self->partMode = 0;
            self->tintFadeTime = g_gameClock.time;
            break;
        }
        switch (state) {
        case TINT_BLEND_STATE_PARKED:
            SetStateWalkerTarget(self->walker, TINT_WALKER_KEY_PARK);
            break;
        case TINT_BLEND_STATE_STEERED:
            SetStateWalkerTarget(self->walker, TINT_WALKER_KEY_STAND);
            break;
        case TINT_BLEND_STATE_HIT:
            TeleportStateWalker(self->walker, TINT_WALKER_KEY_HIT);
            self->tintFadeTime = TINT_FADE_TIME_HELD;
            break;
        case TINT_BLEND_STATE_THROWN:
            TeleportStateWalker(self->walker, TINT_WALKER_KEY_THROWN);
            self->partMode = state;
            self->tintFadeTime = TINT_FADE_TIME_HELD;
            break;
        }
        // Only the steered state can be hit and reached: it alone keeps its heading velocity and
        // its pickup reach.
        switch (state) {
        case TINT_BLEND_STATE_PARKED:
        case TINT_BLEND_STATE_HIT:
        case TINT_BLEND_STATE_THROWN:
            self->headingVelocity = g_zeroVector;
            BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->headingMatrix);
            self->data.pickupReachActive = 0;
            break;
        default:
            self->data.pickupReachActive = 1;
            break;
        }
        self->state = state;
        self->stateTime = g_gameClock.time;
    }
}
