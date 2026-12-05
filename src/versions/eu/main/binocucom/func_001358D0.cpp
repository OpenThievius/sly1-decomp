// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the Binocucom screen's fields are later (state at 0x570, arrowWanted at 0x5BC, lastMarkerTime at 0x5DC,
// count at 0x5E0, the markers at 0x5E4); the code is US's.

void UpdateBinocucomMarkersOfKind(PalBinocucomScreen* self, s32 kind, void* readPosition, void* effectParams, s32 limit, s32 effectObject, f32 range)
{
    MarkerCandidate entries[0x80];
    void* objs[0x80];
    Vec4 d;
    s32 want;
    s32 i = 0;
    // Each object's place and its distance from the camera (less its radius); found clue bottles,
    // or detached objects, sort last.
    s32 n = GatherObjectsById(g_currentWorld, 0x105, kind, 0, 0x80, objs);
    MarkerCandidate* e;
    for (; i < n; i++) {
        e = &entries[i];
        e->target = objs[i];
        ((void (*)(void*, MarkerPosition*, f32*))readPosition)(e->target, &e->position, &e->radius);
        e->distance = Vu0::Distance(e->position, *(MarkerPosition*)g_camera->position) - e->radius;
    }
    HeapSortRecords(entries, n, 0x20, (s32 (*)(void*, void*))(kind == 0x2E ? CompareClueBottleCandidates : CompareMarkerCandidates));
    // A new marker may start only a quarter second after the last.
    s32 mayStart = 1;
    FillMemory(self->arrowWanted, 0, 0x10);
    if (!(g_binocucomMarkerInterval < g_gameClock.time - *(f32*)&self->lastMarkerTime)) {
        mayStart = 0;
    }
    for (i = 0; i < n;) {
        e = &entries[i];
        // Wanted: in state 1, among the nearest limit, within range and (a clue bottle) not found
        // yet. One off screen lights the arrow toward it.
        if (kind == 0x2E) {
            GetClueBottleFound((ClueBottle*)e->target, &want);
            want = want == 0 && self->state == BINOCUCOM_STATE_LOOK && i < limit && e->distance < range;
        } else {
            want = self->state == BINOCUCOM_STATE_LOOK && IsObjectAttached((BaseObject*)e->target) && i < limit && e->distance < range;
        }
        Camera* cam = g_camera;
        u128 ones = Vu0::Ones();
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(e->position), Vu0::Q(cam->position));
        u32 signs = Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), Vu0::Q(d), ones, Vu0::ScalarAt(e->radius)) ^ 0xF0;
        s32 visible = signs == 0;
        if (want && !visible) {
            f32 yaw = ArctangentOfRatio(d.y, d.x);
            u128 v = Vu0::Q(d);
            f32 rise = ArctangentOfRatio(d.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(v, v))));
            yaw = WrapAngle(yaw - g_camera->targetController.yaw);
            f32 pitch = WrapAngle(rise - g_camera->targetController.pitch);
            if (g_camera->zoom * (g_camera->aspectScale * 0.45f) < yaw) {
                self->arrowWanted[0] = 1;
            } else if (yaw < g_camera->zoom * (g_camera->aspectScale * -0.45f)) {
                self->arrowWanted[1] = 1;
            } else if (g_camera->zoom * 0.45f < pitch) {
                self->arrowWanted[2] = 1;
            } else if (pitch < g_camera->zoom * -0.45f) {
                self->arrowWanted[3] = 1;
            }
        }
        // A wanted object in view gets a marker effect; one no longer wanted ends its marker.
        s32 next = i + 1;
        void* effect = 0;
        s32 j;
        for (j = 0; j < self->markerCount; j++) {
            if (self->markers[j].target == e->target) {
                effect = self->markers[j].effect;
                break;
            }
        }
        if (effect != 0) {
            if (!want) {
                SetEffectPhase((Effect*)effect, 2);
                CopyMemory(&self->markers[j], &self->markers[j + 1], (self->markerCount - j - 1) * 8);
                self->markerCount--;
            }
        } else if (want && mayStart && visible) {
            void* fx = CreateEffect(0x12, 0);
            if (fx != 0) {
                mayStart = 0;
                (*(void (**)(void*, MarkerPosition*, s32, f32))*(void**)fx)(fx, &e->position, 0, 1.0f);
                *(s32*)((u8*)fx + 0x20) = effectObject;
                *(void**)((u8*)fx + 0x130) = effectParams;
                *(void**)((u8*)fx + 0x134) = e->target;
                SetEffectPhase((Effect*)fx, 0);
                *(f32*)&self->lastMarkerTime = g_gameClock.time;
                self->markers[self->markerCount].target = e->target;
                self->markers[self->markerCount].effect = fx;
                self->markerCount++;
            }
        }
        i = next;
    }
}
