// SPDX-License-Identifier: CC0-1.0
// Class 0x5E (ChainLink), a chain of links that swing under gravity, and class 0x14
// (HoverBlaster), the hover blaster Sly steers with both sticks, which blends red when hit
// [inference: A Ghastly Voyage and Rapid Fire Assault; HoverBlaster in switched_collider.h gives
// the evidence]. Its name is ours, after the hover blaster, about two thirds of its code.
#include "common.h"
#include "animation_marker.h"
#include "class_id.h"
#include "render_frame.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "vu0.h"
#include "switched_collider.h"
#include "shapes.h"
#include "chain_link.h"
#include "font.h"
#include "globals.h"
#include "object_message.h"
#include "hit_request.h"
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
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/player.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/hover_blaster.h"
#include "functions/turning_collider.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/cosine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/movie_player.h"
#include "functions/render_frame.h"
#include "attachment.h"
#include "object_link.h"
#include "math_constants.h"

// matrix.cpp's, returned by value (headers.py leaves such functions out of the headers).
Mat3 MultiplyByTransposedMatrix3x3(const Mat3& a, const Mat3& b);

// While the hit state lasts, the fade time is held at the largest float (FLT_MAX).
#define HOVER_BLASTER_FADE_TIME_HELD F32_MAX
// The color it blends toward while tinted (RGBA 0xA0, 0, 0, 0x80: red, as Rgba bytes).
#define HOVER_BLASTER_HIT_COLOR 0x800000A0
// How hard the second stick must be pushed to move it (and to fire the armed press).
#define HOVER_BLASTER_AIM_STICK_THRESHOLD 0.7f
// Its pickup reach radius.
#define HOVER_BLASTER_PICKUP_REACH_RADIUS 150.0f

// Descriptor slots whose declared types differ from how these calls pass them.
typedef void (*CopyMeshesFn)(void* self, void* src, s32 flag);
typedef void (*ApplyHitFn)(void* self, void* hit);

