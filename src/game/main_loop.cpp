// SPDX-License-Identifier: CC0-1.0
// The main loop with the game's startup, the world's lights sent to VU0 and gathered there for what
// they reach, and the pose source that aims an object at a target.
#include "common.h"
#include "controllable.h"
#include "functions/collider.h"
#include "world_load_request.h"
#include "dma_channel.h"
#include "functions/camera.h"
#include "functions/aim_spot.h"
#include "functions/disc_access.h"
#include "functions/display.h"
#include "functions/font.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_constructors.h"
#include "functions/draw_requests.h"
#include "functions/heap.h"
#include "functions/iop_file_client.h"
#include "functions/iop_module_loader.h"
#include "functions/iop_reset.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/movie_player.h"
#include "functions/screen_element_set.h"
#include "functions/camera_zone.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player_air.h"
#include "functions/point_graph.h"
#include "functions/climbable.h"
#include "functions/packet_writer.h"
#include "functions/pose_source.h"
#include "functions/remote_call.h"
#include "functions/render_frame.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/sneak_targets.h"
#include "functions/text_format.h"
#include "functions/particle_system.h"
#include "pose_source.h"
#include "world.h"
#include "game_clock.h"
#include "packet_writer.h"
#include "placed_object.h"
#include "light.h"
#include "value_range.h"
#include "screen_fade.h"
#include "screen_owner.h"
#include "movie_player.h"
#include "word_copy.h"
#include "list_iter.h"
#include "vu0.h"
#include "functions/element_stack.h"
#include "functions/vector_math.h"
#include "functions/vif_writer.h"
#include "ee_registers.h"
#include "load_progress.h"
#include "math_constants.h"
#include "functions/pause_menu.h"
#include "functions/cdvd.h"
#include "functions/dma.h"
#include "functions/global_tables.h"
#include "functions/main_loop.h"
#include "functions/screen_fade.h"
#include "functions/world.h"
#include "kernel_calls.h"
#include "vu_programs.h"
#include "object_finder.h"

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

#define IOP_MODULE_COUNT 6
#define STARTUP_INITIALIZER_COUNT 29
#define STARTUP_UNSHOWN_COUNT 3     // the first initializers, before a loading bar could be drawn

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

typedef void (*StartupFn)(void);

// The last frame in which a light that is not dynamic changed. What was lit before it is lit again.
s32 g_lightingChangeFrame = 0;
s32 g_hasDynamicLights = 0;
Light* g_sortedLights[256] = { NULL };
s32 g_lightGroupCount = 0;
LightGroup g_lightGroups[16] = {};

PaddedQuadratic g_defaultAimYawCurve = { { 0.0f, 1.0f, 0.0f } };
ValueRange g_defaultAimYawLimits = { -F32_MAX, F32_MAX };
PaddedQuadratic g_defaultAimPitchCurve = { { 0.0f, 1.0f, 0.0f } };
ValueRange g_defaultAimPitchLimits = { -1.0f, 1.0f };

const char* g_iopModuleNames[IOP_MODULE_COUNT] = {
    "sio2man.irx", "padman.irx", "mcman.irx",
    "mcserv.irx", "libsd.irx", "989snd.irx",
};

// What startup runs, in order. The last but one opens the title screen.
StartupFn g_startupInitializers[STARTUP_INITIALIZER_COUNT] = {
    InitPlacedObjectModule, InitHeap, InitDmaChannels, CreateRenderThread, InitDisplay, LoadIopModules,
    InitDiscAccessModule, ResetDiscSectorCheck, InitPadSystem, RegisterButtonCodes, InitRenderFrames,
    ClearDefaultFont, InitObjectProperties, InitCameraModule, InitSoundSystem, InstallScreenElements,
    InitGlobalElementStack, InitAimSpotList, InitLeapTargetPointList, InitClimbableList,
    InitSneakTargetLists, LoadVu0Microprograms, LoadVu1Microprograms, InitParticleStatePackets,
    InitDrawGroupMarkers, ResetGameClockTick, InitMemoryCardSystem, InitGameSession, CreateMovieDisplayThread,
};

