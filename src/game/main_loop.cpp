// SPDX-License-Identifier: CC0-1.0
// The file from 0x184D78 to 0x185C18: an object sort, the aim helpers, the main loop with the
// IOP modules it loads and the startup initializers it runs. Its name is ours, after the loop.
#include "common.h"
#include "world_load_request.h"
#include "dma_channel.h"
#include "render_frame.h"
#include "screen_element.h"
#include "asm_func.h"
#include "functions/camera.h"
#include "functions/aim_spot.h"
#include "functions/disc_access.h"
#include "functions/display.h"
#include "functions/font.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_constructors.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/iop_file_client.h"
#include "functions/iop_module_loader.h"
#include "functions/iop_reset.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/movie_player.h"
#include "functions/screen_element_set.h"
#include "functions/on_off_object.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player_state2.h"
#include "functions/point_graph.h"
#include "functions/climbable.h"
#include "functions/packet_writer.h"
#include "functions/pose_source.h"
#include "functions/remote_call.h"
#include "functions/render_frame.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "functions/text_format.h"
#include "functions/particle_system.h"
#include "fpu.h"
#include "attachment.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
#include "packet_writer.h"
#include "memory_card.h"
#include "placed_object.h"
#include "value_range.h"
#include "screen_fade.h"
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

// Types other files define, named by the parameters of their functions declared here.
struct LoadProgress;

// A light's kind (SortKeyedObject::kind), which picks its VU0 test and what it uploads.
enum LightKind {
    LIGHT_KIND_AMBIENT = 0,         // reaches everything: no test, nothing uploaded [inference]
    LIGHT_KIND_DIRECTIONAL = 1,     // a direction (one quadword), tested by the microprogram at 0x60
    LIGHT_KIND_VOLUME = 2,          // a volume (six quadwords), tested by the microprogram at 0x168
    LIGHT_KIND_VOLUME_ALT = 3,      // uploaded and grouped as a volume
};

// A light group's flags, which CollectLightsForSphere's skipMask can leave out.
enum LightGroupFlag {
    LIGHT_GROUP_STATIC = 1,         // the lights are not dynamic
    LIGHT_GROUP_KEYED = 2,          // the lights' second sort key is set
    LIGHT_GROUP_FROZEN = 4,         // the lights have PLACED_FLAG_FROZEN
};
#define LIGHT_GROUP_MAX_LIGHTS 16
#define LIGHT_DIRECTION_SLOTS 1     // VU0 quadwords of a directional light
#define LIGHT_VOLUME_SLOTS 6        // VU0 quadwords of a volume light
#define LIGHT_PACKET_QUADWORDS 0x102

#define IOP_MODULE_COUNT 6
#define STARTUP_INITIALIZER_COUNT 29
// RunStartupInitializers' progress bar starts after the first three initializers (placed objects,
// heap, DMA: what it needs to draw [inference]).
#define STARTUP_FIRST_SHOWN 3
// The screen owner the startup holds (SetScreenOwner's codes: 1 the startup, 2 a world load, 3 the
// render frames, 4 a movie).
#define SCREEN_OWNER_STARTUP 1

// The objects CompareObjectsForSort orders: by the words at 0x304 and 0x308, then flag bit 38, then
// the word at 0x2D0 (a placed object's subclass).
struct SortKeyedObject : PlacedObject {
    s32 kind;               // 0x2D0
    s32 mode;               // 0x2D4: a light's mode, of which CollectLightsForSphere returns the highest
    u8 pad2D8[0x304 - 0x2D8];
    s32 dynamic;            // 0x304
    s32 sortKey;            // 0x308: the second sort key
};

// A light (class 0x51) as UploadLightVolumes reads it: the sort keys, its direction, the word
// it sends with it, the 0x60 bytes it sends for a volume, and its link in the world's list.
struct LightVector { f32 x, y, z, w; };
struct LightVolume { f32 w[24]; };
struct LightObject : SortKeyedObject {
    u8 pad310[0x334 - 0x310];
    f32 rangeMax;           // 0x334: ConeVolume::rangeMax; a kind 1 light uploads it as its direction's w
    u8 pad338[0x370 - 0x338];
    LightVolume volume;     // 0x370
    u8 pad3D0[0x410 - 0x3D0];
    LightObject* next;      // 0x410
};