Vec4 g_chainLinkDefaultTipOffset = { 100.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_hoverBlasterHeadingWeightCurve = { 1.0f, 0.0f, 0.0f, 0.0f };
// The links StartHoverBlaster resolves (ResolveObjectLinks); the next table's alignment adds the
// word after them.
ObjectLink g_hoverBlasterLinks[9] = {
    { 0, 0x34D, offsetof(HoverBlaster, targetShape) },
    { 0, 0x350, offsetof(HoverBlaster, walkerGraph) },
    { OBJECT_LINK_NO_START, 0x60, offsetof(HoverBlaster, primaryPart) },
    { OBJECT_LINK_NO_START, 0x50, offsetof(HoverBlaster, secondaryPart) },
    { OBJECT_LINK_NO_START, 0x34E, offsetof(HoverBlaster, playerFrameObject) },
    { OBJECT_LINK_UNREAD, 0x161, offsetof(HoverBlaster, data.charmDisplays[0]) },
    { OBJECT_LINK_UNREAD, 0x162, offsetof(HoverBlaster, data.charmDisplays[1]) },
    { OBJECT_LINK_UNREAD, 0x163, offsetof(HoverBlaster, data.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, 0x160, offsetof(HoverBlaster, data.charmAnchor) }
};
f32 g_hoverBlasterSpringCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
f32 g_hoverBlasterPositionSpringScale[1] = { 6.0f };
f32 g_hoverBlasterRotationSpringScale = 3.0f;
Vec4 g_hoverBlasterReachCurve = { 0.0f, 0.0f, 800.0f, 0.0f };
f32 g_hoverBlasterReachRange[4] = { 0.0f, 800.0f, 0.0f, 0.0f };
f32 g_hoverBlasterLeanCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_hoverBlasterLeanTiltFactor[4] = { 0.150000006f, 0.0f, 0.0f, 0.0f };
f32 g_hoverBlasterPartLeanCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_hoverBlasterBodyLeanFactor[4] = { -0.200000003f, 0.0f, 0.0f, 0.0f };
f32 g_hoverBlasterSpeedInfluenceCurve[4] = { 0.0f, 0.00124999997f, 0.0f, 0.0f };
f32 g_hoverBlasterStickInfluenceCurve[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
f32 g_hoverBlasterSpeedInfluenceGain = 15.0f;
f32 g_hoverBlasterStickInfluenceGain = 10.0f;
Vec4 g_hoverBlasterTintTimeCurve = { 1.0f, 0.0f, -0.75f, 0.0f };
f32 g_hoverBlasterPulseCurve[4] = { 0.699999988f, 0.300000012f, 0.0f, 0.0f };
f32 g_hoverBlasterImpulseScale = 0.5f;
f32 g_hoverBlasterLaunchSpeed = 700.0f;
f32 g_hoverBlasterLaunchLift = 650.0f;
f32 g_hoverBlasterPushSpeedWithCharm = 650.0f;
f32 g_hoverBlasterPushSpeed = 300.0f;
f32 g_hoverBlasterBodyPushSpeed = 400.0f;
f32 g_hoverBlasterBodyPushLift = -100.0f;
f32 g_hoverBlasterBodySpinSpeed = 5.0f;
f32 g_hoverBlasterGripScale[4] = { 1.5f, 0.0f, 0.0f, 0.0f };
f32 g_hoverBlasterGripCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };

// The init method: initializes the placed object and sets its tip offset (100 along x).
void InitChainLink(ChainLink* self)
{
    InitPlacedObject(self);
    self->tipOffset = g_chainLinkDefaultTipOffset;
}

// The start method of a chain link: starts the placed object and, unless its parent is a
// link (the head of a chain starts the whole chain), counts the links down the chain, allocates a
// ChainStep for each (its object, position, length and the next link's offset) and one more for
// the tip; with fewer than two links and headSwings clear the chain is dropped.
void StartChainLink(ChainLink* self)
{
    PlacedObject* link;
    BaseObject* next;
    ChainStep* step;

    StartPlacedObject(self);
    if (self->parent != NULL && IsObjectOfKind(self->parent, CLASS_CHAIN_LINK) != 0) {
        return;
    }
    // Count the links down the chain, each the first link among its object's children.
    link = self;
    if (self != NULL) {
        do {
            self->stepCount++;
            next = (BaseObject*)link->children.head;
            while (next != NULL && IsObjectOfKind(next, CLASS_CHAIN_LINK) == 0) {
                next = next->next;
            }
            link = (PlacedObject*)next;
        } while (next != NULL);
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
    if (self != NULL) {
        do {
            ((ChainLink*)link)->head = self;
            step->node = link;
            step->pos = link->worldPos;
            Vu0::StoreX(step->length, Vu0::ToBits(Vu0::Length(Vu0::Q(link->pos))));
            next = (BaseObject*)link->children.head;
            while (next != NULL && IsObjectOfKind(next, CLASS_CHAIN_LINK) == 0) {
                next = next->next;
            }
            link = (PlacedObject*)next;
            if (next != NULL) {
                step->restOffset = link->pos;
            } else {
                step->restOffset = self->tipOffset;
            }
            step++;
        } while (next != NULL);
    }
    // The tip: placed at the last link's tip offset, as long as the last link.
    TransformPointBetweenFrames(step[-1].node, NULL, &step[-1].restOffset, &step->pos);
    step->length = step[-1].length;
}

// The clock's dt, read through the clock's address.
static inline const f32& ClockDt(const GameClock* clock) { return clock->dt; }
// The product b a of two rotations (b's rows each rotated by a), returned by value.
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
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(row0, row1, row2, q[0]);
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(row0, row1, row2, q[1]);
    Vu0::Q(r.r[2]) = Vu0::Q(z) = Vu0::RotateRows(row0, row1, row2, q[2]);
}

// The same, with b's rows read as its members.
static inline Mat3 MulRotationValueByMembers(const Mat3& a, const Mat3& b) return r
{
    const u128* p = (const u128*)&a;
    u128 row0 = p[0];
    u128 row1 = p[1];
    u128 row2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Set(r.r[0], Vu0::Q(x) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[0])));
    Vu0::Set(r.r[1], Vu0::Q(y) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[1])));
    Vu0::Set(r.r[2], Vu0::Q(z) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[2])));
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
    if (self->steps == NULL) {
        return;
    }
    // The first free point: the second when the head swings, else the third (the head's object
    // holds the first two).
    s32 first = self->headSwings != 0 ? 1 : 2;
    if (self->steps[first - 1].node->orientationAttachment != NULL) {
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
    // loop reads the same step, the last, each time.)
    if (self->resync != 0) {
        for (i = 0; i < self->stepCount - 1; i++) {
            step = &self->steps[i];
            step->pos = step->node->worldPos;
        }
        TransformPointBetweenFrames(step[-1].node, NULL, &step[-1].restOffset, &step->pos);
        for (i = 0; i < self->stepCount - 1; i++) {
            ComputeObjectMotionInFrame(step->node, NULL, &step[1].pos, &step[1].vel, NULL, NULL, NULL);
        }
        self->resync = 0;
    }
    // The fixed head (and the second point, when the head does not swing) follow the object.
    step = self->steps;
    step->pos = self->worldPos;
    ComputeObjectMotionInFrame(self, NULL, &step->pos, &step->vel, NULL, NULL, NULL);
    if (self->headSwings == 0) {
        step++;
        TransformPointBetweenFrames(self, NULL, &step[-1].restOffset, &step->pos);
        ComputeObjectMotionInFrame(self, NULL, &step->pos, &step->vel, NULL, NULL, NULL);
    }
    // Gravity on the free links.
    for (i = first; i < self->stepCount; i++) {
        step = &self->steps[i];
        Vu0::Set(step->vel, Vu0::MulAddX(Vec::Of(step->vel), Vec::Of(self->gravity), Vec::ScalarAt(ClockDt(&g_gameClock))));
    }
    f32 subDt = ClockDt(&g_gameClock) / (f32)self->iterations;
    s32 iteration;
    for (iteration = 0; iteration < self->iterations; iteration++) {
        // The direction the first free link bends from: the head's rest offset in its frame, or
        // the fixed first segment.
        if (self->headSwings != 0) {
            Vu0::Set(bendFrom, Vu0::RotateUntied(self->initialRot, Vec::Of(self->steps[0].restOffset)));
            if (self->parent != NULL) {
                Vu0::Set(bendFrom, Vu0::RotateUntied(((PlacedObject*)self->parent)->worldRot, Vec::Of(bendFrom)));
            }
        } else {
            Vu0::Set(bendFrom, Vu0::Sub(Vec::Of(self->steps[1].pos), Vec::Of(self->steps[0].pos)));
        }
        // Each link: bent back within maxBend of the one before, damped, pulled straight by the
        // bend stiffness, and moved.
        for (i = first; i < self->stepCount; i++) {
            step = &self->steps[i];
            prev = &self->steps[i - 1];
            Vu0::Set(segment, Vu0::Sub(Vec::Of(step->pos), Vec::Of(prev->pos)));
            Vu0::Set(relVel, Vu0::Sub(Vec::Of(step->vel), Vec::Of(prev->vel)));
            f32 angle = ComputeAngleBetweenVectors(&segment, &bendFrom, &axis);
            if (self->maxBend < angle) {
                Mat3 unbend;
                BuildAxisAngleMatrix(&axis, angle - self->maxBend, &unbend);
                Vu0::Set(segment, Vu0::Rotate(unbend, Vec::Of(segment)));
                Vu0::Set(step->pos, Vu0::Add(Vec::Of(prev->pos), Vec::Of(segment)));
            }
            // The damping factors are capped at 1 (they are negative for a positive drag).
            f32 maxDamp = 1.0f;
            f32 relDamp = maxDamp <? -self->relDrag * subDt;
            f32 damp = maxDamp <? -self->drag * subDt;
            f32 bend = self->bendStiffness * angle * subDt;
            Vu0::Set(pull, Vu0::Cross(Vec::Of(axis), Vec::Of(segment)));
            Vu0::Set(step->vel, Vu0::MulAddX3(Vec::Of(step->vel), Vec::Scalar(relDamp), Vec::Of(relVel), Vec::Scalar(damp),
                                             Vec::Of(step->vel), Vec::Scalar(bend), Vec::Of(pull)));
            Vu0::Set(step->pos, Vu0::MulAddX(Vec::Of(step->pos), Vec::Of(step->vel), Vec::Scalar(subDt)));
            bendFrom = segment;
        }
        // Then set each link back to its length; along the segment it moves as the link before.
        for (i = first; i < self->stepCount; i++) {
            step = &self->steps[i];
            prev = &self->steps[i - 1];
            Vu0::Set(axis, Vu0::Sub(Vec::Of(step->pos), Vec::Of(prev->pos)));
            Vu0::Set(axis, Vu0::NormalizeOr(Vec::Of(axis), Vec::Of(g_unitXVector)));
            Vu0::Set(step->pos, Vu0::MulAddX(Vec::Of(prev->pos), Vec::Of(axis), Vec::ScalarAt(step->length)));
            Vec4 along;
            Vec4 rest;
            SplitVectorAlongAxis(&prev->vel, &axis, &along, NULL);
            SplitVectorAlongAxis(&step->vel, &axis, NULL, &rest);
            Vu0::Set(step->vel, Vu0::Add(Vec::Of(along), Vec::Of(rest)));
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
        if (self->parent != NULL) {
            frameRot = ((PlacedObject*)self->parent)->worldRot;
        } else {
            frameRot = g_identityMatrix;
        }
    } else {
        frameRot = self->worldRot;
    }
    for (i = first - 1; i < self->stepCount - 1; i++) {
        step = &self->steps[i];
        Vu0::Set(segment, Vu0::Sub(Vec::Of(step[1].pos), Vec::Of(step->pos)));
        LinkRecord* rec = step->node->linkRecord;
        if (rec != NULL) {
            linkRot = MulRotationValue(MulRotationValue(MulRotationValue(frameRot, rec->m[1]), step->node->initialRot),
                                       step->node->linkRecord->m[0]);
        } else {
            linkRot = MulRotationValue(frameRot, step->node->initialRot);
        }
        Vu0::Set(restDir, Vu0::Rotate(linkRot, Vec::Of(step->restOffset)));
        BuildRotationBetweenVectors(&restDir, &segment, &turn);
        linkRot = MulRotationValueByMembers(turn, linkRot);
        OrthonormalizeMatrix(&linkRot);
        step->node->worldRot = linkRot;
        step->node->rot = MultiplyByTransposedMatrix3x3(frameRot, linkRot);
        frameRot = linkRot;
    }
    // Recompute the frames from the first turned link down.
    PlacedObject* firstTurned = self->steps[first - 1].node;
    if (firstTurned->desc->recomputeFrame != NULL) {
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

// The init method: initializes the turning collider, takes its heading from its rotation's first
// row, builds the heading matrix, sets no state (-1), a hit time far in the past (-10) and the
// heading weight curve.
void InitHoverBlaster(HoverBlaster* self)
{
    f32 heading;

    InitTurningCollider(self);
    heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->heading = heading;
    BuildAxisAngleMatrix(&g_unitZVector, heading, &self->headingMatrix);
    self->state = -1;
    self->tintStartTime = -10.0f;
    self->headingWeightCurve = g_hoverBlasterHeadingWeightCurve;
}

// The start method: starts the turning collider, resolves its nine links and copies its
// target shape, gives its two parts matrix attachments (the primary one taking both position and
// rotation from it, the secondary one the rotation) and lets them choose their attachments again,
// makes its state walker, parks it when it is parkable and Sly is in the level (else Sly steers it),
// and makes itself the pickup reach object.
void StartHoverBlaster(HoverBlaster* self)
{
    s32 state;

    StartTurningCollider(self);
    ResolveObjectLinks(self, sizeof(g_hoverBlasterLinks) / sizeof(g_hoverBlasterLinks[0]), g_hoverBlasterLinks);
    ((CopyMeshesFn)self->descriptor()->copyMeshesInFrame)(self, self->targetShape, 1);
    AddMatrixAttachment(self->primaryPart, 5, (Attachment**)&self->primaryPartAttachment);
    self->primaryPartAttachment->positionMode = POSE_SOURCE_MODE_SPRING;
    self->primaryPartAttachment->rotationMode = POSE_SOURCE_MODE_SPRING;
    self->primaryPart->descriptor()->chooseActiveAttachments(self->primaryPart);
    AddMatrixAttachment(self->secondaryPart, 5, (Attachment**)&self->secondaryPartAttachment);
    self->secondaryPartAttachment->rotationMode = POSE_SOURCE_MODE_SPRING;
    self->secondaryPart->descriptor()->chooseActiveAttachments(self->secondaryPart);
    self->walker = (StateWalker*)CreateStateWalker(self->walkerGraph, self, -1, ANIMATION_PLAYER_FOLLOW_CURVES);
    if (self->parkable == 0 || g_player == NULL) {
        state = HOVER_BLASTER_STATE_STEERED;
    } else {
        state = HOVER_BLASTER_STATE_PARKED;
    }
    SetHoverBlasterState(self, state);
    self->data.pickupReachObject = self;
    self->data.pickupReachRadius = HOVER_BLASTER_PICKUP_REACH_RADIUS;
}

// The per-frame update: the turning collider's; resets its orientation when an
// attachment drives it; turns each contact it held this frame into a knockback hit on itself
// (the contacted part's first owner of part mode 1 or 4 up the parents fills the hit in, its hit
// preparation, and the hit handler takes it) and frees them; sets its primary part's springs from a
// curve of the time since the hit; and ends the tint two seconds after the hit state ended.
void UpdateHoverBlaster(HoverBlaster* self, f32 dt)
{
    HitRequest hit;
    f32 springScale;
    BodyContact* contact;
    Collider* owner;
    s32 mode;
    s32 selfEnd;

    UpdateTurningCollider(self, dt);
    if (HasAnimationDrivenAttachment(self) != 0) {
        ResetHoverBlasterOrientation(self);
    }
    // The contacts held this frame knock it back.
    BodyContact* head = self->heldContacts;
    if (head != NULL) {
        contact = head;
        do {
            // The other end's part, and up its parents the first with a part mode.
            selfEnd = (contact->end[0].body != self);
            owner = contact->end[1 - selfEnd].part;
            while (owner != NULL && owner->partMode == PART_MODE_NONE) {
                owner = (Collider*)owner->parent;
            }
            if (owner != NULL) {
                mode = owner->partMode;
                if (mode == PART_MODE_COPY || mode == PART_MODE_MOVE) {
                    InitHitRequest(&hit, HIT_KIND_KNOCKBACK, owner);
                    while (owner != NULL) {
                        if (owner->descriptor()->prepareHit(owner, contact, &hit)) {
                            break;
                        }
                        owner = (Collider*)owner->parent;
                    }
                    ((ApplyHitFn)self->descriptor()->applyHit)(self, &hit);
                }
            }
            contact = contact->next;
        } while (contact != NULL);
        FreePooledContactChain(self->world, self->heldContacts);
        self->heldContacts = NULL;
    }
    // The primary part's springs, by the time since the hit.
    {
        f32 sinceHit = g_gameClock.time - self->tintStartTime;
        springScale = g_unitRange.Limit(g_hoverBlasterSpringCurve[0] + sinceHit * (g_hoverBlasterSpringCurve[1] + sinceHit * g_hoverBlasterSpringCurve[2]));
    }
    SetScaledPositionSpring(self->primaryPart, springScale * g_hoverBlasterPositionSpringScale[0]);
    SetScaledRotationSpring(self->primaryPart, springScale * g_hoverBlasterRotationSpringScale);
    if (self->tinted != 0 && self->state != HOVER_BLASTER_STATE_HIT) {
        f32 sinceFade = g_gameClock.time - self->tintFadeTime;
        if (2.0f < sinceFade) {
            self->tinted = 0;
        }
    }
}

// Recomputes the steering heading and pitch for this frame, stores the heading, rebuilds the
// yaw-pitch matrix and sets the heading velocity to (-speed, 0, 0).
void ResetHoverBlasterOrientation(HoverBlaster* self)
{
    f32 heading, pitch, speed;
    ComputeObjectSteeringHeading(g_gameClock.dt, self->heading, self, NULL, NULL, &heading, &pitch, &speed);
    self->heading = heading;
    BuildYawPitchMatrix(heading, pitch, &self->headingMatrix);
    Vu0::Q(self->headingVelocity) = Vu0::FromFloats(-speed, 0.0f, 0.0f);
}

// The hit recovery: recovers from a hit as a switched
// collider (a lucky charm lost) and is steered again.
void FinishHoverBlasterHit(HoverBlaster* self)
{
    FinishSwitchedCollider(self);
    SetHoverBlasterState(self, HOVER_BLASTER_STATE_STEERED);
}

// A tuning curve at z: poly[0] + poly[1] z + poly[2] z^2.
static inline f32 Quadratic(const f32* poly, f32 z)
{
    return poly[0] + z * (poly[1] + z * poly[2]);
}

// The rows of m, each turned by r, returned by value.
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

// The control method, while it is the active collider: in the hit state with a charm, recovers
// (the hit recovery) once the walker stands again, or at once, back to standing, on an armed press
// of the second stick. While standing or moving: the step skip buttons; the second stick past
// HOVER_BLASTER_AIM_STICK_THRESHOLD turns its heading the way it points through the camera, and moves it when
// that is within 0.5 of where it faces (stand otherwise). The left stick then reaches its heading
// velocity out behind the stick and leans its heading matrix and its parts by the stick's
// deflection, and blends the primary part's velocity from its own and the stick's. Cross (with
// parkable and Sly in the level) parks it.
void ControlHoverBlaster(HoverBlaster* self, f32 dt, PadRecord* pad)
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
    if (self->state == HOVER_BLASTER_STATE_HIT) {
        if (currentKey == HOVER_BLASTER_KEY_STAND) {
            self->descriptor()->finishHit(self);
        } else if (self->pressArmed != 0 && HOVER_BLASTER_AIM_STICK_THRESHOLD < pad->secondStickMagnitude) {
            self->descriptor()->finishHit(self);
            TeleportStateWalker(self->walker, HOVER_BLASTER_KEY_STAND);
            GetStateWalkerCurrentKey(self->walker, &currentKey);
            GetStateWalkerTargetKey(self->walker, &targetKey);
        }
    }
    if (currentKey != HOVER_BLASTER_KEY_STAND && currentKey != HOVER_BLASTER_KEY_AIMED) {
        return;
    }
    if (targetKey != -1 && targetKey != HOVER_BLASTER_KEY_STAND && targetKey != HOVER_BLASTER_KEY_AIMED) {
        return;
    }
    HandleStepSequenceSkipButtons(self, pad);
    // Turn with the second stick; move when it points about the way it faces.
    if (IsTopCameraController(&g_camera->baseController) == 0 && HOVER_BLASTER_AIM_STICK_THRESHOLD < pad->secondStickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_RIGHT, &self->heading);
        if (__builtin_fabsf(WrapAngle(self->heading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x))) < 0.5f && g_movieChecksumFailed == 0) {
            SetStateWalkerTarget(self->walker, HOVER_BLASTER_KEY_AIMED);
        }
    } else {
        SetStateWalkerTarget(self->walker, HOVER_BLASTER_KEY_STAND);
    }
    // The left stick: a reach behind it, and a lean about the horizontal axis across it.
    ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &stickHeading);
    f32 reach = ((ValueRange*)g_hoverBlasterReachRange)->Clamp(Quadratic(&g_hoverBlasterReachCurve.x, pad->stickMagnitude));
    ComputePolarOffset((Vec3*)&offset, stickHeading + PI, reach, 0.0f);
    ComputePolarOffset((Vec3*)&axis, stickHeading, 1.0f, 0.0f);
    Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(axis));
    f32 leanAmount = g_unitRange.Limit(Quadratic(g_hoverBlasterLeanCurve, pad->stickMagnitude));
    BuildAxisAngleMatrix(&axis, g_hoverBlasterLeanTiltFactor[0] * leanAmount, &tilt);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &turn);
    // The heading matrix: the heading's turn, tilted.
    u128 row0 = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[0]));
    Vu0::Q(self->headingMatrix.r[1]) = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[1]));
    Vu0::Q(self->headingMatrix.r[2]) = Vu0::RotateUntied(tilt, Vu0::Q(turn.r[2]));
    Vu0::Q(self->headingMatrix.r[0]) = row0;
    lean = self->headingMatrix;
    Vu0::Q(self->headingVelocity) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(offset));
    partRot = lean;
    // The parts' own lean curve is evaluated and never used: they lean by the heading's amount.
    f32 partLeanAmount = g_unitRange.Limit(Quadratic(g_hoverBlasterPartLeanCurve, pad->stickMagnitude));
    // The parts lean the other way, in their frame's terms.
    BuildAxisAngleMatrix(&axis, g_hoverBlasterBodyLeanFactor[0] * leanAmount, &lean);
    PlacedObject* frame = (PlacedObject*)self->primaryPart->parent;
    partRot = MultiplyByTransposedMatrix3x3(frame->worldRot, RotatedRows(lean, frame->worldRot));
    self->primaryPartAttachment->rot = partRot;
    self->secondaryPartAttachment->rot = partRot;
    // The primary part's velocity: its own scaled by a curve of its speed, plus the stick's
    // direction scaled by a curve of its deflection.
    f32 speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
    f32 speedWeight;
    if (0.0f < speed) {
        speedWeight = g_hoverBlasterSpeedInfluenceGain * g_unitRange.Clamp(Quadratic(g_hoverBlasterSpeedInfluenceCurve, speed)) / speed;
    } else {
        speedWeight = 0.0f;
    }
    f32 stickWeight = g_hoverBlasterStickInfluenceGain * g_unitRange.Clamp(Quadratic(g_hoverBlasterStickInfluenceCurve, pad->stickMagnitude));
    ComputePolarOffset((Vec3*)&axis, stickHeading, 1.0f, 0.0f);
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(speedWeight), Vu0::Q(axis), Vu0::Scalar(stickWeight));
    Vu0::Q(self->primaryPartAttachment->pos) = Vu0::RotateTransposedMembers(((PlacedObject*)self->primaryPart->parent)->worldRot, Vu0::Q(vel));
    if (self->parkable != 0 && g_player != NULL && (pad->pressed & PAD_BUTTON_CROSS)) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        SetHoverBlasterState(self, HOVER_BLASTER_STATE_PARKED);
    }
}

