// SPDX-License-Identifier: CC0-1.0
// The chains that swing under gravity (chain_link.h): the head of a chain sets up the steps of all its links
// (StartChainLink) and moves them each frame (SimulateChain).
#include "common.h"
#include "chain_link.h"
#include "class_id.h"
#include "object_motion.h"
#include "pose_source.h"
#include "mul_rotation.h"
#include "scalar_math.h"
#include "vu0.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/placed_object_model.h"
#include "functions/render_frame.h"
#include "functions/vector_math.h"
#include "functions/chain_link.h"

Vec4 g_chainLinkDefaultTipOffset = { 100.0f, 0.0f, 0.0f, 0.0f };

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
    while (link) {
        self->stepCount++;
        next = (BaseObject*)link->children.head;
        while (next && !IsObjectOfKind(next, CLASS_CHAIN_LINK)) {
            next = next->next;
        }
        link = (PlacedObject*)next;
    }
    if (self->stepCount < 2 && self->headSwings == 0) {
        self->stepCount = 0;
        return;
    }
    self->stepCount++;
    self->steps = (ChainStep*)AllocateZeroedFrontMemory(self->stepCount * sizeof(ChainStep));
    ChainStep* step = self->steps;
    link = self;
    while (link) {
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
    }
    TransformPointBetweenFrames(step[-1].node, NULL, &step[-1].restOffset, &step->pos);
    step->length = step[-1].length;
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
    if (self->steps[first - 1].node->rotationSource) {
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
    // Bug: the last step's place is not set, since step is still on the one before it. Only the last step gets a
    // velocity, since the second loop does not move step.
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
        Vu0::Set(step->vel, Vu0::MulAddX(Vec::Of(step->vel), Vec::Of(self->gravity), Vec::LoadScalar(g_gameClock.dt)));
    }
    f32 subDt = g_gameClock.dt / (f32)self->iterations;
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
            f32 relDamp = MinF(1.0f, -self->relativeDrag * subDt);
            f32 damp = MinF(1.0f, -self->drag * subDt);
            f32 bend = self->bendStiffness * angle * subDt;
            Vu0::Set(pull, Vu0::Cross(Vec::Of(axis), Vec::Of(segment)));
            Vu0::Set(step->vel, Vu0::MulAddX3WeightFirst(Vec::Of(step->vel), Vec::Scalar(relDamp), Vec::Of(relVel),
                                                         Vec::Scalar(damp), Vec::Of(step->vel), Vec::Scalar(bend),
                                                         Vec::Of(pull)));
            Vu0::Set(step->pos, Vu0::MulAddX(Vec::Of(step->pos), Vec::Of(step->vel), Vec::Scalar(subDt)));
            bendFrom = segment;
        }
        // Set each link back to its length; along its segment it moves as the link before.
        for (i = first; i < self->stepCount; i++) {
            step = &self->steps[i];
            prev = &self->steps[i - 1];
            Vu0::Set(axis, Vu0::Sub(Vec::Of(step->pos), Vec::Of(prev->pos)));
            Vec unit;
            unit.q = Vu0::NormalizeOr(Vec::Of(axis).q, Vec::Of(g_unitXVector).q);
            Vu0::Set(axis, unit);
            Vu0::Set(step->pos, Vu0::MulAddX(Vec::Of(prev->pos), Vec::Of(axis), Vec::LoadScalar(step->length)));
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
        LinkRecord* linkRecord = step->node->linkRecord;
        if (linkRecord) {
            linkRot = MulRotationDirect(MulRotationDirect(MulRotationDirect(frameRot, linkRecord->outerRotation),
                                                          step->node->initialRot),
                                        step->node->linkRecord->innerRotation);
        } else {
            MulRotationInto(&linkRot, frameRot, step->node->initialRot);
        }
        Vu0::Set(restDir, Vu0::Rotate(linkRot, Vec::Of(step->restOffset)));
        BuildRotationBetweenVectors(&restDir, &segment, &turn);
        linkRot = MulRotation(turn, linkRot);
        OrthonormalizeMatrix(&linkRot);
        step->node->worldRot = linkRot;
        step->node->rot = ComputeRotationInFrame(frameRot, linkRot);
        frameRot = linkRot;
    }
    RecomputeObjectFrame(self->steps[first - 1].node);
}

// Has the chain start again from where its objects are when its head is moved.
void CopyChainLinkFrame(ChainLink* self, PlacedObject* other)
{
    if (self->head == self) {
        self->resync = 1;
    }
    CopyPlacedObjectFrame(self, other);
}
