// SPDX-License-Identifier: CC0-1.0
// The file from 0x184D78 to 0x185C18: an object sort, the aim helpers, the main loop with the
// IOP modules it loads and the startup initializers it runs. Its name is ours, after the loop.
#include "common.h"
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
#include "functions/object_pool.h"
#include "functions/on_off_object.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player_state2.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/remote_call.h"
#include "functions/render_frame.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "functions/text_format.h"
#include "functions/world_listed_object.h"
#include "fpu.h"
#include "attachment.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
#include "memory_card.h"
#include "placed_object.h"
#include "value_range.h"
#include "screen_fade.h"
#include "movie_player.h"
#include "word_copy.h"
#include "list_iter.h"
#include "vu0.h"
#include "functions/warp_menu.h"

// Types other files define, named by the parameters of their functions declared here.
struct LoadProgress;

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

// The first word of a DMA channel's register block (CHCR), which g_vif1Channel points to.
struct DmaChannelFlags {
    s32 flags;
};

// RunStartupInitializers's locals: the load progress record (load_progress.h) and the four colours
// InitLoadProgress takes, in one frame.
struct ProgressFrame { s32 w[28]; };
typedef void (*StartupFn)(void);

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

typedef s32 (*SortCompareFn)(void* a, void* b);

extern DmaChannel* g_vif0Channel;
extern DmaChannel* g_vif1Channel;
extern u8 g_vu0ProgramChain[];
extern u8 g_vu1ProgramChain[];
extern s32 g_worldLoadRequest;

extern "C" void SyncDataCache(s32 a);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
extern "C" s32 InitDiscLibrary(s32 mode);
extern "C" s32 WaitDiscReady(s32 mode);
LoadProgress* InitLoadProgress(LoadProgress* self, U32P* s1, U32P* s2, U32P* s3, U32P* s4);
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
Vec4 g_defaultAimYawLimits = { -3.4028234663852886e38f, 3.4028234663852886e38f, 0.0f, 0.0f };
Vec4 g_defaultAimPitchCurve = { 0.0f, 1.0f, 0.0f, 0.0f };
ValueRange g_defaultAimPitchLimits = { -1.0f, 1.0f };
const char* g_iopModuleNames[6] = {
    "sio2man.irx", "padman.irx", "mcman.irx",
    "mcserv.irx", "libsd.irx", "989snd.irx",
};
Fn_Table g_startupInitializers[29] = { (Fn_Table)InitPlacedObjectModule, (Fn_Table)InitHeap, (Fn_Table)InitDmaChannels, (Fn_Table)CreateRenderThread, (Fn_Table)InitDisplay, (Fn_Table)LoadIopModules, (Fn_Table)InitDiscAccessModule, (Fn_Table)ResetDiscSectorCheck, (Fn_Table)InitPadSystem, (Fn_Table)RegisterButtonCodes, (Fn_Table)InitRenderFrames, (Fn_Table)ClearDefaultFont, (Fn_Table)InitObjectBuiltinTable, (Fn_Table)InitCameraModule, (Fn_Table)InitSoundSystem, (Fn_Table)InstallScreenElements, (Fn_Table)InitGlobalElementStack, (Fn_Table)InitAimSpotList, (Fn_Table)SetPointObjectListLinkOffset, (Fn_Table)SetTargetVectorListLinkOffset, (Fn_Table)SetObjectListLinkOffsets, (Fn_Table)SendVif0StartupPacket, (Fn_Table)SendVif1StartupPacket, (Fn_Table)InitAlphaStatePackets, (Fn_Table)InitGroupMarkers, (Fn_Table)ResetGameClockTick, (Fn_Table)InitMemoryCardSystem, (Fn_Table)RunResetGameSession, (Fn_Table)CreateMovieDecodeThread };
s32 g_mainArgumentCount;
s32 g_mainArguments;

// Comparison for sorting objects: by dynamic flag, then f308, then bit 38 of the flags, then kind.
s32 CompareObjectsForSort(SortKeyedObject** a, SortKeyedObject** b)
{
    SortKeyedObject* x = *a;
    SortKeyedObject* y = *b;
    s32 d;

    d = x->dynamic - y->dynamic;
    if (d != 0) {
        return d;
    }
    d = x->sortKey - y->sortKey;
    if (d != 0) {
        return d;
    }
    d = ((s32)(x->flags >> 38) & 1) - ((s32)(y->flags >> 38) & 1);
    if (d != 0) {
        return d;
    }
    return x->kind - y->kind;
}

