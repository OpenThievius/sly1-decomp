// SPDX-License-Identifier: CC0-1.0
// PAL: after a failed code checksum the choice is given up when RandomIntInRange(0, 100) is
// over 20, where US waits for the game clock to pass a random time (RandomFloatInRange).
s32 RandomIntInRange(s32 lo, s32 hi);

s32 ChoosePlayerTargetByCost(Player* self, BaseObject* keep)
{
    Vec4 landPoint;
    Vec4 bestLandPoint;
    Vec4 landVel;
    Vec4 bestLandVel;
    Vec4 launchVel;
    Vec4 targetPos;
    f32 leapTime;
    f32 cost;
    f32 railStartT;
    f32 railBestT;
    f32 climbStartLength;
    f32 climbBestLength;
    f32 pointBestPlace;
    f32 curveStartLength;
    f32 curveBestLength;
    s32 kind = PLAYER_TARGET_KIND_NONE;
    ListedPointObject* bestSpire;
    Rail* bestRail;
    TargetPoint* bestPoint;
    TargetCurve* bestCurve;
    HookSpot* bestHook;
    TargetVector* bestClimb;
    f32 bestCost;
    f32 bestLeapTime;
    f32 bestRailT;
    f32 bestPointPlace;
    f32 bestCurveLength;
    f32 bestClimbLength;

    // With a target to keep, every other candidate is skipped and the kept one wins whatever it
    // costs.
    if (keep != 0) {
        bestCost = -3.40282347e+38f;
    } else {
        bestCost = 3.40282347e+38f;
    }
    bestLeapTime = 0.0f;
    // Spires: the leap's cost to each one not too far below; each kind of target below is scored
    // the same way, given its own bias, and dropped over the cost limit or when the arc is blocked.
    ComputeUpwardBoostVelocity(self, &launchVel);
    for (ListedPointObject* candidate = (ListedPointObject*)self->world->listedPoints.head; candidate != 0; candidate = *(ListedPointObject**)&candidate->link) {
        ConvertPositionToWorld(candidate, &targetPos);
        if (candidate != keep && candidate->maxHeightAbove < self->pos.z - targetPos.z) {
            continue;
        }
        ScorePlayerTargetPlacement(self, &launchVel, candidate->parent, &targetPos, 0, &leapTime, &cost, &landPoint, &landVel);
        landVel.z = launchVel.z + leapTime * self->gravity.z;
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_placementTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            if (AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &launchVel, &landPoint, &landVel, 0)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestSpire = candidate;
        kind = PLAYER_TARGET_KIND_SPIRE;
        bestCost = bestCost <? cost;
        bestLeapTime = leapTime;
    }
    // Rails: the cheapest place along each rail, searched from the point nearest the player and
    // kept clear of the ends.
    for (Rail* rail = (Rail*)self->world->rails.head; rail != 0; rail = *(Rail**)&rail->link) {
        Vec4 nearestPos;
        CostContext ctx;
        Vec4 railOffset;
        TransformPointBetweenFrames(0, (PlacedObject*)rail->parent, (Vec4*)self->probeVertex, &targetPos);
        if (rail->curve->vt->findNearestPoint) {
            rail->curve->vt->findNearestPoint(rail->curve, &targetPos, 0, &nearestPos, 0, &railStartT, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)rail->parent, 0, &nearestPos, &nearestPos);
        if (rail != keep && rail->maxHeightAbove < self->pos.z - nearestPos.z) {
            continue;
        }
        ctx.self = self;
        ctx.target = rail;
        ctx.v = launchVel;
        // The search's start, step and low end as locals, as retail evaluates them before the high
        // end (passing railStartT directly changes the code).
        f32 start = railStartT;
        f32 step = GetPathCurveSearchStep(rail->curve);
        f32 lo = rail->curve->vt->timeAtLength(rail->curve, g_targetPathEdgeInset);
        FindLocalMinimum((MinimumFn)ScoreRailAt, &ctx, start, step, lo,
                         rail->curve->vt->timeAtLength(rail->curve, rail->curve->vt->endLength(rail->curve) - g_targetPathEdgeInset),
                         &railBestT, &cost);
        if (rail != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, rail, cost, g_railTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnRail(self, rail, &nearestPos, &railOffset, railBestT);
        ScorePlayerTargetPlacement(self, &launchVel, rail->parent, &nearestPos, &railOffset, &leapTime, 0, &landPoint, &landVel);
        landVel.z = launchVel.z + leapTime * self->gravity.z;
        if (rail != keep && AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &launchVel, &landPoint, &landVel, 0)) {
            continue;
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestRail = rail;
        kind = PLAYER_TARGET_KIND_RAIL;
        bestCost = bestCost <? cost;
        bestLeapTime = leapTime;
        bestRailT = railBestT;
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
            if (!IsObjectOfKind(candidate, OBJECT_CLASS_HOOK)) {
                continue;
            }
        }
        GetObjectWorldPosition(candidate, &targetPos);
        if (candidate != keep) {
            if (((HookSpot*)candidate)->maxHeightAbove < self->pos.z - targetPos.z) {
                continue;
            }
            // The test kept in a flag: a plain if on it changes the code.
            s32 far = g_farTargetDistance * g_farTargetDistance < DistanceSquared(targetPos, self->worldPos);
            if (far) {
                continue;
            }
        }
        PathScoreArgs args;
        Vec4 targetWorldPos;
        args.self = self;
        args.frame = candidate->parent;
        args.point = candidate->pos;
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN, LEAP_TIME_MAX, &leapTime, &cost);
        ScorePlayerLeapToPoint(self, args.frame, leapTime, &args.point, 0, &landPoint, &landVel);
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_hookTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            TransformPointBetweenFrames((PlacedObject*)args.frame, 0, &args.point, &targetWorldPos);
            if (AddTargetObstructionCost(leapTime, self, 0, 0, &self->worldPos, &self->velocity, &landPoint, &landVel, &targetWorldPos)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestLandPoint.z -= LANDING_POSE_RISE;
        bestHook = (HookSpot*)candidate;
        kind = PLAYER_TARGET_KIND_HOOK;
        bestCost = cost <? bestCost;
        bestLeapTime = leapTime;
    }
    // Climbing paths: the cheapest place along each one, then the leap's time to it.
    for (TargetVector* candidate = (TargetVector*)g_targetVectors.list.head; candidate != 0; candidate = *(TargetVector**)&candidate->link) {
        Vec4 nearestPos;
        PathScoreContext nearSearch;
        PathScoreArgs args;
        Vec4 targetWorldPos;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, &self->worldPos, &targetPos);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &targetPos, 0, &nearestPos, 0, 0, &climbStartLength);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &nearestPos, &nearestPos);
        if (candidate != keep) {
            if (candidate->maxHeightAbove < self->pos.z - nearestPos.z) {
                continue;
            }
            // The test kept in a flag: a plain if on it changes the code.
            s32 far = g_farTargetDistance < Distance(nearestPos, self->worldPos);
            if (far) {
                continue;
            }
        }
        nearSearch.self = self;
        nearSearch.target = candidate;
        FindLocalMinimum((MinimumFn)ScoreTargetPathNearest, &nearSearch, climbStartLength, CLIMB_SEARCH_STEP, CLIMB_EDGE_INSET, candidate->curve->vt->endLength(candidate->curve) - CLIMB_EDGE_INSET,
                         &climbBestLength, &cost);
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
            candidate->curve->vt->sampleAtLength(candidate->curve, climbBestLength, &args.point, 0);
        }
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN, LEAP_TIME_MAX, &leapTime, 0);
        ScorePlayerLeapToPoint(self, args.frame, leapTime, &args.point, 0, &landPoint, &landVel);
        if (candidate != keep) {
            TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &args.point, &targetWorldPos);
            if (AddTargetObstructionCost(leapTime, self, 0, 0, &self->worldPos, &self->velocity, &landPoint, &landVel, &targetWorldPos)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        kind = PLAYER_TARGET_KIND_CLIMB;
        bestLandPoint.z -= LANDING_POSE_RISE;
        bestLandVel = landVel;
        bestClimb = candidate;
        bestCost = cost <? bestCost;
        bestLeapTime = leapTime;
        bestClimbLength = climbBestLength;
    }
    // Target points: the cheapest place round each point's circle, from the player's bearing.
    for (TargetPoint* candidate = (TargetPoint*)g_targetPointList.head; candidate != 0; candidate = *(TargetPoint**)&candidate->link) {
        CostContext ctx;
        Vec4 fromPoint;
        // The point and curve searches weigh their cost and test it against the limit, both
        // named here (bound by reference: their %hi parts are formed at the top of the body).
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        ConvertPositionToWorld(candidate, &targetPos);
        if (candidate->maxHeightAbove < self->pos.z - targetPos.z) {
            continue;
        }
        // The scorer named before the bearing is worked out (passed inline, the code changes).
        MinimumFn scorer = (MinimumFn)ScoreTargetPointAt;
        Vu0::Set(fromPoint, Vu0::Sub(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(targetPos)).q);
        ctx.v = self->velocity;
        ctx.self = self;
        ctx.target = candidate;
        FindLocalMinimum(scorer, &ctx, ArctangentOfRatio(fromPoint.y, fromPoint.x) * candidate->circleRadius, g_pointSearchStep, -3.40282347e+38f, 3.40282347e+38f, &pointBestPlace, &cost);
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
        PlaceOnTargetPoint(candidate, &targetPos, 0, pointBestPlace);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &targetPos, 0, &leapTime, 0, &landPoint, &landVel);
        landVel.z = self->velocity.z + leapTime * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &self->velocity, &landPoint, &landVel, 0)) {
            continue;
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestPoint = candidate;
        kind = PLAYER_TARGET_KIND_POINT;
        bestCost = cost <? bestCost;
        bestLeapTime = leapTime;
        bestPointPlace = pointBestPlace;
    }
    // Target curves: the cheapest place along each curve, clear of its ends.
    for (TargetCurve* candidate = (TargetCurve*)g_targetCurveList.head; candidate != 0; candidate = *(TargetCurve**)&candidate->link) {
        Vec4 nearestPos;
        CostContext ctx;
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, (Vec4*)self->probeVertex, &targetPos);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &targetPos, 0, &nearestPos, 0, 0, &curveStartLength);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &nearestPos, &nearestPos);
        if (candidate->maxHeightAbove < self->pos.z - nearestPos.z) {
            continue;
        }
        ctx.self = self;
        ctx.v = self->velocity;
        ctx.target = candidate;
        FindLocalMinimum((MinimumFn)ScoreTargetCurveAt, &ctx, curveStartLength, g_curveSearchStep, CURVE_EDGE_INSET, candidate->curve->vt->endLength(candidate->curve) - CURVE_EDGE_INSET,
                         &curveBestLength, &cost);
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
        PlaceOnTargetCurve(candidate, &nearestPos, 0, curveBestLength);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &nearestPos, 0, &leapTime, 0, &landPoint, &landVel);
        landVel.z = self->velocity.z + leapTime * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &self->velocity, &landPoint, &landVel, 0)) {
            continue;
        }
        bestCost = cost <? bestCost;
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestCurve = candidate;
        kind = PLAYER_TARGET_KIND_CURVE;
        bestLeapTime = leapTime;
        bestCurveLength = curveBestLength;
    }
    // After a failed code checksum, the leap fails four times in five.
    if (g_codeChecksumFailed != 0 && RandomIntInRange(0, 100) > 20) {
        return self->subState;
    }
    s32 substate;
    // Take the winner as the player's target, or play the failure sound and stay.
    switch (kind) {
    case PLAYER_TARGET_KIND_SPIRE:
        self->targetNode = bestSpire;
        substate = PLAYER_SUBSTATE_LEAP_TO_SPIRE;
        break;
    case PLAYER_TARGET_KIND_RAIL:
        self->targetTrack = bestRail;
        self->trackPos = bestRailT;
        self->trackDistance = bestRail->curve->vt->lengthAtTime(bestRail->curve, bestRailT);
        substate = PLAYER_SUBSTATE_LEAP_TO_RAIL;
        break;
    case PLAYER_TARGET_KIND_POINT:
        self->targetPoint = bestPoint;
        self->targetPointPlace = bestPointPlace;
        substate = PLAYER_SUBSTATE_LEAP_TO_POINT;
        break;
    case PLAYER_TARGET_KIND_CURVE:
        self->targetCurve = bestCurve;
        self->targetCurvePos = bestCurveLength;
        substate = PLAYER_SUBSTATE_LEAP_TO_CURVE;
        break;
    case PLAYER_TARGET_KIND_HOOK:
        self->aimCurve = 0;
        self->boundObject = bestHook;
        self->aimTarget = bestHook;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        substate = PLAYER_SUBSTATE_LEAP_TO_HOOK;
        break;
    case PLAYER_TARGET_KIND_CLIMB:
        self->aimCurve = bestClimb;
        self->aimCurvePos = bestClimbLength;
        self->boundObject = 0;
        self->aimTarget = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        substate = PLAYER_SUBSTATE_LEAP_TO_CLIMB;
        break;
    default:
        StartSoundEffect(SOUND_TARGET_NOT_FOUND, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
        substate = self->subState;
        break;
    }
    // Where and when the leap lands, for the player's pose.
    LandingPose(self)->time = g_gameClock.time + bestLeapTime;
    LandingPose(self)->pos = bestLandPoint;
    LandingPose(self)->pos.z += LANDING_POSE_RISE;
    LandingPose(self)->vec = bestLandVel;
    return substate;
}