// The program's arguments, which the game ignores.
s32 g_mainArgumentCount;
s32 g_mainArguments;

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
    difference = ((s32)(first->flags >> PLACED_FLAG_FROZEN_BIT) & 1) - ((s32)(second->flags >> PLACED_FLAG_FROZEN_BIT) & 1);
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
    s32 unpackSize;
    u8* out;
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
    LightVector position;
    PushBackMemoryMark();
    AllocateBackPacketBuffer(&writer, LIGHT_PACKET_QUADWORDS);
    BeginDmaTag(&writer);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_32, slots, 0, &unpackSize, &out);
    for (i = 0; i < count; i++) {
        light = g_sortedLights[i];
        switch (light->kind) {
        case LIGHT_KIND_POINT:
            position.x = -light->worldPos.x;
            position.y = -light->worldPos.y;
            position.z = -light->worldPos.z;
            position.w = light->range.zeroAt;
            CopyWords(out, &position, sizeof(position) / sizeof(u32));
            out += sizeof(LightVector);
            break;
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
// those are not dynamic. Returns the brightest tone any of them has. VU0 tests one group while the
// lights of the previous one are taken, so the loop runs once more after the last group.
s32 CollectLightsForSphere(World* world, const Vec4* center, f32 radius, u32 allowedFlags, s32 maxLights,
                           s32* staticCount, s32* outCount, Light** out)
{
    u32 excludedFlags = ~allowedFlags;
    s32 found = 0;
    s32 foundStatic = 0;
    LightGroup* previous = NULL;
    u32 mask;
    s32 brightestTone = world->ambientMidLevel != 0.0f;
    Vec4 sphere = *center;
    sphere.w = radius;
    Vu0::LoadVf<LIGHT_TEST_SPHERE_VF>(&sphere);
    for (s32 i = 0; i < g_lightGroupCount + 1; i++) {
        LightGroup* group;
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
                if (((s32)mask & bit) && found < maxLights) {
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

// Sets the pose source up without a target. Its aim will point straight at one, with no limits on the yaw.
void InitTargetAimPoseSource(TargetAimPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->targetId = OBJECT_ID_NONE;
    self->aimRange = 800.0f;
    self->yaw.curve = g_defaultAimYawCurve;
    self->yaw.limits = g_defaultAimYawLimits;
    self->pitch.curve = g_defaultAimPitchCurve;
    self->pitch.limits = g_defaultAimPitchLimits;
    self->nearKey = 1;
    self->farKey = -1;
}

// Sets the object to aim at and the point on it, in its own frame. With no object, or the one the player
// controls, the aim follows whatever the player controls.
void AssignAimTarget(TargetAimPoseSource* self, BaseObject* object, const Vec4* point)
{
    if (!object || object == GetActiveControllable()) {
        self->hasTarget = 0;
        self->target = NULL;
        self->point = g_zeroVector;
    } else {
        self->target = object;
        self->hasTarget = 1;
        self->point = *point;
    }
}

// Returns what it aims at: the target set, or else what the player controls.
PlacedObject* ResolveAimTarget(TargetAimPoseSource* self)
{
    if (self->hasTarget == 0) {
        return GetActiveControllable();
    }
    return (PlacedObject*)self->target;
}

// Takes its near key while the target is within its aim range, and its far key beyond. A target in range also
// keeps the owner awake, and a new key has the owner's pose sources sorted again.
void SwitchAimByTargetDistance(TargetAimPoseSource* self, f32 dt)
{
    PlacedObject* owner = self->owner;
    PlacedObject* target = ResolveAimTarget(self);
    if (target) {
        u128 offset = Vu0::Sub(Vu0::Q(owner->worldPos), Vu0::Q(target->worldPos));
        s32 key;
        if (self->aimRange * self->aimRange < Vu0::ToFpuFloat(Vu0::Dot(offset, offset))) {
            key = self->farKey;
        } else {
            key = self->nearKey;
            ResetRootRestFrames(owner);
        }
        if (key != self->key) {
            self->key = key;
            SortPoseSources(self->owner);
        }
    }
}

// Finds the rotation that aims the owner at where the target will be dt seconds from now, each angle through its
// curve and limits. A held aim keeps the owner's rotation; a target out of range turns it back to
// its initial one. It only turns the owner: the offset is zero.
void GetAimRotation(TargetAimPoseSource* self, f32 dt, Mat3* rot, Vec4* offset)
{
    Vec4 pos;
    Vec4 toTarget;
    Mat3 targetRot;
    f32 angles[2];
    PlacedObject* owner = self->owner;
    *offset = g_zeroVector;
    if (self->hold != 0) {
        *rot = owner->rot;
        return;
    }
    // The aimed point, in the owner's parent's frame.
    ComputeObjectFrameAhead(ResolveAimTarget(self), NULL, dt, &pos, &targetRot, NULL, NULL);
    Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(targetRot, Vu0::Q(self->point)), Vu0::Q(pos));
    TransformPointBetweenFrames(NULL, self->owner->parent, &pos, &pos);
    u128 delta = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->owner->pos));
    Vu0::Set(toTarget, delta);
    s32 outside = self->aimRange < Vu0::ToFloat(Vu0::Length(delta));
    if (outside) {
        *rot = owner->initialRot;
        return;
    }
    ConvertVectorToWrappedAngles(&toTarget, &angles[0], &angles[1]);
    angles[0] = self->yaw.Apply(angles[0]);
    angles[1] = self->pitch.Apply(angles[1]);
    BuildYawPitchMatrix(angles[0], angles[1], rot);
}

// The program: startup, then one pass a frame, for good. The frame's world update and drawing are
// skipped while no world is loaded; BeginRenderFrame waits for a free render frame and so keeps the
// loop to the display's rate.
extern "C" void RunMainLoop(s32 argumentCount, s32 arguments)
{
    RunConstructorsOnce();
    g_mainArgumentCount = argumentCount;
    g_mainArguments = arguments;
    RunStartupInitializers();
    while (1) {
        // A queued movie waits for the fade-out; it plays before the next world loads, or after it.
        if (g_moviePlayer.queued && g_screenFade.mode != SCREEN_FADE_MODE_FADING_OUT) {
            DrainRenderFrames(1);
            PlayQueuedMovies(&g_moviePlayer);
        }
        if (g_worldLoadRequest.state != 0) {
            DrainRenderFrames(1);
            RunPendingWorldLoad(&g_worldLoadRequest);
        }
        if (g_moviePlayer.queued && g_screenFade.mode != SCREEN_FADE_MODE_FADING_OUT) {
            DrainRenderFrames(1);
            PlayQueuedMovies(&g_moviePlayer);
        }

        UpdatePadConnection(&g_padRecord);
        RunCompletedButtonCode();
        UpdateMemoryCard(&g_memoryCard);
        UpdateElementStack(&g_elementStack);
        AddElapsedTime(g_gameClock.dt);

        if (g_currentWorld) {
            UpdateCameraLocation(g_camera);
            BeginRenderFrame();
            AdvanceGameClock(&g_gameClock);
            if (g_currentWorld->desc->update) {
                g_currentWorld->desc->update(g_currentWorld, g_gameClock.dt);
            }
            QueueWorldDraws(g_currentWorld, g_camera);
            QueueScreenElementDraws(&g_elementStack);
            SubmitDeferredRequests(g_currentWorld, g_camera);
            DrawAllScreenElements(&g_elementStack);
            SubmitRenderFrame();
        }
        g_frameCount++;
    }
}

// Restarts the IOP with the disc's own image and loads the game's modules there. The remote calls and
// the disc have to be set up both before the reset, to read the image, and after it. It hangs if the disc
// in the drive is not a PS2 DVD.
void LoadIopModules()
{
    char path[256];
    FormatDiscPath(path, "ioprp243.img", 1);
    InitRemoteCalls(0);
    InitDiscLibrary(0);
    if (RefreshDiscType() == 0) {
        for (;;) {
        }
    }
    SetMediaModeForGameDisc();
    ForgetFileClient();
    while (ResetIop(path) == 0) {
    }
    while (!IsIopResetDone()) {
    }
    InitRemoteCalls(0);
    ForgetModuleLoader();
    InitDiscLibrary(0);
    if (RefreshDiscType() == 0) {
        for (;;) {
        }
    }
    SetMediaModeForGameDisc();
    ForgetFileClient();
    WaitDiscReady(0);
    TestDiscReadDone(1);
    for (u32 i = 0; i < IOP_MODULE_COUNT; i++) {
        FormatDiscPath(path, g_iopModuleNames[i], 1);
        while (LoadIopModuleFile((const char*)path, 0, NULL) < 0) {
        }
    }
}

// Loads VU0's microprograms: the codes that load them travel in the chain's DMA tags.
void LoadVu0Microprograms(void)
{
    g_vif0Channel->chcr.control.transferTags = 1;
    SyncCache(CACHE_WRITE_BACK_DATA);
    StartDmaChain(g_vif0Channel, g_vu0ProgramChain);
    WaitDmaChannel(g_vif0Channel, DMA_WAIT_BLOCK, 0);
    g_vif0Channel->chcr.control.transferTags = 0;
}

// Loads VU1's microprograms.
void LoadVu1Microprograms()
{
    g_vif1Channel->chcr.control.transferTags = 1;
    SyncCache(CACHE_WRITE_BACK_DATA);
    StartDmaChain(g_vif1Channel, g_vu1ProgramChain);
    WaitDmaChannel(g_vif1Channel, DMA_WAIT_BLOCK, 0);
    g_vif1Channel->chcr.control.transferTags = 0;
}

// Runs the startup initializers. It reports the steps left to a loading bar, which is never shown
// (load_progress.h), from the first step at which the display could draw one.
void RunStartupInitializers(void)
{
    LoadProgress progress;
    Rgba barColor, restColor, slowColor, stalledColor;
    s32 stepsLeft;

    // The bar would be blue on gray, the gray turning yellow and then red while the count stalls.
    barColor.word = 0x7F0000;
    restColor.word = 0x3F3F3F;
    slowColor.word = 0x3F3F;
    stalledColor.word = 0x3F;
    InitLoadProgress(&progress, &barColor, &restColor, &slowColor, &stalledColor);
#ifdef VERSION_EU
    stepsLeft = STARTUP_INITIALIZER_COUNT;
#else
    stepsLeft = STARTUP_INITIALIZER_COUNT - STARTUP_UNSHOWN_COUNT;
#endif
    SetScreenOwner(SCREEN_OWNER_STARTUP);
    BeginLoadProgress(&progress);
    u32 i = 0;
    do {
#ifdef VERSION_EU
        if (g_gifChannel) {
            UpdateLoadProgress(&progress, stepsLeft);
        }
#else
        if ((s32)i >= STARTUP_UNSHOWN_COUNT) {
            UpdateLoadProgress(&progress, stepsLeft);
        }
#endif
        g_startupInitializers[i]();
        i++;
        stepsLeft--;
    } while (i < STARTUP_INITIALIZER_COUNT);
    UpdateLoadProgress(&progress, 0);
    EndLoadProgress(&progress);
    ClearScreenOwner(SCREEN_OWNER_STARTUP);
}
