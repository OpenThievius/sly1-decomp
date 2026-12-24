// SPDX-License-Identifier: CC0-1.0
// Inspector Carmelita Fox (Carmelita), chasing Sly from perch to perch, with the attack patterns
// (CarmelitaAttackPattern) and the zones (CarmelitaPerchZone) that direct her.
#include "common.h"
#include "object_motion.h"
#include "player.h"
#include "carmelita_attack_pattern.h"
#include "trigger_volume.h"
#include "explosive.h"
#include "carmelita.h"
#include "state_graph.h"
#include "animation.h"
#include "game_clock.h"
#include "base_object.h"
#include "placed_object.h"
#include "transform_object.h"
#include "object_pool.h"
#include "world.h"
#include "shapes.h"
#include "vu0.h"
#include "object_finder.h"
#include "class_id.h"
#include "object_message.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/transform_object.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/point_object.h"
#include "functions/object_list.h"
#include "functions/object_loading.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/controllable.h"
#include "functions/world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/carmelita.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/player.h"
#include "functions/switch.h"
#include "math_constants.h"
#include "normalize.h"
#include "level_data_ids.h"
#include "pose_source.h"
#include "state_walker.h"

#define CARMELITA_BARK_COUNT 7
#define CARMELITA_BARK_CHANCE 20        // percent

// The most shots she fires at the pattern's targets before one at Sly himself.
#define CARMELITA_MAX_SHOTS_BEFORE_PLAYER 3
// A new perch no farther than this from her counts as the one she is on.
#define CARMELITA_SAME_PERCH_DISTANCE 5.0f
// The pitch she leaps at (ComputeLaunchVelocityForPitch), and the seconds before she may fire once her leap's
// clip starts.
#define CARMELITA_LEAP_PITCH 0.5f
#define CARMELITA_LEAP_FIRE_DELAY 1.0f

// The Carmelita that is chasing Sly, or null.
Carmelita* g_currentCarmelita = NULL;
ObjectLink g_carmelitaLoadLinks[] = {
    { 0, CARMELITA_GRAPH_ID, offsetof(Carmelita, stateGraph) },
    { 0, CARMELITA_TOP_PROP_ID, offsetof(Carmelita, topProp) },
    { 0, CARMELITA_LOWER_MODEL_ID, offsetof(Carmelita, lowerModel) },
    { 0, CARMELITA_SHORT_PROP_CLIP, offsetof(Carmelita, shortPropAnimation) },
    { 0, CARMELITA_LONG_PROP_CLIP, offsetof(Carmelita, longPropAnimation) },
};
ObjectLink g_carmelitaStartLinks[] = {
    { 0, CARMELITA_HAND_POINT_ID, offsetof(Carmelita, handPoint) },
    { 0, CARMELITA_FOOT_POINT_ID, offsetof(Carmelita, footPoint) },
};
// How long a shot lives, in flight times to its target; the second is unused.
f32 g_carmelitaShotLifetimeScale[] = { 1.25f, 1.5f };

void InitCarmelita(Carmelita* self)
{
    InitCollider(self);
    self->perchZoneId = OBJECT_ID_NONE;
    self->mode = CARMELITA_MODE_NONE;
    self->barkFarRange = 3000.0f;
    self->barkNearRange = 1000.0f;
    SetListLinkOffset(&self->activeZones, offsetof(CarmelitaPerchZone, activeZonesLink));
    self->turnRamp.Set(25.0f, 0.0f, 0.25f);
    g_currentCarmelita = NULL;
}

// Loads her and measures the clip that takes her from her turn into her leap.
void LoadCarmelita(Carmelita* self, BufferedStream* stream)
{
    s32 i;
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_carmelitaLoadLinks), g_carmelitaLoadLinks);
    for (i = 0; i < self->stateGraph->edgeCount; i++) {
        StateEdge* edge = &self->stateGraph->edges[i];
        if (GetGraphStateKey(self->stateGraph, edge->from) == CARMELITA_KEY_TURN
            && GetGraphStateKey(self->stateGraph, edge->to) == CARMELITA_KEY_LEAP) {
            break;
        }
    }
    if (i < self->stateGraph->edgeCount) {
        self->leapLeadTime = self->stateGraph->edges[i].anim->length;
    }
}

