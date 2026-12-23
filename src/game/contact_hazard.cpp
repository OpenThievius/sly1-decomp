// SPDX-License-Identifier: CC0-1.0
// The hazards (contact_hazard.h): the contact hazard, which hurts the player when he touches it, the hazard zone, which
// does when he is in it, and the points he is put back at.
#include "common.h"
#include "object_motion.h"
#include "camera.h"
#include "class_id.h"
#include "contact_hazard.h"
#include "hit_kind.h"
#include "list_iter.h"
#include "list_walk.h"
#include "mesh_collision.h"
#include "object_event.h"
#include "object_finder.h"
#include "player_state.h"
#include "rat.h"
#include "player.h"
#include "target_hit.h"
#include "vu0.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/object_finder.h"
#include "functions/explosive_hat.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_set.h"
#include "functions/contact_hazard.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/player.h"
#include "functions/face_tree.h"
#include "functions/controllable.h"
#include "functions/player_leap.h"

// Notes a contact with a rat, unless the rat is caught already or there is no room.
static inline void AddRatContact(ContactHazard* self, Rat* rat, Vec4* point, Vec4* normal)
{
    if (self->ratContactCount < ARRAY_COUNT(self->ratContacts) && rat->state != RAT_STATE_CAUGHT) {
        RatContact* contact = &self->ratContacts[self->ratContactCount++];
        contact->rat = rat;
        contact->point = *point;
        contact->normal = *normal;
    }
}

void InitContactHazard(ContactHazard* self)
{
    InitCollider(self);
    InitHazardReturnPoints(&self->returnPoints, self);
    self->partMode = PART_MODE_COPY;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LEDGE_CLASS_MASK) | COLLIDER_FLAG_LEDGE_CLASS_NO_HANG;
}

void StartContactHazard(ContactHazard* self)
{
    StartPlacedObject(self);
    FillHazardReturnPoints(&self->returnPoints);
}

// Updates the hazard and sends the rats that touch it an object event, which catches them. Sly's touch is dealt
// with by his own update, which asks for the hit (PrepareContactHazardHit).
void UpdateContactHazard(ContactHazard* self, f32 dt)
{
    ObjectEvent event;
    Rat* rat;
    UpdateCollider(self, dt);
    self->ratContactCount = 0;
    Collider* body = self->body();
    for (ContactRow* row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 side = (body != contact->end[0].body);
            Collider* ownPart = contact->end[side].part;
            if (IsObjectDescendantOf(ownPart, self)) {
                ContactEnd* other = &contact->end[1 - side];
                Collider* otherPart = other->part;
                if (IsObjectOfKind(otherPart, CLASS_RAT)) {
                    rat = (Rat*)otherPart;
                    AddRatContact(self, rat, &other->point, &contact->normal);
                }
            }
        }
    }
    FillMemory(&event, 0, sizeof(event));
    for (s32 i = 0; i < self->ratContactCount; i++) {
        rat = self->ratContacts[i].rat;
        event.source = self;
        event.target = rat;
        event.pos = rat->worldPos;
        event.velocity = rat->velocity;
        DeliverObjectEvent(&event, 0, NULL);
    }
}

void CopyContactHazard(ContactHazard* self, ContactHazard* source)
{
    CopyCollider(self, source);
    self->returnPoints.owner = self;
}

void DrawContactHazardTree(ContactHazard* self, Camera* camera, FadedTransform* transform)
{
    DrawPlacedObjectTree(self, camera, transform);
}

int PrepareContactHazardHit(ContactHazard* self, void* source, HitRequest* offer)
{
    PrepareHazardHit(&self->returnPoints, source, offer);
    return 1;
}

HazardReturnPoints* GetHazardReturnPoints(ContactHazard* self)
{
    return &self->returnPoints;
}

void ClearHazardReturnPoints(ContactHazard* self)
{
    self->returnPoints.pointCount = 0;
}