// The activation handler: the switched collider's activation,
// and no longer active it stops being tinted.
void SetHoverBlasterTracked(HoverBlaster* self, void* activator)
{
    HandleSwitchedColliderActivation(self, activator);
    if (activator == NULL) {
        self->tinted = 0;
    }
}

// The transform method: unless hidden, sets its tree record's color and
// applies the placed object's transform. While tinted the model color is blended toward
// HOVER_BLASTER_HIT_COLOR by the product of two curves: one of the time since the hit state ended
// (held at its start while still in it), the other of a cosine pulsing from the hit (10 radians
// a second); untinted it is the model color.
void ApplyHoverBlasterTint(HoverBlaster* self, Camera* cam, ScaledTransform* xf)
{
    Rgba out;
    Rgba hitColor;
    f32 sinceFade;
    if (!(self->flags & PLACED_FLAG_HIDDEN)) {
        hitColor.word = HOVER_BLASTER_HIT_COLOR;
        if (self->tinted != 0) {
            if (self->state != HOVER_BLASTER_STATE_HIT) {
                sinceFade = (g_gameClock.time - self->tintFadeTime) * 0.5f;
            } else {
                sinceFade = 0.0f;
            }
            f32 pulse = Cosine((g_gameClock.time - self->tintStartTime) * 10.0f);
            f32 fade = g_hoverBlasterTintTimeCurve.x + sinceFade * (g_hoverBlasterTintTimeCurve.y + sinceFade * g_hoverBlasterTintTimeCurve.z);
            fade = g_unitRange.Limit(fade);
            f32 pulseAmount = g_hoverBlasterPulseCurve[0] + pulse * (g_hoverBlasterPulseCurve[1] + pulse * g_hoverBlasterPulseCurve[2]);
            pulseAmount = g_unitRange.Limit(pulseAmount);
            f32 blend = fade * pulseAmount;
            f32 keep = 1.0f - blend;
            out.r = (s32)(keep * g_defaultOutlineColor.r + blend * hitColor.r);
            out.g = (s32)(keep * g_defaultOutlineColor.g + blend * hitColor.g);
            out.b = (s32)(keep * g_defaultOutlineColor.b + blend * hitColor.b);
            out.a = g_defaultOutlineColor.a;
        } else {
            out = g_defaultOutlineColor;
        }
        SetObjectTreeRecordValue(self, *(u32*)&out);
        ApplyPlacedObjectTransform(self, cam, xf);
    }
}