// A run of lights of one kind in g_sortedLights, as UploadLightVolumes groups them for
// CollectLightsForSphere: the first light, the count, the flag bits a caller can mask out and
// the kind that picks the VU0 test.
struct LightGroup { void** lights; s32 count; s32 flags; u16 kind; s16 firstSlot; };

// RunStartupInitializers's locals: the load progress record and the four colors InitLoadProgress
// takes, each in a quadword of the frame.
struct ProgressColorSlot { u32 rgb; u8 pad04[0x10 - 0x04]; };
struct ProgressFrame {
    LoadProgress progress;          // 0x00
    u8 pad24[0x30 - 0x24];
    ProgressColorSlot barColor;     // 0x30
    ProgressColorSlot color0;       // 0x40
    ProgressColorSlot color1;       // 0x50
    ProgressColorSlot color2;       // 0x60
};
typedef char check_ProgressFrame[sizeof(ProgressFrame) == 0x70 ? 1 : -1];
typedef void (*StartupFn)(void);

typedef s32 (*SortCompareFn)(void* a, void* b);

extern DmaChannel* g_vif0Channel;
extern DmaChannel* g_vif1Channel;
extern DmaChannel* g_gifChannel;
extern u8 g_vu0ProgramChain[];
extern u8 g_vu1ProgramChain[];

extern "C" void SyncDataCache(s32 a);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
extern "C" s32 InitDiscLibrary(s32 mode);
extern "C" s32 WaitDiscReady(s32 mode);
LoadProgress* InitLoadProgress(LoadProgress* self, U32P* barColor, U32P* color0, U32P* color1, U32P* color2);
void BeginLoadProgress(LoadProgress* p);
void UpdateLoadProgress(LoadProgress* self, s32 value);
void EndLoadProgress(LoadProgress* p);
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn cmp);

// This file's functions.
s32 CompareObjectsForSort(SortKeyedObject** a, SortKeyedObject** b);
void InitAim(AimAttachment* self, PlacedObject* owner);
void AssignAimTarget(AimAttachment* self, void* obj, Vec4* src);
void* ResolveAimTarget(AimAttachment* self);
extern "C" void RunMainLoop(s32 argumentCount, s32 arguments);
void LoadIopModules();
void SendVif0StartupPacket(void);
void SendVif1StartupPacket();
void RunStartupInitializers(void);

s32 g_lightingChangeFrame = 0;
s32 g_lightCount = 0;
void* g_sortedLights[256] = {0};
s32 g_lightGroupCount = 0;
LightGroup g_lightGroups[16] = {};
Vec4 g_defaultAimYawCurve = { 0.0f, 1.0f, 0.0f, 0.0f };
Vec4 g_defaultAimYawLimits = { -F32_MAX, F32_MAX, 0.0f, 0.0f };
Vec4 g_defaultAimPitchCurve = { 0.0f, 1.0f, 0.0f, 0.0f };
ValueRange g_defaultAimPitchLimits = { -1.0f, 1.0f };
const char* g_iopModuleNames[IOP_MODULE_COUNT] = {
    "sio2man.irx", "padman.irx", "mcman.irx",
    "mcserv.irx", "libsd.irx", "989snd.irx",
};
// The start-up, in RunStartupInitializers' order: the heap and the DMA channels; the render thread
// (created, not started) and the display with its interrupt handlers; the IOP reset and its modules;
// the disc check, the pad and the button codes; the render frames, the font, the script builtins,
// the camera, the sound system, the screen elements, the element stack and the object lists' link
// offsets; the VU0 and VU1 microprograms; the alpha packets and group markers; the clock's tick count;
// the memory card; the session reset that opens the title screen; and the movie decode thread.
StartupFn g_startupInitializers[STARTUP_INITIALIZER_COUNT] = {
    InitPlacedObjectModule, InitHeap, InitDmaChannels, CreateRenderThread, InitDisplay, LoadIopModules,
    InitDiscAccessModule, ResetDiscSectorCheck, InitPadSystem, RegisterButtonCodes, InitRenderFrames,
    ClearDefaultFont, InitObjectBuiltinTable, InitCameraModule, InitSoundSystem, InstallScreenElements,
    InitGlobalElementStack, InitAimSpotList, SetPointObjectListLinkOffset, SetClimbableListLinkOffset,
    SetObjectListLinkOffsets, SendVif0StartupPacket, SendVif1StartupPacket, InitAlphaStatePackets,
    InitGroupMarkers, ResetGameClockTick, InitMemoryCardSystem, RunResetGameSession, CreateMovieDecodeThread,
};
// RunMainLoop's arguments, from the program's argument block (g_programArguments); nothing reads
// them, so no argument changes how the game runs.
s32 g_mainArgumentCount;
s32 g_mainArguments;