void StartCarmelita(Carmelita* self)
{
    Vec4 footPos;

    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_carmelitaStartLinks), g_carmelitaStartLinks);
    self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, ANIMATION_PLAYER_FOLLOW_CURVES);
    self->shotPool = (ObjectPool*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_OBJECT_POOL, self);
    ConvertPositionToWorld(self->footPoint, &footPos);
    self->heightOffset = self->worldPos.z - footPos.z;
    if (self->perchZoneId != OBJECT_ID_NONE) {
        PutCarmelitaInPerchZone(self, self->perchZoneId);
    }
    self->bodyUntouchable = 1;
    self->playerSpot = (TransformObject*)CreateObject(CLASS_TRANSFORM_OBJECT, g_currentWorld, NULL, CARMELITA_PLAYER_SPOT_ID,
                                                      SCRIPT_ENTRY_NONE);
}

// Sets the heading she turns to: toward a point in the world.
static inline void TurnCarmelitaToward(Carmelita* self, const Vec4& point)
{
    Vec4 toPoint;
    Vu0::Q(toPoint) = Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos));
    self->heading = ArctangentOfRatio(toPoint.y, toPoint.x);
}

// Puts her on a zone's perch at once.
void PutCarmelitaInPerchZone(Carmelita* self, s32 zoneId)
{
    self->perchZoneId = zoneId;
    CarmelitaPerchZone* zone = (CarmelitaPerchZone*)FindNearestObjectById(self->world, zoneId, self);
    if (zone) {
        SetCarmelitaPerchZone(self, zone);
        PlaceCarmelitaOnPerch(self);
        if (zone->attackPattern) {
            SetCarmelitaMode(self, CARMELITA_MODE_ATTACK);
        } else {
            SetCarmelitaMode(self, CARMELITA_MODE_IDLE);
        }
    }
}

void StepCarmelita(Carmelita* self, f32 dt)
{
    Mat3 facing;

    StepCollider(self, dt);
    if (self->turningDisabled != 0) {
        return;
    }
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &facing);
    TurnColliderTowardRotation(self, dt, &facing, &self->turnRamp);
}

// Runs the current Carmelita's modes; on a perch she faces Sly.
void UpdateCarmelita(Carmelita* self, f32 dt)
{
    UpdateCollider(self, dt);
    PlaceCarmelitaBark(self);
    if (self != g_currentCarmelita) {
        return;
    }
    s32 mode;
    while ((mode = ChooseCarmelitaMode(self)) != self->mode) {
        SetCarmelitaMode(self, mode);
    }
    switch (mode) {
    case CARMELITA_MODE_TURN:
    case CARMELITA_MODE_LEAP:
    case CARMELITA_MODE_FIRE:
        break;
    case CARMELITA_MODE_ATTACK:
    case CARMELITA_MODE_IDLE: {
        Collider* player = GetActiveControllable();
        if (player) {
            TurnCarmelitaToward(self, player->worldPos);
        }
        break;
    }
    }
}

// Returns the mode she takes up on a zone's perch: attacking when the zone has an attack pattern.
static inline s32 GetPerchMode(CarmelitaPerchZone* zone)
{
    if (zone->attackPattern) {
        return CARMELITA_MODE_ATTACK;
    }
    return CARMELITA_MODE_IDLE;
}

