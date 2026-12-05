// SPDX-License-Identifier: CC0-1.0
// PAL: after a failed code checksum the choice is given up when RandomIntInRange(0, 100) is
// over 20, where US waits for the game clock to pass a random time (RandomFloatInRange).
s32 RandomIntInRange(s32 lo, s32 hi);

s32 ChoosePlayerTargetByCost(Player* self, BaseObject* keep)
{
    Vec4 cur0;
    Vec4 best0;
    Vec4 cur1;
    Vec4 best1;
    Vec4 from;
    Vec4 at;
    f32 t;
    f32 cost;
    f32 tPath;
    f32 tPathBest;
    f32 tVector;
    f32 tVectorBest;
    f32 tPoint;
    f32 tCurve;
    f32 tCurveBest;
    s32 kind = -1;
    ListedPointObject* bestSpire;
    Rail* bestRail;
    TargetPoint* bestPoint;
    TargetCurve* bestCurve;
    HookSpot* bestHook;
    TargetVector* bestClimb;
    f32 bestCost;
    f32 bestT;
    f32 bestPathT;
    f32 bestPointT;
    f32 bestCurveT;
    f32 bestVectorT;

    // With a target to keep, every other candidate is skipped and the kept one wins whatever it
    // costs.
    if (keep != 0) {
        bestCost = -3.40282347e+38f;
    } else {
        bestCost = 3.40282347e+38f;
    }
    bestT = 0.0f;
    // Spires: the leap's cost to each one not too far below; each kind of target below is scored
    // the same way, given its own bias, and dropped over the cost limit or when the arc is blocked.
    ComputeUpwardBoostVelocity(self, &from);
    for (ListedPointObject* candidate = (ListedPointObject*)self->world->listedPoints.head; candidate != 0; candidate = *(ListedPointObject**)&candidate->link) {
        ConvertPositionToWorld(candidate, &at);
        if (candidate != keep && candidate->maxHeightAbove < self->pos.z - at.z) {
            continue;
        }
        ScorePlayerTargetPlacement(self, &from, candidate->parent, &at, 0, &t, &cost, &cur0, &cur1);
        cur1.z = from.z + t * self->gravity.z;
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_placementTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            if (AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &from, &cur0, &cur1, 0)) {
                continue;
            }
        }
        best0 = cur0;
        best1 = cur1;
        bestSpire = candidate;
        kind = 3;
        bestCost = bestCost <? cost;
        bestT = t;
    }
    // Rails: the cheapest place along each rail, searched from the point nearest the player and
    // kept clear of the ends.
    for (Rail* path = (Rail*)self->world->rails.head; path != 0; path = *(Rail**)&path->link) {
        Vec4 at2;
        CostContext ctx;
        Vec4 railOffset;
        TransformPointBetweenFrames(0, (PlacedObject*)path->parent, (Vec4*)self->probeVertex, &at);
        if (path->curve->vt->findNearestPoint) {
            path->curve->vt->findNearestPoint(path->curve, &at, 0, &at2, 0, &tPath, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)path->parent, 0, &at2, &at2);
        if (path != keep && path->maxHeightAbove < self->pos.z - at2.z) {
            continue;
        }
        ctx.self = self;
        ctx.target = path;
        ctx.v = from;
        CostContext* c = &ctx;
        f32 start = tPath;
        f32 step = GetPathCurveSearchStep(path->curve);
        f32 lo = path->curve->vt->timeAtLength(path->curve, g_targetPathEdgeInset);
        FindLocalMinimum((MinimumFn)ScoreRailAt, c, start, step, lo,
                         path->curve->vt->timeAtLength(path->curve, path->curve->vt->endLength(path->curve) - g_targetPathEdgeInset),
                         &tPathBest, &cost);
        if (path != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, path, cost, g_railTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnRail(self, path, &at2, &railOffset, tPathBest);
        ScorePlayerTargetPlacement(self, &from, path->parent, &at2, &railOffset, &t, 0, &cur0, &cur1);
        cur1.z = from.z + t * self->gravity.z;
        if (path != keep && AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &from, &cur0, &cur1, 0)) {
            continue;
        }
        best0 = cur0;
        best1 = cur1;
        bestRail = path;
        kind = 4;
        bestCost = bestCost <? cost;
        bestT = t;
        bestPathT = tPathBest;
    }
    // Hooks: the aim spots that answer to the hook (class 0x76), within reach and not the one just
    // left; the leap's time is searched.
    for (AimSpot* candidate = (AimSpot*)g_aimSpotList.list.head; candidate != 0; candidate = *(AimSpot**)&candidate->link) {
        if (candidate != keep) {
            if (keep != 0) {
                continue;
            }
            if (candidate == self->previousBoundObject) {
                continue;
            }
            if ((candidate->attackMask & ATTACK_KIND_HOOK) == 0) {
                continue;
            }
            if (!IsObjectOfKind(candidate, 0x76)) {
                continue;
            }
        }
        GetObjectWorldPosition(candidate, &at);
        if (candidate != keep) {
            if (((HookSpot*)candidate)->maxHeightAbove < self->pos.z - at.z) {
                continue;
            }
            s32 far = g_farTargetDistance * g_farTargetDistance < DistanceSquared(at, self->worldPos);
            if (far) {
                continue;
            }
        }
        PathScoreArgs args;
        Vec4 p;
        args.self = self;
        args.frame = candidate->parent;
        args.point = candidate->pos;
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, 0.5f, 0.25f, 0.25f, 3.0f, &t, &cost);
        ScorePlayerLeapToPoint(self, args.frame, t, &args.point, 0, &cur0, &cur1);
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_hookTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            TransformPointBetweenFrames((PlacedObject*)args.frame, 0, &args.point, &p);
            if (AddTargetObstructionCost(t, self, 0, 0, &self->worldPos, &self->velocity, &cur0, &cur1, &p)) {
                continue;
            }
        }
        best0 = cur0;
        best1 = cur1;
        best0.z -= 75.0f;
        bestHook = (HookSpot*)candidate;
        kind = 6;
        bestCost = cost <? bestCost;
        bestT = t;
    }
    // Climbing paths: the cheapest place along each one, then the leap's time to it.
    for (TargetVector* candidate = (TargetVector*)g_targetVectors.list.head; candidate != 0; candidate = *(TargetVector**)&candidate->link) {
        Vec4 at2;
        PathScoreContext near;
        PathScoreArgs args;
        Vec4 p;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, &self->worldPos, &at);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &at, 0, &at2, 0, 0, &tVector);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &at2, &at2);
        if (candidate != keep) {
            if (candidate->maxHeightAbove < self->pos.z - at2.z) {
                continue;
            }
            s32 far = g_farTargetDistance < Distance(at2, self->worldPos);
            if (far) {
                continue;
            }
        }
        PathScoreContext* n = &near;
        near.self = self;
        near.target = candidate;
        f32 start = tVector;
        FindLocalMinimum((MinimumFn)ScoreTargetPathNearest, n, start, 100.0f, 50.0f, candidate->curve->vt->endLength(candidate->curve) - 50.0f,
                         &tVectorBest, &cost);
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_nearestPathTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        args.self = self;
        args.frame = candidate->parent;
        if (candidate->curve->vt->sampleAtLength) {
            candidate->curve->vt->sampleAtLength(candidate->curve, tVectorBest, &args.point, 0);
        }
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, 0.5f, 0.25f, 0.25f, 3.0f, &t, 0);
        ScorePlayerLeapToPoint(self, args.frame, t, &args.point, 0, &cur0, &cur1);
        if (candidate != keep) {
            TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &args.point, &p);
            if (AddTargetObstructionCost(t, self, 0, 0, &self->worldPos, &self->velocity, &cur0, &cur1, &p)) {
                continue;
            }
        }
        best0 = cur0;
        kind = 7;
        best0.z -= 75.0f;
        best1 = cur1;
        bestClimb = candidate;
        bestCost = cost <? bestCost;
        bestT = t;
        bestVectorT = tVectorBest;
    }
    // Target points: the cheapest place round each point's circle, from the player's bearing.
    for (TargetPoint* candidate = (TargetPoint*)g_targetPointList.head; candidate != 0; candidate = *(TargetPoint**)&candidate->link) {
        CostContext ctx;
        Vec4 d;
        // The point and curve searches weigh their cost and test it against the limit, both
        // named here (bound by reference: their %hi parts are formed at the top of the body).
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        ConvertPositionToWorld(candidate, &at);
        if (candidate->maxHeightAbove < self->pos.z - at.z) {
            continue;
        }
        CostContext* c = &ctx;
        void* fn = (void*)ScoreTargetPointAt;
        Vu0::Set(d, Vu0::Sub(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(at)).q);
        ctx.v = self->velocity;
        ctx.self = self;
        ctx.target = candidate;
        f32 lo = -3.40282347e+38f;
        f32 hi = 3.40282347e+38f;
        FindLocalMinimum((MinimumFn)fn, c, ArctangentOfRatio(d.y, d.x) * candidate->circleRadius, g_pointSearchStep, lo, hi, &tPoint, &cost);
        cost = cost * weight;
        if (candidate != keep) {
            if (cost >= maxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_pointTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnTargetPoint(candidate, &at, 0, tPoint);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &at, 0, &t, 0, &cur0, &cur1);
        cur1.z = self->velocity.z + t * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &self->velocity, &cur0, &cur1, 0)) {
            continue;
        }
        best0 = cur0;
        best1 = cur1;
        bestPoint = candidate;
        kind = 1;
        bestCost = cost <? bestCost;
        bestT = t;
        bestPointT = tPoint;
    }
    // Target curves: the cheapest place along each curve, clear of its ends.
    for (TargetCurve* candidate = (TargetCurve*)g_targetCurveList.head; candidate != 0; candidate = *(TargetCurve**)&candidate->link) {
        Vec4 at2;
        CostContext ctx;
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, (Vec4*)self->probeVertex, &at);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &at, 0, &at2, 0, 0, &tCurve);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &at2, &at2);
        if (candidate->maxHeightAbove < self->pos.z - at2.z) {
            continue;
        }
        CostContext* c = &ctx;
        ctx.self = self;
        ctx.v = self->velocity;
        ctx.target = candidate;
        f32 start = tCurve;
        FindLocalMinimum((MinimumFn)ScoreTargetCurveAt, c, start, g_curveSearchStep, 30.0f, candidate->curve->vt->endLength(candidate->curve) - 30.0f,
                         &tCurveBest, &cost);
        cost = cost * weight;
        if (candidate != keep) {
            if (cost >= maxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_curveTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnTargetCurve(candidate, &at2, 0, tCurveBest);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &at2, 0, &t, 0, &cur0, &cur1);
        cur1.z = self->velocity.z + t * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &self->velocity, &cur0, &cur1, 0)) {
            continue;
        }
        bestCost = cost <? bestCost;
        best0 = cur0;
        best1 = cur1;
        bestCurve = candidate;
        kind = 0;
        bestT = t;
        bestCurveT = tCurveBest;
    }
    // After a failed code checksum, the leap fails four times in five.
    if (g_codeChecksumFailed != 0 && RandomIntInRange(0, 100) > 20) {
        return self->subState;
    }
    s32 state;
    // Take the winner as the player's target, or play the failure sound and stay.
    switch (kind) {
    case 3:
        self->targetNode = bestSpire;
        state = PLAYER_SUBSTATE_LEAP_TO_SPIRE;
        break;
    case 4:
        self->targetTrack = bestRail;
        self->trackPos = bestPathT;
        self->trackDistance = bestRail->curve->vt->lengthAtTime(bestRail->curve, bestPathT);
        state = PLAYER_SUBSTATE_LEAP_TO_RAIL;
        break;
    case 1:
        self->targetPoint = bestPoint;
        self->targetPointPlace = bestPointT;
        state = PLAYER_SUBSTATE_LEAP_TO_POINT;
        break;
    case 0:
        self->targetCurve = bestCurve;
        self->targetCurvePos = bestCurveT;
        state = PLAYER_SUBSTATE_LEAP_TO_CURVE;
        break;
    case 6:
        self->aimCurve = 0;
        self->boundObject = bestHook;
        self->aimTarget = bestHook;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        state = PLAYER_SUBSTATE_LEAP_TO_HOOK;
        break;
    case 7:
        self->aimCurve = bestClimb;
        self->aimCurvePos = bestVectorT;
        self->boundObject = 0;
        self->aimTarget = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        state = PLAYER_SUBSTATE_LEAP_TO_CLIMB;
        break;
    default:
        StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
        state = self->subState;
        break;
    }
    // Where and when the leap lands, for the player's pose.
    OwnerSnapshotAttachment* r = (OwnerSnapshotAttachment*)self->selfPoseSource;
    r->time = g_gameClock.time + bestT;
    ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = best0;
    ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
    ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = best1;
    return state;
}
