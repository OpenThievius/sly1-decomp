// SPDX-License-Identifier: CC0-1.0
// The world's lights in groups: sorted, sent to VU0 and tested there for those that reach a sphere.
#include "common.h"
#include "functions/heap_sort.h"
#include "functions/heap.h"
#include "functions/packet_writer.h"
#include "world.h"
#include "packet_writer.h"
#include "placed_object.h"
#include "light.h"
#include "word_copy.h"
#include "list_iter.h"
#include "vu0.h"
#include "functions/vif_writer.h"
#include "functions/dma.h"
#include "functions/light_groups.h"

#define LIGHT_GROUP_MAX_LIGHTS 16
#define LIGHT_POINT_SLOTS 1         // the VU0 quadwords of a point light
#define LIGHT_SPOT_SLOTS 6          // the VU0 quadwords of a spot light's planes
#define LIGHT_PACKET_QUADWORDS 258

// The VU0 light tests: the register that holds the sphere (its center, and the radius in w), the one
// a test leaves its mask in, a bit for each light of the group that reaches the sphere, and the
// start of the test for each kind of light.
enum {
    LIGHT_TEST_SPHERE_VF = 31,
    LIGHT_TEST_MASK_VI = 2,
    LIGHT_TEST_POINT_PROGRAM = 0x60,
    LIGHT_TEST_SPOT_PROGRAM = 0x168,
};
// The mask of a group of directional lights, which reach every sphere.
#define LIGHT_TEST_ALL_PASS 0xFFFF

// A point light as VU0 takes it: its position negated, and its range in w.
struct LightVector {
    f32 x, y, z, w;
};

// A run of up to LIGHT_GROUP_MAX_LIGHTS lights in g_sortedLights that VU0 tests together.
struct LightGroup {
    Light** lights;
    s32 count;
    s32 flags;              // LightGroupFlag bits
    u16 kind;               // LightKind, a round spot light's as a square one's
    s16 firstSlot;          // its first quadword in VU0 memory
};

// The last frame in which a light that is not dynamic, or the world's ambient light, changed. What was lit before it
// is lit again.
s32 g_lightingChangeFrame = 0;
s32 g_hasDynamicLights = 0;
Light* g_sortedLights[256] = { NULL };
s32 g_lightGroupCount = 0;
LightGroup g_lightGroups[16] = {};

// Sort comparison of pointers to lights: lights that can share a group come out next to each other.
s32 CompareLightsForGrouping(void* a, void* b)
{
    Light* first = *(Light**)a;
    Light* second = *(Light**)b;
    s32 difference = first->dynamic - second->dynamic;
    if (difference != 0) {
        return difference;
    }
    difference = first->skipsSkinned - second->skipsSkinned;
    if (difference != 0) {
        return difference;
    }
    difference = ((first->flags & PLACED_FLAG_FROZEN) != 0) - ((second->flags & PLACED_FLAG_FROZEN) != 0);
    if (difference != 0) {
        return difference;
    }
    return first->kind - second->kind;
}

