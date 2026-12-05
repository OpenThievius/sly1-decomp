// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the Binocucom screen's fields are later (state at 0x570, arrowWanted at 0x5BC, lastMarkerTime at 0x5DC,
// count at 0x5E0, the markers at 0x5E4); the code is US's.

void UpdateBinocucomMarkersOfKind(PalBinocucomScreen* self, s32 kind, MarkerPositionReader readPosition, MarkerPointsReader readPoints, s32 limit, BaseObject* markerObject, f32 range)
{
    MarkerCandidate candidates[MAX_MARKER_CANDIDATES];
    void* objects[MAX_MARKER_CANDIDATES];
    Vec4 offset;
    s32 wanted;
    s32 i;
    // Each object's place and its distance from the camera (less its radius), sorted nearest
    // first; found clue bottles, or detached objects, sort last.
    s32 count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, kind, 0, MAX_MARKER_CANDIDATES, objects);
    MarkerCandidate* candidate;
    for (i = 0; i < count; i++) {
        candidate = &candidates[i];
        candidate->target = objects[i];
        readPosition(candidate->target, &candidate->position, &candidate->radius);
        candidate->distance = Vu0::Distance(candidate->position, *(MarkerPosition*)g_camera->position) - candidate->radius;
    }
    HeapSortRecords(candidates, count, sizeof(MarkerCandidate), (SortCompareFn)(kind == CLASS_CLUE_BOTTLE ? CompareClueBottleCandidates : CompareMarkerCandidates));
    // A new marker may start only g_binocucomMarkerInterval (a quarter second) after the last.
    s32 mayStart = 1;
    FillMemory(self->arrowWanted, 0, sizeof(self->arrowWanted));
    if (!(g_binocucomMarkerInterval < g_gameClock.time - self->lastMarkerTime)) {
        mayStart = 0;
    }
    for (i = 0; i < count; i++) {
        candidate = &candidates[i];
        // Wanted: in state 1, among the nearest `limit`, within range and still to be dealt with.
        if (kind == CLASS_CLUE_BOTTLE) {
            GetClueBottleFound((ClueBottle*)candidate->target, &wanted);
            wanted = wanted == 0 && self->state == BINOCUCOM_STATE_LOOK && i < limit && candidate->distance < range;
        } else {
            wanted = self->state == BINOCUCOM_STATE_LOOK && IsObjectAttached((BaseObject*)candidate->target) && i < limit && candidate->distance < range;
        }
        // In view when its sphere is inside the camera's side planes.
        Camera* camera = g_camera;
        u128 ones = Vu0::Ones();
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(candidate->position), Vu0::Q(camera->position));
        u32 outside = Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), Vu0::Q(offset), ones, Vu0::ScalarAt(candidate->radius)) ^ 0xF0;
        s32 inView = outside == 0;
        // A wanted object off screen lights the arrow of the side it lies on: its heading and
        // elevation from the camera's, against the view's half width (0.45 of the zoom, times the
        // aspect) and half height.
        if (wanted && !inView) {
            f32 heading = ArctangentOfRatio(offset.y, offset.x);
            u128 flat = Vu0::Q(offset);
            f32 worldElevation = ArctangentOfRatio(offset.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(flat, flat))));
            heading = WrapAngle(heading - g_camera->targetController.yaw);
            f32 elevation = WrapAngle(worldElevation - g_camera->targetController.pitch);
            if (g_camera->zoom * (g_camera->aspectScale * 0.45f) < heading) {
                self->arrowWanted[ARROW_LEFT] = 1;
            } else if (heading < g_camera->zoom * (g_camera->aspectScale * -0.45f)) {
                self->arrowWanted[ARROW_RIGHT] = 1;
            } else if (g_camera->zoom * 0.45f < elevation) {
                self->arrowWanted[ARROW_UP] = 1;
            } else if (elevation < g_camera->zoom * -0.45f) {
                self->arrowWanted[ARROW_DOWN] = 1;
            }
        }
        // The object's marker, if it has one.
        void* effect = 0;
        s32 slot;
        for (slot = 0; slot < self->markerCount; slot++) {
            if (self->markers[slot].target == candidate->target) {
                effect = self->markers[slot].effect;
                break;
            }
        }
        if (effect != 0) {
            // One no longer wanted fades out and leaves the list.
            if (!wanted) {
                SetEffectPhase((Effect*)effect, EFFECT_PHASE_FADE_OUT);
                CopyMemory(&self->markers[slot], &self->markers[slot + 1], (self->markerCount - slot - 1) * sizeof(BinocucomMarker));
                self->markerCount--;
            }
        } else if (wanted && mayStart && inView) {
            // A wanted object in view gets a marker, fading in.
            Effect* marker = CreateEffect(MARKER_EFFECT_KIND, 0);
            if (marker != 0) {
                mayStart = 0;
                marker->vt->init(marker, &candidate->position, 1.0f, 0);
                marker->object = markerObject;
                marker->points = readPoints;
                marker->source = candidate->target;
                SetEffectPhase(marker, EFFECT_PHASE_FADE_IN);
                self->lastMarkerTime = g_gameClock.time;
                self->markers[self->markerCount].target = candidate->target;
                self->markers[self->markerCount].effect = marker;
                self->markerCount++;
            }
        }
    }
}
