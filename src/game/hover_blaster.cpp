// SPDX-License-Identifier: CC0-1.0
// The chains that swing under gravity (ChainLink), and the hover blaster Sly rides in A Ghastly Voyage
// and Rapid Fire Assault (HoverBlaster).
#include "common.h"
#include "level_ids.h"
#include "class_id.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "vu0.h"
#include "switched_collider.h"
#include "shapes.h"
#include "chain_link.h"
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
#include "scalar_math.h"
#include "libm.h"
#include "mul_rotation.h"

// The outline it flashes while it recovers from a hit, a red.
#define HOVER_BLASTER_HIT_COLOR 0x800000A0
// How far the right stick must be pushed to turn it.
#define HOVER_BLASTER_AIM_STICK_THRESHOLD 0.7f
// How near its heading it must face to fire, in radians.
#define HOVER_BLASTER_FIRE_MAX_ANGLE 0.5f
#define HOVER_BLASTER_PICKUP_REACH_RADIUS 150.0f
// How long it cannot be hit again after a lucky charm took a hit, in seconds.
#define HOVER_BLASTER_RECOVER_DURATION 2.0f

Vec4 g_chainLinkDefaultTipOffset = { 100.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_hoverBlasterHeadingWeightCurve = { 1.0f, 0.0f, 0.0f, 0.0f };
ObjectLink g_hoverBlasterLinks[] = {
    { 0, 0x34D, offsetof(HoverBlaster, targetShape) },
    { 0, 0x350, offsetof(HoverBlaster, walkerGraph) },
    { OBJECT_LINK_NO_START, 0x60, offsetof(HoverBlaster, riderTorso) },
    { OBJECT_LINK_NO_START, 0x50, offsetof(HoverBlaster, riderHead) },
    { OBJECT_LINK_NO_START, 0x34E, offsetof(HoverBlaster, riderModel) },
    { OBJECT_LINK_OPTIONAL, 0x161, offsetof(HoverBlaster, collector.charmDisplays[0]) },
    { OBJECT_LINK_OPTIONAL, 0x162, offsetof(HoverBlaster, collector.charmDisplays[1]) },
    { OBJECT_LINK_OPTIONAL, 0x163, offsetof(HoverBlaster, collector.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, 0x160, offsetof(HoverBlaster, collector.charmAnchor) },
};
// What the rider's springs regain over the time since a hit.
PaddedQuadratic g_hoverBlasterHitRecoveryCurve = { { 0.0f, 2.0f, 0.0f } };
f32 g_hoverBlasterPositionSpringScale = 6.0f;
f32 g_hoverBlasterRotationSpringScale = 3.0f;
// The left stick's push gives the speed, how far the blaster and the rider lean, and how far the rider
// sways; so does the blaster's own speed.
PaddedQuadratic g_hoverBlasterStickSpeedCurve = { { 0.0f, 0.0f, 800.0f } };
ValueRange g_hoverBlasterStickSpeedRange = { 0.0f, 800.0f };
PaddedQuadratic g_hoverBlasterLeanCurve = { { 0.0f, 1.0f, 0.0f } };
f32 g_hoverBlasterLeanAngle = 0.15f;
PaddedQuadratic g_hoverBlasterRiderLeanCurve = { { 0.0f, 1.0f, 0.0f } };
f32 g_hoverBlasterRiderLeanAngle = -0.2f;
PaddedQuadratic g_hoverBlasterSpeedSwayCurve = { { 0.0f, 0.00125f, 0.0f } };
PaddedQuadratic g_hoverBlasterStickSwayCurve = { { 0.0f, 2.0f, -1.0f } };
f32 g_hoverBlasterSpeedSway = 15.0f;
f32 g_hoverBlasterStickSway = 10.0f;
// How red it is, by the time since the hit's clip ended and by a wave that starts at the hit.
PaddedQuadratic g_hoverBlasterHitFadeCurve = { { 1.0f, 0.0f, -0.75f } };
PaddedQuadratic g_hoverBlasterHitPulseCurve = { { 0.7f, 0.3f, 0.0f } };
f32 g_hoverBlasterRiderImpulseScale = 0.5f;
// Sly thrown off it, and the push of a knockback on the blaster and on its rider.
f32 g_hoverBlasterLaunchSpeed = 700.0f;
f32 g_hoverBlasterLaunchLift = 650.0f;
f32 g_hoverBlasterPushSpeedWithCharm = 650.0f;
f32 g_hoverBlasterPushSpeed = 300.0f;
f32 g_hoverBlasterRiderPushSpeed = 400.0f;
f32 g_hoverBlasterRiderPushLift = -100.0f;
f32 g_hoverBlasterRiderSpinSpeed = 5.0f;
// The friction it regains over the time since a hit.
f32 g_hoverBlasterGripScale = 1.5f;
PaddedQuadratic g_hoverBlasterGripCurve = { { 0.0f, 2.0f, 0.0f } };

void InitChainLink(ChainLink* self)
{
    InitPlacedObject(self);
    self->tipOffset = g_chainLinkDefaultTipOffset;
}

// Sets up the steps of the chain this link is the head of: one for each link down the chain and one
// for the tip. A single link that does not swing needs none.
void StartChainLink(ChainLink* self)
{
    BaseObject* next;

    StartPlacedObject(self);
    if (self->parent && IsObjectOfKind(self->parent, CLASS_CHAIN_LINK)) {
        return;
    }
    PlacedObject* link = self;
    if (self) {
        do {
            self->stepCount++;
            next = (BaseObject*)link->children.head;
            while (next && !IsObjectOfKind(next, CLASS_CHAIN_LINK)) {
                next = next->next;
            }
            link = (PlacedObject*)next;
        } while (next);
    }
    if (self->stepCount < 2 && self->headSwings == 0) {
        self->stepCount = 0;
        return;
    }
    self->stepCount++;
    self->steps = (ChainStep*)AllocateZeroedFrontMemory(self->stepCount * sizeof(ChainStep));
    ChainStep* step = self->steps;
    link = self;
    if (self) {
        do {
            ((ChainLink*)link)->head = self;
            step->node = link;
            step->pos = link->worldPos;
            Vu0::StoreX(step->length, Vu0::ToBits(Vu0::Length(Vu0::Q(link->pos))));
            next = (BaseObject*)link->children.head;
            while (next && !IsObjectOfKind(next, CLASS_CHAIN_LINK)) {
                next = next->next;
            }
            link = (PlacedObject*)next;
            if (next) {
                step->restOffset = link->pos;
            } else {
                step->restOffset = self->tipOffset;
            }
            step++;
        } while (next);
    }
    TransformPointBetweenFrames(step[-1].node, NULL, &step[-1].restOffset, &step->pos);
    step->length = step[-1].length;
}

// b turned by a.
static inline Mat3 TurnRotation(const Mat3& a, const Mat3& b) return r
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

// Moves the chain, once a frame. Each free link falls under gravity; then, in `iterations` smaller
// steps, it is bent back to within maxBend of the link before it, damped, straightened and set back to
// its length. At the end the links' objects are turned along their segments.
void SimulateChain(ChainLink* self)
{
    typedef Vu0::Vec Vec;
    if (self->frameStamp == g_frameCount) {
        return;
    }
    self->frameStamp = g_frameCount;
    UpdateLinkConstraint(self);
    if (!self->steps) {
        return;
    }
    // The first point that moves: the head's own object holds the first, and unless it swings the
    // second too.
    s32 first = self->headSwings != 0 ? 1 : 2;
    if (self->steps[first - 1].node->orientationSource) {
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
    // After a jump, start again from where the objects are.
    // Bug: every link takes the motion of the last one, since `step` is not set in the second loop.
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
    step = self->steps;
    step->pos = self->worldPos;
    ComputeObjectMotionInFrame(self, NULL, &step->pos, &step->vel, NULL, NULL, NULL);
    if (self->headSwings == 0) {
        step++;
        TransformPointBetweenFrames(self, NULL, &step[-1].restOffset, &step->pos);
        ComputeObjectMotionInFrame(self, NULL, &step->pos, &step->vel, NULL, NULL, NULL);
    }
    for (i = first; i < self->stepCount; i++) {
        step = &self->steps[i];
        Vu0::Set(step->vel, Vu0::MulAddX(Vec::Of(step->vel), Vec::Of(self->gravity), Vec::ScalarAt(ClockDt(&g_gameClock))));
    }
    f32 subDt = ClockDt(&g_gameClock) / (f32)self->iterations;
    for (s32 iteration = 0; iteration < self->iterations; iteration++) {
        if (self->headSwings != 0) {
            Vu0::Set(bendFrom, Vu0::RotateXyz(self->initialRot, Vec::Of(self->steps[0].restOffset)));
            if (self->parent) {
                Vu0::Set(bendFrom, Vu0::RotateXyz(self->parent->worldRot, Vec::Of(bendFrom)));
            }
        } else {
            Vu0::Set(bendFrom, Vu0::Sub(Vec::Of(self->steps[1].pos), Vec::Of(self->steps[0].pos)));
        }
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
            // Bug: the caps never hold, since the factors are negative.
            f32 maxDamp = 1.0f;
            f32 relDamp = MinF(maxDamp, -self->relativeDrag * subDt);
            f32 damp = MinF(maxDamp, -self->drag * subDt);
            f32 bend = self->bendStiffness * angle * subDt;
            Vu0::Set(pull, Vu0::Cross(Vec::Of(axis), Vec::Of(segment)));
            Vu0::Set(step->vel, Vu0::MulAddX3(Vec::Of(step->vel), Vec::Scalar(relDamp), Vec::Of(relVel), Vec::Scalar(damp),
                                             Vec::Of(step->vel), Vec::Scalar(bend), Vec::Of(pull)));
            Vu0::Set(step->pos, Vu0::MulAddX(Vec::Of(step->pos), Vec::Of(step->vel), Vec::Scalar(subDt)));
            bendFrom = segment;
        }
        // Set each link back to its length; along its segment it moves as the link before.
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
    // Turn the objects down the chain: each from its rest rotation in the frame of the one before, by
    // the turn that points its rest offset along its segment.
    if (self->headSwings != 0) {
        if (self->parent) {
            frameRot = self->parent->worldRot;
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
        if (rec) {
            linkRot = MulRotationValue(MulRotationValue(MulRotationValue(frameRot, rec->outerRotation), step->node->initialRot),
                                       step->node->linkRecord->innerRotation);
        } else {
            linkRot = MulRotationValue(frameRot, step->node->initialRot);
        }
        Vu0::Set(restDir, Vu0::Rotate(linkRot, Vec::Of(step->restOffset)));
        BuildRotationBetweenVectors(&restDir, &segment, &turn);
        linkRot = TurnRotation(turn, linkRot);
        OrthonormalizeMatrix(&linkRot);
        step->node->worldRot = linkRot;
        step->node->rot = MultiplyByTransposedMatrix3x3(frameRot, linkRot);
        frameRot = linkRot;
    }
    PlacedObject* firstTurned = self->steps[first - 1].node;
    if (firstTurned->desc->recomputeFrame) {
        firstTurned->desc->recomputeFrame(firstTurned);
    }
}

// A chain whose head was moved starts again from where its objects are.
void CopyChainLinkFrame(ChainLink* self, PlacedObject* other)
{
    if (self->head == self) {
        self->resync = 1;
    }
    CopyPlacedObjectFrame(self, other);
}

void InitHoverBlaster(HoverBlaster* self)
{
    InitCharacter(self);
    f32 heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->heading = heading;
    BuildAxisAngleMatrix(&g_unitZVector, heading, &self->headingMatrix);
    self->state = -1;
    self->hitTime = -10.0f;
    self->headingWeightCurve = g_hoverBlasterHeadingWeightCurve;
}

// It starts parked in the hubs, where Sly has to get on, else under his control.
void StartHoverBlaster(HoverBlaster* self)
{
    StartCharacter(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_hoverBlasterLinks), g_hoverBlasterLinks);
    self->descriptor()->copyMeshesInFrame(self, self->targetShape, 1);
    AddOffsetPoseSource(self->riderTorso, POSE_SOURCE_KEY_PART_OFFSET, &self->riderTorsoPose);
    self->riderTorsoPose->positionMode = POSE_SOURCE_MODE_SPRING;
    self->riderTorsoPose->rotationMode = POSE_SOURCE_MODE_SPRING;
    self->riderTorso->descriptor()->chooseActivePoseSources(self->riderTorso);
    AddOffsetPoseSource(self->riderHead, POSE_SOURCE_KEY_PART_OFFSET, &self->riderHeadPose);
    self->riderHeadPose->rotationMode = POSE_SOURCE_MODE_SPRING;
    self->riderHead->descriptor()->chooseActivePoseSources(self->riderHead);
    self->walker = CreateStateWalker(self->walkerGraph, self, -1, ANIMATION_PLAYER_FOLLOW_CURVES);
    s32 state;
    if (self->parkable == 0 || !g_player) {
        state = HOVER_BLASTER_STATE_STEERED;
    } else {
        state = HOVER_BLASTER_STATE_PARKED;
    }
    SetHoverBlasterState(self, state);
    self->collector.pickupReachObject = self;
    self->collector.pickupReachRadius = HOVER_BLASTER_PICKUP_REACH_RADIUS;
}

// Takes the hits of the contacts with attacking parts, then lets the rider settle again.
void UpdateHoverBlaster(HoverBlaster* self, f32 dt)
{
    HitRequest hit;
    BodyContact* contact;
    Collider* owner;
    s32 mode;
    s32 selfEnd;

    UpdateCharacter(self, dt);
    if (HasSelfDrivenPoseSource(self)) {
        ResetHoverBlasterOrientation(self);
    }
    BodyContact* head = self->hitContacts;
    if (head) {
        contact = head;
        do {
            selfEnd = (contact->end[0].body != self);
            owner = contact->end[1 - selfEnd].part;
            while (owner && owner->partMode == PART_MODE_NONE) {
                owner = (Collider*)owner->parent;
            }
            if (owner) {
                mode = owner->partMode;
                if (mode == PART_MODE_COPY || mode == PART_MODE_MOVE) {
                    InitHitRequest(&hit, HIT_KIND_KNOCKBACK, owner);
                    while (owner) {
                        if (owner->descriptor()->prepareHit(owner, contact, &hit)) {
                            break;
                        }
                        owner = (Collider*)owner->parent;
                    }
                    self->descriptor()->applyHit(self, &hit);
                }
            }
            contact = contact->next;
        } while (contact);
        FreePooledContactChain(self->world, self->hitContacts);
        self->hitContacts = NULL;
    }
    f32 sinceHit = g_gameClock.time - self->hitTime;
    f32 springScale = g_unitRange.Limit(g_hoverBlasterHitRecoveryCurve.Eval(sinceHit));
    SetScaledPositionSpring(self->riderTorso, springScale * g_hoverBlasterPositionSpringScale);
    SetScaledRotationSpring(self->riderTorso, springScale * g_hoverBlasterRotationSpringScale);
    if (self->recovering != 0 && self->state != HOVER_BLASTER_STATE_HIT) {
        f32 sinceHitEnd = g_gameClock.time - self->hitEndTime;
        if (sinceHitEnd > HOVER_BLASTER_RECOVER_DURATION) {
            self->recovering = 0;
        }
    }
}

// Heads the blaster the way an animation moves it.
void ResetHoverBlasterOrientation(HoverBlaster* self)
{
    f32 heading, pitch, speed;
    ComputeFollowSteering(g_gameClock.dt, self->heading, self, NULL, NULL, &heading, &pitch, &speed);
    self->heading = heading;
    BuildYawPitchMatrix(heading, pitch, &self->headingMatrix);
    Vu0::Q(self->headingVelocity) = Vu0::FromFloats(-speed, 0.0f, 0.0f);
}

void FinishHoverBlasterHit(HoverBlaster* self)
{
    FinishControllableHit(self);
    SetHoverBlasterState(self, HOVER_BLASTER_STATE_STEERED);
}

// m turned by r.
static inline Mat3 TurnRotationRows(const Mat3& r, const Mat3& m) return out
{
    const u128* q = (const u128*)&m;
    Mat3 t;
    Vu0::Q(t.r[0]) = Vu0::Rotate(r, q[0]);
    out.r[0] = t.r[0];
    Vu0::Q(t.r[1]) = Vu0::Rotate(r, q[1]);
    out.r[1] = t.r[1];
    Vu0::Q(t.r[2]) = Vu0::RotateXyz(r, q[2]);
    out.r[2] = t.r[2];
}

// Flies the blaster: the right stick turns it and fires, the left stick moves it, whichever way it
// faces, and leans it and its rider that way. Pushing the right stick late in a hit's clip cuts the
// clip short; Cross gets Sly off in the hubs.
void ControlHoverBlaster(HoverBlaster* self, f32 dt, PadRecord* pad)
{
    Vec4 offset;
    Vec4 axis;
    Mat3 tilt;
    Mat3 turn;
    Mat3 lean;
    Mat3 riderRot;
    s32 currentKey;
    s32 targetKey;
    f32 stickHeading;
    if (HasSelfDrivenPoseSource(self)) {
        return;
    }
    GetStateWalkerCurrentKey(self->walker, &currentKey);
    GetStateWalkerTargetKey(self->walker, &targetKey);
    if (self->state == HOVER_BLASTER_STATE_HIT) {
        if (currentKey == HOVER_BLASTER_KEY_STAND) {
            self->descriptor()->finishHit(self);
        } else if (self->pressArmed != 0 && pad->secondStickMagnitude > HOVER_BLASTER_AIM_STICK_THRESHOLD) {
            self->descriptor()->finishHit(self);
            TeleportStateWalker(self->walker, HOVER_BLASTER_KEY_STAND);
            GetStateWalkerCurrentKey(self->walker, &currentKey);
            GetStateWalkerTargetKey(self->walker, &targetKey);
        }
    }
    if (currentKey != HOVER_BLASTER_KEY_STAND && currentKey != HOVER_BLASTER_KEY_FIRE) {
        return;
    }
    if (targetKey != STATE_WALKER_KEY_NONE && targetKey != HOVER_BLASTER_KEY_STAND && targetKey != HOVER_BLASTER_KEY_FIRE) {
        return;
    }
    HandleStepSequenceSkipButtons(self, pad);
    if (!IsTopCameraController(&g_camera->idleController) && pad->secondStickMagnitude > HOVER_BLASTER_AIM_STICK_THRESHOLD) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_RIGHT, &self->heading);
        if (fabsf(WrapAngle(self->heading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x))) < HOVER_BLASTER_FIRE_MAX_ANGLE && g_movieChecksumFailed == 0) {
            SetStateWalkerTarget(self->walker, HOVER_BLASTER_KEY_FIRE);
        }
    } else {
        SetStateWalkerTarget(self->walker, HOVER_BLASTER_KEY_STAND);
    }
    // The heading velocity is how the ground passes under it: the way back from the left stick.
    ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &stickHeading);
    f32 stickSpeed = g_hoverBlasterStickSpeedRange.Clamp(g_hoverBlasterStickSpeedCurve.Eval(pad->stickMagnitude));
    ComputePolarOffset(&offset, stickHeading + PI, stickSpeed, 0.0f);
    ComputePolarOffset(&axis, stickHeading, 1.0f, 0.0f);
    Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(axis));
    f32 leanAmount = g_unitRange.Limit(g_hoverBlasterLeanCurve.Eval(pad->stickMagnitude));
    BuildAxisAngleMatrix(&axis, g_hoverBlasterLeanAngle * leanAmount, &tilt);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &turn);
    u128 row0 = Vu0::Rotate(tilt, Vu0::Q(turn.r[0]));
    Vu0::Q(self->headingMatrix.r[1]) = Vu0::Rotate(tilt, Vu0::Q(turn.r[1]));
    Vu0::Q(self->headingMatrix.r[2]) = Vu0::RotateXyz(tilt, Vu0::Q(turn.r[2]));
    Vu0::Q(self->headingMatrix.r[0]) = row0;
    lean = self->headingMatrix;
    Vu0::Q(self->headingVelocity) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(offset));
    riderRot = lean;
    // Bug: the rider leans by the blaster's amount, not by its own.
    f32 riderLeanAmount = g_unitRange.Limit(g_hoverBlasterRiderLeanCurve.Eval(pad->stickMagnitude));
    BuildAxisAngleMatrix(&axis, g_hoverBlasterRiderLeanAngle * leanAmount, &lean);
    PlacedObject* frame = self->riderTorso->parent;
    riderRot = MultiplyByTransposedMatrix3x3(frame->worldRot, TurnRotationRows(lean, frame->worldRot));
    self->riderTorsoPose->rot = riderRot;
    self->riderHeadPose->rot = riderRot;
    // The rider sways the way the blaster moves and the way the stick points.
    f32 speed = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity)));
    f32 speedSway;
    if (speed > 0.0f) {
        speedSway = g_hoverBlasterSpeedSway * g_unitRange.Clamp(g_hoverBlasterSpeedSwayCurve.Eval(speed)) / speed;
    } else {
        speedSway = 0.0f;
    }
    f32 stickSway = g_hoverBlasterStickSway * g_unitRange.Clamp(g_hoverBlasterStickSwayCurve.Eval(pad->stickMagnitude));
    ComputePolarOffset(&axis, stickHeading, 1.0f, 0.0f);
    Vec4 sway;
    Vu0::Q(sway) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(speedSway), Vu0::Q(axis), Vu0::Scalar(stickSway));
    Vu0::Q(self->riderTorsoPose->pos) = Vu0::RotateTransposedVecRows(self->riderTorso->parent->worldRot, Vu0::Q(sway));
    if (self->parkable != 0 && g_player && (pad->pressed & PAD_BUTTON_CROSS)) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        SetHoverBlasterState(self, HOVER_BLASTER_STATE_PARKED);
    }
}