// The collider's pending impulse: its pending linear impulse, taken into the primary part's frame
// and scaled by g_hoverBlasterImpulseScale, comes off the part's velocity (the part sways back
// against a push); then the collider's own step, with the flag passed through.
void ApplyHoverBlasterPendingImpulse(HoverBlaster* self, s32 moved)
{
    Vec4 local;
    Vec4 scaleVec;
    u128 scale = Vu0::FromFloatAt(g_hoverBlasterImpulseScale);
    PlacedObject* part = self->primaryPart;
    Vu0::Q(local) = Vu0::RotateTransposed(((PlacedObject*)part->parent)->worldRot, Vu0::Q(self->pendingLinear));
    u128 velocity = Vu0::Q(part->velocity);
    Vu0::Q(scaleVec) = scale;
    Vu0::Q(part->velocity) = Vu0::Sub(velocity, Vu0::MulX(Vu0::Q(local), scale));
    ApplyColliderPendingImpulse(self, moved);
}

// The hit-immunity test: a hit leaves it alone when it is a fall into a pit, it is not being
// steered, it is still tinted, or the pad-select flag is held.
s32 IsHoverBlasterImmuneToHit(HoverBlaster* self, s32 kind)
{
    if (kind == HIT_KIND_PIT || self->state == HOVER_BLASTER_STATE_HIT || self->state == HOVER_BLASTER_STATE_PARKED
        || self->state == HOVER_BLASTER_STATE_THROWN || self->tinted != 0 || IsPadSelectFlagHeld(self->world) != 0) return 1;
    return 0;
}