void InitHazardZone(HazardZone* self)
{
    InitContactHazard(self);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Hits the player when he is in the zone and the hit can hurt him. A pit waits until he is wholly inside and no
// longer rising; any other zone takes him as soon as they touch.
void UpdateHazardZone(HazardZone* self, f32 dt)
{
    UpdateCollider(self, dt);
    Controllable* player = GetActiveControllable();
    if (!player) {
        return;
    }
    if (self->partMode != PART_MODE_COPY && self->partMode != PART_MODE_MOVE) {
        return;
    }
    if (player->descriptor()->isImmuneToHit(player, self->returnPoints.hitKind)) {
        return;
    }
    s32 apart = 1;
    f32 radius = self->sphereRadius;
    f32 reach = radius + player->sphereRadius;
    Vec4* playerPos = &player->worldPos;
    u128 ownPos = Vu0::Q(self->worldPos);
    u128 gap = Vu0::Sub(ownPos, Vu0::Q(player->worldPos));
    if (!(reach * reach < Vu0::ToFpuFloat(Vu0::Dot(gap, gap)))) {
        apart = 0;
    }
    if (apart != 0) {
        return;
    }
    BodyContact* contacts = NULL;
    if (self->returnPoints.hitKind == HIT_KIND_PIT) {
        if (player->velocity.z > 0.0f) {
            return;
        }
        if (FindFaceTreeNodeForPoint(playerPos, self->tree.nodes) == 0) {
            return;
        }
        // Wholly inside: his sphere, or every edge of his mesh, is clear of the zone's faces.
        if ((player->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            MeshHitEntry surfaceHit;
            if (CollectSphereMeshHits(playerPos, player->sphereRadius, self->tree.cutNodeCapacity, self->tree.nodes, NULL,
                                      &self->meshCopy, 1, &surfaceHit) > 0) {
                return;
            }
        } else {
            ColliderSpan span;
            for (s32 i = 0; i < player->meshCopy.edgeCount; i++) {
                MeshEdge* edge = &player->meshCopy.edges[i];
                Vec4* verts = player->meshCopy.verts;
                if (CollectFaceTreeSpans(self->tree.nodes, &verts[edge->v[0]], &verts[edge->v[1]], NULL, 1, &span) == 0
                    || span.entryFace || span.exitFace) {
                    return;
                }
            }
        }
    } else {
        sptr inside;
        if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            u128 fromCenter = Vu0::Sub(Vu0::Q(player->worldPos), ownPos);
            inside = Vu0::ToFloat(Vu0::Length(fromCenter)) < radius;
        } else {
            inside = (sptr)FindFaceTreeNodeForPoint(playerPos, self->tree.nodes);
        }
        if (!inside) {
            if ((player->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                    AddSphereSphereContact(player, self, &contacts);
                } else {
                    AddSphereMeshContacts(player, player->sphereRadius, playerPos, self, self->tree.cutNodeCapacity,
                                          self->tree.nodes, NULL, &contacts);
                }
            } else if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                AddSphereMeshContacts(self, self->sphereRadius, &self->worldPos, player, player->tree.cutNodeCapacity,
                                      player->tree.nodes, NULL, &contacts);
            } else if (self->tree.nodes) {
                AddMeshMeshContacts(player, self, self->tree.cutNodeCapacity, self->tree.nodes, self->tree.nodes, &contacts);
            }
            if (!contacts) {
                return;
            }
        }
    }
    HitRequest hit;
    InitHitRequest(&hit, self->returnPoints.hitKind, self);
    PrepareHazardHit(&self->returnPoints, contacts, &hit);
    player->descriptor()->applyHit(player, &hit);
    FreePooledContactChain(self->world, contacts);
}

void InitHazardReturnPoints(HazardReturnPoints* self, Collider* owner)
{
    self->owner = owner;
    self->hitKind = HIT_KIND_KNOCKBACK;
    self->unusedProperty = 150.0f;
}

// Finds the return points when the hazard starts.
void FillHazardReturnPoints(HazardReturnPoints* self)
{
    ListFrame walk;
    BaseObject* object;

    BeginListWalk(&walk, &self->owner->children);
    while ((object = NextInList<BaseObject>(&walk))) {
        s32 classId = object->desc->head.id;
        if ((classId == CLASS_POINT_OBJECT || classId == CLASS_PATH_CURVE_OBJECT)
            && self->pointCount < ARRAY_COUNT(self->points)) {
            self->points[self->pointCount++] = object;
        }
    }
    for (s32 i = 0; i < self->idCount; i++) {
        object = FindFirstObjectById(self->owner->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->ids[i],
                                     self->owner);
        if (object) {
            AddHazardReturnPoint(self, object);
        }
    }
    EndListWalk(&walk);
}

// Puts Sly back once he has been hurt (HitRequest::onPlayerHit).
void ReturnPlayerFromHazard(HazardReturnPoints* self, Player* player)
{
    TargetHit target;
    f32 distance;
    ChooseBestTargetCandidate(player, self->pointCount, self->points, &target, &distance);
    if (self->dropsPlayer != 0) {
        Vec4 landing;
        Mat3 rotation;
        ComputeTargetArc(player, &target, 0.0f, NULL, &landing, NULL);
        player->descriptor()->setPosition(player, &landing);
        StopObject(player);
        BuildAxisAngleMatrix(&g_unitZVector, player->heading, &rotation);
        player->descriptor()->setRotation(player, &rotation);
        SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    } else {
        TossPlayerAtTarget(player, &target, distance);
    }
}

// Fills in the hit the hazard deals to the player.
void PrepareHazardHit(HazardReturnPoints* self, void* source, HitRequest* out)
{
    GetActiveControllable(); // the result is not used
    out->kind = self->hitKind;
    out->context = self;
    out->onPlayerHit = (void (*)(void*, Player*))ReturnPlayerFromHazard;
    TriggerScriptEvent(self->owner, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

void AddHazardReturnPointId(HazardReturnPoints* self, s32 id)
{
    if (self->idCount < ARRAY_COUNT(self->ids)) {
        self->ids[self->idCount++] = id;
    }
}

// Adds a return point, if there is room and it is something Sly can be put back on.
void AddHazardReturnPoint(HazardReturnPoints* self, BaseObject* object)
{
    if (self->pointCount < ARRAY_COUNT(self->points)
        && (IsObjectOfKind(object, CLASS_POINT_OBJECT) || IsObjectOfKind(object, CLASS_PATH_CURVE_OBJECT)
            || IsObjectOfKind(object, CLASS_HOOK_SPOT) || IsObjectOfKind(object, CLASS_CLIMBABLE)
            || IsObjectOfKind(object, CLASS_RAIL) || IsObjectOfKind(object, CLASS_SPIRE_POINT))) {
        self->points[self->pointCount++] = object;
    }
}

void RemoveHazardReturnPoint(HazardReturnPoints* self, BaseObject* object)
{
    s32 i;
    for (i = 0; i < self->pointCount; i++) {
        if (self->points[i] == object) {
            break;
        }
    }
    if (i < self->pointCount) {
        BaseObject** slot = &self->points[i];
        CopyMemory(slot, slot + 1, (self->pointCount - i - 1) * sizeof(BaseObject*));
        self->pointCount--;
    }
}