// Chooses her next mode. On a perch she sets off for that of the zone Sly entered last, or fires when a
// shot is ready.
s32 ChooseCarmelitaMode(Carmelita* self)
{
    s32 mode = self->mode;
    switch (mode) {
    case CARMELITA_MODE_ATTACK:
    case CARMELITA_MODE_IDLE: {
        CarmelitaPerchZone* newest = (CarmelitaPerchZone*)self->activeZones.tail;
        if (newest != self->perchZone) {
            if (!newest) {
                mode = CARMELITA_MODE_IDLE;
            } else if (self->perchZone && newest->perch == self->perchZone->perch) {
                mode = GetPerchMode(newest);
            } else {
                Vec4 perchPos;
                ConvertPositionToWorld(newest->perch, &perchPos);
                if (Vu0::DistanceXY(perchPos, self->worldPos) < CARMELITA_SAME_PERCH_DISTANCE) {
                    mode = GetPerchMode(newest);
                } else {
                    mode = CARMELITA_MODE_TURN;
                }
            }
            SetCarmelitaPerchZone(self, newest);
        }
        // She holds her fire while Sly is hurt.
        Controllable* player = GetActiveControllable();
        if (player && player == g_player) {
            if (player->descriptor()->getHitPhase(player) == HIT_PHASE_NONE) {
                if (mode == CARMELITA_MODE_IDLE && self->perchZone && self->perchZone->attackPattern) {
                    mode = CARMELITA_MODE_ATTACK;
                }
            } else if (mode == CARMELITA_MODE_ATTACK) {
                mode = CARMELITA_MODE_IDLE;
            }
        }
        if (player && mode == CARMELITA_MODE_ATTACK && self->nextShotTime < g_gameClock.time && self->shotPool
            && EnsureObjectPoolChoice(self->shotPool)) {
            // Only whether there is a target counts here: SetCarmelitaMode chooses the one she fires at
            TransformObject* target = ChooseAttackPatternTarget(self->perchZone->attackPattern);
            if (target) {
                self->shotTarget = target;
                mode = CARMELITA_MODE_FIRE;
            }
        }
        break;
    }
    case CARMELITA_MODE_LEAP:
        if (self->arrivalTime <= g_gameClock.time) {
            mode = GetPerchMode(self->perchZone);
        }
        break;
    case CARMELITA_MODE_TURN:
        if (self->leapStartTime <= g_gameClock.time) {
            mode = CARMELITA_MODE_LEAP;
        }
        break;
    case CARMELITA_MODE_FIRE:
    default:
        break;
    }
    return mode;
}

// Sets the zone whose perch she is on or on her way to, null for none; its attack pattern then picks her shots. The
// music rises while she has a pattern.
void SetCarmelitaPerchZone(Carmelita* self, CarmelitaPerchZone* zone)
{
    if (zone == self->perchZone) {
        return;
    }
    CarmelitaAttackPattern* pattern = zone ? zone->attackPattern : NULL;
    if (pattern != self->lastAttackPattern) {
        self->lastAttackPattern = pattern;
        self->shotsBeforePlayer = CARMELITA_MAX_SHOTS_BEFORE_PLAYER;
    }
    self->perchZone = zone;
    if (pattern) {
        self->shotPool->entryIndex = zone->attackPattern->shotKind;
        ChoosePoolObject(self->shotPool);
        if (!self->soundLevel) {
            self->soundLevel = PushSoundLevel(SOUND_LEVEL_MAX);
        }
    } else if (self->soundLevel) {
        ReleaseSoundLevelGradually(self->soundLevel);
        self->soundLevel = NULL;
    }
}