// The knockback's reply when Sly is thrown off (ApplyHitToHoverBlaster): sends him off along
// the collider's horizontal velocity at g_hoverBlasterLaunchSpeed with g_hoverBlasterLaunchLift upward, faces him
// back the way he came and knocks him back (PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK).
void ThrowPlayerFromHoverBlaster(HoverBlaster* self, HoverBlaster* other)
{
    Vec4 launch = self->velocity;
    launch.z = 0.0f;
    u128& horizontal = Vu0::Q(launch);
    Vec4 speedVec;
    u128 direction = Vu0::NormalizeOr(horizontal, Vu0::Q(g_unitXVector));
    Vu0::Q(speedVec) = Vu0::FromFloatAt(g_hoverBlasterLaunchSpeed);
    f32 lift = g_hoverBlasterLaunchLift;
    horizontal = Vu0::MulX(direction, Vu0::Q(speedVec));
    launch.z = lift;
    other->descriptor()->setVelocity(other, &launch);
    other->heading = WrapAngle(ArctangentOfRatio(launch.y, launch.x) + PI);
    TurnColliderTowardHeading(other);
    SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// The hit handler, taking a hit: refused (0) when it is immune (its hit-immunity test). Otherwise
// it is tinted while Sly has a lucky charm, takes the hit time and clears its root's state bits; a
// knockback with a reply calls the reply and throws it along its horizontal heading (faster with a
// charm) and its primary part along and down, spinning. With a charm (or no Sly) it goes to the hit
// state; without one Sly is put back in the world at playerFrameObject, made the active collider
// and knocked away (ThrowPlayerFromHoverBlaster). Either way it tells itself of the hit.
s32 ApplyHitToHoverBlaster(HoverBlaster* self, HitRequest* req)
{
    if (self->descriptor()->isImmuneToHit(self, req->kind)) {
        return 0;
    }
    if (HasLuckyCharm()) {
        self->tinted = 1;
    }
    self->tintStartTime = g_gameClock.time;
    ClearRootObjectStateBits(self->world, self, CONTACT_STATE_SETTLED);
    // A knockback with a reply: throw the collider and its part away along its heading.
    if (req->kind == HIT_KIND_KNOCKBACK && req->onHit != NULL) {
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
            Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_hoverBlasterPushSpeedWithCharm)));
        } else {
            Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_hoverBlasterPushSpeed)));
        }
        self->descriptor()->setVelocity(self, &push);
        // The part: pushed along and down, in its parent's frame, and spun about the horizontal
        // axis across the heading.
        Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_hoverBlasterBodyPushSpeed)));
        push.z = g_hoverBlasterBodyPushLift;
        TransformDirectionBetweenFrames(NULL, (PlacedObject*)self->primaryPart->parent, &push, &push);
        self->primaryPart->descriptor()->setVelocity(self->primaryPart, &push);
        Vu0::Set(dir, Vu0::FromFloats(-dir.y, dir.x, 0.0f));
        Vu0::Set(spin, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_hoverBlasterBodySpinSpeed)));
        TransformDirectionBetweenFrames(NULL, (PlacedObject*)self->primaryPart->parent, &spin, &spin);
        self->primaryPart->descriptor()->setSpin(self->primaryPart, &spin);
    }
    HitRequestOrNotice msg;
    if (HasLuckyCharm() || g_player == NULL) {
        SetHoverBlasterState(self, HOVER_BLASTER_STATE_HIT);
    } else {
        g_player->desc->addToParent(g_player);
        g_player->descriptor()->copyFrameFrom(g_player, self->playerFrameObject);
        self->playerFrameObject->desc->removeFromParent(self->playerFrameObject);
        ActivateSwitchedCollider(g_player);
        SetHoverBlasterState(self, HOVER_BLASTER_STATE_THROWN);
        InitHitRequest(&msg.request, HIT_KIND_KNOCKBACK, self);
        msg.request.onHit = (void (*)(void*, void*))ThrowPlayerFromHoverBlaster;
        g_player->descriptor()->applyHit(g_player, &msg.request);
        self->partMode = PART_MODE_DROP;
    }
    msg.notice.receiver = self;
    msg.notice.source = req->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &msg.notice);
    return 1;
}

