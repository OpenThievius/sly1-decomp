// SPDX-License-Identifier: CC0-1.0
// A target the player may jump at (target_arc.cpp): an object and the distance along its curve, or
// none for a point on the ground, and the point the arc goes to. ChooseBestTargetCandidate sorts
// and scores candidates of this shape (ScoreTargetCandidate) and gives the best one;
// ComputeTargetArc computes the arc to it; the player keeps one at Player::contactQuads (0x2B70).
// Written for this project from what the game's code does.
#ifndef TARGET_HIT_H
#define TARGET_HIT_H

#include "common.h"
#include "placed_object.h"

struct BaseObject;

struct TargetHit {
    union {
        Vec4 objectQuad;            // 0x00: the first quad, copied whole (TossPlayerAtTarget)
        struct {
            BaseObject* obj;        // 0x00: the object aimed at, none for a point on the ground
            f32 curveDistance;      // 0x04: the distance along the object's curve (a climbable, a
                                    // target curve or point, CLASS_PATH_CURVE_OBJECT)
        };
    };
    Vec4 point;                     // 0x10: the point the arc goes to: ComputeTargetArc's landing for a
                                    // candidate, the target itself when there is no object
};

typedef char check_TargetHit[sizeof(TargetHit) == 0x20 ? 1 : -1];

#endif