// Sorts the world's lights into groups of one kind and the same flags, and sends VU0 each light's
// position or planes, for CollectLightsForSphere.
// Bug: when the groups run out, the lights left over are still written, past the space reserved for the
// grouped ones.
void UploadLightVolumes(World* world)
{
    ListFrame frame;
    s32 count = 0;
    s32 slots = 0;
    LightGroup* group = NULL;
    Light* light;
    for (light = (Light*)world->lights.head; light && count < ARRAY_COUNT(g_sortedLights); light = light->nextLight) {
        g_sortedLights[count++] = light;
    }
    HeapSortRecords(g_sortedLights, count, sizeof(g_sortedLights[0]), CompareLightsForGrouping);
    g_lightGroupCount = 0;
    g_hasDynamicLights = 0;

    s32 i;
    for (i = 0; i < count; i++) {
        light = g_sortedLights[i];
        s32 kind = light->kind;
        if (kind == LIGHT_KIND_SPOT_ROUND) {
            kind = LIGHT_KIND_SPOT_SQUARE;
        }
        s32 flags = 0;
        if (light->dynamic == 0) {
            flags |= LIGHT_GROUP_STATIC;
        }
        if (light->skipsSkinned != 0) {
            flags |= LIGHT_GROUP_SKIPS_SKINNED;
        }
        if ((light->flags & PLACED_FLAG_FROZEN) != 0) {
            flags |= LIGHT_GROUP_FROZEN;
        }
        if (group && group->count < LIGHT_GROUP_MAX_LIGHTS && group->kind == kind && group->flags == flags) {
            group->count++;
        } else {
            if (g_lightGroupCount >= ARRAY_COUNT(g_lightGroups)) {
                break;
            }
            group = &g_lightGroups[g_lightGroupCount++];
            group->flags = flags;
            group->count = 1;
            group->kind = kind;
            group->lights = &g_sortedLights[i];
            group->firstSlot = slots;
            if (light->dynamic != 0) {
                g_hasDynamicLights = 1;
            }
        }
        switch (kind) {
        case LIGHT_KIND_POINT:
            slots += LIGHT_POINT_SLOTS;
            break;
        case LIGHT_KIND_SPOT_SQUARE:
            slots += LIGHT_SPOT_SLOTS;
            break;
        }
    }

    // Send the lights to VU0 in one packet and wait for it.
    VifWriter writer;
    s32 unpackSize;
    u8* out;
    PushBackMemoryMark();
    AllocateBackPacketBuffer(&writer, LIGHT_PACKET_QUADWORDS);
    BeginDmaTag(&writer);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_32, slots, 0, &unpackSize, &out);
    for (i = 0; i < count; i++) {
        light = g_sortedLights[i];
        switch (light->kind) {
        case LIGHT_KIND_POINT: {
            LightVector position;
            position.x = -light->worldPos.x;
            position.y = -light->worldPos.y;
            position.z = -light->worldPos.z;
            position.w = light->range.zeroAt;
            CopyWords(out, &position, sizeof(position) / sizeof(u32));
            out += sizeof(position);
            break;
        }
        case LIGHT_KIND_SPOT_SQUARE:
        case LIGHT_KIND_SPOT_ROUND:
            CopyWords(out, light->planes, sizeof(light->planes) / sizeof(u32));
            out += sizeof(light->planes);
            break;
        }
    }
    AddDmaEndTag(&writer);
    SubmitPacketBuffer(&writer, g_vif0Channel);
    WaitDmaChannel(g_vif0Channel, DMA_WAIT_BLOCK, 0);
    PopBackMemoryMark();
}

// Finds the lights that reach a sphere, up to maxLights of them, among the groups that have no flag
// beyond allowedFlags. The outputs receive the lights, how many they are, and how many of
// those are not dynamic. Returns the brightest tone any of them has, at least the middle one where the world has
// ambient light in it. VU0 tests one group while the lights of the previous one are taken, so the loop runs once
// more after the last group.
s32 CollectLightsForSphere(World* world, const Vec4* center, f32 radius, u32 allowedFlags, s32 maxLights,
                           s32* staticCount, s32* outCount, Light** out)
{
    u32 excludedFlags = ~allowedFlags;
    s32 found = 0;
    s32 foundStatic = 0;
    LightGroup* previous = NULL;
    s32 brightestTone = world->ambientMidLevel != 0.0f;
    Vec4 sphere = *center;
    sphere.w = radius;
    Vu0::LoadVf<LIGHT_TEST_SPHERE_VF>(&sphere);
    for (s32 i = 0; i < g_lightGroupCount + 1; i++) {
        LightGroup* group;
        u32 mask;
        if (i == g_lightGroupCount) {
            mask = Vu0::ReadViWait<LIGHT_TEST_MASK_VI>();
        } else {
            group = &g_lightGroups[i];
            if (group->flags & excludedFlags) {
                continue;
            }
            mask = Vu0::NextLightGroup((u16)group->firstSlot, group->count);
            switch (group->kind) {
            case LIGHT_KIND_DIRECTIONAL:
                Vu0::MoveToVi<LIGHT_TEST_MASK_VI>(LIGHT_TEST_ALL_PASS);
                break;
            case LIGHT_KIND_POINT:
                Vu0::CallMs<LIGHT_TEST_POINT_PROGRAM>();
                break;
            case LIGHT_KIND_SPOT_SQUARE:
                Vu0::CallMs<LIGHT_TEST_SPOT_PROGRAM>();
                break;
            }
        }
        // The mask read now is the previous group's: its first light has the highest bit.
        if (previous) {
            s32 bit = 1 << previous->count;
            for (s32 index = 0; index < previous->count; index++) {
                bit >>= 1;
                if ((mask & bit) && found < maxLights) {
                    Light* light = previous->lights[index];
                    out[found++] = light;
                    if (brightestTone < light->brightestTone) {
                        brightestTone = light->brightestTone;
                    }
                    foundStatic += previous->flags & LIGHT_GROUP_STATIC;
                }
            }
        }
        previous = group;
    }
    *outCount = found;
    if (staticCount) {
        *staticCount = foundStatic;
    }
    return brightestTone;
}
