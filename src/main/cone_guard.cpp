// SPDX-License-Identifier: CC0-1.0
// The cone guard (class 0x0A), 0x167D68 to 0x168130 (no .rodata, .data or .bss of its own): its
// set-up, start, draw and free test. Its start is placed_object_model.cpp's proved end (that
// file's static initialiser); its end is not proved by retail, only by the change of role to
// the display (display.cpp): these four methods read no .rodata or .data, so the cut could lie
// from 0x167F10 to 0x168130. The name is ours, after its role.
#include "common.h"
#include "asm_func.h"
#include "system.h"
#include "listed_collision_part.h"
#include "pooled_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "list_iter.h"
#include "attachment.h"
#include "globals.h"
#include "strip_mesh.h"
#include "bump_allocator.h"
#include "texture_header.h"
#include "shapes.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/cone_guard.h"
#include "functions/flagged_object.h"
#include "functions/heap.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/placed_object.h"

#include "gathered_event_object.h"

typedef s32 (*SlotFnRet)(void* self);

// Initialises the agent with its sight cone: ranges 1000 and 1500, angles 45 and 180 degrees, a
// leash of 2000 by 300, target range up to 300 and a limit of 60 degrees, and both zone ids unset.
void InitConeGuard(ConeGuard* self)
{
    InitAgent(self);
    self->nearRange = 1000.0f;
    self->farRange = 1500.0f;
    self->farAngle = 0.78539816f;
    self->nearAngle = 3.14159265f;
    self->leashDistance = 2000.0f;
    self->sightZoneId = -1;
    self->leashHeight = 300.0f;
    self->zoneId = -1;
    self->attackRangeMax = 300.0f;
    self->attackRangeMin = 0;
    self->attackAngleLimit = 1.04719755f;
}

// Starts the agent, then resolves its zone and sight zone objects by id (where the ids are set)
// and, if it has a main clip, gives each animation event object it gathers a state reset record
// (once) holding that object.
void StartConeGuard(ConeGuard* self)
{
    GatheredObjects out;
    s32 i;

    StartAgent(self);
    if (self->zoneId != -1) {
        self->zone = (ObjectGatherer*)FindFirstObjectByIdMode4(self->world, self->zoneId, self);
    }
    if (self->sightZoneId != -1) {
        self->sightZone = (ObjectGatherer*)FindFirstObjectByIdMode4(self->world, self->sightZoneId, self);
    }
    if (self->mainClip != 0) {
        PushBackMemoryMark();
        GatherAnimationEventObjects((Animation*)self->mainClip, self, &out.count, (BaseObject***)&out.items);
        for (i = 0; i < out.count; i++) {
            GatheredEventObject* e = out.items[i];
            if (e->group == 0) {
                void* t = CreateStateResetGroup();
                e->group = (s32)t;
                AppendToSmallList((StateResetGroup*)t, (StateResetObject*)e);
            }
        }
        PopBackMemoryMark();
    }
}

// Slot 37 of the cone guard (class 0x0A): draws it as any agent.
void DrawConeGuard(ConeGuard* self, void* camera, void* matrix)
{
    DrawAgent(self, camera, matrix);
}

// Decides whether the agent may act on its target (1) or not (0). It says no while the pad select
// flag is held, in states 0x10 and 0xB, or when the target is outside the leash (height, XY
// distance or a zone shape), which also clears engaged. Otherwise the target must be in the sight
// zone or within farRange and a bearing limit blended from nearAngle to farAngle, and targetable.
s32 CanConeGuardSeeTarget(ConeGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0) {
        return 0;
    }
    if (self->state == 0x10) {
        return 0;
    }
    if (self->state == 0xB) {
        return 0;
    }
    // Off the leash: no target, a kind-5 target whose slot 81 gives 2, outside the zone, too far
    // above or below, or too far from home.
    Collider* target = (Collider*)self->desc08()->selectTarget(self);
    s32 inside;
    if (self->disabled != 0 || target == 0) {
        inside = 1;
    } else if (IsObjectOfKind(target, 5) != 0 && ((SlotFnRet*)target->desc)[81](target) == 2) {
        inside = 1;
    } else if (self->zone != 0) {
        inside = TestPointAgainstObjectShape(self->zone, &target->worldPos) == 0;
    } else if (__builtin_fabsf(target->worldPos.z - self->initialPos.z) > self->leashHeight) {
        inside = 1;
    } else {
        u128 d = Vu0::Sub(Vu0::Q(target->worldPos), Vu0::Q(self->initialPos));
        f32 len = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        inside = self->leashDistance < len;
    }
    if (inside != 0) {
        self->engaged = 0;
        return 0;
    }
    // Once engaged it keeps seeing; otherwise the target must be in the sight zone or the cone (a
    // full half turn either way up close, narrowing to farAngle at farRange), and not hidden.
    if (self->engagedQuad != 0) {
        return 1;
    }
    if (self->sightZone == 0 || TestPointAgainstObjectShape(self->sightZone, &target->worldPos) == 0) {
        u128 d = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos));
        f32 len = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        if (!(len < self->farRange)) {
            return 0;
        }
        f32 limit;
        if (len < self->nearRange) {
            limit = self->nearAngle;
        } else {
            f32 t = (len - self->nearRange) / (self->farRange - self->nearRange);
            limit = t * self->farAngle + (1.0f - t) * self->nearAngle;
        }
        if (!(__builtin_fabsf(ComputeAgentTargetBearing(self)) <= limit)) {
            return 0;
        }
    }
    if (IsPlayerHiddenFromAgent(self) != 0) {
        return 0;
    }
    self->engaged = 1;
    return 1;
}