// HeapSortRecords' comparison for UploadLightVolumes: orders lights by their dynamic flag, then
// the second sort key, then the frozen flag, then kind, so that lights of one group lie together.
s32 CompareObjectsForSort(SortKeyedObject** a, SortKeyedObject** b)
{
    SortKeyedObject* first = *a;
    SortKeyedObject* second = *b;
    s32 difference;

    difference = first->dynamic - second->dynamic;
    if (difference != 0) {
        return difference;
    }
    difference = first->sortKey - second->sortKey;
    if (difference != 0) {
        return difference;
    }
    difference = ((s32)(first->flags >> PLACED_FLAG_FROZEN_BIT) & 1) - ((s32)(second->flags >> PLACED_FLAG_FROZEN_BIT) & 1);
    if (difference != 0) {
        return difference;
    }
    return first->kind - second->kind;
}

// Sorts the world's lights (its coneVolumes list, at most 256), groups the runs of one kind and
// flags (at most 16 to a group, 16 groups) for CollectLightsForSphere and sends each light's
// direction or volume to VU0 memory in one unpack.
void UploadLightVolumes(World* world)
{
    ListFrame frame;
    PacketWriter writer;
    LightVector direction;
    s32 unpackSize;
    u8* out;
    s32 count = 0;
    s32 slots = 0;
    LightGroup* group = 0;
    LightObject* light;
    // Sort the lights so that each run of one kind and flags is together.
    for (light = (LightObject*)world->coneVolumes.head;
         light != 0 && count < sizeof(g_sortedLights) / sizeof(g_sortedLights[0]); light = light->next) {
        g_sortedLights[count++] = light;
    }
    HeapSortRecords(g_sortedLights, count, sizeof(g_sortedLights[0]), (SortCompareFn)CompareObjectsForSort);
    g_lightGroupCount = 0;
    g_lightCount = 0;
    s32 i;
    // Group the runs, at most 16 lights to a group; each group knows its first slot in VU0 memory
    // (one quadword for a direction, six for a volume).
    for (i = 0; i < count; i++) {
        light = (LightObject*)g_sortedLights[i];
        s32 kind = light->kind;
        if (kind == LIGHT_KIND_VOLUME_ALT) {
            kind = LIGHT_KIND_VOLUME;
        }
        s32 flags = 0;
        if (light->dynamic == 0) {
            flags |= LIGHT_GROUP_STATIC;
        }
        if (light->sortKey != 0) {
            flags |= LIGHT_GROUP_KEYED;
        }
        if ((light->flags & PLACED_FLAG_FROZEN) != 0) {
            flags |= LIGHT_GROUP_FROZEN;
        }
        if (group != 0 && group->count < LIGHT_GROUP_MAX_LIGHTS && group->kind == kind && group->flags == flags) {
            group->count++;
        } else {
            if (g_lightGroupCount >= sizeof(g_lightGroups) / sizeof(g_lightGroups[0])) {
                break;
            }
            group = &g_lightGroups[g_lightGroupCount++];
            group->flags = flags;
            group->count = 1;
            group->kind = kind;
            group->lights = &g_sortedLights[i];
            group->firstSlot = slots;
            if (light->dynamic != 0) {
                g_lightCount = 1;
            }
        }
        switch (kind) {
        case LIGHT_KIND_DIRECTIONAL:
            slots += LIGHT_DIRECTION_SLOTS;
            break;
        case LIGHT_KIND_VOLUME:
            slots += LIGHT_VOLUME_SLOTS;
            break;
        }
    }
    // Send every light's data to VU0 memory in one unpack and wait for it.
    InitPacketWriter(&writer);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&writer, LIGHT_PACKET_QUADWORDS);
    BeginDmaTag(&writer);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_32, slots, 0, &unpackSize, &out);
    for (i = 0; i < count; i++) {
        light = (LightObject*)g_sortedLights[i];
        switch (light->kind) {
        case LIGHT_KIND_DIRECTIONAL:
            // A directional light shines from its position toward the origin [inference]
            direction.x = -light->worldPos.x;
            direction.y = -light->worldPos.y;
            direction.z = -light->worldPos.z;
            direction.w = light->rangeMax;
            WordCopy::Words(out, &direction, sizeof(direction) / 4);
            out += sizeof(LightVector);
            break;
        case LIGHT_KIND_VOLUME:
        case LIGHT_KIND_VOLUME_ALT:
            WordCopy::Words(out, &light->volume, sizeof(light->volume) / 4);
            out += sizeof(LightVolume);
            break;
        }
    }
    AddDmaEndTag(&writer);
    SubmitPacketBuffer(&writer, g_vif0Channel);
    WaitDmaChannel(g_vif0Channel, 0, 0);
    PopBackMemoryMark();
}