// Sorts the world's lights, groups the runs of one kind and flags (at most 16 to a group) and
// sends each light's direction or volume to VU0 in one unpack.
void UploadLightVolumes(World* world)
{
    ListFrame frame;        // the list walk's frame: retail's 16 unused bytes under the writer
    PacketWriter pw;
    LightVector dir;
    s32 base;
    u8* out;
    s32 count = 0;
    s32 slots = 0;
    LightGroup* group = 0;
    LightObject* l;
    // Sort the lights so that each run of one kind and flags is together.
    for (l = (LightObject*)world->coneVolumes.head;
         l != 0 && count < sizeof(g_sortedLights) / sizeof(g_sortedLights[0]); l = l->next) {
        g_sortedLights[count++] = l;
    }
    HeapSortRecords(g_sortedLights, count, 4, (s32 (*)(void*, void*))CompareObjectsForSort);
    g_lightGroupCount = 0;
    g_lightCount = 0;
    s32 i;
    // Group the runs, at most 16 lights to a group; each group knows its first slot in VU0 memory
    // (one quadword for a direction, six for a volume).
    for (i = 0; i < count; i++) {
        l = (LightObject*)g_sortedLights[i];
        s32 kind = l->kind;
        if (kind == 3) {
            kind = 2;
        }
        s32 flags = 0;
        if (l->dynamic == 0) {
            flags |= 1;
        }
        if (l->sortKey != 0) {
            flags |= 2;
        }
        if ((l->flags & (1ULL << 38)) != 0) {
            flags |= 4;
        }
        if (group != 0 && group->count < 16 && group->kind == kind && group->flags == flags) {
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
            if (l->dynamic != 0) {
                g_lightCount = 1;
            }
        }
        switch (kind) {
        case 1:
            slots += 1;
            break;
        case 2:
            slots += 6;
            break;
        }
    }
    // Send every light's data to VU0 memory in one unpack and wait for it.
    InitPacketWriter(&pw);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&pw, 0x102);
    BeginDmaTag(&pw);
    ReserveVifUnpack(&pw, 0xC, slots, 0, &base, &out);
    for (i = 0; i < count; i++) {
        l = (LightObject*)g_sortedLights[i];
        switch (l->kind) {
        case 1:
            dir.x = -l->worldPos.x;
            dir.y = -l->worldPos.y;
            dir.z = -l->worldPos.z;
            dir.w = l->rangeMax;
            WordCopy::Words(out, &dir, sizeof(dir) / 4);
            out += sizeof(LightVector);
            break;
        case 2:
        case 3:
            WordCopy::Words(out, &l->volume, sizeof(l->volume) / 4);
            out += sizeof(LightVolume);
            break;
        }
    }
    AddDmaEndTag(&pw);
    SubmitPacketBuffer(&pw, g_vif0Channel);
    WaitDmaChannel(g_vif0Channel, 0, 0);
    PopBackMemoryMark();
}

// The lights that reach a sphere: each group's lights are tested on VU0 (the microprogram at
// 0x60 for kind 1, at 0x168 for kind 2; kind 0 passes them all), a group whose flags meet
// skipMask is left out, and the mask of a group is read when the next one is set up, or
// after the last. Writes up to maxLights lights, their number, and how many have the flag
// bit 0; returns the highest mode among them (at least 1 when the world's lightingParamA is set).
s32 CollectLightsForSphere(World* world, const Vec4* centre, f32 radius, u32 skipMask, s32 maxLights, s32* flagged, s32* outCount,
                  LightObject** out)
{
    u32 keepOut = ~skipMask;
    s32 num = 0;
    s32 flaggedCount = 0;
    LightGroup* prev = 0;
    u32 mask;
    s32 strongest = world->lightingParamA != 0.0f;
    Vec4 sphere = *centre;
    sphere.w = radius;
    Vu0::LoadVf<31>(&sphere);
    for (s32 i = 0; i < g_lightGroupCount + 1; i++) {
        LightGroup* grp;
        // Start the next group's test (the last pass only reads the final mask).
        if (i == g_lightGroupCount) {
            mask = Vu0::ReadViWait<2>();
        } else {
            grp = &g_lightGroups[i];
            if (grp->flags & keepOut) {
                continue;
            }
            mask = Vu0::NextLightGroup((u16)grp->firstSlot, grp->count);
            switch (grp->kind) {
            case 0:
                Vu0::MoveToVi<2>(0xFFFF);
                break;
            case 1:
                Vu0::CallMs<0x60>();
                break;
            case 2:
                Vu0::CallMs<0x168>();
                break;
            }
        }
        // Take the lights of the previous group whose bit is set in its mask.
        if (prev) {
            s32 bit = 1 << prev->count;
            for (s32 k = 0; k < prev->count; k++) {
                bit >>= 1;
                if (((s32)mask & bit) && num < maxLights) {
                    LightObject* l = (LightObject*)prev->lights[k];
                    out[num++] = l;
                    if (strongest < l->mode) {
                        strongest = l->mode;
                    }
                    flaggedCount += prev->flags & 1;
                }
            }
        }
        prev = grp;
    }
    *outCount = num;
    if (flagged) {
        *flagged = flaggedCount;
    }
    return strongest;
}