// Gathers its contacts: those of its parts with a part mode go to heldContacts (the update turns
// them into hits), then the turning collider's.
void CollectHoverBlasterContacts(HoverBlaster* self)
{
    ExtractContactsByPartMode(self, &self->heldContacts);
    CollectTurningColliderContacts(self);
}

// The contact-value method: a contact's friction. On ground it stands on (isGroundContact), a curve
// of the time since the hit clamped to the unit range, times g_hoverBlasterGripScale (1.5);
// otherwise 0. The bounce is cleared.
void ComputeHoverBlasterContactValue(HoverBlaster* self, BodyContact* contact, s32 end)
{
    if (self->descriptor()->isGroundContact(self, contact, end)) {
        f32 sinceHit = g_gameTime - self->tintStartTime;
        f32 grip = g_unitRange.Limit(g_hoverBlasterGripCurve[0] + sinceHit * (g_hoverBlasterGripCurve[1] + sinceHit * g_hoverBlasterGripCurve[2]));
        f32 gripScale = g_hoverBlasterGripScale[0];
        contact->bounce = 0.0f;
        contact->friction = grip * gripScale;
    } else {
        contact->friction = 0.0f;
        contact->bounce = 0.0f;
    }
}

// The notification handler: the walker player's markers arm (ANIMATION_MARKER_PRESS_ARM) and disarm
// the press that lets the second stick end the hit state (ControlHoverBlaster); on the walker's
// arrival its keys are read and not used. Then the switched collider's handling.
void HandleHoverBlasterNotification(HoverBlaster* self, s32 code, ObjectNotice* rec)
{
    s32 keys[2];

    if (code != OBJECT_NOTIFY_ANIMATION_MARKER) {
        if (code == OBJECT_NOTIFY_WALKER_EDGE_STARTED) {
            if (rec == (ObjectNotice*)self->walker) {
                GetStateWalkerCurrentKey((StateWalker*)rec, &keys[0]);
                GetStateWalkerTargetKey(self->walker, &keys[1]);
            }
        }
    } else {
        StateWalker* walker = self->walker;
        AnimationPlayer* source = rec->player;
        if (walker != NULL && source == walker->player) {
            s32 marker = rec->code;
            if (marker != ANIMATION_MARKER_PRESS_ARM) {
                if (marker == ANIMATION_MARKER_PRESS_DISARM) {
                    self->pressArmed = 0;
                }
            } else {
                self->pressArmed = 1;
            }
        }
    }
    HandleSwitchedColliderNotification(self, code, rec);
}