// The lights that reach a sphere: each group's lights are tested on VU0 (the microprogram at
// 0x60 for kind 1, at 0x168 for kind 2; kind 0 passes them all), a group whose flags meet
// skipMask is left out, and the mask of a group is read when the next one is set up, or
// after the last. Writes up to maxLights lights, their number, and how many have the flag
// bit 0 (LIGHT_GROUP_STATIC); returns the highest mode among them (at least 1 when the world's lightingParamA is set).
s32 CollectLightsForSphere(World* world, const Vec4* center, f32 radius, u32 skipMask, s32 maxLights, s32* flagged, s32* outCount,
                  LightObject** out)
{
    u32 keepOut = ~skipMask;
    s32 found = 0;
    s32 flaggedCount = 0;
    LightGroup* previous = 0;
    u32 mask;
    s32 strongest = world->lightingParamA != 0.0f;
    Vec4 sphere = *center;
    sphere.w = radius;
    Vu0::LoadVf<31>(&sphere);
    for (s32 i = 0; i < g_lightGroupCount + 1; i++) {
        LightGroup* group;
        // Start the next group's test (the last pass only reads the final mask).
        if (i == g_lightGroupCount) {
            mask = Vu0::ReadViWait<2>();
        } else {
            group = &g_lightGroups[i];
            if (group->flags & keepOut) {
                continue;
            }
            mask = Vu0::NextLightGroup((u16)group->firstSlot, group->count);
            switch (group->kind) {
            case LIGHT_KIND_AMBIENT:
                Vu0::MoveToVi<2>(0xFFFF);
                break;
            case LIGHT_KIND_DIRECTIONAL:
                Vu0::CallMs<0x60>();
                break;
            case LIGHT_KIND_VOLUME:
                Vu0::CallMs<0x168>();
                break;
            }
        }
        // Take the lights of the previous group whose bit is set in its mask.
        if (previous) {
            s32 bit = 1 << previous->count;
            for (s32 index = 0; index < previous->count; index++) {
                bit >>= 1;
                if (((s32)mask & bit) && found < maxLights) {
                    LightObject* light = (LightObject*)previous->lights[index];
                    out[found++] = light;
                    if (strongest < light->mode) {
                        strongest = light->mode;
                    }
                    flaggedCount += previous->flags & LIGHT_GROUP_STATIC;
                }
            }
        }
        previous = group;
    }
    *outCount = found;
    if (flagged) {
        *flagged = flaggedCount;
    }
    return strongest;
}