void HandleHoverBlasterActivation(HoverBlaster* self, s32 active)
{
    HandleControllableActivation(self, active);
    if (!active) {
        self->recovering = 0;
    }
}

// Draws it, flashing red while it recovers from a hit.
void ApplyHoverBlasterTint(HoverBlaster* self, Camera* cam, ScaledTransform* xf)
{
    Rgba out;
    Rgba hitColor;
    f32 stateAge;
    if (!(self->flags & PLACED_FLAG_HIDDEN)) {
        hitColor.word = HOVER_BLASTER_HIT_COLOR;
        if (self->recovering != 0) {
            if (self->state != HOVER_BLASTER_STATE_HIT) {
                stateAge = (g_gameClock.time - self->hitEndTime) / HOVER_BLASTER_RECOVER_DURATION;
            } else {
                stateAge = 0.0f;
            }
            f32 pulse = Cosine((g_gameClock.time - self->hitTime) * 10.0f);
            f32 fade = g_unitRange.Limit(g_hoverBlasterHitFadeCurve.Eval(stateAge));
            f32 pulseLevel = g_unitRange.Limit(g_hoverBlasterHitPulseCurve.Eval(pulse));
            f32 hit = fade * pulseLevel;
            f32 normal = 1.0f - hit;
            out.r = (s32)(normal * g_defaultOutlineColor.r + hit * hitColor.r);
            out.g = (s32)(normal * g_defaultOutlineColor.g + hit * hitColor.g);
            out.b = (s32)(normal * g_defaultOutlineColor.b + hit * hitColor.b);
            out.a = g_defaultOutlineColor.a;
        } else {
            out = g_defaultOutlineColor;
        }
        SetObjectTreeOutlineColor(self, out.word);
        ApplyPlacedObjectTransform(self, cam, xf);
    }
}