// Initialises the pose source with an aim range of 800, four constant vectors and the near and far
// keys at 1 and -1.
void InitAim(AimAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->targetId = -1;
    self->aimRange = 800.0f;
    self->yawCurve = *(Vec4*)&g_defaultAimYawCurve;
    self->yawLimits = *(U64P*)&g_defaultAimYawLimits;
    self->pitchCurve = *(Vec4*)&g_defaultAimPitchCurve;
    self->pitchLimits = *(U64P*)&g_defaultAimPitchLimits;
    self->nearKey = 1;
    self->farKey = -1;
}

// Sets the aim target and the point on it; no object, or the active switched collider itself, means
// no target and the zero point.
void AssignAimTarget(AimAttachment* self, void* obj, Vec4* src)
{
    if (obj == 0 || obj == (void*)GetActiveSwitchedCollider()) {
        self->hasTarget = 0;
        self->target = 0;
        self->point = g_zeroVector;
    } else {
        self->target = obj;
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
// range, else the near key, after clearing the root's tries. The owner is resorted in its list
// when the key changes.
void SwitchAimByTargetDistance(AimAttachment* self)
{
    PlacedObject* owner = self->owner;
    PlacedObject* target = (PlacedObject*)ResolveAimTarget(self);
    if (target != 0) {
        u128 d = Vu0::Sub(Vu0::Q(owner->worldPos), Vu0::Q(target->worldPos));
        s32 key;
        if (self->aimRange * self->aimRange < Vu0::ToFloatMoved(Vu0::Dot(d, d))) {
            key = self->farKey;
        } else {
            key = self->nearKey;
            ClearRootTries(owner);
        }
        if (key != self->key) {
            self->key = key;
            SortAttachments(self->owner);
        }
    }
}

// One axis of an aim (AimAttachment has the yaw's at +0x50 and the pitch's at +0x70): a quadratic
// (a, b, c) applied to the angle toward the target and the range the result is clamped to.
// GetAimRotation gives both axes the same code, one inline per axis.
struct AimAxis {
    f32 a;                  // 0x00
    f32 b;                  // 0x04
    f32 c;                  // 0x08
    u8 pad0C[0x10 - 0x0C];  // 0x0C
    ValueRange limits;      // 0x10
    u8 pad18[0x20 - 0x18];  // 0x18

    f32 Apply(f32 x) { return limits.Limit(a + x * (b + x * c)); }
};

typedef char check_AimAxis[sizeof(AimAxis) == 0x20 ? 1 : -1];

// The aim's rotation: the owner's own while the aim is held, its initial rotation when the target
// is beyond the aim range, else a yaw and pitch toward the target, each through its axis's
// quadratic and clamp (AimAxis). d's stores are written to its address (`*(u128*)&d`): through
// Q(d) the inline's address of d stays in a pseudo the later &d reuses (a0 set before the range
// test instead of in the branch's delay slot).
void GetAimRotation(AimAttachment* self, f32 dt, Mat3* rot, Vec4* vec)
{
    Vec4 pos;
    Vec4 d;
    Mat3 m;
    f32 angles[2];
    PlacedObject* owner = self->owner;
    *vec = g_zeroVector;
    if (self->hold != 0) {
        *rot = owner->rot;
        return;
    }
    ComputeObjectFrameAtTime((PlacedObject*)(ResolveAimTarget(self)), 0, dt, &pos, &m, 0, 0);
    Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(m, Vu0::Q(self->point)), Vu0::Q(pos));
    TransformPointBetweenFrames(0, (PlacedObject*)self->owner->parent, &pos, &pos);
    *(u128*)&d = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->owner->pos));
    s32 outside = self->aimRange < Vu0::ToFloat(Vu0::Length(*(u128*)&d));
    if (outside) {
        *rot = owner->initialRot;
        return;
    }
    GetVectorAngles((Vec3*)&d, &angles[0], &angles[1]);
    angles[0] = ((AimAxis*)&self->yawCurve)->Apply(angles[0]);
    angles[1] = ((AimAxis*)&self->pitchCurve)->Apply(angles[1]);
    BuildYawPitchMatrix(angles[0], angles[1], rot);
}