// Initializes the pose source with an aim range of 800, four constant vectors and the near and far
// keys at 1 and -1.
void InitAim(AimAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->targetId = -1;
    self->aimRange = 800.0f;
    self->yaw.curve = g_defaultAimYawCurve;
    self->yaw.limitPair = *(U64P*)&g_defaultAimYawLimits;
    self->pitch.curve = g_defaultAimPitchCurve;
    self->pitch.limitPair = *(U64P*)&g_defaultAimPitchLimits;
    self->nearKey = 1;
    self->farKey = -1;
}

// Sets the aim target and the point on it; no object, or the active switched collider itself, means
// no target and the zero point.
void AssignAimTarget(AimAttachment* self, void* obj, const Vec4* src)
{
    if (obj == 0 || obj == (void*)GetActiveSwitchedCollider()) {
        self->hasTarget = 0;
        self->target = 0;
        self->point = g_zeroVector;
    } else {
        self->target = (BaseObject*)obj;
        self->hasTarget = 1;
        self->point = *src;
    }
}

// Gives the aim target, or the active switched collider when none was assigned.
void* ResolveAimTarget(AimAttachment* self)
{
    if (self->hasTarget == 0) {
        return GetActiveSwitchedCollider();
    }
    return self->target;
}

// The aim attachment's key from the owner's distance to the target: the far key beyond the aim
// range, else the near key, after clearing the root's rest count. The owner is resorted in its list
// when the key changes.
void SwitchAimByTargetDistance(AimAttachment* self)
{
    PlacedObject* owner = self->owner;
    PlacedObject* target = (PlacedObject*)ResolveAimTarget(self);
    if (target != 0) {
        u128 offset = Vu0::Sub(Vu0::Q(owner->worldPos), Vu0::Q(target->worldPos));
        s32 key;
        if (self->aimRange * self->aimRange < Vu0::ToFloatMoved(Vu0::Dot(offset, offset))) {
            key = self->farKey;
        } else {
            key = self->nearKey;
            ResetRootRestFrames(owner);
        }
        if (key != self->key) {
            self->key = key;
            SortAttachments(self->owner);
        }
    }
}

// The aim's rotation: the owner's own while the aim is held, its initial rotation when the target
// is beyond the aim range, else a yaw and pitch toward the target, each through its axis's
// quadratic and clamp (AimAttachment::yaw, pitch).
void GetAimRotation(AimAttachment* self, f32 dt, Mat3* rot, Vec4* vec)
{
    Vec4 pos;
    Vec4 toTarget;
    Mat3 targetRot;
    f32 angles[2];
    PlacedObject* owner = self->owner;
    *vec = g_zeroVector;
    if (self->hold != 0) {
        *rot = owner->rot;
        return;
    }
    // The aimed point at time dt, in the owner's parent's frame.
    ComputeObjectFrameAtTime((PlacedObject*)(ResolveAimTarget(self)), 0, dt, &pos, &targetRot, 0, 0);
    Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(targetRot, Vu0::Q(self->point)), Vu0::Q(pos));
    TransformPointBetweenFrames(0, (PlacedObject*)self->owner->parent, &pos, &pos);
    *(u128*)&toTarget = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->owner->pos));
    s32 outside = self->aimRange < Vu0::ToFloat(Vu0::Length(*(u128*)&toTarget));
    if (outside) {
        *rot = owner->initialRot;
        return;
    }
    GetVectorAngles((Vec3*)&toTarget, &angles[0], &angles[1]);
    angles[0] = self->yaw.Apply(angles[0]);
    angles[1] = self->pitch.Apply(angles[1]);
    BuildYawPitchMatrix(angles[0], angles[1], rot);
}