// Fires her pool's chosen shot when her clip reaches its marker, at the speed that takes it to its target
// in the pattern's flight time.
void FireCarmelitaShot(Carmelita* self)
{
    Vec4 targetPos;
    Vec4 launchPos;
    Mat3 launchRot;
    GetObjectWorldPosition(self->shotTarget, &targetPos);
    ObjectPool* pool = self->shotPool;
    SteeredShot* shot = (SteeredShot*)pool->chosenObject;
    ObjectPoolLaunch* launch = &pool->launch;
    ObjectPoolTarget* poolTarget = &pool->target;
    if (!shot) {
        return;
    }
    GetObjectPoolLaunchTransform(launch, &launchPos, &launchRot, NULL);
    CarmelitaAttackPattern* pattern = self->perchZone->attackPattern;
    if (IsObjectOfKind(shot, CLASS_STRAIGHT_SHOT)) {
        Vec4 dir;
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(launchPos));
        f32 distance = NormalizeVector(dir, g_unitXVector);
        f32 endRatio = pattern->endSpeedRatio;
        f32 changeFraction = pattern->speedChangeFraction;
        if (endRatio == 1.0f) {
            f32 speed = distance / pattern->flightTime;
            shot->maxAcceleration = 0.0f;
            shot->glideSpeed = speed;
            shot->initialSpeed = speed;
        } else {
            // With the first speed s, the end ratio e and the change fraction f, a flight of time T
            // covers s T (f (1 + e) / 2 + e (1 - f)).
            // Bug: with an end ratio below 1 maxAcceleration comes out negative, which turns the
            // acceleration around: the shot speeds up instead of slowing down (StepStraightShot).
            f32 speed = (2.0f * distance) / ((changeFraction - endRatio * changeFraction
                                              + (2.0f * endRatio)) * pattern->flightTime);
            shot->initialSpeed = speed;
            shot->glideSpeed = speed * endRatio;
            shot->maxAcceleration = (shot->glideSpeed - speed) / (changeFraction * pattern->flightTime);
        }
        Vu0::Q(launch->velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::LoadScalar(shot->initialSpeed));
    } else if (IsObjectOfKind(shot, CLASS_HOMING_SHOT)) {
        Vu0::Q(launch->velocity) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::LoadScalar(pattern->riseSpeed));
        Vu0::Q(shot->goalVelocity) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-pattern->dropSpeed));
        shot->flightTime = pattern->flightTime;
    } else {
        // An arc under the world's gravity, sped up or slowed down to last the flight time.
        Vec4 velocity;
        if (ComputeLaunchVelocityForPitch(pattern->launchAngle, &launchPos, &targetPos, &velocity, NULL) == 0) {
            return;
        }
        f32 groundDistance = Vu0::DistanceXY(launchPos, targetPos);
        f32 groundSpeed = Vu0::ToFpuFloat(Vu0::LengthXY(Vu0::Q(velocity)));
        f32 timeScale = groundDistance / groundSpeed / pattern->flightTime;
        Vu0::Q(shot->gravity) = Vu0::MulX(Vu0::Q(self->world->gravity), Vu0::Scalar(timeScale * timeScale));
        Vu0::Q(launch->velocity) = Vu0::MulX(Vu0::Q(velocity), Vu0::Scalar(timeScale));
    }
    launch->lifetime = pattern->flightTime * g_carmelitaShotLifetimeScale[0];
    poolTarget->point = targetPos;
    if (LaunchChosenPoolObject(self->shotPool, 0) != 0) {
        self->nextShotTime = g_gameClock.time + self->perchZone->attackPattern->shotInterval;
    }
}

// Computes where she is in the world when she stands on her zone's perch.
static inline void GetPerchStandingPlace(Carmelita* self, Vec4* out)
{
    ConvertPositionToWorld(self->perchZone->perch, out);
    out->z += self->heightOffset;
}

// Puts her on her zone's perch, standing still.
void PlaceCarmelitaOnPerch(Carmelita* self)
{
    Vec4 perchPos;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    StopObject(self);
    GetPerchStandingPlace(self, &perchPos);
    self->descriptor()->setPosition(self, &perchPos);
}

// Throws her in an arc to her zone's perch.
void LeapCarmelitaToPerch(Carmelita* self)
{
    Vec4 perchPos;
    Vec4 velocity;
    Vec4 toPerch;
    GetPerchStandingPlace(self, &perchPos);
    ComputeLaunchVelocityForPitch(CARMELITA_LEAP_PITCH, &self->worldPos, &perchPos, &velocity, self);
    SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
    self->descriptor()->setVelocity(self, &velocity);
    Vu0::Q(toPerch) = Vu0::Sub(Vu0::Q(perchPos), Vu0::Q(self->worldPos));
    f32 groundDistance = Vu0::ToFpuFloat(Vu0::LengthXY(Vu0::Q(toPerch)));
    f32 groundSpeed = Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(velocity)));
    self->arrivalTime = g_gameClock.time + groundDistance / groundSpeed;
    self->leapStartTime = self->arrivalTime - self->leapLeadTime;
}

// Now and then calls after Sly with one of her chase lines.
void StartCarmelitaBark(Carmelita* self)
{
    if (self->barksEnabled == 0 || HasStreamVoice()) {
        return;
    }
    if (RandomIntInRange(0, 100) >= CARMELITA_BARK_CHANCE) {
        return;
    }
#ifdef VERSION_EU
    StartStreamVoice(GetWorldVoiceKey(g_carmelitaBarkKeys[RandomIntInRange(0, CARMELITA_BARK_COUNT - 1)]));
#else
    StartStreamVoice(&g_carmelitaBarkKeys[RandomIntInRange(0, CARMELITA_BARK_COUNT - 1)]);
#endif
    self->barkPending = 1;
}