// A push on the blaster sways its rider back.
void ApplyHoverBlasterPendingImpulse(HoverBlaster* self, s32 moved)
{
    Vec4 local;
    Vec4 scaleVec;
    u128 scale = Vu0::FromFloatAt(g_hoverBlasterRiderImpulseScale);
    PlacedObject* torso = self->riderTorso;
    Vu0::Q(local) = Vu0::RotateTransposed(torso->parent->worldRot, Vu0::Q(self->pendingLinear));
    u128 velocity = Vu0::Q(torso->velocity);
    Vu0::Q(scaleVec) = scale;
    Vu0::Q(torso->velocity) = Vu0::Sub(velocity, Vu0::MulX(Vu0::Q(local), scale));
    ApplyColliderPendingImpulse(self, moved);
}

// It takes a hit only while Sly controls it and it is not recovering from one; it never falls into a
// pit.
s32 IsHoverBlasterImmuneToHit(HoverBlaster* self, s32 kind)
{
    if (kind == HIT_KIND_PIT || self->state == HOVER_BLASTER_STATE_HIT || self->state == HOVER_BLASTER_STATE_PARKED
        || self->state == HOVER_BLASTER_STATE_THROWN || self->recovering != 0 || IsPadSelectFlagHeld(self->world)) {
        return 1;
    }
    return 0;
}