// The game's top-level loop, called by the program's entry (EnterProgram) with the argument block's
// count and words; never returns. It runs the C++ constructors and the startup initializers once,
// then each pass is one frame:
//   1. a queued movie plays (unless a fade-out is running), before and after a pending world load
//      (RunPendingWorldLoad: a level change, a reload, the title); each first waits for the render
//      thread to finish the frames it holds (DrainRenderFrames);
//   2. the pad is polled (UpdatePadConnection), a button code entered in full runs, the memory card
//      and the element stack (title, pause, map and menus) step, and the save's play time grows by
//      the game step of the previous frame (AddElapsedTime: 0 while paused);
//   3. while a world is loaded, its frame: the camera's place in the world's tree, a render frame
//      begun (BeginRenderFrame waits until the render thread has drawn one of its two frames, which
//      paces the loop to the display), the game clock advanced, the world's update (UpdateWorld,
//      through its class's slot), its frame lists, the screen elements' queued draws, the deferred
//      requests, the screen elements drawn, and the frame handed to the render thread;
//   4. g_frameCount counts the pass, with a world or without.
// No world means no clock and no frame: the title screen comes from a world load too.
extern "C" void RunMainLoop(s32 argumentCount, s32 arguments)
{
    // Start-up: constructors, arguments, then the startup initializers.
    RunConstructorsOnce();
    g_mainArgumentCount = argumentCount;
    g_mainArguments = arguments;
    RunStartupInitializers();
    while (1) {
        // A movie queued and no fade-out running plays now, before and after any world load.
        if (g_moviePlayer.queued != 0 && g_screenFade.mode != SCREEN_FADE_MODE_FADING_OUT) {
            DrainRenderFrames(1);
            PlayQueuedMovies(&g_moviePlayer);
        }
        if (g_worldLoadRequest.state != 0) {
            DrainRenderFrames(1);
            RunPendingWorldLoad(&g_worldLoadRequest);
        }
        if (g_moviePlayer.queued != 0 && g_screenFade.mode != SCREEN_FADE_MODE_FADING_OUT) {
            DrainRenderFrames(1);
            PlayQueuedMovies(&g_moviePlayer);
        }
        // Input, memory card and menus.
        UpdatePadConnection(&g_padRecord);
        RunCompletedButtonCode();
        UpdateMemoryCard(&g_memoryCard);
        UpdateElementStack(&g_elementStack);
        AddElapsedTime(g_gameClock.dt);
        // The world's frame: clock, camera, objects, deferred requests, screen elements.
        if (g_currentWorld != 0) {
            UpdateCameraLocation(g_camera);
            BeginRenderFrame();
            AdvanceGameClock(&g_gameClock);
            if (g_currentWorld->desc->update != 0)
                g_currentWorld->desc->update(g_currentWorld, g_gameClock.dt);
            RunWorldFrameLists(g_currentWorld, g_camera);
            QueueScreenElementDraws(&g_elementStack);
            SubmitDeferredRequests(g_currentWorld, g_camera);
            DrawAllScreenElements(&g_elementStack);
            SubmitRenderFrame();
        }
        g_frameCount++;
    }
}

// Boot-time IOP setup: builds the path of the IOP image ("ioprp243.img"), initializes the remote
// calls and the disc library (hanging forever if the disc is not ready), resets the IOP with that
// image and waits for it, initializes them again, then loads the six IOP modules named in
// g_iopModuleNames, retrying each until it loads.
void LoadIopModules()
{
    u8 path[0x100];
    // Reset the IOP with the replacement image, bringing the remote calls and disc back up.
    FormatDiscPath(path, "ioprp243.img", 1);
    InitRemoteCalls(0);
    InitDiscLibrary(0);
    if (RefreshDiscStatus() == 0) {
        for (;;) {
        }
    }
    SendDiscCommand22WhenReady();
    ForgetFileClient();
    while (ResetIop((char*)path) == 0) {
    }
    while (IsIopResetDone() == 0) {
    }
    InitRemoteCalls(0);
    ForgetModuleLoader();
    InitDiscLibrary(0);
    if (RefreshDiscStatus() == 0) {
        for (;;) {
        }
    }
    SendDiscCommand22WhenReady();
    ForgetFileClient();
    WaitDiscReady(0);
    TestDiscReadDone(1);
    // The game's IOP modules.
    for (u32 i = 0; i < IOP_MODULE_COUNT; i++) {
        FormatDiscPath(path, g_iopModuleNames[i], 1);
        while (LoadIopModuleFile((ModuleBlob*)path, 0, 0) < 0) {
        }
    }
}