// Once her line has loaded, plays it from where she is.
void PlaceCarmelitaBark(Carmelita* self)
{
    if (self->barkPending != 0 && !CheckStreamVoicePending()) {
        self->barkPending = 0;
        PlaceStreamVoiceAtObject(self, NULL, self->barkFarRange, self->barkNearRange);
    }
}

void HandleCarmelitaNotification(Carmelita* self, s32 kind, ObjectNotice* notice)
{
    HandlePlacedObjectNotification(self, kind, notice);
    if (kind != OBJECT_NOTIFY_ANIMATION_MARKER) {
        return;
    }
    switch (notice->code) {
    case CARMELITA_MARKER_LEAP:
        LeapCarmelitaToPerch(self);
        break;
    case CARMELITA_MARKER_FIRE:
        FireCarmelitaShot(self);
        break;
    case CARMELITA_MARKER_ATTACK:
        SetCarmelitaMode(self, CARMELITA_MODE_ATTACK);
        break;
    case CARMELITA_MARKER_BARK:
        StartCarmelitaBark(self);
        break;
    }
}

// Returns the key of the clip that fires a kind of shot.
static inline s32 GetFireKey(s32 shotKind)
{
    switch (shotKind) {
    case CARMELITA_SHOT_STRAIGHT:
        return CARMELITA_KEY_FIRE_STRAIGHT;
    case CARMELITA_SHOT_LOBBED:
        return CARMELITA_KEY_FIRE_LOBBED;
    default:
        return CARMELITA_KEY_FIRE_STRAIGHT;
    }
}

void SetCarmelitaMode(Carmelita* self, s32 mode)
{
    s32 key;
    if (self->mode == mode) {
        return;
    }
    if (self->mode == CARMELITA_MODE_LEAP) {
        PlaceCarmelitaOnPerch(self);
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    switch (mode) {
    // The times are set when the clip's marker launches her (LeapCarmelitaToPerch).
    case CARMELITA_MODE_TURN: {
        Vec4 perchPos;
        key = CARMELITA_KEY_TURN;
        ConvertPositionToWorld(self->perchZone->perch, &perchPos);
        TurnCarmelitaToward(self, perchPos);
        self->arrivalTime = TIME_NEVER;
        self->leapStartTime = TIME_NEVER;
        break;
    }
    // Every few shots she fires at where Sly stands instead of one of the pattern's targets.
    case CARMELITA_MODE_FIRE: {
        Vec4 targetPos;
        GetActiveControllable();    // the result is not used
        CarmelitaAttackPattern* pattern = self->perchZone->attackPattern;
        if (self->shotsBeforePlayer <= 0) {
            self->shotTarget = self->playerSpot;
            self->playerSpot->pos = g_player->worldPos;
            self->playerSpot->rot = g_identityMatrix;
            self->shotsBeforePlayer = RandomIntInRange(1, CARMELITA_MAX_SHOTS_BEFORE_PLAYER);
        } else {
            self->shotTarget = ChooseAttackPatternTarget(pattern);
            self->shotsBeforePlayer--;
        }
        key = GetFireKey(pattern->shotKind);
        GetObjectWorldPosition(self->shotTarget, &targetPos);
        TurnCarmelitaToward(self, targetPos);
        break;
    }
    case CARMELITA_MODE_LEAP:
        self->nextShotTime = g_gameClock.time + CARMELITA_LEAP_FIRE_DELAY;
        key = CARMELITA_KEY_LEAP;
        break;
    case CARMELITA_MODE_ATTACK:
        switch (self->perchZone->attackPattern->shotKind) {
        case CARMELITA_SHOT_STRAIGHT:
            key = RandomFloatInRange(0.0f, 1.0f) < 0.5f ? CARMELITA_KEY_ATTACK : CARMELITA_KEY_ATTACK_STRAIGHT;
            break;
        case CARMELITA_SHOT_LOBBED:
            key = CARMELITA_KEY_ATTACK_LOBBED;
            break;
        default:
            key = CARMELITA_KEY_ATTACK;
            break;
        }
        break;
    case CARMELITA_MODE_IDLE:
        key = CARMELITA_KEY_IDLE;
        break;
    }
    SetStateWalkerTarget(self->stateWalker, key);
}

// Makes this the Carmelita that chases Sly.
void SetCurrentCarmelita(Carmelita* self)
{
    g_currentCarmelita = self;
}

void ClearCurrentCarmelita(Carmelita* self)
{
    g_currentCarmelita = NULL;
}

void InitCarmelitaAttackPattern(CarmelitaAttackPattern* self)
{
    InitPlacedObject(self);
    self->shotInterval = 2.25f;
    self->flightTime = 2.0f;
    self->speedChangeFraction = 0.8f;
    self->endSpeedRatio = 4.0f;
    self->launchAngle = 0.5f;
    self->riseSpeed = 1000.0f;
    self->dropSpeed = 2000.0f;
}

// Loads the pattern and gathers its targets, the transform objects under it.
void LoadCarmelitaAttackPattern(CarmelitaAttackPattern* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    self->targetCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS,
                                             CLASS_TRANSFORM_OBJECT, self, ARRAY_COUNT(self->targets), self->targets);
    if (self->targetCount > ARRAY_COUNT(self->targets)) {
        self->targetCount = ARRAY_COUNT(self->targets);
    }
}