// The game's top-level loop; never returns. After the constructors and startup initialisers, each
// frame it plays queued movies, runs a pending world load, updates pad, memory card and element
// stack and, while a world exists, advances the clock, updates the camera, runs the world's frame
// lists and deferred requests, draws the screen elements and submits the frame.
extern "C" void RunMainLoop(s32 argumentCount, s32 arguments)
{
    // Start-up: constructors, arguments, then the startup initialisers.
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
        if (g_worldLoadRequest != 0) {
            DrainRenderFrames(1);
            RunPendingWorldLoad((WorldLoadRequest*)&g_worldLoadRequest);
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

// Boot-time IOP setup: builds the path of the IOP image ("ioprp243.img"), initialises the remote
// calls and the disc library (hanging forever if the disc is not ready), resets the IOP with that
// image and waits for it, initialises them again, then loads the six IOP modules named in
// g_iopModuleNames, retrying each until it loads.
void LoadIopModules()
{
    u8 buf[0x100];
    // Reset the IOP with the replacement image, bringing the remote calls and disc back up.
    FormatDiscPath(buf, "ioprp243.img", 1);
    InitRemoteCalls(0);
    InitDiscLibrary(0);
    if (RefreshDiscStatus() == 0) {
        for (;;) {
        }
    }
    SendDiscCommand22WhenReady();
    ForgetFileClient();
    while (ResetIop((char*)buf) == 0) {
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
    for (u32 i = 0; i < 6; i++) {
        FormatDiscPath(buf, g_iopModuleNames[i], 1);
        while (LoadIopModuleFile((ModuleBlob*)buf, 0, 0) < 0) {
        }
    }
}

// Sends the VU0 program chain on the VIF0 DMA channel (with the 0x40 flag set while it runs) and
// waits for it to finish.
void SendVif0StartupPacket(void)
{
    s32* p = (s32*)g_vif0Channel;
    *p |= 0x40;
    SyncDataCache(0);
    StartDmaChain(g_vif0Channel, g_vu0ProgramChain);
    WaitDmaChannel(g_vif0Channel, 0, 0);
    s32* q = (s32*)g_vif0Channel;
    *q &= ~0x40;
}

// Sends the VU1 program chain on the VIF1 DMA channel (with the 0x40 flag set while it runs) and
// waits for it to finish.
void SendVif1StartupPacket()
{
    DmaChannelFlags* p = (DmaChannelFlags*)g_vif1Channel;
    p->flags |= 0x40;
    SyncDataCache(0);
    StartDmaChain(g_vif1Channel, g_vu1ProgramChain);
    WaitDmaChannel(g_vif1Channel, 0, 0);
    ((DmaChannelFlags*)g_vif1Channel)->flags &= ~0x40;
}

// Runs the table of 0x1D startup initialisers in order behind a load-progress display (colours set
// in its frame): from the fourth one on, the progress bar is updated before each call with a count
// that falls from 0x1A, then it is set to 0 and ended. Holds screen owner 1 while it runs.
void RunStartupInitializers(void)
{
    ProgressFrame fr;
    u32 i;
    s32 idx;
    StartupFn* tbl;

    // The progress display's colours.
    fr.w[12] = 0x7F0000;
    fr.w[16] = 0x3F3F3F;
    fr.w[20] = 0x3F3F;
    fr.w[24] = 0x3F;
    (void)InitLoadProgress((LoadProgress*)&fr, (U32P*)&fr.w[12], (U32P*)&fr.w[16], (U32P*)&fr.w[20], (U32P*)&fr.w[24]);
    idx = 0x1A;
    SetScreenOwner(1);
    BeginLoadProgress((LoadProgress*)&fr);
    // Run each initialiser, the progress bar counting down from the fourth one on.
    tbl = (StartupFn*)((u8*)g_startupInitializers);
    i = 0;
    do {
        if ((s32)i >= 3) {
            UpdateLoadProgress((LoadProgress*)&fr, idx);
        }
        tbl[i]();
        i++;
        idx--;
    } while (i < 0x1D);
    UpdateLoadProgress((LoadProgress*)&fr, 0);
    EndLoadProgress((LoadProgress*)&fr);
    ClearScreenOwner(1);
}