// A startup initializer: sends the VU0 program chain on the VIF0 DMA channel (with CHCR's tag
// transfer on, so the chain's tags carry the VIF codes that load the microprograms) and waits for
// it to finish.
void SendVif0StartupPacket(void)
{
    g_vif0Channel->chcr |= DMA_CHCR_TTE;
    SyncDataCache(0);
    StartDmaChain(g_vif0Channel, g_vu0ProgramChain);
    WaitDmaChannel(g_vif0Channel, 0, 0);
    g_vif0Channel->chcr &= ~DMA_CHCR_TTE;
}

// A startup initializer: the same for the VU1 program chain on the VIF1 DMA channel.
void SendVif1StartupPacket()
{
    g_vif1Channel->chcr |= DMA_CHCR_TTE;
    SyncDataCache(0);
    StartDmaChain(g_vif1Channel, g_vu1ProgramChain);
    WaitDmaChannel(g_vif1Channel, 0, 0);
    g_vif1Channel->chcr &= ~DMA_CHCR_TTE;
}

// Runs the table of 29 startup initializers in order behind a load-progress bar, holding screen
// owner 1. RunMainLoop calls it once at boot. The count of steps left goes down by one per
// initializer from 26 (PAL's 29); from the fourth initializer on (PAL: once the GIF channel is set,
// which is the same call) the bar takes it before each call, so US gives 23 down to -2, PAL 26 down
// to 1; then 0, and the bar ends. Nothing in the game's code sets LoadProgress::active, which
// UpdateLoadProgress needs, so the bar is never drawn [inference: no writer of the field but the
// clears of Begin- and EndLoadProgress].
void RunStartupInitializers(void)
{
    ProgressFrame frame;
    u32 i;
    s32 stepsLeft;

    // The progress bar's colors (red lowest): the part done blue, the rest gray, then yellow
    // and red as updates stall.
    frame.barColor.rgb = 0x7F0000;
    frame.color0.rgb = 0x3F3F3F;
    frame.color1.rgb = 0x3F3F;
    frame.color2.rgb = 0x3F;
    InitLoadProgress(&frame.progress, (U32P*)&frame.barColor, (U32P*)&frame.color0, (U32P*)&frame.color1, (U32P*)&frame.color2);
#ifdef VERSION_EU
    stepsLeft = STARTUP_INITIALIZER_COUNT;
#else
    stepsLeft = STARTUP_INITIALIZER_COUNT - STARTUP_FIRST_SHOWN;
#endif
    SetScreenOwner(SCREEN_OWNER_STARTUP);
    BeginLoadProgress(&frame.progress);
    // Run each initializer, the progress bar counting down before each one: in PAL from the first
    // once the GIF channel is set up, in US from the fourth.
    i = 0;
    do {
#ifdef VERSION_EU
        if (g_gifChannel != 0) {
            UpdateLoadProgress(&frame.progress, stepsLeft);
        }
#else
        if ((s32)i >= STARTUP_FIRST_SHOWN) {
            UpdateLoadProgress(&frame.progress, stepsLeft);
        }
#endif
        g_startupInitializers[i]();
        i++;
        stepsLeft--;
    } while (i < STARTUP_INITIALIZER_COUNT);
    UpdateLoadProgress(&frame.progress, 0);
    EndLoadProgress(&frame.progress);
    ClearScreenOwner(SCREEN_OWNER_STARTUP);
}