// The hit-phase method: hit (1) while it is tinted, else not (0).
s32 GetHoverBlasterHitPhase(HoverBlaster* self)
{
    return self->tinted != 0;
}

// Changes the collider's state: leaving a hit state starts the tint's fade (and the thrown state
// clears its part mode); parked and steered walk the walker to their keys, the hit states jump it
// to theirs with the fade held (thrown also sets PART_MODE_DROP); every state but steered stops,
// faces along its heading and stops reaching for pickups.
void SetHoverBlasterState(HoverBlaster* self, s32 state)
{
    s32 old = self->state;
    if (state != old) {
        switch (old) {
        case HOVER_BLASTER_STATE_HIT:
            self->tintFadeTime = g_gameClock.time;
            break;
        case HOVER_BLASTER_STATE_THROWN:
            self->partMode = PART_MODE_NONE;
            self->tintFadeTime = g_gameClock.time;
            break;
        }
        switch (state) {
        case HOVER_BLASTER_STATE_PARKED:
            SetStateWalkerTarget(self->walker, HOVER_BLASTER_KEY_PARK);
            break;
        case HOVER_BLASTER_STATE_STEERED:
            SetStateWalkerTarget(self->walker, HOVER_BLASTER_KEY_STAND);
            break;
        case HOVER_BLASTER_STATE_HIT:
            TeleportStateWalker(self->walker, HOVER_BLASTER_KEY_HIT);
            self->tintFadeTime = HOVER_BLASTER_FADE_TIME_HELD;
            break;
        case HOVER_BLASTER_STATE_THROWN:
            TeleportStateWalker(self->walker, HOVER_BLASTER_KEY_THROWN);
            self->partMode = PART_MODE_DROP;
            self->tintFadeTime = HOVER_BLASTER_FADE_TIME_HELD;
            break;
        }
        // Only the steered state can be hit and reached: it alone keeps its heading velocity and
        // its pickup reach.
        switch (state) {
        case HOVER_BLASTER_STATE_PARKED:
        case HOVER_BLASTER_STATE_HIT:
        case HOVER_BLASTER_STATE_THROWN:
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