void StartCarmelitaAttackPattern(CarmelitaAttackPattern* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}

// Picks one of the pattern's targets by its pick mode, or null when it has none.
TransformObject* ChooseAttackPatternTarget(CarmelitaAttackPattern* self)
{
    if (self->targetCount <= 0) {
        return NULL;
    }
    switch (self->pickMode) {
    case ATTACK_PATTERN_PICK_RANDOM:
        return self->targets[RandomIntInRange(0, self->targetCount - 1)];
    case ATTACK_PATTERN_PICK_NEAREST: {
        f32 nearest = F32_MAX;
        TransformObject* found = NULL;
        Collider* player = GetActiveControllable();
        for (s32 i = 0; i < self->targetCount; i++) {
            TransformObject* target = self->targets[i];
            Vec4 targetPos;
            GetObjectWorldPosition(target, &targetPos);
            f32 distanceSquared = Vu0::DistanceSquared(targetPos, player->worldPos);
            if (distanceSquared < nearest) {
                nearest = distanceSquared;
                found = target;
            }
        }
        return found;
    }
    }
    return NULL;
}

void InitCarmelitaPerchZone(CarmelitaPerchZone* self)
{
    InitTriggerVolume(self);
    self->trigger.duration = 0;
    self->perchId = OBJECT_ID_NONE;
    self->attackPatternId = OBJECT_ID_NONE;
}

// Finds the zone's perch and attack pattern.
void PostLoadCarmelitaPerchZone(CarmelitaPerchZone* self)
{
    PostLoadPlacedObject(self);
    if (self->perchId != OBJECT_ID_NONE) {
        self->perch = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->perchId, self);
    } else {
        self->perch = FindFirstObjectOfClass(self->world, OBJECT_SEARCH_CHILDREN, CLASS_POINT_OBJECT, self);
    }
    self->attackPattern = (CarmelitaAttackPattern*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST,
                                                                       self->attackPatternId, self);
}

// Keeps Carmelita's list of the zones Sly is in.
void HandleCarmelitaPerchZoneNotification(CarmelitaPerchZone* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    switch (kind) {
    case OBJECT_NOTIFY_DETACHED:
        if (g_currentCarmelita && IsInList(&g_currentCarmelita->activeZones, self)) {
            RemoveFromList(&g_currentCarmelita->activeZones, self);
        }
        break;
    case OBJECT_NOTIFY_TRIGGER_ON:
        if (g_currentCarmelita) {
            AppendToList(&g_currentCarmelita->activeZones, self);
        }
        break;
    case OBJECT_NOTIFY_TRIGGER_OFF:
        if (g_currentCarmelita) {
            RemoveFromList(&g_currentCarmelita->activeZones, self);
        }
        break;
    }
}