// The answer of the knockback that throws Sly off: he flies on the way the blaster went, facing back.
void ThrowPlayerFromHoverBlaster(HoverBlaster* self, Player* player)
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
    player->descriptor()->setVelocity(player, &launch);
    player->heading = WrapAngle(ArctangentOfRatio(launch.y, launch.x) + PI);
    TurnColliderTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// A knockback pushes the blaster on the way it moves and sways its rider. A lucky charm then takes the
// hit; without one Sly is thrown off.
s32 ApplyHitToHoverBlaster(HoverBlaster* self, HitRequest* req)
{
    if (self->descriptor()->isImmuneToHit(self, req->kind)) {
        return 0;
    }
    if (HasLuckyCharm()) {
        self->recovering = 1;
    }
    self->hitTime = g_gameClock.time;
    InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
    if (req->kind == HIT_KIND_KNOCKBACK && req->onHit) {
        req->onHit(req->context, self);
        Vec4 dir;
        Vec4 push;
        Vec4 spin;
        const Vec4* fallback = &g_unitXVector;
        dir = self->velocity;
        dir.z = 0.0f;
        u128 length = Vu0::Length(Vu0::Q(dir));
        if (Vu0::ToFloat(length) < 0.0001f) {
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
        Vu0::Set(push, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_hoverBlasterRiderPushSpeed)));
        push.z = g_hoverBlasterRiderPushLift;
        TransformDirectionBetweenFrames(NULL, self->riderTorso->parent, &push, &push);
        self->riderTorso->descriptor()->setVelocity(self->riderTorso, &push);
        Vu0::Set(dir, Vu0::FromFloats(-dir.y, dir.x, 0.0f));
        Vu0::Set(spin, Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(g_hoverBlasterRiderSpinSpeed)));
        TransformDirectionBetweenFrames(NULL, self->riderTorso->parent, &spin, &spin);
        self->riderTorso->descriptor()->setSpin(self->riderTorso, &spin);
    }
    HitRequestOrNotice msg;
    if (HasLuckyCharm() || !g_player) {
        SetHoverBlasterState(self, HOVER_BLASTER_STATE_HIT);
    } else {
        g_player->desc->addToParent(g_player);
        g_player->descriptor()->copyFrameFrom(g_player, self->riderModel);
        self->riderModel->desc->removeFromParent(self->riderModel);
        ActivateControllable(g_player);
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

void CollectHoverBlasterContacts(HoverBlaster* self)
{
    ExtractContactsByPartMode(self, &self->hitContacts);
    CollectCharacterContacts(self);
}

// It grips the ground only little by little after a hit.
void ComputeHoverBlasterContactMaterial(HoverBlaster* self, BodyContact* contact, s32 end)
{
    if (self->descriptor()->isGroundContact(self, contact, end)) {
        f32 sinceHit = g_gameTime - self->hitTime;
        f32 grip = g_unitRange.Limit(g_hoverBlasterGripCurve.Eval(sinceHit));
        f32 gripScale = g_hoverBlasterGripScale;
        contact->bounce = 0.0f;
        contact->friction = grip * gripScale;
    } else {
        contact->friction = 0.0f;
        contact->bounce = 0.0f;
    }
}

// The markers of a hit's clip say when the right stick can cut it short.
void HandleHoverBlasterNotification(HoverBlaster* self, s32 code, ObjectNotice* notice)
{
    s32 currentKey;
    s32 targetKey;

    switch (code) {
    case OBJECT_NOTIFY_WALKER_EDGE_STARTED:
        if (notice == (ObjectNotice*)self->walker) {
            GetStateWalkerCurrentKey(self->walker, &currentKey);
            GetStateWalkerTargetKey(self->walker, &targetKey);
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_MARKER: {
        StateWalker* walker = self->walker;
        AnimationPlayer* player = notice->player;
        if (walker && player == walker->animationPlayer) {
            switch (notice->code) {
            case ANIMATION_MARKER_PRESS_ARM:
                self->pressArmed = 1;
                break;
            case ANIMATION_MARKER_PRESS_DISARM:
                self->pressArmed = 0;
                break;
            }
        }
        break;
    }
    }
    HandleControllableNotification(self, code, notice);
}

s32 GetHoverBlasterHitPhase(HoverBlaster* self)
{
    return self->recovering ? HIT_PHASE_HURT : HIT_PHASE_NONE;
}

void SetHoverBlasterState(HoverBlaster* self, s32 state)
{
    s32 old = self->state;
    if (state != old) {
        switch (old) {
        case HOVER_BLASTER_STATE_HIT:
            self->hitEndTime = g_gameClock.time;
            break;
        case HOVER_BLASTER_STATE_THROWN:
            self->partMode = PART_MODE_NONE;
            self->hitEndTime = g_gameClock.time;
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
            self->hitEndTime = F32_MAX;
            break;
        case HOVER_BLASTER_STATE_THROWN:
            TeleportStateWalker(self->walker, HOVER_BLASTER_KEY_THROWN);
            self->partMode = PART_MODE_DROP;
            self->hitEndTime = F32_MAX;
            break;
        }
        switch (state) {
        case HOVER_BLASTER_STATE_PARKED:
        case HOVER_BLASTER_STATE_HIT:
        case HOVER_BLASTER_STATE_THROWN:
            self->headingVelocity = g_zeroVector;
            BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->headingMatrix);
            self->collector.pickupReachActive = 0;
            break;
        default:
            self->collector.pickupReachActive = 1;
            break;
        }
        self->state = state;
        self->stateTime = g_gameClock.time;
    }
}
